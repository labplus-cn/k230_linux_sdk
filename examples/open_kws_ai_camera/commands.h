#pragma once
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <dirent.h>
#include <opencv2/videoio.hpp>
#include <opencv2/imgcodecs.hpp>

enum Action { Reply, LightOn, LightOff, Photo, Face, Play, StopMusic, Louder, Softer, ActionCount };
static const char *names[]={"回答我在","打开补光灯","关闭补光灯","拍照保存","切换人脸识别","播放音乐","停止播放","增大音量","减小音量"};
static const char *codes[]={"reply","light_on","light_off","photo","face","play","stop","louder","softer"};
static const string configFile=dir+"commands.json";
struct Settings {
    int wake=-1,tier=0;
    array<Action,8> action{};
    void load(const string &path,int mask) {
        ifstream f(path);
        if(!f)return;
        auto j=kws::Json::parse(f);
        if(j.value("version",0)!=1)throw runtime_error("unknown command config");
        tier=clamp(j.value("tier",0),0,2);
        int n=j.value("wake",0);
        if(n>0&&n<=8&&(mask&(1<<(n-1))))wake=n-1;
        for(int i=0;i<8;i++) if(mask&(1<<i))
            for(int a=0;a<ActionCount;a++)
                if(j.value(id(i),"")==codes[a]) action[i]=Action(a);
    }
    bool save(const string &path=configFile) const {
        kws::Json j={{"version",1},{"wake",wake+1},{"tier",tier}};
        for(int i=0;i<8;i++)j[id(i)]=codes[action[i]];
        string tmp=path+".tmp";
        ofstream f(tmp);
        f<<j.dump(2); f.close();
        return f && rename(tmp.c_str(),path.c_str())==0;
    }
};
struct Gate {
    double deadline=0;
    bool expire(double now){
        if(deadline && now>=deadline){deadline=0;return true;}
        return false;
    }
    enum Result { Ignore, Arm, Execute };
    Result detect(int wake,int slot,double now){
        expire(now);
        if(wake==slot)return Arm;
        if(wake>=0 && !deadline)return Ignore;
        deadline=0;
        return Execute;
    }
};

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

static string volume(int delta){
    snd_ctl_t *ctl=nullptr;
    if(snd_ctl_open(&ctl,"hw:0",0)<0)return "声卡不可用";
    snd_ctl_elem_value_t *value;
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_numid(value,1);
    bool ok=snd_ctl_elem_read(ctl,value)>=0;
    int step=0;
    if(ok){
        int before=snd_ctl_elem_value_get_integer(value,0);
        step=delta>0?max(before,min(39,before+3)):max(0,before-3);
        snd_ctl_elem_value_set_integer(value,0,step);
        ok=snd_ctl_elem_write(ctl,value)>=0 && snd_ctl_elem_read(ctl,value)>=0 &&
           snd_ctl_elem_value_get_integer(value,0)==step;
    }
    snd_ctl_close(ctl);
    return ok?"硬件音量 "+to_string(step)+" / 45":"音量调整失败";
}

static string snapshot(){
    try{
        cv::VideoCapture cam(1,cv::CAP_V4L2);
        cam.set(cv::CAP_PROP_FRAME_WIDTH,480);
        cam.set(cv::CAP_PROP_FRAME_HEIGHT,320);
        cam.set(cv::CAP_PROP_BUFFERSIZE,2);
        cv::Mat frame;
        for(int i=0;i<9;i++)if(!cam.read(frame))return "摄像头不可用";
        cam.release();
        string folder="/root/share/Photos/";
        if(mkdir(folder.c_str(),0700)&&errno!=EEXIST)return "照片目录不可用";
        vector<uchar> jpeg;
        if(!cv::imencode(".jpg",frame,jpeg))return "照片编码失败";
        string name="V4-XXXXXX.jpg";
        string path=folder+name;
        int fd=mkstemps(path.data(),4);
        if(fd<0)return "无法创建照片";
        bool ok=write(fd,jpeg.data(),jpeg.size())==ssize_t(jpeg.size());
        if(close(fd)||!ok){unlink(path.c_str());return "照片保存失败";}
        return "已保存 "+path.substr(folder.size());
    }catch(const cv::Exception &){return "拍照失败";}
}

class Player {
    pid_t decoder=-1,speaker=-1;
    static void finish(pid_t &pid){
        if(pid<=0)return;
        kill(pid,SIGKILL);
        while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}
        pid=-1;
    }
public:
    bool playing()const{return speaker>0;}
    void stop(){finish(decoder);finish(speaker);}
    ~Player(){stop();}
    string poll(){
        int status=0;
        if(!playing()||waitpid(speaker,&status,WNOHANG)<=0)return {};
        speaker=-1;
        int decoded=0;
        if(waitpid(decoder,&decoded,WNOHANG)==decoder)decoder=-1;
        finish(decoder);
        return (status||decoded)?"播放失败":"播放结束";
    }
    string start(const string &file){
        stop();
        int fds[2];
        if(pipe2(fds,O_CLOEXEC))return "音频管道不可用";
        decoder=fork();
        if(decoder==0){
            dup2(fds[1],STDOUT_FILENO);
            execlp("ffmpeg","ffmpeg","-nostdin","-loglevel","error","-protocol_whitelist","file,pipe",
                   "-i",file.c_str(),"-vn","-ac","1","-ar","16000","-af","volume=0.25","-f","s16le","pipe:1",(char*)nullptr);
            _exit(127);
        }
        if(decoder>0)speaker=fork();
        if(speaker==0){
            dup2(fds[0],STDIN_FILENO);
            execlp("aplay","aplay","-q","-t","raw","-f","S16_LE","-c","1","-r","16000",(char*)nullptr);
            _exit(127);
        }
        close(fds[0]);close(fds[1]);
        if(speaker<0){stop();return "播放启动失败";}
        return "开始播放";
    }
    string play(){
        const string root="/root/share/Music/";
        mkdir(root.c_str(),0755);
        DIR *d=opendir(root.c_str());
        if(!d)return "音乐目录不可用";
        string first;
        while(auto *ent=readdir(d)){
            string name=ent->d_name;
            if(name.size()<=4||name[0]=='.')continue;
            auto ext=name.c_str()+name.size()-4;
            if(strcasecmp(ext,".mp3")&&strcasecmp(ext,".wav"))continue;
            struct stat st{};
            if(lstat((root+name).c_str(),&st)==0&&S_ISREG(st.st_mode)&&(first.empty()||name<first))first=name;
        }
        closedir(d);
        return first.empty()?"请先将音乐放入 Music 目录":start(root+first);
    }
};
