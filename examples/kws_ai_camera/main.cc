#include <opencv2/imgproc.hpp>
#include "ai_base.h"
#include "feature_pipeline.h"
#include <alsa/asoundlib.h>
#include <algorithm>
#include <csignal>
#include <numeric>
#include <unistd.h>

extern "C" {
int open_ui(uint8_t *);
int display_open();
int present(const uint8_t *);
void display_close();
void render(int,int,int,int,int);
}
static volatile sig_atomic_t active=1;
static void stop(int){active=0;}
static constexpr int chunk=4800;
using Samples=std::vector<float>;

class Spotter : public AIBase {
    wenet::FeaturePipelineConfig config{40,16000};
    wenet::FeaturePipeline features{config};
    // One KPU model, independent recurrent state for each input transform.
    Samples cache[4];
    wenet::FeaturePipeline faster{config};
    Samples pending;
    double phase=0;
    float previous=0;
    bool havePrevious=false;
    // Estimate log Mel noise once, after the microphone has settled.
    // Keep it across acknowledgements so the next utterance is not used as noise.
    float noise[40]={};
    int noiseFrames=0;
    void suppressNoise(Samples &flat) {
        for(size_t i=0;i<flat.size();i+=40) {
            for(int bin=0;bin<40;bin++) {
                float &energy=flat[i+bin];
                if(noiseFrames<60) {
                    noise[bin]+=energy/60.f;
                } else {
                    // Subtract 1.5 times the estimated noise power in each
                    // band. Limit attenuation to four natural log units.
                    float residual=1.f-1.5f*std::exp(noise[bin]-energy);
                    energy+=std::log(std::max(.01831564f,residual));
                }
            }
            if(noiseFrames<60) ++noiseFrames;
        }
    }
    void put(int index,const Samples &data) {
        auto tensor=get_input_tensor(index);
        auto mapping=tensor.impl()->to_host().unwrap()->buffer().as_host().unwrap().map(map_access_::map_write).unwrap();
        memcpy(mapping.buffer().data(),data.data(),data.size()*sizeof(float));
        hrt::sync(tensor,sync_op_t::sync_write_back,true).expect("input sync");
    }
public:
    int classes;
    explicit Spotter(const char *file):AIBase(file,"KWS",0) {
        auto &in=each_input_size_by_byte_,&out=each_output_size_by_byte_;
        for(auto &shape:output_shapes_) {
            printf("output");
            for(int d:shape) printf(" %d",d);
            puts("");
        }
        if(input_shapes_.size()!=2 || output_shapes_.size()!=2 || in.at(1)!=1200*4 ||
            out.at(2)-out.at(1)!=in.at(2)-in.at(1) || out.at(1)%120)
            throw std::runtime_error("unexpected KWS tensors");
        for(auto &c:cache) c.resize((in[2]-in[1])/4);
        classes=out[1]/120;
        printf("%s classes=%d cache=%zu\n",file,classes,cache[0].size());
    }
    void reset() {
        for(auto &c:cache) std::fill(c.begin(),c.end(),0.f);
        pending.clear();
        phase=0;
        havePrevious=false;
        faster.Reset();
        faster.AcceptWaveform(Samples(320));
        features.Reset();
        // Match FeaturePipeline's constructor after Reset clears its overlap.
        features.AcceptWaveform(Samples(320));
    }
    float scores[4]={};
    static Samples extract(wenet::FeaturePipeline &pipe,const Samples &samples) {
        pipe.AcceptWaveform(samples);
        std::vector<Samples> frames;
        if(!pipe.Read(30,&frames)) throw std::runtime_error("FBank failed");
        Samples flat;
        flat.reserve(1200);
        for(auto &frame:frames) flat.insert(flat.end(),frame.begin(),frame.end());
        if(flat.size()!=1200) throw std::runtime_error("invalid features");
        return flat;
    }
    float infer(const Samples &samples) {
        Samples raw=extract(features,samples);
        scores[0]=predict(raw,0);
        Samples clean=raw;
        suppressNoise(clean);
        scores[1]=predict(clean,1);
        // Gain of four in PCM corresponds to log(16) in log power.
        for(float &x:raw) x+=std::log(16.f);
        scores[2]=predict(raw,2);
        scores[3]=0;
        // Keep fractional position and unused samples across 300 ms blocks.
        for(float x:samples) {
            if(havePrevious) {
                if(phase<1.) {
                    pending.push_back(previous+(x-previous)*phase);
                    phase+=1.16;
                }
                phase-=1.;
            }
            previous=x;
            havePrevious=true;
        }
        if(pending.size()>=chunk) {
            Samples block(pending.begin(),pending.begin()+chunk);
            pending.erase(pending.begin(),pending.begin()+chunk);
            scores[3]=predict(extract(faster,block),3);
        }
        return *std::max_element(scores,scores+4);
    }
private:
    float predict(const Samples &flat,int lane) {
        auto &state=cache[lane];
        put(0,flat);
        put(1,state);
        run();
        get_output();
        std::copy_n(p_outputs_[1],state.size(),state.begin());
        float best=0;
        for(int i=0;i<30;i++) for(int j=1;j<classes;j++) {
            float p=p_outputs_[0][i*classes+j];
            if(!std::isfinite(p)) throw std::runtime_error("invalid score");
            best=std::max(best,p);
        }
        return std::min(1.f,best);
    }
};

