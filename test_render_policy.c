#include "render_policy.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 unsigned cases=0;
 for(int intent=0;intent<=3;intent++)for(int calibrated=0;calibrated<=1;calibrated++)for(int media=0;media<=1;media++)for(int supported=0;supported<=1;supported++){
   enum AetherPolicy expected=supported&&(intent==1||(intent==2&&calibrated&&!media))?AETHER_SOFTWARE:AETHER_DEFAULT;
   assert(aether_policy((enum AetherIntent)intent,calibrated,media,supported)==expected);cases++;
 }
 puts("PASS 32 rendering policy combinations: general/default, explicit text, calibrated auto text, media and unsupported fallback");
 unsigned starts=0;
 for(int mode=-1;mode<=4;mode++)for(int force=0;force<=1;force++)for(int diag=0;diag<=1;diag++)for(int saved=0;saved<=1;saved++){
   enum AetherIntent expected=force?AETHER_EXPLICIT_TEXT:(diag||saved||mode<0||mode>3)?AETHER_GENERAL:(enum AetherIntent)mode;
   assert(aether_new_tab_intent(mode,force,diag,saved)==expected);starts++;
 }
 puts("PASS 48 new-tab intent combinations: startup, diagnostic isolation, URL-only restore and CLI precedence");
 return cases==32&&starts==48?0:1;
}
