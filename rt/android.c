// Android shell: one native activity, no Java code of our own.
#define _GNU_SOURCE
#include "rt.h"
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <android/log.h>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include "font.h"
#include "launcher.h"
#include "conv.h"
#include <android/window.h>
#include <dlfcn.h>
extern ANativeWindow*shim_win;extern int shim_w,shim_h;
void touch_event(int phase,int id,float x,float y);void touch_pad(struct Pad*o);
static ANativeActivity*A;static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t cv=PTHREAD_COND_INITIALIZER;
static ANativeWindow*win;static int resized,epoch,inuse,started,wantstop,winw,winh,tapped,showing,busy;static char root[400];static struct Pad hw;static int padseen;
// ---- text screen, drawn by the CPU before the game owns the window
static int tw,th;static u8*tp;
static void show(ANativeWindow*w){EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);eglInitialize(d,0,0);EGLConfig cf;EGLint n=0;static const EGLint at[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};eglChooseConfig(d,at,&cf,1,&n);EGLSurface sf=eglCreateWindowSurface(d,cf,w,0);EGLContext cx=eglCreateContext(d,cf,0,ca);if(sf&&cx&&eglMakeCurrent(d,sf,sf,cx)){EGLint W,H;eglQuerySurface(d,sf,EGL_WIDTH,&W);eglQuerySurface(d,sf,EGL_HEIGHT,&H);glViewport(0,0,W,H);
 const char*vs="attribute vec2 p;varying vec2 t;void main(){t=vec2(p.x*.5+.5,.5-p.y*.5);gl_Position=vec4(p,0.,1.);}",*fs="precision mediump float;varying vec2 t;uniform sampler2D s;void main(){float a=texture2D(s,t).r;gl_FragColor=vec4(.06+a*.94,.06+a*.94,.12+a*.88,1.);}";GLuint P=glCreateProgram();for(int i=0;i<2;i++){GLuint o=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);glShaderSource(o,1,i?&fs:&vs,0);glCompileShader(o);glAttachShader(P,o);}glBindAttribLocation(P,0,"p");glLinkProgram(P);glUseProgram(P);
 GLuint T;glGenTextures(1,&T);glBindTexture(GL_TEXTURE_2D,T);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_LUMINANCE,tw,th,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,tp);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);static const float q[]={-1,-1,1,-1,-1,1,1,1};glVertexAttribPointer(0,2,GL_FLOAT,0,0,q);glEnableVertexAttribArray(0);glDrawArrays(GL_TRIANGLE_STRIP,0,4);eglSwapBuffers(d,sf);}
 eglMakeCurrent(d,0,0,0);if(cx)eglDestroyContext(d,cx);if(sf)eglDestroySurface(d,sf);eglReleaseThread();}
// drawn through EGL, whose surface is destroyed straight after: that releases the window so Vulkan can use it
static void text2(const char*s,int W,int tail){pthread_mutex_lock(&m);while(!win)pthread_cond_wait(&cv,&m);int a=winw,b=winh;if(a<b){int t=a;a=b;b=t;}tw=W;th=(int)((long long)W*b/a);tp=calloc(1,tw*th);int x0=56,cols=tail?2:1,cw=(tw-x0-16)/cols,rows=(th-20)/13,cc=cw/8-2,r=0,c=0,n=0;const char*st=s;
 if(tail){int cap=rows*2-3,head=0;const char*body=strstr(s,"\n\n");int tot=0;if(body){body+=2;for(const char*p=body;*p;p++){if(*p=='\n'||n>=cc){tot++;n=0;}if(*p!='\n')n++;}n=0;int skip=tot-cap;const char*p=body;while(skip>0&&*p){if(*p=='\n'||n>=cc){skip--;n=0;}if(*p!='\n')n++;p++;}n=0;for(const char*h=s;h<body-2&&head<200;h++,head++){int ch=(u8)*h-32;if(ch>=0&&ch<96)for(int j=0;j<13;j++)for(int i=0;i<8;i++)if(font8[ch*13+j]>>i&1&&x0+head*8+i<tw)tp[(10+j)*tw+x0+head*8+i]=255;}st=p;r=2;}}
 for(;*st;st++){if(*st=='\n'||n>=cc){n=0;r++;if(r>=rows){r=tail?2:0;if(++c>=cols)break;}if(*st=='\n')continue;}int ch=(u8)*st-32;if(ch>=0&&ch<96)for(int j=0;j<13;j++)for(int i=0;i<8;i++)if(font8[ch*13+j]>>i&1){int X=x0+c*cw+n*8+i,Y=10+r*13+j;if(X<tw&&Y<th)tp[Y*tw+X]=255;}n++;}
 show(win);free(tp);pthread_mutex_unlock(&m);}
