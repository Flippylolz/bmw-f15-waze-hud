# Host-only. An explicit source list excludes all physical and network links.
SHELL = /bin/sh
CC ?= cc
CXX ?= c++
CH = vendor/clusterhud
MO = $(CH)/src/backend/most_hudterm
D = build
BACK = $(addprefix $(MO)/,most.c term.c draw.c handles.c detect.c clear.c factory.c) $(CH)/src/backend/null/null.c
PROFILES = $(wildcard $(CH)/src/profile/*.c)
RENDER = $(wildcard $(CH)/src/render/*.c)
LIB = $(BACK) $(PROFILES) $(RENDER) tests/no_link.c
OBJ = $(patsubst %.c,$(D)/%.o,$(LIB))
BASE_FLAGS = -Wall -Wextra -Werror -g -O1
COMMON = $(BASE_FLAGS) -DCHS_HOST -DCHS_F15_LAB -DMOST_REAL_RENDER -I$(CH)/include -I$(CH)/src/backend -I$(CH)/src/render -I$(CH)/src/svc -I$(CH)/src/profile -Ivendor/hudplus/src -Ivendor/carplay -Isrc -Itests
ifeq ($(COV),1)
  BASE_FLAGS += -O0 -fprofile-instr-generate -fcoverage-mapping
endif
ifeq ($(SAN),1)
  BASE_FLAGS += -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
endif
ifeq ($(RELEASE),1)
  COMMON += -O2 -g0 -mmacosx-version-min=14.0 "-ffile-prefix-map=$(CURDIR)=."
  BENCH_SIGN = -Wl,-adhoc_codesign
endif
MAC_FRAMEWORKS = -framework VideoToolbox -framework CoreVideo -framework CoreMedia -framework CoreFoundation
CP_OBJECTS = $(D)/src/f15_carplay_host.o $(D)/$(CH)/src/render/f15_6wa.o \
    $(D)/src/f15_receiver_reader.o $(D)/src/f15_receiver_writer.o $(D)/src/f15_provider.o \
    $(D)/src/f15_card.o $(D)/src/f15_turn.o $(D)/src/f15_delivery.o $(D)/src/f15_banner_provider.o
BENCH_HUD = $(D)/$(CH)/src/svc/arbiter.o $(D)/$(CH)/src/profile/bmw_f15_6wa.o
ifeq ($(shell uname -s),Darwin)
  CP_OBJECTS += $(D)/src/f15_mac_decoder.o
endif
.PHONY: all test check card check-evidence
SUITES = controls faults idrive suite host host98 host_rescue deck_view vehicle_dispatch carplay carplay_host carplay_host98 arbiter_compat \
    receiver_reader receiver_writer provider banner_provider vehicle_guidance recovery recovery_io visual_review \
    read_banner banner_geometry v6f1 card_distance waze_flow waze_flow_faults waze_card_faults
all: $(D)/lab $(D)/profiles $(D)/most $(D)/card $(D)/replay $(D)/menu_replay $(D)/f15-card $(addprefix $(D)/,$(SUITES))
.PHONY: host-lib check-arm
host-lib: $(D)/libf15_host.a
$(D)/libf15_host.a: $(D)/src/f15_host.o $(D)/src/f15_recovery_file.o
	@$(AR) rcs $@ $^
$(D)/src/f15_host.o: COMMON += -fno-rtti
$(D)/host_rescue: $(D)/tests/host_rescue.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/menu_replay: $(D)/tools/menu_replay.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/recovery: $(D)/tests/recovery.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/recovery_io: $(D)/tests/recovery_io.o
	@$(CC) $(COMMON) $^ -o $@
.PHONY: force-id
force-id:
$(D)/f15_build.h: force-id
	@mkdir -p $(@D)
	@python3 -I -B tools/build_id.py > $@.tmp
	@if cmp -s $@.tmp $@; then unlink $@.tmp; else mv $@.tmp $@; fi
$(D)/src/f15_recovery_file.o $(D)/tests/recovery_io.o $(D)/tests/recovery.o: $(D)/f15_build.h
$(D)/src/f15_recovery_file.o $(D)/tests/recovery_io.o $(D)/tests/recovery.o: COMMON += -include $(D)/f15_build.h
$(D)/tests/host.o: tests/host.c
	@mkdir -p $(@D)
	@$(CC) $(COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(D)/host: $(D)/tests/host.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/tests/host98.o: tests/host.c
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) -std=c++98 -pedantic-errors -x c++ -MMD -MP -c $< -o $@
$(D)/tests/deck_view.o $(D)/tests/vehicle_dispatch.o $(D)/tests/vehicle_guidance.o: $(D)/tests/%.o: tests/%.cpp
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) -std=c++98 -pedantic-errors -MMD -MP -c $< -o $@
$(D)/host98 $(D)/deck_view $(D)/vehicle_dispatch: $(D)/%: $(D)/tests/%.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/vehicle_guidance: $(D)/tests/vehicle_guidance.o $(D)/libf15_host.a $(D)/libf15_carplay.a
	@$(CXX) $(COMMON) $^ -o $@
ARM_CP_FLAGS = --target=armv7-none-eabi -ffreestanding -nostdlib -Oz -Wall -Wextra -Werror -pedantic-errors -Isrc -I$(CH)/include
ARM_PROFILE_FLAGS = $(ARM_CP_FLAGS) -DF15_REQUIRE_D16 -march=armv7-a -mfloat-abi=soft -mno-unaligned-access -fno-short-enums
check-arm:
	@mkdir -p $(D)
	@clang++ -std=c++14 -Wall -Wextra -Werror -pedantic-errors -Isrc --target=armv7-none-eabi \
	    -ffreestanding -fno-rtti -fno-exceptions -nostdlib -Oz -c src/f15_host.cpp -o $(D)/f15_host-armv7.o
	@echo 'Built a freestanding ARMv7 host interface object (compile check only).'
	@clang++ $(ARM_CP_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -c tests/vehicle_arm.cpp -o $(D)/vehicle-armv7.o
	@echo 'Compiled the independent My Vehicle entry caller for ARMv7.'
	@clang $(ARM_CP_FLAGS) -std=c99 -c tests/carplay_arm.c -o $(D)/carplay-c-armv7.o
	@clang++ $(ARM_CP_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -x c++ -c tests/carplay_arm.c -o $(D)/carplay-cpp-armv7.o
	@clang $(ARM_PROFILE_FLAGS) -std=c99 -c tests/dispatch_arm.c -o $(D)/dispatch-c-armv7.o
	@clang++ $(ARM_PROFILE_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -x c++ -c tests/dispatch_arm.c -o $(D)/dispatch-cpp-armv7.o
	@clang++ $(ARM_PROFILE_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -c tests/provider_abi.cpp -o $(D)/client-armv7.o
	@python3 -I -B tools/arm_profile.py --d16 --objects $(D)/dispatch-c-armv7.o $(D)/dispatch-cpp-armv7.o $(D)/client-armv7.o
	@python3 -I -B tests/arm_compilers.py
	@echo 'Checked 32-bit CarPlay and dispatch C99 and C++98 layouts (compile only).'
$(D)/suite: $(D)/tests/suite.o $(D)/$(CH)/src/render/f15_6wa.o $(D)/libf15_host.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/controls $(D)/faults $(D)/idrive: $(D)/%: $(D)/tests/%.o
	@$(CXX) $(COMMON) $^ -o $@
$(D)/carplay: $(D)/tests/carplay.o $(D)/$(CH)/src/render/f15_6wa.o
	@$(CXX) $(COMMON) $^ -o $@
.PHONY: carplay-lib receiver receiver-test
carplay-lib: $(D)/libf15_carplay.a
# Apple's ar records each input mode even with ZERO_AR_DATE. Normalize
# private staging copies only. Never change the compiler outputs or umask.
$(D)/libf15_carplay.a: $(CP_OBJECTS)
$(D)/libf15_carplay.a $(D)/libf15_turns.a $(D)/libf15_background.a $(D)/libf15_update.a:
	@set -e; temp=$$(mktemp -d "$(@D)/cp-lib.XXXXXXXX"); \
	  trap 'rm -f "$$temp/"*.o "$$temp/$(@F)"; rmdir "$$temp"' 0; \
	  set --; for object in $^; do \
	    copy="$$temp/$${object##*/}"; test ! -e "$$copy"; \
	    install -m 600 "$$object" "$$copy"; set -- "$$@" "$$copy"; \
	  done; \
	  ZERO_AR_DATE=1 $(AR) rcs "$$temp/$(@F)" "$$@"; \
	  mv "$$temp/$(@F)" "$@"
