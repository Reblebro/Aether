#include "fleet_dispatch.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
 if(argc==2){
  const char *format=strcmp(argv[1],"stage")?FLEET_CLICK_SCRIPT:FLEET_STAGE_SCRIPT;
  printf(format,"aHR0cHM6Ly9jaGF0Z3B0LmNvbS9jL2U5ZjMyMDAwLWRjZGYtNGQwZC1hY2E3LWU0ZDVjNTYwMjFlMQ==","b25lICgicXVvdGUiKQp0d28=",4102444800000LL);
  return 0;
 }
 char id[37],via[37];
 assert(fleet_chat_id("https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1?x=y",id));
 assert(fleet_chat_id("https://chatgpt.com/g/g-p-abc-john/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1",via)&&!strcmp(id,via));
 assert(!fleet_chat_id("https://chatgpt.com.evil.test/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1",id));
 assert(!fleet_chat_id("https://chatgpt.com@evil.test/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1",id));
 assert(!fleet_chat_id("http://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1",id));
 assert(!fleet_chat_id("https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e1/other",id));
 assert(!fleet_chat_id("https://chatgpt.com/c/",id));
 assert(!fleet_chat_id("https://chatgpt.com/g/any/other",id));
 puts("PASS exact host, existing chat UUID, direct/project deduplication, malformed destination refusal");
}
