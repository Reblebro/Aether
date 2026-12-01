#!/usr/bin/env python3
"""Create separate instrumented sources, never modify the product tree."""
import pathlib,sys
source,out=map(pathlib.Path,sys.argv[1:3])
s=source.read_text()
def replace(a,b):
    global s
    if s.count(a)!=1:raise ValueError("unexpected source anchor: "+a)
    s=s.replace(a,b)
replace('#include <assert.h>','#include <assert.h>\n#include "paint-probe.h"')
replace('int main(int argc,char **argv){','int main(int argc,char **argv){\n pp_start=g_get_monotonic_time();')
replace('static void home(Tab *t){','static void home(Tab *t){\n pp_home_begin();')
replace('gtk_box_pack_start(GTK_BOX(t->page),b,TRUE,TRUE,0);gtk_widget_show_all(b);','gtk_box_pack_start(GTK_BOX(t->page),b,TRUE,TRUE,0);gtk_widget_show_all(b);pp_home_end();')
replace('if(!engine())return 0;\n GtkWidget *v=wk.view_new(wk.ctx);','gint64 ewall=g_get_monotonic_time(),ecpu=pp_cpu();int ok=engine();pp_engine_calls++;pp_accumulate(ewall,ecpu,&pp_engine_wall_sum,&pp_engine_cpu_sum);if(!ok)return 0;\n gint64 vwall=g_get_monotonic_time(),vcpu=pp_cpu();GtkWidget *v=wk.view_new(wk.ctx);pp_view_calls++;pp_accumulate(vwall,vcpu,&pp_view_wall_sum,&pp_view_cpu_sum);')
replace('window=gtk_window_new(GTK_WINDOW_TOPLEVEL);','window=gtk_window_new(GTK_WINDOW_TOPLEVEL);pp_install(window);')
out.write_text(s)
