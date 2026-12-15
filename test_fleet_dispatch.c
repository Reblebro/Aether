#include "fleet_dispatch.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
 if(argc==2){
  const char *format=!strcmp(argv[1],"replace")?FLEET_REPLACE_SCRIPT:
                     !strcmp(argv[1],"stage")?FLEET_STAGE_SCRIPT:FLEET_CLICK_SCRIPT;
  printf(format,"aHR0cHM6Ly9jaGF0Z3B0LmNvbS9jL2U5ZjMyMDAwLWRjZGYtNGQwZC1hY2E3LWU0ZDVjNTYwMjFlMQ==","b25lICgicXVvdGUiKQp0d28=",4102444800000LL);
  return 0;
 }
 assert(strstr(FLEET_STAGE_SCRIPT,"return 'existing draft'"));
 assert(!strstr(FLEET_REPLACE_SCRIPT,"return 'existing draft'"));
 assert(strstr(FLEET_REPLACE_SCRIPT,"range.selectNodeContents(ed)"));
 assert(strstr(FLEET_REPLACE_SCRIPT,"ed.setSelectionRange(0,ed.value.length)"));
 assert(strstr(FLEET_REPLACE_SCRIPT,"return 'attachment present'"));
 assert(strstr(FLEET_REPLACE_SCRIPT,"return 'chat busy'"));
 assert(strstr(FLEET_INSPECT_SCRIPT,"return 'existing draft'"));
 assert(!strstr(FLEET_INSPECT_SCRIPT,"execCommand"));
 char id[37],via[37];
 assert(!fleet_chat_id("https://chatgpt.com/dots/example",id));
 assert(!fleet_fresh_chat("https://chatgpt.com/dots/example"));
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