$(D)/tests/carplay_host.o: tests/carplay_host.c
	@mkdir -p $(@D)
	@$(CC) $(COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(D)/tests/carplay_host98.o: tests/carplay_host.c
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) -std=c++98 -pedantic-errors -x c++ -MMD -MP -c $< -o $@
$(D)/carplay_host $(D)/carplay_host98: $(D)/%: $(D)/tests/%.o $(D)/libf15_carplay.a
	@$(CXX) $(COMMON) $^ -o $@
BUILD_TAGGED = $(D)/tools/receiver.o $(D)/tests/receiver_faults.o $(D)/tools/waze_card.o $(D)/tests/waze_card_faults.o
$(BUILD_TAGGED): $(D)/f15_build.h
$(BUILD_TAGGED): COMMON += -include $(D)/f15_build.h
CARD_OBJECTS = $(D)/src/f15_card.o $(D)/tests/turn_atlas.o $(D)/tests/turn_match.o $(addprefix $(D)/tests/,read_banner.o v6f1.o card_distance.o waze_flow_faults.o banner_geometry.o)
CARD_OBJECTS += $(D)/src/f15_standard.o $(D)/tests/standard.o $(D)/src/f15_visual_review.o $(D)/tests/visual_review.o
RECOGNITION_CASES = recognition_matrix recognition_uturn recognition_negatives recognition_covered
CARD_OBJECTS += $(addprefix $(D)/tests/,$(addsuffix .o,$(RECOGNITION_CASES)))
# Track the drawing headers even though -MMD omits -isystem dependencies.
$(CARD_OBJECTS): vendor/ftojke/src/waze_banner.hpp vendor/ftojke/src/waze_font_data.hpp \
    vendor/ftojke/src/kombi_defs.hpp vendor/f15/src/hudshapes.h vendor/f15/src/hudglyphs.h
# The reader has a local edit. Use -I so Clang emits its coverage counters.
$(CARD_OBJECTS): COMMON += -ffp-contract=off -Ivendor/ftojke/src -isystem vendor/f15/src
$(D)/read_banner $(D)/v6f1 $(D)/card_distance $(D)/waze_flow_faults $(D)/banner_geometry $(D)/visual_review: $(D)/%: $(D)/tests/%.o
	@$(CXX) $(COMMON) $^ -o $@
$(D)/tests/banner_positions.o: COMMON += -ffp-contract=off -Ivendor/ftojke/src
$(D)/waze_flow $(D)/banner_positions: $(D)/%: $(D)/tests/%.o $(D)/libf15_carplay.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/waze_flow_faults: $(D)/src/f15_turn.o
.PHONY: check-banner-positions
check-banner-positions: $(D)/banner_positions
	@$(D)/banner_positions
