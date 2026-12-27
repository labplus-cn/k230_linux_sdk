#include "vision.h"
#include <opencv2/videoio.hpp>
#include <filesystem>
#include <chrono>
#include <cstdio>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <map>

extern "C" {
int open_ui(uint8_t *,uint8_t *);
int display_open();
int present(const uint8_t *);
void display_close();
void render(const char *,const char *,int,int,int,int,const char *,const char *,const char *);
}
namespace fs=std::filesystem;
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

static string tag(int n) {return string("ID ")+(n<10?"0":"")+std::to_string(n);}
static constexpr int Mint=0x57e7c2, Gold=0xffce75, Red=0xff9289, Blue=0xa5dbff;
static constexpr float Threshold=75;
struct View {
    string title, hint;
    int accent=Mint, level=0;
    string buttons[3]={"人脸录入","人脸库",""};
};

static string quality(const std::vector<FaceDetectionInfo> &faces) {
    if(faces.empty()) return "等待人脸";
    if(faces.size()!=1) return "请一人入镜";
    auto &b=faces[0].bbox;
    auto &p=faces[0].sparse_kps.points;
    if(b.w<46 || b.h<50) return "请靠近摄像头";
    if(b.x<2 || b.y<15 || b.x+b.w>318 || b.y+b.h>225) return "请移到画面中间";
    float eyes=p[2]-p[0];
    if(eyes<12 || std::abs(p[3]-p[1])>eyes*.35 ||
       std::abs(p[4]-(p[0]+p[2])*.5)>eyes*.32) return "请正视摄像头";
    return "";
}

