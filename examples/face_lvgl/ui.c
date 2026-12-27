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
static lv_indev_t *pointer;
static lv_indev_data_t sample;
static lv_obj_t *root, *title, *hint, *badge, *counter, *meter, *camera;
static lv_obj_t *buttons[3], *labels[3];
static lv_image_dsc_t picture;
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
int open_ui(uint8_t *pixels, uint8_t *frame) {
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
    lv_font_t *small=font(18), *medium=font(23), *large=font(34);
    if(!small || !medium || !large) return -1;
    root=lv_display_get_screen_active(display);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,C(BG),0);
    rect(20,29,7,29,3,MINT);
    label(root,39,25,&lv_font_montserrat_28,WHITE,"FACE ID");
    label(root,192,35,&lv_font_montserrat_14,MUTED,"K230  /  1956");
    counter=label(root,345,27,small,MINT,"");
    rect(16,81,448,336,0,CARD);
    picture.header.magic=LV_IMAGE_HEADER_MAGIC;
    picture.header.cf=LV_COLOR_FORMAT_RGB888;
    picture.header.w=448; picture.header.h=336; picture.header.stride=448*3;
    picture.data_size=448*336*3; picture.data=frame;
    camera=lv_image_create(root);
    lv_image_set_src(camera,&picture);
    lv_obj_set_pos(camera,16,81);
    rect(16,435,448,218,22,CARD);
    badge=label(root,38,456,&lv_font_montserrat_16,MINT,"");
    title=label(root,36,486,large,WHITE,"");
    hint=label(root,38,550,small,MUTED,"");
    rect(38,610,404,8,4,0x284255);
    meter=rect(38,610,1,8,4,MINT);
    for(int i=0;i<3;i++){
        buttons[i]=lv_button_create(root);
        lv_obj_t *b=buttons[i];
        lv_obj_remove_style_all(b);
        lv_obj_set_style_radius(b,18,0);
        lv_obj_set_style_bg_opa(b,255,0);
        lv_obj_set_style_bg_opa(b,170,LV_STATE_PRESSED);
        lv_obj_add_event_cb(b,clicked,LV_EVENT_CLICKED,(void*)(intptr_t)(i+1));
        labels[i]=label(b,0,0,medium,WHITE,"");
        lv_obj_center(labels[i]);
    }
    label(root,20,762,&lv_font_montserrat_14,MUTED,"LABPLUS     /     ON-DEVICE AI");
    label(root,360,758,small,MUTED,"本机识别");
    return 0;
}
void render(const char *status, const char *headline, const char *note,
            int count, int level, int accent, const char *a, const char *b, const char *c) {
    const char *items[]={a,b,c};
    lv_label_set_text_fmt(counter,"人脸库  %02d",count);
    lv_label_set_text(badge,status);
    lv_obj_set_style_text_color(badge,C(accent),0);
    lv_label_set_text(title,headline);
    lv_label_set_text(hint,note);
    lv_obj_set_style_bg_color(meter,C(accent),0);
    lv_obj_set_width(meter,level>0 ? 404*level/100 : 1);
    int n=*c ? 3 : (*b ? 2 : 1);
    int width=(448-(n-1)*12)/n;
    for(int i=0;i<3;i++){
        lv_obj_t *btn=buttons[i];
        if(i>=n){ lv_obj_add_flag(btn,LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_remove_flag(btn,LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(btn,16+i*(width+12),675);
        lv_obj_set_size(btn,width,70);
        lv_obj_set_style_bg_color(btn,C(i ? 0x203849 : accent),0);
        lv_obj_set_style_text_color(labels[i],C(i ? WHITE : BG),0);
        lv_label_set_text(labels[i],items[i]);
    }
    lv_obj_invalidate(camera);
    lv_refr_now(display);
}
void refresh(void) {
    lv_obj_invalidate(camera);
    lv_refr_now(display);
}
