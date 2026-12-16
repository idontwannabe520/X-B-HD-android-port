// Guest CPU state and x86 semantics helpers for the recompiled game code.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
typedef int8_t s8;typedef int16_t s16;typedef int32_t s32;typedef int64_t s64;
typedef union{float f[4];double d[2];u32 u[4];s32 i[4];u64 q[2];u16 w[8];s16 sw[8];u8 b[16];s8 sb[16];}X;
typedef struct C{u32 r[8];u32 fs,df;double st[8];u32 top;u16 fcw,fsw;u32 mxcsr;u32 ret;X x[8];X m[8];void*host;}C;
typedef void(*F)(C*);
#define AL1 __attribute__((aligned(1),may_alias))
typedef u16 U16 AL1;typedef u32 U32 AL1;typedef u64 U64 AL1;typedef float F32 AL1;typedef double F64 AL1;typedef u8 U8 __attribute__((may_alias));
#ifndef GBASE
#define GBASE 0x1000000000ull /* guest 4 GB window */
#endif
#define P(a) ((uintptr_t)(u32)(a)+(uintptr_t)GBASE)
#define M8(a) (*(volatile U8*)P(a))
#define M16(a) (*(U16*)P(a))
#define M32(a) (*(U32*)P(a))
#undef M8
#define M8(a) (*(U8*)P(a))
#define M64(a) (*(U64*)P(a))
#define MF(a) (*(F32*)P(a))
#define MD(a) (*(F64*)P(a))
#define I static inline __attribute__((always_inline))
#define UL(x) __builtin_expect(!!(x),0)
void rt_trap(C*c,u32 addr,const char*why);
void rt_icall(C*c,u32 target,u32 from);
void rt_retcheck(C*c,u32 want,u32 at);
void rt_cpuid(C*c);void hk_packet(C*c);void hk_picture(C*c);
u64 rt_tsc(void);
#define R(i) c->r[i]
#define S16(i,v) (c->r[i]=(c->r[i]&0xffff0000u)|(u16)(v))
#define S8L(i,v) (c->r[i]=(c->r[i]&0xffffff00u)|(u8)(v))
#define S8H(i,v) (c->r[i]=(c->r[i]&0xffff00ffu)|((u32)(u8)(v)<<8))
#define PUSH(v) do{u32 _v=(v);c->r[4]-=4;M32(c->r[4])=_v;}while(0)
#define PAR(x) (!__builtin_parity((u8)(x)))
#ifdef RETCHECK
#define CK(w,at) if(UL(c->ret!=(w)))rt_retcheck(c,w,at)
#else
#define CK(w,at)
#endif
#ifdef FHOOK
extern int fh_on;void fh(C*c,u32 a);
#define FH(a) if(UL(fh_on))fh(c,a);
#else
#define FH(a)
#endif
// x87 (double precision)
#define ST(i) c->st[(c->top+(i))&7]
I void fpush(C*c,double v){c->top=(c->top-1)&7;c->st[c->top]=v;}
I double fpop(C*c){double v=c->st[c->top];c->top=(c->top+1)&7;return v;}
I void fcmp(C*c,double a,double b){c->fsw&=~0x4500;if(isnan(a)||isnan(b))c->fsw|=0x4500;else if(a<b)c->fsw|=0x100;else if(a==b)c->fsw|=0x4000;}
I double frnd(C*c,double v){switch((c->fcw>>10)&3){case 0:return __builtin_rint(v);case 1:return floor(v);case 2:return ceil(v);default:return trunc(v);}}
I u32 f2i32(double v){return v>=-2147483648.0&&v<2147483648.0?(u32)(s32)v:0x80000000u;}
I u16 f2i16(double v){return v>=-32768.0&&v<32768.0?(u16)(s16)v:0x8000u;}
I u64 f2i64(double v){return v>=-9223372036854775808.0&&v<9223372036854775808.0?(u64)(s64)v:0x8000000000000000ull;}
I double ld80(u32 a){u64 m=M64(a);u16 e=M16(a+8);int x=e&0x7fff;double r;if(!m&&!x)r=0;else if(x==0x7fff)r=(m<<1)?NAN:INFINITY;else r=ldexp((double)m,x-16383-63);return e&0x8000?-r:r;}
I void st80(u32 a,double v){u64 b;memcpy(&b,&v,8);u16 s=(b>>48)&0x8000;int x=(b>>52)&0x7ff;u64 m=b<<12>>1;if(x==0x7ff){x=0x7fff;m|=1ull<<63;}else if(!x&&!m)x=0;else if(!x){int e;double f=frexp(fabs(v),&e);m=(u64)ldexp(f,64);x=e+16382;}else{m|=1ull<<63;x+=16383-1023;}M64(a)=m;M16(a+8)=s|x;}
I u16 fstsw(C*c){return (c->fsw&~0x3800)|((c->top&7)<<11);}
I double fsqr(double v){return sqrt(v);}
// SSE conversions and compares
I u32 cvtt(double v){return f2i32(isnan(v)?1e300:v);}
I u32 cvtr(C*c,double v){(void)c;return f2i32(isnan(v)?1e300:__builtin_rint(v));}
#define FMIN(a,b) ((a)<(b)?(a):(b))
#define FMAX(a,b) ((a)>(b)?(a):(b))
// string ops
I void rep_movs(C*c,int z){u32 n=c->r[1],s=c->r[6],d=c->r[7];u32 len=n*z;if(!c->df&&(d+len<=s||s+len<=d||d<=s)){if(len)memmove((void*)P(d),(void*)P(s),len);}
 else{s32 k=c->df?-z:z;u32 a=s,b=d;for(u32 i=0;i<n;i++,a+=k,b+=k){if(z==4)M32(b)=M32(a);else if(z==2)M16(b)=M16(a);else M8(b)=M8(a);}}
 s32 t=c->df?-(s32)len:(s32)len;c->r[6]=s+t;c->r[7]=d+t;c->r[1]=0;}
