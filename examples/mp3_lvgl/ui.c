#include <string.h>
#include <lvgl/lvgl.h>
#include <stdint.h>
#include <time.h>

#define BG 0x10121c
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

static lv_obj_t *text[32], *box[32], *bars[24], *progress;
static lv_font_t *sm,*md,*lg;
static void button(int id,int x,int y,int w,int h,int bg,lv_font_t *f,const char *val){
    box[id]=rect(x,y,w,h,h/2,bg);
    lv_obj_add_flag(box[id],LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(box[id],165,LV_STATE_PRESSED);
    lv_obj_add_event_cb(box[id],clicked,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    text[id]=label(box[id],0,0,f,bg==MINT?BG:WHITE,val);
    lv_obj_center(text[id]);
}
static void line(int id,int x,int y,int width,lv_font_t *f,int color){
    text[id]=label(root,x,y,f,color,"");
    lv_obj_set_width(text[id],width);
    lv_label_set_long_mode(text[id],LV_LABEL_LONG_DOT);
    lv_obj_remove_flag(text[id],LV_OBJ_FLAG_CLICKABLE);
}
int build(void){
    sm=font(18); md=font(22); lg=font(28);
    if(!sm||!md||!lg) return -1;
    label(root,24,24,&lv_font_montserrat_28,MINT,"PLAY / 1956");
    button(1,304,14,154,49,CARD,sm,"FFmpeg");
    rect(22,84,436,173,24,0x272441);
    // Grooved record, label and spindle.
    for(int n=0;n<9;n++){
        int r=73-n*6;
        rect(118-r,170-r,r*2,r*2,r,n%2?0x222338:0x161627);
    }
    rect(90,142,56,56,28,0xaf97ff);
    rect(110,162,16,16,8,BG);
    button(15,215,92,203,46,0x443965,sm,"右路混音");
    for(int i=0;i<24;i++) bars[i]=rect(222+i*8,188,5,8,2,MINT);
    line(16,222,209,219,sm,WHITE);
    line(17,24,269,432,lg,WHITE);
    line(18,24,315,432,sm,MUTED);
    button(2,24,352,432,36,BG,sm,"");
    lv_obj_t *track=rect(24,366,432,8,4,0x373952);
    lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);
    progress=rect(24,366,1,8,4,MINT);
    lv_obj_remove_flag(progress,LV_OBJ_FLAG_CLICKABLE);
    button(3,24,400,120,65,CARD,md,"上一首");
    button(4,158,394,164,77,MINT,lg,"播放");
    button(5,336,400,120,65,CARD,md,"下一首");
    button(6,24,490,84,50,CARD,md,"-");
    line(19,135,500,136,sm,WHITE);
    button(7,264,490,84,50,CARD,md,"+");
    button(8,357,490,99,50,CARD,sm,"静音");
    line(20,24,565,260,sm,MUTED);
    button(9,314,551,65,46,CARD,md,"<");
    button(10,391,551,65,46,CARD,md,">");
    for(int i=0;i<2;i++){
        button(11+i,22,605+i*57,436,51,CARD,sm,"");
        lv_obj_set_width(text[11+i],392);
        lv_label_set_long_mode(text[11+i],LV_LABEL_LONG_DOT);
    }
    button(13,22,733,205,52,0x393252,sm,"读取 U 盘");
    button(14,241,733,217,52,0x393252,sm,"交还电脑");
    return 0;
}
void caption(int id,const char *s){
    if(strcmp(lv_label_get_text(text[id]),s)) lv_label_set_text(text[id],s);
}
void draw(int pct,int peak,int selected){
    static int history[24];
    memmove(history,history+1,23*sizeof(int));
    history[23]=peak;
    for(int i=0;i<24;i++){
        int h=5+history[i]*51/32768;
        lv_obj_set_height(bars[i],h);
        lv_obj_set_y(bars[i],197-h);
    }
    lv_obj_set_width(progress,1+431*pct/1000);
    for(int i=0;i<2;i++)
        lv_obj_set_style_text_color(text[11+i],C(i==selected?MINT:WHITE),0);
    lv_refr_now(display);
}
