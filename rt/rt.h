#pragma once
#include "cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#define ARG(n) M32(c->r[4]+4+4*(n))
#define STR(a) ((char*)P(a))
typedef void(*HF)(C*);
typedef struct{const char*name;int n;HF f;}Host;   // n = stack args popped (stdcall), -1 = caller pops
extern C*rt_new_cpu(u32 stack);
u32 rt_call(C*c,u32 fn,int n,...);
u32 g_alloc(u32 n);void g_free(u32 p);u32 g_size(u32 p);
u32 v_alloc(u32 at,u32 n);void v_free(u32 p);
u32 rt_hostaddr(const char*name);
void lg(const char*f,...);
extern __thread C*tc;
extern const char*g_root;
extern const Host g_win32[];extern const int g_nwin32;
void hostpath(const char*in,char*out,int create);
struct Pad{u16 b;u8 lt,rt;s16 lx,ly,rx,ry;};extern struct Pad g_pad;
struct TB{float x,y,r;int ic,on;};extern struct TB g_tb[32];extern int g_ntb,g_overlay,g_w,g_h;void tb_layout(void);int game_main(const char*dir,int v);
void rt_where(C*c);
void rt_scriptpatch(void);
// port options (kept in port.cfg next to the saves)
struct Cfg{int height,fast,limit,show,fps,opacity,size,camera,ftime,gpu,cpu,hudpos,gputime,qmode;};extern struct Cfg g_cfg;
void cfg_load(const char*dir);void cfg_save(const char*dir);void tb_get(int i,float*x,float*y,float*r);void tb_set(int i,float x,float y,float r);int tb_icon(int i);void tb_reset(void);void tb_width(float w);
extern char g_game[500]; // the player's own copy of the game (read only), may be empty