.PHONY: check-recognition check-covered
# Keep the extended local font and raster stress tests separate from the
# deterministic coverage job. Each executable also emits aggregate CSV.
$(addprefix $(D)/,$(RECOGNITION_CASES)): $(D)/%: $(D)/tests/%.o $(D)/src/f15_standard.o
	@$(CXX) $(COMMON) $^ -framework CoreText -framework CoreGraphics -framework CoreFoundation -o $@
# The fixed partial masks run in required CI. Randomized sweeps remain
# separate. A single wrong reading fails even if the second frame is blank.
check-covered: $(D)/recognition_covered
	@$(D)/recognition_covered
	@echo "Covered-distance regression passed."
check-recognition: $(addprefix $(D)/,$(RECOGNITION_CASES))
	@set -e; for suite in $^; do "$$suite"; done
	@$(D)/recognition_negatives --occlusion --known-family
$(D)/f15-card: $(D)/tools/waze_card.o $(D)/libf15_carplay.a $(D)/src/f15_recovery_file.o
	@$(CXX) $(COMMON) $(BENCH_SIGN) $^ -lz -o $@
$(D)/waze_card_faults: $(D)/tests/waze_card_faults.o $(D)/libf15_carplay.a
	@$(CXX) $(COMMON) $^ -lz -o $@
$(D)/arbiter_compat: $(D)/tests/arbiter_compat.o $(D)/libf15_carplay.a $(BENCH_HUD)
	@$(CXX) $(COMMON) $^ -o $@
$(D)/receiver_reader $(D)/receiver_writer $(D)/provider $(D)/banner_provider: $(D)/%: $(D)/tests/%.o $(D)/libf15_carplay.a
	@$(CC) $(COMMON) $^ -o $@
# Use the C++98 inline definitions shared with the existing Mac SDK. The
# installed interface and ARM build exercise the same API with plain C99.
$(D)/src/f15_banner_provider.o $(D)/src/f15_delivery.o $(D)/tests/banner_provider.o: $(D)/%.o: %.c
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) -x c++ -std=c++98 -fno-rtti -fno-exceptions -pedantic-errors -MMD -MP -c $< -o $@
# The standalone archive and both clients need only src/, a C99 and C++98
# compiler and the archiver. Keep host includes and definitions off this path.
TURN_FLAGS = -std=c++98 -fno-exceptions -fno-rtti -pedantic-errors -ffp-contract=off
TURN_COMMON = $(BASE_FLAGS) -Isrc
TURN_OBJECTS = $(addprefix $(D)/turns/,f15_turn.o f15_delivery.o f15_turn_render.o)
TURN_LIB = $(D)/libf15_turns.a
.PHONY: turn-lib check-turn-clients check-turn-core
turn-lib: $(TURN_LIB)
$(TURN_LIB): $(TURN_OBJECTS)
$(D)/src/f15_turn.o: src/f15_turn.cpp
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) $(TURN_FLAGS) -MMD -MP -c $< -o $@
$(D)/turns/f15_turn.o $(D)/turns/f15_turn_render.o: $(D)/turns/%.o: src/%.cpp
	@mkdir -p $(@D)
	@$(CXX) $(TURN_COMMON) $(TURN_FLAGS) -MMD -MP -c $< -o $@
