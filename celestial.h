#ifndef AETHER_CELESTIAL_H
#define AETHER_CELESTIAL_H
#include <stddef.h>
#include <cairo.h>
/* Native celestial art, entirely local. The shared background is rendered
 * once on demand, then scaled uniformly and cropped to the viewport. */
static unsigned int sky_rand(unsigned int *seed){
 *seed=*seed*1664525u+1013904223u;return *seed;
}
static double sky_unit(unsigned int *seed){return (double)(sky_rand(seed)>>8)/16777216.0;}
static void sky_glow(cairo_t *cr,double x,double y,double rx,double ry,double r,double g,double b,double alpha){
 cairo_save(cr);cairo_translate(cr,x,y);cairo_scale(cr,rx,ry);
 cairo_pattern_t *p=cairo_pattern_create_radial(0,0,0,0,0,1);
 cairo_pattern_add_color_stop_rgba(p,0,r,g,b,alpha);
 cairo_pattern_add_color_stop_rgba(p,.35,r,g,b,alpha*.57);
 cairo_pattern_add_color_stop_rgba(p,1,r,g,b,0);
 cairo_set_source(cr,p);cairo_arc(cr,0,0,1,0,6.283185307179586);cairo_fill(cr);
 cairo_pattern_destroy(p);cairo_restore(cr);
}
static cairo_surface_t *make_celestial_scene(void){
 cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,1280,720);
 if(cairo_surface_status(surface)!=CAIRO_STATUS_SUCCESS){cairo_surface_destroy(surface);return NULL;}
 cairo_t *cr=cairo_create(surface);
 const double pi=3.14159265358979323846;
 cairo_set_source_rgb(cr,.023,.025,.061);cairo_paint(cr);
 sky_glow(cr,685,286,740,410,.20,.105,.39,.65);
 sky_glow(cr,1100,440,490,310,.08,.21,.42,.48);
 sky_glow(cr,120,220,420,250,.24,.12,.37,.35);
 unsigned int seed=4200u;
 /* Layers of irregular wisps form a diagonal galactic cloud. */
 for(int i=0;i<240;i++){
  double x=sky_unit(&seed)*1440-80;
  double y=480-x*.29+(sky_unit(&seed)-.5)*160;
  double rx=20+sky_unit(&seed)*125,ry=12+sky_unit(&seed)*48;
  double t=sky_unit(&seed),alpha=.016+sky_unit(&seed)*.052;
  cairo_save(cr);cairo_translate(cr,x,y);cairo_rotate(cr,-.34+(sky_unit(&seed)-.5)*.42);
  sky_glow(cr,0,0,rx,ry,.28+t*.34,.13+t*.12,.48+t*.38,alpha);
  cairo_restore(cr);
 }
 for(int i=0;i<1250;i++){
  double x=sky_unit(&seed)*1280,y=sky_unit(&seed)*720;
  double p=sky_unit(&seed),radius=.25+p*.55;
  cairo_set_source_rgba(cr,.72+p*.28,.76+p*.24,1,.12+p*.55);
  cairo_arc(cr,x,y,radius,0,2*pi);cairo_fill(cr);
  if(p>.992){
   sky_glow(cr,x,y,8,8,.58,.64,1,.34);
   cairo_set_source_rgba(cr,.85,.86,1,.50);cairo_set_line_width(cr,.7);
   cairo_move_to(cr,x-4,y);cairo_line_to(cr,x+4,y);cairo_move_to(cr,x,y-4);cairo_line_to(cr,x,y+4);cairo_stroke(cr);
  }
 }
 /* Distant planetary silhouette with a slender illuminated crescent. */
 cairo_save(cr);cairo_translate(cr,196,183);
 sky_glow(cr,0,0,113,113,.43,.30,.80,.19);
 cairo_pattern_t *planet=cairo_pattern_create_radial(-54,-57,2,0,0,91);
 cairo_pattern_add_color_stop_rgb(planet,0,.30,.23,.49);
 cairo_pattern_add_color_stop_rgb(planet,.55,.10,.08,.21);
 cairo_pattern_add_color_stop_rgb(planet,1,.022,.025,.066);
 cairo_set_source(cr,planet);cairo_arc(cr,0,0,91,0,2*pi);cairo_fill(cr);cairo_pattern_destroy(planet);
 cairo_set_line_width(cr,1.2);cairo_set_source_rgba(cr,.73,.57,1,.63);
 cairo_arc(cr,0,0,91,pi*1.02,pi*1.71);cairo_stroke(cr);cairo_restore(cr);
 /* Delicate horizon glow and silhouetted terrain at the bottom. */
 sky_glow(cr,680,695,720,100,.46,.26,.82,.43);
 for(int layer=0;layer<3;layer++){
  cairo_move_to(cr,0,720);cairo_line_to(cr,0,640+layer*24);
  for(int x=0;x<=1280;x+=20){
   double y=642+layer*24+(sky_unit(&seed)-.5)*(44-layer*8);
   cairo_line_to(cr,x,y);
  }
  cairo_line_to(cr,1280,720);cairo_close_path(cr);
  cairo_set_source_rgb(cr,.052-layer*.010,.045-layer*.009,.105-layer*.019);cairo_fill(cr);
 }
 cairo_destroy(cr);return surface;
}
static void paint_celestial_orb(cairo_t *cr,double width,double height){
 double scale=(width<height?width:height)/300.0;
 if(scale<=0)return;
 const double pi=3.14159265358979323846;
 cairo_save(cr);cairo_translate(cr,width/2,height/2);cairo_scale(cr,scale,scale);
 sky_glow(cr,0,0,147,147,.48,.20,1,.38);
 sky_glow(cr,2,3,105,105,.28,.36,.90,.27);
 /* Rear orbital arcs. The planet occludes the rear half. */
 cairo_save(cr);cairo_rotate(cr,-.46);cairo_scale(cr,1,.31);
 cairo_set_line_width(cr,3.6);cairo_set_source_rgba(cr,.46,.26,.86,.65);cairo_arc(cr,0,0,133,0,2*pi);cairo_stroke(cr);
 cairo_set_line_width(cr,1.1);cairo_set_source_rgba(cr,.88,.68,1,.87);cairo_arc(cr,0,0,143,0,2*pi);cairo_stroke(cr);cairo_restore(cr);
 cairo_save(cr);cairo_arc(cr,0,0,76,0,2*pi);cairo_clip(cr);
 cairo_pattern_t *sphere=cairo_pattern_create_radial(-25,-28,4,0,0,80);
 cairo_pattern_add_color_stop_rgb(sphere,0,.97,.83,1);
 cairo_pattern_add_color_stop_rgb(sphere,.25,.55,.32,.87);
 cairo_pattern_add_color_stop_rgb(sphere,.64,.21,.14,.46);
 cairo_pattern_add_color_stop_rgb(sphere,1,.045,.043,.15);
 cairo_set_source(cr,sphere);cairo_paint(cr);cairo_pattern_destroy(sphere);
 unsigned int seed=2026u;
 for(int i=0;i<165;i++){
  double x=sky_unit(&seed)*152-76,y=sky_unit(&seed)*152-76;
  double rx=9+sky_unit(&seed)*29,ry=4+sky_unit(&seed)*13;
  double q=sky_unit(&seed);
  cairo_save(cr);cairo_translate(cr,x,y);cairo_rotate(cr,-.4+q*.9);
  sky_glow(cr,0,0,rx,ry,.47+q*.39,.26+q*.23,.85+q*.15,.025+q*.065);cairo_restore(cr);
 }
 sky_glow(cr,-8,-4,49,49,.99,.79,1,.56);
 cairo_restore(cr);
 cairo_set_line_width(cr,1.3);cairo_set_source_rgba(cr,.80,.66,1,.85);cairo_arc(cr,0,0,76,0,2*pi);cairo_stroke(cr);
 cairo_save(cr);cairo_rotate(cr,-.46);cairo_scale(cr,1,.31);
 cairo_set_line_width(cr,5);cairo_set_source_rgba(cr,.49,.27,.90,.63);cairo_arc(cr,0,0,133,0,pi);cairo_stroke(cr);
 cairo_set_line_width(cr,1.4);cairo_set_source_rgba(cr,.92,.75,1,.94);cairo_arc(cr,0,0,143,0,pi);cairo_stroke(cr);cairo_restore(cr);
 cairo_save(cr);cairo_rotate(cr,.86);cairo_scale(cr,1,.52);
 cairo_set_line_width(cr,1.15);cairo_set_source_rgba(cr,.53,.75,1,.61);cairo_arc(cr,0,0,109,0,2*pi);cairo_stroke(cr);cairo_restore(cr);
 /* Small luminous central star, rather than an instrument reticle. */
 sky_glow(cr,-8,-4,39,39,.93,.76,1,.65);
 cairo_move_to(cr,-8,-27);cairo_line_to(cr,-3,-9);cairo_line_to(cr,15,-4);cairo_line_to(cr,-3,1);
 cairo_line_to(cr,-8,19);cairo_line_to(cr,-13,1);cairo_line_to(cr,-31,-4);cairo_line_to(cr,-13,-9);cairo_close_path(cr);
 cairo_set_source_rgba(cr,.97,.91,1,.93);cairo_fill(cr);
 cairo_restore(cr);
}
#endif
