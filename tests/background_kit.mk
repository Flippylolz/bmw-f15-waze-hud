# Offline source kit. Use a fresh build directory per compiler and flag set.
D = build
# Select the qcc compiler phase only for provider builds, including the
# recursive object and link checks. Leave native generators untouched.
QNX_DRIVER = gcc
QNX_LINK_INPUT =
BASE_FLAGS = -Wall -Wextra -Werror -O1 -pedantic-errors -Isrc
DEPFLAGS = -MMD -MP
COMMON = $(BASE_FLAGS) $(DEPFLAGS)
C99_FLAGS = -std=c99
FORCE_CXX = -x c++
FP_FLAGS = -ffp-contract=off
CPP98_BASE = -std=c++98 -fno-exceptions -fno-rtti
ifneq ($(filter qnx-%,$(MAKECMDGOALS))$(TARGET_REQUIRED),)
ifeq ($(QNX_DRIVER),qcc)
BASE_FLAGS = -Wc,-Wall -Wc,-Wextra -Wc,-Werror -O1 -Wc,-pedantic-errors -Isrc
DEPFLAGS =
C99_FLAGS = -Wc,-std=c99
FORCE_CXX = -xc++
QNX_LINK_INPUT = -Wl,
CPP98_BASE = -Wc,-std=c++98 -Wc,-fno-exceptions -Wc,-fno-rtti
FP_FLAGS = -Wc,-ffp-contract=off
else ifneq ($(QNX_DRIVER),gcc)
$(error QNX_DRIVER must be gcc or qcc)
endif
endif
CPP98 = $(CPP98_BASE) $(FP_FLAGS)
TURNS = $(D)/libf15_turns.a
BACKGROUND = $(D)/libf15_background.a
UPDATE = $(D)/libf15_update.a

.PHONY: all turn-lib background-lib update-lib check-update check-turn-clients check-background
all: check-turn-clients check-background
turn-lib: $(TURNS)
background-lib: $(BACKGROUND) $(TURNS)
update-lib: $(UPDATE)
$(D):
	mkdir -p $@
$(D)/%.o: src/%.c | $(D)
	$(CC) $(COMMON) $(C99_FLAGS) -c $< -o $@
$(D)/%.o: src/%.cpp | $(D)
	$(CXX) $(COMMON) $(CPP98) -c $< -o $@
TURN_OBJECTS = $(D)/f15_turn.o $(D)/f15_delivery.o $(D)/f15_turn_render.o
BACKGROUND_OBJECTS = $(D)/f15_background.o $(D)/f15_instruction_reader.o $(D)/f15_pilot.o $(D)/f15_dispatch.o
UPDATE_OBJECTS = $(D)/f15_update.o
$(TURNS): $(TURN_OBJECTS)
$(BACKGROUND): $(BACKGROUND_OBJECTS)
$(UPDATE): $(UPDATE_OBJECTS)
$(TURNS) $(BACKGROUND) $(UPDATE): FORCE_AR
	@set -e; temp=$$(mktemp -d "$(D)/archive.XXXXXXXX"); \
	  trap 'if test -f "$$temp/lib.a"; then unlink "$$temp/lib.a"; fi; rmdir "$$temp"' EXIT; \
	  ZERO_AR_DATE=1 $(AR) rcs "$$temp/lib.a" $(filter %.o,$^); \
	  mv "$$temp/lib.a" "$@"
.PHONY: FORCE_AR
FORCE_AR:

$(D)/turn_client.o: tests/card_caller.c | $(D)
	$(CC) $(COMMON) $(C99_FLAGS) -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/turn_client98.o: tests/card_caller.c | $(D)
	$(CXX) $(COMMON) $(CPP98) $(FORCE_CXX) -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/background.o $(D)/instruction_reader.o $(D)/dispatch.o: $(D)/%.o: tests/%.c | $(D)
	$(CC) $(COMMON) $(C99_FLAGS) -c $< -o $@
