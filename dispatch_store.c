#define _POSIX_C_SOURCE 200809L
#include "dispatch_store.h"
#include <sys/stat.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#define LIMIT 262144
static GQuark domain(void){return g_quark_from_static_string("aether-dispatch");}
static gboolean fail(GError **e,const char *msg){g_set_error_literal(e,domain(),1,msg);return FALSE;}
static gboolean exec(DispatchStore *s,const char *sql,GError **e){return sqlite3_exec(s->db,sql,NULL,NULL,NULL)==SQLITE_OK||fail(e,"Dispatch database operation failed");}
static gboolean safe(const char *path,gboolean dir){
 struct stat st;return !lstat(path,&st)&&st.st_uid==getuid()&&!(st.st_mode&077)&&(dir?S_ISDIR(st.st_mode):S_ISREG(st.st_mode));
}
static gboolean label(const char *v,gsize max){return v&&*v&&strlen(v)<=max&&g_utf8_validate(v,-1,NULL)&&!strchr(v,'\n')&&!strchr(v,'\r');}
gboolean dispatch_destination(const char *url){
 if(!url||strlen(url)>2048)return FALSE;
 /* Exact conversation path only; no credentials, fragments, query or arbitrary hosts. */
 static const char *pattern="\\Ahttps://chatgpt\\.com/(?:g/g-[A-Za-z0-9_-]+/)?c/[A-Za-z0-9_-]{1,128}\\z";
 return g_regex_match_simple(pattern,url,0,0);
}
static gboolean stmt(DispatchStore *s,sqlite3_stmt **q,const char *sql,GError **e){
 return sqlite3_prepare_v2(s->db,sql,-1,q,NULL)==SQLITE_OK||fail(e,"Dispatch statement failed");
}
static void bind(sqlite3_stmt *q,int i,const char *v){sqlite3_bind_text(q,i,v,-1,SQLITE_TRANSIENT);}
static gboolean done(DispatchStore *s,sqlite3_stmt *q,gboolean changed,GError **e){
 int rc=sqlite3_step(q),n=sqlite3_changes(s->db);sqlite3_finalize(q);
 return (rc==SQLITE_DONE&&(!changed||n==1))||fail(e,"Dispatch operation rejected; duplicate, invalid state or unavailable destination");
}
void dispatch_close(DispatchStore *s){if(s->db){sqlite3_close(s->db);s->db=NULL;close(s->lock_fd);s->lock_fd=-1;}}
gboolean dispatch_open(DispatchStore *s,const char *directory,GError **e){
 if(s->db)return TRUE;
 if(g_mkdir_with_parents(directory,0700)||!safe(directory,TRUE))return fail(e,"Unsafe Dispatch directory");
 gchar *path=g_build_filename(directory,"dispatch.sqlite3",NULL);
 int fd=open(path,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600);
 if(fd<0||!safe(path,FALSE)){if(fd>=0)close(fd);g_free(path);return fail(e,"Unsafe Dispatch database");}
 if(flock(fd,LOCK_EX|LOCK_NB)){close(fd);g_free(path);return fail(e,"Dispatch store already open");}
 for(const char **suffix=(const char*[]){"-journal","-wal","-shm",NULL};*suffix;suffix++){
  gchar *p=g_strconcat(path,*suffix,NULL);struct stat st;
  int rc=lstat(p,&st);gboolean ok=rc==0?safe(p,FALSE):errno==ENOENT;g_free(p);
  if(!ok){close(fd);g_free(path);return fail(e,"Unsafe Dispatch journal");}
 }
 int rc=sqlite3_open_v2(path,&s->db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_FULLMUTEX,NULL);g_free(path);
 s->lock_fd=fd;
 if(rc!=SQLITE_OK){if(s->db)dispatch_close(s);else close(fd);return fail(e,"Cannot open Dispatch database");}
 sqlite3_busy_timeout(s->db,1500);
 if(!exec(s,"PRAGMA foreign_keys=ON;PRAGMA trusted_schema=OFF;PRAGMA synchronous=FULL;PRAGMA journal_mode=DELETE;",e))goto bad;
 sqlite3_stmt *q=NULL;if(!stmt(s,&q,"PRAGMA user_version",e))goto bad;
 int version=sqlite3_step(q)==SQLITE_ROW?sqlite3_column_int(q,0):-1;sqlite3_finalize(q);
 if(version<0||version>1){fail(e,"Unsupported Dispatch schema; data retained");goto bad;}
 if(!exec(s,"BEGIN IMMEDIATE;"
 "CREATE TABLE IF NOT EXISTS projects(name TEXT PRIMARY KEY,paused INTEGER NOT NULL DEFAULT 0);"
 "CREATE TABLE IF NOT EXISTS workers(project TEXT NOT NULL REFERENCES projects(name),worker INTEGER NOT NULL CHECK(worker BETWEEN 1 AND 1000),url TEXT NOT NULL UNIQUE,profile TEXT NOT NULL DEFAULT 'normal' CHECK(profile='normal'),PRIMARY KEY(project,worker));"
 "CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY,value TEXT NOT NULL);"
 "CREATE TABLE IF NOT EXISTS batches(id TEXT PRIMARY KEY,project TEXT NOT NULL REFERENCES projects(name),directive TEXT NOT NULL,UNIQUE(project,directive));"
 "CREATE TABLE IF NOT EXISTS jobs(id TEXT PRIMARY KEY,batch TEXT NOT NULL REFERENCES batches(id),project TEXT NOT NULL,worker INTEGER NOT NULL,url TEXT NOT NULL,profile TEXT NOT NULL CHECK(profile='normal'),body TEXT NOT NULL,hash TEXT NOT NULL,state TEXT NOT NULL CHECK(state IN ('queued','reviewing','unknown','confirmed','cancelled')),UNIQUE(project,worker,hash));"
 "INSERT OR IGNORE INTO projects(name) VALUES('Naroth'),('Aether'),('Parallax'),('!Scale'),('Nexio'),('Voramnia'),('Moros');"
 "INSERT OR IGNORE INTO settings VALUES('stopped','0'),('paused','0');"
 "UPDATE jobs SET state='unknown' WHERE state='reviewing';PRAGMA user_version=1;COMMIT;",e))goto bad;
 return TRUE;
bad: sqlite3_exec(s->db,"ROLLBACK",NULL,NULL,NULL);dispatch_close(s);return FALSE;
}
gboolean dispatch_register(DispatchStore *s,const char *project,unsigned worker,const char *url,GError **e){
 if(!label(project,80)||worker<1||worker>1000||!dispatch_destination(url))return fail(e,"Invalid project, worker or exact conversation URL");
 if(!exec(s,"BEGIN IMMEDIATE",e))return FALSE;
 sqlite3_stmt *q=NULL;gboolean ok=stmt(s,&q,"INSERT OR IGNORE INTO projects(name) VALUES(?)",e);
 if(ok){bind(q,1,project);ok=done(s,q,FALSE,e);}
 if(ok)ok=stmt(s,&q,"INSERT INTO workers(project,worker,url) SELECT ?,?,? WHERE NOT EXISTS(SELECT 1 FROM settings WHERE key='prompt_maker' AND value=?) ON CONFLICT(project,worker) DO UPDATE SET url=excluded.url WHERE NOT EXISTS(SELECT 1 FROM jobs WHERE project=excluded.project AND worker=excluded.worker AND state IN ('queued','reviewing','unknown'))",e);
 if(ok){bind(q,1,project);sqlite3_bind_int(q,2,(int)worker);bind(q,3,url);bind(q,4,url);ok=done(s,q,TRUE,e);}
 if(ok)ok=exec(s,"COMMIT",e);
 if(!ok)sqlite3_exec(s->db,"ROLLBACK",NULL,NULL,NULL);
 return ok;
}
gboolean dispatch_prompt_maker(DispatchStore *s,const char *url,GError **e){
 if(!dispatch_destination(url))return fail(e,"Invalid Prompt Maker conversation URL");
 sqlite3_stmt *q=NULL;if(!stmt(s,&q,"INSERT INTO settings(key,value) SELECT 'prompt_maker',? WHERE NOT EXISTS(SELECT 1 FROM workers WHERE url=?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",e))return FALSE;
 bind(q,1,url);bind(q,2,url);return done(s,q,TRUE,e);
}
static void hash_field(GChecksum *sum,const char *value){
 gchar n[32];g_snprintf(n,sizeof n,"%zu:",strlen(value));g_checksum_update(sum,(const guchar*)n,strlen(n));g_checksum_update(sum,(const guchar*)value,strlen(value));
}
gboolean dispatch_enqueue(DispatchStore *s,const DispatchMessage *m,gsize count,GError **e){
 if(!m||!count||count>1000||!label(m[0].project,80)||!label(m[0].directive,128))return fail(e,"Invalid batch");
 GChecksum *sum=g_checksum_new(G_CHECKSUM_SHA256);hash_field(sum,m[0].project);hash_field(sum,m[0].directive);
 gchar *batch=g_strdup(g_checksum_get_string(sum));g_checksum_free(sum);
 gsize total=0;for(gsize i=0;i<count;i++){if(!m[i].text||strlen(m[i].text)>LIMIT||total>16*1024*1024-strlen(m[i].text)){g_free(batch);return fail(e,"Batch exceeds local size limit");}total+=strlen(m[i].text);}
 gboolean nested=!sqlite3_get_autocommit(s->db);
 if(!exec(s,nested?"SAVEPOINT dispatch_enqueue":"BEGIN IMMEDIATE",e)){g_free(batch);return FALSE;}
 sqlite3_stmt *q=NULL;gboolean ok=stmt(s,&q,"INSERT INTO batches VALUES(?,?,?)",e);
 if(ok){bind(q,1,batch);bind(q,2,m[0].project);bind(q,3,m[0].directive);ok=done(s,q,TRUE,e);}
 for(gsize i=0;ok&&i<count;i++){
  const DispatchMessage *x=&m[i];
  if(!x->project||!x->directive||strcmp(x->project,m[0].project)||strcmp(x->directive,m[0].directive)||!x->worker||x->worker>1000||!x->text||!*x->text||strlen(x->text)>LIMIT||!g_utf8_validate(x->text,-1,NULL)){ok=fail(e,"Invalid worker message");break;}
  gchar worker[16];g_snprintf(worker,sizeof worker,"%u",x->worker);
  sum=g_checksum_new(G_CHECKSUM_SHA256);hash_field(sum,x->project);hash_field(sum,worker);hash_field(sum,x->text);gchar *hash=g_strdup(g_checksum_get_string(sum));g_checksum_reset(sum);hash_field(sum,batch);hash_field(sum,worker);gchar *id=g_strdup(g_checksum_get_string(sum));g_checksum_free(sum);
  ok=stmt(s,&q,"INSERT INTO jobs SELECT ?,?,project,worker,url,profile,?,?,'queued' FROM workers WHERE project=? AND worker=?",e);
  if(ok){bind(q,1,id);bind(q,2,batch);bind(q,3,x->text);bind(q,4,hash);bind(q,5,x->project);sqlite3_bind_int(q,6,(int)x->worker);ok=done(s,q,TRUE,e);}
  g_free(id);g_free(hash);
 }
 if(ok)ok=exec(s,nested?"RELEASE dispatch_enqueue":"COMMIT",e);
 if(!ok)sqlite3_exec(s->db,nested?"ROLLBACK TO dispatch_enqueue;RELEASE dispatch_enqueue":"ROLLBACK",NULL,NULL,NULL);
 g_free(batch);return ok;
}
gboolean dispatch_control(DispatchStore *s,const char *action,const char *project,GError **e){
 if(!action)return fail(e,"Invalid control");
 if(!strcmp(action,"stop")){
  gboolean ok=exec(s,"BEGIN IMMEDIATE;UPDATE settings SET value='1' WHERE key='stopped';UPDATE jobs SET state='unknown' WHERE state='reviewing';COMMIT;",e);
  if(!ok)sqlite3_exec(s->db,"ROLLBACK",NULL,NULL,NULL);
  return ok;
 }
 if(!strcmp(action,"reset-stop"))return exec(s,"UPDATE settings SET value='0' WHERE key='stopped'",e);
 if(strcmp(action,"pause")&&strcmp(action,"resume"))return fail(e,"Invalid control");
 if(!project)return exec(s,!strcmp(action,"pause")?"UPDATE settings SET value='1' WHERE key='paused'":"UPDATE settings SET value='0' WHERE key='paused'",e);
 sqlite3_stmt *q=NULL;if(!stmt(s,&q,"UPDATE projects SET paused=? WHERE name=?",e))return FALSE;
 sqlite3_bind_int(q,1,!strcmp(action,"pause"));bind(q,2,project);return done(s,q,TRUE,e);
}
gboolean dispatch_transition(DispatchStore *s,const char *id,const char *action,GError **e){
 if(!id||strlen(id)!=64||!action)return fail(e,"Invalid job");
 const char *sql=NULL;
 if(!strcmp(action,"review"))sql="UPDATE jobs SET state='reviewing' WHERE id=? AND state='queued' AND NOT EXISTS(SELECT 1 FROM settings WHERE key IN ('stopped','paused') AND value='1') AND EXISTS(SELECT 1 FROM projects WHERE name=jobs.project AND paused=0) AND EXISTS(SELECT 1 FROM workers WHERE project=jobs.project AND worker=jobs.worker AND url=jobs.url AND profile=jobs.profile)";
 else if(!strcmp(action,"confirm"))sql="UPDATE jobs SET state='confirmed' WHERE id=? AND state='reviewing'";
 else if(!strcmp(action,"unknown"))sql="UPDATE jobs SET state='unknown' WHERE id=? AND state='reviewing'";
 else if(!strcmp(action,"cancel"))sql="UPDATE jobs SET state='cancelled' WHERE id=? AND state IN ('queued','reviewing','unknown')";
 else return fail(e,"Invalid transition");
 sqlite3_stmt *q=NULL;if(!stmt(s,&q,sql,e))return FALSE;
 bind(q,1,id);return done(s,q,TRUE,e);
}
