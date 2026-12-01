/* Isolated fixture tracer, not part of the product or auto-update bundle.
 * Observe actual source-pad buffers; never map pixels or print URLs, pathnames,
 * packet content, pointer addresses or arbitrary element metadata. */
#include <gst/gst.h>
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
static void inertia_tracer_class_init(InertiaTracerClass *klass){(void)klass;}
static void inertia_tracer_init(InertiaTracer *self){
 receipt_key=g_quark_from_static_string("inertia-observed-pad-v1");
 gst_tracing_register_hook(GST_TRACER(self),"pad-push-pre",G_CALLBACK(push_pre));
 gst_tracing_register_hook(GST_TRACER(self),"pad-push-post",G_CALLBACK(push_post));
}
static gboolean plugin_init(GstPlugin *plugin){return gst_tracer_register(plugin,"inertiapath",inertia_tracer_get_type());}
#ifndef PACKAGE
#define PACKAGE "aether-inertia-fixture"
#endif
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,GST_VERSION_MINOR,inertia,"Fixture-only flow evidence",plugin_init,"1.0","LGPL","Aether fixture diagnostics","https://github.com/Reblebro/Aether")
