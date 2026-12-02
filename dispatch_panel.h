/* Native GTK owner-only control surface; no page JS or service endpoints.
 * Included after browser tab/navigation helpers. */
#include "dispatch_store.h"
#include "dispatch_router.h"
static DispatchStore dispatch_store;
static GtkWidget *dispatch_button;
enum {D_ID,D_PROJECT,D_WORKER,D_STATE,D_URL,D_COLS};
static void dispatch_notice(GtkWindow *parent,const char *message){
 GtkWidget *d=gtk_message_dialog_new(parent,GTK_DIALOG_MODAL,GTK_MESSAGE_INFO,GTK_BUTTONS_CLOSE,"%s",message);
 gtk_dialog_run(GTK_DIALOG(d));gtk_widget_destroy(d);
}
static void dispatch_result(GtkWindow *parent,gboolean ok,GError *error){
 if(!ok)dispatch_notice(parent,error?error->message:"Dispatch operation rejected");
 g_clear_error(&error);
}
static const char *dtext(sqlite3_stmt *q,int i){const unsigned char *p=sqlite3_column_text(q,i);return p?(const char*)p:"";}
static GtkWidget *dentry(GtkWidget *box,const char *caption){
 GtkWidget *l=gtk_label_new(caption);gtk_label_set_xalign(GTK_LABEL(l),0);
 GtkWidget *e=gtk_entry_new();gtk_box_pack_start(GTK_BOX(box),l,FALSE,FALSE,2);gtk_box_pack_start(GTK_BOX(box),e,FALSE,FALSE,2);return e;
}

