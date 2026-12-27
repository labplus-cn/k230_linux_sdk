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
static lv_obj_t *root, *title, *hint, *counter, *meter, *camera;
static lv_obj_t *buttons[3], *labels[3];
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
    lv_font_t *small=font(16), *medium=font(19), *large=font(23);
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
    lv_obj_set_style_bg_opa(rect(12,12,252,46,15,BG),195,0);
    rect(24,28,5,14,2,MINT);
    title=label(root,40,18,large,WHITE,"");
    lv_obj_set_style_bg_opa(rect(417,12,123,40,14,BG),195,0);
    counter=label(root,432,20,small,WHITE,"");
    lv_obj_set_style_bg_opa(rect(12,271,528,85,17,BG),195,0);
    hint=label(root,26,278,small,WHITE,"");
    label(root,360,278,small,MUTED,"左右选择   按下确认");
    meter=rect(24,303,1,3,1,MINT);
    for(int i=0;i<3;i++){
        buttons[i]=rect(0,0,1,1,11,CARD);
        labels[i]=label(buttons[i],0,0,medium,WHITE,"");
        lv_obj_center(labels[i]);
    }
    return 0;
}

void render(const char *headline, const char *note, int count, int level,
            int accent, int selected, const char *a, const char *b, const char *c) {
    const char *items[]={a,b,c};
    lv_label_set_text_fmt(counter,"人脸库  %02d",count);
    lv_label_set_text(title,headline);
    lv_obj_set_style_text_color(title,C(accent),0);
    lv_label_set_text(hint,note);
    lv_obj_set_style_bg_color(meter,C(accent),0);
    lv_obj_set_width(meter,level>0 ? 504*level/100 : 1);
    int n=*c ? 3 : (*b ? 2 : 1);
    int width=(504-8*(n-1))/n;
    for(int i=0;i<3;i++){
        lv_obj_t *btn=buttons[i];
        if(i>=n){ lv_obj_add_flag(btn,LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_remove_flag(btn,LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(btn,24+i*(width+8),311);
        lv_obj_set_size(btn,width,37);
        lv_obj_set_style_bg_color(btn,C(i!=selected ? 0x243d50 : accent),0);
        lv_obj_set_style_bg_opa(btn,i==selected ? 238 : 186,0);
        lv_obj_set_style_text_color(labels[i],C(i!=selected ? WHITE : BG),0);
        lv_label_set_text(labels[i],items[i]);
    }
    lv_obj_invalidate(camera);
    lv_refr_now(display);
}
