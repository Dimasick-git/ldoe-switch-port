/* Output-only Android AAudio bridge for the Unity FMOD callback. */
#include <switch.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
#include "opensles.h"
#include "util.h"
typedef struct Stream Stream;
typedef int (*Data)(Stream*,void*,void*,int);
typedef struct {
  int rate,channels,format,frames,direction,capacity;
  Data data;
  void *user;
} Builder;
struct Stream {
  Builder b;
  pthread_t thread;
  atomic_int state;
  int joinable;
  void *buf;
  int16_t *out;
};
static atomic_uint audio_callbacks,audio_nonzero,audio_empty,audio_queued;
void nx_audio_report(void){
  debugPrintf("[audio-meter] callbacks=%u voiced=%u drained=%u queued=%u\n",
    atomic_load(&audio_callbacks),atomic_load(&audio_nonzero),atomic_load(&audio_empty),atomic_load(&audio_queued));
}
static void *pump(void *arg){
  unsigned char tls[BIONIC_TLS_SIZE] __attribute__((aligned(16)));
  install_bionic_tls(tls);
  Stream *s=arg;
  /* The output callback must be schedulable while the loader fills all cores. */
  Result priority=svcSetThreadPriority(CUR_THREAD_HANDLE,0x2b);
  debugPrintf("[audio] callback priority rc=%x\n",priority);
  int n=s->b.frames*2, logged=0;
  int16_t previous[2]={0};
  int first=1;
  while(atomic_load(&s->state)==4){
    uint32_t before=audio_fmod_queued();
    if(before>16384){svcSleepThread(2000000);continue;}
    if(!before&&!first)atomic_fetch_add(&audio_empty,1);
    if(s->b.data(s,s->b.user,s->buf,s->b.frames)){
      debugPrintf("[audio] callback requested stop\n");break;
    }
    if(s->b.format==2){
      float *x=s->buf;
      for(int i=0;i<n;i++){
        float v=x[i];
        s->out[i]=v>=1?32767:v<=-1?-32768:v==v?(int16_t)(v*32767):0;
      }
    }else memcpy(s->out,s->buf,n*2);
    /* FMOD also opens a 24 kHz stereo stream. Interpolate between
     * adjacent frames, carrying the previous stereo pair across buffers. */
    int16_t *pcm=s->out;
    int bytes=n*2;
    if(s->b.rate==24000){
      pcm=s->out+n;
      for(int i=0;i<n;i++){
        int sample=s->out[i];
        pcm[(i/2)*4+(i&1)]=(int16_t)((previous[i&1]+sample)/2);
        pcm[(i/2)*4+2+(i&1)]=sample;
        previous[i&1]=sample;
      }
      bytes*=2;
    }
    uint32_t queued=audio_fmod_write(pcm,bytes);
    if(first){debugPrintf("[audio] first callback bytes=%d queued=%u\n",bytes,queued);first=0;}
    atomic_fetch_add(&audio_callbacks,1);
    atomic_store(&audio_queued,queued);
    if(!queued)svcSleepThread(2000000);
    if(queued)for(int i=0;i<n;i++)if(s->out[i]){
      atomic_fetch_add(&audio_nonzero,1);
      if(logged)break;
      debugPrintf("[audio] non-silent PCM queued=%u\n",queued);logged=1;break;
    }
  }
  atomic_store(&s->state,10);
  return NULL;
}
static int create(Builder **b){
  if(!b)return -898;
  *b=calloc(1,sizeof(Builder));
  if(!*b)return -887;
  (*b)->rate=48000;(*b)->channels=2;(*b)->format=1;(*b)->frames=256;
  return 0;
}
static int destroy(Builder *b){free(b);return 0;}
#define SET(x) static void set_##x(Builder *b,int v){if(v)b->x=v;}
SET(rate) SET(channels) SET(format) SET(frames) SET(direction) SET(capacity)
static void data_cb(Builder *b,Data cb,void *u){b->data=cb;b->user=u;}
static void hint(Builder *b,int x){(void)b;(void)x;}
static void err_cb(Builder *b,void *cb,void *u){(void)b;(void)cb;(void)u;}
static int open_stream(Builder *b,Stream **out){
  if(!out||!b)return -898;
  *out=NULL;
  debugPrintf("[audio] requested rate=%d channels=%d format=%d frames=%d\n",b->rate,b->channels,b->format,b->frames);
  if(!b->data||b->direction||b->channels!=2||(b->rate!=48000&&b->rate!=24000)||b->frames<1||b->frames>8192||
     (b->format!=1&&b->format!=2))return -899;
  if(audio_fmod_open(48000,2)!=48000)return -889;
  Stream *s=calloc(1,sizeof(*s));
  if(!s)return -887;
  s->b=*b;s->buf=calloc(b->frames,8);s->out=calloc(b->frames,12);
  if(!s->buf||!s->out){free(s->buf);free(s->out);free(s);return -887;}
  atomic_init(&s->state,2);*out=s;return 0;
}
static int start(Stream *s){
  if(s->joinable)return -895;
  atomic_store(&s->state,4);
  if(pthread_create(&s->thread,NULL,pump,s)){atomic_store(&s->state,2);return -887;}
  s->joinable=1;return 0;
}
static int stop(Stream *s){
  atomic_store(&s->state,10);
  if(s->joinable){pthread_join(s->thread,NULL);s->joinable=0;}
  return 0;
}
static int release(Stream *s){stop(s);free(s->out);free(s->buf);free(s);return 0;}
static int wait_state(Stream *s,int in,int *out,int64_t timeout){
  *out=atomic_load(&s->state);return *out==in?-885:0;
}
static int burst(Stream *s){return s->b.frames;}
static int capacity(Stream *s){return 8192;}
static int size(Stream *s){return 3072;}
static int resize(Stream *s,int frames){return size(s);}
static int zero(Stream *s){return 0;}
void *nx_aaudio_symbol(const char *sym){
#define FN(name,fn) if(!strcmp(sym,"AAudio" #name))return (void*)fn;
  FN(_createStreamBuilder,create)
  FN(StreamBuilder_delete,destroy)
  FN(StreamBuilder_setSampleRate,set_rate)
  FN(StreamBuilder_setChannelCount,set_channels)
  FN(StreamBuilder_setFormat,set_format)
  FN(StreamBuilder_setFramesPerDataCallback,set_frames)
  FN(StreamBuilder_setDirection,set_direction)
  FN(StreamBuilder_setBufferCapacityInFrames,set_capacity)
  FN(StreamBuilder_setPerformanceMode,hint)
  FN(StreamBuilder_setSessionId,hint)
  FN(StreamBuilder_setDeviceId,hint)
  FN(StreamBuilder_setSharingMode,hint)
  FN(StreamBuilder_setDataCallback,data_cb)
  FN(StreamBuilder_setErrorCallback,err_cb)
  FN(StreamBuilder_openStream,open_stream)
  FN(Stream_requestStart,start)
  FN(Stream_requestStop,stop)
  FN(Stream_close,release)
  FN(Stream_waitForStateChange,wait_state)
  FN(Stream_getBufferSizeInFrames,size)
  FN(Stream_setBufferSizeInFrames,resize)
  FN(Stream_getFramesPerBurst,burst)
  FN(Stream_getBufferCapacityInFrames,capacity)
  FN(Stream_getSessionId,zero)
  FN(Stream_getDeviceId,zero)
  FN(Stream_isMMapUsed,zero)
  FN(Stream_getXRunCount,zero)
  return NULL;
}
