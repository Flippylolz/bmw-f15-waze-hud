/* macOS bench picture conversion and decoding. See docs/MAC_DECODER.md. */
#ifndef F15_MAC_DECODER_H
#define F15_MAC_DECODER_H
#include "f15_carplay_host.h"
#include <CoreVideo/CVPixelBuffer.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Packed Y, U, V planes of 43200, 10800 and 10800 bytes respectively. */
typedef struct { uint8_t bytes[64800]; } f15_mac_i420;

/* Synchronously borrow a 288x150 full-range BT.601 NV12 pixel buffer.
   Supply separate caller-owned output. Returns 1 on success, 0 on failure
   with any supplied output zeroed. Keep the original capture time and
   check session and route authority separately before submitting a picture. */
int f15_mac_pack_nv12(CVPixelBufferRef pb, f15_mac_i420 *dst);

/* Set config.decoder to the returned callback table before f15_cp_open.
   Its context argument is unused. It never retains the input bytes. */
f15_cp_decoder f15_mac_decoder(void);

/* A compressed-input configuration with no source or display authority. */
#ifndef __cplusplus
static
#endif
inline f15_cp_config f15_mac_config_init(void) {
  f15_cp_config config=f15_cp_config_init();
  config.decoder=f15_mac_decoder();
  return config;
}

#ifdef __cplusplus
}
#endif
#endif
