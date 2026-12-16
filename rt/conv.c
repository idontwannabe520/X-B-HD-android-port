// see conv.h. For every NAME.ogg of the player's copy the app's own folder gets NAME.mp4 (the pictures) and a small NAME.ogg
// (same time stamps and packet count as the original, one black picture), which the game reads for its timing. The originals are only read.
#include "rt.h"
#include "conv.h"
#include "theora.h"
#include "black.h"
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <pthread.h>
const char*const CV_NAME[CV_N]={"topware","gaijin","00_intro","01_game_start","02_meet_light_one","03_defeat_light_one","04_dark_dream","05_trap","06_meet_friend","07_meet_dark_one","08_dark_one_escape","09_dark_temple","10_curse_transfer","11_dark_one_again","12_dark_friend","13_dark_friend_escape","14_before_final_battle","15_bad_ending","16_good_ending"};
enum{TODO=1,BUSY,DONE,FAILED};
static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;static pthread_t T[2];static int nt,alive,st[CV_N],avc;static volatile int stop;static s64 size[CV_N],at[CV_N];static char O[500],G[500],err[160];
static s64 fsize(const char*d,const char*n,const char*e){char p[700];struct stat s;snprintf(p,700,"%s/video/%s.%s",d,n,e);return *d&&!stat(p,&s)?(s64)s.st_size:-1;}
static int converted(const char*own,const char*game,int i){return fsize(own,CV_NAME[i],"mp4")>0||fsize(game,CV_NAME[i],"mp4")>0;}
// ---- pictures to a file
#define QW 24
#define QH 14
typedef struct{int idx;float var;u8 v[3][QH*QW];}Grid;
static void grid(Grid*g,const u8*const*p,const int*s,int w,int h){double a=0,b=0;for(int k=0;k<3;k++){int W=k?w/2:w,H=k?h/2:h;for(int y=0;y<QH;y++)for(int x=0;x<QW;x++){int X=(2*x+1)*W/(2*QW)-4,Y=(2*y+1)*H/(2*QH)-4,t=0;for(int j=0;j<8;j++)for(int i=0;i<8;i++)t+=p[k][(long)(Y+j)*s[k]+X+i];g->v[k][y*QW+x]=t/64;if(!k){a+=t/64.;b+=t/64.*t/64.;}}}int n=QW*QH;g->var=b/n-a/n*a/n;}
typedef struct{Grid g;}Look;static void look(void*u,const u8*y,const u8*a,const u8*b,int s,int w,int h){const u8*p[3]={y,a,b};int q[3]={s,s/2,s/2};grid(&((Look*)u)->g,p,q,w,h);}
int vid_look(const char*,int,void(*)(void*,const u8*,const u8*,const u8*,int,int,int),void*,volatile int*);
#ifdef __ANDROID__
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
typedef struct{u32 type,n,w,h,bits,abits;struct{u32 off;s32 col,row;u32 hs,vs;}p[4];}Img;
typedef struct{AMediaCodec*k;AMediaMuxer*x;int fd,track,w,h,cf,st,sh,hi,in,out,eos;Img im;}Enc;
static int enc_open(Enc*e,const char*path,int hevc,int w,int h){memset(e,0,sizeof*e);e->fd=-1;e->track=-1;e->w=w;e->h=h;const char*mime=hevc?"video/hevc":"video/avc";media_status_t r=-1;
 for(int t=0;t<3&&r;t++){e->k=AMediaCodec_createEncoderByType(mime);if(!e->k){lg("convert: no encoder for %s",mime);return 0;}AMediaFormat*f=AMediaFormat_new();AMediaFormat_setString(f,"mime",mime);AMediaFormat_setInt32(f,"width",w);AMediaFormat_setInt32(f,"height",h);AMediaFormat_setInt32(f,"color-format",t==2?21:0x7F420888);AMediaFormat_setInt32(f,"bitrate",hevc?6000000:9000000);AMediaFormat_setInt32(f,"frame-rate",30);AMediaFormat_setInt32(f,"i-frame-interval",2);if(!t){AMediaFormat_setInt32(f,"bitrate-mode",1);AMediaFormat_setInt32(f,"max-bframes",0);AMediaFormat_setInt32(f,"priority",1);}
  r=AMediaCodec_configure(e->k,f,0,0,AMEDIACODEC_CONFIGURE_FLAG_ENCODE);AMediaFormat_delete(f);if(!r){AMediaFormat*q=AMediaCodec_getInputFormat(e->k);e->st=w;e->sh=h;if(q){AMediaFormat_getInt32(q,"color-format",&e->cf);if(!AMediaFormat_getInt32(q,"stride",&e->st)||e->st<w)e->st=w;if(!AMediaFormat_getInt32(q,"slice-height",&e->sh)||e->sh<h)e->sh=h;void*b;size_t n;if(AMediaFormat_getBuffer(q,"image-data",&b,&n)&&n>=sizeof(Img)-sizeof e->im.p[0]){memcpy(&e->im,b,n<sizeof(Img)?n:sizeof(Img));e->hi=e->im.type==1&&e->im.n>=3&&e->im.bits==8&&e->im.abits==8;}AMediaFormat_delete(q);}r=AMediaCodec_start(e->k);}
  if(r){lg("convert: %s try %d: %d",mime,t,r);AMediaCodec_delete(e->k);e->k=0;}}
 if(r)return 0;char*nm=0;AMediaCodec_getName(e->k,&nm);lg("convert: %s format %d stride %d rows %d layout %d",nm?nm:mime,e->cf,e->st,e->sh,e->hi);if(nm)AMediaCodec_releaseName(e->k,nm);
 e->fd=open(path,O_CREAT|O_TRUNC|O_RDWR,0660);if(e->fd>=0)e->x=AMediaMuxer_new(e->fd,AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);return e->x!=0;}
