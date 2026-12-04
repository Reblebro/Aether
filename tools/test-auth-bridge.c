/* Actual product callbacks, disposable UI and a controlled Firefox executable.
 * No account, live webpage or owner profile participates. */
#define main aether_product_main
#include "../browser.c"
#undef main
static const char *auth_fixture_mode;
static gboolean auth_fixture_respond(gpointer unused){
 (void)unused;GList *windows=gtk_window_list_toplevels();GtkWidget *dialog=NULL;
 for(GList *p=windows;p;p=p->next)if(GTK_IS_MESSAGE_DIALOG(p->data)){dialog=p->data;break;}
 g_list_free(windows);if(!dialog)return G_SOURCE_CONTINUE;
 if(!strcmp(auth_fixture_mode,"changed"))active()->navigation_serial++;
 if(!strcmp(auth_fixture_mode,"closed"))gtk_widget_destroy(window);
 else gtk_dialog_response(GTK_DIALOG(dialog),!strcmp(auth_fixture_mode,"cancel")?GTK_RESPONSE_CANCEL:GTK_RESPONSE_OK);
 return G_SOURCE_REMOVE;
}
static gboolean auth_fixture_finish(gpointer unused){
 (void)unused;puts("PASS actual native authentication callback, privacy mode, cancellation and page-state boundary");gtk_main_quit();return G_SOURCE_REMOVE;
}
static gboolean auth_fixture(gpointer unused){
 (void)unused;assert(!wk.handle);Tab *t=active();assert(t&&!t->view);
 GtkWidget *mock=g_object_ref_sink(gtk_label_new("fixture view"));t->view=mock;
 g_strlcpy(t->url,"https://accounts.google.com/o/oauth2/auth?state=never-forward&code=never-forward",sizeof t->url);
 g_strlcpy(t->auth_site,"https://github.com/",sizeof t->auth_site);
 char original[URL_MAX];g_strlcpy(original,t->url,sizeof original);
 auth_status(t);assert(gtk_widget_get_visible(auth_bar));
 if(!strcmp(auth_fixture_mode,"tls"))t->failed=2;
 if(!strcmp(auth_fixture_mode,"missing"))g_setenv("PATH","/nonexistent",TRUE);
 GtkWidget *owner=g_object_ref(window);
 guint timer=0;
 if(strcmp(auth_fixture_mode,"tls")&&strcmp(auth_fixture_mode,"missing")&&strcmp(auth_fixture_mode,"loop"))timer=g_timeout_add(10,auth_fixture_respond,NULL);
 auth_open_firefox(NULL,NULL);
 if(timer&&g_main_context_find_source_by_id(NULL,timer))g_source_remove(timer);
 if(strcmp(auth_fixture_mode,"closed")){assert(!strcmp(t->url,original));t->view=NULL;}
 g_object_unref(mock);g_object_unref(owner);
 if(!strcmp(auth_fixture_mode,"closed")){puts("PASS close-during-confirmation without handoff or stale widget access");return G_SOURCE_REMOVE;}
 g_timeout_add(150,auth_fixture_finish,NULL);return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
 if(argc!=2)return 2;
 auth_fixture_mode=argv[1];
 g_idle_add(auth_fixture,NULL);
 char *args[]={argv[0],"--private",NULL};
 return aether_product_main(!strcmp(auth_fixture_mode,"private")?2:1,args);
}
