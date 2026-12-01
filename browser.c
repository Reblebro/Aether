#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include "astral.h"
#ifdef TEST_GTK_ABI
#include "gtk_abi.h"
#else
#include <gtk/gtk.h>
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
 void (*tls_policy)(void*,int);
 int (*tls_get)(void*);
 void (*itp)(void*,gboolean),(*credentials)(void*,gboolean);
 gboolean (*itp_get)(void*),(*credentials_get)(void*);
 void (*cancel_download)(void*);
 gboolean (*sandbox_get)(void*);
 GtkWidget *(*view_new)(void*);
 void (*load)(void*,const char*);
 void *(*settings)(void*),*(*action)(void*),*(*request)(void*);
 const char *(*request_uri)(void*);
 void (*ignore)(void*),(*deny_permission)(void*);
 void (*audit)(void*,gboolean),(*autoplay)(void*,gboolean);

 const char *(*uri)(void*),*(*title)(void*);
 void (*back)(void*),(*forward)(void*),(*reload)(void*),(*stop)(void*);
 gboolean (*can_back)(void*),(*can_forward)(void*),(*loading)(void*),(*audio)(void*);
 void *(*session_get)(void*);void (*session_restore)(void*,void*),(*session_unref)(void*);
 void *(*history)(void*),*(*current_item)(void*);void (*go_item)(void*,void*);
} wk;
static GtkWidget *window,*notebook,*address,*status,*back_button,*forward_button,*reload_button,*sleep_button,*tab_count,*signal_badge;
static char state_path[PATH_MAX],data_path[PATH_MAX],cache_path[PATH_MAX],autosave_path[PATH_MAX];
static int profile_lock=-1;
static gboolean session_ready=FALSE;
static guint session_timer=0;
static void schedule_session_save(void);
static int engine_failed=0, test_mode=0, private_mode=0;
typedef struct {GtkWidget *page,*label,*tab_box,*indicator,*placeholder,*view;void *session;char url[URL_MAX], remembered_title[256];int alias;int dormant;int failed;} Tab;
static Tab *active(void){GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook)));return p?g_object_get_data(G_OBJECT(p),"tab"):NULL;}
static void say(const char *s){gtk_label_set_text(GTK_LABEL(status),s);}
static void download_started(void *context,void *download,gpointer data){(void)context;(void)data;wk.cancel_download(download);say("Download blocked: Aether has no safe download manager yet.");}
static int engine(void){
 if(wk.ctx)return 1;
 if(engine_failed)return 0;
 if(getuid()==0||geteuid()==0||getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS")){say("Refusing renderer: root or sandbox override. Run as an ordinary user.");engine_failed=1;return 0;}
 wk.handle=dlopen("libwebkit2gtk-4.1.so.0",RTLD_NOW|RTLD_LOCAL);
 if(!wk.handle){say("WebKitGTK 4.1 missing. Re-run install-linux.sh.");engine_failed=1;return 0;}
 #define LOAD(field,name) do{*(void**)(&wk.field)=dlsym(wk.handle,"webkit_" name);if(!wk.field)goto fail;}while(0)
 LOAD(manager_ephemeral,"website_data_manager_new_ephemeral");LOAD(is_ephemeral,"website_data_manager_is_ephemeral");
 LOAD(cookie_manager,"website_data_manager_get_cookie_manager");LOAD(cookie_storage,"cookie_manager_set_persistent_storage");
 LOAD(manager_new,"website_data_manager_new");LOAD(context_new,"web_context_new_with_website_data_manager");LOAD(tls_policy,"website_data_manager_set_tls_errors_policy");LOAD(sandbox_set,"web_context_set_sandbox_enabled");LOAD(sandbox_get,"web_context_get_sandbox_enabled");LOAD(view_new,"web_view_new_with_context");LOAD(load,"web_view_load_uri");LOAD(uri,"web_view_get_uri");LOAD(title,"web_view_get_title");LOAD(back,"web_view_go_back");LOAD(forward,"web_view_go_forward");LOAD(reload,"web_view_reload");LOAD(stop,"web_view_stop_loading");LOAD(can_back,"web_view_can_go_back");LOAD(can_forward,"web_view_can_go_forward");LOAD(loading,"web_view_is_loading");LOAD(audio,"web_view_is_playing_audio");LOAD(session_get,"web_view_get_session_state");LOAD(session_restore,"web_view_restore_session_state");LOAD(session_unref,"web_view_session_state_unref");LOAD(history,"web_view_get_back_forward_list");LOAD(current_item,"back_forward_list_get_current_item");LOAD(go_item,"web_view_go_to_back_forward_list_item");
 LOAD(settings,"web_view_get_settings");LOAD(action,"navigation_policy_decision_get_navigation_action");LOAD(request,"navigation_action_get_request");LOAD(request_uri,"uri_request_get_uri");LOAD(ignore,"policy_decision_ignore");LOAD(deny_permission,"permission_request_deny");LOAD(audit,"settings_set_enable_hyperlink_auditing");LOAD(autoplay,"settings_set_media_playback_requires_user_gesture");
 LOAD(tls_get,"website_data_manager_get_tls_errors_policy");LOAD(itp,"website_data_manager_set_itp_enabled");LOAD(itp_get,"website_data_manager_get_itp_enabled");LOAD(credentials,"website_data_manager_set_persistent_credential_storage_enabled");LOAD(credentials_get,"website_data_manager_get_persistent_credential_storage_enabled");LOAD(cancel_download,"download_cancel");
 #undef LOAD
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
 wk.ctx=wk.context_new(manager);g_object_unref(manager);if(!wk.ctx)goto fail;
 wk.sandbox_set(wk.ctx,TRUE);if(!wk.sandbox_get(wk.ctx)){g_object_unref(wk.ctx);wk.ctx=NULL;goto fail;}
 g_signal_connect(wk.ctx,"download-started",G_CALLBACK(download_started),NULL);
 /* TLS validation remains WebKit's default fail-closed policy. No certificate exceptions. */
 return 1;
 fail:engine_failed=1;say("WebKit initialization failed; no insecure fallback enabled.");return 0;
}
static void tab_close_click(GtkWidget *w,gpointer data);
static void update_tab(Tab *t){
 const char *title=t->view?wk.title(t->view):NULL;
 const char *names[]={"","reble.net","reble.4200","reblebro4200.net"};
 if(title&&*title&&g_utf8_validate(title,-1,NULL)){char *safe=g_utf8_substring(title,0,g_utf8_strlen(title,-1)<80?g_utf8_strlen(title,-1):80);snprintf(t->remembered_title,sizeof t->remembered_title,"%s",safe);g_free(safe);while(!g_utf8_validate(t->remembered_title,-1,NULL)&&*t->remembered_title)t->remembered_title[strlen(t->remembered_title)-1]=0;}
 const char *label=t->alias&&same_public_origin(t->url)?names[t->alias]:*t->remembered_title?t->remembered_title:same_public_origin(t->url)?"Project Observatory":*t->url?t->url:"New tab";
 gtk_label_set_text(GTK_LABEL(t->label),label);
 gtk_label_set_text(GTK_LABEL(t->indicator),t->dormant?"◐":t->view?"●":"✧");
 gtk_widget_set_name(t->indicator,t->dormant?"tab-dormant":t->view?"tab-live":"tab-blank");
 gtk_widget_set_tooltip_text(t->tab_box,*t->url?t->url:label);
}
static void connection_status(Tab *t){
 const char *label="STANDBY",*style="signal-idle";
 if(t->failed){label=t->failed==2?"TLS REJECTED":"LOAD FAILED";style="signal-danger";}
 else if(t->view&&!strncasecmp(t->url,"http://",7)){label="HTTP";style="signal-warning";}
 else if(t->view&&wk.loading(t->view)){label="CONNECTING";}
 else if(t->view&&!strncasecmp(t->url,"https://",8)){label="HTTPS";style="signal-https";}
 else if(t->dormant){label="SUSPENDED";}
 if(signal_badge){gtk_label_set_text(GTK_LABEL(signal_badge),label);gtk_widget_set_name(signal_badge,style);}
 if(t->failed){say(t->failed==2?"TLS certificate rejected. No exception allowed.":"Page load failed or cancelled. Retry explicitly.");return;}
 if(t->view && !strncasecmp(t->url,"http://",7)){say("HTTP | Unencrypted connection. Do not enter sensitive information.");return;}
 if(t->view && wk.loading(t->view)){say("Loading… | Connection not yet verified");return;}
 if(t->alias&&same_public_origin(t->url)){const char *names[]={"","reble.net","reble.4200","reblebro4200.net"};char b[256];snprintf(b,sizeof b,"Custom name: %s | actual HTTPS destination shown above",names[t->alias]);say(b);}
 else if(t->dormant)say("Suspended tab. Restore to reload; no live view.");
 else if(t->view)say("Web view ready. Address above is the actual destination.");
 else say("Ready to explore");
}
static void refresh(Tab *t){
 if(!t)return;
 update_tab(t);
 if(active()!=t)return;
 gtk_widget_set_sensitive(back_button,t->view&&wk.can_back(t->view));gtk_widget_set_sensitive(forward_button,t->view&&wk.can_forward(t->view));gtk_widget_set_sensitive(reload_button,t->view!=NULL);gtk_widget_set_sensitive(sleep_button,t->view!=NULL);
 gtk_entry_set_text(GTK_ENTRY(address),t->url);
 connection_status(t);
}
static void uri_changed(GObject *o,GParamSpec *p,gpointer data){(void)o;(void)p;Tab *t=data;if(!t->view)return;const char *u=wk.uri(t->view);if(u&&valid_web_url(u)){snprintf(t->url,sizeof t->url,"%s",u);}else {/* Never show stale trusted origin after unsupported navigation. */t->url[0]=0;t->alias=0;}
 if(!same_public_origin(t->url))t->alias=0;
 refresh(t);schedule_session_save();
}
static void info_changed(GObject *o,GParamSpec *p,gpointer data){(void)o;(void)p;Tab *t=data;/* Avoid replacing address text while user types; title updates only. */update_tab(t);if(active()==t&&t->view){gtk_widget_set_sensitive(back_button,wk.can_back(t->view));gtk_widget_set_sensitive(forward_button,wk.can_forward(t->view));}}
static gboolean load_failed(void *v,int event,const char *uri,void *error,gpointer data){(void)v;(void)event;(void)uri;(void)error;Tab *t=data;if(!t->failed)t->failed=1;t->alias=0;update_tab(t);if(active()==t)connection_status(t);return FALSE;}
static gboolean tls_failed(void *v,const char *uri,void *certificate,unsigned flags,gpointer data){(void)v;(void)uri;(void)certificate;(void)flags;Tab *t=data;t->failed=2;t->alias=0;update_tab(t);if(active()==t)connection_status(t);return FALSE;}
static void load_changed(void *v,int event,gpointer data){(void)v;Tab *t=data;if(event==0)t->failed=0;if(active()==t)connection_status(t);}
static gboolean decide_policy(void *v,void *decision,int type,gpointer data){
 (void)v;(void)data;
 /* WebKit 4.1: navigation=0, new window=1, response=2. Leave response handling to WebKit. */
 if(type==2)return FALSE;
 if(type==0){void *a=wk.action(decision);void *r=a?wk.request(a):NULL;if(r&&navigation_allowed(wk.request_uri(r)))return FALSE;}
 wk.ignore(decision);return TRUE;
}
static gboolean permission_request(void *v,void *request,gpointer data){(void)v;(void)data;wk.deny_permission(request);return TRUE;}
static void *deny_popup(void *view,void *action,gpointer data){(void)view;(void)action;(void)data;say("Popup blocked. Open links in the current tab or create a new tab.");return NULL;}
static int wake(Tab *t);
static void restore_click(GtkWidget *w,gpointer data){(void)w;wake(data);}
static void navigate(GtkWidget *w,gpointer d);
static void open_observatory(GtkWidget *w,gpointer data){(void)w;Tab *t=data;if(active()!=t)return;gtk_entry_set_text(GTK_ENTRY(address),"reble.net");navigate(NULL,NULL);}
static void open_chatgpt(GtkWidget *w,gpointer data){(void)w;Tab *t=data;if(active()!=t)return;gtk_entry_set_text(GTK_ENTRY(address),"https://chatgpt.com/");navigate(NULL,NULL);}
static GtkWidget *home_label(GtkWidget *box,const char *value,const char *style){GtkWidget *l=gtk_label_new(value);gtk_widget_set_name(l,style);gtk_label_set_xalign(GTK_LABEL(l),0);gtk_label_set_line_wrap(GTK_LABEL(l),TRUE);gtk_box_pack_start(GTK_BOX(box),l,FALSE,FALSE,0);return l;}
#ifndef TEST_GTK_ABI
/* Native celestial art, entirely local. The shared background is rendered
 * once on demand, then scaled uniformly and cropped to the viewport. */
static cairo_surface_t *celestial_scene;
static unsigned int sky_rand(unsigned int *seed){
 *seed=*seed*1664525u+1013904223u;return *seed;
}
static double sky_unit(unsigned int *seed){return (double)(sky_rand(seed)>>8)/16777216.0;}
static void sky_glow(cairo_t *cr,double x,double y,double rx,double ry,double r,double g,double b,double alpha){
 cairo_save(cr);cairo_translate(cr,x,y);cairo_scale(cr,rx,ry);
 cairo_pattern_t *p=cairo_pattern_create_radial(0,0,0,0,0,1);
 cairo_pattern_add_color_stop_rgba(p,0,r,g,b,alpha);
 cairo_pattern_add_color_stop_rgba(p,.35,r,g,b,alpha*.57);
 cairo_pattern_add_color_stop_rgba(p,1,r,g,b,0);
 cairo_set_source(cr,p);cairo_arc(cr,0,0,1,0,6.283185307179586);cairo_fill(cr);
 cairo_pattern_destroy(p);cairo_restore(cr);
}
static cairo_surface_t *make_celestial_scene(void){
 cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,1280,720);
 if(cairo_surface_status(surface)!=CAIRO_STATUS_SUCCESS){cairo_surface_destroy(surface);return NULL;}
 cairo_t *cr=cairo_create(surface);
 const double pi=3.14159265358979323846;
 cairo_set_source_rgb(cr,.023,.025,.061);cairo_paint(cr);
 sky_glow(cr,685,286,740,410,.20,.105,.39,.65);
 sky_glow(cr,1100,440,490,310,.08,.21,.42,.48);
 sky_glow(cr,120,220,420,250,.24,.12,.37,.35);
 unsigned int seed=4200u;
 /* Layers of irregular wisps form a diagonal galactic cloud. */
 for(int i=0;i<240;i++){
  double x=sky_unit(&seed)*1440-80;
  double y=480-x*.29+(sky_unit(&seed)-.5)*160;
  double rx=20+sky_unit(&seed)*125,ry=12+sky_unit(&seed)*48;
  double t=sky_unit(&seed),alpha=.016+sky_unit(&seed)*.052;
  cairo_save(cr);cairo_translate(cr,x,y);cairo_rotate(cr,-.34+(sky_unit(&seed)-.5)*.42);
  sky_glow(cr,0,0,rx,ry,.28+t*.34,.13+t*.12,.48+t*.38,alpha);
  cairo_restore(cr);
 }
 for(int i=0;i<1250;i++){
  double x=sky_unit(&seed)*1280,y=sky_unit(&seed)*720;
  double p=sky_unit(&seed),radius=.25+p*.55;
  cairo_set_source_rgba(cr,.72+p*.28,.76+p*.24,1,.12+p*.55);
  cairo_arc(cr,x,y,radius,0,2*pi);cairo_fill(cr);
  if(p>.992){
   sky_glow(cr,x,y,8,8,.58,.64,1,.34);
   cairo_set_source_rgba(cr,.85,.86,1,.50);cairo_set_line_width(cr,.7);
   cairo_move_to(cr,x-4,y);cairo_line_to(cr,x+4,y);cairo_move_to(cr,x,y-4);cairo_line_to(cr,x,y+4);cairo_stroke(cr);
  }
 }
 /* Distant planetary silhouette with a slender illuminated crescent. */
 cairo_save(cr);cairo_translate(cr,196,183);
 sky_glow(cr,0,0,113,113,.43,.30,.80,.19);
 cairo_pattern_t *planet=cairo_pattern_create_radial(-54,-57,2,0,0,91);
 cairo_pattern_add_color_stop_rgb(planet,0,.30,.23,.49);
 cairo_pattern_add_color_stop_rgb(planet,.55,.10,.08,.21);
 cairo_pattern_add_color_stop_rgb(planet,1,.022,.025,.066);
 cairo_set_source(cr,planet);cairo_arc(cr,0,0,91,0,2*pi);cairo_fill(cr);cairo_pattern_destroy(planet);
 cairo_set_line_width(cr,1.2);cairo_set_source_rgba(cr,.73,.57,1,.63);
 cairo_arc(cr,0,0,91,pi*1.02,pi*1.71);cairo_stroke(cr);cairo_restore(cr);
 /* Delicate horizon glow and silhouetted terrain at the bottom. */
 sky_glow(cr,680,695,720,100,.46,.26,.82,.43);
 for(int layer=0;layer<3;layer++){
  cairo_move_to(cr,0,720);cairo_line_to(cr,0,640+layer*24);
  for(int x=0;x<=1280;x+=20){
   double y=642+layer*24+(sky_unit(&seed)-.5)*(44-layer*8);
   cairo_line_to(cr,x,y);
  }
  cairo_line_to(cr,1280,720);cairo_close_path(cr);
  cairo_set_source_rgb(cr,.052-layer*.010,.045-layer*.009,.105-layer*.019);cairo_fill(cr);
 }
 cairo_destroy(cr);return surface;
}
static gboolean draw_celestial_background(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)data;
 if(!celestial_scene)celestial_scene=make_celestial_scene();
 if(!celestial_scene)return FALSE;
 double width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w);
 double sx=width/1280.0,sy=height/720.0,scale=sx>sy?sx:sy;
 if(scale<=0)return FALSE;
 cairo_save(cr);cairo_translate(cr,(width-1280*scale)/2,(height-720*scale)/2);cairo_scale(cr,scale,scale);
 cairo_set_source_surface(cr,celestial_scene,0,0);cairo_paint(cr);cairo_restore(cr);
 return FALSE;
}
static gboolean draw_core(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)data;
 double width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w);
 double scale=(width<height?width:height)/300.0;
 if(scale<=0)return FALSE;
 const double pi=3.14159265358979323846;
 cairo_save(cr);cairo_translate(cr,width/2,height/2);cairo_scale(cr,scale,scale);
 sky_glow(cr,0,0,147,147,.48,.20,1,.38);
 sky_glow(cr,2,3,105,105,.28,.36,.90,.27);
 /* Rear orbital arcs. The planet occludes the rear half. */
 cairo_save(cr);cairo_rotate(cr,-.46);cairo_scale(cr,1,.31);
 cairo_set_line_width(cr,3.6);cairo_set_source_rgba(cr,.46,.26,.86,.65);cairo_arc(cr,0,0,133,0,2*pi);cairo_stroke(cr);
 cairo_set_line_width(cr,1.1);cairo_set_source_rgba(cr,.88,.68,1,.87);cairo_arc(cr,0,0,143,0,2*pi);cairo_stroke(cr);cairo_restore(cr);
 cairo_save(cr);cairo_arc(cr,0,0,76,0,2*pi);cairo_clip(cr);
 cairo_pattern_t *sphere=cairo_pattern_create_radial(-25,-28,4,0,0,80);
 cairo_pattern_add_color_stop_rgb(sphere,0,.97,.83,1);
 cairo_pattern_add_color_stop_rgb(sphere,.25,.55,.32,.87);
 cairo_pattern_add_color_stop_rgb(sphere,.64,.21,.14,.46);
 cairo_pattern_add_color_stop_rgb(sphere,1,.045,.043,.15);
 cairo_set_source(cr,sphere);cairo_paint(cr);cairo_pattern_destroy(sphere);
 unsigned int seed=2026u;
 for(int i=0;i<165;i++){
  double x=sky_unit(&seed)*152-76,y=sky_unit(&seed)*152-76;
  double rx=9+sky_unit(&seed)*29,ry=4+sky_unit(&seed)*13;
  double q=sky_unit(&seed);
  cairo_save(cr);cairo_translate(cr,x,y);cairo_rotate(cr,-.4+q*.9);
  sky_glow(cr,0,0,rx,ry,.47+q*.39,.26+q*.23,.85+q*.15,.025+q*.065);cairo_restore(cr);
 }
 sky_glow(cr,-8,-4,49,49,.99,.79,1,.56);
 cairo_restore(cr);
 cairo_set_line_width(cr,1.3);cairo_set_source_rgba(cr,.80,.66,1,.85);cairo_arc(cr,0,0,76,0,2*pi);cairo_stroke(cr);
 cairo_save(cr);cairo_rotate(cr,-.46);cairo_scale(cr,1,.31);
 cairo_set_line_width(cr,5);cairo_set_source_rgba(cr,.49,.27,.90,.63);cairo_arc(cr,0,0,133,0,pi);cairo_stroke(cr);
 cairo_set_line_width(cr,1.4);cairo_set_source_rgba(cr,.92,.75,1,.94);cairo_arc(cr,0,0,143,0,pi);cairo_stroke(cr);cairo_restore(cr);
 cairo_save(cr);cairo_rotate(cr,.86);cairo_scale(cr,1,.52);
 cairo_set_line_width(cr,1.15);cairo_set_source_rgba(cr,.53,.75,1,.61);cairo_arc(cr,0,0,109,0,2*pi);cairo_stroke(cr);cairo_restore(cr);
 /* Small luminous central star, rather than an instrument reticle. */
 sky_glow(cr,-8,-4,39,39,.93,.76,1,.65);
 cairo_move_to(cr,-8,-27);cairo_line_to(cr,-3,-9);cairo_line_to(cr,15,-4);cairo_line_to(cr,-3,1);
 cairo_line_to(cr,-8,19);cairo_line_to(cr,-13,1);cairo_line_to(cr,-31,-4);cairo_line_to(cr,-13,-9);cairo_close_path(cr);
 cairo_set_source_rgba(cr,.97,.91,1,.93);cairo_fill(cr);
 cairo_restore(cr);return FALSE;
}
#endif
static void home(Tab *t){
 GtkWidget *b=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);t->placeholder=b;gtk_widget_set_name(b,"workspace");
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
 GtkWidget *links=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10);gtk_box_pack_start(GTK_BOX(panel),links,FALSE,FALSE,0);GtkWidget *visit=gtk_button_new_with_label("✧   reble.net   ↗");gtk_widget_set_name(visit,"primary-link");gtk_widget_set_tooltip_text(visit,"Open Project Observatory through its verified HTTPS destination");g_signal_connect(visit,"clicked",G_CALLBACK(open_observatory),t);gtk_box_pack_start(GTK_BOX(links),visit,TRUE,TRUE,0);
 GtkWidget *chatgpt=gtk_button_new_with_label("✦  ChatGPT  ↗");gtk_widget_set_name(chatgpt,"chatgpt-link");gtk_widget_set_tooltip_text(chatgpt,"Open https://chatgpt.com/ in this tab");g_signal_connect(chatgpt,"clicked",G_CALLBACK(open_chatgpt),t);gtk_box_pack_start(GTK_BOX(links),chatgpt,TRUE,TRUE,0);
 
 home_label(panel,"Ctrl+L  Navigate      ·      Ctrl+T  New tab","workspace-footer");
 }
 gtk_box_pack_start(GTK_BOX(t->page),b,TRUE,TRUE,0);gtk_widget_show_all(b);
}
static int wake(Tab *t){
 if(t->view)return 1;
 if(!engine())return 0;
 GtkWidget *v=wk.view_new(wk.ctx);if(!v){say("Could not create renderer.");return 0;}
 void *settings=wk.settings(v);if(!settings){g_object_unref(g_object_ref_sink(v));say("Cannot configure renderer safely.");return 0;}
 wk.audit(settings,FALSE);wk.autoplay(settings,TRUE);
 /* All properties are from WebKitGTK 4.1; preserve web origin isolation. */
 g_object_set(G_OBJECT(settings),"disable-web-security",FALSE,"allow-file-access-from-file-urls",FALSE,
   "allow-universal-access-from-file-urls",FALSE,"javascript-can-access-clipboard",FALSE,
   "javascript-can-open-windows-automatically",FALSE,"enable-fullscreen",FALSE,
   "enable-developer-extras",FALSE,"enable-dns-prefetching",FALSE,
   "enable-webrtc",FALSE,"enable-media-stream",FALSE,
   "enable-write-console-messages-to-stdout",FALSE,NULL);
 /* No WebRTC peer connections or media capture in either browsing mode.
    In private mode also reduce GPU fingerprinting via WebGL. */
 if(private_mode)g_object_set(G_OBJECT(settings),"enable-webgl",FALSE,NULL);
 gboolean rtc=TRUE,stream=TRUE,webgl=TRUE;
 g_object_get(G_OBJECT(settings),"enable-webrtc",&rtc,"enable-media-stream",&stream,"enable-webgl",&webgl,NULL);
 if(rtc||stream||(private_mode&&webgl)){
   g_object_unref(g_object_ref_sink(v));say("Renderer privacy settings could not be verified.");return 0;
 }

 if(t->placeholder){gtk_widget_destroy(t->placeholder);t->placeholder=NULL;}
 t->view=v;t->dormant=0;gtk_box_pack_start(GTK_BOX(t->page),v,TRUE,TRUE,0);
 g_signal_connect(v,"notify::uri",G_CALLBACK(uri_changed),t);g_signal_connect(v,"notify::title",G_CALLBACK(info_changed),t);g_signal_connect(v,"notify::can-go-back",G_CALLBACK(info_changed),t);g_signal_connect(v,"notify::can-go-forward",G_CALLBACK(info_changed),t);g_signal_connect(v,"load-failed",G_CALLBACK(load_failed),t);g_signal_connect(v,"create",G_CALLBACK(deny_popup),t);g_signal_connect(v,"decide-policy",G_CALLBACK(decide_policy),t);g_signal_connect(v,"permission-request",G_CALLBACK(permission_request),t);g_signal_connect(v,"load-failed-with-tls-errors",G_CALLBACK(tls_failed),t);g_signal_connect(v,"load-changed",G_CALLBACK(load_changed),t);
 gtk_widget_show_all(v);
 if(t->session){wk.session_restore(v,t->session);wk.session_unref(t->session);t->session=NULL;void *item=wk.current_item(wk.history(v));if(item)wk.go_item(v,item);else if(*t->url)wk.load(v,t->url);}
 else if(*t->url)wk.load(v,t->url);
 refresh(t);return 1;
}
static Tab *new_tab(const char *url,int select){
 if(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))>=TAB_MAX){say("Tab limit reached (500). Save/close some tabs.");return NULL;}
 Tab *t=calloc(1,sizeof *t);if(!t)return NULL;t->page=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);t->tab_box=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,7);gtk_widget_set_name(t->tab_box,"orbit-tab");
 t->indicator=gtk_label_new("◇");gtk_widget_set_name(t->indicator,"tab-indicator");gtk_box_pack_start(GTK_BOX(t->tab_box),t->indicator,FALSE,FALSE,0);
 t->label=gtk_label_new("New tab");gtk_label_set_ellipsize(GTK_LABEL(t->label),3);gtk_label_set_width_chars(GTK_LABEL(t->label),19);gtk_label_set_max_width_chars(GTK_LABEL(t->label),23);gtk_label_set_xalign(GTK_LABEL(t->label),0.0f);gtk_box_pack_start(GTK_BOX(t->tab_box),t->label,TRUE,TRUE,0);
 GtkWidget *x=gtk_button_new_with_label("×");gtk_widget_set_name(x,"tab-close");gtk_widget_set_tooltip_text(x,"Close this tab");gtk_box_pack_start(GTK_BOX(t->tab_box),x,FALSE,FALSE,0);g_signal_connect(x,"clicked",G_CALLBACK(tab_close_click),t);
 if(url&&secure_web_url(url)){snprintf(t->url,sizeof t->url,"%s",url);t->dormant=1;}
 g_object_set_data(G_OBJECT(t->page),"tab",t);if(!t->dormant)home(t);update_tab(t);gtk_widget_show_all(t->page);int index=gtk_notebook_append_page(GTK_NOTEBOOK(notebook),t->page,t->tab_box);gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(notebook),t->page,TRUE);gtk_widget_show_all(t->tab_box);if(select)gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),index);schedule_session_save();return t;
}
static void switch_page(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)n;(void)index;(void)d;Tab *t=g_object_get_data(G_OBJECT(page),"tab");if(t){if(t->dormant&&!t->placeholder&&!t->view)home(t);gtk_entry_set_text(GTK_ENTRY(address),t->url);gtk_widget_set_sensitive(back_button,t->view&&wk.can_back(t->view));gtk_widget_set_sensitive(forward_button,t->view&&wk.can_forward(t->view));gtk_widget_set_sensitive(reload_button,t->view!=NULL);gtk_widget_set_sensitive(sleep_button,t->view!=NULL);connection_status(t);}}
static void navigate(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=active();if(!t)return;char u[URL_MAX];int a;if(!resolve(gtk_entry_get_text(GTK_ENTRY(address)),u,sizeof u,&a)){say("Invalid address. Enter HTTP(S) URL or a bare custom name.");return;}
 if(!secure_web_url(u)){say("Blocked public HTTP: enter an HTTPS address. Local loopback HTTP is permitted.");return;}
 if(t->view&&duplicate_navigation(u,wk.uri(t->view),wk.loading(t->view))){say("Already loading this address.");return;}
 t->failed=0;if(t->session){wk.session_unref(t->session);t->session=NULL;}t->alias=a;t->remembered_title[0]=0;snprintf(t->url,sizeof t->url,"%s",u);if(t->view)wk.load(t->view,u);else if(!wake(t))return;refresh(t);schedule_session_save();
}
static void count_tabs(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)page;(void)index;(void)d;char text[40];snprintf(text,sizeof text,"%d / %d",gtk_notebook_get_n_pages(n),TAB_MAX);gtk_label_set_text(GTK_LABEL(tab_count),text);}
static void plus(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=new_tab(NULL,1);if(t){refresh(t);gtk_widget_grab_focus(address);}}
static void nav_action(GtkWidget *w,gpointer d){(void)w;Tab *t=active();if(!t||!t->view)return;int op=(int)(long)d;if(op==1)wk.back(t->view);else if(op==2)wk.forward(t->view);else if(op==3)wk.reload(t->view);else wk.stop(t->view);}
static int confirm(const char *text){GtkWidget *dlg=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_WARNING,GTK_BUTTONS_OK_CANCEL,"%s",text);int r=gtk_dialog_run(GTK_DIALOG(dlg));gtk_widget_destroy(dlg);return r==GTK_RESPONSE_OK;}
static void release_view(Tab *t){if(!t->view)return;GtkWidget *v=t->view;t->view=NULL;g_signal_handlers_disconnect_by_data(v,t);gtk_widget_destroy(v);}
static void sleep_tab(GtkWidget *w,gpointer d){(void)w;(void)d;Tab *t=active();if(!t||!t->view)return;if(wk.audio(t->view)||wk.loading(t->view)){say("Wait for loading/audio to stop before sleeping this tab.");return;}if(!*t->url){say("No restorable HTTP(S) address.");return;}
 if(!confirm("Suspend this tab? Running scripts, unsaved forms and media state may be lost. Navigation history is retained where WebKit supports it."))return;
 if(wk.audio(t->view)||wk.loading(t->view)){say("Tab became active while confirming. Sleep cancelled.");return;}
 t->session=wk.session_get(t->view);release_view(t);t->dormant=1;t->failed=0;home(t);refresh(t);
}
static void close_specific(Tab *t){if(!t)return;if(t->view&&!confirm("Close this live tab? Unsaved page data may be lost."))return;
 int i=gtk_notebook_page_num(GTK_NOTEBOOK(notebook),t->page);if(i<0)return;if(t->session)wk.session_unref(t->session);release_view(t);gtk_notebook_remove_page(GTK_NOTEBOOK(notebook),i);free(t);if(!gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)))new_tab(NULL,1);refresh(active());schedule_session_save();}
