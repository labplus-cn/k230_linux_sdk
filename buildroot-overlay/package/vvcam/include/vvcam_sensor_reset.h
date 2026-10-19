#ifndef VVCAM_SENSOR_RESET_H
#define VVCAM_SENSOR_RESET_H

#include <linux/ioctl.h>

/* Argument is the physical CSI index; the matching MIPI device pulses reset. */
#define VVCAM_MIPI_PULSE_SENSOR_RESET _IOW('v', 0x04, unsigned int)

#endif
