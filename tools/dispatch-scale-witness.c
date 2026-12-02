/* Independent test of the actual native Dispatch store. No provider access,
 * no private profile, no browser automation or synthetic delivery receipts. */
#define _POSIX_C_SOURCE 200809L
#include "dispatch_store.h"
#include <glib/gstdio.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

#define OK(call) do { GError *e = NULL; if (!(call)) g_error("%s: %s", #call, e ? e->message : "no error"); g_assert_no_error(e); } while (0)
#define NO(call) do { GError *e = NULL; g_assert_false((call)); g_assert_nonnull(e); g_clear_error(&e); } while (0)
static const char *body = "Synthetic owner directive\nWorker identity: exact\nUnicode: \342\230\203 \360\237\232\200\n";
static const char *names[] = {"Naroth", "Aether", "Parallax", "!Scale", "Nexio", "Voramnia", "Moros", "Test8", "Test9", "Test10", "Test11", "Test12"};

static int count(DispatchStore *s, const char *sql) {
    sqlite3_stmt *q = NULL; g_assert_cmpint(sqlite3_prepare_v2(s->db, sql, -1, &q, NULL), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_step(q), ==, SQLITE_ROW);
    int n = sqlite3_column_int(q, 0); sqlite3_finalize(q); return n;
}
static char *field(DispatchStore *s, const char *sql, const char *param) {
    sqlite3_stmt *q = NULL; g_assert_cmpint(sqlite3_prepare_v2(s->db, sql, -1, &q, NULL), ==, SQLITE_OK);
    if (param) g_assert_cmpint(sqlite3_bind_text(q, 1, param, -1, SQLITE_TRANSIENT), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_step(q), ==, SQLITE_ROW);
    char *v = g_strdup((const char *)sqlite3_column_text(q, 0)); sqlite3_finalize(q); return v;
}
static void sql(DispatchStore *s, const char *q) {
    g_assert_cmpint(sqlite3_exec(s->db, q, NULL, NULL, NULL), ==, SQLITE_OK);
}
static char *directory(void) {
    GError *e = NULL; char *p = g_dir_make_tmp("dispatch-w4-XXXXXX", &e); g_assert_no_error(e); g_assert_nonnull(p); return p;
}
static void cleanup(char *dir) {
    const char *names[] = {"dispatch.sqlite3", "dispatch.sqlite3-journal", "dispatch.sqlite3-wal", "dispatch.sqlite3-shm", NULL};
    for (const char **n = names; *n; n++) {
        char *p = g_build_filename(dir, *n, NULL); if (g_unlink(p)) g_assert_cmpint(errno, ==, ENOENT); g_free(p);
    }
    g_assert_cmpint(g_rmdir(dir), ==, 0); g_free(dir);
}
static void state(DispatchStore *s, const char *id, const char *expected) {
    char *got = field(s, "SELECT state FROM jobs WHERE id=?", id); g_assert_cmpstr(got, ==, expected); g_free(got);
}
static void scale(int n) {
    char *dir = directory(); DispatchStore s = {0};
    OK(dispatch_open(&s, dir, &e));
    gint64 start = g_get_monotonic_time();
    struct rusage a, b; g_assert_cmpint(getrusage(RUSAGE_SELF, &a), ==, 0);
    for (int i = 0; i < n; i++) {
        char *url = g_strdup_printf("https://chatgpt.com/c/synthetic-%d", i);
        OK(dispatch_register(&s, names[i/4], i%4+1, url, &e)); g_free(url);
    }
    gint64 registered = g_get_monotonic_time();
    for (int p = 0; p < n/4; p++) {
        DispatchMessage m[4]; for (int j = 0; j < 4; j++) m[j] = (DispatchMessage){names[p], "synthetic-d1", j+1, body};
        OK(dispatch_enqueue(&s, m, 4, &e));
    }
    gint64 enqueued = g_get_monotonic_time(); g_assert_cmpint(getrusage(RUSAGE_SELF, &b), ==, 0);
    g_assert_cmpint(count(&s, "SELECT count(*) FROM workers"), ==, n);
    g_assert_cmpint(count(&s, "SELECT count(*) FROM jobs WHERE state='queued' AND profile='normal'"), ==, n);
    g_assert_cmpint(count(&s, "SELECT count(DISTINCT url) FROM jobs"), ==, n);
    g_assert_cmpint(count(&s, "SELECT count(*) FROM jobs j JOIN workers w USING(project,worker) WHERE j.url=w.url AND j.profile=w.profile"), ==, n);
    sqlite3_stmt *q = NULL;
    g_assert_cmpint(sqlite3_prepare_v2(s.db, "SELECT body FROM jobs", -1, &q, NULL), ==, SQLITE_OK);
    int rows = 0; while (sqlite3_step(q) == SQLITE_ROW) {
        g_assert_cmpint(sqlite3_column_bytes(q, 0), ==, strlen(body));
        g_assert_cmpmem(sqlite3_column_text(q, 0), sqlite3_column_bytes(q, 0), body, strlen(body)); rows++;
    }
    sqlite3_finalize(q); g_assert_cmpint(rows, ==, n);
    DispatchMessage m = {names[0], "synthetic-d1", 1, body};
    NO(dispatch_enqueue(&s, &m, 1, &e)); g_assert_cmpint(count(&s, "SELECT count(*) FROM jobs"), ==, n);
    m.directive = "same-content-new-batch"; NO(dispatch_enqueue(&s, &m, 1, &e));
    g_assert_cmpint(count(&s, "SELECT count(*) FROM batches"), ==, n/4);
    DispatchMessage invalid[2] = {{names[0], "atomic-bad", 1, "different"}, {names[0], "atomic-bad", 999, "missing worker"}};
    NO(dispatch_enqueue(&s, invalid, 2, &e));
    g_assert_cmpint(count(&s, "SELECT count(*) FROM jobs"), ==, n);
    g_assert_cmpint(count(&s, "SELECT count(*) FROM batches"), ==, n/4);
    NO(dispatch_register(&s, "Other", 1, "https://chatgpt.com/c/synthetic-0", &e));
    NO(dispatch_register(&s, names[0], 1, "https://chatgpt.com/c/reassigned", &e));
    NO(dispatch_prompt_maker(&s, "https://chatgpt.com/c/synthetic-0", &e));
    OK(dispatch_prompt_maker(&s, "https://chatgpt.com/c/synthetic-prompt-maker", &e));
    NO(dispatch_register(&s, "Other", 1, "https://chatgpt.com/c/synthetic-prompt-maker", &e));
    char *id = field(&s, "SELECT id FROM jobs WHERE url='https://chatgpt.com/c/synthetic-0'", NULL);
    char *second = field(&s, "SELECT id FROM jobs WHERE url='https://chatgpt.com/c/synthetic-1'", NULL);
    OK(dispatch_control(&s, "pause", names[0], &e));
    NO(dispatch_transition(&s, id, "review", &e));
    if (n>4) {
        char *other = field(&s, "SELECT id FROM jobs WHERE url='https://chatgpt.com/c/synthetic-4'", NULL);
        OK(dispatch_transition(&s, other, "review", &e)); OK(dispatch_transition(&s, other, "cancel", &e));
        state(&s, other, "cancelled"); g_free(other);
    }
    OK(dispatch_control(&s, "resume", names[0], &e)); OK(dispatch_control(&s, "pause", NULL, &e));
    NO(dispatch_transition(&s, id, "review", &e)); OK(dispatch_control(&s, "resume", NULL, &e));
    OK(dispatch_transition(&s, id, "review", &e)); NO(dispatch_transition(&s, id, "review", &e));
    OK(dispatch_control(&s, "stop", NULL, &e)); state(&s, id, "unknown");
    NO(dispatch_transition(&s, second, "review", &e));
    OK(dispatch_control(&s, "reset-stop", NULL, &e));
    OK(dispatch_transition(&s, second, "review", &e));
    dispatch_close(&s); OK(dispatch_open(&s, dir, &e));
    state(&s, second, "unknown"); NO(dispatch_transition(&s, second, "review", &e));
    OK(dispatch_transition(&s, second, "cancel", &e)); state(&s, second, "cancelled");
    NO(dispatch_transition(&s, second, "review", &e));
    g_assert_cmpint(count(&s, "SELECT count(*) FROM jobs"), ==, n);
    char *integrity = field(&s, "PRAGMA integrity_check", NULL); g_assert_cmpstr(integrity, ==, "ok"); g_free(integrity);
    double cpu = (b.ru_utime.tv_sec-a.ru_utime.tv_sec)+(b.ru_utime.tv_usec-a.ru_utime.tv_usec)/1e6+
                 (b.ru_stime.tv_sec-a.ru_stime.tv_sec)+(b.ru_stime.tv_usec-a.ru_stime.tv_usec)/1e6;
    char *dbpath = g_build_filename(dir, "dispatch.sqlite3", NULL); struct stat st;
    g_assert_cmpint(stat(dbpath, &st), ==, 0); g_assert_cmpint(st.st_mode & 077, ==, 0);
    printf("{\"workers\":%d,\"register_ms\":%.3f,\"enqueue_ms\":%.3f,\"cpu_seconds\":%.6f,\"process_peak_rss_kib\":%ld,\"database_bytes\":%lld,\"scope\":\"native store only; no browser delivery\"}\n",
           n,(registered-start)/1000.0,(enqueued-registered)/1000.0,cpu,b.ru_maxrss,(long long)st.st_size);
    g_free(dbpath); g_free(id); g_free(second); dispatch_close(&s); cleanup(dir);
}
static void faults(void) {
    DispatchStore s = {0}; char *dir = directory();
    OK(dispatch_open(&s, dir, &e)); sql(&s, "PRAGMA user_version=999"); dispatch_close(&s);
    NO(dispatch_open(&s, dir, &e)); g_assert_null(s.db); cleanup(dir);
    dir=directory(); char *path=g_build_filename(dir,"dispatch.sqlite3",NULL);
    g_assert_true(g_file_set_contents(path,"not SQLite",-1,NULL)); g_assert_cmpint(g_chmod(path,0600),==,0);
    NO(dispatch_open(&s,dir,&e)); g_assert_null(s.db);
    char *raw=NULL; g_assert_true(g_file_get_contents(path,&raw,NULL,NULL));g_assert_cmpstr(raw,==,"not SQLite");g_free(raw);
    g_free(path);cleanup(dir);
    dir=directory(); path=g_build_filename(dir,"dispatch.sqlite3",NULL);
    g_assert_cmpint(symlink("/dev/null",path),==,0);NO(dispatch_open(&s,dir,&e));g_free(path);cleanup(dir);
    dir=directory();path=g_build_filename(dir,"dispatch.sqlite3-journal",NULL);
    g_assert_cmpint(symlink("/dev/null",path),==,0);NO(dispatch_open(&s,dir,&e));g_free(path);cleanup(dir);
    dir=directory();g_assert_cmpint(g_chmod(dir,0755),==,0);NO(dispatch_open(&s,dir,&e));cleanup(dir);
    const char *bad[]={"http://chatgpt.com/c/x","https://chatgpt.com.evil/c/x","https://chatgpt.com/c/x?redirect=x","https://chatgpt.com/c/x#fragment","https://user@chatgpt.com/c/x","https://chatgpt.com/c/../x","https://chatgpt.com/c/%78","https://chatgpt.com/c/x\n",NULL};
    for(const char **u=bad;*u;u++)g_assert_false(dispatch_destination(*u));
    g_assert_true(dispatch_destination("https://chatgpt.com/c/synthetic-1"));
    puts("{\"faults\":\"passed\",\"scope\":\"corrupt and unsupported database retained; unsafe paths and URI forms rejected\"}");
}
/* Independent negative control: opening another connection while review is
 * active must not silently change the first instance's delivery outcome. */