static void close_tab(GtkWidget *w,gpointer d){(void)w;(void)d;close_specific(active());}
static void tab_close_click(GtkWidget *w,gpointer data){(void)w;close_specific(data);}
/* Independent crash-recovery URL list; manual saved sessions are never overwritten. */
static gboolean save_open_session(gpointer unused){
 (void)unused;session_timer=0;
 if(!session_ready||private_mode||test_mode||!notebook)return G_SOURCE_REMOVE;
 const char *urls[TAB_MAX];int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 for(int i=0;i<n;i++){
   Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");
   urls[i]=t?t->url:"";
 }
 if(!save_urls(autosave_path,urls,(size_t)n))fputs("Aether: open-session checkpoint not saved.\n",stderr);
 return G_SOURCE_REMOVE;
}
static void schedule_session_save(void){
 if(!session_ready||private_mode||test_mode||session_timer)return;
 session_timer=g_timeout_add(1200,save_open_session,NULL);
}
static void tabs_reordered(GtkNotebook *n,GtkWidget *page,guint index,gpointer d){(void)n;(void)page;(void)index;(void)d;schedule_session_save();}
static gboolean save_on_close(GtkWidget *w,GdkEvent *event,gpointer d){
 (void)w;(void)event;(void)d;
 if(session_timer){g_source_remove(session_timer);session_timer=0;}
 save_open_session(NULL);session_ready=FALSE;
 return FALSE;
}
static size_t restore_open_session(void){
 if(private_mode||test_mode)return 0;
 char (*urls)[URL_MAX]=calloc(TAB_MAX,URL_MAX);if(!urls)return 0;
 size_t n=read_urls(autosave_path,urls,TAB_MAX);
 size_t restored=0;for(size_t i=0;i<n;i++)if(new_tab(urls[i],0))restored++;
 free(urls);return restored;
}
static void save_tabs(GtkWidget *w,gpointer d){(void)w;(void)d;if(private_mode){say("Private session: session export disabled.");return;}if(!confirm("Save tab URLs to a private local session file? URLs may contain sensitive information. Cookies, forms and scripts are not exported."))return;const char *urls[TAB_MAX];int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));for(int i=0;i<n;i++){Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");urls[i]=t->url;}say(save_urls(state_path,urls,(size_t)n)?"Session URLs saved (local file, mode 0600).":"Unable to save session.");}
static void load_tabs(GtkWidget *w,gpointer d){(void)w;(void)d;if(private_mode){say("Private session: saved sessions are not read.");return;}char (*urls)[URL_MAX]=calloc(TAB_MAX,URL_MAX);if(!urls)return;int room=TAB_MAX-gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));size_t n=read_urls(state_path,urls,(size_t)room);for(size_t i=0;i<n;i++)new_tab(urls[i],0);free(urls);say(n?"Saved tabs restored as dormant tabs. No pages loaded.":"No saved sessions or tab limit reached.");}
static GtkWidget *button(GtkWidget *bar,const char *label,GCallback cb,gpointer d){GtkWidget *b=gtk_button_new_with_label(label);gtk_box_pack_start(GTK_BOX(bar),b,FALSE,FALSE,0);g_signal_connect(b,"clicked",cb,d);return b;}
static gboolean shortcuts(GtkWidget *w,GdkEventKey *e,gpointer d){(void)w;(void)d;
 if(!(e->state&GDK_CONTROL_MASK))return FALSE;
 switch(e->keyval){case GDK_KEY_l:gtk_widget_grab_focus(address);gtk_editable_select_region(GTK_EDITABLE(address),0,-1);return TRUE;case GDK_KEY_t:plus(NULL,NULL);return TRUE;case GDK_KEY_w:close_tab(NULL,NULL);return TRUE;case GDK_KEY_r:nav_action(NULL,(void*)3L);return TRUE;default:return FALSE;}}
