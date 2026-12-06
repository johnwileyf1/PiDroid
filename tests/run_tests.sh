#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 John Wiley (K5GDE)
#
# Build and run the PiDroid unit tests. Independent of build.sh and of the
# main build/ directory. Exit status is non-zero if any test fails.
#   tests/run_tests.sh
set -eo pipefail

TESTS_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$TESTS_DIR/_build"

echo "==> Configuring tests..."
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
cmake "$TESTS_DIR" -DCMAKE_BUILD_TYPE=Release > cmake_output.txt 2>&1 || { cat cmake_output.txt; exit 1; }

echo "==> Building tests..."
make -j"$(nproc 2>/dev/null || echo 4)" 2>&1 | tail -n 20

echo "==> Running tests..."
ctest --output-on-failure
