/* CI-only replay of the production native Workers switching path. */
#define main aether_browser_main
#include "../browser.c"
#undef main
#include <assert.h>

static unsigned expect_stale;
static gboolean passed;
static gboolean measure(gpointer unused){
 (void)unused;
 assert(private_mode&&!wk.handle);
 worker_toggle(NULL,NULL);
 assert(worker_grid&&worker_tabs[0]&&active()==worker_tabs[0]);
 unsigned pending=0;
 for(unsigned i=1;i<=80;i++){
  Tab *t=worker_tabs[i%WORKER_CAPACITY];
  assert(t&&active()!=t&&!t->info_idle);
  info_changed(NULL,NULL,t);assert(t->info_idle);
  worker_select(t);assert(active()==t);
  pending+=t->info_idle!=0;
  /* Leave both builds in the same state before the next repeat. */
  cancel_tab_info(t);
 }
 printf("AETHER_WORKER_METADATA switches=80 redundant_timeouts=%u\n",pending);
 assert(pending==expect_stale);
 worker_exit();assert(!worker_grid&&!wk.handle);
 passed=TRUE;gtk_main_quit();return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
 assert(argc==2);expect_stale=(unsigned)strtoul(argv[1],NULL,10);
 char *args[]={"aether-worker-metadata-test","--private",NULL};
 g_idle_add(measure,NULL);
 int rc=aether_browser_main(2,args);
 return rc?rc:!passed;
}
