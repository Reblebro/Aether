#include "dispatch_delivery.h"
#include <assert.h>
#include <stdio.h>
#define URI "https://chatgpt.com/c/01234567-89ab-cdef-0123-456789abcdef"
#define URI2 "https://chatgpt.com/c/11234567-89ab-cdef-0123-456789abcdef"
typedef struct { ADView v; int claims,copies,allow,fail,mutate; const char *expected; size_t n; } Context;
static int snap(ADView *v,void *p){*v=((Context*)p)->v;return 1;}
static int claim(const char *id,void *p){Context *c=p;assert(!strcmp(id,"batch-1"));c->claims++;if(c->mutate)c->v.navigation++;return c->allow;}
static int copy(const char *p,size_t n,void *ctx){Context *c=ctx;c->copies++;assert(n==c->n&&!memcmp(p,c->expected,n));return !c->fail;}
static ADReview *review(ADTarget *t,Context *c){ADReview *r=NULL;assert(ad_prepare(t,&c->v,c->expected,c->n,&r)==AD_OK&&r);return r;}
int main(void){
 unsigned n=0;
 #define CHECK(x) do{assert(x);n++;}while(0)
 const char *prompt="Worker 2\nUnicode: \xe2\x98\x83\n\tline";
 ADTarget t={"Aether",URI,"normal","batch-1",2,0};
 ADView v={URI,"normal",42,7,0,1,0,0,1,0,AD_PAGE_READY};
 Context c={v,0,0,1,0,0,prompt,strlen(prompt)};
 CHECK(ad_uri(URI));CHECK(ad_uri("https://chatgpt.com/g/g-p-abc-aether/c/01234567-89ab-cdef-0123-456789abcdef"));
 const char *bad[]={"https://chatgpt.com.evil/c/01234567-89ab-cdef-0123-456789abcdef","https://chatgpt.com@evil/c/01234567-89ab-cdef-0123-456789abcdef",URI "?x=1",URI "#x",URI "/", "https://chatgpt.com/", "https://chatgpt.com/g/../c/01234567-89ab-cdef-0123-456789abcdef", "https://chatgpt.com:443/c/01234567-89ab-cdef-0123-456789abcdef", "http://chatgpt.com/c/01234567-89ab-cdef-0123-456789abcdef"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++)CHECK(!ad_uri(bad[i]));
 #ifdef AETHER_DISPATCH_TEST
 CHECK(ad_uri("http://127.0.0.1:1234/c/01234567-89ab-cdef-0123-456789abcdef"));
 #else
 CHECK(!ad_uri("http://127.0.0.1:1234/c/01234567-89ab-cdef-0123-456789abcdef"));
 #endif
 CHECK(!ad_uri("http://127.0.0.1:99999/c/01234567-89ab-cdef-0123-456789abcdef"));
 CHECK(ad_text(prompt,strlen(prompt)));CHECK(!ad_text("a\0b",3));CHECK(!ad_text("\xc0\xaf",2));CHECK(!ad_text("\xed\xa0\x80",3));CHECK(!ad_text("\xf4\x90\x80\x80",4));CHECK(!ad_text("\xe2\x98",2));CHECK(!ad_text("\x1b",1));CHECK(!ad_text("x",AD_MAX_PROMPT+1));
 char *large=malloc(AD_MAX_PROMPT);assert(large);memset(large,'x',AD_MAX_PROMPT);CHECK(ad_text(large,AD_MAX_PROMPT));free(large);
 CHECK(ad_check(&t,&v)==AD_OK);v.private_mode=1;CHECK(ad_check(&t,&v)==AD_PRIVATE);v=c.v;v.profile="other";CHECK(ad_check(&t,&v)==AD_PROFILE);v=c.v;v.uri=URI2;CHECK(ad_check(&t,&v)==AD_DESTINATION);v=c.v;v.loading=1;CHECK(ad_check(&t,&v)==AD_LOADING);v=c.v;v.exists=0;CHECK(ad_check(&t,&v)==AD_UNAVAILABLE);v=c.v;v.page=AD_PAGE_BUSY;CHECK(ad_check(&t,&v)==AD_BUSY);v.page=AD_PAGE_RESTRICTED;CHECK(ad_check(&t,&v)==AD_RESTRICTED);v.page=AD_PAGE_LOGGED_OUT;CHECK(ad_check(&t,&v)==AD_UNAVAILABLE);v.page=AD_PAGE_DISABLED;CHECK(ad_check(&t,&v)==AD_UNAVAILABLE);v.page=AD_PAGE_UNKNOWN;CHECK(ad_check(&t,&v)==AD_UNKNOWN_STATE);v=c.v;v.draft_known=0;CHECK(ad_check(&t,&v)==AD_UNKNOWN_STATE);v=c.v;v.draft_present=1;CHECK(ad_check(&t,&v)==AD_DRAFT_PRESENT);v=c.v;t.tab=43;CHECK(ad_check(&t,&v)==AD_DESTINATION);t.tab=0;
 ADReview *r=review(&t,&c);CHECK(ad_copy_reviewed(r,0,snap,claim,copy,&c)==AD_CANCELLED&&c.claims==0&&c.copies==0);c.v.navigation++;CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_NAV_CHANGED&&c.claims==0);c.v.navigation--;CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_COPIED_NOT_SENT&&c.claims==1&&c.copies==1);CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_DUPLICATE&&c.copies==1);ad_free(r);
 r=review(&t,&c);ad_cancel(r);CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_CANCELLED&&c.claims==1);ad_free(r);
 r=review(&t,&c);c.allow=0;CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_CLAIM_REFUSED&&c.copies==1);CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_DUPLICATE);ad_free(r);
 c.allow=1;r=review(&t,&c);c.mutate=1;CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_COPY_UNKNOWN&&c.copies==1);ad_free(r);c.mutate=0;
 r=review(&t,&c);c.fail=1;CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_COPY_UNKNOWN&&c.copies==2);CHECK(ad_copy_reviewed(r,1,snap,claim,copy,&c)==AD_DUPLICATE);ad_free(r);
 CHECK(ad_project("Parallax IPA"));CHECK(ad_project("!Scale"));CHECK(!ad_project("Aether\nOther"));CHECK(ad_uri("https://chatgpt.com/g/g-Example_1/c/Synthetic_1"));
 printf("PASS %u dispatch delivery guard checks\n",n);return 0;
}
