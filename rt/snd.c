// What the converted FMOD libraries need: C runtime, odd Win32 calls, and WinMM audio output.
#define _GNU_SOURCE
#include "rt.h"
#include <stdarg.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>
#include <time.h>
#define RET(v) (c->r[0]=(u32)(v))
#define FN(name) static void w_##name(C*c)
#define DARG(n) MD(c->r[4]+4+4*(n))
FN(zero){RET(0);}FN(one){RET(1);}FN(m1){RET(-1);}FN(two){RET(2);}FN(nomore){RET(259);}FN(err){RET(11);}
// --- C runtime
FN(memchr){char*p=STR(ARG(0)),*q=memchr(p,ARG(1),ARG(2));RET(q?ARG(0)+(q-p):0);}FN(memset){memset(STR(ARG(0)),ARG(1),ARG(2));RET(ARG(0));}FN(memcpy){memmove(STR(ARG(0)),STR(ARG(1)),ARG(2));RET(ARG(0));}FN(memcmp){RET(memcmp(STR(ARG(0)),STR(ARG(1)),ARG(2)));}
FN(strlen){RET(strlen(STR(ARG(0))));}FN(strcpy){strcpy(STR(ARG(0)),STR(ARG(1)));RET(ARG(0));}FN(strcmp){RET(strcmp(STR(ARG(0)),STR(ARG(1))));}FN(strcat){strcat(STR(ARG(0)),STR(ARG(1)));RET(ARG(0));}FN(strncpy){strncpy(STR(ARG(0)),STR(ARG(1)),ARG(2));RET(ARG(0));}
FN(malloc){RET(g_alloc(ARG(0)));}FN(free){g_free(ARG(0));RET(0);}FN(calloc){u32 n=ARG(0)*ARG(1),p=g_alloc(n);memset(STR(p),0,n);RET(p);}FN(realloc){u32 o=ARG(0),n=ARG(1);if(!o){RET(g_alloc(n));return;}if(!n){g_free(o);RET(0);return;}u32 p=g_alloc(n),s=g_size(o);memcpy(STR(p),STR(o),s<n?s:n);g_free(o);RET(p);}
static int gfmt(char*o,int max,const char*f,u32 a){int n=0;
#define OUT(...) do{int k=snprintf(o+n,max-n,__VA_ARGS__);n+=k;if(n>=max)return max-1;}while(0)
 for(;*f;f++){if(*f!='%'){OUT("%c",*f);continue;}char s[40];int k=0;s[k++]='%';f++;while(*f&&strchr("-+ #0123456789.*",*f)&&k<30){if(*f=='*'){k+=sprintf(s+k,"%d",(int)M32(a));a+=4;}else s[k++]=*f;f++;}int l64=0;while(*f=='l'||*f=='h'||*f=='I'){if(*f=='I'&&f[1]=='6'){l64=1;f+=3;}else f++;}s[k]=0;
  switch(*f){case 'd':case 'i':case 'u':case 'x':case 'X':case 'o':case 'c':if(l64){strcat(s,"ll");s[k+2]=*f;s[k+3]=0;OUT(s,(long long)M64(a));a+=8;}else{s[k]=*f;s[k+1]=0;OUT(s,M32(a));a+=4;}break;case 'p':OUT("%08X",M32(a));a+=4;break;case 's':strcat(s,"s");OUT(s,M32(a)?STR(M32(a)):"(null)");a+=4;break;case 'f':case 'g':case 'e':s[k]=*f;s[k+1]=0;OUT(s,MD(a));a+=8;break;case '%':OUT("%%");break;case 0:return n;default:lg("sprintf: %%%c",*f);}}return n;}
