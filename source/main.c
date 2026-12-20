// DualSense on PS3 over USB and Bluetooth: an XMB (VSH) plugin. Each controller becomes a virtual PS3 pad, PS button included.
// USB callbacks only copy a report; one worker thread does everything else.
#include <string.h>
#include <stdio.h>
#include <ppu-lv2.h>
#include <ppu-asm.h>
#include <io/pad.h>
#include <usb/usb.h>
#include <sys/moduleexport.h>
#include <sys/systime.h>
#include <sys/file.h>
#include <vsh/vsh.h>
#include <vsh/plugin.h>
#include "ds5.h"

SYS_MODULE_INFO(ds5pad, 0, 1, 0);
SYS_MODULE_START(ds5_start);
SYS_MODULE_STOP(ds5_stop);

// PSL1GHT's usbRegisterExtraLdd hands the system a structure on its own stack. The system calls through it
// later, so ours is static and goes to the library function directly.
typedef struct { const char *name ATTRIBUTE_PRXPTR; opd32 *probe ATTRIBUTE_PRXPTR; opd32 *attach ATTRIBUTE_PRXPTR; opd32 *detach ATTRIBUTE_PRXPTR; } LddOps;
extern s32 usbRegisterExtraLddEx(LddOps *ops, u16 vendor, u16 product);
extern s32 usbUnregisterExtraLddEx(LddOps *ops);

enum { MAX = 4, FREE = 0, STARTING, READY, GONE };
typedef struct {
	u8 in[DS5_REPORT] __attribute__((aligned(128)));
	u8 out[128] __attribute__((aligned(128)));
	u8 last[DS5_REPORT];
	volatile u32 state, seq; // seq is odd while `last` is being written
	volatile u32 outBusy;
	s32 dev, control, inPipe, outPipe, handle, port;
	u32 seen, config, tries;
	usbDeviceRequest set __attribute__((aligned(128)));
} Pad;
static Pad s_pad[MAX];
static LddOps s_ops[2];
static vsh_plugin_thread s_worker;

static void onInput(s32 result, s32 count, void *arg);
static void ask(Pad *p) { if (p->state == READY) usbInterruptTransfer(p->inPipe, p->in, DS5_REPORT, onInput, p); }
static void onInput(s32 result, s32 count, void *arg) {
	Pad *p = (Pad *)arg;
	if (p->state != READY) return;
	if (result == 0 && count >= DS5_REPORT) {
		++p->seq; __sync_synchronize();
		memcpy(p->last, p->in, DS5_REPORT);
		__sync_synchronize(); ++p->seq;
	}
	ask(p);
}
static void onOutput(s32 result, s32 count, void *arg) { (void)result; (void)count; ((Pad *)arg)->outBusy = 0; }
static void onConfigured(s32 result, s32 count, void *arg);
static s32 configure(Pad *p) { // the header files do not say which byte order the library wants: try both
	memset(&p->set, 0, sizeof(p->set));
	p->set.bRequest = USB_REQUEST_SET_CONFIGURATION;
	p->set.wValue = p->tries++ ? (u16)(p->config << 8) : (u16)p->config;
	return usbControlTransfer(p->control, &p->set, NULL, onConfigured, p);
}
static void onConfigured(s32 result, s32 count, void *arg) {
	Pad *p = (Pad *)arg; (void)count;
	if (p->state != STARTING) return;
	if (result != 0) { if (p->tries < 2) configure(p); return; }
	p->state = READY;
	ask(p);
}

// The controller is also a sound card; the interface we want is the HID one with an endpoint each way.
static s32 find(s32 dev, usbEndpointDescriptor **in, usbEndpointDescriptor **out) {
	u8 *d = NULL; int hid = 0, guard = 0;
	*in = *out = NULL;
	while ((d = (u8 *)usbScanStaticDescriptor(dev, d, 0)) != NULL && ++guard < 128) {
		if (d[1] == USB_DESCRIPTOR_TYPE_INTERFACE) hid = ((usbInterfaceDescriptor *)d)->bInterfaceClass == USB_CLASS_HID;
		else if (d[1] == USB_DESCRIPTOR_TYPE_ENDPOINT && hid) {
			usbEndpointDescriptor *e = (usbEndpointDescriptor *)d;
			if ((e->bmAttributes & 3) != 3) continue;
			if (e->bEndpointAddress & 0x80) *in = e; else *out = e;
		}
	}
	return *in ? 0 : -1;
}
static s32 probe(s32 dev) { usbEndpointDescriptor *i, *o; return find(dev, &i, &o); }
static s32 attach(s32 dev) {
	usbEndpointDescriptor *in, *out;
	usbConfigDescriptor *c = (usbConfigDescriptor *)usbScanStaticDescriptor(dev, NULL, USB_DESCRIPTOR_TYPE_CONFIG);
	Pad *p = NULL; int i;
	if (!c || find(dev, &in, &out)) return -1;
	for (i = 0; i < MAX && !p; ++i) if (s_pad[i].state == FREE) p = &s_pad[i];
	if (!p) return -1;
	memset(p, 0, sizeof(*p));
	p->dev = dev; p->handle = p->port = -1;
	p->control = usbOpenPipe(dev, NULL);
	p->inPipe = usbOpenPipe(dev, in);
	p->outPipe = out ? usbOpenPipe(dev, out) : -1;
	if (p->control < 0 || p->inPipe < 0) return -1;
	usbSetPrivateData(dev, p);
	p->state = STARTING;
	p->config = c->bConfigurationValue;
	if (configure(p)) { p->state = FREE; return -1; }
	return 0;
}
static s32 detach(s32 dev) { Pad *p = (Pad *)usbGetPrivateData(dev); if (p) p->state = GONE; return 0; } // the system closes the pipes

