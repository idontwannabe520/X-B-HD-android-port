#include <SDL2/SDL.h>
#include <unistd.h>
extern "C"{
#include "rt.h"
extern int g_frame,g_w,g_h;}
extern "C" char g_game[500];static int xbg=(getenv("XB_GAME")?snprintf(g_game,500,"%s",getenv("XB_GAME")):0);
extern "C" void*plat_window(void){static SDL_Window*w;if(!w){if(getenv("XB_W"))g_w=atoi(getenv("XB_W"));if(getenv("XB_H"))g_h=atoi(getenv("XB_H"));g_overlay=getenv("XB_OVERLAY")!=0;if(g_overlay){cfg_load(g_root);g_cfg.height=g_h;tb_layout();}if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER))lg("SDL %s",SDL_GetError());w=SDL_CreateWindow("X-Blades",0,0,g_w,g_h,SDL_WINDOW_VULKAN);if(!w)lg("window %s",SDL_GetError());}return w;}
extern "C" void pad_poll(){static SDL_GameController*gc;static int last=-1;if(last==g_frame)return;last=g_frame;SDL_Event e;while(SDL_PollEvent(&e))if(e.type==SDL_QUIT)_exit(0);if(!gc&&g_frame%60==0)for(int i=0;i<SDL_NumJoysticks()&&!gc;i++)if(SDL_IsGameController(i))gc=SDL_GameControllerOpen(i);}

int main(int n,char**v){if(n<2)return 1;return game_main(v[1],n>2);}
extern "C" void plat_clean_exit(void){}

#include <pthread.h>
#include <time.h>
extern "C" int snd_pull(s16*o,int fr);static volatile int aon;static int ar,ac;
static void*ath(void*g){int me=(int)(size_t)g;FILE*f=getenv("XB_WAV")?fopen(getenv("XB_WAV"),"wb"):0;int n=ar/100;s16*b=(s16*)malloc(n*ac*2);timespec t;clock_gettime(CLOCK_MONOTONIC,&t);while(aon==me){snd_pull(b,n);if(f)fwrite(b,ac*2,n,f);{static int sl=getenv("XB_ASLOW")?atoi(getenv("XB_ASLOW")):1;long q=t.tv_nsec+10000000L*sl;t.tv_sec+=q/1000000000;t.tv_nsec=q%1000000000;}clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,0);}if(f)fclose(f);return 0;}
extern "C" int plat_audio(int r,int c){ar=r;ac=c;static int gen;aon=++gen;pthread_t p;pthread_create(&p,0,ath,(void*)(size_t)gen);pthread_detach(p);return 1;}extern "C" void plat_audio_stop(void){aon=0;}
