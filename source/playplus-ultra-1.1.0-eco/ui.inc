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
