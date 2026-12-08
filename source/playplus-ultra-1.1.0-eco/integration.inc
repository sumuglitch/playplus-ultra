/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "digitakt-mk1/core3.h"
#define TEMPO (*(volatile int32_t *)0x4020df10)
typedef struct __attribute__((packed,aligned(2))) { uint32_t base,pos,reserved,rate,reserved2,len; } SampleRecord;
#define VREC(t) ((volatile SampleRecord *)(uintptr_t)(0x8000edc4u + 94u*(t)))
#define REC 53
#define P_PLAY 1
#define P_STRT 4
#define P_LEN 5
#define P_LOOP 6
#define P_LEV 7
static Voice voices[8];
void play_render(int32_t *blocks){
    uint32_t starts=fw_voice_start;
    for(unsigned t=0;t<8;t++){
        Voice *v=&voices[t];
        if(fw_render_machine[t]!=0){v->on=0;continue;}
        const volatile int16_t *p=fw_voice_params+REC*t;
        int mode=p[P_PLAY]>>8;
        if(mode<M_PING || mode>M_LAST){v->on=0;continue;}
        volatile SampleRecord *rec=VREC(t);
        const int16_t *base=(const int16_t *)(uintptr_t)rec->base;
        uint32_t len=rec->len;
        int32_t *out=blocks+32*t;
        if(!base || len<4 || len>33554432u){v->on=0;for(unsigned i=0;i<32;i++)out[i]=0;continue;}
        unsigned fresh=(starts>>t)&1u;
        /* A finished voice with unchanged identity cannot be reactivated by
         * control changes alone. The pure region cache is refreshed on retrig. */
        if(v->done && v->on && !fresh && v->base==base && v->len==len && v->mode==mode){zero_block(out);continue;}
        prepare_region(&v->region,len,(uint32_t)clamp_s(p[P_STRT],0,FULL120),
                       (uint32_t)clamp_s(p[P_LEN],0,FULL120));
        uint32_t a=v->region.a,end=v->region.end,loop=(uint32_t)clamp_s(p[P_LOOP],0,FULL120);
        if(fresh || !v->on || v->base!=base || v->len!=len || v->mode!=mode){
            uint32_t pos=a;
            if(!fresh && v->base==base){uint32_t sp=rec->pos;if(sp>=a && sp<end)pos=sp;}
            init_voice(v,base,len,a,end,loop,pos,(unsigned)mode,t);
            if(!fresh && mode==M_SWEL){v->p=(Head){pos,0};v->reverse=0;}
        }
        /* A completed custom voice must still zero its stock block. No gain, tempo or pitch work is needed. */
        if(v->done){zero_block(out);continue;}
        uint32_t vel=(uint32_t)clamp_s(fw_voice_vel[t],0,32512),lev=(uint32_t)clamp_s(p[P_LEV],0,32512);
        uint32_t g=((((vel*lev)>>12)*(lev>>4))>>8)*1696u>>16;
        /* Only these four render modes use the current tempo. */
        int32_t tempo=(mode==M_STUT || mode==M_GATE || mode==M_ORBT || mode==M_OCTV)?TEMPO:14400;
        uint32_t rate=rec->rate>>11;
        ultra_block(v,out,a,end,min_u(rate,MAX_RATE),loop,(uint32_t)clamp_s(tempo,2400,36000),min_u(g,65535),(const uint32_t *)fw_pitch_tab);
    }
}
