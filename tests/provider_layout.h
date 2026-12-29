/* Include in provider adapter translation units with their real platform
   headers and packing. No runtime code, allocation or OS calls. */
#ifndef F15_PROVIDER_LAYOUT_H
#define F15_PROVIDER_LAYOUT_H
#include <stddef.h>
#include "f15_dispatch.h"
#include "f15_update.h"

#if defined(F15_REQUIRE_QNX) && !defined(__QNXNTO__)
#error "F15 requires a configured QNX Neutrino compiler for this check"
#endif
#if !(defined(__arm__) || defined(__ARM__)) || !(defined(__ARMEL__) || defined(__LITTLEENDIAN__))
#error "F15 expects a 32-bit little-endian Arm toolchain"
#endif

#if !defined(__ARM_ARCH_7A__) && !(defined(__ARM_ARCH) && __ARM_ARCH == 7 && \
    defined(__ARM_ARCH_PROFILE) && __ARM_ARCH_PROFILE == 'A')
#error "F15 requires an Armv7-A provider build for this profile"
#endif
#if defined(__ARM_PCS_VFP)
#error "F15 expects the base procedure call standard"
#endif

/* Thumb-only divide can be enabled without an ELF Tag_DIV_use. */
#if (defined(F15_REQUIRE_QNX) || defined(F15_REQUIRE_D16)) && \
    (defined(__ARM_FEATURE_IDIV) || defined(__ARM_ARCH_EXT_IDIV__))
#error "F15 conservative build requires optional hardware divide disabled"
#endif

#define F15_CHECK(name, value) typedef char f15_check_##name[(value) ? 1 : -1]
#define F15_WIDTH(type, bytes) F15_CHECK(type##_size, sizeof(type) == (bytes))
#define F15_FIELD(type, field, bytes) F15_CHECK(type##_##field, offsetof(type, field) == (bytes))

/* A type packed in an earlier header can retain every field offset and
   its total size while losing the alignment required by the other side. */
#define F15_ALIGNMENT(type, bytes) \
    typedef struct { unsigned char prefix; type value; } f15_prefixed_##type; \
    F15_CHECK(type##_alignment, offsetof(f15_prefixed_##type, value) == (bytes))

F15_ALIGNMENT(uint64_t, 8);
F15_CHECK(word, sizeof(size_t) == 4 && sizeof(void *) == 4);
F15_WIDTH(wchar_t, 4);
F15_WIDTH(f15_maneuver_direction, 4);
F15_WIDTH(f15_update_marker, 112);
F15_ALIGNMENT(f15_update_marker, 8);
F15_FIELD(f15_update_marker, fallback, 80);
F15_WIDTH(f15_update_plan, 176);
F15_ALIGNMENT(f15_update_plan, 8);
F15_WIDTH(f15_update_confirmation, 288);
F15_ALIGNMENT(f15_update_confirmation, 8);
F15_FIELD(f15_update_confirmation, held, 176);
F15_WIDTH(f15_update_host, 16);
F15_ALIGNMENT(f15_update_host, 4);
F15_WIDTH(f15_pilot_request, 88);
F15_ALIGNMENT(f15_pilot_request, 8);
F15_FIELD(f15_pilot_request, package, 52);
F15_WIDTH(f15_pilot_readback, 104);
F15_ALIGNMENT(f15_pilot_readback, 8);
F15_WIDTH(f15_pilot_host, 16);
F15_ALIGNMENT(f15_pilot_host, 4);
F15_WIDTH(f15_background_report, 104);
F15_ALIGNMENT(f15_background_report, 8);
F15_FIELD(f15_background_report, luma, 92);
F15_WIDTH(f15_background_ticket, 48);
F15_ALIGNMENT(f15_background_ticket, 8);
F15_WIDTH(f15_background_watch, 232);
F15_ALIGNMENT(f15_background_watch, 8);
F15_FIELD(f15_background_watch, bmw, 128);
F15_WIDTH(f15_hud_protection, 104);
F15_ALIGNMENT(f15_hud_protection, 8);
F15_FIELD(f15_hud_protection, pictures, 80);
F15_WIDTH(f15_dispatch_frame, 72);
F15_ALIGNMENT(f15_dispatch_frame, 8);
F15_FIELD(f15_dispatch_frame, expires_ms, 48);
F15_FIELD(f15_dispatch_frame, step, 56);
F15_FIELD(f15_dispatch_frame, direction, 64);
F15_WIDTH(f15_dispatch_host, 20);
F15_ALIGNMENT(f15_dispatch_host, 4);
F15_FIELD(f15_dispatch_host, retire, 16);
F15_WIDTH(f15_dispatch_observation, 248);
F15_ALIGNMENT(f15_dispatch_observation, 8);
F15_FIELD(f15_dispatch_observation, camera_idle, 240);
F15_WIDTH(f15_dispatch_result, 24);
F15_ALIGNMENT(f15_dispatch_result, 8);
F15_FIELD(f15_dispatch_result, visible_until, 16);
F15_WIDTH(f15_dispatch, 343808);
F15_ALIGNMENT(f15_dispatch, 8);
F15_FIELD(f15_dispatch, host, 343544);
F15_FIELD(f15_dispatch, visible, 343712);

#undef F15_ALIGNMENT
#undef F15_FIELD
#undef F15_WIDTH
#undef F15_CHECK
#endif
