#include <types.h>
#include <loadcore.h>
#include <stdio.h>
#include <sysclib.h>
#include <sysmem.h>
#include <thbase.h>
#include <intrman.h>
#include <sifman.h>
#include <sifcmd.h>
#include <usbd.h>
#include <usbd_macro.h>
#include "usbinput.h"

IRX_ID("usbinput", 1, 0);

static UsbStatus st;

typedef struct { int dev, ctrl, in; u8 buf[8] __attribute__((aligned(16))); } Gun;
static Gun guns[2];
static u8 gun_mode[8] __attribute__((aligned(16))) = { 0, 0, 0, 0, 0, 1 };

static void gun_report(int result, int count, void *arg)
{
    int i = (int)arg;
    if (!st.gun[i].present) return;
    if (result == USB_RC_OK && count >= 6) {
        memcpy(st.gun[i].data, guns[i].buf, 6);
        st.gun[i].reports++;
        st.gun[i].ready = 1;
    }
    sceUsbdInterruptTransfer(guns[i].in, guns[i].buf, 8, gun_report, arg);
}

static void gun_mode_set(int result, int count, void *arg)
{
    (void)result; (void)count;
    if (st.gun[(int)arg].present)
        sceUsbdInterruptTransfer(guns[(int)arg].in, guns[(int)arg].buf, 8, gun_report, arg);
}

static void gun_configured(int result, int count, void *arg)
{
    (void)result; (void)count;
    if (st.gun[(int)arg].present)
        sceUsbdControlTransfer(guns[(int)arg].ctrl, 0x21, USB_REQ_SET_REPORT, 0x200, 0, 6,
                               gun_mode, gun_mode_set, arg);
}

static int gun_probe(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    return d && d->idVendor == 0x0b9a && d->idProduct == 0x016a;
}

static int gun_connect(int dev)
{
    UsbConfigDescriptor *c = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_CONFIG);
    UsbEndpointDescriptor *e = c ? sceUsbdScanStaticDescriptor(dev, c, USB_DT_ENDPOINT) : NULL;
    int i;
    for (i = 0; i < 2 && st.gun[i].present; i++) ;
    if (i == 2 || !e) return -1;

    memset(&st.gun[i], 0, sizeof st.gun[i]);
    guns[i].dev  = dev;
    guns[i].ctrl = sceUsbdOpenPipe(dev, NULL);
    guns[i].in   = sceUsbdOpenPipe(dev, e);
    if (guns[i].ctrl < 0 || guns[i].in < 0) return -1;
    st.gun[i].present = 1;
    sceUsbdSetConfiguration(guns[i].ctrl, c->bConfigurationValue, gun_configured, (void *)i);
    return 0;
}

static int gun_disconnect(int dev)
{
    int i;
    for (i = 0; i < 2; i++)
        if (st.gun[i].present && guns[i].dev == dev) st.gun[i].present = st.gun[i].ready = 0;
    return 0;
}

static sceUsbdLddOps gun_driver = { NULL, NULL, "guncon2", gun_probe, gun_connect, gun_disconnect, 0, 0, 0, 0, 0, NULL };

#define PACKET   896
#define QUEUED   8

static struct {
    int dev, ctrl, in;
    int want_run, want_led, led;
    int gen;
    int format;
} cam;

static u8 iso_buf[QUEUED][PACKET] __attribute__((aligned(64)));
static volatile int in_flight;
static u8 *frame[3];
static int frame_size[3], w_idx, w_pos = -1;
static volatile int newest = -1, reading = -1;

static volatile int ctl_done, ctl_result;
static u8 ctl_buf[16] __attribute__((aligned(16)));

static void ctl_cb(int result, int count, void *arg)
{
    (void)count;
    if ((int)arg != ctl_done) return;
    ctl_result = result;
    ctl_done = 0;
}

static int control(int type, int req, int value, int index, int len)
{
    static int ticket;
    int i, r;
    if (!st.cam.present) return -1;
    if (++ticket <= 0) ticket = 1;
    ctl_done = ticket;
    r = sceUsbdControlTransfer(cam.ctrl, type, req, value, index, len, len ? ctl_buf : NULL, ctl_cb, (void *)ticket);
    for (i = 0; r == USB_RC_OK && ctl_done && i < 1000; i++) DelayThread(500);
    if (r == USB_RC_OK) r = ctl_done ? USB_RC_NORESPONSE : ctl_result;
    ctl_done = 0;
    if (r != USB_RC_OK) st.cam.error = r;
    return r;
}

