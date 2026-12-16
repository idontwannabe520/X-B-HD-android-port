// Start-up launcher: the look and the settings of the original launcher, drawn with GLES2 and driven by touch.
// Platform independent: the caller owns the GL context. Units: 720 = screen height.
#include "rt.h"
#include <GLES2/gl2.h>
#include <string.h>
#include <unistd.h>
#include "launcher.h"
#include "conv.h"
#include "driver.h"
static CvState cv;static int cvoff,warned; // cvoff: the player stopped it
#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>
#define ATLAS_IMPL
#include "atlas.h"
// ---- settings files ("block{ key:t=value }" text)
static char*slurp(const char*p){FILE*f=fopen(p,"rb");if(!f)return 0;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);char*s=malloc(n+1);n=fread(s,1,n,f);s[n]=0;fclose(f);return s;}
static int spill(const char*p,const char*s){char t[700];snprintf(t,700,"%s.tmp",p);FILE*f=fopen(t,"wb");if(!f)return 0;size_t n=strlen(s);int ok=fwrite(s,1,n,f)==n;ok&=!fflush(f);fsync(fileno(f));ok&=!fclose(f);if(ok)ok=!rename(t,p);if(!ok)unlink(t);return ok;}
static int idc(int c){return c=='_'||c=='-'||c=='/'||c=='.'||(c>='0'&&c<='9')||((c|32)>='a'&&(c|32)<='z');}
// finds key inside block path "a/b"; 1: value at [*a,*b), 2: block exists, insert at *a, 0: no such block
static int locate(char*s,const char*path,const char*key,char**a,char**b){int depth=0,ma=0;const char*c=path;char*p=s;while(*p){if(*p=='"'){for(p++;*p&&*p!='"'&&*p!='\n';p++);if(*p)p++;continue;}if(*p=='}'){if(depth)depth--;if(ma>depth){if(!*c){char*q=p;while(q>s&&(q[-1]==' '||q[-1]=='\t'))q--;*a=*b=q;return 2;}return 0;}p++;continue;}
  if(!idc(*p)){p++;continue;}char*w=p;while(idc(*p))p++;int n=p-w;char*q=p;while(*q==' '||*q=='\t'||*q=='\r'||*q=='\n')q++;
  if(*q=='{'){if(depth==ma&&*c){int l=strcspn(c,"/");if(l==n&&!strncmp(c,w,n)){ma++;c+=l;if(*c)c++;}}depth++;p=q+1;}
  else if(*p==':'){char*e=p+strcspn(p,"\r\n}"),*v=memchr(p,'=',e-p);if(v&&depth==ma&&!*c&&(int)strlen(key)==n&&!strncmp(key,w,n)){*a=v+1;*b=e;return 1;}p=v?v+1:e;if(v&&*p!='"')p=e;}}
 return 0;}
static int getv(char*s,const char*path,const char*key,char*o){char*a,*b;if(!s||locate(s,path,key,&a,&b)!=1)return 0;while(a<b&&(*a==' '||*a=='"'))a++;while(b>a&&(b[-1]==' '||b[-1]=='"'))b--;int n=b-a;if(n>60)n=60;memcpy(o,a,n);o[n]=0;return 1;}
static char*setv(char*s,const char*path,const char*key,char ty,const char*val){char*a,*b;int r=locate(s,path,key,&a,&b);char x[200];if(r==1)snprintf(x,200,ty=='t'?"\"%s\"":"%s",val);else if(r==2){int d=1;for(const char*c=path;*c;c++)d+=*c=='/';snprintf(x,200,ty=='t'?"%*s%s:%c=\"%s\"\n":"%*s%s:%c=%s\n",d*2,"",key,ty,val);}else{if(strchr(path,'/'))return s;int n=strlen(s);char*o=malloc(n+300);snprintf(o,n+300,ty=='t'?"%s\n%s{\n  %s:%c=\"%s\"\n}\n":"%s\n%s{\n  %s:%c=%s\n}\n",s,path,key,ty,val);free(s);return o;}
 int l=strlen(x),h=a-s;char*o=malloc(strlen(s)+l+2);memcpy(o,s,h);memcpy(o+h,x,l);strcpy(o+h+l,b);free(s);return o;}
