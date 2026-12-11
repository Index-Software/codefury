#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "1 - Template"
echo "2 - Demo"
read -p "Select an example to build: " choice
choice=${choice:-1}

case $choice in
	1)
		APP="Template"
		;;
	2)
		APP="Demo"
		;;
	*)
		echo "Invalid choice"
		APP="Template"
		;;
esac

echo "Building example: $APP"

BUILD_DIR="$ROOT_DIR/build"
CMAKE_DIR="$BUILD_DIR/cmake"

echo "Cleaning previous build..."
rm -rf "$BUILD_DIR/bin/linux-x86_64" "$BUILD_DIR/obj/linux-x86_64" "$CMAKE_DIR" || true

export BUILD_TYPE=Release
GCMGL_STATS="${GCMGL_STATS:-0}"

mkdir -p "$CMAKE_DIR"

if ! command -v cmake >/dev/null 2>&1; then
	echo "[ERROR] cmake not found"

	exit 1
fi

COMPILER_LAUNCHER=""
if command -v ccache >/dev/null 2>&1; then
	COMPILER_LAUNCHER="ccache"
else
	echo "[WARNING] ccache not found"
fi

LINKER_FLAGS=""
if command -v ld.lld >/dev/null 2>&1; then
	LINKER_FLAGS="-fuse-ld=lld"
else
	echo "[WARNING] lld not found"
fi

cmake -DAPP="$APP" -DGCMGL_STATS="$GCMGL_STATS" -DBUILD_PS3=OFF -DCMAKE_CXX_COMPILER_LAUNCHER="$COMPILER_LAUNCHER" -DCMAKE_EXE_LINKER_FLAGS="$LINKER_FLAGS" -B "$CMAKE_DIR" -S "$ROOT_DIR"

echo "Compiling..."

if ! command -v make >/dev/null 2>&1; then
	echo "[ERROR] make not found"

	exit 1
fi

make -j"$(nproc)" -C "$CMAKE_DIR"

echo "Build completed"