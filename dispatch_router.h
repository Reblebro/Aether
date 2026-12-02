#ifndef AETHER_DISPATCH_ROUTER_H
#define AETHER_DISPATCH_ROUTER_H
/* W3: strict owner-reviewed directive gateway. No web automation or inbox polling.
 * Include after _POSIX_C_SOURCE 200809L; Linux native GLib/SQLite store ABI. */
#include "dispatch_store.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DR_BODY_MAX 240000u
#define DR_INPUT_MAX (DR_BODY_MAX+4096u)
#define DR_MAX_WORKERS 1000u
#define DR_BATCH_BYTES (16u*1024u*1024u)
#define DR_KEY_NAME "directive-inbox.key"
#define DR_MSG_NAME "directive-inbox.msg"
typedef struct {gchar *project,*url,*text;unsigned worker;} DrRow;
typedef struct {gchar *source,*id,*command,*project,*body;GArray *selected;GPtrArray *rows;gboolean pause,all;} DrPlan;
static inline gboolean dr_fail(GError **e,const char *message){g_set_error_literal(e,g_quark_from_static_string("aether-dispatch-router"),1,message);return FALSE;}
static inline void dr_row_free(gpointer v){DrRow *r=v;g_free(r->project);g_free(r->url);g_free(r->text);g_free(r);}
static inline void dr_free(DrPlan *p){if(!p)return;g_free(p->source);g_free(p->id);g_free(p->command);g_free(p->project);g_free(p->body);if(p->selected)g_array_unref(p->selected);if(p->rows)g_ptr_array_unref(p->rows);g_free(p);}
static inline gboolean dr_label(const char *s,gsize limit){
 if(!s||!*s||strlen(s)>limit||!g_utf8_validate(s,-1,NULL))return FALSE;
 for(const guchar *v=(const guchar*)s;*v;v++)if(*v<32||*v==127)return FALSE;
 return TRUE;
}
static inline gboolean dr_id(const char *s){
 if(!s||!*s||strlen(s)>128)return FALSE;
 for(const char *v=s;*v;v++)if(!g_ascii_isalnum(*v)&&*v!='-'&&*v!='_'&&*v!='.')return FALSE;
 return TRUE;
}
static inline gboolean dr_selected(DrPlan *p,unsigned n){for(guint i=0;i<p->selected->len;i++)if(g_array_index(p->selected,unsigned,i)==n)return TRUE;return FALSE;}
static inline gboolean dr_workers(DrPlan *p,const char *s){
 gchar **parts=g_strsplit(s,",",-1);gboolean ok=TRUE;
 for(guint i=0;parts[i];i++){
  const char *v=parts[i];if(!*v||strlen(v)>4){ok=FALSE;break;}
  unsigned n=0;for(;*v;v++){if(!g_ascii_isdigit(*v)){ok=FALSE;break;}n=n*10u+(unsigned)(*v-'0');}
  if(!ok||n<1||n>1000||dr_selected(p,n)){ok=FALSE;break;}g_array_append_val(p->selected,n);
 }
 g_strfreev(parts);return ok&&p->selected->len>0;
}
/* The text after the first blank line is exact UTF-8 directive content. */
static inline DrPlan *dr_parse(const char *src,gsize len,GError **e){
 if(!src||!len||len>DR_INPUT_MAX||memchr(src,0,len)||!g_utf8_validate(src,(gssize)len,NULL)){dr_fail(e,"Invalid directive encoding or size");return NULL;}
 DrPlan *p=g_new0(DrPlan,1);p->source=g_strndup(src,len);p->selected=g_array_new(FALSE,FALSE,sizeof(unsigned));p->rows=g_ptr_array_new_with_free_func(dr_row_free);
 const char *sep=strstr(p->source,"\n\n");if(!sep||sep-p->source>4096)goto bad;
 p->body=g_strdup(sep+2);if(strlen(p->body)>DR_BODY_MAX)goto bad;
 gchar *header=g_strndup(p->source,(gsize)(sep-p->source));gchar **lines=g_strsplit(header,"\n",-1);g_free(header);
 gboolean ok=lines[0]&&!strcmp(lines[0],"AETHER-DIRECTIVE/1"),seen_workers=FALSE;
 for(guint i=1;ok&&lines[i];i++){
  const char *v=lines[i];
  if(g_str_has_prefix(v,"Command: ")&&!p->command)p->command=g_strdup(v+9);
  else if(g_str_has_prefix(v,"ID: ")&&!p->id)p->id=g_strdup(v+4);
  else if(g_str_has_prefix(v,"Project: ")&&!p->project)p->project=g_strdup(v+9);
  else if(g_str_has_prefix(v,"Workers: ")&&!seen_workers){seen_workers=TRUE;ok=dr_workers(p,v+9);}
  else ok=FALSE;
 }
 g_strfreev(lines);
 if(!ok||!dr_id(p->id)||!p->command)goto bad;
 const char *fixed=NULL;
 if(!strcmp(p->command,"Run Naroth Swarm"))fixed="Naroth";
 else if(!strcmp(p->command,"Run Aether Swarm"))fixed="Aether";
 else if(!strcmp(p->command,"Run Parallax IPA Swarm"))fixed="Parallax";
 else if(!strcmp(p->command,"Run all swarms"))p->all=TRUE;
 else if(!strcmp(p->command,"Pause all swarms"))p->pause=TRUE;
 else if(!strcmp(p->command,"Continue selected workers")){if(!dr_label(p->project,80)||!seen_workers)goto bad;}
 else goto bad;
 if(fixed){if(p->project||seen_workers)goto bad;p->project=g_strdup(fixed);}
 if((p->all||p->pause)&&(p->project||seen_workers))goto bad;
 if(p->pause){if(*p->body)goto bad;}else{
  gboolean nonblank=FALSE;for(const guchar *v=(const guchar*)p->body;*v;v++){if((*v<32&&*v!='\n'&&*v!='\r'&&*v!='\t')||*v==127)goto bad;if(!g_ascii_isspace(*v))nonblank=TRUE;}if(!nonblank)goto bad;
 }
 return p;
bad:dr_free(p);dr_fail(e,"Invalid command, duplicate/unknown header, target or directive body");return NULL;
}
/* Read registry only; never create destinations from imported data. */
static inline DrPlan *dr_plan(DispatchStore *s,const char *src,gsize len,GError **e){
 if(!s||!s->db){dr_fail(e,"Normal-profile Dispatch store unavailable");return NULL;}
 DrPlan *p=dr_parse(src,len,e);if(!p||p->pause)return p;
 sqlite3_stmt *q=NULL;const char *sql=p->all?"SELECT project,worker,url,profile FROM workers ORDER BY project,worker":"SELECT project,worker,url,profile FROM workers WHERE project=? ORDER BY worker";
 if(sqlite3_prepare_v2(s->db,sql,-1,&q,NULL)!=SQLITE_OK)goto bad;
 if(!p->all)sqlite3_bind_text(q,1,p->project,-1,SQLITE_TRANSIENT);
 int rc;gsize total=0;
 while((rc=sqlite3_step(q))==SQLITE_ROW){
  const char *project=(const char*)sqlite3_column_text(q,0),*url=(const char*)sqlite3_column_text(q,2),*profile=(const char*)sqlite3_column_text(q,3);
  int worker=sqlite3_column_int(q,1);
  if(p->selected->len&&!dr_selected(p,(unsigned)worker))continue;
  if(!dr_label(project,80)||worker<1||worker>1000||!dispatch_destination(url)||g_strcmp0(profile,"normal")||p->rows->len>=DR_MAX_WORKERS)goto bad;
  DrRow *r=g_new0(DrRow,1);r->project=g_strdup(project);r->url=g_strdup(url);r->worker=(unsigned)worker;
  r->text=g_strdup_printf("Project: %s\nWorker %u\nDirective: %s\n\n%s",project,r->worker,p->id,p->body);
  g_ptr_array_add(p->rows,r);gsize size=strlen(r->text);
  if(size>262144u||size>DR_BATCH_BYTES-total)goto bad;
  total+=size;
 }
 sqlite3_finalize(q);q=NULL;
 if(rc!=SQLITE_DONE||!p->rows->len||(p->selected->len&&p->selected->len!=p->rows->len))goto bad;
 return p;
bad:if(q)sqlite3_finalize(q);dr_free(p);dr_fail(e,"Registry unavailable, missing worker, invalid destination or batch too large");return NULL;
}
static inline gchar *dr_preview(const DrPlan *p){
 if(p->pause)return g_strdup("Pause all swarms. Existing jobs remain in the durable queue; no message will be sent.");
 GString *s=g_string_new("Queue for owner review only. No messages are sent.\n");
 for(guint i=0;i<p->rows->len;i++){DrRow *r=g_ptr_array_index(p->rows,i);g_string_append_printf(s,"\n--- %s / Worker %u ---\n%s\n%s\n",r->project,r->worker,r->url,r->text);}
 return g_string_free(s,FALSE);
}
static inline gboolean dr_same(const DrPlan *a,const DrPlan *b){
 if(a->pause!=b->pause||a->rows->len!=b->rows->len)return FALSE;
 for(guint i=0;i<a->rows->len;i++){DrRow *x=g_ptr_array_index(a->rows,i),*y=g_ptr_array_index(b->rows,i);
  if(x->worker!=y->worker||strcmp(x->project,y->project)||strcmp(x->url,y->url)||strcmp(x->text,y->text))return FALSE;}
 return TRUE;
}
/* Explicit UI approval only. Multi-project atomicity uses W1 transaction-aware
 * dispatch_enqueue: nested savepoints when an outer transaction is open.
 * An older store rejects nested BEGIN; rollback then leaves zero rows. */
