#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#define ULTRA_ECO 1
#define ULTRA_SHORT_GRAIN_BLEND 1
#include "engine.h"
void old_block(void *,int32_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const uint32_t *);
static int16_t data[262144]; static uint32_t pitch[14849]; static volatile uint32_t sink;
typedef void (*render_fn)(void *,int32_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const uint32_t *);
static __attribute__((noinline)) void candidate(void *v,int32_t *out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain,const uint32_t *p){ultra_block(v,out,a,end,rate,loop,tempo,gain,p);}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static double run(render_fn fn,unsigned mode,unsigned modulated){
 Voice v[8]={{0}}; int32_t out[N];uint32_t sum=0; double t=now();
 for(unsigned b=0;b<16384;b++)for(unsigned j=0;j<8;j++){
   unsigned m=mode==30?18+((j+(b>>11))%12):mode==31?4+((j+4*(b>>11))%26):mode?mode:4+((j+(b>>11))%14),loop=(j%3)*15360;
   uint32_t rate=ONE+j*8192,tempo=14400;
   if(modulated==1){loop=(loop+(b>>2)*139u)%30721u;rate=32768+(b*271u+j*8192)%196608u;tempo=14400+((b>>6)%100)*6;}
   uint32_t a=0,end=262144;
   if(modulated==2){a=(j+1)*4096;end=a+17+((j*79+(b>>3)*37)%495);rate=(b&7)==0?0:((b&7)==1?MAX_RATE:ONE+j*16384);loop=(b*107+j*3072)%30721;}
   if((modulated==2?!(b&7):!(b&2047)))init_voice(&v[j],data,262144,a,end,loop,a,m,j);
   fn(&v[j],out,a,end,rate,loop,tempo,1024,pitch);sum+=(uint32_t)out[(b+j)&31];
 }
 double elapsed=now()-t;sink=sum;return elapsed*1e9/(16384*8);
}
static int cmp(const void *a,const void *b){double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
int main(void){for(unsigned i=0;i<262144;i++)data[i]=(int16_t)(i*1664525u>>16);for(unsigned i=0;i<14849;i++)pitch[i]=(uint32_t)(536870912.0*pow(2,((double)i-10752)/2048.0));
 puts("workload,mode,eco_1_0_ns,eco_1_1_ns,reduction_percent");
 for(unsigned modulated=0;modulated<3;modulated++)for(unsigned m=4;m<=32;m++){
    unsigned mode=m==32?0:m;double t[2][9];int hasold=1;
    for(unsigned k=0;k<9;k++)for(unsigned i=0;i<2;i++){unsigned f=(i+k)%2;if(f||hasold)t[f][k]=run(f?candidate:old_block,mode,modulated);}
    qsort(t[1],9,sizeof(double),cmp);const char *name=mode==0?"LEGACY_MIX":mode==30?"ART_MIX":mode==31?"ALL_MIX":play_names[mode-4];
    if(hasold){qsort(t[0],9,sizeof(double),cmp);double a=t[0][4],b=t[1][4];printf("%s,%s,%.2f,%.2f,%.2f\n",modulated==2?"BOUNDARY":modulated?"MODULATED":"STABLE",name,a,b,100*(1-b/a));}
    else printf("%s,%s,,%.2f,\n",modulated==2?"BOUNDARY":modulated?"MODULATED":"STABLE",name,t[1][4]);fflush(stdout);
 }
}
