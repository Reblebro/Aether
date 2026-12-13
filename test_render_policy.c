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
 const char *allowed[]={"https://chatgpt.com","https://chatgpt.com/","HTTPS://CHATGPT.COM/c/example","https://chatgpt.com?x=1"};
 const char *denied[]={"","http://chatgpt.com","https://chatgpt.com.evil.example/","https://chatgpt.com@evil.example/","https://example.com/chatgpt.com","https://chatgpt.com:444/","https://chatgpt.co"};
 for(unsigned i=0;i<sizeof allowed/sizeof allowed[0];i++)assert(aether_chatgpt_url(allowed[i]));
 for(unsigned i=0;i<sizeof denied/sizeof denied[0];i++)assert(!aether_chatgpt_url(denied[i]));
 assert(!aether_chatgpt_url(NULL));
 for(int intent=0;intent<=3;intent++)for(int enabled=0;enabled<=1;enabled++)for(int global=0;global<=2;global++)for(int baseline=0;baseline<=1;baseline++)for(int supported=0;supported<=1;supported++){
  int expected=intent==AETHER_GENERAL&&enabled&&!global&&!baseline&&supported;
  assert(aether_site_software((enum AetherIntent)intent,enabled,global,baseline,supported,"https://chatgpt.com/")==expected);
  assert(!aether_site_software((enum AetherIntent)intent,enabled,global,baseline,supported,"https://example.com/"));
 }
 puts("PASS ChatGPT-only compositor policy, origin boundaries and override precedence");
 return cases==32?0:1;
}