static void text(const char*s){text2(s,900,0);}
static void waittap(void){pthread_mutex_lock(&m);tapped=0;showing=1;while(!tapped)pthread_cond_wait(&cv,&m);showing=0;pthread_mutex_unlock(&m);}
static void die(const char*s){text(s);waittap();_exit(1);}
// ---- called by the renderer each frame: blocks while the app is in the background
static void driver_ok(void);static int drvtry;void*plat_window(void){{static int n;if(drvtry&&++n==120)driver_ok();}pthread_mutex_lock(&m);if(wantstop||!win){if(inuse){inuse=0;shim_win=0;pthread_cond_broadcast(&cv);}while(!win)pthread_cond_wait(&cv,&m);}if(resized&&inuse){resized=0;epoch++;lg("window resized");}if(!inuse){inuse=1;resized=0;shim_win=win;epoch++;ANativeWindow_setBuffersGeometry(win,0,0,0);ANativeWindow_acquire(win);lg("window %d attached",epoch);}int e=epoch;pthread_mutex_unlock(&m);return (void*)(uintptr_t)(0x1000+e*16);}
void pad_poll(void){static int last=-1;extern int g_frame;if(last==g_frame)return;last=g_frame;struct Pad t;touch_pad(&t);pthread_mutex_lock(&m);if(padseen){t.b|=hw.b;if(hw.lt>t.lt)t.lt=hw.lt;if(hw.rt>t.rt)t.rt=hw.rt;if(hw.lx||hw.ly){t.lx=hw.lx;t.ly=hw.ly;}if(hw.rx||hw.ry){t.rx=hw.rx;t.ry=hw.ry;}}pthread_mutex_unlock(&m);g_pad=t;}
// ---- first run: unpack the game files next to the saves
static void mkdirs(char*p){for(char*k=p+1;*k;k++)if(*k=='/'){*k=0;mkdir(p,0770);*k='/';}}
static void unpack(void){AAsset*l=AAssetManager_open(A->assetManager,"files.txt",AASSET_MODE_BUFFER);if(!l)return;size_t n=AAsset_getLength(l);char*t=malloc(n+1);AAsset_read(l,t,n);t[n]=0;AAsset_close(l);long long tot=0,done=0;for(char*p=t;p&&*p;){long long z=strtoll(p,0,10);tot+=z;p=strchr(p,'\n');if(p)p++;}
 static char buf[1<<20];char*sv;int shown=-1;for(char*q=strtok_r(t,"\n",&sv);q;q=strtok_r(0,"\n",&sv)){char*nm;long long z=strtoll(q,&nm,10);nm++;char o[900],tmp[920];snprintf(o,900,"%s/%s",root,nm);struct stat st;int ok=!stat(o,&st)&&(st.st_size==z||!strcmp(nm,"settings.blk"));if(!ok){mkdirs(o);char an[900];snprintf(an,900,"game/%s",nm);AAsset*a=AAssetManager_open(A->assetManager,an,AASSET_MODE_STREAMING);if(!a){lg("asset missing %s",an);continue;}snprintf(tmp,920,"%s.tmp",o);FILE*f=fopen(tmp,"wb");int r,bad=!f;while(f&&(r=AAsset_read(a,buf,sizeof buf))>0)if(fwrite(buf,1,r,f)!=(size_t)r){bad=1;break;}AAsset_close(a);if(f&&fclose(f))bad=1;if(bad||rename(tmp,o)){char e[1200];snprintf(e,1200,"\nCould not write game files (%s).\n%s\n\nIs there enough free space? About %lld MB is needed.\nTap to close.",strerror(errno),o,tot>>20);die(e);}}
  done+=z;int pc=tot?done*100/tot:100;if(!ok&&pc!=shown){shown=pc;char e[200];snprintf(e,200,"\n\n   Preparing game files (first start only)...  %d%%",pc);text(e);}}free(t);}
