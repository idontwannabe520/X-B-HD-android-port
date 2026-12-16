// In-game differential test: a live call is run by the recompiled code and by Unicorn on identical (forked) memory, then compared.
#define _GNU_SOURCE
#include "rt.h"
#include <unicorn/unicorn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
int fh_on;extern const struct{u32 a;F f;}g_funcs[];extern const int g_nfuncs;static u8*cnt;static int maxc=2;
typedef struct{int st;u32 r[8];X x[8];double st0;int fpn;int nw;struct{u32 a,n;}w[20000];u8 d[160000];int nd;u32 pc;}Res;
static Res*R0;static uc_engine*uc;
static void onw(uc_engine*u,uc_mem_type t,uint64_t a,int n,int64_t v,void*p){(void)u;(void)t;(void)v;(void)p;if(R0->nw<20000){R0->w[R0->nw].a=a;R0->w[R0->nw++].n=n;}else{R0->st=5;uc_emu_stop(u);}}
static F find(u32 a){int l=0,h=g_nfuncs-1;while(l<=h){int m=(l+h)/2;if(g_funcs[m].a==a)return g_funcs[m].f;if(g_funcs[m].a<a)l=m+1;else h=m-1;}return 0;}
static double f80(const u8*b){u64 m;u16 e;memcpy(&m,b,8);memcpy(&e,b+8,2);int x=e&0x7fff;double r=!m?0:x==0x7fff?(m<<1?NAN:INFINITY):ldexp((double)m,x-16383-63);return e>>15?-r:r;}
static void emu(C*c,u32 a){R0->st=1;if(uc_open(UC_ARCH_X86,UC_MODE_32,&uc))_exit(0);
 uc_mem_map_ptr(uc,0x400000,0x700000,UC_PROT_ALL,(void*)P(0x400000));uc_mem_map_ptr(uc,0x08000000,0x6600000,UC_PROT_READ|UC_PROT_WRITE,(void*)P(0x08000000));uc_mem_map_ptr(uc,0x10000000,0x40000000,UC_PROT_READ|UC_PROT_WRITE,(void*)P(0x10000000));uc_mem_map_ptr(uc,0x60000000,0x40000000,UC_PROT_READ|UC_PROT_WRITE,(void*)P(0x60000000));uc_mem_map_ptr(uc,0,0x1000,UC_PROT_READ|UC_PROT_WRITE,(void*)P(c->fs&~0xfffu));
 static const int rr[8]={UC_X86_REG_EAX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ESP,UC_X86_REG_EBP,UC_X86_REG_ESI,UC_X86_REG_EDI};for(int i=0;i<8;i++){uc_reg_write(uc,rr[i],&c->r[i]);uc_reg_write(uc,UC_X86_REG_XMM0+i,&c->x[i]);}u32 cr4=0x600;uc_reg_write(uc,UC_X86_REG_CR4,&cr4);u16 cw=c->fcw;uc_reg_write(uc,UC_X86_REG_FPCW,&cw);u32 mx=c->mxcsr?c->mxcsr:0x1f80;uc_reg_write(uc,UC_X86_REG_MXCSR,&mx);
 uc_hook h;uc_hook_add(uc,&h,UC_HOOK_MEM_WRITE,onw,0,1,0);u32 ret=M32(c->r[4]);uc_err e=uc_emu_start(uc,a,ret,0,4000000);if(R0->st==5)_exit(0);u32 pc;uc_reg_read(uc,UC_X86_REG_EIP,&pc);R0->pc=pc;if(e||pc!=ret){R0->st=2;_exit(0);}
 for(int i=0;i<8;i++){uc_reg_read(uc,rr[i],&R0->r[i]);uc_reg_read(uc,UC_X86_REG_XMM0+i,&R0->x[i]);}u16 sw;uc_reg_read(uc,UC_X86_REG_FPSW,&sw);R0->fpn=(8-(sw>>11&7))&7;u8 b[16]={0};uc_reg_read(uc,UC_X86_REG_ST0,b);R0->st0=f80(b);
 for(int i=0;i<R0->nw;i++){u32 n=R0->w[i].n;if(R0->nd+n>160000){R0->nw=i;break;}if(R0->w[i].a>=0x1000)memcpy(R0->d+R0->nd,(void*)P(R0->w[i].a),n);R0->nd+=n;}R0->st=3;_exit(0);}
