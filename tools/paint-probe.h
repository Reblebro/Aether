/* Diagnostic-only GTK3 frame-clock and startup attribution.
 * Included in a separately built fixture binary; no website content captured. */
#ifndef INERTIA_PAINT_PROBE
#define INERTIA_PAINT_PROBE
#include <time.h>
static gint64 pp_start,pp_frame_wall,pp_frame_cpu,pp_home_wall,pp_home_cpu;
static guint64 pp_frames,pp_layouts,pp_paints,pp_draws,pp_home_count,pp_engine_calls,pp_view_calls;
static gint64 pp_frame_wall_sum,pp_frame_cpu_sum,pp_home_wall_sum,pp_home_cpu_sum,pp_engine_wall_sum,pp_engine_cpu_sum,pp_view_wall_sum,pp_view_cpu_sum;
static guint64 pp_area_sum,pp_window_area_sum,pp_timings;
static gint64 pp_first_paint=-1;
static gint64 pp_cpu(void){struct timespec t;if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t))return -1;return (gint64)t.tv_sec*1000000+t.tv_nsec/1000;}
static void pp_accumulate(gint64 start,gint64 cpu,gint64 *wall_sum,gint64 *cpu_sum){
 *wall_sum+=g_get_monotonic_time()-start;gint64 end=pp_cpu();if(cpu>=0&&end>=cpu)*cpu_sum+=end-cpu;
}
static void pp_home_begin(void){pp_home_count++;pp_home_wall=g_get_monotonic_time();pp_home_cpu=pp_cpu();}
static void pp_home_end(void){pp_accumulate(pp_home_wall,pp_home_cpu,&pp_home_wall_sum,&pp_home_cpu_sum);}
static void pp_before(GdkFrameClock *clock,gpointer data){
 (void)data;
 pp_frame_wall=g_get_monotonic_time();pp_frame_cpu=pp_cpu();
 gint64 n=gdk_frame_clock_get_frame_counter(clock);GdkFrameTimings *t=gdk_frame_clock_get_timings(clock,n-1);
 if(t&&gdk_frame_timings_get_complete(t)&&gdk_frame_timings_get_presentation_time(t)>0)pp_timings++;
}
static void pp_layout(GdkFrameClock *clock,gpointer data){(void)clock;(void)data;pp_layouts++;}
static void pp_paint(GdkFrameClock *clock,gpointer data){(void)clock;(void)data;pp_paints++;}
static void pp_after(GdkFrameClock *clock,gpointer data){
 (void)clock;(void)data;
 if(pp_frame_wall>0){pp_frames++;pp_accumulate(pp_frame_wall,pp_frame_cpu,&pp_frame_wall_sum,&pp_frame_cpu_sum);pp_frame_wall=0;}
}
static gboolean pp_draw(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)data;double x1,y1,x2,y2;cairo_clip_extents(cr,&x1,&y1,&x2,&y2);
 gint width=gtk_widget_get_allocated_width(w),height=gtk_widget_get_allocated_height(w);
 if(width>0&&height>0){
  double cw=CLAMP(x2-x1,0,width),ch=CLAMP(y2-y1,0,height);
  pp_area_sum+=(guint64)(cw*ch);pp_window_area_sum+=(guint64)width*height;
 }
 pp_draws++;if(pp_first_paint<0)pp_first_paint=g_get_monotonic_time()-pp_start;
 return FALSE;
}
static gboolean pp_report(gpointer data){
 (void)data;
 fprintf(stderr,"INERTIA_PAINT mono_us=%" G_GINT64_FORMAT " frames=%" G_GUINT64_FORMAT " layouts=%" G_GUINT64_FORMAT " paints=%" G_GUINT64_FORMAT " draws=%" G_GUINT64_FORMAT " frame_wall_us=%" G_GINT64_FORMAT " frame_thread_cpu_us=%" G_GINT64_FORMAT " clip_bounds_area=%" G_GUINT64_FORMAT " window_area=%" G_GUINT64_FORMAT " complete_presentation_records=%" G_GUINT64_FORMAT " first_paint_us=%" G_GINT64_FORMAT " home_count=%" G_GUINT64_FORMAT " home_wall_us=%" G_GINT64_FORMAT " home_thread_cpu_us=%" G_GINT64_FORMAT " engine_calls=%" G_GUINT64_FORMAT " engine_wall_us=%" G_GINT64_FORMAT " engine_thread_cpu_us=%" G_GINT64_FORMAT " view_calls=%" G_GUINT64_FORMAT " view_wall_us=%" G_GINT64_FORMAT " view_thread_cpu_us=%" G_GINT64_FORMAT "\n",
 g_get_monotonic_time(),pp_frames,pp_layouts,pp_paints,pp_draws,pp_frame_wall_sum,pp_frame_cpu_sum,pp_area_sum,pp_window_area_sum,pp_timings,pp_first_paint,pp_home_count,pp_home_wall_sum,pp_home_cpu_sum,pp_engine_calls,pp_engine_wall_sum,pp_engine_cpu_sum,pp_view_calls,pp_view_wall_sum,pp_view_cpu_sum);
 return G_SOURCE_CONTINUE;
}
static void pp_realize(GtkWidget *w,gpointer data){
 (void)data;GdkFrameClock *clock=gtk_widget_get_frame_clock(w);if(!clock)return;
 if(g_object_get_data(G_OBJECT(clock),"inertia-probe"))return;
 g_object_set_data(G_OBJECT(clock),"inertia-probe",GINT_TO_POINTER(1));
 g_signal_connect(clock,"before-paint",G_CALLBACK(pp_before),NULL);
 g_signal_connect(clock,"layout",G_CALLBACK(pp_layout),NULL);
 g_signal_connect(clock,"paint",G_CALLBACK(pp_paint),NULL);
 g_signal_connect_after(clock,"after-paint",G_CALLBACK(pp_after),NULL);
}
static void pp_install(GtkWidget *w){
 g_signal_connect(w,"realize",G_CALLBACK(pp_realize),NULL);
 g_signal_connect(w,"draw",G_CALLBACK(pp_draw),NULL);
 g_timeout_add_seconds(1,pp_report,NULL);
}
#endif
