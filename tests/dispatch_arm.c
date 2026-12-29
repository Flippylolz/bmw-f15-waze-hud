/* Check the public C ABI from both language modes. No provider or OS calls. */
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

#define CHECK(name, value) typedef char f15_check_##name[(value) ? 1 : -1]
#define WIDTH(type, bytes) CHECK(type##_size, sizeof(type) == (bytes))
#define FIELD(type, field, bytes) CHECK(type##_##field, offsetof(type, field) == (bytes))

CHECK(word, sizeof(size_t) == 4 && sizeof(void *) == 4);
WIDTH(wchar_t, 4);
WIDTH(f15_maneuver_direction, 4);
WIDTH(f15_update_marker, 112);
FIELD(f15_update_marker, fallback, 80);
WIDTH(f15_update_plan, 176);
WIDTH(f15_update_host, 16);
WIDTH(f15_pilot_request, 88);
FIELD(f15_pilot_request, package, 52);
WIDTH(f15_pilot_readback, 104);
WIDTH(f15_pilot_host, 16);
WIDTH(f15_background_report, 104);
FIELD(f15_background_report, luma, 92);
WIDTH(f15_background_ticket, 48);
WIDTH(f15_background_watch, 232);
FIELD(f15_background_watch, bmw, 128);
WIDTH(f15_hud_protection, 104);
FIELD(f15_hud_protection, pictures, 80);
WIDTH(f15_dispatch_frame, 72);
FIELD(f15_dispatch_frame, expires_ms, 48);
FIELD(f15_dispatch_frame, step, 56);
FIELD(f15_dispatch_frame, direction, 64);
WIDTH(f15_dispatch_host, 20);
FIELD(f15_dispatch_host, retire, 16);
WIDTH(f15_dispatch_observation, 248);
FIELD(f15_dispatch_observation, camera_idle, 240);
WIDTH(f15_dispatch_result, 24);
FIELD(f15_dispatch_result, visible_until, 16);
WIDTH(f15_dispatch, 343808);
FIELD(f15_dispatch, host, 343544);
FIELD(f15_dispatch, visible, 343712);
