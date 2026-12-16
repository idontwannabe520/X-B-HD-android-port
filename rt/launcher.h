#pragma once
void la_load(const char*root);void la_save(int w,int h);void la_gl(const void*bin);void la_screen(int w,int h);int la_width(int h);void la_draw(int pw,int ph);int la_event(int phase,int id,float x,float y);int la_back(void);
int la_ready(void);int la_check(const char*d,const char**why);
int plat_storage(int ask); // may we read shared storage? ask: open the system page where the player allows it
#define XB_EXESIZE 4586328
#define XB_EXEHASH 0xd9f1e6c9u
void la_resume(void);
const char*plat_driverdir(void); // private folder for a custom GPU driver
int la_adreno(void); // a Qualcomm GPU
int la_busy(void); // keep drawing: a conversion is running
