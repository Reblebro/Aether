/* CI-only pacing fixture. Each WebKit view receives the same fixed-size
 * local document; no live profile, remote resources, or fleet dispatch. */
#define AETHER_VISIBILITY_FIXTURE 1
#define main aether_browser_main
#include "../browser.c"
#undef main
#include <assert.h>
#include <webkit2/webkit2.h>

static gboolean lite,accepted;
static unsigned panes=6;
static unsigned used[WORKER_CAPACITY];
static guint phase,pending,visible_count;
static gint64 start,run_started,selected_epoch_usec,selected_clock_usec,after_paint_usec;
static void tile_after_paint(GdkFrameClock *clock,gpointer data){(void)clock;(void)data;if(selected_clock_usec&&!after_paint_usec)after_paint_usec=g_get_monotonic_time();}
static char *rows[WORKER_CAPACITY];
static const char local_page[]=
 "<!doctype html><meta charset=utf-8><meta http-equiv=Content-Security-Policy content=\"default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'\">"
 "<title>Pacing fixture</title><style>body{margin:0;background:#101724;color:white}main{width:180px;height:110px;overflow:hidden;background:#263551;contain:strict;}"
 "header{width:180px;height:24px;backdrop-filter:blur(8px);animation:pulse 1.1s infinite alternate}@keyframes pulse{to{opacity:.55}}</style>"
 "<header>Worker rendering fixture</header><main></main>";

static char *eval_string(GObject *view,GAsyncResult *result){
 GError *error=NULL;
 JSCValue *value=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(view),result,&error);
 char *s=value&&!error?jsc_value_to_string(value):NULL;
 if(error)fprintf(stderr,"Grid JS: %s\n",error->message);
 if(value)g_object_unref(value);
 g_clear_error(&error);return s;
}
static void arrived(GObject *view,GAsyncResult *result,gpointer p){
 unsigned index=GPOINTER_TO_UINT(p);
 char *s=eval_string(view,result);
 if(s){g_free(rows[index]);rows[index]=s;}
 pending--;
}
static const char hidden_arm[]=
 "(()=>{self.hiddenFrames=0;self.hiddenTimers=0;const frame=()=>{self.hiddenFrames++;requestAnimationFrame(frame)};"
 "requestAnimationFrame(frame);self.hiddenTimer=setInterval(()=>self.hiddenTimers++,100);return String(document.hidden)})()";
static const char hidden_read[]=
 "(()=>{clearInterval(self.hiddenTimer);return [document.hidden,self.hiddenFrames,self.hiddenTimers].join(' ')})()";
static const char arm[]=
 "(()=>{if(self.pace)return 'armed';const box=document.querySelector('main');"
 "let points=[],prev=0,start=0,updates=0,hidden=0;const end=()=>{const x=points.sort((a,b)=>a-b);"
 "self.paceResult=[x.length,x[Math.max(0,Math.ceil(.95*x.length)-1)]||0,updates,hidden,innerWidth,innerHeight].join(' ')};"
 "const step=t=>{if(!start)start=t;if(t-start>=3500){end();return}"
 "if(prev)points.push(t-prev);prev=t;hidden|=document.hidden?1:0;"
 "const n=Math.min(115,Math.floor((t-start)/30));while(updates<n){"
 "const node=document.createElement('span');node.textContent='aether ';box.append(node);"
 "if(box.children.length>22)box.firstElementChild.remove();updates++;}"
 "requestAnimationFrame(step)};self.pace=1;if(!document.hidden)requestAnimationFrame(step);else end();return 'armed';})()";
