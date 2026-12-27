#!/bin/sh
# usage: sh build.sh [TARGET] [run]
# TARGET: native (default), linux-x86_64, linux-arm64, windows-x86_64, windows-arm64, macos-arm64, macos-x86_64,
#         android-arm64, android-armv7, android-x86_64, android-apk, ios-arm64, ios-sim-arm64
# The result goes to dist/TARGET/. "run" starts it here when that is possible (qemu, wine, adb).
# macOS and iOS need a Mac with Xcode. With MAC_HOST=user@mac this script copies the folder there by ssh and builds on it.
set -eu
cd "$(dirname "$0")"
NAME=@NAME@
LANG_USED=@LANG@
API=${ANDROID_API:-24}
T=${1:-native}
HOST=$(uname -s)

die() { echo "build.sh: $*" >&2; exit 3; }
have() { command -v "$1" >/dev/null 2>&1; }
pick() { for c in "$@"; do if have "$c"; then echo "$c"; return 0; fi; done; return 1; }

if [ "$T" = native ]; then
  case "$(uname -m)" in x86_64|amd64) A=x86_64;; aarch64|arm64) A=arm64;; *) die "unknown processor $(uname -m)";; esac
  case "$HOST" in
    Linux) T=linux-$A;; Darwin) T=macos-$A;; MINGW*|MSYS*|CYGWIN*) T=windows-$A;; *) die "unknown system $HOST";;
  esac
fi
case "$T" in */*|.*) die "unknown target $T";; esac
OUT=dist/$T

# Apple targets away from a Mac: build on the Mac named in MAC_HOST, bring dist/TARGET back
case "$T" in macos-*|ios-*)
  if [ "$HOST" != Darwin ]; then
    [ -n "${MAC_HOST:-}" ] || die "$T needs a Mac with Xcode. Run this script on one, or set MAC_HOST=user@mac to build there by ssh"
    have ssh || die "MAC_HOST is set but ssh is not installed"
    rm -rf "./dist/${T:?}"
    R="katana-build/$NAME"
    tar -cf - --exclude ./dist --exclude ./target --exclude ./.git . |
      ssh "$MAC_HOST" "mkdir -p $R && cd $R && tar -xf - && PATH=\"\$HOME/.cargo/bin:\$PATH\" sh build.sh $T >&2 && tar -cf - $OUT" | tar -xf - || true
    [ -d "$OUT" ] || die "the build on $MAC_HOST failed (see the messages above)"
    echo "built on $MAC_HOST: $OUT"; exit 0
  fi;;
esac

# the newest Android NDK of this machine
ndk_bin() {
  N=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}
  if [ -z "$N" ]; then
    for s in "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}" "$HOME/Android/Sdk" "$HOME/Library/Android/sdk"; do
      [ -n "$s" ] && [ -d "$s/ndk" ] || continue
      N=$s/ndk/$(ls "$s/ndk" | sort -t. -k1,1n -k2,2n -k3,3n | tail -1); break
    done
  fi
  for b in "$N"/toolchains/llvm/prebuilt/*/bin; do [ -d "$b" ] && { echo "$b"; return 0; }; done
  return 1
}

