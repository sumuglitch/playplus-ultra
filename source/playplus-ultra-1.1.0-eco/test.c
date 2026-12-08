#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static int16_t data[65536];static uint32_t pitch[14849];
int main(void){
 for(unsigned i=0;i<65536;i++)data[i]=(int16_t)(sin(i*.093)*30000);
 for(unsigned i=0;i<14849;i++)pitch[i]=(uint32_t)(536870912.0*pow(2,((double)i-10752)/2048.0));
 unsigned tests=0;int32_t out[32];
 for(unsigned m=4;m<=M_LAST;m++)for(unsigned l=0;l<=FULL120;l+=7680)for(unsigned j=0;j<5;j++){
    Voice v={0};uint32_t lengths[]={4,5,63,1024,65536},len=lengths[j],a=j==0?2:0;
    int16_t *sample=malloc(len*sizeof(*sample));assert(sample);memcpy(sample,data,len*sizeof(*sample));
    init_voice(&v,sample,len,a,len,l,a,m,0);uint32_t rates[]={1,ONE/4,ONE,ONE*4,MAX_RATE};
    unsigned audible=0;
    for(unsigned b=0;b<3000;b++){
        uint32_t lo=(b%97==0)?FULL120-l:l;
        ultra_block(&v,out,a,len,rates[(b/600)%5],lo,14400,65535,pitch);
        for(unsigned i=0;i<N;i++){assert(out[i]>=-32768*65535 && out[i]<=32767*65535);audible|=(out[i]!=0);}
        assert(v.p.f<ONE && v.grain[0].f<ONE && v.grain[1].f<ONE);
    }
    if(j==4 && m!=M_SCRB)assert(audible);free(sample);tests++;
 }
 for(uint32_t n=1;n<33554432;n=n*2+1)for(uint32_t v=0;v<=FULL120;v+=137){assert(portion(v,n)==(uint64_t)v*n/FULL120);}
 /* Cache equivalence, including repeated hits and changes to source length. */
 RegionCache rc={0};uint32_t rng=12345;
 for(unsigned k=0;k<100000;k++){
    rng=rng*1664525u+1013904223u;uint32_t len=4+rng%33554429u;
    rng=rng*1664525u+1013904223u;uint32_t st=rng%30721u;
    rng=rng*1664525u+1013904223u;uint32_t le=rng%30721u;
    uint32_t a=min_u((uint32_t)((uint64_t)st*len/FULL120),len-2);
    uint32_t span=(uint32_t)((uint64_t)le*len/FULL120);if(span<2)span=2;
    for(unsigned n=0;n<3;n++){prepare_region(&rc,len,st,le);assert(rc.a==a && rc.end==min_u(a+span,len));}
    uint32_t controls[]={0,7680,15360,23040,30720,st};
    for(unsigned j=0;j<6;j++)assert(portion(controls[j],178956971u)==(uint64_t)controls[j]*178956971u/FULL120);
 }
 assert(note_samples(14400,4*3840)==6000);assert(beat_samples(14400)==24000);
 for(unsigned m=13;m<=17;m++){
     Voice v={0};init_voice(&v,data,65536,0,65536,15360,0,m,2);
     for(unsigned b=0;b<400;b++)ultra_block(&v,out,0,65536,ONE,15360,14400,1,pitch);
     if(m==M_GATE)assert(v.cnt==800);
     if(m==M_ORBT)assert(v.slice==6); /* stride 3, 2 jumps */
     if(m==M_OCTV)assert(v.slice==0);
     if(m==M_ROLL)assert(v.p.i<=4920);
 }
 Voice multi[8]={{0}};
 for(unsigned t=0;t<8;t++)init_voice(&multi[t],data,65536,0,65536,0,0,t+10,t);
 for(unsigned b=0;b<10000;b++)for(unsigned t=0;t<8;t++){
    uint32_t a=(b*37+t*17)%65000,end=a+2+(b*73)% (65535-a);
    if(b%301==0)init_voice(&multi[t],data,65536,a,end,b%30721,a,4+((b+t)%26),t);
    ultra_block(&multi[t],out,a,end,ONE+(b%MAX_RATE),b%30721,2400+b%33601,65535,pitch);
 }
 printf("PASS: %u mode/control/length cases x 3000 blocks; arithmetic and new mode state tests.\n",tests);return 0;
}
