#include <types.h>
#include <loadcore.h>
#include <intrman.h>
#include <sysclib.h>
#include <thbase.h>
#include <sifcmd.h>
#include <usbd.h>
#include <usbd_macro.h>
#include "party.h"

IRX_ID("party", 1, 0);

static PartyStatus st;
static volatile int want_record, want_lights;

static volatile int ctl_done, ctl_result;
static u8 ctl_buf[16] __attribute__((aligned(16)));

static void ctl_cb(int result, int count, void *arg)
{
    (void)count;
    if ((int)arg != ctl_done) return;
    ctl_result = result;
    ctl_done = 0;
}
static int control(int pipe, int type, int req, int value, int index, int len)
{
    static int ticket;
    int i, r;
    if (++ticket <= 0) ticket = 1;
    ctl_done = ticket;
    r = sceUsbdControlTransfer(pipe, type, req, value, index, len, len ? ctl_buf : NULL, ctl_cb, (void *)ticket);
    for (i = 0; r == USB_RC_OK && ctl_done && i < 1000; i++) DelayThread(500);
    if (r == USB_RC_OK) r = ctl_done ? USB_RC_NORESPONSE : ctl_result;
    ctl_done = 0;
    return r;
}

static struct { int dev, ctrl, in, lights, config, up; u8 buf[8] __attribute__((aligned(16))); } buzz[2];

static void buzz_report(int result, int count, void *arg)
{
    int i = (int)arg;
    if (!st.buzz[i].present) return;
    if (result == USB_RC_OK && count >= 5) {
        const u8 *b = buzz[i].buf;
        st.buzz[i].buttons = (b[2] | b[3] << 8 | b[4] << 16) & 0xfffff;
        st.buzz[i].reports++;
        st.buzz[i].ready = 1;
    }
    sceUsbdInterruptTransfer(buzz[i].in, buzz[i].buf, 8, buzz_report, arg);
}

static int buzz_probe(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    return d && d->idVendor == 0x054c && (d->idProduct == 0x0002 || d->idProduct == 0x1000);
}
static int buzz_connect(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    UsbConfigDescriptor *c = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_CONFIG);
    UsbEndpointDescriptor *e = c ? sceUsbdScanStaticDescriptor(dev, c, USB_DT_ENDPOINT) : NULL;
    int i;
    while (e && !((e->bEndpointAddress & 0x80) && (e->bmAttributes & 3) == USB_ENDPOINT_XFER_INT))
        e = sceUsbdScanStaticDescriptor(dev, e, USB_DT_ENDPOINT);
    for (i = 0; i < 2 && st.buzz[i].present; i++) ;
    if (i == 2 || !e) return -1;
    memset(&st.buzz[i], 0, sizeof st.buzz[i]);
    buzz[i].dev = dev; buzz[i].up = 0; buzz[i].lights = -1;
    buzz[i].config = c->bConfigurationValue;
    buzz[i].ctrl = sceUsbdOpenPipe(dev, NULL);
    buzz[i].in = sceUsbdOpenPipe(dev, e);
    if (buzz[i].ctrl < 0 || buzz[i].in < 0) return -1;
    st.buzz[i].wireless = d->idProduct == 0x1000;
    st.buzz[i].present = 1;
    return 0;
}
static int buzz_disconnect(int dev)
{
    int i;
    for (i = 0; i < 2; i++) if (st.buzz[i].present && buzz[i].dev == dev) memset(&st.buzz[i], 0, sizeof st.buzz[i]);
    return 0;
}

static void buzz_work(int i)
{
    int k, on = (want_lights >> (4 * i)) & 15;
    if (!st.buzz[i].present) return;
    if (!buzz[i].up) {
        control(buzz[i].ctrl, 0, USB_REQ_SET_CONFIGURATION, buzz[i].config, 0, 0);
        if (!st.buzz[i].present) return;
        buzz[i].up = 1;
        sceUsbdInterruptTransfer(buzz[i].in, buzz[i].buf, 8, buzz_report, (void *)i);
    }
    if (buzz[i].lights != on) {
        buzz[i].lights = on;
        memset(ctl_buf, 0, 8);
        for (k = 0; k < 4; k++) ctl_buf[1 + k] = (on >> k) & 1 ? 0xff : 0;
        control(buzz[i].ctrl, 0x21, USB_REQ_SET_REPORT, 0x200, 0, 7);
    }
}

static sceUsbdLddOps buzz_driver = { NULL, NULL, "ptbuzz", buzz_probe, buzz_connect, buzz_disconnect, 0, 0, 0, 0, 0, NULL };

