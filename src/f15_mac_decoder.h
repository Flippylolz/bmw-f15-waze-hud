/* One synchronous macOS decoder per bench session. See docs/MAC_DECODER.md. */
#ifndef F15_MAC_DECODER_H
#define F15_MAC_DECODER_H
#include "f15_carplay_host.h"
#ifdef __cplusplus
extern "C" {
#endif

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
