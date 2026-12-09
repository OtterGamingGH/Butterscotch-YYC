#include "data_win.h"
#include <limits.h>
#include <sndfile.h>
#include <psp2/audioout.h>
extern void room_report(const char *);
typedef struct { FILE *file; long begin,size,pos; } Slice;
static sf_count_t length(void *ctx) { return ((Slice*)ctx)->size; }
static sf_count_t tell(void *ctx) { return ((Slice*)ctx)->pos; }
static sf_count_t seek_slice(sf_count_t off,int whence,void *ctx) {
    Slice *s=ctx;
    long base=whence==SEEK_SET ? 0 : whence==SEEK_CUR ? s->pos : s->size;
    if ((whence!=SEEK_SET && whence!=SEEK_CUR && whence!=SEEK_END) ||
        off < -base || off > s->size-base) return -1;
    long pos=base+(long)off;
    if (fseek(s->file,s->begin+pos,SEEK_SET)) return -1;
    return s->pos=pos;
}
static sf_count_t read_slice(void *dst,sf_count_t count,void *ctx) {
    Slice *s=ctx;
    if (count<=0) return 0;
    size_t n=count>s->size-s->pos ? (size_t)(s->size-s->pos) : (size_t)count;
    n=fread(dst,1,n,s->file);
    s->pos+=(long)n;
    return n;
}
static int read32(FILE *f,uint32_t *value) { return fread(value,4,1,f)==1; }
static int open_sample(Slice *s,Sound *sound) {
    char path[128];
    snprintf(path,sizeof(path),"ux0:data/stt-yyc/assets/audiogroup%d.dat",sound->audioGroup);
    s->file=fopen(path,"rb");
    if (!s->file) return 0;
    if (fseek(s->file,0,SEEK_END)) return 0;
    long end=ftell(s->file);
    if (end<16 || fseek(s->file,8,SEEK_SET)) return 0;
    uint32_t type,size,count,offset;
    while (read32(s->file,&type) && read32(s->file,&size)) {
        long start=ftell(s->file);
        if (start<0 || size>(unsigned)(end-start)) return 0;
        if (type==0x4f445541) {
            if (size<8 || !read32(s->file,&count) || count>(size-4)/4 ||
                (uint32_t)sound->audioFile>=count ||
                fseek(s->file,start+4+4L*sound->audioFile,SEEK_SET) ||
                !read32(s->file,&offset) || offset<(unsigned long)start ||
                offset>(unsigned long)start+size-4 || fseek(s->file,offset,SEEK_SET)) return 0;
            uint32_t bytes;
            if (!read32(s->file,&bytes) || bytes>start+size-offset-4) return 0;
            s->begin=ftell(s->file);
            s->size=bytes;
            return 1;
        }
        if (fseek(s->file,start+size,SEEK_SET)) break;
    }
    return 0;
}
int test_audio(DataWin *dw) {
    Sound *sound=NULL;
    for (unsigned i=0;i<dw->sond.count;i++)
        if (dw->sond.sounds[i].name && !strcmp(dw->sond.sounds[i].name,"bgmSPZact1NoDrums"))
            sound=dw->sond.sounds+i;
    Slice slice={0};
    int ok=sound && open_sample(&slice,sound);
    SF_INFO info={0};
    SF_VIRTUAL_IO io={length,seek_slice,read_slice,NULL,tell};
    SNDFILE *decoder=ok ? sf_open_virtual(&io,SFM_READ,&info,&slice) : NULL;
    int port=-1;
    if (decoder && (info.samplerate==44100 || info.samplerate==48000) && info.channels==2)
        port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,512,info.samplerate,SCE_AUDIO_OUT_MODE_STEREO);
    ok=port>=0;
    int16_t pcm[1024];
    unsigned nonzero=0;
    for (int n=0;ok && n<96;n++) {
        ok=sf_readf_short(decoder,pcm,512)==512;
        if (ok) {
            for (unsigned i=0;i<1024;i++) nonzero+=pcm[i]!=0;
            ok=sceAudioOutOutput(port,pcm)>=0;
        }
    }
    if (port>=0) { sceAudioOutOutput(port,NULL); sceAudioOutReleasePort(port); }
    if (decoder) sf_close(decoder);
    if (slice.file) fclose(slice.file);
    if (!ok || !nonzero) {
        char message[128];
        snprintf(message,sizeof(message),"Audio test failure: rate=%d channels=%d port=%d nonzero=%u bytes=%ld\n",
                 info.samplerate,info.channels,port,nonzero,slice.size);
        room_report(message);
    }
    if (ok && nonzero) room_report("PASS: streamed 49152 stereo frames from bgmSPZact1NoDrums to Vita audio\n");
    return ok && nonzero;
}
