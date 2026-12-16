// Minimal Win32 for the recompiled game.
#define _GNU_SOURCE
#include "rt.h"
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <strings.h>
#include <time.h>
#include <errno.h>
#include <ctype.h>
#include <sys/stat.h>
#include <sys/resource.h>
#define RET(v) (c->r[0]=(u32)(v))
#define FN(name) static void w_##name(C*c)
static __thread u32 lasterr;
// --- paths: the game sees C:\game
// Files are looked up in the app's own folder first (saves, settings, our replacements), then in the player's copy of the
// game, which is never written to. create: 1 = the path is going to be created or removed, only our own folder counts.
char g_game[500];
static int walk(const char*base,char*b,char*out){sprintf(out,"%s",base);int hit=1;char*sv,*t=strtok_r(b,"/",&sv);while(t){if(!strcmp(t,".")){t=strtok_r(0,"/",&sv);continue;}char tr[700];snprintf(tr,700,"%s/%s",out,t);if(access(tr,F_OK)){DIR*d=opendir(out);struct dirent*e;int ok=0;if(d){while((e=readdir(d)))if(!strcasecmp(e->d_name,t)){snprintf(tr,700,"%s/%s",out,e->d_name);ok=1;break;}closedir(d);}if(!ok)hit=0;}strcpy(out,tr);t=strtok_r(0,"/",&sv);}return hit;}
void hostpath(const char*in,char*out,int create){char b[600],c[600];int n=0;const char*s=in;if(isalpha(s[0])&&s[1]==':')s+=2;while(*s=='\\'||*s=='/')s++;if(!strncasecmp(s,"game",4)&&(s[4]=='\\'||s[4]=='/'||!s[4])&&(s!=in))s+=4;for(;*s&&n<590;s++)b[n++]=*s=='\\'?'/':*s;b[n]=0;strcpy(c,b);
 if(walk(g_root,b,out)||create||!*g_game)return;char o2[900];if(walk(g_game,c,o2))strcpy(out,o2);}