FN(sprintf){char b[4096];b[0]=0;int n=gfmt(b,4096,STR(ARG(1)),c->r[4]+12);strcpy(STR(ARG(0)),b);RET(n);}FN(printf){char b[2048];b[0]=0;gfmt(b,2048,STR(ARG(0)),c->r[4]+8);lg("printf %s",b);RET(0);}
FN(_initterm){u32 a=ARG(0),b=ARG(1);for(;a<b;a+=4)if(M32(a))rt_call(c,M32(a),0);RET(0);}FN(first){RET(ARG(0));}FN(atoi){RET(atoi(STR(ARG(0))));}FN(abs){RET(abs((int)ARG(0)));}
FN(rand){static __thread u32 s=1;s=s*214013+2531011;RET(s>>16&0x7fff);}FN(_errno){static u32 p;if(!p)p=g_alloc(8);RET(p);}
#define M1(n,e) FN(n){double x=DARG(0);fpush(c,e);}
M1(floor,floor(x))M1(log10,log10(x))M1(sqrt,sqrt(x))M1(sin,sin(x))M1(cos,cos(x))M1(log,log(x))M1(exp,exp(x))M1(fabs,fabs(x))M1(tan,tan(x))M1(atan,atan(x))M1(acos,acos(x))
FN(pow){fpush(c,pow(DARG(0),DARG(2)));}FN(atan2){fpush(c,atan2(DARG(0),DARG(2)));}FN(ldexp){fpush(c,ldexp(DARG(0),(int)ARG(2)));}FN(frexp){int e;double r=frexp(DARG(0),&e);M32(ARG(2))=e;fpush(c,r);}
FN(_ftol){double v=trunc(fpop(c));u64 r=f2i64(v);c->r[0]=(u32)r;c->r[2]=r>>32;}FN(_CIpow){double y=fpop(c),x=fpop(c);fpush(c,pow(x,y));}FN(_CIacos){fpush(c,acos(fpop(c)));}
FN(wcstoul){char b[64];int i=0;u32 w=ARG(0);for(;i<63&&M16(w+2*i);i++)b[i]=M16(w+2*i);b[i]=0;char*e;u32 v=strtoul(b,&e,ARG(2));if(ARG(1))M32(ARG(1))=w+2*(e-b);RET(v);}FN(wcstombs){u32 i=0,o=ARG(0),w=ARG(1);for(;i<ARG(2);i++){u16 x=M16(w+2*i);if(o)M8(o+i)=x;if(!x)break;}RET(i);}
FN(qsort){u32 b=ARG(0),n=ARG(1),z=ARG(2),f=ARG(3);u32 t=g_alloc(z);for(u32 i=1;i<n;i++){memcpy(STR(t),STR(b+i*z),z);u32 j=i;while(j&&(s32)rt_call(c,f,2,b+(j-1)*z,t)>0){memcpy(STR(b+j*z),STR(b+(j-1)*z),z);j--;}memcpy(STR(b+j*z),STR(t),z);}g_free(t);RET(0);}
FN(_fullpath){u32 o=ARG(0),r=ARG(1);if(!o)o=g_alloc(300);const char*s=STR(r);if(isalpha(s[0])&&s[1]==':')snprintf(STR(o),260,"%s",s);else snprintf(STR(o),260,"C:\\game\\%s",s);for(char*k=STR(o);*k;k++)if(*k=='/')*k='\\';RET(o);}
FN(purecall){rt_trap(c,0,"pure virtual call");}
u32 rt_crtdata(const char*n){static u32 d;if(!d)d=g_alloc(256);if(!strcmp(n,"_adjust_fdiv"))return d;if(!strcmp(n,"_iob"))return d+16;return 0;}
// --- misc Win32
FN(InterlockedExchange){RET(__atomic_exchange_n((u32*)P(ARG(0)),ARG(1),5));}FN(sysdir){if(ARG(1)>11)strcpy(STR(ARG(0)),"C:\\windows");RET(10);}FN(tmpdir){strcpy(STR(ARG(1)),"C:\\game\\");RET(8);}FN(lowbuf){for(u32 i=0;i<ARG(1);i++)M8(ARG(0)+i)=tolower(M8(ARG(0)+i));RET(ARG(1));}
FN(timeGetTime){RET(rt_tsc()/1000000);}
typedef struct{u32 fn,user,delay,fl,id;volatile int stop;}Tm;static Tm*tms[64];
static void*tmth(void*v){Tm*t=v;extern __thread C*tc;tc=rt_new_cpu(0);struct timespec n;clock_gettime(CLOCK_MONOTONIC,&n);do{n.tv_nsec+=(long)(t->delay?t->delay:1)*1000000;while(n.tv_nsec>=1000000000){n.tv_nsec-=1000000000;n.tv_sec++;}clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&n,0);if(t->stop)break;if((t->fl&0x30)==0)rt_call(tc,t->fn,5,t->id,0,t->user,0,0);}while(t->fl&1);return 0;}
FN(timeSetEvent){static int n;int i=n++&63;Tm*t=calloc(1,sizeof*t);*t=(Tm){ARG(2),ARG(3),ARG(0),ARG(4),i+1,0};tms[i]=t;pthread_t p;pthread_create(&p,0,tmth,t);pthread_detach(p);lg("timer every %u ms",t->delay);RET(i+1);}FN(timeKillEvent){u32 i=ARG(0)-1;if(i<64&&tms[i])tms[i]->stop=1;RET(0);}
// --- WinMM output: the guest queues buffers, the platform's audio thread pulls them
static pthread_mutex_t am=PTHREAD_MUTEX_INITIALIZER;static u32 q[64];static int qn;static u32 qpos;static u64 played;static int rate,ch,bits,cbt;static u32 cbf,cbi;static int opened;
int plat_audio(int rate,int ch);void plat_audio_stop(void);
int snd_pull(s16*o,int fr){if(pthread_mutex_lock(&am))return 0;int need=fr*ch*2,got=0;while(got<need&&qn){u32 h=q[0],len=M32(h+4);u32 k=len-qpos;if(k>(u32)(need-got))k=need-got;memcpy((char*)o+got,STR(M32(h)+qpos),k);got+=k;qpos+=k;if(qpos>=len){qpos=0;u32 f=M32(h+16);if((f&4)&&(M32(h+20)>1||M32(h+20)==~0u)){if(M32(h+20)!=~0u)M32(h+20)--;}else{M32(h+16)=(f&~0x10u)|1;qn--;memmove(q,q+1,4*qn);}}}played+=got;pthread_mutex_unlock(&am);memset((char*)o+got,0,need-got);return got;}
FN(numdevs){RET(1);}FN(devcaps){u32 o=ARG(1);memset(STR(o),0,ARG(2));M32(o+4)=0x100;strcpy(STR(o+8),"Android audio");M32(o+40)=0xfffff;M16(o+44)=2;M32(o+48)=0x2c;RET(0);}
FN(waveOutOpen){u32 f=ARG(2);int r=M32(f+4),n=M16(f+2),b=M16(f+14),tag=M16(f);lg("waveOutOpen tag %x %d Hz %d ch %d bit flags %x",tag,r,n,b,ARG(5));if(b!=16||n>2||!n){RET(32);return;}if(ARG(5)&1){RET(0);return;}rate=r;ch=n;bits=b;cbt=ARG(5)>>16&7;cbf=ARG(3);cbi=ARG(4);qn=0;qpos=0;played=0;if(ARG(0))M32(ARG(0))=0x5a5a;if(!plat_audio(r,n)){RET(4);return;}opened=1;RET(0);}
FN(waveOutPrepareHeader){M32(ARG(1)+16)|=2;RET(0);}FN(waveOutUnprepareHeader){if(M32(ARG(1)+16)&0x10){RET(33);return;}M32(ARG(1)+16)&=~2u;RET(0);}
FN(waveOutWrite){u32 h=ARG(1);{static int k;if(k++<12)lg("waveOutWrite %08x data %08x len %u flags %x loops %x",h,M32(h),M32(h+4),M32(h+16),M32(h+20));}pthread_mutex_lock(&am);if(qn<64){M32(h+16)=(M32(h+16)&~1u)|0x10;q[qn++]=h;}pthread_mutex_unlock(&am);RET(0);}
FN(waveOutReset){pthread_mutex_lock(&am);for(int i=0;i<qn;i++)M32(q[i]+16)=(M32(q[i]+16)&~0x10u)|1;qn=0;qpos=0;played=0;pthread_mutex_unlock(&am);RET(0);}
FN(waveOutClose){if(opened){opened=0;plat_audio_stop();}RET(0);}
FN(waveOutGetPosition){u32 o=ARG(1);{static int k;if(k++<6)lg("getpos type %x played %llu",M32(o),(unsigned long long)played);}u64 p=played;u32 t=M32(o);if(t==2)M32(o+4)=p/(ch*2);else if(t==1)M32(o+4)=p*1000/(rate*ch*2);else{M32(o)=4;M32(o+4)=p;}RET(0);}
#define Z(n,k,f) {n,k,w_##f}
#define K(n) {#n,-1,w_##n}
extern void w_fmod_init(C*c);extern void w_CreateFileW(C*c);
void rt_lasterr(u32 e);FN(mapc){if(ARG(0)!=~0u||!ARG(4)){RET(0);return;}u32 p=g_alloc(ARG(4));memset(STR(p),0,ARG(4));rt_lasterr(0);RET(p);}FN(mapv){RET(ARG(0));}FN(mapu){g_free(ARG(0));RET(1);}
const Host g_snd[]={Z("fmod_init_hook",1,fmod_init),K(memchr),K(memset),K(memcpy),Z("memmove",-1,memcpy),K(memcmp),K(strlen),K(strcpy),K(strcmp),K(strcat),K(strncpy),K(malloc),K(free),K(calloc),K(realloc),Z("??3@YAXPAX@Z",-1,free),K(sprintf),K(printf),K(_initterm),Z("_onexit",-1,first),Z("__dllonexit",-1,first),K(atoi),K(abs),K(rand),Z("srand",-1,zero),K(_errno),
K(floor),K(log10),K(sqrt),K(sin),K(cos),K(log),K(exp),K(fabs),K(tan),K(atan),K(acos),K(pow),K(atan2),K(ldexp),K(frexp),K(_ftol),K(_CIpow),K(_CIacos),K(wcstoul),K(wcstombs),K(qsort),Z("_purecall",-1,purecall),Z("__CxxFrameHandler",-1,purecall),Z("sscanf",-1,zero),Z("fopen",-1,zero),Z("fclose",-1,zero),Z("fwrite",-1,zero),Z("fseek",-1,m1),Z("_stat",-1,m1),Z("getenv",-1,zero),K(_fullpath),Z("_findfirst",-1,m1),Z("_findnext",-1,m1),Z("_mkdir",-1,m1),
Z("InterlockedExchange",2,InterlockedExchange),Z("GetSystemDirectoryA",2,sysdir),Z("GetWindowsDirectoryA",2,sysdir),Z("OpenFile",3,m1),Z("CreateFileW",7,CreateFileW),Z("DeviceIoControl",8,zero),Z("OpenFileMappingA",3,zero),Z("CreateFileMappingA",6,mapc),Z("MapViewOfFile",5,mapv),Z("UnmapViewOfFile",1,mapu),Z("OpenEventA",3,zero),Z("SetThreadPriority",2,one),Z("FreeLibrary",1,one),Z("DisableThreadLibraryCalls",1,one),Z("GetTempPathA",2,tmpdir),Z("RegEnumKeyA",4,nomore),Z("RegOpenKeyA",3,two),
Z("acmStreamPrepareHeader",3,err),Z("acmStreamSize",4,err),Z("acmStreamOpen",8,err),Z("acmFormatSuggest",5,err),Z("acmStreamUnprepareHeader",3,err),Z("acmStreamConvert",3,err),Z("CoTaskMemFree",1,zero),Z("PropVariantClear",1,zero),Z("CLSIDFromString",2,m1),Z("GetDesktopWindow",0,zero),Z("CharLowerBuffA",2,lowbuf),Z("mciSendCommandA",4,one),
K(timeGetTime),Z("timeSetEvent",5,timeSetEvent),Z("timeKillEvent",1,timeKillEvent),Z("waveInGetNumDevs",0,zero),Z("waveOutGetNumDevs",0,numdevs),Z("waveOutGetDevCapsA",3,devcaps),Z("waveInGetDevCapsA",3,two),Z("waveOutOpen",6,waveOutOpen),Z("waveOutPrepareHeader",3,waveOutPrepareHeader),Z("waveOutUnprepareHeader",3,waveOutUnprepareHeader),Z("waveOutWrite",3,waveOutWrite),Z("waveOutReset",1,waveOutReset),Z("waveOutClose",1,waveOutClose),Z("waveOutGetPosition",3,waveOutGetPosition),
Z("WSOCK32.dll#115",2,err),Z("WSOCK32.dll#116",0,zero)};
const int g_nsnd=sizeof g_snd/sizeof*g_snd;
