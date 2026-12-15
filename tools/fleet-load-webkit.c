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

enum Mode { FULL, LITE, STALL, CANCEL, PRESSURE };
enum { TARGETS=6, LOCAL_DELAY_MS=1300 };
static enum Mode mode;
static gboolean began, exited_grid, passed;
static unsigned starts, finished, peak, ticks;
static gint64 started, exited_us, tick_previous;
static gint64 heartbeat_us[1200];
static size_t heartbeats;
static gint64 exit_sync_us, before_exit_max_us, after_exit_max_us, cross_exit_gap_us;
static gboolean first_tick_after_exit;
static gint64 exit_begin_us,frame_marks[5],allocation_first[4],allocation_last[4],view_map_us;
static unsigned allocation_hits[4];
static void allocation_observed(GtkWidget *w,GtkAllocation *geometry,gpointer node){
 (void)w;(void)geometry;unsigned i=GPOINTER_TO_UINT(node);
 if(!exit_begin_us||frame_marks[4])return;
 if(!allocation_hits[i])allocation_first[i]=g_get_monotonic_time();
 allocation_last[i]=g_get_monotonic_time();allocation_hits[i]++;
}
static void view_mapped(GtkWidget *w,gpointer unused){
 (void)w;(void)unused;if(exit_begin_us&&!view_map_us)view_map_us=g_get_monotonic_time();
}
static double exit_relative(gint64 at){return at?(at-exit_begin_us)/1000.:-1.;}
static void frame_observed(GdkFrameClock *clock,gpointer phase){
 (void)clock;unsigned i=GPOINTER_TO_UINT(phase);
 if(exit_begin_us&&!frame_marks[i])frame_marks[i]=g_get_monotonic_time();
}
static double from_exit(unsigned i){return frame_marks[i]?(frame_marks[i]-exit_begin_us)/1000.:-1.;}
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
 if(tick_previous&&heartbeats<G_N_ELEMENTS(heartbeat_us)){
  gint64 gap=now-tick_previous;heartbeat_us[heartbeats++]=gap;
  if(!exited_grid)before_exit_max_us=MAX(before_exit_max_us,gap);
  else if(!first_tick_after_exit){first_tick_after_exit=TRUE;cross_exit_gap_us=gap;}
  else after_exit_max_us=MAX(after_exit_max_us,gap);
 }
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
 if(mode==CANCEL){
  if(!exited_grid&&starts==2){
   assert(fleet_resume_source);
   before_exit=targets[0]->view;
   GdkFrameClock *frame=gtk_widget_get_frame_clock(window);assert(frame);
   g_signal_connect(frame,"before-paint",G_CALLBACK(frame_observed),GUINT_TO_POINTER(0));
   g_signal_connect(frame,"update",G_CALLBACK(frame_observed),GUINT_TO_POINTER(1));
   g_signal_connect(frame,"layout",G_CALLBACK(frame_observed),GUINT_TO_POINTER(2));
   g_signal_connect(frame,"paint",G_CALLBACK(frame_observed),GUINT_TO_POINTER(3));
   g_signal_connect_after(frame,"after-paint",G_CALLBACK(frame_observed),GUINT_TO_POINTER(4));
   g_signal_connect_after(window,"size-allocate",G_CALLBACK(allocation_observed),GUINT_TO_POINTER(0));
   g_signal_connect_after(notebook,"size-allocate",G_CALLBACK(allocation_observed),GUINT_TO_POINTER(1));
   for(unsigned i=0;i<2;i++){
    g_signal_connect_after(targets[i]->view,"size-allocate",G_CALLBACK(allocation_observed),GUINT_TO_POINTER(i+2));
    g_signal_connect_after(targets[i]->view,"map",G_CALLBACK(view_mapped),NULL);
   }
   gint64 click=g_get_monotonic_time();exit_begin_us=click;
   gtk_button_clicked(GTK_BUTTON(worker_button));assert(!worker_grid&&!fleet_resume_source);
   exited_grid=TRUE;exited_us=g_get_monotonic_time();exit_sync_us=exited_us-click;
  }
  if(!exited_grid||now-exited_us<1900000||finished<2)return G_SOURCE_CONTINUE;
  assert(starts==2&&targets[0]->view==before_exit);
  printf("GTK_CANCEL_PHASE exit_sync_ms=%.3f pre_ms=%.3f cross_ms=%.3f post_ms=%.3f\n",
         exit_sync_us/1000.,before_exit_max_us/1000.,cross_exit_gap_us/1000.,after_exit_max_us/1000.);
  assert(frame_marks[0]&&frame_marks[4]&&frame_marks[0]<=frame_marks[4]);
  printf("GTK_CANCEL_FRAME before_ms=%.3f update_ms=%.3f layout_ms=%.3f paint_ms=%.3f after_ms=%.3f\n",
         from_exit(0),from_exit(1),from_exit(2),from_exit(3),from_exit(4));
  for(unsigned i=0;i<4;i++)
   printf("GTK_CANCEL_ALLOCATION node=%u count=%u first_ms=%.3f last_ms=%.3f\n",i,allocation_hits[i],
          exit_relative(allocation_first[i]),exit_relative(allocation_last[i]));
  printf("GTK_CANCEL_MAP at_ms=%.3f\n",exit_relative(view_map_us));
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
 else assert(!strcmp(argv[1],"full"));
 char *args[]={"aether-load-fixture","--private","--software-rendering",NULL};
 started=g_get_monotonic_time();g_timeout_add(20,tick,NULL);
 int rc=aether_browser_main(3,args);
 return rc?rc:!passed;
}
