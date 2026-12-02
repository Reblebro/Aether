#ifndef AETHER_DISPATCH_STORE_H
#define AETHER_DISPATCH_STORE_H
#include <glib.h>
#include <sqlite3.h>
typedef struct {sqlite3 *db;int lock_fd;} DispatchStore;
typedef struct {const char *project,*directive;unsigned worker;const char *text;} DispatchMessage;
gboolean dispatch_open(DispatchStore *s,const char *directory,GError **error);
void dispatch_close(DispatchStore *s);
gboolean dispatch_destination(const char *url);
gboolean dispatch_register(DispatchStore *s,const char *project,unsigned worker,const char *url,GError **error);
gboolean dispatch_prompt_maker(DispatchStore *s,const char *url,GError **error);
gboolean dispatch_enqueue(DispatchStore *s,const DispatchMessage *messages,gsize count,GError **error);
gboolean dispatch_control(DispatchStore *s,const char *action,const char *project,GError **error);
gboolean dispatch_transition(DispatchStore *s,const char *id,const char *action,GError **error);
#endif
