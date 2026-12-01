#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define strncasecmp _strnicmp
#define inet_pton InetPtonA
#else
#include <strings.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <fcntl.h>
#endif
static int safe(const char *s) {
    if (!s || !*s || strlen(s)>=URL_MAX) return 0;
    for (const unsigned char *p=(const unsigned char*)s; *p; ++p)
        if (*p<=32 || *p==127 || *p=='\\') return 0;
    /* Disallow raw bidi controls in the displayed URL; encoded paths still work. */
    for (const unsigned char *p=(const unsigned char*)s; *p; ++p) {
        if (*p==0xe2 && p[1]==0x80 && ((p[2]>=0xaa && p[2]<=0xae)||p[2]==0x8e||p[2]==0x8f)) return 0;
        if (*p==0xe2 && p[1]==0x81 && p[2]>=0xa6 && p[2]<=0xa9) return 0;
        if (*p==0xd8 && p[1]==0x9c) return 0;
    }
    return 1;
}
static int authority(const char *s, size_t n) {
    if (!n || n>300) return 0;
    char b[301]; memcpy(b,s,n); b[n]=0;
    char *host=b,*port=NULL;
    if (*host=='[') {
        char *end=strchr(host,']'); unsigned char ip[16];
        if (!end) return 0;
        *end=0; if (inet_pton(AF_INET6,host+1,ip)!=1) return 0;
        if (end[1]) {if(end[1]!=':')return 0; port=end+2;}
    } else {
        char *colon=strchr(host,':'); if(colon){*colon=0;port=colon+1;}
        if (!*host || strlen(host)>253) return 0;
        size_t label=0;
        for (unsigned char *p=(unsigned char*)host; *p; ++p) {
            if (*p=='.') {if(!label || p[-1]=='-')return 0;label=0;continue;}
            if (!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'))return 0;
            if (!label && *p=='-')return 0;
            if (++label>63)return 0;
        }
        if (host[strlen(host)-1]=='-')return 0;
    }
    if(port){unsigned v=0;if(!*port)return 0;for(;*port;port++){if(*port<'0'||*port>'9')return 0;v=v*10u+(unsigned)(*port-'0');if(v>65535)return 0;}if(!v)return 0;}
    return 1;
}
int valid_web_url(const char *s){
    if(!safe(s))return 0;
    const char *h=!strncasecmp(s,"https://",8)?s+8:!strncasecmp(s,"http://",7)?s+7:NULL;
    return h && authority(h,strcspn(h,"/?#"));
}
int same_public_origin(const char *s){
    if(!valid_web_url(s)||strncasecmp(s,"https://",8))return 0;
    const char *h=s+8;size_t n=strcspn(h,"/?#");
    const char *name=SETH_ORIGIN+8;size_t k=strlen(name);
    return (n==k&&!strncasecmp(h,name,k))||(n==k+4&&!strncasecmp(h,name,k)&&!memcmp(h+k,":443",4));
}
int resolve(const char *in,char *out,size_t n,int *alias){
    if(!in||!out||!n||!alias)return 0;
    *alias=0;while(*in==' '||*in=='\t')in++;
    size_t len=strlen(in);while(len&&(in[len-1]==' '||in[len-1]=='\t'))len--;
    if(!len||len>=URL_MAX)return 0;
    char s[URL_MAX];memcpy(s,in,len);s[len]=0;if(!safe(s))return 0;
    const char *names[]={"reble.net","reble.4200","reblebro4200.net"};
    size_t k=strcspn(s,"/?#");
    for(int i=0;i<3;i++)if(k==strlen(names[i])&&!strncasecmp(s,names[i],k)){
        const char *tail=s+k;if(tail[0]=='/'&&tail[1]=='/')return 0;
        int z=snprintf(out,n,"%s%s%s",SETH_ORIGIN,*tail=='/'?"":"/",tail);
        if(z<0||(size_t)z>=n||!valid_web_url(out))return 0;
        *alias=i+1;return 1;
    }
    int z=snprintf(out,n,"%s%s",(!strncasecmp(s,"https://",8)||!strncasecmp(s,"http://",7))?"":"https://",s);
    return z>=0&&(size_t)z<n&&valid_web_url(out);
}
/* Plain HTTP is reserved for exact loopback authorities, not arbitrary LAN hosts. */
int secure_web_url(const char *uri){
    if(!valid_web_url(uri))return 0;
    if(!strncasecmp(uri,"https://",8))return 1;
    const char *host=uri+7;size_t n=strcspn(host,"/?#");
    const char *local[]={"localhost","127.0.0.1","[::1]"};
    for(size_t i=0;i<sizeof local/sizeof local[0];i++){
        size_t k=strlen(local[i]);
        if(n>=k&&!strncasecmp(host,local[i],k)&&(n==k||host[k]==':'))return 1;
    }
    return 0;
}
/* Address/search distinction is deliberately conservative. Explicit URLs and
 * domain-shaped input never fall back to a search after validation fails. */
int resolve_input(const char *input,char *out,size_t cap,int *alias){
    if(!input||!out||!cap||!alias)return 0;
    while(*input==' '||*input=='\t')input++;
    size_t n=strlen(input);while(n&&(input[n-1]==' '||input[n-1]=='\t'))n--;
    if(!n||n>=URL_MAX)return 0;
    char text[URL_MAX];memcpy(text,input,n);text[n]=0;
    int explicit_search=text[0]=='?';
    if(!explicit_search){
        if(strchr(text,':')||strchr(text,'.')||strchr(text,'/')||strchr(text,'@')||strchr(text,'\\')||strchr(text,'[')||!strncasecmp(text,"localhost",9)){
            return resolve(text,out,cap,alias)&&secure_web_url(out);
        }
    }else{
        memmove(text,text+1,n);n--;while(n&&text[0]==' '){memmove(text,text+1,n);n--;}
    }
    if(!n)return 0;
    const char prefix[]="https://duckduckgo.com/?q=";
    size_t pos=sizeof prefix-1;if(cap<=pos)return 0;memcpy(out,prefix,pos);
    const char hex[]="0123456789ABCDEF";
    for(size_t i=0;i<n;i++){
        unsigned char ch=(unsigned char)text[i];
        if(ch<32||ch==127)return 0;
        int plain=(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='~'||ch=='.';
        if(cap-pos< (size_t)(plain?2:4))return 0;
        if(plain)out[pos++]=(char)ch;
        else{out[pos++]='%';out[pos++]=hex[ch>>4];out[pos++]=hex[ch&15];}
    }
    out[pos]=0;*alias=0;return secure_web_url(out);
}

/* Check the Aether-owned profile directory itself, not arbitrary XDG ancestors. */
#ifndef _WIN32
int private_directory(const char *path){
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return 0;
    struct stat st;int ok=!fstat(fd,&st)&&S_ISDIR(st.st_mode)&&st.st_uid==getuid()&&(st.st_mode&0777)==0700;
    close(fd);return ok;
}
 #endif
/* Policy applies to navigations, not all resource requests. */
int navigation_allowed(const char *uri){
    return uri && (secure_web_url(uri)||!strcmp(uri,"about:blank")||!strcmp(uri,"about:srcdoc"));
}
int duplicate_navigation(const char *target,const char *current,int loading){
    return loading && target && current && valid_web_url(target) && !strcmp(target,current);
}
#ifndef _WIN32
int save_urls(const char *path,const char *const *urls,size_t count){
    if(count>TAB_MAX)return 0;
    size_t n=strlen(path)+16;char *temp=malloc(n);if(!temp)return 0;
    snprintf(temp,n,"%s.tmp.XXXXXX",path);int fd=mkstemp(temp);if(fd<0){free(temp);return 0;}
    FILE *f=fdopen(fd,"w");int ok=f!=NULL;
    if(f){for(size_t i=0;i<count;i++)if(secure_web_url(urls[i])&&fprintf(f,"%s\n",urls[i])<0)ok=0;
        if(fflush(f)||fsync(fd))ok=0;
        if(fclose(f))ok=0;
    }else close(fd);
    if(ok&&rename(temp,path))ok=0;
    if(!ok)unlink(temp);
    free(temp);return ok;
}
size_t read_urls(const char *path,char (*urls)[URL_MAX],size_t cap){
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return 0;
    struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||st.st_size>(off_t)(TAB_MAX*URL_MAX)){close(fd);return 0;}
    FILE *f=fdopen(fd,"r");if(!f){close(fd);return 0;}
    char line[URL_MAX];size_t n=0,k=0,total=0;int bad=0,c;
    while(n<cap&&n<TAB_MAX&&total<(size_t)TAB_MAX*URL_MAX&&(c=fgetc(f))!=EOF){
        total++;
        if(c=='\n'){
            line[k]=0;
            if(!bad&&secure_web_url(line))strcpy(urls[n++],line);
            k=0;bad=0;continue;
        }
        if(!c||k>=sizeof line-1)bad=1;
        else if(!bad)line[k++]=(char)c;
    }fclose(f);return n;
}

#endif

#ifndef _WIN32
/* A single atomic file preserves blank tabs, order and active index. Old URL
 * snapshots stay readable and untouched for fallback/migration. */
int save_checkpoint(const char *path,const char *const *urls,size_t count,size_t selected){
    if(!count||count>TAB_MAX||selected>=count)return 0;
    size_t len=strlen(path)+16;char *temp=malloc(len);if(!temp)return 0;
    snprintf(temp,len,"%s.tmp.XXXXXX",path);int fd=mkstemp(temp);
    if(fd<0){free(temp);return 0;}
    FILE *f=fdopen(fd,"w");int ok=f!=NULL;
    if(f){
        if(fprintf(f,"AETHER-SESSION-2 %zu\n",selected)<0)ok=0;
        for(size_t i=0;i<count;i++){
            const char *u=secure_web_url(urls[i])?urls[i]:"about:blank";
            if(fprintf(f,"%s\n",u)<0)ok=0;
        }
        if(fflush(f)||fsync(fd))ok=0;
        if(fclose(f))ok=0;
    }else close(fd);
    if(ok&&rename(temp,path))ok=0;
    if(!ok)unlink(temp);
    free(temp);return ok;
}
size_t read_checkpoint(const char *path,char (*urls)[URL_MAX],size_t cap,size_t *selected){
    if(!selected||!cap)return 0;
    *selected=0;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if(fd<0)return 0;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||st.st_size>(off_t)(TAB_MAX*URL_MAX+64)){close(fd);return 0;}
    FILE *f=fdopen(fd,"r");if(!f){close(fd);return 0;}
    char line[URL_MAX];size_t n=0,k=0,index=0;int ch,bad=0,header=0;
    while((ch=fgetc(f))!=EOF){
        if(ch!='\n'){if(!ch||k>=sizeof line-1){bad=1;break;}line[k++]=(char)ch;continue;}
        line[k]=0;k=0;
        if(!header){
            const char prefix[]="AETHER-SESSION-2 ";
            if(strncmp(line,prefix,sizeof prefix-1)||!line[sizeof prefix-1]){bad=1;break;}
            for(const char *p=line+sizeof prefix-1;*p;p++){if(*p<'0'||*p>'9'||index>=TAB_MAX){bad=1;break;}index=index*10+(size_t)(*p-'0');}
            if(bad)break;
            header=1;continue;
        }
        if(n>=cap||n>=TAB_MAX){bad=1;break;}
        if(!strcmp(line,"about:blank"))urls[n++][0]=0;
        else if(secure_web_url(line))strcpy(urls[n++],line);
        else{bad=1;break;}
    }
    if(ferror(f)||k||!header||index>=n)bad=1;
    fclose(f);
    if(bad)return 0;
    *selected=index;return n;
}
#endif
