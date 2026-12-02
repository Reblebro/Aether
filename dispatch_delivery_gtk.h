#ifndef AETHER_DISPATCH_DELIVERY_GTK_H
#define AETHER_DISPATCH_DELIVERY_GTK_H
/* Include after the native browser tab helpers. Do not expose these functions
 * as web bindings or call them from scripts, timers, or imported directives.
 * Only the explicit native Review action invokes dispatch_delivery_review().
 * No DOM access, credentials, page scraping, send click, or clipboard read.
 */
#include "dispatch_delivery.h"
#include "dispatch_store.h"
typedef struct {
 DispatchStore *store;
 GWeakRef view;
 guint initial_navigation;
 int attested;
 ADReview *review;
} ADGtk;
typedef struct {char *text;size_t length;} ADGtkClipboard;

static inline const char *ad_gtk_column(sqlite3_stmt *q,int col){
 const unsigned char *p=sqlite3_column_text(q,col);return p?(const char*)p:"";
}
static inline void ad_gtk_notice(GtkWindow *parent,const char *text){
 GtkWidget *dialog=gtk_message_dialog_new(parent,GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
     GTK_MESSAGE_INFO,GTK_BUTTONS_CLOSE,"%s",text);
 gtk_dialog_run(GTK_DIALOG(dialog));gtk_widget_destroy(dialog);
}
static inline int ad_gtk_snapshot(ADView *out,void *opaque){
 ADGtk *c=opaque;Tab *t=active();GObject *v=g_weak_ref_get(&c->view);
 memset(out,0,sizeof *out);
 out->private_mode=private_mode;
 out->profile="normal";
 if(!v||!t||t->view!=(GtkWidget*)v){if(v)g_object_unref(v);return 1;}
 out->exists=1;out->tab=(uint64_t)(uintptr_t)v;out->uri=wk.uri(v);
 out->navigation=t->navigation_serial;out->failed=t->failed;out->loading=wk.loading(v);
 /* Attestation is human observation, not a claim that the browser detected
  * a provider's DOM state. User must check the composer again before paste. */
 out->page=c->attested?AD_PAGE_READY:AD_PAGE_UNKNOWN;
 out->draft_known=c->attested;out->draft_present=0;
 g_object_unref(v);return 1;
}
static inline void ad_gtk_clear(GtkClipboard *clipboard,gpointer opaque){
 (void)clipboard;ADGtkClipboard *data=opaque;
 if(data){volatile char *p=data->text;for(size_t i=0;i<data->length;i++)p[i]=0;g_free(data->text);g_free(data);}
}
static inline void ad_gtk_supply(GtkClipboard *clipboard,GtkSelectionData *selection,guint info,gpointer opaque){
 (void)clipboard;(void)info;ADGtkClipboard *data=opaque;
 gtk_selection_data_set_text(selection,data->text,(gint)data->length);
}
static inline int ad_gtk_copy(const char *text,size_t n,void *opaque){
 (void)opaque;if(!ad_text(text,n))return 0;
 GtkClipboard *clipboard=gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);if(!clipboard)return 0;
 ADGtkClipboard *data=g_new0(ADGtkClipboard,1);data->text=g_strndup(text,n);data->length=n;
 GtkTargetList *list=gtk_target_list_new(NULL,0);gtk_target_list_add_text_targets(list,0);
 gint count=0;GtkTargetEntry *entries=gtk_target_table_new_from_list(list,&count);
 gboolean ok=gtk_clipboard_set_with_data(clipboard,entries,(guint)count,ad_gtk_supply,ad_gtk_clear,data);
 gtk_target_table_free(entries,count);gtk_target_list_unref(list);
 if(!ok)ad_gtk_clear(clipboard,data);
 /* No gtk_clipboard_store: do not request persistent clipboard history. */
 return ok;
}
static inline unsigned ad_gtk_matches(const char *url);
static inline int ad_gtk_claim(const char *id,void *opaque){
 ADGtk *c=opaque;ADReview *r=c->review;sqlite3_stmt *q=NULL;
 if(!r||strcmp(id,r->delivery_id))return 0;
 if(sqlite3_prepare_v2(c->store->db,
    "SELECT project,worker,url,profile,body,state FROM jobs WHERE id=?",-1,&q,NULL)!=SQLITE_OK)return 0;
 sqlite3_bind_text(q,1,id,-1,SQLITE_TRANSIENT);
 int ok=sqlite3_step(q)==SQLITE_ROW&&!strcmp(ad_gtk_column(q,0),r->project)
   &&sqlite3_column_int(q,1)==(int)r->worker&&!strcmp(ad_gtk_column(q,2),r->uri)
   &&!strcmp(ad_gtk_column(q,3),r->profile)&&sqlite3_column_bytes(q,4)==(int)r->length
   &&!memcmp(ad_gtk_column(q,4),r->prompt,r->length)&&!strcmp(ad_gtk_column(q,5),"queued");
 sqlite3_finalize(q);
 if(!ok||ad_gtk_matches(r->uri)!=1)return 0;
 /* The existing transition verifies current registry, global/project pauses,
  * emergency stop, and queued state. It persists before clipboard ownership. */
 return dispatch_transition(c->store,id,"review",NULL);
}
static inline int ad_gtk_matching(Tab *t,const char *url){
 if(!t)return 0;
 if(t->view){const char *u=wk.uri(t->view);return u&&!strcmp(u,url);}
 return t->dormant&&!strcmp(t->url,url);
}
static inline unsigned ad_gtk_matches(const char *url){
 unsigned matches=0;
 int count=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
 for(int i=0;i<count;i++){
  GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);
  Tab *t=page?g_object_get_data(G_OBJECT(page),"tab"):NULL;
  if(ad_gtk_matching(t,url))matches++;
 }
 return matches;
}
static inline int ad_gtk_open_exact(const char *url){
 if(private_mode||!ad_uri(url)||!dispatch_destination(url))return 0;
 int count=gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)),match=-1;
 Tab *chosen=NULL;
 for(int i=0;i<count;i++){
  GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);
  Tab *t=page?g_object_get_data(G_OBJECT(page),"tab"):NULL;
  if(ad_gtk_matching(t,url)){if(chosen)return 0;chosen=t;match=i;}
 }
 if(chosen){gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook),match);return chosen->view!=NULL||wake(chosen);}
 Tab *t=new_tab(url,1);return t&&wake(t);
}
static inline void ad_gtk_toggle(GtkToggleButton *check,gpointer dialog){
 gtk_dialog_set_response_sensitive(GTK_DIALOG(dialog),GTK_RESPONSE_OK,gtk_toggle_button_get_active(check));
}
static inline const char *ad_gtk_result(ADResult result){
 switch(result){
 case AD_COPIED_NOT_SENT:return "Message copied for manual paste. Nothing has been sent. Recheck the composer and destination before pasting.";
 case AD_DRAFT_PRESENT:return "Existing draft or attachment must be preserved. No copy attempted.";
 case AD_NAV_CHANGED:case AD_DESTINATION:case AD_PROFILE:case AD_LOADING:
   return "Destination, profile or navigation changed. No copy attempted.";
 case AD_CLAIM_REFUSED:return "Queue rejected the claim (paused, stopped, duplicate or changed). No copy attempted.";
 case AD_COPY_UNKNOWN:return "Copy outcome uncertain. No automatic retry; reconcile the queue manually.";
 case AD_DUPLICATE:return "This review was already attempted. No retry.";
 case AD_CANCELLED:return "Cancelled. No copy attempted.";
 default:return "Worker is unavailable or readiness has not been verified. No copy attempted.";
 }
}
/* Returns 1 if a tab was opened/selected or clipboard review completed.
 * Returns 0 when no delivery action was performed. Never returns 'sent'. */
