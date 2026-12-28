/* C test harness interface. All media stays in memory. */
#pragma once
#include <stdint.h>
#include "clusterhud.h"
#ifdef __cplusplus
extern "C" {
#endif
struct lab_caps {
  char family[24];
  unsigned bitmap, selected, h, w, cluster_bitmap, transport, slot_count;
};
struct observed {
  unsigned uploads, surface, bytes, encoding, image_id, type, nfragments;
  unsigned bad_geometry, bad_destination, switched, bad_order;
  uint8_t payload[24576];
};
int lab_open(struct lab_caps *, struct chs_caps *, struct chs_bitmap_info *);
int lab_new_link(void);
int lab_submit(uint8_t display, uint8_t area, const struct chs_bitmap *, struct observed *);
int lab_present(const uint32_t *p, unsigned w, unsigned h, int x, int y, struct observed *);
int lab_withdraw(void);
void lab_close(void);
int lab_reference(const uint32_t *pixels, uint8_t *out, int bytes);
int lab_encode(const uint32_t *pixels, uint8_t *out, unsigned max);
int lab_negative_cases(void);
int lab_ack_case(unsigned scenario);
int lab_guard_case(unsigned scenario);
enum lab_stage { LAB_UPLOAD, LAB_SURFACE, LAB_VISIBLE, LAB_REPLACEMENT };
int lab_stage_picture(const uint32_t *pixels, enum lab_stage, int remap_bar);
int lab_finish_picture(enum lab_stage, int keep);
int lab_mapping_conflict(unsigned scenario);
int lab_saved_mappings(void);
int lab_identity_case(unsigned scenario);
int lab_disconnect_case(unsigned scenario);
int lab_close_pending(void);
int lab_race_case(unsigned scenario);
int lab_rr_nbt(void);
#ifdef __cplusplus
}
#endif
