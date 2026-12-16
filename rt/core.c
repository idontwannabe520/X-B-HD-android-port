#define _GNU_SOURCE
// Loader, dispatch, memory, entry point.
#include "rt.h"
#include <sys/mman.h>
#include <stdarg.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <ucontext.h>
#include <strings.h>
#include <dlfcn.h>
extern const struct{u32 a;F f;}g_funcs[];extern const int g_nfuncs;extern const u32 g_text0,g_text1,g_entry;
#define HB 0x0f000000u
#define MAXH 2048
typedef struct{u32 a;F f;}FnE;
#define MODX(p) extern const struct{u32 a;F f;}p##g_funcs[];extern const int p##g_nfuncs;extern const u32 p##g_text0,p##g_text1,p##g_entry;
MODX(fx_) MODX(fe_)
// converted libraries that are loaded next to the game's exe
typedef struct{const char*file,*name;u32 base;const FnE*fn;const int*n;const u32*t0,*t1,*en;u32*idx;u32 exp;}Mod;
static Mod mods[]={{"fmodex.dll","fmodex.dll",0x01000000,(const FnE*)fx_g_funcs,&fx_g_nfuncs,&fx_g_text0,&fx_g_text1,&fx_g_entry},{"fmod_event.dll","fmod_event.dll",0x02000000,(const FnE*)fe_g_funcs,&fe_g_nfuncs,&fe_g_text0,&fe_g_text1,&fe_g_entry}};
#define NMOD 2
extern const Host g_snd[];extern const int g_nsnd;u32 rt_crtdata(const char*n);
extern const Host g_d3d[];extern const int g_nd3d;
static u32*idx;static Host ht[MAXH];static int nh;__thread C*tc;const char*g_root=".";int verbose;
int g_sound;static u32 trail[64];static int tp;
void lg(const char*f,...){va_list v;va_start(v,f);vfprintf(stderr,f,v);va_end(v);fputc('\n',stderr);}
static void where(C*c){lg("  eax %08x ecx %08x edx %08x ebx %08x esp %08x ebp %08x esi %08x edi %08x",c->r[0],c->r[1],c->r[2],c->r[3],c->r[4],c->r[5],c->r[6],c->r[7]);
 u32 n=0;for(u32 s=c->r[4];n<24&&s<c->r[4]+0x3000&&(s>>20)==(c->r[4]>>20);s+=4){u32 v=M32(s);if((v>g_text0+5&&v<g_text1||v>0x1001005&&v<0x108fbe0||v>0x2001005&&v<0x202378b)&&(M8(v-5)==0xe8||M8(v-2)==0xff||M8(v-3)==0xff||M8(v-6)==0xff)){lg("  ret %08x",v);n++;}}}