// ---- options
enum{RES,AA,ANI,TEX,HDR,ADA,BUMP,DYN,PAR,SND,MUS,SFX,SPE,SHOW,SIZE,OPA,CAM,INVX,INVY,FPS,LIM,FT,GPU,CPU,HPOS,FAST,GTM,QM,NV,MOVE,RESET,PICK,OWN,CONV,DRV,DRVOFF};
static int V[NV];static const int DEF[NV]={720,0,4,2,1,0,1,1,1,1,70,100,100,1,100,44,100,0,0,1,0,0,0,0,1,1,0,2};
static const struct{int v;const char*sec,*key;char ty;int prof;}K[]={{AA,"directx","maxaa",'i',0},{ANI,"graphics","anisotropy",'i',0},{TEX,"graphics","texquality",'t',2},{HDR,"graphics","useHdr",'t',2},{ADA,"graphics","useAdaptation",'b',0},{BUMP,"graphics","bump",'b',0},{DYN,"graphics","dynlight",'b',1},{PAR,"graphics","parallax",'b',1},{SND,"sound","fmod_sound_enable",'b',0},{MUS,"sound","music_volume",'r',1},{SFX,"sound","sound_volume",'r',1},{SPE,"sound","speech_volume",'r',1},{INVX,"controls","invertX",'b',1},{INVY,"controls","invertY",'b',1}};
#define NK (int)(sizeof K/sizeof*K)
static const char*TQ[]={"low","medium","high"};
static int parse(int v,char ty,const char*s){if(v==TEX)return !strcmp(s,"low")?0:!strcmp(s,"medium")?1:2;if(v==HDR)return strcmp(s,"none")!=0;if(ty=='b')return !strcmp(s,"yes")||!strcmp(s,"true")||!strcmp(s,"on")||!strcmp(s,"1");if(ty=='r'){int x=(int)(atof(s)*100+.5);return x<0?0:x>100?100:x;}return atoi(s);}
static void fmtv(int v,char ty,char*o){if(v==TEX)strcpy(o,TQ[V[v]]);else if(v==HDR)strcpy(o,V[v]?"fake":"none");else if(ty=='b')strcpy(o,V[v]?"yes":"no");else if(ty=='r')sprintf(o,"%g",V[v]/100.);else sprintf(o,"%d",V[v]);}
static char dir[400],fp[3][500];
static int tab;static void loadgame(void);static char drvmsg[200];static void drv_load(void);static int adreno;void la_load(const char*root){snprintf(dir,400,"%s",root);snprintf(fp[0],500,"%s/settings.blk",root);snprintf(fp[1],500,"%s/userdata/XBlades/settings.blk",root);snprintf(fp[2],500,"%s/userdata/XBlades/profile.blk",root);memcpy(V,DEF,sizeof V);char c[500],t[64];snprintf(c,500,"%s/port.cfg",root);int first=access(c,F_OK)!=0;
 cfg_load(root);for(int f=0;f<3;f++){char*s=slurp(fp[f]);if(!s)continue;for(int i=0;i<NK;i++)if((f<2||K[i].prof)&&getv(s,f<2?K[i].sec:"settings/general",K[i].key,t))V[K[i].v]=parse(K[i].v,K[i].ty,t);free(s);}
 if(first)V[SND]=1;if(V[AA])V[AA]=4;V[RES]=g_cfg.height;V[SHOW]=g_cfg.show;V[SIZE]=g_cfg.size;V[OPA]=g_cfg.opacity;V[CAM]=g_cfg.camera;V[FPS]=g_cfg.fps;V[LIM]=g_cfg.limit;V[FT]=g_cfg.ftime;V[GPU]=g_cfg.gpu;V[CPU]=g_cfg.cpu;V[HPOS]=g_cfg.hudpos;V[FAST]=g_cfg.fast;V[GTM]=g_cfg.gputime;V[QM]=g_cfg.qmode;loadgame();drv_load();if(*drvmsg)tab=3;if(!la_ready())tab=4;}
static void pull(void){g_cfg.height=V[RES];g_cfg.show=V[SHOW];g_cfg.size=V[SIZE];g_cfg.opacity=V[OPA];g_cfg.camera=V[CAM];g_cfg.fps=V[FPS];g_cfg.limit=V[LIM];g_cfg.ftime=V[FT];g_cfg.gpu=V[GPU];g_cfg.cpu=V[CPU];g_cfg.hudpos=V[HPOS];g_cfg.fast=V[FAST];g_cfg.gputime=V[GTM];g_cfg.qmode=V[QM];}
void la_save(int w,int h){pull();cfg_save(dir);char r[40],t[64];sprintf(r,"%dx%d",w,h);for(int f=0;f<3;f++){char*s=slurp(fp[f]);if(!s)continue;char*old=strdup(s);if(f<2)s=setv(s,"video","resolution",'t',r);for(int i=0;i<NK;i++)if(f<2||K[i].prof){fmtv(K[i].v,K[i].ty,t);s=setv(s,f<2?K[i].sec:"settings/general",K[i].key,K[i].ty,t);}
  if(strcmp(s,old)){char b[520];snprintf(b,520,"%s.bak",fp[f]);if(access(b,F_OK))spill(b,old);if(!spill(fp[f],s))lg("could not save %s",fp[f]);}free(s);free(old);}}
