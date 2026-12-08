#include <stdint.h>
extern volatile uint8_t fw_render_machine[];
extern volatile int16_t fw_voice_params[],fw_voice_vel[];
extern volatile uint32_t fw_voice_start;
extern const uint32_t fw_pitch_tab[];
extern volatile uint32_t fw_active_track;
extern void fw_fillrect(void *,int32_t,int32_t,int32_t,int32_t,int32_t);