// test aid: XB_SCRIPT=file with "old<TAB>new" lines edits the game's script text in memory (same length, space padded)
void rt_scriptpatch(void){static int init;static char b[8192];if(!init){init=1;char*f=getenv("XB_SCRIPT");FILE*h=f?fopen(f,"rb"):0;if(h){b[fread(b,1,8191,h)]=0;fclose(h);}}for(char*l=b;*l;){char*e=strchr(l,'\n'),*t=strchr(l,'\t');if(!e||!t)break;if(*l!='#'){int n=t-l,m=e-t-1;for(int r=0;r<2;r++){u32 a=r?0x60000000u:0x10000000u,z=r?0x40000000u:0x40000000u;u32 top=r?a+0x8000000:a+0x8000000;for(char*p=(char*)P(a),*q=(char*)P(top);(p=memmem(p,q-p,l,n));p+=n){for(int i=0;i<n;i++)p[i]=i<m?t[1+i]:' ';lg("script patched at %08x",(u32)((u64)p-P(0)));*l='#';}}}l=e+1;}}
void rt_where(C*c){int n=0;for(u32 s=c->r[4];n<70&&(s>>20)==(c->r[4]>>20);s+=4){u32 v=M32(s);if(v>g_text0+5&&v<0x6e0000&&(M8(v-5)==0xe8||(M8(v-2)==0xff&&(M8(v-1)&0x38)==0x10)||(M8(v-3)==0xff&&(M8(v-2)&0x38)==0x10)||(M8(v-6)==0xff&&(M8(v-5)&0x38)==0x10))){fprintf(stderr," %x:%x",s&0xffff,v);n++;}}fputc(10,stderr);}
void rt_trap(C*c,u32 a,const char*w){lg("TRAP %08x %s",a,w);where(c);_exit(3);}
void rt_retcheck(C*c,u32 w,u32 at){lg("RETCHECK at %08x want %08x got %08x",at,w,c->ret);where(c);_exit(4);}
void rt_icall(C*c,u32 t,u32 from){
 if(t-g_text0<g_text1-g_text0){u32 i=idx[t-g_text0];if(i){g_funcs[i-1].f(c);return;}}
 else if(t>=HB&&t<HB+16*MAXH){Host*h=&ht[(t-HB)/16];if(verbose&1)lg("[%s] from %08x (%x,%x,%x)",h->name,from,ARG(0),ARG(1),ARG(2));if(verbose&2&&h->name[0]=='I'&&h->name[1]=='D')lg("[%s] %x,%x,%x,%x,%x,%x,%x",h->name+10,ARG(1),ARG(2),ARG(3),ARG(4),ARG(5),ARG(6),ARG(7));
  if(!h->f){lg("MISSING %s from %08x",h->name,from);where(c);_exit(5);}
  h->f(c);c->ret=M32(c->r[4]);c->r[4]+=4+(h->n>0?4*h->n:0);return;}
 for(int i=0;i<NMOD;i++){Mod*m=&mods[i];if(m->idx&&t-*m->t0<*m->t1-*m->t0){u32 k=m->idx[t-*m->t0];if(k){m->fn[k-1].f(c);return;}}}
 lg("BAD CALL to %08x from %08x",t,from);where(c);_exit(6);}
