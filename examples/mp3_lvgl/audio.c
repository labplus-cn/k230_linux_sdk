#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <alsa/asoundlib.h>
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

typedef struct {
    FILE *file;
    mp3dec_t dec;
    uint8_t buf[32768];
    int pos,len,rate;
} Reader;

void *reader(const char *path) {
    Reader *r=calloc(1,sizeof(*r));
    if(!r) return NULL;
    r->file=fopen(path,"rb");
    if(!r->file){ free(r); return NULL; }
    mp3dec_init(&r->dec);
    return r;
}
void release_reader(Reader *r) { fclose(r->file); free(r); }

// With pcm == NULL, minimp3 parses frame headers without synthesizing samples.
static int next_frame(Reader *r, short *pcm) {
    while(1) {
        if(r->len-r->pos < 8192 && !feof(r->file)) {
            r->len-=r->pos;
            memmove(r->buf,r->buf+r->pos,r->len);
            r->pos=0;
            r->len+=fread(r->buf+r->len,1,sizeof(r->buf)-r->len,r->file);
            if(ferror(r->file)) return -1;
        }
        if(r->len==r->pos) return 0;
        mp3dec_frame_info_t info={0};
        int n=mp3dec_decode_frame(&r->dec,r->buf+r->pos,r->len-r->pos,pcm,&info);
        if(info.frame_bytes<=0) return 0;
        r->pos+=info.frame_bytes;
        if(!n) continue;
        if(info.layer!=3 || (r->rate && r->rate!=info.hz)) return -1;
        r->rate=info.hz;
        if(pcm && info.channels==1)
            for(int i=n-1;i>=0;i--) pcm[2*i+1]=pcm[2*i]=pcm[i];
        return n;
    }
}
long long probe(const char *path,int *rate) {
    Reader *r=reader(path);
    if(!r) return -1;
    int n;
    long long total=0;
    while((n=next_frame(r,NULL))>0) total+=n;
    *rate=r->rate;
    release_reader(r);
    return n<0 ? -1 : total;
}
int decode(Reader *r, short *pcm, long long skip) {
    int n;
    // Skip using MPEG frame headers, then prime the bit reservoir before output.
    while(skip>24*1152) {
        n=next_frame(r,NULL);
        if(n<=0) return n;
        skip-=n;
    }
    while((n=next_frame(r,pcm))>0) {
        if(skip>=n){ skip-=n; continue; }
        if(skip) memmove(pcm,pcm+skip*2,(n-skip)*4);
        return n-skip;
    }
    return n;
}

static snd_pcm_t *out;
static int differential;

int open_audio(int rate, int use_differential) {
    // Only the explicit two-leg mode bypasses the firmware's speaker mix.
    const char *device=use_differential ? "plughw:K230I2SINNO,0" : "default";
    differential=use_differential;
    int rc=snd_pcm_open(&out,device,SND_PCM_STREAM_PLAYBACK,0);
    if(rc<0) return rc;
    rc=snd_pcm_set_params(out,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,rate,1,140000);
    if(rc<0){ snd_pcm_close(out); out=NULL; }
    return rc;
}
int play_audio(short *pcm,int frames,int volume) {
    int peak=0;
    if(volume<0) volume=0;
    if(volume>100) volume=100;
    for(int i=0;i<frames*2;i+=2){
        int mono=((int)pcm[i]+pcm[i+1])/2;
        if(abs(mono)>peak) peak=abs(mono);
        if(differential) {
            int sample=mono*volume/100;
            int left=-(sample/2);
            pcm[i]=left;
            pcm[i+1]=sample+left;
        } else {
            // Preserve both source channels for the ALSA default route.
            pcm[i]=(int)pcm[i]*volume/100;
            pcm[i+1]=(int)pcm[i+1]*volume/100;
        }
    }
    while(frames>0) {
        int n=snd_pcm_writei(out,pcm,frames);
        if(n<0){ if(snd_pcm_recover(out,n,1)<0) return n; continue; }
        frames-=n;
        pcm+=2*n;
    }
    return peak;
}
void close_audio(int drain) {
    if(drain) snd_pcm_drain(out); else snd_pcm_drop(out);
    snd_pcm_close(out); out=NULL;
}