// keep the game's resolution setting equal to the shape of this screen
void plat_audio_pause(int p);
// ---- shared storage: Android hands out this right on a system page, there is no pop-up for it
int plat_storage(int ask){JNIEnv*e=0;(*A->vm)->AttachCurrentThread(A->vm,&e,0);if(!e)return 0;jclass ec=(*e)->FindClass(e,"android/os/Environment");jmethodID mi=ec?(*e)->GetStaticMethodID(e,ec,"isExternalStorageManager","()Z"):0;int ok=mi&&(*e)->CallStaticBooleanMethod(e,ec,mi);
 if(!ok&&ask){jclass ic=(*e)->FindClass(e,"android/content/Intent"),uc=(*e)->FindClass(e,"android/net/Uri");jobject u=(*e)->CallStaticObjectMethod(e,uc,(*e)->GetStaticMethodID(e,uc,"parse","(Ljava/lang/String;)Landroid/net/Uri;"),(*e)->NewStringUTF(e,"package:com.xbladesport.game"));jmethodID start=(*e)->GetMethodID(e,(*e)->GetObjectClass(e,A->clazz),"startActivity","(Landroid/content/Intent;)V");
  jobject i=(*e)->NewObject(e,ic,(*e)->GetMethodID(e,ic,"<init>","(Ljava/lang/String;Landroid/net/Uri;)V"),(*e)->NewStringUTF(e,"android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION"),u);(*e)->CallVoidMethod(e,A->clazz,start,i);
  if((*e)->ExceptionCheck(e)){(*e)->ExceptionClear(e);i=(*e)->NewObject(e,ic,(*e)->GetMethodID(e,ic,"<init>","(Ljava/lang/String;)V"),(*e)->NewStringUTF(e,"android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION"));(*e)->CallVoidMethod(e,A->clazz,start,i);}}
 if((*e)->ExceptionCheck(e)){(*e)->ExceptionDescribe(e);(*e)->ExceptionClear(e);ok=0;}(*A->vm)->DetachCurrentThread(A->vm);lg("storage access %d",ok);return ok;}
// ---- custom GPU driver, loaded with adrenotools (kept in its own library, so phones that do not use it never touch it)
extern void*(*g_xbGipa)(void*,const char*);static int drvtry;
const char*plat_driverdir(void){static char p[500];snprintf(p,500,"%s/driver",A->internalDataPath);return p;}
static void driver_open(void){char p[500],so[130]="";snprintf(p,500,"%s/driver.txt",root);FILE*f=fopen(p,"r");if(!f)return;if(fgets(so,130,f))so[strcspn(so,"\r\n")]=0;fclose(f);if(!*so)return;snprintf(p,500,"%s/driver_try",root);int t=open(p,O_CREAT|O_WRONLY,0660);if(t>=0){fsync(t);close(t);}drvtry=1;
 Dl_info di;char lib[500]="",dd[520];if(dladdr((void*)driver_open,&di)&&di.dli_fname)snprintf(lib,500,"%s",di.dli_fname);char*s=strrchr(lib,'/');if(s)*s=0;snprintf(dd,520,"%s/",plat_driverdir());lg("custom driver %s, libraries in %s",so,lib);void*h=dlopen("libadreno.so",RTLD_NOW);if(!h){lg("custom driver: %s",dlerror());return;}
 void*(*o)(int,int,const char*,const char*,const char*,const char*,const char*,void**)=dlsym(h,"adrenotools_open_libvulkan");void*vk=o?o(RTLD_NOW,1,0,lib,dd,so,0,0):0;if(!vk){const char*e=dlerror();lg("custom driver was not loaded: %s",e?e:"?");return;}g_xbGipa=dlsym(vk,"vkGetInstanceProcAddr");lg("custom driver: %s",g_xbGipa?"loaded":"no entry point");}
