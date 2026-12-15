#include "../fleet_dispatch.h"
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static GMainLoop *loop;
static gchar *answer;
static gboolean loop_timeout(gpointer ignored){(void)ignored;fputs("WebKit fixture timed out\n",stderr);_Exit(2);}
static void evaluated(GObject *v,GAsyncResult *res,gpointer ignored){
 (void)ignored;GError *error=NULL;
 JSCValue *value=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(v),res,&error);
 if(error){g_printerr("WebKit eval: %s\n",error->message);g_error_free(error);}
 if(value){answer=jsc_value_to_string(value);g_object_unref(value);}
 g_main_loop_quit(loop);
}
static void check(WebKitWebView *v,const char *script,const char *world,const char *expected){
 answer=NULL;
 webkit_web_view_evaluate_javascript(v,script,-1,world,NULL,NULL,evaluated,NULL);
 guint id=g_timeout_add_seconds(12,loop_timeout,NULL);
 g_main_loop_run(loop);g_source_remove(id);
 if(!answer||strcmp(answer,expected)){g_printerr("Expected <%s>, actual <%s>\n",expected,answer?answer:"missing");_Exit(3);}
 g_free(answer);
}
static void loaded(WebKitWebView *view,WebKitLoadEvent ev,gpointer ignored){
 (void)view;(void)ignored;if(ev==WEBKIT_LOAD_FINISHED)g_main_loop_quit(loop);
}
static const char *origin="https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1";
static const char *world="AetherFleetDispatch";
static void run_page(const char *initial,const char *stage_expected,gboolean change_draft){
 WebKitWebContext *ctx=webkit_web_context_new_ephemeral();
 GtkWidget *win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
 WebKitWebView *v=WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(ctx));
 gtk_container_add(GTK_CONTAINER(win),GTK_WIDGET(v));
 WebKitUserContentManager *manager=webkit_web_view_get_user_content_manager(v);
 WebKitUserScript *script=webkit_user_script_new_for_world("void 0;",WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
     WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,world,NULL,NULL);
 webkit_user_content_manager_add_script(manager,script);
 gtk_widget_show_all(win);
 g_signal_connect(v,"load-changed",G_CALLBACK(loaded),NULL);
 char *html=g_strdup_printf(
   "<!doctype html><meta charset=utf-8><form><div id=prompt-textarea contenteditable=true>%s</div>"
   "<button type=button data-testid=send-button>Send</button></form><output>0</output>"
   "<script>document.querySelector('button').onclick=()=>document.querySelector('output').textContent=String(+document.querySelector('output').textContent+1)</script>",initial);
 webkit_web_view_load_html(v,html,origin);g_free(html);
 guint id=g_timeout_add_seconds(12,loop_timeout,NULL);g_main_loop_run(loop);g_source_remove(id);
 assert(!strcmp(webkit_web_view_get_uri(v),origin));
 const char *body="one (\"quote\")\ntwo";
 char *uri64=g_base64_encode((const guchar*)origin,strlen(origin));
 char *body64=g_base64_encode((const guchar*)body,strlen(body));
 long long deadline=(long long)(g_get_real_time()/1000+15000);
 char *stage=g_strdup_printf(FLEET_STAGE_SCRIPT,uri64,body64,deadline);
 char *click=g_strdup_printf(FLEET_CLICK_SCRIPT,uri64,body64,deadline);
 if(!strcmp(stage_expected,"staged")){
  gchar **parts=g_strsplit(stage,"return 'insert not confirmed';",2);
  char *debug=g_strjoinv("return JSON.stringify([read(),ed.textContent,ed.innerHTML]);",parts);
  check(v,debug,world,stage_expected);g_free(debug);g_strfreev(parts);
 }else check(v,stage,world,stage_expected);
 check(v,"document.querySelector('output').textContent",NULL,"0");
 if(!strcmp(stage_expected,"staged")){
  if(change_draft)check(v,"document.querySelector('#prompt-textarea').textContent='different'; 'ok'",NULL,"ok");
  check(v,click,world,change_draft?"draft changed":"send clicked");
  check(v,"document.querySelector('output').textContent",NULL,change_draft?"0":"1");
  check(v,click,world,"draft changed");
  check(v,"document.querySelector('output').textContent",NULL,change_draft?"0":"1");
 }
 g_free(uri64);g_free(body64);g_free(stage);g_free(click);
 webkit_user_content_manager_remove_script(manager,script);webkit_user_script_unref(script);
 gtk_widget_destroy(win);g_object_unref(ctx);
}
int main(int argc,char **argv){
 gtk_init(&argc,&argv);loop=g_main_loop_new(NULL,FALSE);
 run_page("<p><br></p>","staged",FALSE);
 run_page("leave my draft here","existing draft",FALSE);
 run_page("","staged",TRUE);
 g_main_loop_unref(loop);puts("PASS real WebKit staged send, preserved draft, changed editor rejection and click replay refusal");
}