static int fclose2(const void*a,const void*b,int n){if(!memcmp(a,b,n))return 1;if(n==4||n==16||n==8&&0){for(int i=0;i<n/4;i++){float x,y;memcpy(&x,(u8*)a+4*i,4);memcpy(&y,(u8*)b+4*i,4);if(!memcmp(&x,&y,4))continue;if(isnan(x)&&isnan(y))continue;if(!(fabsf(x-y)<=1e-3f*(fabsf(x)+fabsf(y))+1e-5f))return 0;u32 u;memcpy(&u,&x,4);if((u&0x7fffffff)<0x00800000&&u>>31==0&&u)return 0;}return 1;}if(n==8){double x,y;memcpy(&x,a,8);memcpy(&y,b,8);return fabs(x-y)<=1e-6*(fabs(x)+fabs(y))+1e-9;}return 0;}
static void cmp(C*c,u32 a){C o=*c;F f=find(a);u32 sp=c->r[4];alarm(10);f(c);char b[400];int l=0,bad=0;for(int i=3;i<8;i++)if(c->r[i]!=R0->r[i]){l+=sprintf(b+l," r%d %08x!=%08x",i,c->r[i],R0->r[i]);bad++;}
 if(R0->fpn==1){double x=c->st[c->top],y=R0->st0;if(!(fabs(x-y)<=1e-4*(fabs(x)+fabs(y))+1e-7)&&!(isnan(x)&&isnan(y))){l+=sprintf(b+l," st0 %g!=%g",x,y);bad++;}}
 int nd=0;for(int i=0;i<R0->nw;i++){u32 A=R0->w[i].a,n=R0->w[i].n;if(A>=sp-0x20000&&A<sp){nd+=n;continue;}if(A<0x1000){nd+=n;continue;}if(!fclose2((void*)P(A),R0->d+nd,n)){if(bad<5){u32 x=0,y=0;memcpy(&x,(void*)P(A),n<4?n:4);memcpy(&y,R0->d+nd,n<4?n:4);float fx,fy;memcpy(&fx,&x,4);memcpy(&fy,&y,4);l+=sprintf(b+l," [%08x/%d] %08x(%g)!=%08x(%g)",A,n,x,fx,y,fy);}bad++;}nd+=n;}
 int eax=c->r[0]!=R0->r[0]&&!fclose2(&c->r[0],&R0->r[0],4);if(bad)lg("FHBAD %08x frame n=%d%s",a,bad,b);else lg("FHOK %08x%s",a,eax?" eax?":"");(void)o;}
static int busy;
void fh(C*c,u32 a){if(!fh_on||a>=0x800000||c!=tc||__atomic_exchange_n(&busy,1,5))return;static C*main;if(!main)main=c;if(c!=main){busy=0;return;}u32 k=a-0x400000;if(!cnt)cnt=calloc(0x400000,1);if(cnt[k]>=maxc||(cnt[k]&&rand()%50)){busy=0;return;}cnt[k]++;static int nt;if(getenv("XB_FHN")&&nt>=atoi(getenv("XB_FHN"))){busy=0;return;}nt++;
 if(!R0)R0=mmap(0,sizeof(Res),PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);R0->st=0;R0->nw=R0->nd=0;pid_t p=fork();if(!p){fh_on=0;signal(SIGSEGV,SIG_DFL);signal(SIGALRM,SIG_DFL);pid_t q=fork();if(!q){alarm(10);emu(c,a);_exit(0);}int s;waitpid(q,&s,0);if(R0->st==3)cmp(c,a);else lg("FHSKIP %08x st %d pc %08x sig %d",a,R0->st,R0->pc,WIFSIGNALED(s)?WTERMSIG(s):0);_exit(0);}
 int s;waitpid(p,&s,0);if(WIFSIGNALED(s))lg("FHCRASH %08x sig %d",a,WTERMSIG(s));busy=0;}
