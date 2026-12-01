/* Isolated fixture tracer, not part of the product or auto-update bundle.
 * Observe actual source-pad buffers; never map pixels or print URLs, pathnames,
 * packet content, pointer addresses or arbitrary element metadata. */
#define _POSIX_C_SOURCE 200809L
#include <gst/gst.h>
#include <gst/base/gstbasetransform.h>
#include <time.h>
#include <gst/video/gstvideodecoder.h>
#include <gst/audio/gstaudiodecoder.h>
#include <gst/allocators/gstdmabuf.h>
#include <gst/gl/gstglmemory.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
typedef struct {GstTracer parent;} InertiaTracer;
typedef struct {GstTracerClass parent;} InertiaTracerClass;
G_DEFINE_TYPE(InertiaTracer,inertia_tracer,GST_TYPE_TRACER)
typedef struct {guint count;gboolean sampled;gchar factory[80],role[20],format[24],caps_memory[24],memory[24];gint width,height;guint64 pts;} Receipt;
static GQuark receipt_key;
static gboolean token(const gchar *s){
 if(!s||!*s||strlen(s)>75)return FALSE;
 for(;*s;s++)if(!g_ascii_isalnum(*s)&&*s!='_'&&*s!='-'&&*s!=':')return FALSE;
 return TRUE;
}
static const gchar *caps_kind(const GstCapsFeatures *f){
 if(!f||gst_caps_features_is_any(f))return "unknown";
 if(gst_caps_features_contains(f,"memory:DMABuf"))return "DMABuf";
 if(gst_caps_features_contains(f,"memory:GLMemory"))return "GLMemory";
 if(gst_caps_features_contains(f,"memory:SystemMemory"))return "SystemMemory";
 return "other";
}
static const gchar *buffer_kind(GstBuffer *b){
 guint n=gst_buffer_n_memory(b);const gchar *kind=NULL;
 for(guint i=0;i<n;i++){
  GstMemory *m=gst_buffer_peek_memory(b,i);
  const gchar *v=gst_is_dmabuf_memory(m)?"DMABuf":gst_is_gl_memory(m)?"GLMemory":gst_memory_is_type(m,"SystemMemory")?"SystemMemory":"other";
  if(kind&&strcmp(kind,v))return "mixed";
  kind=v;
 }
 return kind?kind:"unknown";
}
static void push_pre(GObject *self,GstClockTime ts,GstPad *pad,GstBuffer *buffer){
 (void)self;(void)ts;
 /* GstPad push is serialized by the stream lock. Per-pad state has pad lifetime;
  * inspect only selected source stages at bounded sample ordinals. */
 Receipt *r=g_object_get_qdata(G_OBJECT(pad),receipt_key);
 if(!r){
  GstElement *el=gst_pad_get_parent_element(pad);if(!el)return;
  GstElementFactory *fac=gst_element_get_factory(el);
  const gchar *name=fac?gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(fac)):NULL;
  const gchar *role=GST_IS_VIDEO_DECODER(el)?"video-decoder":GST_IS_AUDIO_DECODER(el)?"audio-decoder":NULL;
  if(!role&&name&&(!strcmp(name,"glupload")||!strcmp(name,"glcolorconvert")||!strcmp(name,"videoconvert")||!strcmp(name,"videoscale")||!strcmp(name,"vapostproc")))role="conversion";
  if(!role||!token(name)){gst_object_unref(el);return;}
  r=g_new0(Receipt,1);g_strlcpy(r->factory,name,sizeof r->factory);g_strlcpy(r->role,role,sizeof r->role);
  g_object_set_qdata_full(G_OBJECT(pad),receipt_key,r,g_free);gst_object_unref(el);
 }
 r->sampled=FALSE;r->count++;
 if(r->count!=1&&r->count!=30&&r->count!=120&&r->count!=300&&r->count!=900&&r->count!=1800)return;
 if(!gst_pad_is_linked(pad))return;
 GstCaps *caps=gst_pad_get_current_caps(pad);
 if(!caps||!gst_caps_is_fixed(caps)){if(caps)gst_caps_unref(caps);return;}
 const GstStructure *s=gst_caps_get_structure(caps,0);
 const gchar *name=gst_structure_get_name(s);
 if(strcmp(name,"video/x-raw")&&strcmp(name,"audio/x-raw")){gst_caps_unref(caps);return;}
 const gchar *format=gst_structure_get_string(s,"format");
 r->width=r->height=0;gst_structure_get_int(s,"width",&r->width);gst_structure_get_int(s,"height",&r->height);
 g_strlcpy(r->format,token(format)?format:"unknown",sizeof r->format);
 g_strlcpy(r->caps_memory,caps_kind(gst_caps_get_features(caps,0)),sizeof r->caps_memory);
 g_strlcpy(r->memory,buffer_kind(buffer),sizeof r->memory);
 r->pts=GST_BUFFER_PTS(buffer);r->sampled=TRUE;gst_caps_unref(caps);
}
static void push_post(GObject *self,GstClockTime ts,GstPad *pad,GstFlowReturn flow){
 (void)self;(void)ts;
 Receipt *r=g_object_get_qdata(G_OBJECT(pad),receipt_key);
 if(!r||!r->sampled)return;
 r->sampled=FALSE;
 if(flow!=GST_FLOW_OK)return;
 fprintf(stderr,"INERTIA_FLOW pid=%ld factory=%s role=%s ordinal=%u format=%s width=%d height=%d caps=%s memory=%s pts=%" G_GUINT64_FORMAT "\n",(long)getpid(),r->factory,r->role,r->count,r->format,r->width,r->height,r->caps_memory,r->memory,r->pts);
}
/* Chain intervals are same-thread CPU only. Subtract nested chain CPU;
 * never interpret this as decoder worker, GL thread, or whole-process CPU. */