// takes finished data from the encoder; 0 nothing there, 1 something, -1 error
static int drain(Enc*e,int wait){AMediaCodecBufferInfo bi;ssize_t o=AMediaCodec_dequeueOutputBuffer(e->k,&bi,wait);if(o==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED){if(e->track>=0)return 1;AMediaFormat*f=AMediaCodec_getOutputFormat(e->k);e->track=AMediaMuxer_addTrack(e->x,f);AMediaFormat_delete(f);if(e->track<0||AMediaMuxer_start(e->x)){lg("convert: track %d",e->track);return -1;}return 1;}
 if(o==AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)return 1;if(o==AMEDIACODEC_INFO_TRY_AGAIN_LATER)return 0;if(o<0){lg("convert: encoder output %zd",o);return -1;}int r=1;if(bi.size>0&&!(bi.flags&AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)){size_t c;u8*b=AMediaCodec_getOutputBuffer(e->k,o,&c);media_status_t q=b&&e->track>=0?AMediaMuxer_writeSampleData(e->x,e->track,b,&bi):-1;if(q){lg("convert: write %d",q);r=-1;}else e->out++;}if(bi.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)e->eos=1;AMediaCodec_releaseOutputBuffer(e->k,o,0);return r;}
static ssize_t inbuf(Enc*e){for(int i=0;i<1500&&!stop;i++){int r;while((r=drain(e,0))>0);if(r<0)return -1;ssize_t b=AMediaCodec_dequeueInputBuffer(e->k,10000);if(b>=0)return b;if(b!=AMEDIACODEC_INFO_TRY_AGAIN_LATER){lg("convert: encoder input %zd",b);return -1;}}return -1;}
static void plane(u8*o,int col,int row,const u8*s,int ss,int w,int h){for(int y=0;y<h;y++,o+=row,s+=ss){if(col==1)memcpy(o,s,w);else if(col==2)for(int x=0;x<w;x++)o[2*x]=s[x];else for(int x=0;x<w;x++)o[x*col]=s[x];}}
static int enc_put(Enc*e,const u8*const*p,const int*s,int idx){ssize_t i=inbuf(e);if(i<0)return 0;size_t c;u8*b=AMediaCodec_getInputBuffer(e->k,i,&c);if(!b)return 0;int w=e->w,h=e->h;size_t need=0;
 if(e->hi){for(int k=0;k<3;k++){size_t z=e->im.p[k].off+(size_t)(h/(k?2:1)-1)*e->im.p[k].row+(size_t)(w/(k?2:1)-1)*e->im.p[k].col+1;if(z>need)need=z;}if(need>c){lg("convert: buffer %zu < %zu",c,need);return 0;}for(int k=0;k<3;k++)plane(b+e->im.p[k].off,e->im.p[k].col,e->im.p[k].row,p[k],s[k],k?w/2:w,k?h/2:h);}
 else{size_t y=(size_t)e->st*e->sh;need=y*3/2;if(need>c){if(y+(size_t)e->st*(h/2)<=c)need=c;else{lg("convert: buffer %zu < %zu",c,need);return 0;}}plane(b,1,e->st,p[0],s[0],w,h);if(e->cf==19){plane(b+y,1,e->st/2,p[1],s[1],w/2,h/2);plane(b+y+(size_t)e->st/2*(e->sh/2),1,e->st/2,p[2],s[2],w/2,h/2);}else{plane(b+y,2,e->st,p[1],s[1],w/2,h/2);plane(b+y+1,2,e->st,p[2],s[2],w/2,h/2);}}
 e->in++;return !AMediaCodec_queueInputBuffer(e->k,i,0,need,(s64)idx*1000000/30,0);}
