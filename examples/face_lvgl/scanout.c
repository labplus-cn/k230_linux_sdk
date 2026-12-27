/* Present native portrait frames. Never reuse a buffer until page flip completes. */
#include <display.h>
#include <thead.h>
#include <poll.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

static struct display *lcd;
static struct display_buffer *frames[2];
static unsigned back;
static int failed;

int display_open(void) {
    lcd = display_init(0);
    if (!lcd || lcd->width != 480 || lcd->height != 800) return -1;
    struct display_plane *plane = display_get_plane(lcd, DRM_FORMAT_BGR888);
    if (!plane) return -2;
    for (int n=0; n<2; ++n) {
        frames[n] = display_allocate_buffer(plane,480,800);
        if (!frames[n] || frames[n]->stride < 1440 ||
            frames[n]->size < frames[n]->stride*800) return -3;
    }
    fprintf(stderr,"DRM BGR888 480x800 stride=%u size=%u, synchronized flips\n",
            frames[0]->stride,frames[0]->size);
    return 0;
}

int present(const uint8_t *rgb) {
    if (failed || !lcd) return -1;
    struct display_buffer *b = frames[back];
    for (int y=0; y<800; ++y)
        memcpy((uint8_t *)b->map + y*b->stride, rgb + 1440*y, 1440);
    thead_csi_dcache_clean_invalid_range(b->map,b->size);
    failed=1;
    if (display_commit_buffer(b,0,0)) return -2;
    struct pollfd p={.fd=lcd->fd, .events=POLLIN};
    int n;
    do { n=poll(&p,1,500); } while(n<0 && errno==EINTR);
    if (n<=0 || !(p.revents & POLLIN)) return -3;
    display_handle_vsync(lcd);
    back ^= 1;
    failed=0;
    return 0;
}

void display_close(void) {
    if (lcd) display_exit(lcd);
    lcd=NULL;
}
