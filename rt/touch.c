// Touch layout and touch -> controller mapping. Units: screen height = 1, x from the left.
#include "rt.h"
#include <math.h>
#include <string.h>
int g_ntb0;static float W=16.f/9;
static struct{float x,y,r;int ic,right;u16 bit;}B[]={
 {.30f,.84f,.085f,0,1,0x1000},{.13f,.67f,.085f,1,1,0x2000},{.47f,.67f,.085f,2,1,0x4000},{.30f,.50f,.085f,3,1,0x8000},
 {.30f,.17f,.065f,4,1,0x100},{.12f,.17f,.065f,5,1,0x200},{.47f,.33f,.075f,6,1,0},{.12f,.40f,.085f,7,1,0},
 {.60f,.88f,.055f,8,0,0x40},{.60f,.88f,.055f,9,1,0x80},{-.09f,.07f,.05f,11,2,0x20},{.09f,.07f,.05f,10,2,0x10},
 {.14f,.27f,.048f,14,0,1},{.14f,.43f,.048f,15,0,2},{.06f,.35f,.048f,16,0,4},{.22f,.35f,.048f,17,0,8}};
#define NB 16
static float SX=.33f,SY=.70f,SR=.17f,DB[NB+1][3];static int dbset;struct Cfg g_cfg={720,1,0,1,1,44,100,100,0,0,0,1,0,2};
// layout editing: item i (16 = stick) at screen position, radius. Positions stay tied to the edge the button belongs to
static void defs(void){if(dbset)return;dbset=1;for(int i=0;i<NB;i++){DB[i][0]=B[i].x;DB[i][1]=B[i].y;DB[i][2]=B[i].r;}DB[NB][0]=SX;DB[NB][1]=SY;DB[NB][2]=SR;}
void tb_get(int i,float*x,float*y,float*r){defs();if(i==NB){*x=SX;*y=SY;*r=SR;}else{*x=B[i].right==2?W/2+B[i].x:B[i].right?W-B[i].x:B[i].x;*y=B[i].y;*r=B[i].r;}}
void tb_set(int i,float x,float y,float r){defs();float lo=.03f,hi=.25f;r=r<lo?lo:r>hi?hi:r;x=x<r*.5f?r*.5f:x>W-r*.5f?W-r*.5f:x;y=y<r*.5f?r*.5f:y>1-r*.5f?1-r*.5f:y;if(i==NB){SX=x;SY=y;SR=r;}else{B[i].x=B[i].right==2?x-W/2:B[i].right?W-x:x;B[i].y=y;B[i].r=r;}}
int tb_icon(int i){return i==NB?12:B[i].ic;}
void tb_reset(void){defs();for(int i=0;i<NB;i++){B[i].x=DB[i][0];B[i].y=DB[i][1];B[i].r=DB[i][2];}SX=DB[NB][0];SY=DB[NB][1];SR=DB[NB][2];}
static const char*CK[]={"height","fastgpu","limit","show","fps","opacity","size","camera","frametime","gpuload","cpuload","overlay","gputimes","snapmode"};
void cfg_load(const char*dir){defs();char p[600];snprintf(p,600,"%s/port.cfg",dir);FILE*f=fopen(p,"r");if(!f)return;char l[200],k[40];while(fgets(l,200,f)){float a,b,r;int i,v;if(sscanf(l,"button %d %f %f %f",&i,&a,&b,&r)==4&&i>=0&&i<=NB&&r>.02f&&r<.3f&&a>-3&&a<3&&b>=0&&b<=1){if(i==NB){SX=a;SY=b;SR=r;}else{B[i].x=a;B[i].y=b;B[i].r=r;}}else if(sscanf(l,"%39s %d",k,&v)==2)for(i=0;i<14;i++)if(!strcmp(k,CK[i]))((int*)&g_cfg)[i]=v;}fclose(f);
 struct Cfg*c=&g_cfg;if(c->height!=600&&c->height!=1080)c->height=720;if(c->opacity<0||c->opacity>100)c->opacity=44;if(c->size<50||c->size>200)c->size=100;if(c->camera<20||c->camera>300)c->camera=100;if(c->qmode<0||c->qmode>2)c->qmode=2;if(c->limit!=30&&c->limit!=60)c->limit=0;}