// One system call per function: PSL1GHT's macros declare fixed register variables.
static void padRegister(u8 *info, s32 *handle, u32 capability) { lv2syscall4(574, (u64)info, (u64)handle, 5, capability); }
static void padIntoGames(s32 handle, u32 *on) { lv2syscall4(573, (u64)handle, 0x100, (u64)on, 4); }
// Registers a pad that says it has pressure, motion and motors, and lets its data reach games too.
static void plugIn(Pad *p) {
	static u8 info[0x114]; u32 on = 1; s32 h = -1;
	padRegister(info, &h, 0x1F << 1);
	if (h < 0) h = ioPadLddRegisterController();
	if (h < 0) return;
	p->handle = h;
	sysUsleep(10000);
	padIntoGames(h, &on);
	p->port = ioPadLddGetPortNo(h);
	if (p->port >= 0) ioPadSetPortSetting(p->port, PAD_SETTINGS_PRESS_ON | PAD_SETTINGS_SENSOR_ON);
	if (p->outPipe >= 0) {
		ds5_output(p->out, 0, 0, p->port);
		p->outBusy = 1;
		if (usbInterruptTransfer(p->outPipe, p->out, DS5_OUT, onOutput, p)) p->outBusy = 0;
	}
	vshNotify("DualSense connected");
}
static void unplug(Pad *p) {
	if (p->handle >= 0) ioPadLddUnregisterController(p->handle);
	p->handle = -1; p->state = FREE;
}
// ---- Bluetooth ----
// The console pairs with a DualSense by itself and treats it as a simple controller, dropping the PS button. The whole
// report still lies in the kernel's Bluetooth work area; we only ever read it. The place is that of firmware 4.93 CEX
// (found by the DualSense-PS3 project), so nothing is read on any other version.
#define BT_WORK_POINTER (0x800000000034FBB0ull - 0x3680ull)
static struct { s32 handle, port, source; u32 scan, fresh; u64 work, w0, w1; BtGate gate; } s_bt = { .handle = -1, .port = -1, .source = -1 };
static u64 kernelRead(u64 at) { lv2syscall1(6, at); return_to_user_prog(u64); }
static void note(const char *line) {
	static s32 size; s32 fd = -1; u64 n;
	if (size > 8000 || sysLv2FsOpen("/dev_hdd0/tmp/ds5pad.txt", SYS_O_WRONLY | SYS_O_CREAT | (size ? SYS_O_APPEND : SYS_O_TRUNC), &fd, 0666, NULL, 0)) return;
	sysLv2FsWrite(fd, line, strlen(line), &n); sysLv2FsClose(fd); size += (s32)strlen(line);
}
static int rightFirmware(void) {
	char b[256]; s32 fd = -1; u64 n = 0;
	if (sysLv2FsOpen("/dev_flash/vsh/etc/version.txt", SYS_O_RDONLY, &fd, 0, NULL, 0)) return 0;
	if (sysLv2FsRead(fd, b, sizeof(b) - 1, &n)) n = 0;
	sysLv2FsClose(fd);
	b[n < sizeof(b) ? n : 0] = 0;
	return strstr(b, "04.9300") != NULL;
}
static void btFind(void) {
	char t[160]; int ok = rightFirmware();
	const u64 a = ok ? kernelRead(BT_WORK_POINTER) : 0;
	// a refused call gives an error code, which is no address in the kernel's 256 MB
	s_bt.work = (a >> 32) == 0x80000000u && (u32)a >= 0x10000u && (u32)a < 0x0FFFFF00u && !(a & 7) ? a : 0;
	snprintf(t, sizeof(t), "firmware 4.93: %d, work area %08x%08x, used: %d\n", ok, (u32)(a >> 32), (u32)a, s_bt.work != 0); note(t);
}
static void btOff(void) {
	if (s_bt.handle >= 0) ioPadLddUnregisterController(s_bt.handle);
	s_bt.handle = s_bt.port = s_bt.source = -1;
}
// The real controller. The system's list says which number it has, but not reliably what it is, so the reports have the
// last word: the short DualSense one is 10 bytes with zeros after it, and the counter in its last byte moves on.
static int btStreaming(void) {
	static u64 before; static u32 moving;
	const u64 w0 = kernelRead(s_bt.work + 0xE8), w1 = kernelRead(s_bt.work + 0xF0);
	if ((w0 >> 48) != 0xA101 || (w1 & 0xFFFFFFFFFFull) != 0) { moving = 0; before = w1; return 0; }
	if (w1 != before) moving = 6; else if (moving) --moving; // 3 s without a new report: gone
	before = w1;
	return moving != 0;
}
static s32 btSource(int streaming) {
	static char was[400]; char t[400]; padInfo2 i; padInfo o; s32 n, r, r1, best = -1, any = -1; int at;
	memset(&i, 0, sizeof(i)); memset(&o, 0, sizeof(o));
	r = ioPadGetInfo2(&i); r1 = ioPadGetInfo(&o);
	at = snprintf(t, sizeof(t), "reports %d, list %x/%x:", streaming, (unsigned)r, (unsigned)r1);
	for (n = 0; n < MAX_PORT_NUM && at < (int)sizeof(t) - 60; ++n) {
		const int on = (!r && (i.port_status[n] & 1)) || (!r1 && (o.status[n] & 1));
		if (!on) continue;
		at += snprintf(t + at, sizeof(t) - at, " [%d type %x can %x id %04x:%04x]", (int)n, (unsigned)i.device_type[n], (unsigned)i.device_capability[n], o.vendor_id[n], o.product_id[n]);
		if (n == s_bt.port || i.device_type[n] == PAD_TYPE_LDD || i.device_type[n] == 4) continue;
		any = n;
		if (!(i.device_capability[n] & 1) || (o.vendor_id[n] == DS5_VID && (o.product_id[n] == DS5_PID || o.product_id[n] == DS5_EDGE_PID))) best = n;
	}
	if (strcmp(t, was)) { strcpy(was, t); note(t); note("\n"); }
	if (!streaming) return -1;
	return best >= 0 ? best : any >= 0 ? any : MAX_PORT_NUM; // connected without a number we know
}
static void btScan(void) {
	const int streaming = btStreaming(); const s32 from = btSource(streaming); char t[160];
	if (from < 0) { btOff(); return; }
	s_bt.source = from;
	if (s_bt.handle < 0) {
		static u8 info[0x114]; u32 on = 1; s32 h = -1;
		padRegister(info, &h, 0x1F << 1);
		if (h < 0) h = ioPadLddRegisterController();
		if (h < 0) return;
		s_bt.handle = h; memset(&s_bt.gate, 0, sizeof(s_bt.gate)); s_bt.fresh = 1;
		sysUsleep(10000);
		s_bt.port = ioPadLddGetPortNo(h);
		if (s_bt.port == 0) padIntoGames(h, &on); // beside the real one at player 1 a game must not see a second
		snprintf(t, sizeof(t), "real controller at %d, ours at %d\n", (int)from, (int)s_bt.port); note(t);
		vshNotify("DualSense connected without a cable");
	}
	else {
		const s32 port = ioPadLddGetPortNo(s_bt.handle);
		if (port >= 0 && port != s_bt.port) btOff(); // moved by the user: start over in its new place
	}
}
static void btFeed(u32 ms) {
	static padData d; static u16 sent[PAD_WORDS]; static u32 since; static int noted;
	u8 r[DS5_REPORT]; u64 w0, w1; int what;
	if (s_bt.handle < 0) return;
	w0 = kernelRead(s_bt.work + 0xE8); w1 = kernelRead(s_bt.work + 0xF0);
	// twice the same in a row, or it was caught halfway through a change
	if (w0 != kernelRead(s_bt.work + 0xE8) || !ds5_from_bt(w0, w1, r)) return;
	memset(&d, 0, sizeof(d));
	if (!ds5_to_pad(r, DS5_REPORT, d.button)) return;
	const u32 mode = vshmain_get_running_mode();
	what = bt_gate(&s_bt.gate, d.button, s_bt.port, mode == VSH_RUNNING_GAME || mode == VSH_RUNNING_EMULATOR, ms);
	since += ms;
	if (!s_bt.fresh && !memcmp(sent, d.button, sizeof(sent)) && (what == BT_REST || since < 50)) return;
	if (what == BT_PS && !noted) { noted = 1; note("PS button seen\n"); }
	d.len = PAD_WORDS;
	if (ioPadLddDataInsert(s_bt.handle, &d)) return;
	memcpy(sent, d.button, sizeof(sent)); since = 0; s_bt.fresh = 0;
}