static int enc_close(Enc*e,int good){if(good){ssize_t i=inbuf(e);good=i>=0&&!AMediaCodec_queueInputBuffer(e->k,i,0,0,(s64)1<<40,AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);for(int n=0;good&&!e->eos&&!stop;){int r=drain(e,20000);if(r<0||(r?(n=0):++n)>500)good=0;}if(e->in!=e->out){lg("convert: %d pictures in, %d out",e->in,e->out);good=0;}}
 if(e->k){AMediaCodec_stop(e->k);AMediaCodec_delete(e->k);}if(e->x){if(e->track>=0&&AMediaMuxer_stop(e->x))good=0;AMediaMuxer_delete(e->x);}if(e->fd>=0){fsync(e->fd);close(e->fd);}return good&&!stop;}
#else // PC test build: ffmpeg is the "hardware". Every 1/30 s is fed, so repeated pictures become real ones
typedef struct{FILE*f;int w,h,next;u8*last;}Enc;
static int enc_open(Enc*e,const char*path,int hevc,int w,int h){char c[1500];if(getenv("XB_NOHEVC")&&hevc)return 0;snprintf(c,1500,"ffmpeg -v error -y -f rawvideo -pix_fmt yuv420p%s -s %dx%d -r 30 -i - -c:v libx264 -preset ultrafast -bf 0 -crf 22 -f mp4 '%s'",getenv("XB_BADENC")&&hevc?" -vf vflip":"",w,h,path);char d[1600];if(getenv("XB_BADENC")&&hevc)snprintf(d,1600,"ffmpeg -v error -y -f rawvideo -pix_fmt yuv420p -s %dx%d -r 30 -i - -vf vflip -c:v libx264 -preset ultrafast -bf 0 -f mp4 '%s'",w,h,path);else strcpy(d,c);e->w=w;e->h=h;e->next=0;e->last=malloc(w*h*3/2);return (e->f=popen(d,"w"))!=0;}
static int enc_put(Enc*e,const u8*const*p,const int*s,int idx){while(e->next&&e->next<idx){fwrite(e->last,1,e->w*e->h*3/2,e->f);e->next++;}u8*o=e->last;for(int k=0;k<3;k++)for(int y=0;y<(k?e->h/2:e->h);y++,o+=k?e->w/2:e->w)memcpy(o,p[k]+(long)y*s[k],k?e->w/2:e->w);e->next=idx+1;return fwrite(e->last,1,e->w*e->h*3/2,e->f)==(size_t)e->w*e->h*3/2;}
static int enc_close(Enc*e,int good){free(e->last);return e->f&&!pclose(e->f)&&good&&!stop;}
#endif
// ---- one video. 1 done, 0 failed, -1 no encoder, -2 stopped, -3 the original can't be read, -4 can't write
static u32 crct[256];static u32 crc(u32 c,const u8*b,int n){while(n--)c=c<<8^crct[(c>>24)^*b++];return c;}
static int shift(const u8*h){return ((h[40]<<8|h[41])>>5)&31;}
static int convert(int i,int hevc){char src[700],mp[700],og[700],t1[720],t2[720];snprintf(src,700,"%s/video/%s.ogg",G,CV_NAME[i]);snprintf(mp,700,"%s/video/%s.mp4",O,CV_NAME[i]);snprintf(og,700,"%s/video/%s.ogg",O,CV_NAME[i]);snprintf(t1,720,"%s.part",mp);snprintf(t2,720,"%s.part",og);
 FILE*f=fopen(src,"rb"),*o=f?fopen(t2,"wb"):0;if(!f)return -3;if(!o){fclose(f);return -4;}setvbuf(f,0,_IOFBF,1<<20);int cap=1<<20,n=0,np=0,hn[3]={0},res=0,sh0=0,sh1=shift(BK[0]),adj=0,open_=0,news=0;u8*pk=malloc(cap),*hd[3]={0},*body=malloc(65536),*pg=malloc(400+255*4096);u32 ser=0,seq=0;int hs=0;Th*t=0;Enc e;Grid best={.idx=-1,.var=-1};u8 h[27],sg[255];
 for(;;){size_t r=fread(h,1,27,f);if(!r&&feof(f)){res=np>4?1:-3;break;}if(stop){res=-2;break;}if(r<27||memcmp(h,"OggS",4)||fread(sg,1,h[26],f)<h[26]){res=-3;break;}int z=0;for(int j=0;j<h[26];j++)z+=sg[j];if(fread(body,1,z,f)<(size_t)z){res=-3;break;}at[i]=ftello(f);u32 sn;memcpy(&sn,h+14,4);if(!hs&&(h[5]&2)&&z>=42&&!memcmp(body,"\x80theora",7)){hs=1;ser=sn;}
  if(!hs||sn!=ser){fwrite(h,1,27,o);fwrite(sg,1,h[26],o);fwrite(body,1,z,o);continue;}
  int p=0,nl=0,dn=0;u8 lac[255];u8*d=pg+27+255;
  for(int j=0;j<h[26];j++){if(n+255>cap)pk=realloc(pk,cap*=2);memcpy(pk+n,body+p,sg[j]);n+=sg[j];p+=sg[j];if(sg[j]==255)continue;const u8*q=0;int qn=0;
   if(np<3){hd[np]=malloc(n+1);memcpy(hd[np],pk,n);hn[np]=n;q=BK[np];qn=BKN[np];if(np==0){sh0=shift(hd[0]);adj=(memcmp(BK[0]+7,"\3\2\1",3)>=0)-(memcmp(hd[0]+7,"\3\2\1",3)>=0);}if(np==2&&!(t=th_new(hd[0],hn[0],hd[2],hn[2]))){res=-3;goto out;}}
   else{if(n&&!(pk[0]&0x40)){q=BK[3];qn=BKN[3];}int k=th_packet(t,pk,n);if(k<0){lg("convert: %s picture %d is damaged",CV_NAME[i],np-3);res=-3;goto out;}if(k==1){int w,H;th_size(t,&w,&H);if(!open_){open_=1;if(!enc_open(&e,t1,hevc,w,H)){res=-1;goto out;}}const u8*P3[3];int S[3];for(int c=0;c<3;c++)P3[c]=th_plane(t,c,&S[c]);if(!enc_put(&e,P3,S,np-3)){res=stop?-2:0;goto out;}if(news++%10==0&&np<400){Grid g;grid(&g,P3,S,w,H);g.idx=np-3;if(g.var>best.var)best=g;}}}
   np++;n=0;int m1=qn/255+1;if(nl+m1>255){res=-3;goto out;}for(int c=0;c<m1-1;c++)lac[nl++]=255;lac[nl++]=qn%255;if(qn)memcpy(d+dn,q,qn);dn+=qn;}
  if(!nl&&!(h[5]&4))continue;s64 gp;memcpy(&gp,h+6,8);if(gp>0){s64 kf=gp>>sh0,df=gp&((1ll<<sh0)-1);gp=(kf+(kf?adj:0))<<sh1|df;}u8 q[27]={'O','g','g','S',0,h[5]&6};memcpy(q+6,&gp,8);memcpy(q+14,&ser,4);memcpy(q+18,&seq,4);q[26]=nl;seq++;u32 c=crc(crc(crc(0,q,27),lac,nl),d,dn);memcpy(q+22,&c,4);fwrite(q,1,27,o);fwrite(lac,1,nl,o);fwrite(d,1,dn,o);}
out:if(open_){int g=enc_close(&e,res==1);if(res==1&&!g)res=stop?-2:0;}if(res==1&&!open_)res=-3;int bad=ferror(o);fflush(o);fsync(fileno(o));if(fclose(o)||bad)if(res==1)res=-4;fclose(f);th_free(t);for(int j=0;j<3;j++)free(hd[j]);free(pk);free(body);free(pg);
 // look at one picture of the new file: is it the one that went in?
 if(res==1){Look l;int r=vid_look(t1,best.idx,look,&l,&stop);if(r<0)res=-2;else if(!r){lg("convert: %s: picture %d not found",CV_NAME[i],best.idx);res=0;}else{float a[3]={0};for(int k=0;k<3;k++){for(int j=0;j<QW*QH;j++)a[k]+=abs(l.g.v[k][j]-best.v[k][j]);a[k]/=QW*QH;}lg("convert: %s: %d pictures, check at %d: off by %.2f %.2f %.2f",CV_NAME[i],news,best.idx,a[0],a[1],a[2]);if(a[0]>6||a[1]>5||a[2]>5)res=0;}}
 if(res==1&&(rename(t2,og)||rename(t1,mp)))res=-4;if(res!=1){unlink(t1);unlink(t2);}return res;}