#define QUEUED  8
#define PACKET  400
#define RING    16384

static struct {
    int dev, ctrl, in, config, up;
    int iface, alt, ep, size;
    int feature, control_iface;
    UsbEndpointDescriptor *desc;
} mic;
static u8 iso_buf[QUEUED][PACKET] __attribute__((aligned(16)));
static u8 ring[RING];
static volatile unsigned int head, tail;
static volatile int in_flight;

static int mic_find(int dev, int fill)
{
    u8 *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_CONFIG);
    int cls = 0, sub = 0, iface = 0, alt = 0, ch = 0, bytes = 0, rate = 0, best = 0, i;
    u8 rates[8][3]; int nrates = 0;

    while (d && (d = sceUsbdScanStaticDescriptor(dev, d, 0)) != NULL) {
        if (d[1] == USB_DT_INTERFACE) {
            iface = d[2]; alt = d[3]; cls = d[5]; sub = d[6]; ch = 0; nrates = 0;
        } else if (cls == 1 && sub == 1 && d[1] == 0x24 && d[2] == 6) {
            if (fill) { mic.feature = d[3]; mic.control_iface = iface; }
        } else if (cls == 1 && sub == 2 && d[1] == 0x24 && d[2] == 2 && d[3] == 1) {
            ch = d[4]; bytes = d[5];
            nrates = d[7] ? d[7] : 2;
            if (nrates > 8) nrates = 8;
            for (i = 0; i < nrates; i++) memcpy(rates[i], d + 8 + 3 * i, 3);
        } else if (cls == 1 && sub == 2 && d[1] == USB_DT_ENDPOINT && (d[2] & 0x80) &&
                   (d[3] & 3) == USB_ENDPOINT_XFER_ISOC && bytes == 2 && (ch == 1 || ch == 2)) {
            int size = d[4] | d[5] << 8, score;
            if (size > PACKET) continue;
            for (i = 0, rate = 0; i < nrates; i++) {
                int r = rates[i][0] | rates[i][1] << 8 | rates[i][2] << 16;
                if (r > 48000) r = 48000;
                if ((r + 999) / 1000 * ch * 2 <= size && r > rate) rate = r;
            }
            score = ch * 100000 + rate;
            if (!rate || score <= best) continue;
            best = score;
            if (fill) {
                mic.iface = iface; mic.alt = alt; mic.ep = d[2]; mic.size = size;
                mic.desc = (UsbEndpointDescriptor *)d;
                st.mic.channels = ch; st.mic.rate = rate; st.mic.bits = 16;
            }
        }
    }
    return best;
}

static int mic_probe(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    if (!d || st.mic.present) return 0;
    if (d->idVendor == 0x054c && d->idProduct >= 0x0154 && d->idProduct <= 0x0157) return 0;
    return mic_find(dev, 0) != 0;
}
static int mic_connect(int dev)
{
    UsbDeviceDescriptor *d = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_DEVICE);
    UsbConfigDescriptor *c = sceUsbdScanStaticDescriptor(dev, NULL, USB_DT_CONFIG);
    if (st.mic.present || !d || !c) return -1;
    memset(&st.mic, 0, sizeof st.mic);
    memset(&mic, 0, sizeof mic);
    if (!mic_find(dev, 1)) return -1;
    mic.dev = dev; mic.config = c->bConfigurationValue;
    mic.ctrl = sceUsbdOpenPipe(dev, NULL);
    if (mic.ctrl < 0) return -1;
    st.mic.vendor = d->idVendor; st.mic.product = d->idProduct;
    st.mic.present = 1;
    return 0;
}
static int mic_disconnect(int dev)
{
    if (st.mic.present && mic.dev == dev) st.mic.present = st.mic.running = 0;
    return 0;
}

static void iso_cb(int result, int count, void *arg)
{
    int i, k = (int)arg;
    (void)result;
    if (st.mic.present && st.mic.running) {
        st.mic.packets++;
        if (count > 0) {
            count &= ~(2 * st.mic.channels - 1);
            st.mic.bytes += count;
            if (head - tail + count > RING) st.mic.lost += count;
            else { for (i = 0; i < count; i++) ring[(head + i) & (RING - 1)] = iso_buf[k][i]; head += count; }
        }
        if (sceUsbdIsochronousTransfer(mic.in, iso_buf[k], mic.size, 0, iso_cb, arg) == USB_RC_OK) return;
        st.mic.error = USB_RC_IOREQ;
    }
    in_flight--;
}

static void mic_check(int r) { if (r != USB_RC_OK) st.mic.error = r; }

