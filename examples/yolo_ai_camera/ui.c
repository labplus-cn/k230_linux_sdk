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
static lv_obj_t *tags[12],*accent,*english;
static int last_count=0;
int open_ui(uint8_t *pixels, uint8_t *frame) {
    lv_init();
    lv_tick_set_cb(ticks);
    display=lv_display_create(552,368);
    lv_sysmon_hide_performance(display);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB888);
    lv_display_set_buffers(display,pixels,NULL,368*552*3,LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display,flush);
    lv_font_t *small=font(16), *medium=font(19), *large=font(27);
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
    for(int i=0;i<12;++i){
        tags[i]=label(root,0,0,small,BG,"");
        lv_obj_set_style_bg_opa(tags[i],235,0);
        lv_obj_set_style_radius(tags[i],5,0);
        lv_obj_set_style_pad_hor(tags[i],5,0);
        lv_obj_add_flag(tags[i],LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_bg_opa(rect(12,10,142,36,12,BG),203,0);
    rect(22,24,8,8,4,MINT);
    counter=label(root,38,15,small,WHITE,"万物识别");
    lv_obj_set_style_bg_opa(rect(189,10,351,36,12,BG),195,0);
    controls=label(root,200,15,small,WHITE,"左右选物  按下朗读  长按灯光  独立键拍照");
    lv_obj_set_style_bg_opa(rect(12,287,528,71,16,BG),222,0);
    accent=rect(24,304,5,37,2,MINT);
    title=label(root,42,299,large,WHITE,"正在启动");
    english=label(root,240,294,medium,MINT,"");
    hint=label(root,240,324,small,MUTED,"");
    return 0;
}
void tag(int i,int x,int y,const char *text,int color) {
    lv_obj_t *t=tags[i];
    lv_label_set_text(t,text);
    lv_obj_set_pos(t,x,y);
    lv_obj_set_style_bg_color(t,C(color),0);
    lv_obj_remove_flag(t,LV_OBJ_FLAG_HIDDEN);
}
void render(const char *name,const char *en,const char *note,const char *amount,int color,int n) {
    for(int i=n;i<last_count;i++)lv_obj_add_flag(tags[i],LV_OBJ_FLAG_HIDDEN);
    last_count=n;
    lv_label_set_text(title,name);
    lv_label_set_text(english,en);
    lv_label_set_text(hint,note);
    lv_label_set_text(counter,amount);
    lv_obj_set_style_bg_color(accent,C(color),0);
    lv_obj_set_style_text_color(english,C(color),0);
    lv_obj_invalidate(camera);
    lv_refr_now(display);
}
