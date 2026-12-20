#include "ds5.h"

enum { D1 = 2, D2, RX, RY, LX, LY, P_RIGHT, P_LEFT, P_UP, P_DOWN, P_TRIANGLE, P_CIRCLE, P_CROSS, P_SQUARE, P_L1, P_R1, P_L2, P_R2, SX, SY, SZ, SG };

static int s16(const uint8_t *p) { return (int16_t)(uint16_t)(p[0] | p[1] << 8); }
static uint16_t sensor(int v) { v += 512; return (uint16_t)(v < 0 ? 0 : v > 1023 ? 1023 : v); }

int ds5_to_pad(const uint8_t *b, int len, uint16_t *out) {
	// hat: up, up-right, right, ... clockwise; 8 and more: released. Bits: up 1, right 2, down 4, left 8
	static const uint8_t hats[8] = { 1, 3, 2, 6, 4, 12, 8, 9 };
	if (len < DS5_REPORT || b[0] != 0x01) return 0;
	const unsigned hat = b[8] & 15, h = hat < 8 ? hats[hat] : 0, f = b[8], s = b[9];
	int i;
	for (i = 0; i < PAD_WORDS; ++i) out[i] = 0;
	out[0] = b[10] & 1; // the PS button of a virtual controller
	out[1] = 0x70 | PAD_WORDS / 2;
	out[D1] = (h & 8 ? 0x80 : 0) | (h & 4 ? 0x40 : 0) | (h & 2 ? 0x20 : 0) | (h & 1 ? 0x10 : 0) |
		(s & 0x20 ? 0x08 : 0) | (s & 0x80 ? 0x04 : 0) | (s & 0x40 ? 0x02 : 0) | // Options = START, R3, L3
		((s & 0x10) || (b[10] & 2) ? 0x01 : 0);                                  // Create or touchpad click = SELECT
	const int l2 = b[5] > 10 || (s & 0x04), r2 = b[6] > 10 || (s & 0x08); // a resting finger is not a press
	out[D2] = (f & 0x10 ? 0x80 : 0) | (f & 0x20 ? 0x40 : 0) | (f & 0x40 ? 0x20 : 0) | (f & 0x80 ? 0x10 : 0) |
		(s & 0x02 ? 0x08 : 0) | (s & 0x01 ? 0x04 : 0) | (r2 ? 0x02 : 0) | (l2 ? 0x01 : 0);
	out[LX] = b[1]; out[LY] = b[2]; out[RX] = b[3]; out[RY] = b[4];
	// The DualSense has no pressure-sensitive face buttons: pressed is full pressure
	out[P_RIGHT] = h & 2 ? 255 : 0; out[P_LEFT] = h & 8 ? 255 : 0; out[P_UP] = h & 1 ? 255 : 0; out[P_DOWN] = h & 4 ? 255 : 0;
	out[P_SQUARE] = f & 0x10 ? 255 : 0; out[P_CROSS] = f & 0x20 ? 255 : 0; out[P_CIRCLE] = f & 0x40 ? 255 : 0; out[P_TRIANGLE] = f & 0x80 ? 255 : 0;
	out[P_L1] = s & 0x01 ? 255 : 0; out[P_R1] = s & 0x02 ? 255 : 0; out[P_L2] = l2 ? b[5] : 0; out[P_R2] = r2 ? b[6] : 0;
	// Motion: 8192 per g and 1024 per 60 deg/s there; 113 per g and 123 per 90 deg/s around 512 here.
	// The signs are the expected ones and still have to be checked on a console.
	out[SX] = sensor(-s16(b + 22) * 113 / 8192); // tilt left and right
	out[SY] = sensor(-s16(b + 26) * 113 / 8192); // tilt forward and back
	out[SZ] = sensor(-s16(b + 24) * 113 / 8192); // gravity when it lies flat
	out[SG] = sensor(-s16(b + 18) * 2 / 25);     // turning
	return 1;
}

void ds5_output(uint8_t *b, uint8_t small, uint8_t large, int port) {
	static const uint8_t lights[7] = { 0x04, 0x0A, 0x15, 0x1B, 0x1F, 0x11, 0x0E };
	static const uint8_t colour[7][3] = { { 0, 0, 64 }, { 64, 0, 0 }, { 0, 64, 0 }, { 64, 0, 64 }, { 64, 32, 0 }, { 0, 64, 64 }, { 64, 64, 64 } };
	int i;
	if (port < 0 || port > 6) port = 0;
	for (i = 0; i < DS5_OUT; ++i) b[i] = 0;
	b[0] = 0x02;
	b[1] = 0x03;        // motors, the way a DualShock 4 does it
	b[2] = 0x04 | 0x10; // light bar, player lights
	b[3] = small; b[4] = large;
	b[39] = 0x02; b[42] = 0x02; // take the light bar over from its start-up colour
	b[44] = lights[port];
	b[45] = colour[port][0]; b[46] = colour[port][1]; b[47] = colour[port][2];
}
