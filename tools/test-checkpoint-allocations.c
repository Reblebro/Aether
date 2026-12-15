/* Allocation count on the real snapshot path, with the exact same fixtures
 * compiled against the baseline and candidate headers. */
#include <assert.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t allocations;
static void *count_alloc(gsize bytes){allocations++;return g_malloc(bytes);}
static void *count_zero(gsize bytes){allocations++;return g_malloc0(bytes);}
static char *count_strdup(const char *in){allocations++;return g_strdup(in);}
#undef g_new0
#undef g_strdup
#undef g_malloc
#define g_new0(type,n) ((type *)count_zero(sizeof(type)*(n)))
#define g_strdup(x) count_strdup(x)
#define g_malloc(x) count_alloc(x)
#include "checkpoint_worker.h"
#undef g_new0
#undef g_strdup
#undef g_malloc

int main(int argc,char **argv){
 assert(argc==2);
 const size_t expected=(size_t)strtoull(argv[1],NULL,10);
 char originals[TAB_MAX][100];const char *urls[TAB_MAX];
 for(size_t i=0;i<TAB_MAX;i++){
  snprintf(originals[i],sizeof originals[i],"https://example.invalid/chat/%zu",i);
  urls[i]=i%7?originals[i]:NULL;
 }
 (void)&count_alloc;(void)&count_zero;(void)&count_strdup;
 assert(!checkpoint_snapshot(urls,0,0));
 assert(!checkpoint_snapshot(urls,TAB_MAX+1,0));
 assert(!checkpoint_snapshot(urls,TAB_MAX,TAB_MAX));
 const gint64 started=g_get_monotonic_time();
 for(unsigned run=0;run<1000;run++){
  allocations=0;
  CheckpointSnapshot *s=checkpoint_snapshot(urls,TAB_MAX,TAB_MAX-1);
  assert(s&&s->count==TAB_MAX&&s->index==TAB_MAX-1&&s->urls[TAB_MAX]==NULL);
  assert(allocations==expected);
  for(size_t i=0;i<TAB_MAX;i++)assert(!strcmp(s->urls[i],urls[i]?urls[i]:""));
  originals[1][0]='X';assert(s->urls[1][0]=='h');originals[1][0]='h';
  checkpoint_free(s);
 }
 printf("CHECKPOINT_SNAPSHOT tabs=%u allocations=%zu iterations=1000 elapsed_ms=%.3f\n",
        (unsigned)TAB_MAX,expected,(g_get_monotonic_time()-started)/1000.);
 return 0;
}