static void mic_setup(void)
{
    int k;
    mic_check(control(mic.ctrl, 0, USB_REQ_SET_CONFIGURATION, mic.config, 0, 0));
    if (mic.feature) {
        int unit = mic.feature << 8 | mic.control_iface;
        ctl_buf[0] = 0; control(mic.ctrl, 0x21, 0x01, 0x0100, unit, 1);
        for (k = 1; k <= st.mic.channels; k++) {
            int max;
            if (control(mic.ctrl, 0xa1, 0x83, 0x0200 | k, unit, 2) != USB_RC_OK) continue;
            max = (s16)(ctl_buf[0] | ctl_buf[1] << 8);
            if (max > 0) max = 0;
            ctl_buf[0] = max; ctl_buf[1] = max >> 8;
            control(mic.ctrl, 0x21, 0x01, 0x0200 | k, unit, 2);
        }
    }
    mic.up = 1;
}

static void mic_start(void)
{
    int i, old;
    for (i = 0; in_flight > 0 && i < 200; i++) DelayThread(1000);
    mic.in = sceUsbdOpenPipe(mic.dev, mic.desc);
    if (mic.in < 0) { st.mic.error = USB_RC_BADPIPE; return; }
    mic_check(control(mic.ctrl, USB_RECIP_INTERFACE, USB_REQ_SET_INTERFACE, mic.alt, mic.iface, 0));
    ctl_buf[0] = st.mic.rate; ctl_buf[1] = st.mic.rate >> 8; ctl_buf[2] = st.mic.rate >> 16;
    control(mic.ctrl, 0x22, 0x01, 0x0100, mic.ep, 3);
    head = tail = 0;
    st.mic.running = 1;
    for (i = 0; i < QUEUED; i++) {
        CpuSuspendIntr(&old); in_flight++; CpuResumeIntr(old);
        if (sceUsbdIsochronousTransfer(mic.in, iso_buf[i], mic.size, 0, iso_cb, (void *)i) != USB_RC_OK) {
            CpuSuspendIntr(&old); in_flight--; CpuResumeIntr(old);
            st.mic.error = USB_RC_IOREQ;
        }
    }
}

static void mic_stop(void)
{
    int i;
    st.mic.running = 0;
    for (i = 0; in_flight > 0 && i < 200; i++) DelayThread(1000);
    if (!st.mic.present) return;
    sceUsbdClosePipe(mic.in);
    control(mic.ctrl, USB_RECIP_INTERFACE, USB_REQ_SET_INTERFACE, 0, mic.iface, 0);
}

static sceUsbdLddOps mic_driver = { NULL, NULL, "ptmic", mic_probe, mic_connect, mic_disconnect, 0, 0, 0, 0, 0, NULL };

static void work_thread(void *arg)
{
    int failed = 0;
    (void)arg;
    for (;;) {
        DelayThread(10000);
        buzz_work(0);
        buzz_work(1);
        if (!st.mic.present) { failed = 0; continue; }
        if (!mic.up) mic_setup();
        if (!want_record) failed = 0;
        if (st.mic.present && st.mic.running != want_record && !failed) {
            if (want_record) { mic_start(); failed = !st.mic.running; } else mic_stop();
        }
    }
}

static SifRpcDataQueue_t queue __attribute__((aligned(16)));
static SifRpcServerData_t server __attribute__((aligned(16)));
static u8 rpc_in[64] __attribute__((aligned(16)));
static PartyAudio audio __attribute__((aligned(16)));
static u8 rpc_out[256] __attribute__((aligned(16)));

static void *rpc(int cmd, void *data, int size)
{
    (void)size;
    if (cmd == PARTY_AUDIO) {
        unsigned int n = head - tail, i;
        if (n > PARTY_AUDIO_MAX) n = PARTY_AUDIO_MAX;
        for (i = 0; i < n; i++) ((u8 *)audio.data)[i] = ring[(tail + i) & (RING - 1)];
        tail += n;
        audio.size = n;
        return &audio;
    }
    want_record = ((int *)data)[0] != 0;
    want_lights = ((int *)data)[1];
    memcpy(rpc_out, &st, sizeof st);
    return rpc_out;
}

static void rpc_thread(void *arg)
{
    (void)arg;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, PARTY_RPC_ID, rpc, rpc_in, NULL, NULL, &queue);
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
    (void)argc; (void)argv;
    if (thread(work_thread, 42) < 0 || thread(rpc_thread, 41) < 0) return MODULE_NO_RESIDENT_END;
    sceUsbdRegisterLdd(&buzz_driver);
    sceUsbdRegisterLdd(&mic_driver);
    return MODULE_RESIDENT_END;
}
