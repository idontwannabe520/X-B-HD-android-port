#include "theora.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint8_t u8;typedef int16_t s16;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
#define PAD 32
typedef struct{const u8*p,*e;u64 v;int n,over;}Bits;
static inline void fill(Bits*b){while(b->n<=56){u64 x;if(b->p<b->e)x=*b->p++;else{x=0;b->over++;}b->v|=x<<(56-b->n);b->n+=8;}}
static inline u32 get(Bits*b,int k){if(!k)return 0;if(b->n<k)fill(b);u32 r=b->v>>(64-k);b->v<<=k;b->n-=k;return r;}
static void bopen(Bits*b,const u8*p,int n){memset(b,0,sizeof*b);b->p=p;b->e=p+n;}
typedef struct{s16 k[64][2];u16 lut[1024];int n;}Huf; // k: >=0 child, <0 ~token. lut: bits<<8|token, or 0x8000|node
typedef struct{int bw,bh,n,stride,h;int*order;int norder;u8*coded,*qii,*mode,*ti;s16*dc,*c0;signed char(*mv)[2];size_t off;}Plane;
typedef struct{int o[4];}Mb;
struct Th{int fw,fh,pw,ph,px,py,ver;int lim[64];u16 q[64][2][3][64];Huf huf[80];Plane pl[3];u8*buf[3];int cur,prev,gold;size_t size;Mb*mb;int nmb;u32*tok;size_t ntok,ctok;u8*sb;int nsb,sbn[3];int bad;};
static const u8 ZZ[64]={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
static const u8 HX[16]={0,1,1,0,0,0,1,1,2,2,3,3,3,2,2,3},HY[16]={0,0,1,1,2,3,3,2,2,3,3,2,1,1,0,0};
static int ilog(u32 v){int r=0;while(v){r++;v>>=1;}return r;}
static int tree(Bits*b,Huf*h,int depth){if(depth>32||b->over>16)return -99;if(get(b,1))return ~(int)get(b,5);if(h->n>=64)return -99;int i=h->n++;int l=tree(b,h,depth+1);if(l==-99)return l;int r=tree(b,h,depth+1);if(r==-99)return r;h->k[i][0]=l;h->k[i][1]=r;return i;}
static int setup(Th*t,const u8*p,int n){Bits B,*b=&B;if(n<8||memcmp(p,"\x82theora",7))return 0;bopen(b,p+7,n-7);int k=get(b,3);for(int i=0;i<64;i++)t->lim[i]=get(b,k);int ac[64],dc[64];k=get(b,4)+1;for(int i=0;i<64;i++)ac[i]=get(b,k);k=get(b,4)+1;for(int i=0;i<64;i++)dc[i]=get(b,k);int nb=get(b,9)+1;static __thread u8 bm[512][64];for(int i=0;i<nb;i++)for(int j=0;j<64;j++)bm[i][j]=get(b,8);
 struct{int n,sz[64],m[65];}Q[2][3];int mb=ilog(nb-1);for(int a=0;a<2;a++)for(int c=0;c<3;c++){int nw=a||c?get(b,1):1;if(!nw){if(a&&get(b,1))Q[a][c]=Q[a-1][c];else Q[a][c]=Q[(3*a+c-1)/3][(c+2)%3];continue;}int i=0,q=0;Q[a][c].m[0]=get(b,mb);while(q<63){int s=get(b,ilog(62-q))+1;if(q+s>63)return 0;Q[a][c].sz[i++]=s;q+=s;Q[a][c].m[i]=get(b,mb);}Q[a][c].n=i;for(int j=0;j<=i;j++)if(Q[a][c].m[j]>=nb)return 0;}
 for(int a=0;a<2;a++)for(int c=0;c<3;c++)for(int q=0;q<64;q++){int i=0,s=0;while(i<Q[a][c].n-1&&q>s+Q[a][c].sz[i])s+=Q[a][c].sz[i++];int z=Q[a][c].sz[i],e=s+z;const u8*x=bm[Q[a][c].m[i]],*y=bm[Q[a][c].m[i+1]];for(int j=0;j<64;j++){int v=(2*(e-q)*x[j]+2*(q-s)*y[j]+z)/(2*z);long w=(long)(j?ac:dc)[q]*v/100*4;int mn=(j?8:16)<<a;t->q[q][a][c][j]=w<mn?mn:w>4096?4096:w;}}
 for(int i=0;i<80;i++){Huf*h=&t->huf[i];h->n=0;int r=tree(b,h,0);if(r==-99)return 0;if(r<0){h->n=1;h->k[0][0]=h->k[0][1]=r;}for(int c=0;c<1024;c++){int x=0,d=0;while(d<10){x=h->k[x][c>>(9-d)&1];d++;if(x<0)break;}h->lut[c]=x<0?d<<8|~x:0x8000|x;}if(r<0)for(int c=0;c<1024;c++)h->lut[c]=~r;}return b->over<=8;}
Th*th_new(const u8*p,int n,const u8*s,int ns){if(n<42||memcmp(p,"\x80theora",7)||p[7]!=3)return 0;Th*t=calloc(1,sizeof*t);t->ver=p[7]<<16|p[8]<<8|p[9];t->fw=(p[10]<<8|p[11])*16;t->fh=(p[12]<<8|p[13])*16;t->pw=p[14]<<16|p[15]<<8|p[16];t->ph=p[17]<<16|p[18]<<8|p[19];t->px=p[20];t->py=p[21];if((p[41]>>3&3)||t->fw<16||t->fh<16||t->fw>4096||t->fh>4096||t->pw+t->px>t->fw||t->ph+t->py>t->fh||!setup(t,s,ns)){free(t);return 0;}
 size_t off=0;for(int i=0;i<3;i++){Plane*q=&t->pl[i];int w=i?t->fw/2:t->fw,h=i?t->fh/2:t->fh;q->bw=w/8;q->bh=h/8;q->n=q->bw*q->bh;q->stride=w+2*PAD;q->h=h;q->off=off+(size_t)PAD*q->stride+PAD;off+=(size_t)q->stride*(h+2*PAD);q->order=malloc(q->n*sizeof(int));q->coded=calloc(q->n,1);q->qii=calloc(q->n,1);q->mode=calloc(q->n,1);q->ti=calloc(q->n,1);q->dc=calloc(q->n,2);q->c0=calloc(q->n,2);q->mv=calloc(q->n,2);int sw=(q->bw+3)/4,sh=(q->bh+3)/4,k=0;t->sbn[i]=sw*sh;t->nsb+=sw*sh;for(int y=0;y<sh;y++)for(int x=0;x<sw;x++)for(int j=0;j<16;j++){int bx=x*4+HX[j],by=y*4+HY[j];if(bx<q->bw&&by<q->bh)q->order[k++]=by*q->bw+bx;}}
 t->size=off;for(int i=0;i<3;i++){t->buf[i]=malloc(off);memset(t->buf[i],128,off);}t->prev=t->gold=0;t->cur=1;t->sb=malloc(t->nsb);int mw=t->fw/16,mh=t->fh/16;t->mb=malloc(mw*mh*sizeof(Mb));for(int y=0;y<mh;y+=2)for(int x=0;x<mw;x+=2)for(int j=0;j<4;j++){int a=x+(j>>1),c=y+(j==1||j==2);if(a<mw&&c<mh){int o=c*2*t->pl[0].bw+a*2;Mb m={{o,o+1,o+t->pl[0].bw,o+t->pl[0].bw+1}};t->mb[t->nmb++]=m;}}t->ctok=t->fw*t->fh*2;t->tok=malloc(t->ctok*4);return t;}
void th_free(Th*t){if(!t)return;for(int i=0;i<3;i++){Plane*q=&t->pl[i];free(q->order);free(q->coded);free(q->qii);free(q->mode);free(q->ti);free(q->dc);free(q->c0);free(q->mv);free(t->buf[i]);}free(t->sb);free(t->mb);free(t->tok);free(t);}
void th_size(Th*t,int*w,int*h){*w=t->pw;*h=t->ph;}
const u8*th_plane(Th*t,int i,int*st){Plane*q=&t->pl[i];int s=i?1:0;*st=-q->stride;return t->buf[t->prev]+q->off+(size_t)((t->py+t->ph-1)>>s)*q->stride+(t->px>>s);}
// ---- run lengths
static int lrun(Bits*b){static const s16 S[7]={1,2,4,6,10,18,34};static const u8 X[7]={0,1,1,2,3,4,12};int k=0;while(k<6&&get(b,1))k++;return S[k]+get(b,X[k]);}
static int srun(Bits*b){static const u8 S[6]={1,3,5,7,11,15},X[6]={1,1,1,2,2,4};int k=0;while(k<5&&get(b,1))k++;return S[k]+get(b,X[k]);}
typedef struct{int bit,left,full,st;}Run;
static inline int lbit(Bits*b,Run*r){if(!r->left){r->bit=!r->st||r->full?(int)get(b,1):!r->bit;r->st=1;r->left=lrun(b);r->full=r->left==4129;}r->left--;return r->bit;}
static inline int sbit(Bits*b,Run*r){if(!r->left){r->bit=r->st?!r->bit:(int)get(b,1);r->st=1;r->left=srun(b);}r->left--;return r->bit;}
static int mvc(Bits*b){int k=get(b,3),m;switch(k){case 0:return 0;case 1:return 1;case 2:return -1;case 3:m=2;break;case 4:m=3;break;case 5:m=4+get(b,2);break;case 6:m=8+get(b,3);break;default:m=16+get(b,4);}return get(b,1)?-m:m;}
// ---- inverse transform
#define M(c,x) ((c)*(int)(x)>>16)
static void idct(const s16*c,s16*out){int t[64];for(int pass=0;pass<2;pass++){int u[64];for(int i=0;i<8;i++){int x0,x1,x2,x3,x4,x5,x6,x7;if(!pass){const s16*r=c+i*8;x0=r[0];x1=r[1];x2=r[2];x3=r[3];x4=r[4];x5=r[5];x6=r[6];x7=r[7];}else{const int*r=t+i;x0=r[0];x1=r[8];x2=r[16];x3=r[24];x4=r[32];x5=r[40];x6=r[48];x7=r[56];}
  int a0=M(46341,(s16)(x0+x4)),a1=M(46341,(s16)(x0-x4)),a2=M(25080,x2)-M(60547,x6),a3=M(60547,x2)+M(25080,x6),a4=M(12785,x1)-M(64277,x7),a5=M(54491,x5)-M(36410,x3),a6=M(36410,x5)+M(54491,x3),a7=M(64277,x1)+M(12785,x7);int r=a4+a5;a5=M(46341,(s16)(a4-a5));a4=r;r=a7+a6;a6=M(46341,(s16)(a7-a6));a7=r;r=a0+a3;a3=a0-a3;a0=r;r=a1+a2;a2=a1-a2;a1=r;r=a6+a5;a5=a6-a5;a6=r;
  int*w=u+i;w[0]=(s16)(a0+a7);w[8]=(s16)(a1+a6);w[16]=(s16)(a2+a5);w[24]=(s16)(a3+a4);w[32]=(s16)(a3-a4);w[40]=(s16)(a2-a5);w[48]=(s16)(a1-a6);w[56]=(s16)(a0-a7);}
  if(!pass)for(int i=0;i<8;i++)for(int j=0;j<8;j++)t[i*8+j]=u[j*8+i];else for(int i=0;i<64;i++)out[i]=(u[i]+8)>>4;}}
static inline u8 cl(int v){return v<0?0:v>255?255:v;}
static void lfh(u8*p,int s,int L){for(int i=0;i<8;i++,p+=s){int r=(p[-2]-3*p[-1]+3*p[0]-p[1]+4)>>3;int a=r<0?-r:r;if(a>=2*L)continue;if(a>=L)r=r<0?-(2*L-a):2*L-a;p[-1]=cl(p[-1]+r);p[0]=cl(p[0]-r);}}
static void lfv(u8*restrict p,int s,int L){for(int i=0;i<8;i++){int r=(p[i-2*s]-3*p[i-s]+3*p[i]-p[i+s]+4)>>3;int a=r<0?-r:r,b=2*L-a;b=b<0?0:b;int m=a<b?a:b;r=r<0?-m:m;p[i-s]=cl(p[i-s]+r);p[i]=cl(p[i]-r);}}
#define T_EOB 0x80000000u
static int push(Th*t,u32 v){if(t->ntok>=t->ctok){t->bad=1;return 0;}t->tok[t->ntok++]=v;return 1;}
int th_packet(Th*t,const u8*p,int n){if(n<=0)return 0;Bits B,*b=&B;bopen(b,p,n);if(get(b,1))return 0;int inter=get(b,1),qi[3],nq=1;qi[0]=get(b,6);while(nq<3&&get(b,1))qi[nq++]=get(b,6);if(!inter)get(b,3);t->bad=0;
 // which blocks are coded
 if(!inter){for(int i=0;i<3;i++){memset(t->pl[i].coded,1,t->pl[i].n);memset(t->pl[i].mode,1,t->pl[i].n);memset(t->pl[i].mv,0,2*t->pl[i].n);}}
 else{Run r={0};int nf=0;for(int i=0;i<t->nsb;i++){t->sb[i]=lbit(b,&r);nf+=!t->sb[i];}Run f={0};if(nf)for(int i=0;i<t->nsb;i++)if(!t->sb[i])t->sb[i]=lbit(b,&f)?2:0;Run s={0};int k=0;for(int i=0;i<3;i++){Plane*q=&t->pl[i];int sw=(q->bw+3)/4;for(int j=0;j<q->n;j++){int o=q->order[j],v=t->sb[k+(o/q->bw)/4*sw+(o%q->bw)/4];q->coded[o]=v==2?1:v?sbit(b,&s):0;}k+=t->sbn[i];}
  static const u8 A[6][8]={{3,4,2,0,1,5,6,7},{3,4,0,2,1,5,6,7},{3,2,4,0,1,5,6,7},{3,2,0,4,1,5,6,7},{0,3,4,2,1,5,6,7},{0,5,3,4,2,1,6,7}};u8 al[8];int ms=get(b,3);if(!ms)for(int i=0;i<8;i++)al[get(b,3)]=i;else if(ms<7)memcpy(al,A[ms-1],8);
  Plane*Y=&t->pl[0];for(int i=0;i<t->nmb;i++){int*o=t->mb[i].o,m=0;if(Y->coded[o[0]]|Y->coded[o[1]]|Y->coded[o[2]]|Y->coded[o[3]]){if(ms==7)m=get(b,3);else{int k=0;while(k<7&&get(b,1))k++;m=al[k]&7;}}for(int j=0;j<4;j++)Y->mode[o[j]]=m;}
  int raw=get(b,1),lx=0,ly=0,kx=0,ky=0;
#define RMV(x,y) do{if(raw){x=get(b,5);if(get(b,1))x=-x;y=get(b,5);if(get(b,1))y=-y;}else{x=mvc(b);y=mvc(b);}}while(0)
  for(int i=0;i<t->nmb;i++){int*o=t->mb[i].o,m=Y->mode[o[0]],x=0,y=0,cx,cy;if(m==7){int sx=0,sy=0,any=0,ax=0,ay=0;for(int j=0;j<4;j++){x=y=0;if(Y->coded[o[j]]){RMV(x,y);ax=x;ay=y;any=1;}Y->mv[o[j]][0]=x;Y->mv[o[j]][1]=y;sx+=x;sy+=y;}if(any){kx=lx;ky=ly;lx=ax;ly=ay;}cx=(sx-(sx<0)+2)>>2;cy=(sy-(sy<0)+2)>>2;}
   else{if(m==2){RMV(x,y);kx=lx;ky=ly;lx=x;ly=y;}else if(m==6)RMV(x,y);else if(m==3){x=lx;y=ly;}else if(m==4){x=kx;y=ky;kx=lx;ky=ly;lx=x;ly=y;}cx=x;cy=y;for(int j=0;j<4;j++){Y->mv[o[j]][0]=x;Y->mv[o[j]][1]=y;}}
   int c=o[0]/Y->bw/2*t->pl[1].bw+o[0]%Y->bw/2;for(int k=1;k<3;k++){t->pl[k].mode[c]=m;t->pl[k].mv[c][0]=cx;t->pl[k].mv[c][1]=cy;}}}
 int nc[3];for(int i=0;i<3;i++){Plane*q=&t->pl[i];int k=0;for(int j=0;j<q->n;j++)k+=q->coded[j];nc[i]=k;memset(q->qii,0,q->n);}
 for(int z=0;z<nq-1;z++){Run r={0};for(int i=0;i<3;i++){Plane*q=&t->pl[i];for(int j=0;j<q->n;j++){int o=q->order[j];if(q->coded[o]&&q->qii[o]==z)q->qii[o]+=lbit(b,&r);}}}
 // coefficients: one list of tokens for every plane and position
 int cnt[3][130];memset(cnt,0,sizeof cnt);for(int i=0;i<3;i++)cnt[i][0]=nc[i];u32 pos[3][64];t->ntok=0;int eob=0,hl=0,hc=0;
 for(int ti=0;ti<64;ti++){if(ti<2){hl=get(b,4);hc=get(b,4);}int g=(!ti?0:ti<6?1:ti<15?2:ti<28?3:4)*16;for(int i=0;i<3;i++){pos[i][ti]=t->ntok;int k=cnt[i][ti];const Huf*h=&t->huf[g+(i?hc:hl)];while(k>0){if(eob){int u=eob<k?eob:k;if(!push(t,T_EOB|u))return -1;eob-=u;k-=u;continue;}if(b->n<48)fill(b);u32 l=h->lut[b->v>>54];int tk;if(l&0x8000){b->v<<=10;b->n-=10;int x=l&0x7fff;while(x>=0)x=h->k[x][get(b,1)];tk=~x;if(b->n<32)fill(b);}else{b->v<<=l>>8;b->n-=l>>8;tk=l&31;}
   int v=0,r=0,sg;if(tk<7){switch(tk){case 0:eob=1;break;case 1:eob=2;break;case 2:eob=3;break;case 3:eob=4+get(b,2);break;case 4:eob=8+get(b,3);break;case 5:eob=16+get(b,4);break;default:eob=get(b,12);if(!eob)eob=1<<30;}continue;}
   if(tk<9){r=get(b,tk==7?3:6)+1;int e=ti+r;if(e>64)e=64;cnt[i][e]++;push(t,(u32)(e-ti)<<16);k--;if(t->bad)return -1;continue;}
   if(tk<13)v=(tk-9)/2+1,v=tk&1?v:-v;else{sg=get(b,1);if(tk<17)v=tk-10;else if(tk<23){static const u8 X[6]={1,2,3,4,5,9},S[6]={7,9,13,21,37,69};v=S[tk-17]+get(b,X[tk-17]);}else if(tk<28){r=tk-22;v=1;}else if(tk==28){r=6+get(b,2);v=1;}else if(tk==29){r=10+get(b,3);v=1;}else if(tk==30){v=2+get(b,1);r=1;}else{v=2+get(b,1);r=2+get(b,1);}if(sg)v=-v;}
   if(ti+r>63)r=63-ti;cnt[i][ti+r+1]++;if(!push(t,(u32)(r+1)<<16|(u16)v))return -1;k--;}}}
 if(b->over>16)t->bad=1;
 u8*cur=t->buf[t->cur],*ref[3]={cur,t->buf[t->prev],t->buf[t->gold]};static const u8 RF[8]={1,0,1,1,1,2,2,1};int L=t->lim[qi[0]];
 for(int i=0;i<3;i++){Plane*q=&t->pl[i];u32*ps=pos[i];int bw=q->bw,st=q->stride;
  // DC values first: they are predicted from neighbours in picture order
  for(int j=0;j<q->n;j++){int o=q->order[j];if(!q->coded[o])continue;u32*e=&t->tok[ps[0]],v=*e;q->dc[o]=0;if(v&T_EOB){q->ti[o]=255;if(!((*e-=1)&0x7fffffff))ps[0]++;}else{ps[0]++;int a=v>>16&255;q->ti[o]=a;if(a==1)q->dc[o]=(s16)v;else q->c0[o]=(s16)v;}}
  int last[3]={0};for(int y=0,o=0;y<q->bh;y++)for(int x=0;x<bw;x++,o++){if(!q->coded[o])continue;int f=RF[q->mode[o]],m=0,l=0,ul=0,u=0,ur=0;
#define NB(c,k,bit,var) if((c)&&q->coded[k]&&RF[q->mode[k]]==f){m|=bit;var=q->dc[k];}
   NB(x>0,o-1,1,l)NB(x>0&&y>0,o-bw-1,2,ul)NB(y>0,o-bw,4,u)NB(y>0&&x<bw-1,o-bw+1,8,ur)int d;switch(m){case 0:d=last[f];break;case 1:case 3:d=l;break;case 2:d=ul;break;case 4:case 6:case 12:d=u;break;case 5:d=(l+u)/2;break;case 8:d=ur;break;case 9:case 11:case 13:d=(75*l+53*ur)/128;break;case 10:d=(ul+ur)/2;break;case 14:d=(3*(ul+ur)+10*u)/16;break;default:d=(29*(l+u)-26*ul)/32;if(abs(d-u)>128)d=u;else if(abs(d-l)>128)d=l;else if(abs(d-ul)>128)d=ul;}
   q->dc[o]=last[f]=(s16)(q->dc[o]+d);}
  for(int j=0;j<q->n;j++){int o=q->order[j];size_t at=q->off+(size_t)(o/bw)*8*st+(o%bw)*8;u8*d=cur+at;if(!q->coded[o]){const u8*s=ref[1]+at;for(int y=0;y<8;y++,d+=st,s+=st)memcpy(d,s,8);continue;}
   int m=q->mode[o],a=m!=1,ti=q->ti[o],nz;s16 c[64];memset(c,0,128);const u16*Q=t->q[qi[q->qii[o]]][a][i];if(ti==255)nz=0;else{nz=ti;int w=ti;if(ti>1&&q->c0[o])c[ZZ[ti-1]]=q->c0[o]*Q[ZZ[ti-1]];
     while(w<64){u32*e=&t->tok[ps[w]],v=*e;if(v&T_EOB){if(!((*e-=1)&0x7fffffff))ps[w]++;break;}ps[w]++;w+=v>>16&255;if((s16)v)c[ZZ[w-1]]=(s16)v*Q[ZZ[w-1]];}nz=w;}
   s16 r[64];int dc=q->dc[o]*t->q[qi[0]][a][i][0];if(nz<2){int v=(s16)((dc+15)>>5);for(int k=0;k<64;k++)r[k]=v;}else{c[0]=dc;idct(c,r);}
   if(!a){for(int y=0;y<8;y++)for(int x=0;x<8;x++)d[y*st+x]=cl(128+r[y*8+x]);continue;}
   const u8*s=ref[RF[m]]+at;int mx=q->mv[o][0],my=q->mv[o][1],dv=i?4:2;int ox=mx/dv,oy=my/dv,fx=mx%dv,fy=my%dv;s+=oy*st+ox;
   if(fx||fy){const u8*s2=s+(fy>0?st:fy<0?-st:0)+(fx>0)-(fx<0);for(int y=0;y<8;y++)for(int x=0;x<8;x++)d[y*st+x]=cl(((s[y*st+x]+s2[y*st+x])>>1)+r[y*8+x]);}else for(int y=0;y<8;y++)for(int x=0;x<8;x++)d[y*st+x]=cl(s[y*st+x]+r[y*8+x]);}
  if(L)for(int y=0,o=0;y<q->bh;y++)for(int x=0;x<bw;x++,o++){if(!q->coded[o])continue;u8*d=cur+q->off+(size_t)y*8*st+x*8;if(x)lfh(d,st,L);if(y)lfv(d,st,L);if(x<bw-1&&!q->coded[o+1])lfh(d+8,st,L);if(y<q->bh-1&&!q->coded[o+bw])lfv(d+8*st,st,L);}
  u8*d=cur+q->off;int w=bw*8;for(int y=0;y<q->h;y++,d+=st){memset(d-PAD,d[0],PAD);memset(d+w,d[w-1],PAD);}d=cur+q->off-PAD;for(int y=1;y<=PAD;y++){memcpy(d-(size_t)y*st,d,st);memcpy(d+(size_t)(q->h-1+y)*st,d+(size_t)(q->h-1)*st,st);}}
 t->prev=t->cur;if(!inter)t->gold=t->cur;for(int i=0;i<3;i++)if(i!=t->prev&&i!=t->gold)t->cur=i;return t->bad?-1:1;}