// a file the game wants to change: make sure it is ours
static void ownpath(const char*in,char*p){int l=strlen(g_game);if(!l||strncmp(p,g_game,l)||p[l]!='/')return;char q[900];hostpath(in,q,1);for(char*k=q+strlen(g_root)+1;*k;k++)if(*k=='/'){*k=0;mkdir(q,0770);*k='/';}FILE*a=fopen(p,"rb"),*b=a?fopen(q,"wb"):0;if(b){static char z[65536];int r;while((r=fread(z,1,sizeof z,a))>0)fwrite(z,1,r,b);fclose(b);}if(a)fclose(a);strcpy(p,q);}
// a stand-in video without its converted pictures would only show black: use the player's original, or report it as missing so the game skips it
static void novid(char*p){char*b=strrchr(p,'/');int n=strlen(p);if(!b||n<10||n>880||strcmp(p+n-4,".ogg")||strstr(b,".audio.")||b-p<6||strncasecmp(b-6,"/video",6))return;struct stat s;if(stat(p,&s)||s.st_size>1000000)return;char q[300],o[900];snprintf(q,300,"video/%.*s.mp4",(int)strlen(b+1)-4,b+1);hostpath(q,o,0);if(!access(o,R_OK))return;
#ifdef __ANDROID__
int plat_video(const char*,s64*,s64*);s64 x,y;int f=plat_video(strrchr(q,'/')+1,&x,&y);if(f>=0){close(f);return;}
#endif
snprintf(q,300,"video/%s",b+1);if(*g_game&&walk(g_game,q,o)&&!stat(o,&s)&&s.st_size>1000000)strcpy(p,o);else strcat(p,".none");}
// --- handles
enum{HFREE,HFILE_,HEVENT,HTHREAD,HMUTEX,HFIND};
typedef struct{int t;FILE*f;int sig,manual;pthread_t th;u32 fn,arg,id;pthread_mutex_t m;pthread_cond_t cv;DIR*d;char pat[128],dir[512];}HD;
static HD hd[2048];static pthread_mutex_t hm=PTHREAD_MUTEX_INITIALIZER;
static u32 nhd(int t){pthread_mutex_lock(&hm);for(int i=1;i<2048;i++)if(!hd[i].t){memset(&hd[i],0,sizeof(HD));hd[i].t=t;pthread_mutex_init(&hd[i].m,0);pthread_cond_init(&hd[i].cv,0);pthread_mutex_unlock(&hm);return i*4+0x1000;}pthread_mutex_unlock(&hm);lg("handles full");_exit(9);}
static HD*H(u32 h){u32 i=(h-0x1000)/4;return h>=0x1000&&i<2048&&hd[i].t?&hd[i]:0;}
// --- memory
FN(GetProcessHeap){RET(0x777);}FN(HeapCreate){RET(0x778);}FN(HeapDestroy){RET(1);}FN(HeapAlloc){RET(g_alloc(ARG(2)));}FN(HeapFree){g_free(ARG(2));RET(1);}
FN(VirtualAlloc){RET(v_alloc(ARG(0),ARG(1)));}FN(VirtualFree){if(ARG(2)&0x8000)v_free(ARG(0));RET(1);}
extern int v_query(u32 p,u32*base,u32*size);FN(VirtualQuery){u32 a=ARG(0),b=ARG(1),ba=a&~0xffffu,sz=0x10000;int q=v_query(a,&ba,&sz);memset(STR(b),0,28);M32(b)=a&~0xfffu;M32(b+12)=sz;if(q==2){M32(b+16)=0x10000;M32(b+20)=1;}else{M32(b+4)=ba;M32(b+8)=4;M32(b+16)=0x1000;M32(b+20)=4;M32(b+24)=0x20000;}RET(28);}
FN(GlobalAlloc){RET(g_alloc(ARG(1)));}FN(GlobalLock){RET(ARG(0));}FN(GlobalUnlock){RET(1);}FN(LocalFree){g_free(ARG(0));RET(0);}
FN(GlobalMemoryStatus){u32 b=ARG(0);M32(b)=32;M32(b+4)=30;M32(b+8)=M32(b+12)=M32(b+16)=M32(b+20)=M32(b+24)=M32(b+28)=0x7fffffff;RET(0);}
// --- time and system
FN(GetTickCount){RET(rt_tsc()/1000000);}FN(QueryPerformanceCounter){M64(ARG(0))=rt_tsc()/100;RET(1);}FN(QueryPerformanceFrequency){M64(ARG(0))=10000000;RET(1);}
static u64 ft(time_t t){return (t+11644473600ull)*10000000ull;}FN(GetSystemTimeAsFileTime){M64(ARG(0))=ft(time(0));RET(0);}
static void systm(u32 o,time_t t){struct tm m;gmtime_r(&t,&m);u16 v[8]={m.tm_year+1900,m.tm_mon+1,m.tm_wday,m.tm_mday,m.tm_hour,m.tm_min,m.tm_sec,0};memcpy(STR(o),v,16);}
FN(GetLocalTime){systm(ARG(0),time(0));RET(0);}FN(FileTimeToLocalFileTime){M64(ARG(1))=M64(ARG(0));RET(1);}FN(FileTimeToSystemTime){systm(ARG(1),M64(ARG(0))/10000000ull-11644473600ull);RET(1);}FN(GetTimeZoneInformation){memset(STR(ARG(0)),0,172);RET(0);}
FN(GetSystemInfo){u32 b=ARG(0);memset(STR(b),0,36);M32(b+4)=0x1000;M32(b+8)=0x10000;M32(b+12)=0x7ffeffff;M32(b+16)=1;M32(b+20)=1;M32(b+24)=586;M32(b+28)=0x10000;M32(b+32)=6;RET(0);}
FN(GetVersionExA){u32 b=ARG(0);M32(b+4)=5;M32(b+8)=1;M32(b+12)=2600;M32(b+16)=2;strcpy(STR(b+20),"Service Pack 3");RET(1);}
static u32 gs(const char*s){u32 p=g_alloc(strlen(s)+1);strcpy(STR(p),s);return p;}
FN(GetCommandLineA){static u32 p;if(!p)p=gs("\"C:\\game\\xblades.exe\"");RET(p);}FN(GetModuleFileNameA){const char*s="C:\\game\\xblades.exe";strncpy(STR(ARG(1)),s,ARG(2));RET(strlen(s));}
FN(GetModuleFileNameW){const char*s="C:\\game\\xblades.exe";u32 o=ARG(1),i;for(i=0;s[i]&&i+1<ARG(2);i++)M16(o+2*i)=s[i];M16(o+2*i)=0;RET(i);}
FN(GetStartupInfoA){memset(STR(ARG(0)),0,68);M32(ARG(0))=68;RET(0);}FN(GetEnvironmentStrings){static u32 p;if(!p){p=g_alloc(16);strcpy(STR(p),"A=B");}RET(p);}FN(GetEnvironmentStringsW){static u32 p;if(!p){p=g_alloc(16);M16(p)='A';M16(p+2)='=';M16(p+4)='B';}RET(p);}
FN(one){RET(1);}FN(zero){RET(0);}FN(MessageBoxW){char a[900],b[200]="";u32 t=ARG(1),q=ARG(2);int i=0;for(;t&&i<899&&M16(t+2*i);i++)a[i]=M16(t+2*i);a[i]=0;for(i=0;q&&i<199&&M16(q+2*i);i++)b[i]=M16(q+2*i);b[i]=0;int ign=(ARG(3)&15)==2;lg("%s [%s] %s",ign?"ASSERT IGNORED":"MESSAGEBOXW",b,a);RET(ign?5:1);}FN(GetCurrentProcess){RET(~0u);}FN(GetCurrentThread){RET(~1u);}FN(GetCurrentProcessId){RET(0x44);}FN(GetCurrentThreadId){RET(M32(c->fs+0x24));}
void rt_lasterr(u32 e){lasterr=e;}FN(GetLastError){RET(lasterr);}FN(SetLastError){lasterr=ARG(0);}FN(GetModuleHandleA){u32 a=ARG(0);if(a&&0)lg("module %s",STR(a));RET(!a?0x400000:!strcasecmp(STR(a),"kernel32.dll")||!strcasecmp(STR(a),"KERNEL32")?0x7c800000:0);}
FN(GetProcAddress){u32 a=ARG(1);const char*s=a>>16?STR(a):"#";u32 r=a>>16?rt_hostaddr(s):0;if(!r)lg("  GetProcAddress %s: none",s);RET(r);}FN(LoadLibraryA){lg("  LoadLibrary %s",STR(ARG(0)));RET(!strncasecmp(STR(ARG(0)),"kernel32",8)?0x7c800000:!strncasecmp(STR(ARG(0)),"user32",6)?0x7e400000:0);}
extern void plat_clean_exit(void);extern int g_frame;FN(ExitProcess){if(g_frame>60)plat_clean_exit();lg("ExitProcess %d",ARG(0));if(ARG(0))rt_where(c);_exit(ARG(0));}FN(TerminateProcess){lg("TerminateProcess %d",ARG(1));_exit(ARG(1));}
FN(OutputDebugStringA){lg("DBG %s",STR(ARG(0)));RET(0);}FN(RaiseException){lg("RaiseException %08x n=%d args %08x %08x %08x",ARG(0),ARG(2),ARG(3)?M32(ARG(3)):0,ARG(3)?M32(ARG(3)+4):0,ARG(3)?M32(ARG(3)+8):0);rt_trap(c,0,"exception");}
FN(InterlockedIncrement){RET(__atomic_add_fetch((u32*)P(ARG(0)),1,5));}FN(InterlockedDecrement){RET(__atomic_sub_fetch((u32*)P(ARG(0)),1,5));}
// --- TLS and locks
static u32 ntls;FN(TlsAlloc){RET(__atomic_fetch_add(&ntls,1,5));}FN(TlsGetValue){lasterr=0;RET(M32(c->fs+0xe10+4*(ARG(0)&63)));}FN(TlsSetValue){M32(c->fs+0xe10+4*(ARG(0)&63))=ARG(1);RET(1);}
static pthread_mutex_t*cs(u32 a){pthread_mutex_t*m;pthread_mutex_lock(&hm);u32 k=M32(a);static pthread_mutex_t*tab;static int n;if(!tab)tab=calloc(65536,sizeof*tab);if(k<0xc5000000u||k>=0xc5010000u){k=0xc5000000u+n++;if(n>65535){lg("too many locks");_exit(9);}pthread_mutexattr_t t;pthread_mutexattr_init(&t);pthread_mutexattr_settype(&t,PTHREAD_MUTEX_RECURSIVE);pthread_mutex_init(&tab[k-0xc5000000u],&t);M32(a)=k;}m=&tab[k-0xc5000000u];pthread_mutex_unlock(&hm);return m;}
FN(InitializeCriticalSection){memset(STR(ARG(0)),0,24);cs(ARG(0));RET(0);}FN(InitCS2){memset(STR(ARG(0)),0,24);cs(ARG(0));RET(1);}FN(EnterCriticalSection){pthread_mutex_lock(cs(ARG(0)));RET(0);}FN(LeaveCriticalSection){pthread_mutex_unlock(cs(ARG(0)));RET(0);}FN(TryEnterCriticalSection){RET(!pthread_mutex_trylock(cs(ARG(0))));}
// --- APC queue for overlapped reads
typedef struct{u32 fn,e,n,o;}Apc;static __thread Apc q[64];static __thread int nq;
static int apcs(C*c){int k=nq;for(int i=0;i<k;i++)rt_call(c,q[i].fn,3,q[i].e,q[i].n,q[i].o);nq=0;return k;}
static void slp(u32 ms){if(ms==0)sched_yield();else usleep(ms*1000);}
FN(Sleep){slp(ARG(0));RET(0);}FN(SleepEx){if(ARG(1)&&apcs(c)){RET(0xc0);return;}slp(ARG(0));RET(0);}
// --- events and threads
FN(CreateEventA){u32 h=nhd(HEVENT);H(h)->manual=ARG(1);H(h)->sig=ARG(2);RET(h);}static void sg(HD*h){pthread_mutex_lock(&h->m);h->sig=1;pthread_cond_broadcast(&h->cv);pthread_mutex_unlock(&h->m);}FN(SetEvent){HD*h=H(ARG(0));if(h)sg(h);RET(h!=0);}FN(ResetEvent){HD*h=H(ARG(0));if(h)h->sig=0;RET(1);}
static u32 waitfor(u32 x,u32 ms){HD*h=H(x);if(!h)return ~0u;if(h->t==HMUTEX)return 0;struct timespec t;clock_gettime(CLOCK_REALTIME,&t);u64 ns=t.tv_nsec+(u64)(ms%1000)*1000000;t.tv_sec+=ms/1000+ns/1000000000;t.tv_nsec=ns%1000000000;u32 r=0;pthread_mutex_lock(&h->m);while(!h->sig)if(ms==~0u)pthread_cond_wait(&h->cv,&h->m);else if(pthread_cond_timedwait(&h->cv,&h->m,&t)){r=h->sig?0:258;break;}if(!r&&h->t==HEVENT&&!h->manual)h->sig=0;pthread_mutex_unlock(&h->m);return r;}
FN(WaitForSingleObject){RET(waitfor(ARG(0),ARG(1)));}FN(WaitForSingleObjectEx){if(ARG(2)&&apcs(c)){RET(0xc0);return;}RET(waitfor(ARG(0),ARG(1)));}
static __thread HD*me;static void*tmain(void*p){HD*h=p;me=h;tc=rt_new_cpu(0);
#ifdef __ANDROID__
if(h->fn>=0x1000000&&h->fn<0x2100000)setpriority(PRIO_PROCESS,0,-16);
#endif
pthread_mutex_lock(&h->m);while(!h->manual)pthread_cond_wait(&h->cv,&h->m);pthread_mutex_unlock(&h->m);rt_call(tc,h->fn,1,h->arg);sg(h);return 0;}
FN(CreateThread){u32 h=nhd(HTHREAD);HD*d=H(h);d->fn=ARG(2);d->arg=ARG(3);d->manual=!(ARG(4)&4);lg("CreateThread fn %08x arg %08x",d->fn,d->arg);pthread_attr_t a;pthread_attr_init(&a);pthread_attr_setstacksize(&a,16<<20);pthread_create(&d->th,&a,tmain,d);if(ARG(5))M32(ARG(5))=h;RET(h);}
FN(ResumeThread){HD*d=H(ARG(0));if(d){pthread_mutex_lock(&d->m);d->manual=1;pthread_cond_broadcast(&d->cv);pthread_mutex_unlock(&d->m);}RET(1);}FN(ExitThread){if(me)sg(me);pthread_exit(0);}
FN(CreateMutexA){lasterr=0;RET(nhd(HMUTEX));}FN(OpenMutexA){lasterr=2;RET(0);}
FN(CloseHandle){HD*h=H(ARG(0));if(h&&h->t==HFILE_){fclose(h->f);h->t=0;}else if(h&&h->t!=HTHREAD)h->t=0;RET(h!=0);}
// --- files
static void w2a(u32 w,char*o,int n){int i=0;for(;i<n-1&&M16(w+2*i);i++)o[i]=M16(w+2*i);o[i]=0;}
FN(CreateFileA){if(!ARG(0)){lasterr=2;RET(~0u);return;}char p[900];hostpath(STR(ARG(0)),p,0);u32 acc=ARG(1),disp=ARG(4);int wr=(acc&0x40000000)!=0;if(wr)ownpath(STR(ARG(0)),p);else novid(p);struct stat st;int ex=!stat(p,&st);const char*m=!wr?"rb":(disp==2||(disp==1&&!ex)||(disp==4&&!ex)||disp==5)?"w+b":"r+b";FILE*f=(ex&&S_ISDIR(st.st_mode))||(!ex&&(disp==3||!wr))?0:fopen(p,m);if(f){void vid_opened(const char*);vid_opened(p);}lg("open %s %s",STR(ARG(0)),f?"ok":"MISSING");if(!f){lasterr=2;RET(~0u);return;}u32 h=nhd(HFILE_);H(h)->f=f;lasterr=0;RET(h);}
void w_CreateFileW(C*c){u32 p=g_alloc(1024),o=ARG(0);if(!o){RET(~0u);return;}w2a(o,STR(p),1000);M32(c->r[4]+4)=p;w_CreateFileA(c);M32(c->r[4]+4)=o;g_free(p);}
FN(ReadFile){HD*h=H(ARG(0));u32 o=ARG(4);if(!h||!h->f){RET(0);return;}if(o)fseeko(h->f,M32(o+8),0);u32 n=fread(STR(ARG(1)),1,ARG(2),h->f);if(ARG(3))M32(ARG(3))=n;RET(1);}
FN(ReadFileEx){HD*h=H(ARG(0));u32 o=ARG(3);if(!h||!h->f){RET(0);return;}fseeko(h->f,M32(o+8),0);u32 n=fread(STR(ARG(1)),1,ARG(2),h->f);M32(o)=0;M32(o+4)=n;if(nq<64)q[nq++]=(Apc){ARG(4),n||!ARG(2)?0:38,n,o};RET(1);}
FN(WriteFile){u32 x=ARG(0),n=ARG(2);if(x==0xb||x==0xc){fwrite(STR(ARG(1)),1,n,stdout);if(ARG(3))M32(ARG(3))=n;RET(1);return;}HD*h=H(x);if(!h||!h->f){RET(0);return;}n=fwrite(STR(ARG(1)),1,n,h->f);if(ARG(3))M32(ARG(3))=n;RET(1);}
FN(SetFilePointer){HD*h=H(ARG(0));if(!h||!h->f){RET(~0u);return;}fseeko(h->f,(s32)ARG(1),ARG(3));RET(ftello(h->f));}FN(GetFileSize){HD*h=H(ARG(0));if(!h||!h->f){RET(~0u);return;}struct stat s;fflush(h->f);fstat(fileno(h->f),&s);if(ARG(1))M32(ARG(1))=0;RET(s.st_size);}
FN(FlushFileBuffers){HD*h=H(ARG(0));if(h&&h->f)fflush(h->f);RET(1);}FN(SetEndOfFile){HD*h=H(ARG(0));if(h&&h->f){fflush(h->f);if(ftruncate(fileno(h->f),ftello(h->f))){}}RET(1);}
FN(GetFileType){u32 x=ARG(0);RET(x==0xb||x==0xc||x==0xa?2:H(x)?1:0);}FN(GetStdHandle){RET(ARG(0)==-10u?0xa:ARG(0)==-11u?0xb:0xc);}
FN(GetFileAttributesA){if(!ARG(0)){lasterr=2;RET(~0u);return;}char p[900];struct stat s;hostpath(STR(ARG(0)),p,0);if(stat(p,&s)){lasterr=2;RET(~0u);}else RET(S_ISDIR(s.st_mode)?16:128);}FN(CreateDirectoryA){char p[900];hostpath(STR(ARG(0)),p,1);RET(!mkdir(p,0755));}FN(DeleteFileA){char p[900];hostpath(STR(ARG(0)),p,1);RET(!unlink(p));}
FN(GetCurrentDirectoryA){if(ARG(0)>7)strcpy(STR(ARG(1)),"C:\\game");RET(7);}FN(GetDriveTypeA){RET(3);}FN(GetDiskFreeSpaceA){if(ARG(1))M32(ARG(1))=8;if(ARG(2))M32(ARG(2))=512;if(ARG(3))M32(ARG(3))=1<<20;if(ARG(4))M32(ARG(4))=1<<22;RET(1);}
FN(GetFullPathNameA){const char*s=STR(ARG(0));char b[900];if(isalpha(s[0])&&s[1]==':')snprintf(b,900,"%s",s);else{while(*s=='.'&&(s[1]=='\\'||s[1]=='/'))s+=2;snprintf(b,900,"C:\\game%s%s",*s?"\\":"",*s=='.'&&!s[1]?"":s);}for(char*k=b;*k;k++)if(*k=='/')*k='\\';u32 n=strlen(b);if(n<ARG(1)){strcpy(STR(ARG(2)),b);if(ARG(3)){char*l=strrchr(b,'\\');M32(ARG(3))=l?ARG(2)+(l+1-b):0;}}RET(n);}
static int fnext(HD*h,u32 o){struct dirent*e;while((e=readdir(h->d)))if(!fnmatch(h->pat,e->d_name,FNM_CASEFOLD)){char p[900];struct stat s;snprintf(p,900,"%s/%s",h->dir,e->d_name);if(stat(p,&s))continue;memset(STR(o),0,318);M32(o)=S_ISDIR(s.st_mode)?16:128;for(int i=0;i<3;i++)M64(o+4+8*i)=ft(s.st_mtime);M32(o+32)=s.st_size;strncpy(STR(o+44),e->d_name,259);return 1;}return 0;}
FN(FindFirstFileA){char b[600],p[900];strncpy(b,STR(ARG(0)),599);for(char*k=b;*k;k++)if(*k=='/')*k='\\';char*l=strrchr(b,'\\');u32 x=nhd(HFIND);HD*h=H(x);strncpy(h->pat,l?l+1:b,127);if(!strcmp(h->pat,"*.*"))strcpy(h->pat,"*");if(l)*l=0;else*b=0;hostpath(b,p,0);strncpy(h->dir,p,511);h->d=opendir(p);if(!h->d||!fnext(h,ARG(1))){if(h->d)closedir(h->d);h->t=0;lasterr=2;RET(~0u);return;}RET(x);}FN(FindNextFileA){HD*h=H(ARG(0));int r=h&&fnext(h,ARG(1));if(!r)lasterr=18;RET(r);}FN(FindClose){HD*h=H(ARG(0));if(h){closedir(h->d);h->t=0;}RET(1);}
// --- strings
FN(MultiByteToWideChar){u32 s=ARG(2);s32 n=ARG(3);u32 o=ARG(4),m=ARG(5);if(n<0)n=strlen(STR(s))+1;if(!m){RET(n);return;}if((u32)n>m){lasterr=122;RET(0);return;}if(ARG(0)==65001){u32 j=0;for(s32 i=0;i<n;){u32 ch=M8(s+i++);if(ch>=0xe0&&i+1<n){ch=(ch&15)<<12|(M8(s+i)&63)<<6|(M8(s+i+1)&63);i+=2;}else if(ch>=0xc0&&i<n)ch=(ch&31)<<6|(M8(s+i++)&63);M16(o+2*j++)=ch;}RET(j);return;}for(s32 i=n;i--;)M16(o+2*i)=M8(s+i);RET(n);}
FN(WideCharToMultiByte){u32 s=ARG(2);s32 n=ARG(3);u32 o=ARG(4),m=ARG(5);if(n<0){n=0;while(M16(s+2*n))n++;n++;}if(!m){RET(n);return;}if((u32)n>m){lasterr=122;RET(0);return;}for(s32 i=0;i<n;i++){u16 w=M16(s+2*i);M8(o+i)=w<256?w:'?';}if(ARG(7))M32(ARG(7))=0;RET(n);}
static u16 ct(u32 ch){if(ch>255)return 0;u16 r=0;if(ch>='A'&&ch<='Z')r|=0x101;if(ch>='a'&&ch<='z')r|=0x102;if(ch>='0'&&ch<='9')r|=4;if(ch==32||(ch>=9&&ch<=13))r|=8;if(ch<128&&ispunct(ch))r|=16;if(ch<32||ch==127)r|=32;if(ch==32||ch==9)r|=64;if(ch<128&&isxdigit(ch))r|=128;return r;}
FN(GetStringTypeW){u32 s=ARG(1);s32 n=ARG(2);if(n<0){n=0;while(M16(s+2*n))n++;n++;}for(s32 i=0;i<n;i++)M16(ARG(3)+2*i)=ct(M16(s+2*i));RET(1);}FN(GetStringTypeA){u32 s=ARG(2);s32 n=ARG(3);if(n<0)n=strlen(STR(s))+1;for(s32 i=0;i<n;i++)M16(ARG(4)+2*i)=ct(M8(s+i));RET(1);}
static u32 cm(u32 f,u32 ch){return f&0x100&&ch<128?tolower(ch):f&0x200&&ch<128?toupper(ch):ch;}
FN(LCMapStringW){u32 f=ARG(1),s=ARG(2);s32 n=ARG(3);if(n<0){n=0;while(M16(s+2*n))n++;n++;}if(ARG(5)){for(s32 i=0;i<n;i++)M16(ARG(4)+2*i)=cm(f,M16(s+2*i));}RET(n);}FN(LCMapStringA){u32 f=ARG(1),s=ARG(2);s32 n=ARG(3);if(n<0)n=strlen(STR(s))+1;if(ARG(5))for(s32 i=0;i<n;i++)M8(ARG(4)+i)=cm(f,M8(s+i));RET(n);}
FN(CompareStringA){int a=ARG(3),b=ARG(5);if(a<0)a=strlen(STR(ARG(2)));if(b<0)b=strlen(STR(ARG(4)));int r=ARG(1)&1?strncasecmp(STR(ARG(2)),STR(ARG(4)),a<b?a:b):memcmp(STR(ARG(2)),STR(ARG(4)),a<b?a:b);if(!r)r=a-b;RET(r<0?1:r>0?3:2);}
FN(GetACP){RET(1252);}FN(GetCPInfo){u32 o=ARG(1);memset(STR(o),0,18);M32(o)=1;M8(o+4)='?';RET(1);}FN(lstrlenA){RET(strlen(STR(ARG(0))));}FN(GetUserDefaultUILanguage){RET(0x409);}FN(GetLocaleInfoA){if(ARG(3))strcpy(STR(ARG(2)),"1252");RET(5);}
FN(CharUpperA){u32 a=ARG(0);if(a>>16){for(char*s=STR(a);*s;s++)*s=toupper(*s);RET(a);}else RET(toupper(a));}FN(CharLowerA){u32 a=ARG(0);if(a>>16){for(char*s=STR(a);*s;s++)*s=tolower(*s);RET(a);}else RET(tolower(a));}
FN(SHGetFolderPathA){strcpy(STR(ARG(4)),"C:\\game\\userdata");RET(0);}FN(reg){RET(2);}FN(FormatMessageA){RET(0);}
// --- window
static u32 wndproc;FN(RegisterClassW){wndproc=M32(ARG(0)+4);lg("RegisterClass wndproc %08x",wndproc);RET(0xc001);}FN(CreateWindowExW){lg("CreateWindow %dx%d style %08x",ARG(6),ARG(7),ARG(3));RET(0x9001);}FN(DefWindowProcW){RET(0);}
FN(GetSystemMetrics){u32 i=ARG(0);RET(i==0?g_w:i==1?g_h:0);}FN(rect){u32 o=ARG(1);M32(o)=M32(o+4)=0;M32(o+8)=g_w;M32(o+12)=g_h;RET(1);}FN(pt){M32(ARG(0))=640;M32(ARG(0)+4)=360;RET(1);}FN(MessageBoxA){lg("MESSAGEBOX [%s] %s",ARG(2)?STR(ARG(2)):"",ARG(1)?STR(ARG(1)):"");RET(1);}FN(h1){RET(0x9100);}
extern void w_Direct3DCreate9(C*c);
FN(fmod0){RET(0);}FN(fmod_fail){lg("FMOD event system requested");RET(32);}FN(fmodst){if(ARG(0))M32(ARG(0))=0;if(ARG(1))M32(ARG(1))=0;RET(0);}

