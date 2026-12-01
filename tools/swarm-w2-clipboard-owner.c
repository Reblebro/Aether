/* Native test clipboard owner: offers both real GTK image and text targets,
 * with a bounded artificial delay only in the test owner's image response.
 * No browser settings or real user clipboard are touched outside Xvfb. */
#include <gtk/gtk.h>
#include <stdio.h>
typedef struct {GdkPixbuf *pix;gulong delay_us;} Fixture;
static void provide(GtkClipboard *clipboard,GtkSelectionData *data,guint info,gpointer opaque){
 (void)clipboard;Fixture *f=opaque;
 if(info==1){
  puts("image-request");
  if(f->delay_us)g_usleep(f->delay_us);
  if(!gtk_selection_data_set_pixbuf(data,f->pix)){puts("image-error");return;}
  puts("image-served");
 }else if(info==2){
  if(!gtk_selection_data_set_text(data,"Aether mixed clipboard text",-1)){puts("text-error");return;}
  puts("text-served");
 }
}
static void cleared(GtkClipboard *clipboard,gpointer opaque){
 (void)clipboard;(void)opaque;
 if(gtk_main_level())gtk_main_quit();
}
int main(int argc,char **argv){
 setvbuf(stdout,NULL,_IONBF,0);
 if(!gtk_init_check(&argc,&argv)||argc!=3)return 2;
 char *end=NULL;guint64 ms=g_ascii_strtoull(argv[2],&end,10);
 if(!*argv[2]||!end||*end||ms>3000)return 2;
 GError *error=NULL;GdkPixbuf *pix=gdk_pixbuf_new_from_file(argv[1],&error);
 if(!pix){g_clear_error(&error);return 2;}
 Fixture f={pix,(gulong)(ms*1000)};
 GtkClipboard *clipboard=gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
 GtkTargetList *list=gtk_target_list_new(NULL,0);
 gtk_target_list_add_image_targets(list,1,TRUE);
 gtk_target_list_add_text_targets(list,2);
 gint n=0;GtkTargetEntry *targets=gtk_target_table_new_from_list(list,&n);
 gboolean ok=gtk_clipboard_set_with_data(clipboard,targets,n,provide,cleared,&f);
 gtk_target_table_free(targets,n);gtk_target_list_unref(list);
 if(!ok){g_object_unref(pix);return 2;}
 puts("ready");gtk_main();g_object_unref(pix);return 0;
}