#ifndef TEST_GTK_ABI
/* Live appearance accepts only a fixed schema and three RGB colors. */
#define LIVE_THEME_URL "https://raw.githubusercontent.com/Reblebro/Aether/main/live-theme.txt"
#define LIVE_THEME_PREFIX "AETHER-THEME-1\n"
static GtkCssProvider *live_theme_provider;
static GtkWidget *live_theme_label;
static gboolean live_theme_pending;
static char live_theme_current[24];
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
 gboolean ok=g_subprocess_communicate_finish(proc,result,&bytes,NULL,&error);
 if(ok&&g_subprocess_get_successful(proc)&&bytes){
   gsize len=0;const char *data=g_bytes_get_data(bytes,&len);
   ok=apply_live_theme(data,len);
 }else ok=FALSE;
 gtk_label_set_text(GTK_LABEL(live_theme_label),ok?"LIVE UI":"UI OFFLINE");
 if(bytes)g_bytes_unref(bytes);
 g_clear_error(&error);live_theme_pending=FALSE;
}
static gboolean poll_live_theme(gpointer unused){
 (void)unused;
 if(live_theme_pending)return G_SOURCE_CONTINUE;
 GError *error=NULL;
 GSubprocess *proc=g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE,
   &error,"curl","--disable","--fail","--silent","--connect-timeout","3","--max-time","6",
   "--max-filesize","128","--proto","=https","--header","Cache-Control: no-cache",LIVE_THEME_URL,NULL);
 if(!proc){g_clear_error(&error);gtk_label_set_text(GTK_LABEL(live_theme_label),"UI OFFLINE");return G_SOURCE_CONTINUE;}
 live_theme_pending=TRUE;
 g_subprocess_communicate_async(proc,NULL,NULL,live_theme_received,NULL);
 g_object_unref(proc);
 return G_SOURCE_CONTINUE;
}
#endif
static void quit(GtkWidget *w,gpointer d){(void)w;(void)d;gtk_main_quit();}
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
#endif
 assert(!wk.handle);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);Tab *t=new_tab(SETH_ORIGIN "/",1);assert(t&&t->dormant&&t->placeholder&&!t->view&&!wk.handle);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==2);close_tab(NULL,NULL);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);Tab *other=new_tab(SETH_ORIGIN "/",0);assert(other&&active()!=other&&!other->placeholder);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),1);assert(other->placeholder&&!other->view);gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);tab_close_click(NULL,other);assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);for(int i=0;i<499;i++){Tab *idle=new_tab(SETH_ORIGIN "/",0);assert(idle&&!idle->placeholder&&!idle->view); }assert(!new_tab(NULL,0));assert(!wk.handle);puts("GTK native shell: 500 tabs, no WebKit loaded, limit enforced");gtk_main_quit();return FALSE;}