void cfg_save(const char*dir){char p[600],t[620];snprintf(p,600,"%s/port.cfg",dir);snprintf(t,620,"%s.tmp",p);FILE*f=fopen(t,"w");if(!f)return;for(int i=0;i<14;i++)fprintf(f,"%s %d\n",CK[i],((int*)&g_cfg)[i]);for(int i=0;i<NB;i++)fprintf(f,"button %d %.4f %.4f %.4f\n",i,B[i].x,B[i].y,B[i].r);fprintf(f,"button %d %.4f %.4f %.4f\n",NB,SX,SY,SR);if(!fclose(f))rename(t,p);}
void tb_width(float w){W=w;}
static struct{int id,what;float x0,y0,x,y;}T[10];static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;static struct Pad tp;static float camx,camy;
void tb_layout(void){W=(float)g_w/g_h;g_ntb=0;float z=g_cfg.size/100.f;for(int i=0;i<NB;i++){struct TB b={B[i].right==2?W/2+B[i].x:B[i].right?W-B[i].x:B[i].x,B[i].y,B[i].r*z,B[i].ic,0};g_tb[g_ntb++]=b;}g_tb[g_ntb++]=(struct TB){SX,SY,SR*z,12,0};g_tb[g_ntb++]=(struct TB){SX,SY,SR*.41f*z,13,0};}
static s16 ax(float v){v=v<-1?-1:v>1?1:v;return (s16)(v*32767);}
#define SZ (SR*g_cfg.size/100.f)
static void upd(void){struct Pad p={0};int on[NB]={0};float kx=0,ky=0;for(int i=0;i<10;i++)if(T[i].id){int w=T[i].what;if(w<NB){on[w]=1;p.b|=B[w].bit;if(w==6)p.lt=255;if(w==7)p.rt=255;}else if(w==NB){float dx=(T[i].x-T[i].x0)/(SZ*.8f),dy=(T[i].y-T[i].y0)/(SZ*.8f),l=sqrtf(dx*dx+dy*dy);if(l>1){dx/=l;dy/=l;}kx=dx;ky=dy;}}
 p.lx=ax(kx);p.ly=ax(-ky);tp=p;for(int i=0;i<NB&&i<g_ntb;i++)g_tb[i].on=on[i];if(g_ntb>NB+1){g_tb[NB+1].x=SX+kx*SZ*.7f;g_tb[NB+1].y=SY+ky*SZ*.7f;}}
// phase: 0 down, 1 move, 2 up, 3 cancel all
void touch_event(int phase,int id,float x,float y){pthread_mutex_lock(&m);x*=W; /* in: fractions of the screen */id++;if(phase==3)memset(T,0,sizeof T);else if(phase==0){int w=NB+1;float best=1.35f;for(int i=0;i<NB;i++){float dx=x-g_tb[i].x,dy=y-g_tb[i].y,d=sqrtf(dx*dx+dy*dy)/g_tb[i].r;if(d<best){best=d;w=i;}}if(w>NB&&x>SX-.6f&&x<SX+.6f&&y>SY-.25f-SZ+SR)w=NB;for(int i=0;i<10;i++)if(!T[i].id){T[i].id=id;T[i].what=w;T[i].x=T[i].x0=x;T[i].y=T[i].y0=y;if(w==NB){float dx=x-SX,dy=y-SY;if(dx*dx+dy*dy<SZ*SZ){T[i].x0=SX;T[i].y0=SY;}}break;}}
 else for(int i=0;i<10;i++)if(T[i].id==id){if(T[i].what>NB||T[i].what==7||T[i].what==2){camx+=x-T[i].x;camy+=y-T[i].y;}T[i].x=x;T[i].y=y;if(phase==2)T[i].id=0;}upd();pthread_mutex_unlock(&m);}
// once per frame: finger movement since last frame becomes right-stick deflection
void touch_pad(struct Pad*o){static float sx,sy;pthread_mutex_lock(&m);*o=tp;float k=45*g_cfg.camera/100.f;sx=sx*.5f+camx*k*.5f;sy=sy*.5f+camy*k*.5f;camx=camy=0;pthread_mutex_unlock(&m);if(fabsf(sx)>.02f||fabsf(sy)>.02f){o->rx=ax(sx);o->ry=ax(-sy);}}
