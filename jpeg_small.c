#include <stdio.h>
#include <jpeglib.h>

#define UNUSED(name) void name(j_common_ptr c) { c->err->error_exit(c); }

UNUSED(j12init_1pass_quantizer)     UNUSED(j12init_2pass_quantizer)
UNUSED(j12init_color_deconverter)   UNUSED(j16init_color_deconverter)
UNUSED(j12init_d_coef_controller)   UNUSED(j12init_inverse_dct)
UNUSED(j12init_d_diff_controller)   UNUSED(j16init_d_diff_controller)
UNUSED(j12init_d_main_controller)   UNUSED(j16init_d_main_controller)
UNUSED(j12init_d_post_controller)   UNUSED(j16init_d_post_controller)
UNUSED(j12init_merged_upsampler)
UNUSED(j12init_upsampler)           UNUSED(j16init_upsampler)
UNUSED(j12init_lossless_decompressor) UNUSED(j16init_lossless_decompressor)
UNUSED(jinit_lossless_decompressor) UNUSED(jinit_d_diff_controller) UNUSED(jinit_lhuff_decoder)
UNUSED(jinit_phuff_decoder)         UNUSED(jinit_arith_decoder)
UNUSED(jinit_1pass_quantizer)       UNUSED(jinit_2pass_quantizer)
UNUSED(jpeg_idct_islow)
UNUSED(jpeg_idct_3x3)
UNUSED(jpeg_idct_5x5)
UNUSED(jpeg_idct_6x6)
UNUSED(jpeg_idct_7x7)
UNUSED(jpeg_idct_9x9)
UNUSED(jpeg_idct_10x10)
UNUSED(jpeg_idct_11x11)
UNUSED(jpeg_idct_12x12)
UNUSED(jpeg_idct_13x13)
UNUSED(jpeg_idct_14x14)
UNUSED(jpeg_idct_15x15)
UNUSED(jpeg_idct_16x16)

int sscanf(const char *text, const char *format, ...) { (void)text; (void)format; return 0; }

void _libcglue_timezone_update(void) { }