int main(int argc,char **argv){
 const char *initial=NULL;int dormant_count=0;for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--self-test-ui"))test_mode=1;else if(!strcmp(argv[i],"--private"))private_mode=1;else if(!strcmp(argv[i],"--open")&&i+1<argc)initial=argv[++i];else if(!strcmp(argv[i],"--dormant")&&i+1<argc){char *end;long n=strtol(argv[++i],&end,10);if(*end||n<0||n>=TAB_MAX)return 2;dormant_count=(int)n;}else if(!strcmp(argv[i],"--version")){puts("Aether 0.2.13");return 0;}else if(!strcmp(argv[i],"--help")){puts("Aether v0.2.13: --private | --open ADDRESS | --dormant N | --self-test-ui | --version");return 0;}else{fprintf(stderr,"Unknown argument: %s\n",argv[i]);return 2;}}
 if(!gtk_init_check(NULL,NULL)){fputs("GTK display unavailable. Run from graphical desktop.\n",stderr);return 1;}
 char state_dir[PATH_MAX];if(snprintf(state_dir,sizeof state_dir,"%s/seth-browser-v0.2",g_get_user_state_dir())>=(int)sizeof state_dir||snprintf(state_path,sizeof state_path,"%s/tabs.txt",state_dir)>=(int)sizeof state_path||snprintf(data_path,sizeof data_path,"%s/seth-browser-v0.2/webkit",g_get_user_data_dir())>=(int)sizeof data_path||snprintf(cache_path,sizeof cache_path,"%s/seth-browser-v0.2/webkit",g_get_user_cache_dir())>=(int)sizeof cache_path)return 1;
 umask(077);if(!test_mode&&!private_mode&&(g_mkdir_with_parents(state_dir,0700)||g_mkdir_with_parents(data_path,0700)||g_mkdir_with_parents(cache_path,0700)||!private_directory(state_dir)||!private_directory(data_path)||!private_directory(cache_path))){fputs("Unsafe or unavailable profile directories; expected owner-only 0700 directories, not symlinks. No profile data changed.\n",stderr);return 1;}
 if(!private_mode&&!test_mode){
   char lock_path[PATH_MAX];int a=snprintf(autosave_path,sizeof autosave_path,"%s/open-tabs.txt",state_dir);
   int b=snprintf(lock_path,sizeof lock_path,"%s/profile.lock",state_dir);
   if(a<0||b<0||a>=(int)sizeof autosave_path||b>=(int)sizeof lock_path)return 1;
   profile_lock=open(lock_path,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600);
   struct stat ls;
   if(profile_lock<0||fstat(profile_lock,&ls)||!S_ISREG(ls.st_mode)||ls.st_uid!=getuid()||(ls.st_mode&077)||flock(profile_lock,LOCK_EX|LOCK_NB)){
     fputs("Aether: normal profile is busy or unsafe. Close the existing normal window.\n",stderr);if(profile_lock>=0)close(profile_lock);return 1;
   }
 }
 window=gtk_window_new(GTK_WINDOW_TOPLEVEL);gtk_window_set_title(GTK_WINDOW(window),private_mode?"Aether 0.2.13 | Private session":"Aether 0.2.13 | Horizon");gtk_window_set_default_size(GTK_WINDOW(window),1100,720);g_signal_connect(window,"delete-event",G_CALLBACK(save_on_close),NULL);g_signal_connect(window,"destroy",G_CALLBACK(quit),NULL);g_signal_connect(window,"key-press-event",G_CALLBACK(shortcuts),NULL);
 GtkWidget *header=gtk_header_bar_new();gtk_widget_set_name(header,"aether-header");gtk_header_bar_set_title(GTK_HEADER_BAR(header),"✦  A E T H E R");gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header),private_mode?"PRIVATE SESSION  ·  0.2.13":"0.2.13");gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header),TRUE);gtk_window_set_titlebar(GTK_WINDOW(window),header);
 GtkCssProvider *css=gtk_css_provider_new();
 if(!gtk_css_provider_load_from_data(css,AETHER_CSS,-1,NULL)){fputs("Aether interface failed to load.\n",stderr);return 1;}
 gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);g_object_unref(css);
 GtkWidget *root=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);gtk_widget_set_name(root,"aether-root");gtk_container_add(GTK_CONTAINER(window),root);GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_widget_set_name(bar,"nav-bar");gtk_box_pack_start(GTK_BOX(root),bar,FALSE,FALSE,0);
 back_button=button(bar,"←",G_CALLBACK(nav_action),(void*)1L);forward_button=button(bar,"→",G_CALLBACK(nav_action),(void*)2L);reload_button=button(bar,"↻",G_CALLBACK(nav_action),(void*)3L);button(bar,"■",G_CALLBACK(nav_action),(void*)4L);GtkWidget *home_button=button(bar,"⌂",G_CALLBACK(plus),NULL);gtk_widget_set_tooltip_text(home_button,"Open a new start page");
 address=gtk_entry_new();gtk_widget_set_name(address,"orbit-address");gtk_entry_set_placeholder_text(GTK_ENTRY(address),"Enter an HTTPS destination");gtk_box_pack_start(GTK_BOX(bar),address,TRUE,TRUE,0);g_signal_connect(address,"activate",G_CALLBACK(navigate),NULL);GtkWidget *go=button(bar,"Go  ↗",G_CALLBACK(navigate),NULL);gtk_widget_set_name(go,"go-button");signal_badge=gtk_label_new("STANDBY");gtk_widget_set_name(signal_badge,"signal-idle");gtk_widget_set_tooltip_text(signal_badge,"Navigation status; HTTPS indicates scheme, not a guarantee of website safety.");gtk_box_pack_start(GTK_BOX(bar),signal_badge,FALSE,FALSE,4);
 GtkWidget *tools=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_widget_set_name(tools,"session-bar");gtk_box_pack_start(GTK_BOX(root),tools,FALSE,FALSE,0);sleep_button=button(tools,"◐  Suspend",G_CALLBACK(sleep_tab),NULL);if(!private_mode){button(tools,"Save session",G_CALLBACK(save_tabs),NULL);button(tools,"Restore session",G_CALLBACK(load_tabs),NULL);}
 status=gtk_label_new("Ready to explore");gtk_widget_set_name(status,"status");gtk_label_set_ellipsize(GTK_LABEL(status),3);gtk_label_set_xalign(GTK_LABEL(status),0.0f);gtk_box_pack_end(GTK_BOX(tools),status,TRUE,TRUE,8);
