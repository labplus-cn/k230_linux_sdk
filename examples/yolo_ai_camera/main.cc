#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <sys/wait.h>
#include <spawn.h>
#include "ai_base.h"
#include "labels.h"
#include "lamp.h"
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
void tag(int,int,int,const char *,int);
void render(const char *,const char *,const char *,const char *,int,int);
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
    int stable=0;
public:
    Wheel() {
        int fd=open("/dev/mem",O_RDONLY|O_SYNC);
        auto mem=mmap(nullptr,4096,PROT_READ,MAP_SHARED,fd,0x91105000);
        close(fd);
        if(mem==MAP_FAILED) throw std::runtime_error("FPIOA unavailable");
        pins=static_cast<volatile const uint32_t*>(mem);
        stable=read();
    }
    // Read pad levels only. Never reconfigure the BOOT1 strap.
    int read() const {
        for(int i:{1,7,12,10}) if(!(pins[i] & 0x80000000u)) return i;
        return 0;
    }
    int poll() {
        int k=read();
        if(k==stable)return 0;
        usleep(10000);
        if(k!=read())return 0;
        int prev=stable;
        stable=k;
        return prev==12 ? -12 : prev ? 0 : stable;
    }
};

struct Box {
    int id;
    float score;
    cv::Rect rect;
};
using Boxes=std::vector<Box>;
static float overlap(const cv::Rect &a,const cv::Rect &b) {
    float inter=(a&b).area();
    return inter/(a.area()+b.area()-inter);
}
static Boxes suppress(Boxes &all) {
    std::sort(all.begin(),all.end(),[](auto &a,auto &b){return a.score>b.score;});
    Boxes found;
    for(auto &b:all) {
        if(std::none_of(found.begin(),found.end(),[&](auto &p){
            return b.id==p.id && overlap(b.rect,p.rect)>.45f;
        })) found.push_back(b);
    }
    std::sort(found.begin(),found.end(),[](auto &a,auto &b){
        return a.rect.x+a.rect.width/2 < b.rect.x+b.rect.width/2;
    });
    return found;
}

class Detector:public AIBase {
    static constexpr int side=320, rows=2100;
    cv::Mat input;
public:
    Detector():AIBase("yolov8n_320.kmodel","YOLOv8n",0) {
        if(each_input_size_by_byte_.at(1)!=3*side*side ||
            output_shapes_.at(0)!=std::vector<int>{1,84,rows})
            throw std::runtime_error("unexpected detector shape");
    }
    Boxes detect(const cv::Mat &src) {
        // Preserve the camera aspect ratio and map boxes back through the padding.
        float scale=float(side)/std::max(src.cols,src.rows);
        cv::Size fit(cvRound(src.cols*scale),cvRound(src.rows*scale));
        int x0=(side-fit.width)/2,y0=(side-fit.height)/2;
        input.create(side,side,CV_8UC3);
        input.setTo(cv::Scalar::all(114));
        cv::resize(src,input(cv::Rect(x0,y0,fit.width,fit.height)),fit);
        auto tensor=get_input_tensor(0);
        {
            auto mem=tensor.impl()->to_host().unwrap()->buffer().as_host().unwrap().map(map_access_::map_write).unwrap();
            auto p=reinterpret_cast<unsigned char*>(mem.buffer().data());
            for(int i=0;i<3;i++){
                cv::Mat plane(side,side,CV_8U,p+i*side*side);
                cv::extractChannel(input,plane,2-i);
            }
        }
        hrt::sync(tensor,sync_op_t::sync_write_back,true).expect("input sync");
        run();get_output();
        const float *data=p_outputs_[0];
        Boxes boxes;
        for(int i=0;i<rows;i++){
            float score=.35f; int id=-1;
            for(int c=0;c<80;c++){
                float prob=data[(4+c)*rows+i];
                if(prob>score){score=prob;id=c;}
            }
            if(id<0)continue;
            float cx=data[i]-x0,cy=data[rows+i]-y0,w=data[2*rows+i],h=data[3*rows+i];
            cv::Rect r(cvRound((cx-w*.5f)/scale),cvRound((cy-h*.5f)/scale),
                       cvRound(w/scale),cvRound(h/scale));
            r &= cv::Rect(0,0,src.cols,src.rows);
            if(r.width>=4 && r.height>=4)boxes.push_back({id,std::min(score,1.f),r});
        }
        return suppress(boxes);
    }
};
static int test(Detector &net){
    Boxes b={{1,.4f,{1,1,20,20}},{1,.95f,{0,0,20,20}},{2,.7f,{1,1,20,20}}};
    auto check=suppress(b);
    if(check.size()!=2 || std::any_of(check.begin(),check.end(),[](auto &x){return x.score<.6f;}))return 2;
    for(int i=0;i<80;i++)if(access(("voice/"+std::to_string(i)+".wav").c_str(),R_OK))return 3;
    auto frame=cv::imread("bus.jpg");
    if(frame.empty())return 4;
    auto result=net.detect(frame);
    bool bus=false,person=false;
    for(auto &x:result) {
        printf("%s %.2f ",labels[x.id][1],x.score);
        bus|=x.id==5;person|=x.id==0;
    }
    puts("");
    if(!bus||!person)return 5;
    if(!net.detect(cv::Mat::zeros(320,480,CV_8UC3)).empty())return 6;
    puts("probe passed");
    return 0;
}

