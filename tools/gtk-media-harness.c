/* Local fixture-only WebKit API comparison. Not a production browser. */
#include <gtk/gtk.h>
#ifdef PHOTON_GTK4
#include <webkit/webkit.h>
#else
#include <webkit2/webkit2.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static GMainLoop *loop;
static GtkWidget *notebook;
static int fixture_port;
static gboolean local_uri(const char *uri){
 GError *err=NULL;
 GUri *u=g_uri_parse(uri,G_URI_FLAGS_NONE,&err);
 if(!u){g_clear_error(&err);return FALSE;}
 gboolean ok=!g_strcmp0(g_uri_get_scheme(u),"http")&&!g_strcmp0(g_uri_get_host(u),"127.0.0.1")&&g_uri_get_port(u)==fixture_port&&!g_uri_get_userinfo(u);
 g_uri_unref(u);return ok;
}
static gboolean policy(WebKitWebView *v,WebKitPolicyDecision *d,WebKitPolicyDecisionType type,gpointer data){
 (void)v;(void)data;
 if(type==WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION){
   WebKitNavigationAction *a=webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(d));
   WebKitURIRequest *r=webkit_navigation_action_get_request(a);
   if(local_uri(webkit_uri_request_get_uri(r)))return FALSE;
 }else if(type==WEBKIT_POLICY_DECISION_TYPE_RESPONSE){
   WebKitURIRequest *r=webkit_response_policy_decision_get_request(WEBKIT_RESPONSE_POLICY_DECISION(d));
   if(local_uri(webkit_uri_request_get_uri(r)))return FALSE;
 }
 webkit_policy_decision_ignore(d);return TRUE;
}
static gboolean permission(WebKitWebView *v,WebKitPermissionRequest *p,gpointer data){(void)v;(void)data;webkit_permission_request_deny(p);return TRUE;}
static gboolean key(unsigned keyval,GdkModifierType state){
 if(!(state&GDK_CONTROL_MASK))return FALSE;
 if(keyval!=GDK_KEY_Tab&&keyval!=GDK_KEY_ISO_Left_Tab)return FALSE;
 int n=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),i=gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook));
 if(n>0)gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),(i+n+((state&GDK_SHIFT_MASK)?-1:1))%n);
 return TRUE;
}
#ifdef PHOTON_GTK4
static gboolean key4(GtkEventControllerKey *c,guint val,guint code,GdkModifierType state,gpointer data){(void)c;(void)code;(void)data;return key(val,state);}
static gboolean close4(GtkWindow *w,gpointer data){(void)w;(void)data;g_main_loop_quit(loop);return FALSE;}
#else
static gboolean key3(GtkWidget *w,GdkEventKey *e,gpointer data){(void)w;(void)data;return key(e->keyval,e->state);}
static void close3(GtkWidget *w,gpointer data){(void)w;(void)data;g_main_loop_quit(loop);}
#endif
int main(int argc,char **argv){
 const char *urls[5];int n=0;
 for(int i=1;i<argc;i++){
   if(!strcmp(argv[i],"--version")){printf("Photon fixture GTK%d WebKit %u.%u.%u\n",GTK_MAJOR_VERSION,webkit_get_major_version(),webkit_get_minor_version(),webkit_get_micro_version());return 0;}
   if((!strcmp(argv[i],"--open")||!strcmp(argv[i],"--open-media")||!strcmp(argv[i],"--open-tab"))&&i+1<argc&&n<5)urls[n++]=argv[++i];else return 2;
 }
 if(n!=5||getuid()==0||g_getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS")||!g_getenv("XDG_DATA_HOME")||!g_getenv("XDG_CACHE_HOME"))return 2;
 GUri *first=g_uri_parse(urls[0],G_URI_FLAGS_NONE,NULL);if(!first)return 2;fixture_port=g_uri_get_port(first);g_uri_unref(first);
 if(fixture_port<1024)return 2;
 for(int i=0;i<n;i++)if(!local_uri(urls[i]))return 2;
#ifdef PHOTON_GTK4
 gtk_init();
 GtkWidget *win=gtk_window_new();
#else
 if(!gtk_init_check(NULL,NULL))return 2;
 GtkWidget *win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
#endif
 gtk_window_set_title(GTK_WINDOW(win),"Photon local media fixture");
 gtk_window_set_default_size(GTK_WINDOW(win),1100,720);
 notebook=gtk_notebook_new();
#ifdef PHOTON_GTK4
 gtk_window_set_child(GTK_WINDOW(win),notebook);
 GtkEventController *controller=gtk_event_controller_key_new();
 gtk_event_controller_set_propagation_phase(controller,GTK_PHASE_CAPTURE);
 g_signal_connect(controller,"key-pressed",G_CALLBACK(key4),NULL);
 gtk_widget_add_controller(win,controller);
 g_signal_connect(win,"close-request",G_CALLBACK(close4),NULL);
#else
 gtk_container_add(GTK_CONTAINER(win),notebook);
 g_signal_connect(win,"key-press-event",G_CALLBACK(key3),NULL);
 g_signal_connect(win,"destroy",G_CALLBACK(close3),NULL);
#endif
#ifdef PHOTON_GTK4
 WebKitNetworkSession *session=webkit_network_session_new_ephemeral();
 if(!session||!webkit_network_session_is_ephemeral(session))return 2;
#else
 WebKitWebContext *context=webkit_web_context_new_ephemeral();
 webkit_web_context_set_sandbox_enabled(context,TRUE);
 if(!webkit_web_context_get_sandbox_enabled(context)||!webkit_web_context_is_ephemeral(context))return 2;
#endif
 WebKitWebView *views[5];
 for(int i=0;i<n;i++){
#ifdef PHOTON_GTK4
   views[i]=g_object_new(WEBKIT_TYPE_WEB_VIEW,"network-session",session,NULL);
#else
   views[i]=WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(context));
#endif
   WebKitSettings *s=webkit_web_view_get_settings(views[i]);
   g_object_set(s,"disable-web-security",FALSE,"allow-file-access-from-file-urls",FALSE,"allow-universal-access-from-file-urls",FALSE,
       "javascript-can-open-windows-automatically",FALSE,"javascript-can-access-clipboard",FALSE,"enable-webrtc",FALSE,
       "enable-media-stream",FALSE,"enable-webgl",FALSE,"media-playback-requires-user-gesture",TRUE,NULL);
   g_signal_connect(views[i],"decide-policy",G_CALLBACK(policy),NULL);
   g_signal_connect(views[i],"permission-request",G_CALLBACK(permission),NULL);
   gtk_notebook_append_page(GTK_NOTEBOOK(notebook),GTK_WIDGET(views[i]),gtk_label_new(i==0?"Media":i==1?"Document":i==2?"Conversation":i==3?"Application":"Search"));
 }
#ifdef PHOTON_GTK4
 gtk_window_present(GTK_WINDOW(win));
#else
 gtk_widget_show_all(win);
#endif
 gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),0);
 for(int i=0;i<n;i++)webkit_web_view_load_uri(views[i],urls[i]);
 loop=g_main_loop_new(NULL,FALSE);g_main_loop_run(loop);g_main_loop_unref(loop);
 return 0;
}
