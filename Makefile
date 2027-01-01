.DEFAULT_GOAL := all
CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -g
FSM_DIR ?= ../fsm
FSM_BIN ?= $(FSM_DIR)/fsm
DOT ?= dot
MAX_TRANSITIONS ?= 100

# Validate before using the value in shell commands or a C preprocessor flag.
digits_removed = $(subst 9,,$(subst 8,,$(subst 7,,$(subst 6,,$(subst 5,,$(subst 4,,$(subst 3,,$(subst 2,,$(subst 1,,$(subst 0,, $(1)))))))))))
ifneq ($(words $(MAX_TRANSITIONS)),1)
$(error MAX_TRANSITIONS must be an integer from 1 through 4096)
endif
ifneq ($(strip $(call digits_removed,$(MAX_TRANSITIONS))),)
$(error MAX_TRANSITIONS must be an integer from 1 through 4096)
endif
ifneq ($(shell test $(MAX_TRANSITIONS) -ge 1 2>/dev/null && test $(MAX_TRANSITIONS) -le 4096 2>/dev/null && printf yes),yes)
$(error MAX_TRANSITIONS must be an integer from 1 through 4096)
endif
CONFIG_VALUE := $(shell expr $(MAX_TRANSITIONS) + 0)
CONFIG_CPPFLAGS = -DFSM_MAX_TRANSITIONS=$(CONFIG_VALUE)
CONFIG_STAMP = build/config/limit-$(CONFIG_VALUE)

$(CONFIG_STAMP):
	@mkdir -p build/config
	@rm -f build/config/limit-* $(ALL_BINARIES)
	@touch $@

.PHONY: all clean test test-sanitize debug sanitize check simulator-check diagrams diagram-check

all: fslc

COMPILER_SOURCES = src/source_trace.c src/diagnostics.c src/main.c src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c src/state_store.c src/fsm.c src/run.c src/output.c src/trace.c src/highlight.c src/verification.c
COMPILER_HEADERS = include/source_trace.h include/diagnostics.h include/lexer.h include/parser.h include/ast.h include/semantic.h include/regex.h include/evaluator.h include/state_store.h include/fsm.h include/run.h include/output.h include/trace.h include/highlight.h include/verification.h

fslc: $(COMPILER_SOURCES) $(COMPILER_HEADERS)
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(COMPILER_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

build/debug/fslc: $(COMPILER_SOURCES) $(COMPILER_HEADERS)
	@mkdir -p build/debug
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -g -O0 -Iinclude $(COMPILER_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/fslc: $(COMPILER_SOURCES) $(COMPILER_HEADERS)
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(COMPILER_SOURCES) $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

debug: build/debug/fslc
sanitize: build/sanitize/fslc

build/test/test_regex: src/regex.c src/regex_minimize.c include/regex.h tests/unit/test_regex.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -DFSL_REGEX_MINIMIZE_TESTING -Iinclude src/regex.c src/regex_minimize.c tests/unit/test_regex.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_regex: src/regex.c src/regex_minimize.c include/regex.h tests/unit/test_regex.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -DFSL_REGEX_MINIMIZE_TESTING -Iinclude src/regex.c src/regex_minimize.c tests/unit/test_regex.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_regex_subsets: src/regex.c include/regex.h tests/unit/test_regex_subsets.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -DFSL_REGEX_TESTING -Iinclude tests/unit/test_regex_subsets.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_regex_subsets: src/regex.c include/regex.h tests/unit/test_regex_subsets.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -DFSL_REGEX_TESTING -Iinclude tests/unit/test_regex_subsets.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_lexer: src/lexer.c include/lexer.h tests/unit/test_lexer.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c tests/unit/test_lexer.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_lexer: src/lexer.c include/lexer.h tests/unit/test_lexer.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c tests/unit/test_lexer.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_parser: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tests/unit/test_parser.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c tests/unit/test_parser.c $(LDFLAGS) $(LDLIBS) -o $@

build/test/print_ast: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tools/print_ast.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c tools/print_ast.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_parser: src/lexer.c src/parser.c src/ast.c include/lexer.h include/parser.h include/ast.h tests/unit/test_parser.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c src/parser.c src/ast.c tests/unit/test_parser.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_semantic: src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c include/lexer.h include/parser.h include/ast.h include/semantic.h include/regex.h include/evaluator.h tests/unit/test_semantic.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c tests/unit/test_semantic.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_semantic: src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c include/lexer.h include/parser.h include/ast.h include/semantic.h include/regex.h include/evaluator.h tests/unit/test_semantic.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c tests/unit/test_semantic.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

FSM_SOURCES = src/lexer.c src/parser.c src/ast.c src/semantic.c src/regex.c src/regex_minimize.c src/evaluator.c src/state_store.c src/fsm.c
FSM_HEADERS = include/lexer.h include/parser.h include/ast.h include/semantic.h include/regex.h include/evaluator.h include/state_store.h include/fsm.h

build/test/test_fsm: $(FSM_SOURCES) $(FSM_HEADERS) tests/unit/test_fsm.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) tests/unit/test_fsm.c $(LDFLAGS) $(LDLIBS) -o $@

build/test/test_run: $(FSM_SOURCES) src/run.c src/verification.c $(FSM_HEADERS) include/run.h include/verification.h tests/unit/test_run.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_run.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_run: $(FSM_SOURCES) src/run.c src/verification.c $(FSM_HEADERS) include/run.h include/verification.h tests/unit/test_run.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_run.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/generate_turnstile: $(FSM_SOURCES) $(FSM_HEADERS) tests/integration/generate_turnstile.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) tests/integration/generate_turnstile.c $(LDFLAGS) $(LDLIBS) -o $@

