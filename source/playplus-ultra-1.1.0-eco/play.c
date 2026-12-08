#define ULTRA_ECO 1
#define ULTRA_SHORT_GRAIN_BLEND 1
/* SPDX-License-Identifier: GPL-2.0-or-later
 * PLAY+ Ultra experimental replacement DSP, for the PLAY+ 0.4 integration.
 * Original integration: JohanStache (with Claude). New DSP candidate.
 */
#ifndef PLAY_ULTRA_ENGINE_H
#define PLAY_ULTRA_ENGINE_H
#include <stdint.h>
#include <stddef.h>
#define FULL120 30720
#define N 32u
#define ONE 65536u
#define MAX_RATE (32u*ONE-1u)
enum { M_PING=4,M_VARI,M_STUT,M_SCRB,M_HALF,M_SWEL,M_CRWL,M_SKIP,M_DRNK,
       M_GATE,M_ROLL,M_ORBT,M_RING,M_OCTV,
       M_MOSA,M_FOLD,M_BITS,M_DIFF,M_SLEW,M_FLIP,M_RECT,M_DENT,M_PALM,M_DUBL,M_SWNG,M_PULS,M_LAST=M_PULS };
const char play_names[26][8]={"PING","VARI","STUT","SCRB","HALF","SWEL","CRWL","SKIP","DRNK","GATE","ROLL","ORBT","RING","OCTV","MOSA","FOLD","BITS","DIFF","SLEW","FLIP","RECT","DENT","PALM","DUBL","SWNG","PULS"};
typedef struct { uint32_t i,f; } Head;
/* Four words per voice. Cache only pure control-derived values; no audio,
 * no clock/transport state, no pointers to cached sample memory. */
typedef struct { uint32_t key,dep,x,y; } ModeCache;
typedef struct { uint32_t len,key,a,end; } RegionCache;
typedef struct {
    const int16_t *base; uint32_t len;
    Head p,old,grain[2],window;
    uint32_t cnt, phase, seed, xf, drop, slice, period;
    int32_t drift, speed, target, hx,hy,lp1,lp2;
    uint8_t mode,on,done,reverse;
    ModeCache cache;
    RegionCache region;
} Voice;
static inline uint32_t min_u(uint32_t a,uint32_t b){return a<b?a:b;}
static inline int32_t clamp_s(int32_t x,int32_t a,int32_t b){return x<a?a:x>b?b:x;}
static inline uint32_t portion(uint32_t v,uint32_t n){
    /* exact floor(v*n/30720), without 64-bit multiplication or overflow */
    if(v>=FULL120)return n;
    if(v==0)return 0;
    if(v==15360u)return n>>1;
    if(v==7680u)return n>>2;
    if(v==23040u)return (n>>2)*3u+(((n&3u)*3u)>>2);
    return (n/FULL120)*v + ((n%FULL120)*v)/FULL120;
}
/* Region cache used by the firmware adapter. Inputs already clamped;
 * len in [4,33554432]. Never retain a sample pointer in the cache. */
static inline void prepare_region(RegionCache *c,uint32_t len,uint32_t start,uint32_t length){
    uint32_t key=(start<<16)|length;
    if(c->len==len && c->key==key)return;
    uint32_t a=min_u(portion(start,len),len-2);
    uint32_t span=portion(length,len);if(span<2)span=2;
    c->len=len;c->key=key;c->a=a;c->end=min_u(a+span,len);
}
static inline uint32_t scale_rate(uint32_t r,uint32_t q15){
    /* safe for r <= MAX_RATE and q15 <= 131072 */
    uint32_t x=(r>>15)*q15+(((r&32767u)*(q15>>2))>>13);
    return min_u(x,MAX_RATE);
}
static inline void advance(Head *p,uint32_t r){uint32_t f=p->f+(r&65535u);p->i+=(r>>16)+(f>>16);p->f=f&65535u;}
static inline void retreat(Head *p,uint32_t r,uint32_t a){
    uint32_t f=r&65535u, d=(r>>16)+(p->f<f);
    if(p->i<a || d>p->i-a){p->i=a;p->f=0;return;}
    p->i-=d;p->f=(p->f-f)&65535u;
}
/* ULTRA_ECO is an explicitly lower-fidelity optional build, not the default. */
static inline int32_t read_inside(const int16_t *base,Head p){
    uint32_t j=p.i?p.i-1:0;
#ifdef ULTRA_ECO
    return base[p.f>=32768u?p.i:j];
#else
    int32_t y=base[j],d=(int32_t)base[p.i]-y;
    return y+((d*(int32_t)(p.f>>1))>>15);
#endif
}
/* Base points to the sample immediately before the initial integer position.
 * Phase is block-relative Q16. 32*MAX_RATE + 65535 fits in uint32_t.
 * Only call after a bounds check and with initial integer position > 0. */
static inline int32_t read_relative(const int16_t *base,uint32_t phase){
    const int16_t *p=base+(phase>>16);
#ifdef ULTRA_ECO
    return p[(phase>>15)&1u];
#else
    int32_t y=p[0],d=(int32_t)p[1]-y;
    return y+((d*(int32_t)((phase&65535u)>>1))>>15);
#endif
}
static inline Head relative_finish(Head h,uint32_t phase){
    h.i+=phase>>16;h.f=phase&65535u;return h;
}
static inline void zero_block(int32_t *out){
    for(unsigned i=0;i<N;i++)out[i]=0;
}
/* One-head, proven interior. Constant integer stride avoids interpolation
 * when fractional phase is zero; 1x is a contiguous read. */
static inline Head forward_interior(const int16_t *restrict base,Head h,int32_t *restrict out,uint32_t rate,uint32_t gain){
    const int16_t *src=base+h.i-1;
    uint32_t phase=h.f;
    if(!gain){zero_block(out);return relative_finish(h,phase+rate*N);}
    if(!rate){
        int32_t x=read_relative(src,phase)*(int32_t)gain;
        for(unsigned i=0;i<N;i++)out[i]=x;
        return h;
    }
    if(!(rate&65535u)
#ifndef ULTRA_ECO
       && h.f<2u
#endif
    ){
        uint32_t stride=rate>>16;
#ifdef ULTRA_ECO
        src+=h.f>=32768u;
#endif
        if(stride==1){for(unsigned i=0;i<N;i++)out[i]=(int32_t)src[i]*(int32_t)gain;}
        else {uint32_t j=0;for(unsigned i=0;i<N;i++,j+=stride)out[i]=(int32_t)src[j]*(int32_t)gain;}
        h.i+=stride*N;return h;
    }
#ifdef ULTRA_ECO
    phase+=32768u;
    for(unsigned i=0;i<N;i++){out[i]=(int32_t)src[phase>>16]*(int32_t)gain;phase+=rate;}
    phase-=32768u;
#else
    for(unsigned i=0;i<N;i++){out[i]=read_relative(src,phase)*(int32_t)gain;phase+=rate;}
#endif
    return relative_finish(h,phase);
}
/* Reverse path does not cross the lower playback boundary. */
static inline int reverse_safe(Head h,uint32_t a,uint32_t end,uint32_t rate){
    return h.i<end && h.i>a && h.i-a>((rate*N+65535u)>>16);
}
static inline Head reverse_interior(const int16_t *restrict base,Head h,int32_t *restrict out,uint32_t rate,uint32_t gain){
    uint32_t dist=(rate*N+65535u)>>16;
    h.i-=dist;const int16_t *src=base+h.i-1;
    uint32_t phase=(dist<<16)+h.f;
    if(!gain){zero_block(out);return relative_finish(h,phase-rate*N);}
#ifdef ULTRA_ECO
    phase+=32768u;
    if(!rate){int32_t x=(int32_t)src[phase>>16]*(int32_t)gain;for(unsigned i=0;i<N;i++)out[i]=x;}
    else if(!(rate&65535u)){
        uint32_t j=phase>>16,stride=rate>>16;
        for(unsigned i=0;i<N;i++,j-=stride)out[i]=(int32_t)src[j]*(int32_t)gain;
    }else{
        for(unsigned i=0;i<N;i++){out[i]=(int32_t)src[phase>>16]*(int32_t)gain;phase-=rate;}
        return relative_finish(h,phase-32768u);
    }
    phase-=32768u+rate*N;
#else
    for(unsigned i=0;i<N;i++){out[i]=read_relative(src,phase)*(int32_t)gain;phase-=rate;}
#endif
    return relative_finish(h,phase);
}
static inline int32_t read_at(const Voice *v,Head p,uint32_t end){
    return p.i<end?read_inside(v->base,p):0;
}
static inline uint32_t block_distance(uint32_t rate){return (rate*N+65535u)>>16;}
static inline int inside_block(Head p,uint32_t end,uint32_t rate){
    return p.i<end && end-p.i>((p.f+rate*N)>>16);
}
static inline void advance_block(Head *p,uint32_t rate){advance(p,rate*N);}
#ifdef ULTRA_ECO
/* Exact 32-frame portion of the original 64-frame jump crossfade.
 * Preconditions: both heads interior and no jump/event before block end. */