// --- controller: real pads, touch and the test script all feed this one state
struct Pad g_pad;extern int g_frame;extern void pad_poll(void);
static void script(void){static char*s;static int init;if(!init){init=1;s=getenv("XB_PAD");}if(!s)return;memset(&g_pad,0,sizeof g_pad);for(char*p=s;*p;){int f=strtol(p,&p,10),d=4;if(*p=='+')d=strtol(p+1,&p,10);char k[16]={0};int n=0;if(*p==':')p++;while(*p&&*p!=','&&n<15)k[n++]=*p++;if(*p==',')p++;if(g_frame<f||g_frame>=f+d)continue;
 static const struct{const char*n;int b;}t[]={{"up",1},{"down",2},{"left",4},{"right",8},{"start",16},{"back",32},{"ls",64},{"rs",128},{"lb",256},{"rb",512},{"a",0x1000},{"b",0x2000},{"x",0x4000},{"y",0x8000}};for(int i=0;i<14;i++)if(!strcmp(k,t[i].n))g_pad.b|=t[i].b;if(!strcmp(k,"fwd"))g_pad.ly=32000;if(!strcmp(k,"bwd"))g_pad.ly=-32000;if(!strcmp(k,"lt"))g_pad.lt=255;if(!strcmp(k,"rt"))g_pad.rt=255;if(!strcmp(k,"turn"))g_pad.rx=20000;}}
