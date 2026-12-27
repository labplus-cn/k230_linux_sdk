#include <lvgl/lvgl.h>
#include <stdint.h>
#include <time.h>

#define BG 0x09141f
#define CARD 0x132637
#define MINT 0x57e7c2
#define WHITE 0xf3f8ff
#define MUTED 0xacc2d4
#define C lv_color_hex
static lv_display_t *display;
static lv_obj_t *root, *title, *hint, *counter, *camera;
static lv_obj_t *controls;
static lv_image_dsc_t picture;


static uint32_t ticks(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec*1000 + t.tv_nsec/1000000);
}
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *pixels) {
    lv_display_flush_ready(d);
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
int open_ui(uint8_t *pixels, uint8_t *frame) {
    lv_init();
    lv_tick_set_cb(ticks);
    display=lv_display_create(552,368);
    lv_sysmon_hide_performance(display);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB888);
    lv_display_set_buffers(display,pixels,NULL,368*552*3,LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display,flush);
    lv_font_t *small=font(16), *medium=font(19), *large=font(24);
    if(!small || !medium || !large) return -1;
    root=lv_display_get_screen_active(display);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    picture.header.magic=LV_IMAGE_HEADER_MAGIC;
    picture.header.cf=LV_COLOR_FORMAT_RGB888;
    picture.header.w=552; picture.header.h=368; picture.header.stride=552*3;
    picture.data_size=552*368*3; picture.data=frame;
    camera=lv_image_create(root);
    lv_image_set_src(camera,&picture);
    lv_obj_set_pos(camera,0,0);
    lv_obj_set_style_bg_opa(rect(12,12,376,52,14,BG),207,0);
    rect(24,29,5,18,2,MINT);
    title=label(root,40,18,large,WHITE,"正在启动");
    lv_obj_set_width(title,338);
    lv_label_set_long_mode(title,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_bg_opa(rect(399,12,141,42,14,BG),198,0);
    counter=label(root,414,21,small,MINT,"");
    lv_obj_set_style_bg_opa(rect(12,308,528,48,13,BG),202,0);
    hint=label(root,24,320,small,WHITE,"");
    controls=label(root,315,317,medium,MINT,"");
    return 0;
}

void render(const char *plate, const char *note, const char *status, const char *keys, int confirmed) {
    lv_label_set_text(title,plate);
    lv_obj_set_style_text_color(title,C(confirmed>0 ? MINT : confirmed<0 ? 0xffcc65 : WHITE),0);
    lv_label_set_text(hint,note);
    lv_label_set_text(counter,status);
    lv_label_set_text(controls,keys);
    lv_obj_invalidate(camera);
    lv_timer_handler();
    lv_refr_now(display);
}
