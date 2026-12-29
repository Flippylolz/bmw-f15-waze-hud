# Shared by the checkout and the small, source-only qualification kit.
# Host code generates the lettering. None of its floating-point code goes
# into the Arm libraries. Keep the two link lines and export lists separate.
ZIG ?= zig
# A provider may set CC and CXX to compilers for a different machine.
HOST_CC ?= clang
HOST_CXX ?= clang++
HOST_AR ?= ar
HOST_TOOLS = CC="$(HOST_CC)" CXX="$(HOST_CXX)" AR="$(HOST_AR)" FP_FLAGS=-ffp-contract=off \
             TURN_LDFLAGS="$(HOST_LDFLAGS)" LDFLAGS="$(HOST_LDFLAGS)"
PORT = $(D)/portable
PORT_NATIVE = $(BASE_FLAGS) -Isrc -I$(PORT) -ffp-contract=off -pedantic-errors
PORT_CXX = $(PORT_NATIVE) -std=c++14
PORT_CPP98 = $(PORT_NATIVE) -std=c++98 -fno-exceptions -fno-rtti
PORT_NAMES = -Dmemcpy=f15_test_copy -Dmemset=f15_test_fill -Dmemcmp=f15_test_compare -Dstrcmp=f15_test_strings
PORT_CHECKS = bytes metric_check metric_turn portable_restore

$(PORT):
	mkdir -p $@
$(D)/metric_emit: tests/metric_atlas.cpp src/f15_card_distance.hpp src/f15_turn.hpp | $(PORT)
	$(HOST_CXX) $(PORT_CXX) -MMD -MP $< -o $@
$(PORT)/f15_metric_data.h: $(D)/metric_emit
	@LLVM_PROFILE_FILE="$(D)/profraw/metric_emit-%m-%p.profraw" $< --emit > $@.tmp
	@mv $@.tmp $@
$(D)/metric_check: tests/metric_atlas.cpp src/f15_metric.hpp $(PORT)/f15_metric_data.h
	$(HOST_CXX) $(PORT_CXX) -DF15_METRIC_CHECK -MMD -MP $< -o $@
$(D)/bytes: tests/bytes.c src/f15_bytes.c tests/freestanding/string.h | $(PORT)
	$(HOST_CC) $(PORT_NATIVE) -Itests/freestanding -std=c99 -fno-builtin $(PORT_NAMES) tests/bytes.c src/f15_bytes.c -o $@
$(D)/metric_turn: tests/card_caller.c src/f15_turn.cpp src/f15_turn_render.cpp src/f15_delivery.c \
                  src/f15_metric.hpp src/f15_turn_rows.hpp src/f15_card_private.h $(PORT)/f15_metric_data.h
	$(HOST_CC) $(PORT_NATIVE) -std=c99 -DF15_EXPLICIT_ONLY -c tests/card_caller.c -o $(PORT)/caller.o
	$(HOST_CC) $(PORT_NATIVE) -std=c99 -c src/f15_delivery.c -o $(PORT)/delivery.o
	$(HOST_CXX) $(PORT_CPP98) -DF15_FREESTANDING -c src/f15_turn_render.cpp -o $(PORT)/paint.o
	$(HOST_CXX) $(PORT_CPP98) -c src/f15_turn.cpp -o $(PORT)/owner.o
	$(HOST_CC) $(PORT_NATIVE) $(PORT)/caller.o $(PORT)/delivery.o $(PORT)/paint.o $(PORT)/owner.o -o $@
$(D)/portable_restore: tests/portable_restore.c src/f15_update.c src/f15_update.h | $(PORT)
	$(HOST_CC) $(PORT_NATIVE) -std=c99 tests/portable_restore.c src/f15_update.c -o $@
.PHONY: check-portable-host check-freestanding portable-libs
check-portable-host: $(addprefix $(D)/,$(PORT_CHECKS))
	@set -e; for t in $(PORT_CHECKS); do LLVM_PROFILE_FILE="$(D)/profraw/$$t-%m-%p.profraw" $(D)/$$t; done

PORT_ARM = --target=armv7-none-eabi -march=armv7-a -marm -mhwdiv=none -mfloat-abi=soft \
	-mno-unaligned-access -fno-short-enums -Os -fPIC -ffreestanding -fno-builtin \
	-fno-unwind-tables -fno-asynchronous-unwind-tables -ffp-contract=off \
	-ffunction-sections -fdata-sections -Wall -Wextra -Werror -pedantic-errors \
	-DF15_REQUIRE_D16 -DF15_FREESTANDING -Itests/freestanding -Isrc -I$(PORT) \
	-include tests/provider_layout.h -nostdinc -isystem "$$(clang -print-resource-dir)/include"
PORT_CC = f15_background f15_bytes f15_delivery f15_dispatch f15_instruction_reader f15_pilot f15_update
PORT_CXX98 = f15_turn f15_turn_render
PORT_OBJ = $(addprefix $(PORT)/,$(addsuffix .o,$(sort $(PORT_CC) $(PORT_CXX98))))
PORT_LINK = $(ZIG) ld.lld -shared -z max-page-size=4096 -z common-page-size=4096 \
	--hash-style=sysv --no-undefined --no-undefined-version \
	--gc-sections -z noexecstack -z text -Bsymbolic --strip-all