static void driver_ok(void){char p[500];snprintf(p,500,"%s/driver_try",root);unlink(p);}
// ---- cut scenes are played from inside the package
int plat_video(const char*name,s64*off,s64*len){char p[300];snprintf(p,300,"video/%s",name);AAsset*a=AAssetManager_open(A->assetManager,p,AASSET_MODE_UNKNOWN);if(!a)return -1;off64_t o=0,l=0;int fd=AAsset_openFileDescriptor64(a,&o,&l);AAsset_close(a);*off=o;*len=l;if(fd<0)lg("video %s is packed wrong",name);return fd;}
// copies that earlier versions unpacked are no longer needed
static void tidyvideos(void){static const char*N[]={"topware","gaijin","00_intro","01_game_start","02_meet_light_one","03_defeat_light_one","04_dark_dream","05_trap","06_meet_friend","07_meet_dark_one","08_dark_one_escape","09_dark_temple","10_curse_transfer","11_dark_one_again","12_dark_friend","13_dark_friend_escape","14_before_final_battle","15_bad_ending","16_good_ending"};for(int i=0;i<19;i++){char p[600],n[60];struct stat st;snprintf(n,60,"%s.mp4",N[i]);snprintf(p,600,"%s/video/%s",root,n);if(stat(p,&st))continue;s64 o,l;int f=plat_video(n,&o,&l);if(f<0)continue;close(f);if(l>0&&!unlink(p))lg("removed duplicate %s",n);}}
// ---- launcher: owns the window through EGL until the player starts the game
static struct{int ph,id;float x,y;}Q[64];static int qn,lmode,regained;
static void qput(int ph,int id,float x,float y){pthread_mutex_lock(&m);if(ph==1&&qn&&Q[qn-1].ph==1&&Q[qn-1].id==id)qn--;if(qn<64){Q[qn].ph=ph;Q[qn].id=id;Q[qn].x=x;Q[qn++].y=y;}pthread_cond_broadcast(&cv);pthread_mutex_unlock(&m);}
static void tev(int ph,int id,float x,float y){if(lmode)qput(ph,id,x,y);else touch_event(ph,id,x,y);}
static int launcher(void){AAsset*a=AAssetManager_open(A->assetManager,"launcher.bin",AASSET_MODE_BUFFER);la_load(root);if(!a){lg("no launcher art");la_screen(shim_w,shim_h);return 1;}size_t n=AAsset_getLength(a);char*art=malloc(n);AAsset_read(a,art,n);AAsset_close(a);int res=0;lmode=1;
 while(!res){if(!res)la_resume();pthread_mutex_lock(&m);while(!win)pthread_cond_wait(&cv,&m);ANativeWindow*w=win;ANativeWindow_acquire(w);inuse=1;pthread_mutex_unlock(&m);
  EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);eglInitialize(d,0,0);EGLConfig cf;EGLint k=0;static const EGLint at[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};eglChooseConfig(d,at,&cf,1,&k);EGLSurface sf=eglCreateWindowSurface(d,cf,w,0);EGLContext cx=eglCreateContext(d,cf,0,ca);int ok=sf&&cx&&eglMakeCurrent(d,sf,sf,cx);if(ok)la_gl(art);else{lg("launcher: egl %x",eglGetError());la_screen(shim_w,shim_h);res=1;}
  for(int dirty=3,W=0,H=0;ok&&!res;){pthread_mutex_lock(&m);if(!qn&&!dirty&&!wantstop&&!resized&&!regained){struct timespec t;clock_gettime(CLOCK_REALTIME,&t);t.tv_sec+=1;pthread_cond_timedwait(&cv,&m,&t);}int stop=wantstop||!win,c=qn;typeof(Q[0]) e[64];memcpy(e,Q,sizeof e);qn=0;if(resized){resized=0;dirty=3;}if(regained){regained=0;dirty=3;pthread_mutex_unlock(&m);la_resume();}else pthread_mutex_unlock(&m);if(stop){la_event(3,0,0,0);break;}
   for(int i=0;i<c&&!res;i++){res=e[i].ph==10?(la_ready()?1:0):e[i].ph==11?la_back():la_event(e[i].ph,e[i].id,e[i].x,e[i].y);if(dirty<2)dirty=2;}
   {static int on;int b=la_busy();if(b!=on){on=b;ANativeActivity_setWindowFlags(A,b?AWINDOW_FLAG_KEEP_SCREEN_ON:0,b?0:AWINDOW_FLAG_KEEP_SCREEN_ON);if(dirty<2)dirty=2;}if(b&&!dirty)dirty=1;}
   if(res||!dirty)continue;dirty--;EGLint a1=0,b1=0;eglQuerySurface(d,sf,EGL_WIDTH,&a1);eglQuerySurface(d,sf,EGL_HEIGHT,&b1);if(a1!=W||b1!=H){W=a1;H=b1;if(W>H){shim_w=W;shim_h=H;}la_screen(W>H?W:H,W>H?H:W);lg("launcher %dx%d",W,H);}la_draw(W,H);if(!eglSwapBuffers(d,sf)){lg("launcher swap %x",eglGetError());usleep(50000);}}
  eglMakeCurrent(d,0,0,0);if(cx)eglDestroyContext(d,cx);if(sf)eglDestroySurface(d,sf);eglReleaseThread();pthread_mutex_lock(&m);inuse=0;pthread_cond_broadcast(&cv);pthread_mutex_unlock(&m);ANativeWindow_release(w);}
 lmode=0;free(art);return res;}