static void dispatch_register_dialog(GtkWindow *parent,gboolean maker){
 GtkWidget *d=gtk_dialog_new_with_buttons(maker?"Register Prompt Maker":"Register worker",parent,GTK_DIALOG_MODAL,"Cancel",GTK_RESPONSE_CANCEL,"Save",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d));GtkWidget *project=NULL,*worker=NULL;
 if(!maker){project=dentry(box,"Project name");worker=gtk_spin_button_new_with_range(1,1000,1);gtk_box_pack_start(GTK_BOX(box),worker,FALSE,FALSE,3);}
 GtkWidget *url=dentry(box,"Exact ChatGPT conversation address (normal profile)");
 gtk_window_set_default_size(GTK_WINDOW(d),560,-1);gtk_widget_show_all(box);
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){
  GError *e=NULL;gboolean ok=maker?dispatch_prompt_maker(&dispatch_store,gtk_entry_get_text(GTK_ENTRY(url)),&e):dispatch_register(&dispatch_store,gtk_entry_get_text(GTK_ENTRY(project)),(unsigned)gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(worker)),gtk_entry_get_text(GTK_ENTRY(url)),&e);
  dispatch_result(parent,ok,e);
 }
 gtk_widget_destroy(d);
}
static void dispatch_import(GtkWindow *parent){
 GtkWidget *d=gtk_dialog_new_with_buttons("Import owner-supplied directive",parent,GTK_DIALOG_MODAL,"Cancel",GTK_RESPONSE_CANCEL,"Queue for review",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*project=dentry(box,"Registered project (exact name)"),*directive=dentry(box,"Unique directive ID");
 GtkWidget *sc=gtk_scrolled_window_new(NULL,NULL),*view=gtk_text_view_new();
 gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);gtk_container_add(GTK_CONTAINER(sc),view);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,6);
 gtk_window_set_default_size(GTK_WINDOW(d),640,440);gtk_widget_show_all(box);
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){
  const char *p=gtk_entry_get_text(GTK_ENTRY(project)),*id=gtk_entry_get_text(GTK_ENTRY(directive));
  GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));GtkTextIter a,b;gtk_text_buffer_get_bounds(buf,&a,&b);gchar *body=gtk_text_buffer_get_text(buf,&a,&b,FALSE);
  sqlite3_stmt *q=NULL;GArray *messages=g_array_new(FALSE,FALSE,sizeof(DispatchMessage));GPtrArray *texts=g_ptr_array_new_with_free_func(g_free);
  if(sqlite3_prepare_v2(dispatch_store.db,"SELECT worker FROM workers WHERE project=? ORDER BY worker",-1,&q,NULL)==SQLITE_OK){
   sqlite3_bind_text(q,1,p,-1,SQLITE_TRANSIENT);int rc;
   while((rc=sqlite3_step(q))==SQLITE_ROW){
    unsigned worker=(unsigned)sqlite3_column_int(q,0);gchar *text=g_strdup_printf("Project: %s\nWorker %u\nDirective: %s\n\n%s",p,worker,id,body);
    g_ptr_array_add(texts,text);DispatchMessage msg={p,id,worker,text};g_array_append_val(messages,msg);
   }
   sqlite3_finalize(q);
   if(rc==SQLITE_DONE&&messages->len&&*body){GError *e=NULL;gboolean ok=dispatch_enqueue(&dispatch_store,(DispatchMessage*)messages->data,messages->len,&e);dispatch_result(parent,ok,e);}
   else dispatch_notice(parent,"No registered workers, empty directive or registry unavailable. Nothing queued.");
  }else dispatch_notice(parent,"Registry unavailable. Nothing queued.");
  g_ptr_array_unref(texts);g_array_unref(messages);g_free(body);
 }
 gtk_widget_destroy(d);
}
static gchar *dispatch_directory(void){
 return g_build_filename(g_get_user_state_dir(),"seth-browser-v0.2","dispatch",NULL);
}
static void dispatch_approve_plan(GtkWindow *parent,DrPlan *plan){
 gchar *preview=dr_preview(plan);GtkWidget *d=gtk_dialog_new_with_buttons("Review swarm batch",parent,GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,plan->pause?"Pause all":"Approve queue",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*sc=gtk_scrolled_window_new(NULL,NULL),*view=gtk_text_view_new();
 gtk_text_view_set_editable(GTK_TEXT_VIEW(view),FALSE);gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),preview,-1);
 gtk_container_add(GTK_CONTAINER(sc),view);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,5);
 gtk_window_set_default_size(GTK_WINDOW(d),740,500);gtk_widget_show_all(box);
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){GError *e=NULL;gboolean ok=dr_commit(&dispatch_store,plan,&e);dispatch_result(parent,ok,e);}
 gtk_widget_destroy(d);g_free(preview);dr_free(plan);
}
static void dispatch_structured(GtkWindow *parent){
 GtkWidget *d=gtk_dialog_new_with_buttons("Import structured directive",parent,GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,"Preview batch",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*sc=gtk_scrolled_window_new(NULL,NULL),*view=gtk_text_view_new();
 gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);
 gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),"AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: \n\n",-1);
 gtk_container_add(GTK_CONTAINER(sc),view);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,4);
 GtkWidget *label=gtk_label_new("Paste the complete directive envelope from Prompt Maker. No messages are sent automatically.");
 gtk_label_set_line_wrap(GTK_LABEL(label),TRUE);gtk_box_pack_start(GTK_BOX(box),label,FALSE,FALSE,4);
 gtk_window_set_default_size(GTK_WINDOW(d),680,440);gtk_widget_show_all(box);
 DrPlan *plan=NULL;GError *e=NULL;
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));GtkTextIter a,b;gtk_text_buffer_get_bounds(buf,&a,&b);gchar *body=gtk_text_buffer_get_text(buf,&a,&b,FALSE);plan=dr_plan(&dispatch_store,body,strlen(body),&e);g_free(body);}
 gtk_widget_destroy(d);
 if(plan)dispatch_approve_plan(parent,plan);else if(e)dispatch_result(parent,FALSE,e);
}
static void dispatch_inbox(GtkWindow *parent,gboolean enable){
 gchar *root=dispatch_directory();GError *e=NULL;
 if(enable){
  if(confirm("Enable the private local Naroth directive inbox? Local programs with the key can provide directives for your explicit review. No remote listener or automatic dispatch is enabled.")){
   gboolean ok=dr_inbox_enable(root,&e);dispatch_result(parent,ok,e);
   if(ok)dispatch_notice(parent,"Local inbox enabled. Naroth may write authenticated directives to the private Dispatch directory. Review inbox imports them only with your approval.");
  }
 }else{
  DrPlan *plan=dr_inbox_plan(&dispatch_store,root,&e);
  if(plan)dispatch_approve_plan(parent,plan);else dispatch_result(parent,FALSE,e);
 }
 g_free(root);
}
static void dispatch_history_dialog(GtkWindow *parent,const char *selected){
 GtkWidget *d=gtk_dialog_new_with_buttons("Directive history",parent,GTK_DIALOG_MODAL,"Cancel",GTK_RESPONSE_CANCEL,"View history",GTK_RESPONSE_OK,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*entry=dentry(box,"Exact project name");if(selected)gtk_entry_set_text(GTK_ENTRY(entry),selected);
 gtk_widget_show_all(box);
 if(gtk_dialog_run(GTK_DIALOG(d))==GTK_RESPONSE_OK){GError *e=NULL;gchar *history=dr_history(&dispatch_store,gtk_entry_get_text(GTK_ENTRY(entry)),&e);if(history){dispatch_notice(parent,*history?history:"No directives recorded.");g_free(history);}else dispatch_result(parent,FALSE,e);}
 gtk_widget_destroy(d);
}
static void dispatch_refresh(GtkListStore *list,GtkLabel *summary){
 gtk_list_store_clear(list);sqlite3_stmt *q=NULL;
 if(sqlite3_prepare_v2(dispatch_store.db,"SELECT id,project,worker,state,url FROM jobs ORDER BY rowid DESC LIMIT 2000",-1,&q,NULL)==SQLITE_OK){
  while(sqlite3_step(q)==SQLITE_ROW){GtkTreeIter it;gtk_list_store_append(list,&it);gtk_list_store_set(list,&it,D_ID,dtext(q,0),D_PROJECT,dtext(q,1),D_WORKER,sqlite3_column_int(q,2),D_STATE,dtext(q,3),D_URL,dtext(q,4),-1);}sqlite3_finalize(q);
 }
 GString *s=g_string_new(NULL);
 if(sqlite3_prepare_v2(dispatch_store.db,"SELECT name,paused,(SELECT count(*) FROM workers WHERE project=projects.name),(SELECT count(*) FROM jobs WHERE project=projects.name AND state='queued'),(SELECT count(*) FROM jobs WHERE project=projects.name AND state='confirmed') FROM projects ORDER BY name",-1,&q,NULL)==SQLITE_OK){
  while(sqlite3_step(q)==SQLITE_ROW){g_string_append_printf(s,"%s: %d registered · %d queued · %d owner-confirmed%s\n",dtext(q,0),sqlite3_column_int(q,2),sqlite3_column_int(q,3),sqlite3_column_int(q,4),sqlite3_column_int(q,1)?" · paused":"");}sqlite3_finalize(q);
 }
 if(sqlite3_prepare_v2(dispatch_store.db,"SELECT key,value FROM settings WHERE key IN ('stopped','paused') ORDER BY key",-1,&q,NULL)==SQLITE_OK){
  while(sqlite3_step(q)==SQLITE_ROW){g_string_append_printf(s,"%s: %s   ",dtext(q,0),!strcmp(dtext(q,1),"1")?"YES":"no");}sqlite3_finalize(q);
 }
 gtk_label_set_text(summary,s->str);g_string_free(s,TRUE);
}
#include "dispatch_delivery_gtk.h"
static void dispatch_review(GtkWindow *parent,const char *id){(void)dispatch_delivery_review(parent,&dispatch_store,id);}
static void dispatch_panel_response(GtkButton *button,gpointer data){
 gtk_dialog_response(GTK_DIALOG(data),GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),"dispatch-response")));
}
static void dispatch_panel_show(void){
 GtkWidget *d=gtk_dialog_new_with_buttons("Naroth.Dispatch",GTK_WINDOW(window),GTK_DIALOG_MODAL,"Close",GTK_RESPONSE_CLOSE,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(d)),*summary=gtk_label_new(""),*sc=gtk_scrolled_window_new(NULL,NULL);
 gtk_label_set_xalign(GTK_LABEL(summary),0);gtk_box_pack_start(GTK_BOX(box),summary,FALSE,FALSE,8);
 GtkListStore *list=gtk_list_store_new(D_COLS,G_TYPE_STRING,G_TYPE_STRING,G_TYPE_INT,G_TYPE_STRING,G_TYPE_STRING);
 GtkWidget *tree=gtk_tree_view_new_with_model(GTK_TREE_MODEL(list));gtk_widget_set_name(tree,"dispatch-jobs");g_object_unref(list);
 const char *titles[]={"Project","Worker","Queue state","Exact destination"};int cols[]={D_PROJECT,D_WORKER,D_STATE,D_URL};
 for(unsigned i=0;i<G_N_ELEMENTS(cols);i++){GtkCellRenderer *cell=gtk_cell_renderer_text_new();g_object_set(cell,"ellipsize",PANGO_ELLIPSIZE_END,NULL);GtkTreeViewColumn *col=gtk_tree_view_column_new_with_attributes(titles[i],cell,"text",cols[i],NULL);gtk_tree_view_column_set_resizable(col,TRUE);gtk_tree_view_append_column(GTK_TREE_VIEW(tree),col);}
 gtk_container_add(GTK_CONTAINER(sc),tree);gtk_box_pack_start(GTK_BOX(box),sc,TRUE,TRUE,4);
 enum {REGISTER=10,MAKER,OPEN_MAKER,IMPORT,REVIEW,CONFIRM,CANCEL,PAUSE,RESUME,STOP,RESET,PAUSE_PROJECT,RESUME_PROJECT,STRUCTURED,ENABLE_INBOX,REVIEW_INBOX,HISTORY};
 const char *names[]={"Register worker","Register Prompt Maker","Open Prompt Maker","Import directive","Open / review worker","Mark manually sent","Cancel selected","Pause all","Resume all","Emergency stop","Reset stop","Pause project","Resume project","Structured directive","Enable local inbox","Review inbox","Directive history"};
 GtkWidget *controls=gtk_grid_new();gtk_grid_set_column_spacing(GTK_GRID(controls),6);gtk_grid_set_row_spacing(GTK_GRID(controls),4);gtk_grid_set_column_homogeneous(GTK_GRID(controls),TRUE);
 for(unsigned i=0;i<G_N_ELEMENTS(names);i++){
  GtkWidget *button=gtk_button_new_with_label(names[i]);g_object_set_data(G_OBJECT(button),"dispatch-response",GINT_TO_POINTER(REGISTER+(int)i));
  g_signal_connect(button,"clicked",G_CALLBACK(dispatch_panel_response),d);gtk_grid_attach(GTK_GRID(controls),button,(int)(i%4),(int)(i/4),1,1);
 }
 gtk_box_pack_start(GTK_BOX(box),controls,FALSE,FALSE,6);
 gtk_window_set_default_size(GTK_WINDOW(d),850,620);gtk_widget_show_all(box);
 for(;;){
  dispatch_refresh(list,GTK_LABEL(summary));int response=gtk_dialog_run(GTK_DIALOG(d));if(response<REGISTER)break;
  GtkTreeModel *model;GtkTreeIter it;gchar *id=NULL,*project=NULL;
  if(gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(tree)),&model,&it))gtk_tree_model_get(model,&it,D_ID,&id,D_PROJECT,&project,-1);
  GError *e=NULL;gboolean ok=TRUE;
  switch(response){
   case REGISTER:dispatch_register_dialog(GTK_WINDOW(d),FALSE);break;
   case MAKER:dispatch_register_dialog(GTK_WINDOW(d),TRUE);break;
   case OPEN_MAKER:{sqlite3_stmt *q=NULL;if(sqlite3_prepare_v2(dispatch_store.db,"SELECT value FROM settings WHERE key='prompt_maker'",-1,&q,NULL)==SQLITE_OK){if(sqlite3_step(q)==SQLITE_ROW)ok=ad_gtk_open_exact(dtext(q,0));else ok=FALSE;sqlite3_finalize(q);}else ok=FALSE;if(ok){g_free(id);g_free(project);gtk_widget_destroy(d);return;}break;}
   case IMPORT:dispatch_import(GTK_WINDOW(d));break;
   case STRUCTURED:dispatch_structured(GTK_WINDOW(d));break;
   case ENABLE_INBOX:dispatch_inbox(GTK_WINDOW(d),TRUE);break;
   case REVIEW_INBOX:dispatch_inbox(GTK_WINDOW(d),FALSE);break;
   case HISTORY:dispatch_history_dialog(GTK_WINDOW(d),project);break;
   case REVIEW:if(id){dispatch_review(GTK_WINDOW(d),id);g_free(id);g_free(project);gtk_widget_destroy(d);return;}else ok=FALSE;break;
   case CONFIRM:if(id&&confirm("Confirm only if you manually sent this exact message to the registered conversation. This is your receipt, not provider verification."))ok=dispatch_transition(&dispatch_store,id,"confirm",&e);break;
   case CANCEL:ok=id&&dispatch_transition(&dispatch_store,id,"cancel",&e);break;
   case PAUSE:ok=dispatch_control(&dispatch_store,"pause",NULL,&e);break;
   case RESUME:ok=dispatch_control(&dispatch_store,"resume",NULL,&e);break;
   case STOP:ok=dispatch_control(&dispatch_store,"stop",NULL,&e);break;
   case RESET:if(confirm("Reset emergency stop? Unknown deliveries will not be retried."))ok=dispatch_control(&dispatch_store,"reset-stop",NULL,&e);break;
   case PAUSE_PROJECT:ok=project&&dispatch_control(&dispatch_store,"pause",project,&e);break;
   case RESUME_PROJECT:ok=project&&dispatch_control(&dispatch_store,"resume",project,&e);break;
  }
  dispatch_result(GTK_WINDOW(d),ok,e);g_free(id);g_free(project);
 }
 gtk_widget_destroy(d);
}