build/test/fslc_fault: $(COMPILER_SOURCES) $(COMPILER_HEADERS) tests/integration/output_fault.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -DFSL_OUTPUT_TESTING -DFSL_STATE_STORE_TESTING -Iinclude $(COMPILER_SOURCES) tests/integration/output_fault.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/fslc_fault: $(COMPILER_SOURCES) $(COMPILER_HEADERS) tests/integration/output_fault.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -DFSL_OUTPUT_TESTING -DFSL_STATE_STORE_TESTING -Iinclude $(COMPILER_SOURCES) tests/integration/output_fault.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/sanitize/test_fsm: $(FSM_SOURCES) $(FSM_HEADERS) tests/unit/test_fsm.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(FSM_SOURCES) tests/unit/test_fsm.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_visual: tests/unit/test_visual.c src/output.c $(COMPILER_HEADERS)
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude tests/unit/test_visual.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_visual: tests/unit/test_visual.c src/output.c $(COMPILER_HEADERS)
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude tests/unit/test_visual.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_highlight: src/highlight.c include/highlight.h tests/unit/test_highlight.c $(FSM_HEADERS) include/run.h
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/highlight.c tests/unit/test_highlight.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_highlight: src/highlight.c include/highlight.h tests/unit/test_highlight.c $(FSM_HEADERS) include/run.h
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/highlight.c tests/unit/test_highlight.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_verification: $(FSM_SOURCES) src/verification.c $(FSM_HEADERS) include/verification.h tests/unit/test_verification.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -DFSL_STATE_STORE_TESTING -Iinclude $(FSM_SOURCES) src/verification.c tests/unit/test_verification.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_verification: $(FSM_SOURCES) src/verification.c $(FSM_HEADERS) include/verification.h tests/unit/test_verification.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -DFSL_STATE_STORE_TESTING -Iinclude $(FSM_SOURCES) src/verification.c tests/unit/test_verification.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_diagnostics: src/diagnostics.c include/diagnostics.h tests/unit/test_diagnostics.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude src/diagnostics.c tests/unit/test_diagnostics.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_diagnostics: src/diagnostics.c include/diagnostics.h tests/unit/test_diagnostics.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/diagnostics.c tests/unit/test_diagnostics.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

build/test/test_transition_lookup: $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_transition_lookup.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_transition_lookup.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_transition_lookup: $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_transition_lookup.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(FSM_SOURCES) src/run.c src/verification.c tests/unit/test_transition_lookup.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

MAIN_TEST_SOURCES = $(filter-out src/main.c,$(COMPILER_SOURCES))

build/test/test_source_failure: tests/unit/test_source_failure.c $(COMPILER_SOURCES)
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(MAIN_TEST_SOURCES) tests/unit/test_source_failure.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_source_failure: tests/unit/test_source_failure.c $(COMPILER_SOURCES)
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(MAIN_TEST_SOURCES) tests/unit/test_source_failure.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

SOURCE_TRACE_TEST_SOURCES = $(FSM_SOURCES) src/source_trace.c src/output.c

