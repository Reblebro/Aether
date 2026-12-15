/* Native layout editor. No web page contents or navigation are used. */
static GtkWidget *resize_selected;
static GtkGesture *resize_gesture;
static gboolean resize_dragging;
static int resize_start_w,resize_start_h,resize_preview_w,resize_preview_h;
static double resize_dx,resize_dy;

static ResizeRule *resize_rule(SettingsState *s,const char *key,gboolean create){
 if(!key||!*key||strlen(key)>=sizeof s->sizes[0].key)return NULL;
 ResizeRule *empty=NULL;
 for(unsigned i=0;i<G_N_ELEMENTS(s->sizes);i++){
  if(!strcmp(s->sizes[i].key,key))return &s->sizes[i];
  if(!empty&&!s->sizes[i].key[0])empty=&s->sizes[i];
 }
 if(!empty||!create)return NULL;
 g_strlcpy(empty->key,key,sizeof empty->key);return empty;
}
static void resize_put(SettingsState *s,const char *key,int w,int h){
 ResizeRule *r=resize_rule(s,key,w||h);if(!r)return;
 if(!w&&!h){memset(r,0,sizeof *r);return;}
 r->w=w?CLAMP(w,16,1600):0;r->h=h?CLAMP(h,16,1000):0;
}
static gboolean resize_safe_name(const char *s){
 if(!s||!*s||strlen(s)>=80)return FALSE;
 for(const unsigned char *p=(const unsigned char *)s;*p;p++)if(!g_ascii_isalnum(*p)&&*p!='-'&&*p!='_')return FALSE;
 return TRUE;
}
static void resize_key(GtkWidget *w,char out[80]){
 out[0]=0;if(!w)return;
 if(w==resize_button){g_strlcpy(out,"stop-resizing",80);return;}
 if(w==window||!strcmp(gtk_widget_get_name(w),"aether-root")){g_strlcpy(out,"browser-window",80);return;}
 const char *name=gtk_widget_get_name(w);
 if(strcmp(name,G_OBJECT_TYPE_NAME(w))&&resize_safe_name(name)){g_strlcpy(out,name,80);return;}
 /* Fallback for unlabeled native boxes. Key by stable containment position,
  * never by website URL, a control's text, or any saved tab data. */
 GtkWidget *child=w;
 char suffix[48]="";
 for(unsigned depth=0;depth<5;depth++){
  GtkWidget *parent=gtk_widget_get_parent(child);if(!parent||!GTK_IS_CONTAINER(parent))return;
  GList *kids=gtk_container_get_children(GTK_CONTAINER(parent));
  int n=g_list_index(kids,child);g_list_free(kids);if(n<0)return;
  char next[48];
  if(g_snprintf(next,sizeof next,"-%d%s",n,suffix)>=(int)sizeof next)return;
  g_strlcpy(suffix,next,sizeof suffix);
  const char *anchor=gtk_widget_get_name(parent);
  if(strcmp(anchor,G_OBJECT_TYPE_NAME(parent))&&resize_safe_name(anchor)){
   if(g_snprintf(out,80,"auto-%s%s",anchor,suffix)>=80)out[0]=0;
   return;
  }
  child=parent;
 }
}
typedef struct { int w,h; GtkAlign x,y; } ResizeOriginal;
static void resize_widget(GtkWidget *w){
 if(!w||w==window)return;
 char key[80];resize_key(w,key);
 if(!*key||!strcmp(key,"browser-window"))return;
 ResizeRule *r=resize_rule(&settings_state,key,FALSE);
 if(w==resize_button&&!resize_active)r=NULL;
 ResizeOriginal *was=g_object_get_data(G_OBJECT(w),"aether-resize-original");
 if(!r&&!was)return;
 if(!was){
  was=g_new0(ResizeOriginal,1);gtk_widget_get_size_request(w,&was->w,&was->h);
  was->x=gtk_widget_get_halign(w);was->y=gtk_widget_get_valign(w);
  g_object_set_data_full(G_OBJECT(w),"aether-resize-original",was,g_free);
 }
 int want_w=r&&r->w?r->w:was->w,want_h=r&&r->h?r->h:was->h,w0,h0;
 gtk_widget_get_size_request(w,&w0,&h0);
 if(w0!=want_w||h0!=want_h)gtk_widget_set_size_request(w,want_w,want_h);
 GtkAlign x=r&&r->w&&was->x==GTK_ALIGN_FILL?GTK_ALIGN_START:was->x;
 GtkAlign y=r&&r->h&&was->y==GTK_ALIGN_FILL?GTK_ALIGN_START:was->y;
 if(gtk_widget_get_halign(w)!=x)gtk_widget_set_halign(w,x);
 if(gtk_widget_get_valign(w)!=y)gtk_widget_set_valign(w,y);
}
static void resize_apply_child(GtkWidget *w,gpointer unused){
 (void)unused;
 resize_widget(w);
 if(GTK_IS_NOTEBOOK(w)){
  for(int i=0;i<gtk_notebook_get_n_pages(GTK_NOTEBOOK(w));i++){
   GtkWidget *page=gtk_notebook_get_nth_page(GTK_NOTEBOOK(w),i);
   GtkWidget *label=gtk_notebook_get_tab_label(GTK_NOTEBOOK(w),page);
   if(label)resize_apply_child(label,NULL);
  }
 }
 /* Treat a browser view as one viewport; don't enter the webpage. */
 if(GTK_IS_CONTAINER(w)&&g_strcmp0(G_OBJECT_TYPE_NAME(w),"WebKitWebView")!=0)
  gtk_container_foreach(GTK_CONTAINER(w),resize_apply_child,NULL);
}
static void resize_apply_all(void){
 if(!window)return;
 gboolean have=FALSE;for(unsigned i=0;i<G_N_ELEMENTS(settings_state.sizes);i++)
  if(settings_state.sizes[i].key[0]){have=TRUE;break;}
 static gboolean had;
 if(have||had){
  if(settings_header)resize_apply_child(settings_header,NULL);
  GtkWidget *root=gtk_bin_get_child(GTK_BIN(window));
  if(root)resize_apply_child(root,NULL);
 }
 had=have;
}
static gboolean resize_bounds(GtkWidget *w,GdkRectangle *r){
 if(!w||!gtk_widget_get_mapped(w)||!gtk_widget_translate_coordinates(w,window,0,0,&r->x,&r->y))return FALSE;
 r->width=gtk_widget_get_allocated_width(w);r->height=gtk_widget_get_allocated_height(w);
 return r->width>0&&r->height>0;
}
static GtkWidget *resize_hit(GtkWidget *w,double x,double y){
 GdkRectangle r;if(!resize_bounds(w,&r)||x<r.x||y<r.y||x>=r.x+r.width||y>=r.y+r.height)return NULL;
 if(w==resize_button||GTK_IS_BUTTON(w)||GTK_IS_ENTRY(w)||GTK_IS_LABEL(w)||GTK_IS_DRAWING_AREA(w))return w;
 if(GTK_IS_NOTEBOOK(w)){
  GtkNotebook *n=GTK_NOTEBOOK(w);int i=gtk_notebook_get_current_page(n);
  GtkWidget *page=gtk_notebook_get_nth_page(n,i),*hit=resize_hit(page,x,y);
  if(hit)return hit;
  for(int j=0;j<gtk_notebook_get_n_pages(n);j++){
   hit=resize_hit(gtk_notebook_get_tab_label(n,gtk_notebook_get_nth_page(n,j)),x,y);if(hit)return hit;
  }
 }
 if(GTK_IS_CONTAINER(w)&&g_strcmp0(G_OBJECT_TYPE_NAME(w),"WebKitWebView")!=0){
  GList *kids=gtk_container_get_children(GTK_CONTAINER(w));GtkWidget *hit=NULL;
  for(GList *it=g_list_last(kids);it&&!hit;it=it->prev)hit=resize_hit(GTK_WIDGET(it->data),x,y);
  g_list_free(kids);if(hit)return hit;
 }
 return w;
}
static void resize_select(GtkWidget *w){
 if(resize_selected)g_object_remove_weak_pointer(G_OBJECT(resize_selected),(gpointer *)&resize_selected);
 resize_selected=w;
 if(w)g_object_add_weak_pointer(G_OBJECT(w),(gpointer *)&resize_selected);
 if(window)gtk_widget_queue_draw(window);
}
static gboolean resize_draw(GtkWidget *w,cairo_t *cr,gpointer data){
 (void)w;(void)data;
 GdkRectangle r;if(!resize_active||!resize_bounds(resize_selected,&r))return FALSE;
 if(resize_dragging){r.width=resize_preview_w;r.height=resize_preview_h;}
 cairo_save(cr);cairo_set_source_rgba(cr,0.62,0.85,1.,.96);cairo_set_line_width(cr,2.);
 cairo_rectangle(cr,r.x+1,r.y+1,MAX(r.width-2,1),MAX(r.height-2,1));cairo_stroke(cr);
 cairo_rectangle(cr,r.x+r.width-9,r.y+r.height-9,8,8);cairo_fill(cr);cairo_restore(cr);return FALSE;
}
static void resize_mode(gboolean on){
 if(!resize_button||!resize_gesture||resize_active==on)return;
 resize_active=on;resize_dragging=FALSE;resize_select(NULL);
 gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(resize_gesture),on?GTK_PHASE_CAPTURE:GTK_PHASE_NONE);
 gtk_button_set_label(GTK_BUTTON(resize_button),on?"Stop Resizing":"Resize");
 gtk_widget_set_tooltip_text(resize_button,on?"Stop Resizing (Esc)":"Select any native control, then drag to size it. Enter opens exact dimensions.");
 setting_visible(resize_button,on||settings_state.prefs[P_SIMPLE]);
 resize_widget(resize_button);
}
static void resize_toggle(GtkWidget *button,gpointer unused){(void)button;(void)unused;resize_mode(!resize_active);}
static void resize_store(GtkWidget *w,int width,int height){
 char key[80];resize_key(w,key);if(!*key)return;
 ResizeRule previous={0};ResizeRule *old=resize_rule(&settings_state,key,FALSE);if(old)previous=*old;
 resize_put(&settings_state,key,width,height);
 if(width||height){if(!resize_rule(&settings_state,key,FALSE)){say("No room for another custom size. Reset one in Settings first.");return;}}
 if(!chrome_save()){resize_put(&settings_state,key,previous.w,previous.h);say("Couldn’t save that size.");return;}
 if(!strcmp(key,"browser-window")&&(width||height)){
  int current_w,current_h;gtk_window_get_size(GTK_WINDOW(window),&current_w,&current_h);
  gtk_window_resize(GTK_WINDOW(window),width?CLAMP(width,480,1600):current_w,height?CLAMP(height,360,1000):current_h);
 }else resize_apply_all();
 gtk_widget_queue_draw(window);
}
static void resize_begin(GtkGestureDrag *gesture,double x,double y,gpointer unused){
 (void)unused;
 if(!resize_active){gtk_gesture_set_state(GTK_GESTURE(gesture),GTK_EVENT_SEQUENCE_DENIED);return;}
 GtkWidget *header_hit=resize_hit(settings_header,x,y);
 GtkWidget *target=header_hit?header_hit:resize_hit(gtk_bin_get_child(GTK_BIN(window)),x,y);
 GdkRectangle grip;if(target!=resize_button&&resize_bounds(resize_selected,&grip)&&
   x>=grip.x+grip.width-10&&x<grip.x+grip.width&&y>=grip.y+grip.height-10&&y<grip.y+grip.height)target=resize_selected;
 /* The exit button remains a real button. Title-bar window controls
  * also retain their normal close/maximize behavior. */
 if(!target||target==resize_button||(!header_hit&&gtk_widget_get_toplevel(target)!=window)){
  gtk_gesture_set_state(GTK_GESTURE(gesture),GTK_EVENT_SEQUENCE_DENIED);return;
 }
 GdkRectangle rect;if(!resize_bounds(target,&rect)){
  gtk_gesture_set_state(GTK_GESTURE(gesture),GTK_EVENT_SEQUENCE_DENIED);return;
 }
 char key[80];resize_key(target,key);
 if(!*key){gtk_gesture_set_state(GTK_GESTURE(gesture),GTK_EVENT_SEQUENCE_CLAIMED);return;}
 gtk_gesture_set_state(GTK_GESTURE(gesture),GTK_EVENT_SEQUENCE_CLAIMED);
 resize_start_w=resize_preview_w=rect.width;resize_start_h=resize_preview_h=rect.height;
 resize_dx=resize_dy=0;resize_dragging=FALSE;resize_select(target);
}
static void resize_update(GtkGestureDrag *gesture,double dx,double dy,gpointer unused){
 (void)gesture;(void)unused;if(!resize_active||!resize_selected)return;
 resize_dx=dx;resize_dy=dy;
 if(!resize_dragging&&ABS(dx)<4&&ABS(dy)<4)return;
 resize_dragging=TRUE;
 resize_preview_w=CLAMP(resize_start_w+(int)dx,16,1600);resize_preview_h=CLAMP(resize_start_h+(int)dy,16,1000);
 gtk_widget_queue_draw(window);
}
static void resize_end(GtkGestureDrag *gesture,double dx,double dy,gpointer unused){
 (void)gesture;(void)dx;(void)dy;(void)unused;
 if(resize_active&&resize_dragging&&resize_selected){
  ResizeRule *existing;char key[80];resize_key(resize_selected,key);existing=resize_rule(&settings_state,key,FALSE);
  resize_store(resize_selected,ABS(resize_dx)>=4?resize_preview_w:existing?existing->w:0,
                               ABS(resize_dy)>=4?resize_preview_h:existing?existing->h:0);
 }
 resize_dragging=FALSE;gtk_widget_queue_draw(window);
}
static void resize_cancel(GtkGesture *g,GdkEventSequence *sequence,gpointer unused){(void)g;(void)sequence;(void)unused;resize_dragging=FALSE;gtk_widget_queue_draw(window);}
static void resize_exact(void){
 if(!resize_selected)return;
 GtkWidget *target=g_object_ref(resize_selected);
 char key[80];resize_key(target,key);ResizeRule *r=resize_rule(&settings_state,key,FALSE);
 GtkWidget *dialog=gtk_dialog_new_with_buttons("Exact size",GTK_WINDOW(window),GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,
       "Cancel",GTK_RESPONSE_CANCEL,"Reset size",GTK_RESPONSE_REJECT,"Apply",GTK_RESPONSE_ACCEPT,NULL);
 GtkWidget *box=gtk_dialog_get_content_area(GTK_DIALOG(dialog));
 gtk_container_set_border_width(GTK_CONTAINER(box),11);
 GtkWidget *w=gtk_spin_button_new_with_range(0,1600,1),*h=gtk_spin_button_new_with_range(0,1000,1);
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(w),r&&r->w?r->w:gtk_widget_get_allocated_width(target));
 gtk_spin_button_set_value(GTK_SPIN_BUTTON(h),r&&r->h?r->h:gtk_widget_get_allocated_height(target));
 GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
 gtk_box_pack_start(GTK_BOX(row),gtk_label_new("Width"),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(row),w,TRUE,TRUE,0);
 gtk_box_pack_start(GTK_BOX(row),gtk_label_new("Height"),FALSE,FALSE,0);gtk_box_pack_start(GTK_BOX(row),h,TRUE,TRUE,0);
 gtk_box_pack_start(GTK_BOX(box),row,FALSE,FALSE,0);
 gtk_box_pack_start(GTK_BOX(box),gtk_label_new("Logical pixels. Use 0 for automatic sizing."),FALSE,FALSE,0);
 gtk_widget_show_all(dialog);int choice=gtk_dialog_run(GTK_DIALOG(dialog));
 if(choice==GTK_RESPONSE_ACCEPT){gtk_spin_button_update(GTK_SPIN_BUTTON(w));gtk_spin_button_update(GTK_SPIN_BUTTON(h));resize_store(target,gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w)),gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(h)));}
 if(choice==GTK_RESPONSE_REJECT)resize_store(target,0,0);
 gtk_widget_destroy(dialog);g_object_unref(target);
}
static void resize_attach(GtkWidget *header){
 resize_button=gtk_button_new_with_label("Resize");gtk_widget_set_name(resize_button,"interactive-resize");
 gtk_style_context_add_class(gtk_widget_get_style_context(resize_button),"fleet-control");
 gtk_widget_set_no_show_all(resize_button,TRUE);
 gtk_widget_set_tooltip_text(resize_button,"Select an Aether control and drag to resize. Enter opens exact dimensions.");
 gtk_header_bar_pack_start(GTK_HEADER_BAR(header),resize_button);
 g_signal_connect(resize_button,"clicked",G_CALLBACK(resize_toggle),NULL);
 resize_gesture=gtk_gesture_drag_new(window);gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(resize_gesture),GDK_BUTTON_PRIMARY);
 gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(resize_gesture),GTK_PHASE_NONE);
 g_signal_connect(resize_gesture,"drag-begin",G_CALLBACK(resize_begin),NULL);
 g_signal_connect(resize_gesture,"drag-update",G_CALLBACK(resize_update),NULL);
 g_signal_connect(resize_gesture,"drag-end",G_CALLBACK(resize_end),NULL);
 g_signal_connect(resize_gesture,"cancel",G_CALLBACK(resize_cancel),NULL);
 g_signal_connect_after(window,"draw",G_CALLBACK(resize_draw),NULL);
}
