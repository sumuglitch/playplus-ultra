#define ULTRA_ECO 1
#define ULTRA_SHORT_GRAIN_BLEND 1
#define play_names old_names
#include "reference-eco10.h"
void old_init(void *v,const int16_t *b,uint32_t l,uint32_t a,uint32_t e,uint32_t lo,uint32_t p,unsigned m,unsigned t){init_voice(v,b,l,a,e,lo,p,m,t);}
void old_block(void *v,int32_t *o,uint32_t a,uint32_t e,uint32_t r,uint32_t lo,uint32_t t,uint32_t g,const uint32_t *p){ultra_block(v,o,a,e,r,lo,t,g,p);}
size_t old_size(void){return sizeof(Voice);}
