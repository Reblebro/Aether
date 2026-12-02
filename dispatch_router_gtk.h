#ifndef AETHER_DISPATCH_ROUTER_GTK_H
#define AETHER_DISPATCH_ROUTER_GTK_H
/* W1 may include this after GTK and dispatch_store.h.
 * All actions run in the native normal-profile owner panel; no web content access. */
#include <gtk/gtk.h>
#include "dispatch_router.h"
static inline void dr_ui_notice(GtkWindow *parent,const char *message){
 GtkWidget *d=gtk_message_dialog_new(parent,GTK_DIALOG_MODAL,GTK_MESSAGE_INFO,GTK_BUTTONS_CLOSE,"%s",message);gtk_dialog_run(GTK_DIALOG(d));gtk_widget_destroy(d);
}
static inline GtkWidget *dr_ui_view(GtkWidget *box,gboolean editable){
 GtkWidget *sc=gtk_scrolled_window_new(NULL,NULL),*view=gtk_text_view_new();gtk_text_view_set_editable(GTK_TEXT_VIEW(view),editable);gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);
 gtk_container_add(GTK_CONTAINER(sc),view);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,6);return view;
}
typedef struct {const DrPlan *plan;GtkWidget *dest,*body;} DrUiPreview;
static inline void dr_ui_row(GtkComboBox *combo,gpointer data){
 DrUiPreview *p=data;int index=gtk_combo_box_get_active(combo);if(index<0||(guint)index>=p->plan->rows->len)return;
 DrRow *r=g_ptr_array_index(p->plan->rows,(guint)index);
 gtk_label_set_text(GTK_LABEL(p->dest),r->url);gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(p->body)),r->text,-1);
}
static inline gboolean dr_ui_review(GtkWindow *parent,const DrPlan *p){
 GtkWidget *d=gtk_dialog_new_with_buttons(p->pause?"Review pause request":"Review routed directive",parent,GTK_DIALOG_MODAL,"Cancel",GTK_RESPONSE_CANCEL,p->pause?"Pause all":"Queue for review",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d));
 gchar *summary=p->pause?g_strdup("Pause every project without cancelling existing jobs. No message will be sent."):g_strdup_printf("%u registered destinations. Review each exact message and destination using the selector. Queue only; no automatic submission.",p->rows->len);
 GtkWidget *label=gtk_label_new(summary);g_free(summary);gtk_label_set_line_wrap(GTK_LABEL(label),TRUE);gtk_box_pack_start(GTK_BOX(box),label,FALSE,FALSE,6);
 DrUiPreview state={p,NULL,NULL};
 if(!p->pause){
  GtkWidget *combo=gtk_combo_box_text_new();
  for(guint i=0;i<p->rows->len;i++){DrRow *r=g_ptr_array_index(p->rows,i);gchar *name=g_strdup_printf("%s / Worker %u",r->project,r->worker);gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo),name);g_free(name);}
  gtk_box_pack_start(GTK_BOX(box),combo,FALSE,FALSE,4);
  state.dest=gtk_label_new("");gtk_label_set_selectable(GTK_LABEL(state.dest),TRUE);gtk_label_set_line_wrap(GTK_LABEL(state.dest),TRUE);gtk_box_pack_start(GTK_BOX(box),state.dest,FALSE,FALSE,4);
  state.body=dr_ui_view(box,FALSE);g_signal_connect(combo,"changed",G_CALLBACK(dr_ui_row),&state);gtk_combo_box_set_active(GTK_COMBO_BOX(combo),0);
 }
 gtk_window_set_default_size(GTK_WINDOW(d),700,p->pause?180:500);gtk_widget_show_all(box);gboolean approved=gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK;gtk_widget_destroy(d);return approved;
}
static inline void dr_ui_history(GtkWindow *parent,DispatchStore *store){
 GtkWidget *d=gtk_dialog_new_with_buttons("Project directive history",parent,GTK_DIALOG_MODAL,"Close",GTK_RESPONSE_CLOSE,"View",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*projects=gtk_combo_box_text_new();sqlite3_stmt *q=NULL;
 if(sqlite3_prepare_v2(store->db,"SELECT name FROM projects ORDER BY name",-1,&q,NULL)!=SQLITE_OK){gtk_widget_destroy(d);dr_ui_notice(parent,"Project registry unavailable");return;}
 while(sqlite3_step(q)==SQLITE_ROW)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(projects),(const char*)sqlite3_column_text(q,0));
 sqlite3_finalize(q);gtk_combo_box_set_active(GTK_COMBO_BOX(projects),0);gtk_box_pack_start(GTK_BOX(box),projects,FALSE,FALSE,4);gtk_widget_show_all(box);
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){
  gchar *project=gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(projects));GError *e=NULL;gchar *history=dr_history(store,project,&e);
  GtkWidget *result=gtk_dialog_new_with_buttons("Durable batch history",parent,GTK_DIALOG_MODAL,"Close",GTK_RESPONSE_CLOSE,NULL),*view=dr_ui_view(gtk_dialog_get_content_area(GTK_DIALOG(result)),FALSE);
  gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),history&&*history?history:e?e->message:"No directives recorded.",-1);
  gtk_window_set_default_size(GTK_WINDOW(result),600,400);gtk_widget_show_all(result);gtk_dialog_run(GTK_DIALOG(result));gtk_widget_destroy(result);g_free(history);g_free(project);g_clear_error(&e);
 }
 gtk_widget_destroy(d);
}
/* Call with the already-open normal DispatchStore and its actual private state root.
 * Caller MUST supply private_profile and never call from private or test windows.
 * Importing an inbox only creates a local preview; no queue or clipboard side effect. */