static inline gboolean dr_commit(DispatchStore *s,const DrPlan *p,GError **e){
 if(!s||!s->db||!p)return dr_fail(e,"No approved plan");
 if(p->pause)return dispatch_control(s,"pause",NULL,e);
 DrPlan *fresh=dr_plan(s,p->source,strlen(p->source),e);if(!fresh)return FALSE;
 gboolean same=dr_same(p,fresh);dr_free(fresh);if(!same)return dr_fail(e,"Registry changed; review a fresh preview");
 guint groups=1;for(guint i=1;i<p->rows->len;i++){DrRow *a=g_ptr_array_index(p->rows,i-1),*b=g_ptr_array_index(p->rows,i);if(strcmp(a->project,b->project))groups++;}
 gboolean outer=groups>1;
 if(outer&&(!sqlite3_get_autocommit(s->db)||sqlite3_exec(s->db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK))return dr_fail(e,"Cannot start atomic multi-project batch");
 gboolean ok=TRUE;
 for(guint i=0;ok&&i<p->rows->len;){
  DrRow *first=g_ptr_array_index(p->rows,i);GArray *m=g_array_new(FALSE,FALSE,sizeof(DispatchMessage));
  while(i<p->rows->len){DrRow *r=g_ptr_array_index(p->rows,i);if(strcmp(r->project,first->project))break;DispatchMessage item={r->project,p->id,r->worker,r->text};g_array_append_val(m,item);i++;}
  ok=dispatch_enqueue(s,(DispatchMessage*)m->data,m->len,e);g_array_unref(m);
 }
 if(outer){if(ok&&sqlite3_exec(s->db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)ok=dr_fail(e,"Atomic batch commit failed");if(!ok)sqlite3_exec(s->db,"ROLLBACK",NULL,NULL,NULL);}
 return ok;
}
static inline gchar *dr_history(DispatchStore *s,const char *project,GError **e){
 if(!s||!s->db||!dr_label(project,80)){dr_fail(e,"Invalid history project");return NULL;}
 sqlite3_stmt *q=NULL;
 if(sqlite3_prepare_v2(s->db,"SELECT b.directive,count(j.id),sum(j.state='confirmed'),sum(j.state='unknown') FROM batches b LEFT JOIN jobs j ON j.batch=b.id WHERE b.project=? GROUP BY b.id ORDER BY b.rowid DESC LIMIT 100",-1,&q,NULL)!=SQLITE_OK){dr_fail(e,"History unavailable");return NULL;}
 sqlite3_bind_text(q,1,project,-1,SQLITE_TRANSIENT);GString *out=g_string_new(NULL);int rc;
 while((rc=sqlite3_step(q))==SQLITE_ROW)g_string_append_printf(out,"%s: %d jobs, %d owner-confirmed, %d unknown\n",sqlite3_column_text(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),sqlite3_column_int(q,3));
 sqlite3_finalize(q);if(rc!=SQLITE_DONE){g_string_free(out,TRUE);dr_fail(e,"History unavailable");return NULL;}return g_string_free(out,FALSE);
}
/* Same-UID local capability, not a defense against malicious same-UID code.
 * Explicit enable only, no sockets, no polling. Root is W1 normal state dir. */
static inline int dr_root(const char *root){
 if(!root)return -1;
 int fd=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);struct stat st;
 if(fd<0)return -1;
 if(fstat(fd,&st)||st.st_uid!=getuid()||(st.st_mode&077)||!S_ISDIR(st.st_mode)){close(fd);return -1;}return fd;
}
static inline gboolean dr_read_all(int fd,guchar *buf,gsize len){
 gsize pos=0;while(pos<len){ssize_t n=read(fd,buf+pos,len-pos);if(n<0&&errno==EINTR)continue;if(n<=0)return FALSE;pos+=(gsize)n;}return TRUE;
}
static inline gboolean dr_write_all(int fd,const guchar *buf,gsize len){
 gsize pos=0;while(pos<len){ssize_t n=write(fd,buf+pos,len-pos);if(n<0&&errno==EINTR)continue;if(n<=0)return FALSE;pos+=(gsize)n;}return TRUE;
}
static inline GBytes *dr_read_at(int root,const char *name,gsize max){
 int fd=openat(root,name,O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return NULL;
 struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||st.st_nlink!=1||st.st_size<1||(guint64)st.st_size>max){close(fd);return NULL;}
 gsize size=(gsize)st.st_size;guchar *data=g_malloc(size);gboolean ok=dr_read_all(fd,data,size);guchar extra;ssize_t n;do{n=read(fd,&extra,1);}while(n<0&&errno==EINTR);close(fd);
 if(!ok||n!=0){g_free(data);return NULL;}return g_bytes_new_take(data,size);
}
static inline gboolean dr_inbox_enable(const char *root,GError **e){
 int dir=dr_root(root);if(dir<0)return dr_fail(e,"Unsafe local inbox directory");
 int fd=openat(dir,DR_KEY_NAME,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600);
 if(fd<0){GBytes *key=dr_read_at(dir,DR_KEY_NAME,32);gboolean ok=key&&g_bytes_get_size(key)==32;if(key)g_bytes_unref(key);close(dir);return ok||dr_fail(e,"Unsafe or unavailable inbox key");}
 guchar key[32];int random=open("/dev/urandom",O_RDONLY|O_CLOEXEC);gboolean ok=random>=0&&dr_read_all(random,key,sizeof key)&&dr_write_all(fd,key,sizeof key)&&!fsync(fd);
 if(random>=0)close(random);
 if(close(fd))ok=FALSE;
 if(!ok)unlinkat(dir,DR_KEY_NAME,0);
 if(fsync(dir))ok=FALSE;
 close(dir);return ok||dr_fail(e,"Inbox key creation failed");
}
static inline DrPlan *dr_inbox_plan(DispatchStore *s,const char *root,GError **e){
 if(!s||!s->db){dr_fail(e,"Normal-profile store required");return NULL;}
 int dir=dr_root(root);if(dir<0){dr_fail(e,"Unsafe local inbox directory");return NULL;}
 GBytes *key=dr_read_at(dir,DR_KEY_NAME,32),*msg=dr_read_at(dir,DR_MSG_NAME,DR_INPUT_MAX+100);close(dir);
 DrPlan *p=NULL;gboolean valid=FALSE;
 if(key&&msg&&g_bytes_get_size(key)==32){
  gsize size=0;const guchar *data=g_bytes_get_data(msg,&size);const char prefix[]="AETHER-INBOX/1\n";gsize offset=sizeof prefix-1+65;
  if(size>offset&&!memcmp(data,prefix,sizeof prefix-1)&&data[offset-1]=='\n'){
   gchar *sig=g_compute_hmac_for_data(G_CHECKSUM_SHA256,g_bytes_get_data(key,NULL),32,data+offset,size-offset);
   unsigned diff=0;for(guint i=0;i<64;i++)diff|=(unsigned)(data[sizeof prefix-1+i]^(guchar)sig[i]);g_free(sig);valid=diff==0;
   if(valid)p=dr_plan(s,(const char*)data+offset,size-offset,e);
  }
 }
 if(key)g_bytes_unref(key);
 if(msg)g_bytes_unref(msg);
 if(!valid)dr_fail(e,"Local inbox authentication failed or no private envelope available");
 return p;
}
#endif
