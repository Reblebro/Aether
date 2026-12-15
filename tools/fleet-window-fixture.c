/* CI-only end-to-end fixture. Uses the production GTK buttons and dispatch,
 * but no signed-in tabs/network destinations. WebKit loads local HTML in an
 * ephemeral context, with network requests denied by the fixture's CSP. */
#define main aether_browser_main
#include "../browser.c"
#undef main
#include <webkit2/webkit2.h>
#include <assert.h>

static gint64 started,grid_started,opened,send_started;
static int phase,passed,cold,fresh,shape,paced,delivery,badge;
static unsigned paced_clicks;
static gint64 paced_last, paced_min_gap=G_MAXINT64;
static void paced_title(WebKitWebView *v,GParamSpec *prop,gpointer unused){
 (void)prop;(void)unused;
 if(g_strcmp0(webkit_web_view_get_title(v),"Started"))return;
 gint64 now=g_get_monotonic_time();
 if(paced_last)paced_min_gap=MIN(paced_min_gap,now-paced_last);
 paced_last=now;paced_clicks++;
}
static unsigned starts;
static gint64 resume_started;
static char *prompt;

static GtkWidget *find_widget(GtkWidget *root,const char *name,GType type){
 if((!name||!strcmp(name,gtk_widget_get_name(root)))&&(!type||G_TYPE_CHECK_INSTANCE_TYPE(root,type)))return root;
 if(!GTK_IS_CONTAINER(root))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(root));
 GtkWidget *found=NULL;
 for(GList *l=children;l&&!found;l=l->next)found=find_widget(l->data,name,type);
 g_list_free(children);return found;
}
static GtkWidget *by_title(const char *prefix){
 GList *tops=gtk_window_list_toplevels();GtkWidget *found=NULL;
 for(GList *l=tops;l&&!found;l=l->next){
  const char *title=gtk_window_get_title(GTK_WINDOW(l->data));
  if(title&&g_str_has_prefix(title,prefix)&&gtk_widget_get_visible(l->data))found=l->data;
 }
 g_list_free(tops);return found;
}
static gboolean type_and_send(gpointer unused){
 (void)unused;
 GtkWidget *compose=by_title("Fleet message");
 if(!compose)return G_SOURCE_CONTINUE;
 GtkWidget *edit=find_widget(compose,NULL,GTK_TYPE_TEXT_VIEW);assert(edit&&gtk_widget_get_mapped(edit));
 opened=g_get_monotonic_time();
 if(fresh){
  GtkWidget *selector=find_widget(compose,"fleet-select-fresh",GTK_TYPE_BUTTON);
  assert(selector&&gtk_widget_is_sensitive(selector));
  GtkWidget *first=find_widget(compose,NULL,GTK_TYPE_CHECK_BUTTON);
  assert(first&&!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(first)));
  gtk_button_clicked(GTK_BUTTON(selector));
  assert(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(first)));
 }
 if(!shape)gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit)),prompt,-1);
 if(paced){
  GtkWidget *pace=find_widget(compose,"fleet-pace-sends",GTK_TYPE_CHECK_BUTTON);assert(pace);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pace),TRUE);
  for(int i=0;i<WORKER_CAPACITY;i++)
   g_signal_connect(worker_tabs[i]->view,"notify::title",G_CALLBACK(paced_title),NULL);
 }
 send_started=g_get_monotonic_time();
 GtkWidget *send=gtk_dialog_get_widget_for_response(GTK_DIALOG(compose),shape?1:GTK_RESPONSE_ACCEPT);
 assert(send&&gtk_widget_is_sensitive(send));gtk_button_clicked(GTK_BUTTON(send));
 return G_SOURCE_REMOVE;
}
static void fixture_load(void *view,const char *url){
 assert(fleet_fresh_chat(url)||fleet_chat_id(url,(char[37]){0}));
 starts++;
 char *encoded=g_base64_encode((const guchar*)prompt,strlen(prompt));
 char *html=g_strdup_printf(
    "<!doctype html><meta charset=utf-8><meta http-equiv=Content-Security-Policy content=\"default-src 'none'; script-src 'unsafe-inline'\"><title>Ready</title>"
    "%s%s<div data-local-editor %s contenteditable=true></div><button type=button disabled %s>Send</button>%s%s"
    "<script>const e=document.querySelector('[data-local-editor]'),b=document.querySelector('button[disabled]');"
    "let due;let clicks=0;e.oninput=()=>{clearTimeout(due);due=setTimeout(()=>b.disabled=false,%d)};"
    "b.onclick=()=>{const s=e.innerText.trimEnd();++clicks;"
    "document.title=clicks===1&&s===atob('%s')?'Started':'Invalid';%s};</script>",badge?"<main><section id=notice><article><div data-message-author-role=user data-message-id=e9f32000-dcdf-4d0d-aca7-e4d5c56021e1>old request</div></article><article data-turn=assistant><div data-message-author-role=assistant>old reply</div><button type=button aria-label=Copy>Copy</button></article></section>":delivery?"<main><section id=notice></section>":"",fresh?"<div>":"<form>",shape?"aria-placeholder=\"Search\"":fresh?"aria-placeholder=\"Ask ChatGPT anything\"":"id=prompt-textarea",fresh?"aria-label=\"Send prompt\"":"data-testid=send-button",fresh?"</div><form hidden></form>":"</form>",(delivery||badge)?"</main>":"",fresh?675:100, encoded,
    badge?"if(![2,4].includes(parseInt(location.pathname.slice(-1),16))) document.querySelector(\'#notice\').insertAdjacentHTML(\'afterend\',\'<button aria-label=\\\"Stop response\\\"></button>\');":delivery?"setTimeout(()=>{document.querySelector('#notice').innerHTML=[0,1,3,6,9,11].includes(parseInt(location.pathname.slice(-1),16))?'<p>Message delivery timed out. Please try again.</p><button>Retry</button>':'<button data-testid=stop-button>Stop generating</button>';},60)":"");
 webkit_web_view_load_html(WEBKIT_WEB_VIEW(view),html,url);
 g_free(encoded);g_free(html);
 }
