/* Aether update control. Embedded bootstrap deliberately uses already-installed
 * 0.3.12+ companions: a binary-only upgrade needs no new scripts on disk.
 * Network checks and all digest/activation work are outside the GTK process. */
#ifndef AETHER_UPDATE_UI_H
#define AETHER_UPDATE_UI_H
#include <gio/gio.h>
#include "update_helpers.h"
static GtkWidget *update_button;
static gchar *update_root;
static gboolean update_busy=FALSE,update_ready=FALSE,update_restarting=FALSE;
static gint64 last_network_check=0;
static guint update_timer,update_debounce;
static GFileMonitor *update_monitor;
static gboolean update_dirty=FALSE;
static char approved_identity[160];
static unsigned long update_probes,update_checks;
static const char update_script[]=
"import os,sys,pathlib,stat,time,select,subprocess,shutil,contextlib,json\n"
"P=pathlib.Path;root=P(sys.argv[1]);mode=sys.argv[2];parent=int(sys.argv[3]);flags=sys.argv[4:]\n"
"def safe(p,directory=False):\n"
" s=p.lstat();return s.st_uid==os.getuid() and not s.st_mode&0o077 and (stat.S_ISDIR(s.st_mode) if directory else stat.S_ISREG(s.st_mode))\n"
"if os.getuid()==0 or root!=P.home()/'.local/share/aether' or not safe(root,True):sys.exit(2)\n"
AETHER_EMBEDDED_HELPERS
"if mode!='restart':\n"
" try:migrate_helpers(root,embedded_version,embedded_helpers)\n"
" except (OSError,ValueError,RuntimeError,subprocess.SubprocessError):print('UNAVAILABLE');sys.exit(0)\n"
"if not all(safe(root/n) for n in ('aether','update_aether.py','preview_channel.py','managed_activation.py')):sys.exit(2)\n"
"sys.path.insert(0,str(root))\n"
"import managed_activation as a,preview_channel as p,update_aether as u\n"
"def pending():\n"
" if (root/a.JOURNAL).exists() or (root/a.JOURNAL).is_symlink():raise ValueError('recovery required')\n"
" try:s=p.read_json(root/a.RECEIPT)\n"
" except FileNotFoundError:return None\n"
" key=a.validate_spec(s)\n"
" if key[3]==0 and p.selected(root)!='preview':return None\n"
" if key<=p.installed_key(root,root/'aether',u.binary_version(root/'aether')):return None\n"
" a.check_candidate(root/a.PENDING,s);return s\n"
"def identity(s):return s['tag']+' '+s['sha256'] if s else ''\n"
"def stage_only():\n"
" with contextlib.ExitStack() as stack:\n"
"  a.lock(root/'.update.lock',stack)\n"
"  if (root/a.JOURNAL).exists() or (root/a.JOURNAL).is_symlink():raise ValueError('recovery required')\n"
"  channel=p.selected(root);current=p.installed_key(root,root/'aether',u.binary_version(root/'aether'))\n"
"  endpoint=u.API if channel=='stable' else 'https://api.github.com/repos/'+p.REPO+'/releases?per_page=100'\n"
"  with u.open_url(endpoint,'application/vnd.github+json') as stream:data=stream.read(u.MAX_META+1)\n"
"  if len(data)>u.MAX_META:raise ValueError('metadata too large')\n"
"  releases=json.loads(data)\n"
"  if channel=='stable':releases=[releases]\n"
"  spec=p.choose(releases,current,channel)\n"
"  result=p.stage(root,spec,u.open_url) if spec else 'No newer eligible release'\n"
"  u.write_status(root,result)\n"
"def apply_approved(wanted):\n"
" with contextlib.ExitStack() as stack:\n"
"  a.safe_root(root);a.require_idle(root/'aether');a.lock(root/'.update.lock',stack)\n"
"  state=P(os.environ.get('XDG_STATE_HOME',str(P.home()/'.local/state')))/'seth-browser-v0.2'\n"
"  if state.exists():a.safe_root(state);a.lock(state/'profile.lock',stack)\n"
"  a.require_idle(root/'aether')\n"
"  if identity(pending())!=wanted:raise ValueError('approved release changed')\n"
"  return a.activate(root,u.binary_version,a.smoke)\n"
"def no_other_browser():\n"
" for proc in P('/proc').iterdir():\n"
"  if not proc.name.isdigit() or int(proc.name)==parent:continue\n"
"  try:\n"
"   if proc.stat().st_uid!=os.getuid():continue\n"
"   exe=os.readlink(proc/'exe').removesuffix(' (deleted)')\n"
"   if exe==str(root/'aether') or P(exe).name in ('aether','aether-linux-x86_64'):return False\n"
"  except (FileNotFoundError,PermissionError,ProcessLookupError):pass\n"
" return True\n"
"def notify(message):\n"
" try:u.write_status(root,message)\n"
" except OSError:pass\n"
" tool=shutil.which('notify-send')\n"
" if tool:\n"
"  try:subprocess.run([tool,'Aether update',message],timeout=3,check=False)\n"
"  except (OSError,subprocess.SubprocessError):pass\n"
"if mode=='restart':\n"
" wanted=flags.pop(0)\n"
" try:\n"
"  try:fd=os.pidfd_open(parent)\n"
"  except ProcessLookupError:fd=None\n"
"  if fd is not None:\n"
"   try:\n"
"    if not select.select([fd],[],[],30)[0]:raise RuntimeError('previous browser has not exited')\n"
"   finally:os.close(fd)\n"
"  result=apply_approved(wanted)\n"
"  if not result.startswith('Activated '):raise RuntimeError('activation not completed')\n"
"  notify(result)\n"
" except Exception:\n"
"  notify('Update failed or busy; previous version retained. Check update status.')\n"
" if (root/a.JOURNAL).exists() or (root/a.JOURNAL).is_symlink():sys.exit(3)\n"
" os.execv(str(root/'aether'),[str(root/'aether'),*flags,'--resume-after-update'])\n"
"try:\n"
" if mode=='check':stage_only()\n"
" s=pending()\n"
" if mode=='prepare' and not no_other_browser():print('BUSY')\n"
" elif s:print('READY '+identity(s))\n"
" else:print('CURRENT')\n"
"except Exception:print('UNAVAILABLE')\n";
static gboolean update_is_installed(void){
 gchar path[PATH_MAX];ssize_t n=readlink("/proc/self/exe",path,sizeof(path)-1);if(n<=0||n>=(ssize_t)sizeof(path)-1)return FALSE;path[n]=0;
 update_root=g_build_filename(g_get_home_dir(),".local","share","aether",NULL);
 gchar *binary=g_build_filename(update_root,"aether",NULL);
 gboolean ok=!strcmp(path,binary)&&private_directory(update_root);g_free(binary);
 if(!ok)g_clear_pointer(&update_root,g_free);
 return ok;
}
static GSubprocess *update_spawn(const char *mode,GError **error){
 gchar pid[32];g_snprintf(pid,sizeof pid,"%ld",(long)getpid());
 const gchar *args[16]={"python3","-B","-I","-c",update_script,update_root,mode,pid,NULL};int n=8;
 if(!strcmp(mode,"restart")){args[n++]=approved_identity;if(software_rendering)args[n++]="--software-rendering";if(calibrated_text)args[n++]="--calibrated-text";args[n]=NULL;}
 return g_subprocess_newv(args,!strcmp(mode,"restart")?(G_SUBPROCESS_FLAGS_STDOUT_SILENCE|G_SUBPROCESS_FLAGS_STDERR_SILENCE):(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE),error);
}
static void update_label(const char *label,const char *tip,gboolean ready){
 if(!update_button)return;
 update_ready=ready;if(strcmp(gtk_button_get_label(GTK_BUTTON(update_button)),label))gtk_button_set_label(GTK_BUTTON(update_button),label);tooltip_if_changed(update_button,tip);
 if(renderer_report)fprintf(stderr,"AETHER_UPDATE %s\n",label);
}
static gboolean update_checkpoint(void){
 int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),index=gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook));
 const char *urls[TAB_MAX];if(n<=0||n>TAB_MAX||index<0)return FALSE;
 for(int i=0;i<n;i++){Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");urls[i]=t?t->url:"";}
 return save_checkpoint(checkpoint_path,urls,(size_t)n,(size_t)index);
}
static void update_geometry(GtkWidget *widget,GtkWidget *toplevel,const char *name){
 if(!renderer_report)return;
 gint x,y,ox,oy;
 if(gtk_widget_translate_coordinates(widget,toplevel,0,0,&x,&y)&&gtk_widget_get_window(toplevel)){
  gdk_window_get_origin(gtk_widget_get_window(toplevel),&ox,&oy);
  fprintf(stderr,"AETHER_UPDATE_POINT %s %d %d\n",name,ox+x+gtk_widget_get_allocated_width(widget)/2,oy+y+gtk_widget_get_allocated_height(widget)/2);
 }
}
static gboolean update_confirm_point(gpointer data){
 GtkWidget *dlg=data;
 if(gtk_widget_get_mapped(dlg))update_geometry(gtk_dialog_get_widget_for_response(GTK_DIALOG(dlg),GTK_RESPONSE_OK),dlg,"confirm");
 return G_SOURCE_REMOVE;
}
static int update_confirm(void){
 GtkWidget *dlg=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_WARNING,GTK_BUTTONS_OK_CANCEL,"%s","Restart Aether to install the verified update? Tab addresses are saved, but unsent forms and page state may be lost.");
 g_object_ref_sink(dlg);
 gtk_dialog_set_default_response(GTK_DIALOG(dlg),GTK_RESPONSE_CANCEL);
 gtk_widget_show_all(dlg);
 if(renderer_report)g_timeout_add_full(G_PRIORITY_DEFAULT,350,update_confirm_point,g_object_ref(dlg),g_object_unref);
 int response=gtk_dialog_run(GTK_DIALOG(dlg));gtk_widget_destroy(dlg);g_object_unref(dlg);return response==GTK_RESPONSE_OK;
}
static void update_request(const char *mode);
static gboolean update_probe_later(gpointer unused){(void)unused;update_debounce=0;if(update_busy){update_dirty=TRUE;return G_SOURCE_REMOVE;}update_request("probe");return G_SOURCE_REMOVE;}
static void update_mark_dirty(void){if(!update_button||update_restarting)return;update_dirty=TRUE;if(!update_busy&&!update_debounce)update_debounce=g_timeout_add(300,update_probe_later,NULL);}
static void update_result(GObject *object,GAsyncResult *res,gpointer data){
 gboolean prepare=GPOINTER_TO_INT(data);gchar *out=NULL;GError *error=NULL;
 gboolean ok=g_subprocess_communicate_utf8_finish(G_SUBPROCESS(object),res,&out,NULL,&error)&&g_subprocess_get_successful(G_SUBPROCESS(object));
 if(!update_button){update_busy=FALSE;g_free(out);g_clear_error(&error);return;}
 if(ok&&out)g_strstrip(out);
 if(ok&&out&&g_str_has_prefix(out,"READY ")&&strlen(out)<sizeof approved_identity){
  gboolean changed=strcmp(approved_identity,out+6)!=0;
  g_strlcpy(approved_identity,out+6,sizeof approved_identity);
  gchar *tag=g_strdup(approved_identity);char *space=strchr(tag,' ');if(space)*space=0;
  update_label("Restart to update",tag,TRUE);g_free(tag);
  update_geometry(update_button,window,"restart");
  if(prepare){
   if(changed){say("Staged update changed; review and click again.");goto end;}
   if(active_downloads){say("Finish active downloads before updating.");goto end;}
   if(!update_confirm())goto end;
   if(active_downloads||!update_checkpoint()){say("Update cancelled: download active or session could not be saved.");goto end;}
   GError *launch_error=NULL;GSubprocess *child=update_spawn("restart",&launch_error);
   if(!child){say("Could not launch update helper; browser retained.");g_clear_error(&launch_error);goto end;}
   g_object_unref(child);update_restarting=TRUE;
   if(session_timer){g_source_remove(session_timer);session_timer=0;}
   if(update_timer){g_source_remove(update_timer);update_timer=0;}
   if(update_debounce){g_source_remove(update_debounce);update_debounce=0;}
   if(update_monitor){g_file_monitor_cancel(update_monitor);g_clear_object(&update_monitor);}
   session_ready=FALSE;gtk_widget_destroy(window);
  }
 }else if(ok&&out&&!strcmp(out,"BUSY")){update_label("Restart to update","Close other Aether windows before restarting.",TRUE);say("Close other Aether windows first; no update applied.");}
 else if(ok&&out&&!strcmp(out,"CURRENT"))update_label("Update","Check for an update now.",FALSE);
 else update_label("Update","Update check unavailable; click to retry.",FALSE);
end:
 update_busy=FALSE;
 g_free(out);g_clear_error(&error);
 if(update_button&&!update_restarting){gtk_widget_set_sensitive(update_button,TRUE);if(update_dirty)update_mark_dirty();}
}
static void update_request(const char *mode){
 if(!update_button||update_busy||update_restarting)return;
 GError *error=NULL;GSubprocess *child=update_spawn(mode,&error);
 if(!child){g_clear_error(&error);say("Update helper unavailable.");return;}
 update_busy=TRUE;update_dirty=FALSE;gtk_widget_set_sensitive(update_button,FALSE);
 if(!strcmp(mode,"probe"))update_probes++;else if(!strcmp(mode,"check"))update_checks++;
 if(renderer_report)fprintf(stderr,"AETHER_UPDATE_WORK probes=%lu checks=%lu\n",update_probes,update_checks);
 if(!strcmp(mode,"check")){last_network_check=g_get_monotonic_time();update_label("Checking…","Checking the selected release channel.",FALSE);}
 g_subprocess_communicate_utf8_async(child,NULL,NULL,update_result,GINT_TO_POINTER(!strcmp(mode,"prepare")));g_object_unref(child);
}
static void update_click(GtkWidget *w,gpointer data){(void)w;(void)data;if(active_downloads&&update_ready){say("Finish active downloads before updating.");return;}update_request(update_ready?"prepare":"check");}
static gboolean update_tick(gpointer unused){(void)unused;
 gint64 now=g_get_monotonic_time();
 if(now-last_network_check>=1800*G_USEC_PER_SEC)update_request("check");
 else if(!update_monitor)update_request("probe");
 return G_SOURCE_CONTINUE;
}
static gboolean update_relevant(GFile *file){
 if(!file)return FALSE;
 char *name=g_file_get_basename(file);
 gboolean yes=name&&(!strcmp(name,"staged-release.json")||!strcmp(name,"aether.pending")||!strcmp(name,"update-channel.json")||!strcmp(name,"activation-journal.json")||!strcmp(name,"active-release.json")||!strcmp(name,"aether"));
 g_free(name);return yes;
}
static void update_changed(GFileMonitor *monitor,GFile *file,GFile *other,GFileMonitorEvent event,gpointer unused){
 (void)monitor;(void)event;(void)unused;
 if(update_relevant(file)||update_relevant(other))update_mark_dirty();
}
static void update_detach(GtkWidget *widget,gpointer unused){
 (void)widget;(void)unused;update_button=NULL;
 if(update_timer){g_source_remove(update_timer);update_timer=0;}
 if(update_debounce){g_source_remove(update_debounce);update_debounce=0;}
 if(update_monitor){g_file_monitor_cancel(update_monitor);g_clear_object(&update_monitor);}
}
static void update_install(GtkWidget *bar){
 if(!update_is_installed())return;
 update_button=gtk_button_new_with_label("Update");gtk_widget_set_tooltip_text(update_button,"Check for an update now.");
 gtk_widget_set_name(update_button,"update-trigger");gtk_box_pack_end(GTK_BOX(bar),update_button,FALSE,FALSE,0);g_signal_connect(update_button,"clicked",G_CALLBACK(update_click),NULL);
 g_signal_connect(update_button,"destroy",G_CALLBACK(update_detach),NULL);
 last_network_check=g_get_monotonic_time();
 GFile *dir=g_file_new_for_path(update_root);GError *error=NULL;
 update_monitor=g_file_monitor_directory(dir,G_FILE_MONITOR_WATCH_MOVES,NULL,&error);g_object_unref(dir);g_clear_error(&error);
 if(update_monitor){g_file_monitor_set_rate_limit(update_monitor,250);g_signal_connect(update_monitor,"changed",G_CALLBACK(update_changed),NULL);}
 update_timer=g_timeout_add_seconds(update_monitor?1800:300,update_tick,NULL);
 update_request("probe");
}
#endif
