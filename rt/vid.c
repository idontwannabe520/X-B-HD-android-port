// Cut scenes through the phone's video hardware.
// The game still reads its own .ogg (a small stand-in with the same frames and time stamps), so it keeps its own timing,
// sound and skipping. When it asks its Theora decoder for picture number n, the matching picture of NAME.mp4 is handed over.
#include "rt.h"
#include <string.h>
#include <unistd.h>
#include <time.h>
#define NS 5
typedef struct Dec Dec;struct Dec{char path[900];u8*mem[NS];int own;int stop,eos,head,cnt,last,refs,w,h;struct{int idx;u32 g;}s[NS];u32 cur;int curidx;pthread_mutex_t m;pthread_cond_t cv;};
static char name[900];static int gen,dgen;static Dec*D;static pthread_mutex_t gm=PTHREAD_MUTEX_INITIALIZER;static int want=-1;
#define YS(d) (((d)->w+31)&~31)
// destination of one picture: three tight planes
static void planes(Dec*d,u8*b,u8**y,u8**u,u8**v){*y=b;*u=b+YS(d)*d->h;*v=*u+YS(d)/2*(d->h/2);}
void hostpath(const char*,char*,int);
static int slot(Dec*d){pthread_mutex_lock(&d->m);while(!d->stop&&d->cnt>=NS-1)pthread_cond_wait(&d->cv,&d->m);int i=d->stop?-1:(d->head+d->cnt)%NS;pthread_mutex_unlock(&d->m);return i;}
static void put(Dec*d,int i,int idx){pthread_mutex_lock(&d->m);d->s[i].idx=idx;d->cnt++;d->last=idx;pthread_cond_broadcast(&d->cv);pthread_mutex_unlock(&d->m);}
static u8*pic(Dec*d,int i){return d->own?d->mem[i]:(u8*)P(d->s[i].g);}
static int dims(Dec*d,int w,int h){d->w=w;d->h=h;if(w<16||h<16||w>1920||h>1088||w&1||h&1)return 0;if(d->own){for(int i=0;i<NS;i++)if(!d->mem[i]&&!(d->mem[i]=malloc(YS(d)*h*3/2+64)))return 0;return 1;}for(int i=0;i<NS;i++)if(!d->s[i].g){d->s[i].g=g_alloc(YS(d)*h*3/2+64);if(!d->s[i].g)return 0;}return 1;}
#ifdef __ANDROID__
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <fcntl.h>
typedef struct{u32 type,n,w,h,bits,abits;struct{u32 off;s32 col,row;u32 hs,vs;}p[4];}Img;
static void plane(u8*o,int os,const u8*s,int col,int row,int w,int h){for(int y=0;y<h;y++,o+=os,s+=row){if(col==1)memcpy(o,s,w);else if(col==2)for(int x=0;x<w;x++)o[x]=s[2*x];else for(int x=0;x<w;x++)o[x]=s[col*x];}}
int plat_video(const char*name,s64*off,s64*len);
static void run(Dec*d){s64 off=0,z=0;int fd=open(d->path,O_RDONLY);if(fd>=0)z=lseek(fd,0,SEEK_END);else fd=plat_video(strrchr(d->path,'/')+1,&off,&z);if(fd<0)return;AMediaExtractor*e=AMediaExtractor_new();AMediaFormat*f=0;const char*mime=0;AMediaCodec*k=0;int w=0,h=0;media_status_t r=AMediaExtractor_setDataSourceFd(e,fd,off,z);if(r){lg("video: extractor %d",r);goto out;}
 for(size_t i=0;i<AMediaExtractor_getTrackCount(e);i++){f=AMediaExtractor_getTrackFormat(e,i);if(AMediaFormat_getString(f,AMEDIAFORMAT_KEY_MIME,&mime)&&!strncmp(mime,"video/",6)){AMediaExtractor_selectTrack(e,i);break;}AMediaFormat_delete(f);f=0;}
 if(!f)goto out;AMediaFormat_getInt32(f,AMEDIAFORMAT_KEY_WIDTH,&w);AMediaFormat_getInt32(f,AMEDIAFORMAT_KEY_HEIGHT,&h);if(!dims(d,w,h)){lg("video: size %dx%d",w,h);goto out;}
 k=AMediaCodec_createDecoderByType(mime);if(!k){lg("video: no decoder for %s",mime);goto out;}AMediaFormat_setInt32(f,AMEDIAFORMAT_KEY_COLOR_FORMAT,0x7F420888);r=AMediaCodec_configure(k,f,0,0,0);if(!r)r=AMediaCodec_start(k);if(r){lg("video: start %d",r);goto out;}{char*nm=0;AMediaCodec_getName(k,&nm);lg("video: %s %dx%d by %s",d->path,w,h,nm?nm:"?");if(nm)AMediaCodec_releaseName(k,nm);}
 {int ieos=0,cf=0,st=w,sh=h,hi=0,si=-1,idle=0;Img im;while(!d->stop){if(!ieos){ssize_t i=AMediaCodec_dequeueInputBuffer(k,si<0?0:2000);if(i>=0){size_t c;u8*b=AMediaCodec_getInputBuffer(k,i,&c);ssize_t n=AMediaExtractor_readSampleData(e,b,c);if(n<0){ieos=1;AMediaCodec_queueInputBuffer(k,i,0,0,0,AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);}else{AMediaCodec_queueInputBuffer(k,i,0,n,AMediaExtractor_getSampleTime(e),0);AMediaExtractor_advance(e);}}}
  AMediaCodecBufferInfo bi;ssize_t o=AMediaCodec_dequeueOutputBuffer(k,&bi,10000);if(o==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED){AMediaFormat*q=AMediaCodec_getOutputFormat(k);AMediaFormat_getInt32(q,AMEDIAFORMAT_KEY_COLOR_FORMAT,&cf);if(!AMediaFormat_getInt32(q,AMEDIAFORMAT_KEY_STRIDE,&st)||st<w)st=w;if(!AMediaFormat_getInt32(q,AMEDIAFORMAT_KEY_SLICE_HEIGHT,&sh)||sh<h)sh=h;void*ib;size_t in;hi=AMediaFormat_getBuffer(q,"image-data",&ib,&in)&&in>=sizeof(Img)-sizeof im.p[0];if(hi){memset(&im,0,sizeof im);memcpy(&im,ib,in<sizeof im?in:sizeof im);hi=im.type==1&&im.n>=3&&im.bits==8&&im.abits==8;}lg("video: output format %d stride %d rows %d layout %d",cf,st,sh,hi);AMediaFormat_delete(q);continue;}
  if(o<0){if(o!=AMEDIACODEC_INFO_TRY_AGAIN_LATER&&o!=AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED){lg("video: decoder error %zd",o);break;}if(ieos&&++idle>200)break;continue;}idle=0;
  int end=bi.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM;if(bi.size>0){si=slot(d);if(si>=0){size_t c;u8*b=AMediaCodec_getOutputBuffer(k,o,&c);if(b){u8*y,*u,*v;planes(d,pic(d,si),&y,&u,&v);int S=YS(d);if(hi){plane(y,S,b+im.p[0].off,im.p[0].col,im.p[0].row,w,h);plane(u,S/2,b+im.p[1].off,im.p[1].col,im.p[1].row,w/2,h/2);plane(v,S/2,b+im.p[2].off,im.p[2].col,im.p[2].row,w/2,h/2);}
     else{u8*q=b+bi.offset;plane(y,S,q,1,st,w,h);q+=st*sh;if(cf==19){plane(u,S/2,q,1,st/2,w/2,h/2);plane(v,S/2,q+st/2*(sh/2),1,st/2,w/2,h/2);}else{plane(u,S/2,q,2,st,w/2,h/2);plane(v,S/2,q+1,2,st,w/2,h/2);}}
     put(d,si,(int)((bi.presentationTimeUs*30+500000)/1000000));}}}
  AMediaCodec_releaseOutputBuffer(k,o,0);if(end)break;}}
out:if(k){AMediaCodec_stop(k);AMediaCodec_delete(k);}if(f)AMediaFormat_delete(f);AMediaExtractor_delete(e);close(fd);}
#else // PC test build: the same pictures from ffmpeg
static void run(Dec*d){char c[2200];if(access(d->path,R_OK)||!dims(d,1920,1080))return;snprintf(c,2200,"ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 '%s'",d->path);FILE*a=popen(c,"r");snprintf(c,2200,"ffmpeg -v error -threads 1 -i '%s' -f rawvideo -pix_fmt yuv420p -fps_mode passthrough - 2>/dev/null",d->path);FILE*b=popen(c,"r");double t;lg("video: %s",d->path);while(!d->stop&&fscanf(a,"%lf%*[^\n]",&t)>=1){int i=slot(d);if(i<0)break;u8*p[3];planes(d,pic(d,i),p,p+1,p+2);for(int q=0;q<3;q++)for(int y=0;y<(q?540:1080);y++)if(fread(p[q]+y*(q?YS(d)/2:YS(d)),1,q?960:1920,b)<960)goto end;put(d,i,(int)(t*30+.5));}end:pclose(a);pclose(b);}
#endif
static void unref(Dec*d){if(__atomic_sub_fetch(&d->refs,1,5))return;for(int i=0;i<NS;i++){if(d->s[i].g)g_free(d->s[i].g);free(d->mem[i]);}free(d);}
static void*th(void*a){Dec*d=a;run(d);pthread_mutex_lock(&d->m);d->eos=1;pthread_cond_broadcast(&d->cv);pthread_mutex_unlock(&d->m);lg("video: decoder done at picture %d%s",d->last,d->stop?" (stopped)":"");unref(d);return 0;}
// plays a file up to picture number k and hands that picture over (the converter checks its work with this). 1 found, 0 not, -1 stopped
int vid_look(const char*path,int k,void(*f)(void*,const u8*,const u8*,const u8*,int,int,int),void*u,volatile int*stop){Dec*d=calloc(1,sizeof*d);snprintf(d->path,900,"%s",path);d->own=1;d->last=d->curidx=-1;d->refs=2;pthread_mutex_init(&d->m,0);pthread_cond_init(&d->cv,0);pthread_t t;pthread_create(&t,0,th,d);int r=0,idle=0;pthread_mutex_lock(&d->m);
 for(;;){if(*stop){r=-1;break;}if(d->cnt){idle=0;int i=d->head,x=d->s[i].idx;if(x==k){u8*y,*a,*b;planes(d,pic(d,i),&y,&a,&b);f(u,y,a,b,YS(d),d->w,d->h);r=1;break;}if(x>k)break;d->head=(d->head+1)%NS;d->cnt--;pthread_cond_broadcast(&d->cv);continue;}if(d->eos||++idle>75)break;struct timespec q;clock_gettime(CLOCK_REALTIME,&q);q.tv_nsec+=200000000;if(q.tv_nsec>=1000000000){q.tv_nsec-=1000000000;q.tv_sec++;}pthread_cond_timedwait(&d->cv,&d->m,&q);}
 d->stop=1;pthread_cond_broadcast(&d->cv);pthread_mutex_unlock(&d->m);pthread_join(t,0);unref(d);return r;}