static __attribute__((noinline)) void jump_interior(Voice *restrict v,int32_t *restrict out,uint32_t rate,uint32_t gain){
    Head h=v->p,o=v->old;uint32_t p=h.f+32768u,q=o.f+32768u,xf=v->xf;
    const int16_t *src=v->base+h.i-1,*old=v->base+o.i-1;
    if(!gain){zero_block(out);p+=rate*N;q+=rate*N;xf-=N;}
    else if(h.f==o.f){
        for(unsigned i=0;i<N;i++){uint32_t j=p>>16;int32_t x=src[j],y=old[j];
            out[i]=(x+(((y-x)*(int32_t)xf)>>6))*(int32_t)gain;p+=rate;--xf;}
        q=p;
    }else{
        for(unsigned i=0;i<N;i++){int32_t x=src[p>>16],y=old[q>>16];
            out[i]=(x+(((y-x)*(int32_t)xf)>>6))*(int32_t)gain;p+=rate;q+=rate;--xf;}
    }
    v->p=relative_finish(h,p-32768u);v->old=relative_finish(o,q-32768u);v->xf=xf;
}
#endif

static inline int32_t q15(int32_t x,uint32_t g){return (x*(int32_t)g)>>15;}
static inline int32_t triangle(uint32_t p){uint32_t t=p>>16;return (int32_t)(((t<<1)&65535u) ^ (65535u*(t>>15)))-32768;}
static inline uint32_t random32(Voice *v){v->seed=v->seed*1664525u+1013904223u;return v->seed;}
static inline uint32_t beat_samples(uint32_t tempo){return 345600000u/(tempo<2400?2400:tempo>36000?36000:tempo);}
static inline uint32_t note_samples(uint32_t tempo,uint32_t control){
    static const uint8_t divs[8]={3,4,6,8,12,16,24,48};
    return (beat_samples(tempo)*divs[min_u(control/3840,7)])/48;
}
/* Short-overlap grain mode: 32-frame linear blend around the midpoint of
 * each original 1024-frame weight ramp. Transport and grain resets unchanged.
 * Only active in the deliberately lower-cost 0.9 ECO build. */
static inline uint32_t grain_weight(uint32_t w){
#ifdef ULTRA_SHORT_GRAIN_BLEND
    return w<=496u?0u:w>=528u?1024u:(w-496u)<<5;
#else
    return w;
#endif
}
static inline uint32_t fade64(uint32_t i,uint32_t n){return min_u(64,min_u(i,n>i?n-i:0));}
static inline void jump(Voice *v,uint32_t i){v->old=v->p;v->p=(Head){i,0};v->xf=64;}
static inline int32_t cross(Voice *v,int32_t s,uint32_t rate,uint32_t end){
    if(v->xf){int32_t o=read_at(v,v->old,end);s+=((o-s)*(int32_t)v->xf)>>6;advance(&v->old,rate);--v->xf;}return s;
}
static inline void init_voice(Voice *v,const int16_t *base,uint32_t len,uint32_t a,uint32_t end,uint32_t loop,uint32_t pos,unsigned mode,unsigned track){
    uint32_t seed=v->seed?v->seed:(0x12345678u+track*0x9e3779b9u);
    /* Explicit fields avoid a compiler-emitted memset dependency. */
    v->base=base;v->len=len;v->p=(Head){pos,0};v->old=v->p;
    v->grain[0]=v->grain[1]=v->window=v->p;
    v->cnt=v->phase=v->xf=v->drop=v->slice=v->period=0;v->seed=seed;
    v->drift=v->hx=v->hy=v->lp1=v->lp2=0;v->speed=v->target=32768;
    if(mode==M_SKIP)v->phase=32768;
    v->mode=(uint8_t)mode;v->on=1;v->done=v->reverse=0;v->cache.key=0;
    if(mode==M_SWEL){v->p.i=a+min_u(portion(loop,end-a),end-a-1);v->reverse=v->p.i>a;}
    if(mode==M_SCRB){v->p.i=a+min_u(portion(loop,end-a),end-a-1);v->hx=read_at(v,v->p,end);}
}
/* Pitch lookup supplied by the existing firmware integration, Q29 ratio. */
static inline uint32_t pitch_rate(uint32_t rate,int32_t semis,const uint32_t *pitch){
    int32_t idx=clamp_s(10752+semis/384,0,14848);
    uint32_t ratio=pitch[idx];
    /* ratio Q29 -> Q15; cap the ratio at 4x */
    return scale_rate(rate,min_u(ratio>>14,131072));
}
/* GATE is isolated from other dispatch, optimizing all-closed blocks. */
static inline void gate_block(Voice *restrict v,int32_t *restrict out,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain){
    ModeCache *c=&v->cache;uint32_t key=(M_GATE<<16)|loop;
    if(c->key!=key || c->dep!=tempo){
        c->key=key;c->dep=tempo;c->x=beat_samples(tempo)>>2;c->y=32+portion(loop,c->x-32);
    }
    uint32_t period=c->x,amount=c->y;
    if(v->cnt>period)v->cnt=period;
    if(v->cnt<period && period-v->cnt>=N && inside_block(v->p,end,rate)){
        if(!gain || v->cnt>=amount){
            advance_block(&v->p,rate);v->cnt+=N;if(v->cnt==period)v->cnt=0;
            zero_block(out);return;
        }
        if(v->p.i && v->cnt>=64 && amount-v->cnt>=N+64){
            v->p=forward_interior(v->base,v->p,out,rate,gain);v->cnt+=N;return;
        }
    }
    for(unsigned i=0;i<N;i++){
        if(v->done){out[i]=0;continue;}
        if(v->cnt>=period)v->cnt=0;
        uint32_t f=fade64(v->cnt,amount);
        int32_t x=f&&gain?read_at(v,v->p,end):0;
        if(f!=64)x=(x*(int32_t)f)>>6;
        if(v->p.i<end)advance(&v->p,rate);else v->done=1;
        if(++v->cnt>=period)v->cnt=0;out[i]=x*(int32_t)gain;
    }
}
#ifdef ULTRA_SHORT_GRAIN_BLEND
/* Isolate the heavy mode so unrelated modes do not inherit its register pressure.
 * For a silent head, the original scalar algorithm stops advancing at end. */