I void rep_stos(C*c,int z){u32 n=c->r[1],d=c->r[7];s32 k=c->df?-z:z;u32 v=c->r[0];for(u32 i=0;i<n;i++,d+=k){if(z==4)M32(d)=v;else if(z==2)M16(d)=v;else M8(d)=v;}c->r[7]=d;c->r[1]=0;}
// packed integer ops on 8 (MMX) or 16 (SSE) bytes
#define SATS16(v) ((v)>32767?32767:(v)<-32768?-32768:(v))
#define SATU8(v) ((v)>255?255:(v)<0?0:(v))
#define SATU16(v) ((v)>65535?65535:(v)<0?0:(v))
#define SATS8(v) ((v)>127?127:(v)<-128?-128:(v))
#define LW(N,T,FLD,E) I X N(X a,X b,int n){X r=a;for(int i=0;i<n/(int)sizeof(a.FLD[0]);i++)r.FLD[i]=(T)(E);return r;}
LW(v_paddw,u16,w,a.w[i]+b.w[i]) LW(v_psubw,u16,w,a.w[i]-b.w[i]) LW(v_paddsw,s16,sw,SATS16(a.sw[i]+b.sw[i])) LW(v_psubsw,s16,sw,SATS16(a.sw[i]-b.sw[i]))
LW(v_paddusw,u16,w,SATU16((int)a.w[i]+b.w[i])) LW(v_psubusw,u16,w,SATU16((int)a.w[i]-b.w[i])) LW(v_pmulhw,s16,sw,(a.sw[i]*b.sw[i])>>16) LW(v_pmullw,s16,sw,a.sw[i]*b.sw[i]) LW(v_pmaxsw,s16,sw,a.sw[i]>b.sw[i]?a.sw[i]:b.sw[i]) LW(v_pminsw,s16,sw,a.sw[i]<b.sw[i]?a.sw[i]:b.sw[i])
LW(v_pcmpgtw,u16,w,a.sw[i]>b.sw[i]?0xffff:0) LW(v_pcmpeqw,u16,w,a.w[i]==b.w[i]?0xffff:0) LW(v_pcmpeqd,u32,u,a.u[i]==b.u[i]?~0u:0) LW(v_pcmpgtd,u32,u,a.i[i]>b.i[i]?~0u:0) LW(v_pcmpeqb,u8,b,a.b[i]==b.b[i]?255:0) LW(v_pcmpgtb,u8,b,a.sb[i]>b.sb[i]?255:0)
LW(v_paddd,u32,u,a.u[i]+b.u[i]) LW(v_psubd,u32,u,a.u[i]-b.u[i]) LW(v_paddb,u8,b,a.b[i]+b.b[i]) LW(v_psubb,u8,b,a.b[i]-b.b[i]) LW(v_paddq,u64,q,a.q[i]+b.q[i]) LW(v_psubq,u64,q,a.q[i]-b.q[i])
LW(v_pand,u64,q,a.q[i]&b.q[i]) LW(v_por,u64,q,a.q[i]|b.q[i]) LW(v_pxor,u64,q,a.q[i]^b.q[i]) LW(v_pandn,u64,q,~a.q[i]&b.q[i])
I X v_pmaddwd(X a,X b,int n){X r=a;for(int i=0;i<n/4;i++)r.i[i]=(s32)a.sw[2*i]*b.sw[2*i]+(s32)a.sw[2*i+1]*b.sw[2*i+1];return r;}
#define SH(N,FLD,BITS,OP) I X N(X a,u64 k,int n){X r=a;for(int i=0;i<n/(BITS/8);i++)r.FLD[i]=k>=BITS?0:a.FLD[i] OP k;return r;}
SH(v_psrlw,w,16,>>) SH(v_psllw,w,16,<<) SH(v_psrld,u,32,>>) SH(v_pslld,u,32,<<) SH(v_psrlq,q,64,>>) SH(v_psllq,q,64,<<)
I X v_psraw(X a,u64 k,int n){X r=a;if(k>15)k=15;for(int i=0;i<n/2;i++)r.sw[i]=a.sw[i]>>k;return r;}
I X v_psrad(X a,u64 k,int n){X r=a;if(k>31)k=31;for(int i=0;i<n/4;i++)r.i[i]=a.i[i]>>k;return r;}
#define UPK(N,FLD,HI) I X N(X a,X b,int n){X r=a;int h=n/(int)sizeof(a.FLD[0])/2;for(int i=0;i<h;i++){r.FLD[2*i]=a.FLD[i+(HI?h:0)];r.FLD[2*i+1]=b.FLD[i+(HI?h:0)];}return r;}
UPK(v_punpcklbw,b,0) UPK(v_punpckhbw,b,1) UPK(v_punpcklwd,w,0) UPK(v_punpckhwd,w,1) UPK(v_punpckldq,u,0) UPK(v_punpckhdq,u,1) UPK(v_punpcklqdq,q,0) UPK(v_punpckhqdq,q,1)
I X v_packuswb(X a,X b,int n){X r=a;int h=n/2;for(int i=0;i<h;i++){r.b[i]=SATU8(a.sw[i]);r.b[i+h]=SATU8(b.sw[i]);}return r;}
I X v_packsswb(X a,X b,int n){X r=a;int h=n/2;for(int i=0;i<h;i++){r.sb[i]=SATS8(a.sw[i]);r.sb[i+h]=SATS8(b.sw[i]);}return r;}
I X v_packssdw(X a,X b,int n){X r=a;int h=n/4;for(int i=0;i<h;i++){r.sw[i]=SATS16(a.i[i]);r.sw[i+h]=SATS16(b.i[i]);}return r;}
I u32 v_pmovmskb(X a,int n){u32 r=0;for(int i=0;i<n;i++)r|=(u32)(a.b[i]>>7)<<i;return r;}
I X v_pshufd(X a,int k){X r;for(int i=0;i<4;i++)r.u[i]=a.u[(k>>(2*i))&3];return r;}
I X v_pshufw(X a,int k){X r=a;for(int i=0;i<4;i++)r.w[i]=a.w[(k>>(2*i))&3];return r;}
I X v_pshufhw(X a,int k){X r=a;for(int i=0;i<4;i++)r.w[4+i]=a.w[4+((k>>(2*i))&3)];return r;}
I X v_shufps(X a,X b,int k){X r;r.u[0]=a.u[k&3];r.u[1]=a.u[(k>>2)&3];r.u[2]=b.u[(k>>4)&3];r.u[3]=b.u[(k>>6)&3];return r;}
I X v_shufpd(X a,X b,int k){X r;r.q[0]=a.q[k&1];r.q[1]=b.q[(k>>1)&1];return r;}
I X ldx(u32 a){X r;memcpy(&r,(void*)P(a),16);return r;}
I void stx(u32 a,X v){memcpy((void*)P(a),&v,16);}
I X ldq(u32 a){X r;r.q[0]=M64(a);r.q[1]=0;return r;}
I X ldd(u32 a){X r;r.q[0]=M32(a);r.q[1]=0;return r;}
I int fcc(double a,double b,int k){int u=isnan(a)||isnan(b);switch(k&7){case 0:return a==b;case 1:return a<b;case 2:return a<=b;case 3:return u;case 4:return !(a==b);case 5:return !(a<b);case 6:return !(a<=b);default:return !u;}}

#ifdef REGC /* code from tools/regcache.py: guest registers live in locals g0..g7 */
#undef R
#undef S16
#undef S8L
#undef S8H
#undef PUSH
#define R(i) g##i
#define S16(i,v) (g##i=(g##i&0xffff0000u)|(u16)(v))
#define S8L(i,v) (g##i=(g##i&0xffffff00u)|(u8)(v))
#define S8H(i,v) (g##i=(g##i&0xffff00ffu)|((u32)(u8)(v)<<8))
#define PUSH(v) do{u32 _v=(v);g4-=4;M32(g4)=_v;}while(0)
#endif
