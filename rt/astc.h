// DXT (BC1-BC3) blocks -> ASTC 4x4 blocks, for GPUs without BC support. Colours carry over (almost) exactly because both
// formats blend two end colours in thirds; varying alpha is fitted with four levels.
#pragma once
#include <stdint.h>
#include <string.h>
static uint8_t as_t5[243],as_q48[256],as_u48[256],as_q7[256];static int as_init;
struct Bits{uint64_t lo=0,hi=0;int n=0;void put(uint32_t v,int c){for(int i=0;i<c;i++,n++)if(v>>i&1){if(n<64)lo|=1ull<<n;else hi|=1ull<<(n-64);}}};
static int as_unq48(int v){int t=v>>4,a=v&1,b=v>>1&1,c=v>>2&1,d=v>>3&1,A=a?511:0,B=d<<8|c<<7|b<<6|d<<2|c<<1|b,T=(t*22+B)^A;return (A&0x80)|T>>2;}
static void as_setup(){if(as_init)return;memset(as_t5,255,243);for(int T=255;T>=0;T--){int C,t[5];if((T>>2&7)==7){C=(T>>5&7)<<2|(T&3);t[4]=t[3]=2;}else{C=T&31;if((T>>5&3)==3){t[4]=2;t[3]=T>>7;}else{t[4]=T>>7;t[3]=T>>5&3;}}
 if((C&3)==3){t[2]=2;t[1]=C>>4;t[0]=(C>>3&1)<<1|((C>>2&1)&~(C>>3&1));}else if((C>>2&3)==3){t[2]=2;t[1]=2;t[0]=C&3;}else{t[2]=C>>4;t[1]=C>>2&3;t[0]=(C>>1&1)<<1|((C&1)&~(C>>1&1));}as_t5[t[0]+3*t[1]+9*t[2]+27*t[3]+81*t[4]]=T;}
 for(int v=0;v<48;v++)as_u48[v]=as_unq48(v);for(int x=0;x<256;x++){int b=0,e=999;for(int v=0;v<48;v++){int k=x-as_u48[v];k=k<0?-k:k;if(k<e){e=k;b=v;}}as_q48[x]=b;int q=(x*127+127)/255;as_q7[x]=q;}as_init=1;}