// keep the game (and the threads it starts) off the small, slow cores
#include <sched.h>
#include <sys/resource.h>
static void fastcores(void){long f[16]={0},lo=1L<<60,hi=0;int n=0;for(int i=0;i<16;i++){char p[90];snprintf(p,90,"/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq",i);FILE*h=fopen(p,"r");if(!h)break;fscanf(h,"%ld",&f[i]);fclose(h);n++;if(f[i]<lo)lo=f[i];if(f[i]>hi)hi=f[i];}cpu_set_t s;CPU_ZERO(&s);int k=0;for(int i=0;i<n;i++)if(f[i]>lo){CPU_SET(i,&s);k++;}int r=-9;if(hi>lo&&k>=3)r=sched_setaffinity(0,sizeof s,&s);int q=setpriority(PRIO_PROCESS,0,-6);lg("cores %d, slowest %ld, fastest %ld, using %d fast ones: %d, priority %d",n,lo,hi,k,r,q);}
static void*game(void*u){(void)u;char lp[500],pp[500],dm[500];snprintf(lp,500,"%s/log.txt",root);snprintf(pp,500,"%s/log_prev.txt",root);snprintf(dm,500,"%s/running",root);
 int crashed=!access(dm,F_OK);rename(lp,pp);int fd=open(lp,O_CREAT|O_TRUNC|O_WRONLY|O_APPEND,0660);if(fd>=0){dup2(fd,2);dup2(fd,1);}
 if(crashed){static char t[40000];FILE*f=fopen(pp,"rb");int n=sprintf(t,"THE LAST RUN STOPPED UNEXPECTEDLY. Please screenshot this for Claude, then tap to start again.\n\n");if(f){fseek(f,0,SEEK_END);long z=ftell(f);fseek(f,z>60000?z-60000:0,SEEK_SET);char l[600];while(fgets(l,600,f)){if(strstr(l,"MISSING")||strstr(l,"GetProcAddress")||strstr(l," : 1\n")||strstr(l," : 0\n"))continue;int k=strlen(l);if(n+k>39000){memmove(t+96,t+96+20000,n-96-20000);n-=20000;}memcpy(t+n,l,k);n+=k;}fclose(f);}t[n]=0;unlink(dm);text2(t,1500,1);waittap();}
 char b1[92]="",b2[92]="",b3[92]="";__system_property_get("ro.product.model",b1);__system_property_get("ro.build.version.release",b2);__system_property_get("ro.hardware",b3);lg("X-Blades port: %s Android %s %s, page %ld",b1,b2,b3,sysconf(_SC_PAGESIZE));
 pthread_mutex_lock(&m);while(!win)pthread_cond_wait(&cv,&m);int W=winw,H=winh;pthread_mutex_unlock(&m);if(W<H){int t=W;W=H;H=t;}g_h=720;g_w=(int)((long long)720*W/H+4)/8*8;if(g_w<1280)g_w=1280;shim_w=W;shim_h=H;lg("screen %dx%d, game %dx%d",W,H,g_w,g_h);
 unpack();tidyvideos();{int q=launcher();cv_stop();g_h=g_cfg.height;g_w=la_width(g_h);la_save(g_w,g_h);if(q==2)_exit(0);if(!la_ready())die("\nThe game files are missing.\nTap to close.");lg("game files: %s",*g_game?g_game:"own folder");}char ud[500];snprintf(ud,500,"%s/userdata",root);mkdir(ud,0770);tb_layout();g_overlay=1;lg("options: %dx%d limit %d fps %d",g_w,g_h,g_cfg.limit,g_cfg.fps);
 chdir(root);setenv("DXVK_LOG_LEVEL","info",1);if(g_cfg.fast)setenv("XB_ASTC","1",1);{char dt[500];snprintf(dt,500,"%s/driver.txt",root);int q=access(dt,F_OK)?g_cfg.qmode:0;if(la_adreno()){lg("snapdragon mode %d",q);if(q>=1){setenv("XB_OLDGFX","1",1);setenv("XB_NOSPLIT","1",1);}if(q>=2)setenv("XB_NOUBWC","1",1);}}setenv("DXVK_LOG_PATH","none",1);setenv("DXVK_STATE_CACHE_PATH",root,1);{char h[200];sprintf(h,"%s%s%s%s%sposx=%d",g_cfg.fps?"fps,":"",g_cfg.ftime?"frametimes,":"",g_cfg.gpu?"gpuload,":"",g_cfg.cpu?"cpuload,":"",g_cfg.gputime?"gputimes,":"",g_cfg.hudpos?shim_w*585/1000:8);if(g_cfg.gputime)setenv("XB_GPUTIME","1",1);if(g_cfg.fps|g_cfg.ftime|g_cfg.gpu|g_cfg.cpu|g_cfg.gputime)setenv("DXVK_HUD",h,1);}if(g_cfg.limit){char l[8];sprintf(l,"%d",g_cfg.limit);setenv("DXVK_FRAME_RATE",l,1);}
 fastcores();driver_open();int k=open(dm,O_CREAT|O_WRONLY,0660);if(k>=0)close(k);game_main(root,0);unlink(dm);_exit(0);}
