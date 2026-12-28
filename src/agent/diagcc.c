/* ---------- dicas para erros de compilacao e de ligacao (C e Rust) ----------
 * Chamada por cmd_hint (diagnose.c) quando um comando falhou. Olha so o PRIMEIRO erro reconhecido na saida: os seguintes costumam ser
 * consequencia. As mensagens dos compiladores que as dicas conhecem: gcc, clang, ld, lld, o ligador da Apple, rustc e cargo, em ingles. */
#ifndef _WIN32
/* o nome citado depois de p, entre as aspas que os compiladores usam: ' ` " ou as tipograficas do gcc em UTF-8 */
static void dcc_name(const char *p, char *w, size_t cap) {
    w[0] = 0;
    const char *const eol = p + strcspn(p, "\n");
    while (p < eol && *p != '\'' && *p != '`' && *p != '"' && strncmp(p, "\xE2\x80\x98", 3)) p++;
    if (p >= eol) return;
    p += *p == '\xE2' ? 3 : 1;
    size_t n = 0;
    while (p < eol && *p != '\'' && *p != '`' && *p != '"' && strncmp(p, "\xE2\x80\x99", 3) && n + 1 < cap) w[n++] = *p++;
    w[n] = 0;
}
static int dcc_pre(const char *s, const char *const *list) { for (int i = 0; list[i]; i++) if (!strncmp(s, list[i], strlen(list[i]))) return 1; return 0; }
static int dcc_in(const char *s, const char *const *list) { for (int i = 0; list[i]; i++) if (!strcmp(s, list[i])) return 1; return 0; }
#define DCC(...) do { snprintf(out, cap, __VA_ARGS__); return 1; } while (0)

