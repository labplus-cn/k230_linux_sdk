#include "kws_engine.h"
#include <opencv2/imgproc.hpp>
#include <alsa/asoundlib.h>
#include <csignal>
#include <fstream>
#include <array>
#include <unistd.h>
#include <sys/stat.h>
extern "C" {
int open_ui(uint8_t *);
int display_open();
int present(const uint8_t *);
void display_close();
void render(const char *,const char *,const char *,int,int,int,int,int);
}
static volatile sig_atomic_t active=1;
static void stop(int){active=0;}
using namespace std;
using PCM=vector<int16_t>;
constexpr int N=kws::CHUNK;
#include <fcntl.h>
#include <sys/mman.h>
#include <chrono>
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
    int poll(){
        int key=read();
        if(key==stable) return 0;
        usleep(12000);
        if(key!=read()) return 0;
        stable=key;
        return key;
    }
};

struct Mic {
    snd_pcm_t *pcm=nullptr;
    static void check(int rc) {
        if(rc<0) throw std::runtime_error(snd_strerror(rc));
    }
    void open(){
        check(snd_pcm_open(&pcm,"hw:0,0",SND_PCM_STREAM_CAPTURE,0));
        check(snd_pcm_set_params(pcm,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,
                                 2,16000,0,500000));
    }
    ~Mic(){if(pcm) snd_pcm_close(pcm);}
    bool read(PCM &out){
        int16_t data[2*N];
        int n=0;
        while(n<N && active){
            int got=snd_pcm_readi(pcm,data+2*n,N-n);
            if(got<0) {
                check(snd_pcm_recover(pcm,got,1));
                if(snd_pcm_state(pcm)==SND_PCM_STATE_PREPARED) check(snd_pcm_start(pcm));
                return false;
            }
            n+=got;
        }
        if(!active) return false;
        for(int i=0;i<N;i++) out[i]=data[2*i];
        return true;
    }
};

// 20 ms overlapping frames. Learn the stationary noise power before asking
// the user to speak, then use the same spectrum for enrollment and detection.
class NoiseFilter {
    static constexpr int H=160;
    float previous[H]={},tail[H]={},noise[H+1]={},window[2*H];
    cv::Mat block=cv::Mat(2*H,1,CV_32F),spectrum;
public:
    NoiseFilter(){
        for(int i=0;i<2*H;++i) window[i]=sin(CV_PI*(i+.5)/(2*H));
    }
    void process(PCM &pcm,bool learn){
        static_assert(N%H==0);
        for(int base=0;base<N;base+=H){
            float *f=block.ptr<float>();
            for(int i=0;i<H;i++) {
                f[i]=previous[i]*window[i];
                previous[i]=pcm[base+i];
                f[H+i]=previous[i]*window[H+i];
            }
            cv::dft(block,spectrum,cv::DFT_COMPLEX_OUTPUT);
            auto *s=spectrum.ptr<cv::Vec2f>();
            for(int i=0;i<=H;i++){
                float power=s[i].dot(s[i]);
                if(learn) noise[i]+=power/(4*(N/H));
                float gain=i<2?0:sqrtf(std::max(.025f,1-1.5f*noise[i]/(1+power)));
                s[i]*=gain;
                if(i>0 && i<H)s[2*H-i]*=gain;
            }
            cv::dft(spectrum,block,cv::DFT_INVERSE|cv::DFT_REAL_OUTPUT|cv::DFT_SCALE);
            f=block.ptr<float>();
            for(int i=0;i<H;i++){
                pcm[base+i]=cv::saturate_cast<int16_t>(f[i]*window[i]+tail[i]);
                tail[i]=f[H+i]*window[H+i];
            }
        }
    }
};