static inline int can_advance(Head h,uint32_t end,uint32_t rate){
    return h.i>=end || inside_block(h,end,rate);
}
static inline void advance_if_live(Head *h,uint32_t end,uint32_t rate){
    if(h->i<end)advance_block(h,rate);
}
static __attribute__((noinline)) void short_grain_block(Voice *restrict v,int32_t *restrict out,uint32_t end,uint32_t r,uint32_t rate,uint32_t gain){
    const uint32_t c=v->phase&2047u,half=c&1023u;
    if(half+N<=1024u && inside_block(v->window,end,r)){
        const uint32_t w=c<1024u?c:2048u-c;
        const uint32_t last=c<1024u?w+N-1u:w-N+1u;
        /* The two endpoints describe the entire monotone weight ramp. */
        const unsigned choose0=w>=528u && last>=528u;
        const unsigned choose1=w<=496u && last<=496u;
        Head *h=&v->grain[choose0?0:1],*other=&v->grain[choose0?1:0];
        if(!gain && can_advance(v->grain[0],end,rate) && can_advance(v->grain[1],end,rate)){
            zero_block(out);advance_if_live(&v->grain[0],end,rate);advance_if_live(&v->grain[1],end,rate);
        }else if((choose0||choose1) && can_advance(*other,end,rate)){
            if(h->i>=end)zero_block(out);
            else if(h->i && inside_block(*h,end,rate))*h=forward_interior(v->base,*h,out,rate,gain);
            else goto scalar;
            advance_if_live(other,end,rate);
        }else if(gain && v->grain[0].i && v->grain[1].i &&
                 inside_block(v->grain[0],end,rate) && inside_block(v->grain[1],end,rate)){
#ifdef ULTRA_ECO
            Head h0=v->grain[0],h1=v->grain[1];
            const int16_t *b0=v->base+h0.i-1,*b1=v->base+h1.i-1;
            uint32_t p0=h0.f+32768u,p1=h1.f+32768u;
            int32_t weight=(int32_t)w,step=c<1024u?1:-1;
            for(unsigned i=0;i<N;i++){
                int32_t z;uint32_t g=grain_weight((uint32_t)weight);
                if(!g)z=b1[p1>>16];else if(g==1024u)z=b0[p0>>16];
                else{int32_t x=b0[p0>>16],y=b1[p1>>16];z=y+(((x-y)*(int32_t)g)>>10);}
                out[i]=z*(int32_t)gain;p0+=rate;p1+=rate;weight+=step;
            }
            v->grain[0]=relative_finish(h0,p0-32768u);v->grain[1]=relative_finish(h1,p1-32768u);
#else
            goto scalar;
#endif
        }else goto scalar;
        advance_block(&v->window,r);v->p=v->window;v->phase=(c+N)&2047u;
        if(v->phase==0)v->grain[0]=v->window;else if(v->phase==1024u)v->grain[1]=v->window;
        return;
    }
scalar:
    for(unsigned i=0;i<N;i++){
        if(v->done){out[i]=0;continue;}
        if(v->window.i>=end){v->done=1;out[i]=0;continue;}
        uint32_t c=v->phase&2047u,w=grain_weight(c<1024u?c:2048u-c);
        int32_t z=0;
        if(gain){
            if(!w)z=read_at(v,v->grain[1],end);
            else if(w==1024u)z=read_at(v,v->grain[0],end);
            else {int32_t x=read_at(v,v->grain[0],end),y=read_at(v,v->grain[1],end);z=y+(((x-y)*(int32_t)w)>>10);}
        }
        if(v->grain[0].i<end)advance(&v->grain[0],rate);
        if(v->grain[1].i<end)advance(&v->grain[1],rate);
        advance(&v->window,r);v->phase=(c+1)&2047u;
        if(v->phase==0)v->grain[0]=v->window;else if(v->phase==1024)v->grain[1]=v->window;
        v->p=v->window;out[i]=z*(int32_t)gain;
    }
}
#endif
/* 1.0 ART modes: single reader, no buffers, no new Voice fields.
 * Controls are quantized intentionally for predictable p-locks and low CPU.
 * Playback is one-shot. PALM and DUBL use source-address mapping, not extra heads.
 * All products fit signed 32 bits for gain <=65535. */
