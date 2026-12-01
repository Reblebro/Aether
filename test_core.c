#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include "theme_policy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifndef _WIN32
#include <unistd.h>
#include <sys/stat.h>
#endif
int main(void){char u[URL_MAX];int a;unsigned tests=0;
#define CHECK(expr) do{assert(expr);tests++;}while(0)
CHECK(aether_theme_delay(300,1,1)==60);
CHECK(aether_theme_delay(60,0,1)==120);
CHECK(aether_theme_delay(120,0,1)==240);
CHECK(aether_theme_delay(240,0,1)==300);
CHECK(aether_theme_delay(300,0,0)==300);
CHECK(aether_theme_delay(0,0,0)==120);
unsigned poll_time=AETHER_THEME_INITIAL,poll_delay=AETHER_THEME_MIN,poll_count=0;
while(poll_time<3600){++poll_count;poll_delay=aether_theme_delay(poll_delay,poll_count==1,1);poll_time+=poll_delay;}
CHECK(poll_count==14);
printf("Unchanged-palette policy: %u scheduled checks per first hour versus 60 fixed checks (idealized immediate responses)\n",poll_count);
CHECK(resolve_input("cats and dogs",u,sizeof u,&a)&&!strcmp(u,"https://duckduckgo.com/?q=cats%20and%20dogs"));
CHECK(resolve_input("? C++ GTK",u,sizeof u,&a)&&!strcmp(u,"https://duckduckgo.com/?q=C%2B%2B%20GTK"));
CHECK(resolve_input("weather",u,sizeof u,&a)&&!strcmp(u,"https://duckduckgo.com/?q=weather"));
CHECK(resolve_input("reble.net",u,sizeof u,&a)&&a==1);
CHECK(!resolve_input("http://example.org",u,sizeof u,&a));
CHECK(!resolve_input("https://user:pw@example.org",u,sizeof u,&a));
CHECK(!resolve_input("file:///etc/passwd",u,sizeof u,&a));
CHECK(!resolve_input("bad@host",u,sizeof u,&a));
CHECK(!resolve_input("https://bad..org",u,sizeof u,&a));
CHECK(!resolve_input("cats",u,8,&a));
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
CHECK(resolve("example.org/path/https://other.net",u,sizeof u,&a)&&!strcmp(u,"https://example.org/path/https://other.net"));
CHECK(!valid_web_url("https://example.org/\xe2\x80\xae"));
CHECK(!valid_web_url("https://example.org/\xe2\x81\xa6"));
CHECK(!valid_web_url("https://example.org/\xd8\x9c"));
CHECK(valid_web_url("https://example.org/%E2%80%AE"));
CHECK(navigation_allowed("https://example.org/"));
CHECK(navigation_allowed("http://localhost:8766/"));
CHECK(navigation_allowed("about:blank"));
CHECK(navigation_allowed("about:srcdoc"));
CHECK(!navigation_allowed("file:///etc/passwd"));
CHECK(!navigation_allowed("data:text/html,test"));
CHECK(!navigation_allowed("javascript:alert(1)"));
CHECK(!navigation_allowed("mailto:user@example.org"));
CHECK(!navigation_allowed("blob:https://example.org/id"));
CHECK(!navigation_allowed(NULL));
CHECK(duplicate_navigation(SETH_ORIGIN "/",SETH_ORIGIN "/",1));
CHECK(!duplicate_navigation(SETH_ORIGIN "/",SETH_ORIGIN "/",0));
CHECK(!duplicate_navigation(SETH_ORIGIN "/a",SETH_ORIGIN "/b",1));
CHECK(!duplicate_navigation(NULL,SETH_ORIGIN "/",1));
CHECK(!duplicate_navigation("file:///x","file:///x",1));
CHECK(secure_web_url("https://example.org/"));
CHECK(secure_web_url("http://localhost:8766/"));
CHECK(secure_web_url("http://127.0.0.1:8780/"));
CHECK(secure_web_url("http://[::1]:8080/"));
CHECK(!secure_web_url("http://example.org/"));
CHECK(!secure_web_url("http://localhost.evil.org/"));
CHECK(!secure_web_url("http://127.0.0.1.evil.org/"));
CHECK(!secure_web_url("http://127.1/"));
CHECK(!secure_web_url("http://2130706433/"));
CHECK(!secure_web_url("http://192.168.1.1/"));
CHECK(!secure_web_url("http://[::ffff:127.0.0.1]/"));
CHECK(!navigation_allowed("http://example.org/"));
CHECK(!secure_web_url(NULL));
#ifndef _WIN32
char dir[]="/tmp/seth-test.XXXXXX";CHECK(mkdtemp(dir)!=NULL);CHECK(private_directory(dir));CHECK(!chmod(dir,0755)&&!private_directory(dir));CHECK(!chmod(dir,0700)&&private_directory(dir));char path[256];snprintf(path,sizeof path,"%s/session",dir);
const char *urls[]={"https://example.org","file:///etc/passwd",SETH_ORIGIN "/"};
CHECK(save_urls(path,urls,3));struct stat st;CHECK(!stat(path,&st)&&(st.st_mode&0777)==0600);
char restored[3][URL_MAX];CHECK(read_urls(path,restored,3)==2&&!strcmp(restored[0],urls[0])&&!strcmp(restored[1],urls[2]));
CHECK(!chmod(path,0644)&&read_urls(path,restored,3)==0);CHECK(!chmod(path,0600));
FILE *f=fopen(path,"wb");CHECK(f!=NULL);const char malformed[]="https://evil.org/\0hidden\nhttps://example.org/\nhttp://public.example/\n";CHECK(fwrite(malformed,1,sizeof malformed-1,f)==sizeof malformed-1);CHECK(!fclose(f));CHECK(read_urls(path,restored,3)==1&&!strcmp(restored[0],"https://example.org/"));
/* Automatic open-tab checkpoints and manual snapshots use independent files. */
char auto_path[256];snprintf(auto_path,sizeof auto_path,"%s/open-tabs.txt",dir);
const char *opened[]={"https://chatgpt.com/","https://www.google.com/","https://example.org/a"};
CHECK(save_urls(auto_path,opened,3));
CHECK(read_urls(auto_path,restored,3)==3&&!strcmp(restored[0],opened[0])&&!strcmp(restored[2],opened[2]));
CHECK(read_urls(path,restored,3)==1&&!strcmp(restored[0],"https://example.org/"));
CHECK(save_urls(auto_path,opened,0)&&read_urls(auto_path,restored,3)==0);
CHECK(read_urls(path,restored,3)==1);
const char *slots[]={"https://example.org","","https://chatgpt.com/"};
size_t selected=99;
CHECK(save_checkpoint(auto_path,slots,3,1));
CHECK(read_checkpoint(auto_path,restored,3,&selected)==3&&selected==1&&!restored[1][0]&&!strcmp(restored[2],slots[2]));
CHECK(!save_checkpoint(auto_path,slots,3,3));
CHECK(read_checkpoint(auto_path,restored,3,&selected)==3&&selected==1);
FILE *broken=fopen(auto_path,"wb");CHECK(broken!=NULL);CHECK(fputs("AETHER-SESSION-2 0\nhttps://example.org",broken)>=0);CHECK(!fclose(broken));
CHECK(!read_checkpoint(auto_path,restored,3,&selected));
unlink(auto_path);
unlink(path);CHECK(!symlink(dir,path));CHECK(!private_directory(path));CHECK(read_urls(path,restored,3)==0);unlink(path);rmdir(dir);
#endif
for(int i=0;i<100000;i++){char s[100];snprintf(s,sizeof s,"reble.net.evil%d.org",i);assert(resolve(s,u,sizeof u,&a)&&a==0);}
printf("%u checks + 100,000 lookalike addresses passed\n",tests);return 0;}
