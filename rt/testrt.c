#include "../rt/cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <signal.h>
extern const struct{u32 a;F f;}g_funcs[];extern const int g_nfuncs;extern const u32 g_text0,g_text1;
static u32*idx;static jmp_buf jb;static char why[128];static void*alt;
void rt_trap(C*c,u32 a,const char*w){snprintf(why,128,"trap %x %s",a,w);longjmp(jb,1);}
void rt_icall(C*c,u32 t,u32 from){if(t>=g_text0&&t<g_text1&&idx[t-g_text0]){g_funcs[idx[t-g_text0]-1].f(c);return;}snprintf(why,128,"icall %x from %x",t,from);longjmp(jb,2);}
void rt_retcheck(C*c,u32 w,u32 at){snprintf(why,128,"retcheck want %x got %x at %x",w,c->ret,at);longjmp(jb,3);}
void rt_cpuid(C*c){rt_trap(c,0,"cpuid");}u64 rt_tsc(void){return 0;}
static void h(int s){snprintf(why,128,"signal %d",s);siglongjmp(jb,4);}
void t_init(void){idx=calloc(g_text1-g_text0,4);for(int i=0;i<g_nfuncs;i++)idx[g_funcs[i].a-g_text0]=i+1;stack_t ss={.ss_sp=malloc(65536),.ss_size=65536};sigaltstack(&ss,0);struct sigaction sa={.sa_handler=h,.sa_flags=SA_ONSTACK|SA_NODEFER};sigaction(SIGSEGV,&sa,0);sigaction(SIGBUS,&sa,0);sigaction(SIGFPE,&sa,0);sigaction(SIGALRM,&sa,0);}
const char*t_run(C*c,u32 a){int r=sigsetjmp(jb,1);if(r)return why;g_funcs[idx[a-g_text0]-1].f(c);return 0;}
int t_sz(void){return sizeof(C);}
