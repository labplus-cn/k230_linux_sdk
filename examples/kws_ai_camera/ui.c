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
static lv_obj_t *root,*title,*status,*level,*score,*count,*micbar,*probbar,*threshold,*mark;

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
    lv_font_t *small=font(16), *medium=font(19), *large=font(38);
    if(!small || !medium || !large) return -1;
    root=lv_display_get_screen_active(display);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,C(BG),0);
    rect(23,24,10,10,5,MINT);
    label(root,43,14,medium,WHITE,"离线语音唤醒");
    count=label(root,410,16,small,MUTED,"");
    rect(19,60,514,126,18,CARD);
    title=label(root,40,70,large,WHITE,"小楠小楠");
    status=label(root,42,139,medium,MINT,"测量背景音，请保持安静");
    label(root,402,84,small,MUTED,"KWS  /  01");
    label(root,24,202,small,MUTED,"麦克风电平");
    label(root,24,258,small,MUTED,"唤醒分数峰值");
    level=label(root,442,202,small,WHITE,"");
    score=label(root,462,258,small,WHITE,"");
    rect(24,234,504,8,4,CARD);
    rect(24,290,504,8,4,CARD);
    micbar=rect(24,234,1,8,4,0x63bafc);
    probbar=rect(24,290,1,8,4,MINT);
    mark=rect(275,286,2,16,1,WHITE);
    threshold=label(root,24,321,small,MUTED,"");
    return 0;
}
void render(int db,int percent,int state,int hits,int limit) {
    const char *states[]={"测量背景音，请保持安静","等待唤醒","已唤醒   ·   我在","等待下一次唤醒","语音播放失败"};
    lv_label_set_text(title,state==0?"正在校准":state==2?"我在":"请说“小楠小楠”");
    lv_label_set_text(status,states[state]);
    lv_label_set_text_fmt(count,"已唤醒  %d 次",hits);
    lv_label_set_text_fmt(level,"%d dBFS",db);
    lv_label_set_text_fmt(score,"%d.%d%%",percent/10,percent%10);
    lv_obj_set_x(mark,24+limit*504/100);
    lv_label_set_text_fmt(threshold,"阈值 %d%%     左拨更灵敏    ·    右拨减少误唤醒",limit);
    lv_obj_set_width(micbar,1+(db+60)*503/60);
    lv_obj_set_width(probbar,1+percent*503/1000);
    lv_refr_now(display);
}
