#ifndef AETHER_RENDER_POLICY_H
#define AETHER_RENDER_POLICY_H
/* Compositing only; decoder capability and page lifecycle are independent. */
enum AetherIntent { AETHER_GENERAL=0, AETHER_EXPLICIT_TEXT=1, AETHER_AUTO_TEXT=2, AETHER_MEDIA=3 };
enum AetherPolicy { AETHER_DEFAULT=0, AETHER_SOFTWARE=1 };
/* Saved new-tab mode applies to new blank/startup tabs. URL-only restore
 * has no saved intent, so keep its original general fallback. Single-tab
 * diagnostics must not inherit the new-tab preference. Explicit CLI wins. */
static inline enum AetherIntent aether_new_tab_intent(int mode,int force_software,int diagnostic,int saved_url){
 if(force_software)return AETHER_EXPLICIT_TEXT;
 if(diagnostic||saved_url)return AETHER_GENERAL;
 switch(mode){case 1:return AETHER_EXPLICIT_TEXT;case 2:return AETHER_AUTO_TEXT;case 3:return AETHER_MEDIA;default:return AETHER_GENERAL;}
}
static inline enum AetherPolicy aether_policy(enum AetherIntent intent,int calibrated,int media_observed,int supported){
 if(!supported)return AETHER_DEFAULT;
 if(intent==AETHER_EXPLICIT_TEXT)return AETHER_SOFTWARE;
 if(intent==AETHER_AUTO_TEXT&&calibrated&&!media_observed)return AETHER_SOFTWARE;
 return AETHER_DEFAULT;
}
#endif
