#include "driver.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <zlib.h>
typedef unsigned char u8;typedef uint32_t u32;
#define R16(p) ((p)[0]|(p)[1]<<8)
#define R32(p) ((u32)((p)[0]|(p)[1]<<8|(p)[2]<<16)|(u32)(p)[3]<<24)
#define MAXF (200u<<20)
// the text value of "key" in a flat JSON object
static int jstr(const char*s,const char*key,char*o,int n){char k[60];snprintf(k,60,"\"%s\"",key);const char*p=strstr(s,k);if(!p)return 0;p+=strlen(k);p+=strspn(p," \t\r\n");if(*p++!=':')return 0;p+=strspn(p," \t\r\n");if(*p++!='"')return 0;int i=0;while(*p&&*p!='"'&&i<n-1){if(*p=='\\'&&p[1])p++;o[i++]=*p++;}o[i]=0;return i>0;}
static const char*base(const char*s){const char*b=strrchr(s,'/');return b?b+1:s;}
static u8*entry(const u8*z,size_t n,const u8*c,u32*len){u32 cs=R32(c+20),us=R32(c+24),o=R32(c+42);int m=R16(c+10);if(R16(c+8)&1||us>MAXF||(size_t)o+30>n||R32(z+o)!=0x04034b50)return 0;size_t d=(size_t)o+30+R16(z+o+26)+R16(z+o+28);if(d+cs>n)return 0;u8*b=malloc(us+1);if(!b)return 0;if(m==0&&cs==us)memcpy(b,z+d,us);else if(m==8){z_stream s={0};s.next_in=(u8*)z+d;s.avail_in=cs;s.next_out=b;s.avail_out=us;if(inflateInit2(&s,-15)!=Z_OK){free(b);return 0;}int r=inflate(&s,Z_FINISH);inflateEnd(&s);if(r!=Z_STREAM_END||s.total_out!=us){free(b);return 0;}}else{free(b);return 0;}if(crc32(0,b,us)!=R32(c+16)){free(b);return 0;}b[us]=0;*len=us;return b;}
static int isarm64(const u8*b,u32 n){return n>64&&!memcmp(b,"\x7f""ELF",4)&&b[4]==2&&b[5]==1&&R16(b+16)==3&&R16(b+18)==183;}
int drv_import(const char*zip,const char*dir,char*so,char*name,char*err){*so=*name=0;strcpy(err,"This file is not a driver package.");FILE*f=fopen(zip,"rb");if(!f){strcpy(err,"The file could not be opened.");return 0;}fseek(f,0,SEEK_END);long L=ftell(f);if(L<22||L>(long)MAXF){fclose(f);return 0;}fseek(f,0,SEEK_SET);size_t n=L;u8*z=malloc(n);if(!z||fread(z,1,n,f)!=n){free(z);fclose(f);return 0;}fclose(f);
 int ok=0;long e=n-22;while(e>=0&&e+65557>=(long)n&&R32(z+e)!=0x06054b50)e--;if(e<0||R32(z+e)!=0x06054b50){free(z);return 0;}int cnt=R16(z+e+10);size_t c0=R32(z+e+16);char meta[120]="",ver[120]="",only[120]="";int nso=0;
 // meta.json first, to know which library is the driver
 size_t c=c0;for(int i=0;i<cnt&&c+46<=n&&R32(z+c)==0x02014b50;i++){int nl=R16(z+c+28);if(c+46+nl>n)break;char nm[300];snprintf(nm,300,"%.*s",nl,z+c+46);const char*b=base(nm);u32 l;if(!strcmp(b,"meta.json")){u8*t=entry(z,n,z+c,&l);if(t){jstr((char*)t,"libraryName",meta,120);jstr((char*)t,"name",name,120);jstr((char*)t,"driverVersion",ver,120);free(t);}}else if(strlen(b)>3&&!strcmp(b+strlen(b)-3,".so")){nso++;snprintf(only,120,"%s",b);}c+=46+nl+R16(z+c+30)+R16(z+c+32);}
 snprintf(so,120,"%s",*meta?base(meta):nso==1?only:"");if(!*so||!nso){free(z);return 0;}if(!*name)snprintf(name,120,"%s",so);
 mkdir(dir,0700);DIR*d=opendir(dir);struct dirent*q;char p[900];if(d){while((q=readdir(d)))if(q->d_name[0]!='.'){snprintf(p,900,"%s/%s",dir,q->d_name);unlink(p);}closedir(d);}
 c=c0;for(int i=0;i<cnt&&c+46<=n&&R32(z+c)==0x02014b50;i++){int nl=R16(z+c+28);if(c+46+nl>n)break;char nm[300];snprintf(nm,300,"%.*s",nl,z+c+46);const char*b=base(nm);u32 l;int k=strlen(b);if(k>3&&k<110&&b[0]!='.'&&!strcmp(b+k-3,".so")){u8*t=entry(z,n,z+c,&l);int good=t&&isarm64(t,l);if(good){snprintf(p,900,"%s/%s",dir,b);FILE*o=fopen(p,"wb");good=o&&fwrite(t,1,l,o)==l;if(o&&fclose(o))good=0;chmod(p,0500);if(!good)unlink(p);}if(good&&!strcmp(b,so))ok=1;else if(!good&&!strcmp(b,so))strcpy(err,t?"The driver is not for 64-bit phones, or there is no free space.":"The package is damaged.");free(t);}c+=46+nl+R16(z+c+30)+R16(z+c+32);}
 free(z);if(ok)*err=0;return ok;}
