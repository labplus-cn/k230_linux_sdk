#include <fstream>
#include "ocr_reco.h"
#include <algorithm>
#include <cmath>
#include <sys/wait.h>
#include <sys/resource.h>
#include <opencv2/videoio.hpp>
#include <chrono>
#include <cstdio>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/file.h>

extern "C" {
int open_ui(uint8_t *,uint8_t *);
int display_open();
int present(const uint8_t *);
void display_close();
void render(const char *,const char *,const char *,const char *,int);
}
using std::string;
static volatile sig_atomic_t running=1;
static void stop(int) { running=0; }
static double timestamp() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

class Wheel {
    volatile const uint32_t *pins;
    int raw=0,stable=0;
    double changed=0;
public:
    Wheel() {
        int fd=open("/dev/mem",O_RDONLY|O_SYNC);
        auto mem=mmap(nullptr,4096,PROT_READ,MAP_SHARED,fd,0x91105000);
        close(fd);
        if(mem==MAP_FAILED) throw std::runtime_error("FPIOA unavailable");
        pins=static_cast<volatile const uint32_t*>(mem);
        raw=stable=read();
    }
    // Read pad levels only. Never reconfigure the BOOT1 strap.
    int read() const {
        for(int i:{1,7,12,10}) if(!(pins[i] & 0x80000000u)) return i;
        return 0;
    }
    int poll(double now) {
        int k=read();
        if(k!=raw) {raw=k;changed=now;}
        if(raw==stable || now-changed<.025) return 0;
        int prev=stable;
        stable=raw;
        return prev ? 0 : stable;
    }
};

class Scanner {

    int height=84;
public:
    string text;
    cv::Rect region(const cv::Mat &frame) {
        return {frame.cols/12,(frame.rows-height)/2,frame.cols*5/6,height};
    }
    void adjust(int step) {height=std::clamp(height+step*12,36,144);}
    bool recognize(const cv::Mat &frame) {
        // nncase aborts on MMZ allocation failure. Keep the UI alive and
        // release all KPU allocations before reopening the camera.
        int channel[2];
        if(pipe(channel)) return false;
        auto child=fork();
        if(child==0) {
            close(channel[0]);
            struct rlimit noCore={0,0};
            setrlimit(RLIMIT_CORE,&noCore);
            try {
                OCRReco reader("ocr_rec_int16.kmodel",6549,0);
                auto crop=frame(region(frame)).clone();
                reader.pre_process(crop);
                reader.inference();
                auto result=reader.post_process();
                auto n=write(channel[1],result.data(),result.size());
                _exit(n==ssize_t(result.size())?0:1);
            } catch(...) { _exit(2); }
        }
        close(channel[1]);
        if(child<0) {close(channel[0]);return false;}
        char buf[1024];
        ssize_t n;
        do {n=read(channel[0],buf,sizeof(buf));} while(n<0 && errno==EINTR);
        close(channel[0]);
        int status=0;
        while(waitpid(child,&status,0)<0) if(errno!=EINTR) return false;
        if(n<0 || !WIFEXITED(status) || WEXITSTATUS(status)!=0) return false;
        text.assign(buf,n);
        return true;
    }
    void draw(cv::Mat &canvas,const cv::Mat &frame,bool frozen) {
        cv::resize(frame,canvas,canvas.size());
        float scale=float(canvas.cols)/frame.cols;
        auto box=region(frame);
        cv::rectangle(canvas,cv::Point2f(box.tl())*scale,cv::Point2f(box.br())*scale,
                      cv::Scalar(194,231,87),2);
        render(text.empty()?(frozen?"未读到文字":"对准一行文字"):text.c_str(),
            "左右调框高",frozen?"INT16 定格":"INT16 预览",
            frozen?"按下继续   独立键重试":"按下或独立键识别",!text.empty());
    }
};

int main(int argc,char **argv) try {
    setvbuf(stdout,nullptr,_IOLBF,0);
    signal(SIGTERM,stop);signal(SIGINT,stop);
    cv::setNumThreads(1);
    std::ifstream dict("dict_ocr.txt");
    string entry;
    int count=0;
    while(std::getline(dict,entry)) ++count;
    if(count!=6549) throw std::runtime_error("missing or invalid OCR dictionary");
    Scanner scanner;
    if(argc==2 && string(argv[1])=="--test") {
        cv::Mat sample(320,480,CV_8UC3,cv::Scalar::all(255));
        cv::putText(sample,"K230",{95,192},cv::FONT_HERSHEY_SIMPLEX,3,cv::Scalar::all(0),5,cv::LINE_AA);

        scanner.recognize(sample);
        printf("test result=%s\n",scanner.text.c_str());
        return scanner.text=="K230"?0:2;
    }
    Wheel wheel;
    cv::VideoCapture cap;
    cv::Mat frame,canvas(368,552,CV_8UC3),screen(368,552,CV_8UC3),rgb,portrait;
    if(open_ui(screen.data,canvas.data) || display_open()) throw std::runtime_error("display unavailable");
    bool frozen=false;
    bool check=argc==2 && string(argv[1])=="--camera-test";
    auto draw=[&] {
        scanner.draw(canvas,frame,frozen);
        cv::cvtColor(screen,rgb,cv::COLOR_BGR2RGB);
        cv::rotate(rgb,portrait,cv::ROTATE_90_CLOCKWISE);
        if(present(portrait.data)) throw std::runtime_error("DRM page flip failed");
    };
    int frames=0,cycles=0;
    while(running) {
        int key=wheel.poll(timestamp());
        if(check && frames>=20) key=12;
        if(key==12 && frozen) {
            frozen=false;
            scanner.text.clear();
            frames=0;
        } else if((key==10 || key==12) && !frame.empty()) {
            frozen=true;
            cap.release();
            scanner.text="识别中";
            draw();
            double start=timestamp();
            bool ok=scanner.recognize(frame);
            if(!ok) scanner.text="内存不足或推理失败";
            printf("INT16 ok=%d nonempty=%d time=%.3f s\n",ok,ok&&!scanner.text.empty(),timestamp()-start);
            draw();
            if(check && (!ok || ++cycles==2)) {display_close();return ok?0:3;}
            continue;
        }
        if(frozen) {usleep(10000);draw();continue;}
        if(!cap.isOpened()) {
            cap.open(1,cv::CAP_V4L2);
            cap.set(cv::CAP_PROP_FRAME_WIDTH,480);
            cap.set(cv::CAP_PROP_FRAME_HEIGHT,320);
            cap.set(cv::CAP_PROP_BUFFERSIZE,2);
        }
        scanner.adjust(key==1?-1:key==7?1:0);
        if(!cap.read(frame)) throw std::runtime_error("BF3238 unavailable");
        ++frames;
        draw();
    }
    display_close();
    return 0;
} catch(const std::exception &e) {
    fprintf(stderr,"ocr_v4: %s\n",e.what());
    return 1;
}
