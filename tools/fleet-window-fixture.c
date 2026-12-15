/* CI-only end-to-end fixture. Uses the production GTK buttons and dispatch,
 * but no signed-in tabs/network destinations. WebKit loads local HTML in an
 * ephemeral context, with network requests denied by the fixture's CSP. */
#define main aether_browser_main
#include "../browser.c"
#undef main
#include <webkit2/webkit2.h>
#include <assert.h>

static gint64 started,grid_started,opened,send_started;
static int phase,passed;
static char *prompt;

static GtkWidget *find_widget(GtkWidget *root,const char *name,GType type){
 if((!name||!strcmp(name,gtk_widget_get_name(root)))&&(!type||G_TYPE_CHECK_INSTANCE_TYPE(root,type)))return root;
 if(!GTK_IS_CONTAINER(root))return NULL;
 GList *children=gtk_container_get_children(GTK_CONTAINER(root));
 GtkWidget *found=NULL;
 for(GList *l=children;l&&!found;l=l->next)found=find_widget(l->data,name,type);
 g_list_free(children);return found;
}
static GtkWidget *by_title(const char *prefix){
 GList *tops=gtk_window_list_toplevels();GtkWidget *found=NULL;
 for(GList *l=tops;l&&!found;l=l->next){
  const char *title=gtk_window_get_title(GTK_WINDOW(l->data));
  if(title&&g_str_has_prefix(title,prefix)&&gtk_widget_get_visible(l->data))found=l->data;
 }
 g_list_free(tops);return found;
}
static gboolean type_and_send(gpointer unused){
 (void)unused;
 GtkWidget *compose=by_title("Fleet message");
 if(!compose)return G_SOURCE_CONTINUE;
 GtkWidget *edit=find_widget(compose,NULL,GTK_TYPE_TEXT_VIEW);assert(edit&&gtk_widget_get_mapped(edit));
 opened=g_get_monotonic_time();
 gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(edit)),prompt,-1);
 send_started=g_get_monotonic_time();
 GtkWidget *send=gtk_dialog_get_widget_for_response(GTK_DIALOG(compose),GTK_RESPONSE_ACCEPT);
 assert(send&&gtk_widget_is_sensitive(send));gtk_button_clicked(GTK_BUTTON(send));
 return G_SOURCE_REMOVE;
}
static gboolean measure(gpointer unused){
 (void)unused;
 const gint64 now=g_get_monotonic_time();
 if(now-started>30*G_USEC_PER_SEC){fprintf(stderr,"Fleet window stalled at phase %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
 if(!phase){
  assert(private_mode&&engine());
  for(unsigned i=0;i<WORKER_CAPACITY;++i){
   Tab *t=i?new_tab(NULL,0):active();
   assert(t&&wake(t));
   char *url=g_strdup_printf("https://chatgpt.com/c/e9f32000-dcdf-4d0d-aca7-e4d5c56021e%u",i);
   webkit_web_view_load_html(WEBKIT_WEB_VIEW(t->view),
    "<!doctype html><meta charset=utf-8><meta http-equiv=Content-Security-Policy content=\"default-src 'none'; script-src 'unsafe-inline'\"><title>Ready</title>"
    "<form><div id=prompt-textarea contenteditable=true></div><button type=button disabled data-testid=send-button>Send</button></form>"
    "<script>const e=document.querySelector('#prompt-textarea'),b=document.querySelector('button');"
    "let due;let clicks=0;e.oninput=()=>{clearTimeout(due);due=setTimeout(()=>b.disabled=false,100)};"
    "b.onclick=()=>{const s=e.innerText.trimEnd();++clicks;"
    "document.title=clicks===1&&s.startsWith('Continue the work.\\n')&&s.endsWith('End of prompt.')&&s.length>2500?'Started':'Invalid';};</script>",url);
   g_free(url);
  }
  phase=1;return G_SOURCE_CONTINUE;
 }
 if(phase==1){
  for(int i=0;i<WORKER_CAPACITY;++i){
   GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook),i);
   Tab *t=g_object_get_data(G_OBJECT(p),"tab");
   if(!t||wk.loading(t->view)||g_strcmp0(wk.title(t->view),"Ready"))return G_SOURCE_CONTINUE;
  }
  grid_started=g_get_monotonic_time();
  gtk_button_clicked(GTK_BUTTON(worker_button));phase=2;return G_SOURCE_CONTINUE;
 }
 if(phase==2){
  for(int i=0;i<WORKER_CAPACITY;++i){
   Tab *t=worker_tabs[i];
   if(!t||!gtk_widget_get_mapped(t->view)||gtk_widget_get_allocated_width(t->view)<50)return G_SOURCE_CONTINUE;
  }
  GtkWidget *titlebar=gtk_window_get_titlebar(GTK_WINDOW(window));
  GtkWidget *fleet=find_widget(titlebar,"fleet-compose-button",GTK_TYPE_BUTTON);assert(fleet);
  gint64 grid_ready=g_get_monotonic_time();
  printf("FLEET_WINDOW local_load_ms=%.1f warm_grid_ms=%.1f\n",(grid_started-started)/1000.,(grid_ready-grid_started)/1000.);
  g_timeout_add(10,type_and_send,NULL);
  gtk_button_clicked(GTK_BUTTON(fleet));
  assert(send_started>=opened&&opened>=grid_ready);
  printf("FLEET_WINDOW dialog_ms=%.1f\n",(opened-grid_ready)/1000.);
  phase=3;return G_SOURCE_CONTINUE;
 }
 if(fleet_batch)return G_SOURCE_CONTINUE;
 GtkWidget *receipt=by_title("Fleet: 8 send clicks, 0 skipped, 0 unknown.");
 assert(receipt);
 for(int i=0;i<WORKER_CAPACITY;++i)
  if(g_strcmp0(wk.title(worker_tabs[i]->view),"Started"))return G_SOURCE_CONTINUE;
 printf("FLEET_WINDOW send_8_to_fixture_work_started_ms=%.1f\n",(now-send_started)/1000.);
 assert(now-send_started<8*G_USEC_PER_SEC);
 assert(opened-grid_started<3*G_USEC_PER_SEC);
 g_signal_emit_by_name(receipt,"response",GTK_RESPONSE_CLOSE);
 passed=1;gtk_main_quit();return G_SOURCE_REMOVE;
}
int main(void){
 char *args[]={"aether-fleet-window-test","--private",NULL};
 GString *p=g_string_new("Continue the work.\n");
 for(int i=0;i<48;++i)g_string_append(p,"Keep the changes reversible and measure each improvement.\n");
 g_string_append(p,"End of prompt.");prompt=g_string_free(p,FALSE);
 started=g_get_monotonic_time();g_timeout_add(20,measure,NULL);
 int result=aether_browser_main(2,args);g_free(prompt);return result?result:!passed;
}