static void feed(Pad *p) {
	static padData d; u8 r[DS5_REPORT];
	const u32 s = p->seq;
	if ((s & 1) || s == p->seen) return;
	__sync_synchronize(); memcpy(r, p->last, sizeof(r)); __sync_synchronize();
	if (p->seq != s) return; // a newer report came in meanwhile: next round
	p->seen = s;
	memset(&d, 0, sizeof(d));
	if (!ds5_to_pad(r, DS5_REPORT, d.button)) return;
	d.len = PAD_WORDS;
	ioPadLddDataInsert(p->handle, &d);
}
// The plugin may be started at every boot, so it must not be able to lock the console into a crash at every boot.
// The mark exists from the start until 10 quiet seconds have passed. Finding it means the last run did not get
// that far: this run then does nothing, and the next one tries again.
static const char kMark[] = "/dev_hdd0/tmp/ds5pad.boot";
static int markSet(void) {
	s32 fd = -1;
	if (sysLv2FsOpen(kMark, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, 0666, NULL, 0)) return 0;
	sysLv2FsClose(fd);
	return 1;
}
static int markFound(void) { sysFSStat st; return sysLv2FsStat(kMark, &st) == 0; }
static void markClear(void) { sysLv2FsUnlink(kMark); }

static void run(vsh_plugin_thread *t) {
	static const u16 id[2] = { DS5_PID, DS5_EDGE_PID };
	int i, ok = 0;
	u64 quiet;
	if (markFound()) {
		markClear();
		for (i = 0; i < 150 && !vshPluginShouldStop(t); ++i) sysUsleep(100000);
		vshNotify("DualSense plugin skipped once: the last start did not finish");
		return;
	}
	markSet();
	for (i = 0; i < 50 && !vshPluginShouldStop(t); ++i) sysUsleep(100000); // let the XMB finish starting
	for (i = 0; i < 2; ++i) {
		s_ops[i].name = "ds5pad"; s_ops[i].probe = (opd32 *)__get_opd32(probe);
		s_ops[i].attach = (opd32 *)__get_opd32(attach); s_ops[i].detach = (opd32 *)__get_opd32(detach);
		if (usbRegisterExtraLddEx(&s_ops[i], DS5_VID, id[i]) == 0) ok |= 1 << i;
	}
	vshNotify(ok ? "DualSense plugin ready: plug the controller in" : "DualSense plugin: no USB access");
	btFind();
	quiet = sysGetSystemTime() + 10000000ull;
	while ((ok || s_bt.work) && !vshPluginShouldStop(t)) {
		int any = 0, cable = 0;
		if (quiet && (u64)sysGetSystemTime() > quiet) { quiet = 0; markClear(); }
		for (i = 0; i < MAX; ++i) {
			Pad *p = &s_pad[i];
			if (p->state != FREE) cable = 1;
			if (p->state == GONE) unplug(p);
			else if (p->state == READY) { any = 1; if (p->handle < 0 && p->seq >= 2) plugIn(p); if (p->handle >= 0) feed(p); }
		}
		if (s_bt.work) { // the cable goes first
			const u32 ms = s_bt.handle >= 0 ? 4 : 100;
			if (cable) btOff();
			else { if ((s_bt.scan += ms) >= 500) { s_bt.scan = 0; btScan(); } btFeed(ms); }
		}
		sysUsleep(any ? 2000 : s_bt.handle >= 0 ? 4000 : 100000);
	}
	markClear();
	btOff();
	for (i = 0; i < 2; ++i) if (ok >> i & 1) usbUnregisterExtraLddEx(&s_ops[i]);
	sysUsleep(50000); // callbacks under way must end before the module goes
	for (i = 0; i < MAX; ++i) if (s_pad[i].state != FREE) unplug(&s_pad[i]);
}
int ds5_start(size_t n, void *a) { (void)n; (void)a; vshPluginThreadStart(&s_worker, run, 1000, 0x4000, "ds5pad"); return SYS_PRX_RESIDENT; }
int ds5_stop(size_t n, void *a) { (void)n; (void)a; vshPluginThreadStop(&s_worker); return SYS_PRX_STOP_OK; }
