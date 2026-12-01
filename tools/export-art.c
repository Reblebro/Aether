#include "../celestial.h"
#include <stdio.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;
 cairo_surface_t *s=make_celestial_scene();if(!s)return 1;
 cairo_status_t status=cairo_surface_write_to_png(s,argv[1]);cairo_surface_destroy(s);if(status)return 1;
 s=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,600,600);
 cairo_t *cr=cairo_create(s);paint_celestial_orb(cr,600,600);cairo_destroy(cr);
 status=cairo_surface_write_to_png(s,argv[2]);cairo_surface_destroy(s);return status?1:0;
}