FN(XGetState){u32 o=ARG(1);if(ARG(0)){RET(1167);return;}pad_poll();script();static u32 pk;static struct Pad last;if(memcmp(&last,&g_pad,sizeof last)){last=g_pad;pk++;}M32(o)=pk;memcpy(STR(o+4),&g_pad,12);RET(0);}FN(XSetState){RET(ARG(0)?1167:0);}FN(hfail){RET(0x80004005);}
static void w2a_(u32 w,char*o,int n){int i=0;for(;i<n-1&&M16(w+2*i);i++)o[i]=M16(w+2*i);o[i]=0;}
FN(GetFullPathNameW){char s0[900],b[900];w2a(ARG(0),s0,900);const char*s=s0;if(isalpha(s[0])&&s[1]==':')snprintf(b,900,"%s",s);else{while(*s=='.'&&(s[1]=='\\'||s[1]=='/'))s+=2;snprintf(b,900,"C:\\game%s%.800s",*s?"\\":"",*s=='.'&&!s[1]?"":s);}u32 n=strlen(b);for(u32 i=0;i<n;i++)if(b[i]=='/')b[i]='\\';if(n<ARG(1)){for(u32 i=0;i<=n;i++)M16(ARG(2)+2*i)=b[i];if(ARG(3)){char*l=strrchr(b,'\\');M32(ARG(3))=l?ARG(2)+2*(l+1-b):0;}}RET(n);}
FN(LoadLibraryW){char b[300];w2a(ARG(0),b,300);lg("  LoadLibraryW %s",b);RET(!strncasecmp(b,"kernel32",8)?0x7c800000:!strncasecmp(b,"user32",6)?0x7e400000:0);}
FN(CompareStringW){u32 a=ARG(2),b=ARG(4);s32 n=ARG(3),m=ARG(5);int r=0;for(s32 i=0;;i++){int x=(n<0||i<n)?M16(a+2*i):0,y=(m<0||i<m)?M16(b+2*i):0;if(ARG(1)&1){x=x<128?tolower(x):x;y=y<128?tolower(y):y;}if(x!=y){r=x-y;break;}if(!x)break;}RET(r<0?1:r>0?3:2);}
FN(same){RET(ARG(0));}
FN(GetProcessAffinityMask){M32(ARG(1))=M32(ARG(2))=1;RET(1);}
FN(SysAllocString){u32 a=ARG(0),n=0;while(M16(a+2*n))n++;u32 p=g_alloc(2*n+6);M32(p)=2*n;memcpy(STR(p+4),STR(a),2*n+2);RET(p+4);}FN(SysFreeString){if(ARG(0))g_free(ARG(0)-4);RET(0);}
FN(GetKeyNameTextW){u32 k=ARG(0)>>16&0x1ff;char b[16];snprintf(b,16,"Key %d",k);u32 i=0;for(;b[i]&&i+1<ARG(2);i++)M16(ARG(1)+2*i)=b[i];M16(ARG(1)+2*i)=0;RET(i);}
#define E(n,a) {#n,a,w_##n}
const Host g_win32[]={E(GetProcessHeap,0),E(HeapCreate,3),E(HeapDestroy,1),E(HeapAlloc,3),E(HeapFree,3),E(VirtualAlloc,4),E(VirtualFree,3),E(VirtualQuery,3),E(GlobalAlloc,2),E(GlobalLock,1),E(GlobalUnlock,1),E(LocalFree,1),E(GlobalMemoryStatus,1),
E(GetTickCount,0),E(QueryPerformanceCounter,1),E(QueryPerformanceFrequency,1),E(GetSystemTimeAsFileTime,1),E(GetLocalTime,1),E(FileTimeToLocalFileTime,2),E(FileTimeToSystemTime,2),E(GetTimeZoneInformation,1),E(GetSystemInfo,1),E(GetVersionExA,1),E(GetCommandLineA,0),E(GetModuleFileNameA,3),E(GetModuleFileNameW,3),E(GetStartupInfoA,1),E(GetEnvironmentStrings,0),E(GetEnvironmentStringsW,0),
{"FreeEnvironmentStringsA",1,w_one},{"FreeEnvironmentStringsW",1,w_one},{"SetHandleCount",1,w_one},{"IsDebuggerPresent",0,w_zero},{"MessageBoxW",4,w_MessageBoxW},E(GetFullPathNameW,4),E(LoadLibraryW,1),E(CompareStringW,6),E(GetProcessAffinityMask,3),{"OLEAUT32.dll#2",1,w_SysAllocString},{"OLEAUT32.dll#6",1,w_SysFreeString},{"EncodePointer",1,w_same},{"DecodePointer",1,w_same},E(GetKeyNameTextW,3),{"WriteConsoleA",5,w_one},{"WriteConsoleW",5,w_one},{"CreateProcessA",10,w_zero},{"BeginPaint",2,w_one},{"EndPaint",2,w_one},{"OpenClipboard",1,w_zero},{"CloseClipboard",0,w_one},{"EmptyClipboard",0,w_one},{"SetClipboardData",2,w_zero},{"GetClipboardData",1,w_zero},{"GetMessageA",4,w_zero},{"SetCapture",1,w_zero},{"ReleaseCapture",0,w_one},{"GetRawInputData",5,w_zero},{"CoSetProxyBlanket",8,w_zero},{"SetUnhandledExceptionFilter",1,w_zero},{"UnhandledExceptionFilter",1,w_one},{"SetProcessAffinityMask",2,w_one},{"SetThreadAffinityMask",2,w_one},{"SetPriorityClass",2,w_one},{"SetEnvironmentVariableA",2,w_one},{"SetStdHandle",2,w_one},{"GetConsoleMode",2,w_zero},{"GetConsoleCP",0,w_zero},{"GetConsoleOutputCP",0,w_zero},{"IsProcessorFeaturePresent",1,w_one},
E(GetCurrentProcess,0),E(GetCurrentThread,0),E(GetCurrentProcessId,0),E(GetCurrentThreadId,0),E(GetLastError,0),E(SetLastError,1),E(GetModuleHandleA,1),E(GetProcAddress,2),E(LoadLibraryA,1),E(ExitProcess,1),E(TerminateProcess,2),E(OutputDebugStringA,1),E(RaiseException,4),E(InterlockedIncrement,1),E(InterlockedDecrement,1),
E(TlsAlloc,0),E(TlsGetValue,1),E(TlsSetValue,2),{"TlsFree",1,w_one},E(InitializeCriticalSection,1),{"InitializeCriticalSectionAndSpinCount",2,w_InitCS2},{"DeleteCriticalSection",1,w_zero},E(EnterCriticalSection,1),E(LeaveCriticalSection,1),E(TryEnterCriticalSection,1),
E(Sleep,1),E(SleepEx,2),E(CreateEventA,4),E(SetEvent,1),E(ResetEvent,1),E(WaitForSingleObject,2),E(WaitForSingleObjectEx,3),E(CreateThread,6),E(ResumeThread,1),E(ExitThread,1),E(CreateMutexA,3),E(OpenMutexA,3),E(CloseHandle,1),
E(CreateFileA,7),E(ReadFile,5),E(ReadFileEx,5),E(WriteFile,5),E(SetFilePointer,4),E(GetFileSize,2),E(FlushFileBuffers,1),E(SetEndOfFile,1),E(GetFileType,1),E(GetStdHandle,1),E(GetFileAttributesA,1),E(CreateDirectoryA,2),E(DeleteFileA,1),E(GetCurrentDirectoryA,2),E(GetDriveTypeA,1),E(GetDiskFreeSpaceA,5),E(GetFullPathNameA,4),E(FindFirstFileA,2),E(FindNextFileA,2),E(FindClose,1),
E(MultiByteToWideChar,6),E(WideCharToMultiByte,8),E(GetStringTypeW,4),E(GetStringTypeA,5),E(LCMapStringW,6),E(LCMapStringA,6),E(CompareStringA,6),E(GetACP,0),{"GetOEMCP",0,w_GetACP},E(GetCPInfo,2),E(lstrlenA,1),E(GetUserDefaultUILanguage,0),E(GetLocaleInfoA,4),E(CharUpperA,1),E(CharLowerA,1),E(SHGetFolderPathA,5),{"RegOpenKeyExA",5,w_reg},{"RegQueryValueExA",6,w_reg},{"RegCreateKeyExA",9,w_reg},{"RegSetValueExA",6,w_reg},{"RegCloseKey",1,w_zero},E(FormatMessageA,7),
E(RegisterClassW,1),E(CreateWindowExW,12),E(DefWindowProcW,4),E(GetSystemMetrics,1),{"GetClientRect",2,w_rect},{"GetWindowRect",2,w_rect},{"GetCursorPos",1,w_pt},E(MessageBoxA,4),{"LoadIconA",2,w_h1},{"LoadCursorA",2,w_h1},{"GetStockObject",1,w_h1},{"AdjustWindowRectEx",4,w_one},{"SystemParametersInfoA",4,w_one},{"UpdateWindow",1,w_one},{"ShowWindow",2,w_one},{"SetFocus",1,w_one},{"SetWindowTextW",2,w_one},{"DestroyWindow",1,w_one},{"PeekMessageA",5,w_zero},{"DispatchMessageA",1,w_zero},{"TranslateMessage",1,w_zero},{"SetCursor",1,w_zero},{"ClipCursor",1,w_one},{"SetCursorPos",2,w_one},{"RegisterRawInputDevices",3,w_one},{"GetRegisteredRawInputDevices",3,w_zero},{"RegisterDeviceNotificationA",3,w_h1},{"ClientToScreen",2,w_one},{"ScreenToClient",2,w_one},
E(Direct3DCreate9,1),{"DirectInput8Create",5,w_hfail},{"CoInitialize",1,w_zero},{"CoUninitialize",0,w_zero},{"CoCreateInstance",5,w_hfail},{"XINPUT1_3.dll#2",2,w_XGetState},{"XINPUT1_3.dll#3",2,w_XSetState},
{"FMOD_Memory_Initialize",5,w_fmod0},{"FMOD_Memory_GetStats",2,w_fmodst},{"_FMOD_EventSystem_Create@4",1,w_fmod_fail},
{"SymInitialize",3,w_zero},{"SymSetOptions",1,w_zero},{"SymLoadModule",6,w_zero},{"CreateToolhelp32Snapshot",2,w_zero},{"Module32First",2,w_zero},{"Module32Next",2,w_zero},{"StackWalk",9,w_zero},{"SymGetLineFromAddr",4,w_zero},{"SymGetSymFromAddr",4,w_zero},{"SymGetModuleInfo",3,w_zero},{"SymGetModuleBase",2,w_zero},{"SymFunctionTableAccess",2,w_zero},{"SymUnDName",3,w_zero},{"UnDecorateSymbolName",4,w_zero}};
const int g_nwin32=sizeof g_win32/sizeof*g_win32;
