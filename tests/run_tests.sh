#!/bin/sh
# Run compiler unit and integration tests as their modules are implemented.
set -eu

./build/test/test_source_failure
./build/test/test_transition_lookup
./build/test/test_regex_subsets
./build/test/test_source_trace
./build/test/test_diagnostics
./build/test/test_verification
./build/test/test_highlight
./build/test/test_visual
./build/test/test_regex
./build/test/test_lexer
./build/test/test_parser
./build/test/test_semantic
./build/test/test_fsm
./build/test/test_run
sh tests/integration/print_ast.sh