EXE=; RUN=; ZIG=; TRIPLE=; XCFLAGS=; XLDFLAGS=; CC_T=
case "$T" in
  linux-x86_64)
    TRIPLE=x86_64-unknown-linux-gnu; ZIG=x86_64-linux-gnu
    if [ "$HOST" = Linux ] && [ "$(uname -m)" = x86_64 ]; then CC_T=$(pick cc gcc clang) || true; else CC_T=$(pick x86_64-linux-gnu-gcc) || true; fi;;
  linux-arm64)
    TRIPLE=aarch64-unknown-linux-gnu; ZIG=aarch64-linux-gnu
    if [ "$HOST" = Linux ] && [ "$(uname -m)" = aarch64 ]; then CC_T=$(pick cc gcc clang) || true
    else CC_T=$(pick aarch64-linux-gnu-gcc) || true; RUN="qemu-aarch64 -L /usr/aarch64-linux-gnu"; fi;;
  windows-x86_64)
    TRIPLE=x86_64-pc-windows-gnu; ZIG=x86_64-windows-gnu; EXE=.exe; XLDFLAGS=-static
    CC_T=$(pick x86_64-w64-mingw32-gcc x86_64-w64-mingw32-clang) || true
    case "$HOST" in MINGW*|MSYS*|CYGWIN*) [ -n "$CC_T" ] || CC_T=$(pick gcc clang) || true;; *) RUN=wine;; esac;;
  windows-arm64)
    TRIPLE=aarch64-pc-windows-gnullvm; ZIG=aarch64-windows-gnu; EXE=.exe; XLDFLAGS=-static
    CC_T=$(pick aarch64-w64-mingw32-clang aarch64-w64-mingw32-gcc) || true;;
  macos-arm64)  TRIPLE=aarch64-apple-darwin; CC_T="xcrun --sdk macosx clang"; XCFLAGS="-arch arm64 -mmacosx-version-min=11.0"; XLDFLAGS=$XCFLAGS;;
  macos-x86_64) TRIPLE=x86_64-apple-darwin;  CC_T="xcrun --sdk macosx clang"; XCFLAGS="-arch x86_64 -mmacosx-version-min=11.0"; XLDFLAGS=$XCFLAGS;;
  android-arm64|android-apk) TRIPLE=aarch64-linux-android;   PRE=aarch64-linux-android;;
  android-armv7)             TRIPLE=armv7-linux-androideabi; PRE=armv7a-linux-androideabi;;
  android-x86_64)            TRIPLE=x86_64-linux-android;    PRE=x86_64-linux-android;;
  ios-arm64)     TRIPLE=aarch64-apple-ios;;
  ios-sim-arm64) TRIPLE=aarch64-apple-ios-sim;;
  *) die "unknown target $T (see the top of this file)";;
esac
case "$T" in android-*)
  B=$(ndk_bin) || die "$T needs the Android NDK: install it with sdkmanager 'ndk;27.2.12479018' or Android Studio, or set ANDROID_NDK_HOME"
  CC_T=$B/$PRE$API-clang
  [ -x "$CC_T" ] || die "$CC_T does not exist: choose another ANDROID_API"
  XLDFLAGS="-Wl,-z,max-page-size=16384";;      # 16 KB pages of new devices
esac
export NAME LANG_USED TRIPLE CC_T API T OUT

case "$T" in
  android-apk) mkdir -p "$OUT"; sh android/apk.sh; exit $?;;
  ios-*) mkdir -p "$OUT"; sh apple/ios.sh; exit $?;;
esac

if [ "$LANG_USED" = c ]; then
  if [ -z "$CC_T" ] && have zig && [ -n "$ZIG" ]; then CC_T="zig cc -target $ZIG"; fi
  [ -n "$CC_T" ] || die "no C compiler for $T on this machine (katana targets show $T)"
  make CC="$CC_T" EXE="$EXE" OUT="$OUT" XCFLAGS="$XCFLAGS" XLDFLAGS="$XLDFLAGS"
else
  have cargo || die "cargo is not installed: https://rustup.rs"
  if have rustup; then rustup target list --installed | grep -qx "$TRIPLE" || die "the Rust target is missing: rustup target add $TRIPLE"; fi
  # the linker of another system must be its own C compiler, not the cc of this machine
  V=$(echo "$TRIPLE" | tr 'a-z-' 'A-Z_')
  case "$T" in
    macos-*) ;;
    *) [ -n "$CC_T" ] || die "no linker (C compiler) for $T on this machine (katana targets show $T)"
       export "CARGO_TARGET_${V}_LINKER=$CC_T";;
  esac
  cargo build --release --target "$TRIPLE"
  mkdir -p "$OUT"
  cp "target/$TRIPLE/release/$NAME$EXE" "$OUT/$NAME$EXE"
fi
echo "built $OUT/$NAME$EXE"

if [ "${2:-}" = run ]; then
  case "$T" in
    android-*) have adb || die "adb is not installed"
      adb push "$OUT/$NAME" "/data/local/tmp/$NAME" >/dev/null && adb shell "chmod 755 /data/local/tmp/$NAME && /data/local/tmp/$NAME";;
    *) if [ -n "$RUN" ]; then have "${RUN%% *}" || die "${RUN%% *} is needed to run $T here"; fi
       $RUN "./$OUT/$NAME$EXE";;
  esac
fi
