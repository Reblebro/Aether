#ifndef AETHER_AUTH_POLICY_H
#define AETHER_AUTH_POLICY_H
/* Explicit whole-site handoff, never embedded OAuth-state/cookie transfer. */
#include "core.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#define AETHER_AUTH_SITE_MAX 320
static inline int aether_auth_origin(const char *url,char *out,size_t cap){
 if(!out||!cap)return 0;
 out[0]=0;if(!secure_web_url(url))return 0;
 const char *authority=strstr(url,"://");if(!authority)return 0;authority+=3;
 size_t n=(size_t)(authority-url)+strcspn(authority,"/?#");
 if(n+2>cap||n+2>AETHER_AUTH_SITE_MAX)return 0;
 for(size_t i=0;i<n;i++)out[i]=(char)tolower((unsigned char)url[i]);
 out[n]='/';out[n+1]=0;return 1;
}
static inline int aether_auth_host(const char *url,const char *host){
 char origin[AETHER_AUTH_SITE_MAX],expected[AETHER_AUTH_SITE_MAX];
 if(!aether_auth_origin(url,origin,sizeof origin))return 0;
 snprintf(expected,sizeof expected,"https://%s/",host);if(!strcmp(origin,expected))return 1;
 snprintf(expected,sizeof expected,"https://%s:443/",host);return !strcmp(origin,expected);
}
static inline int aether_auth_provider(const char *url){
 return aether_auth_host(url,"accounts.google.com")||aether_auth_host(url,"auth.openai.com")||aether_auth_host(url,"auth0.openai.com")||aether_auth_host(url,"accounts.openai.com");
}
static inline int aether_auth_notice(const char *url){
 if(aether_auth_provider(url)||aether_auth_host(url,"mail.google.com"))return 1;
 const char *authority=url?strstr(url,"://"):NULL;
 const char *path=authority?strchr(authority+3,'/'):NULL;
 if(!path)return 0;
 if(aether_auth_host(url,"github.com"))return !strncmp(path,"/login",6)||!strncmp(path,"/signup",7);
 if(aether_auth_host(url,"chatgpt.com"))return !strncmp(path,"/auth/",6);
 return 0;
}
static inline void aether_auth_remember(char *site,size_t cap,int popup,const char *previous,const char *next){
 if(!site||!cap)return;
 if(aether_auth_provider(next)){
  if(!*site&&!aether_auth_provider(previous))aether_auth_origin(previous,site,cap);
 }else if(!popup)*site=0;
}
static inline int aether_auth_destination(const char *url,const char *relying_site,char *out,size_t cap){
 char origin[AETHER_AUTH_SITE_MAX];
 const char *selected=url;
 if(aether_auth_provider(url)&&relying_site&&*relying_site&&aether_auth_origin(relying_site,origin,sizeof origin)&&!aether_auth_provider(origin))selected=relying_site;
 if(!aether_auth_origin(selected,origin,sizeof origin))return 0;
 const char *target=origin;
 if(aether_auth_host(origin,"github.com"))target="https://github.com/login";
 else if(aether_auth_host(origin,"chatgpt.com")||aether_auth_host(origin,"auth.openai.com")||aether_auth_host(origin,"auth0.openai.com")||aether_auth_host(origin,"accounts.openai.com"))target="https://chatgpt.com/auth/login";
 else if(aether_auth_host(origin,"mail.google.com"))target="https://mail.google.com/";
 else if(aether_auth_host(origin,"accounts.google.com"))target="https://accounts.google.com/";
 int n=snprintf(out,cap,"%s",target);return n>=0&&(size_t)n<cap;
}
#endif