void plat_clean_exit(void){char dm[500];snprintf(dm,500,"%s/running",root);unlink(dm);}
// ---- input
static void key(int k,int dn){if(lmode){if(dn&&(k==AKEYCODE_BUTTON_A||k==AKEYCODE_BUTTON_START))qput(10,0,0,0);return;}static const struct{int k;u16 b;}t[]={{AKEYCODE_BUTTON_A,0x1000},{AKEYCODE_BUTTON_B,0x2000},{AKEYCODE_BUTTON_X,0x4000},{AKEYCODE_BUTTON_Y,0x8000},{AKEYCODE_BUTTON_L1,0x100},{AKEYCODE_BUTTON_R1,0x200},{AKEYCODE_BUTTON_THUMBL,0x40},{AKEYCODE_BUTTON_THUMBR,0x80},{AKEYCODE_BUTTON_START,0x10},{AKEYCODE_BUTTON_SELECT,0x20},{AKEYCODE_DPAD_UP,1},{AKEYCODE_DPAD_DOWN,2},{AKEYCODE_DPAD_LEFT,4},{AKEYCODE_DPAD_RIGHT,8}};pthread_mutex_lock(&m);padseen=1;for(int i=0;i<14;i++)if(t[i].k==k){if(dn)hw.b|=t[i].b;else hw.b&=~t[i].b;}if(k==AKEYCODE_BUTTON_L2)hw.lt=dn?255:0;if(k==AKEYCODE_BUTTON_R2)hw.rt=dn?255:0;pthread_mutex_unlock(&m);}
static s16 ax(float v){if(v<.12f&&v>-.12f)return 0;v=v<-1?-1:v>1?1:v;return (s16)(v*32767);}
static void viewsize(float*w,float*h){static jobject v;static jmethodID gw,gh;JNIEnv*e=A->env;if(!v){jclass c=(*e)->GetObjectClass(e,A->clazz);jobject wn=(*e)->CallObjectMethod(e,A->clazz,(*e)->GetMethodID(e,c,"getWindow","()Landroid/view/Window;"));jobject l=(*e)->CallObjectMethod(e,wn,(*e)->GetMethodID(e,(*e)->GetObjectClass(e,wn),"getDecorView","()Landroid/view/View;"));v=(*e)->NewGlobalRef(e,l);jclass vc=(*e)->GetObjectClass(e,v);gw=(*e)->GetMethodID(e,vc,"getWidth","()I");gh=(*e)->GetMethodID(e,vc,"getHeight","()I");}
 int a=(*e)->CallIntMethod(e,v,gw),b=(*e)->CallIntMethod(e,v,gh);static int la,lb;if(a!=la||b!=lb){la=a;lb=b;lg("view %dx%d, window %dx%d",a,b,winw,winh);}*w=a>0?a:winw;*h=b>0?b:winh;}
