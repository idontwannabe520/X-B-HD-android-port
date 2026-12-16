#include "../rt/cpu.h"
#include <sys/mman.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
void t_init(void);const char*t_run(C*c,u32 a);
int main(int n,char**v){int fd=open(v[1],O_RDWR);u32 N=strtoul(v[2],0,0);struct{u32 a,n;}m[]={{0x400000,N},{0x20000000,0x40000},{0x30000000,0x40000},{0x40000000,0x1000}};off_t o=0;
 for(int i=0;i<4;i++){void*p=mmap((void*)(uintptr_t)m[i].a,m[i].n,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_FIXED_NOREPLACE,fd,o);if(p!=(void*)(uintptr_t)m[i].a){perror("mmap");return 1;}o+=m[i].n;}
 t_init();C*c=(C*)0x40000000;u32 f;printf("%d\n",(int)sizeof(C));fflush(stdout);
 while(read(0,&f,4)==4){C l=*c;alarm(5);const char*w=t_run(&l,f);alarm(0);*c=l;char b[128]={0};if(w)strncpy(b,w,127);write(1,b,128);}}
