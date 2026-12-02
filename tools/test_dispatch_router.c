#define _POSIX_C_SOURCE 200809L
#include "dispatch_router.h"
#include <glib/gstdio.h>
#include <stdio.h>
#include <sys/stat.h>
#define CHECK(x) do{if(!(x)){g_printerr("FAIL line %d: %s (%s)\n",__LINE__,#x,e?e->message:"");return 1;}g_clear_error(&e);}while(0)
static int count(DispatchStore *s){sqlite3_stmt *q=NULL;int n=-1;if(sqlite3_prepare_v2(s->db,"SELECT count(*) FROM jobs",-1,&q,NULL)==SQLITE_OK){if(sqlite3_step(q)==SQLITE_ROW)n=sqlite3_column_int(q,0);sqlite3_finalize(q);}return n;}
static DrPlan *plan(DispatchStore *s,const char *v,GError **e){return dr_plan(s,v,strlen(v),e);}
int main(int argc,char **argv){
 gboolean multi=argc==2&&!strcmp(argv[1],"--atomic");GError *e=NULL;DispatchStore s={0};gchar *root=g_dir_make_tmp("aether-router-XXXXXX",&e);CHECK(root);
 CHECK(dispatch_open(&s,root,&e));
 const char *projects[]={"Naroth","Aether","Parallax","Custom"};
 for(unsigned p=0;p<4;p++)for(unsigned w=1;w<=4;w++){gchar *url=g_strdup_printf("https://chatgpt.com/c/worker-%u-%u",p,w);CHECK(dispatch_register(&s,projects[p],w,url,&e));g_free(url);}
 const char *v="AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: a-1\n\nExact body\nUnicode: \342\230\203\n";
 DrPlan *p=plan(&s,v,&e);CHECK(p&&p->rows->len==4&&count(&s)==0);
 DrRow *r=g_ptr_array_index(p->rows,2);CHECK(r->worker==3&&!strcmp(r->url,"https://chatgpt.com/c/worker-1-3")&&g_str_has_suffix(r->text,"Exact body\nUnicode: \342\230\203\n"));
 gchar *preview=dr_preview(p);CHECK(strstr(preview,"Worker 4")&&strstr(preview,"Queue for owner review only"));g_free(preview);
 CHECK(dr_commit(&s,p,&e)&&count(&s)==4);CHECK(!dr_commit(&s,p,&e)&&count(&s)==4);dr_free(p);
 const char *sel="AETHER-DIRECTIVE/1\nCommand: Continue selected workers\nID: sel-1\nProject: Custom\nWorkers: 4,2\n\nContinue exact";
 p=plan(&s,sel,&e);CHECK(p&&p->rows->len==2);r=g_ptr_array_index(p->rows,0);CHECK(r->worker==2);
 CHECK(dispatch_register(&s,"Custom",2,"https://chatgpt.com/c/custom-replaced",&e));
 CHECK(!dr_commit(&s,p,&e)&&count(&s)==4);dr_free(p);
 p=plan(&s,sel,&e);CHECK(p&&dr_commit(&s,p,&e)&&count(&s)==6);dr_free(p);
 const char *bad[]={"AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: x\nID: y\n\nx","AETHER-DIRECTIVE/1\nCommand: Continue selected workers\nID: x\nProject: Aether\nWorkers: 1,1\n\nx","AETHER-DIRECTIVE/1\nCommand: Continue selected workers\nID: x\nProject: Aether\nWorkers: 99\n\nx","AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: x\nURL: https://evil.test\n\nx","AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: x\n\n \t","AETHER-DIRECTIVE/1\nCommand: Pause all swarms\nID: x\n\npayload","AETHER-DIRECTIVE/1\nCommand: Run shell\nID: x\n\ncmd"};
 for(unsigned i=0;i<G_N_ELEMENTS(bad);i++){p=plan(&s,bad[i],&e);CHECK(!p&&count(&s)==6);}
 p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Run Parallax IPA Swarm\nID: parallax\n\nBuild IPA",&e);CHECK(p&&p->rows->len==4&&!strcmp(((DrRow*)g_ptr_array_index(p->rows,0))->project,"Parallax"));dr_free(p);
 p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Run Naroth Swarm\nID: naroth\n\nBuild Naroth",&e);CHECK(p&&p->rows->len==4);dr_free(p);
 p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: all-1\n\nNext directive",&e);CHECK(p&&p->rows->len==16);
 if(multi){CHECK(dr_commit(&s,p,&e)&&count(&s)==22);CHECK(!dr_commit(&s,p,&e)&&count(&s)==22);}
 else CHECK(!dr_commit(&s,p,&e)&&count(&s)==6);
 dr_free(p);
 if(multi){
  p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Run Naroth Swarm\nID: late-conflict\n\nExisting project batch",&e);CHECK(p&&dr_commit(&s,p,&e));dr_free(p);int previous=count(&s);
  p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: late-conflict\n\nConflicting multi-project batch",&e);CHECK(p&&p->rows->len==16&&!dr_commit(&s,p,&e)&&count(&s)==previous&&sqlite3_get_autocommit(s.db));dr_free(p);
  gchar *h=dr_history(&s,"Aether",&e);CHECK(h&&!strstr(h,"late-conflict"));g_free(h);
 }
 int before=count(&s);
 p=plan(&s,"AETHER-DIRECTIVE/1\nCommand: Pause all swarms\nID: pause\n\n",&e);CHECK(p&&p->pause&&dr_commit(&s,p,&e)&&count(&s)==before);dr_free(p);
 gchar *history=dr_history(&s,"Aether",&e);CHECK(history&&strstr(history,"a-1: 4 jobs"));g_free(history);
 CHECK(dr_inbox_enable(root,&e)&&dr_inbox_enable(root,&e));
 gchar *keypath=g_build_filename(root,DR_KEY_NAME,NULL),*msgpath=g_build_filename(root,DR_MSG_NAME,NULL);gchar *key=NULL;gsize len=0;
 CHECK(g_file_get_contents(keypath,&key,&len,&e)&&len==32);
 const char *body="AETHER-DIRECTIVE/1\nCommand: Run Naroth Swarm\nID: inbox-1\n\nAuthenticated directive";
 gchar *mac=g_compute_hmac_for_data(G_CHECKSUM_SHA256,(guchar*)key,len,(const guchar*)body,strlen(body));
 gchar *envelope=g_strdup_printf("AETHER-INBOX/1\n%s\n%s",mac,body);g_free(mac);g_free(key);
 CHECK(g_file_set_contents(msgpath,envelope,-1,&e)&&chmod(msgpath,0600)==0);
 p=dr_inbox_plan(&s,root,&e);CHECK(p&&p->rows->len==4&&count(&s)==before);
 CHECK(dr_commit(&s,p,&e)&&count(&s)==before+4);dr_free(p);
 p=dr_inbox_plan(&s,root,&e);CHECK(p&&!dr_commit(&s,p,&e)&&count(&s)==before+4);dr_free(p);
 envelope[strlen(envelope)-1]='X';CHECK(g_file_set_contents(msgpath,envelope,-1,&e)&&chmod(msgpath,0600)==0);
 CHECK(!dr_inbox_plan(&s,root,&e));g_free(envelope);
 CHECK(chmod(keypath,0644)==0&&!dr_inbox_plan(&s,root,&e));CHECK(chmod(keypath,0600)==0);
 CHECK(unlink(msgpath)==0&&symlink(keypath,msgpath)==0&&!dr_inbox_plan(&s,root,&e));unlink(msgpath);
 dispatch_close(&s);CHECK(dispatch_open(&s,root,&e)&&count(&s)==before+4);dispatch_close(&s);
 gchar *db=g_build_filename(root,"dispatch.sqlite3",NULL);unlink(db);unlink(keypath);rmdir(root);g_free(db);g_free(keypath);g_free(msgpath);g_free(root);
 puts(multi?"PASS router: atomic 16-worker batch, exact routes, review, replay and inbox":"PASS router: 16-worker preview, legacy atomic refusal, exact routes, review, replay and inbox");return 0;
}