static inline void dr_ui_import(GtkWindow *parent,DispatchStore *store,const char *root,gboolean private_profile){
 if(private_profile||!store||!store->db||!root)return;
 enum {DR_UI_ENABLE=101,DR_UI_INBOX,DR_UI_HISTORY};
 GtkWidget *d=gtk_dialog_new_with_buttons("Naroth.Dispatch directive gateway",parent,GTK_DIALOG_MODAL,"Close",GTK_RESPONSE_CLOSE,"Enable local inbox",DR_UI_ENABLE,"Read local inbox",DR_UI_INBOX,"History",DR_UI_HISTORY,"Preview pasted directive",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d));
 GtkWidget *help=gtk_label_new("Paste a structured directive below. Available commands: Run Naroth Swarm, Run Aether Swarm, Run Parallax IPA Swarm, Run all swarms, Continue selected workers, Pause all swarms. For selected workers add Project: and Workers: headers.");
 gtk_label_set_line_wrap(GTK_LABEL(help),TRUE);gtk_box_pack_start(GTK_BOX(box),help,FALSE,FALSE,4);
 GtkWidget *input=dr_ui_view(box,TRUE);GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(input));
 gtk_text_buffer_set_text(buf,"AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: \n\n",-1);
 gtk_window_set_default_size(GTK_WINDOW(d),780,540);gtk_widget_show_all(box);
 for(;;){
  int response=gtk_dialog_run(GTK_DIALOG(d));if(response==GTK_RESPONSE_CLOSE||response==GTK_RESPONSE_DELETE_EVENT||response==GTK_RESPONSE_NONE)break;
  GError *e=NULL;DrPlan *p=NULL;
  if(response==DR_UI_ENABLE){
   GtkWidget *confirm=gtk_message_dialog_new(GTK_WINDOW(d),GTK_DIALOG_MODAL,GTK_MESSAGE_QUESTION,GTK_BUTTONS_OK_CANCEL,"%s","Create a private local inbox capability key? Only authorized local Naroth processes may read it. No network listener will be opened.");
   int ok=gtk_dialog_run(GTK_DIALOG(confirm));gtk_widget_destroy(confirm);
   if(ok==GTK_RESPONSE_OK){if(dr_inbox_enable(root,&e)){gchar *message=g_strdup_printf("Local inbox enabled in %s. Import remains manual; keep directive-inbox.key private.",root);dr_ui_notice(GTK_WINDOW(d),message);g_free(message);}else dr_ui_notice(GTK_WINDOW(d),e?e->message:"Inbox unavailable");g_clear_error(&e);}
   continue;
  }
  if(response==DR_UI_HISTORY){dr_ui_history(GTK_WINDOW(d),store);continue;}
  if(response==DR_UI_INBOX)p=dr_inbox_plan(store,root,&e);
  else if(response==GTK_RESPONSE_OK){GtkTextIter a,b;gtk_text_buffer_get_bounds(buf,&a,&b);gchar *text=gtk_text_buffer_get_text(buf,&a,&b,FALSE);p=dr_plan(store,text,strlen(text),&e);g_free(text);}
  else break;
  if(!p)dr_ui_notice(GTK_WINDOW(d),e?e->message:"Directive rejected");
  else if(dr_ui_review(GTK_WINDOW(d),p)){
   if(dr_commit(store,p,&e)){dr_ui_notice(GTK_WINDOW(d),p->pause?"All projects paused.":"Directive queued for individual owner review. No message was sent.");dr_free(p);g_clear_error(&e);break;}
   dr_ui_notice(GTK_WINDOW(d),e?e->message:"Queue rejected");
  }
  dr_free(p);g_clear_error(&e);
 }
 gtk_widget_destroy(d);
}
#endif
