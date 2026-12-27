#include <stdio.h>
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
static lv_obj_t *root,*title,*status,*level,*score,*count,*micbar,*threshold,*slots[8];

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
int open_ui(uint8_t *pixels) {
    lv_init();
    lv_tick_set_cb(ticks);
    display=lv_display_create(552,368);
    lv_sysmon_hide_performance(display);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB888);
    lv_display_set_buffers(display,pixels,NULL,368*552*3,LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display,flush);
    lv_font_t *small=font(16), *medium=font(19), *large=font(32);
    if(!small || !medium || !large) return -1;
    root=lv_display_get_screen_active(display);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,C(BG),0);
    label(root,22,12,medium,WHITE,"语音命令");
    count=label(root,235,14,small,MUTED,"");
    score=label(root,435,14,small,MINT,"");
    rect(18,54,516,127,18,CARD);
    title=label(root,36,63,large,WHITE,"正在加载");
    status=label(root,36,122,medium,MINT,"");
    for(int i=0;i<8;i++){
        slots[i]=rect(20+i*65,194,56,42,11,CARD);
        lv_obj_t *n=label(slots[i],0,0,medium,WHITE,"");
        lv_label_set_text_fmt(n,"%02d",i+1);
        lv_obj_center(n);
    }
    label(root,24,249,small,MUTED,"麦克风");
    level=label(root,432,249,small,MUTED,"");
    rect(24,278,504,8,4,CARD);
    micbar=rect(24,278,1,8,4,0x63bafc);
    threshold=label(root,24,312,medium,WHITE,"");
    return 0;
}
void render(const char *head,const char *note,const char *keys,int db,int sel,int mask,int tier,int hits) {
    static const char *modes[]={"灵敏","正常","保守"};
    lv_label_set_text(title,head);
    lv_label_set_text(status,note);
    lv_label_set_text(threshold,keys);
    lv_label_set_text_fmt(count,"已识别 %d 次",hits);
    lv_label_set_text(score,modes[tier]);
    lv_label_set_text_fmt(level,"%d dBFS",db);
    lv_obj_set_width(micbar,1+(db+60)*503/60);
    for(int i=0;i<8;i++) {
        lv_obj_set_style_bg_color(slots[i],C(mask&(1<<i)?0x126454:CARD),0);
        lv_obj_set_style_border_width(slots[i],sel==i?3:0,0);
        lv_obj_set_style_border_color(slots[i],C(0xffc862),0);
    }
    lv_refr_now(display);
}
