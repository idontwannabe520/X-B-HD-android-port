// cvtest OWN GAME [stop after seconds] : runs the converter like the launcher does
#include "../rt/rt.h"
#include "../rt/conv.h"
#include <stdarg.h>
#include <unistd.h>
#include <string.h>
void lg(const char*f,...){va_list a;va_start(a,f);vfprintf(stderr,f,a);fputc('\n',stderr);}
int main(int n,char**v){CvState s;printf("start %d\n",cv_start(v[1],v[2]));for(int i=0;;i++){usleep(200000);cv_look(v[1],v[2],&s);if(!s.running)break;if(i%25==0)printf("%d ready %d todo %.1f%%\n",s.ready,s.todo,s.part*100);if(n>3&&i*.2>atof(v[3]))break;}cv_stop();cv_look(v[1],v[2],&s);printf("end: ready %d todo %d failed %d '%s'\n",s.ready,s.todo,s.failed,s.err);return 0;}