static gboolean tick(gpointer ignored){
 (void)ignored;
 if(g_get_monotonic_time()-start>22*G_USEC_PER_SEC){fputs("Frame pacing fixture timed out\n",stderr);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(!phase){
  assert(private_mode&&engine());
  for(unsigned i=0;i<panes;i++){
   Tab *t=i?new_tab(NULL,0):active();assert(t&&wake(t));
   webkit_web_view_load_html(WEBKIT_WEB_VIEW(t->view),local_page,"http://127.0.0.1/");
  }
  phase=1;return G_SOURCE_CONTINUE;
 }
 if(phase==1){
  for(unsigned i=0;i<panes;i++){
   Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");
   if(wk.loading(t->view)||g_strcmp0(wk.title(t->view),"Pacing fixture"))return G_SOURCE_CONTINUE;
  }
  worker_toggle(NULL,NULL);
  assert(worker_grid&&live_views==panes);
  assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==WORKER_CAPACITY);
  if(lite)gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(worker_lite_button),TRUE);
  run_started=g_get_monotonic_time();phase=2;return G_SOURCE_CONTINUE;
 }
 if(phase==2){
  if(g_get_monotonic_time()-run_started<350000)return G_SOURCE_CONTINUE;
  for(unsigned i=0;i<panes;i++){
   Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");
   used[i]=gtk_widget_get_mapped(t->view);
   visible_count+=used[i];pending++;
   wk.evaluate(t->view,used[i]?arm:hidden_arm,-1,NULL,NULL,NULL,arrived,GUINT_TO_POINTER(i));
  }
  assert(visible_count==(lite?1:panes));
  GdkMonitor *monitor=gdk_display_get_primary_monitor(gdk_display_get_default());
  GdkRectangle rect={0};if(monitor)gdk_monitor_get_geometry(monitor,&rect);
  assert(rect.width>0&&rect.height>0);
  printf("FIXTURE_SCREEN width=%d height=%d\n",rect.width,rect.height);
  run_started=g_get_monotonic_time();puts("RESOURCE_WINDOW_BEGIN");phase=3;return G_SOURCE_CONTINUE;
 }
 if(pending)return G_SOURCE_CONTINUE;
 if(phase<=4&&g_get_monotonic_time()-run_started<4*G_USEC_PER_SEC)return G_SOURCE_CONTINUE;
 if(phase>=5){
  Tab *first=worker_tabs[0],*next=worker_tabs[1];
  if(phase==5){
   assert(rows[1]&&!strcmp(rows[1],"armed"));
   worker_select(first);assert(!gtk_widget_get_mapped(next->view));
   run_started=g_get_monotonic_time();phase=6;return G_SOURCE_CONTINUE;
  }
  if(phase==6){
   if(g_get_monotonic_time()-run_started<2500000)return G_SOURCE_CONTINUE;
   pending++;
   wk.evaluate(next->view,
    "(()=>{if(!document.hidden)return 'not hidden';self.resumeFrameMs=-1;"
    "const onVisibility=()=>{if(document.hidden)return;document.removeEventListener('visibilitychange',onVisibility);"
    "const visibleAt=performance.now();requestAnimationFrame(()=>{self.resumeFrameMs=performance.now()-visibleAt;self.resumeEpochMs=Date.now()})};"
    "document.addEventListener('visibilitychange',onVisibility);return 'hidden armed'})()",
    -1,NULL,NULL,NULL,arrived,GUINT_TO_POINTER(1));
   phase=7;return G_SOURCE_CONTINUE;
  }
  if(phase==7){
   assert(rows[1]&&!strcmp(rows[1],"hidden armed"));
   GdkFrameClock *frame=gtk_widget_get_frame_clock(window);assert(frame);
   g_signal_connect_after(frame,"after-paint",G_CALLBACK(tile_after_paint),NULL);
   selected_epoch_usec=g_get_real_time();selected_clock_usec=g_get_monotonic_time();
   worker_select(next);
   assert(gtk_widget_get_mapped(next->view));
   run_started=g_get_monotonic_time();phase=8;return G_SOURCE_CONTINUE;
  }
  if(phase==8){
   if(g_get_monotonic_time()-run_started<250000)return G_SOURCE_CONTINUE;
   pending++;
   wk.evaluate(next->view,
     "(()=>{const d=document.querySelector('#fixture-draft'),s=document.querySelector('#fixture-scroll');"
     "clearInterval(self.stateTimer);return [d&&d.value,s&&s.scrollTop,self.anchorY,self.backgroundTicks,document.hidden,self.resumeFrameMs,self.resumeEpochMs].join(' ')})()",
     -1,NULL,NULL,NULL,arrived,GUINT_TO_POINTER(1));
   phase=9;return G_SOURCE_CONTINUE;
  }
  unsigned timers;double pos,anchor,resume,epoch;
  char hidden[6],value[24];
  assert(rows[1]&&sscanf(rows[1],"%23s %lf %lf %u %5s %lf %lf",value,&pos,&anchor,&timers,hidden,&resume,&epoch)==7);
  fprintf(stderr,"Synthetic retention scroll_before=%.2f scroll_after=%.2f timers=%u hidden=%s\n",anchor,pos,timers,hidden);
  assert(!strcmp(value,"local-draft")&&anchor>=90&&anchor<=96&&pos==anchor&&timers>0&&!strcmp(hidden,"false")&&resume>=0&&resume<500);
  g_clear_pointer(&rows[1],g_free);
  assert(after_paint_usec>=selected_clock_usec);
  const double first_raf_from_select=epoch-selected_epoch_usec/1000.;
  printf("LITE_SWITCH_FRAME select_to_native_after_paint_ms=%.2f select_to_first_raf_ms=%.2f\n",
         (after_paint_usec-selected_clock_usec)/1000.,first_raf_from_select);
  assert(first_raf_from_select>=-2.&&first_raf_from_select<500.);
  printf("LITE_STATE draft=preserved scroll=%.2f timers=%u visible_to_first_raf_ms=%.2f\n",pos,timers,resume);
  GtkWidget *original=next->view;
  worker_exit();
  assert(next->view==original&&gtk_widget_get_visible(next->view)&&live_views==panes);
  printf("LITE_VISIBILITY loaded=%u mapped=%u document_hidden=%u slots=%d\n",
         panes,visible_count,panes-visible_count,WORKER_CAPACITY);
  accepted=TRUE;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 if(phase==3){
  for(unsigned i=0;i<panes;i++){
   Tab *t=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i)),"tab");
   assert(rows[i]&&!strcmp(rows[i],used[i]?"armed":"true"));
   pending++;
   wk.evaluate(t->view,used[i]?"String(self.paceResult||'unfinished')":hidden_read,-1,NULL,NULL,NULL,arrived,GUINT_TO_POINTER(i));
  }
  phase=4;return G_SOURCE_CONTINUE;
 }
 for(unsigned i=0;i<panes;i++){
  assert(rows[i]);
  if(!used[i]){
   unsigned frames,timers;
   assert(sscanf(rows[i],"true %u %u",&frames,&timers)==2);
   printf("HIDDEN_CALLBACKS slot=%u frames=%u interval_ticks=%u\n",i+1,frames,timers);
   g_clear_pointer(&rows[i],g_free);continue;
  }
  int frames,updates,hidden,w,h;double p95;
  if(sscanf(rows[i],"%d %lf %d %d %d %d",&frames,&p95,&updates,&hidden,&w,&h)!=6){fprintf(stderr,"Pacing sample not ready for %u: %s\n",i,rows[i]);gtk_main_quit();return G_SOURCE_REMOVE;}
  assert(frames>20&&updates>=110&&!hidden&&w>=180&&h>=110);
  printf("GRID_PACING panes=%u mode=%s slot=%u frames=%d p95_ms=%.2f updates=%d viewport=%dx%d\n",
         visible_count,software_rendering?"software":"system",i+1,frames,p95,updates,w,h);
  g_clear_pointer(&rows[i],g_free);
 }
 if(lite&&panes>1){
  Tab *first=worker_tabs[0],*next=worker_tabs[1];
  guint first_nav=first->navigation_serial,next_nav=next->navigation_serial;
  unsigned before=worker_highlight_visits;
  for(unsigned i=0;i<24;i++){
   Tab *selected=i%2?first:next;
   worker_select(selected);
   for(unsigned j=0;j<WORKER_CAPACITY;j++){
    Tab *slot=worker_tabs[j];assert(slot);
    assert(gtk_style_context_has_class(gtk_widget_get_style_context(slot->worker_select_button),"suggested-action")== (slot==selected));
    if(slot->view)assert(gtk_widget_get_mapped(slot->view)==(slot==selected));
   }
  }
  assert(worker_highlight_visits-before==48);
  assert(first->navigation_serial==first_nav&&next->navigation_serial==next_nav);
  printf("LITE_SELECTION switches=24 old_visits=%u current_visits=%u\n",24u*WORKER_CAPACITY,worker_highlight_visits-before);
  GtkWidget *original=next->view;
  guint nav=next->navigation_serial;
  worker_select(next);
  assert(next->view==original&&next->navigation_serial==nav);
  assert(gtk_widget_get_mapped(next->view)&&!gtk_widget_get_mapped(first->view));
  pending++;
  wk.evaluate(next->view,
    "(()=>{const d=document.createElement('textarea'),s=document.createElement('div'),fill=document.createElement('div');"
    "d.id='fixture-draft';d.value='local-draft';"
    "s.id='fixture-scroll';s.style.height='32px';s.style.overflow='auto';fill.style.height='300px';"
    "s.append(fill);document.body.append(d,s);s.scrollTop=93;self.anchorY=s.scrollTop;self.backgroundTicks=0;"
    "self.stateTimer=setInterval(()=>self.backgroundTicks++,100);return 'armed'})()",
    -1,NULL,NULL,NULL,arrived,GUINT_TO_POINTER(1));
  phase=5;return G_SOURCE_CONTINUE;
 }else worker_exit();
 printf("LITE_VISIBILITY loaded=%u mapped=%u document_hidden=%u slots=%d\n",
        panes,visible_count,panes-visible_count,WORKER_CAPACITY);
 accepted=TRUE;gtk_main_quit();return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
 lite=argc>1&&!strcmp(argv[1],"lite");
 if(argc>2&&!strcmp(argv[2],"one"))panes=1;
 char *args[]={"aether-grid-pacing","--private","--renderer-report","--software-rendering",NULL};
 setvbuf(stdout,NULL,_IOLBF,0);start=g_get_monotonic_time();g_timeout_add(40,tick,NULL);
 int rc=aether_browser_main(4,args);
 return rc?rc:!accepted;
}