static void reg_w(int reg, int v) { ctl_buf[0] = v; control(USB_TYPE_VENDOR, 1, 0, reg, 1); }
static int  reg_r(int reg)
{
    ctl_buf[0] = 0;
    return control(USB_DIR_IN | USB_TYPE_VENDOR, 1, 0, reg, 1) == USB_RC_OK ? ctl_buf[0] : 0;
}
static void reg_mask(int reg, int v, int mask) { reg_w(reg, (reg_r(reg) & ~mask) | (v & mask)); }

static void sensor_w(int reg, int v)
{
    reg_w(0x42, reg); reg_w(0x45, v); reg_w(0x47, 0x01);
    DelayThread(4000);
    reg_r(0x47);
}
static int sensor_r(int reg)
{
    reg_w(0x43, reg);
    reg_w(0x47, 0x03); DelayThread(4000); reg_r(0x47);
    reg_w(0x47, 0x05); DelayThread(4000); reg_r(0x47);
    return reg_r(0x45);
}
static void sensor_mask(int reg, int v, int mask) { sensor_w(reg, (sensor_r(reg) & ~mask) | (v & mask)); }

static void reg_table(const u8 *t) { for (; t[0] || t[1]; t += 2) reg_w(t[0], t[1]); }

static void cam_init(int setup)
{
    static const u8 wake[] = { 0x5a,0x6d, 0x53,0x9b, 0x54,0xff, 0x5d,0x03, 0x49,0x01, 0x48,0x00,
                               0x72,0xee, 0x51,0x0f, 0x51,0x00, 0x22,0x00, 0,0 };
    static const u8 mode[] = { 0x5d,0x03, 0x53,0x9f, 0x54,0x0f, 0xa2,0x20, 0xa3,0x18, 0xa4,0x04, 0xa5,0x28,
                               0x37,0x00, 0x55,0x02, 0x22,0x1d, 0x17,0x50, 0x37,0x00, 0x40,0xff, 0x46,0x00,
                               0x59,0x04, 0xff,0x00, 0,0 };
    static const u8 ov7670[] = { 0x3a,0x04, 0x12,0x00, 0x11,0x01, 0x17,0x13, 0x18,0x01, 0x32,0xb6,
                                 0x19,0x02, 0x1a,0x7a, 0x03,0x0a, 0,0 };
    const u8 *t;
    int id, x = 0, div = 0;

    st.cam.error = 0;
    st.cam.setup = setup;
    control(0, USB_REQ_SET_CONFIGURATION, 1, 0, 0);
    reg_table(wake);
    if (cam.format < 0) cam.format = reg_r(0xa0);
    reg_w(0x41, 0x42); reg_w(0x44, 0x43);
    sensor_w(0x12, 0x80);
    DelayThread(150000);
    sensor_r(0x00);
    id = sensor_r(0x0a) << 8; id |= sensor_r(0x0b);
    st.cam.sensor = id;

    reg_table(mode);
    reg_w(0xa0, setup == 0 ? 0x33 : cam.format);

    if ((id & 0xfff0) == 0x7670) {
        reg_w(0x20, 0x0c); reg_w(0x21, 0x38);
        reg_w(0xa4, 0x10); reg_w(0x23, 0xff);
        if (setup < 2) for (t = ov7670; t[0] || t[1]; t += 2) sensor_w(t[0], t[1]);
        x = 4; div = 0x11;
    } else {
        reg_mask(0x20, 0x10, 0x10);
        reg_w(0xa4, 0x0c); reg_w(0x23, 0xff);
        if (setup < 2) {
            sensor_w(0x12, 0x14);
            sensor_mask(0x14, 0x20, 0x20);
            sensor_mask(0x28, 0x00, 0x20);
            sensor_mask(0x2d, 0x40, 0x40);
            sensor_mask(0x67, 0xf0, 0xf0);
            sensor_mask(0x74, 0x20, 0x20);
            sensor_w(0x17, 0x1a); sensor_w(0x18, 0x1a + (320 >> 1));
            sensor_w(0x19, 0x03); sensor_w(0x1a, 0x03 + 240);
            x = 1;
        } else div = 0x11;
    }
    reg_w(0x10, 320 >> 4); reg_w(0x11, 240 >> 3);
    reg_w(0x12, x); reg_w(0x13, 0); reg_w(0x14, 0); reg_w(0x15, 0);
    reg_w(0x16, div);
    reg_w(0x25, 0x03); reg_w(0x26, 0x00);
}