static void fail(int i,const char*w){snprintf(err,160,"%s: %s",CV_NAME[i],w);lg("convert: %s",err);}
static void*work(void*a){int second=a!=0;for(;;){pthread_mutex_lock(&m);int i=-1;s64 big=-1;for(int j=0;j<CV_N;j++)if(st[j]==TODO&&(i<0||(j>1&&size[j]>big))){i=j;big=j>1?size[j]:(s64)1<<60;}if(i<0||stop){alive--;pthread_mutex_unlock(&m);return 0;}st[i]=BUSY;at[i]=0;int h=!avc,al=alive;pthread_mutex_unlock(&m);
  struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);int r=convert(i,h);
  if(r==-1&&second&&al>1){/* the phone can only run one encoder at a time */pthread_mutex_lock(&m);st[i]=TODO;at[i]=0;alive--;pthread_mutex_unlock(&m);return 0;}
  if((r==0||r==-1)&&h&&!stop){lg("convert: %s: trying H.264",CV_NAME[i]);r=convert(i,0);if(r==1)avc=1;}clock_gettime(CLOCK_MONOTONIC,&t1);
  pthread_mutex_lock(&m);st[i]=r==1?DONE:r==-2?TODO:FAILED;if(r==1)lg("convert: %s done in %d s",CV_NAME[i],(int)(t1.tv_sec-t0.tv_sec));else if(r==-3)fail(i,"the original file is damaged or incomplete");else if(r==-4){fail(i,"could not be saved. Is there enough free space?");}else if(r!=-2)fail(i,"this phone's video encoder did not work");pthread_mutex_unlock(&m);}}
