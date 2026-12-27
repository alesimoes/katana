#!/bin/sh
# called by build.sh ios-arm64 (device) and ios-sim-arm64 (simulator) on a Mac with Xcode: dist/TARGET/NAME.app
# A device only runs a signed app: CODESIGN_ID="Apple Development: ..." PROFILE=file.mobileprovision ENTITLEMENTS=file.plist
set -eu
die() { echo "ios.sh: $*" >&2; exit 3; }
[ -n "${TRIPLE:-}" ] && [ -n "${OUT:-}" ] || die "run it through: sh build.sh ios-sim-arm64"
if [ "$T" = ios-arm64 ]; then SDK=iphoneos; MIN=-miphoneos-version-min=15.0; else SDK=iphonesimulator; MIN=-mios-simulator-version-min=15.0; fi
xcrun --sdk "$SDK" --show-sdk-path >/dev/null 2>&1 ||
  die "the $SDK SDK is missing: install Xcode (the command line tools are not enough), then sudo xcode-select -s /Applications/Xcode.app"
APP=$OUT/$NAME.app
rm -rf "./dist/${T:?}/${NAME:?}.app"
mkdir -p "$APP"
if [ "$LANG_USED" = c ]; then
  CORE=src/platform.c
else
  if command -v rustup >/dev/null 2>&1; then rustup target list --installed | grep -qx "$TRIPLE" || die "the Rust target is missing: rustup target add $TRIPLE"; fi
  IPHONEOS_DEPLOYMENT_TARGET=15.0 cargo build --release --lib --target "$TRIPLE"
  CORE=target/$TRIPLE/release/libplatform.a
fi
xcrun --sdk "$SDK" clang -arch arm64 "$MIN" -O2 -Wall -fobjc-arc -o "$APP/$NAME" apple/app.m "$CORE" \
  -framework UIKit -framework Foundation
cp apple/Info.plist "$APP/Info.plist"
if [ "$T" = ios-sim-arm64 ]; then
  codesign --force --sign - "$APP"
  echo "built $APP (run: xcrun simctl install booted $APP && xcrun simctl launch booted com.example.@IDENT@)"
elif [ -n "${CODESIGN_ID:-}" ] && [ -n "${PROFILE:-}" ]; then
  cp "$PROFILE" "$APP/embedded.mobileprovision"
  codesign --force --sign "$CODESIGN_ID" ${ENTITLEMENTS:+--entitlements "$ENTITLEMENTS"} "$APP"
  echo "built and signed $APP (install: xcrun devicectl device install app --device ID $APP)"
else
  echo "built $APP, NOT signed: a device refuses it. Set CODESIGN_ID and PROFILE (needs an Apple developer account)"
fi
