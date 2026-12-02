#include "dispatch_store.h"
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <string.h>
static int count(DispatchStore *s,const char *sql){sqlite3_stmt *q=NULL;g_assert_cmpint(sqlite3_prepare_v2(s->db,sql,-1,&q,NULL),==,SQLITE_OK);g_assert_cmpint(sqlite3_step(q),==,SQLITE_ROW);int n=sqlite3_column_int(q,0);sqlite3_finalize(q);return n;}
static gchar *first(DispatchStore *s){sqlite3_stmt *q=NULL;g_assert_cmpint(sqlite3_prepare_v2(s->db,"SELECT id FROM jobs ORDER BY rowid",-1,&q,NULL),==,SQLITE_OK);g_assert_cmpint(sqlite3_step(q),==,SQLITE_ROW);gchar *v=g_strdup((const char*)sqlite3_column_text(q,0));sqlite3_finalize(q);return v;}
static void test_queue(void){
 GError *e=NULL;gchar *dir=g_dir_make_tmp("dispatch-test-XXXXXX",&e);g_assert_no_error(e);DispatchStore s={0};g_assert_true(dispatch_open(&s,dir,&e));g_assert_no_error(e);
 g_assert_cmpint(count(&s,"SELECT count(*) FROM projects"),==,7);
 DispatchStore rival={0};g_assert_false(dispatch_open(&rival,dir,&e));g_clear_error(&e);
 const char *bad[]={"http://chatgpt.com/c/a","https://chatgpt.com.evil.example/c/a","https://chatgpt.com/c/a?x=1","https://chatgpt.com/c/a#x","https://x@chatgpt.com/c/a","https://chatgpt.com/g/g-foo/c/a/","https://chatgpt.com/c/%2e%2e"};
 for(unsigned i=0;i<G_N_ELEMENTS(bad);i++)g_assert_false(dispatch_destination(bad[i]));
 g_assert_true(dispatch_destination("https://chatgpt.com/g/g-project-abc/c/conversation-1"));
 const unsigned sizes[]={4,16,24,48};
 for(unsigned k=0;k<G_N_ELEMENTS(sizes);k++){
  gchar *project=g_strdup_printf("Fixture%u",sizes[k]);DispatchMessage *m=g_new0(DispatchMessage,sizes[k]);GPtrArray *texts=g_ptr_array_new_with_free_func(g_free);
  for(unsigned i=0;i<sizes[k];i++){gchar *url=g_strdup_printf("https://chatgpt.com/c/fixture-%u-%u",sizes[k],i);g_assert_true(dispatch_register(&s,project,i+1,url,&e));g_free(url);gchar *body=g_strdup_printf("Worker %u\nUnicode: π 🚀\nExact text",i+1);g_ptr_array_add(texts,body);m[i]=(DispatchMessage){project,"fixture-directive",i+1,body};}
  g_assert_true(dispatch_enqueue(&s,m,sizes[k],&e));g_assert_false(dispatch_enqueue(&s,m,sizes[k],&e));g_clear_error(&e);
  g_free(m);g_ptr_array_unref(texts);g_free(project);
 }
 g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs"),==,92);
 g_assert_false(dispatch_register(&s,"other",1,"https://chatgpt.com/c/fixture-4-0",&e));g_clear_error(&e);
 g_assert_false(dispatch_prompt_maker(&s,"https://chatgpt.com/c/fixture-4-0",&e));g_clear_error(&e);
 g_assert_true(dispatch_prompt_maker(&s,"https://chatgpt.com/c/prompt-maker",&e));
 g_assert_false(dispatch_register(&s,"other",1,"https://chatgpt.com/c/prompt-maker",&e));g_clear_error(&e);
 DispatchMessage incomplete[]={{"Fixture4","atomic-failure",1,"first"},{"Fixture4","atomic-failure",999,"missing"}};
 g_assert_false(dispatch_enqueue(&s,incomplete,2,&e));g_clear_error(&e);g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs"),==,92);
 /* Router may atomically enqueue multiple project batches under one transaction. */
 DispatchMessage multiA={"Fixture4","multi-a",1,"atomic A"},multiB={"Fixture16","multi-b",1,"atomic B"};
 g_assert_cmpint(sqlite3_exec(s.db,"BEGIN IMMEDIATE",NULL,NULL,NULL),==,SQLITE_OK);
 g_assert_true(dispatch_enqueue(&s,&multiA,1,&e));g_assert_true(dispatch_enqueue(&s,&multiB,1,&e));
 g_assert_false(dispatch_enqueue(&s,&multiB,1,&e));g_clear_error(&e);
 g_assert_false(sqlite3_get_autocommit(s.db));
 g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs"),==,94);
 g_assert_cmpint(sqlite3_exec(s.db,"ROLLBACK",NULL,NULL,NULL),==,SQLITE_OK);
 g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs"),==,92);
 gchar *id=first(&s);g_assert_true(dispatch_control(&s,"pause","Fixture4",&e));g_assert_false(dispatch_transition(&s,id,"review",&e));g_clear_error(&e);
 g_assert_true(dispatch_control(&s,"resume","Fixture4",&e));g_assert_true(dispatch_control(&s,"pause",NULL,&e));g_assert_false(dispatch_transition(&s,id,"review",&e));g_clear_error(&e);
 g_assert_true(dispatch_control(&s,"resume",NULL,&e));g_assert_true(dispatch_transition(&s,id,"review",&e));g_assert_false(dispatch_transition(&s,id,"review",&e));g_clear_error(&e);
 g_assert_false(dispatch_register(&s,"Fixture4",1,"https://chatgpt.com/c/rebound",&e));g_clear_error(&e);
 dispatch_close(&s);g_assert_true(dispatch_open(&s,dir,&e));g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs WHERE state='unknown'"),==,1);g_assert_false(dispatch_transition(&s,id,"review",&e));g_clear_error(&e);g_assert_false(dispatch_transition(&s,id,"confirm",&e));g_clear_error(&e);
 g_assert_true(dispatch_transition(&s,id,"cancel",&e));g_assert_true(dispatch_control(&s,"stop",NULL,&e));g_assert_true(dispatch_control(&s,"resume",NULL,&e));g_assert_cmpint(count(&s,"SELECT count(*) FROM settings WHERE key='stopped' AND value='1'"),==,1);
 dispatch_close(&s);g_assert_true(dispatch_open(&s,dir,&e));g_assert_cmpint(count(&s,"SELECT count(*) FROM jobs"),==,92);g_assert_cmpint(count(&s,"SELECT count(*) FROM settings WHERE key='stopped' AND value='1'"),==,1);
 g_assert_true(dispatch_control(&s,"reset-stop",NULL,&e));g_assert_true(dispatch_register(&s,"Fixture4",1,"https://chatgpt.com/c/rebound",&e));
 gchar *path=g_build_filename(dir,"dispatch.sqlite3",NULL);struct stat st;g_assert_cmpint(g_stat(path,&st),==,0);g_assert_cmpint(st.st_mode&077,==,0);
 dispatch_close(&s);g_remove(path);g_rmdir(dir);g_free(path);g_free(id);g_free(dir);g_assert_no_error(e);
 g_test_message("92 jobs persisted across 4/16/24/48-worker cohorts; no browser delivery claimed");
}
int main(int argc,char **argv){g_test_init(&argc,&argv,NULL);g_test_add_func("/dispatch/registry-queue",test_queue);return g_test_run();}
