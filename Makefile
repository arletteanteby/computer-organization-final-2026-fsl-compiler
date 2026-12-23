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

build/test/test_parser: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tests/unit/test_parser.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c tests/unit/test_parser.c $(LDFLAGS) $(LDLIBS) -o $@

build/test/print_ast: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tools/print_ast.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c tools/print_ast.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_parser: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tests/unit/test_parser.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c src/parser.c src/ast.c tests/unit/test_parser.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_semantic: src/lexer.c src/parser.c src/ast.c src/semantic.c src/evaluator.c include/lexer.h include/parser.h include/ast.h include/semantic.h include/evaluator.h tests/unit/test_semantic.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c src/semantic.c src/evaluator.c tests/unit/test_semantic.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_semantic: src/lexer.c src/parser.c src/ast.c src/semantic.c src/evaluator.c include/lexer.h include/parser.h include/ast.h include/semantic.h include/evaluator.h tests/unit/test_semantic.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c src/parser.c src/ast.c src/semantic.c src/evaluator.c tests/unit/test_semantic.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

FSM_SOURCES = src/lexer.c src/parser.c src/ast.c src/semantic.c src/evaluator.c src/state_store.c src/fsm.c
FSM_HEADERS = include/lexer.h include/parser.h include/ast.h include/semantic.h include/evaluator.h include/state_store.h include/fsm.h

build/test/test_fsm: $(FSM_SOURCES) $(FSM_HEADERS) tests/unit/test_fsm.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) tests/unit/test_fsm.c $(LDFLAGS) $(LDLIBS) -o $@

build/test/generate_turnstile: $(FSM_SOURCES) $(FSM_HEADERS) tests/integration/generate_turnstile.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) tests/integration/generate_turnstile.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_fsm: $(FSM_SOURCES) $(FSM_HEADERS) tests/unit/test_fsm.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(FSM_SOURCES) tests/unit/test_fsm.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

test: build/test/test_lexer build/test/test_parser build/test/test_semantic build/test/test_fsm build/test/print_ast
	@sh tests/run_tests.sh

test-sanitize: build/sanitize/test_lexer build/sanitize/test_parser build/sanitize/test_semantic build/sanitize/test_fsm
	@./build/sanitize/test_lexer
	@./build/sanitize/test_parser
	@./build/sanitize/test_semantic
	@./build/sanitize/test_fsm

simulator-check: build/test/generate_turnstile
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/simulator.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/generated_fsm.sh

check: test simulator-check

clean:
	rm -rf build
