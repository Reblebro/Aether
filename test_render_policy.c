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
 assert(cases==32);
 unsigned velocity=0;
 #define CHECK(x) do{assert(x);velocity++;}while(0)
 CHECK(aether_chat_origin("https://chatgpt.com"));
 CHECK(aether_chat_origin("https://chatgpt.com/c/fixture"));
 CHECK(aether_chat_origin("https://chatgpt.com/g/g-project/c/fixture"));
 const char *bad[]={NULL,"http://chatgpt.com/c/x","https://chatgpt.com.evil/c/x","https://chatgpt.com@evil/c/x","https://chatgpt.com:443/c/x","https://example.com/https://chatgpt.com/","https://chatgpt.com\\evil","https://chatgpt.com?next=evil"};
 for(size_t i=0;i<sizeof bad/sizeof bad[0];i++)CHECK(!aether_chat_origin(bad[i]));
 const char *software[]={"llvmpipe (LLVM 20.1.0, 256 bits)","softpipe","swrast","Software Rasterizer"};
 for(size_t i=0;i<sizeof software/sizeof software[0];i++)CHECK(aether_software_gl_name(software[i]));
 const char *unknown[]={NULL,"","llvmpipeX","Mesa Intel(R) UHD Graphics","NVIDIA GeForce RTX 4060","AMD Radeon Graphics","ANGLE (Vulkan)","zink (GPU)"};
 for(size_t i=0;i<sizeof unknown/sizeof unknown[0];i++)CHECK(!aether_software_gl_name(unknown[i]));
 for(int intent=0;intent<=3;intent++)for(int media=0;media<=1;media++)for(int supported=0;supported<=1;supported++){
  int want=(intent==0||intent==2)&&!media&&supported;
  CHECK(aether_velocity_eligible((enum AetherIntent)intent,media,supported,"https://chatgpt.com/c/x",2,52,6)==want);
 }
 CHECK(!aether_velocity_eligible(AETHER_GENERAL,0,1,"https://chatgpt.com/c/x",2,54,1));
 CHECK(!aether_velocity_eligible(AETHER_GENERAL,0,1,"https://chatgpt.com/c/x",2,52,5));
 CHECK(!aether_velocity_eligible(AETHER_GENERAL,0,1,"https://chatgpt.com/c/x",3,52,6));
 CHECK(!aether_velocity_eligible(AETHER_GENERAL,0,1,"https://example.com/",2,52,6));
 for(int ordinary=0;ordinary<=1;ordinary++)for(int eligible=0;eligible<=1;eligible++)for(int gl=0;gl<=1;gl++)
  CHECK(aether_velocity_policy((enum AetherPolicy)ordinary,eligible,gl)==(ordinary||(eligible&&gl)?AETHER_SOFTWARE:AETHER_DEFAULT));
 printf("PASS %u Velocity narrow-policy checks\n",velocity);
 return 0;
}