static int onin(int fd,int ev,void*d){(void)fd;(void)ev;AInputQueue*q=d;AInputEvent*e;while(AInputQueue_getEvent(q,&e)>=0){if(AInputQueue_preDispatchEvent(q,e))continue;int h=0,src=AInputEvent_getSource(e);
 if(AInputEvent_getType(e)==AINPUT_EVENT_TYPE_KEY){int k=AKeyEvent_getKeyCode(e),a=AKeyEvent_getAction(e);if(k==AKEYCODE_BACK){if(lmode){if(!a)qput(11,0,0,0);}else if((src&AINPUT_SOURCE_GAMEPAD)==AINPUT_SOURCE_GAMEPAD)key(AKEYCODE_BUTTON_B,a==0);else key(AKEYCODE_BUTTON_START,a==0);h=1;}else if(a<2&&((k>=AKEYCODE_BUTTON_A&&k<=AKEYCODE_BUTTON_MODE)||(k>=AKEYCODE_DPAD_UP&&k<=AKEYCODE_DPAD_RIGHT))){key(k,a==0);h=1;}}
 else if((src&AINPUT_SOURCE_JOYSTICK)==AINPUT_SOURCE_JOYSTICK){
#define AX(n) AMotionEvent_getAxisValue(e,AMOTION_EVENT_AXIS_##n,0)
  pthread_mutex_lock(&m);padseen=1;hw.lx=ax(AX(X));hw.ly=ax(-AX(Y));hw.rx=ax(AX(Z));hw.ry=ax(-AX(RZ));float l=AX(LTRIGGER),r=AX(RTRIGGER);if(AX(BRAKE)>l)l=AX(BRAKE);if(AX(GAS)>r)r=AX(GAS);hw.lt=l*255;hw.rt=r*255;float x=AX(HAT_X),y=AX(HAT_Y);hw.b=(hw.b&~15)|(y<-.5f)|(y>.5f)<<1|(x<-.5f)<<2|(x>.5f)<<3;pthread_mutex_unlock(&m);h=1;}
 else{int a=AMotionEvent_getAction(e),w=a&255,ix=a>>8&255,n=AMotionEvent_getPointerCount(e);float sx,sy;viewsize(&sx,&sy);
#define PT(i) AMotionEvent_getPointerId(e,i),AMotionEvent_getX(e,i)/sx,AMotionEvent_getY(e,i)/sy
  if(w==0||w==5)tev(0,PT(ix));else if(w==2)for(int i=0;i<n;i++)tev(1,PT(i));else if(w==1||w==6)tev(2,PT(ix));else if(w==3)tev(3,0,0,0);if(w==1){pthread_mutex_lock(&m);if(showing){tapped=1;pthread_cond_broadcast(&cv);}pthread_mutex_unlock(&m);}h=1;}
 AInputQueue_finishEvent(q,e,h);}return 1;}