static int concurrent_review(void) {
    DispatchStore a={0},b={0};char *dir=directory();OK(dispatch_open(&a,dir,&e));
    OK(dispatch_register(&a,"Aether",1,"https://chatgpt.com/c/synthetic-1",&e));
    DispatchMessage m={"Aether","concurrent",1,body};OK(dispatch_enqueue(&a,&m,1,&e));
    char *id=field(&a,"SELECT id FROM jobs",NULL);OK(dispatch_transition(&a,id,"review",&e));
    GError *e=NULL;gboolean opened=dispatch_open(&b,dir,&e);
    char *got=field(&a,"SELECT state FROM jobs WHERE id=?",id);
    gboolean good=!strcmp(got,"reviewing");
    printf("{\"concurrent_open\":%s,\"active_review_preserved\":%s,\"state\":\"%s\"}\n",opened?"true":"false",good?"true":"false",got);
    g_clear_error(&e);g_free(got);g_free(id);dispatch_close(&b);dispatch_close(&a);cleanup(dir);return good?0:1;
}
/* Hard process exit, not a graceful close: persisted review becomes unknown;
 * queued sibling remains queued; reopening does not replay either job. */
static void crash_recovery(void) {
    char *dir=directory();int ready[2];g_assert_cmpint(pipe(ready),==,0);
    pid_t pid=fork();g_assert_cmpint(pid,>=,0);
    if(pid==0){
        close(ready[0]);DispatchStore s={0};OK(dispatch_open(&s,dir,&e));
        OK(dispatch_register(&s,"Aether",1,"https://chatgpt.com/c/crash-1",&e));
        OK(dispatch_register(&s,"Aether",2,"https://chatgpt.com/c/crash-2",&e));
        DispatchMessage m[2]={{"Aether","crash",1,body},{"Aether","crash",2,body}};
        OK(dispatch_enqueue(&s,m,2,&e));char *id=field(&s,"SELECT id FROM jobs WHERE worker=1",NULL);
        OK(dispatch_transition(&s,id,"review",&e));g_free(id);
        g_assert_cmpint(write(ready[1],"x",1),==,1);close(ready[1]);for(;;)pause();
    }
    close(ready[1]);char byte;alarm(10);g_assert_cmpint(read(ready[0],&byte,1),==,1);alarm(0);close(ready[0]);
    g_assert_cmpint(kill(pid,SIGKILL),==,0);int status=0;g_assert_cmpint(waitpid(pid,&status,0),==,pid);g_assert_true(WIFSIGNALED(status));g_assert_cmpint(WTERMSIG(status),==,SIGKILL);
    DispatchStore s={0};OK(dispatch_open(&s,dir,&e));
    char *one=field(&s,"SELECT id FROM jobs WHERE worker=1",NULL),*two=field(&s,"SELECT id FROM jobs WHERE worker=2",NULL);
    state(&s,one,"unknown");state(&s,two,"queued");NO(dispatch_transition(&s,one,"review",&e));OK(dispatch_transition(&s,two,"review",&e));OK(dispatch_transition(&s,two,"confirm",&e));state(&s,two,"confirmed");
    g_free(one);g_free(two);dispatch_close(&s);cleanup(dir);
    puts("{\"hard_kill_recovery\":\"passed\",\"unknown_replay_refused\":true,\"queued_sibling_preserved\":true}");
}
int main(int argc,char **argv) {
    if(argc==2&&!strcmp(argv[1],"--concurrent"))return concurrent_review();
    if(argc==2&&!strcmp(argv[1],"--crash")){crash_recovery();return 0;}
    if(argc==2&&!strcmp(argv[1],"--faults")){faults();return 0;}
    if(argc!=2)return 2;
    int n=atoi(argv[1]);if(n!=4&&n!=16&&n!=24&&n!=48)return 2;
    scale(n);return 0;
}