void rt_cpuid(C*c){u32 l=c->r[0];if(l==0){c->r[0]=1;c->r[3]=0x756e6547;c->r[2]=0x49656e69;c->r[1]=0x6c65746e;}else if(l==1){c->r[0]=0x6f6;c->r[3]=0x800;c->r[1]=0;c->r[2]=0x07808111|1u<<15|1u<<23|1u<<24|1u<<25|1u<<26;}else c->r[0]=c->r[1]=c->r[2]=c->r[3]=0;}
u64 rt_tsc(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000ull+t.tv_nsec;}
u32 rt_hostaddr(const char*n){for(int i=0;i<nh;i++)if(!strcmp(ht[i].name,n))return HB+16*i;return 0;}
static u32 addhost(const char*n){u32 a=rt_hostaddr(n);if(a)return a;Host h={strdup(n),0,0};for(int i=0;i<g_nwin32;i++)if(!strcmp(g_win32[i].name,n))h=g_win32[i];for(int i=0;i<g_nsnd&&!h.f;i++)if(!strcmp(g_snd[i].name,n))h=g_snd[i];for(int i=0;i<g_nd3d&&!h.f;i++)if(!strcmp(g_d3d[i].name,n))h=g_d3d[i];ht[nh]=h;return HB+16*nh++;}
u32 rt_call(C*c,u32 fn,int n,...){u32 a[16];va_list v;va_start(v,n);for(int i=0;i<n;i++)a[i]=va_arg(v,u32);va_end(v);C s=*c;for(int i=n;i--;)PUSH(a[i]);PUSH(0);rt_icall(c,fn,0);u32 r=c->r[0];memcpy(c->r,s.r,sizeof s.r);return r;}
static void*region(u32 a,u32 n){void*p=mmap((void*)P(a),n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0);if(p!=(void*)P(a)){lg("cannot map %08x+%x",a,n);_exit(2);}return p;}
// --- heap: power-of-two-ish size classes with a 16 byte header
#define H0 0x10000000u
#define HN 0x40000000u
static u32 hp=H0,fl[128];static pthread_mutex_t hm=PTHREAD_MUTEX_INITIALIZER;
static int cls(u32 n){if(n<=256)return (n+15)/16;int b=31-__builtin_clz(n-1);return 16+(b-8)*4+(((n-1)>>(b-2))&3)+1;}
static u32 csz(int k){if(k<=16)return k*16;k-=17;u32 b=8+k/4;return (1u<<b)+((k%4)+1)*(1u<<(b-2));}
u32 g_alloc(u32 n){if(!n)n=1;int k=cls(n);u32 s=csz(k);pthread_mutex_lock(&hm);u32 p=fl[k];if(p)fl[k]=M32(p);else{if(hp+s+16>H0+HN){lg("heap full");_exit(7);}p=hp+16;hp+=s+16;M32(p-12)=k;}M32(p-16)=n;pthread_mutex_unlock(&hm);memset((void*)P(p),0,n);return p;}
void g_free(u32 p){if(!p)return;pthread_mutex_lock(&hm);int k=M32(p-12);if(k>127){lg("bad free %08x",p);_exit(7);}M32(p)=fl[k];fl[k]=p;pthread_mutex_unlock(&hm);}
u32 g_size(u32 p){return M32(p-16);}
// --- VirtualAlloc: 64K granules
#define V0 0x60000000u
static u32 vt[0x4000];
u32 v_alloc(u32 at,u32 n){if(at)return at;u32 g=(n+0xffff)>>16;pthread_mutex_lock(&hm);for(u32 i=0,r=0;i<0x4000;i++){r=vt[i]?0:r+1;if(r==g){i-=g-1;vt[i]=g;for(u32 j=1;j<g;j++)vt[i+j]=~0u;pthread_mutex_unlock(&hm);return V0+(i<<16);}}pthread_mutex_unlock(&hm);return 0;}
int v_query(u32 p,u32*base,u32*size){u32 i=(p-V0)>>16;if(i>=0x4000)return 0;pthread_mutex_lock(&hm);u32 j=i;while(j&&vt[j]==~0u)j--;int ok=vt[j]&&j+vt[j]>i;if(ok){*base=V0+(j<<16);*size=V0+((j+vt[j])<<16)-(p&~0xfffu);}else{u32 k=i;while(k<0x4000&&!vt[k])k++;*size=V0+(k<<16)-(p&~0xfffu);}pthread_mutex_unlock(&hm);return ok?1:2;}
void v_free(u32 p){u32 i=(p-V0)>>16;if(i>=0x4000||!vt[i]||vt[i]==~0u)return;u32 g=vt[i];madvise((void*)P(p),(size_t)g<<16,MADV_DONTNEED);pthread_mutex_lock(&hm);for(u32 j=0;j<g;j++)vt[i+j]=0;pthread_mutex_unlock(&hm);}
#define S0 0x08000000u
static int nth;static u32 tls0,tlsn,tlsx;
C*rt_new_cpu(u32 stack){(void)stack;int t=__atomic_fetch_add(&nth,1,5)%96;C*c=calloc(1,sizeof(C));u32 b=S0+t*0x110000u,top=b+0x100000u,teb=b+0x101000u;memset((void*)P(teb),0,0x1000);c->fs=teb;M32(teb)=~0u;M32(teb+4)=top;M32(teb+8)=b;M32(teb+0x18)=teb;M32(teb+0x24)=0x100+4*t;M32(teb+0x20)=0x44;u32 v=g_alloc(64);M32(teb+0x2c)=v;u32 d=g_alloc(tlsn+64);memcpy((void*)P(d),(void*)P(tls0),tlsn);M32(v+4*M32(tlsx))=d;c->r[4]=top-64;c->fcw=0x27f;c->mxcsr=0x1f80;return c;}
static void sig(int s,siginfo_t*i,void*u){lg("SIGNAL %d at address %p (guest %08llx)",s,i->si_addr,(long long)((uintptr_t)i->si_addr-P(0)));if(tc)where(tc);
#ifdef __x86_64__
 lg("  host rip %llx",(long long)((ucontext_t*)u)->uc_mcontext.gregs[REG_RIP]);
#endif
#ifdef __aarch64__
 {Dl_info d;ucontext_t*x=u;u64 pc=x->uc_mcontext.pc,lr=x->uc_mcontext.regs[30];if(dladdr((void*)pc,&d))lg("  pc %s+%llx %s",d.dli_fname,(long long)(pc-(u64)d.dli_fbase),d.dli_sname?d.dli_sname:"");if(dladdr((void*)lr,&d))lg("  lr %s+%llx %s",d.dli_fname,(long long)(lr-(u64)d.dli_fbase),d.dli_sname?d.dli_sname:"");}
#endif
 _exit(8);}