#ifndef TEST_GTK_ABI
 if(!private_mode&&!test_mode){
   live_theme_label=gtk_label_new("UI CONNECTING");gtk_widget_set_name(live_theme_label,"live-theme-label");
   gtk_widget_set_tooltip_text(live_theme_label,"Live native palette sync; no executable or website changes.");
   gtk_box_pack_end(GTK_BOX(tools),live_theme_label,FALSE,FALSE,4);
 }
#endif
 notebook=gtk_notebook_new();gtk_widget_set_name(notebook,"orbit-notebook");gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook),TRUE);gtk_box_pack_start(GTK_BOX(root),notebook,TRUE,TRUE,0);g_signal_connect(notebook,"switch-page",G_CALLBACK(switch_page),NULL);
 GtkWidget *actions=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,7);gtk_widget_set_name(actions,"tab-actions");tab_count=gtk_label_new("0 / 500");gtk_widget_set_name(tab_count,"tab-count");gtk_box_pack_start(GTK_BOX(actions),tab_count,FALSE,FALSE,0);GtkWidget *add=button(actions,"+",G_CALLBACK(plus),NULL);gtk_widget_set_name(add,"new-tab");gtk_widget_set_tooltip_text(add,"New tab (Ctrl+T)");gtk_widget_show_all(actions);gtk_notebook_set_action_widget(GTK_NOTEBOOK(notebook),actions,GTK_PACK_END);g_signal_connect(notebook,"page-added",G_CALLBACK(count_tabs),NULL);g_signal_connect(notebook,"page-removed",G_CALLBACK(count_tabs),NULL);g_signal_connect(notebook,"page-reordered",G_CALLBACK(tabs_reordered),NULL);
 size_t restored=restore_open_session();
 if(!restored||initial)new_tab(NULL,1);else gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);
 for(int i=0;i<dormant_count;i++)new_tab(SETH_ORIGIN "/",0);
 Tab *selected=active();if(selected&&selected->dormant&&!selected->placeholder&&!selected->view)home(selected);
 gtk_widget_show_all(window);refresh(selected);gtk_widget_grab_focus(address);
 session_ready=!private_mode&&!test_mode;
 if(restored&&!initial)say("Previous tabs restored in standby; select Resume tab to load a page.");
 if(test_mode)g_timeout_add(50,ui_test,NULL);
#ifndef TEST_GTK_ABI
 else if(!private_mode){poll_live_theme(NULL);g_timeout_add_seconds(15,poll_live_theme,NULL);}
#endif
 if(initial&&active()&&!active()->dormant){gtk_entry_set_text(GTK_ENTRY(address),initial);navigate(NULL,NULL);}
 else if(initial)say("Tab limit reached; requested address not opened.");
 gtk_main();
#ifndef TEST_GTK_ABI
 if(celestial_scene)cairo_surface_destroy(celestial_scene);
#endif
 if(profile_lock>=0)close(profile_lock);
 return 0;
}
