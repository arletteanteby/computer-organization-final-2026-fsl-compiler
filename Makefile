CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -g
FSM_DIR ?= ../fsm
FSM_BIN ?= $(FSM_DIR)/fsm

.PHONY: all clean test debug sanitize check simulator-check

# The compiler will be added in later milestones. Do not create a dummy binary.
all debug sanitize:
	@printf '%s\n' 'No compiler sources yet; the compiler build is not available.'
	@exit 1

test:
	@sh tests/run_tests.sh

simulator-check:
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/simulator.sh

check: test simulator-check

clean:
	rm -rf build
