#include "../source/ds5.h"
#include <stdio.h>
#include <string.h>
static int bad, n; static uint8_t r[64]; static uint16_t o[24];
#define OK(c) do { ++n; if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void rest(void) { memset(r, 0, 64); r[0] = 1; r[1] = r[2] = r[3] = r[4] = 128; r[8] = 8; }
static int go(void) { return ds5_to_pad(r, 64, o); }
int main(void) {
	int i, k;
	rest(); OK(go()); OK(o[0] == 0 && o[1] == 0x7C && o[2] == 0 && o[3] == 0 && o[4] == 128 && o[7] == 128); for (i = 8; i < 20; ++i) OK(o[i] == 0); for (; i < 24; ++i) OK(o[i] == 512);
	r[10] = 1; go(); OK(o[0] == 1 && o[2] == 0 && o[3] == 0); // PS alone
	static const int hat[9] = { 0x10, 0x30, 0x20, 0x60, 0x40, 0xC0, 0x80, 0x90, 0 };
	for (i = 0; i < 9; ++i) { rest(); r[8] = i; go(); OK(o[2] == hat[i]); OK((o[10] == 255) == !!(hat[i] & 0x10) && (o[8] == 255) == !!(hat[i] & 0x20) && (o[11] == 255) == !!(hat[i] & 0x40) && (o[9] == 255) == !!(hat[i] & 0x80)); }
	struct { int at, bit, word, want, press; } b[] = { {8,0x10,3,0x80,15}, {8,0x20,3,0x40,14}, {8,0x40,3,0x20,13}, {8,0x80,3,0x10,12}, {9,1,3,4,16}, {9,2,3,8,17}, {9,0x10,2,1,0}, {9,0x20,2,8,0}, {9,0x40,2,2,0}, {9,0x80,2,4,0}, {10,2,2,1,0} };
	for (i = 0; i < (int)(sizeof b / sizeof *b); ++i) { rest(); r[b[i].at] |= b[i].bit; go(); OK(o[b[i].word] == b[i].want && o[5 - b[i].word] == 0 && o[0] == 0); for (k = 8; k < 20; ++k) OK(o[k] == (k == b[i].press ? 255 : 0)); }
	rest(); r[5] = 200; r[6] = 5; go(); OK(o[3] == 1 && o[18] == 200 && o[19] == 0);
	rest(); r[1] = 1; r[2] = 2; r[3] = 3; r[4] = 4; go(); OK(o[6] == 1 && o[7] == 2 && o[4] == 3 && o[5] == 4);
	rest(); r[24] = 0; r[25] = 0x20; go(); OK(o[22] == 512 - 113); r[24] = 0; r[25] = 0x80; go(); OK(o[22] <= 1023); // 1 g, and the extreme
	for (i = 0; i < 65536; i += 7) { rest(); for (k = 16; k < 28; k += 2) { r[k] = i; r[k + 1] = i >> 8; } go(); OK(o[20] < 1024 && o[21] < 1024 && o[22] < 1024 && o[23] < 1024); }
	memset(o, 0xAA, sizeof o); rest(); r[0] = 2; OK(!go() && o[0] == 0xAAAA); r[0] = 1; OK(!ds5_to_pad(r, 63, o) && o[0] == 0xAAAA);
	// Bluetooth: the same buttons must come out as over USB
	uint8_t v[64]; uint16_t q[24];
	OK(!ds5_from_bt(0xA102000000000000ull, 0, v)); OK(!ds5_from_bt(0, 0, v));
	for (i = 0; i < 65536; ++i) {
		const uint8_t lx = i, ly = i >> 3, b0 = i >> 8, b1 = i, b2 = i >> 5, l2 = i >> 2, r2 = i >> 7;
		rest(); r[1] = lx; r[2] = ly; r[3] = 7; r[4] = 9; r[5] = l2; r[6] = r2; r[8] = b0; r[9] = b1; r[10] = b2 & 3; r[25] = 0x20; go();
		OK(ds5_from_bt(0xA101000000000000ull | (uint64_t)lx << 40 | (uint64_t)ly << 32 | 7ull << 24 | 9 << 16 | b0 << 8 | b1, (uint64_t)b2 << 56 | (uint64_t)l2 << 48 | (uint64_t)r2 << 40, v));
		OK(ds5_to_pad(v, 64, q) && !memcmp(q, o, sizeof q));
	}
	// What goes through. go2(buttons, port, in a game, ms)
	BtGate g; memset(&g, 0, sizeof g);
#define GATE(ps, d2, port, game, ms) (memset(q, 0, sizeof q), q[0] = ps, q[3] = d2, q[2] = 0x10, bt_gate(&g, q, port, game, ms))
	OK(GATE(0, 0x40, 0, 1, 4) == BT_ALL && q[3] == 0x40);                                    // player 1 in a game
	OK(GATE(0, 0x40, 1, 1, 4) == BT_REST && q[3] == 0 && q[2] == 0 && q[4] == 128);          // beside the real one
	OK(GATE(1, 0x40, 1, 1, 4) == BT_PS && q[0] == 1 && q[3] == 0);
	OK(GATE(0, 0x40, 0, 0, 4) == BT_REST); OK(GATE(1, 0, 0, 0, 4) == BT_PS); OK(GATE(0, 0, 0, 0, 4) == BT_REST); // a short press in the XMB
	for (i = 0; i < 100; ++i) GATE(1, 0, 0, 0, 4); OK(g.menu != 0);                          // held: the menu
	OK(GATE(0, 0x40, 0, 0, 4) == BT_ALL); OK(GATE(0, 0x20, 0, 0, 4) == BT_ALL); OK(GATE(0, 0, 0, 0, 4) == BT_REST); // until circle
	for (i = 0; i < 100; ++i) GATE(1, 0, 0, 0, 4); GATE(0, 0, 0, 0, 4); GATE(1, 0, 0, 0, 4); OK(GATE(0, 0, 0, 0, 4) == BT_REST); // or PS again
	for (i = 0; i < 100; ++i) GATE(1, 0, 0, 0, 4); for (i = 0; i < 7600; ++i) GATE(0, 0, 0, 0, 4); OK(g.menu == 0); // or 30 s
	for (k = 0; k < 4; ++k) { // beside the real one (number 2), in the XMB and in a game: the menu must hear its buttons
		memset(&g, 0, sizeof g); OK(GATE(0, 0x40, k & 1, k >> 1, 4) == (k == 2 ? BT_ALL : BT_REST));
		for (i = 0; i < 100; ++i) GATE(1, 0, k & 1, k >> 1, 4);
		OK(GATE(0, 0x40, k & 1, k >> 1, 4) == BT_ALL && q[3] == 0x40); OK(GATE(0, 0, k & 1, k >> 1, 4) == BT_ALL);
		for (i = 0; i < 2400; ++i) GATE(0, 0, k & 1, k >> 1, 4); OK(g.menu != 0); for (i = 0; i < 200; ++i) GATE(0, 0, k & 1, k >> 1, 4); OK(g.menu == 0);
		OK(GATE(0, 0x40, k & 1, k >> 1, 4) == (k == 2 ? BT_ALL : BT_REST));
	}
	uint8_t w[DS5_OUT]; ds5_output(w, 10, 20, 1); OK(w[0] == 2 && w[3] == 10 && w[4] == 20 && w[44] == 0x0A && w[45] == 64); ds5_output(w, 0, 0, 99); OK(w[44] == 4); ds5_output(w, 0, 0, -1); OK(w[44] == 4);
	printf("%d checks, %d failed\n", n, bad); return bad != 0;
}