/* o comando compila para outro sistema? (nome do compilador ou alvo na linha ou na saida) */
static const char *dcc_cross(const char *body, const char *cmd) {
    static const char *const m[][2] = { {"mingw32", "Windows"}, {"windows-gnu", "Windows"}, {"windows-x86_64", "Windows"}, {"linux-android", "Android"}, {"android-a", "Android"},
        {"aarch64-linux-gnu", "Linux arm64"}, {"linux-arm64", "Linux arm64"}, {NULL, NULL} };
    for (int i = 0; m[i][0]; i++) if (strstr(cmd, m[i][0]) || strstr(body, m[i][0])) return m[i][1];
    return NULL;
}
/* cabecalho que falta: de onde vem */
static int dcc_header(const char *h, const char *body, const char *cmd, char *out, size_t cap) {
    static const char *const win[] = {"windows.h", "winsock2.h", "ws2tcpip.h", "Windows.h", "direct.h", "io.h", "conio.h", "tchar.h", NULL};
    static const char *const posix[] = {"sys/mman.h", "sys/socket.h", "netinet/in.h", "arpa/inet.h", "netdb.h", "sys/wait.h", "termios.h", "sys/ioctl.h", "pwd.h", "dlfcn.h", "sys/select.h", "poll.h",
        "sys/un.h", "sys/resource.h", "sys/utsname.h", "sys/epoll.h", "sys/uio.h", "syslog.h", "fnmatch.h", "regex.h", "glob.h", NULL};
    static const char *const apple[] = {"UIKit/", "Foundation/", "Cocoa/", "AppKit/", "TargetConditionals.h", "mach/", "CoreFoundation/", "SwiftUI/", NULL};
    static const char *const droid[] = {"android/", "jni.h", "EGL/", "GLES", NULL};
    static const char *const base[] = {"stdio.h", "stdlib.h", "string.h", "bits/libc-header-start.h", "sys/types.h", "stdint.h", "features.h", "sys/cdefs.h", "assert.h", "errno.h", NULL};
    static const char *const pk[][2] = { {"curl/", "libcurl4-openssl-dev"}, {"openssl/", "libssl-dev"}, {"zlib.h", "zlib1g-dev"}, {"ncurses", "libncurses-dev"}, {"curses.h", "libncurses-dev"},
        {"readline/", "libreadline-dev"}, {"sqlite3.h", "libsqlite3-dev"}, {"png.h", "libpng-dev"}, {"jpeglib.h", "libjpeg-dev"}, {"SDL2/", "libsdl2-dev"}, {"SDL.h", "libsdl2-dev"}, {"GL/", "libgl-dev"},
        {"GLFW/", "libglfw3-dev"}, {"X11/", "libx11-dev"}, {"gtk/", "libgtk-3-dev"}, {"glib.h", "libglib2.0-dev"}, {"Python.h", "python3-dev"}, {"uuid/", "uuid-dev"}, {"xml2/", "libxml2-dev"},
        {"libxml/", "libxml2-dev"}, {"ffi.h", "libffi-dev"}, {"vulkan/", "libvulkan-dev"}, {"alsa/", "libasound2-dev"}, {"pcre2.h", "libpcre2-dev"}, {"gmp.h", "libgmp-dev"}, {"yaml.h", "libyaml-dev"},
        {"jansson.h", "libjansson-dev"}, {"cjson/", "libcjson-dev"}, {"check.h", "check"}, {"systemd/", "libsystemd-dev"}, {"lzma.h", "liblzma-dev"}, {"zstd.h", "libzstd-dev"}, {NULL, NULL} };
    const char *cr = dcc_cross(body, cmd);
    if (dcc_in(h, win) && !(cr && !strcmp(cr, "Windows")))
        DCC("\n[hint: %s exists only on Windows and this compiler builds for another system. Put that code under #ifdef _WIN32 with a version for this system in #else, or compile for Windows (skill build-windows)]", h);
    if (cr && !strcmp(cr, "Windows") && dcc_in(h, posix))
        DCC("\n[hint: %s does not exist on Windows. Put that code under #ifndef _WIN32 and write the Windows version (sockets: winsock2.h and -lws2_32; mmap: CreateFileMapping; dlopen: LoadLibrary; fork: CreateProcess)]", h);
    if (dcc_pre(h, apple)) DCC("\n[hint: %s comes with Apple's SDK, which exists only on a Mac. Guard it with #ifdef __APPLE__, or build on a Mac (skill build-macos or build-ios)]", h);
    if (dcc_pre(h, droid)) DCC("\n[hint: %s comes with the Android NDK: compile with the NDK's clang (Targets action=show target=android prints the command), not with the compiler of this machine]", h);
    if (dcc_in(h, base)) {
        if (cr) DCC("\n[hint: the compiler for %s has no C library headers. Install its C library too (Targets action=status shows the command)]", cr);
        DCC("\n[hint: %s is a standard header: the C library headers are not installed. On Debian and Ubuntu: sudo apt install libc6-dev (or build-essential); on a Mac: xcode-select --install]", h);
    }
    for (int i = 0; pk[i][0]; i++) if (!strncmp(h, pk[i][0], strlen(pk[i][0]))) {
        if (cr) DCC("\n[hint: %s belongs to a library that must exist for %s: the package of this machine (%s) does not serve another system. Build that library for the target and pass its folders with -I and -L, or do without it]", h, cr, pk[i][1]);
        DCC("\n[hint: %s belongs to a library that is not installed for development. On Debian and Ubuntu: sudo apt install %s; then compile with the flags of pkg-config --cflags --libs]", h, pk[i][1]);
    }
    DCC("\n[hint: the compiler did not find the header %s. If it is of this project, find it with Find and pass its folder with -I (or fix the #include path); if it belongs to a library, install its development package]", h);
}
/* simbolo sem definicao: a biblioteca que falta no comando de ligacao */
static int dcc_undef(const char *s, const char *body, const char *cmd, char *out, size_t cap) {
    static const char *const mth[] = {"sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh", "cosh", "tanh", "pow", "sqrt", "exp", "exp2", "log", "log2", "log10", "floor", "ceil", "round", "trunc", "fmod", "hypot", "cbrt", "lround", "fmax", "fmin", "ldexp", "frexp",
        "sinf", "cosf", "tanf", "powf", "sqrtf", "expf", "logf", "floorf", "ceilf", "roundf", "fmodf", "atan2f", "log2f", "tanhf", NULL};
    static const struct { const char *pre, *flag; } L[] = { {"pthread_", "-pthread"}, {"sem_", "-pthread"}, {"dlopen", "-ldl"}, {"dlsym", "-ldl"}, {"dlclose", "-ldl"}, {"dlerror", "-ldl"}, {"curl_", "-lcurl"}, {"SSL_", "-lssl -lcrypto"}, {"EVP_", "-lcrypto"}, {"SHA256", "-lcrypto"},
        {"RAND_", "-lcrypto"}, {"deflate", "-lz"}, {"inflate", "-lz"}, {"crc32", "-lz"}, {"compress", "-lz"}, {"gz", "-lz"}, {"sqlite3_", "-lsqlite3"}, {"png_", "-lpng"}, {"jpeg_", "-ljpeg"}, {"SDL_", "-lSDL2"}, {"glfw", "-lglfw"}, {"readline", "-lreadline"}, {"add_history", "-lreadline"},
        {"initscr", "-lncurses"}, {"wrefresh", "-lncurses"}, {"stdscr", "-lncurses"}, {"__android_log_", "-llog"}, {"ANativeWindow_", "-landroid"}, {"AAsset", "-landroid"}, {"ALooper_", "-landroid"}, {"omp_", "-fopenmp"}, {"GOMP_", "-fopenmp"}, {"__asan_", "-fsanitize=address"},
        {"__ubsan_", "-fsanitize=undefined"}, {"__gcov", "--coverage"}, {"shm_open", "-lrt"}, {"mq_open", "-lrt"}, {"timer_create", "-lrt"}, {NULL, NULL} };
    static const char *const wsk[] = {"WSA", "__imp_WSA", "__imp_socket", "__imp_connect", "__imp_send", "__imp_recv", "__imp_bind", "__imp_listen", "__imp_accept", "__imp_closesocket", "__imp_htons", "__imp_getaddrinfo", "__imp_select", "__imp_gethostbyname", NULL};
    if (!strcmp(s, "main") || !strcmp(s, "_main") || !strcmp(s, "WinMain"))
        DCC("\n[hint: the program has no main function in the files that were linked. Add the file that has main, or compile without linking (-c), or as a library (-shared)%s]", !strcmp(s, "WinMain") ? ". On Windows the message says WinMain even when what is missing is main" : "");
    if (dcc_pre(s, wsk)) DCC("\n[hint: %s is from the Windows sockets library: add -lws2_32 at the END of the link command]", s);
    if (dcc_in(s, mth)) DCC("\n[hint: %s is in the math library: add -lm at the END of the link command, after the .c and .o files]", s);
    if (strstr(s, "std::") || !strncmp(s, "vtable for", 10) || !strncmp(s, "typeinfo for", 12) || strstr(s, "operator new") || strstr(s, "__cxa_") || strstr(s, "__gxx_personality"))
        DCC("\n[hint: %s is C++: link with g++ or clang++ instead of gcc or clang%s]", s, !strncmp(s, "vtable for", 10) ? "; if you already do, a virtual function of that class has no body or its file is not in the link command" : "");
    for (int i = 0; L[i].pre; i++) if (!strncmp(s, L[i].pre, strlen(L[i].pre))) {
        const char *cr = dcc_cross(body, cmd);
        if (cr && !strcmp(cr, "Windows") && !strcmp(L[i].flag, "-ldl")) DCC("\n[hint: %s does not exist on Windows: use LoadLibrary and GetProcAddress under #ifdef _WIN32]", s);
        const int comp = L[i].flag[1] == 'f' || L[i].flag[1] == '-' || L[i].flag[1] == 'p';
        DCC(comp ? "\n[hint: %s needs the flag %s both when compiling and when linking]" : "\n[hint: %s is in a library that is not in the link command: add %s at the END, after the .c and .o files]", s, L[i].flag);
    }
    DCC("\n[hint: %s is used but no linked file defines it. Look it up with Symbols (action=def). If it is of this project, add its .c file to the build (Makefile or command); if it is in a library, put the -l flag after the files that use it; check the spelling, and in C++ code that calls C, extern \"C\"]", s);
}
static int dcc_rust(const char *body, const char *cmd, char *out, size_t cap) {
    const char *p, *q; char w[200] = "", t[100] = "";
    if ((p = strstr(body, "target may not be installed")) || ((p = strstr(body, "can't find crate for `std`")) || (p = strstr(body, "can't find crate for `core`")))) {
        q = strstr(body, "note: the `"); if (q) dcc_name(q, t, sizeof t);
        if (!t[0] && (q = strstr(cmd, "--target"))) { q += 8; while (*q == ' ' || *q == '=') q++; snprintf(t, sizeof t, "%.*s", (int)(strcspn(q, " \t\n;&|") < 90 ? strcspn(q, " \t\n;&|") : 90), q); }
        DCC("\n[hint: the standard library of the target is not installed: rustup target add %s. Without rustup (Rust from the distribution) only this machine's target exists: install Rust with rustup, https://rustup.rs]", t[0] ? t : "TRIPLE");
    }
    if ((p = strstr(body, "error: linker `"))) {
        dcc_name(p + 14, w, sizeof w);
        if (!strcmp(w, "cc")) DCC("\n[hint: Rust links with the C compiler and there is none here: sudo apt install build-essential (or the equivalent; on a Mac: xcode-select --install)]");
        DCC("\n[hint: Rust needs the linker %s of the target. Targets action=status says how to install it; if it has another name here, set CARGO_TARGET_<TRIPLE IN CAPITALS WITH _>_LINKER to it]", w);
    }
    if (strstr(body, "error: linking with `")) {
        if (strstr(body, "file in wrong format") || strstr(body, "Relocations in generic ELF") || strstr(body, "incompatible with") || strstr(body, "unrecognized option") || strstr(body, "unrecognised emulation"))
            DCC("\n[hint: cargo used the linker of this machine for another target. Set the C compiler of the target as linker: CARGO_TARGET_<TRIPLE IN CAPITALS WITH _>_LINKER=<compiler>; Targets action=show target=<system> prints the whole command]");
        if (strstr(body, "-lgcc") && strstr(body, "android")) DCC("\n[hint: this Rust is too old for this NDK (it still asks for libgcc, which NDK 23 and later do not have): update Rust with rustup update]");
        return 0;      /* o resto e um erro comum do ligador: as regras do C valem */
    }
    if (strstr(body, "could not find `Cargo.toml`")) DCC("\n[hint: there is no Cargo.toml in this folder or above it: cd to the project folder, or create a project with cargo init (or Targets action=new lang=rust)]");
    if (strstr(body, "Could not find directory of OpenSSL installation")) DCC("\n[hint: the crate openssl-sys needs OpenSSL for development: sudo apt install libssl-dev pkg-config. When compiling for another system prefer a crate feature based on rustls, which needs no C library]");
    if ((p = strstr(body, "requires rustc ")) || strstr(body, "feature `edition2024` is required") || strstr(body, "cannot be built because it requires"))
        DCC("\n[hint: a dependency or the edition asks for a newer Rust than the one here: rustup update stable, or choose an older version of that crate (cargo update -p NAME --precise VERSION)]");
    if (strstr(body, "error: no matching package") || strstr(body, "failed to select a version for")) DCC("\n[hint: cargo did not find that crate or version. Check the exact name and versions with cargo search NAME, and features in the message]");
    if (strstr(body, "cargo") && (strstr(body, "failed to download") || strstr(body, "Could not resolve host") || strstr(body, "failed to fetch"))) DCC("\n[hint: cargo could not download the dependencies. Without internet use only the standard library, or --offline if the crates were already downloaded]");
    if (!(p = strstr(body, "error[E"))) return 0;
    char code[8]; snprintf(code, sizeof code, "%.5s", p + 6);
    static const struct { const char *code, *h; } R[] = {
        {"E0382", "a value was used after being moved. Borrow it (&x) where it was first passed, or clone it if both sides must own it"},
        {"E0499", "two mutable borrows live at the same time. End the first before the second (use its result earlier, or a { } block), or split the data"},
        {"E0502", "a mutable and an immutable borrow overlap. Copy or clone the value you read before changing the owner, or reorder the lines"},
        {"E0505", "a value was moved while still borrowed. Use the borrow before the move, or clone"},
        {"E0506", "a value was assigned while still borrowed. Finish using the borrow first"},
        {"E0507", "a value cannot be moved out of a reference. Use &, .clone(), .as_ref(), or std::mem::take for a field of &mut self"},
        {"E0515", "a reference to a local value is being returned. Return the owned value (String, Vec) instead"},
        {"E0596", "the variable or the reference is not mutable. Declare it with mut, or take &mut"},
        {"E0597", "a value does not live as long as the reference to it. Move the value to an outer scope"},
        {"E0106", "a reference in a type or return needs a lifetime. Return an owned type, or name the lifetime ('a) of the argument it comes from"},
        {"E0308", "the types do not match: read the expected and found lines. Common fixes: a missing or extra ;, .into(), .to_string(), as usize, or Some(..)/Ok(..)"},
        {"E0277", "a type does not implement the trait that is needed. Read the 'required by' line; often #[derive(..)], a conversion, or ? in a function that does not return Result"},
        {"E0425", "a name is not in scope. Check the spelling, or bring it in with use"},
        {"E0412", "a type is not in scope. Bring it in with use, or check the spelling"},
        {"E0432", "an import was not found. A crate must be in Cargo.toml (cargo add NAME); a file of this project needs mod NAME; in lib.rs or main.rs"},
        {"E0433", "a path was not found. A crate must be in Cargo.toml (cargo add NAME); a file of this project needs mod NAME; in lib.rs or main.rs"},
        {"E0599", "the type has no such method. Check the type with the message, and whether the trait that has the method is imported with use"},
        {"E0603", "the item is private. Mark it pub (and its module), or use the public function"},
        {"E0004", "a match does not cover every case. Add the missing arms the message lists"},
        {"E0133", "an unsafe call needs an unsafe { } block"},
        {"E0463", "a crate was not found. Add it to Cargo.toml, or install the target with rustup target add"},
    };
    if (!strcmp(code, "E0277") && strstr(p, "cannot be sent between threads"))
        DCC("\n[hint: first error E0277: a value that is not Send (Rc, or a lock guard) crosses a thread or an .await. Use Arc, or drop the guard before the .await]");
    for (size_t i = 0; i < sizeof R / sizeof R[0]; i++) if (!strcmp(R[i].code, code)) DCC("\n[hint: first error %s: %s. Fix only this one and compile again; rustc --explain %s has the details]", code, R[i].h, code);
    DCC("\n[hint: fix the first error (%s) and compile again: the others may be a consequence. rustc --explain %s explains it with an example]", code, code);
}
/* programas de compilacao que nao estao instalados: como instalar vale mais do que "nao existe" */
static int dcc_missing(const char *w, char *out, size_t cap) {
    if (!strcmp(w, "cargo") || !strcmp(w, "rustc") || !strcmp(w, "rustup"))
        DCC("\n[hint: Rust is not installed (%s). Install it with rustup, https://rustup.rs (it downloads and runs an installer: ask the user first); some distributions have the package rustup, then rustup default stable. The plain rustc package of a distribution compiles only for this machine]", w);
    if (strstr(w, "mingw32")) DCC("\n[hint: %s compiles for Windows and is not installed: Targets action=show target=windows gives the install command for this machine]", w);
    if (strstr(w, "-linux-gnu-") || strstr(w, "-linux-gnueabi")) DCC("\n[hint: %s compiles for another processor and is not installed: Targets action=show target=linux gives the install command for this machine]", w);
    if (strstr(w, "linux-android") || !strcmp(w, "ndk-build")) DCC("\n[hint: %s comes with the Android NDK and its folder is not in PATH: Targets action=show target=android prints the full path]", w);
    static const char *const ap[] = {"xcrun", "xcodebuild", "xcode-select", "codesign", "lipo", "otool", "swiftc", "simctl", NULL};
    if (dcc_in(w, ap) && access("/usr/bin/sw_vers", X_OK) != 0) DCC("\n[hint: %s exists only on a Mac. macOS and iOS programs cannot be built on this machine: use a Mac by ssh or a hosted one (skill build-macos or build-ios)]", w);
    return 0;
}
/* 1 = escreveu a dica */
static int cc_hint(int rc, const char *body, const char *cmd, char *out, size_t cap) {
    char w[300] = ""; const char *p, *q;
    /* make diz "make: PROGRAMA: No such file or directory" quando o compilador nao existe */
    for (p = body; (p = strstr(p, "make")) != NULL; p++) {
        if (p != body && p[-1] != '\n') continue;
        const char *c = p + 4; if (*c == '[') { while (*c && *c != ']' && *c != '\n') c++; if (*c == ']') c++; }
        if (strncmp(c, ": ", 2)) continue;
        c += 2; const size_t l = strcspn(c, ":\n ");
        if (l && l < sizeof w - 1 && !strncmp(c + l, ": No such file or directory", 27)) {
            snprintf(w, sizeof w, "%.*s", (int)l, c); const char *b = strrchr(w, '/'); b = b ? b + 1 : w;
            if (dcc_missing(b, out, cap)) return 1;
            DCC("\n[hint: make could not run the program %s: it is not installed. Install it, or choose another compiler with make CC=...]", w);
        }
    }
    if ((p = strstr(body, "command not found")) || (rc == 127 && (p = strstr(body, ": not found")))) {
        if (*p == 'c') p = p - body >= 2 ? p - 2 : p;
        char n[128]; diag_word_before(body, p, n, sizeof n);
        if (dcc_missing(n, out, cap)) return 1;
        return 0;
    }
    if (strstr(body, "missing separator")) DCC("\n[hint: a command line of the Makefile starts with spaces: it must start with one TAB. Rewrite that line with a real tab character]");
    if ((p = strstr(body, "No rule to make target"))) { dcc_name(p, w, sizeof w); DCC("\n[hint: make does not know how to build %s: the file does not exist or the target has another name. List the targets of the Makefile, and check the folder you ran make in]", w[0] ? w : "that target"); }
    /* Apple */
    if (strstr(body, "xcode-select: error: tool 'xcodebuild' requires Xcode") || strstr(body, "SDK \"iphoneos\" cannot be located") || strstr(body, "SDK \"iphonesimulator\" cannot be located"))
        DCC("\n[hint: only the command line tools are installed and iOS needs the full Xcode: install it from the App Store, then sudo xcode-select -s /Applications/Xcode.app]");
    if (strstr(body, "xcrun: error: invalid active developer path")) DCC("\n[hint: the command line tools are not installed on this Mac: xcode-select --install]");
    if (strstr(body, "requires a development team") || strstr(body, "requires a provisioning profile")) DCC("\n[hint: an iPhone only runs signed apps, and signing needs the user's Apple developer account (team and provisioning profile): ask the user. The simulator needs no account: build for ios-sim-arm64]");
    if (dcc_rust(body, cmd, out, cap)) return 1;
    /* preprocessador */
    if ((p = strstr(body, "fatal error: "))) {
        p += 13; const char *eol = p + strcspn(p, "\n");
        q = strstr(p, ": No such file or directory");
        if (q && q < eol) snprintf(w, sizeof w, "%.*s", (int)(q - p < 290 ? q - p : 290), p);
        else if ((q = strstr(p, "file not found")) && q < eol) dcc_name(p, w, sizeof w);
        if (w[0]) return dcc_header(w, body, cmd, out, cap);
    }
    /* processadores misturados */
    if (strstr(body, "file in wrong format") || strstr(body, "Relocations in generic ELF") || strstr(body, "skipping incompatible") || (strstr(body, "is incompatible with") && strstr(body, "elf")) || strstr(body, "found architecture '"))
        DCC("\n[hint: the link mixes files of different processors: old .o files of another build, or a library of this machine in a build for another one. Clean (make clean) and give each target its own output folder; Targets action=inspect tells what a file is for]");
    if (strstr(body, "recompile with -fPIC") || strstr(body, "recompile with -fPIE")) DCC("\n[hint: code that goes into a shared library (.so) must be compiled with -fPIC: add it to the flags of every .c file, clean and build again]");
    /* ligador: biblioteca que falta */
    if ((p = strstr(body, "cannot find -l")) || (p = strstr(body, "unable to find library -l")) || (p = strstr(body, "library not found for -l"))) {
        p = strstr(p, "-l") + 2; const size_t l = strcspn(p, " :\n'"); char lib[80]; snprintf(lib, sizeof lib, "%.*s", (int)(l < 79 ? l : 79), p);
        const char *cr = dcc_cross(body, cmd);
        if (cr && !strcmp(cr, "Android") && (!strcmp(lib, "pthread") || !strcmp(lib, "rt"))) DCC("\n[hint: Android has no lib%s: those functions are in its libc. Remove -l%s for Android]", lib, lib);
        if (cr && !strcmp(cr, "Windows") && (!strcmp(lib, "dl") || !strcmp(lib, "rt") || !strcmp(lib, "m"))) DCC("\n[hint: Windows has no lib%s: remove -l%s when compiling for Windows]", lib, lib);
        if (cr) DCC("\n[hint: lib%s does not exist for %s here: a library of this machine does not serve another system. Build it for the target and pass its folder with -L, or do without it]", lib, cr);
        DCC("\n[hint: the linker did not find lib%s. Install its development package (on Debian and Ubuntu usually lib%s-dev), or pass its folder with -L before -l%s]", lib, lib, lib);
    }
    if ((p = strstr(body, "undefined reference to "))) { dcc_name(p, w, sizeof w); if (w[0]) return dcc_undef(w, body, cmd, out, cap); }
    if ((p = strstr(body, "undefined symbol: ")) && (strstr(body, "ld.lld") || strstr(body, "ld64.lld") || strstr(body, "wasm-ld") || strstr(body, "linker command failed"))) {
        p += 18; snprintf(w, sizeof w, "%.*s", (int)(strcspn(p, "\n") < 290 ? strcspn(p, "\n") : 290), p); return dcc_undef(w, body, cmd, out, cap);
    }
    if ((p = strstr(body, "Undefined symbols for architecture"))) { q = strchr(p, '\n'); if (q) dcc_name(q + 1, w, sizeof w); if (w[0]) return dcc_undef(w[0] == '_' ? w + 1 : w, body, cmd, out, cap); }
    if ((p = strstr(body, "multiple definition of ")) || (p = strstr(body, "duplicate symbol"))) {
        if (*p == 'd' && p[16] == ':') { p += 18; snprintf(w, sizeof w, "%.*s", (int)(strcspn(p, "\n") < 200 ? strcspn(p, "\n") : 200), p); } else dcc_name(p, w, sizeof w);
        DCC("\n[hint: %s is defined in more than one file. In a header keep only the declaration (extern for a variable, or static inline for a small function) and the definition in one .c; also check that no .c file is included or listed twice]", w[0] ? w : "a symbol");
    }
    /* compilador */
    if ((p = strstr(body, "implicit declaration of function")) || (p = strstr(body, "undeclared library function"))) {
        dcc_name(p, w, sizeof w);
        static const char *const px[] = {"strdup", "strndup", "popen", "pclose", "usleep", "fileno", "getline", "strcasecmp", "strncasecmp", "strtok_r", "mkstemp", "mkdtemp", "realpath", "setenv", "clock_gettime", "nanosleep", "kill", "sigaction", "fdopen", "isatty", "readlink", "gmtime_r", "localtime_r", "asprintf", "strcasestr", "memmem", NULL};
        if (dcc_in(w, px)) DCC("\n[hint: %s is not part of standard C and -std=c11 hides it: include its header and compile with -std=gnu11, or put #define _GNU_SOURCE before the first #include]", w);
        DCC("\n[hint: %s is called before being declared. Include the header that declares it (for a library function, man 3 %s says which), or add a prototype above the call]", w[0] ? w : "a function", w[0] ? w : "NAME");
    }
    if ((p = strstr(body, "unknown type name"))) {
        dcc_name(p, w, sizeof w);
        const size_t l = strlen(w); const char *hd = !strcmp(w, "bool") ? "stdbool.h" : !strcmp(w, "size_t") || !strcmp(w, "ptrdiff_t") ? "stddef.h" : !strcmp(w, "FILE") ? "stdio.h" : !strcmp(w, "time_t") ? "time.h" : !strcmp(w, "va_list") ? "stdarg.h" : !strcmp(w, "ssize_t") || !strcmp(w, "pid_t") ? "sys/types.h"
            : l > 4 && !strcmp(w + l - 2, "_t") && (!strncmp(w, "int", 3) || !strncmp(w, "uint", 4)) ? "stdint.h" : NULL;
        if (hd) DCC("\n[hint: the type %s comes from <%s>: include it in the file of the first error]", w, hd);
        DCC("\n[hint: the type %s is not declared where it is used. Include the header that defines it before this line; if two headers include each other, use a forward declaration (struct %s;)]", w[0] ? w : "named there", w[0] ? w : "NAME");
    }
    /* o programa e de outra maquina */
    if (strstr(body, "Exec format error")) DCC("\n[hint: the file was built for another system or processor and does not run here. Targets action=inspect with its path says which; Linux arm64 runs with qemu-aarch64 -L /usr/aarch64-linux-gnu FILE, Windows with wine, Android with adb]");
    if (strstr(body, "qemu-") && strstr(body, "Could not open '/lib/ld-")) DCC("\n[hint: qemu needs the C library of the target: qemu-aarch64 -L /usr/aarch64-linux-gnu FILE (package libc6-arm64-cross), or link the program with -static]");
    if ((p = strstr(body, "error while loading shared libraries: "))) { p += 38; DCC("\n[hint: the program starts but the library %.*s is not found at run time. Install it, or if it is of this project run with LD_LIBRARY_PATH=<its folder>, or link with -Wl,-rpath,'$ORIGIN']", (int)(strcspn(p, ":\n") < 100 ? strcspn(p, ":\n") : 100), p); }
    return 0;
}
#undef DCC
#endif
