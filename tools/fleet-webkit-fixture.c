#include "../fleet_dispatch.h"
#include "../fleet_status.h"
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
 gboolean matched=answer&&!strcmp(answer,expected);
 if(answer&&!strcmp(expected,"waiting with no candidates")){
  unsigned fields[8]={0};int end=0;
  matched=sscanf(answer,"waiting %u %u %u %u %u %u %u %u%n",
      &fields[0],&fields[1],&fields[2],&fields[3],&fields[4],&fields[5],&fields[6],&fields[7],&end)==8
      &&answer[end]=='\0'&&fields[0]>0&&fields[1]>0;
  for(unsigned i=2;i<8;i++)matched=matched&&fields[i]==0;
 }
 if(!matched){g_printerr("Expected <%s>, actual <%s>\n",expected,answer?answer:"missing");_Exit(3);}
 g_free(answer);
}
static void loaded(WebKitWebView *view,WebKitLoadEvent ev,gpointer ignored){
 (void)view;(void)ignored;if(ev==WEBKIT_LOAD_FINISHED)g_main_loop_quit(loop);
}
static const char *origin="https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1";
static const char *world="AetherFleetDispatch";
static void run_page(const char *initial,const char *stage_expected,gboolean change_draft,int variant){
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
 const char *begin=variant==1?"<div data-type=unified-composer>":variant==3?"<div><button id=composer-plus-btn>Attach</button>":variant==4||variant==6||variant>=10?"<div>":"<form>";
 const char *end=variant==1||variant==3||variant==4||variant==6||variant>=10?"</div><form hidden></form>":"</form>";
 char *edit=variant==2?g_strdup_printf("<textarea id=prompt-textarea>%s</textarea>",initial):
    g_strdup_printf("<div id=prompt-textarea contenteditable=true>%s</div>",initial);
 if(variant>=5){
  g_free(edit);
  if(variant==5)edit=g_strdup("<textarea data-e2e placeholder='Ask ChatGPT'></textarea>");
  else if(variant==6)edit=g_strdup("<textarea data-e2e placeholder='Ask ChatGPT'></textarea><textarea placeholder='Search'></textarea>");
  else if(variant==7)edit=g_strdup("<div contenteditable data-e2e><p data-placeholder='Ask ChatGPT'><br></p></div>");
  else if(variant==8)edit=g_strdup("<textarea data-e2e placeholder='Search'></textarea>");
  else if(variant==9)edit=g_strdup("<div id=prompt-textarea contenteditable data-e2e></div><div role=dialog aria-modal=true>Overlay</div>");
  else if(variant==10)edit=g_strdup("<textarea data-e2e placeholder='Ask ChatGPT anything'></textarea>");
  else if(variant==11)edit=g_strdup("<div role=textbox aria-label='Ask ChatGPT'><div contenteditable data-e2e></div></div>");
  else edit=g_strdup("<div role=textbox aria-label='Ask ChatGPT' data-e2e> </div>");
 }
 char *html=g_strdup_printf(
   "<!doctype html><meta charset=utf-8>%s%s"
   "<button type=button data-testid=send-button>Send</button>%s<output>0</output>"
   "<script>document.querySelector('[data-testid=send-button]').onclick=()=>document.querySelector('output').textContent=String(+document.querySelector('output').textContent+1)</script>",begin,edit,end);
 g_free(edit);
 webkit_web_view_load_html(v,html,origin);g_free(html);
 guint id=g_timeout_add_seconds(12,loop_timeout,NULL);g_main_loop_run(loop);g_source_remove(id);
 assert(!strcmp(webkit_web_view_get_uri(v),origin));
 const char *body="one (\"quote\")\ntwo";
 char *uri64=g_base64_encode((const guchar*)origin,strlen(origin));
 char *body64=g_base64_encode((const guchar*)body,strlen(body));
 long long deadline=(long long)(g_get_real_time()/1000+15000);
 char *stage=g_strdup_printf(FLEET_STAGE_SCRIPT,uri64,body64,deadline);
 char *click=g_strdup_printf(FLEET_CLICK_SCRIPT,uri64,body64,deadline);
 if(variant==8){
  check(v,"const host=document.createElement('div'); document.body.append(host); host.attachShadow({mode:'open'}).innerHTML='<textarea>not reported</textarea>'; 'ok';",NULL,"ok");
  char *shape=g_strdup_printf(FLEET_SHAPE_SCRIPT,uri64,"",deadline);
  char *normalized=g_strdup_printf("(()=>{const s=%s;return s.split(' ').slice(5).join(' ')})()",shape);
  check(v,normalized,world,"0 1 1 0 1 0 1 1");
  g_free(normalized);g_free(shape);
 }
 char *inspect=g_strdup_printf(FLEET_INSPECT_SCRIPT,uri64,body64,deadline);
 check(v,inspect,world,!strcmp(stage_expected,"staged")?"ready to stage":stage_expected);
 check(v,"(document.querySelector('#prompt-textarea,[data-e2e]').value||document.querySelector('#prompt-textarea,[data-e2e]').innerText||'').trim()?'nonempty':'empty'",NULL,
       !strcmp(stage_expected,"existing draft")?"nonempty":"empty");
 g_free(inspect);
 check(v,stage,world,stage_expected);
 check(v,"document.querySelector('output').textContent",NULL,"0");
 if(!strcmp(stage_expected,"staged")){
  if(change_draft)check(v,"document.querySelector('#prompt-textarea,[data-e2e]').textContent='different'; 'ok'",NULL,"ok");
  if(variant==10){
   check(v,"document.querySelector('button').removeAttribute('data-testid'); document.querySelector('button').setAttribute('aria-label','Start voice'); 'ok'",NULL,"ok");
   check(v,click,world,"waiting with no candidates");
   check(v,"document.querySelector('output').textContent",NULL,"0");
   check(v,"document.querySelector('button').setAttribute('aria-label','Send prompt'); 'ok'",NULL,"ok");
  }
  check(v,click,world,change_draft?"draft changed":"send clicked");
  check(v,"document.querySelector('output').textContent",NULL,change_draft?"0":"1");
  check(v,click,world,"draft changed");
  check(v,"document.querySelector('output').textContent",NULL,change_draft?"0":"1");
 }
 g_free(uri64);g_free(body64);g_free(stage);g_free(click);
 webkit_user_content_manager_remove_script(manager,script);webkit_user_script_unref(script);
 gtk_widget_destroy(win);g_object_unref(ctx);
}
static void delivery_banners(void){
 WebKitWebContext *ctx=webkit_web_context_new_ephemeral();
 GtkWidget *win=gtk_window_new(GTK_WINDOW_TOPLEVEL);
 WebKitWebView *v=WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(ctx));
 gtk_container_add(GTK_CONTAINER(win),GTK_WIDGET(v));gtk_widget_show_all(win);
 WebKitUserContentManager *m=webkit_web_view_get_user_content_manager(v);
 WebKitUserScript *ws=webkit_user_script_new_for_world("void 0;",1,0,world,NULL,NULL);
 webkit_user_content_manager_add_script(m,ws);
 g_signal_connect(v,"load-changed",G_CALLBACK(loaded),NULL);
 webkit_web_view_load_html(v,"<!doctype html><meta charset=utf-8><meta http-equiv=Content-Security-Policy content=\"default-src 'none'\"><main>"
    "<section id=notice></section><form><textarea id=prompt-textarea></textarea>"
    "<button type=button data-testid=send-button>Send</button></form><output>0</output></main>",origin);
 guint id=g_timeout_add_seconds(12,loop_timeout,NULL);g_main_loop_run(loop);g_source_remove(id);
 char *uri64=g_base64_encode((const guchar*)origin,strlen(origin));
 long long deadline=(long long)(g_get_real_time()/1000+30000);
 char *stage=g_strdup_printf(FLEET_STAGE_SCRIPT,uri64,"dGVzdA==",deadline);
 char *click=g_strdup_printf(FLEET_CLICK_SCRIPT,uri64,"dGVzdA==",deadline);
 char *status=g_strdup_printf(FLEET_STATUS_SCRIPT,uri64);
 check(v,"const n=document.querySelector('#notice'); "
   "n.innerHTML='<div role=alert>Message delivery timed out. Please try again.</div>'; 'ok'",NULL,"ok");
 check(v,status,NULL,"delivery-timeout");
 check(v,stage,world,"delivery timeout already shown");
 check(v,"document.querySelector('textarea').value",NULL,"");
 check(v,"document.querySelector('#notice').innerHTML='<div data-message-author-role=assistant><p>Message delivery timed out. Please try again.</p><button>Retry</button></div><p hidden>Message delivery timed out. Please try again.</p>'; 'ok'",NULL,"ok");
 check(v,stage,world,"staged");
 check(v,"document.querySelector('#notice').innerHTML='<div><span>Message delivery timed out. Please try again.</span><button>Retry</button></div>'; 'ok'",NULL,"ok");
 check(v,status,NULL,"delivery-timeout");
 check(v,click,world,"delivery timeout already shown");
 check(v,"document.querySelector('textarea').value",NULL,"test");
 check(v,"document.querySelector('output').textContent",NULL,"0");
 check(v,"document.querySelector('#notice').textContent='';document.querySelector('[data-testid=send-button]').onclick=()=>{document.querySelector('output').textContent='1';document.querySelector('textarea').value='';queueMicrotask(()=>document.querySelector('#notice').innerHTML='<p>Message delivery timed out. Please try again.</p>')}; 'ok'",NULL,"ok");
 check(v,stage,world,"existing draft");
 check(v,"document.querySelector('textarea').value=''; 'ok'",NULL,"ok");
 check(v,stage,world,"staged");
 check(v,click,world,"send clicked");
 check(v,status,NULL,"delivery-timeout");
 check(v,click,world,"delivery timeout already shown");
 check(v,"document.querySelector('output').textContent",NULL,"1");
 puts("PASS timeout after click distinguished from delivery; preexisting error blocks staging and click; no retry; quoted or hidden text ignored");
 check(v,"document.querySelector('#notice').innerHTML='<p>Message delivery timed out. Please try again.</p>';"
     "const big=document.createElement('div');big.dataset.messageAuthorRole='assistant';"
     "big.innerHTML='<span>historical message text</span>'.repeat(20000);"
     "document.querySelector('#notice').after(big); 'ok'",NULL,"ok");
 check(v,status,NULL,"delivery-timeout");
 check(v,stage,world,"delivery timeout already shown");
 check(v,"document.querySelector('output').textContent",NULL,"1");
 puts("PASS recent notice detected with 20,000 transcript elements present");
 g_free(uri64);g_free(stage);g_free(click);g_free(status);
 webkit_user_content_manager_remove_script(m,ws);webkit_user_script_unref(ws);
 gtk_widget_destroy(win);g_object_unref(ctx);
}
int main(int argc,char **argv){
 gtk_init(&argc,&argv);loop=g_main_loop_new(NULL,FALSE);
 delivery_banners();
 run_page("<p><br></p>","staged",FALSE,0);
 run_page("leave my draft here","existing draft",FALSE,0);
 run_page("","staged",TRUE,0);
 run_page("","staged",FALSE,1);
 run_page("","staged",FALSE,2);
 run_page("","staged",FALSE,3);
 run_page("","composer container not found",FALSE,4);
 run_page("","staged",FALSE,5);
 run_page("","composer container not found",FALSE,6);
 run_page("","staged",FALSE,7);
 run_page("","editor not found",FALSE,8);
 run_page("","close the ChatGPT overlay",FALSE,9);
 run_page("","staged",FALSE,10);
 run_page("","staged",FALSE,11);
 run_page("","editor is not editable",FALSE,12);
 g_main_loop_unref(loop);puts("PASS WebKit checks are read-only; supported composer variants send; unsafe scope, changed drafts and replay refused");
}
