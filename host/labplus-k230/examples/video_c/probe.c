/* Inspect the capture device without changing the requested format. */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(void) {
    const char *path = "/dev/video1";
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        perror(path);
        return 1;
    }
    struct v4l2_capability cap = {0};
    int rc = 1;
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
        perror("VIDIOC_QUERYCAP");
        goto out;
    }
    printf("%s driver=%s card=%s\n", path, cap.driver, cap.card);
    unsigned flags = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ?
                     cap.device_caps : cap.capabilities;
    struct v4l2_fmtdesc format = {
        .type = (flags & V4L2_CAP_VIDEO_CAPTURE_MPLANE) ?
                V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE
    };
    while (ioctl(fd, VIDIOC_ENUM_FMT, &format) == 0) {
        printf("%.4s %s\n", (char *)&format.pixelformat, format.description);
        ++format.index;
    }
    if (errno != EINVAL || !format.index)
        perror("VIDIOC_ENUM_FMT");
    else
        rc = 0;
out:
    close(fd);
    return rc;
}
