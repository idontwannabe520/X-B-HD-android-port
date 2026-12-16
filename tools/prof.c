// LD_PRELOAD sampling profiler: histogram of functions by thread (PROF_FROM..PROF_TO seconds)
#define _GNU_SOURCE
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <dlfcn.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <fcntl.h>
static struct{unsigned long pc,ra;int tid;}*S;static int n;static FILE*mf;
static void h(int s,siginfo_t*i,void*u){int k=__sync_fetch_and_add(&n,1);if(k<4000000){S[k].pc=((ucontext_t*)u)->uc_mcontext.gregs[REG_RIP];S[k].ra=*(unsigned long*)((ucontext_t*)u)->uc_mcontext.gregs[REG_RSP];S[k].tid=syscall(SYS_gettid);}}
static void save(void);static void*dump(void*a){double f=atof(getenv("PROF_FROM")?:"0"),t=atof(getenv("PROF_TO")?:"20");usleep(f*1e6);struct itimerval v={{0,2000},{0,2000}};setitimer(ITIMER_PROF,&v,0);struct timespec e;clock_gettime(CLOCK_MONOTONIC,&e);double g=e.tv_sec+e.tv_nsec*1e-9+t-f;for(;;){clock_gettime(CLOCK_MONOTONIC,&e);if(e.tv_sec+e.tv_nsec*1e-9>=g)break;usleep(1000);}save();return 0;}
static void save(void){struct itimerval v={0};setitimer(ITIMER_PROF,&v,0);FILE*o=fopen("/tmp/prof.txt","w");FILE*m=fopen("/proc/self/maps","r");char l[600];while(fgets(l,600,m))fprintf(o,"M %s",l);for(int i=0;i<n;i++)fprintf(o,"S %d %lx %lx\n",S[i].tid,S[i].pc,S[i].ra);fclose(o);fprintf(stderr,"prof done %d\n",n);}
void _exit(int c){if(S)save();syscall(SYS_exit_group,c);for(;;);}
#include <pthread.h>
__attribute__((constructor))static void in(void){if(!getenv("PROF_TO"))return;unsetenv("LD_PRELOAD");S=malloc(4000000*24);struct sigaction a={.sa_sigaction=h,.sa_flags=SA_SIGINFO|SA_RESTART};sigaction(SIGPROF,&a,0);pthread_t p;pthread_create(&p,0,dump,0);}