// ---- drawing
static GLuint prog,tex[20],ftex,btex;static GLint uc,us;static int tw[20],th[20];static const u16*gly;static const u8*bin;static float W;
enum{PIC,C0,C1,C2,C3,TOP,BOT,LEF,RIG,BTN,BTNS,CHK,CHKY,PLATE,KNOB};
static GLuint mk(int w,int h,GLenum f,const void*d){GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexImage2D(GL_TEXTURE_2D,0,f,w,h,0,f,GL_UNSIGNED_BYTE,d);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);return t;}
void la_gl(const void*data){bin=data;{const char*r=(const char*)glGetString(GL_RENDERER);adreno=(r&&strstr(r,"Adreno"))||getenv("XB_ADRENO");lg("gpu: %s",r?r:"?");}glPixelStorei(GL_UNPACK_ALIGNMENT,1);const u8*p=bin+4;int n=*(u32*)bin;for(int i=0;i<n;i++){tw[i]=p[0]|p[1]<<8;th[i]=p[2]|p[3]<<8;tex[i]=mk(tw[i],th[i],GL_RGBA,p+4);p+=4+tw[i]*th[i]*4;}gly=(const u16*)p;ftex=mk(1024,512,GL_ALPHA,p+95*8);btex=mk(512,256,GL_ALPHA,atlas);
 const char*vs="attribute vec4 p;varying vec2 t;void main(){t=p.zw;gl_Position=vec4(p.xy,0.,1.);}",*fs="precision mediump float;varying vec2 t;uniform sampler2D s;uniform vec4 c;uniform float a;void main(){vec4 x=texture2D(s,t);gl_FragColor=a>1.5?c:a>.5?vec4(c.rgb,c.a*x.a):x*c;}";prog=glCreateProgram();for(int i=0;i<2;i++){GLuint o=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);glShaderSource(o,1,i?&fs:&vs,0);glCompileShader(o);GLint k;glGetShaderiv(o,GL_COMPILE_STATUS,&k);if(!k){char e[300];glGetShaderInfoLog(o,300,0,e);lg("launcher shader %s",e);}glAttachShader(prog,o);}glBindAttribLocation(prog,0,"p");glLinkProgram(prog);uc=glGetUniformLocation(prog,"c");us=glGetUniformLocation(prog,"a");}