void cv_look(const char*own,const char*game,CvState*s){pthread_mutex_lock(&m);memset(s,0,sizeof*s);s->running=nt&&alive>0;double a=0,b=0;for(int i=0;i<CV_N;i++){if(converted(own,game,i))s->ready++;else if(fsize(game,CV_NAME[i],"ogg")>1000000)s->todo++;if(st[i]==FAILED)s->failed++;if(st[i]){b+=size[i];a+=st[i]>=DONE?size[i]:st[i]==BUSY?at[i]:0;}}s->part=b?a/b:0;strcpy(s->err,err);pthread_mutex_unlock(&m);}
void cv_stop(void){stop=1;for(int i=0;i<nt;i++)pthread_join(T[i],0);nt=0;stop=0;}
int cv_start(const char*own,const char*game){cv_stop();if(!*game)return 0;snprintf(O,500,"%s",own);snprintf(G,500,"%s",game);*err=0;s64 z=0;int k=0;for(int i=0;i<CV_N;i++){st[i]=0;at[i]=0;s64 q=fsize(game,CV_NAME[i],"ogg");if(converted(own,game,i)||q<=1000000)continue;st[i]=TODO;size[i]=q;z+=q;k++;}if(!k)return 0;
 struct statvfs v;s64 need=z/5*2+100000000;if(!statvfs(own,&v)&&(s64)v.f_bavail*v.f_frsize<need){snprintf(err,160,"Cutscenes need %d MB of free space to convert.",(int)(need/1000000));memset(st,0,sizeof st);return 0;}
 char p[700];snprintf(p,700,"%s/video",own);mkdir(p,0770);for(u32 i=0;i<256;i++){u32 r=i<<24;for(int j=0;j<8;j++)r=r&0x80000000?r<<1^0x04c11db7:r<<1;crct[i]=r;}lg("convert: %d cutscenes, %d MB",k,(int)(z/1000000));alive=2;nt=2;for(int i=0;i<2;i++)pthread_create(&T[i],0,work,i?"":0);return k;}
