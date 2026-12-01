#ifndef AETHER_THEME_POLICY_H
#define AETHER_THEME_POLICY_H
#define AETHER_THEME_INITIAL 12u
#define AETHER_THEME_MIN 60u
#define AETHER_THEME_MAX 300u
static inline unsigned aether_theme_delay(unsigned previous,int changed,int success){
 if(changed&&success)return AETHER_THEME_MIN;
 if(previous<AETHER_THEME_MIN)previous=AETHER_THEME_MIN;
 if(previous>=AETHER_THEME_MAX/2)return AETHER_THEME_MAX;
 return previous*2u;
}
#endif