static void quad(GLuint t,float x,float y,float w,float h,float u0,float v0,float u1,float v1,u32 c,int mode){float a=x/W*2-1,b=1-y/360,d=(x+w)/W*2-1,e=1-(y+h)/360;float q[]={a,b,u0,v0,d,b,u1,v0,a,e,u0,v1,d,e,u1,v1};glBindTexture(GL_TEXTURE_2D,t);glUniform4f(uc,(c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f,(c>>24)/255.f);glUniform1f(us,mode);glVertexAttribPointer(0,4,GL_FLOAT,0,0,q);glDrawArrays(GL_TRIANGLE_STRIP,0,4);}
static void img(int i,float x,float y,float w,float h){quad(tex[i],x,y,w,h,0,0,1,1,~0u,0);}
static void rect(float x,float y,float w,float h,u32 c){quad(ftex,x,y,w,h,0,0,1,1,c,2);}
static void img3(int i,float x,float y,float w,float h){float e=th[i]*.75f/tw[i],k=h*.75f;quad(tex[i],x,y,k,h,0,0,e,1,~0u,0);quad(tex[i],x+k,y,w-2*k,h,e,0,1-e,1,~0u,0);quad(tex[i],x+w-k,y,k,h,1-e,0,1,1,~0u,0);}
static float tlen(const char*s,float z){float w=0;for(;*s;s++)if(*s>=32&&*s<127)w+=gly[(*s-32)*4+3];return w*z/48;}
static void txt(const char*s,float x,float y,float z,u32 c){float k=z/48;for(;*s;s++){if(*s<32||*s>=127)continue;const u16*g=gly+(*s-32)*4;quad(ftex,x-6*k,y-2*k,g[2]*k,64*k,g[0]/1024.f,g[1]/512.f,(g[0]+g[2])/1024.f,(g[1]+64)/512.f,c,1);x+=g[3]*k;}}
static void ctxt(const char*s,float x,float y,float z,u32 c){txt(s,x-tlen(s,z)/2,y,z,c);}
// ---- pages
typedef struct{int v;const char*name;char ty;float x;int row;int lo,hi,st;}Row; // ty: c choice, k check, s slider, b button
static const char*TAB[]={"Graphics","Sound","Controls","Extras","Files"};
// ---- where the game files are
static char msg[200],cur[500],ent[400][120];static int nent,browse,hasown;static float scr,scr0,dy0;
static const char*sdcard(void){const char*e=getenv("XB_SD");return e?e:"/storage/emulated/0";}
// custom GPU driver (Adreno phones only)
static int adreno,drvmode;static char drvname[120],drvmsg[200];
static void drv_file(char*p,const char*n){snprintf(p,500,"%s/%s",dir,n);}
static void drv_load(void){char p[500],q[500],l[260];drv_file(p,"driver.txt");*drvname=0;drv_file(q,"driver_try");if(!access(q,F_OK)){unlink(q);if(!access(p,F_OK)){unlink(p);lg("custom driver switched off: the last start failed");snprintf(drvmsg,200,"The custom driver did not start last time, so the built-in one is used again.");}}FILE*f=fopen(p,"r");if(!f)return;if(fgets(l,260,f)&&fgets(drvname,120,f))drvname[strcspn(drvname,"\n")]=0;fclose(f);}
static void drv_pick(const char*zip){char so[120],nm[120],er[160],p[500];if(!drv_import(zip,plat_driverdir(),so,nm,er)){snprintf(msg,200,"%s",er);if(*so){drv_file(p,"driver.txt");unlink(p);*drvname=0;}return;}drv_file(p,"driver.txt");FILE*f=fopen(p,"w");int ok=f&&fprintf(f,"%s\n%s\n",so,nm)>0;if(f&&fclose(f))ok=0;if(!ok){snprintf(msg,200,"The choice could not be saved.");return;}snprintf(drvname,120,"%s",nm);*drvmsg=0;*msg=0;browse=0;drvmode=0;lg("custom driver %s: %s",so,nm);}
static int iszip(const char*s){int n=strlen(s);return n>4&&!strcasecmp(s+n-4,".zip");}
static int isdir(const char*p){struct stat s;return !stat(p,&s)&&S_ISDIR(s.st_mode);}
// 1: complete and the version this port was made from. Otherwise *why says what is wrong
int la_check(const char*d,const char**why){char p[700];snprintf(p,700,"%s/xblades.exe",d);FILE*f=fopen(p,"rb");if(!f){*why="xblades.exe is not in this folder.";return 0;}static u8 b[65536];u32 h=0x811c9dc5;size_t n=0,r;while((r=fread(b,1,sizeof b,f))>0){n+=r;for(size_t i=0;i<r;i++)h=(h^b[i])*0x01000193;}fclose(f);if(n!=XB_EXESIZE||h!=XB_EXEHASH){lg("exe %zu %08x",n,h);*why="This is a different version of the game. The GOG version of X-Blades HD is needed.";return 0;}
 static const char*need[]={"levels","res","gui","ui","sounds","music","compiledShaders"};static char w[100];for(int i=0;i<7;i++){snprintf(p,700,"%s/%s",d,need[i]);if(!isdir(p)){snprintf(w,100,"The folder \"%s\" is missing.",need[i]);*why=w;return 0;}}snprintf(p,700,"%s/ob.vromfs.bin",d);if(access(p,R_OK)){*why="ob.vromfs.bin is missing or cannot be read.";return 0;}return 1;}
static void savegame(void){char p[500];snprintf(p,500,"%s/gamedir.txt",dir);FILE*f=fopen(p,"w");if(f){fputs(g_game,f);fclose(f);}}
static int cmpe(const void*a,const void*b){return strcasecmp(a,b);}
static void chdir_(const char*p){snprintf(cur,500,"%s",p);nent=0;scr=0;DIR*d=opendir(cur);struct dirent*e;char q[700];if(d){while((e=readdir(d))&&nent<400){if(e->d_name[0]=='.')continue;snprintf(q,700,"%s/%s",cur,e->d_name);if(isdir(q)||(drvmode&&iszip(q)&&strlen(e->d_name)<119))snprintf(ent[nent++],120,"%s",e->d_name);}closedir(d);}qsort(ent,nent,120,cmpe);}
static int hasexe(const char*d){char p[700];snprintf(p,700,"%s/xblades.exe",d);return !access(p,F_OK);}
static void autoconv(void);static int use(const char*d){const char*w="";if(la_check(d,&w)){snprintf(g_game,500,"%s",d);savegame();snprintf(msg,200,"Game files found. Ready to play.");browse=0;cv_stop();cvoff=0;autoconv();return 1;}snprintf(msg,200,"%s",w);return 0;}
// looks for the game two folders deep in the phone's storage
static int findgame(void){char a[500],b[700];DIR*d=opendir(sdcard()),*k;struct dirent*e,*f;int ok=0;if(!d)return 0;while(!ok&&(e=readdir(d))){if(e->d_name[0]=='.'||!strcmp(e->d_name,"Android"))continue;snprintf(a,500,"%s/%s",sdcard(),e->d_name);if(hasexe(a)&&use(a)){ok=1;break;}if((k=opendir(a))){while((f=readdir(k))){if(f->d_name[0]=='.')continue;snprintf(b,700,"%s/%s",a,f->d_name);if(hasexe(b)&&use(b)){ok=1;break;}}closedir(k);}}closedir(d);return ok;}
static int asked;static void startdrv(void){if(!plat_storage(1)){asked=2;snprintf(drvmsg,200,"Allow access to files for X-Blades, then come back.");return;}drvmode=1;browse=1;*msg=0;*drvmsg=0;char p[500];snprintf(p,500,"%s/Download",sdcard());chdir_(isdir(p)?p:sdcard());}
static void startbrowse(void){drvmode=0;if(!plat_storage(1)){asked=1;snprintf(msg,200,"Allow access to files for X-Blades, then come back and tap this again.");return;}if(!*g_game&&findgame())return;browse=1;*msg=0;chdir_(sdcard());}
// back from the system's permission page
static void autoconv(void);void la_resume(void){if(asked&&plat_storage(0)){int a=asked;asked=0;*msg=0;if(a==2)startdrv();else startbrowse();}autoconv();}
int la_ready(void){return hasown||*g_game;}
static void loadgame(void){const char*w="";char p[500];hasown=la_check(dir,&w);snprintf(p,500,"%s/gamedir.txt",dir);FILE*f=fopen(p,"r");*g_game=0;if(f){if(!fgets(g_game,500,f))*g_game=0;fclose(f);}if(*g_game&&!la_check(g_game,&w)){snprintf(msg,200,"%s",plat_storage(0)?w:"Access to files is off. Tap \"Choose folder\" to allow it.");lg("game folder %s: %s",g_game,w);*g_game=0;}}
static const Row P0[]={{RES,"Resolution",'c',0,0},{AA,"Antialiasing",'c',0,1},{ANI,"Anisotropy",'c',0,2},{TEX,"Texture quality",'c',0,3},{HDR,"HDR",'k',0,4},{ADA,"Auto-exposure",'k',290,4},{DYN,"Dynamic lights",'k',580,4},{BUMP,"Bump",'k',0,5},{PAR,"Parallax",'k',290,5},{FAST,"Small textures",'k',580,5},{-1}},
 P1[]={{SND,"Sound",'k',0,0},{MUS,"Music volume",'s',0,1,0,100,5},{SFX,"Effects volume",'s',0,2,0,100,5},{SPE,"Speech volume",'s',0,3,0,100,5},{-1}},
 P2[]={{SIZE,"Button size",'s',0,0,50,200,5},{OPA,"Button visibility",'s',0,1,10,100,2},{CAM,"Camera speed",'s',0,2,20,300,10},{SHOW,"Show touch buttons",'k',0,3},{INVX,"Invert X",'k',420,3},{INVY,"Invert Y",'k',640,3},{MOVE,"Move buttons",'b',0,4},{-1}},
 P3[]={{FPS,"Show FPS counter",'k',0,0},{FT,"Show frame times",'k',420,0},{GPU,"Show GPU usage",'k',0,1},{CPU,"Show CPU usage",'k',420,1},{HPOS,"Position",'c',0,2},{LIM,"Frame rate limit",'c',0,3},{GTM,"GPU timing details",'k',0,4},{RESET,"Reset all",'b',420,4},{-1}},
 P3A[]={{FPS,"Show FPS counter",'k',0,0},{FT,"Show frame times",'k',420,0},{GPU,"Show GPU usage",'k',0,1},{CPU,"Show CPU usage",'k',420,1},{HPOS,"Position",'c',0,2},{LIM,"Frame rate limit",'c',0,3},{QM,"Snapdragon mode",'c',0,4},{DRV,"GPU driver",'b',0,5},{RESET,"Reset all",'b',330,5},{DRVOFF,"Use built-in",'b',660,5},{-1}},
 P4[]={{PICK,"Choose folder",'b',0,2},{OWN,"Use app files",'b',330,2},{CONV,"",'b',0,4},{-1}};
static const Row*PG[]={P0,P1,P2,P3,P4};
#define X0 70.f
#define TABW 168.f
#define Y0 136.f
#define RH 72.f
#define VX 330.f
#define VW 400.f
static void fit(const char*s,float x,float y,float z,u32 c,float w);static void list(void);static void drawbrowse(void);static int tab,edit,sel=-1,drag=-1,dragid=-1,pressed,confirm;static float gx,gy,dl;static const Row*ds;
static const char*vtext(int v,char*o){if(v==RES)sprintf(o,"%d x %d",la_width(V[v]),V[v]);else if(v==TEX)strcpy(o,TQ[V[v]]);else if(v==HPOS)strcpy(o,V[v]?"Top middle":"Top left");else if(v==QM)strcpy(o,V[v]==2?"Safest":V[v]?"Safe":"Fast");else if(v==LIM&&V[v])sprintf(o,"%d FPS",V[v]);else if(!V[v])strcpy(o,"Off");else sprintf(o,"%dX",V[v]);return o;}
static void cyc(int v,int d){static const int R[]={600,720,1080,0},A[]={0,4,-1},N[]={0,2,4,8,16,-1},T[]={0,1,2,-1},L[]={0,30,60,-1},HP[]={0,1,-1},QQ[]={0,1,2,-1};const int*l=v==QM?QQ:v==RES?R:v==AA?A:v==ANI?N:v==TEX?T:v==HPOS?HP:L;int n=0,at=0;while(l[n]!=-1&&!(v==RES&&!l[n])){if(l[n]==V[v])at=n;n++;}V[v]=l[(at+d+n)%n];}
static int aspW,aspH;int la_width(int h){int w=(int)((long long)h*aspW/aspH+4)/8*8,m=h*16/9/8*8;return w<m?m:w;}
void la_screen(int w,int h){aspW=w;aspH=h;W=720.f*w/h;tb_width((float)w/h);}
static float ry(int r){return Y0+r*RH;}
static void button(const char*s,float x,float y,float w,float h,int hot){img(hot?BTNS:BTN,x,y,w,h);ctxt(s,x+w/2,y+h*.5f-h*.21f,h*.36f,hot?0xfff68e56:~0u);}
#define RUNX X0
#define BY 612.f
#define RUNW 300.f
#define BH 81.f
static void icon(int i,float x,float y,float r,u32 c){quad(btex,x-r,y-r,2*r,2*r,(i%8)/8.f,(i/8)/4.f,(i%8+1)/8.f,(i/8+1)/4.f,c,1);}
void la_draw(int pw,int ph){if(tab==4||cv.running)cv_look(dir,g_game,&cv);glViewport(0,0,pw,ph);glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glUseProgram(prog);glEnableVertexAttribArray(0);float pwid=tw[PIC]*720.f/th[PIC];img(PIC,W-pwid,0,pwid,720);char o[64];
 if(edit){rect(0,0,W,720,0x90000000);u32 op=V[OPA]*255/100;for(int i=0;i<17;i++){float x,y,r;tb_get(i,&x,&y,&r);r*=V[SIZE]/100.f;u32 c=i==sel?0xffffa050u:op<<24|0xffffff;icon(tb_icon(i),x*720,y*720,r*720,c);if(i==16)icon(13,x*720,y*720,r*720*.41f,c);}
  float cx=W/2;ctxt("Drag a button to move it. Tap it to change its size.",cx,250,24,~0u);button("-",cx-330,300,150,BH,0);button("+",cx-165,300,150,BH,0);button("Reset",cx,300,180,BH,0);button("Done",cx+195,300,180,BH,0);if(sel<0){rect(cx-330,300,315,BH,0xa0000000);}return;}
 if(browse){drawbrowse();return;}float c=37;img(TOP,c,0,W-2*c,13);img(BOT,c,707,W-2*c,13);img(LEF,0,c,13,720-2*c);img(RIG,W-13,c,13,720-2*c);img(C0,0,0,c,c);img(C1,W-c,0,c,c);img(C2,0,720-c,c,c);img(C3,W-c,720-c,c,c);
 for(int i=0;i<5;i++){float x=X0+i*TABW;txt(TAB[i],x,58,29,i==tab?0xfff68e56:0xffc8c8c8);if(i==tab)rect(x,98,tlen(TAB[i],29),3,0xfff68e56);}if(tab==4)list();rect(X0,101,800,1,0x50ffffff);
 if(adreno)PG[3]=P3A;for(const Row*r=PG[tab];r->v>=0;r++){float y=ry(r->row),x=X0+r->x;if((r->v==OWN&&!hasown)||r->v==CONV||(r->v==DRVOFF&&!*drvname))continue;if(r->ty=='k'){img(V[r->v]?CHKY:CHK,x,y+12,71,42);txt(r->name,x+84,y+18,26,~0u);}else if(r->ty=='b'){const char*n=r->v==RESET&&confirm?"Tap again":r->name;button(n,x,y,300,70,r->v==RESET&&confirm);}
  else{txt(r->name,x,y+18,26,~0u);if(r->ty=='c'){img3(PLATE,X0+VX,y+6,VW,56);ctxt(vtext(r->v,o),X0+VX+VW/2,y+20,24,~0u);ctxt("<",X0+VX+56,y+18,28,0xfff68e56);ctxt(">",X0+VX+VW-56,y+18,28,0xfff68e56);}
   else{rect(X0+VX,y+31,VW,6,0x60ffffff);float k=(float)(V[r->v]-r->lo)/(r->hi-r->lo);rect(X0+VX,y+31,VW*k,6,0xfff68e56);img(KNOB,X0+VX+VW*k-21,y+5,42,58);sprintf(o,"%d%%",V[r->v]);txt(o,X0+VX+VW+34,y+18,26,~0u);}}}
 if(tab==0)txt("Higher settings look sharper but may drop below 60 FPS.",X0,ry(6)+4,19,0xffa8a8a8);if(tab==3&&!adreno)txt("Game thread near 100%: the CPU is the limit. GPU near 100%: the graphics are.",X0,ry(5)+30,19,0xffa8a8a8);if(tab==3&&adreno){char t[260];if(*drvmsg)snprintf(t,260,"%s",drvmsg);else if(*drvname)snprintf(t,260,"Custom driver: %s",drvname);else snprintf(t,260,"Built-in driver in use. \"GPU driver\" loads another one, such as Turnip, from a .zip file.");fit(t,X0,ry(6)+4,19,0xffa8a8a8,1000);}
 if(cv.running&&tab!=4){char t[80];snprintf(t,80,"Converting cutscenes: %d%%",(int)(cv.part*100));txt(t,RUNX+2*RUNW+60,BY+22,20,0xffc8c8c8);}
 button("Run game",RUNX,BY-6,RUNW,BH,1);button("Exit",RUNX+RUNW+30,BY-6,RUNW,BH,0);}
static int in(float x,float y,float a,float b,float w,float h){return x>=a&&x<a+w&&y>=b&&y<b+h;}
static void slide(float x){float k=(x-X0-VX)/VW;k=k<0?0:k>1?1:k;int v=ds->lo+(int)((k*(ds->hi-ds->lo))/ds->st+.5f)*ds->st;V[ds->v]=v>ds->hi?ds->hi:v;}
#define BW (W-2*X0)
#define LH 62.f
static void fit(const char*s,float x,float y,float z,u32 c,float w){char b[300];snprintf(b,300,"%s",s);int n=strlen(b);if(tlen(b,z)>w){while(n>1&&tlen(b,z)>w-30){b[--n]=0;}strcat(b,"...");}txt(b,x,y,z,c);}
// cutscenes: converted once, here on the phone, from the player's copy
static void autoconv(void){if(cvoff||!la_ready())return;cv_look(dir,g_game,&cv);if(!cv.running&&cv.todo&&!cv.failed)cv_start(dir,g_game);}
int la_busy(void){return cv.running;}int la_adreno(void){return adreno;}
static void list(void){const char*a=*g_game?g_game:hasown?"The app's own folder":"Not chosen yet";txt("Game files:",X0,ry(0)+14,26,~0u);fit(a,X0,ry(0)+56,22,0xfff68e56,900);fit(*msg?msg:la_ready()?"Ready to play.":"Copy your X-Blades HD folder to the phone, then choose it here.",X0,ry(1)+34,21,0xffc8c8c8,1000);
 txt("Your copy is only read, never changed. Saves stay in the app.",X0,ry(5)+50,19,0xffa8a8a8);if(!la_ready())return;char t[200];float y=ry(3)+16;
 if(cv.running){snprintf(t,200,"Converting cutscenes: %d of %d done (%d%%). Keep the app open.",cv.ready,cv.ready+cv.todo,(int)(cv.part*100));rect(X0,y+36,700,8,0x60ffffff);rect(X0,y+36,700*cv.part,8,0xfff68e56);}
 else if(*cv.err)snprintf(t,200,"%s",cv.err);else if(cv.todo)snprintf(t,200,"Cutscenes: %d of %d converted. The others may stutter or freeze.",cv.ready,cv.ready+cv.todo);else if(cv.ready)snprintf(t,200,"Cutscenes: %d converted and ready.",cv.ready);else snprintf(t,200,"Cutscenes: no videos found. The game skips them.");fit(t,X0,y,21,0xffc8c8c8,1000);
 if(cv.running||cv.todo)button(cv.running?"Stop converting":"Convert videos",X0,ry(4)+6,300,70,0);}
static void drawbrowse(void){rect(0,0,W,720,0xe0000000);fit(cur,X0,30,26,0xfff68e56,BW-330);float y0=90,h=500;glEnable(GL_SCISSOR_TEST);GLint v[4];glGetIntegerv(GL_VIEWPORT,v);float k=v[3]/720.f;glScissor(0,(int)((720-y0-h)*k),v[2],(int)(h*k));for(int i=0;i<nent;i++){float y=y0+i*LH-scr;if(y<y0-LH||y>y0+h)continue;rect(X0,y+LH-2,BW,1,0x40ffffff);fit(ent[i],X0+14,y+14,26,~0u,BW-40);}glDisable(GL_SCISSOR_TEST);if(!nent)txt(drvmode?"No folders or .zip files in here.":"No folders in here.",X0+14,y0+14,24,0xffa8a8a8);
 fit(*msg?msg:drvmode?"Tap the driver package (.zip).":hasexe(cur)?"xblades.exe is here. Tap \"Use this folder\".":"Open the folder that holds xblades.exe.",X0,596,20,0xffc8c8c8,BW);if(!drvmode)button("Use this folder",X0,630,340,74,hasexe(cur));button("Cancel",X0+360,630,220,74,0);button("Up",W-X0-260,14,260,66,0);}
static int moved,pick_;
static void evbrowse(int ph,float x,float y){if(ph==0){dy0=y;scr0=scr;moved=0;pick_=0;if(!drvmode&&in(x,y,X0,620,340,100)){use(cur);return;}if(in(x,y,X0+360,620,220,100)){browse=0;drvmode=0;*msg=0;return;}if(in(x,y,W-X0-260,0,260,88)){*msg=0;char*s=strrchr(cur,'/');if(!strcmp(cur,sdcard())){chdir_("/storage");if(!nent)chdir_(sdcard());}else if(s&&s>cur&&strcmp(cur,"/storage")){*s=0;char t[500];strcpy(t,cur);chdir_(t);if(!strcmp(t,"/storage/emulated"))chdir_("/storage");}return;}if(y>=90&&y<590)pick_=1;}
 else if(ph==1&&pick_){float d=y-dy0;if(d>14||d<-14)moved=1;if(moved){float m=nent*LH-500;scr=scr0-d;if(scr>m)scr=m;if(scr<0)scr=0;}}
 else if(ph==2&&pick_&&!moved){int i=(int)((dy0-90+scr)/LH);if(i>=0&&i<nent){char t[700];*msg=0;if(!strcmp(cur,"/storage")&&!strcmp(ent[i],"emulated"))snprintf(t,700,"%s",sdcard());else snprintf(t,700,"%s/%s",cur,ent[i]);if(drvmode&&!isdir(t))drv_pick(t);else chdir_(t);}pick_=0;}}
int la_back(void){if(browse){evbrowse(0,W-X0-10,20);return 0;}if(edit){edit=0;pull();cfg_save(dir);return 0;}return 2;}
// returns 1: run, 2: exit. x,y are fractions of the screen; phase 0 down 1 move 2 up 3 cancel
int la_event(int ph,int id,float fx,float fy){float x=fx*W,y=fy*720;if(browse){static float ly;if(ph==3)pick_=0;else if(ph==2)evbrowse(2,x,ly);else if(ph==0||pick_){ly=y;evbrowse(ph,x,y);}dragid=-1;ds=0;drag=-1;return 0;}if(ph==3||(ph==2&&id==dragid)){drag=-1;dragid=-1;ds=0;return 0;}if(ph==0&&dragid>=0)return 0;
 if(ph==1){if(id!=dragid)return 0;if(ds)slide(x);else if(drag>=0){float a,b,r;if(dl<14){float dx=x-gx,dy=y-gy;dl=dx*dx+dy*dy>196?99:0;if(dl<14)return 0;gx=x;gy=y;return 0;}tb_get(drag,&a,&b,&r);tb_set(drag,a+(x-gx)/720,b+(y-gy)/720,r);gx=x;gy=y;}return 0;}
 if(ph)return 0;dragid=id;int cf=confirm;confirm=0;
 if(edit){float cx=W/2;if(in(x,y,cx-340,290,720,BH+20)){if(x>=cx+190){la_back();return 0;}if(x>=cx-8){tb_reset();sel=-1;return 0;}if(sel>=0){float a,b,r;tb_get(sel,&a,&b,&r);tb_set(sel,a,b,r*(x>=cx-172?1.1f:1/1.1f));}return 0;}
  float best=1.3f;int w=-1;for(int i=0;i<17;i++){float a,b,r;tb_get(i,&a,&b,&r);r*=V[SIZE]/100.f*720;a=a*720-x;b=b*720-y;float d=__builtin_sqrtf(a*a+b*b)/r;if(d<best){best=d;w=i;}}sel=drag=w;gx=x;gy=y;dl=0;return 0;}
 if(in(x,y,RUNX,BY-16,RUNW,BH+20)){pull();if(!la_ready()){tab=4;if(!*msg)snprintf(msg,200,"Choose the folder with your copy of X-Blades HD first.");return 0;}cv_look(dir,g_game,&cv);if(cv.running&&!warned){warned=1;tab=4;snprintf(msg,200,"Cutscenes are still converting. Tap \"Run game\" again to play now and do the rest later.");return 0;}return 1;}if(in(x,y,RUNX+RUNW+30,BY-16,RUNW,BH+20))return 2;if(y<118){for(int i=0;i<5;i++)if(in(x,y,X0+i*TABW-14,20,TABW,98))tab=i;return 0;}
 if(adreno)PG[3]=P3A;for(const Row*r=PG[tab];r->v>=0;r++){float ty=ry(r->row),tx=X0+r->x;if(y<ty||y>=ty+RH)continue;if(r->ty=='k'&&in(x,y,tx-10,ty,104+tlen(r->name,26),RH)){V[r->v]^=1;break;}if(r->ty=='b'&&in(x,y,tx,ty,300,RH)){if(r->v==DRV){if(adreno)startdrv();}else if(r->v==DRVOFF){if(adreno&&*drvname){char p[500];drv_file(p,"driver.txt");unlink(p);*drvname=*drvmsg=0;}}else if(r->v==CONV){if(cv.running){cvoff=1;cv_stop();}else if(la_ready()&&cv.todo){cvoff=0;cv_start(dir,g_game);}cv_look(dir,g_game,&cv);}else if(r->v==MOVE){edit=1;sel=-1;}else if(r->v==PICK)startbrowse();else if(r->v==OWN){if(hasown){cv_stop();*g_game=0;savegame();snprintf(msg,200,"Using the files inside the app's own folder.");}}else if(!cf)confirm=1;else{memcpy(V,DEF,sizeof V);tb_reset();}break;}if(r->ty=='c'&&x>=X0&&x<X0+VX+VW+20){if(x>=X0+VX)cyc(r->v,x<X0+VX+VW/2?-1:1);break;}if(r->ty=='s'&&in(x,y,X0+VX-40,ty,VW+80,RH)){ds=r;slide(x);break;}}
 return 0;}
