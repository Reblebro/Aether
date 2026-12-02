#ifndef AETHER_DISPATCH_DELIVERY_H
#define AETHER_DISPATCH_DELIVERY_H
/* Standalone C11 delivery guard. No HTTP, DOM access, clipboard read or send.
 * Only trusted native UI may create reviews and invoke the explicit copy action.
 * Caller supplies fresh snapshot from the live browser (not page-provided data).
 * Queue owner persists a single copy-attempt claim BEFORE the copy callback.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define AD_MAX_PROMPT (256u*1024u)
#define AD_MAX_URI 2048u
#define AD_MAX_ID 128u

typedef enum { AD_OK=0, AD_INVALID, AD_PRIVATE, AD_PROFILE, AD_DESTINATION,
 AD_UNAVAILABLE, AD_LOADING, AD_UNKNOWN_STATE, AD_BUSY, AD_RESTRICTED,
 AD_DRAFT_PRESENT, AD_NAV_CHANGED, AD_DUPLICATE, AD_CANCELLED,
 AD_CLAIM_REFUSED, AD_COPY_UNKNOWN, AD_COPIED_NOT_SENT } ADResult;
typedef enum { AD_PAGE_UNKNOWN=0, AD_PAGE_READY, AD_PAGE_LOGGED_OUT,
 AD_PAGE_BUSY, AD_PAGE_RESTRICTED, AD_PAGE_DISABLED } ADPageState;
typedef struct { const char *project, *uri, *profile, *delivery_id;
 unsigned worker; uint64_t tab; } ADTarget;
typedef struct { const char *uri, *profile; uint64_t tab, navigation;
 int private_mode, exists, loading, failed, draft_known, draft_present;
 ADPageState page; } ADView;
typedef struct { char uri[AD_MAX_URI+1], profile[AD_MAX_ID+1], project[AD_MAX_ID+1],
 delivery_id[AD_MAX_ID+1]; unsigned worker; uint64_t tab,navigation;
 char *prompt; size_t length; int attempted,cancelled; } ADReview;
/* A claim must be durable, unique by delivery_id, and fail closed after restart.
 * The callback must not run a nested event loop or modify the destination.
 * A copy callback is invoked only after claim and fresh destination validation.
 * Success means copied, never delivered or accepted by the provider. */
typedef int (*ADClaim)(const char *,void *);
typedef int (*ADSnapshot)(ADView *,void *);
typedef int (*ADCopy)(const char *,size_t,void *);

static inline int ad_bounded(const char *s,size_t max){
 if(!s||!*s)return 0;
 for(size_t i=0;i<=max;i++)if(!s[i])return 1;
 return 0;
}
static inline int ad_segment_char(char c){
 return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_';
}
static inline int ad_id(const char *s){
 if(!ad_bounded(s,AD_MAX_ID))return 0;
 for(;*s;s++)if(!ad_segment_char(*s))return 0;
 return 1;
}
static inline int ad_uri(const char *s){
 if(!ad_bounded(s,AD_MAX_URI))return 0;
 const char *p;
 const char *prefix="https://chatgpt.com/";
 if(!strncmp(s,prefix,strlen(prefix)))p=s+strlen(prefix);
#ifdef AETHER_DISPATCH_TEST
 else if(!strncmp(s,"http://127.0.0.1:",17)){
  p=s+17;unsigned port=0;size_t digits=0;
  while(*p>='0'&&*p<='9'){if(++digits>5)return 0;port=port*10u+(unsigned)(*p++-'0');}
  if(!digits||!port||port>65535||*p++!='/')return 0;
 }
#endif
 else return 0;
 if(!strncmp(p,"g/g-",4)){
  p+=4;size_t n=0;
  while(*p&&*p!='/'){if(!ad_segment_char(*p++))return 0;n++;}
  if(!n||*p++!='/')return 0;
 }
 if(strncmp(p,"c/",2))return 0;
 p+=2;return ad_id(p);
}
/* Reject NUL, invalid UTF-8, C0 controls other than tab/LF/CR, and DEL.
 * Preserve all other valid UTF-8 bytes exactly (no normalization/trimming). */
