#define ULTRA_ECO 1
#define ULTRA_SHORT_GRAIN_BLEND 1
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
void old_block(void *,int32_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const uint32_t *);
static int16_t data[8192];static uint32_t pitch[14849];
static uint32_t rng=12345;static uint32_t rand32(void){rng=rng*1664525u+1013904223u;return rng;}
int main(void){
 for(unsigned i=0;i<8192;i++)data[i]=(int16_t)(rand32()>>16);data[0]=-32768;data[1]=32767;
 for(unsigned i=0;i<14849;i++)pitch[i]=(uint32_t)(536870912.0*pow(2,((double)i-10752)/2048.0));
 for(uint32_t t=0;t<65536;t++){int32_t y=t<32768?(int32_t)(2*t)-32768:98303-(int32_t)(2*t);assert(triangle(t<<16)==y);}
 unsigned count=0;
 for(unsigned m=4;m<=M_LAST;m++)for(unsigned k=0;k<16384;k++){
   uint32_t a=k%2?0:3,end=(k%4==0)?a+2+rand32()%1024:8192,loop=rand32()%30721;
   uint32_t rate=(k%7==0)?0:(k%7==1)?MAX_RATE:(k%7==2)?ONE:rand32()%MAX_RATE;
   uint32_t g=k%5==0?0:rand32()%65536;
   Voice x={0},y={0};int32_t ox[N],oy[N];init_voice(&x,data,8192,a,end,loop,a,m,0);
   x.p=(Head){a+rand32()%(end-a),rand32()&65535};
   if(m==M_STUT||m==M_SKIP){x.xf=(uint32_t[]){0,1,31,32,33,63,64}[k%7];x.old=(Head){a+rand32()%(end-a),k%2?x.p.f:rand32()&65535};x.cnt=k%1200;}
   if(m==M_CRWL){x.phase=k%2048;x.window=x.p;x.grain[0]=(Head){a+rand32()%(end-a),rand32()&65535};x.grain[1]=(Head){a+rand32()%(end-a),rand32()&65535};}
   y=x;ultra_block(&x,ox,a,end,rate,loop,14400,g,pitch);old_block(&y,oy,a,end,rate,loop,14400,g,pitch);
   if(memcmp(ox,oy,sizeof ox)||memcmp(&x,&y,sizeof x)){fprintf(stderr,"EDGE mismatch m=%u k=%u a=%u end=%u rate=%u\n",m,k,a,end,rate);return 1;}count++;
 }
 printf("PASS: %u targeted blocks / %u samples (fractional boundaries, jump/grain crossfades, zero gain/rate); 65536 triangle phases\n",count,count*N);
}
