#include "setting.h"
#include "licence_reco.h"
#include <algorithm>
#include <cmath>
#include <deque>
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

struct Plate {
    BoxPoint box;
    cv::Rect bounds;
};

static bool plausible(const string &s);

class Reader {
    LicenceDetect detector{"LPD_640.kmodel",.20f,.2f,0};
    LicenceReco ocr{"licence_reco.kmodel",74,0};
public:
    std::vector<Plate> detect(const cv::Mat &image) {
        std::vector<BoxPoint> boxes;
        detector.pre_process(image);
        detector.inference();
        detector.post_process({image.cols,image.rows},boxes);
        std::vector<Plate> plates;
        for (auto &box:boxes) {
            std::vector<cv::Point2f> points(box.vertices,box.vertices+4);
            if (!std::all_of(points.begin(),points.end(),[&](auto p){
                return p.x>=0 && p.y>=0 && p.x<image.cols && p.y<image.rows;
            })) continue;
            auto rect=cv::minAreaRect(points);
            float w=std::max(rect.size.width,rect.size.height);
            float h=std::min(rect.size.width,rect.size.height);
            if(h<6 || w<24 || w<1.6*h || w>7*h) continue;
            plates.push_back({box,cv::boundingRect(points)});
        }
        std::sort(plates.begin(),plates.end(),[](auto &a,auto &b){
            return a.bounds.x<b.bounds.x;
        });
        return plates;
    }
    string read(const cv::Mat &image,const Plate &plate) {
        cv::Mat crop,gray;
        std::vector<cv::Point2f> corners(4);
        ocr.warppersp(image,crop,plate.box,corners);
        if(crop.empty()) return {};
        cv::cvtColor(crop,gray,cv::COLOR_BGR2GRAY);
        auto result=decode(gray);
        if(plausible(result)) return result;

        // Retry the detected quadrilateral directly, preserving perspective.
        auto &v=plate.box.vertices;
        std::vector<cv::Point2f> src(v,v+4);
        std::sort(src.begin(),src.end(),[](auto a,auto b){return a.x<b.x;});
        if(src[0].y>src[1].y) std::swap(src[0],src[1]);
        if(src[2].y>src[3].y) std::swap(src[2],src[3]);
        std::vector<cv::Point2f> dst={{0,0},{0,47},{167,0},{167,47}};
        cv::warpPerspective(image,crop,cv::getPerspectiveTransform(src,dst),{168,48});
        cv::cvtColor(crop,gray,cv::COLOR_BGR2GRAY);
        auto retry=decode(gray);
        return plausible(retry) || result.empty() ? retry : result;
    }
private:
    string decode(cv::Mat &gray) {
        ocr.pre_process(gray);
        ocr.inference();
        string result;
        ocr.post_process(result);
        return result;
    }
};

// Ordinary and new-energy mainland plates. The SDK dictionary emits UTF-8.
static bool plausible(const string &s) {
    if((s.size()!=9 && s.size()!=10) || (s[0]&0xf0)!=0xe0 ||
       (s[1]&0xc0)!=0x80 || (s[2]&0xc0)!=0x80) return false;
    static const string provinces="皖沪津渝冀晋蒙辽吉黑苏浙京闽赣鲁豫鄂湘粤桂琼川贵云藏陕甘青宁新";
    if(provinces.find(s.substr(0,3))==string::npos) return false;
    const string letters="ABCDEFGHJKLMNPQRSTUVWXYZ";
    return letters.find(s[3])!=string::npos &&
           s.find_first_not_of(letters+"0123456789",4)==string::npos;
}

struct Result {
    std::vector<Plate> plates;
    int index=0;
    string candidate;
    int hits=0;
    bool manual=false;
    std::deque<string> history;
    void vote(const string &fresh) {
        history.push_back(plausible(fresh)?fresh:string{});
        if(history.size()>5) history.pop_front();
        candidate=fresh;
        hits=0;
        for(const auto &s:history) {
            if(s.empty()) continue;
            int count=std::count(history.begin(),history.end(),s);
            if(count>=3) {candidate=s;hits=3;break;}
            if(s==fresh) hits=count;
        }
    }
    void update(Reader &reader,const cv::Mat &frame,int step) {
        cv::Rect old=plates.empty()?cv::Rect():plates[index].bounds;
        plates=reader.detect(frame);
        int n=plates.size();
        if(!n) {*this=Result{};return;}
        double best=.25;
        index=-1;
        for(int i=0;i<n;i++) {
            const auto &box=plates[i].bounds;
            double overlap=(box&old).area();
            double iou=overlap/(box.area()+old.area()-overlap);
            if(iou>best) {best=iou;index=i;}
        }
        if(index<0) {
            history.clear();
            manual=false;
            index=std::max_element(plates.begin(),plates.end(),[](auto &a,auto &b) {
                return a.bounds.area()<b.bounds.area();
            })-plates.begin();
        }
        if(step && n>1) {
            index=(index+n+step)%n;
            manual=true;
            history.clear();
        }
        string fresh=reader.read(frame,plates[index]);
        // Limit the cost on pages with many thumbnails. Keep manual selection.
        if(!manual && !plausible(fresh) && hits<3) {
            for(int j=1;j<std::min(n,4);++j) {
                int other=(index+j)%n;
                auto alt=reader.read(frame,plates[other]);
                if(plausible(alt)) {
                    index=other;
                    history.clear();
                    fresh=alt;
                    break;
                }
            }
        }
        vote(fresh);
    }
    void draw(cv::Mat &canvas,const cv::Mat &image,bool demo,bool paused) const {
        double scale=std::min(double(canvas.cols)/image.cols,double(canvas.rows)/image.rows);
        cv::Size size(cvRound(image.cols*scale),cvRound(image.rows*scale));
        cv::Point offset((canvas.cols-size.width)/2,(canvas.rows-size.height)/2);
        canvas.setTo(cv::Scalar(30,19,10));
        cv::Mat target=canvas(cv::Rect(offset,size));
        cv::resize(image,target,size);
        for(int i=0;i<int(plates.size());++i) {
            auto &v=plates[i].box.vertices;
            auto color=i!=index ? cv::Scalar(225,225,225) :
                hits>=3 ? cv::Scalar(194,231,87) : cv::Scalar(100,200,255);
            for(int j=0;j<4;++j)
                cv::line(target,v[j]*scale,v[(j+1)%4]*scale,color,i==index?2:1,cv::LINE_AA);
        }
        string state=demo?"内置样图":paused?"已暂停":"实时扫描";
        if(!plates.empty()) state+="  "+std::to_string(index+1)+"/"+std::to_string(plates.size());
        int length=std::count_if(candidate.begin(),candidate.end(),
            [](unsigned char c){return (c&0xc0)!=0x80;});
        bool visible=length>0 && length<=8;
        const char *title=plates.empty()?"寻找车牌":visible?candidate.c_str():length?"字符过多":"请靠近车牌";
        string hint=plates.empty()?"请将车牌对准画面中央":!length?"请保持车牌清晰完整":
            std::to_string(length)+" 位  "+(hits==3?"已确认":hits?"正在确认":
                length==7 || length==8?"格式待核对":"非标准位数");
        if(plates.size()>1) hint+="  左右选牌";
        render(title,hint.c_str(),state.c_str(),demo?"独立键返回实时":paused?"按下继续   独立键样图":"按下暂停   独立键样图",hits==3?1:visible?-1:0);
    }
};