static u32 rd32(const u8*p){u32 v;memcpy(&v,p,4);return v;}

static u32 exp_init,exp_setout;
// choose FMOD's WinMM output before it opens a device
void w_fmod_init(C*c){u32 p=ARG(0);u32 r=rt_call(c,exp_init,1,p);if(!r){u32 q=rt_call(c,exp_setout,2,M32(p),7);lg("FMOD output -> %u",q);}c->r[0]=r;}
static u32 imp_addr2(const char*dll,const char*b);
static u32 imp_addr(const char*dll,const char*b){if(!strcmp(b,"FMOD_System_Create")){exp_init=imp_addr2(dll,b);exp_setout=imp_addr2(dll,"?setOutput@System@FMOD@@QAG?AW4FMOD_RESULT@@W4FMOD_OUTPUTTYPE@@@Z");return addhost("fmod_init_hook");}return imp_addr2(dll,b);}
static u32 imp_addr2(const char*dll,const char*b){for(int i=0;i<NMOD;i++){Mod*m=&mods[i];if(!m->idx||strcasecmp(dll,m->name))continue;u32 e=m->exp,nn=M32(e+24),an=m->base+M32(e+32),ao=m->base+M32(e+36),af=m->base+M32(e+28);for(u32 k=0;k<nn;k++)if(!strcmp(STR(m->base+M32(an+4*k)),b))return m->base+M32(af+4*M16(ao+2*k));lg("no export %s in %s",b,dll);}u32 d=rt_crtdata(b);return d?d:addhost(b);}
static void imports(u32 base,u32 im){for(;M32(im+12);im+=20){const char*dll=STR(base+M32(im+12));u32 nt=base+(M32(im)?M32(im):M32(im+16)),at=base+M32(im+16);for(;M32(nt);nt+=4,at+=4){char b[300];if(M32(nt)>>31)snprintf(b,300,"%s#%d",dll,M32(nt)&0xffff);else snprintf(b,300,"%s",STR(base+M32(nt)+2));M32(at)=imp_addr(dll,b);}}}
// map a library at its own address, apply relocations
static int loadmod(Mod*m){char pth[512];const char*alt=!strcmp(m->file,"fmodex.dll")?"fmodex_unpacked.dll":m->file;snprintf(pth,512,"%s/%s",g_root,alt);FILE*f=fopen(pth,"rb");if(!f&&*g_game){snprintf(pth,512,"%s/%s",g_game,alt);f=fopen(pth,"rb");}if(!f){lg("no %s: sound off",alt);return 0;}static u8 ex[2<<20];fread(ex,1,sizeof ex,f);fclose(f);u8*pe=ex+rd32(ex+60),*op=pe+24,*se=op+(pe[20]|pe[21]<<8);int ns=pe[6];u32 sz=rd32(op+56);region(m->base,(sz+0xffff)&~0xffffu);memcpy((void*)P(m->base),ex,rd32(op+60));for(int i=0;i<ns;i++,se+=40){u32 vs=rd32(se+8),va=rd32(se+12),rs=rd32(se+16),ro=rd32(se+20);memcpy((void*)P(m->base+va),ex+ro,rs<vs?rs:vs);}
 u32 d=m->base-rd32(op+28),r=m->base+rd32(op+96+40),re=r+rd32(op+96+44);while(r<re&&M32(r+4)){u32 pg=m->base+M32(r),n=M32(r+4);for(u32 k=8;k<n;k+=2){u16 e=M16(r+k);if(e>>12==3)M32(pg+(e&0xfff))+=d;}r+=n;}
 m->exp=m->base+rd32(op+96);m->idx=calloc(*m->t1-*m->t0,4);for(int i=0;i<*m->n;i++)if(m->fn[i].a-*m->t0<*m->t1-*m->t0)m->idx[m->fn[i].a-*m->t0]=i+1;return rd32(op+104);}