build/test/test_source_trace: $(SOURCE_TRACE_TEST_SOURCES) $(COMPILER_HEADERS) tests/unit/test_source_trace.c
	@mkdir -p build/test
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -Iinclude $(SOURCE_TRACE_TEST_SOURCES) tests/unit/test_source_trace.c $(LDFLAGS) $(LDLIBS) -o $@

build/sanitize/test_source_trace: $(SOURCE_TRACE_TEST_SOURCES) $(COMPILER_HEADERS) tests/unit/test_source_trace.c
	@mkdir -p build/sanitize
	$(CC) $(CPPFLAGS) $(CONFIG_CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(SOURCE_TRACE_TEST_SOURCES) tests/unit/test_source_trace.c $(LDFLAGS) -fsanitize=address,undefined $(LDLIBS) -o $@

# All binaries share the same header dependencies, including indirect includes.
ALL_BINARIES = fslc build/debug/fslc build/sanitize/fslc build/test/test_source_failure build/sanitize/test_source_failure \
    build/test/test_regex build/sanitize/test_regex build/test/test_regex_subsets build/sanitize/test_regex_subsets \
    build/test/test_lexer build/sanitize/test_lexer \
    build/test/test_parser build/sanitize/test_parser build/test/print_ast \
    build/test/test_semantic build/sanitize/test_semantic \
    build/test/test_fsm build/sanitize/test_fsm build/test/test_transition_lookup build/sanitize/test_transition_lookup \
    build/test/test_run build/sanitize/test_run build/test/generate_turnstile \
    build/test/fslc_fault build/sanitize/fslc_fault \
    build/test/test_visual build/sanitize/test_visual \
    build/test/test_highlight build/sanitize/test_highlight \
    build/test/test_verification build/sanitize/test_verification \
    build/test/test_diagnostics build/sanitize/test_diagnostics \
    build/test/test_source_trace build/sanitize/test_source_trace

# Make 3.81 has one-second timestamp precision. On a configuration change,
# force requested targets and invalidate other generated binaries as well.
ifeq ($(wildcard $(CONFIG_STAMP)),)
.PHONY: $(ALL_BINARIES)
endif
$(ALL_BINARIES): $(COMPILER_HEADERS) $(CONFIG_STAMP)

test: build/test/test_source_failure build/test/test_transition_lookup build/test/test_regex_subsets build/test/test_source_trace build/test/test_diagnostics build/test/test_verification build/test/test_highlight build/test/test_visual build/test/test_regex build/test/test_lexer build/test/test_parser build/test/test_semantic build/test/test_fsm build/test/test_run build/test/print_ast
	@sh tests/run_tests.sh

test-sanitize: build/sanitize/test_source_failure build/sanitize/test_transition_lookup build/sanitize/test_regex_subsets build/sanitize/test_source_trace build/sanitize/test_diagnostics build/sanitize/test_verification build/sanitize/test_highlight build/sanitize/test_visual build/sanitize/test_regex build/sanitize/test_lexer build/sanitize/test_parser build/sanitize/test_semantic build/sanitize/test_fsm build/sanitize/test_run
	@./build/sanitize/test_source_failure
	@./build/sanitize/test_transition_lookup
	@./build/sanitize/test_regex_subsets
	@./build/sanitize/test_source_trace
	@./build/sanitize/test_diagnostics
	@./build/sanitize/test_verification
	@./build/sanitize/test_highlight
	@./build/sanitize/test_visual
	@./build/sanitize/test_regex
	@./build/sanitize/test_lexer
	@./build/sanitize/test_parser
	@./build/sanitize/test_semantic
	@./build/sanitize/test_fsm
	@./build/sanitize/test_run

simulator-check: fslc build/test/generate_turnstile build/test/fslc_fault
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/simulator.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/generated_fsm.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/compiler.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/minimization.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/examples.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/pretty.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/legend.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/enums.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/trace.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/highlight.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/verification.sh
	@sh tests/integration/diagnostics.sh
	@FSM_DIR="$(FSM_DIR)" FSM_BIN="$(FSM_BIN)" sh tests/integration/source_trace.sh
	@FSM_BIN="$(FSM_BIN)" sh tests/integration/transition_lookup.sh

check: test simulator-check

diagrams: fslc
	@DOT="$(DOT)" FSLC_BIN="./fslc" sh tools/generate_diagrams.sh

diagram-check:
	@DOT="$(DOT)" sh tests/integration/diagrams.sh

clean:
	rm -rf build fslc fslc.dSYM
