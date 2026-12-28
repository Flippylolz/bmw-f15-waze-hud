# Offline source kit. Use a fresh build directory per compiler and flag set.
D = build
COMMON = -Wall -Wextra -Werror -O1 -pedantic-errors -Isrc -MMD -MP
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
$(TURNS): $(D)/f15_turn.o $(D)/f15_delivery.o $(D)/f15_turn_render.o
$(BACKGROUND): $(D)/f15_background.o $(D)/f15_instruction_reader.o $(D)/f15_pilot.o $(D)/f15_dispatch.o
$(UPDATE): $(D)/f15_update.o
$(TURNS) $(BACKGROUND) $(UPDATE):
	ZERO_AR_DATE=1 $(AR) rcs $@ $^

$(D)/turn_client.o: tests/card_caller.c | $(D)
	$(CC) $(COMMON) -std=c99 -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/turn_client98.o: tests/card_caller.c | $(D)
	$(CXX) $(COMMON) $(CPP98) -x c++ -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/background.o $(D)/instruction_reader.o $(D)/dispatch.o: $(D)/%.o: tests/%.c | $(D)
	$(CC) $(COMMON) -std=c99 -c $< -o $@
$(D)/turn_client $(D)/turn_client98: $(D)/%: $(D)/%.o $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
$(D)/background $(D)/instruction_reader $(D)/dispatch: $(D)/%: $(D)/%.o $(BACKGROUND) $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
check-turn-clients: $(D)/turn_client $(D)/turn_client98
	$(D)/turn_client
	$(D)/turn_client98
$(D)/update: tests/update.c $(UPDATE) | $(D)
	$(CC) $(COMMON) -std=c99 $(LDFLAGS) $^ -o $@
check-update: $(D)/update
	$(D)/update
check-background: check-update $(D)/background $(D)/instruction_reader $(D)/dispatch
	$(D)/background
	$(D)/instruction_reader
	$(D)/dispatch

# Operator selects licensed compilers and archiver. Never run the output.
.PHONY: qnx-link-check
qnx-link-check:
	$(CC) -Isrc -std=c99 -DF15_REQUIRE_QNX -fsyntax-only tests/dispatch_arm.c
	$(CXX) -Isrc $(CPP98) -DF15_REQUIRE_QNX -x c++ -fsyntax-only tests/dispatch_arm.c
	mkdir $(D)-qnx
	$(MAKE) D=$(D)-qnx $(D)-qnx/dispatch $(D)-qnx/update

-include $(wildcard $(D)/*.d)