int game_main(const char*dir,int vb){g_root=dir;verbose=vb;setvbuf(stderr,0,_IOLBF,0);
 region(0x400000,0x700000);region(S0,96*0x110000u);region(H0,HN);region(V0,0x40000000u);
 char pth[512];snprintf(pth,512,"%s/xblades.exe",g_root);FILE*f=fopen(pth,"rb");if(!f&&*g_game){snprintf(pth,512,"%s/xblades.exe",g_game);f=fopen(pth,"rb");}if(!f){perror(pth);return 1;}static u8 ex[8<<20];size_t en=fread(ex,1,sizeof ex,f);fclose(f);(void)en;
 u8*pe=ex+rd32(ex+60);int ns=pe[6];u8*op=pe+24,*se=op+(pe[20]|pe[21]<<8);memcpy((void*)P(0x400000),ex,rd32(op+60));for(int i=0;i<ns;i++,se+=40){u32 vs=rd32(se+8),va=rd32(se+12),rs=rd32(se+16),ro=rd32(se+20);memcpy((void*)P(0x400000+va),ex+ro,rs<vs?rs:vs);}
 u32 im=0x400000+rd32(op+104);u32 mi[NMOD];int snd=1;for(int i=0;i<NMOD;i++){mi[i]=snd?loadmod(&mods[i]):0;if(!mi[i])snd=0;}if(!snd)for(int i=0;i<NMOD;i++)mods[i].idx=0;g_sound=snd;
 for(int i=0;i<NMOD;i++)if(mods[i].idx)imports(mods[i].base,mods[i].base+mi[i]);imports(0x400000,im);
 for(int i=0;i<g_nwin32;i++)addhost(g_win32[i].name);
 for(int i=0;i<g_nd3d;i++)addhost(g_d3d[i].name);
 u32 tl=0x400000+rd32(op+96+72);tls0=M32(tl);tlsn=M32(tl+4)-tls0;tlsx=M32(tl+8);M32(tlsx)=0;
 idx=calloc(g_text1-g_text0,4);for(int i=0;i<g_nfuncs;i++)idx[g_funcs[i].a-g_text0]=i+1;
 stack_t ss={.ss_sp=malloc(1<<16),.ss_size=1<<16};sigaltstack(&ss,0);struct sigaction sa={.sa_sigaction=sig,.sa_flags=SA_SIGINFO|SA_ONSTACK};int sg[]={SIGSEGV,SIGBUS,SIGFPE,SIGILL};for(int i=0;i<4;i++)sigaction(sg[i],&sa,0);
 tc=rt_new_cpu(0);lg("loaded, %d functions, %d imports, entry %08x",g_nfuncs,nh,g_entry);for(int i=0;i<NMOD;i++)if(mods[i].idx){u32 r=rt_call(tc,*mods[i].en,3,mods[i].base,1,0);lg("%s loaded: %u",mods[i].file,r);}u32 r=rt_call(tc,g_entry,0);lg("entry returned %u",r);return 0;}
