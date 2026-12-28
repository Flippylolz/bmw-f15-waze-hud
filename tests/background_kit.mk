# Offline source kit. Use a fresh build directory per compiler and flag set.
D = build
COMMON = -Wall -Wextra -Werror -O1 -pedantic-errors -Isrc -MMD -MP
CPP98 = -std=c++98 -fno-exceptions -fno-rtti -ffp-contract=off
TURNS = $(D)/libf15_turns.a
BACKGROUND = $(D)/libf15_background.a

.PHONY: all turn-lib background-lib check-turn-clients check-background
all: check-turn-clients check-background
turn-lib: $(TURNS)
background-lib: $(BACKGROUND) $(TURNS)
$(D):
	mkdir -p $@
$(D)/%.o: src/%.c | $(D)
	$(CC) $(COMMON) -std=c99 -c $< -o $@
$(D)/%.o: src/%.cpp | $(D)
	$(CXX) $(COMMON) $(CPP98) -c $< -o $@
$(TURNS): $(D)/f15_turn.o $(D)/f15_delivery.o $(D)/f15_turn_render.o
$(BACKGROUND): $(D)/f15_background.o $(D)/f15_instruction_reader.o $(D)/f15_pilot.o
$(TURNS) $(BACKGROUND):
	ZERO_AR_DATE=1 $(AR) rcs $@ $^

$(D)/turn_client.o: tests/card_caller.c | $(D)
	$(CC) $(COMMON) -std=c99 -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/turn_client98.o: tests/card_caller.c | $(D)
	$(CXX) $(COMMON) $(CPP98) -x c++ -DF15_EXPLICIT_ONLY -c $< -o $@
$(D)/background.o $(D)/instruction_reader.o: $(D)/%.o: tests/%.c | $(D)
	$(CC) $(COMMON) -std=c99 -c $< -o $@
$(D)/turn_client $(D)/turn_client98: $(D)/%: $(D)/%.o $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
$(D)/background $(D)/instruction_reader: $(D)/%: $(D)/%.o $(BACKGROUND) $(TURNS)
	$(CC) $(LDFLAGS) $^ -lm -o $@
check-turn-clients: $(D)/turn_client $(D)/turn_client98
	$(D)/turn_client
	$(D)/turn_client98
check-background: $(D)/background $(D)/instruction_reader
	$(D)/background
	$(D)/instruction_reader

-include $(wildcard $(D)/*.d)
