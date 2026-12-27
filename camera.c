#include <kernel.h>
#include <malloc.h>
#include <setjmp.h>
#include <stdio.h>
#include <jpeglib.h>
#include "gfx.h"
#include "input.h"
#include "camera.h"

int cam_w, cam_h, cam_fps, cam_kb, cam_bad;
static GSTEXTURE tex;
static u8 *jpeg;
static unsigned last_seq;
static int running, shown, ticks;
static jmp_buf failed;

static void on_error(j_common_ptr c) { (void)c; longjmp(failed, 1); }
static void on_message(j_common_ptr c) { (void)c; }

void camera_init(void)
{
    jpeg = memalign(64, CAM_MAX_JPEG + 64);
    tex.Width = 320; tex.Height = 240;
    tex.PSM = GS_PSM_CT32;
    tex.Filter = GS_FILTER_LINEAR;
    tex.Mem = memalign(128, 320 * 240 * 4);
    tex.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(320, 240, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
}

void camera_show(int on)
{
    if (on == running) return;
    running = on;
    usb_call(USBINPUT_CAM_RUN, on, NULL, 16);
    if (!on) { cam_w = cam_h = 0; cam_fps = shown = ticks = 0; }
}

void camera_led(int on) { usb_call(USBINPUT_CAM_LED, on, NULL, 16); }

static int decode(int size)
{
    static struct jpeg_decompress_struct c;
    static struct jpeg_error_mgr err;
    c.err = jpeg_std_error(&err);
    err.error_exit = on_error;
    err.output_message = on_message;
    if (setjmp(failed)) { jpeg_destroy_decompress(&c); return 0; }
    jpeg_create_decompress(&c);
    jpeg_mem_src(&c, jpeg, size);
    jpeg_read_header(&c, TRUE);
    c.out_color_space = JCS_EXT_RGBX;
    c.dct_method = JDCT_IFAST;
    c.do_fancy_upsampling = FALSE;
    c.scale_num = 1; c.scale_denom = 1;
    while (c.scale_denom < 8 && (c.image_width > 320 * c.scale_denom || c.image_height > 240 * c.scale_denom)) c.scale_denom *= 2;
    jpeg_start_decompress(&c);
    if (c.output_width > 320 || c.output_height > 240) longjmp(failed, 1);
    while (c.output_scanline < c.output_height) {
        JSAMPROW row = (JSAMPROW)(tex.Mem + 320 * c.output_scanline);
        jpeg_read_scanlines(&c, &row, 1);
    }
    cam_w = c.output_width; cam_h = c.output_height;
    if (err.num_warnings) cam_bad++;
    jpeg_finish_decompress(&c);
    jpeg_destroy_decompress(&c);
    return 1;
}

void camera_update(void)
{
    UsbFrame f;

    if (++ticks >= (gs->Mode == GS_MODE_PAL ? 50 : 60)) { cam_fps = shown; shown = ticks = 0; }
    if (!usb.cam.present) { cam_w = cam_h = 0; cam_bad = 0; last_seq = 0; return; }
    if (!usb.cam.running || usb.cam.seq == last_seq) return;

    SyncDCache(jpeg, jpeg + CAM_MAX_JPEG);
    if (usb_call(USBINPUT_CAM_GET, (int)jpeg, &f, sizeof f) < 0 || f.size <= 0) return;
    InvalidDCache(jpeg, jpeg + CAM_MAX_JPEG);
    last_seq = f.seq;
    cam_kb = (f.size + 512) / 1024;
    jpeg[f.size] = 0xff; jpeg[f.size + 1] = 0xd9;
    if (!decode(f.size + 2)) { cam_bad++; return; }
    shown++;
    gsKit_texture_upload(gs, &tex);
}

void camera_draw(int x, int y, int w, int h)
{
    if (!cam_w) return;
    gs->PrimAlphaEnable = GS_SETTING_OFF;
    gsKit_prim_sprite_texture(gs, &tex, x, y + oy, 0.5f, 0.5f, x + w, y + h + oy, cam_w - 0.5f, cam_h - 0.5f, 0,
                              GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    gs->PrimAlphaEnable = GS_SETTING_ON;
}
