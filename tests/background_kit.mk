# Offline source kit. Use a fresh build directory per compiler and flag set.
D = build
BASE_FLAGS = -Wall -Wextra -Werror -O1 -pedantic-errors -Isrc
DEPFLAGS = -MMD -MP
COMMON = $(BASE_FLAGS) $(DEPFLAGS)
FORCE_CXX = -x c++
FP_FLAGS = -ffp-contract=off
CPP98 = -std=c++98 -fno-exceptions -fno-rtti $(FP_FLAGS)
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
	$(CC) $(COMMON) -std=c99 -c $< -o $@
$(D)/%.o: src/%.cpp | $(D)
	$(CXX) $(COMMON) $(CPP98) -c $< -o $@
TURN_OBJECTS = $(D)/f15_turn.o $(D)/f15_delivery.o $(D)/f15_turn_render.o
BACKGROUND_OBJECTS = $(D)/f15_background.o $(D)/f15_instruction_reader.o $(D)/f15_pilot.o $(D)/f15_dispatch.o
UPDATE_OBJECTS = $(D)/f15_update.o
$(TURNS): $(TURN_OBJECTS)
$(BACKGROUND): $(BACKGROUND_OBJECTS)
$(UPDATE): $(UPDATE_OBJECTS)
$(TURNS) $(BACKGROUND) $(UPDATE):
	ZERO_AR_DATE=1 $(AR) rcs $@ $^

$(D)/turn_client.o: tests/card_caller.c | $(D)
	$(CC) $(COMMON) -std=c99 -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/turn_client98.o: tests/card_caller.c | $(D)
	$(CXX) $(COMMON) $(CPP98) $(FORCE_CXX) -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/background.o $(D)/instruction_reader.o $(D)/dispatch.o: $(D)/%.o: tests/%.c | $(D)
	$(CC) $(COMMON) -std=c99 -c $< -o $@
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
	$(CC) $(COMMON) -std=c99 -c $< -o $@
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
	$(CC) $(COMMON) -std=c99 $(TARGET_REQUIRED) -DF15_REQUIRE_D16 -c $< -o $@
$(D)/layout-cpp.o: tests/dispatch_arm.c tests/provider_layout.h | $(D)
	$(CXX) $(COMMON) $(CPP98) $(TARGET_REQUIRED) -DF15_REQUIRE_D16 $(FORCE_CXX) -c $< -o $@
PROBES = $(D)/layout-c.o $(D)/layout-cpp.o
OBJECTS = $(PROBES) $(addsuffix .o,$(CLIENTS)) $(TURN_OBJECTS) $(BACKGROUND_OBJECTS) $(UPDATE_OBJECTS)

.PHONY: qnx-object-check qnx-link-check arm-object-check arm-link-check
arm-object-check: $(OBJECTS)
	python3 -I -B tools/arm_profile.py --d16 --objects $(OBJECTS)
arm-link-check: arm-object-check $(CLIENTS)
	python3 -I -B tools/arm_profile.py --d16 --images $(CLIENTS)

# Refuse host drivers before allocating the clean target directory. Compile
# real objects even with drivers that have no syntax-only pass.
qnx-object-check qnx-link-check:
	@set -e; temp=$$(mktemp -d ./f15-probe.XXXXXXXX); \
	  trap 'for f in "$$temp"/c.o "$$temp"/cpp.o; do test ! -f "$$f" || unlink "$$f"; done; rmdir "$$temp"' EXIT; \
	  $(CC) $(BASE_FLAGS) -std=c99 -DF15_REQUIRE_QNX -c tests/dispatch_arm.c -o "$$temp/c.o"; \
	  $(CXX) $(BASE_FLAGS) $(CPP98) -DF15_REQUIRE_QNX $(FORCE_CXX) -c tests/dispatch_arm.c -o "$$temp/cpp.o"
	mkdir $(D)-qnx
	$(MAKE) D=$(D)-qnx TARGET_REQUIRED=-DF15_REQUIRE_QNX $(patsubst qnx-%,arm-%,$@)

-include $(wildcard $(D)/*.d)