struct Selection {
    Box previous{};
    int misses=0;
    int update(const Boxes &boxes,int step) {
        if(boxes.empty()){
            if(++misses>5)previous={};
            return -1;
        }
        int best=0;
        float match=.12f;
        bool tracked=false;
        for(size_t i=0;i<boxes.size();++i){
            auto &b=boxes[i];
            if(previous.rect.area()>0 && b.id==previous.id){
                float iou=overlap(b.rect,previous.rect);
                if(iou>match){match=iou;best=i;tracked=true;}
            }
        }
        if(!tracked){
            if(previous.rect.area()>0 && !step && ++misses<=3)return -1;
            best=std::max_element(boxes.begin(),boxes.end(),[](auto &a,auto &b){
                return a.rect.area()*a.score<b.rect.area()*b.score;
            })-boxes.begin();
        }
        int n=boxes.size();
        best=(best+n+step)%n;
        previous=boxes[best];
        misses=0;
        return best;
    }
};
class Voice {
    pid_t pid=-1;
public:
    bool say(int id){
        if(pid>0)return false;
        string wav="voice/"+std::to_string(id)+".wav";
        char *args[]={const_cast<char*>("aplay"),const_cast<char*>("-q"),wav.data(),nullptr};
        if(posix_spawnp(&pid,"aplay",nullptr,nullptr,args,environ)!=0){pid=-1;return false;}
        return true;
    }
    int poll(){
        int status=0;
        if(pid<=0||waitpid(pid,&status,WNOHANG)<=0)return 0;
        pid=-1;
        return status?-1:1;
    }
    ~Voice(){if(pid>0){kill(pid,SIGTERM);while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}}}
};

static string savePhoto(const cv::Mat &frame,const string &folder){
    if(mkdir(folder.c_str(),0700)&&errno!=EEXIST)return {};
    std::vector<uchar> jpeg;
    if(!cv::imencode(".jpg",frame,jpeg))return {};
    string path=folder+"/YOLO-XXXXXX.jpg";
    int fd=mkstemps(path.data(),4);
    if(fd<0)return {};
    bool ok=write(fd,jpeg.data(),jpeg.size())==ssize_t(jpeg.size());
    if(close(fd)||!ok){unlink(path.c_str());return {};}
    return path;
}

