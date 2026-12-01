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
#endif
