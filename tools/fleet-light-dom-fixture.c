#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <stdio.h>
static int accepted;
static void received(GObject *sender,GAsyncResult *result,gpointer unused){
    (void)unused; GError *error=NULL;
    JSCValue *value=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(sender),result,&error);
    if(error){fprintf(stderr,"%s\n",error->message);g_error_free(error);}
    if(value){char *s=jsc_value_to_string(value);
        accepted=s&&s[0]=='['; if(s)puts(s);g_free(s);g_object_unref(value);}
    gtk_main_quit();
}
static void loaded(WebKitWebView *view,WebKitLoadEvent event,gpointer unused){
    (void)unused;
    if(event==WEBKIT_LOAD_FINISHED)
        webkit_web_view_evaluate_javascript(view,"document.querySelector('#result').textContent",-1,NULL,NULL,NULL,received,NULL);
}
int main(int argc,char **argv){
    gtk_init(&argc,&argv); if(argc!=2)return 2;
    g_autofree char *uri=g_filename_to_uri(argv[1],NULL,NULL);if(!uri)return 2;
    GtkWidget *window=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_autoptr(WebKitWebContext) context=webkit_web_context_new_ephemeral();
    GtkWidget *view=webkit_web_view_new_with_context(context);
    gtk_container_add(GTK_CONTAINER(window),view);
    g_signal_connect(view,"load-changed",G_CALLBACK(loaded),NULL);
    gtk_widget_show_all(window);
    webkit_web_view_load_uri(WEBKIT_WEB_VIEW(view),uri);
    gtk_main();return !accepted;
}