static void cam_packet(const u8 *p, int n)
{
    int i;
    if (n >= 16 && p[0] == 0xff && p[1] == 0xff && p[2] == 0xff && (p[3] == 0x50 || p[3] == 0x51)) {
        if (p[3] == 0x51) {
            st.cam.ends++;
            if (w_pos > 0 && p[9] == 0) {
                frame_size[w_idx] = w_pos;
                newest = w_idx;
                st.cam.frames++; st.cam.seq++;
                for (i = 0; i < 3; i++) if (i != newest && i != reading) { w_idx = i; break; }
            } else if (w_pos != -1) st.cam.dropped++;
            w_pos = -1;
            return;
        }
        if (w_pos > 0) st.cam.dropped++;
        w_pos = -1;
        st.cam.heads++;
        memcpy(st.cam.first, p + 8, 8);
        p += 16; n -= 16;
        if (n < 8) return;
        memcpy(st.cam.first + 8, p, 8);
        if (p[0] != 0xff || p[1] != 0xd8) { st.cam.not_jpeg++; return; }
        w_pos = 0;
    }
    if (w_pos < 0) return;
    if (w_pos + n > CAM_MAX_JPEG) { st.cam.dropped++; w_pos = -1; return; }
    memcpy(frame[w_idx] + w_pos, p, n);
    w_pos += n;
}

static void iso_cb(int result, int count, void *arg)
{
    int i = (int)arg;
    if (st.cam.present && st.cam.running) {
        st.cam.packets++; st.cam.result = result;
        if (count > 0) st.cam.bytes += count;
        if (count > 0) cam_packet(iso_buf[i], count);
        if (sceUsbdIsochronousTransfer(cam.in, iso_buf[i], PACKET, 0, iso_cb, arg) == USB_RC_OK) return;
        st.cam.error = USB_RC_IOREQ;
    }
    in_flight--;
}

static void cam_start(void)
{
    UsbInterfaceDescriptor *f = NULL;
    UsbEndpointDescriptor *e;
    int i, oldstat;

    while ((f = sceUsbdScanStaticDescriptor(cam.dev, f, USB_DT_INTERFACE)) != NULL)
        if (f->bInterfaceNumber == 0 && f->bAlternateSetting == 4) break;
    e = f ? sceUsbdScanStaticDescriptor(cam.dev, f, USB_DT_ENDPOINT) : NULL;
    if (!e || (cam.in = sceUsbdOpenPipe(cam.dev, e)) < 0) { st.cam.error = USB_RC_BADPIPE; return; }

    reg_w(0x51, 0x0f);
    control(USB_RECIP_INTERFACE, USB_REQ_SET_INTERFACE, 4, 0, 0);
    w_pos = -1; w_idx = 0; newest = -1;
    st.cam.running = 1;
    for (i = 0; i < QUEUED; i++) {
        CpuSuspendIntr(&oldstat); in_flight++; CpuResumeIntr(oldstat);
        if (sceUsbdIsochronousTransfer(cam.in, iso_buf[i], PACKET, 0, iso_cb, (void *)i) != USB_RC_OK) {
            CpuSuspendIntr(&oldstat); in_flight--; CpuResumeIntr(oldstat);
            st.cam.error = USB_RC_IOREQ;
        }
    }
    reg_w(0x51, 0x0f); reg_w(0x51, 0x00); reg_w(0x22, 0x1d);
}

static void cam_stop(void)
{
    int i;
    reg_w(0x51, 0x0f);
    st.cam.running = 0;
    for (i = 0; in_flight > 0 && i < 200; i++) DelayThread(1000);
    if (st.cam.present) sceUsbdClosePipe(cam.in);
    control(USB_RECIP_INTERFACE, USB_REQ_SET_INTERFACE, 0, 0, 0);
}