static inline uint32_t art_index(uint32_t origin,uint32_t phase){
    uint32_t j=origin+(phase>>16);return j-(j!=0u);
}
static __attribute__((noinline)) void art_block(Voice *restrict v,int32_t *restrict out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t gain){
    const uint32_t mode=v->mode;
    Head h=v->p;
    if(h.i<a)h=(Head){a,0};
    if(h.i>=end){v->p=h;v->done=1;zero_block(out);return;}
    /* 0..15, with endpoint clamped. No division in audio loops. */
    const uint32_t q=min_u(loop>>11,14u)+(loop==FULL120);
    uint32_t n=N,phase=h.f+32768u;
    if(mode==M_SWNG){
        /* Unequal two-part motion: 96 slow blocks then 32 fast blocks, mean 1x
           when rate is not clamped; depth is stepped, updated at block rate. */
        uint32_t delta=(rate>>5)*min_u(q,10u);
        rate=(v->cnt&127u)>=96u?min_u(rate+3u*delta,MAX_RATE):rate-delta;
        ++v->cnt;
    }
    if(end-h.i<=((h.f+rate*(N-1u))>>16)){
        /* Last frame is outside region. A failed check implies a nonzero rate
           and end-h.i <=1024, so the exact boundary division is safe. */
        uint32_t distance=((end-h.i)<<16)-h.f;
        n=min_u(N,1u+(distance-1u)/rate);
    }
    const int16_t *base=v->base;
    const uint32_t origin=h.i;
    const int16_t *src=base+(origin?origin-1u:0u);
    /* At zero rate a stateless transform sees one source value for the whole block.
       Keep block-rate counters, but evaluate the transfer function only once. */
    const unsigned repeat=!rate && mode!=M_MOSA && mode!=M_DIFF && mode!=M_SLEW;
    /* Stateless transforms may skip all source reads while silent. Stateful
       MOSA, DIFF and SLEW must update their histories even at zero gain. */
    if(!gain && mode==M_DIFF){
        v->hx=base[art_index(origin,phase+(n-1u)*rate)];
        advance(&h,rate*n);v->p=h;if(n<N)v->done=1;zero_block(out);return;
    }
    if(!gain && mode!=M_MOSA && mode!=M_SLEW){
        if(mode==M_FLIP || mode==M_DUBL)++v->cnt;
        zero_block(out);advance(&h,rate*n);v->p=h;if(n<N)v->done=1;return;
    }
    if(repeat)n=1;
#define ART_FOR for(uint32_t i=0;i<n;++i,phase+=rate)
#define ART_X ((int32_t)base[art_index(origin,phase)])
#define ART_RUN(...) do { if(origin){ART_FOR {int32_t x=src[phase>>16];__VA_ARGS__;}}else{ART_FOR {int32_t x=base[art_index(0,phase)];__VA_ARGS__;}} } while(0)
#define ART_PUT(x) (*out++=(int32_t)(x)*(int32_t)gain)
    switch(mode){
    case M_MOSA: { /* output-clock sample and hold, 2..32 frames */
        uint32_t count=v->cnt,period=2u*(q+1u);int32_t held=v->hx;
        if(count>=period)count=0;
        /* Chunked hold: one read and multiply per run, not per output frame. */
        uint32_t left=n;
        while(left){
            if(!count)held=ART_X;
            uint32_t run=min_u(left,period-count);int32_t y=held*(int32_t)gain;
            for(uint32_t k=0;k<run;k++)*out++=y;
            phase+=rate*run;left-=run;count+=run;if(count==period)count=0;
        }
        v->cnt=count;v->hx=held;break;}
    case M_FOLD: { /* bipolar triangle wavefold, 1..16 folds */
        uint32_t shift=1u+(q>>2);
        ART_RUN(uint32_t z=(((uint32_t)x<<shift)+32768u)&131071u; int32_t y=(int32_t)((z&65535u)^(65535u*(z>>16)))-32768;ART_PUT(y));
        break;}
    case M_BITS: { /* 15..2 bit quantization, signed floor, zero stays zero */
        uint32_t mask=~((1u<<(1u+min_u(q,13u)))-1u);
        ART_RUN(ART_PUT((int32_t)((uint32_t)x&mask)));break;}
    case M_DIFF: { /* transient extraction; dry component fades in four steps */
        int32_t prev=v->hx;uint32_t shift=1u+(q>>2);
        if(!rate){int32_t x=ART_X,d=(x-prev)>>1;prev=x;
            ART_PUT(d+((x-d)>>shift));int32_t y=(x>>shift)*(int32_t)gain;
            for(uint32_t i=1;i<n;i++)*out++=y;
        }else ART_RUN(int32_t d=(x-prev)>>1;prev=x;ART_PUT(d+((x-d)>>shift)));v->hx=prev;break;}
    case M_SLEW: { /* triangle-like slew distortion */
        int32_t y=v->hy,step=(int32_t)(64u<<(q>>1));
        ART_RUN(y+=clamp_s(x-y,-step,step);ART_PUT(y));v->hy=y;break;}
    case M_FLIP: { /* polarity modulation; 1..8 blocks per half-cycle */
        uint32_t period=1u<<(q>>2);int32_t g=(int32_t)gain;
        if(v->cnt++&period)g=-g;
        if(g>=0){if(n==N && origin){v->p=forward_interior(base,h,out,rate,gain);return;}
            ART_RUN(*out++=x*g);
        }else{const int32_t peak=32767*(int32_t)gain;ART_RUN(*out++=x==-32768?peak:x*g);}break;}
    case M_RECT: { /* half-wave to full-wave rectification, four colors */
        uint32_t shift=q>>2;
        if(!shift){ART_RUN(ART_PUT(x<0?0:x));}
        else{const uint32_t sh=3u-shift;ART_RUN(if(x<0)x=(int32_t)((uint32_t)(-1-x)>>sh);ART_PUT(x));}break;}
    case M_DENT: { /* piecewise compression; soft corners via bit shift */
        int32_t limit=(int32_t)(2048u+(15u-q)*1792u);
        ART_RUN(int32_t knee=clamp_s(x,-limit,limit);ART_PUT(knee+((x-knee)>>2)));break;}
    case M_PALM: { /* alternating mirrored source-address cells, 32..4096 samples */
        uint32_t cell=32u<<(q>>1),mask=cell-1u,span=end-a;
        uint32_t first=art_index(origin,phase),last=art_index(origin,phase+(n-1u)*rate);
        /* Most blocks stay inside one cell: calculate reflection once. */
        if(first>=a && ((first-a)^ (last-a))<cell){
            uint32_t k=first-a;
            if(!(k&cell)){
                if(n==N && h.i){v->p=forward_interior(base,h,out,rate,gain);return;}
                ART_FOR {ART_PUT(ART_X);}
            }else{
                uint32_t start=k&~mask,width=min_u(cell,span-start),mirror=2u*(a+start)+width-1u;
                if(origin){uint32_t anchor=mirror-origin+1u;ART_FOR {ART_PUT(base[anchor-(phase>>16)]);}}
                else {ART_FOR {ART_PUT(base[mirror-art_index(origin,phase)]);}}
            }
        }else {ART_FOR {uint32_t j=art_index(origin,phase);if(j<a)j=a;
            uint32_t k=j-a;if(k&cell){uint32_t start=k&~mask;
                uint32_t width=min_u(cell,span-start);k=start+width-1u-(k&mask);}
            ART_PUT(base[a+k]);}}break;}
    case M_DUBL: { /* tape-echo strobe: 8 dry blocks, 8 delayed blocks;
                    no simultaneous reads and no history buffer */
        uint32_t delay=32u<<(q>>1),wet=(v->cnt++&8u)!=0u;
        if(!wet){
            if(n==N && h.i){v->p=forward_interior(base,h,out,rate,gain);return;}
            ART_FOR {ART_PUT(ART_X);}
        }else if(origin>delay && art_index(origin,phase)>=a+delay){
            const int16_t *src=base+origin-1u-delay;
            ART_FOR {ART_PUT((int32_t)src[phase>>16]>>1);}
        }else if(art_index(origin,phase+(n-1u)*rate)<a+delay){
            for(uint32_t i=0;i<n;++i)*out++=0;phase+=n*rate;
        }else {ART_FOR {uint32_t j=art_index(origin,phase);
            int32_t x=j>=a+delay?base[j-delay]:0;ART_PUT(x>>1);}}break;}
    case M_PULS: { /* ternary pulse conversion; variable comparator threshold */
        int32_t th=(int32_t)(256u+q*1792u),positive=32767*(int32_t)gain,negative=-32768*(int32_t)gain;
        ART_RUN(*out++=x>th?positive:x< -th?negative:0);break;}
    default: { /* SWNG: common direct-reader path, one-shot */
        if(n==N && h.i){
            v->p=forward_interior(base,h,out,rate,gain);return;}
        ART_FOR {ART_PUT(ART_X);}break;}
    }
#undef ART_RUN
#undef ART_FOR
#undef ART_X
#undef ART_PUT
    if(repeat){const int32_t y=out[-1];for(uint32_t i=1;i<N;i++)*out++=y;n=N;}
    phase-=32768u;v->p=relative_finish(h,phase);
    if(n<N){v->done=1;for(uint32_t i=n;i<N;++i)*out++=0;}
}