static std::pair<int,int> draw(cv::Mat &canvas,const Boxes &boxes,int selected){
    static const int colors[]={0x72eac6,0x82c7ff,0xff9d86,0xdcb2fc,0xa7e977};
    int accent=0x72eac6,n=0;
    for(int pass=0;pass<2;pass++)for(int i=0;i<int(boxes.size());i++){
        bool focus=i==selected;
        if(focus!=(pass==1))continue;
        auto &b=boxes[i];
        int c=focus?0xffd465:colors[b.id%5];
        if(focus)accent=c;
        cv::Scalar line(c&255,(c>>8)&255,(c>>16)&255);
        cv::rectangle(canvas,b.rect,line,focus?3:2,cv::LINE_AA);
        if(n<(focus?12:11)){
            string name=labels[b.id][0];
            int x=std::clamp(b.rect.x,3,535-int(name.size()/3)*16);
            int y=b.rect.y<72?b.rect.y+3:b.rect.y-25;
            tag(n++,x,std::clamp(y,48,260),name.c_str(),c);
        }
    }
    return {accent,n};
}
static int live(Detector &net){
    puts("model ready");
    Wheel wheel;
    Lamp lamp;
    Voice voice;
    Selection selection;
    cv::VideoCapture cap(1,cv::CAP_V4L2);
    cap.set(cv::CAP_PROP_FRAME_WIDTH,320);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT,240);
    cap.set(cv::CAP_PROP_BUFFERSIZE,2);
    cv::Mat frame,screen(368,552,CV_8UC3),canvas(368,552,CV_8UC3),portrait;
    puts("opening camera");
    if(!cap.read(frame)||frame.size()!=cv::Size(320,240))throw std::runtime_error("BF3238 unavailable");
    if(open_ui(screen.data,canvas.data)||display_open())throw std::runtime_error("display unavailable");
    printf("camera=%dx%d\n",frame.cols,frame.rows);
    int pressedId=-1,frames=0,detected=0;
    bool light=false,holding=false;
    string note;
    double start=timestamp(),pressed=0,until=0;
    auto toast=[&](string s){note=s;until=timestamp()+2;};
    while(running){
        if(!cap.read(frame))throw std::runtime_error("capture failed");
        double now=timestamp();
        int key=wheel.poll();
        int audio=voice.poll();
        if(audio){printf("speech ok=%d\n",audio>0);if(audio<0)toast("播报失败");}
        cv::Mat view=frame(cv::Rect(1,14,318,212));
        Boxes boxes=net.detect(view);
        int selected=selection.update(boxes,key==1?-1:key==7?1:0);
        if(key==12){
            holding=true;pressed=now;
            pressedId=selected<0?-1:boxes[selected].id;
        }
        if(holding && now-pressed>=.8){
            holding=false;
            if(lamp.set(!light)){light=!light;toast(light?"补光灯已开启":"补光灯已关闭");}
            else toast("补光灯不可用");
        }
        if(key==-12 && holding){
            holding=false;
            if(pressedId<0)toast("请先对准物体");
            else if(voice.say(pressedId))toast(string("朗读  ")+labels[pressedId][0]);
            else toast("请稍候再试");
        }
        if(key==10){
            auto path=savePhoto(view,"/root/share/Photos");
            printf("photo saved=%d\n",!path.empty());
            toast(path.empty()?"拍照失败":"已保存 "+path.substr(path.rfind('/')+1));
        }
        cv::resize(view,canvas,canvas.size());
        for(auto &b:boxes){
            b.rect=cv::Rect(cvRound(b.rect.x*552./view.cols),cvRound(b.rect.y*368./view.rows),
                            cvRound(b.rect.width*552./view.cols),cvRound(b.rect.height*368./view.rows));
        }
        auto result=draw(canvas,boxes,selected);
        string name="寻找物体",en="YOLOv8n",hint="请对准常见物体";
        if(selected>=0){
            auto &b=boxes[selected];
            name=labels[b.id][0];en=labels[b.id][1];
            hint="置信度 "+std::to_string(cvRound(b.score*100))+"%    同类 "+
                std::to_string(std::count_if(boxes.begin(),boxes.end(),[&](auto &x){return x.id==b.id;}))+" 个";
        }
        string total="物体 "+std::to_string(boxes.size())+" 个";
        if(light)total+="  灯";
        render(name.c_str(),en.c_str(),now<until?note.c_str():hint.c_str(),total.c_str(),result.first,result.second);
        cv::rotate(screen,portrait,cv::ROTATE_90_CLOCKWISE);
        cv::cvtColor(portrait,portrait,cv::COLOR_BGR2RGB);
        if(present(portrait.data))throw std::runtime_error("display flip failed");
        frames++;detected+=!boxes.empty();
        if(now-start>=10){
            printf("live %.1f fps frames=%d detected=%d\n",frames/(now-start),frames,detected);
            start=now;frames=detected=0;
        }
    }
    display_close();
    return 0;
}
int main(int argc,char **argv)try{
    setvbuf(stdout,nullptr,_IOLBF,0);
    signal(SIGINT,stop);signal(SIGTERM,stop);
    cv::setNumThreads(1);
    Detector net;
    if(argc>1&&string(argv[1])=="--memory"){
        net.detect(cv::Mat::zeros(240,320,CV_8UC3));
        return system("grep -E 'MemAvailable|CmaFree' /proc/meminfo")?1:0;
    }
    if(argc>1&&string(argv[1])=="--test"){
        Selection selection;
        Boxes boxes={{0,.9f,{0,0,55,55}},{1,.95f,{200,0,20,25}}};
        if(selection.update(boxes,0)!=0 || selection.update(boxes,1)!=1)return 9;
        boxes.erase(boxes.begin());
        if(selection.update(boxes,0)!=0 || selection.update({},0)!=-1)return 10;
        auto src=cv::imread("bus.jpg");
        if(src.empty())return 4;
        auto path=savePhoto(src,"/tmp");
        if(path.empty())return 7;
        auto saved=cv::imread(path);
        unlink(path.c_str());
        if(saved.size()!=src.size())return 8;
        return test(net);
    }
    return live(net);
}catch(const std::exception &e){fprintf(stderr,"YOLO: %s\n",e.what());return 1;}
