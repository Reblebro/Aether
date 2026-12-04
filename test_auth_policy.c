#include "auth_policy.h"
#include <assert.h>
int main(void){
 char out[AETHER_AUTH_SITE_MAX];
 assert(aether_auth_destination("https://github.com/login?state=private#token",NULL,out,sizeof out)&&!strcmp(out,"https://github.com/login"));
 assert(aether_auth_destination("https://accounts.google.com/o/oauth2/auth?state=private&code=secret","https://github.com/login?state=other",out,sizeof out)&&!strcmp(out,"https://github.com/login"));
 assert(aether_auth_destination("https://accounts.google.com/oauth","https://example.net:8443/signin?state=secret",out,sizeof out)&&!strcmp(out,"https://example.net:8443/"));
 assert(aether_auth_destination("https://auth.openai.com/authorize?state=secret",NULL,out,sizeof out)&&!strcmp(out,"https://chatgpt.com/auth/login"));
 assert(aether_auth_destination("https://mail.google.com/mail/u/0/?authuser=1",NULL,out,sizeof out)&&!strcmp(out,"https://mail.google.com/"));
 assert(aether_auth_destination("https://GITHUB.COM:443/login",NULL,out,sizeof out)&&!strcmp(out,"https://github.com/login"));
 assert(aether_auth_destination("https://github.com.attacker.test/login",NULL,out,sizeof out)&&!strcmp(out,"https://github.com.attacker.test/"));
 assert(!aether_auth_notice("https://accounts.google.com.attacker.test/"));
 assert(!aether_auth_notice("https://github.com:8443/login"));
 assert(!aether_auth_notice("https://chatgpt.com/c/legitimate-conversation"));
 const char *bad[]={"https://github.com@attacker.test/login","javascript:alert(1)","file:///private","https://github.com\\@attacker.test/","http://github.com/login","https://github.com/\nsecret"};
 for(size_t i=0;i<sizeof bad/sizeof bad[0];i++)assert(!aether_auth_destination(bad[i],NULL,out,sizeof out));
 assert(aether_auth_destination("http://127.0.0.1:9876/auth?state=secret",NULL,out,sizeof out)&&!strcmp(out,"http://127.0.0.1:9876/"));
 assert(aether_auth_destination("https://[::1]:8443/path",NULL,out,sizeof out)&&!strcmp(out,"https://[::1]:8443/"));
 assert(!aether_auth_destination("https://github.com",NULL,out,8));
 char site[AETHER_AUTH_SITE_MAX]="https://relying.example/";
 aether_auth_remember(site,sizeof site,1,"about:blank","https://broker.example/authorize?state=secret");
 aether_auth_remember(site,sizeof site,1,"https://broker.example/authorize","https://accounts.google.com/oauth?state=secret");
 assert(aether_auth_destination("https://accounts.google.com/oauth?state=secret",site,out,sizeof out)&&!strcmp(out,"https://relying.example/"));
 aether_auth_remember(site,sizeof site,0,"https://accounts.google.com/callback","https://relying.example/complete");assert(!*site);
 puts("PASS explicit whole-site handoff, exact origins, sensitive-state removal and unsafe URL refusal");return 0;
}