static void cam_thread(void *arg)
{
    unsigned int seen = 0;
    int gen = -1, quiet = 0, setup = 0, i;
    (void)arg;
    for (;;) {
        DelayThread(50000);
        if (!st.cam.present) continue;
        if (gen != cam.gen || !st.cam.ready) {
            if (gen != cam.gen) setup = 0;
            gen = cam.gen;
            for (i = 0; in_flight > 0 && i < 200; i++) DelayThread(1000);
            cam_init(setup);
            if (gen != cam.gen) continue;
            cam.led = -1;
            st.cam.ready = 1;
        }
        if (cam.led != cam.want_led) { cam.led = cam.want_led; reg_mask(0x71, cam.led, 1); }
        if (st.cam.running != cam.want_run) {
            if (cam.want_run) cam_start(); else cam_stop();
            quiet = 0; seen = st.cam.frames;
        }
        if (!st.cam.running) continue;
        if (st.cam.frames != seen) { seen = st.cam.frames; quiet = 0; }
        else if (++quiet > 80) {
            if (!st.cam.frames) setup = (setup + 1) % CAM_SETUPS;
            cam_stop();
            st.cam.ready = 0;
        }
    }
}

static int cam_probe(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    return d && !st.cam.present && d->idVendor == 0x054c && d->idProduct >= 0x0154 && d->idProduct <= 0x0157;
}

static int cam_connect(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    if (st.cam.present) return -1;
    memset(&st.cam, 0, sizeof st.cam);
    cam.dev = dev;
    cam.ctrl = sceUsbdOpenPipe(dev, NULL);
    if (cam.ctrl < 0) return -1;
    st.cam.product = d->idProduct;
    cam.format = -1; cam.want_led = 0;
    st.cam.present = 1;
    return 0;
}

static int cam_disconnect(int dev)
{
    if (st.cam.present && cam.dev == dev) {
        st.cam.present = st.cam.ready = st.cam.running = 0;
        cam.gen++;
    }
    return 0;
}

static sceUsbdLddOps cam_driver = { NULL, NULL, "eyetoy", cam_probe, cam_connect, cam_disconnect, 0, 0, 0, 0, 0, NULL };

static SifRpcDataQueue_t queue __attribute__((aligned(16)));
static SifRpcServerData_t server __attribute__((aligned(16)));
static u8 rpc_buf[256] __attribute__((aligned(16)));
static u8 rpc_out[256] __attribute__((aligned(16)));

static void send_frame(void *ee, UsbFrame *out)
{
    SifDmaTransfer_t t;
    int id, oldstat, i;

    CpuSuspendIntr(&oldstat);
    i = reading = newest;
    out->seq = st.cam.seq;
    CpuResumeIntr(oldstat);
    out->size = 0;
    if (i < 0) return;
    t.src = frame[i]; t.dest = ee; t.size = (frame_size[i] + 63) & ~63; t.attr = 0;
    do {
        CpuSuspendIntr(&oldstat); id = sceSifSetDma(&t, 1); CpuResumeIntr(oldstat);
        if (!id) DelayThread(100);
    } while (!id);
    while (sceSifDmaStat(id) >= 0) DelayThread(100);
    out->size = frame_size[i];
    reading = -1;
}

static void *rpc(int cmd, void *data, int size)
{
    int *arg = data;
    (void)size;
    memset(rpc_out, 0, sizeof(UsbFrame));
    switch (cmd) {
    case USBINPUT_STATUS:  memcpy(rpc_out, &st, sizeof st); break;
    case USBINPUT_CAM_RUN: cam.want_run = arg[0] != 0; break;
    case USBINPUT_CAM_LED: cam.want_led = arg[0] != 0; break;
    case USBINPUT_CAM_GET: send_frame((void *)arg[0], (UsbFrame *)rpc_out); break;
    }
    return rpc_out;
}

static void rpc_thread(void *arg)
{
    (void)arg;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, USBINPUT_RPC_ID, rpc, rpc_buf, NULL, NULL, &queue);
    sceSifRpcLoop(&queue);
}

static int thread(void (*fn)(void *), int prio)
{
    iop_thread_t t;
    t.attr = TH_C; t.option = 0; t.thread = fn; t.stacksize = 0x1000; t.priority = prio;
    return StartThread(CreateThread(&t), NULL);
}

int _start(int argc, char *argv[])
{
    int i;
    (void)argc; (void)argv;

    for (i = 0; i < 3; i++)
        if (!(frame[i] = AllocSysMemory(ALLOC_FIRST, CAM_MAX_JPEG + 64, NULL))) return MODULE_NO_RESIDENT_END;
    if (thread(cam_thread, 42) < 0 || thread(rpc_thread, 41) < 0) return MODULE_NO_RESIDENT_END;
    if (sceUsbdRegisterLdd(&gun_driver) || sceUsbdRegisterLdd(&cam_driver)) printf("usbinput: usbd refused the driver\n");
    return MODULE_RESIDENT_END;
}
