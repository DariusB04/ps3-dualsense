// DualSense USB reports <-> PS3 pad data. No system calls here, so it is tested on a PC (tests/test_ds5.c).
#ifndef DS5_H
#define DS5_H
#include <stdint.h>

#define DS5_VID 0x054C
#define DS5_PID 0x0CE6      // DualSense
#define DS5_EDGE_PID 0x0DF2 // DualSense Edge
#define DS5_REPORT 64
#define DS5_OUT 48
#define PAD_WORDS 24 // the length with pressure and motion

// b: one input report as it came over USB. out: the first PAD_WORDS values of the PS3's pad data.
// Returns 0 if this is not a full input report; out is then untouched.
int ds5_to_pad(const uint8_t *b, int len, uint16_t *out);
// A report that sets both motors (0-255), the light bar and the player lights (port 0-6).
void ds5_output(uint8_t *b, uint8_t small, uint8_t large, int port);
#endif
