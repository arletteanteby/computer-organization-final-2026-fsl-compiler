CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -g
FSM_DIR ?= ../fsm
FSM_BIN ?= $(FSM_DIR)/fsm

.PHONY: all clean test test-sanitize debug sanitize check simulator-check

# The compiler will be added in later milestones. Do not create a dummy binary.
all debug sanitize:
	@printf '%s\n' 'No compiler sources yet; the compiler build is not available.'
	@exit 1

build/test/test_lexer: src/lexer.c include/lexer.h tests/unit/test_lexer.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c tests/unit/test_lexer.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_lexer: src/lexer.c include/lexer.h tests/unit/test_lexer.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c tests/unit/test_lexer.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

test: build/test/test_lexer
	@sh tests/run_tests.sh

test-sanitize: build/sanitize/test_lexer
	@./build/sanitize/test_lexer

simulator-check:
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/simulator.sh

check: test simulator-check

clean:
	rm -rf build