static int test(Reader &reader,const cv::Mat &sample) {
    Result votes;
    for(auto s:{"京A12345","京A1234","京A12345","","京A12345"}) votes.vote(s);
    if(votes.hits!=3 || votes.candidate!="京A12345") return 4;
    votes.vote("京A1234");
    if(votes.hits || votes.candidate!="京A1234") return 5;
    Result result;
    for(int i=0;i<3;i++) result.update(reader,sample,0);
    printf("SDK sample: count=%zu text=%s stable=%d\n",result.plates.size(),result.candidate.c_str(),result.hits);
    if(result.hits!=3 || result.candidate!="粤BD01940") return 2;
    result.update(reader,cv::Mat::zeros(320,480,CV_8UC3),0);
    return result.hits==0 && result.candidate.empty()?0:3;
}

static void run(Reader &reader,const cv::Mat &sample) {
    Wheel wheel;
    cv::VideoCapture cap(1,cv::CAP_V4L2);
    cap.set(cv::CAP_PROP_FRAME_WIDTH,480);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT,320);
    cap.set(cv::CAP_PROP_BUFFERSIZE,2);
    cv::Mat frame,frozen,canvas(368,552,CV_8UC3),screen(368,552,CV_8UC3),rgb,portrait;
    if(!cap.read(frame)) throw std::runtime_error("BF3238 unavailable");
    printf("BF3238 %dx%d\n",frame.cols,frame.rows);
    if(open_ui(screen.data,canvas.data) || display_open()) throw std::runtime_error("display unavailable");
    bool paused=false,demo=false;
    Result result;
    double start=timestamp();
    int frames=0,detected=0,readable=0,confirmed=0;
    while(running) {
        if(!cap.read(frame)) throw std::runtime_error("camera stopped");
        int key=wheel.poll(timestamp());
        if(key==10) {
            demo=!demo;paused=false;result=Result{};
            printf("mode=%s\n",demo?"sample":"live");
        }
        if(key==12 && !demo) {
            paused=!paused;
            if(!paused) result=Result{};
            else frozen=frame.clone();
            printf("paused=%d\n",paused);
        }
        if(paused && key!=12) continue;
        int step=key==1?-1:key==7?1:0;
        if(demo && result.hits==3 && !step) continue;
        const cv::Mat &input=demo?sample:paused?frozen:frame;
        result.update(reader,input,step);
        result.draw(canvas,input,demo,paused);
        cv::cvtColor(screen,rgb,cv::COLOR_BGR2RGB);
        cv::rotate(rgb,portrait,cv::ROTATE_90_CLOCKWISE);
        if(present(portrait.data)) throw std::runtime_error("DRM page flip failed");
        if(demo || paused) {
            frames=detected=readable=confirmed=0;
            start=timestamp();
            continue;
        }
        ++frames;
        detected+=!result.plates.empty();
        readable+=!result.candidate.empty();
        confirmed+=result.hits==3;
        double now=timestamp();
        if(now-start>=10) {
            printf("live %.1f fps frames=%d detected=%d text=%d confirmed=%d\n",
                   frames/(now-start),frames,detected,readable,confirmed);
            frames=detected=readable=confirmed=0;start=now;
        }
    }
    cap.release();
    display_close();
}

int main(int argc,char **argv) try {
    setvbuf(stdout,nullptr,_IOLBF,0);
    signal(SIGTERM,stop);signal(SIGINT,stop);
    cv::setNumThreads(1);
    cv::Mat sample=cv::imread("licence.jpg");
    if(sample.empty()) throw std::runtime_error("missing SDK sample");
    Reader reader;
    if(argc==2 && string(argv[1])=="--test") return test(reader,sample);
    run(reader,sample);
    return 0;
} catch(const std::exception &e) {
    fprintf(stderr,"plate_v4: %s\n",e.what());
    return 1;
}
