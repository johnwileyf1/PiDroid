#!/bin/bash
set -e

# -----------------------------------------
# PiDroid CMake build script
#
#   ./build.sh            optimised (Release) build, the default
#   ./build.sh Debug      unoptimised build for debugging
#
# Qt5 is taken from the system install. To use a Qt5 kept elsewhere:
#   PIDROID_QT_PREFIX=/path/to/qt5 ./build.sh
# -----------------------------------------

PROJECT_ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/build"
BUILD_TYPE="${1:-Release}"

echo "==> Cleaning old build directory..."
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo "==> Running CMake ($BUILD_TYPE)..."
CMAKE_ARGS=(-DCMAKE_BUILD_TYPE="$BUILD_TYPE")
if [ -n "${PIDROID_QT_PREFIX:-}" ]; then
    CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$PIDROID_QT_PREFIX")
fi
cmake "$PROJECT_ROOT" "${CMAKE_ARGS[@]}"

echo "==> Building with make..."
if command -v nproc >/dev/null 2>&1; then
    JOBS=$(nproc)
else
    JOBS=4
fi

make -j"$JOBS"

echo "==> Build complete ($BUILD_TYPE)."
