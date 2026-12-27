#include <string.h>
#include <lvgl/lvgl.h>
#include <stdint.h>
#include <time.h>

#define BG 0x0c1521
#define CARD 0x212536
#define MINT 0xbaff66
#define WHITE 0xf3f8ff
#define MUTED 0xa6adc4
#define C lv_color_hex
static lv_display_t *display;
static lv_indev_t *pointer;
static lv_indev_data_t sample;
static lv_obj_t *root;
static int action;

static uint32_t ticks(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec*1000 + t.tv_nsec/1000000);
}
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *pixels) {
    lv_display_flush_ready(d);
}
static void read_touch(lv_indev_t *dev, lv_indev_data_t *data) { *data=sample; }
static void clicked(lv_event_t *e) { action=(int)(intptr_t)lv_event_get_user_data(e); }
int touch(int x, int y, int down) {
    sample.point.x=x;
    sample.point.y=y;
    sample.state=down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    action=0;
    lv_indev_read(pointer);
    return action;
}
static lv_obj_t *rect(int x,int y,int w,int h,int radius,int color) {
    lv_obj_t *o=lv_obj_create(root);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o,x,y);
    lv_obj_set_size(o,w,h);
    lv_obj_set_style_radius(o,radius,0);
    lv_obj_set_style_bg_color(o,C(color),0);
    lv_obj_set_style_bg_opa(o,255,0);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
static lv_obj_t *label(lv_obj_t *parent,int x,int y,const lv_font_t *font,int color,const char *text) {
    lv_obj_t *o=lv_label_create(parent);
    lv_obj_set_style_text_font(o,font,0);
    lv_obj_set_style_text_color(o,C(color),0);
    lv_label_set_text(o,text);
    lv_obj_set_pos(o,x,y);
    return o;
}
static lv_font_t *font(int size) {
    return lv_freetype_font_create("/usr/lib/fonts/SourceHanSansSC-Normal-Min.ttf",
        LV_FREETYPE_FONT_RENDER_MODE_BITMAP,size,LV_FREETYPE_FONT_STYLE_NORMAL);
}
int open_ui(uint8_t *pixels) {
    lv_init();
    lv_tick_set_cb(ticks);
    display=lv_display_create(480,800);
    lv_sysmon_hide_performance(display);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB888);
    lv_display_set_buffers(display,pixels,NULL,480*800*3,LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display,flush);
    pointer=lv_indev_create();
    lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);
    lv_indev_set_mode(pointer,LV_INDEV_MODE_EVENT);
    lv_indev_set_read_cb(pointer,read_touch);
    root=lv_display_get_screen_active(display);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,C(BG),0);
    return 0;
}

static lv_font_t *fonts[4];
int setup_fonts(void){
    int sizes[]={17,20,24,32};
    for(int i=0;i<4;i++){
        fonts[i]=font(sizes[i]);
        if(!fonts[i]) return -1;
    }
    return 0;
}

void clear_ui(void){ lv_obj_clean(root); }
void panel(int x,int y,int w,int h,int radius,int color){
    lv_obj_remove_flag(rect(x,y,w,h,radius,color),LV_OBJ_FLAG_CLICKABLE);
}
void write_ui(int x,int y,int w,int size,int color,const char *s){
    lv_obj_t *o=label(root,x,y,fonts[size],color,s);
    lv_obj_set_width(o,w);
    lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
}
void button(int id,int x,int y,int w,int h,int size,int bg,int fg,const char *s){
    lv_obj_t *o=rect(x,y,w,h,h>50?16:10,bg);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(o,140,LV_STATE_PRESSED);
    lv_obj_add_event_cb(o,clicked,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    lv_obj_t *l=label(o,0,0,fonts[size],fg,s);
    lv_obj_remove_flag(l,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(l);
}
void refresh(void){ lv_refr_now(display); }