typedef struct {gchar name[80];guint64 calls,cpu_ns,wall_ns;gint pass;guint id;} Stage;
typedef struct {GstPad *pad;guint64 cpu,wall,nested;Stage *stage;} Chain;
typedef struct {guint depth;gboolean invalid;Chain stack[96];} ChainStack;
static GPrivate chains=G_PRIVATE_INIT(g_free);
static GQuark stage_key;
static gint stage_serial=0;
static guint64 thread_ns(void){struct timespec t;if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t))return 0;return (guint64)t.tv_sec*1000000000u+t.tv_nsec;}
static Stage *stage_for(GstPad *pad){
 gpointer saved=g_object_get_qdata(G_OBJECT(pad),stage_key);
 if(saved)return saved==GINT_TO_POINTER(1)?NULL:saved;
 GstElement *el=gst_pad_get_parent_element(pad);if(!el)return NULL;
 GstElementFactory *factory=gst_element_get_factory(el);
 const gchar *name=factory?gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(factory)):NULL;
 Stage *s=NULL;
 if(token(name)&&(GST_IS_VIDEO_DECODER(el)||GST_IS_AUDIO_DECODER(el)||!strcmp(name,"videoconvert")||!strcmp(name,"videoscale")||!strcmp(name,"glupload")||!strcmp(name,"glcolorconvert")||!strcmp(name,"webkitglvideosink")||!strcmp(name,"appsink")||!strcmp(name,"vapostproc"))){
  s=g_new0(Stage,1);g_strlcpy(s->name,name,sizeof s->name);
  s->id=(guint)g_atomic_int_add(&stage_serial,1)+1;
  s->pass=GST_IS_BASE_TRANSFORM(el)?!!gst_base_transform_is_passthrough(GST_BASE_TRANSFORM(el)):-1;
  g_object_set_qdata_full(G_OBJECT(pad),stage_key,s,g_free);
 }else g_object_set_qdata(G_OBJECT(pad),stage_key,GINT_TO_POINTER(1));
 gst_object_unref(el);return s;
}
static void chain_pre(GObject *self,GstClockTime ts,GstPad *pad,GstBuffer *buffer){
 (void)self;(void)buffer;
 ChainStack *s=g_private_get(&chains);if(!s){s=g_new0(ChainStack,1);g_private_set(&chains,s);}
 if(s->depth>=G_N_ELEMENTS(s->stack)){s->invalid=TRUE;s->depth++;return;}
 Stage *stage=stage_for(pad);s->stack[s->depth++]=(Chain){pad,thread_ns(),ts,0,stage};
}
static void chain_post(GObject *self,GstClockTime ts,GstPad *pad,GstFlowReturn flow){
 (void)self;ChainStack *s=g_private_get(&chains);if(!s||!s->depth)return;
 guint64 now=thread_ns();s->depth--;
 if(s->invalid){if(!s->depth)s->invalid=FALSE;return;}
 Chain c=s->stack[s->depth];
 if(c.pad!=pad||!c.cpu||now<c.cpu||ts<c.wall){s->invalid=TRUE;if(!s->depth)s->invalid=FALSE;return;}
 guint64 used=now-c.cpu;
 if(s->depth)s->stack[s->depth-1].nested+=used;
 if(!c.stage||flow!=GST_FLOW_OK||used<c.nested)return;
 Stage *t=c.stage;t->calls++;t->cpu_ns+=used-c.nested;t->wall_ns+=ts-c.wall;
 if(t->calls==30||t->calls==300||t->calls==900||t->calls==1800){
  GstElement *el=gst_pad_get_parent_element(pad);
  gint pass=el&&GST_IS_BASE_TRANSFORM(el)?!!gst_base_transform_is_passthrough(GST_BASE_TRANSFORM(el)):-1;
  if(el)gst_object_unref(el);
  fprintf(stderr,"INERTIA_STAGE pid=%ld id=%u factory=%s calls=%" G_GUINT64_FORMAT " exclusive_thread_cpu_ns=%" G_GUINT64_FORMAT " inclusive_wall_ns=%" G_GUINT64_FORMAT " passthrough=%d\n",(long)getpid(),t->id,t->name,t->calls,t->cpu_ns,t->wall_ns,pass);
 }
}
static void inertia_tracer_class_init(InertiaTracerClass *klass){(void)klass;}
static void inertia_tracer_init(InertiaTracer *self){
 receipt_key=g_quark_from_static_string("inertia-observed-pad-v1");
 stage_key=g_quark_from_static_string("inertia-observed-chain-v1");
 gst_tracing_register_hook(GST_TRACER(self),"pad-chain-pre",G_CALLBACK(chain_pre));
 gst_tracing_register_hook(GST_TRACER(self),"pad-chain-post",G_CALLBACK(chain_post));
 gst_tracing_register_hook(GST_TRACER(self),"pad-push-pre",G_CALLBACK(push_pre));
 gst_tracing_register_hook(GST_TRACER(self),"pad-push-post",G_CALLBACK(push_post));
}
static gboolean plugin_init(GstPlugin *plugin){return gst_tracer_register(plugin,"inertiapath",inertia_tracer_get_type());}
#ifndef PACKAGE
#define PACKAGE "aether-inertia-fixture"
#endif
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,GST_VERSION_MINOR,inertia,"Fixture-only flow evidence",plugin_init,"1.0","LGPL","Aether fixture diagnostics","https://github.com/Reblebro/Aether")