$(D)/turn_client $(D)/turn_client98: $(D)/%: $(D)/%.o $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
$(D)/background $(D)/instruction_reader $(D)/dispatch: $(D)/%: $(D)/%.o $(BACKGROUND) $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
.PHONY: check-pixels
check-pixels: $(D)/turn_client $(D)/turn_client98
	python3 -I -B tests/turn_pixels.py $(D)
check-turn-clients: $(D)/turn_client $(D)/turn_client98
	$(D)/turn_client
	$(D)/turn_client98
$(D)/update.o: tests/update.c | $(D)
	$(CC) $(COMMON) $(C99_FLAGS) -c $< -o $@
$(D)/update: $(D)/update.o $(UPDATE)
	$(CC) $(LDFLAGS) $^ -o $@
$(D)/provider_abi.o: tests/provider_abi.cpp tests/provider_layout.h | $(D)
	$(CXX) $(COMMON) $(CPP98) $(TARGET_REQUIRED) -DF15_REQUIRE_D16 -c $< -o $@
$(D)/provider_abi: $(D)/provider_abi.o $(BACKGROUND) $(TURNS) $(UPDATE)
	$(CC) $(LDFLAGS) $^ -lm -o $@
check-update: $(D)/update
	$(D)/update
check-background: check-update $(D)/background $(D)/instruction_reader $(D)/dispatch $(D)/provider_abi
	$(D)/background
	$(D)/instruction_reader
	$(D)/dispatch
	$(D)/provider_abi

# Use the same flags for the probes, the libraries and their actual clients.
# No target code executes on the build host.
CLIENTS = $(addprefix $(D)/,turn_client turn_client98 background instruction_reader dispatch update provider_abi)
$(D)/layout-c.o: tests/dispatch_arm.c tests/provider_layout.h | $(D)
	$(CC) $(COMMON) $(C99_FLAGS) $(TARGET_REQUIRED) -DF15_REQUIRE_D16 -c $< -o $@
$(D)/layout-cpp.o: tests/dispatch_arm.c tests/provider_layout.h | $(D)
	$(CXX) $(COMMON) $(CPP98) $(TARGET_REQUIRED) -DF15_REQUIRE_D16 $(FORCE_CXX) -c $< -o $@
PROBES = $(D)/layout-c.o $(D)/layout-cpp.o
OBJECTS = $(PROBES) $(addsuffix .o,$(CLIENTS)) $(TURN_OBJECTS) $(BACKGROUND_OBJECTS) $(UPDATE_OBJECTS)

.PHONY: qnx-probe qnx-probe-c qnx-restore-check qnx-object-check qnx-link-check qnx-shared-check arm-object-check arm-link-check
arm-object-check: $(OBJECTS)
	python3 -I -B tools/arm_profile.py --d16 --objects $(OBJECTS)
arm-link-check: arm-object-check $(CLIENTS)
	python3 -I -B tools/arm_profile.py --d16 --images $(CLIENTS)

# Refuse host drivers before allocating the clean target directory. Compile
# real objects even with drivers that have no syntax-only pass.
qnx-probe qnx-probe-c:
	@set -e; temp=$$(mktemp -d ./f15-probe.XXXXXXXX); \
	  trap 'for f in "$$temp"/c.o "$$temp"/cpp.o; do test ! -f "$$f" || unlink "$$f"; done; rmdir "$$temp"' EXIT; \
	  $(CC) $(BASE_FLAGS) $(C99_FLAGS) -DF15_REQUIRE_QNX -c tests/dispatch_arm.c -o "$$temp/c.o"; \
	  if test "$@" = qnx-probe; then \
	    $(CXX) $(BASE_FLAGS) $(CPP98_BASE) -DF15_REQUIRE_QNX $(FORCE_CXX) -c tests/dispatch_arm.c -o "$$temp/cpp.o"; fi

qnx-object-check qnx-link-check: qnx-probe
	mkdir $(D)-qnx
	$(MAKE) D=$(D)-qnx TARGET_REQUIRED=-DF15_REQUIRE_QNX $(patsubst qnx-%,arm-%,$@)