/* Low-register-pressure one-head modes. No timing cache or second mode switch. */
static __attribute__((noinline)) void motion_block(Voice *restrict v,int32_t *restrict out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t gain,const uint32_t *pitch){
    if(v->done){zero_block(out);return;}
    Head h=v->p;if(h.i<a)h=(Head){a,0};
    uint32_t mode=v->mode,r=rate;unsigned rev=0;
    if(mode==M_VARI){
        v->drift=clamp_s(v->drift+(((int32_t)loop-15360)*4474>>15),-3145728,1572864);
        r=pitch_rate(rate,v->drift,pitch);
    }else if(mode==M_DRNK){
        if(v->cnt<=N){uint32_t x=random32(v);v->cnt=960+(x%1921u);int32_t u=(int32_t)(x>>16)-32768;
            v->target=32768+((u*(int32_t)portion(loop,32768))>>14);}
        else v->cnt-=N;
        v->speed+=(v->target-v->speed)>>5;
        rev=v->speed<0;r=scale_rate(rate,(uint32_t)(rev?-v->speed:v->speed));
    }else rev=v->reverse!=0;
    if(!rev && h.i && inside_block(h,end,r)){v->p=forward_interior(v->base,h,out,r,gain);return;}
    if(rev && reverse_safe(h,a,end,r)){v->p=reverse_interior(v->base,h,out,r,gain);return;}
    const int16_t *base=v->base;unsigned i=0;
    if(rev){
        for(;i<N && h.i<end;i++){
            int32_t x=gain?read_inside(base,h):0;out[i]=x*(int32_t)gain;
            retreat(&h,r,a);
            if(h.i<=a){v->reverse=0;v->speed=v->speed<0?-v->speed:v->speed;++i;break;}
        }
        /* If still reversing at sample end, the forward loop sees end and does not render. */
    }
    for(;i<N && h.i<end;i++){
        int32_t x=gain?read_inside(base,h):0;out[i]=x*(int32_t)gain;advance(&h,r);
    }
    v->p=h;if(i<N){v->done=1;for(;i<N;i++)out[i]=0;}
}
/* Called on a valid custom voice only. 32 output samples, no scratch block. */
static __attribute__((noinline)) void legacy_block(Voice *restrict v,int32_t *restrict out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain,const uint32_t *pitch){
    uint32_t span=end-a, mode=v->mode, r=rate, period=0, point=a, alpha=0, amount=0;
    int32_t signed_move=0;
    if(v->done){zero_block(out);return;}
    if(v->p.i<a){v->p=(Head){a,0};}
    if(mode==M_GATE){gate_block(v,out,end,rate,loop,tempo,gain);return;}
    if(mode==M_CRWL && v->window.i<a){v->window=v->grain[0]=v->grain[1]=(Head){a,0};}
    /* Stable p-lock/control values need no repeated division or lookup setup.
       All keys include the mode and raw LOOP; dependency is span or tempo. */
    ModeCache *c=&v->cache;
    switch(mode){
    case M_PING: case M_SCRB: case M_ROLL: {
        uint32_t key=(mode<<16)|loop;
        if(c->key!=key || c->dep!=span){
            c->key=key;c->dep=span;
            c->x=mode==M_ROLL?min_u(span,240+portion(loop,9360)):
                 min_u(portion(loop,span),span-(mode==M_PING?2u:1u));
        }
        point=a+c->x;
        if(mode!=M_ROLL && v->p.i>=end)v->p=(Head){end-1,0};
        if(mode==M_SCRB){
            int32_t delta=(int32_t)point-(int32_t)v->p.i;
            signed_move=clamp_s(delta,-24575,24575)*85;
            if(delta==0)v->p.f=0;
        }
        break;}
    case M_STUT: case M_ORBT: case M_OCTV: {
        uint32_t key=(mode<<16)|loop;
        if(c->key!=key || c->dep!=tempo){
            c->key=key;c->dep=tempo;
            c->x=mode==M_STUT?note_samples(tempo,loop):beat_samples(tempo)>>2;
            c->y=mode==M_ORBT?1+2*portion(loop,3):loop;
        }
        period=c->x;amount=c->y;break;}
    case M_HALF: {
        uint32_t key=(mode<<16)|loop;
        if(c->key!=key){c->key=key;c->x=portion(loop,32768);c->y=25952-((c->x*16810)>>15);}
        amount=c->x;alpha=c->y;
        r=scale_rate(rate>>1,(uint32_t)(32768+(((triangle(v->phase)*475+triangle(v->cnt)*115)>>15)*(int32_t)amount>>15)));v->phase+=53687u*N;v->cnt+=626349u*N;break;}
    case M_CRWL: /* Keep the pitch table read live; cache only its index. */
        if(loop<256)amount=0;
        else{
            uint32_t key=(mode<<16)|loop;
            if(c->key!=key){c->key=key;c->x=(loop*10752u)/FULL120;}
            amount=min_u(pitch[c->x]>>14,32768);
        }
        r=scale_rate(rate,amount);break;
    case M_SKIP: case M_RING: {
        uint32_t key=(mode<<16)|loop;
        if(c->key!=key){c->key=key;c->x=mode==M_SKIP?portion(loop,16384):894785u+portion(loop,178956971u);}
        amount=c->x;break;}
    default:break;
    }
    if(period && v->cnt>period)v->cnt=period;
    /* Dispatch once per block. Each case is its own tight audio loop.
       No indirect calls, per-sample mode tests or dynamic division. */
#define PUT(x) (*out++=clamp_s((x),-32768,32767)*(int32_t)gain)
#define PUT_RAW(x) (*out++=(x)*(int32_t)gain)
#define LOOP for(unsigned i=0;i<N;i++)
#define STOP_IF_DONE if(v->done){*out++=0;continue;}
    /* All-silent spans with no event inside the block. State still advances. */
    if(mode==M_SKIP && !v->xf && v->drop>=N && !v->phase && v->cnt<1200u-N && inside_block(v->p,end,r)){
        advance_block(&v->p,r);v->cnt+=N;v->drop-=N;zero_block(out);return;
    }
    if(mode==M_STUT && !v->xf && v->cnt<period && period-v->cnt>=N && v->p.i>=end){
        v->cnt+=N;zero_block(out);return;
    }
    switch(mode){
    case M_PING:
        if(!v->reverse && v->p.i && inside_block(v->p,end,r)){
            v->p=forward_interior(v->base,v->p,out,r,gain);break;
        }
        if(v->reverse && reverse_safe(v->p,point,end,r)){
            v->p=reverse_interior(v->base,v->p,out,r,gain);break;
        }
        {Head h=v->p;unsigned rev=v->reverse;const int16_t *base=v->base;
        LOOP {
            int32_t x=gain&&h.i<end?read_inside(base,h):0;
            if(!rev){advance(&h,r);if(h.i>=end){h=(Head){end-1,0};rev=1;}}
            else {retreat(&h,r,point);if(h.i<=point){h=(Head){point,0};rev=0;}}
            PUT_RAW(x);
        }v->p=h;v->reverse=(uint8_t)rev;}break;
    case M_STUT:
        if(v->cnt<period && period-v->cnt>=N && v->p.i && inside_block(v->p,end,r)){
            if(!v->xf){v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;}
#ifdef ULTRA_ECO
            if(v->xf>=N && v->old.i && inside_block(v->old,end,r)){
                jump_interior(v,out,r,gain);v->cnt+=N;break;
            }
#endif
        }
        LOOP {
        if(v->cnt>=period){jump(v,a);v->cnt=0;}
        int32_t x=cross(v,read_at(v,v->p,end),r,end);
        if(v->p.i<end)advance(&v->p,r);v->cnt++;PUT_RAW(x);
    } break;
    case M_SCRB: {
        /* Direction stays fixed for the entire block. Retain DC blocker in registers. */
        Head h=v->p;int32_t hx=v->hx,hy=v->hy;const int16_t *base=v->base;
        uint32_t move=(uint32_t)(signed_move<0?-signed_move:signed_move);
        if(!move){
            const int32_t x=read_inside(base,h);
            if(x==hx && (uint32_t)hy<256u){const int32_t y=hy*(int32_t)gain;LOOP {*out++=y;}break;}
            LOOP {int32_t y=x-hx+hy-(hy>>8);hx=x;hy=clamp_s(y,-131072,131071);PUT(y);}
            v->hx=hx;v->hy=hy;break;
        }
        if((signed_move>=0 && h.i && inside_block(h,end,move)) ||
           (signed_move<0 && reverse_safe(h,a,end,move))){
            uint32_t dist=signed_move<0?block_distance(move):0;
            h.i-=dist;uint32_t p=(dist<<16)+h.f;
            base+=h.i-1;
#ifdef ULTRA_ECO
            p+=32768u;
            LOOP {
                p+=(uint32_t)signed_move;
                int32_t x=base[p>>16],y=x-hx+hy-(hy>>8);
                hx=x;hy=clamp_s(y,-131072,131071);PUT(y);
            }
            p-=32768u;
#else
            LOOP {
                p+=(uint32_t)signed_move;
                int32_t x=read_relative(base,p),y=x-hx+hy-(hy>>8);
                hx=x;hy=clamp_s(y,-131072,131071);PUT(y);
            }
#endif
            h=relative_finish(h,p);
        }else if(signed_move>=0){ LOOP {
            advance(&h,(uint32_t)signed_move);if(h.i>=end)h=(Head){end-1,0};
            int32_t x=read_inside(base,h),y=x-hx+hy-(hy>>8);
            hx=x;hy=clamp_s(y,-131072,131071);PUT(y);
        }}else{ LOOP {
            retreat(&h,(uint32_t)-signed_move,a);
            int32_t x=read_inside(base,h),y=x-hx+hy-(hy>>8);
            hx=x;hy=clamp_s(y,-131072,131071);PUT(y);
        }}v->p=h;v->hx=hx;v->hy=hy;break;
    }
    case M_CRWL: {
#ifdef ULTRA_SHORT_GRAIN_BLEND
        short_grain_block(v,out,end,r,rate,gain);break;
#else
        /* Common interior: both grains and transport remain valid for 32 frames,
           and neither grain restarts. Local heads and linear weight ramp. */
        uint32_t c0=v->phase&2047u;
        if((c0&1023u)>0 && (c0&1023u)+N<1024u &&
           v->grain[0].i && v->grain[1].i &&
           inside_block(v->window,end,r) && inside_block(v->grain[0],end,rate) &&
           inside_block(v->grain[1],end,rate)){
            Head h0=v->grain[0],h1=v->grain[1];
            int32_t w=c0<1024u?(int32_t)c0:2048-(int32_t)c0;
            const int32_t dw=c0<1024u?1:-1;
            const int16_t *b0=v->base+h0.i-1,*b1=v->base+h1.i-1;
            uint32_t p0=h0.f,p1=h1.f;
            if(!gain){zero_block(out);p0+=rate*N;p1+=rate*N;}
            else if(p0==p1 && h0.i==h1.i){
                /* Identical grains need only one sample reader. */
                Head next=forward_interior(v->base,h0,out,rate,gain);
                p0=((next.i-h0.i)<<16)+next.f;p1=p0;
            }
#ifdef ULTRA_ECO
            else if(!rate){
                const int32_t x=b0[(p0+32768u)>>16],y=b1[(p1+32768u)>>16];
                int32_t mix=(x-y)*w,step=(x-y)*dw;
                LOOP {*out++=(y+(mix>>10))*(int32_t)gain;mix+=step;}
            }
#endif
            else if(p0==p1){
                /* Both grains have the same rate and phase. Share index and fraction. */
                if(!(rate&65535u)
#ifndef ULTRA_ECO
                   && p0<2u
#endif
                ){
                    uint32_t stride=rate>>16;
#ifdef ULTRA_ECO
                    b0+=p0>=32768u;b1+=p0>=32768u;
#endif
                    LOOP {
                        int32_t x=b0[i*stride],y=b1[i*stride];
                        *out++=(y+(((x-y)*w)>>10))*(int32_t)gain;w+=dw;
                    }
                    p0+=rate*N;p1=p0;
                }else{
#ifdef ULTRA_ECO
                    p0+=32768u;
                    LOOP {
                        uint32_t j=p0>>16;int32_t x=b0[j],y=b1[j];
                        *out++=(y+(((x-y)*w)>>10))*(int32_t)gain;p0+=rate;w+=dw;
                    }
                    p0-=32768u;
#else
                    LOOP {
                        int32_t x=read_relative(b0,p0),y=read_relative(b1,p0);
                        *out++=(y+(((x-y)*w)>>10))*(int32_t)gain;p0+=rate;w+=dw;
                    }
#endif
                    p1=p0;
                }
            }else{
#ifdef ULTRA_ECO
                p0+=32768u;p1+=32768u;
                LOOP {
                    int32_t x=b0[p0>>16],y=b1[p1>>16];
                    *out++=(y+(((x-y)*w)>>10))*(int32_t)gain;p0+=rate;p1+=rate;w+=dw;
                }
                p0-=32768u;p1-=32768u;
#else
                LOOP {
                    int32_t x=read_relative(b0,p0),y=read_relative(b1,p1);
                    *out++=(y+(((x-y)*w)>>10))*(int32_t)gain;p0+=rate;p1+=rate;w+=dw;
                }
#endif
            }
            v->grain[0]=relative_finish(h0,p0);v->grain[1]=relative_finish(h1,p1);advance_block(&v->window,r);
            v->p=v->window;v->phase=c0+N;break;
        }
        LOOP {
        STOP_IF_DONE
        if(v->window.i>=end){v->done=1;PUT_RAW(0);continue;}
        uint32_t c=v->phase&2047u,w=grain_weight(c<1024?c:2048-c);
        int32_t x=w?read_at(v,v->grain[0],end):0,y=w<1024?read_at(v,v->grain[1],end):0;
        int32_t z=y+(((x-y)*(int32_t)w)>>10);
        if(v->grain[0].i<end)advance(&v->grain[0],rate);
        if(v->grain[1].i<end)advance(&v->grain[1],rate);
        advance(&v->window,r);v->phase=(c+1)&2047u;
        if(v->phase==0)v->grain[0]=v->window;else if(v->phase==1024)v->grain[1]=v->window;
        v->p=v->window;PUT_RAW(z);
        }break;
#endif
    }
    case M_ROLL: {
        Head h=v->p;const int16_t *base=v->base;
        if(!r){
            if(h.i>=point)h=(Head){a,0};
            uint32_t edge=min_u(h.i-a,point-h.i);int32_t x=gain?read_inside(base,h):0;
            if(edge<32)x=(x*(int32_t)edge)>>5;int32_t y=x*(int32_t)gain;
            LOOP {*out++=y;}
        }else if(h.i>=a+32u && h.i<point && point-h.i>=32u+block_distance(r)){
            h=forward_interior(base,h,out,r,gain);
        }else{ LOOP {
            if(h.i>=point)h=(Head){a,0};
            int32_t x=read_inside(base,h);uint32_t edge=min_u(h.i-a,point-h.i);
            if(edge<32)x=(x*(int32_t)edge)>>5;
            advance(&h,r);*out++=x*(int32_t)gain;
        }}v->p=h;break;
    }
    case M_ORBT:
        if(v->cnt<period && period-v->cnt>=N && v->p.i>=end){v->cnt+=N;zero_block(out);break;}
        if(v->cnt>=64 && v->cnt<period && period-v->cnt>=N+64 && v->p.i && inside_block(v->p,end,r)){
            v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;
        }
        LOOP {
        if(v->cnt>=period){v->cnt=0;v->slice=(v->slice+amount)&7u;
            /* Exact floor(slice * span / 8), no overflow for supported sample lengths. */
            v->p=(Head){a+((v->slice*span)>>3),0};}
        uint32_t f=fade64(v->cnt,period);int32_t x=f&&gain?read_at(v,v->p,end):0;
        if(f!=64)x=(x*(int32_t)f)>>6;
        if(v->p.i<end)advance(&v->p,r);v->cnt++;PUT_RAW(x);
    } break;
    case M_OCTV: {
        const uint32_t alt=amount<15360?r>>1:min_u(r<<1,MAX_RATE);
        const uint32_t fast_rate=v->slice?alt:r;
        if(v->cnt<period && period-v->cnt>=N && v->p.i && inside_block(v->p,end,fast_rate)){
            v->p=forward_interior(v->base,v->p,out,fast_rate,gain);v->cnt+=N;break;
        }
        LOOP {STOP_IF_DONE
            if(v->cnt>=period){v->cnt=0;v->slice^=1;}
            int32_t x=read_at(v,v->p,end);
            if(v->p.i<end)advance(&v->p,v->slice?alt:r);else v->done=1;
            v->cnt++;PUT_RAW(x);
        }break;
    }
    case M_HALF:
        if(v->p.i && inside_block(v->p,end,r)){
            Head h=v->p;uint32_t phase=h.f;const int16_t *base=v->base+h.i-1;
            int32_t lp1=v->lp1,lp2=v->lp2;
#ifdef ULTRA_ECO
            phase+=32768u;
            if(!r){const int32_t x=base[phase>>16];
                LOOP {lp1+=((x-lp1)*(int32_t)alpha)>>15;lp2+=((lp1-lp2)*(int32_t)alpha)>>15;PUT_RAW(lp2);}
            }else LOOP {
                int32_t x=base[phase>>16];
                lp1+=((x-lp1)*(int32_t)alpha)>>15;
                lp2+=((lp1-lp2)*(int32_t)alpha)>>15;
                phase+=r;PUT_RAW(lp2);
            }
            phase-=32768u;
#else
            LOOP {
                int32_t x=read_relative(base,phase);
                lp1+=((x-lp1)*(int32_t)alpha)>>15;
                lp2+=((lp1-lp2)*(int32_t)alpha)>>15;
                phase+=r;PUT_RAW(lp2);
            }
#endif
            v->p=relative_finish(h,phase);v->lp1=lp1;v->lp2=lp2;break;
        }
        LOOP {
        STOP_IF_DONE
        if(v->p.i>=end){v->done=1;PUT_RAW(0);continue;}
        int32_t x=read_at(v,v->p,end);
        v->lp1+=((x-v->lp1)*(int32_t)alpha)>>15;
        v->lp2+=((v->lp1-v->lp2)*(int32_t)alpha)>>15;
        advance(&v->p,r);PUT_RAW(v->lp2);
    } break;
    case M_SKIP:
        if(!v->drop && v->phase==32768u && v->cnt<1200u-N && v->p.i && inside_block(v->p,end,r)){
            if(!v->xf){v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;}
#ifdef ULTRA_ECO
            if(v->xf>=N && v->old.i && inside_block(v->old,end,r)){
                jump_interior(v,out,r,gain);v->cnt+=N;break;
            }
#endif
        }
        LOOP {
        STOP_IF_DONE
        if(v->p.i>=end){v->done=1;PUT_RAW(0);continue;}
        if(++v->cnt>=1200){v->cnt=0;uint32_t x=random32(v);if((x>>17)<amount){if(x&1){uint32_t j=1200*(1+((x>>1)&7));jump(v,v->p.i-a>j?v->p.i-j:a);}else if(!v->drop)v->drop=1200*(1+((x>>1)%6));}}
        int32_t x=cross(v,read_at(v,v->p,end),r,end);
        if(v->drop){v->drop--;v->phase=v->phase>512?v->phase-512:0;}else v->phase=min_u(v->phase+512,32768);
        x=q15(x,v->phase);advance(&v->p,r);PUT_RAW(x);
    } break;
    case M_RING: {
        if(v->p.i && inside_block(v->p,end,r)){
            Head h=v->p;uint32_t phase=v->phase,p=h.f;const int16_t *base=v->base+h.i-1;
            if(!gain){zero_block(out);p+=r*N;phase+=amount*N;}
            else {
#ifdef ULTRA_ECO
                p+=32768u;
                LOOP {int32_t x=((int32_t)base[p>>16]*triangle(phase))>>15;
                    PUT_RAW(x==32768?32767:x);phase+=amount;p+=r;}
                p-=32768u;
#else
                LOOP {int32_t x=(read_relative(base,p)*triangle(phase))>>15;
                    PUT_RAW(x==32768?32767:x);phase+=amount;p+=r;}
#endif
            }
            v->p=relative_finish(h,p);v->phase=phase;break;
        }
        LOOP {
        STOP_IF_DONE
        if(v->p.i>=end){v->done=1;PUT(0);continue;}
        int32_t x=(read_at(v,v->p,end)*triangle(v->phase))>>15;
        v->phase+=amount;advance(&v->p,r);PUT(x);
        }break;
    }
    default:zero_block(out);break; /* dispatched outside this function */
    }
#undef PUT
#undef PUT_RAW
#undef LOOP
#undef STOP_IF_DONE
}
/* Keep legacy dispatch isolated from the ART renderer. */
static inline void ultra_block(Voice *restrict v,int32_t *restrict out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain,const uint32_t *pitch){
    if(v->mode<M_MOSA){
        if(v->mode==M_VARI || v->mode==M_SWEL || v->mode==M_DRNK)motion_block(v,out,a,end,rate,loop,gain,pitch);
        else legacy_block(v,out,a,end,rate,loop,tempo,gain,pitch);return;
    }
    if(v->done){zero_block(out);return;}
    art_block(v,out,a,end,rate,loop,gain);
}
#endif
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
/* SPDX-License-Identifier: GPL-2.0-or-later
 * UI hook ABI and fixed addresses follow JohanStache PLAY+ 0.4.
 */