// groups of five values: m low bits each plus one packed byte of trits
static void as_trits(Bits&o,const uint8_t*v,int n,int m){static const int at[5]={0,2,4,5,7},w[5]={2,2,1,2,1};for(int i=0;i<n;i+=5){int k=n-i<5?n-i:5,t=0,p=1;for(int j=0;j<k;j++){t+=(v[i+j]>>m)*p;p*=3;}int T=as_t5[t];for(int j=0;j<k;j++){o.put(v[i+j]&((1<<m)-1),m);o.put(T>>at[j],w[j]);}}}
static uint64_t as_rev(uint64_t x){x=(x>>1&0x5555555555555555ull)|(x&0x5555555555555555ull)<<1;x=(x>>2&0x3333333333333333ull)|(x&0x3333333333333333ull)<<2;x=(x>>4&0x0f0f0f0f0f0f0f0full)|(x&0x0f0f0f0f0f0f0f0full)<<4;return __builtin_bswap64(x);}
static void as_finish(uint8_t*out,Bits&b,const Bits&w){uint64_t o[2]={b.lo|as_rev(w.hi),b.hi|as_rev(w.lo)};memcpy(out,o,16);}
static void as_565(uint32_t c,int*o){int r=c>>11,g=c>>5&63,b=c&31;o[0]=r<<3|r>>2;o[1]=g<<2|g>>4;o[2]=b<<3|b>>2;}
// kind 1: DXT1 (8 byte blocks), 3: DXT2/3, 5: DXT4/5
static void as_block(const uint8_t*s,int kind,uint8_t*out){uint8_t al[16];int amin=255,amax=255;if(kind!=1){if(kind==5){int a[8]={s[0],s[1]};if(a[0]>a[1])for(int i=1;i<7;i++)a[i+1]=((7-i)*a[0]+i*a[1])/7;else{for(int i=1;i<5;i++)a[i+1]=((5-i)*a[0]+i*a[1])/5;a[6]=0;a[7]=255;}uint64_t b=0;memcpy(&b,s+2,6);for(int i=0;i<16;i++)al[i]=a[b>>3*i&7];}else for(int i=0;i<16;i++)al[i]=(s[i/2]>>(i&1)*4&15)*17;amin=255;amax=0;for(int i=0;i<16;i++){if(al[i]<amin)amin=al[i];if(al[i]>amax)amax=al[i];}s+=8;}
 uint32_t c0=s[0]|s[1]<<8,c1=s[2]|s[3]<<8,ix;memcpy(&ix,s+4,4);int e[2][3];as_565(c0,e[0]);as_565(c1,e[1]);int three=kind==1&&c0<=c1,trans=three&&(ix&ix>>1&0x55555555u);
 // the second end colour must not be darker than the first, or ASTC decodes the pair differently
 Bits b,w;
 if(trans){uint8_t q[8];for(int i=0;i<3;i++)q[2*i]=as_q7[e[0][i]],q[2*i+1]=as_q7[e[1][i]];auto u7=[](int v){return v<<1|v>>6;};int sw=u7(q[1])+u7(q[3])+u7(q[5])<u7(q[0])+u7(q[2])+u7(q[4]);if(sw)for(int i=0;i<3;i++){uint8_t t=q[2*i];q[2*i]=q[2*i+1];q[2*i+1]=t;}q[6]=0;q[7]=127;b.put(0x451,11);b.put(0,2);b.put(12,4);for(int i=0;i<8;i++)b.put(q[i],7);uint8_t v[32];for(int i=0;i<16;i++){int k=ix>>2*i&3;v[2*i]=k==3?(u7(q[0])+u7(q[2])+u7(q[4])<u7(q[1])+u7(q[3])+u7(q[5])?0:0):k==2?1:(k==1)^sw?2:0;v[2*i+1]=k==3?0:2;}as_trits(w,v,32,0);b.n=128-52-2;b.put(3,2);as_finish(out,b,w);return;}
 int sw=e[1][0]+e[1][1]+e[1][2]<e[0][0]+e[0][1]+e[0][2];
 if(amin==amax){if(sw)for(int i=0;i<3;i++){int t=e[0][i];e[0][i]=e[1][i];e[1][i]=t;}b.put(three?0x51:0x42,11);b.put(0,2);b.put(amin==255?8:12,4);for(int i=0;i<3;i++){b.put(e[0][i],8);b.put(e[1][i],8);}if(amin!=255){b.put(amin,8);b.put(amin,8);}
  if(three){uint8_t v[16];for(int i=0;i<16;i++){int k=ix>>2*i&3;v[i]=k==2?1:(k==1)^sw?2:0;}as_trits(w,v,16,0);}else{static const uint8_t m[2][4]={{0,3,1,2},{3,0,2,1}};for(int i=0;i<16;i++)w.put(m[sw][ix>>2*i&3],2);}as_finish(out,b,w);return;}
 // colour and alpha each with their own four-level weights
 uint8_t q[8];for(int i=0;i<3;i++)q[2*i]=as_q48[e[0][i]],q[2*i+1]=as_q48[e[1][i]];int s0=as_u48[q[0]]+as_u48[q[2]]+as_u48[q[4]],s1=as_u48[q[1]]+as_u48[q[3]]+as_u48[q[5]];sw=s1<s0;if(sw)for(int i=0;i<3;i++){uint8_t t=q[2*i];q[2*i]=q[2*i+1];q[2*i+1]=t;}
 static const uint8_t m[2][4]={{0,3,1,2},{3,0,2,1}};static const int wt[4]={0,21,43,64};float lo=amin,hi=amax;int best=1<<30;uint8_t bw[16],ba=0,bb=0;for(int it=0;it<3;it++){int x0=lo<0?0:lo>255?255:(int)(lo+.5f),x1=hi<0?0:hi>255?255:(int)(hi+.5f);uint8_t a=as_q48[x0],z=as_q48[x1];int u=as_u48[a],v=as_u48[z],er=0;uint8_t ww[16];int p[4];for(int k=0;k<4;k++)p[k]=(u*(64-wt[k])+v*wt[k]+32)>>6;for(int i=0;i<16;i++){int be=1<<30;for(int k=0;k<4;k++){int d=al[i]-p[k];d*=d;if(d<be){be=d;ww[i]=k;}}er+=be;}if(er<best){best=er;memcpy(bw,ww,16);ba=a;bb=z;}if(!er)break;
  float aa=0,ab=0,bq=0,xa=0,xb=0;for(int i=0;i<16;i++){float t=wt[ww[i]]/64.f,r=1-t;aa+=r*r;ab+=r*t;bq+=t*t;xa+=r*al[i];xb+=t*al[i];}float D=aa*bq-ab*ab;if(D<1e-4f)break;lo=(xa*bq-xb*ab)/D;hi=(xb*aa-xa*ab)/D;}
 q[6]=ba;q[7]=bb;b.put(0x442,11);b.put(0,2);b.put(12,4);as_trits(b,q,8,4);for(int i=0;i<16;i++){w.put(m[sw][ix>>2*i&3],2);w.put(bw[i],2);}b.n=128-64-2;b.put(3,2);as_finish(out,b,w);}
