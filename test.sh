#!/usr/bin/env sh
# Host-side test (Linux x86-64): maps the game executable at its image base, runs the real
# patch code from src/, then executes every generated stub and checks the scaled result.
# usage: ./test.sh path/to/game.exe [multiplier] [turbo max factor]
set -e
cd "$(dirname "$0")"
mkdir -p build
clang -O1 -w -o build/harness test/harness.c
./build/harness "$1" "${2:-2.5}" 0 "${3:-16}"
