#ifndef AETHER_RENDER_POLICY_H
#define AETHER_RENDER_POLICY_H
#include <string.h>
/* Compositing only; decoder capability and page lifecycle are independent. */
enum AetherIntent { AETHER_GENERAL=0, AETHER_EXPLICIT_TEXT=1, AETHER_AUTO_TEXT=2, AETHER_MEDIA=3 };
enum AetherPolicy { AETHER_DEFAULT=0, AETHER_SOFTWARE=1 };
static inline enum AetherPolicy aether_policy(enum AetherIntent intent,int calibrated,int media_observed,int supported){
 if(!supported)return AETHER_DEFAULT;
 if(intent==AETHER_EXPLICIT_TEXT)return AETHER_SOFTWARE;
 if(intent==AETHER_AUTO_TEXT&&calibrated&&!media_observed)return AETHER_SOFTWARE;
 return AETHER_DEFAULT;
}
/* Narrow Velocity fallback: only the exact measured WebKit runtime, a
 * confirmed software GL renderer and a fresh general/auto ChatGPT view.
 * Unknown hardware, other sites, explicit media and existing media stay
 * on their ordinary policy. Never modify a running document. */
static inline int aether_chat_origin(const char *url){
 const char prefix[]="https://chatgpt.com";
 if(!url||strncmp(url,prefix,sizeof prefix-1))return 0;
 char next=url[sizeof prefix-1];return next==0||next=='/';
}
static inline int aether_software_gl_name(const char *name){
 const char *known[]={"llvmpipe","softpipe","swrast","Software Rasterizer"};
 if(!name)return 0;
 for(size_t i=0;i<sizeof known/sizeof known[0];i++){
  size_t n=strlen(known[i]);
  if(!strncmp(name,known[i],n)&&(name[n]==0||name[n]==' '||name[n]=='('))return 1;
 }
 return 0;
}
static inline int aether_velocity_eligible(enum AetherIntent intent,int media_observed,int supported,const char *url,unsigned major,unsigned minor,unsigned micro){
 return supported&&!media_observed&&(intent==AETHER_GENERAL||intent==AETHER_AUTO_TEXT)&&major==2&&minor==52&&micro==6&&aether_chat_origin(url);
}
static inline enum AetherPolicy aether_velocity_policy(enum AetherPolicy ordinary,int eligible,int software_gl){
 return ordinary==AETHER_SOFTWARE||(eligible&&software_gl)?AETHER_SOFTWARE:AETHER_DEFAULT;
}
#endif
