#include "render_policy.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 unsigned cases=0;
 for(int intent=0;intent<=2;intent++)for(int calibrated=0;calibrated<=1;calibrated++)for(int media=0;media<=1;media++)for(int supported=0;supported<=1;supported++){
   enum AetherPolicy expected=supported&&(intent==1||(intent==2&&calibrated&&!media))?AETHER_SOFTWARE:AETHER_DEFAULT;
   assert(aether_policy((enum AetherIntent)intent,calibrated,media,supported)==expected);cases++;
 }
 puts("PASS 24 rendering policy combinations: general/default, explicit text, calibrated auto text, media and unsupported fallback");
 return cases==24?0:1;
}
