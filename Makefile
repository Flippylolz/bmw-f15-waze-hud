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
COMMON = -Wall -Wextra -Werror -g -O1 -DCHS_HOST -DCHS_F15_LAB -DMOST_REAL_RENDER -I$(CH)/include -I$(CH)/src/backend -I$(CH)/src/render -I$(CH)/src/svc -I$(CH)/src/profile -Ivendor/hudplus/src -Ivendor/carplay -Isrc -Itests
ifeq ($(COV),1)
  COMMON += -O0 -fprofile-instr-generate -fcoverage-mapping
endif
ifeq ($(SAN),1)
  COMMON += -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
endif
.PHONY: all test check card
all: $(D)/lab $(D)/profiles $(D)/most $(D)/card
card: $(D)/card
$(D)/card: $(D)/tools/card.o $(D)/$(CH)/src/render/f15_6wa.o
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
$(D)/lab: $(OBJ) $(D)/vendor/hudplus/src/reference.o $(D)/tests/bench.o $(D)/tests/lab.o $(D)/tests/stream.o
	@$(CXX) $(COMMON) $^ -o $@
.PHONY: video
$(D)/video-mac: $(OBJ) $(D)/vendor/hudplus/src/reference.o $(D)/tests/bench.o $(D)/tests/video_mac.o
	@$(CXX) $(COMMON) $^ -framework VideoToolbox -framework CoreVideo -framework CoreMedia -framework CoreFoundation -o $@
video: $(D)/video-mac test
	@python3 -I -B tests/run.py $(D) --video
$(D)/profiles: $(patsubst %.c,$(D)/%.o,$(PROFILES)) $(D)/$(CH)/src/maneuver/maneuver.o $(D)/$(CH)/tests/profile/test_profiles.o
	@$(CC) $(COMMON) $^ -o $@
$(D)/most: $(OBJ) $(D)/$(CH)/tests/most/test_most.o
	@$(CC) $(COMMON) $^ -o $@
test check: all
	@python3 -I -B tests/run.py $(D)
.PHONY: coverage ci
coverage:
	@python3 -I -B tests/coverage_gate.py
$(D)/card_faults: $(D)/tests/card_faults.o
	@$(CXX) $(COMMON) $^ -lz -o $@
$(D)/fixturegen: $(D)/tools/fixtures.o
$(D)/fixture_faults: $(D)/tests/fixture_faults.o
$(D)/fixturegen $(D)/fixture_faults:
	@$(CC) $(COMMON) $^ -framework CoreGraphics -framework CoreText -framework CoreFoundation -o $@
ci:
	@$(MAKE) -j 4 D=build-memory SAN=1 verify
	@$(MAKE) -j 4 video
	@$(MAKE) coverage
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
-include $(shell if test -d $(D); then find $(D) -name '*.d'; fi)
