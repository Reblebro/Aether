#ifndef AETHER_CHECKPOINT_WORKER_H
#define AETHER_CHECKPOINT_WORKER_H
#include <glib.h>
#include <string.h>
#include "core.h"

/* GTK owns the tab model. The worker receives immutable URL snapshots only.
 * One in-flight write and one replaceable pending snapshot bound both memory
 * and outstanding storage work. Atomic persistence remains core.c's job. */
typedef int (*CheckpointWriter)(const char *,const char *const *,size_t,size_t);
typedef struct {size_t count,index;char **urls;} CheckpointSnapshot;
typedef struct {
 GMutex lock;GThread *thread;gboolean running;
 CheckpointSnapshot *active,*pending,*durable;
 const char *path;CheckpointWriter write;
} CheckpointQueue;
static inline CheckpointSnapshot *checkpoint_snapshot(const char *const *urls,size_t n,size_t index){
 if(!n||n>TAB_MAX||index>=n)return NULL;
 /* The UI thread hands off one owned block: header, aligned pointer table
  * and copied URL bytes. The worker still never reads GTK-owned memory. */
 size_t lengths[TAB_MAX],bytes=sizeof(CheckpointSnapshot)+(n+1)*sizeof(char *);
 for(size_t i=0;i<n;i++){
  lengths[i]=urls[i]?strlen(urls[i])+1:1;
  if(lengths[i]>G_MAXSIZE-bytes)return NULL;
  bytes+=lengths[i];
 }
 CheckpointSnapshot *s=g_malloc(bytes);
 s->count=n;s->index=index;s->urls=(char **)(s+1);
 char *data=(char *)(s->urls+n+1);
 for(size_t i=0;i<n;i++){
  s->urls[i]=data;memcpy(data,urls[i]?urls[i]:"",lengths[i]);data+=lengths[i];
 }
 s->urls[n]=NULL;
 return s;
}
static inline void checkpoint_free(CheckpointSnapshot *s){g_free(s);}
static inline gboolean checkpoint_equal(const CheckpointSnapshot *a,const CheckpointSnapshot *b){
 if(!a||!b||a->count!=b->count||a->index!=b->index)return FALSE;
 for(size_t i=0;i<a->count;i++)if(strcmp(a->urls[i],b->urls[i]))return FALSE;
 return TRUE;
}
static inline gpointer checkpoint_run(gpointer data){
 CheckpointQueue *q=data;
 for(;;){
  g_mutex_lock(&q->lock);
  CheckpointSnapshot *s=q->pending;q->pending=NULL;q->active=s;
  if(!s){q->running=FALSE;g_mutex_unlock(&q->lock);return NULL;}
  g_mutex_unlock(&q->lock);
  int ok=q->write(q->path,(const char *const *)s->urls,s->count,s->index);
  g_mutex_lock(&q->lock);q->active=NULL;
  if(ok){checkpoint_free(q->durable);q->durable=s;}
  else{checkpoint_free(s);g_printerr("Aether: background checkpoint not saved.\n");}
  g_mutex_unlock(&q->lock);
 }
}
/* Called only by the GTK thread. No worker ever reads GTK objects. */
static inline gboolean checkpoint_submit(CheckpointQueue *q,CheckpointSnapshot *s){
 if(!s)return FALSE;
 g_mutex_lock(&q->lock);
 if((q->running&&checkpoint_equal(q->pending,s))||(!q->pending&&!q->active&&checkpoint_equal(q->durable,s))){
  g_mutex_unlock(&q->lock);checkpoint_free(s);return FALSE;
 }
 if(checkpoint_equal(q->active,s)){
  checkpoint_free(q->pending);q->pending=NULL;
  g_mutex_unlock(&q->lock);checkpoint_free(s);return FALSE;
 }
 checkpoint_free(q->pending);q->pending=s;
 if(!q->running){
  /* A completed worker no longer owns the mutex; join only after it exits
   * the locked section. No I/O is in progress in this branch. */
  if(q->thread){g_thread_join(q->thread);q->thread=NULL;}
  q->running=TRUE;
  GError *error=NULL;q->thread=g_thread_try_new("aether-checkpoint",checkpoint_run,q,&error);
  if(!q->thread){q->running=FALSE;g_printerr("Aether: checkpoint worker unavailable: %s\n",error?error->message:"unknown");g_clear_error(&error);}
 }
 g_mutex_unlock(&q->lock);
 return TRUE;
}
static inline void checkpoint_drain(CheckpointQueue *q){
 if(q->thread){g_thread_join(q->thread);q->thread=NULL;}
 /* Thread creation failure: finish the bounded pending snapshot on close. */
 if(q->pending)checkpoint_run(q);
}
static inline gboolean checkpoint_flush(CheckpointQueue *q,CheckpointSnapshot *s){
 if(!s)return FALSE;
 checkpoint_drain(q);
 /* Final synchronous write happens only on explicit exit/update. Retrying a
  * failed checkpoint is safe; earlier worker writes cannot race this one. */
 gboolean ok=checkpoint_equal(q->durable,s)||q->write(q->path,(const char *const *)s->urls,s->count,s->index);
 if(ok){checkpoint_free(q->durable);q->durable=s;}else checkpoint_free(s);
 return ok;
}
static inline void checkpoint_clear(CheckpointQueue *q){
 checkpoint_drain(q);checkpoint_free(q->durable);q->durable=NULL;g_mutex_clear(&q->lock);
}
#endif