static const char *(*original_uri)(void *);
static char promoted[6][96];
static const char *mixed_uri(void *view){
 for(unsigned i=0;i<G_N_ELEMENTS(promoted);i++)if(worker_tabs[i]->view==view)return promoted[i];
 return original_uri(view);
}
static void count_roster(GtkWidget *widget,unsigned counts[2]){
 if(GTK_IS_CHECK_BUTTON(widget)){
  const char *label=gtk_button_get_label(GTK_BUTTON(widget));
  if(label&&g_str_has_prefix(label,"Worker ")){
   if(gtk_widget_is_sensitive(widget))counts[0]++;
   else{
    assert(strstr(label,"waiting for chat link"));
    assert(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget)));
    counts[1]++;
   }
  }
 }
 if(!GTK_IS_CONTAINER(widget))return;
 GList *children=gtk_container_get_children(GTK_CONTAINER(widget));
 for(GList *node=children;node;node=node->next)count_roster(node->data,counts);
 g_list_free(children);
}
static gboolean verify_roster(gpointer unused){
 (void)unused;
 GtkWidget *compose=by_title("Fleet message");assert(compose);
 unsigned counts[2]={0,0};count_roster(compose,counts);
 assert(counts[0]==6&&counts[1]==6);
 gtk_dialog_response(GTK_DIALOG(compose),GTK_RESPONSE_CANCEL);
 return G_SOURCE_REMOVE;
}
static gboolean measure(gpointer unused){
 (void)unused;
 const gint64 now=g_get_monotonic_time();
 if(now-started>30*G_USEC_PER_SEC){fprintf(stderr,"Fleet window stalled at phase %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(!phase){
  assert(private_mode&&engine());
  if(cold){browser_prefs[P_AUTO_RESUME]=0;wk.load=fixture_load;}
  for(unsigned i=0;i<WORKER_CAPACITY;++i){
   Tab *t=i?new_tab(NULL,0):active();
   assert(t);
   char *url=fresh?g_strdup("https://chatgpt.com/"):g_strdup_printf("https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e%x",i);
   if(cold){
    g_strlcpy(t->url,url,sizeof t->url);t->dormant=1;
   }else{assert(wake(t));fixture_load(t->view,url);}
   g_free(url);
  }
  phase=1;return G_SOURCE_CONTINUE;
 }
 if(phase==1&&cold&&!resume_started){
  assert(!starts&&live_views==0);
  GtkWidget *titlebar=gtk_window_get_titlebar(GTK_WINDOW(window));
  GtkWidget *load=find_widget(titlebar,"fleet-resume-button",GTK_TYPE_BUTTON);assert(load&&!gtk_widget_get_visible(load));
  gtk_button_clicked(GTK_BUTTON(worker_button));assert(gtk_widget_get_visible(load));
  gtk_button_clicked(GTK_BUTTON(load));assert(fleet_resume_source);
  gtk_button_clicked(GTK_BUTTON(worker_button));assert(!fleet_resume_source&&!starts&&!gtk_widget_get_visible(load));
  gtk_button_clicked(GTK_BUTTON(worker_button));
  resume_started=g_get_monotonic_time();
  gtk_button_clicked(GTK_BUTTON(load));assert(fleet_resume_source);
 }
 if(phase==1){
  for(int i=0;i<WORKER_CAPACITY;++i){
   GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);
   Tab *t=g_object_get_data(G_OBJECT(p),"tab");
   if(!t||!t->view||wk.loading(t->view)||g_strcmp0(wk.title(t->view),"Ready"))return G_SOURCE_CONTINUE;
  }
  grid_started=g_get_monotonic_time();
  if((fresh&&!shape)||delivery||badge)worker_lights_enabled=TRUE; /* Status widgets only; profile is ephemeral. */
  if(!cold)gtk_button_clicked(GTK_BUTTON(worker_button));
  else{assert(starts==12&&!fleet_resume_source);printf("FLEET_WINDOW cold_resume_12_ms=%.1f\n",(grid_started-resume_started)/1000.);}
  phase=2;return G_SOURCE_CONTINUE;
 }
 if(phase==2){
  for(int i=0;i<WORKER_CAPACITY;++i){
   Tab *t=worker_tabs[i];
   if(!t||!gtk_widget_get_mapped(t->view)||gtk_widget_get_allocated_width(t->view)<50)return G_SOURCE_CONTINUE;
  }
  GtkWidget *titlebar=gtk_window_get_titlebar(GTK_WINDOW(window));
  GtkWidget *fleet=find_widget(titlebar,"fleet-compose-button",GTK_TYPE_BUTTON);assert(fleet);
  gint64 grid_ready=g_get_monotonic_time();
  printf("FLEET_WINDOW local_load_ms=%.1f warm_grid_ms=%.1f\n",(grid_started-started)/1000.,(grid_ready-grid_started)/1000.);
  g_timeout_add(10,type_and_send,NULL);
  gtk_button_clicked(GTK_BUTTON(fleet));
  assert(send_started>=opened&&opened>=grid_ready);
  printf("FLEET_WINDOW dialog_ms=%.1f\n",(opened-grid_ready)/1000.);
  phase=3;return G_SOURCE_CONTINUE;
 }
 if(badge&&(phase==4||phase==5)){
  unsigned working=0,finished=0;
  for(unsigned i=0;i<WORKER_CAPACITY;++i){
   if(worker_tabs[i]->worker_status==WORKER_STATUS_BUSY)working++;
   if(worker_tabs[i]->worker_status==WORKER_STATUS_FINISHED)finished++;
  }
  if(phase==4){
   assert(!finished);
   if(working!=10)return G_SOURCE_CONTINUE;
   assert(strstr(gtk_label_get_text(GTK_LABEL(worker_ready_badge)),"0/12 finished · 10 working · 2 checking"));
   const char *advance="document.querySelector('#notice [data-message-author-role=user]').setAttribute('data-message-id','e9f32000-dcdf-4d0d-aca7-e4d5c56021e2');";
   for(unsigned i=2;i<=4;i+=2)wk.evaluate(worker_tabs[i]->view,advance,-1,NULL,NULL,NULL,NULL,NULL);
   phase=5;return G_SOURCE_CONTINUE;
  }
  if(working!=10||finished!=2)return G_SOURCE_CONTINUE;
  assert(strstr(gtk_label_get_text(GTK_LABEL(worker_ready_badge)),"2/12 finished · 10 working"));
  puts("PASS badge: 10 working, two fast finishes, zero old replies counted");
  passed=1;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 if(phase==4){
  unsigned timeouts=0,working=0;
  for(unsigned i=0;i<WORKER_CAPACITY;i++){
   const int status=worker_tabs[i]->worker_status;
   if(status==WORKER_STATUS_DELIVERY_TIMEOUT)timeouts++;
   if(status==WORKER_STATUS_BUSY)working++;
   assert(status!=WORKER_STATUS_FINISHED);
   assert(!g_strcmp0(wk.title(worker_tabs[i]->view),"Started"));
  }
  if(timeouts!=6||working!=6)return G_SOURCE_CONTINUE;
  assert(strstr(gtk_label_get_text(GTK_LABEL(worker_ready_badge)),"0/12 finished · 6 working · 6 errors"));
  puts("PASS mixed twelve-worker batch: six timeouts, six working, zero false completions or repeat clicks");
  passed=1;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 if(fleet_batch){if(paced)assert(fleet_batch->pace&&fleet_batch->active<=1);return G_SOURCE_CONTINUE;}
 if(shape){
  GtkWidget *receipt=by_title("Fleet check: 0 ready, 12 skipped, 0 unknown.");
  assert(receipt);
  GtkWidget *view=find_widget(receipt,NULL,GTK_TYPE_TEXT_VIEW);assert(view);
  GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
  GtkTextIter start,end;gtk_text_buffer_get_bounds(buf,&start,&end);
  char *report=gtk_text_buffer_get_text(buf,&start,&end,FALSE);
  assert(strstr(report,"editor not found (visible=1, labelled=0"));
  g_free(report);
  for(int i=0;i<WORKER_CAPACITY;++i)assert(!g_strcmp0(wk.title(worker_tabs[i]->view),"Ready")&&!worker_tabs[i]->fleet_fresh_used);
  g_signal_emit_by_name(receipt,"response",GTK_RESPONSE_CLOSE);
  puts("PASS all 12 read-only checks recorded structure without sending");
  passed=1;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 GtkWidget *receipt=by_title("Fleet: 12 send clicks, 0 skipped, 0 unknown.");
 assert(receipt);
 for(int i=0;i<WORKER_CAPACITY;++i)
  if(g_strcmp0(wk.title(worker_tabs[i]->view),"Started"))return G_SOURCE_CONTINUE;
 if(fresh)for(int i=0;i<WORKER_CAPACITY;++i)assert(worker_tabs[i]->fleet_fresh_used);
 printf("FLEET_WINDOW send_12_to_fixture_work_started_ms=%.1f bytes=%zu fresh=%d\n",(now-send_started)/1000.,strlen(prompt),fresh);
 assert(now-send_started<(paced?32:12)*G_USEC_PER_SEC);
 if(paced){
  assert(paced_clicks==12&&paced_min_gap>=650*1000);
  printf("FLEET_PACED clicks=%u min_gap_ms=%.1f peak_lanes=1\n",paced_clicks,paced_min_gap/1000.);
 }
 assert(opened-grid_started<3*G_USEC_PER_SEC);
 g_signal_emit_by_name(receipt,"response",GTK_RESPONSE_CLOSE);
 if(delivery||badge){
  /* Shorten only the sampling interval for the offline fixture. */
  if(worker_light_clock)g_source_remove(worker_light_clock);
  worker_light_clock=g_timeout_add(150,worker_lights_tick,NULL);
  phase=4;return G_SOURCE_CONTINUE;
 }
 if(fresh){
  worker_lights_cancel();
  original_uri=wk.uri;
  for(unsigned i=0;i<G_N_ELEMENTS(promoted);i++)
   g_snprintf(promoted[i],sizeof promoted[i],"https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-%012u",i+1);
  wk.uri=mixed_uri;
  worker_lights_render();
  assert(strstr(gtk_label_get_text(GTK_LABEL(worker_ready_badge)),"0/12 finished"));
  g_timeout_add(10,verify_roster,NULL);
  fleet_compose(NULL,NULL);
  wk.uri=original_uri;
  assert(!fleet_batch);
  puts("FLEET_ROSTER assigned=12 selectable=6 pending_disabled=6 extra_sends=0");
 }
 passed=1;gtk_main_quit();return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
 badge=argc==2&&!strcmp(argv[1],"--badge");
 delivery=argc==2&&!strcmp(argv[1],"--delivery");
 paced=argc==2&&!strcmp(argv[1],"--paced");
 cold=argc==2&&!strcmp(argv[1],"--cold");
 shape=argc==2&&!strcmp(argv[1],"--shape");
 fresh=shape||(argc==2&&!strcmp(argv[1],"--fresh"));
 setvbuf(stdout,NULL,_IOLBF,0);
 char *args[]={"aether-fleet-window-test","--private",NULL};
 GString *p=g_string_new("Continue the work.\n");
 for(int i=0;i<175;++i)g_string_append(p,"Keep the changes reversible and measure each improvement. Record the baseline, implement the smallest change that meets the goal, and test it before dispatch.\n");
 g_string_append(p,"End of prompt.");prompt=g_string_free(p,FALSE);
 assert(strlen(prompt)>24000&&strlen(prompt)<FLEET_MAX_BYTES);
 started=g_get_monotonic_time();g_timeout_add(20,measure,NULL);
 int result=aether_browser_main(2,args);g_free(prompt);return result?result:!passed;
}