GUIDANCE = libf15_guidance.so.1
RESTORE = libf15_restore.so.1

# Always rebuild every target object from an explicit list. Using .o globs
# here could pull a host object or an older integration into a new release.
portable-libs: check-portable-host
	@test "$$($(ZIG) version)" = "0.15.2" || { echo 'The freestanding link requires Zig 0.15.2.'; exit 1; }
	@set -e; for n in $(PORT_CC); do clang $(PORT_ARM) -std=c99 -c src/$$n.c -o $(PORT)/$$n.o; done
	@set -e; for n in $(PORT_CXX98); do clang++ $(PORT_ARM) -std=c++98 -fno-exceptions -fno-rtti \
	    -c src/$$n.cpp -o $(PORT)/$$n.o; done
	@python3 -I -B tools/arm_profile.py --d16 --objects $(PORT_OBJ)
	@$(PORT_LINK) --version-script=tests/freestanding/restore.map -soname $(RESTORE) \
	    -o $(PORT)/$(RESTORE).new $(PORT)/f15_bytes.o $(PORT)/f15_update.o
	@$(PORT_LINK) --version-script=tests/freestanding/exports.map -soname $(GUIDANCE) \
	    -o $(PORT)/$(GUIDANCE).new $(PORT_OBJ)
	@python3 -I -B tools/arm_library.py --restore $(PORT)/$(RESTORE).new
	@python3 -I -B tools/arm_library.py $(PORT)/$(GUIDANCE).new
	@mv $(PORT)/$(RESTORE).new $(PORT)/$(RESTORE)
	@mv $(PORT)/$(GUIDANCE).new $(PORT)/$(GUIDANCE)

# Build the native callers only after the actual Arm candidate is verified.
# A third process sees only the prior process's restored selector records.
.PHONY: check-native-handoff
HANDOFF_CC = $(HOST_CC) $(PORT_NATIVE) -std=c99 -DF15_NATIVE_HANDOFF tests/portable_handoff.c src/f15_update.c
HANDOFF_SHA = python3 -I -B -c 'import hashlib, sys; print(hashlib.sha256(sys.stdin.buffer.read()).hexdigest())' < "$(PORT)/$(GUIDANCE)"
check-native-handoff: portable-libs
	@set -e; digest=$$($(HANDOFF_SHA)); \
	  identity="-DF15_CANDIDATE_SHA256=\"$$digest\""; \
	  $(HANDOFF_CC) "$$identity" -DF15_STAGE -o "$(D)/handoff_produce"; \
	  $(HANDOFF_CC) "$$identity" -o "$(D)/handoff_consume"; \
	  temp=$$(mktemp -d "$(D)/handoff.XXXXXXXX"); \
	  trap 'for f in "$$temp/handoff.bin" "$$temp/restored.bin"; do test ! -f "$$f" || unlink "$$f"; done; rmdir "$$temp"' EXIT; \
	  (cd "$$temp"; profiles="$(abspath $(D))/profraw"; \
	    LLVM_PROFILE_FILE="$$profiles/handoff_produce-%m-%p.profraw" ../handoff_produce; \
	    export LLVM_PROFILE_FILE="$$profiles/handoff_consume-%m-%p.profraw"; \
	    ../handoff_consume; unlink handoff.bin; ../handoff_consume --retry); \
	  test "$$digest" = "$$($(HANDOFF_SHA))"; \
	  echo "Native selection, recovery and restart passed for 6 cases, guidance SHA-256 $$digest"

check-freestanding: check-native-handoff
	@LLVM_PROFILE_FILE="$(D)/profraw/metric-pixels-%m-%p.profraw" python3 -I -B tests/turn_pixels.py $(D) --metric
	@python3 -I -B tests/portable_run.py --zig "$(ZIG)" --build-only $(PORT)

# Optional isolated Linux execution. No external runtime enters either kit.
.PHONY: run-freestanding
run-freestanding: check-native-handoff
	@test -n "$(ARM_SYSROOT)" || { echo 'Set ARM_SYSROOT to a trusted local Linux armel sysroot.'; exit 1; }
	@$(MAKE) -f "$(firstword $(MAKEFILE_LIST))" D="$(D)/native-oracle" $(HOST_TOOLS) check-turn-clients
	@set -e; temp=$$(mktemp -d $(D)/oracle.XXXXXXXX); \
	  trap 'if test -f "$$temp/reference.bin"; then unlink "$$temp/reference.bin"; fi; rmdir "$$temp"' EXIT; \
	  LLVM_PROFILE_FILE="$(D)/profraw/reference-%m-%p.profraw" python3 -I -B tests/portable_pixels.py $(D)/native-oracle/turn_client "$$temp/reference.bin"; \
	  python3 -I -B tests/portable_run.py --zig "$(ZIG)" --sysroot "$(ARM_SYSROOT)" --pixels "$$temp/reference.bin" $(PORT)
