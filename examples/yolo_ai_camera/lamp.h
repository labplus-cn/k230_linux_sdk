#pragma once
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstring>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
// GPIO8 is the active-high CAM_LED on the V4. The GPIO driver controls
// direction, while the pad's separate output enable is in FPIOA.
class Lamp {
    int line=-1;
    volatile uint32_t *pads=nullptr;
    uint32_t original=0;
public:
    bool set(bool on){
        if(line<0){
            int chip=open("/dev/gpiochip0",O_RDONLY|O_CLOEXEC);
            if(chip<0)return false;
            gpiohandle_request req{};
            req.lineoffsets[0]=8;req.lines=1;req.flags=GPIOHANDLE_REQUEST_OUTPUT;
            strcpy(req.consumer_label,"open-kws");
            int rc=ioctl(chip,GPIO_GET_LINEHANDLE_IOCTL,&req);
            close(chip);
            if(rc<0)return false;
            int fd=open("/dev/mem",O_RDWR|O_SYNC|O_CLOEXEC);
            void *p=mmap(nullptr,4096,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0x91105000);
            if(fd>=0)close(fd);
            if(p==MAP_FAILED){close(req.fd);return false;}
            pads=static_cast<volatile uint32_t*>(p);
            original=pads[8]&0x3fff;
            if(original&0x3800){munmap(p,4096);pads=nullptr;close(req.fd);return false;}
            line=req.fd;
            fcntl(line,F_SETFD,FD_CLOEXEC);
            pads[8]=original|0x80;
        }
        gpiohandle_data data{};
        data.values[0]=on;
        return ioctl(line,GPIOHANDLE_SET_LINE_VALUES_IOCTL,&data)==0;
    }
    ~Lamp(){
        if(line>=0){
            set(false);
            pads[8]=original;
            munmap((void*)pads,4096);
            close(line);
        }
    }
};