static inline int dispatch_delivery_review(GtkWindow *parent,DispatchStore *store,const char *id){
 if(private_mode||!store||!store->db||!ad_id(id))return 0;
 sqlite3_stmt *q=NULL;
 if(sqlite3_prepare_v2(store->db,"SELECT project,worker,url,profile,body,state FROM jobs WHERE id=?",-1,&q,NULL)!=SQLITE_OK)return 0;
 sqlite3_bind_text(q,1,id,-1,SQLITE_TRANSIENT);
 if(sqlite3_step(q)!=SQLITE_ROW){sqlite3_finalize(q);return 0;}
 gchar *project=g_strdup(ad_gtk_column(q,0)),*url=g_strdup(ad_gtk_column(q,2)),*profile=g_strdup(ad_gtk_column(q,3));
 unsigned worker=(unsigned)sqlite3_column_int(q,1);
 int bytes=sqlite3_column_bytes(q,4);
 gchar *body=(bytes>0&&(size_t)bytes<=AD_MAX_PROMPT&&ad_text(ad_gtk_column(q,4),(size_t)bytes))?g_strndup(ad_gtk_column(q,4),(gsize)bytes):NULL;
 int queued=!strcmp(ad_gtk_column(q,5),"queued");sqlite3_finalize(q);
 int changed=0;
 if(!queued||!body||!ad_project(project)||!worker||worker>1000||strcmp(profile,"normal")||!ad_uri(url)||!dispatch_destination(url)){
  ad_gtk_notice(parent,"Invalid or non-queued job. Nothing copied.");goto done;
 }
 if(ad_gtk_matches(url)>1){ad_gtk_notice(parent,"Multiple tabs match the registered conversation. Close the duplicates before reviewing. No copy attempted.");goto done;}
 Tab *t=active();
 if(!t||!t->view||!ad_gtk_matching(t,url)){
  GtkWidget *ask=gtk_message_dialog_new(parent,GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,GTK_MESSAGE_QUESTION,GTK_BUTTONS_NONE,
    "Open the registered worker conversation? Nothing will be copied. Inspect the visible composer, then reopen Dispatch and review.");
  gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(ask),"%s",url);
  gtk_dialog_add_buttons(GTK_DIALOG(ask),"Cancel",GTK_RESPONSE_CANCEL,"Open exact worker",GTK_RESPONSE_OK,NULL);
  int response=gtk_dialog_run(GTK_DIALOG(ask));gtk_widget_destroy(ask);
  if(response==GTK_RESPONSE_OK){
   changed=ad_gtk_open_exact(url);
   if(!changed)ad_gtk_notice(parent,"Destination unavailable or ambiguous. No copy attempted.");
  }
  goto done;
 }
 if(t->failed||wk.loading(t->view)){ad_gtk_notice(parent,"Wait for the exact conversation to finish loading. Nothing copied.");goto done;}
 ADGtk ctx={0};ctx.store=store;ctx.initial_navigation=t->navigation_serial;
 g_weak_ref_init(&ctx.view,G_OBJECT(t->view));
 GtkWidget *d=gtk_dialog_new_with_buttons("Review exact worker message",parent,GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
    "Cancel",GTK_RESPONSE_CANCEL,"Copy for manual paste",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*sc=gtk_scrolled_window_new(NULL,NULL),*view=gtk_text_view_new();
 gchar *caption=g_strdup_printf("Project: %s  |  Worker %u  |  Normal profile\n%s",project,worker,url);
 GtkWidget *label=gtk_label_new(caption);g_free(caption);
 gtk_label_set_line_wrap(GTK_LABEL(label),TRUE);gtk_label_set_selectable(GTK_LABEL(label),TRUE);
 gtk_box_pack_start(GTK_BOX(box),label,FALSE,FALSE,5);
 gtk_text_view_set_editable(GTK_TEXT_VIEW(view),FALSE);
 gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);
 gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),body,bytes);
 gtk_container_add(GTK_CONTAINER(sc),view);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,5);
 GtkWidget *check=gtk_check_button_new_with_label("I inspected this conversation: signed in, composer available, no active generation, unsent text or attachments.");
 gtk_box_pack_start(GTK_BOX(box),check,FALSE,FALSE,5);
 GtkWidget *warning=gtk_label_new("Copy replaces your system clipboard. Dispatch never inserts or sends messages. Recheck before pasting manually.");
 gtk_label_set_line_wrap(GTK_LABEL(warning),TRUE);gtk_box_pack_start(GTK_BOX(box),warning,FALSE,FALSE,5);
 g_signal_connect(check,"toggled",G_CALLBACK(ad_gtk_toggle),d);
 gtk_dialog_set_response_sensitive(GTK_DIALOG(d),GTK_RESPONSE_OK,FALSE);
 gtk_window_set_default_size(GTK_WINDOW(d),740,500);gtk_widget_show_all(box);
 int response=gtk_dialog_run(GTK_DIALOG(d));
 ctx.attested=response==GTK_RESPONSE_OK&&gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check));
 gtk_widget_destroy(d);
 if(ctx.attested){
  ADView snapshot={0};ADTarget target={project,url,profile,id,worker,0};
  ADResult result=AD_UNAVAILABLE;
  if(ad_gtk_snapshot(&snapshot,&ctx)){
   if(snapshot.navigation!=ctx.initial_navigation||ad_gtk_matches(url)!=1)result=AD_NAV_CHANGED;
   else result=ad_prepare(&target,&snapshot,body,(size_t)bytes,&ctx.review);
  }
  if(result==AD_OK)result=ad_copy_reviewed(ctx.review,1,ad_gtk_snapshot,ad_gtk_claim,ad_gtk_copy,&ctx);
  if(result==AD_COPY_UNKNOWN)dispatch_transition(store,id,"unknown",NULL);
  if(result==AD_COPIED_NOT_SENT){changed=1;say(ad_gtk_result(result));}
  else ad_gtk_notice(parent,ad_gtk_result(result));
 }
 ad_free(ctx.review);g_weak_ref_clear(&ctx.view);
done:
 if(body){volatile char *p=body;for(int i=0;i<bytes;i++)p[i]=0;g_free(body);}
 g_free(project);g_free(url);g_free(profile);return changed;
}
#endif
