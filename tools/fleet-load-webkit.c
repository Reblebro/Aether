#define _POSIX_C_SOURCE 200809L
/* This binary never requests a remote URL. The normal 'Load chats' path
 * creates WebKit views, then the test hook takes them to synthetic HTML. */
#include "../fleet_load_gate.h"
static int fixture_system_mem_low(void);
#define fleet_system_mem_low fixture_system_mem_low
#define main aether_browser_main
#include "../browser.c"
#undef main
#undef fleet_system_mem_low
#include <assert.h>
#include <webkit2/webkit2.h>

enum Mode { FULL, LITE, STALL, CANCEL, PRESSURE, REENTER };
enum { TARGETS=6, LOCAL_DELAY_MS=1300 };
static enum Mode mode;
static gboolean began, exited_grid, passed;
static unsigned starts, finished, peak, ticks;
static gint64 started, exited_us, tick_previous;
static gint64 heartbeat_us[1200];
static size_t heartbeats;
static int gap_cmp(const void *a,const void *b){
 gint64 x=*(const gint64 *)a,y=*(const gint64 *)b;
 return (x>y)-(x<y);
}
static Tab *targets[TARGETS];
static GtkWidget *before_exit;
static int fixture_system_mem_low(void){return mode==PRESSURE&&starts>=2;}
static const char html[]=
 "<!doctype html><meta charset=utf-8><meta http-equiv=Content-Security-Policy "
 "content=\"default-src 'none'\"><title>Local Fleet load</title><main>Offline fixture</main>";

static void observed_finish(WebKitWebView *v,WebKitLoadEvent event,gpointer unused){
 (void)unused;
 if(event!=WEBKIT_LOAD_FINISHED)return;
 assert(!g_object_get_data(G_OBJECT(v),"fixture-done"));
 g_object_set_data(G_OBJECT(v),"fixture-done",GINT_TO_POINTER(1));
 finished++;
 assert(finished<=starts);
}
static gboolean local_finish(gpointer view){
 webkit_web_view_load_html(WEBKIT_WEB_VIEW(view),html,NULL);
 return G_SOURCE_REMOVE;
}
static void delayed_local_load(void *view,const char *url){
 char id[37];
 assert(fleet_chat_id(url,id)&&starts<TARGETS);
 starts++;
 if(starts-finished>peak)peak=starts-finished;
 g_signal_connect(view,"load-changed",G_CALLBACK(observed_finish),NULL);
 if(mode!=STALL)
  g_timeout_add_full(G_PRIORITY_DEFAULT,LOCAL_DELAY_MS,local_finish,
                     g_object_ref(view),g_object_unref);
}
static gboolean tick(gpointer unused){
 (void)unused;
 ticks++;
 gint64 now=g_get_monotonic_time(),elapsed=(now-started)/1000;
 if(tick_previous&&heartbeats<G_N_ELEMENTS(heartbeat_us))heartbeat_us[heartbeats++]=now-tick_previous;
 tick_previous=now;
 if(elapsed>22000){fprintf(stderr,"Local load fixture timed out: starts=%u finishes=%u\n",starts,finished);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(!began){
  began=TRUE;assert(private_mode&&engine()&&!live_views&&!worker_grid);
  browser_prefs[P_AUTO_RESUME]=0;
  browser_prefs[P_LIVE_LIMIT]=0;
  wk.load=delayed_local_load;
  for(unsigned i=0;i<TARGETS;i++){
   char url[96];
   g_snprintf(url,sizeof url,"https://chatgpt.com/c/bbbbcccc-dddd-4aaa-8bbb-%012u",i+1);
   targets[i]=new_tab(url,0);assert(targets[i]&&targets[i]->dormant&&!targets[i]->view);
  }
  gtk_button_clicked(GTK_BUTTON(worker_button));assert(worker_grid&&fleet_resume_button);
  if(mode!=FULL)gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_lite_button),TRUE);
  gtk_button_clicked(GTK_BUTTON(fleet_resume_button));assert(fleet_resume_source);
  tick_previous=g_get_monotonic_time();
  return G_SOURCE_CONTINUE;
 }
 if(mode==REENTER&&!exited_grid&&starts==2){
  assert(fleet_resume_source);
  before_exit=targets[0]->view;
  gtk_button_clicked(GTK_BUTTON(worker_button));assert(!worker_grid&&!fleet_resume_source);
  gtk_button_clicked(GTK_BUTTON(worker_button));assert(worker_grid&&worker_lite&&targets[0]->view==before_exit);
  gtk_button_clicked(GTK_BUTTON(fleet_resume_button));assert(fleet_resume_source);
  exited_grid=TRUE;
 }
 if(mode==CANCEL){
  if(!exited_grid&&starts==2){
   assert(fleet_resume_source);
   before_exit=targets[0]->view;
   gtk_button_clicked(GTK_BUTTON(worker_button));assert(!worker_grid&&!fleet_resume_source);
   exited_grid=TRUE;exited_us=now;
  }
  if(!exited_grid||now-exited_us<1900000||finished<2)return G_SOURCE_CONTINUE;
  assert(starts==2&&targets[0]->view==before_exit);
 }else if(mode==PRESSURE){
  if(fleet_resume_source||finished<2)return G_SOURCE_CONTINUE;
  assert(starts==2&&finished==2&&live_views==2&&elapsed<15000);
 }else if(mode==STALL){
  if(fleet_resume_source)return G_SOURCE_CONTINUE;
  assert(starts==2&&finished==0&&elapsed>=15000);
  assert(targets[0]->view&&targets[1]->view&&live_views==2);
 }else{
  if(fleet_resume_source||finished<TARGETS)return G_SOURCE_CONTINUE;
  assert(starts==TARGETS&&live_views==TARGETS);
  if(mode==REENTER)printf("REENTER_LOADS starts=%u finishes=%u peak=%u original_view_preserved=%d\n",starts,finished,peak,targets[0]->view==before_exit);
  assert(peak==(mode==FULL?TARGETS:2));
 }
 for(unsigned i=starts;i<TARGETS;i++)assert(!targets[i]->view&&targets[i]->dormant);
 assert(ticks>=20&&heartbeats>=19);
 qsort(heartbeat_us,heartbeats,sizeof heartbeat_us[0],gap_cmp);
 unsigned over50=0;
 for(size_t i=0;i<heartbeats;i++)over50+=heartbeat_us[i]>50000;
 printf("GTK_HEARTBEAT mode=%d samples=%zu p95_ms=%.3f max_ms=%.3f over50=%u\n",mode,heartbeats,
        heartbeat_us[(heartbeats*95+99)/100-1]/1000.,heartbeat_us[heartbeats-1]/1000.,over50);
 printf("LOAD_FIXTURE mode=%d starts=%u finished=%u peak=%u ticks=%u elapsed_ms=%ld\n",
        mode,starts,finished,peak,ticks,(long)elapsed);
 passed=TRUE;gtk_main_quit();return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
 assert(argc==2);
 if(!strcmp(argv[1],"lite"))mode=LITE;
 else if(!strcmp(argv[1],"stall"))mode=STALL;
 else if(!strcmp(argv[1],"cancel"))mode=CANCEL;
 else if(!strcmp(argv[1],"pressure"))mode=PRESSURE;
 else if(!strcmp(argv[1],"reenter"))mode=REENTER;
 else assert(!strcmp(argv[1],"full"));
 char *args[]={"aether-load-fixture","--private","--software-rendering",NULL};
 started=g_get_monotonic_time();g_timeout_add(20,tick,NULL);
 int rc=aether_browser_main(3,args);
 return rc?rc:!passed;
}