class Session {
    enum Mode {Live,Collect,Review,Browse,Delete,Notice} mode=Live;
    fs::path root;
    std::map<int,Feature> bank;
    std::vector<Feature> samples;
    Feature pending{};
    int target=0,streak=0,last=-1;
    string message;
    double next=0,deadline=0;
    fs::path path(int i) const {return root/("id"+std::to_string(i)+".f32");}
    void enter(Mode m,double end=0) {
        mode=m; deadline=end;
        selected=(m==Review || m==Delete)?1:0;
        samples.clear(); streak=0; last=-1;
    }
    void notice(string text,double now) {
        message=text;
        enter(Notice,now+2);
    }
    void save(double now) {
        auto tmp=path(target).string()+".new";
        int fd=open(tmp.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
        if(fd<0) return notice("保存失败",now);
        bool ok=write(fd,pending.data(),sizeof(pending))==sizeof(pending) && fsync(fd)==0;
        close(fd);
        if(!ok || rename(tmp.c_str(),path(target).c_str())) {
            unlink(tmp.c_str()); return notice("保存失败",now);
        }
        bank[target]=pending;
        notice("已保存  "+tag(target),now);
    }
    std::pair<float,int> closest(const Feature &v) const {
        float best=0;int id=0;
        for(auto &[i,f]:bank) {
            float s=similarity(v,f);
            if(s>best) {best=s;id=i;}
        }
        return {best,id};
    }
public:
    int selected=0;
    explicit Session(fs::path folder):root(folder) {
        fs::create_directories(root);
        for(int i=1;i<=10;i++) if(fs::exists(path(i))) {
            Feature v;
            std::ifstream file(path(i),std::ios::binary);
            if(!file.read(reinterpret_cast<char*>(v.data()),sizeof(v)) || file.peek()!=EOF)
                throw std::runtime_error("bad face template");
            bank[i]=normalize(v);
        }
    }
    int size() const {return bank.size();}
    bool frozen() const {return mode==Review;}
    void key(int k,double now) {
        if(deadline && now>=deadline) return enter(Live);
        if(k==10 && mode!=Live) return enter(Live);
        int n=mode==Browse?3:(mode==Collect || mode==Notice?1:2);
        if(k==1 || k==7) {selected=(selected+(k==1?-1:1)+n)%n;return;}
        if(k!=12 && k!=10) return;
        if(mode==Live) {
            if(k==10 || selected) {
                if(bank.empty()) return notice("人脸库为空",now);
                target=bank.begin()->first;enter(Browse,now+30);
            } else {
                if(size()==10) return notice("人脸库已满",now);
                target=1;while(bank.count(target)) ++target;
                enter(Collect,now+45);next=now+2;
            }
        } else if(mode==Review && selected==0) save(now);
        else if(mode==Browse && selected==0) {
            auto it=bank.upper_bound(target);
            target=(it==bank.end()?bank.begin():it)->first;deadline=now+30;
        } else if(mode==Browse && selected==1) enter(Delete,now+12);
        else if(mode==Delete && selected==0) {
            if(unlink(path(target).c_str())) return notice("删除失败",now);
            bank.erase(target);notice("已删除  "+tag(target),now);
        } else enter(Live);
    }
    bool needs_feature(double now) const {
        return (mode==Live && size()) || (mode==Collect && now>=next);
    }
    View update(double now,string problem,const Feature *value) {
        if(mode==Collect && now>=next) {
            if(!value) samples.clear();
            else if(!samples.empty() && similarity(*value,samples.front())<Threshold) {
                samples.clear();problem="请保持同一人入镜";
            } else {
                samples.push_back(*value);next=now+.32;
                if(samples.size()==5) {
                    pending.fill(0);
                    for(auto &s:samples)
                        for(size_t i=0;i<s.size();++i) pending[i]+=s[i];
                    pending=normalize(pending);
                    auto [score,id]=closest(pending);
                    if(score>=Threshold) notice("已录入  "+tag(id),now);
                    else enter(Review,now+20);
                }
            }
        }
        if(mode==Notice) return {message,"即将返回识别页面",Blue,0,{"返回"}};
        if(mode==Review) return {"保存 "+tag(target)+"？","只存本机特征，20 秒后取消",Mint,100,{"确认保存","取消"}};
        if(mode==Delete) return {"删除 "+tag(target)+"？","删除后无法恢复",Red,0,{"确认删除","取消"}};
        if(mode==Browse) return {tag(target),"独立键返回识别",Blue,0,{"下一位","删除","返回"}};
        if(mode==Collect) return {problem.empty()?"正在录入  "+std::to_string(samples.size())+" / 5":problem,
            "请本人同意后录入，正视镜头",Blue,int(samples.size()*20),{"取消录入"}};
        if(!value) {
            streak=0;last=-1;
            return {problem.empty()?"尚未录入":problem,"独立键打开人脸库",Blue};
        }
        auto [score,id]=closest(*value);
        if(score<Threshold) id=0;
        streak=last==id?streak+1:1;last=id;
        string title=streak<3?"正在比对":(id?"已匹配  "+tag(id):"未匹配");
        return {title,"相似度  "+std::to_string(int(score))+"    独立键打开人脸库",streak<3?Blue:(id?Mint:Gold),int(score)};
    }
};

static void test(Encoder &enc, FaceDetection &det) {
    cv::Mat img=cv::imread("/root/app/face_detect/test.jpg");
    cv::resize(img,img,{640,480});
    std::vector<FaceDetectionInfo> faces;
    det.pre_process(img);det.inference();det.post_process({640,480},faces);
    if(faces.size()<2) throw std::runtime_error("no SDK test faces");
    auto a=enc.extract(img,faces[0]),b=enc.extract(img,faces[1]);
    printf("test faces %zu, self %.2f, different %.2f\n",faces.size(),similarity(a,a),similarity(a,b));
    char temp[]="/tmp/face-test-XXXXXX";
    if(!mkdtemp(temp)) throw std::runtime_error("temporary directory");
    Session s(temp);
    s.key(10,0);
    if(s.update(0,"",nullptr).title!="人脸库为空") throw std::runtime_error("empty shortcut");
    s.key(10,0);
    s.key(12,0);
    s.key(10,0);
    if(s.update(0,"",nullptr).title!="尚未录入") throw std::runtime_error("cancel collection");
    s.key(12,0);
    for(int i=2;i<7;i++) s.update(i,"",&a);
    if(!s.frozen() || s.selected!=1 || s.size()) throw std::runtime_error("review");
    s.key(1,7);s.key(12,8);
    Session t(temp);
    if(t.size()!=1) throw std::runtime_error("persistence");
    View view;
    for(int i=0;i<3;i++) view=t.update(i,"",&a);
    if(view.title!="已匹配  ID 01") throw std::runtime_error("match");
    for(int i=0;i<3;i++) view=t.update(i+3,"",&b);
    if(view.title!="未匹配") throw std::runtime_error("other face");
    t.key(10,6);
    if(t.update(6,"",nullptr).title!="ID 01") throw std::runtime_error("library shortcut");
    t.key(10,6);
    if(t.update(6,"等待人脸",nullptr).title!="等待人脸") throw std::runtime_error("return from library");
    for(int key:{10,7,12,1,10}) t.key(key,6);
    if(t.size()!=1) throw std::runtime_error("cancel deletion");
    for(int key:{7,12,7,12,1,12}) t.key(key,6);
    if(t.size()) throw std::runtime_error("delete");
    fs::remove_all(temp);
    puts("self-test passed");
}

int main(int argc,char **argv) try {
    setvbuf(stdout,nullptr,_IOLBF,0);
    umask(0077);
    signal(SIGTERM,stop);signal(SIGINT,stop);
    int lock=open("/run/lp-face-kpu.lock",O_CREAT|O_RDWR,0600);
    if(lock<0 || flock(lock,LOCK_EX|LOCK_NB)) throw std::runtime_error("face app busy");
    cv::setNumThreads(1);
    FaceDetection det("/root/app/face_detect/face_detection_320.kmodel",.65,.25,0);
    Encoder enc;
    if(argc==2 && string(argv[1])=="--test") {test(enc,det);return 0;}
    cv::VideoCapture cap(1,cv::CAP_V4L2);
    cap.set(cv::CAP_PROP_FRAME_WIDTH,320);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT,240);
    cap.set(cv::CAP_PROP_BUFFERSIZE,2);
    cv::Mat img,canvas(368,552,CV_8UC3),screen(368,552,CV_8UC3),rgb,portrait;
    if(!cap.read(img) || img.size()!=cv::Size(320,240)) throw std::runtime_error("BF3238 unavailable");
    if(open_ui(screen.data,canvas.data) || display_open()) throw std::runtime_error("display unavailable");
    Session session("/data/lp_face_v4/mbface-v1");
    Wheel wheel;
    std::vector<FaceDetectionInfo> faces;
    string previous;
    int ticks=0;
    double start=timestamp();
    while(running) {
        if(!cap.read(img)) throw std::runtime_error("capture failed");
        double now=timestamp();
        int key=wheel.poll(now);
        session.key(key,now);
        Feature f;
        const Feature *value=nullptr;
        string issue;
        if(!session.frozen()) {
            faces.clear();
            det.pre_process(img);det.inference();det.post_process({320,240},faces);
            issue=quality(faces);
            if(issue.empty() && session.needs_feature(now)) {
                f=enc.extract(img,faces[0]);
                value=&f;
            }
            for(auto &face:faces) {
                auto b=face.bbox;
                cv::rectangle(img,cv::Rect2f(b.x,b.y,b.w,b.h),cv::Scalar(194,231,87),2);
            }
            // Center crop 4:3 to 3:2. LVGL overlays use the entire landscape surface.
            cv::resize(img(cv::Rect(1,14,318,212)),canvas,canvas.size());
        }
        View v=session.update(now,issue,value);
        if(previous!=v.title || key) {
            printf("UI %s selection=%d key=%d\n",v.title.c_str(),session.selected,key);
            previous=v.title;
        }
        render(v.title.c_str(),v.hint.c_str(),session.size(),v.level,v.accent,session.selected,
            v.buttons[0].c_str(),v.buttons[1].c_str(),v.buttons[2].c_str());
        cv::cvtColor(screen,rgb,cv::COLOR_BGR2RGB);
        cv::rotate(rgb,portrait,cv::ROTATE_90_CLOCKWISE);
        if(present(portrait.data)) throw std::runtime_error("DRM flip failed");
        ++ticks;
        if(now-start>=10) {
            printf("LIVE %.1f fps, %d templates\n",ticks/(now-start),session.size());
            ticks=0;start=now;
        }
    }
    cap.release();
    display_close();
    return 0;
} catch(const std::exception &e) {
    fprintf(stderr,"face_v4: %s\n",e.what());
    return 1;
}
