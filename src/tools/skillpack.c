/* ---------- skills embutidas no formato "ability" (docs/extending.md, secao 2) ----------
 * O passo a passo para compilar C e Rust para cada sistema. Carregadas pela ferramenta Skill como as da pasta .katana/skills (uma skill do
 * usuario com o mesmo nome ganha); os passos viram a lista de tarefas. Limites do formato: 12 passos, 199 bytes por passo e por conferencia,
 * 299 em done/report/fail. O que muda de maquina para maquina (o que esta instalado) vem da ferramenta Targets (targets.c). */
static const struct { const char *name, *md; } SK_BUILD[] = {
    {"build-linux",
     "---\nname: build-linux\nwhen: Compile a C or Rust program for Linux, x86_64 or arm64\n---\nsteps:\n"
     "1. Call Targets with action=show and target=linux => the wanted target says ready\n"
     "2. If there is no project yet, call Targets with action=new, lang and path => the files are listed\n"
     "3. Run the tests on this machine: make test, or cargo test => exit code 0\n"
     "4. Build it: sh build.sh linux-x86_64 or sh build.sh linux-arm64 => dist/TARGET/ has the program\n"
     "5. Check the file with Targets action=inspect => it says Linux and the right processor\n"
     "6. Run it: sh build.sh TARGET run (arm64 on another processor needs qemu-user) => the expected output\n"
     "7. To run on older systems, build on the oldest one you support, or Rust with target x86_64-unknown-linux-musl => ldd shows no newer GLIBC than the target has\n"
     "done: the program is in dist/TARGET/ and was run, or you said why it could not run here\n"
     "report: the path of the program, its processor, and whether it was run or only compiled\n"
     "fail: read the FIRST error; a library that is missing must exist for the target processor, not only for this machine\n"},
    {"build-windows",
     "---\nname: build-windows\nwhen: Compile a C or Rust program for Windows (.exe) from Linux or a Mac\n---\nsteps:\n"
     "1. Call Targets with action=show and target=windows => windows-x86_64 says ready; if not, tell the user the install command it shows and stop\n"
     "2. If there is no project yet, call Targets with action=new, lang and path => the files are listed\n"
     "3. Put what is only for Linux (unistd.h, fork, mmap, sockets) under #ifndef _WIN32 with a Windows version, or cfg(windows) in Rust => no POSIX header outside a guard\n"
     "4. Rust only: rustup target add x86_64-pc-windows-gnu => the target is in rustup target list --installed\n"
     "5. Build it: sh build.sh windows-x86_64 => dist/windows-x86_64/ has the .exe\n"
     "6. Check the file with Targets action=inspect => it says PE, Windows x86_64\n"
     "7. Run it: sh build.sh windows-x86_64 run needs wine; without wine ask the user to run it on Windows => the expected output\n"
     "done: the .exe exists, is PE x86_64, and was run or the user knows it was not\n"
     "report: the path of the .exe, that it is not signed (Windows may warn), and whether it was run\n"
     "fail: undefined reference to WSA or socket needs -lws2_32 at the end of the link command; a missing .dll at run time means link with -static\n"},
    {"build-macos",
     "---\nname: build-macos\nwhen: Compile a C or Rust program for macOS\n---\nsteps:\n"
     "1. Call Targets with action=show and target=macos => ready only on a Mac; otherwise go on with step 3 or 4\n"
     "2. On a Mac: sh build.sh macos-arm64 and sh build.sh macos-x86_64 => dist/ has both; lipo -create joins them in one file\n"
     "3. Not on a Mac, but the user has one with ssh access: MAC_HOST=user@mac sh build.sh macos-arm64 => dist/macos-arm64/ came back (the project was copied to that Mac)\n"
     "4. No Mac at all: Targets action=ci writes a workflow for a hosted Mac; the user must push it => .github/workflows/build.yml exists\n"
     "5. Check the file with Targets action=inspect => it says Mach-O, macOS and the right processor\n"
     "6. To give it to other people it must be signed and notarized with an Apple developer account => the user knows this\n"
     "done: a Mach-O program exists, or the workflow is written and the user knows it still has to run\n"
     "report: where it was built (this Mac, the ssh Mac, or a workflow still to be pushed) and what was not tested\n"
     "fail: never say it was compiled for macOS without a Mach-O file; say that a Mac is needed and offer steps 3 and 4\n"},
    {"build-android",
     "---\nname: build-android\nwhen: Compile C or Rust for Android: a program, a .so library or an APK\n---\nsteps:\n"
     "1. Call Targets with action=show and target=android => the NDK is found and android-arm64 says ready\n"
     "2. If there is no project yet, call Targets with action=new, lang and path => the files are listed\n"
     "3. Rust only: rustup target add aarch64-linux-android => the target is in rustup target list --installed\n"
     "4. Build the command-line program first: sh build.sh android-arm64 => dist/android-arm64/ has it\n"
     "5. Build the app: sh build.sh android-apk (NDK, build-tools and a JDK, no Gradle) => dist/android-apk/ has a signed .apk\n"
     "6. Check both files with Targets action=inspect => Android arm64, and an APK with native code for arm64-v8a\n"
     "7. With a device in adb devices: adb install -r the .apk, open it, then adb logcat -d -s NAME => the hello line is in the log\n"
     "done: the .apk exists and was installed, or the user knows no device was connected\n"
     "report: the path of the .apk, the minimum Android (API 24, Android 7.0), that it has a debug key, and whether it ran on a device\n"
     "fail: there is no -lpthread or -lrt on Android (they are in libc); a store release needs the user's own signing key\n"},
    {"build-ios",
     "---\nname: build-ios\nwhen: Compile a C or Rust app for iPhone or the iOS simulator\n---\nsteps:\n"
     "1. Call Targets with action=show and target=ios => ready only on a Mac with the full Xcode; otherwise go to step 5\n"
     "2. If there is no project yet, call Targets with action=new, lang and path => apple/app.m and apple/Info.plist are there\n"
     "3. Rust only: rustup target add aarch64-apple-ios aarch64-apple-ios-sim => both are in rustup target list --installed\n"
     "4. Simulator first: sh build.sh ios-sim-arm64, then the two xcrun simctl commands it prints => the app opens in the simulator\n"
     "5. Not on a Mac: MAC_HOST=user@mac sh build.sh ios-sim-arm64 by ssh, or Targets action=ci for a hosted Mac => a .app came back, or the workflow is written\n"
     "6. Real iPhone: sh build.sh ios-arm64 with CODESIGN_ID and PROFILE of the user's Apple developer account => codesign --verify accepts the .app\n"
     "done: the .app exists and ran in the simulator, or the user knows exactly what is missing (Mac, Xcode, account)\n"
     "report: simulator or device, signed or not, and what was not tested\n"
     "fail: never say it was compiled for iOS without the .app; there is no way to build it on Linux or Windows alone\n"},
};
#define SK_NBUILD ((int)(sizeof SK_BUILD / sizeof SK_BUILD[0]))
static const char *sk_pack(const char *name) { for (int i = 0; i < SK_NBUILD; i++) if (!strcmp(SK_BUILD[i].name, name)) return SK_BUILD[i].md; return NULL; }