$(D)/turns/f15_delivery.o: src/f15_delivery.c
	@mkdir -p $(@D)
	@$(CC) $(TURN_COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(D)/tests/turn_caller.o: tests/card_caller.c
	@mkdir -p $(@D)
	@$(CC) $(TURN_COMMON) -std=c99 -pedantic-errors -DF15_EXPLICIT_ONLY -MMD -MP -c $< -o $@
$(D)/tests/turn_caller98.o: tests/card_caller.c
	@mkdir -p $(@D)
	@$(CXX) $(TURN_COMMON) $(TURN_FLAGS) -x c++ -DF15_EXPLICIT_ONLY -MMD -MP -c $< -o $@
$(D)/turn_client: $(D)/tests/turn_caller.o $(TURN_LIB)
$(D)/turn_client98: $(D)/tests/turn_caller98.o $(TURN_LIB)
$(D)/turn_client $(D)/turn_client98:
	@$(CC) $(TURN_COMMON) $(TURN_LDFLAGS) $^ -lm -o $@
check-turn-clients: $(D)/turn_client $(D)/turn_client98
	@set -e; for t in turn_client turn_client98; do LLVM_PROFILE_FILE="$(D)/profraw/$$t-%m-%p.profraw" $(D)/$$t; done
	@echo 'Linked and ran C99 and C++98 explicit-turn clients using the C linker.'
# Regenerate only for verification. A cross build never runs the generator.
$(D)/turn_atlas: $(D)/tests/turn_atlas.o
	@$(CXX) $(COMMON) $^ -o $@
$(D)/turn_rows.hpp: $(D)/turn_atlas
	@LLVM_PROFILE_FILE="$(D)/profraw/turn_atlas-%m-%p.profraw" $< > $@.tmp
	@mv $@.tmp $@
$(D)/turn_match: $(D)/tests/turn_match.o $(TURN_LIB)
	@$(CXX) $(COMMON) $^ -o $@
$(D)/turn_model: $(D)/tests/owner_model.o $(TURN_LIB)
	@$(CXX) $(COMMON) $^ -o $@
check-turn-core: check-turn-clients $(D)/turn_rows.hpp $(D)/turn_match $(D)/turn_model
	@cmp src/f15_turn_rows.hpp $(D)/turn_rows.hpp
	@python3 -I -B tests/turn_isolation.py
	@LLVM_PROFILE_FILE="$(D)/profraw/pixels-%m-%p.profraw" python3 -I -B tests/turn_pixels.py $(D) --full
	@set -e; for t in turn_match turn_model; do LLVM_PROFILE_FILE="$(D)/profraw/$$t-%m-%p.profraw" $(D)/$$t; done
# A separate card subscription must never become part of the window reader.
# Link these archives in order. The turn-only build has no OCR dependency.
BG_LIB = $(D)/libf15_background.a
UPDATE_LIB = $(D)/libf15_update.a
BG_TESTS = background instruction_reader background_model dispatch
BG_CLIENTS = $(addprefix $(D)/,$(BG_TESTS))
.PHONY: background-lib check-background background-kit arm-kit check-background-kit check-pilot-process
arm-kit: audit
	@python3 -I -B tools/background_kit.py --arm
background-kit: audit
	@python3 -I -B tools/background_kit.py
check-background-kit:
	@python3 -I -B tests/background_kit.py
background-lib: $(BG_LIB) $(TURN_LIB)
BG_OBJECTS = $(addprefix $(D)/turns/,f15_background.o f15_instruction_reader.o f15_pilot.o f15_dispatch.o)
$(BG_LIB): $(BG_OBJECTS)
$(UPDATE_LIB): $(D)/turns/f15_update.o
$(BG_OBJECTS) $(D)/turns/f15_update.o: $(D)/turns/%.o: src/%.c
	@mkdir -p $(@D)
	@$(CC) $(TURN_COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(addprefix $(D)/tests/,$(addsuffix .o,$(BG_TESTS) dispatch_delay pilot_process update update_process)): $(D)/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	@$(CC) $(TURN_COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(BG_CLIENTS) $(D)/dispatch_delay: $(D)/%: $(D)/tests/%.o $(BG_LIB) $(TURN_LIB)
	@$(CC) $(TURN_COMMON) $(TURN_LDFLAGS) $^ -lm -o $@
.PHONY: check-dispatch-delay
check-dispatch-delay: $(D)/dispatch_delay
	@$(D)/dispatch_delay
# The independent selector must be usable without the Waze app or renderer.
.PHONY: update-lib check-update check-update-process
update-lib: $(UPDATE_LIB)
$(D)/update: $(D)/tests/update.o $(UPDATE_LIB)
	@$(CC) $(TURN_COMMON) $(TURN_LDFLAGS) $^ -o $@
check-update: $(D)/update
	@LLVM_PROFILE_FILE="$(D)/profraw/update-%m-%p.profraw" $<
$(D)/update_process: $(D)/tests/update_process.o $(UPDATE_LIB)
	@$(CC) $(TURN_COMMON) $(TURN_LDFLAGS) $^ -lsqlite3 -o $@
check-update-process: $(D)/update_process
	@python3 -I -B tests/update_process.py $<
check-background: check-update $(BG_CLIENTS)
	@set -e; for t in $(BG_TESTS); do LLVM_PROFILE_FILE="$(D)/profraw/$$t-%m-%p.profraw" $(D)/$$t; done
	@echo 'Checked supervised starts, independent Waze subscription, card reader, priority and withdrawal.'
# Only the disposable host fixture links SQLite. No storage code in the kit.
$(D)/pilot_process: $(D)/tests/pilot_process.o $(BG_LIB) $(TURN_LIB)
	@$(CC) $(TURN_COMMON) $(TURN_LDFLAGS) $^ -lsqlite3 -lm -o $@
check-pilot-process: $(D)/pilot_process
	@python3 -I -B tests/pilot_process.py $<
# A source-only qualification client. Exercise the public C interface,
# independent monitor and display ticket, with no platform capture or I/O backend.
$(D)/tests/owner_trace.o: tests/owner_trace.c
	@mkdir -p $(@D)
	@$(CC) $(COMMON) -std=c99 -pedantic-errors -MMD -MP -c $< -o $@
$(D)/banner_owner_session $(D)/owner_watchdog $(D)/display_isolation $(D)/owner_trace $(D)/owner_model: $(D)/%: $(D)/tests/%.o $(D)/libf15_carplay.a
	@$(CXX) $(COMMON) $^ -o $@
$(D)/f15-receiver: $(D)/tools/receiver.o $(D)/libf15_carplay.a $(D)/src/f15_recovery_file.o $(BENCH_HUD)
	@$(CXX) $(COMMON) $(BENCH_SIGN) $^ $(MAC_FRAMEWORKS) -o $@
$(D)/mac_decoder: $(D)/tests/mac_decoder.o
	@$(CXX) $(COMMON) $^ $(MAC_FRAMEWORKS) -o $@
$(D)/receiver_faults: $(D)/tests/receiver_faults.o $(D)/libf15_carplay.a $(D)/src/f15_recovery_file.o $(BENCH_HUD)
	@$(CXX) $(COMMON) $^ $(MAC_FRAMEWORKS) -o $@
receiver: $(D)/f15-receiver
.PHONY: check-owner-trace
check-owner-trace: $(D)/owner_trace $(D)/owner_model
	@LLVM_PROFILE_FILE="$(D)/profraw/owner_model-%m-%p.profraw" $(D)/owner_model
	@python3 -I -B tests/owner_trace.py $(D) docs/OWNER_TRACE.md
receiver-test: receiver $(D)/receiver_faults $(D)/mac_decoder $(D)/card $(D)/replay $(D)/banner_owner_session $(D)/owner_watchdog $(D)/display_isolation check-owner-trace
	@python3 -I -B tests/run.py $(D) --receiver
	@python3 -I -B tests/banner_owner_session.py $(D)
	@python3 -I -B tests/owner_watchdog.py $(D)
	@python3 -I -B tests/display_isolation.py $(D)

# The Mac window is visual-only. It links no receiver, vehicle interface or
# route owner. The kit for an authorized source contains no window capture.
WINDOW_FLAGS = -fobjc-arc -fblocks -mmacosx-version-min=14.0
WINDOW_FRAMEWORKS = -framework ScreenCaptureKit -framework Security -framework CoreGraphics -framework AppKit \
    -framework Foundation -framework CoreMedia -framework CoreVideo -framework CoreFoundation
WINDOW_OBJECTS = $(D)/src/f15_standard.o $(D)/src/f15_visual_review.o $(D)/src/f15_window_source.o $(D)/src/f15_window_sample.o
$(D)/src/f15_standard.o $(D)/tests/standard.o $(D)/src/f15_visual_review.o: COMMON += -mmacosx-version-min=14.0
$(D)/%.o: %.mm
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) $(WINDOW_FLAGS) -std=c++14 -MMD -MP -c $< -o $@
$(D)/standard: $(D)/tests/standard.o
	@$(CXX) $(COMMON) $^ -framework CoreText -framework CoreGraphics -framework CoreFoundation -o $@
$(D)/window_sample: $(D)/tests/window_sample.o $(D)/src/f15_standard.o $(D)/src/f15_visual_review.o
$(D)/window_source: $(D)/tests/window_source.o $(D)/src/f15_window_source.o
$(D)/window_app: $(D)/tests/window_app.o $(D)/tools/window_view.o $(WINDOW_OBJECTS)
$(D)/f15-window: $(D)/tools/window.o $(D)/tools/window_view.o $(WINDOW_OBJECTS)
$(D)/window_fixture: $(D)/tests/window_fixture.o $(D)/src/f15_visual_review.o
$(D)/f15-window-fixture: $(D)/tools/window_fixture.o
$(D)/window_fixture $(D)/f15-window-fixture:
	@$(CXX) $(COMMON) $(WINDOW_FLAGS) $^ -framework AppKit -framework Foundation \
	    -framework CoreGraphics -framework CoreFoundation -o $@
$(D)/window_sample $(D)/window_source $(D)/window_app $(D)/f15-window:
	@$(CXX) $(COMMON) $(WINDOW_FLAGS) $^ $(WINDOW_FRAMEWORKS) -o $@
.PHONY: window-binaries window-review window-test
window-binaries:
	@$(MAKE) -B D=build-window_arm64 RELEASE=1 COV=0 SAN=0 CXX="clang++ -arch arm64" \
	    build-window_arm64/f15-window build-window_arm64/f15-window-fixture
	@$(MAKE) -B D=build-window_x86_64 RELEASE=1 COV=0 SAN=0 CXX="clang++ -arch x86_64" \
	    build-window_x86_64/f15-window build-window_x86_64/f15-window-fixture
window-review: window-binaries
	@python3 -I -B tools/window_package.py
window-test: $(D)/standard $(D)/window_sample $(D)/window_source $(D)/window_app $(D)/f15-window \
	     $(D)/window_fixture $(D)/f15-window-fixture
	@python3 -I -B tests/run.py $(D) --window
.PHONY: bench-release bench-package
bench-release:
	@$(MAKE) -B D=build-release RELEASE=1 COV=0 SAN=0 receiver build-release/f15-card
bench-package: audit bench-release
	@python3 -I -B tools/bench_package.py
$(D)/replay: $(D)/tools/replay.o $(D)/$(CH)/src/render/f15_6wa.o $(D)/src/f15_recovery_file.o
	@$(CXX) $(COMMON) $^ -o $@
$(D)/replay_faults: $(D)/tests/replay_faults.o $(D)/$(CH)/src/render/f15_6wa.o $(D)/src/f15_recovery_file.o
	@$(CXX) $(COMMON) $^ -o $@
card: $(D)/card
$(D)/card: $(D)/tools/card.o $(D)/$(CH)/src/render/f15_6wa.o $(D)/src/f15_recovery_file.o
	@$(CXX) $(COMMON) $^ -lz -o $@
# The pinned upstream test fixture uses sprintf. Apple's SDK deprecates it.
# Limit this exception to the two translation units that include that fixture.
$(D)/tests/bench.o $(D)/$(CH)/tests/most/test_most.o: COMMON += -Wno-deprecated-declarations
$(D)/%.o: %.c
	@mkdir -p $(@D)
	@$(CC) $(COMMON) -std=gnu99 -MMD -MP -c $< -o $@
$(D)/%.o: %.cpp
	@mkdir -p $(@D)
	@$(CXX) $(COMMON) -std=c++14 -MMD -MP -c $< -o $@
$(D)/lab: $(OBJ) $(D)/vendor/hudplus/src/reference.o $(D)/tests/bench.o $(D)/tests/lab.o $(D)/tests/stream.o $(D)/src/f15_card.o $(D)/src/f15_turn.o $(D)/src/f15_delivery.o $(BG_LIB)
	@$(CXX) $(COMMON) $^ -o $@
.PHONY: video
$(D)/video-mac: $(OBJ) $(D)/vendor/hudplus/src/reference.o $(D)/tests/bench.o $(D)/tests/video_mac.o
	@$(CXX) $(COMMON) $^ $(MAC_FRAMEWORKS) -o $@
video: $(D)/video-mac test
	@python3 -I -B tests/run.py $(D) --video
$(D)/profiles: $(patsubst %.c,$(D)/%.o,$(PROFILES)) $(D)/$(CH)/src/maneuver/maneuver.o $(D)/$(CH)/tests/profile/test_profiles.o
	@$(CC) $(COMMON) $^ -o $@
$(D)/most: $(OBJ) $(D)/$(CH)/tests/most/test_most.o
	@$(CC) $(COMMON) $^ -o $@
test check: all check-vehicle check-evidence check-turn-core check-background check-portable-host
	@python3 -I -B tests/run.py $(D)
check-evidence:
	@python3 -I -B tests/guest_evidence.py
	@python3 -I -B tests/startup_model.py
	@python3 -I -B tests/banner_evidence.py
.PHONY: check-restarts
check-restarts:
	@python3 -I -B tests/bench_restart.py
	@python3 -I -B tests/guest/power.py
	@python3 -I -B tests/guest/check.py
	@python3 -I -B tests/pilot_restart.py
	@python3 -I -B tests/selector_restart.py
.PHONY: check-vehicle
check-vehicle:
	@python3 -I -B tools/menu_descriptors.py --check
	@python3 -I -B tests/menu_descriptors.py
	@python3 -I -B tests/menu_profile.py
.PHONY: coverage ci ci-macos browser recovery-browser preview-browser
browser: recovery-browser preview-browser
recovery-browser:
	@python3 -I -B tests/browser_recovery.py
preview-browser:
	@node tests/browser_preview.cjs
coverage:
	@python3 -I -B tests/coverage_gate.py
$(D)/card_faults: $(D)/tests/card_faults.o $(D)/src/f15_recovery_file.o
	@$(CXX) $(COMMON) $^ -lz -o $@
$(D)/fixturegen: $(D)/tools/fixtures.o
$(D)/fixture_faults: $(D)/tests/fixture_faults.o
$(D)/fixturegen $(D)/fixture_faults:
	@$(CC) $(COMMON) $^ -framework CoreGraphics -framework CoreText -framework CoreFoundation -o $@
ci: ci-macos preview-browser
ci-macos:
	# Independent objects and subdirectories. Keep process and timing trials serial.
	@$(MAKE) -j 4 check-arm check-freestanding check-arm-link $(D)/pilot_process $(D)/update_process
	@$(MAKE) check-pilot-process check-update-process check-dispatch-delay check-restarts
	@$(MAKE) -j 4 D=build-memory SAN=1 verify receiver window-test
	@$(MAKE) -j 4 D=build-memory SAN=1 receiver-test
	@$(MAKE) -j 4 video bench-package window-test
	@$(MAKE) check-covered
	@$(MAKE) -j 4 window-review
	@$(MAKE) -j 4 receiver-test
	@python3 -I -B tests/bench_package.py --stream
	@python3 -I -B tests/banner_cadence.py
	@$(MAKE) coverage
	@$(MAKE) recovery-browser
.PHONY: cockpit check-cockpit
ZIG ?= zig
# A freestanding WebAssembly module, with no executable imports or host access.
PORTABLE_INCLUDES = -DCHS_HOST -DCHS_F15_LAB -I$(CH)/include -I$(CH)/src/backend -I$(CH)/src/render -I$(CH)/src/svc -I$(CH)/src/profile -Ivendor/carplay -Isrc
WASM_INCLUDES = $(PORTABLE_INCLUDES)
WASM_FLAGS = -target wasm32-wasi -Oz -g0 -mbulk-memory
# Static Linux tests for 32-bit calling conventions. Never packaged.
ARM_LINUX_TARGET = -target arm-linux-musleabihf -mcpu=cortex_a7
CP_LINUX_FLAGS = $(ARM_LINUX_TARGET) -Oz -g0 -Wall -Wextra -Werror -pedantic-errors $(PORTABLE_INCLUDES)
CP_LINUX_LINK = $(ZIG) cc $(CP_LINUX_FLAGS) -std=c99 -static -Wl,--no-gc-sections,--no-undefined
CARD_LINUX_LINK = $(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++14 -static -Wl,--no-gc-sections,--no-undefined
.PHONY: check-arm-turn-link check-arm-background-link check-arm-card-link check-arm-link check-arm-run
ARM_TURN_BUILD = $(MAKE) D=$(D)/arm-turns CC="$(ZIG) cc $(ARM_LINUX_TARGET)" CXX="$(ZIG) c++ $(ARM_LINUX_TARGET)" \
    AR="$(ZIG) ar" BASE_FLAGS="-Oz -g0 -Wall -Wextra -Werror" TURN_LDFLAGS="-static -Wl,--no-gc-sections,--no-undefined"
check-arm-turn-link:
	@test "$$($(ZIG) version)" = "0.15.2" || { echo 'The ARM link test requires Zig 0.15.2.'; exit 1; }
	@$(ARM_TURN_BUILD) $(D)/arm-turns/turn_client $(D)/arm-turns/turn_client98
	@cp $(D)/arm-turns/turn_client $(D)/turn-arm-linux
	@cp $(D)/arm-turns/turn_client98 $(D)/turn98-arm-linux
	@echo 'Linked C99 and C++98 clients against the standalone ARMv7 Linux turn archive (no execution).'
check-arm-background-link: check-arm-turn-link
	@$(ARM_TURN_BUILD) $(D)/arm-turns/background $(D)/arm-turns/instruction_reader $(D)/arm-turns/dispatch $(D)/arm-turns/update
	@cp $(D)/arm-turns/background $(D)/background-arm-linux
	@cp $(D)/arm-turns/instruction_reader $(D)/instruction-reader-arm-linux
	@cp $(D)/arm-turns/dispatch $(D)/dispatch-arm-linux
	@cp $(D)/arm-turns/update $(D)/update-arm-linux
	@echo 'Linked ARMv7 Linux background, instruction-card, dispatch and selector tests (no execution).'
# Keep the renderer's C++ exception boundary. These are Linux test programs only.
check-arm-card-link: check-arm-background-link
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++14 -fno-rtti -ffp-contract=off -Ivendor/ftojke/src -isystem vendor/f15/src \
	    -c src/f15_card.cpp -o $(D)/card-linux-host.o
	@$(ZIG) cc $(CP_LINUX_FLAGS) -std=c99 -c tests/card_caller.c -o $(D)/card-linux-c.o
	@$(ZIG) cc $(CP_LINUX_FLAGS) -std=c99 -c src/f15_delivery.c -o $(D)/delivery-linux.o
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -x c++ \
	    -c tests/card_caller.c -o $(D)/card-linux-cpp98.o
	@$(ZIG) c++ $(CP_LINUX_FLAGS) $(TURN_FLAGS) -c src/f15_turn.cpp -o $(D)/turn-linux.o
	@$(CARD_LINUX_LINK) $(D)/card-linux-c.o $(D)/card-linux-host.o $(D)/turn-linux.o $(D)/delivery-linux.o -o $(D)/card-arm-linux
	@$(CARD_LINUX_LINK) $(D)/card-linux-cpp98.o $(D)/card-linux-host.o $(D)/turn-linux.o $(D)/delivery-linux.o -o $(D)/card98-arm-linux
	@$(CARD_LINUX_LINK) tests/waze_flow.cpp $(D)/card-linux-host.o $(D)/turn-linux.o $(D)/delivery-linux.o -o $(D)/waze-flow-arm-linux
	@echo 'Linked C99 and C++98 card clients, and generated Waze cases for ARMv7 Linux with musl (no execution).'
check-arm-link: check-arm-card-link
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++14 -fno-rtti -fno-exceptions \
	    -c src/f15_carplay_host.cpp -o $(D)/carplay-linux-host.o
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++98 -fno-rtti -fno-exceptions -x c++ \
	    -c tests/carplay_host.c -o $(D)/carplay-linux-cpp98.o
	@$(CP_LINUX_LINK) tests/carplay_host.c $(CH)/src/render/f15_6wa.c \
	    $(D)/carplay-linux-host.o -o $(D)/carplay-arm-linux
	@$(CP_LINUX_LINK) $(D)/carplay-linux-cpp98.o $(CH)/src/render/f15_6wa.c \
	    $(D)/carplay-linux-host.o -o $(D)/carplay98-arm-linux
	@$(CP_LINUX_LINK) tests/arbiter_compat.c $(CH)/src/svc/arbiter.c $(CH)/src/profile/bmw_f15_6wa.c \
	    $(CH)/src/render/f15_6wa.c $(D)/carplay-linux-host.o -o $(D)/arbiter-arm-linux
	@$(CP_LINUX_LINK) tests/receiver_reader.c src/f15_receiver_reader.c -o $(D)/reader-arm-linux
	@$(CP_LINUX_LINK) tests/receiver_writer.c src/f15_receiver_writer.c -o $(D)/writer-arm-linux
	@$(CP_LINUX_LINK) tests/provider.c src/f15_provider.c src/f15_receiver_reader.c src/f15_receiver_writer.c -o $(D)/provider-arm-linux
	@$(CP_LINUX_LINK) tests/banner_provider.c src/f15_banner_provider.c src/f15_receiver_reader.c -o $(D)/banner-provider-arm-linux
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++14 -fno-rtti -fno-exceptions \
	    -c src/f15_host.cpp -o $(D)/vehicle-linux-host.o
	@$(ZIG) c++ $(CP_LINUX_FLAGS) -std=c++98 -fno-rtti -fno-exceptions \
	    -c tests/vehicle_arm.cpp -o $(D)/vehicle-linux-entry.o
	@$(CP_LINUX_LINK) -DF15_TEST_ARM_ENTRY tests/host.c $(D)/vehicle-linux-host.o $(D)/vehicle-linux-entry.o -o $(D)/vehicle-arm-linux
	@echo 'Linked the read-only My Vehicle C++98 entry with the C host for ARMv7 Linux.'
	@echo 'Linked C99, C++98 and ownership tests for ARMv7 Linux with musl (no execution).'
	@echo 'Linked the pipe reader and writer tests for ARMv7 Linux with musl.'
# A second Linux build exercises base AAPCS. CPU selection is a test fixture.
.PHONY: check-arm-base-link
# Explicit baseline. Generic armv7-a, VFPv3-D16, no unaligned accesses.
ARM_BASE_FLAGS = -target arm-linux-musleabi -mcpu=generic+v7a+strict_align-d32
ARM_BASE_CLIENTS = turn_client turn_client98 background instruction_reader dispatch update provider_abi
check-arm-base-link:
	@test "$$($(ZIG) version)" = "0.15.2" || { echo 'The ARM link test requires Zig 0.15.2.'; exit 1; }
	@$(MAKE) -f tests/background_kit.mk D=$(D)/arm-base CC="$(ZIG) cc $(ARM_BASE_FLAGS)" \
	    CXX="$(ZIG) c++ $(ARM_BASE_FLAGS)" AR="$(ZIG) ar" \
	    LDFLAGS="-static -Wl,--no-gc-sections,--no-undefined" arm-link-check
# Optional local execution. Send just the test executables to a local builder.
check-arm-run: check-arm-link check-arm-base-link
	@set -e; context=$$(docker context show); \
	  case "$$context" in default|desktop-linux) ;; *) echo 'Select a local Docker context.'; exit 1 ;; esac; \
	  endpoint=$$(docker context inspect "$$context" --format '{{ .Endpoints.docker.Host }}'); \
	  case "$$endpoint" in unix:///*) ;; *) echo 'Local Unix socket required.'; exit 1 ;; esac; \
	  test -S "$${endpoint#unix://}" || { echo 'No running local Docker socket.'; exit 1; }; \
	  dir=$$(mktemp -d "$(D)/arm-tests.XXXXXXXX"); \
	  trap 'for f in "$$dir"/*-arm-linux; do test ! -f "$$f" || unlink "$$f"; done; rmdir "$$dir"' EXIT; \
	  for name in $(ARM_BASE_CLIENTS); do cp "$(D)/arm-base/$$name" "$$dir/base-$$name-arm-linux"; done; \
	  cp $(D)/carplay-arm-linux $(D)/carplay98-arm-linux $(D)/arbiter-arm-linux "$$dir/"; \
	  cp $(D)/card-arm-linux $(D)/card98-arm-linux $(D)/waze-flow-arm-linux $(D)/turn-arm-linux $(D)/turn98-arm-linux "$$dir/"; \
	  cp $(D)/background-arm-linux $(D)/instruction-reader-arm-linux $(D)/dispatch-arm-linux $(D)/update-arm-linux "$$dir/"; \
	  cp $(D)/reader-arm-linux $(D)/writer-arm-linux $(D)/provider-arm-linux $(D)/banner-provider-arm-linux $(D)/vehicle-arm-linux "$$dir/"; \
	  printf '%s\n' 'FROM scratch' 'COPY *-arm-linux /' 'USER 65534:65534' \
	    $(foreach name,$(ARM_BASE_CLIENTS),'RUN ["/base-$(name)-arm-linux"]') \
	    'RUN ["/carplay-arm-linux"]' 'RUN ["/carplay98-arm-linux"]' 'RUN ["/arbiter-arm-linux"]' \
	    'RUN ["/card-arm-linux"]' 'RUN ["/card98-arm-linux"]' 'RUN ["/waze-flow-arm-linux"]' 'RUN ["/turn-arm-linux"]' 'RUN ["/turn98-arm-linux"]' \
	    'RUN ["/background-arm-linux"]' 'RUN ["/instruction-reader-arm-linux"]' 'RUN ["/dispatch-arm-linux"]' 'RUN ["/update-arm-linux"]' \
	    'RUN ["/reader-arm-linux"]' 'RUN ["/writer-arm-linux"]' 'RUN ["/provider-arm-linux"]' 'RUN ["/banner-provider-arm-linux"]' 'RUN ["/vehicle-arm-linux"]' | \
	    docker --context "$$context" buildx build --builder "$$context" --no-cache --network=none \
	      --progress=plain --platform=linux/arm/v7 --output=type=cacheonly -f - "$$dir"
$(D)/cockpit.wasm: tools/cockpit.cpp tools/cockpit_menu.hpp src/f15_vehicle_entry.hpp src/f15_vehicle_routes.h \
    src/f15_host.cpp src/f15_host.h src/f15_idrive_host.hpp src/f15_idrive.hpp src/f15_rescue.h \
    src/f15_suite.hpp src/f15_controls.hpp src/f15_faults.hpp \
    src/f15_cockpit_frame.hpp src/f15_cockpit_frame.h src/f15_player.hpp vendor/carplay/bar_crop.hpp vendor/carplay/secondary.hpp \
    $(CH)/src/render/f15_6wa.c $(CH)/src/render/render.h $(CH)/include/clusterhud.h Makefile
	@mkdir -p $(D)
	@test "$$($(ZIG) version)" = "0.15.2" || { echo 'The cockpit build requires Zig 0.15.2.'; exit 1; }
	@$(ZIG) cc $(WASM_FLAGS) -std=c99 $(WASM_INCLUDES) -c $(CH)/src/render/f15_6wa.c -o $(D)/encoder-wasm.o
	@$(ZIG) c++ $(WASM_FLAGS) -std=c++14 -fno-exceptions -fno-rtti \
	    -Wall -Wextra -Werror $(WASM_INCLUDES) -c src/f15_host.cpp -o $(D)/host-wasm.o
	@$(ZIG) c++ $(WASM_FLAGS) -std=c++14 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-c++-static-destructors \
	    -Wall -Wextra -Werror $(WASM_INCLUDES) -c tools/cockpit.cpp -o $(D)/driver-wasm.o
	@$(ZIG) wasm-ld --no-entry --export-memory -z stack-size=1048576 --strip-all \
	    $(D)/driver-wasm.o $(D)/host-wasm.o $(D)/encoder-wasm.o -o $@
cockpit: check-preview $(D)/cockpit.wasm
	@python3 -I -B tools/cockpit.py $(D) --write
check-cockpit: check-preview $(D)/cockpit.wasm
	@python3 -I -B tools/cockpit.py $(D) --check
.PHONY: preview check-preview audit verify guard
audit:
	@python3 -I -B tools/audit.py
guard:
	@mkdir -p $(D)
	@if $(CC) $(COMMON) -std=gnu99 -D__QNXNTO__ -fsyntax-only $(CH)/src/profile/bmw_f15_6wa.c >$(D)/guard-c.txt 2>&1; then echo 'Missing host guard'; exit 1; fi
	@grep -q 'requires the isolated host simulator' $(D)/guard-c.txt
	@if $(CXX) $(COMMON) -std=c++14 -UCHS_HOST -fsyntax-only tools/card.cpp >$(D)/guard-cpp.txt 2>&1; then echo 'Missing adapter guard'; exit 1; fi
	@grep -q 'for the isolated F15 host test only' $(D)/guard-cpp.txt
	@echo 'Host guards rejected the two unsupported builds.'
verify: audit guard check-preview
preview: test
	@python3 -I -B tools/preview.py $(D) --write
check-preview: test
	@python3 -I -B tools/preview.py $(D) --check
# The turn-only isolation build deliberately omits the optional kit.
-include tests/freestanding.mk
-include $(shell if test -d $(D); then find $(D) -name '*.d'; fi)
