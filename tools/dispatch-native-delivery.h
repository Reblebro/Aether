/* Test-only native fixture, injected into a disposable source copy.
 * Real GTK dialogs, real WebKit loopback page, real SQLite and clipboard.
 * No service account, network login, or provider-specific script. */
static const char *df_id;
static int df_action,df_seen,df_notices;
static GtkWidget *df_check(GtkWidget *w){
 if(GTK_IS_CHECK_BUTTON(w))return w;
 if(!GTK_IS_CONTAINER(w))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(w));GtkWidget *found=NULL;
 for(GList *p=children;p&&!found;p=p->next)found=df_check(GTK_WIDGET(p->data));
 g_list_free(children);return found;
}
static gboolean df_dialog(gpointer ignored){
 (void)ignored;GList *windows=gtk_window_list_toplevels();
 for(GList *p=windows;p;p=p->next){
  GtkWidget *w=GTK_WIDGET(p->data);
  if(!GTK_IS_DIALOG(w)||!gtk_widget_get_visible(w))continue;
  const char *title=gtk_window_get_title(GTK_WINDOW(w));
  if(title&&!strcmp(title,"Review exact worker message")){
   GtkWidget *check=df_check(w);g_assert_nonnull(check);
   GtkWidget *ok=gtk_dialog_get_widget_for_response(GTK_DIALOG(w),GTK_RESPONSE_OK);
   g_assert_nonnull(ok);g_assert_false(gtk_widget_get_sensitive(ok));
   df_seen++;
   if(df_action==1||df_action==2||df_action==3){
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check),TRUE);g_assert_true(gtk_widget_get_sensitive(ok));
    if(df_action==2)active()->navigation_serial++;
    if(df_action==3)g_assert_true(dispatch_control(&dispatch_store,"stop",NULL,NULL));
    gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_OK);
   }else gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CANCEL);
   break;
  }
  if(GTK_IS_MESSAGE_DIALOG(w)){
   df_notices++;
   gtk_dialog_response(GTK_DIALOG(w),df_action==4?GTK_RESPONSE_OK:GTK_RESPONSE_CLOSE);break;
  }
 }
 g_list_free(windows);return G_SOURCE_CONTINUE;
}
static void df_clip(const char *expected){
 gchar *s=gtk_clipboard_wait_for_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
 g_assert_cmpstr(s,==,expected);g_free(s);
}
static void df_state(const char *id,const char *wanted){
 sqlite3_stmt *q=NULL;g_assert_cmpint(sqlite3_prepare_v2(dispatch_store.db,"SELECT state FROM jobs WHERE id=?",-1,&q,NULL),==,SQLITE_OK);
 sqlite3_bind_text(q,1,id,-1,SQLITE_TRANSIENT);g_assert_cmpint(sqlite3_step(q),==,SQLITE_ROW);
 g_assert_cmpstr(ad_gtk_column(q,0),==,wanted);sqlite3_finalize(q);
}
static gchar *df_job(unsigned worker){
 sqlite3_stmt *q=NULL;g_assert_cmpint(sqlite3_prepare_v2(dispatch_store.db,"SELECT id FROM jobs WHERE project='Fixture' AND worker=?",-1,&q,NULL),==,SQLITE_OK);
 sqlite3_bind_int(q,1,(int)worker);g_assert_cmpint(sqlite3_step(q),==,SQLITE_ROW);
 gchar *s=g_strdup(ad_gtk_column(q,0));sqlite3_finalize(q);return s;
}
static void df_review(const char *id,int action){
 df_id=id;df_action=action;df_seen=0;df_notices=0;
 guint timer=g_timeout_add(50,df_dialog,NULL);
 (void)dispatch_delivery_review(GTK_WINDOW(window),&dispatch_store,df_id);
 g_source_remove(timer);
}
static void df_wait(const char *uri){
 gint64 end=g_get_monotonic_time()+15000000;
 for(;;){
  while(g_main_context_iteration(NULL,FALSE)){}
  Tab *t=active();
  if(t&&t->view&&!t->failed&&!wk.loading(t->view)&&wk.uri(t->view)&&!strcmp(wk.uri(t->view),uri)&&wk.title(t->view)&&!strcmp(wk.title(t->view),"AETHER-DRAFT-INTACT"))return;
  if(g_get_monotonic_time()>end)g_error("Fixture page did not load");
  g_usleep(10000);
 }
}
static gboolean df_run(gpointer ignored){
 (void)ignored;const char *origin=g_getenv("AETHER_DISPATCH_FIXTURE_ORIGIN");
 const char *dir=g_getenv("AETHER_DISPATCH_FIXTURE_STORE");
 g_assert_nonnull(origin);g_assert_nonnull(dir);g_assert_false(private_mode);
 g_assert_true(dispatch_open(&dispatch_store,dir,NULL));
 gchar *urls[4],*body[4],*ids[4];DispatchMessage msgs[4];
 for(unsigned i=0;i<4;i++){
  urls[i]=g_strdup_printf("%s/c/fixture-%u",origin,i+1);
  body[i]=g_strdup_printf("Project: Fixture\nWorker %u\n\nUnicode snowman \xe2\x98\x83\nmultiline",i+1);
  g_assert_true(dispatch_register(&dispatch_store,"Fixture",i+1,urls[i],NULL));
  msgs[i]=(DispatchMessage){"Fixture","native-delivery",i+1,body[i]};
 }
 g_assert_true(dispatch_enqueue(&dispatch_store,msgs,4,NULL));
 for(unsigned i=0;i<4;i++)ids[i]=df_job(i+1);
 gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),"sentinel",-1);
 for(unsigned i=0;i<4;i++){
  df_review(ids[i],4);g_assert_cmpint(df_seen,==,0);df_clip("sentinel");df_state(ids[i],"queued");df_wait(urls[i]);
  /* An existing draft/attachment or busy composer is owner-refused.
   * The fixture always contains a draft; no native action may modify it. */
  df_review(ids[i],0);g_assert_cmpint(df_seen,==,1);df_clip("sentinel");df_state(ids[i],"queued");
  if(i==1){df_review(ids[i],2);g_assert_cmpint(df_seen,==,1);df_clip("sentinel");df_state(ids[i],"queued");}
  if(i==2){df_review(ids[i],3);g_assert_cmpint(df_seen,==,1);df_clip("sentinel");df_state(ids[i],"queued");g_assert_true(dispatch_control(&dispatch_store,"reset-stop",NULL,NULL));}
  /* Synthetic owner approval exercises the copy path only. Never paste or send.
   * The real fixture draft remains deliberately present to detect mutation. */
  df_review(ids[i],1);g_assert_cmpint(df_seen,==,1);df_clip(body[i]);df_state(ids[i],"reviewing");
  g_assert_cmpstr(wk.title(active()->view),==,"AETHER-DRAFT-INTACT");
  df_review(ids[i],0);g_assert_cmpint(df_seen,==,0);df_clip(body[i]);df_state(ids[i],"reviewing");
  g_assert_true(dispatch_transition(&dispatch_store,ids[i],"confirm",NULL));
  gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),"sentinel",-1);
  printf("PASS native exact conversation %u open/cancel/copy/no duplicate; draft unchanged\n",i+1);
 }
 for(unsigned i=0;i<4;i++){g_free(urls[i]);g_free(body[i]);g_free(ids[i]);}
 puts("PASS native destination-bound clipboard preparation; no composer writes or sends");
 gtk_main_quit();return G_SOURCE_REMOVE;
}
