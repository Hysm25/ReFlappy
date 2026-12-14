#!/usr/bin/env bash
# Prepares the Android project: packages the shared assets/ directory into the
# APK and fetches the official SDL3 source (native library + Java shim).
set -euo pipefail

SDL_VERSION="${SDL_VERSION:-release-3.4.22}"
SDL_SHA256="${SDL_SHA256:-}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_DIR="$ROOT_DIR/android"

# Same assets the Linux build uses; placed under assets/assets so the runtime
# default path "assets/..." resolves through Android's asset manager.
rm -rf "$ANDROID_DIR/app/src/main/assets/assets"
mkdir -p "$ANDROID_DIR/app/src/main/assets"
cp -R "$ROOT_DIR/assets" "$ANDROID_DIR/app/src/main/assets/assets"

if [ ! -f "$ANDROID_DIR/app/jni/SDL/CMakeLists.txt" ]; then
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT
    url="https://github.com/libsdl-org/SDL/archive/refs/tags/${SDL_VERSION}.tar.gz"
    curl -fsSL "$url" -o "$tmp/sdl.tar.gz"
    if [ -n "$SDL_SHA256" ]; then
        echo "${SDL_SHA256}  $tmp/sdl.tar.gz" | sha256sum -c -
    fi
    tar -xzf "$tmp/sdl.tar.gz" -C "$tmp"
    rm -rf "$ANDROID_DIR/app/jni/SDL"
    mv "$tmp/SDL-${SDL_VERSION}" "$ANDROID_DIR/app/jni/SDL"
fi

echo "Android project ready (SDL ${SDL_VERSION})."
