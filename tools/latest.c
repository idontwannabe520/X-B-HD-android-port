// off-screen test of the launcher: latest DIR W H OUT.ppm [events "x,y" taps / "x,y>x,y" drags]
#include "../rt/rt.h"
#include "../rt/launcher.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdarg.h>
int g_w=1600,g_h=720,g_ntb,g_overlay;struct TB g_tb[32];void lg(const char*f,...){va_list a;va_start(a,f);vfprintf(stderr,f,a);fputc('\n',stderr);}
char g_game[500];int plat_storage(int a){return getenv("XB_NOPERM")==0;}
int main(int n,char**v){int w=atoi(v[2]),h=atoi(v[3]);EGLDisplay d=((PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT"))(EGL_PLATFORM_SURFACELESS_MESA,0,0);eglInitialize(d,0,0);EGLConfig c;EGLint k;EGLint at[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE},pa[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE};eglBindAPI(EGL_OPENGL_ES_API);eglChooseConfig(d,at,&c,1,&k);EGLSurface s=eglCreatePbufferSurface(d,c,pa);if(!eglMakeCurrent(d,s,s,eglCreateContext(d,c,0,ca)))lg("egl %x",eglGetError());
 FILE*f=fopen("run/launcher.bin","rb");static char b[20<<20];fread(b,1,sizeof b,f);fclose(f);la_load(v[1]);la_screen(w,h);la_gl(b);int r=0;for(int i=5;i<n;i++){float x,y,X,Y;int m=sscanf(v[i],"%f,%f>%f,%f",&x,&y,&X,&Y);float q=720.f*w/h;r=la_event(0,0,x/q,y/720);if(m==4){for(int j=0;j<=10;j++)la_event(1,0,(x+(X-x)*j/10)/q,(y+(Y-y)*j/10)/720);}la_event(2,0,0,0);if(r)printf("event %d -> %d\n",i,r);}
 if(getenv("XB_WAIT"))sleep(atoi(getenv("XB_WAIT")));la_draw(w,h);if(glGetError())lg("gl error");u8*p=malloc(w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,p);f=fopen(v[4],"wb");fprintf(f,"P6 %d %d 255\n",w,h);for(int y=h-1;y>=0;y--)for(int x=0;x<w;x++)fwrite(p+(y*w+x)*4,1,3,f);fclose(f);if(r==1)la_save(la_width(g_cfg.height),g_cfg.height);return 0;}
