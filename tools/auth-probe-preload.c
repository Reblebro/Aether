/* Test-only read-only page diagnostics for an exact unmodified Aether binary.
 * Never linked or installed with the product. Fresh disposable profiles only. */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef gulong (*Connect)(gpointer,const gchar*,GCallback,gpointer,GClosureNotify,GConnectFlags);
static void *engine;
static void (*evaluate)(void*,const char*,gssize,const char*,const char*,GCancellable*,GAsyncReadyCallback,gpointer);
static void *(*finish)(void*,GAsyncResult*,GError**);
static char *(*value_string)(void*);
static void *(*main_resource)(void*);
static void (*resource_data)(void*,GCancellable*,GAsyncReadyCallback,gpointer);
static unsigned char *(*resource_finish)(void*,GAsyncResult*,gsize*,GError**);
static const char *script = "JSON.stringify({origin:location.origin,path:location.pathname,title:document.title,ready:document.readyState,userAgent:navigator.userAgent,secure:isSecureContext,publicKeyCredential:typeof PublicKeyCredential,passwordInputs:document.querySelectorAll('input[type=password]').length,googleControls:[...document.querySelectorAll('button,a,input[type=submit]')].filter(e=>/google/i.test(e.innerText||e.value||e.getAttribute('aria-label')||'')).map(e=>(e.innerText||e.value||e.getAttribute('aria-label')||'').slice(0,100)),fragments:[...document.querySelectorAll('include-fragment')].map(e=>e.src?new URL(e.src,location.href).pathname:''),sameOriginResources:performance.getEntriesByType('resource').filter(e=>new URL(e.name,location.href).origin===location.origin).map(e=>new URL(e.name,location.href).pathname),googleAncestors:[...document.querySelectorAll('button,a')].filter(e=>/google/i.test(e.innerText||'')).map(e=>{const a=[];for(let i=0;e&&i<5;i++,e=e.parentElement)a.push(e.tagName.toLowerCase());return a}),authAssets:performance.getEntriesByType('resource').filter(e=>/webauthn|82517/.test(e.name)).map(e=>e.name),bodyText:document.body.innerText.slice(0,900)})";
static void result(GObject *view,GAsyncResult *res,gpointer prefix){
 GError *error=NULL;void *value=finish(view,res,&error);
 if(value){char *text=value_string(value);if(text){fprintf(stdout,"%s %s\n",prefix?(const char*)prefix:"AETHER_AUTH_PROBE",text);fflush(stdout);g_free(text);}g_object_unref(value);}
 else {fprintf(stderr,"AETHER_AUTH_PROBE_ERROR %s\n",error?error->message:"no value");g_clear_error(&error);}
}
static void source_result(GObject *resource,GAsyncResult *res,gpointer view){
 GError *error=NULL;gsize size=0;unsigned char *bytes=resource_finish(resource,res,&size,&error);
 if(bytes){char *encoded=g_base64_encode(bytes,size);char *code=g_strdup_printf("JSON.stringify((()=>{const d=new DOMParser().parseFromString(new TextDecoder().decode(Uint8Array.from(atob('%s'),c=>c.charCodeAt(0))),'text/html');return {bytes:%zu,googleControls:[...d.querySelectorAll('button,a,input[type=submit]')].filter(e=>/google/i.test(e.textContent||e.value||e.getAttribute('aria-label')||'')).map(e=>(e.textContent||e.value||'').trim()),scripts:[...d.scripts].map(e=>e.src).filter(Boolean)}})())",encoded,(size_t)size);evaluate(view,code,-1,NULL,NULL,NULL,result,"AETHER_AUTH_SOURCE");g_free(code);g_free(encoded);g_free(bytes);}
 g_clear_error(&error);g_object_unref(view);
}
static gboolean collect(gpointer view){
 if(main_resource&&resource_data&&resource_finish){void *resource=main_resource(view);if(resource)resource_data(resource,NULL,source_result,g_object_ref(view));}
 evaluate(view,script,-1,NULL,NULL,NULL,result,NULL);g_object_unref(view);return G_SOURCE_REMOVE;
}
static void changed(void *view,int event,gpointer unused){
 (void)unused;if(event==3)g_timeout_add(2500,collect,g_object_ref(view));
}
gulong g_signal_connect_data(gpointer instance,const gchar *signal,GCallback handler,gpointer data,GClosureNotify destroy,GConnectFlags flags){
 static Connect original;
 if(!original)*(void**)(&original)=dlsym(RTLD_NEXT,"g_signal_connect_data");
 if(!original)abort();
 gulong ident=original(instance,signal,handler,data,destroy,flags);
 if(getenv("AETHER_AUTH_PROBE")&&signal&&!strcmp(signal,"load-changed")&&instance&&
    !strcmp(G_OBJECT_TYPE_NAME(instance),"WebKitWebView")&&!g_object_get_data(instance,"aether-auth-probe-connected")){
  engine=dlopen("libwebkit2gtk-4.1.so.0",RTLD_NOW|RTLD_LOCAL);
  *(void**)(&evaluate)=dlsym(engine,"webkit_web_view_evaluate_javascript");
  *(void**)(&finish)=dlsym(engine,"webkit_web_view_evaluate_javascript_finish");
  *(void**)(&value_string)=dlsym(engine,"jsc_value_to_string");
  *(void**)(&main_resource)=dlsym(engine,"webkit_web_view_get_main_resource");
  *(void**)(&resource_data)=dlsym(engine,"webkit_web_resource_get_data");
  *(void**)(&resource_finish)=dlsym(engine,"webkit_web_resource_get_data_finish");
  void *(*settings)(void*)=NULL;*(void**)(&settings)=dlsym(engine,"webkit_web_view_get_settings");
  if(settings)g_object_set(G_OBJECT(settings(instance)),"enable-write-console-messages-to-stdout",TRUE,NULL);
  if(evaluate&&finish&&value_string){g_object_set_data(instance,"aether-auth-probe-connected",GINT_TO_POINTER(1));original(instance,"load-changed",G_CALLBACK(changed),NULL,NULL,0);}
 }
 return ident;
}