static int test() {
    for(auto file:{"kws.kmodel","multi_kws.kmodel"}) {
        Spotter net(file);
        Samples silence(chunk);
        float p=net.infer(silence);
        net.infer(silence);
        net.infer(silence);
        net.reset();
        float q=net.infer(silence);
        printf("silence %.5f reset %.5f\n",p,q);
        if(net.classes==2 && (p>=.5 || q>=.5)) return 2;
    }
    puts("probe passed");
    return 0;
}

#include <fcntl.h>
#include <sys/mman.h>
#include <chrono>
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
        if(raw==stable || now-changed<.01) return 0;
        int prev=stable;
        stable=raw;
        return prev ? 0 : stable;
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
    bool read(Samples &out,int offset){
        int16_t data[3200];
        int n=0;
        while(n<1600 && active){
            int got=snd_pcm_readi(pcm,data+2*n,1600-n);
            if(got<0) {
                check(snd_pcm_recover(pcm,got,1));
                if(snd_pcm_state(pcm)==SND_PCM_STATE_PREPARED) check(snd_pcm_start(pcm));
                return false;
            }
            n+=got;
        }
        if(!active) return false;
        for(int i=0;i<1600;i++) out[offset+i]=data[2*i];
        return true;
    }
};

static int listen(){
    Spotter net("kws.kmodel");
    if(net.classes!=2) return 3;
    Mic mic;
    mic.open();
    cv::Mat screen(368,552,CV_8UC3),portrait;
    if(open_ui(screen.data)||display_open()) throw std::runtime_error("display unavailable");
    Wheel wheel;
    const int thresholds[]={1,2,5,10,25,50};
    int setting=1;
    int hits=0;
    auto draw=[&](int db,float p,int state){
        render(db,std::clamp(int(std::round(p*1000)),0,1000),state,hits,thresholds[setting]);
        cv::rotate(screen,portrait,cv::ROTATE_90_CLOCKWISE);
        cv::cvtColor(portrait,portrait,cv::COLOR_BGR2RGB);
        if(present(portrait.data)) throw std::runtime_error("display flip failed");
    };
    draw(-60,0,0);
    Mic::check(snd_pcm_start(mic.pcm));
    Samples samples(chunk);
    int warmup=7,offset=0,ticks=0,peak=-60;
    float score=0,maximum=0;
    float held=0;
    double until=0;
    int calibrate=2;
    while(active) {
        int key=wheel.poll(timestamp());
        if(key==1 || key==7) {
            setting=std::clamp(setting+(key==7?1:-1),0,5);
            printf("threshold=%d%%\n",thresholds[setting]);
        }
        if(!mic.read(samples,offset)){
            puts("capture recovered");offset=0;warmup=7;net.reset();score=0;
            continue;
        }
        if(warmup){--warmup;continue;}
        double power=0;
        for(int i=offset;i<offset+1600;i++) power+=samples[i]*samples[i];
        int db=std::clamp(int(std::round(10*log10(1e-12+power/1600/32768/32768))),-60,0);
        peak=std::max(peak,db);
        offset+=1600;
        if(offset==chunk) {
            score=net.infer(samples);
            if(calibrate) {
                offset=0;
                --calibrate;
                score=0;
                if(!calibrate) net.reset();
                draw(db,0,calibrate?0:1);
                continue;
            }
            maximum=std::max(maximum,score);
            offset=0;
            if(score>=held || timestamp()>until) {held=score;until=timestamp()+1.5;}
            if(score>=thresholds[setting]*.01f) {
                ++hits;
                printf("wake %d score %.4f raw=%.4f clean=%.4f gain=%.4f fast=%.4f\n",
                       hits,score,net.scores[0],net.scores[1],net.scores[2],net.scores[3]);
                Mic::check(snd_pcm_drop(mic.pcm));
                draw(db,score,2);
                int rc=std::system("aplay -q reply.wav");
                printf("reply status=%d\n",rc);
                usleep(100000);
                draw(-60,0,rc?4:3);
                net.reset();
                held=score=0;warmup=7;
                Mic::check(snd_pcm_prepare(mic.pcm));
                Mic::check(snd_pcm_start(mic.pcm));
                continue;
            }
        }
        draw(db,held,calibrate?0:1);
        if(++ticks%100==0){
            printf("peak=%d dBFS max=%.4f wakes=%d\n",peak,maximum,hits);
            peak=-60;maximum=0;
        }
    }
    display_close();
    return 0;
}

int main(int argc,char **argv) try {
    setvbuf(stdout,nullptr,_IOLBF,0);
    signal(SIGTERM,stop);signal(SIGINT,stop);
    cv::setNumThreads(1);
    return argc==2 && std::string(argv[1])=="--test"?test():listen();
} catch(const std::exception &err) {
    fprintf(stderr,"kws_v4: %s\n",err.what());
    return 1;
}
