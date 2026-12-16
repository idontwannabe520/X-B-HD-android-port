// Android audio output: a callback pulls what FMOD has mixed.
#include "rt.h"
#include <aaudio/AAudio.h>
int snd_pull(s16*o,int fr);static AAudioStream*st;static int R,Ch,paused;static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;
static aaudio_data_callback_result_t cb(AAudioStream*s,void*u,void*d,int32_t n){(void)s;(void)u;snd_pull(d,n);return AAUDIO_CALLBACK_RESULT_CONTINUE;}
static int start(void);
static void*again(void*u){(void)u;pthread_mutex_lock(&m);if(st){AAudioStream_close(st);st=0;if(!paused)start();}pthread_mutex_unlock(&m);return 0;}
// headphones plugged in or out: reopen on the new device (not allowed from this callback's own thread)
static void err(AAudioStream*s,void*u,aaudio_result_t e){(void)s;(void)u;lg("audio device changed: %s",AAudio_convertResultToText(e));pthread_t t;pthread_create(&t,0,again,0);pthread_detach(t);}
static int start(void){AAudioStreamBuilder*b;if(AAudio_createStreamBuilder(&b))return 0;AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_I16);AAudioStreamBuilder_setSampleRate(b,R);AAudioStreamBuilder_setChannelCount(b,Ch);AAudioStreamBuilder_setUsage(b,AAUDIO_USAGE_GAME);AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);AAudioStreamBuilder_setDataCallback(b,cb,0);AAudioStreamBuilder_setErrorCallback(b,err,0);aaudio_result_t r=AAudioStreamBuilder_openStream(b,&st);AAudioStreamBuilder_delete(b);if(r){lg("audio open failed: %s",AAudio_convertResultToText(r));st=0;return 0;}{int bu=AAudioStream_getFramesPerBurst(st);AAudioStream_setBufferSizeInFrames(st,bu*4<1440?1440:bu*4);}r=AAudioStream_requestStart(st);lg("audio buffer %d",AAudioStream_getBufferSizeInFrames(st));lg("audio %d Hz %d ch, burst %d, buffer %d, start %d",AAudioStream_getSampleRate(st),AAudioStream_getChannelCount(st),AAudioStream_getFramesPerBurst(st),AAudioStream_getBufferCapacityInFrames(st),r);return r==0;}
int plat_audio(int rate,int ch){pthread_mutex_lock(&m);if(st){AAudioStream_close(st);st=0;}R=rate;Ch=ch;int k=start();pthread_mutex_unlock(&m);return k;}
void plat_audio_stop(void){pthread_mutex_lock(&m);if(st){AAudioStream_close(st);st=0;}pthread_mutex_unlock(&m);}
// silence while the app is in the background
void plat_audio_pause(int p){pthread_mutex_lock(&m);if(p!=paused){paused=p;if(p&&st)AAudioStream_requestPause(st);else if(!p){if(st)AAudioStream_requestStart(st);else if(R)start();}}pthread_mutex_unlock(&m);}
