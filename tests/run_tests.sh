#!/bin/sh
# Run compiler unit and integration tests as their modules are implemented.
set -eu

./build/test/test_lexer
./build/test/test_parser
sh tests/integration/print_ast.sh
