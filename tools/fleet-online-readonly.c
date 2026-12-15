/* Native Linux read-only smoke on the real site. It uses a fresh private
 * context; dispatch is never called and the page is never clicked or edited. */
#define main aether_browser_main
#include "../browser.c"
#undef main

static gint64 started;
static int result_code=3;
static gboolean pending;
static void checked(GObject *view,GAsyncResult *result,gpointer unused){
 (void)unused;
 char *answer=fleet_script_result(view,result);
 if(answer&&(!strcmp(answer,"public-editor")||!strcmp(answer,"no-editor")||!strcmp(answer,"challenge")||!strcmp(answer,"redirect"))){
  printf("AETHER_ONLINE anon_result=%s elapsed_ms=%.1f dispatched=0\n",answer,(g_get_monotonic_time()-started)/1000.);
  result_code=0;
 }else fprintf(stderr,"AETHER_ONLINE anon_result=unclassified dispatched=0\n");
 g_free(answer);gtk_main_quit();
}
static gboolean observe(gpointer unused){
 (void)unused;
 if(g_get_monotonic_time()-started>30*G_USEC_PER_SEC){
  puts("AETHER_ONLINE anon_result=timeout dispatched=0");gtk_main_quit();return G_SOURCE_REMOVE;
 }
 if(pending)return G_SOURCE_CONTINUE;
 Tab *t=active();
 if(!t||!t->view||wk.loading(t->view))return G_SOURCE_CONTINUE;
 if(t->failed){
  printf("AETHER_ONLINE anon_result=%s elapsed_ms=%.1f dispatched=0\n",
    t->failed==2?"tls-rejected":"load-failed",(g_get_monotonic_time()-started)/1000.);
  gtk_main_quit();return G_SOURCE_REMOVE;
 }
 const char *uri=wk.uri(t->view);
 if(!uri||!*uri)return G_SOURCE_CONTINUE;
 if(!aether_chatgpt_url(uri)){
  puts("AETHER_ONLINE anon_result=redirect dispatched=0");result_code=0;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 static const char query[]=
  "(()=>{if(location.origin!=='https://chatgpt.com')return 'redirect';"
  "if(/^(just a moment|attention required)/i.test(document.title)||document.querySelector('#challenge-form'))return 'challenge';"
  "const ed=document.querySelector('#prompt-textarea');return ed?.isContentEditable?'public-editor':'no-editor';})()";
 pending=TRUE;
 wk.evaluate(t->view,query,-1,"AetherPublicSmoke",NULL,NULL,checked,NULL);
 return G_SOURCE_CONTINUE;
}
int main(void){
 char *args[]={"aether-online-read-only","--private","--renderer-report","--open","https://chatgpt.com/",NULL};
 setvbuf(stdout,NULL,_IOLBF,0);started=g_get_monotonic_time();
 g_timeout_add(100,observe,NULL);
 int rc=aether_browser_main(5,args);return rc?rc:result_code;
}
