#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
int main(void){char u[URL_MAX];int a;unsigned tests=0;
#define CHECK(expr) do{assert(expr);tests++;}while(0)
CHECK(resolve("reble.net",u,sizeof u,&a)&&a==1&&!strcmp(u,SETH_ORIGIN "/"));
CHECK(resolve(" REBLE.4200/path?q=1#x ",u,sizeof u,&a)&&a==2&&!strcmp(u,SETH_ORIGIN "/path?q=1#x"));
CHECK(resolve("reblebro4200.net",u,sizeof u,&a)&&a==3);
CHECK(resolve("https://reble.net",u,sizeof u,&a)&&a==0&&!strcmp(u,"https://reble.net"));
CHECK(resolve("reble.net.evil.org",u,sizeof u,&a)&&a==0);
CHECK(resolve("reble.net:443",u,sizeof u,&a)&&a==0);
CHECK(!resolve("reble.net//evil.org",u,sizeof u,&a));
CHECK(!resolve("reble.net@evil.org",u,sizeof u,&a));
CHECK(!resolve("file:///etc/passwd",u,sizeof u,&a));
CHECK(!resolve("javascript:alert(1)",u,sizeof u,&a));
CHECK(!resolve("https://user:pw@host.org",u,sizeof u,&a));
CHECK(!resolve("https://host.org:99999",u,sizeof u,&a));
CHECK(!resolve("https://host.org:0",u,sizeof u,&a));
CHECK(!resolve("https://host.org\\evil",u,sizeof u,&a));
CHECK(!resolve("https://host.org/a b",u,sizeof u,&a));
CHECK(!resolve("https://%72eble.net",u,sizeof u,&a));
CHECK(!resolve("https://-bad.net",u,sizeof u,&a));
CHECK(!resolve("https://bad..net",u,sizeof u,&a));
CHECK(resolve("http://[::1]:8080/",u,sizeof u,&a)&&a==0);
CHECK(resolve("localhost:8080",u,sizeof u,&a)&&a==0);
CHECK(!resolve("reble.net",u,5,&a));
CHECK(same_public_origin(SETH_ORIGIN "/a"));
CHECK(same_public_origin(SETH_ORIGIN ":443/a"));
CHECK(!same_public_origin(SETH_ORIGIN ".evil.org/a"));
CHECK(!same_public_origin("http://reblebro4200.tailf64164.ts.net"));
CHECK(!same_public_origin(SETH_ORIGIN ":444"));
char dir[]="/tmp/seth-test.XXXXXX";CHECK(mkdtemp(dir)!=NULL);char path[256];snprintf(path,sizeof path,"%s/session",dir);
const char *urls[]={"https://example.org","file:///etc/passwd",SETH_ORIGIN "/"};
CHECK(save_urls(path,urls,3));struct stat st;CHECK(!stat(path,&st)&&(st.st_mode&0777)==0600);
char restored[3][URL_MAX];CHECK(read_urls(path,restored,3)==2&&!strcmp(restored[0],urls[0])&&!strcmp(restored[1],urls[2]));
CHECK(!chmod(path,0644)&&read_urls(path,restored,3)==0);unlink(path);rmdir(dir);
for(int i=0;i<100000;i++){char s[100];snprintf(s,sizeof s,"reble.net.evil%d.org",i);assert(resolve(s,u,sizeof u,&a)&&a==0);}
printf("%u checks + 100,000 lookalike addresses passed\n",tests);return 0;}
