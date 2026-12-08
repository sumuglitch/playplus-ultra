/* Independent scalar oracle for ART modes. No use of optimized render paths. */
#define ULTRA_ECO 1
#define ULTRA_SHORT_GRAIN_BLEND 1
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t rng=0x54a821u;
static uint32_t rnd(void){rng=rng*1664525u+1013904223u;return rng;}
static void ref(Voice *v,int32_t *out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t gain){
 if(v->done){zero_block(out);return;}
 Head h=v->p;if(h.i<a)h=(Head){a,0};if(h.i>=end){v->p=h;v->done=1;zero_block(out);return;}
 uint32_t q=loop==30720?15:loop/2048,wet=0;int flip=0;
 if(v->mode==M_SWNG){uint32_t d=(rate/32)*(q>10?10:q);rate=v->cnt%128>=96?min_u(rate+d*3,MAX_RATE):rate-d;++v->cnt;}
 if(v->mode==M_FLIP){flip=(v->cnt++/(1u<<(q/4)))%2;}
 if(v->mode==M_DUBL){wet=(v->cnt++/8)%2;}
 if(v->mode==M_MOSA && v->cnt>=2*(q+1))v->cnt=0;
 for(unsigned i=0;i<N;i++){
   if(h.i>=end){v->done=1;out[i]=0;continue;}
   uint32_t j=h.i-(h.f<32768 && h.i!=0);int32_t x=v->base[j],y=x;
   switch(v->mode){
    case M_MOSA:if(!v->cnt)v->hx=x;y=v->hx;v->cnt=(v->cnt+1)%(2*(q+1));break;
    case M_FOLD:{int32_t z=x*(1<<(1+q/4))+32768;z=(z%131072+131072)%131072;y=z<65536?z-32768:98303-z;break;}
    case M_BITS:{unsigned shift=1+(q>13?13:q);int32_t step=1<<shift;y=(x<0?(x-step+1)/step:x/step)*step;break;}
    case M_DIFF:{int32_t d=(x-v->hx)>>1;v->hx=x;y=d+((x-d)>>(1+q/4));break;}
    case M_SLEW:{int32_t step=64<<(q/2);v->hy+=clamp_s(x-v->hy,-step,step);y=v->hy;break;}
    case M_FLIP:if(flip)y=x==-32768?32767:-x;break;
    case M_RECT:if(x<0)y=q/4?(-1-x)>>(3-q/4):0;break;
    case M_DENT:{int32_t k=2048+(15-q)*1792;int32_t t=clamp_s(x,-k,k);y=t+((x-t)>>2);break;}
    case M_PALM:{uint32_t cell=32u<<(q/2),k=j<a?0:j-a,section=k/cell,idx=k%cell,start=section*cell;if(section%2)k=start+min_u(cell,end-a-start)-1-idx;y=v->base[a+k];break;}
    case M_DUBL:if(wet){uint32_t d=32u<<(q/2);y=j>=a+d?v->base[j-d]>>1:0;}break;
    case M_PULS:{int32_t t=256+q*1792;y=x>t?32767:x< -t?-32768:0;break;}
   }
   out[i]=y*(int32_t)gain;uint64_t ph=(uint64_t)h.i*65536+h.f+rate;h.i=ph/65536;h.f=ph%65536;
 }
 v->p=h;
}
int main(void){
 const uint32_t len=33554432u;int16_t *d=calloc(len,sizeof(*d));assert(d);
 for(unsigned i=0;i<131072;i++){d[i]=(int16_t)(rnd()>>16);d[len-1-i]=(int16_t)(rnd()>>16);}d[0]=-32768;d[1]=32767;
 uint64_t blocks=0;unsigned differences=0;
 for(unsigned m=M_MOSA;m<=M_LAST;m++)for(unsigned c=0;c<32;c++){
  uint32_t off=c&1?len-131072:0,a=off,end=off+131072,loop=0;Voice x={0},y={0};int32_t ox[N],oy[N];
  init_voice(&x,d,len,a,end,loop,a,m,c);y=x;
  for(unsigned k=0;k<4096;k++){
    if(k%83==0){a=off+rnd()%130000;end=a+2+rnd()%(off+131072-a-1);}
    if(k%127==0){if(k%2){a=off;end=off+131072;}loop=rnd()%30721;init_voice(&x,d,len,a,end,loop,a,m,c);y=x;}
    if(k%31==0)loop=rnd()%30721;
    uint32_t rates[]={0,1,ONE/4,ONE-1,ONE,ONE+1,ONE*2,MAX_RATE};
    uint32_t r=c%3==0?rates[(k/16+c)%8]:c%3==1?ONE/2+(c%8)*8192:rnd()%MAX_RATE;
    uint32_t g=k%7==0?0:rnd()%65536;
    ultra_block(&x,ox,a,end,r,loop,14400,g,NULL);ref(&y,oy,a,end,r,loop,g);
    if(memcmp(ox,oy,sizeof ox)||memcmp(&x,&y,sizeof x)){fprintf(stderr,"Mismatch %s c%u k%u r%u g%u a%u end%u p%u/%u cnt%u/%u\n",play_names[m-4],c,k,r,g,a,end,x.p.i,y.p.i,x.cnt,y.cnt);return 1;}
    blocks++;
  }
  /* All controls and full-scale values: no signed overflow or output outside int16 gain domain. */
  for(unsigned q=0;q<16;q++){Voice z={0};uint32_t lo=q==15?30720:q*2048;init_voice(&z,d,len,0,131072,lo,0,m,c);ultra_block(&z,ox,0,131072,ONE,lo,14400,65535,NULL);for(unsigned i=0;i<N;i++)assert(ox[i]>=-32768*65535 && ox[i]<=32767*65535);}
 }
 /* Same input, distinct mode output signatures for a representative setup. */
 uint32_t hash[12]={0};for(unsigned m=M_MOSA;m<=M_LAST;m++){
   Voice v={0};int32_t out[N];init_voice(&v,d,len,0,131072,24576,0,m,0);uint32_t h=2166136261u;
   for(unsigned b=0;b<256;b++){ultra_block(&v,out,0,131072,ONE,24576,14400,1,NULL);for(unsigned i=0;i<N;i++)h=(h^(uint32_t)out[i])*16777619u;}
   for(unsigned j=0;j<m-M_MOSA;j++)if(h==hash[j])differences++;hash[m-M_MOSA]=h;
 }
 assert(!differences);free(d);printf("PASS: %llu ART blocks / %llu samples match independent scalar reference; 12 distinct signatures\n",(unsigned long long)blocks,(unsigned long long)(blocks*N));
}
