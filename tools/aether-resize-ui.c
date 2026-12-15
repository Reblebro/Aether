#define _POSIX_C_SOURCE 200809L
#define main aether_browser_main
#include "../browser.c"
#undef main
#include <assert.h>
static unsigned phase,waits;
static gboolean passed;
static void click_or_drag(GtkWidget *w,int dx,int dy){
 GdkRectangle r;assert(resize_bounds(w,&r));
 int ox=0,oy=0;gdk_window_get_origin(gtk_widget_get_window(window),&ox,&oy);
 int x=ox+r.x+r.width/2,y=oy+r.y+r.height/2;
 char *cmd=(dx||dy)?g_strdup_printf("xdotool mousemove %d %d mousedown 1 sleep 0.06 mousemove %d %d sleep 0.08 mouseup 1",x,y,x+dx,y+dy)
                  :g_strdup_printf("xdotool mousemove %d %d click 1",x,y);
 int status=-1;assert(g_spawn_command_line_sync(cmd,NULL,NULL,&status,NULL)&&status==0);g_free(cmd);
}
static gboolean stage(gpointer unused){
 (void)unused;
 if(++waits>12){fputs("Resize UI fixture timed out\n",stderr);gtk_main_quit();return G_SOURCE_REMOVE;}
 switch(phase++){
 case 0:settings_state.prefs[P_SIMPLE]=1;chrome_apply(settings_state.tab);break;
 case 1:click_or_drag(resize_button,0,0);break;
 case 2:assert(resize_active);click_or_drag(address,0,0);break;
 case 3:assert(resize_selected==address&&!resize_rule(&settings_state,"orbit-address",FALSE));
        click_or_drag(address,-80,15);break;
 case 4:{
  ResizeRule *r=resize_rule(&settings_state,"orbit-address",FALSE);
  assert(r&&r->w>0&&r->h>0&&resize_active&&resize_selected==address);
  assert(gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook))==1);
  click_or_drag(resize_button,0,0);break;
 }
 case 5:assert(!resize_active&&!wk.handle);
        puts("PASS real mouse click selects without acting, drag saves a size, and Stop exits");
        passed=TRUE;gtk_main_quit();return G_SOURCE_REMOVE;
 }
 return G_SOURCE_CONTINUE;
}
int main(void){
 char *args[]={"aether-resize-ui","--private",NULL};
 g_timeout_add(250,stage,NULL);
 int rc=aether_browser_main(2,args);return rc?rc:!passed;
}