# The external digest covers the original ZIP including both roles and sources.
# Run the two extracted products without rebuilding either one.
.PHONY: check-arm-kit run-arm-kit run-arm-restore
KIT_CHECK = python3 -I -B tools/arm_pair.py . "$(ARM_KIT_SHA256)"
check-arm-kit:
	$(KIT_CHECK)
run-arm-kit: check-arm-kit
	@test -n "$(ARM_SYSROOT)" || { echo 'Set ARM_SYSROOT to a trusted local Linux armel sysroot.'; exit 1; }
	mkdir $(D)-oracle
	$(MAKE) D=$(D)-oracle $(HOST_TOOLS) check-turn-clients
	python3 -I -B tests/portable_pixels.py $(D)-oracle/turn_client $(D)-oracle/reference.bin
	python3 -I -B tests/portable_run.py --zig "$(ZIG)" --sysroot "$(ARM_SYSROOT)" \
	    --pixels $(D)-oracle/reference.bin --kit-sha256 "$(ARM_KIT_SHA256)" lib
run-arm-restore:
	@test -n "$(ARM_SYSROOT)" || { echo 'Set ARM_SYSROOT to a trusted local Linux armel sysroot.'; exit 1; }
	python3 -I -B tests/portable_run.py --zig "$(ZIG)" --sysroot "$(ARM_SYSROOT)" \
	    --restore-only --restore-sha256 "$(ARM_RESTORE_SHA256)" lib

# Independent C caller. No guidance library, prior build directory or C++ driver.
RESTORE_CHECK = python3 -I -B tools/arm_pair.py --restore-only . "$(ARM_RESTORE_SHA256)"
qnx-restore-check: qnx-probe-c
	$(RESTORE_CHECK) --stage $(D)-rescue
	$(CC) $(BASE_FLAGS) $(C99_FLAGS) -DF15_REQUIRE_QNX -DF15_REQUIRE_D16 \
	    -c tests/portable_restore.c -o $(D)-rescue/restore.o
	python3 -I -B tools/arm_profile.py --d16 --objects $(D)-rescue/restore.o
	$(CC) $(LDFLAGS) $(D)-rescue/restore.o $(QNX_LINK_INPUT)"$(D)-rescue/libf15_restore.so.1" -o $(D)-rescue/restore
	python3 -I -B tools/arm_clients.py --qnx --restore-only $(D)-rescue/restore
	$(RESTORE_CHECK) --staged $(D)-rescue

# Link verified private copies only. Never run the QNX target on the build host.
qnx-shared-check: qnx-probe
	$(KIT_CHECK) --stage $(D)-qnx
	$(CC) $(BASE_FLAGS) $(C99_FLAGS) -DF15_REQUIRE_QNX \
	    -c tests/dispatch.c -o $(D)-qnx/dispatch.o
	$(CC) $(BASE_FLAGS) $(C99_FLAGS) -DF15_REQUIRE_QNX \
	    -c tests/portable_restore.c -o $(D)-qnx/restore.o
	$(CXX) $(BASE_FLAGS) $(CPP98_BASE) -DF15_REQUIRE_QNX -c tests/provider_abi.cpp -o $(D)-qnx/provider.o
	python3 -I -B tools/arm_profile.py --d16 --objects $(D)-qnx/provider.o $(D)-qnx/dispatch.o $(D)-qnx/restore.o
	$(CC) $(LDFLAGS) $(D)-qnx/provider.o $(QNX_LINK_INPUT)"$(D)-qnx/libf15_guidance.so.1" -o $(D)-qnx/provider
	$(CC) $(LDFLAGS) $(D)-qnx/dispatch.o $(QNX_LINK_INPUT)"$(D)-qnx/libf15_guidance.so.1" -o $(D)-qnx/dispatch
	$(CC) $(LDFLAGS) $(D)-qnx/restore.o $(QNX_LINK_INPUT)"$(D)-qnx/libf15_restore.so.1" -o $(D)-qnx/restore
	python3 -I -B tools/arm_clients.py --qnx $(D)-qnx/provider $(D)-qnx/dispatch $(D)-qnx/restore
	$(KIT_CHECK) --staged $(D)-qnx

include tests/freestanding.mk
-include $(wildcard $(D)/*.d)