typedef int (*format_fn)(char *,const char *,...);
typedef void (*stock_fmt_fn)(void *,int32_t,char *);
#define PRINT ((format_fn)(uintptr_t)0x40000e82u)
#define SHORT_NAME (*(const char *volatile *)(uintptr_t)0x401ab7f4u)
#define LONG_NAME (*(const char *volatile *)(uintptr_t)0x401ab7ecu)
#define FORMAT_PTR (*(stock_fmt_fn volatile *)(uintptr_t)(0x4197e2f8u+0x72u*84u+32u))
#define STOCK_FORMAT ((stock_fmt_fn)(uintptr_t)0x40065d04u)
static const char *const short_names[26]={"TURN","RATE","NOTE","POS","DUST","REV","SPD","AMT","WALK","DUTY","SIZE","STEP","FREQ","OCT","HOLD","FOLD","BITS","EDGE","SLEW","RATE","RECT","KNEE","CELL","TAP","SWNG","THRS"};
static const char *const long_names[26]={"Turn Point","Drift Rate","Stutter Note","Scrub Position","Dust","Reverse Start","Crawl Speed","Skip Amount","Wander Amount","Gate Duty","Roll Size","Orbit Step","Ring Frequency","Octave Direction","Hold Frames","Fold Drive","Bit Depth","Edge Mix","Slew Rate","Polarity Rate","Rectify Shape","Compression Knee","Mirror Cell","Echo Tap","Swing Depth","Pulse Threshold"};
static const char *const note_names[8]={"1/64","1/32T","1/32","1/16T","1/16","1/8T","1/8","1/4"};
static const char *original_short,*original_long;
static int shown=-1,previous_track=-1,previous_mode=-1;
static int set_label(int mode){
    if(!original_short){original_short=SHORT_NAME;original_long=LONG_NAME;}
    const char *s=original_short,*l=original_long;
    if(mode>=4&&mode<=M_LAST){s=short_names[mode-4];l=long_names[mode-4];}
    shown=mode;
    if(SHORT_NAME==s&&LONG_NAME==l)return 0;
    SHORT_NAME=s;LONG_NAME=l;return 1;
}
void play_seen(int32_t value){set_label(value>>8);}
void loop_fmt(void *obj,int32_t val,char *buf){
    if(shown<4||shown>M_LAST){STOCK_FORMAT(obj,val,buf);return;}
    int v=clamp_s(val,0,FULL120)>>8;
    if(shown==M_VARI){PRINT(buf,"%+d",(v-60)*48/60);return;}
    if(shown==M_STUT){PRINT(buf,"%s",note_names[min_u(v/15,7)]);return;}
    if(shown==M_OCTV){PRINT(buf,"%s",v<60?"DOWN":"UP");return;}
    if(shown==M_ORBT){PRINT(buf,"%d",1+2*(v*3/120));return;}
    if(shown==M_RING){PRINT(buf,"%d",10+v*2000/120);return;}
    if(shown==M_ROLL){PRINT(buf,"%d",5+v*195/120);return;}
    if(shown==M_CRWL&&v==0){PRINT(buf,"FRZ");return;}
    if((shown==M_SKIP||shown==M_DRNK||shown==M_SWEL)&&v==0){PRINT(buf,"OFF");return;}
    if(shown>=M_MOSA){
        unsigned q=min_u((uint32_t)clamp_s(val,0,FULL120)>>11,14u)+(val>=FULL120);
        if(shown==M_MOSA){PRINT(buf,"%d",2*(q+1));return;}
        if(shown==M_FOLD){PRINT(buf,"%dX",2u<<(q>>2));return;}
        if(shown==M_BITS){PRINT(buf,"%d",15-min_u(q,13));return;}
        if(shown==M_PALM||shown==M_DUBL){PRINT(buf,"%d",32u<<(q>>1));return;}
        if(shown==M_FLIP){PRINT(buf,"%d",1u<<(q>>2));return;}
    }
    PRINT(buf,"%d",v);
}
void play_tick(void *ctrl){
    if(FORMAT_PTR==STOCK_FORMAT)FORMAT_PTR=loop_fmt;
    unsigned t=fw_active_track&7u;
    int mode=fw_render_machine[t]==0?fw_voice_params[REC*t+P_PLAY]>>8:0;
    if((int)t!=previous_track||mode!=previous_mode){previous_track=t;previous_mode=mode;if(set_label(mode)&&ctrl)*((volatile uint8_t *)ctrl+0x20)=1;}
}
/* 17x7 bitmaps. Render horizontal runs, not individual pixels. */
static const uint32_t icons[26][7]={
 {0x11111,0x13319,0x17ffd,0x1ffff,0x17ffd,0x13319,0x11111},
 {0x1c001,0x03801,0x00701,0x000e3,0x0001d,0x00003,0x00001},
 {0x11111,0x19999,0x1dddd,0x1fffe,0x1dddd,0x19999,0x11111},
 {0,0x02020,0x05050,0x08888,0x10505,0x00202,0},
 {0x10011,0x10019,0x1555d,0x1fffe,0x1555d,0x10019,0x10011},
 {0x11001,0x13011,0x17c19,0x1ff3e,0x17c19,0x13011,0x11001},
 {0x10001,0x10011,0x15519,0x1aa3e,0x15519,0x10011,0x10001},
 {0x10011,0x10019,0x1f1fd,0x1f1fe,0x1f1fd,0x10019,0x10011},
 {0x10011,0x11019,0x1285d,0x1c5fe,0x1055d,0x10219,0x10011},
 {0x11111,0x19999,0x19999,0x19999,0x19999,0x19999,0x11111},
 {0,0x07ff8,0x04008,0x04788,0x04008,0x07ff8,0},
 {0x10101,0x04444,0x01010,0x04444,0x10101,0,0x1ffff},
 {0x04444,0x0aaaa,0x11111,0,0x11111,0x0aaaa,0x04444},
 {0x0007f,0x00040,0x00040,0x01fc0,0x01000,0x01000,0x1f000},
 {0,0x1f000,0x11000,0x11f00,0x00100,0x001ff,0},
 {0x00100,0x00280,0x04444,0x08888,0x11111,0x02020,0},
 {0x1ffff,0,0x15555,0,0x0aaaa,0,0x1ffff},
 {0,0x00100,0x00280,0x04444,0x08002,0x10001,0},
 {0x0000f,0x00030,0x000c0,0x00300,0x00c00,0x03000,0x1c000},
 {0x1f07c,0x11044,0x11044,0x11fc4,0x00404,0x00404,0x007ff},
 {0,0x04444,0x0aaaa,0x11111,0,0,0x1ffff},
 {0x1ffff,0x10001,0x07ffc,0x04004,0x07ffc,0x10001,0x1ffff},
 {0x10001,0x08002,0x04004,0x02008,0x04004,0x08002,0x10001},
 {0x1e000,0x12000,0x120f0,0x1e090,0x00090,0x000f0,0},
 {0x18018,0x14014,0x14014,0x12024,0x12024,0x08102,0x08102},
 {0x1c71c,0x14514,0x14514,0x14514,0x14514,0x14514,0x1ffff}
};
void play_icon_c(void *obj,int32_t value,void *dst,int32_t x,int32_t y,int32_t centre){
    (void)obj;int mode=value>>8;if(mode<4||mode>M_LAST)return;
    if(centre&255){x-=9;y-=6;}
    for(int row=0;row<7;row++){
        uint32_t bits=icons[mode-4][row];
        for(int col=0;col<17;){
            if(!(bits&(1u<<(16-col)))){col++;continue;}
            int start=col++;while(col<17&&(bits&(1u<<(16-col))))col++;
            fw_fillrect(dst,x+1+start,y+11-row,x+col,y+11-row,1);
        }
    }
}
