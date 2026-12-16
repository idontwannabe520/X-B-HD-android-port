// thtest FILE.ogg : new pictures as raw yuv420p on stdout
#include "../rt/theora.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c,char**v){FILE*f=fopen(v[1],"rb");unsigned char h[27],sg[255],b[65536];static unsigned char*pk,*hd[3];int np=0,n=0,hn[3],ser=0,hs=0,q=c>2;pk=malloc(8<<20);Th*t=0;while(fread(h,1,27,f)==27){fread(sg,1,h[26],f);int z=0;for(int i=0;i<h[26];i++)z+=sg[i];fread(b,1,z,f);int sn;memcpy(&sn,h+14,4);if(!hs&&(h[5]&2)&&!memcmp(b,"\x80theora",7)){hs=1;ser=sn;}if(!hs||sn!=ser)continue;int p=0;for(int i=0;i<h[26];i++){memcpy(pk+n,b+p,sg[i]);n+=sg[i];p+=sg[i];if(sg[i]==255)continue;if(np<3){hd[np]=malloc(n+1);memcpy(hd[np],pk,n);hn[np]=n;if(np==2){t=th_new(hd[0],hn[0],hd[2],hn[2]);if(!t){fprintf(stderr,"no decoder\n");return 1;}}}else{int r=th_packet(t,pk,n);if(r<0)fprintf(stderr,"broken %d\n",np-3);if(r==1&&!q){int w,H;th_size(t,&w,&H);for(int k=0;k<3;k++){int st;const unsigned char*s=th_plane(t,k,&st);for(int y=0;y<(k?H/2:H);y++,s+=st)fwrite(s,1,k?w/2:w,stdout);}}}np++;n=0;}}fprintf(stderr,"%d packets\n",np-3);return 0;}