static void drop(void){if(!D)return;pthread_mutex_lock(&D->m);D->stop=1;pthread_cond_broadcast(&D->cv);pthread_mutex_unlock(&D->m);unref(D);D=0;}
static void begin(void){drop();dgen=gen;if(access(name,R_OK)){
#ifdef __ANDROID__
int plat_video(const char*,s64*,s64*);s64 a,b;int f=plat_video(strrchr(name,'/')+1,&a,&b);if(f<0)return;close(f);
#else
return;
#endif
}Dec*d=calloc(1,sizeof*d);strcpy(d->path,name);d->last=d->curidx=-1;d->refs=2;pthread_mutex_init(&d->m,0);pthread_cond_init(&d->cv,0);D=d;pthread_t t;pthread_create(&t,0,th,d);pthread_detach(t);}
// called for every file the game opens
void vid_opened(const char*p){const char*v=strstr(p,"video/");int n=strlen(p);if(!v||n<10||n>890||strcmp(p+n-4,".ogg")||strstr(v,".audio."))return;pthread_mutex_lock(&gm);char q[200];const char*b=strrchr(p,'/')+1;snprintf(q,200,"video/%.*s.mp4",(int)strlen(b)-4,b);hostpath(q,name,0);gen++;pthread_mutex_unlock(&gm);}
void f_6e04a7(C*restrict c);void f_6e04ef(C*restrict c);
// the game feeds one Theora packet: remember its number (three header packets come first)
void hk_packet(C*restrict c){u32 op=ARG(1);int n=(int)M32(op+0x18)-3;pthread_mutex_lock(&gm);if(gen!=dgen||(D&&n<D->curidx))begin();want=n;pthread_mutex_unlock(&gm);f_6e04a7(c);}
// the game asks for the decoded picture: point it at ours
void hk_picture(C*restrict c){u32 yb=ARG(1);f_6e04ef(c);pthread_mutex_lock(&gm);Dec*d=D;if(!d||(s32)c->r[0]<0){pthread_mutex_unlock(&gm);return;}
 pthread_mutex_lock(&d->m);struct timespec t;clock_gettime(CLOCK_REALTIME,&t);t.tv_nsec+=400000000;if(t.tv_nsec>=1000000000){t.tv_nsec-=1000000000;t.tv_sec++;}
 for(;;){while(d->cnt&&d->s[d->head].idx<=want){d->cur=d->s[d->head].g;d->curidx=d->s[d->head].idx;/* the shown slot stays untouched: one slot is always kept free */d->head=(d->head+1)%NS;d->cnt--;pthread_cond_broadcast(&d->cv);}if(d->cnt||d->eos||d->last>=want)break;if(pthread_cond_timedwait(&d->cv,&d->m,&t)){static int late;if(late++<30)lg("video: picture %d not ready, decoder at %d",want,d->last);break;}}
 if(d->cur&&M32(yb)>=(u32)d->w&&M32(yb)<(u32)d->w+16){int S=YS(d);M32(yb)=d->w;M32(yb+4)=d->h;M32(yb+8)=S;M32(yb+0xc)=d->w/2;M32(yb+0x10)=d->h/2;M32(yb+0x14)=S/2;M32(yb+0x18)=d->cur;M32(yb+0x1c)=d->cur+S*d->h;M32(yb+0x20)=d->cur+S*d->h+S/2*(d->h/2);}
 pthread_mutex_unlock(&d->m);pthread_mutex_unlock(&gm);}
