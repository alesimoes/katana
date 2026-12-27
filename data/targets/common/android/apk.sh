#!/bin/sh
# called by build.sh android-apk: an APK without Gradle (NDK, build-tools, one platform and a JDK)
set -eu
die() { echo "apk.sh: $*" >&2; exit 3; }
[ -n "${CC_T:-}" ] && [ -n "${OUT:-}" ] || die "run it through: sh build.sh android-apk"
SDK=
for s in "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}" "$HOME/Android/Sdk" "$HOME/Library/Android/sdk"; do
  if [ -n "$s" ] && [ -d "$s/build-tools" ]; then SDK=$s; break; fi
done
[ -n "$SDK" ] || die "no Android build-tools: sdkmanager 'build-tools;35.0.0' 'platforms;android-35'"
BT=$SDK/build-tools/$(ls "$SDK/build-tools" | sort -t. -k1,1n -k2,2n | tail -1)
PL=$(ls "$SDK/platforms" 2>/dev/null | sed -n 's/^android-\([0-9][0-9]*\)$/\1/p' | sort -n | tail -1)
[ -n "$PL" ] || die "no Android platform: sdkmanager 'platforms;android-35'"
command -v keytool >/dev/null 2>&1 || die "keytool not found: install a JDK (17 or newer)"

S=./dist/android-apk/stage
rm -rf ./dist/android-apk/stage
mkdir -p "$S/lib/arm64-v8a"
if [ "$LANG_USED" = c ]; then
  CORE=src/platform.c
else
  V=$(echo "$TRIPLE" | tr 'a-z-' 'A-Z_')
  export "CARGO_TARGET_${V}_LINKER=$CC_T"
  cargo build --release --lib --target "$TRIPLE"
  CORE=target/$TRIPLE/release/libplatform.a
fi
"$CC_T" -shared -fPIC -O2 -Wall -Wextra -Wl,-z,max-page-size=16384 -o "$S/lib/arm64-v8a/libapp.so" \
  android/app.c "$CORE" -landroid -llog -ldl -lm
"$BT/aapt2" link -o "$S/base.apk" -I "$SDK/platforms/android-$PL/android.jar" --manifest android/AndroidManifest.xml \
  --min-sdk-version "$API" --target-sdk-version "$PL"
(cd "$S" && "$BT/aapt" add base.apk lib/arm64-v8a/libapp.so >/dev/null)
"$BT/zipalign" -f 4 "$S/base.apk" "$S/aligned.apk"
# debug key: good to install and test; a store release needs your own key
KEY=$HOME/.android/debug.keystore
if [ ! -f "$KEY" ]; then
  KEY=dist/debug.keystore
  [ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass android -keypass android -alias androiddebugkey \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" 2>/dev/null
fi
"$BT/apksigner" sign --ks "$KEY" --ks-pass pass:android --key-pass pass:android --ks-key-alias androiddebugkey \
  --v4-signing-enabled false --out "$OUT/$NAME.apk" "$S/aligned.apk"
"$BT/apksigner" verify "$OUT/$NAME.apk"
rm -rf ./dist/android-apk/stage
echo "built $OUT/$NAME.apk (install: adb install -r $OUT/$NAME.apk)"
