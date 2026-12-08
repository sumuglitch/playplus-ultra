#define ULTRA_ECO 1
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
void old_init(void *,const int16_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,unsigned,unsigned);
void old_block(void *,int32_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const uint32_t *);
size_t old_size(void);
static uint32_t pitch[14849],seed=0x9cae1234;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
 assert(old_size()==sizeof(Voice));
 for(unsigned i=0;i<14849;i++)pitch[i]=(uint32_t)(536870912.0*pow(2,((double)i-10752)/2048.0));
 uint32_t len=33554432u;int16_t *data=calloc(len,2);assert(data);
 for(unsigned i=0;i<262144;i++){data[i]=(int16_t)(rnd()>>16);data[len-1-i]=(int16_t)(rnd()>>16);}
 unsigned long blocks=0;
 for(unsigned m=4;m<=M_LAST;m++)for(unsigned c=0;c<48;c++){
   uint32_t region=c%2?len-262144:0,a=region,end=region+262144,loop=c*FULL120/47;
   Voice x={0},y={0};int32_t ox[N],oy[N];
   init_voice(&x,data,len,a,end,loop,a,m,c);old_init(&y,data,len,a,end,loop,a,m,c);
   for(unsigned k=0;k<4096;k++){
     if(c%3 && k%127==0){a=region+rnd()%200000;end=a+2+rnd()%(region+262144-a-1);loop=rnd()%30721;}
     if(k%257==0){init_voice(&x,data,len,a,end,loop,a,m,c);old_init(&y,data,len,a,end,loop,a,m,c);}
     uint32_t rates[]={0,1,ONE/4,ONE-1,ONE,ONE+1,ONE*2,MAX_RATE};
     uint32_t r=c%3==0?rates[(k/16+c)%8]:c%3==1?ONE/2+(c%8)*8192:rnd()%MAX_RATE;
     uint32_t g=k%17==0?0:rnd()%65536,t=c%3==0?14400:2400+rnd()%33601;
     ultra_block(&x,ox,a,end,r,loop,t,g,pitch);old_block(&y,oy,a,end,r,loop,t,g,pitch);
     if(memcmp(ox,oy,sizeof ox)||memcmp(&x,&y,sizeof x)){fprintf(stderr,"Mismatch %u %u %u\n",m,c,k);return 1;}blocks++;
   }
 }
 free(data);printf("PASS: %lu blocks / %lu output samples, bit-identical ECO 1.0 audio and complete voice state\n",blocks,blocks*N);
}