static int selftest(kws::Engine &e,const char *file){
    PCM zero(N);
    NoiseFilter filter;
    for(int i=0;i<5;i++)filter.process(zero,i<4);
    if(kws::level(zero.data(),zero.size()).second!=0)return 8;
    for(int i=0;i<12;i++) if(!e.push(zero.data(),N).empty()) return 2;
    e.enroll_begin();
    if(e.enroll_add(zero.data(),N,nullopt).ok) return 3;
    e.enroll_end();
    if(file) {
        ifstream in(file,ios::binary);
        PCM data(120000);
        in.read((char*)data.data(),data.size()*2);
        if(in.gcount()<210000) return 4;
        e.enroll_begin();
        for(int k=0;k<3;k++){
            auto ptr=data.data()+12800+k*30000;
            auto span=kws::trim(ptr,28800,kws::Lang::ZH);
            if(!span) return 5;
            auto take=e.enroll_add(ptr+span->first,span->second-span->first,nullopt);
            printf("take %d %s %.2f\n",k,take.reason.c_str(),take.m.dur);
            if(!take.ok) return 6;
        }
        while(!e.enroll_step().done){}
        auto rec=e.enroll_result("kw_1");
        e.enroll_end();
        e.set_keywords({kws::Json::parse(rec.dump())});
        int count=0;
        for(int i=0;i+N<=int(data.size());i+=N) count+=e.push(data.data()+i,N).size();
        printf("synthetic detections=%d\n",count);
        if(!count) return 7;
    }
    puts("probe passed");
    return 0;
}
static const string dir="/data/apps/lp_open_v4/words/";
static string id(int i){return "kw_"+to_string(i+1);}
static string path(int i){return dir+id(i)+".json";}
#include "commands.h"
enum Mode { Home, Wait, Talk, Confirm, Remove, Bind, SettingsMenu };