static void qnew(ANativeActivity*a,AInputQueue*q){(void)a;AInputQueue_attachLooper(q,ALooper_forThread(),ALOOPER_POLL_CALLBACK,onin,q);}static void qdel(ANativeActivity*a,AInputQueue*q){(void)a;AInputQueue_detachLooper(q);}
// ---- window
static void wnew(ANativeActivity*a,ANativeWindow*w){(void)a;plat_audio_pause(0);pthread_mutex_lock(&m);win=w;winw=ANativeWindow_getWidth(w);winh=ANativeWindow_getHeight(w);wantstop=0;pthread_cond_broadcast(&cv);pthread_mutex_unlock(&m);if(!started){started=1;pthread_t t;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,32<<20);pthread_create(&t,&at,game,0);}}
static void wdel(ANativeActivity*a,ANativeWindow*w){(void)a;(void)w;plat_audio_pause(1);pthread_mutex_lock(&m);win=0;wantstop=1;pthread_cond_broadcast(&cv);struct timespec t;clock_gettime(CLOCK_REALTIME,&t);t.tv_sec+=2;while(inuse)if(pthread_cond_timedwait(&cv,&m,&t))break;pthread_mutex_unlock(&m);}
static void wres(ANativeActivity*a,ANativeWindow*w){(void)a;pthread_mutex_lock(&m);int W=ANativeWindow_getWidth(w),H=ANativeWindow_getHeight(w);if(W!=winw||H!=winh){winw=W;winh=H;resized=1;if(W>H){shim_w=W;shim_h=H;}}pthread_mutex_unlock(&m);}
static void focus(ANativeActivity*a,int f){if(!f)return;if(lmode){pthread_mutex_lock(&m);regained=1;pthread_cond_broadcast(&cv);pthread_mutex_unlock(&m);}JNIEnv*e=a->env;jclass c=(*e)->GetObjectClass(e,a->clazz);jobject w=(*e)->CallObjectMethod(e,a->clazz,(*e)->GetMethodID(e,c,"getWindow","()Landroid/view/Window;"));jobject v=(*e)->CallObjectMethod(e,w,(*e)->GetMethodID(e,(*e)->GetObjectClass(e,w),"getDecorView","()Landroid/view/View;"));(*e)->CallVoidMethod(e,v,(*e)->GetMethodID(e,(*e)->GetObjectClass(e,v),"setSystemUiVisibility","(I)V"),0x1706);if((*e)->ExceptionCheck(e))(*e)->ExceptionClear(e);}
static void destroy(ANativeActivity*a){(void)a;plat_clean_exit();_exit(0);}
__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity*a,void*s,size_t n){(void)s;(void)n;A=a;snprintf(root,400,"%s",a->externalDataPath?a->externalDataPath:a->internalDataPath);char t[420];snprintf(t,420,"%s/x",root);mkdirs(t);
 a->callbacks->onNativeWindowCreated=wnew;a->callbacks->onNativeWindowDestroyed=wdel;a->callbacks->onNativeWindowResized=wres;a->callbacks->onInputQueueCreated=qnew;a->callbacks->onInputQueueDestroyed=qdel;a->callbacks->onWindowFocusChanged=focus;a->callbacks->onDestroy=destroy;ANativeActivity_setWindowFlags(a,0x400|0x80,0);}