static inline int ad_text(const char *p,size_t n){
 if(!p||!n||n>AD_MAX_PROMPT)return 0;
 for(size_t i=0;i<n;){
  unsigned c=(unsigned char)p[i++],k=0,min=0,cp=0;
  if(c<128){if((c<32&&c!=9&&c!=10&&c!=13)||c==127)return 0;continue;}
  if(c>=0xc2&&c<=0xdf){k=1;cp=c&31u;min=0x80;}
  else if(c>=0xe0&&c<=0xef){k=2;cp=c&15u;min=0x800;}
  else if(c>=0xf0&&c<=0xf4){k=3;cp=c&7u;min=0x10000;}
  else return 0;
  if(k>n-i)return 0;
  while(k--){c=(unsigned char)p[i++];if((c&0xc0u)!=0x80u)return 0;cp=(cp<<6)|(c&63u);}
  if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return 0;
 }
 return 1;
}
static inline int ad_project(const char *s){
 return ad_bounded(s,80)&&ad_text(s,strlen(s))&&!strchr(s,'\n')&&!strchr(s,'\r')&&!strchr(s,'\t');
}
static inline ADResult ad_check(const ADTarget *t,const ADView *v){
 if(!t||!v||!ad_project(t->project)||!ad_id(t->profile)||!ad_id(t->delivery_id)||
    !t->worker||t->worker>1000||!ad_uri(t->uri))return AD_INVALID;
 if(v->private_mode)return AD_PRIVATE;
 if(!v->exists||!v->tab||v->failed)return AD_UNAVAILABLE;
 if(!ad_id(v->profile)||strcmp(t->profile,v->profile))return AD_PROFILE;
 if(!ad_bounded(v->uri,AD_MAX_URI)||strcmp(t->uri,v->uri)||(t->tab&&t->tab!=v->tab))return AD_DESTINATION;
 if(v->loading)return AD_LOADING;
 switch(v->page){
  case AD_PAGE_READY: break;
  case AD_PAGE_BUSY: return AD_BUSY;
  case AD_PAGE_RESTRICTED: return AD_RESTRICTED;
  case AD_PAGE_LOGGED_OUT: case AD_PAGE_DISABLED: return AD_UNAVAILABLE;
  default: return AD_UNKNOWN_STATE;
 }
 if(!v->draft_known)return AD_UNKNOWN_STATE;
 if(v->draft_present)return AD_DRAFT_PRESENT;
 return AD_OK;
}
static inline void ad_free(ADReview *r){
 if(r){if(r->prompt){volatile char *p=r->prompt;for(size_t i=0;i<r->length;i++)p[i]=0;free(r->prompt);}free(r);}
}
static inline ADResult ad_prepare(const ADTarget *t,const ADView *v,const char *prompt,size_t n,ADReview **out){
 if(!out)return AD_INVALID;
 *out=NULL;ADResult e=ad_check(t,v);if(e!=AD_OK)return e;
 if(!ad_text(prompt,n))return AD_INVALID;
 ADReview *r=(ADReview*)calloc(1,sizeof *r);if(!r)return AD_UNAVAILABLE;
 r->prompt=(char*)malloc(n+1);if(!r->prompt){ad_free(r);return AD_UNAVAILABLE;}
 memcpy(r->prompt,prompt,n);r->prompt[n]=0;r->length=n;
 strcpy(r->uri,t->uri);strcpy(r->profile,t->profile);strcpy(r->project,t->project);strcpy(r->delivery_id,t->delivery_id);
 r->worker=t->worker;r->tab=v->tab;r->navigation=v->navigation;*out=r;return AD_OK;
}
static inline void ad_cancel(ADReview *r){if(r)r->cancelled=1;}
static inline ADResult ad_recheck(const ADReview *r,const ADView *v){
 ADTarget t={r->project,r->uri,r->profile,r->delivery_id,r->worker,r->tab};
 ADResult e=ad_check(&t,v);if(e!=AD_OK)return e;
 return r->navigation==v->navigation?AD_OK:AD_NAV_CHANGED;
}
/* Review object belongs to one native owner approval. No automatic retry.
 * If claim succeeds but revalidation/copy fails, retain claim as uncertain.
 * No composer access: caller must show exact target and text, and owner
 * must verify the visible composer, paste, and submit manually. */
static inline ADResult ad_copy_reviewed(ADReview *r,int owner_approved,ADSnapshot snapshot,ADClaim claim,ADCopy copy,void *ctx){
 if(!r||!snapshot||!claim||!copy)return AD_INVALID;
 if(r->cancelled||!owner_approved)return AD_CANCELLED;
 if(r->attempted)return AD_DUPLICATE;
 ADView v={0};if(!snapshot(&v,ctx))return AD_UNAVAILABLE;
 ADResult e=ad_recheck(r,&v);if(e!=AD_OK)return e;
 r->attempted=1;
 if(!claim(r->delivery_id,ctx))return AD_CLAIM_REFUSED;
 memset(&v,0,sizeof v);if(!snapshot(&v,ctx))return AD_COPY_UNKNOWN;
 if(r->cancelled||ad_recheck(r,&v)!=AD_OK)return AD_COPY_UNKNOWN;
 return copy(r->prompt,r->length,ctx)?AD_COPIED_NOT_SENT:AD_COPY_UNKNOWN;
}
#endif
