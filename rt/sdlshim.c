// Just enough of SDL2's interface for DXVK's window layer, on top of ANativeWindow.
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <android/native_window.h>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <string.h>
#define X __attribute__((visibility("default")))
X PFN_vkGetInstanceProcAddr g_xbGipa; // set when a custom GPU driver is loaded
X ANativeWindow*shim_win;X int shim_w=1280,shim_h=720;
X const char*SDL_GetError(void){return "shim";}
X SDL_Window*SDL_CreateWindow(const char*t,int x,int y,int w,int h,Uint32 f){return (SDL_Window*)0x1000;}
X void SDL_DestroyWindow(SDL_Window*w){}
X void SDL_GetWindowSize(SDL_Window*w,int*a,int*b){if(a)*a=shim_w;if(b)*b=shim_h;}
X void SDL_SetWindowSize(SDL_Window*w,int a,int b){}
X Uint32 SDL_GetWindowFlags(SDL_Window*w){return SDL_WINDOW_VULKAN|SDL_WINDOW_SHOWN;}
X int SDL_SetWindowDisplayMode(SDL_Window*w,const SDL_DisplayMode*m){return 0;}
X int SDL_SetWindowFullscreen(SDL_Window*w,Uint32 f){return 0;}
X int SDL_GetWindowDisplayIndex(SDL_Window*w){return 0;}
X int SDL_GetNumVideoDisplays(void){return 1;}
X int SDL_GetDisplayBounds(int d,SDL_Rect*r){r->x=r->y=0;r->w=shim_w;r->h=shim_h;return 0;}
static int md(int n,SDL_DisplayMode*m){static const int t[][2]={{640,480},{800,600},{1024,768},{1280,720},{1920,1080}};memset(m,0,sizeof*m);m->format=SDL_PIXELFORMAT_RGB888;m->refresh_rate=60;if(n>5)return -1;m->w=n==5?shim_w:t[n][0];m->h=n==5?shim_h:t[n][1];return 0;}
X int SDL_GetNumDisplayModes(int d){return 6;}
X int SDL_GetDisplayMode(int d,int n,SDL_DisplayMode*m){return md(n,m);}
X int SDL_GetCurrentDisplayMode(int d,SDL_DisplayMode*m){return md(5,m);}
X int SDL_GetDesktopDisplayMode(int d,SDL_DisplayMode*m){return md(5,m);}
X SDL_DisplayMode*SDL_GetClosestDisplayMode(int d,const SDL_DisplayMode*a,SDL_DisplayMode*b){*b=*a;return b;}
X SDL_bool SDL_Vulkan_GetInstanceExtensions(SDL_Window*w,unsigned*n,const char**o){if(o&&*n>=2){o[0]="VK_KHR_surface";o[1]="VK_KHR_android_surface";}*n=2;return SDL_TRUE;}
X SDL_bool SDL_Vulkan_CreateSurface(SDL_Window*w,VkInstance i,VkSurfaceKHR*s){PFN_vkCreateAndroidSurfaceKHR f=(PFN_vkCreateAndroidSurfaceKHR)(g_xbGipa?g_xbGipa:vkGetInstanceProcAddr)(i,"vkCreateAndroidSurfaceKHR");VkAndroidSurfaceCreateInfoKHR c={VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR,0,0,shim_win};return f&&shim_win&&f(i,&c,0,s)==VK_SUCCESS?SDL_TRUE:SDL_FALSE;}
