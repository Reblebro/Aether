#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include "theme_policy.h"
#include "render_policy.h"
#include "astral.h"
#ifdef TEST_GTK_ABI
#include "gtk_abi.h"
#else
#include <gtk/gtk.h>
#include "checkpoint_worker.h"
#include "fleet_dispatch.h"
#include "fleet_status.h"
#include "fleet_reload.h"
#include "fleet_load_gate.h"
#endif
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <fcntl.h>
#include <errno.h>
#include <assert.h>
#ifdef __linux__
#include <sys/socket.h>
#include <sys/un.h>
#endif
/* Native shell links only GTK. WebKit is initialized on first navigation. */
static struct {
 void *handle,*ctx;
 void *(*manager_new)(const char*,...);
 void *(*manager_ephemeral)(void);
 void *(*cookie_manager)(void*);
 void (*cookie_storage)(void*,const char*,int);
 gboolean (*is_ephemeral)(void*);
 void *(*context_new)(void*);
 void (*sandbox_set)(void*,gboolean);
 void (*cache_model_set)(void*,int);int (*cache_model_get)(void*);
 void (*tls_policy)(void*,int);
 int (*tls_get)(void*);
 void (*itp)(void*,gboolean),(*credentials)(void*,gboolean);
 gboolean (*itp_get)(void*),(*credentials_get)(void*);
 void (*cancel_download)(void*);
 void (*download_destination)(void*,const char*),(*download_overwrite)(void*,gboolean);
 gboolean (*sandbox_get)(void*);
 GtkWidget *(*view_new)(void*),*(*view_related)(void*);
 gboolean (*user_gesture)(void*);
 void (*evaluate)(void*,const char*,gssize,const char*,const char*,GCancellable*,GAsyncReadyCallback,gpointer);
 void *(*evaluate_finish)(void*,GAsyncResult*,GError**);
 void (*load)(void*,const char*);
 void *(*settings)(void*),*(*action)(void*),*(*request)(void*);
 const char *(*request_uri)(void*);
 void (*ignore)(void*),(*deny_permission)(void*);
 void (*audit)(void*,gboolean),(*autoplay)(void*,gboolean);

 const char *(*uri)(void*),*(*title)(void*);
 void (*back)(void*),(*forward)(void*),(*reload)(void*),(*stop)(void*);
 void (*zoom_set)(void*,double);double (*zoom_get)(void*);
 gboolean (*can_back)(void*),(*can_forward)(void*),(*loading)(void*),(*audio)(void*);
 void *(*session_get)(void*);void (*session_restore)(void*,void*),(*session_unref)(void*);
 void *(*history)(void*),*(*current_item)(void*);void (*go_item)(void*,void*);
} wk;
#ifndef TEST_GTK_ABI
static void resize_apply_all(void);
#endif
static GtkWidget *window,*notebook,*address,*status,*back_button,*forward_button,*reload_button,*sleep_button,*tab_count,*signal_badge;
static char state_path[PATH_MAX],data_path[PATH_MAX],cache_path[PATH_MAX],autosave_path[PATH_MAX],checkpoint_path[PATH_MAX];
static size_t restored_index=0;
static int profile_lock=-1;
static gboolean session_ready=FALSE;
static guint session_timer=0;
static void schedule_session_save(void);
static int engine_failed=0, test_mode=0, private_mode=0, software_rendering=0, calibrated_text=0, renderer_report=0, scheduler_report=0;
static gboolean perf_trace=FALSE,perf_single=FALSE,perf_site_policy=FALSE;
static gint64 perf_origin,perf_last_tick;
static guint perf_tick_source;
static void perf_mark(const char *event){if(perf_trace)fprintf(stderr,"AETHER_PERF %s ms=%.3f\n",event,(g_get_monotonic_time()-perf_origin)/1000.);}
static gboolean perf_tick(gpointer unused){(void)unused;gint64 now=g_get_monotonic_time();double gap=(now-perf_last_tick)/1000.;perf_last_tick=now;if(gap>80.)fprintf(stderr,"AETHER_PERF main_gap ms=%.3f gap_ms=%.3f\n",(now-perf_origin)/1000.,gap);return G_SOURCE_CONTINUE;}
static unsigned long info_events,info_flushes,info_coalesced,info_cancelled,tooltip_changes,tooltip_skips,entry_changes,entry_skips,sensitivity_changes,sensitivity_skips,session_requests,session_writes;
static void scheduler_receipt(void){if(scheduler_report)fprintf(stderr,"AETHER_SCHED info=%lu flush=%lu coalesced=%lu cancelled=%lu tooltip_changes=%lu tooltip_skips=%lu entry_changes=%lu entry_skips=%lu sensitivity_changes=%lu sensitivity_skips=%lu session_requests=%lu session_writes=%lu\n",info_events,info_flushes,info_coalesced,info_cancelled,tooltip_changes,tooltip_skips,entry_changes,entry_skips,sensitivity_changes,sensitivity_skips,session_requests,session_writes);}
typedef struct {GtkWidget *page,*label,*tab_box,*indicator,*placeholder,*view,*opener_page,*worker_body,*worker_title,*worker_select_button,*worker_cover,*worker_light;void *session;char url[URL_MAX], remembered_title[256];int alias;int dormant;int failed;int software;int site_software;int intent;int media_observed;char effective[32];guint info_idle;guint navigation_serial, load_finish_serial;int popup;int pinned;int defer_home;unsigned blocked_popups,blocked_navigation;int fleet_fresh_used,worker_fleet_visible;guint worker_status_nav;gint64 worker_status_when,worker_status_click_at,tile_reload_last;int worker_status,worker_status_awaiting,worker_status_assigned;char worker_status_key[37],worker_status_click_base[37],worker_status_busy_key[37];double worker_saved_zoom;int chrome_valid_cache,chrome_width,chrome_height,chrome_gap,chrome_chars,chrome_min_chars,chrome_titles,chrome_closes;} Tab;
#ifndef TEST_GTK_ABI
#define WORKER_CAPACITY FLEET_LIMIT
static GtkWidget *worker_grid,*worker_button,*fleet_resume_button,*worker_lite_button,*worker_ready_badge,*worker_status_menu;
static Tab *worker_tabs[WORKER_CAPACITY],*worker_active;
static gboolean worker_building,worker_lite,worker_lights_enabled;
static void worker_exit(void);
static void worker_lights_cancel(void);
static void worker_select(Tab *t);
static void worker_toggle(GtkWidget *w,gpointer data);
#endif
static Tab *active(void){
#ifndef TEST_GTK_ABI
 if(worker_grid&&worker_active)return worker_active;
#endif
 GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook)));return p?g_object_get_data(G_OBJECT(p),"tab"):NULL;
}
static int active_index(void){Tab *t=active();return t?gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page):-1;}
static void label_if_changed(GtkWidget *w,const char *s){if(strcmp(gtk_label_get_text(GTK_LABEL(w)),s))gtk_label_set_text(GTK_LABEL(w),s);}
static void name_if_changed(GtkWidget *w,const char *s){if(strcmp(gtk_widget_get_name(w),s))gtk_widget_set_name(w,s);}
static void say(const char *s){if(strcmp(gtk_label_get_text(GTK_LABEL(status)),s)){gtk_label_set_text(GTK_LABEL(status),s);if(signal_badge)gtk_widget_set_tooltip_text(signal_badge,s);}}
/* Cache only text actually assigned to native widgets; ownership follows widget lifetime. */
static void tooltip_if_changed(GtkWidget *w,const char *s){const char *old=g_object_get_data(G_OBJECT(w),"aether-tooltip");if(old&&!strcmp(old,s)){if(scheduler_report)tooltip_skips++;return;}gtk_widget_set_tooltip_text(w,s);g_object_set_data_full(G_OBJECT(w),"aether-tooltip",g_strdup(s),g_free);if(scheduler_report)tooltip_changes++;}
static void entry_if_changed(GtkWidget *w,const char *s){if(!strcmp(gtk_entry_get_text(GTK_ENTRY(w)),s)){if(scheduler_report)entry_skips++;return;}gtk_entry_set_text(GTK_ENTRY(w),s);if(scheduler_report)entry_changes++;}
static void sensitive_if_changed(GtkWidget *w,gboolean enabled){enabled=!!enabled;if(gtk_widget_get_sensitive(w)==enabled){if(scheduler_report)sensitivity_skips++;return;}gtk_widget_set_sensitive(w,enabled);if(scheduler_report)sensitivity_changes++;}
enum {P_SEARCH,P_ZOOM,P_DOWNLOAD,P_IMAGES,P_JS,P_PALETTE,P_FULLSCREEN,P_BLANK,P_CONFIRM,P_BACK,P_FORWARD,P_STOP,P_HOME,P_GO,P_FOCUS,P_ZOOM_STEP,P_FONT_SIZE,P_MIN_FONT,P_PASTE,P_SELECT_ADDRESS,P_WINDOW_W,P_WINDOW_H,P_MAXIMIZED,P_SUBTITLE,P_CLOSE_FOCUS,P_PIN_WIDTH,P_TITLE_THRESHOLD,P_CLOSE_THRESHOLD,P_TAB_MENU,P_REMEMBER_CLOSED,P_TAB_SHORTCUTS,P_SCENE,P_ACCEL,P_CACHE_MODEL,P_PAGE_CACHE,P_SMOOTH_SCROLL,P_WEBGL,P_LIVE_LIMIT,P_METADATA_MS,P_WARMUP,P_BACKGROUND_MS,P_PAGE_EFFECTS,P_AUTO_RESUME,P_CHATGPT_FAST,P_SIMPLE,P_COUNT};
static int browser_prefs[P_COUNT]={0,100,1,1,1,0,0,0,1,1,1,0,1,0,1,10,16,0,1,1,1100,720,0,0,0,38,80,80,0,1,1,0,0,0,1,0,1,0,0,0,150,0,1,1};
static char preferred_download_dir[PATH_MAX];
static unsigned live_views;
static gboolean renderer_budget_available(void){return !browser_prefs[P_LIVE_LIMIT]||live_views<(unsigned)browser_prefs[P_LIVE_LIMIT];}
static void renderer_budget_notice(void){say("Live renderer limit reached. Suspend a background tab or increase the Performance limit.");}
#ifndef TEST_GTK_ABI
static char closed_tab_urls[20][URL_MAX];static unsigned closed_tab_count;
#endif
static unsigned active_downloads=0;
#ifdef AETHER_WEB_TEST
static const char *fixture_phase;
static int fixture_result=1;
static int fixture_started_download=0;
#endif
#ifndef TEST_GTK_ABI
static void download_failed(void *download,GError *error,gpointer data){(void)error;(void)data;g_object_set_data(G_OBJECT(download),"aether-failed",GINT_TO_POINTER(1));say("Download cancelled or failed.");}
static void download_finished(void *download,gpointer data){(void)data;if(active_downloads)active_downloads--;if(!g_object_get_data(G_OBJECT(download),"aether-failed"))say("Download finished.");}
static gboolean choose_download(void *download,const char *suggested,gpointer data){
 (void)data;
#ifdef AETHER_WEB_TEST
 if(fixture_phase){
  const char *path=g_getenv("AETHER_FIXTURE_DOWNLOAD");
  struct stat st;
  if(path&&lstat(path,&st)!=0&&errno==ENOENT){
   char *uri=g_filename_to_uri(path,NULL,NULL);
   if(uri){wk.download_overwrite(download,FALSE);wk.download_destination(download,uri);g_free(uri);return TRUE;}
  }
  wk.cancel_download(download);return TRUE;
 }
#endif
 GtkWidget *dlg=gtk_file_chooser_dialog_new("Save download",GTK_WINDOW(window),GTK_FILE_CHOOSER_ACTION_SAVE,"Cancel",GTK_RESPONSE_CANCEL,"Save",GTK_RESPONSE_ACCEPT,NULL);
 GtkFileChooser *chooser=GTK_FILE_CHOOSER(dlg);
 const char *folder=*preferred_download_dir?preferred_download_dir:g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
 if(folder)gtk_file_chooser_set_current_folder(chooser,folder);
 char *name=g_path_get_basename(suggested&&*suggested?suggested:"download");
 if(!g_utf8_validate(name,-1,NULL)||!strcmp(name,".")||!strcmp(name,"..")||strchr(name,'\\')||strchr(name,'/')){g_free(name);name=g_strdup("download");}
 for(char *p=name;*p;p++)if((unsigned char)*p<32||*p==127)*p='_';
 gtk_file_chooser_set_current_name(chooser,name);g_free(name);
 int result=gtk_dialog_run(GTK_DIALOG(dlg));
 char *path=result==GTK_RESPONSE_ACCEPT?gtk_file_chooser_get_filename(chooser):NULL;
 gtk_widget_destroy(dlg);
 struct stat st;
 if(path&&lstat(path,&st)!=0&&errno==ENOENT){
  char *uri=g_filename_to_uri(path,NULL,NULL);
  if(uri){wk.download_overwrite(download,FALSE);wk.download_destination(download,uri);g_free(uri);g_free(path);say("Downloading…");return TRUE;}
 }
 g_free(path);wk.cancel_download(download);say("Download cancelled: choose a new file, not an existing path.");return TRUE;
}
#endif
static void download_started(void *context,void *download,gpointer data){
 (void)context;(void)data;
#ifndef TEST_GTK_ABI
 if(!private_mode&&browser_prefs[P_DOWNLOAD]&&active_downloads<8){active_downloads++;g_signal_connect(download,"failed",G_CALLBACK(download_failed),NULL);g_signal_connect(download,"finished",G_CALLBACK(download_finished),NULL);g_signal_connect(download,"decide-destination",G_CALLBACK(choose_download),NULL);return;}
#endif
 wk.cancel_download(download);say("Download blocked in private mode or download limit reached.");
}
static int engine(void){
 if(wk.ctx)return 1;
 if(engine_failed)return 0;
 if(getuid()==0||geteuid()==0||getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS")){say("Refusing renderer: root or sandbox override. Run as an ordinary user.");engine_failed=1;return 0;}
 perf_mark("engine_begin");wk.handle=dlopen("libwebkit2gtk-4.1.so.0",RTLD_NOW|RTLD_LOCAL);perf_mark("engine_dlopen_end");
 if(!wk.handle){say("WebKitGTK 4.1 missing. Re-run install-linux.sh.");engine_failed=1;return 0;}
 #define LOAD(field,name) do{*(void**)(&wk.field)=dlsym(wk.handle,"webkit_" name);if(!wk.field)goto fail;}while(0)
 LOAD(manager_ephemeral,"website_data_manager_new_ephemeral");LOAD(is_ephemeral,"website_data_manager_is_ephemeral");
 LOAD(cookie_manager,"website_data_manager_get_cookie_manager");LOAD(cookie_storage,"cookie_manager_set_persistent_storage");
 LOAD(manager_new,"website_data_manager_new");LOAD(context_new,"web_context_new_with_website_data_manager");LOAD(tls_policy,"website_data_manager_set_tls_errors_policy");LOAD(sandbox_set,"web_context_set_sandbox_enabled");LOAD(sandbox_get,"web_context_get_sandbox_enabled");LOAD(view_new,"web_view_new_with_context");LOAD(view_related,"web_view_new_with_related_view");LOAD(user_gesture,"navigation_action_is_user_gesture");LOAD(evaluate,"web_view_evaluate_javascript");LOAD(evaluate_finish,"web_view_evaluate_javascript_finish");LOAD(load,"web_view_load_uri");LOAD(uri,"web_view_get_uri");LOAD(title,"web_view_get_title");LOAD(back,"web_view_go_back");LOAD(forward,"web_view_go_forward");LOAD(reload,"web_view_reload");LOAD(stop,"web_view_stop_loading");LOAD(zoom_set,"web_view_set_zoom_level");LOAD(zoom_get,"web_view_get_zoom_level");LOAD(can_back,"web_view_can_go_back");LOAD(can_forward,"web_view_can_go_forward");LOAD(loading,"web_view_is_loading");LOAD(audio,"web_view_is_playing_audio");LOAD(session_get,"web_view_get_session_state");LOAD(session_restore,"web_view_restore_session_state");LOAD(session_unref,"web_view_session_state_unref");LOAD(history,"web_view_get_back_forward_list");LOAD(current_item,"back_forward_list_get_current_item");LOAD(go_item,"web_view_go_to_back_forward_list_item");
 LOAD(settings,"web_view_get_settings");LOAD(action,"navigation_policy_decision_get_navigation_action");LOAD(request,"navigation_action_get_request");LOAD(request_uri,"uri_request_get_uri");LOAD(ignore,"policy_decision_ignore");LOAD(deny_permission,"permission_request_deny");LOAD(audit,"settings_set_enable_hyperlink_auditing");LOAD(autoplay,"settings_set_media_playback_requires_user_gesture");
 LOAD(tls_get,"website_data_manager_get_tls_errors_policy");LOAD(itp,"website_data_manager_set_itp_enabled");LOAD(itp_get,"website_data_manager_get_itp_enabled");LOAD(credentials,"website_data_manager_set_persistent_credential_storage_enabled");LOAD(credentials_get,"website_data_manager_get_persistent_credential_storage_enabled");LOAD(cancel_download,"download_cancel");LOAD(download_destination,"download_set_destination");LOAD(download_overwrite,"download_set_allow_overwrite");
 #undef LOAD
 *(void**)(&wk.cache_model_set)=dlsym(wk.handle,"webkit_web_context_set_cache_model");*(void**)(&wk.cache_model_get)=dlsym(wk.handle,"webkit_web_context_get_cache_model");
 void *manager=private_mode?wk.manager_ephemeral():wk.manager_new("base-data-directory",data_path,"base-cache-directory",cache_path,NULL);if(!manager)goto fail;
 if(!!wk.is_ephemeral(manager)!=private_mode){g_object_unref(manager);goto fail;}
 wk.tls_policy(manager,1); /* WEBKIT_TLS_ERRORS_POLICY_FAIL */
 wk.itp(manager,TRUE);wk.credentials(manager,FALSE);
 if(wk.tls_get(manager)!=1||!wk.itp_get(manager)||wk.credentials_get(manager)){g_object_unref(manager);goto fail;}
 if(!private_mode){
   char cookies[PATH_MAX];int n=snprintf(cookies,sizeof cookies,"%s/cookies.sqlite",data_path);
   if(n<0||n>=(int)sizeof cookies){g_object_unref(manager);goto fail;}
   void *cm=wk.cookie_manager(manager);
   struct stat st;int exists=lstat(cookies,&st);
   if(!cm||(exists==0&&(!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)))||(exists!=0&&errno!=ENOENT)){g_object_unref(manager);goto fail;}
   /* WebKitCookiePersistentStorage: SQLITE=1. Session-only cookies remain temporary. */
   wk.cookie_storage(cm,cookies,1);
 }
 perf_mark("context_begin");wk.ctx=wk.context_new(manager);g_object_unref(manager);if(!wk.ctx)goto fail;perf_mark("context_end");
 wk.sandbox_set(wk.ctx,TRUE);if(!wk.sandbox_get(wk.ctx)){g_object_unref(wk.ctx);wk.ctx=NULL;goto fail;}
 if(browser_prefs[P_CACHE_MODEL]&&wk.cache_model_set&&wk.cache_model_get){const int models[]={1,2,0};int wanted=models[browser_prefs[P_CACHE_MODEL]];wk.cache_model_set(wk.ctx,wanted);if(wk.cache_model_get(wk.ctx)!=wanted)fprintf(stderr,"Aether: requested cache model not applied\n");}
 g_signal_connect(wk.ctx,"download-started",G_CALLBACK(download_started),NULL);
 /* TLS validation remains WebKit's default fail-closed policy. No certificate exceptions. */
 perf_mark("engine_ready");return 1;
 fail:engine_failed=1;say("WebKit initialization failed; no insecure fallback enabled.");return 0;
}
/* Web page titles can be arbitrarily long. Inspect only the bounded prefix
 * the native interface can actually display; no transient heap allocation. */
static gboolean display_title(const char *title,char *out,size_t capacity){
 if(!title||!*title||!capacity)return FALSE;
 const char *p=title;size_t used=0;
 for(unsigned i=0;i<80&&*p;i++){
  gunichar c=g_utf8_get_char_validated(p,-1);
  if(c==(gunichar)-1||c==(gunichar)-2)return FALSE;
  size_t bytes=(size_t)(g_utf8_next_char(p)-p);
  if(bytes>=capacity-used)break;
  memcpy(out+used,p,bytes);used+=bytes;p+=bytes;
 }
 out[used]=0;return used!=0;
}
static void tab_close_click(GtkWidget *w,gpointer data);
static void update_tab(Tab *t){
 const char *title=t->view?wk.title(t->view):NULL;
 const char *names[]={"","reble.net","reble.4200","reblebro4200.net"};
 char normalized[sizeof t->remembered_title];if(display_title(title,normalized,sizeof normalized)&&strcmp(normalized,t->remembered_title))g_strlcpy(t->remembered_title,normalized,sizeof t->remembered_title);
 const char *label=t->alias&&same_public_origin(t->url)?names[t->alias]:*t->remembered_title?t->remembered_title:same_public_origin(t->url)?"Project Observatory":*t->url?t->url:"New tab";
 label_if_changed(t->label,label);
#ifndef TEST_GTK_ABI
 if(t->worker_title)label_if_changed(t->worker_title,label);
#endif
 label_if_changed(t->indicator,t->view&&wk.audio(t->view)?"♪":t->pinned?"◆":t->dormant?"◐":t->view?(t->software?"S":t->intent==AETHER_MEDIA?"M":"●"):t->intent==AETHER_AUTO_TEXT?"A":"✧");
 name_if_changed(t->indicator,t->dormant?"tab-dormant":t->view?"tab-live":"tab-blank");
 tooltip_if_changed(t->tab_box,*t->url?t->url:label);
 char policy_tip[160];snprintf(policy_tip,sizeof policy_tip,"%s | effective setting: %s%s",t->intent==AETHER_AUTO_TEXT?"Calibrated text intent":t->intent==AETHER_EXPLICIT_TEXT?"Explicit text":t->intent==AETHER_MEDIA?"Media (system compositor)":t->site_software?"ChatGPT software optimization":"General",*t->effective?t->effective:"not initialized",t->software?"; video may stall":"");tooltip_if_changed(t->indicator,policy_tip);
}
static void connection_status(Tab *t){
 const char *label="STANDBY",*style="signal-idle";
 if(t->failed){label=t->failed==2?"TLS REJECTED":"LOAD FAILED";style="signal-danger";}
 else if(t->view&&!strncasecmp(t->url,"http://",7)){label="HTTP";style="signal-warning";}
 else if(t->view&&wk.loading(t->view)){label="CONNECTING";}
 else if(t->view&&!strncasecmp(t->url,"https://",8)){label="HTTPS";style="signal-https";}
 else if(t->dormant){label="SUSPENDED";}
 if(signal_badge){label_if_changed(signal_badge,label);name_if_changed(signal_badge,style);}
 if(t->failed){say(t->failed==2?"TLS certificate rejected. No exception allowed.":"Page load failed or cancelled. Retry explicitly.");return;}
 if(t->view && !strncasecmp(t->url,"http://",7)){say("HTTP | Unencrypted connection. Do not enter sensitive information.");return;}
 if(t->view && wk.loading(t->view)){say("Loading… | Connection not yet verified");return;}
 if(t->alias&&same_public_origin(t->url)){const char *names[]={"","reble.net","reble.4200","reblebro4200.net"};char b[256];snprintf(b,sizeof b,"Custom name: %s | actual HTTPS destination shown above",names[t->alias]);say(b);}
 else if(t->dormant)say("Suspended tab. Restore to reload; no live view.");
 else if(t->view)say("Web view ready. Address above is the actual destination.");
 else say("Ready to explore");
}
static void cancel_tab_info(Tab *t);
static void refresh(Tab *t){
 if(!t)return;
 /* This already publishes title and, for the active tab, history controls.
  * Don't run a queued metadata callback for the same state afterward. */
 cancel_tab_info(t);
 update_tab(t);
 if(active()!=t)return;
 sensitive_if_changed(back_button,t->view&&wk.can_back(t->view));sensitive_if_changed(forward_button,t->view&&wk.can_forward(t->view));sensitive_if_changed(reload_button,t->view!=NULL);sensitive_if_changed(sleep_button,t->view!=NULL);
 entry_if_changed(address,t->url);
 connection_status(t);
}
static void uri_changed(GObject *o,GParamSpec *p,gpointer data){(void)o;(void)p;Tab *t=data;if(!t->view)return;
 const char *u=wk.uri(t->view);char next[URL_MAX]="";
 if(u&&valid_web_url(u))g_strlcpy(next,u,sizeof next);
 int alias=same_public_origin(next)?t->alias:0;
 gboolean changed=strcmp(t->url,next)!=0||t->alias!=alias;
 /* Always update the authoritative origin immediately; duplicate notifications
  * don't need to copy the URL, rebuild tab metadata or queue disk work. */
 if(changed){g_strlcpy(t->url,next,sizeof t->url);t->alias=alias;refresh(t);schedule_session_save();}
 else if(active()==t)connection_status(t);
}
/* Title/history notifications are not security or origin changes. Coalesce one
 * pending idle update per tab; URI, TLS, audio, load and switch paths stay immediate. */
static gboolean flush_tab_info(gpointer data){Tab *t=data;t->info_idle=0;if(scheduler_report)info_flushes++;update_tab(t);if(active()==t&&t->view){sensitive_if_changed(back_button,wk.can_back(t->view));sensitive_if_changed(forward_button,wk.can_forward(t->view));}return G_SOURCE_REMOVE;}
static void cancel_tab_info(Tab *t){if(t->info_idle){g_source_remove(t->info_idle);t->info_idle=0;if(scheduler_report)info_cancelled++;}}
static unsigned metadata_delay(gboolean foreground){
 return (unsigned)(foreground?browser_prefs[P_METADATA_MS]:MAX(browser_prefs[P_METADATA_MS],browser_prefs[P_BACKGROUND_MS]));
}
static void info_changed(GObject *o,GParamSpec *p,gpointer data){
 (void)o;(void)p;Tab *t=data;if(scheduler_report)info_events++;if(t->info_idle){if(scheduler_report)info_coalesced++;return;}
 gboolean foreground=active()==t;unsigned delay=metadata_delay(foreground);
 int priority=foreground?G_PRIORITY_DEFAULT_IDLE:G_PRIORITY_LOW;
 t->info_idle=delay?g_timeout_add_full(priority,delay,flush_tab_info,t,NULL):g_idle_add_full(priority,flush_tab_info,t,NULL);
}
static void audio_changed(GObject *v,GParamSpec *p,gpointer data){(void)p;Tab *t=data;if(t->view!=(GtkWidget*)v)return;update_tab(t);if(!wk.audio(v))return;t->media_observed=1;if(t->software&&active()==t)say("Audio observed in text mode. Open media in a default tab; this live view was not changed.");}
static gboolean load_failed(void *v,int event,const char *uri,void *error,gpointer data){(void)v;(void)uri;Tab *t=data;if(renderer_report&&error){const GError *e=error;fprintf(stderr,"AETHER_LOAD_FAILURE stage=%d domain=%s code=%d\n",event,g_quark_to_string(e->domain),e->code);}if(!t->failed)t->failed=1;t->alias=0;update_tab(t);if(active()==t)connection_status(t);return FALSE;}
static gboolean tls_failed(void *v,const char *uri,void *certificate,unsigned flags,gpointer data){(void)v;(void)uri;(void)certificate;(void)flags;Tab *t=data;t->failed=2;t->alias=0;update_tab(t);if(active()==t)connection_status(t);return FALSE;}
/* Read only numeric performance timings in a separate script world.
 * Bounded 8-second rAF samples, explicitly enabled by --perf-trace.
 * Do not read DOM text, URLs, resource names, forms or storage. */
static guint perf_page_source;
static gboolean perf_eval_pending;
static void perf_page_result(GObject *view,GAsyncResult *result,gpointer unused){
 (void)unused;perf_eval_pending=FALSE;GError *error=NULL;void *value=wk.evaluate_finish(view,result,&error);
 if(value&&!error){
  char *(*to_string)(void *)=dlsym(wk.handle,"jsc_value_to_string");
  char *str=to_string?to_string(value):NULL;
  double a[12];int n=0;
  if(str&&strlen(str)<512&&sscanf(str,"%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %n",&a[0],&a[1],&a[2],&a[3],&a[4],&a[5],&a[6],&a[7],&a[8],&a[9],&a[10],&a[11],&n)==12&&str[n]==0){
   gboolean valid=TRUE;for(int i=0;i<12;i++)if(!(a[i]>=0&&a[i]<1000000000.))valid=FALSE;
   if(valid)fprintf(stderr,"AETHER_PAGE ms=%.3f dns_ms=%.3f connect_ms=%.3f ttfb_ms=%.3f dom_ms=%.3f load_ms=%.3f sample_ms=%.3f frames=%.0f p95_ms=%.3f max_ms=%.3f slow_frames=%.0f long_tasks=%.0f hidden=%.0f\n",(g_get_monotonic_time()-perf_origin)/1000.,a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8],a[9],a[10],a[11]);
  }
  g_free(str);
 }
 if(value)g_object_unref(value);
 g_clear_error(&error);
}
static gboolean perf_page_sample(gpointer unused){
 (void)unused;Tab *t=active();if(!perf_trace||perf_eval_pending||!t||!t->view)return G_SOURCE_CONTINUE;
 const char *url=wk.uri(t->view);
 if(!url||(!g_str_has_prefix(url,"https://chatgpt.com/")&&strcmp(url,"https://chatgpt.com")))return G_SOURCE_CONTINUE;
 const char *script=
 "(()=>{const p=performance,n=p.getEntriesByType('navigation')[0],old=globalThis.__aetherPerf;"
 "if(document.hidden){if(old&&!old.done)old.stop(true);return '';}"
 "const ds=(a,b)=>Math.max(0,(a||0)-(b||0));let out='';"
 "if(old&&old.done&&!old.hidden&&n){const f=old.frames.slice().sort((a,b)=>a-b);out=[ds(n.domainLookupEnd,n.domainLookupStart),ds(n.connectEnd,n.connectStart),ds(n.responseStart,n.requestStart),n.domContentLoadedEventEnd||0,n.loadEventEnd||0,old.elapsed,f.length,f[Math.max(0,Math.ceil(f.length*.95)-1)]||0,f[f.length-1]||0,f.filter(x=>x>50).length,old.longTasks,0].join(' ');}"
 "if(!old||old.done){const s={frames:[],done:false,elapsed:0,longTasks:0,hidden:false};globalThis.__aetherPerf=s;"
 "let observer=null,frameId=0,timer=0;"
 "try{observer=new PerformanceObserver(list=>{s.longTasks+=list.getEntries().length});observer.observe({entryTypes:['longtask']})}catch(e){}"
 "const start=p.now();let last=start;"
 "function visibility(){if(document.hidden)stop(true)}"
 "function stop(hidden){if(s.done)return;s.done=true;s.hidden=hidden;s.elapsed=p.now()-start;"
 "if(frameId)cancelAnimationFrame(frameId);if(timer)clearTimeout(timer);if(observer)observer.disconnect();document.removeEventListener('visibilitychange',visibility)}"
 "s.stop=stop;document.addEventListener('visibilitychange',visibility);"
 "function frame(t){frameId=0;if(s.done)return;if(document.hidden){stop(true);return}"
 "s.frames.push(Math.max(0,t-last));last=t;if(t-start>=8000||s.frames.length>=2400)stop(false);else frameId=requestAnimationFrame(frame)}"
 "frameId=requestAnimationFrame(frame);timer=setTimeout(()=>stop(document.hidden),8500)}return out})()";
 perf_eval_pending=TRUE;wk.evaluate(t->view,script,-1,"AetherPerformanceDiagnostics",NULL,NULL,perf_page_result,NULL);
 return G_SOURCE_CONTINUE;
}
static void load_changed(void *v,int event,gpointer data){Tab *t=data;if(event==0){t->failed=0;t->fleet_fresh_used=0;t->navigation_serial++;}else if(event==3){t->load_finish_serial++;g_object_set_data(G_OBJECT(v),"aether-fleet-load-pending",NULL);}
 if(active()==t){if(perf_trace&&event>=0&&event<=3){const char *stages[]={"load_started","load_redirected","load_committed","load_finished"};perf_mark(stages[event]);}connection_status(t);}
}
static gboolean decide_policy(void *v,void *decision,int type,gpointer data){
 (void)v;(void)data;
 /* WebKit 4.1: navigation=0, new window=1, response=2. Leave response handling to WebKit. */
 if(type==2)return FALSE;
 if(type==0||type==1){void *a=wk.action(decision);void *r=a?wk.request(a):NULL;const char *u=r?wk.request_uri(r):NULL;Tab *t=data;
  if(u&&(navigation_allowed(u)||((type==1||(t&&t->popup))&&!strcmp(u,"about:blank")))&&(type==0||(a&&wk.user_gesture(a))))return FALSE;}
 Tab *t=data;if(t){if(type==1)t->blocked_popups++;else t->blocked_navigation++;}
 if(renderer_report)fprintf(stderr,"AETHER_NAV_BLOCK type=%d\n",type);
 wk.ignore(decision);return TRUE;
}
static gboolean permission_request(void *v,void *request,gpointer data){(void)v;(void)data;wk.deny_permission(request);return TRUE;}
static void *create_popup(void *view,void *action,gpointer data);
static void popup_ready(void *view,gpointer data);
static void popup_close(void *view,gpointer data);
static int wake(Tab *t);
static void restore_click(GtkWidget *w,gpointer data){(void)w;
#ifndef TEST_GTK_ABI
 worker_select(data);
#endif
 wake(data);
}
static void navigate(GtkWidget *w,gpointer d);
static void open_observatory(GtkWidget *w,gpointer data){(void)w;Tab *t=data;if(active()!=t)return;gtk_entry_set_text(GTK_ENTRY(address),"reble.net");navigate(NULL,NULL);}
static void open_chatgpt(GtkWidget *w,gpointer data){(void)w;Tab *t=data;
#ifndef TEST_GTK_ABI
 worker_select(t);
#endif
 if(active()!=t){return;}
 gtk_entry_set_text(GTK_ENTRY(address),"https://chatgpt.com/");
 navigate(NULL,NULL);
}
static GtkWidget *home_label(GtkWidget *box,const char *value,const char *style){GtkWidget *l=gtk_label_new(value);gtk_widget_set_name(l,style);gtk_label_set_xalign(GTK_LABEL(l),0);gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);gtk_box_pack_start(GTK_BOX(box),l,FALSE,FALSE,0);return l;}
#ifndef TEST_GTK_ABI
#include "celestial.h"
static cairo_surface_t *celestial_scene;
static int preview_scene;
static char preview_base[8]="#050912",preview_accent[8]="#766299";
static void scene_color(cairo_t *cr,const char *hex,double alpha){GdkRGBA c;gdk_rgba_parse(&c,hex);cairo_set_source_rgba(cr,c.red,c.green,c.blue,alpha);}
static gboolean draw_celestial_background(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)data;
 if(preview_scene){
  double wpx=gtk_widget_get_allocated_width(w),hpx=gtk_widget_get_allocated_height(w);
  scene_color(cr,preview_base,1);cairo_paint(cr);
  if(preview_scene>=2){
   GdkRGBA accent;gdk_rgba_parse(&accent,preview_accent);
   cairo_pattern_t *p=cairo_pattern_create_radial(wpx*.7,hpx*.25,0,wpx*.7,hpx*.25,MAX(wpx,hpx)*.85);
   cairo_pattern_add_color_stop_rgba(p,0,accent.red,accent.green,accent.blue,.24);cairo_pattern_add_color_stop_rgba(p,1,accent.red,accent.green,accent.blue,0);cairo_set_source(cr,p);cairo_paint(cr);cairo_pattern_destroy(p);
   scene_color(cr,preview_accent,.28);cairo_set_line_width(cr,1);
   if(preview_scene==2){for(int j=0;j<48;j++){double x=(j*157%997)*wpx/997,y=(j*263%991)*hpx/991;cairo_arc(cr,x,y,j%7==0?1.4:.6,0,6.2831853);cairo_fill(cr);}}
   else{for(int j=-4;j<18;j++){cairo_move_to(cr,j*wpx/12,0);cairo_line_to(cr,(j+5)*wpx/12,hpx);}cairo_stroke(cr);}
  }
  return FALSE;
 }
 if(!celestial_scene)celestial_scene=make_celestial_scene();
 if(!celestial_scene)return FALSE;
 double width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w);
 double sx=width/1280.0,sy=height/720.0,scale=sx>sy?sx:sy;
 if(scale<=0)return FALSE;
 cairo_save(cr);cairo_translate(cr,(width-1280*scale)/2,(height-720*scale)/2);cairo_scale(cr,scale,scale);
 cairo_set_source_surface(cr,celestial_scene,0,0);cairo_paint(cr);cairo_restore(cr);
 return FALSE;
}
typedef struct {cairo_surface_t *surface;int width,height,scale;} OrbCache;
/* Artwork is static and identical for every start page. One bounded cache
 * per browser, not one retained image surface for every visited tab. */
static OrbCache shared_orb;
static unsigned long orb_renders;
static void orb_cache_clear(void){if(shared_orb.surface)cairo_surface_destroy(shared_orb.surface);memset(&shared_orb,0,sizeof shared_orb);}
static cairo_surface_t *orb_surface(int width,int height,int scale){
 if(width<=0||height<=0||scale<=0||width>1024/scale||height>1024/scale)return NULL;
 OrbCache *cache=&shared_orb;
 if(!cache->surface||cache->width!=width||cache->height!=height||cache->scale!=scale){
   orb_cache_clear();cache->width=width;cache->height=height;cache->scale=scale;
   cache->surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,width*scale,height*scale);
   if(cairo_surface_status(cache->surface)!=CAIRO_STATUS_SUCCESS){orb_cache_clear();return NULL;}
   cairo_surface_set_device_scale(cache->surface,scale,scale);
   cairo_t *render=cairo_create(cache->surface);paint_celestial_orb(render,width,height);cairo_destroy(render);orb_renders++;
 }
 return cache->surface;
}
static gboolean draw_core(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)data;
 int width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w),scale=gtk_widget_get_scale_factor(w);
 if(width<=0||height<=0||scale<=0)return FALSE;
 cairo_surface_t *surface=orb_surface(width,height,scale);
 if(!surface){paint_celestial_orb(cr,width,height);return FALSE;}
 cairo_save(cr);cairo_set_source_surface(cr,surface,0,0);cairo_paint(cr);cairo_restore(cr);return FALSE;
}
#endif
static unsigned long home_builds=0, direct_launches=0;
#ifndef TEST_GTK_ABI
#define WORKER_LITE_LOAD_LIMIT 6u
static gboolean worker_lite_room(void){
 return !worker_grid||!worker_lite||live_views<WORKER_LITE_LOAD_LIMIT;
}
static void worker_apply_visibility(Tab *t){
 if(!t||!t->worker_body||!t->worker_cover)return;
 gboolean hide=t->view&&worker_lite&&!t->worker_fleet_visible&&t!=worker_active;
 if(t->view){
  gtk_widget_set_no_show_all(t->view,hide);
  gtk_widget_set_visible(t->view,!hide);
 }
 gtk_widget_set_visible(t->worker_cover,hide);
}
#endif
static GtkWidget *tab_content(Tab *t){return t->worker_body?t->worker_body:t->page;}
static void home(Tab *t){
 if(t->view||t->placeholder)return;
 t->defer_home=0;
 if(scheduler_report)home_builds++;
#ifndef TEST_GTK_ABI
 if(t->worker_body){
  GtkWidget *panel=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
  t->placeholder=panel;
  GtkWidget *open=gtk_button_new_with_label(t->dormant?"Resume tab":"Open ChatGPT");
  gtk_widget_set_halign(open,GTK_ALIGN_CENTER);gtk_widget_set_valign(open,GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(panel),open,TRUE,FALSE,0);
  g_signal_connect(open,"clicked",t->dormant?G_CALLBACK(restore_click):G_CALLBACK(open_chatgpt),t);
  gtk_box_pack_start(GTK_BOX(t->worker_body),panel,TRUE,TRUE,0);gtk_widget_show_all(panel);return;
 }
#endif
 GtkWidget *b=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);t->placeholder=b;gtk_widget_set_name(b,"workspace");
 if(!t->dormant&&browser_prefs[P_BLANK]){gtk_box_pack_start(GTK_BOX(t->page),b,TRUE,TRUE,0);gtk_widget_show_all(b);return;}
 if(t->dormant){GtkWidget *panel=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);gtk_widget_set_name(panel,"dormant-panel");gtk_widget_set_halign(panel,GTK_ALIGN_CENTER);gtk_widget_set_valign(panel,GTK_ALIGN_CENTER);gtk_box_pack_start(GTK_BOX(b),panel,TRUE,TRUE,0);home_label(panel,"◐  SUSPENDED TAB","kicker");home_label(panel,"Resting in orbit.","hero");home_label(panel,"Renderer released. Return when you need it.","home-copy");GtkWidget *restore=gtk_button_new_with_label("Resume tab  ↗");gtk_box_pack_start(GTK_BOX(panel),restore,FALSE,FALSE,4);g_signal_connect(restore,"clicked",G_CALLBACK(restore_click),t);}
 else {
 GtkWidget *panel=gtk_box_new(GTK_ORIENTATION_VERTICAL,16);gtk_widget_set_name(panel,"home-panel");gtk_widget_set_halign(panel,GTK_ALIGN_CENTER);gtk_widget_set_valign(panel,GTK_ALIGN_CENTER);
 #ifdef TEST_GTK_ABI
 gtk_box_pack_start(GTK_BOX(b),panel,TRUE,TRUE,0);
 #else
 GtkWidget *overlay=gtk_overlay_new();GtkWidget *sky=gtk_drawing_area_new();
 gtk_widget_set_name(sky,"celestial-scene");g_signal_connect(sky,"draw",G_CALLBACK(draw_celestial_background),NULL);
 gtk_container_add(GTK_CONTAINER(overlay),sky);gtk_overlay_add_overlay(GTK_OVERLAY(overlay),panel);
 gtk_box_pack_start(GTK_BOX(b),overlay,TRUE,TRUE,0);
 #endif
 GtkWidget *brand=home_label(panel,"✧   A E T H E R","kicker");gtk_widget_set_name(brand,"home-brand");
 GtkWidget *hero=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,28);gtk_box_pack_start(GTK_BOX(panel),hero,FALSE,FALSE,0);
 GtkWidget *copy=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);gtk_box_pack_start(GTK_BOX(hero),copy,TRUE,TRUE,0);home_label(copy,private_mode?"PRIVATE SESSION":"YOUR CORNER OF THE UNIVERSE","kicker");home_label(copy,"Beyond\nthe horizon.","hero");home_label(copy,"The web, at your fingertips.","home-copy");
 #ifdef TEST_GTK_ABI
 GtkWidget *orb=gtk_label_new("✧");gtk_widget_set_name(orb,"home-orb");
 #else
 GtkWidget *orb=gtk_drawing_area_new();gtk_widget_set_name(orb,"core-display");g_signal_connect(orb,"draw",G_CALLBACK(draw_core),NULL);
 #endif
 gtk_widget_set_size_request(orb,286,286);gtk_widget_set_valign(orb,GTK_ALIGN_CENTER);gtk_box_pack_start(GTK_BOX(hero),orb,FALSE,FALSE,0);
#ifndef TEST_GTK_ABI
 gtk_widget_set_no_show_all(orb,preview_scene!=0);gtk_widget_set_visible(orb,preview_scene==0);
#endif
 GtkWidget *links=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10);gtk_box_pack_start(GTK_BOX(panel),links,FALSE,FALSE,0);GtkWidget *visit=gtk_button_new_with_label("✧   reble.net   ↗");gtk_widget_set_name(visit,"primary-link");gtk_widget_set_tooltip_text(visit,"Open Project Observatory through its verified HTTPS destination");g_signal_connect(visit,"clicked",G_CALLBACK(open_observatory),t);gtk_box_pack_start(GTK_BOX(links),visit,TRUE,TRUE,0);
 GtkWidget *chatgpt=gtk_button_new_with_label("✦  ChatGPT  ↗");gtk_widget_set_name(chatgpt,"chatgpt-link");gtk_widget_set_tooltip_text(chatgpt,"Open https://chatgpt.com/ in this tab");g_signal_connect(chatgpt,"clicked",G_CALLBACK(open_chatgpt),t);gtk_box_pack_start(GTK_BOX(links),chatgpt,TRUE,TRUE,0);
 
 home_label(panel,"Ctrl+L  Navigate      ·      Ctrl+T  New tab","workspace-footer");
 }
 gtk_box_pack_start(GTK_BOX(t->page),b,TRUE,TRUE,0);gtk_widget_show_all(b);
#ifndef TEST_GTK_ABI
 resize_apply_all();
#endif
}
static gboolean image_key(GtkWidget *view,GdkEventKey *event,gpointer data);
#ifndef TEST_GTK_ABI
static gboolean worker_view_focus(GtkWidget *w,GdkEvent *event,gpointer data){
 Tab *t=data;if(!worker_grid||!t->worker_body)return FALSE;
 worker_select(t);
 if(event&&event->type==GDK_BUTTON_PRESS&&!gtk_widget_has_focus(w))gtk_widget_grab_focus(w);
 if(renderer_report&&event){
  for(int i=0;i<WORKER_CAPACITY;i++)if(worker_tabs[i]==t)
   fprintf(stderr,"AETHER_WORKER_EVENT slot=%d type=%d focused=%d\n",i+1,event->type,gtk_widget_has_focus(w));
 }
 return FALSE;
}
#endif
/* Compact only the grid view; restore each tab's own zoom on exit. */
static void worker_compact_zoom(Tab *t){
 if(!t->view||!t->worker_body)return;
 t->worker_saved_zoom=wk.zoom_get(t->view);
 wk.zoom_set(t->view,MAX(.5,t->worker_saved_zoom*.82));
}
static void attach_view(Tab *t,GtkWidget *v){
 if(t->placeholder){gtk_widget_destroy(t->placeholder);t->placeholder=NULL;}
 t->view=v;t->defer_home=0;live_views++;t->dormant=0;gtk_box_pack_start(GTK_BOX(tab_content(t)),v,TRUE,TRUE,0);
 wk.zoom_set(v,browser_prefs[P_ZOOM]/100.0);
 worker_compact_zoom(t);
 g_signal_connect(v,"key-press-event",G_CALLBACK(image_key),t);
#ifndef TEST_GTK_ABI
 g_signal_connect(v,"focus-in-event",G_CALLBACK(worker_view_focus),t);
 g_signal_connect(v,"button-press-event",G_CALLBACK(worker_view_focus),t);
#endif
 g_signal_connect(v,"notify::uri",G_CALLBACK(uri_changed),t);g_signal_connect(v,"notify::title",G_CALLBACK(info_changed),t);g_signal_connect(v,"notify::can-go-back",G_CALLBACK(info_changed),t);g_signal_connect(v,"notify::can-go-forward",G_CALLBACK(info_changed),t);g_signal_connect(v,"load-failed",G_CALLBACK(load_failed),t);g_signal_connect(v,"create",G_CALLBACK(create_popup),t);g_signal_connect(v,"decide-policy",G_CALLBACK(decide_policy),t);g_signal_connect(v,"permission-request",G_CALLBACK(permission_request),t);g_signal_connect(v,"load-failed-with-tls-errors",G_CALLBACK(tls_failed),t);g_signal_connect(v,"load-changed",G_CALLBACK(load_changed),t);if(g_object_class_find_property(G_OBJECT_GET_CLASS(v),"is-playing-audio"))g_signal_connect(v,"notify::is-playing-audio",G_CALLBACK(audio_changed),t);
}
/* Opt-in user stylesheet, not a change to WebKit security policy. Dynamic
 * lookup preserves the existing runtime-only WebKit dependency. */
static gboolean apply_page_effects(GtkWidget *view,int mode){
 if(!mode)return TRUE;
 void *(*manager)(void *)=dlsym(wk.handle,"webkit_web_view_get_user_content_manager");
 void *(*create)(const char *,int,int,const char *const *,const char *const *)=dlsym(wk.handle,"webkit_user_style_sheet_new");
 void (*add)(void *,void *)=dlsym(wk.handle,"webkit_user_content_manager_add_style_sheet");
 void (*release)(void *)=dlsym(wk.handle,"webkit_user_style_sheet_unref");
 if(!manager||!create||!add||!release)return FALSE;
 void *m=manager(view);if(!m)return FALSE;
 const char *css=mode==1?
 "*{backdrop-filter:none!important;-webkit-backdrop-filter:none!important}":
 "*,*::before,*::after{backdrop-filter:none!important;-webkit-backdrop-filter:none!important;animation-duration:0.001s!important;animation-iteration-count:1!important;transition-duration:0.001s!important;scroll-behavior:auto!important}";
 /* All frames, user style level. No script, remote resource or permission. */
 void *sheet=create(css,0,0,NULL,NULL);if(!sheet)return FALSE;
 add(m,sheet);release(sheet);return TRUE;
}
static int wake(Tab *t){
 if(t->view)return 1;
#ifndef TEST_GTK_ABI
 if(t->worker_body&&!worker_lite_room()){
  say("Fleet Lite: six live tabs are already open. Return to Tabs to suspend an idle tab, or turn Lite off.");
  return 0;
 }
#endif
 if(!renderer_budget_available()){renderer_budget_notice();return 0;}
 if(!engine())return 0;
 perf_mark("view_begin");GtkWidget *v=wk.view_new(wk.ctx);perf_mark("view_created");if(!v){say("Could not create renderer.");return 0;}
 void *settings=wk.settings(v);if(!settings){g_object_unref(g_object_ref_sink(v));say("Cannot configure renderer safely.");return 0;}
 /* Identify the actual browser, retaining WebKit\'s standard engine identity. No impersonation or provider-specific overrides. */
 void (*identity)(void *,const char *,const char *)=dlsym(wk.handle,"webkit_settings_set_user_agent_with_application_details");
 if(identity)identity(settings,"Aether","0.3.38");
 wk.audit(settings,FALSE);wk.autoplay(settings,TRUE);
 g_object_set(G_OBJECT(settings),"auto-load-images",!!browser_prefs[P_IMAGES],"enable-javascript",!!browser_prefs[P_JS],"default-font-size",(guint)browser_prefs[P_FONT_SIZE],"minimum-font-size",(guint)browser_prefs[P_MIN_FONT],NULL);
 /* Resolve policy only before a new WebKit view navigates. Never mutate a live view. */
 GParamSpec *accel=g_object_class_find_property(G_OBJECT_GET_CLASS(settings),"hardware-acceleration-policy");
 int supported=accel&&G_IS_PARAM_SPEC_ENUM(accel);
 GEnumClass *accel_enum=supported?G_ENUM_CLASS(g_type_class_ref(G_PARAM_SPEC_VALUE_TYPE(accel))):NULL;
 GEnumValue *never=accel_enum?g_enum_get_value_by_nick(accel_enum,"never"):NULL;
 GEnumValue *always=accel_enum?g_enum_get_value_by_nick(accel_enum,"always"):NULL;
 t->software=aether_policy((enum AetherIntent)t->intent,calibrated_text,t->media_observed,never!=NULL)==AETHER_SOFTWARE;
 if(t->intent==AETHER_EXPLICIT_TEXT&&!never){if(accel_enum)g_type_class_unref(accel_enum);g_object_unref(g_object_ref_sink(v));say("Software policy unavailable");return 0;}
 /* Explicit text/media intent takes priority over the global preference.
  * No software or forced-GPU changes are made to existing live views. */
 gboolean forced_software=browser_prefs[P_ACCEL]==2&&t->intent==AETHER_GENERAL&&never;
 gboolean forced_gpu=browser_prefs[P_ACCEL]==1&&t->intent==AETHER_GENERAL&&always;
 t->site_software=aether_site_software((enum AetherIntent)t->intent,browser_prefs[P_CHATGPT_FAST],browser_prefs[P_ACCEL],perf_single&&!perf_site_policy,never!=NULL,t->url);
 if(forced_software||t->site_software)t->software=1;
 if(t->software)g_object_set(G_OBJECT(settings),"hardware-acceleration-policy",never->value,NULL);
 else if(forced_gpu)g_object_set(G_OBJECT(settings),"hardware-acceleration-policy",always->value,NULL);
 if(browser_prefs[P_ACCEL]&&t->intent==AETHER_GENERAL&&!forced_gpu&&!forced_software)fprintf(stderr,"Aether: selected compositor policy unavailable; using system default\n");
 int actual=-1;
 if(supported)g_object_get(G_OBJECT(settings),"hardware-acceleration-policy",&actual,NULL);
 GEnumValue *actual_value=accel_enum?g_enum_get_value(accel_enum,actual):NULL;
 snprintf(t->effective,sizeof t->effective,"%s",actual_value?actual_value->value_nick:"unknown");
 if(t->software&&actual!=never->value){
   if(accel_enum)g_type_class_unref(accel_enum);
   g_object_unref(g_object_ref_sink(v));say("Requested compositor could not be verified");return 0;
 }
 if(forced_gpu&&actual!=always->value)fprintf(stderr,"Aether: GPU policy not confirmed; effective compositor: %s\n",t->effective);
 if(accel_enum)g_type_class_unref(accel_enum);
 g_object_set(G_OBJECT(settings),"enable-page-cache",!!browser_prefs[P_PAGE_CACHE],"enable-smooth-scrolling",!!browser_prefs[P_SMOOTH_SCROLL],NULL);
 if(renderer_report){
   unsigned (*major)(void)=dlsym(wk.handle,"webkit_get_major_version");
   unsigned (*minor)(void)=dlsym(wk.handle,"webkit_get_minor_version");
   unsigned (*micro)(void)=dlsym(wk.handle,"webkit_get_micro_version");
   fprintf(stderr,"AETHER_RENDER intent=%d calibrated=%d selected=%s effective=%s engine=%u.%u.%u decoder=unknown gpu_work=unknown\n",t->intent,calibrated_text,t->software?"software":"default",t->effective,major?major():0,minor?minor():0,micro?micro():0);
 }
 /* All properties are from WebKitGTK 4.1; preserve web origin isolation. */
 g_object_set(G_OBJECT(settings),"disable-web-security",FALSE,"allow-file-access-from-file-urls",FALSE,
   "allow-universal-access-from-file-urls",FALSE,"javascript-can-access-clipboard",FALSE,
   "javascript-can-open-windows-automatically",FALSE,"enable-fullscreen",FALSE,
   "enable-developer-extras",FALSE,"enable-dns-prefetching",FALSE,
   "enable-webrtc",FALSE,"enable-media-stream",FALSE,
   "enable-write-console-messages-to-stdout",FALSE,NULL);
 /* No WebRTC peer connections or media capture in either browsing mode.
    In private mode also reduce GPU fingerprinting via WebGL. */
 if(private_mode||!browser_prefs[P_WEBGL])g_object_set(G_OBJECT(settings),"enable-webgl",FALSE,NULL);
 gboolean rtc=TRUE,stream=TRUE,webgl=TRUE;
 g_object_get(G_OBJECT(settings),"enable-webrtc",&rtc,"enable-media-stream",&stream,"enable-webgl",&webgl,NULL);
 if(rtc||stream||((private_mode||!browser_prefs[P_WEBGL])&&webgl)){
   g_object_unref(g_object_ref_sink(v));say("Renderer privacy settings could not be verified.");return 0;
 }

 if(perf_trace){
  void *(*get_manager)(void*)=dlsym(wk.handle,"webkit_web_view_get_user_content_manager");
  void *(*make_script)(const char*,int,int,const char*,const char *const*,const char *const*)=dlsym(wk.handle,"webkit_user_script_new_for_world");
  void (*add_script)(void*,void*)=dlsym(wk.handle,"webkit_user_content_manager_add_script");
  void (*unref_script)(void*)=dlsym(wk.handle,"webkit_user_script_unref");
  if(get_manager&&make_script&&add_script&&unref_script){void *m=get_manager(v);void *script=make_script("void 0;",1,0,"AetherPerformanceDiagnostics",NULL,NULL);if(script){if(m)add_script(m,script);unref_script(script);}}
 }
 if(!apply_page_effects(v,browser_prefs[P_PAGE_EFFECTS]))fprintf(stderr,"Aether: optional webpage effects policy unavailable.\n");
 perf_mark("view_configured");attach_view(t,v);
 gtk_widget_show_all(v);
#ifndef TEST_GTK_ABI
 worker_apply_visibility(t);
#endif
 perf_mark("view_attached");
 if(t->session){wk.session_restore(v,t->session);wk.session_unref(t->session);t->session=NULL;void *item=wk.current_item(wk.history(v));if(item)wk.go_item(v,item);else if(*t->url)wk.load(v,t->url);}
 else if(*t->url)wk.load(v,t->url);
 refresh(t);return 1;
}

#ifndef TEST_GTK_ABI
/* One native settings inspector; fixed property schema, no remote CSS or timers. */
typedef struct {int enabled,width,height;} ChromeLayout;
typedef struct {int w,h,pad,radius,font,gap;char bg[8],fg[8],border[8];int margin,border_width,alpha,bold;} ElementStyle;
typedef struct {const char *key,*title,*selector;ElementStyle defaults;} ElementDef;
enum {E_TAB,E_ACTIVE,E_STRIP,E_HEADER,E_NAV,E_ADDR,E_BUTTON,E_BACK,E_FORWARD,E_RELOAD,E_STOP,E_HOME,E_GO,E_NEW,E_CLOSE,E_TOOLS,E_STATUS,E_SETTINGS,E_PANEL,E_LINK,E_CHAT,E_ROOT,E_HERO,E_COPY,E_BRAND,E_FOOTER,E_COUNT};
#define ES(w,h,p,r,f,g,b,t,l) {w,h,p,r,f,g,b,t,l,0,1,100,0}
static const ElementDef element_defs[E_COUNT]={
 {"tabs","Tabs · Normal","#orbit-notebook > header > tabs > tab",ES(132,30,0,7,12,3,"#191528","#ddd5ed","#41334f")},
 {"active","Tabs · Selected","#orbit-notebook > header > tabs > tab:checked",ES(0,0,0,7,12,0,"#392b52","#fff3ff","#b99be8")},
 {"strip","Tabs · Strip","#orbit-notebook > header",ES(0,0,2,0,11,2,"#100e19","#ddd5ed","#49385c")},
 {"header","Window · Title bar","#aether-header",ES(0,26,1,0,12,3,"#100e19","#ebe5f8","#41334f")},
 {"nav","Navigation · Toolbar","#nav-bar",ES(0,0,2,0,12,3,"#100e19","#e8dff8","#41334f")},
 {"address","Navigation · Address","#orbit-address",ES(0,24,3,8,12,0,"#090d18","#f0ecfa","#766299")},
 {"buttons","Tools · Shared buttons","#session-bar button, #aether-header button",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"back","Navigation · Back","#aether-root #aether-back",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"forward","Navigation · Forward","#aether-root #aether-forward",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"reload","Navigation · Reload","#aether-root #aether-reload",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"stop","Navigation · Stop","#aether-root #aether-stop",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"home","Navigation · Home","#aether-root #aether-home",ES(22,22,2,6,12,0,"#211a30","#e8dff8","#49385c")},
 {"go","Navigation · Go","#aether-root #go-button",ES(22,22,2,6,12,0,"#392b52","#f2e8ff","#766299")},
 {"new","Tabs · New button","#aether-root #new-tab",ES(24,24,0,7,16,0,"#211a30","#e8dff8","#49385c")},
 {"close","Tabs · Close button","#aether-root #tab-close",ES(15,15,0,6,12,0,"#191528","#d5c6ee","#41334f")},
 {"tools","Tools · Session toolbar","#session-bar",ES(0,0,2,0,11,3,"#100e19","#e8dff8","#41334f")},
 {"status","Tools · Status text","#status",ES(0,0,1,0,11,0,"#100e19","#aeb9d4","#41334f")},
 {"settings","Window · Settings button","#aether-header #settings-button",ES(22,22,2,6,13,0,"#211a30","#e8dff8","#49385c")},
 {"panel","Start page · Panel","#home-panel, #dormant-panel",ES(0,0,16,12,14,0,"#171329","#ebe5f8","#766299")},
 {"link","Start page · Project button","#aether-root #primary-link",ES(0,26,5,8,12,0,"#392b52","#f4e8ff","#766299")},
 {"chat","Start page · ChatGPT button","#aether-root #chatgpt-link",ES(0,26,5,8,12,0,"#392b52","#f4e8ff","#766299")},
 {"root","Window · Base surface","#aether-root",ES(0,0,0,0,12,0,"#050912","#edf0ff","#050912")},
 {"hero","Start page · Heading","#hero",ES(0,0,0,0,32,0,"#171329","#edf0ff","#171329")},
 {"copy","Start page · Description","#home-copy",ES(0,0,0,0,13,0,"#171329","#aeb9d4","#171329")},
 {"brand","Start page · Brand","#home-brand, #kicker",ES(0,0,0,0,12,0,"#171329","#d5b5ff","#171329")},
 {"footer","Start page · Footer","#workspace-footer",ES(0,0,0,0,11,0,"#171329","#a8a3c7","#171329")}
};
#undef ES
#define APPEARANCE_SLOTS 3
typedef struct {int used;char name[97];ChromeLayout tab;ElementStyle style[E_COUNT];int tools,position,titles,closes,count,adaptive,min_tab,close_mode;int visibility[11];} AppearanceSlot;
typedef struct {char key[80];int w,h;} ResizeRule;
typedef struct {ChromeLayout tab;ElementStyle style[E_COUNT];ResizeRule sizes[160];int tools,position,titles,closes,count;int adaptive,min_tab,close_mode,startup,autosave,save_delay,new_position,render_mode;int prefs[P_COUNT];char download_dir[PATH_MAX];AppearanceSlot slots[APPEARANCE_SLOTS];} SettingsState;
static const int appearance_pref_ids[]={P_BACK,P_FORWARD,P_STOP,P_HOME,P_GO,P_SUBTITLE,P_TAB_MENU,P_PIN_WIDTH,P_TITLE_THRESHOLD,P_CLOSE_THRESHOLD,P_SCENE};
static SettingsState settings_state;
static ResizeRule *resize_rule(SettingsState *,const char *,gboolean);
static void resize_put(SettingsState *,const char *,int,int);
static gboolean resize_safe_name(const char *);
static GtkWidget *resize_button;
static gboolean resize_active;
/* Runtime session behavior changes only after settings are committed. */
static int committed_autosave=1,committed_save_delay=1200;
static ChromeLayout chrome_layout={1,132,30};
static GtkCssProvider *chrome_provider;
static ElementStyle applied_styles[E_COUNT];static gboolean applied_styles_valid;
static unsigned long chrome_css_builds,chrome_css_skips,chrome_tab_updates,chrome_tab_skips,chrome_tab_passes;
static unsigned chrome_batch_depth;
static int applied_tab_policy[12];static gboolean applied_tab_policy_valid;
static GtkWidget *settings_header,*settings_nav,*settings_tools,*settings_actions,*settings_stop,*settings_home,*settings_go,*settings_tab_menu,*settings_fleet_button;
static GtkWidget *settings_advanced_tools[6],*live_theme_label;
static int effective_tab_width=132;
static int chrome_pinned_count;
static GtkWidget *selected_tab_page;
static char chrome_path[PATH_MAX];
static void plus(GtkWidget*,gpointer);
static void text_plus(GtkWidget*,gpointer);
static void auto_plus(GtkWidget*,gpointer);
static void default_plus(GtkWidget*,gpointer);
static void sleep_tab(GtkWidget*,gpointer);
static void suspend_background(GtkWidget*,gpointer);
static void save_tabs(GtkWidget*,gpointer);
static void load_tabs(GtkWidget*,gpointer);
static void refresh_live_theme(GtkWidget*,gpointer);
static void palette_preference_changed(void);
static void pin_current(GtkWidget*,gpointer);
static void duplicate_current(GtkWidget*,gpointer);
static void reopen_closed(GtkWidget*,gpointer);
static void tab_menu_clicked(GtkWidget*,gpointer);
static void find_tab(GtkWidget*,gpointer);
static const struct {const char *key,*label;int def,lo,hi,page;} pref_defs[P_COUNT]={
 {"search","Search engine for ? queries",0,0,3,0},
 {"zoom","Default page zoom (%)",100,50,300,0},
 {"downloads","Allow downloads (always ask for a new file)",1,0,1,1},
 {"images","Load website images",1,0,1,1},
 {"javascript","Enable website JavaScript",1,0,1,1},
 {"palette","Automatically check for remote palette updates",0,0,1,1},
 {"fullscreen","Launch fullscreen",0,0,1,2},
 {"blank","Use a minimal blank new-tab page",0,0,1,2},
 {"confirm","Confirm closing a live tab",1,0,1,2},
 {"back","Show Back button",1,0,1,3},
 {"forward","Show Forward button",1,0,1,3},
 {"stop","Show Stop button",0,0,1,3},
 {"home","Show Home button",1,0,1,3},
 {"go","Show Go button",0,0,1,3},
 {"focus","Focus address bar on new tab",1,0,1,3},
 {"zoom-step","Keyboard zoom step (%)",10,5,50,0},
 {"font-size","Default website font size",16,8,48,0},
 {"min-font","Minimum website font size",0,0,32,0},
 {"image-paste","Enable Ctrl+Shift+V explicit image paste (Ctrl+V stays native)",1,0,1,1},
 {"select-address","Select address with Ctrl+L",1,0,1,3},
 {"window-width","Startup window width (logical px)",1100,480,7680,2},
 {"window-height","Startup window height (logical px)",720,360,4320,2},
 {"maximized","Launch maximized",0,0,1,2},
 {"subtitle","Show version / renderer subtitle",0,0,1,2},
 {"close-focus","Focus after closing active tab",0,0,2,2},
 {"pinned-width","Pinned tab width (px)",38,24,160,4},
 {"title-threshold","Hide titles below width (px)",80,32,240,4},
 {"close-threshold","Hide close buttons below width (px)",80,32,240,4},
 {"tab-menu","Show tab actions menu button",0,0,1,4},
 {"remember-closed","Remember last 20 closed URLs in memory",1,0,1,4},
 {"tab-shortcuts","Enable Ctrl+Shift+P / D / F tab shortcuts",1,0,1,4},
 {"scene","Start page artwork",0,0,3,5},
 {"acceleration","General tab compositor",0,0,2,6},
 {"cache-model","Resource cache budget (restart required)",0,0,2,6},
 {"page-cache","Keep back/forward pages cached",1,0,1,6},
 {"smooth-scrolling","Animate web-page scrolling",0,0,1,6},
 {"webgl","Allow WebGL graphics in normal tabs",1,0,1,6},
 {"live-limit","Maximum live renderers (0 = unlimited)",0,0,500,6},
 {"metadata-ms","Title/history update interval (ms)",0,0,250,6},
 {"engine-warmup","Prepare WebKit after startup (uses extra idle memory)",0,0,1,6},
 {"background-metadata-ms","Background title/history update interval (ms)",150,0,1000,6},
 {"page-effects","Webpage effects (new views; may change site appearance or behavior)",0,0,2,6},
 {"auto-resume","Automatically resume selected suspended tabs",1,0,1,2},
 {"chatgpt-fast","Optimize ChatGPT with software compositing (new or resumed tabs)",1,0,1,6},
 {"simple-view","I’m just a girl",0,0,1,0}
};
static void commit_browser_prefs(void){
 int previous=browser_prefs[P_PALETTE];
 memcpy(browser_prefs,settings_state.prefs,sizeof browser_prefs);
 g_strlcpy(preferred_download_dir,settings_state.download_dir,sizeof preferred_download_dir);
 if(!browser_prefs[P_REMEMBER_CLOSED]){memset(closed_tab_urls,0,sizeof closed_tab_urls);closed_tab_count=0;}
 if(previous!=browser_prefs[P_PALETTE])palette_preference_changed();
}
static gboolean chrome_valid(ChromeLayout v){
 return (v.enabled==0||v.enabled==1)&&v.width>=32&&v.width<=600&&v.height>=20&&v.height<=160;
}
static SettingsState settings_defaults(void){
 SettingsState v={0};v.tab=(ChromeLayout){1,132,26};v.titles=1;v.closes=1;v.count=0;v.adaptive=1;v.min_tab=48;v.close_mode=1;v.startup=1;v.autosave=1;v.save_delay=1200;
 for(int i=0;i<E_COUNT;i++){v.style[i]=element_defs[i].defaults;if(i>=E_HERO){v.style[i].alpha=0;v.style[i].border_width=0;}}
 for(int i=0;i<P_COUNT;i++)v.prefs[i]=pref_defs[i].def;
 return v;
}
static gboolean valid_hex(const char *s){
 if(!s||strlen(s)!=7||*s!='#')return FALSE;
 for(int i=1;i<7;i++)if(!g_ascii_isxdigit(s[i]))return FALSE;
 return TRUE;
}
static int get_int(GKeyFile *k,const char *group,const char *key,int def,int lo,int hi){
 GError *error=NULL;int n=g_key_file_get_integer(k,group,key,&error);
 if(error){g_error_free(error);return def;}
 return n>=lo&&n<=hi?n:def;
}
static void get_color(GKeyFile *k,const char *group,const char *key,char out[8]){
 char *v=g_key_file_get_string(k,group,key,NULL);
 if(valid_hex(v))g_strlcpy(out,v,8);
 g_free(v);
}
static void read_element_style(GKeyFile *k,const char *g,ElementStyle *e){
 e->w=get_int(k,g,"width",e->w,0,600);e->h=get_int(k,g,"height",e->h,0,160);
 e->pad=get_int(k,g,"padding",e->pad,0,40);e->radius=get_int(k,g,"radius",e->radius,0,80);
 e->font=get_int(k,g,"font",e->font,8,40);e->gap=get_int(k,g,"spacing",e->gap,0,30);
 get_color(k,g,"background",e->bg);get_color(k,g,"foreground",e->fg);get_color(k,g,"border",e->border);
 e->margin=get_int(k,g,"margin",e->margin,0,30);e->border_width=get_int(k,g,"border-width",e->border_width,0,8);e->alpha=get_int(k,g,"background-opacity",e->alpha,0,100);e->bold=get_int(k,g,"bold",e->bold,0,1);
}
static void write_element_style(GKeyFile *k,const char *g,const ElementStyle *e){
 g_key_file_set_integer(k,g,"width",e->w);g_key_file_set_integer(k,g,"height",e->h);g_key_file_set_integer(k,g,"padding",e->pad);g_key_file_set_integer(k,g,"radius",e->radius);g_key_file_set_integer(k,g,"font",e->font);g_key_file_set_integer(k,g,"spacing",e->gap);
 g_key_file_set_string(k,g,"background",e->bg);g_key_file_set_string(k,g,"foreground",e->fg);g_key_file_set_string(k,g,"border",e->border);
 g_key_file_set_integer(k,g,"margin",e->margin);g_key_file_set_integer(k,g,"border-width",e->border_width);g_key_file_set_integer(k,g,"background-opacity",e->alpha);g_key_file_set_integer(k,g,"bold",e->bold);
}
static gboolean profile_name_valid(const char *name){
 if(!name||!*name||strlen(name)>96||!g_utf8_validate(name,-1,NULL)||g_utf8_strlen(name,-1)>24)return FALSE;
 for(const char *p=name;*p;p=g_utf8_next_char(p))if(g_unichar_iscntrl(g_utf8_get_char(p)))return FALSE;
 return TRUE;
}
static void capture_appearance(AppearanceSlot *slot,const SettingsState *v,const char *name){
 memset(slot,0,sizeof *slot);slot->used=1;g_strlcpy(slot->name,name,sizeof slot->name);slot->tab=v->tab;
 memcpy(slot->style,v->style,sizeof slot->style);
 slot->tools=v->tools;slot->position=v->position;slot->titles=v->titles;slot->closes=v->closes;slot->count=v->count;
 slot->adaptive=v->adaptive;slot->min_tab=v->min_tab;slot->close_mode=v->close_mode;
 for(unsigned i=0;i<G_N_ELEMENTS(appearance_pref_ids);i++)slot->visibility[i]=v->prefs[appearance_pref_ids[i]];
}
static void restore_appearance(SettingsState *v,const AppearanceSlot *slot){
 if(!slot->used)return;
 v->tab=slot->tab;memcpy(v->style,slot->style,sizeof v->style);
 v->tools=slot->tools;v->position=slot->position;v->titles=slot->titles;v->closes=slot->closes;v->count=slot->count;
 v->adaptive=slot->adaptive;v->min_tab=slot->min_tab;v->close_mode=slot->close_mode;
 for(unsigned i=0;i<G_N_ELEMENTS(appearance_pref_ids);i++)v->prefs[appearance_pref_ids[i]]=slot->visibility[i];
}
static void read_appearance_slots(GKeyFile *k,SettingsState *v){
 SettingsState defaults=settings_defaults();
 for(int i=0;i<APPEARANCE_SLOTS;i++){
  char g[64];g_snprintf(g,sizeof g,"appearance-%d",i);
  char *name=g_key_file_get_string(k,g,"name",NULL);
  if(!profile_name_valid(name)){g_free(name);continue;}
  AppearanceSlot *p=&v->slots[i];capture_appearance(p,&defaults,name);g_free(name);
  p->tab.enabled=get_int(k,g,"enabled",p->tab.enabled,0,1);p->tab.width=get_int(k,g,"width",p->tab.width,32,600);p->tab.height=get_int(k,g,"height",p->tab.height,20,160);
  p->tools=get_int(k,g,"tools",p->tools,0,1);p->position=get_int(k,g,"position",p->position,0,3);p->titles=get_int(k,g,"titles",p->titles,0,1);p->closes=get_int(k,g,"closes",p->closes,0,1);p->count=get_int(k,g,"count",p->count,0,1);
  p->adaptive=get_int(k,g,"adaptive",p->adaptive,0,1);p->min_tab=get_int(k,g,"minimum",p->min_tab,32,600);p->close_mode=get_int(k,g,"close-mode",p->close_mode,0,2);
  for(unsigned j=0;j<G_N_ELEMENTS(appearance_pref_ids);j++)p->visibility[j]=get_int(k,g,pref_defs[appearance_pref_ids[j]].key,p->visibility[j],pref_defs[appearance_pref_ids[j]].lo,pref_defs[appearance_pref_ids[j]].hi);
  for(int j=0;j<E_COUNT;j++){g_snprintf(g,sizeof g,"appearance-%d-%s",i,element_defs[j].key);read_element_style(k,g,&p->style[j]);}
 }
}
static void write_appearance_slots(GKeyFile *k,const SettingsState *v){
 for(int i=0;i<APPEARANCE_SLOTS;i++){
  const AppearanceSlot *p=&v->slots[i];if(!p->used)continue;
  char g[64];g_snprintf(g,sizeof g,"appearance-%d",i);g_key_file_set_string(k,g,"name",p->name);
  g_key_file_set_integer(k,g,"enabled",p->tab.enabled);g_key_file_set_integer(k,g,"width",p->tab.width);g_key_file_set_integer(k,g,"height",p->tab.height);
  g_key_file_set_integer(k,g,"tools",p->tools);g_key_file_set_integer(k,g,"position",p->position);g_key_file_set_integer(k,g,"titles",p->titles);g_key_file_set_integer(k,g,"closes",p->closes);g_key_file_set_integer(k,g,"count",p->count);
  g_key_file_set_integer(k,g,"adaptive",p->adaptive);g_key_file_set_integer(k,g,"minimum",p->min_tab);g_key_file_set_integer(k,g,"close-mode",p->close_mode);
  for(unsigned j=0;j<G_N_ELEMENTS(appearance_pref_ids);j++)g_key_file_set_integer(k,g,pref_defs[appearance_pref_ids[j]].key,p->visibility[j]);
  for(int j=0;j<E_COUNT;j++){g_snprintf(g,sizeof g,"appearance-%d-%s",i,element_defs[j].key);write_element_style(k,g,&p->style[j]);}
 }
}
/* Portable profiles are a bounded declarative format, not executable CSS. */
static char *encode_appearance(const AppearanceSlot *slot,gsize *size){
 if(!slot->used)return NULL;
 SettingsState data={0};data.slots[0]=*slot;
 GKeyFile *k=g_key_file_new();g_key_file_set_integer(k,"aether-appearance","version",1);
 write_appearance_slots(k,&data);char *out=g_key_file_to_data(k,size,NULL);g_key_file_free(k);return out;
}
static gboolean decode_appearance(const char *data,gsize size,AppearanceSlot *out){
 if(!data||!size||size>65536||memchr(data,0,size)||!g_utf8_validate(data,(gssize)size,NULL))return FALSE;
 GKeyFile *k=g_key_file_new();gboolean ok=FALSE;
 if(g_key_file_load_from_data(k,data,size,G_KEY_FILE_NONE,NULL)&&get_int(k,"aether-appearance","version",0,0,1)==1){
  SettingsState candidate=settings_defaults();read_appearance_slots(k,&candidate);
  if(candidate.slots[0].used){*out=candidate.slots[0];ok=TRUE;}
 }
 g_key_file_free(k);return ok;
}
static gboolean import_appearance(const char *path,AppearanceSlot *out){
 int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if(fd<0)return FALSE;
 struct stat st;gboolean ok=FALSE;
 if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&st.st_size<=65536){
  char *buf=g_malloc((gsize)st.st_size+1);gsize n=0,cap=(gsize)st.st_size+1;
  while(n<cap){ssize_t got=read(fd,buf+n,cap-n);if(got<0&&errno==EINTR)continue;if(got<=0)break;n+=(gsize)got;}
  if(n==(gsize)st.st_size)ok=decode_appearance(buf,n,out);
  g_free(buf);
 }
 close(fd);return ok;
}
static gboolean export_appearance(const char *path,const AppearanceSlot *slot){
 gsize size=0;char *data=encode_appearance(slot,&size);if(!data)return FALSE;
 GFile *file=g_file_new_for_path(path);GFileOutputStream *stream=g_file_create(file,G_FILE_CREATE_PRIVATE,NULL,NULL);
 gboolean ok=FALSE;
 if(stream){gsize written=0;gboolean wrote=g_output_stream_write_all(G_OUTPUT_STREAM(stream),data,size,&written,NULL,NULL);gboolean closed=g_output_stream_close(G_OUTPUT_STREAM(stream),NULL,NULL);ok=wrote&&closed&&written==size;g_object_unref(stream);}
 g_object_unref(file);g_free(data);return ok;
}
static void chrome_load(const char *dir){
 settings_state=settings_defaults();chrome_layout=settings_state.tab;
 if(private_mode||test_mode)return;
 int n=snprintf(chrome_path,sizeof chrome_path,"%s/settings-v2.ini",dir);
 if(n<0||n>=(int)sizeof chrome_path){chrome_path[0]=0;return;}
 int fd=open(chrome_path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
 if(fd<0){
  if(errno==ENOENT){
   char old[PATH_MAX];n=snprintf(old,sizeof old,"%s/chrome-layout-v1",dir);
   if(n>0&&n<(int)sizeof old){
    int legacy=open(old,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(legacy>=0){
     struct stat st;char b[96];ssize_t got=-1;
     if(!fstat(legacy,&st)&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&!(st.st_mode&077)&&st.st_size>0&&st.st_size<(off_t)sizeof b)got=read(legacy,b,sizeof b-1);
     close(legacy);
     if(got>0&&got==st.st_size&&!memchr(b,0,(size_t)got)){
      b[got]=0;ChromeLayout v={0};char extra;
      if(sscanf(b,"AETHER-CHROME-1 %1d %3d %3d %c",&v.enabled,&v.width,&v.height,&extra)==3&&chrome_valid(v)&&v.enabled){
       settings_state.tab=v;chrome_layout=v;
      }
     }
    }
   }
  }
  return;
 }
 struct stat st;char *buf=NULL;ssize_t got=-1;
 if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&!(st.st_mode&077)&&st.st_size>0&&st.st_size<=131072){
  buf=g_malloc((gsize)st.st_size);got=read(fd,buf,(size_t)st.st_size);
 }
 close(fd);
 GKeyFile *k=g_key_file_new();
 if(buf&&got==st.st_size&&!memchr(buf,0,(size_t)got)&&g_key_file_load_from_data(k,buf,(gsize)got,G_KEY_FILE_NONE,NULL)&&get_int(k,"layout","schema",0,0,2)==2){
  SettingsState *v=&settings_state;
  v->tab.enabled=get_int(k,"layout","custom-tabs",1,0,1);
  v->tab.width=get_int(k,"layout","tab-width",132,32,600);v->tab.height=get_int(k,"layout","tab-height",26,20,160);
  v->tools=get_int(k,"layout","tools",0,0,1);v->position=get_int(k,"layout","position",0,0,3);
  v->titles=get_int(k,"layout","titles",1,0,1);v->closes=get_int(k,"layout","closes",1,0,1);v->count=get_int(k,"layout","count",0,0,1);
  v->adaptive=get_int(k,"tabs-behavior","adaptive",1,0,1);v->min_tab=get_int(k,"tabs-behavior","minimum-width",48,32,600);v->close_mode=get_int(k,"tabs-behavior","close-mode",1,0,2);
  v->new_position=get_int(k,"tabs-behavior","new-position",0,0,1);
  v->startup=get_int(k,"general","restore-on-startup",1,0,1);v->autosave=get_int(k,"general","autosave",1,0,1);v->save_delay=get_int(k,"general","save-delay",1200,250,10000);
  v->render_mode=get_int(k,"general","new-tab-renderer",0,0,3);
  for(int i=0;i<P_COUNT;i++)v->prefs[i]=get_int(k,"browser",pref_defs[i].key,pref_defs[i].def,pref_defs[i].lo,pref_defs[i].hi);
  char *folder=g_key_file_get_string(k,"browser","download-folder",NULL);
  if(folder&&g_path_is_absolute(folder)&&strlen(folder)<sizeof v->download_dir&&g_file_test(folder,G_FILE_TEST_IS_DIR))g_strlcpy(v->download_dir,folder,sizeof v->download_dir);
  g_free(folder);
  for(int i=0;i<E_COUNT;i++)read_element_style(k,element_defs[i].key,&v->style[i]);
  gsize keys_count=0;char **keys=g_key_file_get_keys(k,"resize-width",&keys_count,NULL);
  for(gsize i=0;i<keys_count&&i<G_N_ELEMENTS(v->sizes);i++)if(resize_safe_name(keys[i])){
   int w=get_int(k,"resize-width",keys[i],0,0,1600),h=get_int(k,"resize-height",keys[i],0,0,1000);
   resize_put(v,keys[i],w,h);
  }
  g_strfreev(keys);read_appearance_slots(k,v);
 }
 g_free(buf);g_key_file_free(k);chrome_layout=settings_state.tab;
}
static char *settings_encode(const SettingsState *v,gsize *size){
 GKeyFile *k=g_key_file_new();
 g_key_file_set_integer(k,"layout","schema",2);
 g_key_file_set_integer(k,"layout","custom-tabs",v->tab.enabled);g_key_file_set_integer(k,"layout","tab-width",v->tab.width);g_key_file_set_integer(k,"layout","tab-height",v->tab.height);
 g_key_file_set_integer(k,"layout","tools",v->tools);g_key_file_set_integer(k,"layout","position",v->position);
 g_key_file_set_integer(k,"layout","titles",v->titles);g_key_file_set_integer(k,"layout","closes",v->closes);g_key_file_set_integer(k,"layout","count",v->count);
 g_key_file_set_integer(k,"tabs-behavior","adaptive",v->adaptive);g_key_file_set_integer(k,"tabs-behavior","minimum-width",v->min_tab);g_key_file_set_integer(k,"tabs-behavior","close-mode",v->close_mode);g_key_file_set_integer(k,"tabs-behavior","new-position",v->new_position);
 g_key_file_set_integer(k,"general","restore-on-startup",v->startup);g_key_file_set_integer(k,"general","autosave",v->autosave);g_key_file_set_integer(k,"general","save-delay",v->save_delay);g_key_file_set_integer(k,"general","new-tab-renderer",v->render_mode);
 for(int i=0;i<P_COUNT;i++)g_key_file_set_integer(k,"browser",pref_defs[i].key,v->prefs[i]);
 g_key_file_set_string(k,"browser","download-folder",v->download_dir);
 for(int i=0;i<E_COUNT;i++)write_element_style(k,element_defs[i].key,&v->style[i]);
 for(unsigned i=0;i<G_N_ELEMENTS(v->sizes);i++)if(v->sizes[i].key[0]){
  g_key_file_set_integer(k,"resize-width",v->sizes[i].key,v->sizes[i].w);
  g_key_file_set_integer(k,"resize-height",v->sizes[i].key,v->sizes[i].h);
 }
 write_appearance_slots(k,v);
 char *b=g_key_file_to_data(k,size,NULL);g_key_file_free(k);return b;
}
static gboolean layout_equal(ChromeLayout a,ChromeLayout b){return a.enabled==b.enabled&&a.width==b.width&&a.height==b.height;}
static gboolean element_equal(const ElementStyle *a,const ElementStyle *b){
 return a->w==b->w&&a->h==b->h&&a->pad==b->pad&&a->radius==b->radius&&a->font==b->font&&a->gap==b->gap&&a->margin==b->margin&&a->border_width==b->border_width&&a->alpha==b->alpha&&a->bold==b->bold&&!strcmp(a->bg,b->bg)&&!strcmp(a->fg,b->fg)&&!strcmp(a->border,b->border);
}
static gboolean styles_equal(const ElementStyle *a,const ElementStyle *b){
 for(int i=0;i<E_COUNT;i++)if(!element_equal(&a[i],&b[i]))return FALSE;
 return TRUE;
}
static gboolean slot_equal(const AppearanceSlot *a,const AppearanceSlot *b){
 if(a->used!=b->used)return FALSE;
 if(!a->used)return TRUE;
 return !strcmp(a->name,b->name)&&layout_equal(a->tab,b->tab)&&a->tools==b->tools&&a->position==b->position&&a->titles==b->titles&&a->closes==b->closes&&a->count==b->count&&a->adaptive==b->adaptive&&a->min_tab==b->min_tab&&a->close_mode==b->close_mode&&!memcmp(a->visibility,b->visibility,sizeof a->visibility)&&styles_equal(a->style,b->style);
}
static gboolean settings_differ(const SettingsState *a,const SettingsState *b){
 /* Compare precisely the persisted fields, without allocations, serialization
  * or reliance on padding bytes. */
 if(!layout_equal(a->tab,b->tab)||a->tools!=b->tools||a->position!=b->position||a->titles!=b->titles||a->closes!=b->closes||a->count!=b->count||a->adaptive!=b->adaptive||a->min_tab!=b->min_tab||a->close_mode!=b->close_mode||a->startup!=b->startup||a->autosave!=b->autosave||a->save_delay!=b->save_delay||a->new_position!=b->new_position||a->render_mode!=b->render_mode||memcmp(a->prefs,b->prefs,sizeof a->prefs)||memcmp(a->sizes,b->sizes,sizeof a->sizes)||strcmp(a->download_dir,b->download_dir)||!styles_equal(a->style,b->style))return TRUE;
 for(int i=0;i<APPEARANCE_SLOTS;i++)if(!slot_equal(&a->slots[i],&b->slots[i]))return TRUE;
 return FALSE;
}
static gboolean chrome_save(void){
 if(private_mode||test_mode)return TRUE;
 if(!*chrome_path)return FALSE;
 gsize n=0;char *b=settings_encode(&settings_state,&n);
 gboolean ok=g_file_set_contents(chrome_path,b,(gssize)n,NULL);g_free(b);return ok;
}
static void setting_visible(GtkWidget *w,gboolean show){
 if(w){show=!!show;if(gtk_widget_get_no_show_all(w)==show)gtk_widget_set_no_show_all(w,!show);if(gtk_widget_get_visible(w)!=show)gtk_widget_set_visible(w,show);}
}
static int tab_width_for(int available,int n,int preferred,int minimum,int gap){
 int floor=MIN(preferred,minimum);
 if(n<=0)return preferred;
 return CLAMP((MAX(0,available)/n)-gap,floor,preferred);
}
static void chrome_tab(Tab *t){
 GtkWidget *close=g_object_get_data(G_OBJECT(t->tab_box),"chrome-close");
 int width=t->pinned?settings_state.prefs[P_PIN_WIDTH]:effective_tab_width;
 gboolean titles=settings_state.titles&&!t->pinned&&(!chrome_layout.enabled||width>=settings_state.prefs[P_TITLE_THRESHOLD]);
 gboolean closes=settings_state.closes&&!t->pinned&&(!chrome_layout.enabled||width>=settings_state.prefs[P_CLOSE_THRESHOLD])&&(settings_state.close_mode==0||(settings_state.close_mode==1&&t->page==selected_tab_page));
 int requested_width=chrome_layout.enabled||t->pinned?width:-1,requested_height=chrome_layout.enabled?chrome_layout.height:-1;
 int gap=settings_state.style[E_TAB].gap,chars=chrome_layout.enabled?MAX(1,(width-45)/8):19,min_chars=chrome_layout.enabled?1:19;
 if(t->chrome_valid_cache&&t->chrome_width==requested_width&&t->chrome_height==requested_height&&t->chrome_gap==gap&&t->chrome_chars==chars&&t->chrome_min_chars==min_chars&&t->chrome_titles==titles&&t->chrome_closes==closes){chrome_tab_skips++;return;}
 chrome_tab_updates++;
 t->chrome_valid_cache=1;t->chrome_width=requested_width;t->chrome_height=requested_height;t->chrome_gap=gap;t->chrome_chars=chars;t->chrome_min_chars=min_chars;t->chrome_titles=titles;t->chrome_closes=closes;
 gtk_widget_set_size_request(t->tab_box,requested_width,requested_height);
 gtk_box_set_spacing(GTK_BOX(t->tab_box),gap);
 gtk_label_set_width_chars(GTK_LABEL(t->label),min_chars);
 gtk_label_set_max_width_chars(GTK_LABEL(t->label),chars);
 setting_visible(t->label,titles);setting_visible(close,closes);
 gtk_widget_set_halign(t->indicator,titles||closes?GTK_ALIGN_FILL:GTK_ALIGN_CENTER);
 gtk_widget_set_hexpand(t->indicator,!titles&&!closes);
 gtk_box_set_child_packing(GTK_BOX(t->tab_box),t->indicator,!titles&&!closes,!titles&&!closes,0,GTK_PACK_START);
}
static void chrome_refresh_tabs(gboolean force){
 if(chrome_batch_depth&&!force)return;
 int next=chrome_layout.width;
 if(settings_state.adaptive&&chrome_layout.enabled&&(settings_state.position==0||settings_state.position==3)){
  int available=gtk_widget_get_allocated_width(notebook);
  if(available>120){
   int count=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),pinned=CLAMP(chrome_pinned_count,0,count);
   int gap=settings_state.style[E_TAB].pad+settings_state.style[E_TAB].margin;
   next=tab_width_for(available-84-pinned*(settings_state.prefs[P_PIN_WIDTH]+gap),count-pinned,next,settings_state.min_tab,gap);
  }
 }
 if(!force&&next==effective_tab_width)return;
 effective_tab_width=next;chrome_tab_passes++;
 GList *pages=gtk_container_get_children(GTK_CONTAINER(notebook));
 for(GList *it=pages;it;it=it->next){Tab *tab=g_object_get_data(G_OBJECT(it->data),"tab");if(tab)chrome_tab(tab);}
 g_list_free(pages);
}
static void chrome_batch_begin(void){chrome_batch_depth++;}
static void chrome_batch_end(void){g_assert(chrome_batch_depth);if(!--chrome_batch_depth)chrome_refresh_tabs(FALSE);}
static void chrome_size(GtkWidget *w,GtkAllocation *allocation,gpointer d){(void)w;(void)allocation;(void)d;chrome_refresh_tabs(FALSE);}
static void chrome_count(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)n;(void)page;(void)index;(void)d;chrome_refresh_tabs(FALSE);}
static void chrome_selection(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){
 (void)n;(void)index;(void)d;
 if(selected_tab_page==page)return;
 GtkWidget *old=selected_tab_page;
 if(old)g_object_remove_weak_pointer(G_OBJECT(old),(gpointer*)&selected_tab_page);
 selected_tab_page=page;
 if(page)g_object_add_weak_pointer(G_OBJECT(page),(gpointer*)&selected_tab_page);
 if(old&&gtk_notebook_page_num(GTK_NOTEBOOK(notebook),old)>=0){Tab *t=g_object_get_data(G_OBJECT(old),"tab");if(t)chrome_tab(t);}
 if(page){Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(t)chrome_tab(t);}
}
static void append_style(GString *css,int i,const ElementStyle *e){
 /* Tab dimensions are assigned to the real label widget; don't double-count CSS padding. */
 int tab=(i==E_TAB||i==E_ACTIVE);
 unsigned rgb=(unsigned)strtoul(e->bg+1,NULL,16);
 char alpha[32];g_ascii_dtostr(alpha,sizeof alpha,e->alpha/100.0);
 g_string_append_printf(css,"%s {background-image:none;background-color:rgba(%u,%u,%u,%s);color:%s;border:0;box-shadow:inset 0 0 0 %dpx %s;border-radius:%dpx;padding:%dpx;margin:%dpx;min-width:%dpx;min-height:%dpx;font-size:%dpx;font-weight:%s;text-shadow:none;}",
 element_defs[i].selector,(rgb>>16)&255,(rgb>>8)&255,rgb&255,alpha,e->fg,e->border_width,e->border,e->radius,tab?0:e->pad,tab?0:e->margin,tab?0:e->w,tab?0:e->h,e->font,e->bold?"bold":"normal");
}
static void update_scene_widget(GtkWidget *w,gpointer unused){
 (void)unused;const char *name=gtk_widget_get_name(w);
 if(!strcmp(name,"celestial-scene"))gtk_widget_queue_draw(w);
 if(!strcmp(name,"core-display"))setting_visible(w,preview_scene==0);
 if(GTK_IS_CONTAINER(w))gtk_container_foreach(GTK_CONTAINER(w),update_scene_widget,NULL);
}
static void append_studio_preset_css(GString *css);
static void chrome_apply(ChromeLayout v){
 if(!chrome_valid(v))return;
 settings_state.tab=v;chrome_layout=v;
 int old_scene=preview_scene;gboolean redraw=old_scene!=settings_state.prefs[P_SCENE]||strcmp(preview_base,settings_state.style[E_ROOT].bg)||strcmp(preview_accent,settings_state.style[E_ACTIVE].border);
 preview_scene=settings_state.prefs[P_SCENE];g_strlcpy(preview_base,settings_state.style[E_ROOT].bg,8);g_strlcpy(preview_accent,settings_state.style[E_ACTIVE].border,8);
 ElementStyle *t=&settings_state.style[E_TAB],*a=&settings_state.style[E_ACTIVE],*h=&settings_state.style[E_HEADER];
 if(!applied_styles_valid||!styles_equal(applied_styles,settings_state.style)){
 GString *css=g_string_new("");
 for(int i=0;i<E_COUNT;i++)append_style(css,i,&settings_state.style[i]);
 g_string_append_printf(css,"#orbit-notebook > header > tabs > tab {margin:0 %dpx 0 0;padding:0;} #orbit-notebook > header > tabs > tab:checked {margin:0 %dpx 0 0;padding:0;box-shadow:inset 0 0 0 %dpx %s;} #orbit-tab label {color:inherit;font-size:%dpx;} #aether-header .title,#aether-header .subtitle {color:%s;font-size:%dpx;} #tab-actions {padding:0 2px;} #signal-idle,#signal-https,#signal-warning,#signal-danger {padding:1px 4px;} #aether-root #tab-close {margin:0;} #nav-bar button:disabled,#session-bar button:disabled {opacity:0.45;} #aether-header button:hover,#nav-bar button:hover,#session-bar button:hover {box-shadow:inset 0 0 0 1px %s;} ",
 t->pad+t->margin,t->pad+t->margin,a->border_width,a->border,t->font,h->fg,h->font,a->border);
 ElementStyle *root=&settings_state.style[E_ROOT],*panel=&settings_state.style[E_PANEL],*button_style=&settings_state.style[E_BUTTON];
 g_string_append_printf(css,"#aether-settings {background-color:%s;color:%s;} #aether-settings label {color:%s;} #aether-settings list {background-color:%s;} #aether-settings row:selected {background-color:%s;} #aether-settings entry,#aether-settings spinbutton,#aether-settings button,#aether-settings combobox button {background-image:none;background-color:%s;color:%s;border:1px solid %s;border-radius:%dpx;box-shadow:none;} #aether-settings button:hover {background-color:%s;} #aether-settings #settings-heading {font-size:18px;font-weight:bold;} #workspace {background-color:%s;}",
 root->bg,root->fg,root->fg,panel->bg,a->bg,button_style->bg,button_style->fg,button_style->border,button_style->radius,a->bg,root->bg);
 g_string_append_printf(css,
 "#aether-settings #studio-header {background-image:none;background-color:%s;border:0;box-shadow:inset 0 -1px 0 %s;padding:3px 12px;min-height:28px;} "
 "#aether-settings #studio-brand {font-size:13px;font-weight:bold;color:%s;} "
 "#aether-settings #studio-sidebar {background-color:%s;border-radius:12px;padding:6px;} "
 "#aether-settings #studio-sidebar list {background-color:transparent;} "
 "#aether-settings #studio-sidebar row {border-radius:8px;padding:1px 3px;} "
 "#aether-settings #studio-sidebar row:hover {background-color:%s;} "
 "#aether-settings #studio-sidebar row:selected {background-color:%s;box-shadow:inset 3px 0 0 %s;} "
 "#aether-settings .studio-group {font-size:10px;font-weight:bold;color:alpha(%s,0.68);padding:10px 6px 4px;} "
 "#aether-settings #studio-title {font-size:25px;font-weight:bold;color:%s;} "
 "#aether-settings #studio-subtitle {font-size:10px;font-weight:bold;color:alpha(%s,0.68);} "
 "#aether-settings #studio-content {background-color:%s;border-radius:12px;padding:8px;} "
 "#aether-settings .studio-row {padding:7px 5px;border-bottom:1px solid alpha(%s,0.24);} "
 "#aether-settings .studio-section {font-size:12px;font-weight:bold;color:%s;padding-top:8px;} "
 "#aether-settings .studio-tile {padding:4px;border-radius:11px;} #aether-settings .studio-tile label {font-weight:normal;} #aether-settings .studio-tile .studio-card-title {font-size:13px;font-weight:bold;} #aether-settings .studio-tile .studio-card-desc {font-size:11px;font-weight:normal;} "
 "#aether-settings .studio-tile:hover {box-shadow:inset 0 0 0 2px %s;} "
 "#aether-settings #studio-preview {border-radius:8px;} "
 "#aether-settings #studio-footer {padding:7px 2px 2px;border-top:1px solid alpha(%s,0.4);} "
 "#aether-settings #studio-state {font-size:11px;font-weight:normal;color:%s;} "
 "#aether-settings #studio-state.studio-dirty {color:%s;} "
 "#aether-settings #studio-save {background-color:%s;color:%s;font-weight:bold;padding:5px 10px;} #aether-settings #studio-reset,#aether-settings #studio-cancel {background-image:none;background-color:transparent;border:0;box-shadow:none;font-weight:normal;} "
 "#aether-settings check {background-image:none;background-color:%s;border:1px solid %s;border-radius:4px;min-width:14px;min-height:14px;} "
 "#aether-settings check:checked {background-color:%s;color:%s;} "
 "#aether-settings entry:focus,#aether-settings button:focus,#aether-settings spinbutton:focus {box-shadow:inset 0 0 0 1px %s;} ",
 h->bg,h->border,root->fg,panel->bg,button_style->bg,a->bg,a->border,root->fg,root->fg,root->fg,root->bg,panel->border,a->border,a->border,panel->border,root->fg,a->border,a->bg,a->fg,button_style->bg,button_style->border,a->bg,a->fg,a->border);
 /* Shared Studio action treatment follows theme colors without gradients,
  * animation or changing any third-party page controls. */
 g_string_append_printf(css,
  "#aether-header .fleet-control,#aether-workers .fleet-control,.fleet-dialog button {background-image:none;background-color:%s;color:%s;border:1px solid %s;border-radius:6px;box-shadow:none;text-shadow:none;} "
  "#aether-header .fleet-control,#aether-workers .fleet-control {padding:2px 7px;min-height:20px;} "
  "#aether-header #fleet-compose-button,.fleet-dialog #fleet-send-selected,#aether-header .fleet-control:checked,#aether-workers .fleet-control.suggested-action {background-color:%s;color:%s;border-color:%s;font-weight:bold;} "
  "#aether-header .fleet-control:hover,#aether-workers .fleet-control:hover,.fleet-dialog button:hover {border-color:%s;} "
  "#aether-header .fleet-control:focus,#aether-workers .fleet-control:focus,.fleet-dialog button:focus {box-shadow:inset 0 0 0 1px %s;} "
  "#aether-header .fleet-control:disabled,#aether-workers .fleet-control:disabled,.fleet-dialog button:disabled {opacity:0.48;} ",
  button_style->bg,button_style->fg,button_style->border,a->bg,a->fg,a->border,a->border,a->border);
 append_studio_preset_css(css);
 GtkCssProvider *next=gtk_css_provider_new();GError *error=NULL;
 gboolean ok=gtk_css_provider_load_from_data(next,css->str,-1,&error);g_string_free(css,TRUE);
 if(ok){
  if(chrome_provider){gtk_style_context_remove_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(chrome_provider));g_object_unref(chrome_provider);}
  chrome_provider=next;gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(next),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+2);memcpy(applied_styles,settings_state.style,sizeof applied_styles);applied_styles_valid=TRUE;chrome_css_builds++;
 }else{g_warning("Settings CSS rejected: %s",error?error->message:"unknown");g_object_unref(next);}
 g_clear_error(&error);
 }else chrome_css_skips++;
 if(settings_header){g_object_set(settings_header,"spacing",h->gap,NULL);
  if(!private_mode){gboolean show=!settings_state.prefs[P_SIMPLE]&&settings_state.prefs[P_SUBTITLE];gtk_header_bar_set_subtitle(GTK_HEADER_BAR(settings_header),show?(software_rendering?"SOFTWARE · 0.3.38":"0.3.38"):NULL);gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(settings_header),show);}
 }
 if(settings_nav)gtk_box_set_spacing(GTK_BOX(settings_nav),settings_state.style[E_NAV].gap);
 if(settings_tools)gtk_box_set_spacing(GTK_BOX(settings_tools),settings_state.style[E_TOOLS].gap);
 if(settings_actions)gtk_box_set_spacing(GTK_BOX(settings_actions),settings_state.style[E_STRIP].gap);

 gboolean simple=settings_state.prefs[P_SIMPLE];
 setting_visible(resize_button,simple||resize_active);
 setting_visible(settings_tools,settings_state.tools);setting_visible(tab_count,!simple&&settings_state.count);
 for(unsigned i=0;i<G_N_ELEMENTS(settings_advanced_tools);i++)setting_visible(settings_advanced_tools[i],!simple);
 setting_visible(live_theme_label,!simple);
 setting_visible(worker_button,!simple||worker_lights_enabled||worker_grid);
 setting_visible(settings_fleet_button,!simple||worker_lights_enabled);
 setting_visible(back_button,simple||settings_state.prefs[P_BACK]);setting_visible(forward_button,simple||settings_state.prefs[P_FORWARD]);
 setting_visible(settings_stop,!simple&&settings_state.prefs[P_STOP]);setting_visible(settings_home,!simple&&settings_state.prefs[P_HOME]);
 setting_visible(settings_go,!simple&&settings_state.prefs[P_GO]);setting_visible(settings_tab_menu,!simple&&settings_state.prefs[P_TAB_MENU]);
 static const GtkPositionType pos[]={GTK_POS_TOP,GTK_POS_LEFT,GTK_POS_RIGHT,GTK_POS_BOTTOM};
 if(gtk_notebook_get_tab_pos(GTK_NOTEBOOK(notebook))!=pos[settings_state.position])gtk_notebook_set_tab_pos(GTK_NOTEBOOK(notebook),pos[settings_state.position]);
 const int policy[]={v.enabled,v.width,v.height,settings_state.adaptive,settings_state.min_tab,settings_state.position,settings_state.titles,settings_state.closes,settings_state.close_mode,settings_state.prefs[P_PIN_WIDTH],settings_state.prefs[P_TITLE_THRESHOLD],settings_state.prefs[P_CLOSE_THRESHOLD]};
 /* Tab spacing and adaptive gap also affect size; check the cached values
  * separately because they are independent of the tab policy. */
 static int last_gap=-1,last_pad=-1,last_margin=-1;
 gboolean relayout=!applied_tab_policy_valid||memcmp(policy,applied_tab_policy,sizeof policy)||last_gap!=t->gap||last_pad!=t->pad||last_margin!=t->margin;
 if(relayout){memcpy(applied_tab_policy,policy,sizeof policy);applied_tab_policy_valid=TRUE;last_gap=t->gap;last_pad=t->pad;last_margin=t->margin;chrome_refresh_tabs(TRUE);}
 if(redraw){for(int i=0;i<gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));i++){GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(t&&t->placeholder)update_scene_widget(t->placeholder,NULL);}}
 resize_apply_all();
}
#include "interactive_resize.h"
enum {CH_TABS,CH_LAYOUT,CH_PALETTE,CH_TOOLBAR,CH_BUTTONS,CH_HOME,CH_TYPE,CH_FINISH,CH_COUNT};
typedef struct {GtkWidget *dialog,*list,*search,*stack,*heading,*spin[10],*color[3],*row[10],*layout,*tools,*titles,*closes,*count,*position,*elements,*adaptive,*minimum,*close_mode,*new_position,*startup,*autosave,*delay,*render,*density,*pref[P_COUNT],*advanced,*download_folder,*profile_name,*profile_slot,*profile_load,*profile_delete,*profile_status,*profile_export,*chunk[CH_COUNT],*chunk_lock[CH_COUNT],*chunk_preview,*chunk_summary,*studio_title,*studio_subtitle,*studio_state,*studio_preview,*studio_scroll,*show_advanced,*resize_width,*resize_height,*preset_tiles[8],*preset_markers[8];const SettingsState *baseline;int selected,busy,category;} SettingsEditor;
static GtkWidget *editor_label(const char *s){
 GtkWidget *l=gtk_label_new(s);gtk_label_set_xalign(GTK_LABEL(l),0);gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);return l;
}
static GtkWidget *editor_row(GtkWidget *box,const char *title,GtkWidget *control){
 GtkWidget *r=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10),*l=editor_label(title);
 gtk_style_context_add_class(gtk_widget_get_style_context(r),"studio-row");gtk_box_pack_start(GTK_BOX(r),l,TRUE,TRUE,0);gtk_box_pack_end(GTK_BOX(r),control,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(box),r,FALSE,FALSE,0);return r;
}
enum {CAT_LAYOUT=E_COUNT,CAT_BROWSER,CAT_ABOUT,CAT_GENERAL,CAT_TABS,CAT_NAV,CAT_WINDOW,CAT_TOOLS,CAT_START,CAT_WEB,CAT_PRIVACY,CAT_STARTUP,CAT_NAV_BEHAVIOR,CAT_TAB_ACTIONS,CAT_THEME,CAT_WHOLE,CAT_SCENE,CAT_CHUNKS,CAT_PERFORMANCE,CAT_RESIZE};
static const int categories[E_COUNT]={CAT_TABS,CAT_TABS,CAT_TABS,CAT_WINDOW,CAT_NAV,CAT_NAV,CAT_TOOLS,CAT_NAV,CAT_NAV,CAT_NAV,CAT_NAV,CAT_NAV,CAT_NAV,CAT_TABS,CAT_TABS,CAT_TOOLS,CAT_TOOLS,CAT_WINDOW,CAT_START,CAT_START,CAT_START,CAT_WINDOW,CAT_START,CAT_START,CAT_START,CAT_START};
static gboolean pref_is_combo(int p){return p==P_SEARCH||p==P_CLOSE_FOCUS||p==P_SCENE||p==P_ACCEL||p==P_CACHE_MODEL||p==P_PAGE_EFFECTS;}
static gboolean pref_is_spin(int p){return p==P_ZOOM||p==P_ZOOM_STEP||p==P_FONT_SIZE||p==P_MIN_FONT||p==P_WINDOW_W||p==P_WINDOW_H||p==P_PIN_WIDTH||p==P_TITLE_THRESHOLD||p==P_CLOSE_THRESHOLD||p==P_LIVE_LIMIT||p==P_METADATA_MS||p==P_BACKGROUND_MS;}
static void editor_profile_sync(SettingsEditor *e);
static void editor_simple_refresh(SettingsEditor *e);
static void editor_chunk_sync(SettingsEditor *e);
static void editor_preset_selection(SettingsEditor *e);
static void editor_status(SettingsEditor *e){
 if(!e->studio_state||!e->baseline)return;
 gboolean dirty=settings_differ(e->baseline,&settings_state);
 const char *label=dirty?"Unsaved changes · preview active":private_mode?"Private session · temporary settings":"All changes saved";
 label_if_changed(e->studio_state,label);
 GtkStyleContext *c=gtk_widget_get_style_context(e->studio_state);
 if(dirty)gtk_style_context_add_class(c,"studio-dirty");else gtk_style_context_remove_class(c,"studio-dirty");
 if(e->studio_preview)gtk_widget_queue_draw(e->studio_preview);
 if(e->category==CAT_WHOLE)editor_preset_selection(e);
}
static void editor_sync(SettingsEditor *e){

 e->busy=1;int i=e->selected;
 gtk_entry_set_text(GTK_ENTRY(e->download_folder),settings_state.download_dir);
 ResizeRule *exit_size=resize_rule(&settings_state,"stop-resizing",FALSE);
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->resize_width),exit_size?exit_size->w:0);
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->resize_height),exit_size?exit_size->h:0);
 for(int p=0;p<P_COUNT;p++){GtkWidget *w=e->pref[p];if(pref_is_combo(p))gtk_combo_box_set_active(GTK_COMBO_BOX(w),settings_state.prefs[p]);else if(pref_is_spin(p))gtk_spin_button_set_value(GTK_SPIN_BUTTON(w),settings_state.prefs[p]);else gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w),settings_state.prefs[p]);}
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->tools),settings_state.tools);gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->titles),settings_state.titles);
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->closes),settings_state.closes);gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->count),settings_state.count);
 gtk_combo_box_set_active(GTK_COMBO_BOX(e->position),settings_state.position);
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->adaptive),settings_state.adaptive);gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->minimum),settings_state.min_tab);gtk_combo_box_set_active(GTK_COMBO_BOX(e->close_mode),settings_state.close_mode);gtk_combo_box_set_active(GTK_COMBO_BOX(e->new_position),settings_state.new_position);
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->startup),settings_state.startup);gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->autosave),settings_state.autosave);gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->delay),settings_state.save_delay);gtk_combo_box_set_active(GTK_COMBO_BOX(e->render),settings_state.render_mode);
 int density=settings_state.tab.width==100&&settings_state.tab.height==24?0:settings_state.tab.width==132&&settings_state.tab.height==26?1:settings_state.tab.width==180&&settings_state.tab.height==34?2:settings_state.tab.width==50&&settings_state.tab.height==50?3:4;
 gtk_combo_box_set_active(GTK_COMBO_BOX(e->density),density);
 gtk_widget_set_sensitive(e->minimum,settings_state.adaptive);gtk_widget_set_sensitive(e->delay,settings_state.autosave&&!private_mode);
 if(i>=0&&i<E_COUNT){
  ElementStyle *v=&settings_state.style[i];
  int values[]={i==E_TAB?chrome_layout.width:v->w,i==E_TAB?chrome_layout.height:v->h,v->pad,v->radius,v->font,v->gap,v->margin,v->border_width,v->alpha,v->bold};
  gtk_label_set_text(GTK_LABEL(e->heading),element_defs[i].title);
  gtk_spin_button_set_range(GTK_SPIN_BUTTON(e->spin[0]),i==E_TAB?32:0,600);
  gtk_spin_button_set_range(GTK_SPIN_BUTTON(e->spin[1]),i==E_TAB?20:0,160);
  for(int j=0;j<10;j++)gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->spin[j]),values[j]);
  /* Only show controls that have a meaningful target. */
  gtk_widget_set_visible(e->row[0],i!=E_ACTIVE&&i!=E_STRIP&&i!=E_HEADER&&i!=E_NAV&&i!=E_TOOLS&&i!=E_STATUS);
  gtk_widget_set_visible(e->row[1],i!=E_ACTIVE&&i!=E_STRIP&&i!=E_NAV&&i!=E_TOOLS&&i!=E_STATUS);
  gtk_widget_set_visible(e->row[2],i!=E_ACTIVE);
  gtk_widget_set_visible(e->row[3],i!=E_STATUS);
  gtk_widget_set_visible(e->row[5],i==E_TAB||i==E_STRIP||i==E_HEADER||i==E_NAV||i==E_TOOLS);
  gboolean advanced=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->advanced));
  for(int j=6;j<10;j++)gtk_widget_set_visible(e->row[j],advanced&&!(j==6&&i==E_ACTIVE));
  const char *colors[]={v->bg,v->fg,v->border};
  for(int j=0;j<3;j++){GdkRGBA c;gdk_rgba_parse(&c,colors[j]);gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(e->color[j]),&c);}
 }
 e->busy=0;editor_profile_sync(e);editor_chunk_sync(e);editor_status(e);editor_simple_refresh(e);
}
static void editor_geometry(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;if(e->busy||e->selected<0||e->selected>=E_COUNT)return;
 int i=e->selected,j=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"property"));
 int n=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w));ElementStyle *v=&settings_state.style[i];
 switch(j){case 0:if(i==E_TAB){settings_state.tab.enabled=1;settings_state.tab.width=n;}else v->w=n;break;
 case 1:if(i==E_TAB){settings_state.tab.enabled=1;settings_state.tab.height=n;}else v->h=n;break;
 case 2:v->pad=n;break;case 3:v->radius=n;break;case 4:v->font=n;break;case 5:v->gap=n;break;case 6:v->margin=n;break;case 7:v->border_width=n;break;case 8:v->alpha=n;break;case 9:v->bold=n;break;default:return;}
 chrome_apply(settings_state.tab);editor_status(e);
}
static void editor_advanced(GtkWidget *w,gpointer data){(void)w;editor_sync(data);}
static void performance_preset(SettingsState *v,int mode){
 /* Only performance-owned preferences; no changes to security, appearance,
  * JavaScript, downloads, cookies, session restoration or user content. */
 const int values[3][9]={{0,0,1,0,1,0,0,0,150},{1,0,1,0,1,0,33,0,150},{0,1,0,0,1,8,100,0,250}};
 for(int i=0;i<9;i++)v->prefs[P_ACCEL+i]=values[mode][i];
 v->prefs[P_CHATGPT_FAST]=1;
}
static void editor_performance_preset(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int mode=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"performance-preset"));
 if(mode>=0&&mode<3){performance_preset(&settings_state,mode);editor_sync(e);}
}
static void editor_pref(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;if(e->busy)return;
 int p=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"pref-index"));
 int n=pref_is_combo(p)?gtk_combo_box_get_active(GTK_COMBO_BOX(w)):pref_is_spin(p)?gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w)):gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w));
 if(n<pref_defs[p].lo||n>pref_defs[p].hi)return;
 settings_state.prefs[p]=n;
 if(p==P_SIMPLE||(p>=P_BACK&&p<=P_GO)||p==P_SUBTITLE||p==P_SCENE||(p>=P_PIN_WIDTH&&p<=P_TAB_MENU))chrome_apply(settings_state.tab);
 if(p==P_SIMPLE)editor_simple_refresh(e);
 editor_status(e);
}
static void editor_resolution_preset(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int preset=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"resolution-preset"));
 static const int modes[4][2]={{1280,720},{1920,1080},{2560,1440},{3840,2160}};
 if(preset<0||preset>=4)return;
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->pref[P_WINDOW_W]),modes[preset][0]);
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->pref[P_WINDOW_H]),modes[preset][1]);
}
static void editor_download_folder(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;GtkWidget *dialog=gtk_file_chooser_dialog_new("Default download folder",GTK_WINDOW(e->dialog),GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,"Cancel",GTK_RESPONSE_CANCEL,"Choose",GTK_RESPONSE_ACCEPT,NULL);
 (void)w;
 if(*settings_state.download_dir)gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog),settings_state.download_dir);
 if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT){
  char *path=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
  if(path&&g_path_is_absolute(path)&&strlen(path)<sizeof settings_state.download_dir&&g_file_test(path,G_FILE_TEST_IS_DIR)){g_strlcpy(settings_state.download_dir,path,sizeof settings_state.download_dir);gtk_entry_set_text(GTK_ENTRY(e->download_folder),path);}
  g_free(path);
 }
 gtk_widget_destroy(dialog);editor_status(e);
}
static void editor_download_reset(GtkWidget *w,gpointer data){(void)w;SettingsEditor *e=data;settings_state.download_dir[0]=0;gtk_entry_set_text(GTK_ENTRY(e->download_folder),"");editor_status(e);}
static void editor_color(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;if(e->busy||e->selected<0||e->selected>=E_COUNT)return;
 ElementStyle *v=&settings_state.style[e->selected];int j=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"property"));GdkRGBA c;
 gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(w),&c);char *out=j==0?v->bg:j==1?v->fg:v->border;
 g_snprintf(out,8,"#%02X%02X%02X",(unsigned)(c.red*255+.5),(unsigned)(c.green*255+.5),(unsigned)(c.blue*255+.5));
 chrome_apply(settings_state.tab);editor_status(e);
}
static void editor_layout(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;if(e->busy)return;
 settings_state.tools=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->tools));settings_state.titles=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->titles));settings_state.closes=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->closes));settings_state.count=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->count));
 int pos=gtk_combo_box_get_active(GTK_COMBO_BOX(e->position));if(pos>=0&&pos<4)settings_state.position=pos;
 chrome_apply(settings_state.tab);editor_status(e);
}
static GtkWidget *editor_combo(const char *const *items,int n){
 GtkWidget *w=gtk_combo_box_text_new();for(int i=0;i<n;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w),items[i]);return w;
}
static void editor_behavior(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;if(e->busy)return;
 settings_state.adaptive=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->adaptive));
 settings_state.min_tab=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(e->minimum));
 int close=gtk_combo_box_get_active(GTK_COMBO_BOX(e->close_mode)),pos=gtk_combo_box_get_active(GTK_COMBO_BOX(e->new_position)),render=gtk_combo_box_get_active(GTK_COMBO_BOX(e->render));
 if(close>=0&&close<3)settings_state.close_mode=close;
 if(pos>=0&&pos<2)settings_state.new_position=pos;
 if(render>=0&&render<4)settings_state.render_mode=render;
 settings_state.startup=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->startup));settings_state.autosave=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->autosave));
 settings_state.save_delay=gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(e->delay));
 if(w==e->density){
  int p=gtk_combo_box_get_active(GTK_COMBO_BOX(e->density));
  static const int widths[]={100,132,180,50},heights[]={24,26,34,50};
  if(p>=0&&p<4){settings_state.tab=(ChromeLayout){1,widths[p],heights[p]};settings_state.adaptive=p!=3;}
 }
 chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_element(GtkComboBox *combo,gpointer data){
 SettingsEditor *e=data;if(e->busy)return;const char *id=gtk_combo_box_get_active_id(combo);
 if(!id)return;
 int i=atoi(id);if(i<0||i>=E_COUNT)return;
 e->selected=i;editor_sync(e);
}
static gboolean editor_filter(GtkListBoxRow *row,gpointer data){
 SettingsEditor *e=data;const char *name=g_object_get_data(G_OBJECT(row),"name");const char *q=gtk_entry_get_text(GTK_ENTRY(e->search));
 const char *keywords=g_object_get_data(G_OBJECT(row),"keywords");
 if(settings_state.prefs[P_SIMPLE]&&!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->show_advanced))&&!*q){
  int cat=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row),"index"));
  return cat==CAT_WEB||cat==CAT_PRIVACY||cat==CAT_STARTUP||cat==CAT_RESIZE||cat==CAT_ABOUT;
 }
 char *all=g_strjoin(" ",name?name:"",keywords?keywords:"",NULL);
 char *a=g_utf8_casefold(all,-1),*b=g_utf8_casefold(q,-1);g_free(all);
 char **terms=g_strsplit_set(b," \t",-1);gboolean ok=TRUE;
 for(int i=0;terms[i];i++)if(*terms[i]&&!strstr(a,terms[i])){ok=FALSE;break;}
 g_strfreev(terms);g_free(a);g_free(b);return ok;
}
static void editor_search(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;gtk_list_box_invalidate_filter(GTK_LIST_BOX(e->list));
 GtkListBoxRow *selected=gtk_list_box_get_selected_row(GTK_LIST_BOX(e->list));
 if(selected&&editor_filter(selected,e))return;
 for(int i=0;;i++){GtkListBoxRow *r=gtk_list_box_get_row_at_index(GTK_LIST_BOX(e->list),i);if(!r)break;if(editor_filter(r,e)){gtk_list_box_select_row(GTK_LIST_BOX(e->list),r);break;}}
}
static void editor_simple_refresh(SettingsEditor *e){
 gboolean simple=settings_state.prefs[P_SIMPLE];
 setting_visible(e->show_advanced,simple);
 int cat=e->category;
 gboolean has_preview=cat==CAT_WHOLE||cat==CAT_THEME||(cat>=CAT_TABS&&cat<=CAT_START)||cat==CAT_LAYOUT||cat==CAT_SCENE;
 setting_visible(e->studio_preview,has_preview&&(!simple||gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->show_advanced))));
 editor_search(NULL,e);
}
static void editor_show_advanced(GtkWidget *w,gpointer data){(void)w;editor_simple_refresh(data);}

static const char *studio_group(int cat){
 switch(cat){
 case CAT_WHOLE:case CAT_CHUNKS:case CAT_THEME:return "IDENTITY";
 case CAT_LAYOUT:case CAT_TABS:case CAT_NAV:case CAT_WINDOW:case CAT_TOOLS:case CAT_START:case CAT_SCENE:return "APPEARANCE";
 case CAT_PERFORMANCE:case CAT_GENERAL:case CAT_WEB:case CAT_PRIVACY:case CAT_STARTUP:case CAT_NAV_BEHAVIOR:case CAT_TAB_ACTIONS:return "BROWSER";
 default:return "SYSTEM";
 }
}
static const char *studio_symbol(int cat){
 switch(cat){case CAT_WHOLE:return "✧";case CAT_CHUNKS:return "▦";case CAT_THEME:return "◈";case CAT_LAYOUT:return "▤";case CAT_TABS:return "▱";case CAT_NAV:return "↗";case CAT_WINDOW:return "□";case CAT_TOOLS:return "⋯";case CAT_START:return "⌂";case CAT_SCENE:return "✦";case CAT_PERFORMANCE:return "↯";case CAT_GENERAL:return "⚙";case CAT_WEB:return "◎";case CAT_PRIVACY:return "◇";case CAT_STARTUP:return "◷";case CAT_NAV_BEHAVIOR:return "↔";case CAT_TAB_ACTIONS:return "⊞";case CAT_BROWSER:return "›";default:return "ⓘ";}
}
static void editor_group_header(GtkListBoxRow *row,GtkListBoxRow *before,gpointer unused){
 (void)unused;int cat=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row),"index"));const char *group=studio_group(cat);
 if(before&&!strcmp(group,studio_group(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(before),"index"))))){gtk_list_box_row_set_header(row,NULL);return;}
 GtkWidget *title=editor_label(group);gtk_style_context_add_class(gtk_widget_get_style_context(title),"studio-group");gtk_widget_show(title);gtk_list_box_row_set_header(row,title);
}
static void editor_select(GtkListBox *list,GtkListBoxRow *row,gpointer data){
 (void)list;SettingsEditor *e=data;if(!row)return;
 int cat=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row),"index"));e->category=cat;e->selected=-1;
 if(e->studio_title){gtk_label_set_text(GTK_LABEL(e->studio_title),g_object_get_data(G_OBJECT(row),"name"));gtk_label_set_text(GTK_LABEL(e->studio_subtitle),studio_group(cat));}
 if(e->studio_scroll){GtkAdjustment *adjustment=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e->studio_scroll));gtk_adjustment_set_value(adjustment,0);}
 if(cat>=CAT_TABS&&cat<=CAT_START){
  e->busy=1;gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(e->elements));
  for(int i=0;i<E_COUNT;i++)if(categories[i]==cat){
   char id[16];g_snprintf(id,sizeof id,"%d",i);
   gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(e->elements),id,element_defs[i].title);
   if(e->selected<0)e->selected=i;
  }
  gtk_combo_box_set_active(GTK_COMBO_BOX(e->elements),0);e->busy=0;
  gtk_stack_set_visible_child_name(GTK_STACK(e->stack),"appearance");
 }else gtk_stack_set_visible_child_name(GTK_STACK(e->stack),cat==CAT_LAYOUT?"layout":cat==CAT_BROWSER?"browser":cat==CAT_GENERAL?"general":cat==CAT_WEB?"web":cat==CAT_PRIVACY?"privacy":cat==CAT_STARTUP?"startup":cat==CAT_NAV_BEHAVIOR?"navigation-behavior":cat==CAT_TAB_ACTIONS?"tab-actions":cat==CAT_THEME?"themes":cat==CAT_WHOLE?"whole":cat==CAT_SCENE?"scene":cat==CAT_CHUNKS?"chunks":cat==CAT_PERFORMANCE?"performance":cat==CAT_RESIZE?"resize":"about");
 editor_sync(e);
}
static void editor_add_item(SettingsEditor *e,int index,const char *title,const char *keywords){
 GtkWidget *row=gtk_list_box_row_new(),*l=editor_label(title),*line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,9),*symbol=gtk_label_new(studio_symbol(index));gtk_widget_set_size_request(symbol,20,-1);gtk_widget_set_margin_start(line,5);gtk_widget_set_margin_end(line,5);gtk_widget_set_margin_top(line,6);gtk_widget_set_margin_bottom(line,6);
 gtk_box_pack_start(GTK_BOX(line),symbol,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(line),l,TRUE,TRUE,0);gtk_container_add(GTK_CONTAINER(row),line);g_object_set_data(G_OBJECT(row),"index",GINT_TO_POINTER(index));g_object_set_data(G_OBJECT(row),"name",(gpointer)title);g_object_set_data(G_OBJECT(row),"keywords",(gpointer)keywords);gtk_container_add(GTK_CONTAINER(e->list),row);
}
static void editor_action(GtkWidget *w,gpointer data){gtk_dialog_response(GTK_DIALOG(data),GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"response")));}
static void editor_action_add(GtkWidget *box,GtkWidget *dialog,const char *title,int response,gboolean allowed){
 GtkWidget *b=gtk_button_new_with_label(title);gtk_widget_set_sensitive(b,allowed);g_object_set_data(G_OBJECT(b),"response",GINT_TO_POINTER(response));g_signal_connect(b,"clicked",G_CALLBACK(editor_action),dialog);gtk_box_pack_start(GTK_BOX(box),b,FALSE,FALSE,0);
}
static void editor_reset_element(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;int i=e->selected;if(i<0||i>=E_COUNT)return;
 settings_state.style[i]=settings_defaults().style[i];
 if(i==E_TAB)settings_state.tab=(ChromeLayout){1,132,26};
 chrome_apply(settings_state.tab);editor_sync(e);
}
static void apply_theme_preset(int preset){
 SettingsState defaults=settings_defaults();
 static const char *const palettes[][5]={
  {"#0B0B0D","#161619","#303034","#E5E5E8","#888891"},
  {"#07131E","#102539","#21455C","#DCEFFC","#72B4E0"},
  {"#0D1814","#162820","#285443","#E0F4E8","#80CAA5"},
  {"#140E1E","#291C3A","#503363","#F0E4FF","#BD9AE0"}
 };
 for(int i=0;i<E_COUNT;i++){
  ElementStyle *v=&settings_state.style[i];
  if(preset==0){g_strlcpy(v->bg,defaults.style[i].bg,8);g_strlcpy(v->fg,defaults.style[i].fg,8);g_strlcpy(v->border,defaults.style[i].border,8);continue;}
  const char *const *p=palettes[preset-1];
  int role=i==E_ACTIVE||i==E_GO||i==E_LINK||i==E_CHAT?2:i==E_ROOT||i==E_HEADER||i==E_STRIP||i==E_NAV||i==E_TOOLS?0:1;
  g_strlcpy(v->bg,p[role],8);g_strlcpy(v->fg,p[3],8);g_strlcpy(v->border,p[4],8);
 }
}
typedef struct {const char *name,*description;const char *colors[5];int width,height,min,position,radius,font,scene,titles,closes,tools;} WholePreset;
static const WholePreset whole_presets[]={
 {"Bare Bones","Small square tabs, no ornament, maximum page space.",{"#101010","#171717","#2B2B2B","#E5E5E5","#777777"},50,22,40,0,2,10,1,0,0,0},
 {"Cosmic","Celestial artwork, luminous violet surfaces and rounded tabs.",{"#090D1B","#1B1733","#453368","#F0E8FF","#B998FA"},156,32,64,0,10,13,0,1,1,0},
 {"Void","Near-black surfaces, quiet outlines and compact controls.",{"#030305","#09090D","#171721","#D8D8E1","#626274"},110,24,48,0,4,11,1,1,1,0},
 {"Aurora","Teal atmosphere, side tabs and a soft illuminated horizon.",{"#071A20","#123039","#225760","#E1F9F5","#69D9CA"},150,30,60,1,9,12,2,1,1,0},
 {"Blueprint","Deep navy, sharp edges, a precise grid and working tools.",{"#0B1728","#14273E","#284869","#DCEAFF","#7BADE6"},144,28,56,0,2,12,3,1,1,1},
 {"Porcelain","Warm light surfaces, gentle edges and a spacious reading layout.",{"#EDEAE3","#FAF7F0","#DAD5CB","#25282D","#77716B"},170,36,72,0,11,14,1,1,1,0},
 {"Ember","Copper light, charcoal panels and warm bottom tabs.",{"#1C1210","#2E1D18","#653B28","#FFE8D5","#E3A46F"},142,30,56,3,7,12,2,1,1,0},
 {"Monolith","Minimal monochrome navigation, square icons and right-side tabs.",{"#121419","#20232A","#404650","#F4F5F6","#939BA7"},50,50,50,2,0,12,1,0,0,0}
};
static void append_studio_preset_css(GString *css){
 for(unsigned i=0;i<G_N_ELEMENTS(whole_presets);i++){
  const WholePreset *p=&whole_presets[i];
  g_string_append_printf(css,
   "#aether-settings #studio-preset-%u {background-image:none;background-color:%s;border:1px solid alpha(%s,0.50);border-radius:11px;padding:4px;box-shadow:none;} "
   "#aether-settings #studio-preset-%u label {color:%s;} "
   "#aether-settings #studio-preset-%u .studio-card-desc {color:alpha(%s,0.76);font-weight:normal;} "
   "#aether-settings #studio-preset-%u:hover {border-color:%s;box-shadow:inset 0 0 0 1px %s;} "
   "#aether-settings #studio-preset-%u.studio-active {border-color:%s;box-shadow:inset 0 0 0 1px %s;} "
   "#aether-settings #studio-preset-%u .studio-card-marker {font-size:9px;font-weight:bold;color:%s;} ",
   i,p->colors[1],p->colors[4],i,p->colors[3],i,p->colors[3],i,p->colors[4],p->colors[4],i,p->colors[4],p->colors[4],i,p->colors[3]);
 }
}
static void make_whole_preset(SettingsState *v,int index){
 const WholePreset *p=&whole_presets[index];SettingsState d=settings_defaults();
 AppearanceSlot base;capture_appearance(&base,&d,"Default");restore_appearance(v,&base);
 v->tab=(ChromeLayout){1,p->width,p->height};v->min_tab=p->min;v->position=p->position;v->titles=p->titles;v->closes=p->closes;v->tools=p->tools;v->adaptive=p->width!=50;
 v->prefs[P_SCENE]=p->scene;v->prefs[P_PIN_WIDTH]=p->width==50?32:38;
 v->prefs[P_TITLE_THRESHOLD]=p->titles?80:240;v->prefs[P_CLOSE_THRESHOLD]=p->closes?88:240;
 if(index==0||index==2||index==7){v->prefs[P_HOME]=0;v->prefs[P_FORWARD]=0;}
 for(int i=0;i<E_COUNT;i++){
  ElementStyle *e=&v->style[i];int role=i==E_ACTIVE||i==E_GO||i==E_LINK||i==E_CHAT?2:i==E_ROOT||i==E_HEADER||i==E_STRIP||i==E_NAV||i==E_TOOLS?0:1;
  g_strlcpy(e->bg,p->colors[role],8);g_strlcpy(e->fg,p->colors[3],8);g_strlcpy(e->border,p->colors[4],8);
  e->radius=p->radius;e->font=p->font;e->border_width=(index==0||index==2)?0:1;
  if(i==E_ACTIVE)e->border_width=1;
  if(i==E_HEADER||i==E_NAV||i==E_STRIP||i==E_TOOLS){e->radius=0;e->pad=index==0||index==2?0:2;e->gap=index==0||index==2?1:3;}
  if(i>=E_BUTTON&&i<=E_CLOSE){e->w=MAX(16,p->height-10);e->h=MAX(16,p->height-10);e->pad=index==0||index==2?0:2;}
  if(i==E_ADDR){e->h=MAX(18,p->height-6);e->pad=index==0||index==2?1:4;}
  if(i==E_PANEL){e->pad=index==0?6:18;e->alpha=index==1?90:100;}
  if(i==E_HERO)e->font=index==0?22:32;
  if(i>=E_HERO){e->alpha=0;e->border_width=0;}
 }
 /* Give each identity a structural language, not merely a color scheme. */
 ElementStyle *t=&v->style[E_TAB],*a=&v->style[E_ACTIVE],*addr=&v->style[E_ADDR],*panel=&v->style[E_PANEL];
 switch(index){
 case 0:t->gap=0;t->pad=0;t->radius=0;a->radius=0;addr->radius=0;panel->border_width=0;v->style[E_HEADER].h=20;break;
 case 1:t->radius=16;a->radius=16;t->pad=3;t->gap=5;a->border_width=2;addr->radius=18;panel->radius=24;panel->alpha=82;v->style[E_HERO].font=38;break;
 case 2:t->radius=3;a->radius=3;t->pad=1;a->border_width=1;addr->radius=3;panel->alpha=85;panel->border_width=0;break;
 case 3:t->radius=12;a->radius=12;t->gap=6;t->pad=2;addr->radius=20;panel->radius=26;panel->alpha=78;v->style[E_HERO].font=36;break;
 case 4:t->radius=0;a->radius=0;t->pad=1;addr->radius=0;panel->radius=0;v->style[E_HERO].bold=1;v->count=1;break;
 case 5:t->radius=14;a->radius=14;t->pad=4;addr->radius=20;panel->radius=20;v->style[E_HERO].font=40;v->style[E_COPY].font=15;break;
 case 6:t->radius=5;a->radius=5;t->pad=2;addr->radius=6;panel->radius=8;panel->alpha=88;a->border_width=3;v->style[E_HERO].bold=1;break;
 case 7:t->radius=0;a->radius=0;t->gap=0;t->pad=0;a->border_width=3;addr->radius=0;panel->radius=0;v->style[E_HERO].bold=1;v->style[E_HERO].font=40;break;
 default:break;
 }
}
static const char *const chunk_names[CH_COUNT]={"Tab geometry","Tab placement","Color palette","Toolbar layout","Button geometry","Start page","Typography","Surface finish"};
static const char *const chunk_notes[CH_COUNT]={"Width, height, adaptive size, title and close rules.","Top, bottom, left or right strip.","Background, foreground and accent colors only.","Header, navigation and tools spacing and visibility.","Control sizes, padding, margins and corners.","Artwork, panel and start-page component geometry.","Text sizes and weights across the interface.","Border thickness and background opacity."};
static void copy_geometry(ElementStyle *dst,const ElementStyle *src){
 dst->w=src->w;dst->h=src->h;dst->pad=src->pad;dst->radius=src->radius;dst->gap=src->gap;dst->margin=src->margin;
}
static gboolean is_tab_element(int i){return i==E_TAB||i==E_ACTIVE||i==E_STRIP;}
static gboolean is_toolbar_element(int i){return i==E_HEADER||i==E_NAV||i==E_ADDR||i==E_TOOLS||i==E_STATUS;}
static gboolean is_button_element(int i){return (i>=E_BUTTON&&i<=E_CLOSE)||i==E_SETTINGS;}
static gboolean is_home_element(int i){return i>=E_PANEL&&i!=E_ROOT;}
/* Each field has exactly one chunk owner; applications commute. */
static void apply_chunk(SettingsState *v,const SettingsState *source,int chunk){
 if(chunk==CH_TABS){
  v->tab=source->tab;v->adaptive=source->adaptive;v->min_tab=source->min_tab;v->titles=source->titles;v->closes=source->closes;v->close_mode=source->close_mode;
  v->prefs[P_PIN_WIDTH]=source->prefs[P_PIN_WIDTH];v->prefs[P_TITLE_THRESHOLD]=source->prefs[P_TITLE_THRESHOLD];v->prefs[P_CLOSE_THRESHOLD]=source->prefs[P_CLOSE_THRESHOLD];
 }else if(chunk==CH_LAYOUT)v->position=source->position;
 else if(chunk==CH_TOOLBAR){
  v->tools=source->tools;v->count=source->count;
  const int ids[]={P_BACK,P_FORWARD,P_STOP,P_HOME,P_GO,P_SUBTITLE,P_TAB_MENU};
  for(unsigned j=0;j<G_N_ELEMENTS(ids);j++)v->prefs[ids[j]]=source->prefs[ids[j]];
 }else if(chunk==CH_HOME)v->prefs[P_SCENE]=source->prefs[P_SCENE];
 for(int i=0;i<E_COUNT;i++){
  ElementStyle *d=&v->style[i];const ElementStyle *a=&source->style[i];
  if(chunk==CH_PALETTE){g_strlcpy(d->bg,a->bg,8);g_strlcpy(d->fg,a->fg,8);g_strlcpy(d->border,a->border,8);}
  else if(chunk==CH_TYPE){d->font=a->font;d->bold=a->bold;}
  else if(chunk==CH_FINISH){d->alpha=a->alpha;d->border_width=a->border_width;}
  else if((chunk==CH_TABS&&is_tab_element(i))||(chunk==CH_TOOLBAR&&is_toolbar_element(i))||(chunk==CH_BUTTONS&&is_button_element(i))||(chunk==CH_HOME&&is_home_element(i)))copy_geometry(d,a);
 }
}
static gboolean geometry_equal(const ElementStyle *a,const ElementStyle *b){
 return a->w==b->w&&a->h==b->h&&a->pad==b->pad&&a->radius==b->radius&&a->gap==b->gap&&a->margin==b->margin;
}
static gboolean chunk_equal(const SettingsState *a,const SettingsState *b,int chunk){
 if(chunk==CH_TABS&&(a->tab.enabled!=b->tab.enabled||a->tab.width!=b->tab.width||a->tab.height!=b->tab.height||a->adaptive!=b->adaptive||a->min_tab!=b->min_tab||a->titles!=b->titles||a->closes!=b->closes||a->close_mode!=b->close_mode||a->prefs[P_PIN_WIDTH]!=b->prefs[P_PIN_WIDTH]||a->prefs[P_TITLE_THRESHOLD]!=b->prefs[P_TITLE_THRESHOLD]||a->prefs[P_CLOSE_THRESHOLD]!=b->prefs[P_CLOSE_THRESHOLD]))return FALSE;
 if(chunk==CH_LAYOUT)return a->position==b->position;
 if(chunk==CH_TOOLBAR){
  if(a->tools!=b->tools||a->count!=b->count)return FALSE;
  const int ids[]={P_BACK,P_FORWARD,P_STOP,P_HOME,P_GO,P_SUBTITLE,P_TAB_MENU};
  for(unsigned j=0;j<G_N_ELEMENTS(ids);j++)if(a->prefs[ids[j]]!=b->prefs[ids[j]])return FALSE;
 }
 if(chunk==CH_HOME&&a->prefs[P_SCENE]!=b->prefs[P_SCENE])return FALSE;
 for(int i=0;i<E_COUNT;i++){
  const ElementStyle *x=&a->style[i],*y=&b->style[i];
  if(chunk==CH_PALETTE&&(strcmp(x->bg,y->bg)||strcmp(x->fg,y->fg)||strcmp(x->border,y->border)))return FALSE;
  if(chunk==CH_TYPE&&(x->font!=y->font||x->bold!=y->bold))return FALSE;
  if(chunk==CH_FINISH&&(x->alpha!=y->alpha||x->border_width!=y->border_width))return FALSE;
  if(((chunk==CH_TABS&&is_tab_element(i))||(chunk==CH_TOOLBAR&&is_toolbar_element(i))||(chunk==CH_BUTTONS&&is_button_element(i))||(chunk==CH_HOME&&is_home_element(i)))&&!geometry_equal(x,y))return FALSE;
 }
 return TRUE;
}
static void editor_preset_selection(SettingsEditor *e){
 for(unsigned i=0;i<G_N_ELEMENTS(whole_presets);i++){
  if(!e->preset_tiles[i])continue;
  SettingsState p=settings_defaults();make_whole_preset(&p,(int)i);
  gboolean match=TRUE;
  for(int j=0;j<CH_COUNT;j++)if(!chunk_equal(&settings_state,&p,j)){match=FALSE;break;}
  GtkStyleContext *style=gtk_widget_get_style_context(e->preset_tiles[i]);
  if(match)gtk_style_context_add_class(style,"studio-active");else gtk_style_context_remove_class(style,"studio-active");
  gtk_label_set_text(GTK_LABEL(e->preset_markers[i]),match?"ACTIVE":"");
 }
}
static int chunk_match(const SettingsState *v,int chunk){
 for(unsigned i=0;i<G_N_ELEMENTS(whole_presets);i++){
  SettingsState source=settings_defaults();make_whole_preset(&source,(int)i);
  if(chunk_equal(v,&source,chunk))return (int)i;
 }
 return -1;
}
static void apply_named_chunk(SettingsState *v,int chunk,int preset){
 SettingsState source=settings_defaults();if(preset>=0)make_whole_preset(&source,preset);apply_chunk(v,&source,chunk);
}
static void preview_round_rect(cairo_t *cr,double x,double y,double w,double h,double radius){
 double r=MIN(radius,MIN(w,h)/2);if(r<=0){cairo_rectangle(cr,x,y,w,h);return;}
 cairo_new_sub_path(cr);cairo_arc(cr,x+w-r,y+r,r,-1.5707963,0);cairo_arc(cr,x+w-r,y+h-r,r,0,1.5707963);cairo_arc(cr,x+r,y+h-r,r,1.5707963,3.1415927);cairo_arc(cr,x+r,y+r,r,3.1415927,4.712389);cairo_close_path(cr);
}
static void preview_fill(cairo_t *cr,double x,double y,double w,double h,double radius,const char *color,double alpha){
 preview_round_rect(cr,x,y,w,h,radius);scene_color(cr,color,alpha);cairo_fill(cr);
}
static void preview_text(cairo_t *cr,double x,double y,const char *value,const char *color,double size,gboolean bold){
 scene_color(cr,color,1);cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,bold?CAIRO_FONT_WEIGHT_BOLD:CAIRO_FONT_WEIGHT_NORMAL);cairo_set_font_size(cr,size);cairo_move_to(cr,x,y);cairo_show_text(cr,value);
}
/* One painter for both the preset cards and the current browser. Coordinates
 * are logical units; the artwork is letterboxed, never stretched. */
static void paint_studio_browser(cairo_t *cr,double w,double h,const SettingsState *s,gboolean compact){
 const ElementStyle *root=&s->style[E_ROOT],*header=&s->style[E_HEADER],*tab=&s->style[E_TAB],*active=&s->style[E_ACTIVE],*address_style=&s->style[E_ADDR],*panel=&s->style[E_PANEL];
 double scale=h/150.;if(scale<=0||w<=0)return;
 /* Layout uses the actual available aspect ratio, not a letterboxed fixed
  * screenshot. Uniform scaling preserves circles, text and rounded corners. */
 double W=w/scale;
 if(W<240){scale=w/240.;W=240.;}
 double H=h/scale;
 scene_color(cr,root->bg,1);cairo_paint(cr);
 cairo_save(cr);cairo_scale(cr,scale,scale);
 preview_round_rect(cr,2,2,W-4,H-4,9);cairo_clip(cr);
 preview_fill(cr,2,2,W-4,H-4,9,root->bg,1);
 if(s->prefs[P_SCENE]!=1){
  GdkRGBA c;gdk_rgba_parse(&c,active->border);cairo_pattern_t *glow=cairo_pattern_create_radial(W*.72,H*.68,1,W*.72,H*.68,MAX(W*.42,120.));
  cairo_pattern_add_color_stop_rgba(glow,0,c.red,c.green,c.blue,.22);cairo_pattern_add_color_stop_rgba(glow,1,c.red,c.green,c.blue,0);cairo_set_source(cr,glow);cairo_paint(cr);cairo_pattern_destroy(glow);
  scene_color(cr,active->border,.28);
  if(s->prefs[P_SCENE]==3){cairo_set_line_width(cr,.5);for(int i=0;i<(int)(W/24)+4;i++){cairo_move_to(cr,i*24-50,50);cairo_line_to(cr,i*24,H-2);}cairo_stroke(cr);}
  else{for(int i=0;i<MIN(96,(int)(W/6));i++){cairo_arc(cr,8+(i*79)%MAX(1,(int)(W-16)),54+(i*47)%MAX(1,(int)(H-60)),i%7==0?.85:.35,0,6.2831853);cairo_fill(cr);}}
 }
 preview_fill(cr,2,2,W-4,16,0,header->bg,1);
 preview_text(cr,12,13,"A E T H E R",header->fg,8,TRUE);
 for(int i=0;i<3;i++)preview_fill(cr,W-33+i*8,8,4,4,2,header->fg,.65);
 preview_fill(cr,8,21,W-16,17,4,header->bg,1);
 double ax=13;
 const int nav[]={P_BACK,P_FORWARD,-1,P_HOME};
 const char *nav_names[]={"<",">","R","H"};
 for(int i=0;i<4;i++)if(nav[i]<0||s->prefs[nav[i]]){preview_text(cr,ax,32,nav_names[i],address_style->fg,8,TRUE);ax+=12;}
 preview_fill(cr,ax+5,23,W-ax-13,13,address_style->radius*.4,address_style->bg,1);
 preview_round_rect(cr,ax+5,23,W-ax-13,13,address_style->radius*.4);scene_color(cr,address_style->border,.55);cairo_set_line_width(cr,.6);cairo_stroke(cr);
 preview_text(cr,ax+12,32,"Search or enter an address",address_style->fg,7,FALSE);
 double tw=CLAMP(s->tab.width*.65,23,MIN(120.,(W-30)/3)),th=CLAMP(s->tab.height*.50,11,24);int pos=s->position;
 if(pos==1||pos==2)tw=CLAMP(tw,23,76);
 for(int j=0;j<3;j++){
  double x=pos==1?8:pos==2?W-8-tw:8+j*(tw+3),y=pos==3?H-8-th:42+((pos==1||pos==2)?j*(th+3):0);
  const ElementStyle *a=j?tab:active;double rad=MIN(a->radius*.45,th/2);
  preview_fill(cr,x,y,tw,th,rad,a->bg,1);
  if(a->border_width){preview_round_rect(cr,x,y,tw,th,rad);scene_color(cr,a->border,j?.38:.95);cairo_set_line_width(cr,CLAMP(a->border_width*.45,.5,1.5));cairo_stroke(cr);}
  preview_fill(cr,x+5,y+th/2-1.6,3.2,3.2,1.6,a->fg,.85);
  if(s->titles&&tw>38)preview_text(cr,x+11,y+th/2+2,j==0?"Home":j==1?"Explore":"New tab",a->fg,7,FALSE);
 }
 double left=pos==1?tw+15:12,right=pos==2?W-15-tw:W-12,mid=(left+right)/2;
 double pw=MIN(compact?208.:270.,right-left-8),px=mid-pw/2,py=pos==3?55:MAX(69.,(H-51)*.77);
 if(s->prefs[P_SCENE]==1&&s->tab.width==50)pw=MIN(pw,160.);
 px=mid-pw/2;
 preview_fill(cr,px,py,pw,48,MIN(panel->radius*.5,12),panel->bg,panel->alpha/100.);
 if(panel->border_width){preview_round_rect(cr,px,py,pw,48,MIN(panel->radius*.5,12));scene_color(cr,panel->border,.55);cairo_set_line_width(cr,.6);cairo_stroke(cr);}
 preview_text(cr,px+11,py+12,"A E T H E R",s->style[E_BRAND].fg,7,TRUE);
 preview_text(cr,px+11,py+27,"Beyond the horizon.",s->style[E_HERO].fg,compact?10:12,TRUE);
 preview_fill(cr,px+11,py+33,pw*.32,8,3,active->bg,1);
 preview_fill(cr,px+15+pw*.32,py+33,pw*.28,8,3,active->bg,.7);
 if(s->prefs[P_SCENE]!=1&&pw>=195){
  GdkRGBA c;gdk_rgba_parse(&c,active->border);double ox=px+pw-27,oy=py+25;
  cairo_pattern_t *orb=cairo_pattern_create_radial(ox-4,oy-6,0,ox,oy,16);
  cairo_pattern_add_color_stop_rgba(orb,0,c.red,c.green,c.blue,1);cairo_pattern_add_color_stop_rgba(orb,1,c.red,c.green,c.blue,.08);
  cairo_arc(cr,ox,oy,16,0,6.2831853);cairo_set_source(cr,orb);cairo_fill(cr);cairo_pattern_destroy(orb);
  scene_color(cr,active->border,.8);cairo_arc(cr,ox,oy,16,0,6.2831853);cairo_set_line_width(cr,.7);cairo_stroke(cr);
 }
 preview_round_rect(cr,2.5,2.5,W-5,H-5,9);scene_color(cr,active->border,.48);cairo_set_line_width(cr,.85);cairo_stroke(cr);
 cairo_restore(cr);
}
static gboolean whole_thumbnail(GtkWidget *w,cairo_t *cr,gpointer data){
 SettingsState v=settings_defaults();make_whole_preset(&v,GPOINTER_TO_INT(data));
 paint_studio_browser(cr,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w),&v,TRUE);return FALSE;
}
static gboolean mixed_thumbnail(GtkWidget *w,cairo_t *cr,gpointer unused){
 (void)unused;paint_studio_browser(cr,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w),&settings_state,FALSE);return FALSE;
}
static void editor_chunk_sync(SettingsEditor *e){
 if(!e->chunk_preview||e->category!=CAT_CHUNKS)return;
 e->busy=1;int matches=0;
 for(int i=0;i<CH_COUNT;i++){int source=chunk_match(&settings_state,i);gtk_combo_box_set_active(GTK_COMBO_BOX(e->chunk[i]),source<0?0:source+1);if(source>=0)matches++;}
 char summary[100];g_snprintf(summary,sizeof summary,"%d preset-matched chunks · %d custom chunks",matches,CH_COUNT-matches);
 gtk_label_set_text(GTK_LABEL(e->chunk_summary),summary);gtk_widget_queue_draw(e->chunk_preview);e->busy=0;
}
static void editor_chunk_change(GtkComboBox *w,gpointer data){
 SettingsEditor *e=data;if(e->busy)return;int chunk=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"chunk"));int choice=gtk_combo_box_get_active(w);
 if(chunk<0||chunk>=CH_COUNT)return;
 if(choice<=0){editor_chunk_sync(e);return;}
 apply_named_chunk(&settings_state,chunk,choice-1);chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_chunk_reset(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int chunk=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"chunk"));
 if(chunk<0||chunk>=CH_COUNT)return;
 apply_named_chunk(&settings_state,chunk,-1);chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_chunk_shuffle(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;
 for(int i=0;i<CH_COUNT;i++)if(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->chunk_lock[i])))apply_named_chunk(&settings_state,i,g_random_int_range(0,(gint)G_N_ELEMENTS(whole_presets)));
 chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_whole(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int i=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"whole"));
 if(i<0||i>=(int)G_N_ELEMENTS(whole_presets))return;
 make_whole_preset(&settings_state,i);chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_theme(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int preset=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"preset"));
 if(preset<0||preset>4)return;
 apply_theme_preset(preset);chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_reset_appearance(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;SettingsState d=settings_defaults();
 memcpy(settings_state.style,d.style,sizeof d.style);settings_state.tab=d.tab;
 chrome_apply(settings_state.tab);editor_sync(e);
}
static void editor_profile_sync(SettingsEditor *e){
 int i=gtk_combo_box_get_active(GTK_COMBO_BOX(e->profile_slot));if(i<0||i>=APPEARANCE_SLOTS)return;
 AppearanceSlot *p=&settings_state.slots[i];gtk_entry_set_text(GTK_ENTRY(e->profile_name),p->used?p->name:"");
 gtk_widget_set_sensitive(e->profile_load,p->used);gtk_widget_set_sensitive(e->profile_delete,p->used);gtk_widget_set_sensitive(e->profile_export,p->used&&!private_mode);
 gtk_label_set_text(GTK_LABEL(e->profile_status),p->used?"Saved in this settings draft.":"Empty profile slot.");
}
static void editor_profile_select(GtkWidget *w,gpointer data){(void)w;editor_profile_sync(data);}
static void editor_profile_action(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;int i=gtk_combo_box_get_active(GTK_COMBO_BOX(e->profile_slot));if(i<0||i>=APPEARANCE_SLOTS)return;
 int action=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"profile-action"));AppearanceSlot *p=&settings_state.slots[i];
 if(action==0){
  const char *name=gtk_entry_get_text(GTK_ENTRY(e->profile_name));
  if(!profile_name_valid(name)){gtk_label_set_text(GTK_LABEL(e->profile_status),"Enter a name of 1–24 characters.");return;}
  capture_appearance(p,&settings_state,name);
 }else if(action==1&&p->used){restore_appearance(&settings_state,p);chrome_apply(settings_state.tab);}
 else if(action==2){memset(p,0,sizeof *p);}
 editor_sync(e);
 gtk_label_set_text(GTK_LABEL(e->profile_status),action==0?"Captured. Save to keep this profile.":action==1?"Preview applied. Save to keep changes.":"Removed from draft. Save to commit.");
}
static void editor_profile_file(GtkWidget *w,gpointer data){
 SettingsEditor *e=data;if(private_mode)return;
 int slot=gtk_combo_box_get_active(GTK_COMBO_BOX(e->profile_slot));if(slot<0||slot>=APPEARANCE_SLOTS)return;
 gboolean exporting=w==e->profile_export;AppearanceSlot *p=&settings_state.slots[slot];if(exporting&&!p->used)return;
 GtkWidget *dlg=gtk_file_chooser_dialog_new(exporting?"Export appearance profile":"Import appearance profile",GTK_WINDOW(e->dialog),exporting?GTK_FILE_CHOOSER_ACTION_SAVE:GTK_FILE_CHOOSER_ACTION_OPEN,"Cancel",GTK_RESPONSE_CANCEL,exporting?"Export new file":"Import",GTK_RESPONSE_ACCEPT,NULL);
 GtkFileChooser *chooser=GTK_FILE_CHOOSER(dlg);gtk_file_chooser_set_local_only(chooser,TRUE);
 GtkFileFilter *filter=gtk_file_filter_new();gtk_file_filter_set_name(filter,"Aether appearance (*.aether-theme)");gtk_file_filter_add_pattern(filter,"*.aether-theme");gtk_file_chooser_add_filter(chooser,filter);
 if(exporting)gtk_file_chooser_set_current_name(chooser,"appearance.aether-theme");
 if(gtk_dialog_run(GTK_DIALOG(dlg))==GTK_RESPONSE_ACCEPT){
  char *path=gtk_file_chooser_get_filename(chooser);
  if(exporting){gboolean ok=path&&export_appearance(path,p);gtk_label_set_text(GTK_LABEL(e->profile_status),ok?"Profile exported.":"Export failed. Select a new file; existing files are not overwritten.");}
  else{
   AppearanceSlot imported={0};
   if(path&&import_appearance(path,&imported)){*p=imported;editor_profile_sync(e);gtk_label_set_text(GTK_LABEL(e->profile_status),"Imported into this slot. Apply to preview, then Save to keep.");}
   else gtk_label_set_text(GTK_LABEL(e->profile_status),"Invalid or unreadable appearance profile. Nothing changed.");
  }
  g_free(path);
 }
 gtk_widget_destroy(dlg);editor_status(e);
}
static int confirm_settings_exit(GtkWidget *parent){
 GtkWidget *prompt=gtk_message_dialog_new(GTK_WINDOW(parent),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,"%s","You have unsaved settings changes.");
 gtk_widget_set_name(prompt,"aether-settings-unsaved");
 gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(prompt),"%s","Save your changes, discard them, or keep editing. Your current preview stays intact if you continue editing.");
 gtk_dialog_add_buttons(GTK_DIALOG(prompt),"Keep editing",GTK_RESPONSE_CANCEL,"Discard changes",GTK_RESPONSE_REJECT,"Save changes",GTK_RESPONSE_ACCEPT,NULL);
 gtk_dialog_set_default_response(GTK_DIALOG(prompt),GTK_RESPONSE_CANCEL);int response=gtk_dialog_run(GTK_DIALOG(prompt));gtk_widget_destroy(prompt);return response;
}
static void flush_editor_inputs(SettingsEditor *e){
 gtk_spin_button_update(GTK_SPIN_BUTTON(e->resize_width));gtk_spin_button_update(GTK_SPIN_BUTTON(e->resize_height));
 if(e->selected>=0&&e->selected<E_COUNT)for(int j=0;j<10;j++)if(gtk_widget_get_visible(e->row[j]))gtk_spin_button_update(GTK_SPIN_BUTTON(e->spin[j]));
 for(int p=0;p<P_COUNT;p++)if(pref_is_spin(p))gtk_spin_button_update(GTK_SPIN_BUTTON(e->pref[p]));
 gtk_spin_button_update(GTK_SPIN_BUTTON(e->minimum));gtk_spin_button_update(GTK_SPIN_BUTTON(e->delay));
}
static void editor_resize_controls(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;if(e->busy)return;
 resize_put(&settings_state,"stop-resizing",gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(e->resize_width)),gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(e->resize_height)));
 chrome_apply(settings_state.tab);editor_status(e);
}
static void editor_resize_reset(GtkWidget *w,gpointer data){
 (void)w;SettingsEditor *e=data;memset(settings_state.sizes,0,sizeof settings_state.sizes);
 chrome_apply(settings_state.tab);editor_sync(e);
}
static void chrome_edit(GtkWidget *widget,gpointer data){
 (void)widget;(void)data;SettingsState before=settings_state;SettingsEditor e={0};e.selected=-1;e.baseline=&before;
 e.dialog=gtk_dialog_new();gtk_window_set_title(GTK_WINDOW(e.dialog),"Aether · Settings");gtk_window_set_transient_for(GTK_WINDOW(e.dialog),GTK_WINDOW(window));gtk_window_set_modal(GTK_WINDOW(e.dialog),TRUE);gtk_window_set_destroy_with_parent(GTK_WINDOW(e.dialog),TRUE);
 gtk_widget_set_name(e.dialog,"aether-settings");gtk_window_set_default_size(GTK_WINDOW(e.dialog),850,600);
 GtkWidget *studio_header=gtk_header_bar_new();gtk_widget_set_name(studio_header,"studio-header");gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(studio_header),TRUE);gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(studio_header),FALSE);
 GtkWidget *brand=gtk_label_new("✧  A E T H E R    /    S T U D I O");gtk_widget_set_name(brand,"studio-brand");gtk_header_bar_set_custom_title(GTK_HEADER_BAR(studio_header),brand);gtk_window_set_titlebar(GTK_WINDOW(e.dialog),studio_header);
 GtkWidget *content=gtk_dialog_get_content_area(GTK_DIALOG(e.dialog)),*shell=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,12);
 gtk_container_set_border_width(GTK_CONTAINER(content),9);gtk_box_pack_start(GTK_BOX(content),shell,TRUE,TRUE,0);
 GtkWidget *footer=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);gtk_widget_set_name(footer,"studio-footer");e.studio_state=editor_label("");gtk_widget_set_name(e.studio_state,"studio-state");gtk_box_pack_start(GTK_BOX(footer),e.studio_state,TRUE,TRUE,0);
 const char *footer_names[]={"Save & close","Apply","Cancel","Reset all"},*footer_ids[]={"studio-save","studio-apply","studio-cancel","studio-reset"};const int footer_responses[]={GTK_RESPONSE_ACCEPT,GTK_RESPONSE_APPLY,GTK_RESPONSE_CANCEL,GTK_RESPONSE_REJECT};
 for(int i=0;i<4;i++){
  GtkWidget *action=gtk_button_new_with_label(footer_names[i]);gtk_widget_set_name(action,footer_ids[i]);g_object_set_data(G_OBJECT(action),"response",GINT_TO_POINTER(footer_responses[i]));g_signal_connect(action,"clicked",G_CALLBACK(editor_action),e.dialog);gtk_box_pack_end(GTK_BOX(footer),action,FALSE,FALSE,0);
 }
 gtk_box_pack_start(GTK_BOX(content),footer,FALSE,FALSE,0);
 GtkWidget *side=gtk_box_new(GTK_ORIENTATION_VERTICAL,6),*scroll=gtk_scrolled_window_new(NULL,NULL);gtk_widget_set_size_request(side,184,-1);gtk_widget_set_name(side,"studio-sidebar");
 e.search=gtk_search_entry_new();gtk_widget_set_name(e.search,"studio-search");gtk_entry_set_placeholder_text(GTK_ENTRY(e.search),"Find a setting");gtk_box_pack_start(GTK_BOX(side),e.search,FALSE,FALSE,0);
 e.show_advanced=gtk_check_button_new_with_label("Show all settings");
 gtk_widget_set_name(e.show_advanced,"simple-show-all");
 gtk_box_pack_start(GTK_BOX(side),e.show_advanced,FALSE,FALSE,0);
 g_signal_connect(e.show_advanced,"toggled",G_CALLBACK(editor_show_advanced),&e);
 e.list=gtk_list_box_new();gtk_widget_set_name(e.list,"studio-nav");gtk_list_box_set_selection_mode(GTK_LIST_BOX(e.list),GTK_SELECTION_SINGLE);GtkWidget *no_results=editor_label("No matching settings. Try another term.");gtk_widget_set_margin_top(no_results,12);gtk_list_box_set_placeholder(GTK_LIST_BOX(e.list),no_results);gtk_container_add(GTK_CONTAINER(scroll),e.list);gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);gtk_box_pack_start(GTK_BOX(side),scroll,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(shell),side,FALSE,FALSE,0);
 GtkWidget *main=gtk_box_new(GTK_ORIENTATION_VERTICAL,7);gtk_widget_set_name(main,"studio-content");gtk_box_pack_start(GTK_BOX(shell),main,TRUE,TRUE,0);
 e.studio_subtitle=editor_label("IDENTITY");gtk_widget_set_name(e.studio_subtitle,"studio-subtitle");gtk_box_pack_start(GTK_BOX(main),e.studio_subtitle,FALSE,FALSE,0);
 e.studio_title=editor_label("Entire Browser");gtk_widget_set_name(e.studio_title,"studio-title");gtk_box_pack_start(GTK_BOX(main),e.studio_title,FALSE,FALSE,0);
 e.studio_preview=gtk_drawing_area_new();gtk_widget_set_name(e.studio_preview,"studio-preview");gtk_widget_set_size_request(e.studio_preview,260,122);g_signal_connect(e.studio_preview,"draw",G_CALLBACK(mixed_thumbnail),NULL);gtk_box_pack_start(GTK_BOX(main),e.studio_preview,FALSE,FALSE,0);
 e.stack=gtk_stack_new();gtk_stack_set_homogeneous(GTK_STACK(e.stack),FALSE);
 GtkWidget *inspector_scroll=gtk_scrolled_window_new(NULL,NULL);e.studio_scroll=inspector_scroll;gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(inspector_scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);gtk_container_add(GTK_CONTAINER(inspector_scroll),e.stack);gtk_box_pack_start(GTK_BOX(main),inspector_scroll,TRUE,TRUE,0);
 GtkWidget *appearance=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);gtk_container_set_border_width(GTK_CONTAINER(appearance),10);
 e.elements=gtk_combo_box_text_new();editor_row(appearance,"Element",e.elements);g_signal_connect(e.elements,"changed",G_CALLBACK(editor_element),&e);
 e.heading=editor_label("Appearance");gtk_widget_set_name(e.heading,"settings-heading");gtk_box_pack_start(GTK_BOX(appearance),e.heading,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(appearance),editor_label("Changes preview live. Dimensions are logical pixels; native minimum sizes still apply."),FALSE,FALSE,0);
 const char *names[]={"Width (px)","Height (px)","Padding / tab gap (px)","Corner radius (px)","Text size (px)","Internal spacing (px)","Outer margin (px)","Border thickness (px)","Background opacity (%)","Bold text (0/1)"};
 const int low[]={0,0,0,0,8,0,0,0,0,0},high[]={600,160,40,80,40,30,30,8,100,1};
 e.advanced=gtk_check_button_new_with_label("Advanced element styling");gtk_box_pack_start(GTK_BOX(appearance),e.advanced,FALSE,FALSE,0);g_signal_connect(e.advanced,"toggled",G_CALLBACK(editor_advanced),&e);
 for(int j=0;j<10;j++){
  e.spin[j]=gtk_spin_button_new_with_range(low[j],high[j],1);g_object_set_data(G_OBJECT(e.spin[j]),"property",GINT_TO_POINTER(j));
  e.row[j]=editor_row(appearance,names[j],e.spin[j]);g_signal_connect(e.spin[j],"value-changed",G_CALLBACK(editor_geometry),&e);
 }
 gtk_box_pack_start(GTK_BOX(appearance),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,3);
 const char *colors[]={"Background","Text","Border"};
 for(int j=0;j<3;j++){
  e.color[j]=gtk_color_button_new();gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(e.color[j]),FALSE);g_object_set_data(G_OBJECT(e.color[j]),"property",GINT_TO_POINTER(j));
  editor_row(appearance,colors[j],e.color[j]);g_signal_connect(e.color[j],"color-set",G_CALLBACK(editor_color),&e);
 }
 GtkWidget *reset=gtk_button_new_with_label("Reset this element");g_signal_connect(reset,"clicked",G_CALLBACK(editor_reset_element),&e);gtk_box_pack_start(GTK_BOX(appearance),reset,FALSE,FALSE,0);
 gtk_stack_add_named(GTK_STACK(e.stack),appearance,"appearance");
 e.layout=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(e.layout),10);gtk_box_pack_start(GTK_BOX(e.layout),editor_label("Layout and visibility"),FALSE,FALSE,0);
 e.tools=gtk_check_button_new_with_label("Show separate session toolbar");e.titles=gtk_check_button_new_with_label("Show tab titles when they fit");e.closes=gtk_check_button_new_with_label("Show tab close buttons when they fit");e.count=gtk_check_button_new_with_label("Show tab counter");
 GtkWidget *checks[]={e.tools,e.titles,e.closes,e.count};
 for(int j=0;j<4;j++){gtk_box_pack_start(GTK_BOX(e.layout),checks[j],FALSE,FALSE,0);g_signal_connect(checks[j],"toggled",G_CALLBACK(editor_layout),&e);}
 e.position=gtk_combo_box_text_new();const char *positions[]={"Top","Left","Right","Bottom"};for(int j=0;j<4;j++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e.position),positions[j]);
 editor_row(e.layout,"Tab strip location",e.position);g_signal_connect(e.position,"changed",G_CALLBACK(editor_layout),&e);
 const char *densities[]={"Ultra compact","Compact","Comfortable","50 × 50 squares","Custom"};
 e.density=editor_combo(densities,5);editor_row(e.layout,"Tab density",e.density);
 e.adaptive=gtk_check_button_new_with_label("Adapt tab widths to available space");gtk_box_pack_start(GTK_BOX(e.layout),e.adaptive,FALSE,FALSE,0);
 e.minimum=gtk_spin_button_new_with_range(32,600,1);editor_row(e.layout,"Minimum adaptive width (px)",e.minimum);
 const char *close_modes[]={"Always","Active tab only","Never"};e.close_mode=editor_combo(close_modes,3);editor_row(e.layout,"Close button",e.close_mode);
 const char *positions_new[]={"End of strip","Next to current"};e.new_position=editor_combo(positions_new,2);editor_row(e.layout,"New tab placement",e.new_position);
 gtk_box_pack_start(GTK_BOX(e.layout),editor_label("Compact tabs hide their titles and close buttons when narrow. Ctrl+W closes, Ctrl+Tab switches, Ctrl+T creates."),FALSE,FALSE,0);
 gtk_stack_add_named(GTK_STACK(e.stack),e.layout,"layout");
 GtkWidget *general=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(general),10);
 gtk_box_pack_start(GTK_BOX(general),editor_label("Startup, session and performance preferences"),FALSE,FALSE,0);
 e.startup=gtk_check_button_new_with_label("Restore previous tabs on startup");e.autosave=gtk_check_button_new_with_label("Save open tabs automatically");
 gtk_box_pack_start(GTK_BOX(general),e.startup,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(general),e.autosave,FALSE,FALSE,0);
 e.delay=gtk_spin_button_new_with_range(250,10000,250);editor_row(general,"Checkpoint delay (ms)",e.delay);
 const char *renderers[]={"System default","Text / software","Calibrated text","Media / system"};e.render=editor_combo(renderers,4);editor_row(general,"Default new tab renderer",e.render);
 gtk_widget_set_sensitive(e.startup,!private_mode);gtk_widget_set_sensitive(e.autosave,!private_mode);
 gtk_box_pack_start(GTK_BOX(general),editor_label("Session changes apply after Save. Restored tabs stay suspended. Renderer choice applies to new tabs, never to an existing live page."),FALSE,FALSE,0);
 gtk_stack_add_named(GTK_STACK(e.stack),general,"general");
 const char *page_names[]={"web","privacy","startup","navigation-behavior","tab-actions","scene","performance"};
 const char *page_titles[]={"Web content & search","Privacy, downloads & network activity","Startup & tab actions","Navigation controls","Tab management","Start page artwork","Renderer & resource budgets"};
 const char *page_notes[]={"Search is explicit: prefix a query with ?. Default zoom applies to newly opened web views.","Changes apply after Save; existing pages keep their content settings. Private downloads remain blocked, and TLS and origin protections are unchanged.","Fullscreen applies next launch. Auto-resume loads only the selected suspended tab, including on startup. Unselected restored tabs remain asleep. Turning it off restores the manual Resume button. Disabling close confirmation may discard unsaved forms.","Hide redundant buttons; the address bar, connection indicator and Settings remain available. Enter navigates, Ctrl+L focuses the address.","Pin and reopen state is session-only. Ctrl+Shift+P pins; Ctrl+Shift+D duplicates a URL as suspended; Ctrl+Shift+T reopens; Ctrl+Shift+F finds tabs. Private mode never records closed URLs.","Artwork is native, static and uses your chosen colors. No web renderer, animation timer or download.","Compositor applies to new general web views; page cache, scrolling and WebGL apply to newly created web views after Save. Resource cache changes apply on restart. Limits never force-close live pages; explicit text/media modes keep their own compositor policy. Reduced caching may slow navigation. Optional engine warmup moves context initialization into idle startup time; it does not open or preload any website. Private WebGL stays disabled."};
 GtkWidget *pages[7];
 for(int j=0;j<7;j++){pages[j]=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(pages[j]),10);GtkWidget *heading=editor_label(page_titles[j]);gtk_widget_set_name(heading,"settings-heading");gtk_box_pack_start(GTK_BOX(pages[j]),heading,FALSE,FALSE,0);gtk_stack_add_named(GTK_STACK(e.stack),pages[j],page_names[j]);}
 for(int p=0;p<P_COUNT;p++){
  GtkWidget *w=NULL,*box=p==P_SIMPLE?side:pages[pref_defs[p].page];const char *signal="toggled";
  if(p==P_SEARCH){const char *engines[]={"DuckDuckGo","Google","Bing","Brave Search"};w=editor_combo(engines,4);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(p==P_ACCEL){const char *modes[]={"System default","Prefer hardware acceleration","Software compositor"};w=editor_combo(modes,3);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(p==P_PAGE_EFFECTS){const char *effects[]={"Original website visuals","Reduce backdrop blur","Reduce blur and CSS motion"};w=editor_combo(effects,3);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(p==P_CACHE_MODEL){const char *models[]={"Web browser (default)","Moderate cache","Minimal cache"};w=editor_combo(models,3);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(p==P_SCENE){const char *art[]={"Celestial","Plain","Starfield glow","Diagonal grid"};w=editor_combo(art,4);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(p==P_CLOSE_FOCUS){const char *focus[]={"Browser default","Left neighbor","Right neighbor"};w=editor_combo(focus,3);signal="changed";editor_row(box,pref_defs[p].label,w);}
  else if(pref_is_spin(p)){w=gtk_spin_button_new_with_range(pref_defs[p].lo,pref_defs[p].hi,1);signal="value-changed";editor_row(box,pref_defs[p].label,w);}
  else{w=gtk_check_button_new_with_label(pref_defs[p].label);gtk_box_pack_start(GTK_BOX(box),w,FALSE,FALSE,0);}
  if(p==P_SIMPLE){
   gtk_widget_set_name(w,"simple-view-toggle");gtk_box_reorder_child(GTK_BOX(side),w,0);
   gtk_widget_set_tooltip_text(w,"Simple View for anyone. Keep the basics and tuck away advanced options. Uncheck to restore your layout.");
  }
  e.pref[p]=w;g_object_set_data(G_OBJECT(w),"pref-index",GINT_TO_POINTER(p));g_signal_connect(w,signal,G_CALLBACK(editor_pref),&e);
  if(private_mode&&(p==P_DOWNLOAD||p==P_PALETTE||p==P_REMEMBER_CLOSED||p==P_WEBGL))gtk_widget_set_sensitive(w,FALSE);
 }
 GtkWidget *resolution=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4);
 const char *res_names[]={"720p","1080p","1440p","4K"};
 for(int i=0;i<4;i++){
  GtkWidget *preset=gtk_button_new_with_label(res_names[i]);
  g_object_set_data(G_OBJECT(preset),"resolution-preset",GINT_TO_POINTER(i));
  g_signal_connect(preset,"clicked",G_CALLBACK(editor_resolution_preset),&e);
  gtk_box_pack_start(GTK_BOX(resolution),preset,TRUE,TRUE,0);
 }
 gtk_box_pack_start(GTK_BOX(pages[2]),resolution,FALSE,FALSE,0);gtk_box_reorder_child(GTK_BOX(pages[2]),resolution,1);
 GdkWindow *display_window=gtk_widget_get_window(window);
 GdkDisplay *display=gtk_widget_get_display(window);
 GdkMonitor *monitor=display_window?gdk_display_get_monitor_at_window(display,display_window):gdk_display_get_primary_monitor(display);
 char display_info[256]="Monitor information unavailable. Physical mode is controlled by the desktop.";
 if(monitor){
  GdkRectangle geometry;gdk_monitor_get_geometry(monitor,&geometry);
  int refresh=gdk_monitor_get_refresh_rate(monitor);
  snprintf(display_info,sizeof display_info,"Current monitor: %d × %d logical pixels | scale %dx | refresh %s%.3g Hz. Desktop controls physical resolution; presets set next-launch window size.",geometry.width,geometry.height,gdk_monitor_get_scale_factor(monitor),refresh>0?"":"unknown / ",refresh/1000.0);
 }
 gtk_box_pack_start(GTK_BOX(pages[2]),editor_label(display_info),FALSE,FALSE,0);
 GtkWidget *folder_box=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);e.download_folder=gtk_entry_new();gtk_editable_set_editable(GTK_EDITABLE(e.download_folder),FALSE);gtk_entry_set_placeholder_text(GTK_ENTRY(e.download_folder),"System Downloads");
 gtk_box_pack_start(GTK_BOX(folder_box),e.download_folder,TRUE,TRUE,0);
 GtkWidget *choose=gtk_button_new_with_label("Choose"),*clear=gtk_button_new_with_label("Reset");
 gtk_box_pack_start(GTK_BOX(folder_box),choose,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(folder_box),clear,FALSE,FALSE,0);
 g_signal_connect(choose,"clicked",G_CALLBACK(editor_download_folder),&e);g_signal_connect(clear,"clicked",G_CALLBACK(editor_download_reset),&e);
 GtkWidget *runtime_auth=editor_label("Sign-in compatibility · no live web view");Tab *current=active();if(current&&current->view){gboolean js=FALSE;void *actual_settings=wk.settings(current->view);if(actual_settings)g_object_get(G_OBJECT(actual_settings),"enable-javascript",&js,NULL);char summary[240];g_snprintf(summary,sizeof summary,"Current web view: JavaScript %s · blocked popups %u · blocked navigations %u. Counts cover this tab lifetime, not a diagnosis of a particular website.",js?"enabled":"disabled",current->blocked_popups,current->blocked_navigation);gtk_label_set_text(GTK_LABEL(runtime_auth),summary);}gtk_box_pack_start(GTK_BOX(pages[1]),runtime_auth,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(pages[1]),editor_label("Google and other identity providers may restrict sign-in in WebKit-based browsers. Aether does not override provider security restrictions."),FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(pages[1]),editor_label("Default download folder · every download still asks"),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(pages[1]),folder_box,FALSE,FALSE,0);gtk_widget_set_sensitive(folder_box,!private_mode);
 for(int j=0;j<7;j++)gtk_box_pack_start(GTK_BOX(pages[j]),editor_label(page_notes[j]),FALSE,FALSE,4);
 GtkWidget *performance_choices=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);
 const char *performance_names[]={"Balanced","GPU preference","Memory saver"};
 for(int j=0;j<3;j++){GtkWidget *choice=gtk_button_new_with_label(performance_names[j]);g_object_set_data(G_OBJECT(choice),"performance-preset",GINT_TO_POINTER(j));g_signal_connect(choice,"clicked",G_CALLBACK(editor_performance_preset),&e);gtk_box_pack_start(GTK_BOX(performance_choices),choice,TRUE,TRUE,0);}
 gtk_box_pack_start(GTK_BOX(pages[6]),performance_choices,FALSE,FALSE,0);
 gtk_box_reorder_child(GTK_BOX(pages[6]),performance_choices,1);
 gtk_box_pack_start(GTK_BOX(pages[6]),editor_label("Memory saver limits new live views to eight and reduces caching. GPU preference is an experiment, not guaranteed acceleration. Balanced restores default performance preferences."),FALSE,FALSE,0);
 char live_summary[100];g_snprintf(live_summary,sizeof live_summary,"%u live web views / %d open tabs",live_views,gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)));gtk_box_pack_start(GTK_BOX(pages[6]),editor_label(live_summary),FALSE,FALSE,0);
 editor_action_add(pages[6],e.dialog,"Suspend quiet background tabs…",112,live_views>1);
 editor_action_add(pages[4],e.dialog,active()&&active()->pinned?"Unpin active tab":"Pin active tab",108,active()!=NULL);
 editor_action_add(pages[4],e.dialog,"Duplicate active tab URL",109,active()&&secure_web_url(active()->url));
 editor_action_add(pages[4],e.dialog,"Reopen last closed tab",110,!private_mode&&closed_tab_count>0);
 editor_action_add(pages[4],e.dialog,"Find an open tab",111,TRUE);
 GtkWidget *themes=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(themes),10);
 GtkWidget *theme_heading=editor_label("Appearance palettes");gtk_style_context_add_class(gtk_widget_get_style_context(theme_heading),"studio-section");gtk_box_pack_start(GTK_BOX(themes),theme_heading,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(themes),editor_label("Change colors without resetting dimensions, tab behavior or browser preferences. Fine-tune every element afterwards."),FALSE,FALSE,0);
 const char *theme_names[]={"Original Aether","Obsidian","Deep Ocean","Emerald","Nebula"};
 const char *swatches[]={"#392b52","#303034","#21455C","#285443","#503363"};
 for(int j=0;j<5;j++){
  GtkWidget *b=gtk_button_new_with_label("Apply palette"),*row=editor_row(themes,theme_names[j],b);
  GtkWidget *sample=gtk_label_new(NULL);char *markup=g_markup_printf_escaped("<span foreground='%s' size='xx-large'>●</span>",swatches[j]);gtk_label_set_markup(GTK_LABEL(sample),markup);g_free(markup);gtk_box_pack_start(GTK_BOX(row),sample,FALSE,FALSE,2);
  g_object_set_data(G_OBJECT(b),"preset",GINT_TO_POINTER(j));g_signal_connect(b,"clicked",G_CALLBACK(editor_theme),&e);
 }
 GtkWidget *reset_appearance=gtk_button_new_with_label("Reset appearance only");gtk_box_pack_start(GTK_BOX(themes),reset_appearance,FALSE,FALSE,0);g_signal_connect(reset_appearance,"clicked",G_CALLBACK(editor_reset_appearance),&e);
 gtk_box_pack_start(GTK_BOX(themes),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,5);
 gtk_box_pack_start(GTK_BOX(themes),editor_label("Your appearance profiles"),FALSE,FALSE,0);
 const char *slots[]={"Slot 1","Slot 2","Slot 3"};e.profile_slot=editor_combo(slots,APPEARANCE_SLOTS);editor_row(themes,"Profile slot",e.profile_slot);
 e.profile_name=gtk_entry_new();gtk_entry_set_max_length(GTK_ENTRY(e.profile_name),24);gtk_entry_set_placeholder_text(GTK_ENTRY(e.profile_name),"Name your layout");editor_row(themes,"Profile name",e.profile_name);
 GtkWidget *profile_buttons=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5),*capture=gtk_button_new_with_label("Capture current");
 e.profile_load=gtk_button_new_with_label("Apply");e.profile_delete=gtk_button_new_with_label("Delete");
 GtkWidget *profile_actions[]={capture,e.profile_load,e.profile_delete};
 for(int j=0;j<3;j++){gtk_box_pack_start(GTK_BOX(profile_buttons),profile_actions[j],TRUE,TRUE,0);g_object_set_data(G_OBJECT(profile_actions[j]),"profile-action",GINT_TO_POINTER(j));g_signal_connect(profile_actions[j],"clicked",G_CALLBACK(editor_profile_action),&e);}
 gtk_box_pack_start(GTK_BOX(themes),profile_buttons,FALSE,FALSE,0);
 GtkWidget *file_buttons=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5),*import=gtk_button_new_with_label("Import to slot");e.profile_export=gtk_button_new_with_label("Export profile");
 gtk_box_pack_start(GTK_BOX(file_buttons),import,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(file_buttons),e.profile_export,TRUE,TRUE,0);gtk_box_pack_start(GTK_BOX(themes),file_buttons,FALSE,FALSE,0);
 gtk_widget_set_sensitive(import,!private_mode);gtk_widget_set_sensitive(e.profile_export,FALSE);g_signal_connect(import,"clicked",G_CALLBACK(editor_profile_file),&e);g_signal_connect(e.profile_export,"clicked",G_CALLBACK(editor_profile_file),&e);
 e.profile_status=editor_label("Profiles contain appearance and visibility only, never browsing data or privacy settings.");gtk_box_pack_start(GTK_BOX(themes),e.profile_status,FALSE,FALSE,0);
 gtk_combo_box_set_active(GTK_COMBO_BOX(e.profile_slot),0);g_signal_connect(e.profile_slot,"changed",G_CALLBACK(editor_profile_select),&e);
 gtk_widget_set_sensitive(e.profile_load,FALSE);gtk_widget_set_sensitive(e.profile_delete,FALSE);
 gtk_stack_add_named(GTK_STACK(e.stack),themes,"themes");
 GtkWidget *whole=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);gtk_container_set_border_width(GTK_CONTAINER(whole),2);
 gtk_box_pack_start(GTK_BOX(whole),editor_label("Choose your visual identity. Mix and fine-tune any part afterward."),FALSE,FALSE,0);
 GtkWidget *gallery=gtk_grid_new();gtk_grid_set_column_spacing(GTK_GRID(gallery),8);gtk_grid_set_row_spacing(GTK_GRID(gallery),8);gtk_grid_set_column_homogeneous(GTK_GRID(gallery),TRUE);
 for(unsigned i=0;i<G_N_ELEMENTS(whole_presets);i++){
  GtkWidget *b=gtk_button_new(),*tile=gtk_box_new(GTK_ORIENTATION_VERTICAL,5),*art=gtk_drawing_area_new();
  gtk_container_set_border_width(GTK_CONTAINER(tile),3);gtk_widget_set_size_request(art,150,82);g_signal_connect(art,"draw",G_CALLBACK(whole_thumbnail),GINT_TO_POINTER(i));
  gtk_box_pack_start(GTK_BOX(tile),art,FALSE,FALSE,0);GtkWidget *name=editor_label(whole_presets[i].name),*caption_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_style_context_add_class(gtk_widget_get_style_context(name),"studio-card-title");gtk_box_pack_start(GTK_BOX(caption_row),name,TRUE,TRUE,0);e.preset_markers[i]=gtk_label_new("");gtk_style_context_add_class(gtk_widget_get_style_context(e.preset_markers[i]),"studio-card-marker");gtk_box_pack_end(GTK_BOX(caption_row),e.preset_markers[i],FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(tile),caption_row,FALSE,FALSE,0);GtkWidget *desc=editor_label(whole_presets[i].description);gtk_style_context_add_class(gtk_widget_get_style_context(desc),"studio-card-desc");gtk_label_set_max_width_chars(GTK_LABEL(desc),30);gtk_box_pack_start(GTK_BOX(tile),desc,FALSE,FALSE,0);
  char preset_id[32];g_snprintf(preset_id,sizeof preset_id,"studio-preset-%u",i);gtk_widget_set_name(b,preset_id);e.preset_tiles[i]=b;gtk_style_context_add_class(gtk_widget_get_style_context(b),"studio-tile");gtk_container_add(GTK_CONTAINER(b),tile);g_object_set_data(G_OBJECT(b),"whole",GINT_TO_POINTER(i));g_signal_connect(b,"clicked",G_CALLBACK(editor_whole),&e);gtk_grid_attach(GTK_GRID(gallery),b,(int)i%2,(int)i/2,1,1);
 }
 gtk_box_pack_start(GTK_BOX(whole),gallery,FALSE,FALSE,0);gtk_stack_add_named(GTK_STACK(e.stack),whole,"whole");
 GtkWidget *chunks=gtk_box_new(GTK_ORIENTATION_VERTICAL,9);gtk_container_set_border_width(GTK_CONTAINER(chunks),10);
 GtkWidget *chunks_title=editor_label("Build Your Browser");gtk_style_context_add_class(gtk_widget_get_style_context(chunks_title),"studio-section");gtk_box_pack_start(GTK_BOX(chunks),chunks_title,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(chunks),editor_label("Mix independent pieces. Cosmic tabs and Void colors can coexist. The current browser previews your draft live. Matching labels show the first preset with identical values, not a locked dependency."),FALSE,FALSE,0);
 e.chunk_preview=gtk_drawing_area_new();gtk_widget_set_size_request(e.chunk_preview,260,130);g_signal_connect(e.chunk_preview,"draw",G_CALLBACK(mixed_thumbnail),NULL);gtk_box_pack_start(GTK_BOX(chunks),e.chunk_preview,FALSE,FALSE,0);
 e.chunk_summary=editor_label("");gtk_box_pack_start(GTK_BOX(chunks),e.chunk_summary,FALSE,FALSE,0);
 for(int i=0;i<CH_COUNT;i++){
  GtkWidget *group=gtk_box_new(GTK_ORIENTATION_VERTICAL,3),*line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);
  gtk_box_pack_start(GTK_BOX(group),editor_label(chunk_names[i]),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(group),editor_label(chunk_notes[i]),FALSE,FALSE,0);
  e.chunk[i]=gtk_combo_box_text_new();gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e.chunk[i]),"Custom / current");
  for(unsigned j=0;j<G_N_ELEMENTS(whole_presets);j++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e.chunk[i]),whole_presets[j].name);
  gtk_box_pack_start(GTK_BOX(line),e.chunk[i],TRUE,TRUE,0);g_object_set_data(G_OBJECT(e.chunk[i]),"chunk",GINT_TO_POINTER(i));g_signal_connect(e.chunk[i],"changed",G_CALLBACK(editor_chunk_change),&e);
  e.chunk_lock[i]=gtk_check_button_new_with_label("Lock");gtk_widget_set_tooltip_text(e.chunk_lock[i],"Protect this chunk when shuffling");gtk_box_pack_start(GTK_BOX(line),e.chunk_lock[i],FALSE,FALSE,0);
  GtkWidget *reset=gtk_button_new_with_label("Reset");g_object_set_data(G_OBJECT(reset),"chunk",GINT_TO_POINTER(i));g_signal_connect(reset,"clicked",G_CALLBACK(editor_chunk_reset),&e);gtk_box_pack_start(GTK_BOX(line),reset,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(group),line,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(chunks),group,FALSE,FALSE,0);
 }
 GtkWidget *shuffle=gtk_button_new_with_label("Shuffle unlocked chunks");g_signal_connect(shuffle,"clicked",G_CALLBACK(editor_chunk_shuffle),&e);gtk_box_pack_start(GTK_BOX(chunks),shuffle,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(chunks),editor_label("Save mixed identities using your personal appearance profiles in Themes & colors."),FALSE,FALSE,0);
 gtk_stack_add_named(GTK_STACK(e.stack),chunks,"chunks");
 GtkWidget *choices[]={e.density,e.close_mode,e.new_position,e.render};for(int j=0;j<4;j++)g_signal_connect(choices[j],"changed",G_CALLBACK(editor_behavior),&e);
 GtkWidget *toggles[]={e.adaptive,e.startup,e.autosave};for(int j=0;j<3;j++)g_signal_connect(toggles[j],"toggled",G_CALLBACK(editor_behavior),&e);
 g_signal_connect(e.minimum,"value-changed",G_CALLBACK(editor_behavior),&e);g_signal_connect(e.delay,"value-changed",G_CALLBACK(editor_behavior),&e);
 GtkWidget *browser=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);gtk_container_set_border_width(GTK_CONTAINER(browser),10);
 gtk_box_pack_start(GTK_BOX(browser),editor_label("Browser tools · Save appearance changes before opening a tool."),FALSE,FALSE,0);
 editor_action_add(browser,e.dialog,"Suspend current tab",100,active()&&active()->view);
 editor_action_add(browser,e.dialog,"New normal tab",101,TRUE);editor_action_add(browser,e.dialog,"New text tab",102,TRUE);editor_action_add(browser,e.dialog,"New calibrated text tab",103,TRUE);editor_action_add(browser,e.dialog,"New media tab",104,TRUE);
 editor_action_add(browser,e.dialog,"Save session",105,!private_mode);editor_action_add(browser,e.dialog,"Restore session",106,!private_mode);
 editor_action_add(browser,e.dialog,"Refresh remote palette",107,!private_mode&&!test_mode);
 gtk_box_pack_start(GTK_BOX(browser),editor_label(gtk_label_get_text(GTK_LABEL(status))),FALSE,FALSE,0);gtk_stack_add_named(GTK_STACK(e.stack),browser,"browser");
 GtkWidget *about=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(about),10);
 gtk_box_pack_start(GTK_BOX(about),editor_label("Aether · Native desktop browser"),FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(about),editor_label("Appearance is local. Private sessions do not read or write normal layout preferences. Web security and update verification are unchanged. This development build uses GTK logical pixels."),FALSE,FALSE,0);
 gtk_stack_add_named(GTK_STACK(e.stack),about,"about");
 GtkWidget *size_page=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);gtk_container_set_border_width(GTK_CONTAINER(size_page),10);
 gtk_box_pack_start(GTK_BOX(size_page),editor_label("Resize the browser"),FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(size_page),editor_label("In Resize mode, click a browser box to select it without activating it. Drag to resize, or press Enter for exact dimensions. Esc and Stop Resizing always exit. Websites remain unchanged."),FALSE,FALSE,0);
 editor_action_add(size_page,e.dialog,"Resize",113,!resize_active);
 editor_action_add(size_page,e.dialog,"Stop Resizing",114,resize_active);
 e.resize_width=gtk_spin_button_new_with_range(0,1600,1);gtk_widget_set_name(e.resize_width,"resize-stop-width");
 e.resize_height=gtk_spin_button_new_with_range(0,1000,1);gtk_widget_set_name(e.resize_height,"resize-stop-height");
 editor_row(size_page,"Stop Resizing button width (0 = auto)",e.resize_width);
 editor_row(size_page,"Stop Resizing button height (0 = auto)",e.resize_height);
 g_signal_connect(e.resize_width,"value-changed",G_CALLBACK(editor_resize_controls),&e);
 g_signal_connect(e.resize_height,"value-changed",G_CALLBACK(editor_resize_controls),&e);
 GtkWidget *reset_sizes=gtk_button_new_with_label("Reset all custom sizes");
 gtk_box_pack_start(GTK_BOX(size_page),reset_sizes,FALSE,FALSE,0);g_signal_connect(reset_sizes,"clicked",G_CALLBACK(editor_resize_reset),&e);
 gtk_stack_add_named(GTK_STACK(e.stack),size_page,"resize");
 editor_add_item(&e,CAT_WHOLE,"Entire Browser","preset bare bones cosmic void aurora blueprint porcelain ember monolith full appearance layout");
 editor_add_item(&e,CAT_CHUNKS,"Build Your Browser","chunks mix modular tabs palette color typography toolbar buttons shuffle lock reset");
 editor_add_item(&e,CAT_THEME,"Themes & colors","palette obsidian black ocean emerald nebula appearance reset profiles save layout import export");
 editor_add_item(&e,CAT_LAYOUT,"Layout & tab behavior","small compact adaptive density close button width position visibility");
 editor_add_item(&e,CAT_TABS,"Tab appearance","normal selected strip new close width height color radius padding");
 editor_add_item(&e,CAT_NAV,"Navigation","back forward reload stop home go address toolbar color button");
 editor_add_item(&e,CAT_WINDOW,"Window","title header settings button size color");
 editor_add_item(&e,CAT_TOOLS,"Tools & status","session toolbar shared buttons status text");
 editor_add_item(&e,CAT_START,"Start page","panel project ChatGPT home color");
 editor_add_item(&e,CAT_SCENE,"Start page artwork","celestial plain stars glow grid background");
 editor_add_item(&e,CAT_PERFORMANCE,"Performance","gpu hardware acceleration compositor render memory cache webgl scroll live limit background suspend metadata fps cpu chatgpt software");
 editor_add_item(&e,CAT_GENERAL,"General","startup restore autosave performance renderer session delay");
 editor_add_item(&e,CAT_WEB,"Web content & search","search engine duckduckgo google bing brave zoom");
 editor_add_item(&e,CAT_PRIVACY,"Privacy & downloads","privacy javascript images palette background network download clipboard paste ctrl shift image");
 editor_add_item(&e,CAT_STARTUP,"Display, resolution & startup","resolution display monitor screen refresh hz fps 1080p 1440p 4k 8k dpi scaling window width height fullscreen blank new tab confirm close automatic resume suspended restore");
 editor_add_item(&e,CAT_NAV_BEHAVIOR,"Navigation controls","hide show back forward stop home go focus address");
 editor_add_item(&e,CAT_TAB_ACTIONS,"Tab management","pin pinned duplicate reopen closed tabs menu titles threshold keyboard shortcuts");
 editor_add_item(&e,CAT_BROWSER,"Browser actions","suspend new tab save restore session refresh palette");
 editor_add_item(&e,CAT_RESIZE,"Resize controls","resize click drag dimensions exact width height stop resizing");
 editor_add_item(&e,CAT_ABOUT,"About & privacy","security version private");
 gtk_list_box_set_header_func(GTK_LIST_BOX(e.list),editor_group_header,NULL,NULL);gtk_list_box_set_filter_func(GTK_LIST_BOX(e.list),editor_filter,&e,NULL);g_signal_connect(e.search,"changed",G_CALLBACK(editor_search),&e);g_signal_connect(e.list,"row-selected",G_CALLBACK(editor_select),&e);
 gtk_widget_show_all(e.dialog);editor_sync(&e);GtkListBoxRow *first_row=gtk_list_box_get_selected_row(GTK_LIST_BOX(e.list));if(first_row)gtk_widget_grab_focus(GTK_WIDGET(first_row));
 int response;
 for(;;){
  response=gtk_dialog_run(GTK_DIALOG(e.dialog));flush_editor_inputs(&e);
  if(response==GTK_RESPONSE_REJECT){
   SettingsState d=settings_defaults();memcpy(d.slots,settings_state.slots,sizeof d.slots);settings_state=d;chrome_apply(settings_state.tab);editor_sync(&e);continue;
  }
  gboolean save=response==GTK_RESPONSE_ACCEPT||response==GTK_RESPONSE_APPLY;
  if(!save&&settings_differ(&before,&settings_state)){
   int choice=confirm_settings_exit(e.dialog);
   if(choice!=GTK_RESPONSE_ACCEPT&&choice!=GTK_RESPONSE_REJECT)continue;
   save=choice==GTK_RESPONSE_ACCEPT;
  }
  if(save){
   if(!chrome_save()){
    GtkWidget *err=gtk_message_dialog_new(GTK_WINDOW(e.dialog),GTK_DIALOG_MODAL,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"%s","Settings could not be saved. Your draft is still open.");
    gtk_dialog_run(GTK_DIALOG(err));gtk_widget_destroy(err);continue;
   }
   commit_browser_prefs();
   if(committed_autosave!=settings_state.autosave||committed_save_delay!=settings_state.save_delay){
    if(session_timer){g_source_remove(session_timer);session_timer=0;}
    committed_autosave=settings_state.autosave;committed_save_delay=settings_state.save_delay;schedule_session_save();
   }
   if(response==GTK_RESPONSE_APPLY){before=settings_state;editor_status(&e);continue;}
  }else{settings_state=before;chrome_apply(before.tab);}
  break;
 }
 gtk_widget_destroy(e.dialog);
 switch(response){case 100:sleep_tab(NULL,NULL);break;case 101:plus(NULL,NULL);break;case 102:text_plus(NULL,NULL);break;case 103:auto_plus(NULL,NULL);break;case 104:default_plus(NULL,NULL);break;case 105:save_tabs(NULL,NULL);break;case 106:load_tabs(NULL,NULL);break;case 107:refresh_live_theme(NULL,NULL);break;case 108:pin_current(NULL,NULL);break;case 109:duplicate_current(NULL,NULL);break;case 110:reopen_closed(NULL,NULL);break;case 111:find_tab(NULL,NULL);break;case 112:suspend_background(NULL,NULL);break;case 113:resize_mode(TRUE);break;case 114:resize_mode(FALSE);break;default:break;}
}
#endif

static Tab *new_tab_internal(const char *url,int select,int defer_home){
 if(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))>=TAB_MAX){say("Tab limit reached (500). Save/close some tabs.");return NULL;}
 Tab *t=calloc(1,sizeof *t);if(!t)return NULL;t->defer_home=defer_home;t->software=software_rendering;t->intent=software_rendering?AETHER_EXPLICIT_TEXT:AETHER_GENERAL;t->page=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);t->tab_box=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,7);gtk_widget_set_name(t->tab_box,"orbit-tab");
 gtk_widget_set_name(t->page,"aether-viewport");
 t->indicator=gtk_label_new("◇");gtk_widget_set_name(t->indicator,"tab-indicator");gtk_box_pack_start(GTK_BOX(t->tab_box),t->indicator,FALSE,FALSE,0);
 t->label=gtk_label_new("New tab");gtk_label_set_ellipsize(GTK_LABEL(t->label),3);gtk_label_set_width_chars(GTK_LABEL(t->label),19);gtk_label_set_max_width_chars(GTK_LABEL(t->label),23);gtk_label_set_xalign(GTK_LABEL(t->label),0.0f);gtk_box_pack_start(GTK_BOX(t->tab_box),t->label,TRUE,TRUE,0);
 GtkWidget *x=gtk_button_new_with_label("×");gtk_widget_set_name(x,"tab-close");gtk_widget_set_tooltip_text(x,"Close this tab");gtk_box_pack_start(GTK_BOX(t->tab_box),x,FALSE,FALSE,0);g_signal_connect(x,"clicked",G_CALLBACK(tab_close_click),t);
#ifndef TEST_GTK_ABI
 g_object_set_data(G_OBJECT(t->tab_box),"chrome-close",x);
#endif
 if(url&&secure_web_url(url)){snprintf(t->url,sizeof t->url,"%s",url);t->dormant=1;}
 g_object_set_data(G_OBJECT(t->page),"tab",t);if(select&&!t->dormant&&!defer_home)home(t);update_tab(t);gtk_widget_show_all(t->page);int index=gtk_notebook_append_page(GTK_NOTEBOOK(notebook),t->page,t->tab_box);gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(notebook),t->page,TRUE);gtk_widget_show_all(t->tab_box);
#ifndef TEST_GTK_ABI
 chrome_tab(t);
#endif
 if(select){
  gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),index);
 }
 schedule_session_save();
 return t;
}
static Tab *new_tab(const char *url,int select){return new_tab_internal(url,select,0);}
/* Preserve the genuine opener, session and origin policy. Never create a
 * window for a timer/unsolicited popup or an invalid navigation target. */
static void *create_popup(void *view,void *action,gpointer data){
 Tab *parent=data;void *request=action?wk.request(action):NULL;const char *u=request?wk.request_uri(request):NULL;
 if(!parent||parent!=active()||parent->view!=view||!action||!wk.user_gesture(action)||!u||(!secure_web_url(u)&&strcmp(u,"about:blank"))){if(parent)parent->blocked_popups++;if(renderer_report)fputs("AETHER_POPUP_BLOCK policy\n",stderr);say("Unrequested or unsafe popup blocked.");return NULL;}
 if(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))>=TAB_MAX)return NULL;
 if(!renderer_budget_available()){parent->blocked_popups++;if(renderer_report)fputs("AETHER_POPUP_BLOCK renderer-budget\n",stderr);renderer_budget_notice();return NULL;}
 GtkWidget *v=wk.view_related(view);if(!v)return NULL;
 Tab *t=new_tab_internal(NULL,0,1);if(!t){g_object_unref(g_object_ref_sink(v));return NULL;}
 t->popup=1;t->opener_page=parent->page;g_object_add_weak_pointer(G_OBJECT(parent->page),(gpointer*)&t->opener_page);t->intent=parent->intent;t->software=parent->software;g_strlcpy(t->effective,parent->effective,sizeof t->effective);
 attach_view(t,v);g_signal_connect(v,"ready-to-show",G_CALLBACK(popup_ready),t);g_signal_connect(v,"close",G_CALLBACK(popup_close),t);
 return v;
}
static void popup_ready(void *view,gpointer data){
 Tab *t=data;if(!t||t->view!=view)return;
 gtk_widget_show_all(t->view);int n=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page);
 if(n>=0){gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),n);gtk_widget_grab_focus(t->view);}
 refresh(t);if(renderer_report)fputs("AETHER_POPUP_READY\n",stderr);
}
/* A single idle request follows the user's selection. Never load a tab
 * merely because session restoration created it. A weak lifetime check
 * plus a retained page protects against close/reorder before dispatch. */
static gboolean auto_resume_ready=FALSE;
static guint resume_source,launch_source;
static void cancel_auto_resume(void){if(resume_source){g_source_remove(resume_source);resume_source=0;}}
static gboolean auto_resume_eligible(Tab *t){
 return auto_resume_ready&&!test_mode&&browser_prefs[P_AUTO_RESUME]&&t&&t->dormant&&!t->view&&!t->defer_home&&secure_web_url(t->url);
}
static gboolean resume_selected(gpointer data){
 GtkWidget *page=data;resume_source=0;
 if(gtk_notebook_page_num(GTK_NOTEBOOK(notebook),page)<0)return G_SOURCE_REMOVE;
 Tab *t=active();
 if(!t||t->page!=page||!auto_resume_eligible(t))return G_SOURCE_REMOVE;
 if(renderer_report)fputs("AETHER_AUTO_RESUME selected\n",stderr);
 if(wake(t))refresh(t);
 else if(!t->placeholder)home(t);
 return G_SOURCE_REMOVE;
}
static void queue_auto_resume(Tab *t){
 cancel_auto_resume();
 /* Short dwell prevents every intermediate Ctrl+Tab selection from starting a renderer. */
 if(auto_resume_eligible(t))resume_source=g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE,120,resume_selected,g_object_ref(t->page),g_object_unref);
}
/* Let GTK map and paint the shell before the first costly WebKit context
 * creation. The pending tab is still owned by the notebook; if the user
 * switches away before dispatch, leave its URL in standby. */
#if !defined(TEST_GTK_ABI) && !defined(AETHER_WEB_TEST)
static gboolean launch_selected(gpointer data){
 GtkWidget *page=data;launch_source=0;
 if(gtk_notebook_page_num(GTK_NOTEBOOK(notebook),page)<0)return G_SOURCE_REMOVE;
 Tab *t=g_object_get_data(G_OBJECT(page),"tab");
 if(!t||!t->defer_home||t->view)return G_SOURCE_REMOVE;
 t->defer_home=0;
 if(active()!=t){update_tab(t);return G_SOURCE_REMOVE;}
 perf_mark("launch_dispatched");
 if(wake(t))refresh(t);
 else if(!t->placeholder)home(t);
 return G_SOURCE_REMOVE;
}
#endif
#ifndef TEST_GTK_ABI
/* Only the content widgets move. Notebook pages remain the canonical tab
 * owners for history, profile, checkpoints and popup opener relationships. */
static void worker_move(GtkWidget *child,GtkWidget *target){
 GtkWidget *parent=gtk_widget_get_parent(child);if(parent==target)return;
 /* GTK3's native reparent operation preserves realized GDK windows when
  * possible. Removing the view from its container first can break input. */
 if(parent){
 G_GNUC_BEGIN_IGNORE_DEPRECATIONS
 gtk_widget_reparent(child,target);
 G_GNUC_END_IGNORE_DEPRECATIONS
 gtk_box_set_child_packing(GTK_BOX(target),child,TRUE,TRUE,0,GTK_PACK_START);
 }else gtk_box_pack_start(GTK_BOX(target),child,TRUE,TRUE,0);
}
#ifdef AETHER_VISIBILITY_FIXTURE
static unsigned worker_highlight_visits;
#endif
static void worker_highlight_tile(Tab *t,Tab *selected){
 if(!t||!t->worker_select_button)return;
#ifdef AETHER_VISIBILITY_FIXTURE
 worker_highlight_visits++;
#endif
 worker_apply_visibility(t);
 GtkStyleContext *style=gtk_widget_get_style_context(t->worker_select_button);
 gboolean hot=gtk_style_context_has_class(style,"suggested-action");
 if(t==selected&&!hot)gtk_style_context_add_class(style,"suggested-action");
 else if(t!=selected&&hot)gtk_style_context_remove_class(style,"suggested-action");
}
static void worker_highlight(void){
 Tab *selected=active();
 for(int i=0;i<WORKER_CAPACITY;i++)worker_highlight_tile(worker_tabs[i],selected);
}
static void worker_select(Tab *t){
 if(!worker_grid||worker_building||!t||!t->worker_body)return;
 Tab *previous=active();if(previous==t)return;
 if(gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page)<0)return;
 /* Selecting a hidden notebook page can steal focus from a live worker.
  * Keep logical selection independent until the ordinary tab view returns. */
 worker_active=t;worker_highlight_tile(previous,t);worker_highlight_tile(t,t);
 refresh(t);schedule_session_save();queue_auto_resume(t);
}
static void worker_select_click(GtkWidget *w,gpointer data){
 (void)w;Tab *t=data;worker_select(t);
 if(t->view){gtk_window_set_focus(GTK_WINDOW(window),t->view);gtk_widget_grab_focus(t->view);}
 if(renderer_report)for(int i=0;i<WORKER_CAPACITY;i++)if(worker_tabs[i]==t)
  fprintf(stderr,"AETHER_WORKER_SELECTED slot=%d focused=%d\n",i+1,t->view&&gtk_widget_has_focus(t->view));
}
static void worker_lite_toggle(GtkToggleButton *button,gpointer unused){
 (void)unused;worker_lite=gtk_toggle_button_get_active(button);
 if(worker_grid)worker_highlight();
 if(perf_trace)fprintf(stderr,"AETHER_FLEET lite_mode enabled=%u live=%u\n",(unsigned)worker_lite,live_views);
 if(worker_lite&&live_views>WORKER_LITE_LOAD_LIMIT)
  say("Fleet Lite hides live tiles without closing them. Your current live tabs stay open.");
}
static void worker_open_full(GtkWidget *button,gpointer data){
 (void)button;Tab *t=data;
 if(!worker_grid||!t||!t->worker_body)return;
 worker_select(t);worker_exit();
}
typedef struct{
 GWeakRef page;
 char *url;
 char id[37];
 guint nav;
} FleetResumeTarget;
typedef struct{
 FleetResumeTarget targets[WORKER_CAPACITY];
 unsigned count,next,started,skipped,deferred,peak_in_flight;
 gboolean paced, memory_deferred;
 FleetLoadGate gate;
} FleetResumeQueue;
static guint fleet_resume_source;
static void fleet_resume_free(gpointer data){
 FleetResumeQueue *q=data;
 for(unsigned i=0;i<q->count;i++){g_weak_ref_clear(&q->targets[i].page);g_free(q->targets[i].url);}
 g_free(q);
}
static void fleet_resume_cancel(void){
 if(fleet_resume_source){g_source_remove(fleet_resume_source);fleet_resume_source=0;}
 if(fleet_resume_button){gtk_widget_set_sensitive(fleet_resume_button,TRUE);gtk_button_set_label(GTK_BUTTON(fleet_resume_button),"Load chats");}
}
static gboolean fleet_chat_live(const char *id){
 for(unsigned i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];char other[37];
  if(t&&t->view&&(fleet_chat_id(wk.uri(t->view),other)||fleet_chat_id(t->url,other))&&!strcmp(other,id))return TRUE;
 }
 return FALSE;
}
static unsigned fleet_resume_in_flight(void){
 unsigned pending=0;
 /* A view may be between wake() and WebKit announcing its first load.
  * Its marker outlives grid cancellation, but never the view or its completion. */
 for(unsigned i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];
  if(t&&t->view&&(wk.loading(t->view)||g_object_get_data(G_OBJECT(t->view),"aether-fleet-load-pending")))pending++;
 }
 return pending;
}
static gboolean fleet_resume_step(gpointer data){
 FleetResumeQueue *q=data;
 unsigned pending=q->paced?fleet_resume_in_flight():0;
 /* Wait for actual load completion in Lite. A stall leaves untouched
  * targets suspended; it never closes or retries a renderer. */
 if(q->paced&&renderer_budget_available()&&worker_lite_room()){
  enum FleetLoadDecision d=fleet_load_decide(&q->gate,pending,g_get_monotonic_time()/1000);
  if(d==FLEET_LOAD_WAIT)return G_SOURCE_CONTINUE;
  if(d==FLEET_LOAD_DEFER){q->deferred=q->count-q->next;goto done;}
  /* Sample once per permitted start, never on blocked timer ticks. */
  if(fleet_system_mem_low()){q->memory_deferred=TRUE;q->deferred=q->count-q->next;goto done;}
 }
 FleetResumeTarget *item=&q->targets[q->next++];
 GObject *page=g_weak_ref_get(&item->page);
 Tab *t=page&&gtk_notebook_page_num(GTK_NOTEBOOK(notebook),GTK_WIDGET(page))>=0?g_object_get_data(page,"tab"):NULL;
 if(worker_grid&&t&&t->worker_body&&!t->view&&t->dormant&&t->navigation_serial==item->nav&&
    !strcmp(t->url,item->url)&&!fleet_chat_live(item->id)&&renderer_budget_available()&&worker_lite_room()){
  const guint finish_at_start=t->load_finish_serial;
  if(wake(t)){
   q->started++;
   if(t->load_finish_serial==finish_at_start)g_object_set_data(G_OBJECT(t->view),"aether-fleet-load-pending",GINT_TO_POINTER(1));
   if(q->paced)q->peak_in_flight=MAX(q->peak_in_flight,pending+1);
  }else q->skipped++;
 }else q->skipped++;
 if(page)g_object_unref(page);
 if(q->next<q->count)return G_SOURCE_CONTINUE;
done:;
 fleet_resume_source=0;
 if(perf_trace)fprintf(stderr,"AETHER_FLEET loads_started ms=%.3f started=%u skipped=%u deferred=%u peak_in_flight=%u paced=%u\n",
  (g_get_monotonic_time()-perf_origin)/1000.,q->started,q->skipped,q->deferred,q->peak_in_flight,(unsigned)q->paced);
 gtk_widget_set_sensitive(fleet_resume_button,TRUE);
 gtk_button_set_label(GTK_BUTTON(fleet_resume_button),"Load chats");
 char message[192];
 if(q->deferred)g_snprintf(message,sizeof message,"Started %u saved chat loads; skipped %u. %u still suspended because %s. No retry was made.",q->started,q->skipped,q->deferred,q->memory_deferred?"available RAM is low":"loads are slow");
 else g_snprintf(message,sizeof message,"Started %u saved chat loads; skipped %u. Open Fleet once the chats are ready.",q->started,q->skipped);
 say(message);
 return G_SOURCE_REMOVE;
}
static void fleet_resume_click(GtkWidget *w,gpointer unused){
 (void)w;(void)unused;
 if(!worker_grid||worker_building||fleet_resume_source)return;
 FleetResumeQueue *q=g_new0(FleetResumeQueue,1);q->paced=worker_lite;
 for(unsigned i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];char id[37];
  if(!t||t->view||!t->dormant||!fleet_chat_id(t->url,id)||fleet_chat_live(id))continue;
  gboolean dup=FALSE;
  for(unsigned j=0;j<q->count;j++)if(!strcmp(id,q->targets[j].id)){dup=TRUE;break;}
  if(dup)continue;
  FleetResumeTarget *dst=&q->targets[q->count++];
  g_weak_ref_init(&dst->page,G_OBJECT(t->page));dst->url=g_strdup(t->url);
  memcpy(dst->id,id,sizeof id);dst->nav=t->navigation_serial;
 }
 if(!q->count){fleet_resume_free(q);say("No suspended saved ChatGPT conversations in this grid.");return;}
 if(!renderer_budget_available()){fleet_resume_free(q);renderer_budget_notice();return;}
 if(!worker_lite_room()){fleet_resume_free(q);say("Fleet Lite: at the six-live-tab limit. Existing chats are unchanged.");return;}
 /* One start per idle-priority tick; Lite also bounds overlapping starts.
  * No live reload, retry, automatic message, or non-grid work. */
 gtk_button_set_label(GTK_BUTTON(fleet_resume_button),"Loading chats…");
 gtk_widget_set_sensitive(fleet_resume_button,FALSE);
 if(perf_trace)fprintf(stderr,"AETHER_FLEET loads_requested ms=%.3f targets=%u\n",
  (g_get_monotonic_time()-perf_origin)/1000.,q->count);
 fleet_resume_source=g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE,100,fleet_resume_step,q,fleet_resume_free);
}
static void worker_exit(void){
 if(!worker_grid)return;
 fleet_resume_cancel();
 worker_lights_cancel();
 if(fleet_resume_button)gtk_widget_hide(fleet_resume_button);
 if(worker_lite_button)gtk_widget_hide(worker_lite_button);
 Tab *selected=active();
 GtkWidget *grid=worker_grid;worker_grid=NULL;worker_active=NULL;worker_building=TRUE;gtk_widget_show(notebook);
 for(int i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];if(!t)continue;
  if(t->view){
   if(t->worker_saved_zoom>0)wk.zoom_set(t->view,t->worker_saved_zoom);
   worker_move(t->view,t->page);
   gtk_widget_set_no_show_all(t->view,FALSE);gtk_widget_show(t->view);
  }
  t->worker_saved_zoom=0;t->worker_cover=NULL;t->worker_light=NULL;t->worker_status=0;t->worker_status_when=0;t->worker_status_assigned=0;
  if(t->placeholder){gtk_widget_destroy(t->placeholder);t->placeholder=NULL;}
  t->worker_body=t->worker_title=t->worker_select_button=NULL;worker_tabs[i]=NULL;
 }
 gtk_widget_destroy(grid);gtk_widget_show(notebook);
 if(selected){int index=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),selected->page);if(index>=0)gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),index);}
 selected=active();if(selected&&!selected->view&&!selected->placeholder)home(selected);
 if(worker_button){gtk_button_set_label(GTK_BUTTON(worker_button),"Workers");setting_visible(worker_button,!settings_state.prefs[P_SIMPLE]||worker_lights_enabled);}
 worker_building=FALSE;refresh(selected);
 if(renderer_report)fputs("AETHER_WORKERS exit\n",stderr);
}
/* Real widget geometry, only in an explicit renderer diagnostic. The native
 * regression clicks the actual visible view, not an assumed window fraction. */
static void worker_geometry(GtkWidget *grid,GtkAllocation *allocation,gpointer unused){
 (void)allocation;(void)unused;
 if(!renderer_report||grid!=worker_grid||!gtk_widget_get_window(window))return;
 int ox=0,oy=0;gdk_window_get_origin(gtk_widget_get_window(window),&ox,&oy);
 for(int i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];if(!t||!t->view||!gtk_widget_get_mapped(t->view))continue;
  int x=0,y=0,width=gtk_widget_get_allocated_width(t->view),height=gtk_widget_get_allocated_height(t->view);
  if(width>50&&height>50&&gtk_widget_translate_coordinates(t->view,window,0,0,&x,&y))
   fprintf(stderr,"AETHER_WORKER_POINT %d %d %d\n",i+1,ox+x+width/2,oy+y+height/2);
  GtkWidget *selector=t->worker_select_button;
  if(selector&&gtk_widget_translate_coordinates(selector,window,0,0,&x,&y))
   fprintf(stderr,"AETHER_WORKER_HEADER %d %d %d\n",i+1,ox+x+gtk_widget_get_allocated_width(selector)/2,oy+y+gtk_widget_get_allocated_height(selector)/2);
 }
}
typedef struct {
 GWeakRef page;
 char *uri;
 unsigned nav,worker;
} FleetTarget;
typedef struct FleetBatch FleetBatch;
typedef struct {
 FleetBatch *batch;
 unsigned index,timer,discovery_retries,send_checks;
 GCancellable *cancel;
 void *world_script,*world_manager;
 void (*remove_script)(void*,void*),(*unref_script)(void*);
 gboolean expired;
} FleetSend;
struct FleetBatch {
 FleetTarget target[FLEET_LIMIT];
 FleetSend work[FLEET_LIMIT];
 unsigned count,next,active,finished,clicked,skipped,unknown,ready,pump;
 gboolean inspect,replace_drafts,pace;
 GtkWidget *results;
 char *body64;
};
static FleetBatch *fleet_batch;
static gboolean fleet_pump(gpointer data);
enum { FLEET_PACE_MS=750 };
static void fleet_schedule(FleetBatch *b,unsigned delay_ms){
 if(!b->pump)b->pump=delay_ms?g_timeout_add(delay_ms,fleet_pump,b):g_idle_add(fleet_pump,b);
}
static void fleet_result(FleetSend *send,const char *result){
 FleetBatch *b=send->batch;
 const unsigned row=b->target[send->index].worker;
 unsigned reason=0;
 GObject *worker_page=g_weak_ref_get(&b->target[send->index].page);
 if(worker_page){
  Tab *t=g_object_get_data(worker_page,"tab");
  if(t){
   t->worker_fleet_visible=0;worker_apply_visibility(t);
   if(!strcmp(result,"send clicked")||!strcmp(result,"delivery unknown")){
    t->worker_status_awaiting=1;
    t->worker_status_when=0;t->worker_status=0;t->worker_status_nav=t->navigation_serial;
    t->worker_status_click_at=!strcmp(result,"send clicked")?g_get_monotonic_time():0;
   }
  }
  g_object_unref(worker_page);
 }
 const char *const reasons[]={"editor not found","more than one editor","editor is not editable","composer container not found","close the ChatGPT overlay","chat busy","attachment present","existing draft","editor not focused","insert not confirmed","draft changed","send unavailable; draft left","page changed or expired", "ready to stage","delivery timeout already shown"};
 for(unsigned i=0;i<G_N_ELEMENTS(reasons);i++)if(!strcmp(result,reasons[i]))reason=i+1;
 if(perf_trace)fprintf(stderr,"AETHER_FLEET worker_done ms=%.3f worker=%u clicked=%u unknown=%u reason=%u\n",
  (g_get_monotonic_time()-perf_origin)/1000.,row,(unsigned)!strcmp(result,"send clicked"),(unsigned)!strcmp(result,"delivery unknown"),reason);
 if(send->world_script){
  send->remove_script(send->world_manager,send->world_script);send->unref_script(send->world_script);
  g_object_unref(send->world_manager);send->world_script=send->world_manager=NULL;
 }
 if(!strcmp(result,"send clicked"))b->clicked++;
 else if(!strcmp(result,"delivery unknown"))b->unknown++;
 else if(b->inspect&&!strcmp(result,"ready to stage"))b->ready++;
 else b->skipped++;
 char *line=g_strdup_printf("Worker %u: %s\n",row,result);
 if(b->results){
  GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(b->results));
  GtkTextIter end;gtk_text_buffer_get_end_iter(buf,&end);
  gtk_text_buffer_insert(buf,&end,line,-1);
 }
 g_free(line);
 b->finished++;b->active--;
 fleet_schedule(b,b->pace&&b->next<b->count?FLEET_PACE_MS:0);
}
static gboolean fleet_expire(gpointer data){
 FleetSend *send=data;send->timer=0;send->expired=TRUE;g_cancellable_cancel(send->cancel);return G_SOURCE_REMOVE;
}
static void fleet_clear_eval(FleetSend *send){
 if(send->timer){g_source_remove(send->timer);send->timer=0;}
 g_clear_object(&send->cancel);
}
static GtkWidget *fleet_target_view(FleetTarget *target){
 GObject *page=g_weak_ref_get(&target->page);if(!page)return NULL;
 Tab *t=g_object_get_data(page,"tab");
 GtkWidget *v=NULL;
 if(gtk_notebook_page_num(GTK_NOTEBOOK(notebook),GTK_WIDGET(page))>=0&&t&&t->view&&
    !t->failed&&!wk.loading(t->view)&&t->navigation_serial==target->nav&&
    !g_strcmp0(wk.uri(t->view),target->uri)&&(!fleet_fresh_chat(target->uri)||!t->fleet_fresh_used)){
  t->worker_fleet_visible=1;worker_apply_visibility(t);v=g_object_ref(t->view);
 }
 g_object_unref(page);return v;
}
static const char *fleet_known_result(const char *s){
 static const char *const allowed[]={"page changed or expired","editor not found","more than one editor","editor is not editable","composer container not found","close the ChatGPT overlay","ready to stage","chat busy",
  "attachment present","existing draft","editor not focused","insert not confirmed","draft changed",
  "send unavailable; draft left","multiple send controls; draft left","send clicked","delivery timeout already shown",NULL};
 for(unsigned i=0;allowed[i];++i)if(!g_strcmp0(s,allowed[i]))return allowed[i];
 return "delivery unknown";
}
static char *fleet_script_result(GObject *view,GAsyncResult *result){
 GError *error=NULL;void *value=wk.evaluate_finish(view,result,&error);
 char *(*read)(void *)=NULL;*(void**)(&read)=dlsym(wk.handle,"jsc_value_to_string");
 char *out=!error&&value&&read?read(value):NULL;
 g_clear_error(&error);if(value)g_object_unref(value);return out;
}
static gboolean fleet_do_click(gpointer data);
static void fleet_clicked(GObject *view,GAsyncResult *result,gpointer data){
 FleetSend *send=data;char *s=fleet_script_result(view,result);
 unsigned geom[8]={0};int used=0;
 gboolean waiting=!send->expired&&s&&sscanf(s,"waiting %u %u %u %u %u %u %u %u%n",
  &geom[0],&geom[1],&geom[2],&geom[3],&geom[4],&geom[5],&geom[6],&geom[7],&used)==8&&s[used]=='\0';
 if(waiting&&send->send_checks>=6&&perf_trace)
  fprintf(stderr,"AETHER_FLEET send_shape worker=%u width=%u height=%u matches=%u visible=%u on_screen=%u local=%u disabled=%u submit_id=%u\n",
   send->batch->target[send->index].worker,geom[0],geom[1],geom[2],geom[3],geom[4],geom[5],geom[6],geom[7]);
 const gboolean keyed=!send->expired&&s&&g_str_has_prefix(s,"send clicked ")&&g_uuid_string_is_valid(s+13);
 const char *out=waiting?"send unavailable; draft left":send->expired?"delivery unknown":keyed?"send clicked":fleet_known_result(s);
 if(!strcmp(out,"send clicked")||!strcmp(out,"delivery unknown")){
  FleetTarget *target=&send->batch->target[send->index];
  GObject *page=g_weak_ref_get(&target->page);
  Tab *owner=page?g_object_get_data(page,"tab"):NULL;
  if(owner&&owner->navigation_serial==target->nav){
   owner->worker_status_click_base[0]=owner->worker_status_busy_key[0]=0;
   if(keyed)g_strlcpy(owner->worker_status_click_base,s+13,sizeof owner->worker_status_click_base);
  }
  if(page)g_object_unref(page);
 }
 fleet_clear_eval(send);g_free(s);
 /* Only a positive no-click receipt permits another readiness check. Never
  * repeat a click or a request with an unconfirmed outcome. */
 if(waiting&&send->send_checks<6){g_timeout_add(200,fleet_do_click,send);return;}
 if(!strcmp(out,"send clicked")||!strcmp(out,"delivery unknown")){
  FleetTarget *t=&send->batch->target[send->index];
  if(fleet_fresh_chat(t->uri)){
   GObject *page=g_weak_ref_get(&t->page);
   if(page){Tab *owner=g_object_get_data(page,"tab");if(owner&&owner->navigation_serial==t->nav)owner->fleet_fresh_used=1;g_object_unref(page);}
  }
 }
 fleet_result(send,out);
}
static void fleet_staged(GObject *view,GAsyncResult *result,gpointer data);
static gboolean fleet_install_world(FleetSend *send,GtkWidget *view){
 void *(*manager)(void*)=NULL;
 void *(*create)(const char*,int,int,const char*,const char *const*,const char *const*)=NULL;
 void (*add)(void*,void*)=NULL;
 *(void**)(&manager)=dlsym(wk.handle,"webkit_web_view_get_user_content_manager");
 *(void**)(&create)=dlsym(wk.handle,"webkit_user_script_new_for_world");
 *(void**)(&add)=dlsym(wk.handle,"webkit_user_content_manager_add_script");
 *(void**)(&send->remove_script)=dlsym(wk.handle,"webkit_user_content_manager_remove_script");
 *(void**)(&send->unref_script)=dlsym(wk.handle,"webkit_user_script_unref");
 if(!manager||!create||!add||!send->remove_script||!send->unref_script)return FALSE;
 void *m=manager(view);if(!m)return FALSE;
 send->world_script=create("void 0;",1,0,"AetherFleetDispatch",NULL,NULL);
 if(!send->world_script)return FALSE;
 send->world_manager=g_object_ref(m);add(m,send->world_script);return TRUE;
}
static void fleet_evaluate(FleetSend *send,gboolean click){
 FleetBatch *b=send->batch;
 FleetTarget *t=&b->target[send->index];
 GtkWidget *v=fleet_target_view(t);
 if(!v){fleet_result(send,"tab changed, closed, or loading");return;}
 if(!click&&!send->world_script&&!fleet_install_world(send,v)){g_object_unref(v);fleet_result(send,"isolated editor unavailable");return;}
 char *uri=g_base64_encode((const guchar*)t->uri,strlen(t->uri));
 const char *script=click?FLEET_CLICK_SCRIPT:b->inspect?FLEET_INSPECT_SCRIPT:
                    b->replace_drafts?FLEET_REPLACE_SCRIPT:FLEET_STAGE_SCRIPT;
 char *js=g_strdup_printf(script,uri,b->body64,
     (long long)(g_get_real_time()/1000+4800));
 g_free(uri);
 if(click)send->send_checks++;
 send->expired=FALSE;send->cancel=g_cancellable_new();send->timer=g_timeout_add(5000,fleet_expire,send);
 wk.evaluate(v,js,-1,"AetherFleetDispatch",NULL,send->cancel,click?fleet_clicked:fleet_staged,send);
 g_free(js);g_object_unref(v);
}
static gboolean fleet_do_click(gpointer data){fleet_evaluate(data,TRUE);return G_SOURCE_REMOVE;}
static gboolean fleet_rediscover(gpointer data){fleet_evaluate(data,FALSE);return G_SOURCE_REMOVE;}
static void fleet_shape_done(GObject *view,GAsyncResult *result,gpointer data){
 FleetSend *send=data;char *s=fleet_script_result(view,result);
 unsigned ready,hidden,width,height,ids,editors,visible,labelled,shadow,frames,scopes,controls;char end;
 gboolean good=!send->expired&&s&&sscanf(s,"shape %u %u %u %u %u %u %u %u %u %u %u %u %c",
   &ready,&hidden,&width,&height,&ids,&editors,&visible,&labelled,&shadow,&frames,&scopes,&controls,&end)==12;
 fleet_clear_eval(send);g_free(s);
 if(!good){fleet_result(send,"editor not found (structure unavailable)");return;}
 if(perf_trace)fprintf(stderr,"AETHER_FLEET editor_shape worker=%u ready=%u hidden=%u width=%u height=%u ids=%u editors=%u visible=%u labelled=%u shadow=%u frames=%u scopes=%u controls=%u\n",
   send->batch->target[send->index].worker,ready,hidden,width,height,ids,editors,visible,labelled,shadow,frames,scopes,controls);
 char *line=g_strdup_printf("editor not found (visible=%u, labelled=%u, shadow=%u, iframe=%u, scopes=%u)",visible,labelled,shadow,frames,scopes);
 fleet_result(send,line);g_free(line);
}
static void fleet_shape_read(FleetSend *send){
 FleetTarget *t=&send->batch->target[send->index];
 GtkWidget *v=fleet_target_view(t);
 if(!v){fleet_result(send,"tab changed, closed, or loading");return;}
 char *uri=g_base64_encode((const guchar *)t->uri,strlen(t->uri));
 char *js=g_strdup_printf(FLEET_SHAPE_SCRIPT,uri,"",(long long)(g_get_real_time()/1000+1800));g_free(uri);
 send->expired=FALSE;send->cancel=g_cancellable_new();send->timer=g_timeout_add(2000,fleet_expire,send);
 wk.evaluate(v,js,-1,"AetherFleetDispatch",NULL,send->cancel,fleet_shape_done,send);
 g_free(js);g_object_unref(v);
}
static void fleet_staged(GObject *view,GAsyncResult *result,gpointer data){
 FleetSend *send=data;char *s=fleet_script_result(view,result);
 gboolean staged=!send->expired&&!g_strcmp0(s,"staged");
 gboolean absent=!send->expired&&(!g_strcmp0(s,"editor not found")||!g_strcmp0(s,"editor is not editable"));
 const char *out=send->expired?"delivery unknown":fleet_known_result(s);
 fleet_clear_eval(send);g_free(s);
 if(staged)g_timeout_add(250,fleet_do_click,send);
 /* These outcomes occur before any draft mutation. Give late editors a
  * bounded chance to hydrate; do not retry any send or ambiguous result. */
 else if(absent&&send->discovery_retries<2){send->discovery_retries++;g_timeout_add(300,fleet_rediscover,send);}
 else if(absent&&send->batch->inspect)fleet_shape_read(send);
 else fleet_result(send,out);
}
static gboolean fleet_pump(gpointer data){
 FleetBatch *b=data;b->pump=0;
 /* Three isolated views can prepare while others are waiting on their
  * editor. Keep per-target timeouts and never retry an ambiguous click. */
 while(b->active<(b->pace?1u:3u)&&b->next<b->count){
  unsigned i=b->next++;
  FleetSend *send=&b->work[i];send->batch=b;send->index=i;b->active++;
  fleet_evaluate(send,FALSE);
  if(b->pace)break; /* A skipped target can finish synchronously. */
 }
 if(b->finished<b->count)return G_SOURCE_REMOVE;
 if(b->pump)g_source_remove(b->pump);
 GtkWidget *dialog=b->results?gtk_widget_get_toplevel(b->results):NULL;
 char *s=b->inspect?g_strdup_printf("Fleet check: %u ready, %u skipped, %u unknown. Nothing sent.",b->ready,b->skipped,b->unknown):
  g_strdup_printf("Fleet: %u send clicks, %u skipped, %u unknown. Check each chat for delivery.",b->clicked,b->skipped,b->unknown);
 if(perf_trace)fprintf(stderr,"AETHER_FLEET batch_done ms=%.3f clicked=%u skipped=%u unknown=%u\n",
  (g_get_monotonic_time()-perf_origin)/1000.,b->clicked,b->skipped,b->unknown);
 say(s);
 if(dialog){gtk_window_set_title(GTK_WINDOW(dialog),s);gtk_dialog_set_response_sensitive(GTK_DIALOG(dialog),GTK_RESPONSE_CLOSE,TRUE);}
 g_free(s);
 for(unsigned i=0;i<b->count;++i){g_weak_ref_clear(&b->target[i].page);g_free(b->target[i].uri);}
 fleet_batch=NULL;g_free(b->body64);g_free(b);return G_SOURCE_REMOVE;
}
static gboolean fleet_receipt_delete(GtkWidget *widget,GdkEvent *event,gpointer data){
 (void)widget;(void)event;(void)data;return fleet_batch!=NULL;
}
typedef struct{
 GtkWidget *checks[FLEET_LIMIT];
 gboolean fresh[FLEET_LIMIT];
 unsigned count;
} FleetChecks;
static void fleet_only_fresh(GtkWidget *button,gpointer data){
 (void)button;FleetChecks *rows=data;
 for(unsigned i=0;i<rows->count;i++)gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(rows->checks[i]),rows->fresh[i]);
}
static gboolean fleet_pending_chat(Tab *t,const char *uri){
 return t&&t->view&&t->fleet_fresh_used&&fleet_fresh_chat(uri);
}
#ifdef __linux__
static void open_peer_companion(GtkWidget *widget,gpointer unused){
 (void)widget;(void)unused;
 GError *error=NULL;
 g_autofree char *exe=g_file_read_link("/proc/self/exe",&error);
 g_clear_error(&error);
 if(!exe){say("Could not find the installed Aether companion.");return;}
 g_autofree char *folder=g_path_get_dirname(exe);
 g_autofree char *ui=g_build_filename(folder,"peer","peer_chat.py",NULL);
 g_autofree char *transport=g_build_filename(folder,"peer","omnilink.py",NULL);
 if(!g_file_test(ui,G_FILE_TEST_IS_REGULAR)||!g_file_test(transport,G_FILE_TEST_IS_REGULAR)){
  say("Peer Chat is not installed beside this Aether build.");return;
 }
 char *argv[]={"/usr/bin/python3",ui,"--transport",transport,NULL};
 if(!g_spawn_async(NULL,argv,NULL,0,NULL,NULL,NULL,&error)){
  g_clear_error(&error);say("Could not open Peer Chat.");return;
 }
 say("Opened Peer Chat. No connection starts until you choose Host or Join.");
}
#endif
static void fleet_compose(GtkWidget *button,gpointer unused){
 (void)button;(void)unused;
 if(fleet_batch){say("Fleet is already dispatching.");return;}
 if(!worker_grid){say("Open Workers first. Fleet sends only to selected live ChatGPT conversations in the grid.");return;}
 FleetTarget targets[FLEET_LIMIT]={0};FleetChecks rows={0};char ids[FLEET_LIMIT][37];
 unsigned count=0,unavailable=0;
 GtkWidget *dialog=gtk_dialog_new_with_buttons("Fleet message",GTK_WINDOW(window),
     GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,"Check readiness",1,"Send selected",GTK_RESPONSE_ACCEPT,NULL);
 gtk_style_context_add_class(gtk_widget_get_style_context(dialog),"fleet-dialog");
 GtkWidget *send_action=gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
 if(send_action)gtk_widget_set_name(send_action,"fleet-send-selected");
 gtk_window_set_default_size(GTK_WINDOW(dialog),500,420);
 GtkWidget *content=gtk_dialog_get_content_area(GTK_DIALOG(dialog));
 gtk_container_set_border_width(GTK_CONTAINER(content),12);
 gtk_box_set_spacing(GTK_BOX(content),6);
 GtkWidget *tip=gtk_label_new("Choose who gets the message. Check readiness sends nothing. Busy chats are skipped when you send.");
 gtk_label_set_line_wrap(GTK_LABEL(tip),TRUE);gtk_label_set_xalign(GTK_LABEL(tip),0);
 gtk_box_pack_start(GTK_BOX(content),tip,FALSE,FALSE,0);
 GtkWidget *targets_scroll=gtk_scrolled_window_new(NULL,NULL);
 gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(targets_scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
 gtk_widget_set_size_request(targets_scroll,-1,210);
 GtkWidget *recipients=gtk_box_new(GTK_ORIENTATION_VERTICAL,1);
 gtk_container_add(GTK_CONTAINER(targets_scroll),recipients);
 gtk_box_pack_start(GTK_BOX(content),targets_scroll,FALSE,FALSE,0);
 for(int i=0;i<WORKER_CAPACITY&&count<FLEET_LIMIT;++i){
  Tab *t=worker_tabs[i];if(!t)continue;
  const char *uri=t->view?wk.uri(t->view):t->url;
  char id[37]={0};gboolean fresh=fleet_fresh_chat(uri),saved=fleet_chat_id(uri,id);
  const char *blocked=fleet_pending_chat(t,uri)?"waiting for chat link":
    saved&&(!t->view||t->failed||wk.loading(t->view))?
      (!t->view?"not loaded":t->failed?"page unavailable":"loading"):NULL;
  if(blocked){
   char *label=g_strdup_printf("Worker %d: %s",i+1,blocked);
   GtkWidget *row=gtk_check_button_new_with_label(label);g_free(label);
   gtk_widget_set_name(row,"fleet-unavailable-worker");
   gtk_widget_set_sensitive(row,FALSE);
   gtk_box_pack_start(GTK_BOX(recipients),row,FALSE,FALSE,0);
   unavailable++;
   continue;
  }
  if(!t->view||t->failed||wk.loading(t->view)||(!fresh&&!saved))continue;
  gboolean dup=FALSE;
  if(!fresh)for(unsigned j=0;j<count;++j)if(!rows.fresh[j]&&!strcmp(ids[j],id))dup=TRUE;
  if(dup)continue;
  rows.fresh[count]=fresh;memcpy(ids[count],id,sizeof id);
  targets[count].uri=g_strdup(uri);targets[count].nav=t->navigation_serial;targets[count].worker=(unsigned)i+1;
  g_weak_ref_init(&targets[count].page,G_OBJECT(t->page));
  const char *title=gtk_label_get_text(GTK_LABEL(t->worker_title));
  char *short_title=g_utf8_substring(title,0,MIN(70,g_utf8_strlen(title,-1)));
  char *label=fresh?g_strdup_printf("Worker %d: New chat",i+1):g_strdup_printf("Worker %d: %s (%.8s)",i+1,short_title,id);g_free(short_title);
  rows.checks[count]=gtk_check_button_new_with_label(label);g_free(label);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(rows.checks[count]),!fresh);
  gtk_box_pack_start(GTK_BOX(recipients),rows.checks[count],FALSE,FALSE,0);++count;
 }
 if(!count&&!unavailable){gtk_widget_destroy(dialog);say("No chat is ready to check or send. Use Load chats for saved worker chats, or open one chat by hand.");return;}
 if(unavailable){
  char *summary=g_strdup_printf("%u workers listed · %u selectable. Check readiness sends nothing. Busy chats are skipped when you send.",count+unavailable,count);
  gtk_label_set_text(GTK_LABEL(tip),summary);g_free(summary);
 }
 if(!count){
  gtk_dialog_set_response_sensitive(GTK_DIALOG(dialog),1,FALSE);
  gtk_dialog_set_response_sensitive(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT,FALSE);
 }
 rows.count=count;
 for(unsigned i=0;i<count;++i)if(rows.fresh[i]){
  GtkWidget *only=gtk_button_new_with_label("Select only new chats");
  gtk_widget_set_name(only,"fleet-select-fresh");
  gtk_box_pack_start(GTK_BOX(content),only,FALSE,FALSE,0);
  g_signal_connect(only,"clicked",G_CALLBACK(fleet_only_fresh),&rows);break;
 }
 GtkWidget *edit=gtk_text_view_new();gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(edit),GTK_WRAP_WORD_CHAR);
 GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);gtk_container_add(GTK_CONTAINER(scroll),edit);
 gtk_widget_set_size_request(scroll,-1,120);gtk_box_pack_start(GTK_BOX(content),scroll,TRUE,TRUE,0);
 GtkWidget *replace=gtk_check_button_new_with_label("Replace existing drafts in selected chats");
 gtk_widget_set_name(replace,"fleet-replace-drafts");
 gtk_widget_set_tooltip_text(replace,"Sending replaces the old unsent text. Leave unchecked to skip drafts. Check selected never edits chats.");
 gtk_box_pack_start(GTK_BOX(content),replace,FALSE,FALSE,0);
 GtkWidget *pace=gtk_check_button_new_with_label("Space out sends (one at a time)");
 gtk_widget_set_name(pace,"fleet-pace-sends");
 gtk_widget_set_tooltip_text(pace,"Wait briefly after each local result. This does not confirm delivery or retry a timed-out send.");
 gtk_box_pack_start(GTK_BOX(content),pace,FALSE,FALSE,0);
 gtk_widget_show_all(dialog);gtk_widget_grab_focus(edit);
 FleetBatch *b=NULL;
 int choice;
 while((choice=gtk_dialog_run(GTK_DIALOG(dialog)))==GTK_RESPONSE_ACCEPT||choice==1){
  GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit));GtkTextIter begin,end;
  gtk_text_buffer_get_bounds(buf,&begin,&end);char *msg=gtk_text_buffer_get_text(buf,&begin,&end,FALSE);
  char *trimmed=g_strdup(msg);g_strstrip(trimmed);gboolean empty=!*trimmed;g_free(trimmed);unsigned selected=0;
  for(unsigned i=0;i<count;++i)if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(rows.checks[i])))++selected;
  if((choice!=1&&(empty||strlen(msg)>FLEET_MAX_BYTES))||!selected){
   gtk_label_set_text(GTK_LABEL(tip),"Choose at least one chat and enter a message of up to " FLEET_MAX_BYTES_LABEL " (UTF-8).");g_free(msg);continue;
  }
  b=g_new0(FleetBatch,1);b->inspect=choice==1;b->pace=!b->inspect&&gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pace));b->replace_drafts=!b->inspect&&gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(replace));b->body64=b->inspect?g_strdup(""):g_base64_encode((const guchar*)msg,strlen(msg));g_free(msg);
  for(unsigned i=0;i<count;++i)if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(rows.checks[i]))){
   GObject *page=g_weak_ref_get(&targets[i].page);
   FleetTarget *dst=&b->target[b->count++];g_weak_ref_init(&dst->page,page);
   if(page)g_object_unref(page);
   dst->uri=g_strdup(targets[i].uri);dst->nav=targets[i].nav;dst->worker=targets[i].worker;
  }
  break;
 }
 for(unsigned i=0;i<count;++i){g_weak_ref_clear(&targets[i].page);g_free(targets[i].uri);}
 gtk_widget_destroy(dialog);
 if(!b)return;
 fleet_batch=b;
 if(perf_trace)fprintf(stderr,"AETHER_FLEET batch_start ms=%.3f targets=%u inspect=%u\n",(g_get_monotonic_time()-perf_origin)/1000.,b->count,(unsigned)b->inspect);
 GtkWidget *receipt=gtk_dialog_new_with_buttons("Fleet dispatch",GTK_WINDOW(window),
     GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Close",GTK_RESPONSE_CLOSE,NULL);
 gtk_window_set_default_size(GTK_WINDOW(receipt),550,195);
 b->results=gtk_text_view_new();gtk_text_view_set_editable(GTK_TEXT_VIEW(b->results),FALSE);
 GtkWidget *result_scroll=gtk_scrolled_window_new(NULL,NULL);
 gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(result_scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
 gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(b->results),GTK_WRAP_WORD_CHAR);
 gtk_container_add(GTK_CONTAINER(result_scroll),b->results);
 gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(receipt))),result_scroll,TRUE,TRUE,0);
 gtk_dialog_set_response_sensitive(GTK_DIALOG(receipt),GTK_RESPONSE_CLOSE,FALSE);
 g_signal_connect_swapped(receipt,"response",G_CALLBACK(gtk_widget_destroy),receipt);
 g_signal_connect(receipt,"delete-event",G_CALLBACK(fleet_receipt_delete),NULL);
 gtk_widget_show_all(receipt);
 fleet_schedule(b,0);
}
/* Read a single already-resident top document at a time. This never
 * navigates, reveals, focuses, sends to, or recreates a WebKit view. */
enum { WORKER_STATUS_UNKNOWN,WORKER_STATUS_BUSY,WORKER_STATUS_FINISHED,WORKER_STATUS_ERROR,WORKER_STATUS_LIMITED,WORKER_STATUS_DELIVERY_TIMEOUT };
typedef struct {
 GWeakRef page; char *uri; guint nav,timer,epoch,row;
 GCancellable *cancel;
} WorkerLightProbe;
static WorkerLightProbe *worker_light_probe;
static guint worker_light_clock,worker_light_next,worker_light_epoch;

static const char *worker_status_uri(Tab *t){
 if(!t)return NULL;
 const char *uri=t->view?wk.uri(t->view):t->url;
 char id[37];return !fleet_chat_id(uri,id)?NULL:uri;
}
static void worker_lights_render(void){
 if(!worker_grid||!worker_ready_badge)return;
 unsigned assigned=0,finished=0,working=0,checking=0,limited=0,errors=0;gint64 now=g_get_monotonic_time();
 for(unsigned i=0;i<WORKER_CAPACITY;i++){
  Tab *t=worker_tabs[i];if(!t||!t->worker_light)continue;
  char id[37];
  if(worker_status_uri(t)||fleet_chat_id(t->url,id)||fleet_pending_chat(t,t->view?wk.uri(t->view):NULL))t->worker_status_assigned=1;
  gboolean known=t->worker_status_assigned;
  int state=known&&t->view&&!t->failed&&!wk.loading(t->view)&&t->worker_status_nav==t->navigation_serial&&
    t->worker_status_when&&now-t->worker_status_when<40*G_USEC_PER_SEC?t->worker_status:WORKER_STATUS_UNKNOWN;
  if(known)assigned++;
  if(state==WORKER_STATUS_FINISHED)finished++;
  if(state==WORKER_STATUS_BUSY)working++;
  if(state==WORKER_STATUS_UNKNOWN&&known&&t->worker_status_awaiting)checking++;
  if(state==WORKER_STATUS_LIMITED)limited++;
  gboolean error=state==WORKER_STATUS_ERROR||state==WORKER_STATUS_DELIVERY_TIMEOUT;
  if(error)errors++;
  const char *label=state==WORKER_STATUS_FINISHED?"●":state==WORKER_STATUS_BUSY?"💬":error?"!":state==WORKER_STATUS_LIMITED?"⏳":"○";
  if(g_strcmp0(label,gtk_label_get_text(GTK_LABEL(t->worker_light)))){
   gtk_label_set_markup(GTK_LABEL(t->worker_light),state==WORKER_STATUS_FINISHED?"<span foreground='#59db91'>●</span>":error?"<span foreground='#ff757e'>!</span>":state==WORKER_STATUS_LIMITED?"<span foreground='#e8ba69'>⏳</span>":label);
   const char *tip=state==WORKER_STATUS_FINISHED?"Latest reply finished":state==WORKER_STATUS_BUSY?"Chat is working":state==WORKER_STATUS_DELIVERY_TIMEOUT?"ChatGPT reported a delivery timeout; check the original chat before retrying":error?"Chat reported an error; nothing was retried":state==WORKER_STATUS_LIMITED?"ChatGPT temporarily limited loading; nothing was retried":"Not checked or not confirmed";
   gtk_widget_set_tooltip_text(t->worker_light,tip);
   atk_object_set_name(gtk_widget_get_accessible(t->worker_light),tip);
  }
 }
 gboolean all=assigned&&assigned==finished;
 GString *summary=g_string_new(NULL);
 g_string_printf(summary,"%s %u/%u finished",all?"●":"💬",finished,assigned);
 if(working)g_string_append_printf(summary," · %u working",working);
 if(checking)g_string_append_printf(summary," · %u checking",checking);
 if(limited)g_string_append_printf(summary," · %u limited",limited);
 if(errors)g_string_append_printf(summary," · %u errors",errors);
 char *plain=g_string_free(summary,FALSE);
 if(g_strcmp0(plain,gtk_label_get_text(GTK_LABEL(worker_ready_badge)))){
  char *label=all?g_strdup_printf("<span foreground='#59db91'>%s</span>",plain):g_strdup(plain);
  gtk_label_set_markup(GTK_LABEL(worker_ready_badge),label);g_free(label);
 }
 g_free(plain);
}
static gboolean worker_light_timeout(gpointer data){
 WorkerLightProbe *probe=data;probe->timer=0;g_cancellable_cancel(probe->cancel);return G_SOURCE_REMOVE;
}
static void worker_light_done(GObject *view,GAsyncResult *result,gpointer data){
 WorkerLightProbe *probe=data;char *answer=fleet_script_result(view,result);
 if(probe->timer)g_source_remove(probe->timer);
 GObject *page=g_weak_ref_get(&probe->page);
 Tab *t=page?g_object_get_data(page,"tab"):NULL;
 if(!g_cancellable_is_cancelled(probe->cancel)&&worker_grid&&probe->epoch==worker_light_epoch&&
    t&&t->worker_light&&t->view==GTK_WIDGET(view)&&!t->failed&&!wk.loading(t->view)&&
    t->navigation_serial==probe->nav&&!g_strcmp0(wk.uri(t->view),probe->uri)){
  const int prior=t->worker_status;
  if(t->worker_status_nav!=probe->nav)t->worker_status_click_at=0;
  t->worker_status_nav=probe->nav;t->worker_status_when=g_get_monotonic_time();
  t->worker_status=WORKER_STATUS_UNKNOWN;
  if(!g_strcmp0(answer,"limited")){
   t->worker_status=WORKER_STATUS_LIMITED;
  }else if(!g_strcmp0(answer,"delivery-timeout")){
   t->worker_status=WORKER_STATUS_DELIVERY_TIMEOUT;
   t->worker_status_busy_key[0]=0;
  }else if(!g_strcmp0(answer,"error")){
   t->worker_status=WORKER_STATUS_ERROR;
  }else if(!g_strcmp0(answer,"working")||(answer&&g_str_has_prefix(answer,"working ")&&g_uuid_string_is_valid(answer+8))){
   t->worker_status=WORKER_STATUS_BUSY;
   if(answer[7]==' '&&(!t->worker_status_click_base[0]||strcmp(answer+8,t->worker_status_click_base)))
    g_strlcpy(t->worker_status_busy_key,answer+8,sizeof t->worker_status_busy_key);
  }else if(answer&&strlen(answer)==45&&g_str_has_prefix(answer,"finished ")&&g_uuid_string_is_valid(answer+9)){
   const char *key=answer+9;
   const char *before=t->worker_status_click_base[0]?t->worker_status_click_base:t->worker_status_key;
   if(!t->worker_status_awaiting||(before[0]&&strcmp(before,key))||
      (t->worker_status_busy_key[0]&&!strcmp(t->worker_status_busy_key,key))){
    t->worker_status=WORKER_STATUS_FINISHED;t->worker_status_awaiting=0;
    g_strlcpy(t->worker_status_key,key,sizeof t->worker_status_key);
   }
  }
  if(perf_trace&&t->worker_status!=prior&&t->worker_status!=WORKER_STATUS_UNKNOWN)
   fprintf(stderr,"AETHER_FLEET observed ms=%.3f worker=%u state=%u click_known=%u after_click_ms=%.3f\n",
    (t->worker_status_when-perf_origin)/1000.,probe->row,(unsigned)t->worker_status,
    (unsigned)(t->worker_status_click_at!=0),t->worker_status_click_at?(t->worker_status_when-t->worker_status_click_at)/1000.:0.);
 }
 if(page)g_object_unref(page);
 g_weak_ref_clear(&probe->page);g_object_unref(probe->cancel);g_free(probe->uri);g_free(probe);g_free(answer);
 worker_light_probe=NULL;worker_lights_render();
}
static gboolean worker_lights_tick(gpointer unused){
 (void)unused;worker_lights_render();
 if(!worker_grid){worker_light_clock=0;return G_SOURCE_REMOVE;}
 if(fleet_batch||worker_light_probe||!wk.evaluate||!wk.evaluate_finish)return G_SOURCE_CONTINUE;
 for(unsigned i=0;i<WORKER_CAPACITY;i++){
  unsigned row=worker_light_next++%WORKER_CAPACITY;
  Tab *t=worker_tabs[row];
  if(!t||!t->view||t->failed||wk.loading(t->view))continue;
  const char *uri=worker_status_uri(t);if(!uri)continue;
  WorkerLightProbe *probe=g_new0(WorkerLightProbe,1);
  g_weak_ref_init(&probe->page,G_OBJECT(t->page));probe->uri=g_strdup(uri);
  probe->nav=t->navigation_serial;probe->epoch=worker_light_epoch;probe->row=row+1;
  char *uri64=g_base64_encode((const guchar *)uri,strlen(uri));
  char *js=g_strdup_printf(FLEET_STATUS_SCRIPT,uri64);g_free(uri64);
  probe->cancel=g_cancellable_new();probe->timer=g_timeout_add(2400,worker_light_timeout,probe);
  worker_light_probe=probe;
  wk.evaluate(t->view,js,-1,NULL,NULL,probe->cancel,worker_light_done,probe);g_free(js);
  break;
 }
 return G_SOURCE_CONTINUE;
}
static void worker_lights_cancel(void){
 worker_light_epoch++;
 if(worker_light_clock){g_source_remove(worker_light_clock);worker_light_clock=0;}
 if(worker_light_probe)g_cancellable_cancel(worker_light_probe->cancel);
 if(worker_status_menu){
  GtkWidget *popover=GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(worker_status_menu)));
  if(popover)gtk_popover_popdown(GTK_POPOVER(popover));
  gtk_widget_hide(worker_status_menu);
 }
}
/* Explicit per-tile reload. The top, matching ChatGPT document owns the
 * final idle/draft/limit check and reloads itself at most once. */
typedef struct {GWeakRef button,page;GCancellable *cancel;guint timer;} TileReload;
static TileReload *tile_reload;
static void tile_reload_popover_closed(GtkPopover *popover,gpointer unused){(void)unused;gtk_widget_destroy(GTK_WIDGET(popover));}
static void tile_reload_feedback(GtkWidget *button,const char *note){
 say(note);
 if(!button||!gtk_widget_get_mapped(button))return;
 GtkWidget *popover=gtk_popover_new(button),*label=gtk_label_new(note);
 gtk_label_set_line_wrap(GTK_LABEL(label),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(label),36);
 gtk_widget_set_margin_start(label,10);gtk_widget_set_margin_end(label,10);
 gtk_widget_set_margin_top(label,8);gtk_widget_set_margin_bottom(label,8);
 gtk_container_add(GTK_CONTAINER(popover),label);
 g_signal_connect(popover,"closed",G_CALLBACK(tile_reload_popover_closed),NULL);
 gtk_widget_show(label);gtk_popover_popup(GTK_POPOVER(popover));
}
static gboolean tile_reload_timeout(gpointer data){
 TileReload *r=data;r->timer=0;g_cancellable_cancel(r->cancel);return G_SOURCE_REMOVE;
}
static void tile_reload_done(GObject *view,GAsyncResult *result,gpointer data){
 TileReload *r=data;char *answer=fleet_script_result(view,result);
 if(r->timer)g_source_remove(r->timer);
 GObject *owned_button=g_weak_ref_get(&r->button),*page=g_weak_ref_get(&r->page);
 Tab *t=page?g_object_get_data(page,"tab"):NULL;
 GtkWidget *button=owned_button?GTK_WIDGET(owned_button):NULL;
 if(button)gtk_widget_set_sensitive(button,TRUE);
 if(t&&t->view==GTK_WIDGET(view)){
  if(!g_strcmp0(answer,"requested")){
   t->worker_status_when=0;worker_lights_render();say("Refreshing this chat only.");
  }else if(!g_strcmp0(answer,"limited"))
   tile_reload_feedback(button,"ChatGPT is limiting this chat. Fleet did not refresh it.");
  else if(!g_strcmp0(answer,"working"))
   tile_reload_feedback(button,"This chat is still replying. Nothing was refreshed.");
  else if(!g_strcmp0(answer,"draft"))
   tile_reload_feedback(button,"This chat has a draft or attachment. Nothing was refreshed.");
  else tile_reload_feedback(button,"Fleet couldn’t confirm a safe refresh. It won’t try again on its own.");
 }
 if(page)g_object_unref(page);
 if(owned_button)g_object_unref(owned_button);
 g_weak_ref_clear(&r->button);g_weak_ref_clear(&r->page);g_object_unref(r->cancel);g_free(r);g_free(answer);tile_reload=NULL;
}
static void worker_refresh_one(GtkWidget *button,gpointer data){
 Tab *t=data;
 if(!worker_grid||!t||!t->page)return;
 if(fleet_batch||fleet_resume_source||tile_reload){tile_reload_feedback(button,"Wait for the current Fleet action to finish.");return;}
 if(!t->view||!wk.evaluate||!wk.evaluate_finish){
  tile_reload_feedback(button,"This chat isn’t loaded. Refresh does not wake a saved tab.");return;
 }
 if(wk.loading(t->view)){
  tile_reload_feedback(button,"This chat is already loading.");return;
 }
 const char *uri=wk.uri(t->view);char id[37];
 if(!fleet_chat_id(uri,id)&&!fleet_fresh_chat(uri)){
  tile_reload_feedback(button,"Use normal Reload for non-chat pages.");return;
 }
 if(t->tile_reload_last&&g_get_monotonic_time()-t->tile_reload_last<8*G_USEC_PER_SEC){
  tile_reload_feedback(button,"Give this chat a moment before refreshing again.");return;
 }
 t->tile_reload_last=g_get_monotonic_time();
 TileReload *r=g_new0(TileReload,1);tile_reload=r;
 g_weak_ref_init(&r->button,G_OBJECT(button));g_weak_ref_init(&r->page,G_OBJECT(t->page));
 r->cancel=g_cancellable_new();r->timer=g_timeout_add(2600,tile_reload_timeout,r);
 char *uri64=g_base64_encode((const guchar *)uri,strlen(uri));
 char *js=g_strdup_printf(FLEET_RELOAD_SCRIPT,uri64,(long long)(g_get_real_time()/1000+2100));g_free(uri64);
 gtk_widget_set_sensitive(button,FALSE);
 wk.evaluate(t->view,js,-1,NULL,NULL,r->cancel,tile_reload_done,r);g_free(js);
}
static void worker_toggle(GtkWidget *w,gpointer data){
 (void)w;(void)data;
 if(worker_grid){worker_exit();return;}
 if(worker_building||perf_single)return;
 int selected=gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook));
 if(selected<0)return;
 worker_building=TRUE;
 /* Explicit grid action allocates blank local tabs if required. It never
  * navigates an unselected URL, sends a prompt, or creates a new profile. */
 chrome_batch_begin();
 while(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))<WORKER_CAPACITY)
  if(!new_tab(NULL,0))break;
 chrome_batch_end();
 int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 worker_active=active();
 worker_grid=gtk_grid_new();gtk_widget_set_name(worker_grid,"aether-workers");
 gtk_grid_set_row_homogeneous(GTK_GRID(worker_grid),TRUE);
 gtk_grid_set_column_homogeneous(GTK_GRID(worker_grid),TRUE);
 gtk_grid_set_row_spacing(GTK_GRID(worker_grid),4);gtk_grid_set_column_spacing(GTK_GRID(worker_grid),4);
 /* Build offscreen so Lite's hidden WebKit views never map during reparenting. */
 gtk_box_pack_start(GTK_BOX(gtk_widget_get_parent(notebook)),worker_grid,TRUE,TRUE,0);
 for(int i=0;i<WORKER_CAPACITY&&i<n;i++){
  GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),(selected+i)%n);
  Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(!t)continue;worker_tabs[i]=t;
  GtkWidget *card=gtk_box_new(GTK_ORIENTATION_VERTICAL,2),*head=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4);
  t->worker_body=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  t->worker_cover=gtk_button_new_with_label("Chat hidden · click to view");
  gtk_widget_set_no_show_all(t->worker_cover,TRUE);
  gtk_button_set_relief(GTK_BUTTON(t->worker_cover),GTK_RELIEF_NONE);
  g_signal_connect(t->worker_cover,"clicked",G_CALLBACK(worker_select_click),t);
  gtk_box_pack_start(GTK_BOX(t->worker_body),t->worker_cover,TRUE,TRUE,0);
  char number[20];snprintf(number,sizeof number,"W%02d",i+1);
  t->worker_select_button=gtk_button_new_with_label(number);
  gtk_style_context_add_class(gtk_widget_get_style_context(t->worker_select_button),"fleet-control");
  char *slot_tip=g_strdup_printf("Grid slot %d. Select this chat. Its name is shown next to the slot.",i+1);
  gtk_widget_set_tooltip_text(t->worker_select_button,slot_tip);
  atk_object_set_name(gtk_widget_get_accessible(t->worker_select_button),slot_tip);g_free(slot_tip);
  t->worker_title=gtk_label_new(gtk_label_get_text(GTK_LABEL(t->label)));
  gtk_label_set_ellipsize(GTK_LABEL(t->worker_title),PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars(GTK_LABEL(t->worker_title),24);
  gtk_label_set_xalign(GTK_LABEL(t->worker_title),0);
  gtk_box_pack_start(GTK_BOX(head),t->worker_select_button,FALSE,FALSE,0);
  if(worker_lights_enabled){
   t->worker_light=gtk_label_new("○");
   gtk_widget_set_tooltip_text(t->worker_light,"Not checked or not confirmed");
   atk_object_set_name(gtk_widget_get_accessible(t->worker_light),"Not checked or not confirmed");
   gtk_box_pack_start(GTK_BOX(head),t->worker_light,FALSE,FALSE,0);
  }
  gtk_box_pack_start(GTK_BOX(head),t->worker_title,TRUE,TRUE,0);
  GtkWidget *full=gtk_button_new_from_icon_name("view-fullscreen-symbolic",GTK_ICON_SIZE_MENU);
  gtk_button_set_relief(GTK_BUTTON(full),GTK_RELIEF_NONE);
  gtk_widget_set_tooltip_text(full,"Open this tab full size");
  atk_object_set_name(gtk_widget_get_accessible(full),"Open this tab full size");
  gtk_style_context_add_class(gtk_widget_get_style_context(full),"fleet-control");
  gtk_box_pack_end(GTK_BOX(head),full,FALSE,FALSE,0);
  g_signal_connect(full,"clicked",G_CALLBACK(worker_open_full),t);
  if(worker_lights_enabled){
   GtkWidget *refresh_one=gtk_button_new_from_icon_name("view-refresh-symbolic",GTK_ICON_SIZE_MENU);
   gtk_widget_set_name(refresh_one,"worker-refresh-button");gtk_button_set_relief(GTK_BUTTON(refresh_one),GTK_RELIEF_NONE);
   gtk_widget_set_tooltip_text(refresh_one,"Refresh just this chat. Leaves busy, limited, and unsent chats alone.");
   atk_object_set_name(gtk_widget_get_accessible(refresh_one),"Refresh just this worker chat");
   gtk_style_context_add_class(gtk_widget_get_style_context(refresh_one),"fleet-control");
   g_signal_connect(refresh_one,"clicked",G_CALLBACK(worker_refresh_one),t);
   gtk_box_pack_end(GTK_BOX(head),refresh_one,FALSE,FALSE,0);
  }
  if(g_str_has_prefix(t->url,"https://chatgpt.com/dots/"))
   gtk_widget_set_tooltip_text(t->worker_title,"Dot conversation: excluded from Fleet");
  g_signal_connect(t->worker_select_button,"clicked",G_CALLBACK(worker_select_click),t);
  gtk_box_pack_start(GTK_BOX(card),head,FALSE,FALSE,0);
  gtk_box_pack_start(GTK_BOX(card),t->worker_body,TRUE,TRUE,0);
  gtk_widget_set_hexpand(card,TRUE);gtk_widget_set_vexpand(card,TRUE);
  gtk_grid_attach(GTK_GRID(worker_grid),card,i%4,i/4,1,1);gtk_widget_show_all(card);
  if(t->placeholder){gtk_widget_destroy(t->placeholder);t->placeholder=NULL;}
  if(t->view){worker_move(t->view,t->worker_body);worker_compact_zoom(t);}else home(t);
 }
 g_signal_connect_after(worker_grid,"size-allocate",G_CALLBACK(worker_geometry),NULL);
 worker_highlight();
 gtk_widget_hide(notebook);gtk_widget_show_all(worker_grid);
 gtk_button_set_label(GTK_BUTTON(worker_button),"Tabs");setting_visible(worker_button,TRUE);
 if(fleet_resume_button)gtk_widget_show(fleet_resume_button);
 if(worker_lite_button)gtk_widget_show(worker_lite_button);
 if(worker_status_menu&&worker_lights_enabled){gtk_widget_show(worker_status_menu);worker_light_next=0;worker_lights_render();
  worker_light_clock=g_timeout_add_full(G_PRIORITY_DEFAULT,1200,worker_lights_tick,NULL,NULL);}
 worker_building=FALSE;resize_apply_all();refresh(active());
 if(renderer_report)fprintf(stderr,"AETHER_WORKERS enter slots=%d live=%u\n",MIN(n,WORKER_CAPACITY),live_views);
}
#endif
static void switch_page(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)n;(void)index;(void)d;Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(t){
#ifndef TEST_GTK_ABI
 if(worker_grid&&!worker_building){
  if(!t->worker_body){worker_active=t;worker_exit();}
  else worker_active=t;
  if(worker_grid)worker_highlight();
 }
#endif
 if(!t->defer_home&&!t->placeholder&&!t->view&&!auto_resume_eligible(t)&&(!t->dormant||auto_resume_ready||test_mode)){home(t);}
 if(t->info_idle){cancel_tab_info(t);update_tab(t);}
 entry_if_changed(address,t->url);
 sensitive_if_changed(back_button,t->view&&wk.can_back(t->view));
 sensitive_if_changed(forward_button,t->view&&wk.can_forward(t->view));
 sensitive_if_changed(reload_button,t->view!=NULL);
 sensitive_if_changed(sleep_button,t->view!=NULL);
 connection_status(t);schedule_session_save();queue_auto_resume(t);
 }}
static int resolve_browser_input(const char *input,char *out,size_t cap,int *alias){
 if(!resolve_input(input,out,cap,alias))return 0;
 const char *q=input;while(g_ascii_isspace(*q))q++;
 const char ddg[]="https://duckduckgo.com/?q=";
 if(*q=='?'&&browser_prefs[P_SEARCH]&&g_str_has_prefix(out,ddg)){
  static const char *prefixes[]={ "https://duckduckgo.com/?q=","https://www.google.com/search?q=","https://www.bing.com/search?q=","https://search.brave.com/search?q="};
  char *url=g_strconcat(prefixes[browser_prefs[P_SEARCH]],out+sizeof ddg-1,NULL);
  gboolean fits=strlen(url)<cap;if(fits)g_strlcpy(out,url,cap);g_free(url);if(!fits)return 0;
 }
 return 1;
}
static void navigate(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=active();if(!t)return;char u[URL_MAX];int a;if(!resolve_browser_input(gtk_entry_get_text(GTK_ENTRY(address)),u,sizeof u,&a)){say("Invalid address or search. Use ? before an explicit search.");return;}
 if(!secure_web_url(u)){say("Blocked public HTTP: enter an HTTPS address. Local loopback HTTP is permitted.");return;}
 if(!t->view&&!renderer_budget_available()){renderer_budget_notice();return;}
 if(t->view&&duplicate_navigation(u,wk.uri(t->view),wk.loading(t->view))){say("Already loading this address.");return;}
 t->failed=0;if(t->session){wk.session_unref(t->session);t->session=NULL;}t->alias=a;t->remembered_title[0]=0;snprintf(t->url,sizeof t->url,"%s",u);if(t->view)wk.load(t->view,u);else if(!wake(t)){if(!t->placeholder)home(t);return;}refresh(t);schedule_session_save();
}
static void count_tabs(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)page;(void)index;(void)d;char text[40];snprintf(text,sizeof text,"%d / %d",gtk_notebook_get_n_pages(n),TAB_MAX);label_if_changed(tab_count,text);}
static void plus(GtkWidget *w,gpointer d){(void)w;(void)d;
#ifndef TEST_GTK_ABI
 int previous=gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook));
#endif
 Tab *t=new_tab(NULL,1);if(t){
#ifndef TEST_GTK_ABI
  if(settings_state.new_position&&previous>=0)gtk_notebook_reorder_child(GTK_NOTEBOOK(notebook),t->page,previous+1);
  switch(settings_state.render_mode){case 1:t->intent=AETHER_EXPLICIT_TEXT;t->software=1;break;case 2:t->intent=AETHER_AUTO_TEXT;t->software=0;break;case 3:t->intent=AETHER_MEDIA;t->software=0;break;default:break;}
#endif
  refresh(t);if(browser_prefs[P_FOCUS])gtk_widget_grab_focus(address);
 }}

static void text_plus(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=new_tab(NULL,1);if(t){t->intent=AETHER_EXPLICIT_TEXT;t->software=1;refresh(t);gtk_widget_grab_focus(address);say("Text tab: use a default tab for video.");}}
static void default_plus(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=new_tab(NULL,1);if(t){t->intent=AETHER_MEDIA;t->software=0;refresh(t);gtk_widget_grab_focus(address);}}
static void auto_plus(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=new_tab(NULL,1);if(t){t->intent=AETHER_AUTO_TEXT;t->software=0;refresh(t);gtk_widget_grab_focus(address);say(calibrated_text?"Auto text: local calibration selected software for new views.":"Auto text: no accepted calibration; system default.");}}
static void nav_action(GtkWidget *w,gpointer d){(void)w;Tab *t=active();if(!t||!t->view)return;int op=(int)(long)d;if(op==1)wk.back(t->view);else if(op==2)wk.forward(t->view);else if(op==3)wk.reload(t->view);else wk.stop(t->view);}
static int confirm(const char *text){GtkWidget *dlg=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_WARNING,GTK_BUTTONS_OK_CANCEL,"%s",text);int r=gtk_dialog_run(GTK_DIALOG(dlg));gtk_widget_destroy(dlg);return r==GTK_RESPONSE_OK;}
static void release_view(Tab *t){cancel_tab_info(t);if(!t->view)return;GtkWidget *v=t->view;t->view=NULL;g_assert(live_views>0);live_views--;g_signal_handlers_disconnect_by_data(v,t);gtk_widget_destroy(v);
#ifndef TEST_GTK_ABI
 worker_apply_visibility(t);
#endif
}
static void sleep_tab(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=active();if(!t||!t->view)return;if(active_downloads){say("Wait for active downloads before suspending tabs.");return;}if(wk.audio(t->view)||wk.loading(t->view)){say("Wait for loading/audio to stop before sleeping this tab.");return;}if(!*t->url){say("No restorable HTTP(S) address.");return;}
 if(!confirm("Suspend this tab? Running scripts, unsaved forms and media state may be lost. Navigation history is retained where WebKit supports it."))return;
 if(active_downloads||wk.audio(t->view)||wk.loading(t->view)){say("Tab became active while confirming. Sleep cancelled.");return;}
 t->session=wk.session_get(t->view);release_view(t);t->dormant=1;t->failed=0;home(t);refresh(t);
}
#ifndef TEST_GTK_ABI
static gboolean can_suspend_background(Tab *t,Tab *selected){
 return t&&t!=selected&&t->view&&!t->worker_body&&!t->pinned&&!t->popup&&secure_web_url(t->url)&&!wk.audio(t->view)&&!wk.loading(t->view);
}
static void suspend_background(GtkWidget *w,gpointer data){
 (void)w;(void)data;if(active_downloads){say("Finish active downloads before suspending background tabs.");return;}
 unsigned candidates=0;Tab *selected=active();GList *pages=gtk_container_get_children(GTK_CONTAINER(notebook));
 for(GList *it=pages;it;it=it->next)if(can_suspend_background(g_object_get_data(G_OBJECT(it->data),"tab"),selected))candidates++;
 g_list_free(pages);
 if(!candidates){say("No eligible background tabs to suspend.");return;}
 char question[256];g_snprintf(question,sizeof question,"Suspend up to %u non-loading, non-audible background tabs? Unsaved forms and running scripts may be lost. Active, pinned, popup, loading and audio tabs are excluded.",candidates);
 if(!confirm(question)||active_downloads)return;
 unsigned suspended=0;selected=active();pages=gtk_container_get_children(GTK_CONTAINER(notebook));
 for(GList *it=pages;it;it=it->next){
  Tab *t=g_object_get_data(G_OBJECT(it->data),"tab");
  if(!can_suspend_background(t,selected))continue;
  if(t->session)wk.session_unref(t->session);
  t->session=wk.session_get(t->view);release_view(t);t->dormant=1;t->failed=0;
  /* Build the dormant placeholder only when the tab is selected. */
  update_tab(t);suspended++;
 }
 g_list_free(pages);char result[120];g_snprintf(result,sizeof result,"Suspended %u background tabs. %u live renderers remain.",suspended,live_views);say(result);
}
#endif
static void forget_opener(Tab *t){if(t->opener_page){g_object_remove_weak_pointer(G_OBJECT(t->opener_page),(gpointer*)&t->opener_page);t->opener_page=NULL;}}
static void close_specific(Tab *t){if(!t)return;if(active_downloads&&t->view){say("Wait for active downloads before closing live tabs.");return;}if(t->view&&browser_prefs[P_CONFIRM]&&!confirm("Close this live tab? Unsaved page data may be lost."))return;
#ifndef TEST_GTK_ABI
 if(worker_grid)worker_exit();
#endif
 int i=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page);if(i<0)return;
 int was_active=t==active();
#ifndef TEST_GTK_ABI
 if(!private_mode&&browser_prefs[P_REMEMBER_CLOSED]&&secure_web_url(t->url)){
  if(closed_tab_count==20){memmove(closed_tab_urls,closed_tab_urls+1,19*sizeof closed_tab_urls[0]);closed_tab_count--;}
  g_strlcpy(closed_tab_urls[closed_tab_count++],t->url,URL_MAX);
 }
#endif
#ifndef TEST_GTK_ABI
 if(t->pinned)chrome_pinned_count--;
#endif
 if(t->session){wk.session_unref(t->session);}
 forget_opener(t);release_view(t);gtk_notebook_remove_page(GTK_NOTEBOOK(notebook),i);free(t);
 int remaining=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 if(!remaining)new_tab(NULL,1);
 else if(was_active&&browser_prefs[P_CLOSE_FOCUS])gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),CLAMP(browser_prefs[P_CLOSE_FOCUS]==1?i-1:i,0,remaining-1));
 refresh(active());schedule_session_save();}
static void popup_close(void *view,gpointer data){Tab *t=data;if(!t||!t->popup||t->view!=view||active_downloads)return;int n=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page);if(n<0)return;
#ifndef TEST_GTK_ABI
 if(worker_grid)worker_exit();
 if(t->pinned)chrome_pinned_count--;
#endif
 /* A provider closing its own popup should return focus to the actual
  * opener, not whichever unrelated tab happens to be adjacent. Never
  * steal focus if the user already switched away. */
 GtkWidget *opener=t->opener_page?g_object_ref(t->opener_page):NULL;
 gboolean selected=active()==t;forget_opener(t);release_view(t);gtk_notebook_remove_page(GTK_NOTEBOOK(notebook),n);free(t);
 if(!gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)))new_tab(NULL,1);
 else if(selected&&opener){int i=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),opener);if(i>=0)gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),i);}
 gboolean returned=selected&&opener&&active()&&active()->page==opener;
 if(opener)g_object_unref(opener);
 refresh(active());if(selected&&active()&&active()->view)gtk_widget_grab_focus(active()->view);
 if(renderer_report&&returned&&!strcmp(gtk_entry_get_text(GTK_ENTRY(address)),active()->url))fputs("AETHER_POPUP_OPENER_RESTORED\n",stderr);
 if(renderer_report)fputs("AETHER_POPUP_CLOSED\n",stderr);
 schedule_session_save();
}
static void close_tab(GtkWidget *w,gpointer d){(void)w;(void)d;close_specific(active());}
static void tab_close_click(GtkWidget *w,gpointer data){(void)w;close_specific(data);}
#ifndef TEST_GTK_ABI
static void pin_current(GtkWidget *w,gpointer d){
 (void)w;(void)d;Tab *t=active();if(!t)return;
 t->pinned=!t->pinned;chrome_pinned_count+=t->pinned?1:-1;update_tab(t);chrome_refresh_tabs(TRUE);
 say(t->pinned?"Tab pinned for this session.":"Tab unpinned.");
}
static void duplicate_current(GtkWidget *w,gpointer d){
 (void)w;(void)d;Tab *t=active();if(!t||!secure_web_url(t->url)){say("No web address to duplicate.");return;}
 Tab *copy=new_tab(t->url,1);if(copy){copy->intent=t->intent;copy->software=t->software;refresh(copy);say("URL duplicated as a suspended tab.");}
}
static void reopen_closed(GtkWidget *w,gpointer d){
 (void)w;(void)d;if(private_mode||!browser_prefs[P_REMEMBER_CLOSED]||!closed_tab_count){say("No recently closed tab in memory.");return;}
 if(new_tab(closed_tab_urls[closed_tab_count-1],1)){memset(closed_tab_urls[--closed_tab_count],0,URL_MAX);say("Closed URL restored as a suspended tab.");}
}
typedef struct {GtkWidget *dialog,*list,*search;char *query;} TabFinder;
static gboolean tab_finder_match(const char *haystack,const char *query){
 if(!haystack||!query)return FALSE;
 char **terms=g_strsplit_set(query," \t",-1);gboolean match=TRUE;
 for(int i=0;terms[i];i++)if(*terms[i]&&!strstr(haystack,terms[i])){match=FALSE;break;}
 g_strfreev(terms);return match;
}
static gboolean tab_finder_filter(GtkListBoxRow *row,gpointer data){
 TabFinder *f=data;GtkWidget *page=g_object_get_data(G_OBJECT(row),"page");
 const char *key=g_object_get_data(G_OBJECT(row),"search-key");
 return gtk_notebook_page_num(GTK_NOTEBOOK(notebook),page)>=0&&tab_finder_match(key,f->query);
}
static void tab_finder_search(GtkWidget *w,gpointer data){
 TabFinder *f=data;g_free(f->query);f->query=g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(w)),-1);
 gtk_list_box_invalidate_filter(GTK_LIST_BOX(f->list));gtk_list_box_unselect_all(GTK_LIST_BOX(f->list));
 for(int i=0;;i++){GtkListBoxRow *row=gtk_list_box_get_row_at_index(GTK_LIST_BOX(f->list),i);if(!row)break;if(tab_finder_filter(row,f)){gtk_list_box_select_row(GTK_LIST_BOX(f->list),row);break;}}
}
static void tab_finder_activate(GtkWidget *w,gpointer data){(void)w;TabFinder *f=data;GtkListBoxRow *row=gtk_list_box_get_selected_row(GTK_LIST_BOX(f->list));if(row&&tab_finder_filter(row,f))gtk_dialog_response(GTK_DIALOG(f->dialog),GTK_RESPONSE_ACCEPT);}
static void tab_finder_row(GtkListBox *list,GtkListBoxRow *row,gpointer data){(void)list;TabFinder *f=data;if(tab_finder_filter(row,f)){gtk_list_box_select_row(GTK_LIST_BOX(f->list),row);gtk_dialog_response(GTK_DIALOG(f->dialog),GTK_RESPONSE_ACCEPT);}}
static void find_tab(GtkWidget *w,gpointer data){
 (void)w;(void)data;TabFinder f={0};f.query=g_strdup("");
 f.dialog=gtk_dialog_new_with_buttons("Find a tab",GTK_WINDOW(window),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,"Switch",GTK_RESPONSE_ACCEPT,NULL);
 gtk_widget_set_name(f.dialog,"aether-tab-finder");gtk_window_set_default_size(GTK_WINDOW(f.dialog),540,420);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(f.dialog));gtk_container_set_border_width(GTK_CONTAINER(box),12);gtk_box_set_spacing(GTK_BOX(box),8);
 f.search=gtk_search_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(f.search),"Search open tabs by title or address");gtk_box_pack_start(GTK_BOX(box),f.search,FALSE,FALSE,0);
 GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);gtk_box_pack_start(GTK_BOX(box),scroll,TRUE,TRUE,0);
 f.list=gtk_list_box_new();gtk_list_box_set_selection_mode(GTK_LIST_BOX(f.list),GTK_SELECTION_SINGLE);gtk_container_add(GTK_CONTAINER(scroll),f.list);
 int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 for(int i=0;i<n;i++){
  GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(!t)continue;
  const char *title=gtk_label_get_text(GTK_LABEL(t->label));char *url=g_utf8_make_valid(t->url,-1),*both=g_strjoin(" ",title,url,NULL);
  GtkWidget *row=gtk_list_box_row_new(),*details=gtk_box_new(GTK_ORIENTATION_VERTICAL,2);gtk_container_set_border_width(GTK_CONTAINER(details),7);
  char *caption=g_strdup_printf("%s  %s",t->pinned?"◆":t->dormant?"◐":"●",title);GtkWidget *heading=gtk_label_new(caption),*address_label=gtk_label_new(*url?url:"New tab");g_free(caption);
  gtk_label_set_xalign(GTK_LABEL(heading),0);gtk_label_set_xalign(GTK_LABEL(address_label),0);gtk_label_set_ellipsize(GTK_LABEL(heading),PANGO_ELLIPSIZE_END);gtk_label_set_ellipsize(GTK_LABEL(address_label),PANGO_ELLIPSIZE_END);
  gtk_box_pack_start(GTK_BOX(details),heading,FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(details),address_label,FALSE,FALSE,0);gtk_container_add(GTK_CONTAINER(row),details);
  g_object_set_data_full(G_OBJECT(row),"page",g_object_ref(page),g_object_unref);g_object_set_data_full(G_OBJECT(row),"search-key",g_utf8_casefold(both,-1),g_free);g_free(both);g_free(url);gtk_container_add(GTK_CONTAINER(f.list),row);
 }
 gtk_list_box_set_filter_func(GTK_LIST_BOX(f.list),tab_finder_filter,&f,NULL);g_signal_connect(f.search,"changed",G_CALLBACK(tab_finder_search),&f);g_signal_connect(f.search,"activate",G_CALLBACK(tab_finder_activate),&f);g_signal_connect(f.list,"row-activated",G_CALLBACK(tab_finder_row),&f);
 gtk_widget_show_all(f.dialog);tab_finder_search(f.search,&f);gtk_widget_grab_focus(f.search);
 if(gtk_dialog_run(GTK_DIALOG(f.dialog))==GTK_RESPONSE_ACCEPT){
  GtkListBoxRow *row=gtk_list_box_get_selected_row(GTK_LIST_BOX(f.list));
  if(row&&tab_finder_filter(row,&f)){GtkWidget *page=g_object_get_data(G_OBJECT(row),"page");int index=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),page);if(index>=0)gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),index);}
 }
 gtk_widget_destroy(f.dialog);g_free(f.query);
}
static void tab_menu_clicked(GtkWidget *w,gpointer d){
 (void)d;GtkWidget *menu=gtk_menu_new();Tab *t=active();
 GtkWidget *pin=gtk_menu_item_new_with_label(t&&t->pinned?"Unpin active tab":"Pin active tab"),*dup=gtk_menu_item_new_with_label("Duplicate URL"),*reopen=gtk_menu_item_new_with_label("Reopen closed tab"),*close=gtk_menu_item_new_with_label("Close active tab");
 gtk_widget_set_sensitive(pin,t!=NULL);gtk_widget_set_sensitive(dup,t&&secure_web_url(t->url));gtk_widget_set_sensitive(reopen,!private_mode&&closed_tab_count>0);
 gtk_menu_shell_append(GTK_MENU_SHELL(menu),pin);gtk_menu_shell_append(GTK_MENU_SHELL(menu),dup);gtk_menu_shell_append(GTK_MENU_SHELL(menu),reopen);gtk_menu_shell_append(GTK_MENU_SHELL(menu),close);
 GtkWidget *find=gtk_menu_item_new_with_label("Find a tab");gtk_menu_shell_append(GTK_MENU_SHELL(menu),find);g_signal_connect(find,"activate",G_CALLBACK(find_tab),NULL);
 g_signal_connect(pin,"activate",G_CALLBACK(pin_current),NULL);g_signal_connect(dup,"activate",G_CALLBACK(duplicate_current),NULL);g_signal_connect(reopen,"activate",G_CALLBACK(reopen_closed),NULL);g_signal_connect(close,"activate",G_CALLBACK(close_tab),NULL);
 gtk_menu_attach_to_widget(GTK_MENU(menu),w,NULL);g_signal_connect_swapped(menu,"selection-done",G_CALLBACK(gtk_widget_destroy),menu);
 gtk_widget_show_all(menu);GdkEvent *event=gtk_get_current_event();gtk_menu_popup_at_widget(GTK_MENU(menu),w,GDK_GRAVITY_SOUTH_EAST,GDK_GRAVITY_NORTH_EAST,event);if(event)gdk_event_free(event);
}
#endif
/* Independent crash-recovery URL list; manual saved sessions are never overwritten. */
#ifndef TEST_GTK_ABI
static CheckpointQueue session_queue={.path=checkpoint_path,.write=save_checkpoint};
static CheckpointSnapshot *capture_checkpoint(void){
 const char *urls[TAB_MAX];int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),index=active_index();
 if(n<=0||n>TAB_MAX||index<0||index>=n)return NULL;
 GList *pages=gtk_container_get_children(GTK_CONTAINER(notebook));int i=0;
 for(GList *it=pages;it&&i<n;it=it->next){Tab *t=g_object_get_data(G_OBJECT(it->data),"tab");urls[i++]=t?t->url:"";}
 CheckpointSnapshot *s=i==n?checkpoint_snapshot(urls,(size_t)n,(size_t)index):NULL;
 g_list_free(pages);return s;
}
static gboolean flush_session_checkpoint(void){
 if(private_mode||test_mode||perf_single||!notebook)return FALSE;
 return checkpoint_flush(&session_queue,capture_checkpoint());
}
#endif
static gboolean save_open_session(gpointer unused){
 (void)unused;session_timer=0;
 if(!session_ready||private_mode||test_mode||!notebook)return G_SOURCE_REMOVE;
#ifndef TEST_GTK_ABI
 if(!committed_autosave)return G_SOURCE_REMOVE;
 if(checkpoint_submit(&session_queue,capture_checkpoint())&&scheduler_report)session_writes++;
#else
 const char *urls[TAB_MAX];int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 for(int i=0;i<n;i++){
   Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");
   urls[i]=t?t->url:"";
 }
 /* Skip identical durable snapshots, including repeated title/navigation signals.
    Retain exact URL/order/selection comparison, no hash collision shortcut. */
 static char *last[TAB_MAX];static int last_n=-1,last_index=-1;
 int index=active_index();
 if(n<=0)return G_SOURCE_REMOVE;
 int same=n==last_n&&index==last_index;
 for(int i=0;same&&i<n;i++)if(strcmp(last[i],urls[i]))same=0;
 if(same)return G_SOURCE_REMOVE;
 if(scheduler_report)session_writes++;
 if(!save_checkpoint(checkpoint_path,urls,(size_t)n,(size_t)index))fputs("Aether: open-session checkpoint not saved.\n",stderr);
 else{for(int i=0;i<n;i++){if(!last[i]||strcmp(last[i],urls[i])){g_free(last[i]);last[i]=g_strdup(urls[i]);}}for(int i=n;i<last_n;i++)g_clear_pointer(&last[i],g_free);last_n=n;last_index=index;}
#endif
 return G_SOURCE_REMOVE;
}
static void schedule_session_save(void){
 if(scheduler_report)session_requests++;
 if(!session_ready||private_mode||test_mode||session_timer)return;
 #ifndef TEST_GTK_ABI
 if(!committed_autosave)return;
 session_timer=g_timeout_add((guint)committed_save_delay,save_open_session,NULL);
 #else
 session_timer=g_timeout_add(1200,save_open_session,NULL);
 #endif
}
static void tabs_reordered(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)n;(void)page;(void)index;(void)d;schedule_session_save();}
static guint warmup_source;
static gboolean warm_engine(gpointer unused){(void)unused;warmup_source=0;if(!private_mode&&!test_mode&&browser_prefs[P_WARMUP]&&!wk.ctx&&!engine_failed){gint64 start=g_get_monotonic_time();if(engine()&&renderer_report)fprintf(stderr,"AETHER_WARMUP context_ms=%.3f\n",(g_get_monotonic_time()-start)/1000.0);}return G_SOURCE_REMOVE;}
static gboolean save_on_close(GtkWidget *w,GdkEvent *event,gpointer d){
 (void)w;(void)event;(void)d;
 if(active_downloads){say("Wait for active downloads before closing Aether.");return TRUE;}
 if(warmup_source){g_source_remove(warmup_source);warmup_source=0;}
 if(session_timer){g_source_remove(session_timer);session_timer=0;}

#ifndef TEST_GTK_ABI
 if(session_ready&&!private_mode&&!test_mode&&committed_autosave&&!flush_session_checkpoint())fputs("Aether: final session checkpoint not saved.\n",stderr);
 checkpoint_drain(&session_queue);
#else
 save_open_session(NULL);
#endif
 session_ready=FALSE;
 return FALSE;
}
static size_t restore_open_session(void){
 if(private_mode||test_mode||perf_single)return 0;
 char (*urls)[URL_MAX]=calloc(TAB_MAX,URL_MAX);if(!urls)return 0;
 size_t n=read_checkpoint(checkpoint_path,urls,TAB_MAX,&restored_index);
 if(!n){restored_index=0;n=read_urls(autosave_path,urls,TAB_MAX);}
 size_t restored=0;for(size_t i=0;i<n;i++)if(new_tab(urls[i],0))restored++;
 free(urls);return restored;
}
static void save_tabs(GtkWidget *w,gpointer d){(void)w;(void)d;if(private_mode){say("Private session: session export disabled.");return;}if(!confirm("Save tab URLs to a private local session file? URLs may contain sensitive information. Cookies, forms and scripts are not exported."))return;const char *urls[TAB_MAX];int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));for(int i=0;i<n;i++){Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");urls[i]=t->url;}say(save_urls(state_path,urls,(size_t)n)?"Session URLs saved (local file, mode 0600).":"Unable to save session.");}
static void load_tabs(GtkWidget *w,gpointer d){(void)w;(void)d;if(private_mode){say("Private session: saved sessions are not read.");return;}char (*urls)[URL_MAX]=calloc(TAB_MAX,URL_MAX);if(!urls)return;int room=TAB_MAX-gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));size_t n=read_urls(state_path,urls,(size_t)room);
#ifndef TEST_GTK_ABI
 chrome_batch_begin();
#endif
 for(size_t i=0;i<n;i++)new_tab(urls[i],0);
#ifndef TEST_GTK_ABI
 chrome_batch_end();
#endif
 free(urls);say(n?"Saved tabs restored as dormant tabs. No pages loaded.":"No saved sessions or tab limit reached.");}
static GtkWidget *button(GtkWidget *bar,const char *label,GCallback cb,gpointer d){GtkWidget *b=gtk_button_new_with_label(label);gtk_box_pack_start(GTK_BOX(bar),b,FALSE,FALSE,0);g_signal_connect(b,"clicked",cb,d);return b;}
#if !defined(TEST_GTK_ABI) && !defined(AETHER_WEB_TEST)
#include "update_ui.h"
#endif
/* Deliberate image-only fallback; normal Ctrl+V stays with WebKit.
 * No global JavaScript clipboard permission, polling, or temporary files.
 * The isolated world binds one request to the original focused editor. */
#define AETHER_PASTE_WORLD "AetherImagePaste"
#define AETHER_PASTE_EDITOR "const eligible=el=>!!(el&&el.isConnected&&!el.closest('[inert]')&&(el.isContentEditable||(el.tagName==='TEXTAREA'&&!el.disabled&&!el.readOnly)||(el.tagName==='INPUT'&&['text','search'].includes(el.type)&&!el.disabled&&!el.readOnly)));"
#define AETHER_PASTE_CAPTURE "(()=>{const dec=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));" AETHER_PASTE_EDITOR "if(location.href!==new TextDecoder().decode(dec('%s'))||!document.hasFocus())throw Error('destination changed');const el=document.activeElement;if(!eligible(el))throw Error('focus an editor');const old=globalThis.__aetherPaste;if(old)old.dispose('superseded');const state={token:'%s',el,created:performance.now(),reason:null,dispose:reason=>{if(state.reason)return;state.reason=reason;document.removeEventListener('focusout',state.onFocusOut,true);window.removeEventListener('blur',state.onBlur);state.el=null;},onFocusOut:()=>state.dispose('FOCUSOUT'),onBlur:()=>state.dispose('BLUR')};globalThis.__aetherPaste=state;document.addEventListener('focusout',state.onFocusOut,true);window.addEventListener('blur',state.onBlur);setTimeout(()=>state.dispose('EXPIRED'),5000);return true})()"
#define AETHER_PASTE_DISPATCH "(()=>{const dec=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));" AETHER_PASTE_EDITOR "const state=globalThis.__aetherPaste;if(!state)throw Error('AETHER_PASTE_STATE_MISSING');if(state.token!=='%s')throw Error('AETHER_PASTE_TOKEN_MISMATCH');if(state.reason)throw Error('AETHER_PASTE_CANCELLED_'+state.reason);const el=state.el;state.dispose('consumed');delete globalThis.__aetherPaste;if(location.href!==new TextDecoder().decode(dec('%s')))throw Error('AETHER_PASTE_URI_CHANGED');if(!document.hasFocus())throw Error('AETHER_PASTE_DOCUMENT_BLURRED');if(document.activeElement!==el)throw Error('AETHER_PASTE_EDITOR_CHANGED');if(!eligible(el))throw Error('AETHER_PASTE_EDITOR_INELIGIBLE');if(performance.now()-state.created>5000)throw Error('AETHER_PASTE_EXPIRED');const file=new File([dec('%s')],'clipboard.png',{type:'image/png'});const dt=new DataTransfer();dt.items.add(file);el.dispatchEvent(new ClipboardEvent('paste',{clipboardData:dt,bubbles:true,cancelable:true,composed:true}));return true})()"
typedef struct {GWeakRef view;char *uri,*token;guint serial;gint64 began;GObject *manager;void *world_script;void (*remove_script)(void*,void*);void (*unref_script)(void*);} ImagePaste;
static int image_paste_pending=0;
static int page_focus(GtkWidget *view){GtkWidget *focused=gtk_window_get_focus(GTK_WINDOW(window));return focused&&(focused==view||gtk_widget_is_ancestor(focused,view));}
static void paste_trace(const char *stage){if(renderer_report)fprintf(stderr,"AETHER_IMAGE_PASTE %s\n",stage);}
static void paste_trace_error(const char *stage,GError *error){
 if(!renderer_report)return;
 /* Only fixed reason codes: never print arbitrary JS exceptions, URI or clipboard bytes. */
 const char *reason="unknown";
 if(!error)reason="no-result";
 else {
  const char *m=error->message?error->message:"";
  const char *known[]={"AETHER_PASTE_STATE_MISSING","AETHER_PASTE_TOKEN_MISMATCH","AETHER_PASTE_URI_CHANGED","AETHER_PASTE_DOCUMENT_BLURRED","AETHER_PASTE_EDITOR_CHANGED","AETHER_PASTE_EDITOR_INELIGIBLE","AETHER_PASTE_EXPIRED","AETHER_PASTE_CANCELLED_FOCUSOUT","AETHER_PASTE_CANCELLED_BLUR","AETHER_PASTE_CANCELLED_EXPIRED","destination changed","focus an editor","ReferenceError","TypeError","SecurityError","SyntaxError","NotSupportedError"};
  for(guint i=0;i<G_N_ELEMENTS(known);i++)if(strstr(m,known[i])){reason=known[i];break;}
 }
 fprintf(stderr,"AETHER_IMAGE_PASTE %s reason=%s error_code=%d\n",stage,reason,error?error->code:0);
}
/* Hold the isolated world across both asynchronous evaluations. The inert script
 * is registered only for this request; never expose a message channel to pages. */
static gboolean image_paste_world(ImagePaste *p,void *view){
 void *(*manager_get)(void*)=NULL;
 void *(*script_new)(const char*,int,int,const char*,const char *const*,const char *const*)=NULL;
 void (*script_add)(void*,void*)=NULL;
 *(void**)(&manager_get)=dlsym(wk.handle,"webkit_web_view_get_user_content_manager");
 *(void**)(&script_new)=dlsym(wk.handle,"webkit_user_script_new_for_world");
 *(void**)(&script_add)=dlsym(wk.handle,"webkit_user_content_manager_add_script");
 *(void**)(&p->remove_script)=dlsym(wk.handle,"webkit_user_content_manager_remove_script");
 *(void**)(&p->unref_script)=dlsym(wk.handle,"webkit_user_script_unref");
 if(!manager_get||!script_new||!script_add||!p->remove_script||!p->unref_script)return FALSE;
 void *manager=manager_get(view);if(!manager)return FALSE;
 /* WebKitUserContentInjectedFrames: top=1; injection time document start=0. */
 p->world_script=script_new("void 0;",1,0,AETHER_PASTE_WORLD,NULL,NULL);
 if(!p->world_script)return FALSE;
 p->manager=g_object_ref(manager);script_add(p->manager,p->world_script);
 paste_trace("world-retained");return TRUE;
}
static void image_paste_free(ImagePaste *p){if(p->world_script){p->remove_script(p->manager,p->world_script);p->unref_script(p->world_script);g_clear_object(&p->manager);paste_trace("world-released");}g_weak_ref_clear(&p->view);g_free(p->uri);g_free(p->token);g_free(p);image_paste_pending=0;paste_trace("request-released");}
static GObject *image_paste_destination(ImagePaste *p){
 GObject *v=g_weak_ref_get(&p->view);Tab *t=active();
 if(!v||!t||t->view!=(GtkWidget*)v||t->navigation_serial!=p->serial||t->failed||wk.loading(v)||!page_focus(GTK_WIDGET(v))||!gtk_window_is_active(GTK_WINDOW(window))||g_get_monotonic_time()-p->began>5000000||g_strcmp0(wk.uri(v),p->uri)){if(v)g_object_unref(v);paste_trace("destination-or-focus-changed");return NULL;}
 return v;
}
static void image_paste_finished(GObject *v,GAsyncResult *res,gpointer data){
 ImagePaste *p=data;GError *error=NULL;void *value=wk.evaluate_finish(v,res,&error);
 if(value)g_object_unref(value);
 if(error||!value){paste_trace_error("javascript-rejected",error);say("Image paste could not be delivered. Use the site's attachment picker.");g_clear_error(&error);}
 else {paste_trace("event-dispatched");say("Image paste event sent. Check the attachment preview before sending.");}
 image_paste_free(p);
}
static void image_received(GtkClipboard *clipboard,GdkPixbuf *pix,gpointer data){
 (void)clipboard;ImagePaste *p=data;GObject *v=image_paste_destination(p);
 if(!v){image_paste_free(p);return;}
 gchar *png=NULL;gsize length=0;GError *error=NULL;
 if(!pix||((guint64)gdk_pixbuf_get_width(pix)*gdk_pixbuf_get_height(pix)>16000000)||!gdk_pixbuf_save_to_buffer(pix,&png,&length,"png",&error,NULL)||!length||length>8*1024*1024){
  paste_trace("no-usable-image");say("No supported clipboard image (maximum 16 megapixels / 8 MiB PNG).");g_free(png);g_clear_error(&error);g_object_unref(v);image_paste_free(p);return;
 }
 gchar *payload=g_base64_encode((const guchar*)png,length),*url=g_base64_encode((const guchar*)p->uri,strlen(p->uri));g_free(png);
 /* The capture token is consumed before dispatch; only the same editor may
  * receive the synthetic event. A successful dispatch is not an upload. */
 gchar *script=g_strdup_printf(AETHER_PASTE_DISPATCH,p->token,url,payload);
 g_free(url);g_free(payload);
 if(renderer_report){fprintf(stderr,"AETHER_IMAGE_PASTE image-ready mime=image/png bytes=%" G_GSIZE_FORMAT " age_us=%" G_GINT64_FORMAT "\n",length,g_get_monotonic_time()-p->began);}
 wk.evaluate(v,script,-1,AETHER_PASTE_WORLD,NULL,NULL,image_paste_finished,p);g_free(script);g_object_unref(v);
}
static void image_paste_captured(GObject *view,GAsyncResult *res,gpointer data){
 ImagePaste *p=data;GError *error=NULL;void *value=wk.evaluate_finish(view,res,&error);GObject *v=image_paste_destination(p);
 if(value)g_object_unref(value);
 if(error||!value||!v){paste_trace_error("editor-capture-rejected",error);g_clear_error(&error);if(v)g_object_unref(v);image_paste_free(p);return;}
 paste_trace("editor-capture-complete");paste_trace("clipboard-request");gtk_clipboard_request_image(gtk_widget_get_clipboard(GTK_WIDGET(v),GDK_SELECTION_CLIPBOARD),image_received,p);g_object_unref(v);
}
static void paste_image(void){
 Tab *t=active();const char *u=t&&t->view?wk.uri(t->view):NULL;
 if(image_paste_pending||!u||!secure_web_url(u)||t->failed||wk.loading(t->view)||!page_focus(t->view)||!gtk_window_is_active(GTK_WINDOW(window))){paste_trace("request-refused");say("Focus a loaded secure page editor to paste an image.");return;}
 ImagePaste *p=g_new0(ImagePaste,1);g_weak_ref_init(&p->view,G_OBJECT(t->view));p->uri=g_strdup(u);p->token=g_uuid_string_random();p->serial=t->navigation_serial;p->began=g_get_monotonic_time();image_paste_pending=1;
 if(!image_paste_world(p,t->view)){paste_trace("world-unavailable");say("Image paste unavailable. Use the site attachment picker.");image_paste_free(p);return;}
 gchar *url=g_base64_encode((const guchar*)p->uri,strlen(p->uri));gchar *script=g_strdup_printf(AETHER_PASTE_CAPTURE,url,p->token);g_free(url);
 paste_trace("editor-capture");wk.evaluate(t->view,script,-1,AETHER_PASTE_WORLD,NULL,NULL,image_paste_captured,p);g_free(script);
}
static gboolean image_paste_shortcut(GdkEventKey *event){
 guint mods=event->state&(GDK_CONTROL_MASK|GDK_MOD1_MASK|GDK_SHIFT_MASK);
 return (event->keyval==GDK_KEY_v||event->keyval==GDK_KEY_V)&&
 (mods==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)||mods==(GDK_CONTROL_MASK|GDK_MOD1_MASK));
}
static gboolean image_key(GtkWidget *view,GdkEventKey *event,gpointer data){
 (void)data;
 if(browser_prefs[P_PASTE]&&active()&&active()->view==view&&image_paste_shortcut(event)){
  paste_image();return TRUE;
 }
 return FALSE;
}
static gboolean shortcuts(GtkWidget *w,GdkEventKey *e,gpointer d){(void)w;(void)d;
#ifndef TEST_GTK_ABI
 if(resize_active){
  if(e->keyval==GDK_KEY_Escape){resize_mode(FALSE);return TRUE;}
  if(e->keyval==GDK_KEY_Return||e->keyval==GDK_KEY_KP_Enter){resize_exact();return TRUE;}
  if((e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)&&(e->keyval==GDK_KEY_s||e->keyval==GDK_KEY_S)){chrome_edit(NULL,NULL);return TRUE;}
  if(e->keyval!=GDK_KEY_Tab&&e->keyval!=GDK_KEY_ISO_Left_Tab)return TRUE;
 }
 if(browser_prefs[P_PASTE]&&active()&&active()->view&&page_focus(active()->view)&&image_paste_shortcut(e)){paste_image();return TRUE;}
 #ifndef AETHER_WEB_TEST
 if(update_button&&(e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK|GDK_MOD1_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)&&(e->keyval==GDK_KEY_u||e->keyval==GDK_KEY_U)){update_click(update_button,NULL);return TRUE;}
#endif
 if((e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK|GDK_MOD1_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)&&(e->keyval==GDK_KEY_g||e->keyval==GDK_KEY_G)){worker_toggle(NULL,NULL);return TRUE;}
 if((e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK|GDK_MOD1_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)&&(e->keyval==GDK_KEY_s||e->keyval==GDK_KEY_S)){chrome_edit(NULL,NULL);return TRUE;}
 if((e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK|GDK_MOD1_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)&&(e->keyval==GDK_KEY_t||e->keyval==GDK_KEY_T)){reopen_closed(NULL,NULL);return TRUE;}
 if(browser_prefs[P_TAB_SHORTCUTS]&&(e->state&(GDK_CONTROL_MASK|GDK_SHIFT_MASK|GDK_MOD1_MASK))==(GDK_CONTROL_MASK|GDK_SHIFT_MASK)){
  if(e->keyval==GDK_KEY_f||e->keyval==GDK_KEY_F){find_tab(NULL,NULL);return TRUE;}
  if(e->keyval==GDK_KEY_p||e->keyval==GDK_KEY_P){pin_current(NULL,NULL);return TRUE;}
  if(e->keyval==GDK_KEY_d||e->keyval==GDK_KEY_D){duplicate_current(NULL,NULL);return TRUE;}
 }
 if(e->keyval==GDK_KEY_F11){GdkWindow *gw=gtk_widget_get_window(window);if(gw&&(gdk_window_get_state(gw)&GDK_WINDOW_STATE_FULLSCREEN))gtk_window_unfullscreen(GTK_WINDOW(window));else gtk_window_fullscreen(GTK_WINDOW(window));return TRUE;}
 if(e->state&GDK_CONTROL_MASK){Tab *t=active();if(t&&t->view&&(e->keyval==GDK_KEY_plus||e->keyval==GDK_KEY_equal||e->keyval==GDK_KEY_minus||e->keyval==GDK_KEY_0)){
  double z=e->keyval==GDK_KEY_0?browser_prefs[P_ZOOM]/100.0:wk.zoom_get(t->view)+(e->keyval==GDK_KEY_minus?-1:1)*browser_prefs[P_ZOOM_STEP]/100.0;if(z<.5)z=.5;if(z>3)z=3;wk.zoom_set(t->view,z);return TRUE;
 }}
#endif
 if(!(e->state&GDK_CONTROL_MASK))return FALSE;
 if(e->keyval==GDK_KEY_Tab||e->keyval==GDK_KEY_Page_Down||e->keyval==GDK_KEY_Page_Up||e->keyval==GDK_KEY_ISO_Left_Tab){int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),i=active_index();if(n>0){int d=(e->keyval==GDK_KEY_Page_Up||e->keyval==GDK_KEY_ISO_Left_Tab||(e->state&GDK_SHIFT_MASK))?-1:1;int next=(i+n+d)%n;
#ifndef TEST_GTK_ABI
 if(worker_grid){GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),next);Tab *t=p?g_object_get_data(G_OBJECT(p),"tab"):NULL;if(t&&t->worker_body){worker_select(t);if(t->view)gtk_widget_grab_focus(t->view);return TRUE;}worker_exit();}
#endif
 gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),next);}return TRUE;}
 switch(e->keyval){case GDK_KEY_l:gtk_widget_grab_focus(address);if(browser_prefs[P_SELECT_ADDRESS])gtk_editable_select_region(GTK_EDITABLE(address),0,-1);return TRUE;case GDK_KEY_t:plus(NULL,NULL);return TRUE;case GDK_KEY_w:close_tab(NULL,NULL);return TRUE;case GDK_KEY_r:nav_action(NULL,(void*)3L);return TRUE;default:return FALSE;}}
#ifndef TEST_GTK_ABI
/* Live appearance accepts only a fixed schema and three RGB colors. */
#define LIVE_THEME_URL "https://raw.githubusercontent.com/Reblebro/Aether/main/live-theme.txt"
#define LIVE_THEME_PREFIX "AETHER-THEME-1\n"
static GtkCssProvider *live_theme_provider;
static gboolean live_theme_pending;
static guint live_theme_timer;
static unsigned live_theme_delay=AETHER_THEME_MIN;
static char live_theme_current[24];
static gboolean poll_live_theme(gpointer unused);
static void schedule_live_theme(unsigned seconds){
 if(live_theme_timer){g_source_remove(live_theme_timer);live_theme_timer=0;}
 if(browser_prefs[P_PALETTE]&&!private_mode&&!test_mode)live_theme_timer=g_timeout_add_seconds(seconds,poll_live_theme,NULL);
}
static void palette_preference_changed(void){schedule_live_theme(AETHER_THEME_INITIAL);}
static void refresh_live_theme(GtkWidget *widget,gpointer unused){
 (void)widget;(void)unused;
 if(private_mode||test_mode||live_theme_pending)return;
 if(live_theme_timer){g_source_remove(live_theme_timer);live_theme_timer=0;}
 live_theme_delay=AETHER_THEME_MIN;
 poll_live_theme(NULL);
}
static gboolean parse_live_theme(const char *data,gsize len,char colors[24]){
 const gsize prefix=sizeof(LIVE_THEME_PREFIX)-1;
 if(!data||len!=prefix+24||memcmp(data,LIVE_THEME_PREFIX,prefix))return FALSE;
 for(gsize i=0;i<3;i++){
   const char *p=data+prefix+i*8;
   if(p[0]!='#'||p[7]!='\n')return FALSE;
   for(gsize j=1;j<7;j++)if(!g_ascii_isxdigit(p[j]))return FALSE;
   memcpy(colors+i*8,p,7);colors[i*8+7]=0;
 }
 int dark_max=0,bright_max=0;
 for(int j=1;j<=5;j+=2){
   int dark=16*g_ascii_xdigit_value(colors[8+j])+g_ascii_xdigit_value(colors[8+j+1]);
   int bright=16*g_ascii_xdigit_value(colors[j])+g_ascii_xdigit_value(colors[j+1]);
   if(dark>dark_max)dark_max=dark;
   if(bright>bright_max)bright_max=bright;
 }
 return dark_max<=64&&bright_max>=160;
}
static gboolean apply_live_theme(const char *data,gsize len){
 char c[24];
 if(!parse_live_theme(data,len,c))return FALSE;
 if(!memcmp(c,live_theme_current,sizeof c))return TRUE;
 /* Only native decorative selectors; never modify security indicators. */
 gchar *css=g_strdup_printf(
   "#aether-header,#nav-bar,#session-bar {background-image:linear-gradient(110deg,%s,#0a1120);}"
   "#home-panel,#system-cell {border-color:%s;}"
   "#orbit-address {border-color:%s;}"
   "#orbit-address:focus {border-color:%s;}"
   "#orbit-notebook > header > tabs > tab:checked {border-color:%s;border-bottom-color:%s;}"
   "#home-brand,#kicker,#hero-index,#cell-value {color:%s;}"
   "#aether-root #chatgpt-link,#aether-root #go-button {border-color:%s;}"
   "#live-theme-label {color:%s;font-size:10px;padding:4px;}",
   c+8,c+16,c+16,c,c,c,c,c+16,c);
 GtkCssProvider *candidate=gtk_css_provider_new();
 GError *error=NULL;
 gboolean ok=gtk_css_provider_load_from_data(candidate,css,-1,&error);
 g_free(css);g_clear_error(&error);
 if(!ok){g_object_unref(candidate);return FALSE;}
 GdkScreen *screen=gdk_screen_get_default();
 if(live_theme_provider){
   gtk_style_context_remove_provider_for_screen(screen,GTK_STYLE_PROVIDER(live_theme_provider));
   g_object_unref(live_theme_provider);
 }
 live_theme_provider=candidate;
 gtk_style_context_add_provider_for_screen(screen,GTK_STYLE_PROVIDER(candidate),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION+1);
 memcpy(live_theme_current,c,sizeof c);
 return TRUE;
}
static void live_theme_received(GObject *object,GAsyncResult *result,gpointer unused){
 (void)unused;
 GSubprocess *proc=G_SUBPROCESS(object);GBytes *bytes=NULL;GError *error=NULL;
 char before[24];memcpy(before,live_theme_current,sizeof before);
 gboolean ok=g_subprocess_communicate_finish(proc,result,&bytes,NULL,&error);
 if(ok&&g_subprocess_get_successful(proc)&&bytes){
   gsize len=0;const char *data=g_bytes_get_data(bytes,&len);
   ok=apply_live_theme(data,len);
 }else ok=FALSE;
 gtk_button_set_label(GTK_BUTTON(live_theme_label),ok?"LIVE UI":"UI OFFLINE");
 if(bytes)g_bytes_unref(bytes);
 g_clear_error(&error);live_theme_pending=FALSE;
 live_theme_delay=aether_theme_delay(live_theme_delay,memcmp(before,live_theme_current,sizeof before)!=0,ok);
 schedule_live_theme(live_theme_delay);
}
static gboolean poll_live_theme(gpointer unused){
 (void)unused;
 live_theme_timer=0;
 if(live_theme_pending)return G_SOURCE_REMOVE;
 GError *error=NULL;
 GSubprocess *proc=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,
   &error,"curl","--disable","--fail","--silent","--connect-timeout","3","--max-time","6",
   "--max-filesize","128","--proto","=https","--header","Cache-Control: no-cache",LIVE_THEME_URL,NULL);
 if(!proc){g_clear_error(&error);gtk_button_set_label(GTK_BUTTON(live_theme_label),"UI OFFLINE");live_theme_delay=aether_theme_delay(live_theme_delay,0,0);schedule_live_theme(live_theme_delay);return G_SOURCE_REMOVE;}
 live_theme_pending=TRUE;
 g_subprocess_communicate_async(proc,NULL,NULL,live_theme_received,NULL);
 g_object_unref(proc);
 return G_SOURCE_REMOVE;
}
#endif
static void quit(GtkWidget *w,gpointer d){(void)w;(void)d;
#ifndef TEST_GTK_ABI
 if(fleet_resume_source){g_source_remove(fleet_resume_source);fleet_resume_source=0;}
#endif
 auto_resume_ready=FALSE;cancel_auto_resume();if(launch_source){g_source_remove(launch_source);launch_source=0;}gtk_main_quit();}
#ifndef TEST_GTK_ABI
static gboolean cancel_test_settings(gpointer data){
 gboolean *found=data;GList *windows=gtk_window_list_toplevels();
 for(GList *it=windows;it;it=it->next){
  GtkWidget *w=it->data;
  if(GTK_IS_DIALOG(w)&&!strcmp(gtk_widget_get_name(w),"aether-settings")){
   *found=TRUE;gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CANCEL);break;
  }
 }
 g_list_free(windows);return G_SOURCE_REMOVE;
}
#endif
#ifndef TEST_GTK_ABI
typedef struct {int step,ticks,choice;} DraftGuardTest;
static GtkWidget *test_find_preset(GtkWidget *w){
 if(GTK_IS_BUTTON(w)&&GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"whole"))==2)return w;
 if(!GTK_IS_CONTAINER(w))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(w));GtkWidget *found=NULL;
 for(GList *it=children;it&&!found;it=it->next)found=test_find_preset(it->data);
 g_list_free(children);return found;
}
static GtkWidget *test_named_widget(GtkWidget *w,const char *name){
 if(!strcmp(gtk_widget_get_name(w),name))return w;
 if(!GTK_IS_CONTAINER(w))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(w));GtkWidget *found=NULL;
 for(GList *it=children;it&&!found;it=it->next)found=test_named_widget(it->data,name);
 g_list_free(children);return found;
}
static gboolean test_studio_navigation(gpointer data){
 gboolean *done=data;GList *windows=gtk_window_list_toplevels();
 for(GList *it=windows;it;it=it->next){
  GtkWidget *w=it->data;if(!GTK_IS_DIALOG(w)||strcmp(gtk_widget_get_name(w),"aether-settings"))continue;
  GtkWidget *search=test_named_widget(w,"studio-search"),*title=test_named_widget(w,"studio-title"),*state=test_named_widget(w,"studio-state"),*nav=test_named_widget(w,"studio-nav"),*preview=test_named_widget(w,"studio-preview");
  assert(search&&title&&state&&nav&&preview);
  assert(!strcmp(gtk_label_get_text(GTK_LABEL(title)),"Entire Browser")&&gtk_widget_get_visible(preview));
  GtkListBoxRow *first=gtk_list_box_get_row_at_index(GTK_LIST_BOX(nav),0);assert(first&&gtk_list_box_row_get_header(first));
  assert(test_named_widget(w,"studio-save")&&test_named_widget(w,"studio-apply")&&test_named_widget(w,"studio-cancel"));
  const char *capture=g_getenv("AETHER_TEST_STUDIO_SCREENSHOT");if(capture&&*capture&&!private_mode){GdkWindow *surface=gtk_widget_get_window(w);assert(surface);GdkPixbuf *pix=gdk_pixbuf_get_from_window(surface,0,0,gtk_widget_get_allocated_width(w),gtk_widget_get_allocated_height(w));assert(pix);assert(gdk_pixbuf_save(pix,capture,"png",NULL,NULL));g_object_unref(pix);}
  gtk_entry_set_text(GTK_ENTRY(search),"javascript");assert(!strcmp(gtk_label_get_text(GTK_LABEL(title)),"Privacy & downloads")&&!gtk_widget_get_visible(preview));
 gtk_entry_set_text(GTK_ENTRY(search),"resolution");assert(!strcmp(gtk_label_get_text(GTK_LABEL(title)),"Display, resolution & startup"));
 gtk_entry_set_text(GTK_ENTRY(search),"clipboard paste");assert(!strcmp(gtk_label_get_text(GTK_LABEL(title)),"Privacy & downloads"));
  gtk_entry_set_text(GTK_ENTRY(search),"");gtk_list_box_select_row(GTK_LIST_BOX(nav),first);assert(gtk_widget_get_visible(preview));
  *done=TRUE;gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CANCEL);break;
 }
 g_list_free(windows);return G_SOURCE_REMOVE;
}
static gboolean test_dirty_exit(gpointer data){
 DraftGuardTest *t=data;assert(++t->ticks<200);
 GtkWidget *editor=NULL,*prompt=NULL;GList *windows=gtk_window_list_toplevels();
 for(GList *it=windows;it;it=it->next){
  GtkWidget *w=it->data;if(!gtk_widget_get_mapped(w))continue;
  if(!strcmp(gtk_widget_get_name(w),"aether-settings"))editor=w;
  else if(!strcmp(gtk_widget_get_name(w),"aether-settings-unsaved"))prompt=w;
 }
 g_list_free(windows);
 if(t->step==0&&editor&&!prompt){
  GtkWidget *preset=test_find_preset(editor);assert(preset);gtk_button_clicked(GTK_BUTTON(preset));assert(gtk_style_context_has_class(gtk_widget_get_style_context(preset),"studio-active"));
  GtkWidget *state=test_named_widget(editor,"studio-state");assert(state&&strstr(gtk_label_get_text(GTK_LABEL(state)),"Unsaved changes"));
  gtk_dialog_response(GTK_DIALOG(editor),GTK_RESPONSE_DELETE_EVENT);t->step++;
 }else if(t->step==1&&prompt){gtk_dialog_response(GTK_DIALOG(prompt),GTK_RESPONSE_CANCEL);t->step++;}
 else if(t->step==2&&editor&&!prompt){
  assert(settings_state.tab.width==110);gtk_dialog_response(GTK_DIALOG(editor),GTK_RESPONSE_CANCEL);t->step++;
 }else if(t->step==3&&prompt){gtk_dialog_response(GTK_DIALOG(prompt),t->choice);t->step++;return G_SOURCE_REMOVE;}
 return G_SOURCE_CONTINUE;
}
#endif
static gboolean ui_test(gpointer d){(void)d;
#ifndef TEST_GTK_ABI
 const char good[]=LIVE_THEME_PREFIX "#8ef3ff\n#10263e\n#365b72\n";
 char colors[24];
 assert(parse_live_theme(good,sizeof good-1,colors));
 assert(!parse_live_theme(good,sizeof good-2,colors));
 assert(!parse_live_theme(LIVE_THEME_PREFIX "#zzzzzz\n#10263e\n#365b72\n",sizeof good-1,colors));
 assert(!parse_live_theme(LIVE_THEME_PREFIX "#8ef3ff\n#ffffff\n#365b72\n",sizeof good-1,colors));
 assert(apply_live_theme(good,sizeof good-1));
 assert(!apply_live_theme("invalid",7));
 assert(!strcmp(live_theme_current,"#8ef3ff"));
 puts("Live theme: valid palette applied; malformed and bright-panel data rejected");
 assert(chrome_valid((ChromeLayout){1,50,50}));assert(!chrome_valid((ChromeLayout){1,0,50}));assert(!chrome_valid((ChromeLayout){1,50,1000}));
 chrome_apply((ChromeLayout){1,50,50});Tab *ct=active();int cw=0,ch=0;gtk_widget_get_size_request(ct->tab_box,&cw,&ch);assert(cw==50&&ch==50&&!gtk_widget_get_visible(ct->label));
 settings_state=settings_defaults();chrome_apply(settings_state.tab);gtk_widget_get_size_request(ct->tab_box,&cw,&ch);assert(cw==132&&ch==26&&gtk_widget_get_visible(ct->label));assert(tab_width_for(500,1,132,48,2)==132);assert(tab_width_for(500,10,132,48,2)==48);assert(tab_width_for(500,10,50,80,2)==50);assert(!gtk_widget_get_visible(settings_tools));assert(valid_hex("#102030")&&!valid_hex("#abc")&&!valid_hex("#zzzzzz"));puts("PASS tab dimension validation, compact defaults, hidden tools and color bounds");
 gboolean dialog_found=FALSE;g_idle_add(cancel_test_settings,&dialog_found);chrome_edit(NULL,NULL);assert(dialog_found&&settings_state.tab.width==132);puts("PASS actual Settings dialog opens and cancels without changing preferences");
 gboolean studio_done=FALSE;g_timeout_add(180,test_studio_navigation,&studio_done);chrome_edit(NULL,NULL);assert(studio_done&&settings_state.tab.width==132);puts("PASS grouped Studio navigation, search, live preview visibility and clean exit");
 assert(!settings_state.prefs[P_PALETTE]&&!settings_state.prefs[P_STOP]&&!settings_state.prefs[P_GO]);assert(!gtk_widget_get_visible(settings_stop)&&!gtk_widget_get_visible(settings_go));
 char search_result[URL_MAX];int search_alias=0;int previous_search=browser_prefs[P_SEARCH];
 for(int p=0;p<4;p++){static const char *const domains[]={"https://duckduckgo.com/","https://www.google.com/","https://www.bing.com/","https://search.brave.com/"};browser_prefs[P_SEARCH]=p;assert(resolve_browser_input("?aether test",search_result,sizeof search_result,&search_alias));assert(g_str_has_prefix(search_result,domains[p]));assert(resolve_browser_input("https://example.org/",search_result,sizeof search_result,&search_alias));assert(!strcmp(search_result,"https://example.org/"));}
 browser_prefs[P_SEARCH]=previous_search;puts("PASS default hidden controls, opt-in palette polling, explicit search engine routing");
 SettingsState saved_style=settings_state;apply_theme_preset(1);assert(!strcmp(settings_state.style[E_ROOT].bg,"#0B0B0D")&&settings_state.tab.width==saved_style.tab.width&&settings_state.prefs[P_ZOOM]==saved_style.prefs[P_ZOOM]);chrome_apply(settings_state.tab);settings_state=saved_style;chrome_apply(settings_state.tab);
 pin_current(NULL,NULL);assert(ct->pinned&&!gtk_widget_get_visible(ct->label));gtk_widget_get_size_request(ct->tab_box,&cw,&ch);assert(cw==38);pin_current(NULL,NULL);assert(!ct->pinned&&gtk_widget_get_visible(ct->label));puts("PASS color-only presets and session-local pin geometry");
 SettingsState original=settings_state;capture_appearance(&settings_state.slots[0],&settings_state,"Work");settings_state.tab.width=50;settings_state.prefs[P_JS]=0;settings_state.prefs[P_PIN_WIDTH]=99;restore_appearance(&settings_state,&settings_state.slots[0]);assert(settings_state.tab.width==original.tab.width&&settings_state.prefs[P_JS]==0&&settings_state.prefs[P_PIN_WIDTH]==original.prefs[P_PIN_WIDTH]);
 GKeyFile *profiles=g_key_file_new();write_appearance_slots(profiles,&settings_state);SettingsState loaded=settings_defaults();read_appearance_slots(profiles,&loaded);assert(loaded.slots[0].used&&!strcmp(loaded.slots[0].name,"Work")&&loaded.slots[0].tab.width==original.tab.width&&!loaded.slots[1].used);g_key_file_free(profiles);settings_state=original;chrome_apply(settings_state.tab);puts("PASS named appearance profiles round-trip and preserve browser privacy preferences");
 AppearanceSlot portable={0},decoded={0};capture_appearance(&portable,&settings_state,"Portable");gsize portable_size=0;char *encoded=encode_appearance(&portable,&portable_size);assert(encoded&&decode_appearance(encoded,portable_size,&decoded)&&!strcmp(decoded.name,"Portable")&&decoded.tab.width==portable.tab.width);assert(!strstr(encoded,"[browser]")&&!strstr(encoded,"[general]")&&!decode_appearance("invalid",7,&decoded));g_free(encoded);assert(tab_finder_match("project observatory https://example.org","project example")&&!tab_finder_match("project observatory","missing"));puts("PASS portable appearance schema and multi-term tab search");
 SettingsState before_presets=settings_state;assert(!settings_differ(&before_presets,&settings_state));for(unsigned p=0;p<G_N_ELEMENTS(whole_presets);p++){make_whole_preset(&settings_state,(int)p);assert(settings_differ(&before_presets,&settings_state)&&settings_state.prefs[P_JS]==before_presets.prefs[P_JS]);chrome_apply(settings_state.tab);}settings_state=before_presets;chrome_apply(settings_state.tab);assert(!settings_differ(&before_presets,&settings_state));puts("PASS eight whole-browser presets and exact draft comparison");
 unsigned long css_builds=chrome_css_builds,tab_passes=chrome_tab_passes,css_skips=chrome_css_skips;for(int i=0;i<100;i++)chrome_apply(settings_state.tab);assert(chrome_css_builds==css_builds&&chrome_tab_passes==tab_passes&&chrome_css_skips==css_skips+100);puts("PASS 100 identical previews: zero CSS rebuilds and zero bulk tab layouts");
 int old_limit=browser_prefs[P_LIVE_LIMIT];browser_prefs[P_LIVE_LIMIT]=1;assert(renderer_budget_available());live_views=1;assert(!renderer_budget_available());live_views=0;browser_prefs[P_LIVE_LIMIT]=old_limit;assert(renderer_budget_available());puts("PASS opt-in live renderer admission budget");
 char huge_title[16384],title_prefix[256];memset(huge_title,'x',sizeof huge_title-1);huge_title[sizeof huge_title-1]=0;assert(display_title(huge_title,title_prefix,sizeof title_prefix)&&strlen(title_prefix)==80);assert(display_title("Aether ✧",title_prefix,sizeof title_prefix)&&!strcmp(title_prefix,"Aether ✧"));assert(!display_title("\xff",title_prefix,sizeof title_prefix));puts("PASS bounded allocation-free web title processing");
 orb_cache_clear();unsigned long artwork_before=orb_renders; cairo_surface_t *artwork=orb_surface(286,286,1);assert(artwork);for(int j=0;j<100;j++)assert(orb_surface(286,286,1)==artwork);assert(orb_renders==artwork_before+1);assert(!orb_surface(2048,2048,2));orb_cache_clear();puts("PASS 100 repeated artwork requests: one shared rasterization, bounded cache");
 assert(metadata_delay(TRUE)==0&&metadata_delay(FALSE)==150);puts("PASS separate foreground/background metadata scheduling");
 SettingsState perf_test=before_presets;for(int mode=0;mode<3;mode++){performance_preset(&perf_test,mode);for(int i=0;i<P_ACCEL;i++)assert(perf_test.prefs[i]==before_presets.prefs[i]);assert(styles_equal(perf_test.style,before_presets.style)&&layout_equal(perf_test.tab,before_presets.tab));for(int i=P_ACCEL;i<P_COUNT;i++)assert(perf_test.prefs[i]>=pref_defs[i].lo&&perf_test.prefs[i]<=pref_defs[i].hi);}assert(perf_test.prefs[P_LIVE_LIMIT]==8&&!perf_test.prefs[P_PAGE_CACHE]);puts("PASS performance presets preserve security and appearance");
 SettingsState dirty=before_presets;dirty.prefs[P_ZOOM]++;assert(settings_differ(&before_presets,&dirty));dirty=before_presets;capture_appearance(&dirty.slots[0],&dirty,"Bench");assert(settings_differ(&before_presets,&dirty));gsize encoded_size=0;char *encoded_settings=settings_encode(&dirty,&encoded_size);assert(encoded_settings&&encoded_size>0);g_free(encoded_settings);
 SettingsState mix=before_presets;make_whole_preset(&mix,1);int cosmic_width=mix.tab.width,cosmic_radius=mix.style[E_TAB].radius;apply_named_chunk(&mix,CH_PALETTE,2);assert(mix.tab.width==cosmic_width&&mix.style[E_TAB].radius==cosmic_radius&&!strcmp(mix.style[E_ROOT].bg,"#030305")&&chunk_match(&mix,CH_PALETTE)==2);assert(mix.prefs[P_JS]==before_presets.prefs[P_JS]);
 SettingsState reverse=before_presets,forward=before_presets;for(int i=0;i<CH_COUNT;i++)apply_named_chunk(&forward,i,(i+1)%8);for(int i=CH_COUNT-1;i>=0;i--)apply_named_chunk(&reverse,i,(i+1)%8);assert(!settings_differ(&forward,&reverse));puts("PASS independently owned browser chunks, palette isolation and order independence");
 DraftGuardTest discard={0,0,GTK_RESPONSE_REJECT};g_timeout_add(20,test_dirty_exit,&discard);chrome_edit(NULL,NULL);assert(discard.step==4&&!settings_differ(&before_presets,&settings_state));
 DraftGuardTest save={0,0,GTK_RESPONSE_ACCEPT};g_timeout_add(20,test_dirty_exit,&save);chrome_edit(NULL,NULL);assert(save.step==4&&settings_state.tab.width==110&&settings_state.prefs[P_SCENE]==1);settings_state=before_presets;chrome_apply(settings_state.tab);commit_browser_prefs();puts("PASS dirty window close, keep editing, discard and save confirmation");
#endif
 assert(!wk.handle);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);Tab *t=new_tab(SETH_ORIGIN "/",1);assert(t&&t->dormant&&t->placeholder&&!t->view&&!wk.handle);scheduler_report=1;unsigned long events=info_events,coalesced=info_coalesced,skips=tooltip_skips;for(int j=0;j<100;j++)info_changed(NULL,NULL,t);assert(t->info_idle&&info_events==events+100&&info_coalesced==coalesced+99);cancel_tab_info(t);assert(!t->info_idle);unsigned long flushes=info_flushes;info_changed(NULL,NULL,t);for(int i=0;i<100&&t->info_idle;i++)g_main_context_iteration(NULL,FALSE);assert(!t->info_idle&&info_flushes==flushes+1);update_tab(t);update_tab(t);assert(tooltip_skips>=skips+4);puts("PASS scheduler burst coalescing, cancellation and unchanged tooltip guards");assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==2);close_tab(NULL,NULL);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);unsigned long homes=home_builds;Tab *direct_test=new_tab_internal(NULL,1,1);assert(direct_test&&!direct_test->placeholder&&home_builds==homes&&!wk.handle);home(direct_test);assert(direct_test->placeholder&&home_builds==homes+1);close_tab(NULL,NULL);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);puts("PASS direct-launch lazy home and fallback; pending metadata flush delivered");Tab *blank=new_tab(NULL,0);assert(blank&&!blank->placeholder&&!blank->view);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),1);assert(blank->placeholder&&!blank->view);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);tab_close_click(NULL,blank);puts("PASS background blank tabs allocate native home only when selected");Tab *other=new_tab(SETH_ORIGIN "/",0);assert(other&&active()!=other&&!other->placeholder);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),1);assert(other->placeholder&&!other->view);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);tab_close_click(NULL,other);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);
#ifndef TEST_GTK_ABI
 SettingsState before_simple=settings_state;
 gboolean old_tools=gtk_widget_get_visible(settings_advanced_tools[1]),old_counter=gtk_widget_get_visible(tab_count);
 settings_state.prefs[P_SIMPLE]=1;chrome_apply(settings_state.tab);
 assert(!gtk_widget_get_visible(settings_advanced_tools[1])&&!gtk_widget_get_visible(tab_count));
 assert(gtk_widget_get_visible(back_button)&&gtk_widget_get_visible(forward_button));
 assert(gtk_widget_get_visible(worker_button)==worker_lights_enabled);
 assert(gtk_widget_get_visible(test_named_widget(window,"settings-button"))&&!wk.handle);
 SettingsState expected_simple=before_simple;expected_simple.prefs[P_SIMPLE]=1;assert(!settings_differ(&expected_simple,&settings_state));
 gsize simple_size=0;char *simple_data=settings_encode(&settings_state,&simple_size);
 assert(simple_size&&strstr(simple_data,"simple-view=1"));g_free(simple_data);
 settings_state=before_simple;chrome_apply(settings_state.tab);
 assert(gtk_widget_get_visible(tab_count)==old_counter&&gtk_widget_get_visible(settings_advanced_tools[1])==old_tools);
 puts("PASS reversible Simple View preserves settings, navigation, and tab state");
 SettingsState resize_before=settings_state;
 assert(!resize_active&&!gtk_widget_get_visible(resize_button));
 settings_state.prefs[P_SIMPLE]=1;chrome_apply(settings_state.tab);
 assert(gtk_widget_get_visible(resize_button));
 gtk_button_clicked(GTK_BUTTON(resize_button));assert(resize_active&&!strcmp(gtk_button_get_label(GTK_BUTTON(resize_button)),"Stop Resizing"));
 resize_store(address,310,34);int rw,rh;gtk_widget_get_size_request(address,&rw,&rh);assert(rw==310&&rh==34);
 resize_put(&settings_state,"stop-resizing",142,40);resize_apply_all();gtk_widget_get_size_request(resize_button,&rw,&rh);assert(rw==142&&rh==40);
 char *layout_text=settings_encode(&settings_state,NULL);assert(strstr(layout_text,"orbit-address=310")&&strstr(layout_text,"stop-resizing=142"));g_free(layout_text);
 gtk_button_clicked(GTK_BUTTON(resize_button));assert(!resize_active&&!strcmp(gtk_button_get_label(GTK_BUTTON(resize_button)),"Resize"));
 settings_state=resize_before;chrome_apply(settings_state.tab);gtk_widget_get_size_request(address,&rw,&rh);assert(rw!=310);
 assert(!wk.handle);puts("PASS native resize persistence, independent Stop button size, and safe exit");
 worker_toggle(NULL,NULL);assert(worker_grid&&gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==WORKER_CAPACITY&&!wk.handle);
 const char *fleet_ids[]={"worker-grid-button","fleet-compose-button","fleet-resume-button","fleet-lite-button"};
 for(unsigned i=0;i<G_N_ELEMENTS(fleet_ids);i++){
  GtkWidget *control=test_named_widget(window,fleet_ids[i]);assert(control);
  GtkStyleContext *style=gtk_widget_get_style_context(control);
  GtkBorder border;gtk_style_context_get_border(style,GTK_STATE_FLAG_NORMAL,&border);
  assert(gtk_style_context_has_class(style,"fleet-control")&&border.left==1);
 }
 puts("PASS Studio-style Fleet actions use theme borders without changing remote pages");
#ifdef __linux__
 GtkWidget *peer_entry=test_named_widget(window,"aether-open-peers");
 assert(GTK_IS_BUTTON(peer_entry));
 if(g_getenv("AETHER_OFFLINE_TEST_PEER_ENTRY"))gtk_button_clicked(GTK_BUTTON(peer_entry));
#endif
 assert(GTK_IS_MENU_BUTTON(worker_status_menu)&&gtk_menu_button_get_popover(GTK_MENU_BUTTON(worker_status_menu)));
 if(worker_lights_enabled){
  assert(gtk_widget_get_visible(worker_status_menu)&&test_named_widget(window,"worker-refresh-button"));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_status_menu),TRUE);
  assert(gtk_widget_get_visible(GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(worker_status_menu)))));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_status_menu),FALSE);
  assert(!wk.handle&&live_views==0);
  puts("PASS worker status help opens without initializing WebKit");
 }
 for(int j=0;j<WORKER_CAPACITY;j++)assert(worker_tabs[j]&&worker_tabs[j]->worker_body&&worker_tabs[j]->placeholder);
 worker_select(worker_tabs[3]);assert(active()==worker_tabs[3]);
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_lite_button),TRUE);
 assert(worker_lite&&worker_lite_room());
 live_views=WORKER_LITE_LOAD_LIMIT;assert(!worker_lite_room());live_views=0;
 for(int j=0;j<WORKER_CAPACITY;j++)assert(worker_tabs[j]->placeholder&&!gtk_widget_get_visible(worker_tabs[j]->worker_cover));
 gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_lite_button),FALSE);
 worker_exit();assert(!worker_grid&&gtk_widget_get_visible(notebook)&&!wk.handle);
 gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);
 while(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))>1){
  GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),1);
  close_specific(g_object_get_data(G_OBJECT(p),"tab"));
 }
 puts("PASS twelve native worker panels, independent focus, return to tabs, no speculative renderer");
 unsigned long passes=chrome_tab_passes;chrome_batch_begin();
#endif
 for(int i=0;i<499;i++){Tab *idle=new_tab(SETH_ORIGIN "/",0);assert(idle&&!idle->placeholder&&!idle->view); }
#ifndef TEST_GTK_ABI
 chrome_batch_end();assert(chrome_tab_passes<=passes+1);printf("PASS 499-tab batch: %lu bulk layout passes\n",chrome_tab_passes-passes);
#endif
assert(!new_tab(NULL,0));assert(!wk.handle);puts("GTK native shell: 500 tabs, no WebKit loaded, limit enforced");gtk_main_quit();return FALSE;}
#ifdef AETHER_WEB_TEST
/* Only built into the separate CI binary. No fixture destination override,
 * test navigation or test callbacks are present in the released executable. */
static gboolean fixture_tick(gpointer unused){
 (void)unused;
 static unsigned ticks=0;
 Tab *t=active();
 if(++ticks>450||!t||!t->view||t->failed==2){fprintf(stderr,"Linux live fixture phase=%s ticks=%u view=%s failed=%d downloads=%u\n",fixture_phase,ticks,t&&t->view?"present":"absent",t?t->failed:-1,active_downloads);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(!fixture_started_download&&t->failed==1){fputs("Linux live fixture navigation failed\n",stderr);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(wk.loading(t->view))return G_SOURCE_CONTINUE;
 const char *title=wk.title(t->view);
 if(!strcmp(fixture_phase,"write")){
  if(!fixture_started_download&&title&&!strcmp(title,"AETHER-WRITE-OK")){
   puts("PASS Linux HTML, JavaScript, form interaction, cookie and localStorage write");
   char *next=g_strdup_printf("%s/........",t->url);
   char *slash=strstr(next,"://");slash=slash?strchr(slash+3,'/'):NULL;
   if(!slash){g_free(next);gtk_main_quit();return G_SOURCE_REMOVE;}
   strcpy(slash+1,"download");
   fixture_started_download=1;wk.load(t->view,next);g_free(next);
   return G_SOURCE_CONTINUE;
  }
  if(fixture_started_download&&!active_downloads){
   const char *path=g_getenv("AETHER_FIXTURE_DOWNLOAD");char *content=NULL;gsize n=0;
   if(path&&g_file_get_contents(path,&content,&n,NULL)&&n==23&&!memcmp(content,"aether download fixture",23)){
    g_free(content);puts("PASS Linux real download content");fixture_result=0;gtk_main_quit();return G_SOURCE_REMOVE;
   }
   g_free(content);
  }
 }else if(title&&((!strcmp(fixture_phase,"read")&&!strcmp(title,"AETHER-READ-OK"))||(!strcmp(fixture_phase,"private")&&!strcmp(title,"AETHER-PRIVATE-OK")))){
  printf("PASS Linux %s cookie and localStorage assertion\n",fixture_phase);fixture_result=0;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 return G_SOURCE_CONTINUE;
}
#endif
#if defined(__linux__) && !defined(TEST_GTK_ABI)
static int fleet_journal_fd=-1;
static guint fleet_journal_source;
static gint64 fleet_journal_last,fleet_journal_max;
static unsigned fleet_journal_ticks;
static gboolean fleet_journal_tick(gpointer unused){
 (void)unused;
 gint64 now=g_get_monotonic_time(),gap=now-fleet_journal_last;
 fleet_journal_last=now;
 fleet_journal_max=MAX(gap,fleet_journal_max);
 if(++fleet_journal_ticks<8)return G_SOURCE_CONTINUE;
 char row[128];
 int n=snprintf(row,sizeof row,"FLEET1 %lu %lu %u %u %u %u\n",
  (unsigned long)MIN((now-perf_origin)/1000,31536000000LL),
  (unsigned long)MIN(fleet_journal_max/1000,3600000LL),live_views,
  (unsigned)(worker_grid!=NULL),(unsigned)worker_lite,(unsigned)(fleet_resume_source!=0));
 fleet_journal_max=0;fleet_journal_ticks=0;
 if(n>0&&(size_t)n<sizeof row){
  ssize_t sent=send(fleet_journal_fd,row,(size_t)n,MSG_DONTWAIT|MSG_NOSIGNAL);
  if(sent<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){
   close(fleet_journal_fd);fleet_journal_fd=-1;fleet_journal_source=0;
   return G_SOURCE_REMOVE;
  }
 }
 return G_SOURCE_CONTINUE;
}
static void fleet_journal_start(void){
 const char *value=g_getenv("AETHER_FLEET_JOURNAL_FD");
 if(!value||!*value)return;
 char *end;
 long candidate=strtol(value,&end,10);int valid=!*end&&candidate>=3&&candidate<=INT_MAX;
 g_unsetenv("AETHER_FLEET_JOURNAL_FD");
 if(!valid)return;
 int fd=(int)candidate,kind=0;
 socklen_t len=sizeof kind;
 if(getsockopt(fd,SOL_SOCKET,SO_TYPE,&kind,&len)||kind!=SOCK_DGRAM)return;
 struct sockaddr_un peer;
 len=sizeof peer;
 if(getpeername(fd,(struct sockaddr*)&peer,&len)||peer.sun_family!=AF_UNIX)return;
 int flags=fcntl(fd,F_GETFD);
 if(flags<0||fcntl(fd,F_SETFD,flags|FD_CLOEXEC)<0)return;
 fleet_journal_fd=fd;fleet_journal_last=g_get_monotonic_time();
 fleet_journal_source=g_timeout_add(250,fleet_journal_tick,NULL);
}
#endif
int main(int argc,char **argv){
 perf_origin=g_get_monotonic_time();
#ifdef AETHER_WEB_TEST
 fixture_phase=g_getenv("AETHER_FIXTURE_PHASE");
 if(!fixture_phase||(!g_getenv("XDG_DATA_HOME"))||(!g_getenv("XDG_STATE_HOME"))||(!g_getenv("XDG_CACHE_HOME")))return 2;
#endif
 const char *initial=NULL,*extra[25];int fleet_preview=0,resume_after_update=0;int initial_media=0,extra_policy[25],extras=0,dormant_count=0;for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--self-test-ui"))test_mode=1;else if(!strcmp(argv[i],"--private"))private_mode=1;else if(!strcmp(argv[i],"--resume-after-update"))resume_after_update=1;else if(!strcmp(argv[i],"--fleet-preview"))fleet_preview=1;else if(!strcmp(argv[i],"--software-rendering"))software_rendering=1;else if(!strcmp(argv[i],"--calibrated-text"))calibrated_text=1;else if(!strcmp(argv[i],"--perf-trace")){perf_trace=TRUE;renderer_report=1;}else if(!strcmp(argv[i],"--perf-single-tab")){perf_single=TRUE;perf_trace=TRUE;renderer_report=1;}else if(!strcmp(argv[i],"--perf-site-policy")){perf_site_policy=TRUE;}else if(!strcmp(argv[i],"--renderer-report"))renderer_report=1;else if(!strcmp(argv[i],"--scheduler-report"))scheduler_report=1;else if((!strcmp(argv[i],"--open-tab")||!strcmp(argv[i],"--open-text-tab")||!strcmp(argv[i],"--open-default-tab")||!strcmp(argv[i],"--open-auto-text-tab")||!strcmp(argv[i],"--open-media-tab"))&&i+1<argc){if(extras>=25||!secure_web_url(argv[i+1]))return 2;extra_policy[extras]=!strcmp(argv[i],"--open-text-tab")?1:!strcmp(argv[i],"--open-default-tab")?0:!strcmp(argv[i],"--open-auto-text-tab")?2:!strcmp(argv[i],"--open-media-tab")?3:-1;extra[extras++]=argv[++i];}else if((!strcmp(argv[i],"--open")||!strcmp(argv[i],"--open-media"))&&i+1<argc){initial_media=!strcmp(argv[i],"--open-media");initial=argv[++i];}else if(!strcmp(argv[i],"--dormant")&&i+1<argc){char *end;long n=strtol(argv[++i],&end,10);if(*end||n<0||n>=TAB_MAX)return 2;dormant_count=(int)n;}else if(!strcmp(argv[i],"--version")){puts("Aether 0.3.38");return 0;}else if(!strcmp(argv[i],"--help")){puts("Aether v0.3.38: --private | --software-rendering | --open ADDRESS | --open-tab URL | --open-text-tab URL | --open-default-tab URL | --open-auto-text-tab URL | --open-media URL | --open-media-tab URL | --renderer-report | --perf-trace | --perf-single-tab | --perf-site-policy | --scheduler-report | Ctrl+Shift+V pastes an image | --dormant N | --self-test-ui | --version");return 0;}else{fprintf(stderr,"Unknown argument: %s\n",argv[i]);return 2;}}
 if(perf_site_policy&&!perf_single){fputs("Site-policy diagnostics require --perf-single-tab.\n",stderr);return 2;}
 if(perf_single&&(!initial||private_mode||test_mode||extras||dormant_count||resume_after_update)){fputs("Single-tab diagnostics require one explicit address and a normal profile.\n",stderr);return 2;}
#if defined(__linux__) && !defined(TEST_GTK_ABI)
 if(fleet_preview&&!private_mode&&!test_mode)fleet_journal_start();
#ifndef TEST_GTK_ABI
 worker_lights_enabled=fleet_preview&&!private_mode;
#endif
#endif
 #if defined(__linux__) && !defined(TEST_GTK_ABI)
 /* GTK 3 uses the program name as the Wayland xdg_toplevel app_id.
  * Keep it identical to the registered .desktop basename. */
 const char *desktop_id=fleet_preview?"io.github.reblebro.AetherFleet":"io.github.reblebro.SethBrowserV02";
 g_set_prgname(desktop_id);
#else
 if(fleet_preview)g_set_prgname("aether-fleet");
#endif
 perf_mark("startup_begin");if(!gtk_init_check(NULL,NULL)){fputs("GTK display unavailable. Run from graphical desktop.\n",stderr);return 1;}
#if defined(__linux__) && !defined(TEST_GTK_ABI)
 gdk_set_program_class(desktop_id);
#endif
 perf_mark("gtk_ready");char state_dir[PATH_MAX];if(snprintf(state_dir,sizeof state_dir,"%s/seth-browser-v0.2",g_get_user_state_dir())>=(int)sizeof state_dir||snprintf(state_path,sizeof state_path,"%s/tabs.txt",state_dir)>=(int)sizeof state_path||snprintf(data_path,sizeof data_path,"%s/seth-browser-v0.2/webkit",g_get_user_data_dir())>=(int)sizeof data_path||snprintf(cache_path,sizeof cache_path,"%s/seth-browser-v0.2/webkit",g_get_user_cache_dir())>=(int)sizeof cache_path)return 1;
 umask(077);if(!test_mode&&!private_mode&&(g_mkdir_with_parents(state_dir,0700)||g_mkdir_with_parents(data_path,0700)||g_mkdir_with_parents(cache_path,0700)||!private_directory(state_dir)||!private_directory(data_path)||!private_directory(cache_path))){fputs("Unsafe or unavailable profile directories; expected owner-only 0700 directories, not symlinks. No profile data changed.\n",stderr);return 1;}
 if(!private_mode&&!test_mode){
   char lock_path[PATH_MAX];int a=snprintf(autosave_path,sizeof autosave_path,"%s/open-tabs.txt",state_dir);
   int b=snprintf(lock_path,sizeof lock_path,"%s/profile.lock",state_dir);
   int cp=snprintf(checkpoint_path,sizeof checkpoint_path,"%s/open-tabs-v2.txt",state_dir);
   if(cp<0||cp>=(int)sizeof checkpoint_path)return 1;
   if(a<0||b<0||a>=(int)sizeof autosave_path||b>=(int)sizeof lock_path)return 1;
   profile_lock=open(lock_path,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600);
   struct stat ls;
   if(profile_lock<0||fstat(profile_lock,&ls)||!S_ISREG(ls.st_mode)||ls.st_uid!=getuid()||(ls.st_mode&077)||flock(profile_lock,LOCK_EX|LOCK_NB)){
     fputs("Aether: normal profile is busy or unsafe. Close the existing normal window.\n",stderr);if(profile_lock>=0)close(profile_lock);return 1;
   }
 }
 perf_mark("profile_ready");window=gtk_window_new(GTK_WINDOW_TOPLEVEL);gtk_window_set_title(GTK_WINDOW(window),private_mode?"Aether 0.3.38 | Private session":"Aether 0.3.38 | Horizon");gtk_window_set_default_size(GTK_WINDOW(window),1100,720);g_signal_connect(window,"delete-event",G_CALLBACK(save_on_close),NULL);g_signal_connect(window,"destroy",G_CALLBACK(quit),NULL);g_signal_connect(window,"key-press-event",G_CALLBACK(shortcuts),NULL);
 #if defined(__linux__) && !defined(TEST_GTK_ABI)
 /* The dock reads the desktop entry; the same artwork also labels X11 windows. */
 char *image_binary=g_file_read_link("/proc/self/exe",NULL);
 if(image_binary){
  char *image_dir=g_path_get_dirname(image_binary);
  char *icon_path=g_build_filename(image_dir,fleet_preview?"aether-fleet.png":"aether-64.png",NULL);
  if(g_file_test(icon_path,G_FILE_TEST_IS_REGULAR)){
   GdkPixbuf *art=gdk_pixbuf_new_from_file_at_scale(icon_path,128,128,TRUE,NULL);
   if(art){gtk_window_set_icon(GTK_WINDOW(window),art);g_object_unref(art);}
  }
  g_free(icon_path);g_free(image_dir);g_free(image_binary);
 }
#endif
 GtkWidget *header=gtk_header_bar_new();gtk_widget_set_name(header,"aether-header");gtk_header_bar_set_title(GTK_HEADER_BAR(header),fleet_preview?"✦  AETHER FLEET":"✦  A E T H E R");gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header),private_mode?(software_rendering?"PRIVATE · SOFTWARE · 0.3.38":"PRIVATE SESSION  ·  0.3.38"):(software_rendering?"SOFTWARE · 0.3.38":"0.3.38"));gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header),TRUE);gtk_window_set_titlebar(GTK_WINDOW(window),header);
 GtkCssProvider *css=gtk_css_provider_new();
 if(!gtk_css_provider_load_from_data(css,AETHER_CSS,-1,NULL)){fputs("Aether interface failed to load.\n",stderr);return 1;}
 gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);g_object_unref(css);
 GtkWidget *root=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);gtk_widget_set_name(root,"aether-root");gtk_container_add(GTK_CONTAINER(window),root);GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_widget_set_name(bar,"nav-bar");gtk_box_pack_start(GTK_BOX(root),bar,FALSE,FALSE,0);
 back_button=button(bar,"←",G_CALLBACK(nav_action),(void*)1L);forward_button=button(bar,"→",G_CALLBACK(nav_action),(void*)2L);reload_button=button(bar,"↻",G_CALLBACK(nav_action),(void*)3L);GtkWidget *stop_button=button(bar,"■",G_CALLBACK(nav_action),(void*)4L);gtk_widget_set_name(stop_button,"aether-stop");gtk_widget_set_name(back_button,"aether-back");gtk_widget_set_name(forward_button,"aether-forward");gtk_widget_set_name(reload_button,"aether-reload");GtkWidget *home_button=button(bar,"⌂",G_CALLBACK(plus),NULL);gtk_widget_set_name(home_button,"aether-home");gtk_widget_set_tooltip_text(home_button,"Open a new start page");
 address=gtk_entry_new();gtk_widget_set_name(address,"orbit-address");gtk_entry_set_placeholder_text(GTK_ENTRY(address),"Search or enter an HTTPS address");gtk_box_pack_start(GTK_BOX(bar),address,TRUE,TRUE,0);g_signal_connect(address,"activate",G_CALLBACK(navigate),NULL);GtkWidget *go=button(bar,"Go  ↗",G_CALLBACK(navigate),NULL);gtk_widget_set_name(go,"go-button");signal_badge=gtk_label_new("STANDBY");gtk_widget_set_name(signal_badge,"signal-idle");gtk_widget_set_tooltip_text(signal_badge,"Navigation status; HTTPS indicates scheme, not a guarantee of website safety.");gtk_box_pack_start(GTK_BOX(bar),signal_badge,FALSE,FALSE,4);
 GtkWidget *tools=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_widget_set_name(tools,"session-bar");gtk_box_pack_start(GTK_BOX(root),tools,FALSE,FALSE,0);sleep_button=button(tools,"◐  Suspend",G_CALLBACK(sleep_tab),NULL);GtkWidget *text_button=button(tools,"Text +",G_CALLBACK(text_plus),NULL);gtk_widget_set_tooltip_text(text_button,"Software compositing: video may stall.");GtkWidget *auto_button=button(tools,"Auto Text +",G_CALLBACK(auto_plus),NULL);gtk_widget_set_tooltip_text(auto_button,"New text view: calibrated software or default fallback. No live-view changes.");GtkWidget *default_button=button(tools,"Media +",G_CALLBACK(default_plus),NULL);gtk_widget_set_tooltip_text(default_button,"System default rendering for video and general use.");if(!private_mode){
#ifndef TEST_GTK_ABI
 settings_advanced_tools[4]=button(tools,"Save session",G_CALLBACK(save_tabs),NULL);
 settings_advanced_tools[5]=button(tools,"Restore session",G_CALLBACK(load_tabs),NULL);
#else
 button(tools,"Save session",G_CALLBACK(save_tabs),NULL);button(tools,"Restore session",G_CALLBACK(load_tabs),NULL);
#endif
 }
 status=gtk_label_new("Ready to explore");gtk_widget_set_name(status,"status");gtk_label_set_ellipsize(GTK_LABEL(status),3);gtk_label_set_xalign(GTK_LABEL(status),0.0f);gtk_box_pack_end(GTK_BOX(tools),status,TRUE,TRUE,8);
#ifndef TEST_GTK_ABI
 if(!private_mode&&!test_mode){
   live_theme_label=gtk_button_new_with_label("UI SYNC");gtk_widget_set_name(live_theme_label,"live-theme-label");
   g_signal_connect(live_theme_label,"clicked",G_CALLBACK(refresh_live_theme),NULL);
   gtk_widget_set_tooltip_text(live_theme_label,"Refresh native palette now. Automatic checks adapt up to five minutes; no executable or website changes.");
   gtk_box_pack_end(GTK_BOX(tools),live_theme_label,FALSE,FALSE,4);
 }
#endif
 notebook=gtk_notebook_new();gtk_widget_set_name(notebook,"orbit-notebook");gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook),TRUE);gtk_box_pack_start(GTK_BOX(root),notebook,TRUE,TRUE,0);g_signal_connect_after(notebook,"switch-page",G_CALLBACK(switch_page),NULL);
 GtkWidget *actions=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,7);gtk_widget_set_name(actions,"tab-actions");tab_count=gtk_label_new("0 / 500");gtk_widget_set_name(tab_count,"tab-count");gtk_box_pack_start(GTK_BOX(actions),tab_count,FALSE,FALSE,0);GtkWidget *add=button(actions,"+",G_CALLBACK(plus),NULL);gtk_widget_set_name(add,"new-tab");gtk_widget_set_tooltip_text(add,"New tab (Ctrl+T)");gtk_widget_show_all(actions);gtk_notebook_set_action_widget(GTK_NOTEBOOK(notebook),actions,GTK_PACK_END);g_signal_connect(notebook,"page-added",G_CALLBACK(count_tabs),NULL);g_signal_connect(notebook,"page-removed",G_CALLBACK(count_tabs),NULL);g_signal_connect(notebook,"page-reordered",G_CALLBACK(tabs_reordered),NULL);
 #ifndef TEST_GTK_ABI
 worker_button=gtk_button_new_with_label("Workers");gtk_widget_set_name(worker_button,"worker-grid-button");
 gtk_style_context_add_class(gtk_widget_get_style_context(worker_button),"fleet-control");
 gtk_widget_set_tooltip_text(worker_button,"Switch between the worker grid and normal tabs (Ctrl+Shift+G)");
 g_signal_connect(worker_button,"clicked",G_CALLBACK(worker_toggle),NULL);gtk_header_bar_pack_end(GTK_HEADER_BAR(header),worker_button);
 GtkWidget *fleet_button=gtk_button_new_with_label("Fleet");
 gtk_widget_set_name(fleet_button,"fleet-compose-button");
 gtk_style_context_add_class(gtk_widget_get_style_context(fleet_button),"fleet-control");
 gtk_widget_set_tooltip_text(fleet_button,"Compose one message for the selected ChatGPT worker chats");
 g_signal_connect(fleet_button,"clicked",G_CALLBACK(fleet_compose),NULL);gtk_header_bar_pack_end(GTK_HEADER_BAR(header),fleet_button);
 fleet_resume_button=gtk_button_new_with_label("Load chats");
 gtk_widget_set_name(fleet_resume_button,"fleet-resume-button");
 gtk_style_context_add_class(gtk_widget_get_style_context(fleet_resume_button),"fleet-control");
 gtk_widget_set_no_show_all(fleet_resume_button,TRUE);
 gtk_widget_set_tooltip_text(fleet_resume_button,"Open saved chats that are not loaded. This never sends a message.");
 g_signal_connect(fleet_resume_button,"clicked",G_CALLBACK(fleet_resume_click),NULL);
 gtk_header_bar_pack_end(GTK_HEADER_BAR(header),fleet_resume_button);
 worker_lite_button=gtk_toggle_button_new_with_label("Lite");
 gtk_widget_set_name(worker_lite_button,"fleet-lite-button");
 gtk_style_context_add_class(gtk_widget_get_style_context(worker_lite_button),"fleet-control");
 gtk_widget_set_no_show_all(worker_lite_button,TRUE);
 gtk_widget_set_tooltip_text(worker_lite_button,"Show one chat at a time to reduce drawing. Hide does not close chats. Load chats works in small batches and pauses if memory is low.");
 g_signal_connect(worker_lite_button,"toggled",G_CALLBACK(worker_lite_toggle),NULL);
 gtk_header_bar_pack_end(GTK_HEADER_BAR(header),worker_lite_button);
 worker_status_menu=gtk_menu_button_new();gtk_widget_set_name(worker_status_menu,"fleet-status-help");
 gtk_style_context_add_class(gtk_widget_get_style_context(worker_status_menu),"fleet-control");
 gtk_widget_set_no_show_all(worker_status_menu,TRUE);
 worker_ready_badge=gtk_label_new("💬 0/0 finished");
 gtk_container_add(GTK_CONTAINER(worker_status_menu),worker_ready_badge);gtk_widget_show(worker_ready_badge);
 gtk_widget_set_tooltip_text(worker_status_menu,"Show what the worker lights mean. This does not open any chats.");
 atk_object_set_name(gtk_widget_get_accessible(worker_status_menu),"Worker status and help");
 GtkWidget *status_popover=gtk_popover_new(worker_status_menu),*status_notes=gtk_box_new(GTK_ORIENTATION_VERTICAL,6);
 gtk_container_add(GTK_CONTAINER(status_popover),status_notes);gtk_container_set_border_width(GTK_CONTAINER(status_notes),12);
 static const char *const status_lines[]={
  "<b>Worker status</b>",
  "<span foreground='#59db91'>●</span>  Latest reply finished",
  "💬  A reply is in progress",
  "○  Not confirmed. The chat may be unloaded.",
  "<span foreground='#e8ba69'>⏳</span>  ChatGPT temporarily limited loading",
  "<span foreground='#ff757e'>!</span>   Chat reported an error",
  "All green means every assigned chat replied. It does not mean the work passed review.",
  "Status checks never open, reload, or send to a chat."
 };
 for(unsigned i=0;i<G_N_ELEMENTS(status_lines);i++){
  GtkWidget *line=gtk_label_new(NULL);gtk_label_set_markup(GTK_LABEL(line),status_lines[i]);
  gtk_label_set_line_wrap(GTK_LABEL(line),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(line),37);
  gtk_label_set_xalign(GTK_LABEL(line),0);gtk_box_pack_start(GTK_BOX(status_notes),line,FALSE,FALSE,0);
 }
 gtk_widget_show_all(status_notes);gtk_menu_button_set_popover(GTK_MENU_BUTTON(worker_status_menu),status_popover);
 gtk_header_bar_pack_end(GTK_HEADER_BAR(header),worker_status_menu);
 settings_advanced_tools[0]=sleep_button;settings_advanced_tools[1]=text_button;settings_advanced_tools[2]=auto_button;settings_advanced_tools[3]=default_button;
 settings_fleet_button=fleet_button;
 settings_header=header;settings_nav=bar;settings_tools=tools;settings_actions=actions;settings_stop=stop_button;settings_home=home_button;settings_go=go;
 settings_tab_menu=button(actions,"⋯",G_CALLBACK(tab_menu_clicked),NULL);gtk_widget_set_tooltip_text(settings_tab_menu,"Tab actions");
 if(!private_mode){gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header),NULL);gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(header),FALSE);}
 resize_attach(header);
 GtkWidget *customize=gtk_button_new_with_label("⚙");gtk_widget_set_name(customize,"settings-button");gtk_widget_set_tooltip_text(customize,"Aether Settings (Ctrl+Shift+S)");g_signal_connect(customize,"clicked",G_CALLBACK(chrome_edit),NULL);gtk_header_bar_pack_start(GTK_HEADER_BAR(header),customize);
 #ifdef __linux__
 GtkWidget *peers=gtk_button_new_with_label("Peers");
 gtk_widget_set_name(peers,"aether-open-peers");
 gtk_widget_set_tooltip_text(peers,"Open private Peer Chat (does not connect automatically)");
 gtk_style_context_add_class(gtk_widget_get_style_context(peers),"fleet-control");
 g_signal_connect(peers,"clicked",G_CALLBACK(open_peer_companion),NULL);
 gtk_header_bar_pack_start(GTK_HEADER_BAR(header),peers);
 #endif
 gtk_widget_show_all(tools);
 chrome_load(state_dir);memcpy(browser_prefs,settings_state.prefs,sizeof browser_prefs);g_strlcpy(preferred_download_dir,settings_state.download_dir,sizeof preferred_download_dir);gtk_window_set_default_size(GTK_WINDOW(window),browser_prefs[P_WINDOW_W],browser_prefs[P_WINDOW_H]);committed_autosave=settings_state.autosave;committed_save_delay=settings_state.save_delay;chrome_apply(chrome_layout);
 ResizeRule *saved_window_size=resize_rule(&settings_state,"browser-window",FALSE);
 if(saved_window_size)gtk_window_set_default_size(GTK_WINDOW(window),saved_window_size->w?MAX(saved_window_size->w,480):browser_prefs[P_WINDOW_W],saved_window_size->h?MAX(saved_window_size->h,360):browser_prefs[P_WINDOW_H]);
 #endif
 #ifndef TEST_GTK_ABI
 g_signal_connect(notebook,"size-allocate",G_CALLBACK(chrome_size),NULL);
 g_signal_connect_after(notebook,"page-added",G_CALLBACK(chrome_count),NULL);g_signal_connect_after(notebook,"page-removed",G_CALLBACK(chrome_count),NULL);
 g_signal_connect_after(notebook,"switch-page",G_CALLBACK(chrome_selection),NULL);
 chrome_batch_begin();size_t restored=(settings_state.startup||resume_after_update)?restore_open_session():0;
 #else
 size_t restored=restore_open_session();
 #endif
 /* Explicit valid launch already has a destination. Do not allocate an entire
  * celestial home widget tree just to destroy it on the first navigation.
  * Empty, invalid and failed launches keep the normal home experience. */
 char launch_url[URL_MAX];int launch_alias=0;
 int direct=initial&&!test_mode&&resolve_browser_input(initial,launch_url,sizeof launch_url,&launch_alias)&&secure_web_url(launch_url);
 if(!restored||initial){Tab *launch=new_tab_internal(NULL,1,direct);if(launch&&direct&&scheduler_report)direct_launches++;}else gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),(int)restored_index);
 for(int i=0;i<dormant_count;i++)new_tab(SETH_ORIGIN "/",0);
#ifndef TEST_GTK_ABI
 chrome_batch_end();
#endif
 Tab *selected=active();if(selected&&!selected->defer_home&&!selected->placeholder&&!selected->view&&!(selected->dormant&&browser_prefs[P_AUTO_RESUME]&&!test_mode))home(selected);
 #if !defined(TEST_GTK_ABI) && !defined(AETHER_WEB_TEST)
 if(!private_mode&&!test_mode&&!perf_single)update_install(header);
#endif
 perf_mark("shell_built");gtk_widget_show_all(window);refresh(selected);gtk_widget_grab_focus(address);perf_mark("shell_shown");
#ifndef TEST_GTK_ABI
 if(perf_trace){
  GdkWindow *surface=gtk_widget_get_window(window);
  GdkMonitor *monitor=surface?gdk_display_get_monitor_at_window(gtk_widget_get_display(window),surface):NULL;
  if(monitor){
   GdkRectangle bounds;gdk_monitor_get_geometry(monitor,&bounds);
   fprintf(stderr,"AETHER_DISPLAY width=%d height=%d scale=%d refresh_mhz=%d\n",
    bounds.width,bounds.height,gdk_monitor_get_scale_factor(monitor),gdk_monitor_get_refresh_rate(monitor));
  }
 }
#endif

#ifndef TEST_GTK_ABI
 if(!test_mode){if(browser_prefs[P_FULLSCREEN])gtk_window_fullscreen(GTK_WINDOW(window));else if(browser_prefs[P_MAXIMIZED])gtk_window_maximize(GTK_WINDOW(window));}
#endif
 session_ready=!private_mode&&!test_mode&&!perf_single;auto_resume_ready=TRUE;
 if(restored&&!initial){
  if(resume_after_update&&selected&&selected->dormant&&secure_web_url(selected->url)){if(wake(selected))refresh(selected);else if(!selected->placeholder)home(selected);}
  else if(auto_resume_eligible(selected))queue_auto_resume(selected);
  else{if(selected&&!selected->view&&!selected->placeholder)home(selected);say("Previous tabs restored in standby; select Resume tab to load a page.");}
 }
 if(test_mode)g_timeout_add(50,ui_test,NULL);
#ifndef TEST_GTK_ABI
 else if(!private_mode&&!perf_single){
#ifndef AETHER_WEB_TEST
 schedule_live_theme(AETHER_THEME_INITIAL);
#else
 /* No automatic network polling during controlled live fixtures. */
 if(!fixture_phase)schedule_live_theme(AETHER_THEME_INITIAL);
#endif
 }
#endif
 if(initial&&active()&&!active()->dormant){
  Tab *target=active();
  if(initial_media){target->intent=AETHER_MEDIA;target->software=0;}
  gboolean deferred=FALSE;
#if !defined(TEST_GTK_ABI) && !defined(AETHER_WEB_TEST)
  if(direct&&!extras&&target->defer_home){
   g_strlcpy(target->url,launch_url,sizeof target->url);target->alias=launch_alias;target->dormant=1;
   refresh(target);say("Preparing web renderer…");
   launch_source=g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,launch_selected,g_object_ref(target->page),g_object_unref);
   deferred=TRUE;perf_mark("launch_queued");
  }
#endif
  if(!deferred){gtk_entry_set_text(GTK_ENTRY(address),initial);navigate(NULL,NULL);}
 }else if(initial)say("Tab limit reached; requested address not opened.");
 if(initial&&active()&&!active()->view&&!active()->placeholder&&!launch_source)home(active());
 if(!initial&&!extras&&!test_mode&&!private_mode&&browser_prefs[P_WARMUP]&&!wk.ctx)warmup_source=g_timeout_add_full(G_PRIORITY_LOW,1000,warm_engine,NULL,NULL);
 /* Explicit requested live tabs only; restored dormant tabs remain dormant. */
 for(int i=0;i<extras;i++){Tab *t=new_tab(extra[i],0);if(t&&extra_policy[i]>=0){t->intent=extra_policy[i];t->software=extra_policy[i]==AETHER_EXPLICIT_TEXT;}if(!t||!wake(t)){fputs("Could not open requested live tab\n",stderr);return 1;}}
 #ifdef AETHER_WEB_TEST
 g_timeout_add(100,fixture_tick,NULL);
 #endif
 if(perf_trace){perf_last_tick=g_get_monotonic_time();perf_tick_source=g_timeout_add_full(G_PRIORITY_DEFAULT,50,perf_tick,NULL,NULL);perf_mark("main_loop_enter");perf_page_source=g_timeout_add_seconds(10,perf_page_sample,NULL);}
 gtk_main();
#if defined(__linux__) && !defined(TEST_GTK_ABI)
 if(fleet_journal_source)g_source_remove(fleet_journal_source);
 if(fleet_journal_fd>=0)close(fleet_journal_fd);
#endif
 if(perf_page_source)g_source_remove(perf_page_source);
 if(perf_tick_source)g_source_remove(perf_tick_source);
#ifndef TEST_GTK_ABI
 checkpoint_clear(&session_queue);
#endif
 scheduler_receipt();
 if(scheduler_report)fprintf(stderr,"AETHER_STARTUP home_builds=%lu direct_launches=%lu\n",home_builds,direct_launches);
#ifndef TEST_GTK_ABI
 if(celestial_scene)cairo_surface_destroy(celestial_scene);
 orb_cache_clear();
#endif
 if(profile_lock>=0)close(profile_lock);
#ifdef AETHER_WEB_TEST
 return fixture_result;
#else
 return 0;
#endif
}
