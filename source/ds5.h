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

// Over Bluetooth the console keeps the last report: A1 01, sticks, buttons, triggers (11 bytes, here as two big-endian
// words). Makes a USB report of it, lying flat and still, since this short report has no motion. 0 if it is not one.
int ds5_from_bt(uint64_t w0, uint64_t w1, uint8_t *usb);

// The console reads a Bluetooth DualSense itself, without the PS button. Our virtual pad stands beside it and adds
// that. If the user moved the real one to another number, ours is player 1 and a game gets everything from it.
typedef struct { uint32_t held, menu, psBefore, circleBefore, crossBefore; } BtGate;
enum { BT_REST, BT_PS, BT_ALL };
// What to let through now; `pad` is cut down to it. ms: time since the last call.
int bt_gate(BtGate *g, uint16_t *pad, int port, int inGame, uint32_t ms);
#endif