static void dispatch_panel(GtkWidget *widget,gpointer data){
 (void)widget;(void)data;if(private_mode||test_mode)return;
 gchar *root=dispatch_directory();GError *error=NULL;
 if(!dispatch_open(&dispatch_store,root,&error)){dispatch_result(GTK_WINDOW(window),FALSE,error);g_free(root);return;}g_free(root);
 dispatch_panel_show();
}
static GtkWidget *dispatch_find_tree(GtkWidget *widget){
 if(GTK_IS_TREE_VIEW(widget)&&!strcmp(gtk_widget_get_name(widget),"dispatch-jobs"))return widget;
 if(!GTK_IS_CONTAINER(widget))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(widget));GtkWidget *found=NULL;
 for(GList *row=children;row&&!found;row=row->next)found=dispatch_find_tree(GTK_WIDGET(row->data));
 g_list_free(children);return found;
}
static gboolean dispatch_smoke_close(gpointer data){
 gboolean *seen=data;GList *windows=gtk_window_list_toplevels();
 for(GList *row=windows;row;row=row->next){
  GtkWidget *w=GTK_WIDGET(row->data);
  if(!GTK_IS_DIALOG(w)||g_strcmp0(gtk_window_get_title(GTK_WINDOW(w)),"Naroth.Dispatch"))continue;
  GtkWidget *tree=dispatch_find_tree(w);g_assert_nonnull(tree);
  g_assert_cmpint(gtk_tree_model_iter_n_children(gtk_tree_view_get_model(GTK_TREE_VIEW(tree)),NULL),==,16);
  *seen=TRUE;gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CLOSE);break;
 }
 g_list_free(windows);return G_SOURCE_REMOVE;
}
static void dispatch_smoke(void){
 if(private_mode)return;
 GError *error=NULL;gchar *dir=g_dir_make_tmp("aether-dispatch-ui-XXXXXX",&error);g_assert_no_error(error);
 g_assert_true(dispatch_open(&dispatch_store,dir,&error));
 const char *projects[]={"Aether","Naroth","Parallax","Fixture"};
 for(unsigned p=0;p<4;p++)for(unsigned i=0;i<4;i++){gchar *url=g_strdup_printf("https://chatgpt.com/c/fixture-%u-%u",p,i);g_assert_true(dispatch_register(&dispatch_store,projects[p],i+1,url,&error));g_free(url);}
 const char *envelope="AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: native-panel\n\nFixture exact body";
 DrPlan *plan=dr_plan(&dispatch_store,envelope,strlen(envelope),&error);g_assert_nonnull(plan);g_assert_cmpuint(plan->rows->len,==,16);
 g_assert_true(dr_commit(&dispatch_store,plan,&error));dr_free(plan);
 gboolean seen=FALSE;g_idle_add(dispatch_smoke_close,&seen);dispatch_panel_show();g_assert_true(seen);
 dispatch_close(&dispatch_store);gchar *path=g_build_filename(dir,"dispatch.sqlite3",NULL);unlink(path);rmdir(dir);g_free(path);g_free(dir);
 g_assert_no_error(error);puts("PASS native Dispatch panel rendered sixteen real persisted queue rows");
}
