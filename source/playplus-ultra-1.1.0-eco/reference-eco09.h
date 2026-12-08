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
       M_GATE,M_ROLL,M_ORBT,M_RING,M_OCTV,M_LAST=M_OCTV };
const char play_names[14][8]={"PING","VARI","STUT","SCRB","HALF","SWEL","CRWL","SKIP","DRNK","GATE","ROLL","ORBT","RING","OCTV"};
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
static inline Head forward_interior(const int16_t *base,Head h,int32_t *out,uint32_t rate,uint32_t gain){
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
static inline Head reverse_interior(const int16_t *base,Head h,int32_t *out,uint32_t rate,uint32_t gain){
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
    return p.i<end && end-p.i>block_distance(rate);
}
static inline void advance_block(Head *p,uint32_t rate){advance(p,rate*N);}
static inline int32_t q15(int32_t x,uint32_t g){return (x*(int32_t)g)>>15;}
static inline int32_t triangle(uint32_t p){uint32_t t=p>>16;return t<32768u?(int32_t)(t*2u)-32768:98303-(int32_t)(t*2u);}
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
static inline void gate_block(Voice *v,int32_t *out,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain){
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
static __attribute__((noinline)) void short_grain_block(Voice *v,int32_t *out,uint32_t end,uint32_t r,uint32_t rate,uint32_t gain){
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
/* Called on a valid custom voice only. 32 output samples, no scratch block. */
static void ultra_block(Voice *v,int32_t *out,uint32_t a,uint32_t end,uint32_t rate,uint32_t loop,uint32_t tempo,uint32_t gain,const uint32_t *pitch){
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
    case M_VARI: v->drift=clamp_s(v->drift+(((int32_t)loop-15360)*4474>>15),-3145728,1572864);r=pitch_rate(rate,v->drift,pitch);break;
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
    case M_DRNK:
        if(v->cnt<=N){uint32_t x=random32(v);v->cnt=960+(x%1921u);int32_t u=(int32_t)(x>>16)-32768;
            v->target=32768+((u*(int32_t)portion(loop,32768))>>14);}
        else v->cnt-=N;
        v->speed+=(v->target-v->speed)>>5;
        r=scale_rate(rate,(uint32_t)(v->speed<0?-v->speed:v->speed));break;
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
        LOOP {
        int32_t x=read_at(v,v->p,end);
        if(!v->reverse){advance(&v->p,r);if(v->p.i>=end){v->p=(Head){end-1,0};v->reverse=1;}}
        else {retreat(&v->p,r,point);if(v->p.i<=point){v->p=(Head){point,0};v->reverse=0;}}
        PUT_RAW(x);
    } break;
    case M_STUT:
        if(!v->xf && v->cnt<period && period-v->cnt>=N && v->p.i && inside_block(v->p,end,r)){
            v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;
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
        if(h.i>=a+32u && h.i<point && point-h.i>=32u+block_distance(r)){
            h=forward_interior(base,h,out,r,gain);
        }else{ LOOP {
            if(h.i>=point)h=(Head){a,0};
            int32_t x=read_inside(base,h);uint32_t edge=min_u(h.i-a,point-h.i);
            if(edge<32)x=(x*(int32_t)edge)>>5;
            advance(&h,r);*out++=x*(int32_t)gain;
        }}v->p=h;break;
    }
    case M_ORBT:
        if(v->cnt>=64 && v->cnt<period && period-v->cnt>=N+64 && v->p.i && inside_block(v->p,end,r)){
            v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;
        }
        LOOP {
        if(v->cnt>=period){v->cnt=0;v->slice=(v->slice+amount)&7u;
            /* Exact floor(slice * span / 8), no overflow for supported sample lengths. */
            v->p=(Head){a+((v->slice*span)>>3),0};}
        int32_t x=read_at(v,v->p,end);uint32_t f=fade64(v->cnt,period);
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
            LOOP {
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
        if(!v->xf && !v->drop && v->phase==32768u && v->cnt<1200u-N && v->p.i && inside_block(v->p,end,r)){
            v->p=forward_interior(v->base,v->p,out,r,gain);v->cnt+=N;break;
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
                    PUT(x);phase+=amount;p+=r;}
                p-=32768u;
#else
                LOOP {int32_t x=(read_relative(base,p)*triangle(phase))>>15;
                    PUT(x);phase+=amount;p+=r;}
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
    case M_SWEL: case M_DRNK: {
        /* Proven forward interior; reverse transitions retain the original path. */
        if(v->p.i && inside_block(v->p,end,r) &&
           !(mode==M_SWEL?v->reverse:v->speed<0)){
            v->p=forward_interior(v->base,v->p,out,r,gain);break;
        }
        if((mode==M_SWEL?v->reverse:v->speed<0) && reverse_safe(v->p,a,end,r)){
            v->p=reverse_interior(v->base,v->p,out,r,gain);break;
        }
        LOOP {STOP_IF_DONE
            if(v->p.i>=end){v->done=1;PUT_RAW(0);continue;}
            int32_t x=read_at(v,v->p,end);
            if((mode==M_SWEL&&v->reverse)||(mode==M_DRNK&&v->speed<0)){
                retreat(&v->p,r,a);if(v->p.i<=a){v->reverse=0;v->speed=v->speed<0?-v->speed:v->speed;}
            }else advance(&v->p,r);PUT_RAW(x);
        }break;
    }
    default: { /* VARI and fallback: ordinary forward playback. */
        Head h=v->p;
        if(h.i && inside_block(h,end,r)){v->p=forward_interior(v->base,h,out,r,gain);break;}
        unsigned i=0;
        for(;i<N && h.i<end;i++){
            int32_t x=read_inside(v->base,h);advance(&h,r);*out++=x*(int32_t)gain;
        }
        v->p=h;
        if(i<N){v->done=1;for(;i<N;i++)PUT(0);}
        break;
    }
    }
#undef PUT
#undef PUT_RAW
#undef LOOP
#undef STOP_IF_DONE
}
#endif
