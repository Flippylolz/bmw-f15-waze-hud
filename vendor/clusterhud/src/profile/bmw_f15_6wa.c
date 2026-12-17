/* SPDX-License-Identifier: MIT
 * BMW F15 6WA windshield, explicitly selected in the offline test harness only.
 * Geometry is from the F15 reports in SOURCES.md. No VIN or firmware inference.
 * Do not substitute this for the generic 6WA family.
 */
#include "profile_internal.h"

#if defined(CHS_F15_LAB)
#if !defined(CHS_HOST) || defined(__QNXNTO__) || defined(__QNX__)
#error The F15 test profile requires the isolated host simulator.
#endif
const struct chs_profile chs_profile_bmw_f15_6wa = {
  .family = "bmw-f15-6wa",
  .quirks = CHS_QUIRK_FRAMES_EXCL | CHS_QUIRK_BMP_SWAP | CHS_QUIRK_BATCH_NO_C05,
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_NONE, .most_inst = 0xff, .most_tx = 0xff,
    },
    [CHS_DISPLAY_HUD] = {
      /* One HUD at the logical endpoint observed by LeongKY. No mirror. */
      .transport = CHS_TRANSPORT_MOST, .most_inst = 0,
      .most_tx = 4, .most_tx_fallback = 2, .pace_ms = 100,
      .width = 286, .height = 150,
      .tone_day = CHS_PROFILE_TONES_152, .tone_night = CHS_PROFILE_TONES_152,
      .near_m_div10 = 30,
      .handles = {
        .frame = 1, .buf_a = 4, .buf_b = 5, .street = 12, .dist = 16, .unit = 13,
        .bar = { 19 }, .frame3 = 3, .junction = { 21, 22 },
      },
      .area = {
        [CHS_AREA_GUIDANCE] = {
          .kinds = CHS_KIND_DRAWING, .shares = CHS_PROFILE_AREA_BIT(CHS_AREA_MAP),
          .text_roles = CHS_PROFILE_ROLES_GUIDANCE,
          .poly_flags = CHS_POLY_FILLED | CHS_POLY_CONCAVE, .poly_points_batch = 40,
          .poly_points_ctrl = 96, .box = CHS_PROFILE_BOX(35, 20, 136, 110),
          .bar = 1,
        },
        [CHS_AREA_MAP] = {
          /* The CarPlay Waze turn banner is a whole image on the MAP area. */
          .kinds = CHS_KIND_BITMAP, .shares = CHS_PROFILE_AREA_BIT(CHS_AREA_GUIDANCE),
          .bmp = {
            .supported = 1, .native_format = CHS_PIX_ABGR8888, .c05_format = 1,
            .slots = 2, .replaces = 1, .transparency = 1,
            .nominal_covers = CHS_PROFILE_AREA_BIT(CHS_AREA_GUIDANCE),
            .nominal = { 0, 0, 286, 150 }, .nominal_fixed = 1,
            /* Simulation only. The released backend uses type 2 for pictures.
             * The F15 report used 3. No equivalence or live transport is assumed. */
            .most_tx = 2, .max_segment_bytes = 24576, .max_segment_high_bytes = 24576,
            .max_picture_bytes = 24576,
          },
        },
      },
    },
  },
};
#endif
