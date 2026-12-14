#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    PAD_A = 1 << 0, PAD_B = 1 << 1, PAD_X = 1 << 2, PAD_Y = 1 << 3,
    PAD_LB = 1 << 4, PAD_RB = 1 << 5, PAD_LT = 1 << 6, PAD_RT = 1 << 7,
    PAD_UP = 1 << 8, PAD_DOWN = 1 << 9, PAD_LEFT = 1 << 10, PAD_RIGHT = 1 << 11,
    PAD_START = 1 << 12, PAD_SELECT = 1 << 13,
};
typedef struct {
    uint64_t timestamp_us;
    uint32_t buttons;
    int16_t x, y, rx, ry;
    uint16_t lt, rt;
    uint8_t player;
} pad_report_t;
void linecore_submit_pad(const pad_report_t* report);
void linecore_start_bluetooth(void);

#ifdef __cplusplus
}
#endif