static int listen(kws::Engine &engine){
    umask(0077);
    if(mkdir(dir.c_str(),0700) && errno!=EEXIST) throw runtime_error("word directory");
    array<kws::Json,8> words;
    int mask=0,selected=0,hits=0,cursor=0;
    Settings cfg;
    Gate gate;
    Player player;
    Lamp lamp;
    bool arming=false;
    auto reload=[&]{
        vector<kws::Json> records;
        mask=0;
        for(int i=0;i<8;i++) if(!words[i].is_null()){
            records.push_back(words[i]);
            mask|=1<<i;
        }
        engine.set_keywords(records);
        engine.set_tier(cfg.tier);
    };
    for(int i=0;i<8;i++){
        ifstream in(path(i));
        if(!in)continue;
        auto rec=kws::Json::parse(in);
        if(!engine.accepts(rec)||rec.at("kw_id")!=id(i))throw runtime_error("invalid word record");
        words[i]=rec;
    }
    reload();
    cfg.load(configFile,mask);
    engine.set_tier(cfg.tier);
    printf("mode wake=%d tier=%d\n",cfg.wake+1,cfg.tier);
    printf("loaded=%zu\n",engine.keywords().size());
    Mic mic;
    mic.open();
    Wheel wheel;
    cv::Mat screen(368,552,CV_8UC3),portrait;
    if(open_ui(screen.data)||display_open())throw runtime_error("display unavailable");
    Mode mode=Home;
    int db=-60;
    auto show=[&](string title,string note,string keys=""){
        render(title.c_str(),note.c_str(),keys.c_str(),db,selected,mask,cfg.tier,hits);
        cv::rotate(screen,portrait,cv::ROTATE_90_CLOCKWISE);
        cv::cvtColor(portrait,portrait,cv::COLOR_BGR2RGB);
        if(present(portrait.data))throw runtime_error("display flip failed");
    };
    PCM pcm(N),clip;
    int settle=5,takes=0,delay=0,quiet=0,on=0,ticks=0;
    double floor=.005,voiceGate=.015;
    vector<double> ambient;
    kws::Json pending;
    string message;
    double expiry=0;
    auto notify=[&](string text){message=text;expiry=timestamp()+2.4;};
    auto resume=[&]{
        engine.reset();
        Mic::check(snd_pcm_prepare(mic.pcm));
        Mic::check(snd_pcm_start(mic.pcm));
        settle=5;
    };
    auto ready=[&]{
        mode=Wait;clip.clear();quiet=on=0;delay=4;
        voiceGate=clamp(floor*2.5,.005,.030);
    };
    auto cancel=[&]{
        if(mode==Talk||mode==Wait)engine.enroll_end();
        clip.clear();pending=nullptr;
        engine.reset();mode=Home;
    };
    NoiseFilter filter;
    int calibration=4;
    show("正在校准","请保持安静约两秒");
    Mic::check(snd_pcm_start(mic.pcm));
    while(active){
        if(!mic.read(pcm)){
            if(!active)break;
            engine.reset();settle=5;
            if(mode==Talk) ready();
            continue;
        }
        if(settle){--settle;continue;}
        if(arming){gate.deadline=timestamp()+5;arming=false;}
        string playback=player.poll();
        if(!playback.empty())notify(playback);
        filter.process(pcm,calibration>0);
        if(calibration){--calibration;continue;}
        double rms=kws::level(pcm.data(),N).first;
        db=clamp(int(round(20*log10(max(1e-6,rms)))),-60,0);
        int key=wheel.poll();
        if(key==10 && mode!=Home){cancel();notify("已取消");continue;}
        if(mode==Home){
            ambient.push_back(max(.0001,rms));
            if(ambient.size()>20)ambient.erase(ambient.begin());
            floor=*min_element(ambient.begin(),ambient.end());
            if(key==1||key==7){selected=(selected+(key==1?7:1))%8;expiry=0;}
            if(key==10||key==12){
                expiry=0;gate.deadline=0;engine.reset();
                if(key==10){mode=SettingsMenu;cursor=0;}
                else if(mask&(1<<selected)){mode=Bind;cursor=cfg.action[selected];}
                else {engine.enroll_begin();takes=0;ready();}
                continue;
            }
            if(gate.expire(timestamp())){engine.reset();notify("命令超时，已返回待机");}
            string name="词位 "+to_string(selected+1);
            bool full=mask&(1<<selected);
            string role=selected==cfg.wake?"唤醒词":full?names[cfg.action[selected]]:"空闲";
            string hint=cfg.wake<0?"直接命令   ·   正在监听":"请先说词位 "+to_string(cfg.wake+1)+" 的唤醒词";
            if(!mask)hint="按下拨轮，录入同一个词三遍";
            if(player.playing())hint+="   ·   播放中";
            if(gate.deadline)hint="请说命令   ·   剩余 "+to_string(max(1,int(ceil(gate.deadline-timestamp()))))+" 秒";
            show(name+"   "+role,timestamp()<expiry?message:hint,
                full?"左右选词   按下绑定   独立键设置":"左右选词   按下录入   独立键设置");
            if(!mask)continue;
            auto events=engine.push(pcm.data(),pcm.size());
            if(events.empty())continue;
            int slot=-1;
            for(int i=0;i<8;i++)if(id(i)==events.front().kw_id)slot=i;
            if(slot<0)continue;
            auto decision=gate.detect(cfg.wake,slot,timestamp());
            if(decision==Gate::Ignore)continue;
            selected=slot;
            ++hits;
            bool arm=decision==Gate::Arm;
            Action action=arm?Reply:cfg.action[slot];
            printf("slot=%d action=%s\n",slot+1,arm?"wake":codes[action]);
            engine.reset();
            if(action==Reply){
                Mic::check(snd_pcm_drop(mic.pcm));
                show("我在",arm?"请稍候，准备接收命令":"已识别词位 "+to_string(slot+1));
                int rc=player.playing()?0:system("aplay -q reply.wav");
                printf("reply status=%d\n",rc);
                resume();
                if(arm){arming=true;gate.deadline=0;expiry=0;}
                else notify(rc?"应答播放失败":"已识别词位 "+to_string(slot+1));
            }else if(action==Photo){
                Mic::check(snd_pcm_drop(mic.pcm));
                show("正在拍照","请保持画面稳定");
                notify(snapshot());resume();
            }else if(action==Face){
                if(access("/data/apps/lp_face_v4/version.json",R_OK)){notify("未安装人脸应用");continue;}
                show("切换人脸识别","将结束语音监听");
                display_close();
                return 42;
            }else if(action==LightOn||action==LightOff){
                notify(lamp.set(action==LightOn)?(action==LightOn?"补光灯已开启":"补光灯已关闭"):"补光灯不可用");
            }else if(action==Louder||action==Softer)notify(volume(action==Louder?1:-1));
            else if(action==Play)notify(player.play());
            else if(action==StopMusic){player.stop();notify("已停止播放");}
        }else if(mode==Bind||mode==SettingsMenu){
            bool bind=mode==Bind;
            int total=bind?ActionCount+1:5;
            if(key==1||key==7)cursor=(cursor+(key==7?1:-1)+total)%total;
            string choice;
            if(bind)choice=cursor==ActionCount?"删除词条":names[cursor];
            else {
                string menu[]={"直接命令","用词位 "+to_string(selected+1)+" 唤醒","灵敏度   灵敏","灵敏度   正常","灵敏度   保守"};
                choice=menu[cursor];
            }
            string note=bind?"绑定词位 "+to_string(selected+1):"模式与灵敏度";
            if(bind&&cursor==Face)note="将退出语音应用，切换到人脸识别";
            if(bind&&selected==cfg.wake&&cursor!=ActionCount)note="此词为唤醒词，动作仅直接模式生效";
            show(choice,note+"   "+to_string(cursor+1)+"/"+to_string(total),"左右选择   按下确认   独立键返回");
            if(key!=12)continue;
            auto next=cfg;
            if(bind){
                if(cursor==ActionCount){mode=Remove;continue;}
                next.action[selected]=Action(cursor);
            }else if(cursor==0)next.wake=-1;
            else if(cursor==1){
                if(!(mask&(1<<selected))){cancel();notify("请先选择已注册的唤醒词");continue;}
                if(!(mask&(mask-1))){cancel();notify("至少需要两个已录入的词");continue;}
                next.wake=selected;
            }else next.tier=cursor-2;
            if(next.save()){
                printf("saved wake=%d slot=%d action=%s tier=%d\n",next.wake+1,selected+1,codes[next.action[selected]],next.tier);
                cfg=next;engine.set_tier(cfg.tier);
                notify("已保存   "+choice);
            }else notify("配置保存失败");
            mode=Home;engine.reset();
        } else if(mode==Confirm||mode==Remove){
            bool save=mode==Confirm;
            show(save?"确认保存？":"确认删除词位 "+to_string(selected+1)+"？",
                 save?"只保存词条，不保存录音":"删除后需要重新注册",
                 save?"按下保存     独立键取消":"右拨删除     独立键取消");
            if(save && key==12){
                string dst=path(selected),tmp=dst+".tmp";
                ofstream out(tmp);
                out<<pending.dump();out.close();
                if(!out||rename(tmp.c_str(),dst.c_str())){cancel();notify("保存失败");continue;}
                cfg.action[selected]=Reply;
                words[selected]=pending;
                pending=nullptr;
                reload();mode=Bind;cursor=Reply;
                printf("saved slot=%d\n",selected+1);
                notify("已保存，请说唤醒词");
            }else if(!save && key==7){
                auto next=cfg;
                next.action[selected]=Reply;
                if(next.wake==selected) next.wake=-1;
                if(!next.save()){cancel();notify("配置保存失败");continue;}
                cfg=next;
                if(!unlink(path(selected).c_str())){
                    words[selected]=nullptr;reload();notify("词条已删除");
                }else notify("删除失败");
                mode=Home;
            }
        } else {
            string title="第 "+to_string(takes+1)+" / 3 遍";
            if(mode==Wait){
                show(title,timestamp()<expiry?message:"准备好后再说，请用四字以上短语","独立键取消");
                if(--delay<=0 && timestamp()>=expiry){mode=Talk;ticks=0;}
                continue;
            }
            ++ticks;
            clip.insert(clip.end(),pcm.begin(),pcm.end());
            if(on<2){
                on=rms>voiceGate?on+1:0;
                if(clip.size()>5*N)clip.erase(clip.begin(),clip.begin()+N);
                if(ticks>50){ready();notify("未听清，请靠近再试");continue;}
            }else quiet=rms<max(.003,voiceGate*.72)?quiet+1:0;
            show(title,on>=2?"正在录音，说完请停顿":"请说唤醒词","请用相同语速重复     独立键取消");
            if(quiet<3 && clip.size()<21*N)continue;
            auto span=kws::trim(clip.data(),clip.size(),kws::Lang::ZH);
            if(!span){ready();notify("没有检测到完整语音，请重试");continue;}
            auto take=engine.enroll_add(clip.data()+span->first,span->second-span->first,floor);
            printf("take=%d quality=%s dur=%.2f snr=%.1f\n",takes+1,take.reason.c_str(),take.m.dur,take.m.snr_db);
            if(!take.ok){
                ready();
                notify(take.reason=="clipped"?"声音太大，请稍远一些":take.reason=="too noisy"?"环境较吵，请靠近再试":"时长或音量不合适，请重试");
                continue;
            }
            if(++takes<3){ready();continue;}
            Mic::check(snd_pcm_drop(mic.pcm));
            show("正在比对","检查三遍发音是否一致");
            try{
                while(!engine.enroll_step().done){}
                pending=engine.enroll_result(id(selected));
                for(auto &c:engine.enroll_confusion())
                    if(c.margin>-.15 && (!c.cut||(c.score&&*c.score>*c.cut-.5)))
                        throw kws::ValueError("similar");
                engine.enroll_end();mode=Confirm;
            }catch(const exception &err){
                fprintf(stderr,"enrollment: %s\n",err.what());
                cancel();
                string why=err.what();
                notify(why=="similar"?"和已有词太相似":
                       why=="keyword too short"?"有效音节不足，请换五至六字短语":
                       why=="no unit sequence decoded"?"未听清，请靠近麦克风":
                       why=="recordings inconsistent"?"三遍发音差异大，请重试":"注册失败，请重新录入");
            }
            clip.clear();resume();
        }
    }
    cancel();display_close();return 0;
}
static void commandTest(){
    Gate g;
    if(g.detect(-1,1,0)!=Gate::Execute||g.detect(0,1,1)!=Gate::Ignore||
       g.detect(0,0,1)!=Gate::Arm)throw runtime_error("command gate");
    g.deadline=6;
    if(g.detect(0,1,5.9)!=Gate::Execute||g.detect(0,1,5.95)!=Gate::Ignore)
        throw runtime_error("command replay");
    g.deadline=11;
    if(g.detect(0,1,11)!=Gate::Ignore)throw runtime_error("command timeout");
    char tmp[]="/tmp/open-config-XXXXXX";
    int fd=mkstemp(tmp);
    if(fd<0)throw runtime_error("temp settings");
    close(fd);
    Settings a,b;
    a.wake=1;a.tier=2;a.action[0]=LightOff;
    if(!a.save(tmp))throw runtime_error("save");
    b.load(tmp,3);unlink(tmp);
    if(a.action!=b.action||a.tier!=b.tier||a.wake!=b.wake)throw runtime_error("reload");
    puts("command tests passed");
}
static int deviceTest(){
    Lamp lamp;
    if(!lamp.set(true)){perror("lamp");return 5;}
    puts("lamp on");
    usleep(900000);
    if(!lamp.set(false))return 6;
    puts("lamp off");
    puts(volume(-1).c_str());
    puts(volume(1).c_str());
    Player player;
    printf("audio test: %s\n",player.start("reply.wav").c_str());
    for(int i=0;i<45;i++){
        usleep(100000);
        string status=player.poll();
        if(!status.empty()){puts(status.c_str());return status=="播放结束"?0:7;}
    }
    return 8;
}
int main(int argc,char **argv) try {
    setvbuf(stdout,nullptr,_IOLBF,0);
    signal(SIGTERM,stop);signal(SIGINT,stop);
    cv::setNumThreads(1);
    if(argc>1 && string(argv[1])=="--device-test")return deviceTest();
    if(argc>1 && string(argv[1])=="--test")commandTest();
    {
    kws::Engine engine(kws::Lang::ZH,"./");
    if(argc>1 && string(argv[1])=="--test")return selftest(engine,argc>2?argv[2]:nullptr);
    int result=listen(engine);
    if(result!=42)return result;
    }
    execlp("python3","python3","/opt/labplus/manager.py","run","lp_face_v4",(char*)nullptr);
    return 1;
} catch(const exception &e){fprintf(stderr,"Open KWS: %s\n",e.what());return 1;}
