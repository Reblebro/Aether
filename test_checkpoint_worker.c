#include "checkpoint_worker.h"
#include <assert.h>
#include <stdio.h>
#include <glib/gstdio.h>
static GMutex lock;static GCond cond;static int count;static gboolean entered,release;static char result[128];
static int slow_write(const char *path,const char *const *urls,size_t n,size_t selected){
 (void)path;assert(n==1&&selected==0);
 g_mutex_lock(&lock);count++;if(count==1){entered=TRUE;g_cond_signal(&cond);while(!release)g_cond_wait(&cond,&lock);}
 g_strlcpy(result,urls[0],sizeof result);g_mutex_unlock(&lock);return 1;
}
static CheckpointSnapshot *snapshot(const char *url){return checkpoint_snapshot(&url,1,0);}
int main(void){
 CheckpointQueue q={.path="test",.write=slow_write};
 assert(checkpoint_submit(&q,snapshot("https://example.com/one")));
 g_mutex_lock(&lock);while(!entered)g_cond_wait(&cond,&lock);g_mutex_unlock(&lock);
 /* Deliberately blocked disk writer: UI-equivalent submissions must return
  * before the blocked write is released. Keep only the latest snapshot. */
 assert(checkpoint_submit(&q,snapshot("https://example.com/two")));
 assert(checkpoint_submit(&q,snapshot("https://example.com/three")));
 assert(!checkpoint_submit(&q,snapshot("https://example.com/three")));
 g_mutex_lock(&lock);release=TRUE;g_cond_signal(&cond);g_mutex_unlock(&lock);
 checkpoint_drain(&q);assert(count==2&&!strcmp(result,"https://example.com/three"));
 assert(!checkpoint_submit(&q,snapshot("https://example.com/three")));
 assert(checkpoint_flush(&q,snapshot("https://example.com/final")));
 assert(count==3&&!strcmp(result,"https://example.com/final"));
 checkpoint_clear(&q);g_mutex_clear(&lock);g_cond_clear(&cond);
 puts("PASS blocked storage does not block submissions; latest snapshot wins; shutdown is durable");
 GError *error=NULL;char *dir=g_dir_make_tmp("aether-checkpoint-test-XXXXXX",&error);assert(dir&&!error);
 char *path=g_build_filename(dir,"checkpoint.txt",NULL);CheckpointQueue disk={.path=path,.write=save_checkpoint};
 const char *urls[]={"https://example.com/first","","https://example.com/last"};
 assert(checkpoint_submit(&disk,checkpoint_snapshot(urls,3,2)));
 checkpoint_drain(&disk);
 char readback[3][URL_MAX];size_t selected=0;
 assert(read_checkpoint(path,readback,3,&selected)==3&&selected==2&&!strcmp(readback[0],urls[0])&&!readback[1][0]&&!strcmp(readback[2],urls[2]));
 assert(checkpoint_flush(&disk,checkpoint_snapshot(urls,3,1)));
 assert(read_checkpoint(path,readback,3,&selected)==3&&selected==1);
 checkpoint_clear(&disk);assert(g_remove(path)==0&&g_rmdir(dir)==0);g_free(path);g_free(dir);
 puts("PASS real atomic checkpoint preserves blank tabs, order and active selection");
 return 0;
}
