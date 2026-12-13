#ifndef AETHER_RENDER_POLICY_H
#define AETHER_RENDER_POLICY_H
/* Compositing only; decoder capability and page lifecycle are independent. */
enum AetherIntent { AETHER_GENERAL=0, AETHER_EXPLICIT_TEXT=1, AETHER_AUTO_TEXT=2, AETHER_MEDIA=3 };
enum AetherPolicy { AETHER_DEFAULT=0, AETHER_SOFTWARE=1 };
static inline enum AetherPolicy aether_policy(enum AetherIntent intent,int calibrated,int media_observed,int supported){
 if(!supported)return AETHER_DEFAULT;
 if(intent==AETHER_EXPLICIT_TEXT)return AETHER_SOFTWARE;
 if(intent==AETHER_AUTO_TEXT&&calibrated&&!media_observed)return AETHER_SOFTWARE;
 return AETHER_DEFAULT;
}
/* Exact HTTPS authority only. Never match lookalike subdomains, userinfo,
 * unrelated paths, or alternate ports. ASCII fold for scheme/host. */
static inline int aether_chatgpt_url(const char *url){
 const char target[]="https://chatgpt.com";
 if(!url)return 0;
 for(unsigned i=0;i<sizeof target-1;i++){
  unsigned char c=(unsigned char)url[i];
  if(c>='A'&&c<='Z')c=(unsigned char)(c-'A'+'a');
  if(c!=(unsigned char)target[i])return 0;
 }
 const char *end=url+sizeof target-1;
 return *end==0||*end=='/'||*end=='?'||*end=='#';
}
/* Site preference is subordinate to explicit tab intent and a deliberate
 * global compositor selection. Diagnostic baseline bypasses site policy. */
static inline int aether_site_software(enum AetherIntent intent,int enabled,int global_mode,int baseline,int supported,const char *url){
 return intent==AETHER_GENERAL&&enabled&&global_mode==0&&!baseline&&supported&&aether_chatgpt_url(url);
}
#endif
