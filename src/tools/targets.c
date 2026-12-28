/* ---------- ferramenta Targets e `katana targets`: compilar C e Rust para Linux, Windows, macOS, Android e iOS ----------
 * status  = por alvo, o que da para compilar NESTA maquina e o que falta instalar (compiladores, SDKs, alvos do Rust);
 * show    = um alvo em detalhe: compilador, comando de um arquivo, como rodar, o que falta;
 * new     = grava um projeto minimo (C ou Rust) que compila para todos os alvos com `sh build.sh ALVO`;
 * ci      = grava o fluxo que compila tudo em maquinas alugadas (a Apple so assim, quando nao ha Mac);
 * try     = a prova: grava o projeto minimo numa pasta temporaria, compila para os alvos prontos e confere o formato do arquivo;
 * inspect = para que sistema e processador um binario foi feito (ELF, PE, Mach-O, APK), lendo o cabecalho.
 * "ready" quer dizer ENCONTRADO, nao testado; quem testa e o try. Nada e instalado nem baixado aqui.
 * Os modelos moram em data/targets/ (tools/targets/embed.py gera targets_tpl.inc). Guia: docs/targets.md. */
static const char CT_TARGETS_DESC[] =
    "Compile C and Rust for Linux, Windows, macOS, Android and iOS: what this machine can build and what is missing. "
    "action: status (default; a table by target, with the install command of what is missing), show (one target: compiler, commands, how to run), "
    "new (write a minimal C or Rust project in path that builds for every target with `sh build.sh TARGET`), "
    "try (really compile that project for the ready targets, in a temporary folder), ci (add a workflow that builds all targets, Apple included, on hosted machines), "
    "inspect (which system and processor a binary file was built for). Call it before choosing a compiler for another system; it installs nothing. "
    "The step by step of each system is a skill: build-linux, build-windows, build-macos, build-android, build-ios.";
static const char CT_TARGETS_PROPS[] =
    "\"action\": {\"type\": \"string\", \"description\": \"status, show, new, try, ci or inspect (default status)\"}, "
    "\"target\": {\"type\": \"string\", \"description\": \"A system (linux, windows, macos, android, ios) or a target such as windows-x86_64, android-arm64, android-apk, ios-sim-arm64\"}, "
    "\"lang\": {\"type\": \"string\", \"description\": \"c or rust\"}, "
    "\"path\": {\"type\": \"string\", \"description\": \"new: folder of the project (created). ci: the project folder. inspect: the file\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"new: name of the program (default: the folder name)\"}";
static const char CT_TARGETS_REQ[] = "";

#ifndef _WIN32
static int ex_rmtree(const char *p);      /* src/agent/extend.c */
enum { TGF_C = 1, TGF_RUST = 2, TGF_CI = 4 };
typedef struct { const char *path; int kind; const char *text; } TgFile;
#include "targets_tpl.inc"

enum { TGO_LINUX, TGO_WINDOWS, TGO_MACOS, TGO_ANDROID, TGO_IOS };
static const char *const TG_OSN[] = {"linux", "windows", "macos", "android", "ios"};
typedef struct { const char *id; int os; const char *arch, *triple; } TgTarget;
static const TgTarget g_tg[] = {
    {"linux-x86_64",   TGO_LINUX,   "x86_64", "x86_64-unknown-linux-gnu"},
    {"linux-arm64",    TGO_LINUX,   "arm64",  "aarch64-unknown-linux-gnu"},
    {"windows-x86_64", TGO_WINDOWS, "x86_64", "x86_64-pc-windows-gnu"},
    {"windows-arm64",  TGO_WINDOWS, "arm64",  "aarch64-pc-windows-gnullvm"},
    {"macos-arm64",    TGO_MACOS,   "arm64",  "aarch64-apple-darwin"},
    {"macos-x86_64",   TGO_MACOS,   "x86_64", "x86_64-apple-darwin"},
    {"android-arm64",  TGO_ANDROID, "arm64",  "aarch64-linux-android"},
    {"android-armv7",  TGO_ANDROID, "armv7",  "armv7-linux-androideabi"},
    {"android-x86_64", TGO_ANDROID, "x86_64", "x86_64-linux-android"},
    {"android-apk",    TGO_ANDROID, "arm64",  "aarch64-linux-android"},
    {"ios-arm64",      TGO_IOS,     "arm64",  "aarch64-apple-ios"},
    {"ios-sim-arm64",  TGO_IOS,     "arm64",  "aarch64-apple-ios-sim"},
};
#define TG_N ((int)(sizeof g_tg / sizeof g_tg[0]))

/* o que existe na maquina; lido a cada chamada (o usuario pode ter acabado de instalar) */
typedef struct {
    int host_os;                       /* TGO_LINUX, TGO_MACOS ou -1 */
    char host_arch[16];
    char cc[600], arm64gcc[600], x64gcc[600], mingw64[600], mingwarm[600], zig[600];
    char ndk[700], ndkbin[900], ndkver[60], sdk[600], bt[60], plat[16];
    int api, java, keytool, make, mac_sdk, ios_sdk, sim_sdk;
    char rustc[600], cargo[600], rustup[600], rustver[100], sysroot[700];
    const char *mac_host;
} TgHave;
/* c, r: 0 falta algo (miss diz o que), 1 parcial, 2 pronto */
typedef struct { int c, r; char cc[1000], cmiss[260], rmiss[260]; } TgState;

static int tg_verlt(const char *a, const char *b) {      /* versoes "27.2.1": a < b */
    while (*a || *b) {
        const long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x < y;
        while (*a && !isdigit((unsigned char)*a)) a++;
        while (*b && !isdigit((unsigned char)*b)) b++;
    }
    return 0;
}
/* a subpasta de maior versao (o nome tem que comecar com pre e seguir com um numero); 1 se achou */
static int tg_newest(const char *dir, const char *pre, char *out, size_t cap) {
    out[0] = 0;
    DIR *d = opendir(dir); if (!d) return 0;
    const size_t pl = strlen(pre);
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *v = e->d_name + pl;
        if (strncmp(e->d_name, pre, pl) || !isdigit((unsigned char)*v) || strspn(v, "0123456789.") != strlen(v)) continue;
        if (!out[0] || tg_verlt(out, v)) snprintf(out, cap, "%s", v);
    }
    closedir(d);
    return out[0] != 0;
}
/* primeira linha da saida de um comando curto */
static int tg_line(const char *cmd, char *out, size_t cap) {
    int rc = 0; size_t n = 0; char *o = run_capture(cmd, 4000, &rc, &n);
    out[0] = 0;
    if (o && rc == 0) snprintf(out, cap, "%.*s", (int)strcspn(o, "\r\n"), o);
    free(o);
    return out[0] != 0;
}
static int tg_first(char *out, size_t cap, const char *const *names) {
    out[0] = 0;
    for (int i = 0; names[i]; i++) if (diag_which(names[i], out, cap)) return 1;
    out[0] = 0;
    return 0;
}
#define TG_FIRST(o, ...) tg_first(o, sizeof o, (const char *const[]){__VA_ARGS__, NULL})
static void tg_have(TgHave *h) {
    memset(h, 0, sizeof *h);
    struct utsname u; char p[2000], q[1400], line[800];
    if (uname(&u) != 0) memset(&u, 0, sizeof u);
    h->host_os = !strcmp(u.sysname, "Linux") ? TGO_LINUX : !strcmp(u.sysname, "Darwin") ? TGO_MACOS : -1;
    snprintf(h->host_arch, sizeof h->host_arch, "%.15s", !strcmp(u.machine, "aarch64") ? "arm64" : u.machine);
    h->mac_host = getenv("MAC_HOST"); if (h->mac_host && !*h->mac_host) h->mac_host = NULL;
    TG_FIRST(h->cc, "cc", "gcc", "clang");
    TG_FIRST(h->arm64gcc, "aarch64-linux-gnu-gcc");
    TG_FIRST(h->x64gcc, "x86_64-linux-gnu-gcc");
    TG_FIRST(h->mingw64, "x86_64-w64-mingw32-gcc", "x86_64-w64-mingw32-clang");
    TG_FIRST(h->mingwarm, "aarch64-w64-mingw32-clang", "aarch64-w64-mingw32-gcc");
    TG_FIRST(h->zig, "zig");
    h->java = diag_which("java", NULL, 0); h->keytool = diag_which("keytool", NULL, 0); h->make = diag_which("make", NULL, 0);
    /* Android: a mesma ordem do build.sh dos modelos */
    const char *const home = getenv("HOME");
    char s1[600] = "", s2[600] = "";
    if (home && *home) { snprintf(s1, sizeof s1, "%.500s/Android/Sdk", home); snprintf(s2, sizeof s2, "%.500s/Library/Android/sdk", home); }
    const char *const sd[] = {getenv("ANDROID_HOME"), getenv("ANDROID_SDK_ROOT"), s1, s2};
    const char *ne = getenv("ANDROID_NDK_HOME"); if (!ne || !*ne) ne = getenv("ANDROID_NDK_ROOT");
    if (ne && *ne) snprintf(h->ndk, sizeof h->ndk, "%.690s", ne);
    for (int i = 0; i < 4; i++) {
        if (!sd[i] || !*sd[i]) continue;
        snprintf(p, sizeof p, "%.500s/ndk", sd[i]);
        if (!h->ndk[0] && tg_newest(p, "", h->ndkver, sizeof h->ndkver)) snprintf(h->ndk, sizeof h->ndk, "%.500s/ndk/%s", sd[i], h->ndkver);
        snprintf(p, sizeof p, "%.500s/build-tools", sd[i]);
        if (!h->sdk[0] && tg_newest(p, "", h->bt, sizeof h->bt)) {
            snprintf(h->sdk, sizeof h->sdk, "%.500s", sd[i]);
            snprintf(p, sizeof p, "%.500s/platforms", sd[i]);
            tg_newest(p, "android-", h->plat, sizeof h->plat);
        }
    }
    if (h->ndk[0]) {
        snprintf(p, sizeof p, "%s/toolchains/llvm/prebuilt", h->ndk);
        DIR *d = opendir(p); struct dirent *e;
        while (d && (e = readdir(d))) if (e->d_name[0] != '.') { snprintf(h->ndkbin, sizeof h->ndkbin, "%.750s/%.100s/bin", p, e->d_name); break; }
        if (d) closedir(d);
        const char *a = getenv("ANDROID_API"); h->api = a && atoi(a) > 0 ? atoi(a) : 24;
    }
    if (h->host_os == TGO_MACOS && diag_which("xcrun", NULL, 0)) {
        h->mac_sdk = tg_line("xcrun --sdk macosx --show-sdk-path 2>/dev/null", line, sizeof line);
        h->ios_sdk = tg_line("xcrun --sdk iphoneos --show-sdk-path 2>/dev/null", line, sizeof line);
        h->sim_sdk = tg_line("xcrun --sdk iphonesimulator --show-sdk-path 2>/dev/null", line, sizeof line);
    }
    TG_FIRST(h->rustc, "rustc"); TG_FIRST(h->cargo, "cargo"); TG_FIRST(h->rustup, "rustup");
    if (h->rustc[0] && shq(h->rustc, q, sizeof q)) {
        snprintf(p, sizeof p, "%s --version 2>/dev/null", q); tg_line(p, h->rustver, sizeof h->rustver);
        snprintf(p, sizeof p, "%s --print sysroot 2>/dev/null", q); tg_line(p, h->sysroot, sizeof h->sysroot);
    }
}
/* o comando que instala uma coisa nesta maquina, pelo gerente de pacotes que existe */
static const char *tg_install(const char *what) {
    static const struct { const char *what, *mgr, *cmd; } T[] = {
        {"cc", "apt-get", "sudo apt install build-essential"}, {"cc", "dnf", "sudo dnf install gcc make"},
        {"cc", "pacman", "sudo pacman -S base-devel"}, {"cc", "zypper", "sudo zypper install gcc make"},
        {"arm64", "apt-get", "sudo apt install gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-user"},
        {"arm64", "pacman", "sudo pacman -S aarch64-linux-gnu-gcc qemu-user"},
        {"x64", "apt-get", "sudo apt install gcc-x86-64-linux-gnu libc6-dev-amd64-cross"},
        {"mingw", "apt-get", "sudo apt install gcc-mingw-w64-x86-64"}, {"mingw", "dnf", "sudo dnf install mingw64-gcc"},
        {"mingw", "pacman", "sudo pacman -S mingw-w64-gcc"}, {"mingw", "zypper", "sudo zypper install mingw64-cross-gcc"},
        {"mingw", "brew", "brew install mingw-w64"},
        {"jdk", "apt-get", "sudo apt install default-jdk-headless"}, {"jdk", "dnf", "sudo dnf install java-latest-openjdk-devel"},
        {"jdk", "pacman", "sudo pacman -S jdk-openjdk"}, {"jdk", "brew", "brew install openjdk"},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(T[i].what, what) && diag_which(T[i].mgr, NULL, 0)) return T[i].cmd;
    if (!strcmp(what, "cc")) return "install a C compiler and make (on a Mac: xcode-select --install)";
    if (!strcmp(what, "arm64")) return "install a gcc for aarch64-linux-gnu with its C library, or zig (https://ziglang.org/download)";
    if (!strcmp(what, "x64")) return "install a gcc for x86_64-linux-gnu with its C library, or zig (https://ziglang.org/download)";
    if (!strcmp(what, "mingw")) return "install mingw-w64 (https://www.mingw-w64.org), or zig (https://ziglang.org/download)";
    return "install a JDK, 17 or newer";
}
static void tg_state(const TgHave *h, const TgTarget *t, TgState *s) {
    memset(s, 0, sizeof *s);
    const int native = t->os == h->host_os && !strcmp(t->arch, h->host_arch);
    const char *zigt = NULL;
    switch (t->os) {
        case TGO_LINUX:
            if (native) { snprintf(s->cc, sizeof s->cc, "%s", h->cc); if (!h->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "a C compiler: %s", tg_install("cc")); }
            else if (!strcmp(t->arch, "arm64")) { snprintf(s->cc, sizeof s->cc, "%s", h->arm64gcc); if (!s->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "aarch64-linux-gnu-gcc: %s", tg_install("arm64")); zigt = "aarch64-linux-gnu"; }
            else { snprintf(s->cc, sizeof s->cc, "%s", h->x64gcc); if (!s->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "x86_64-linux-gnu-gcc: %s", tg_install("x64")); zigt = "x86_64-linux-gnu"; }
            break;
        case TGO_WINDOWS:
            if (!strcmp(t->arch, "arm64")) { snprintf(s->cc, sizeof s->cc, "%s", h->mingwarm); if (!s->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "llvm-mingw (https://github.com/mstorsjo/llvm-mingw/releases, its bin folder in PATH), or zig"); zigt = "aarch64-windows-gnu"; }
            else { snprintf(s->cc, sizeof s->cc, "%s", h->mingw64); if (!s->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "mingw-w64: %s", tg_install("mingw")); zigt = "x86_64-windows-gnu"; }
            break;
        case TGO_MACOS:
            if (h->mac_sdk) snprintf(s->cc, sizeof s->cc, "xcrun --sdk macosx clang -arch %s", t->arch);
            else if (h->host_os == TGO_MACOS) snprintf(s->cmiss, sizeof s->cmiss, "the command line tools: xcode-select --install");
            else snprintf(s->cmiss, sizeof s->cmiss, "a Mac: Apple's SDK is only licensed to run there");
            break;
        case TGO_IOS: {
            const int sim = strstr(t->id, "sim") != NULL;
            if (sim ? h->sim_sdk : h->ios_sdk) snprintf(s->cc, sizeof s->cc, "xcrun --sdk %s clang -arch arm64", sim ? "iphonesimulator" : "iphoneos");
            else if (h->host_os == TGO_MACOS) snprintf(s->cmiss, sizeof s->cmiss, "Xcode (App Store), then sudo xcode-select -s /Applications/Xcode.app");
            else snprintf(s->cmiss, sizeof s->cmiss, "a Mac with Xcode");
            break; }
        case TGO_ANDROID: {
            const char *pre = !strcmp(t->arch, "armv7") ? "armv7a-linux-androideabi" : !strcmp(t->arch, "x86_64") ? "x86_64-linux-android" : "aarch64-linux-android";
            if (h->ndkbin[0]) snprintf(s->cc, sizeof s->cc, "%s/%s%d-clang", h->ndkbin, pre, h->api);
            if (!s->cc[0] || access(s->cc, X_OK) != 0) {
                if (s->cc[0]) snprintf(s->cmiss, sizeof s->cmiss, "this NDK has no compiler for API %d: set ANDROID_API", h->api);
                else snprintf(s->cmiss, sizeof s->cmiss, "the Android NDK: sdkmanager 'ndk;27.2.12479018' (or Android Studio, SDK Tools)");
                s->cc[0] = 0;
            } else if (!strcmp(t->id, "android-apk")) {
                if (!h->sdk[0] || !h->plat[0]) snprintf(s->cmiss, sizeof s->cmiss, "Android build-tools and a platform: sdkmanager 'build-tools;35.0.0' 'platforms;android-35'");
                else if (!h->java || !h->keytool) snprintf(s->cmiss, sizeof s->cmiss, "a JDK: %s", tg_install("jdk"));
            }
            break; }
    }
    s->c = s->cc[0] && !s->cmiss[0] ? 2 : 0;
    if (!s->c && zigt && h->zig[0]) { snprintf(s->cc, sizeof s->cc, "%s cc -target %s", h->zig, zigt); s->cmiss[0] = 0; s->c = 2; }
    if (s->c == 2 && !h->make && t->os != TGO_IOS && strcmp(t->id, "android-apk")) { s->c = 1; snprintf(s->cmiss, sizeof s->cmiss, "make (the compiler is here): %s", tg_install("cc")); }
    /* Rust: o compilador, a biblioteca padrao do alvo e o ligador, que e o compilador C do alvo */
    char lib[1000]; snprintf(lib, sizeof lib, "%s/lib/rustlib/%s/lib", h->sysroot, t->triple);
    if (!h->rustc[0] || !h->cargo[0]) snprintf(s->rmiss, sizeof s->rmiss, "Rust");
    else if (!s->c) snprintf(s->rmiss, sizeof s->rmiss, "the linker, which is the C compiler of this target");
    else if (strstr(s->cc, " cc -target ")) snprintf(s->rmiss, sizeof s->rmiss, "a C compiler of this target as linker (zig needs cargo-zigbuild)");
    else if (!h->sysroot[0] || access(lib, R_OK) != 0) snprintf(s->rmiss, sizeof s->rmiss, h->rustup[0] ? "rustup target add %s" : "the standard library of %s: install Rust with rustup (the distribution package has only this machine's)", t->triple);
    else s->r = 2;
}
/* o alvo casa com o pedido? sistema, id, apelido ou "native" */
static int tg_match(const TgHave *h, const TgTarget *t, const char *w) {
    if (!w || !*w || !strcasecmp(w, "all")) return 1;
    if (!strcasecmp(w, "native") || !strcasecmp(w, "host")) return t->os == h->host_os && !strcmp(t->arch, h->host_arch);
    if (!strcasecmp(w, t->id) || !strcasecmp(w, TG_OSN[t->os]) || !strcasecmp(w, t->triple)) return 1;
    if (!strcasecmp(w, "apk")) return !strcmp(t->id, "android-apk");
    if (!strcasecmp(w, "mac") || !strcasecmp(w, "osx") || !strcasecmp(w, "darwin")) return t->os == TGO_MACOS;
    if (!strcasecmp(w, "win") || !strcasecmp(w, "win64")) return t->os == TGO_WINDOWS;
    if (!strcasecmp(w, "iphone") || !strcasecmp(w, "ipad")) return t->os == TGO_IOS;
    return 0;
}
static void tg_known(char *o, size_t cap) { size_t n = 0; for (int i = 0; i < TG_N; i++) n += (size_t)snprintf(o + n, cap - n, "%s%s", i ? ", " : "", g_tg[i].id); }

static const char TG_APPLE[] =
    "macOS and iOS: Apple's compiler tools and SDKs run only on a Mac (iOS needs the full Xcode; a device also needs an Apple developer account to sign). "
    "Without a Mac here, two ways: MAC_HOST=user@mac sh build.sh macos-arm64 builds on a Mac you reach by ssh (it copies the project there), "
    "or `katana targets ci` writes a workflow that builds on a hosted Mac after you push it.\n";

static void tg_status(const TgHave *h, const char *want, Buf *b) {
    char ln[2600]; int apple = 0, shown = 0, ready = 0, norust = 0;
    static const char *const W[] = {"missing", "partial", "ready"};
    snprintf(ln, sizeof ln, "This machine: %s %s. \"ready\" = the tools were found, nothing was compiled (action try compiles a small program).\n\n%-15s %-8s %-8s %s\n",
             h->host_os < 0 ? "unknown system" : TG_OSN[h->host_os], h->host_arch, "target", "C", "Rust", "C compiler, or what is missing"); buf_str(b, ln);
    for (int i = 0; i < TG_N; i++) {
        if (!tg_match(h, &g_tg[i], want)) continue;
        TgState s; tg_state(h, &g_tg[i], &s); shown++;
        if (s.c == 2) ready++;
        if (!s.c && (g_tg[i].os == TGO_MACOS || g_tg[i].os == TGO_IOS)) apple = 1;
        const int own = s.c && !s.r && strcmp(s.rmiss, "Rust") != 0;      /* o que falta so para o Rust */
        if (!strcmp(s.rmiss, "Rust")) norust = 1;
        snprintf(ln, sizeof ln, "%-15s %-8s %-8s %s%s%s%s\n", g_tg[i].id, W[s.c], W[s.r], s.c == 2 ? s.cc : "needs ", s.c == 2 ? "" : s.cmiss, own ? "; Rust needs " : "", own ? s.rmiss : "");
        buf_str(b, ln);
    }
    if (!shown) { b->n = 0; char k[400]; tg_known(k, sizeof k); snprintf(ln, sizeof ln, "error: unknown target \"%.60s\". Use a system (linux, windows, macos, android, ios) or one of: %s", want, k); buf_str(b, ln); return; }
    buf_str(b, "\n");
    if (norust) buf_str(b, "Rust is not installed (rustc and cargo). Install it with rustup, https://rustup.rs (some distributions have a rustup package; then rustup default stable), and add each target with rustup target add TRIPLE.\n");
    else if (h->rustver[0]) { snprintf(ln, sizeof ln, "Rust: %s%s.\n", h->rustver, h->rustup[0] ? "" : ", without rustup"); buf_str(b, ln); }
    if (h->ndk[0]) { snprintf(ln, sizeof ln, "Android: NDK %s%s%s%s%s.\n", h->ndk, h->sdk[0] ? ", build-tools " : ", no build-tools", h->bt, h->plat[0] ? ", platform android-" : "", h->plat); buf_str(b, ln); }
    if (apple) buf_str(b, TG_APPLE);
    if (h->mac_host) { snprintf(ln, sizeof ln, "MAC_HOST is set (%.200s): build.sh uses it for the Apple targets.\n", h->mac_host); buf_str(b, ln); }
    snprintf(ln, sizeof ln, "Next: %saction new with lang c or rust writes a project that builds for all of them; the steps of each system are in the skills build-linux, build-windows, build-macos, build-android, build-ios.\n",
             ready ? "" : "install what is missing (ask the user); "); buf_str(b, ln);
}
static void tg_show(const TgHave *h, const char *want, Buf *b) {
    char ln[3000]; int n = 0;
    for (int i = 0; i < TG_N; i++) {
        const TgTarget *t = &g_tg[i];
        if (!tg_match(h, t, want)) continue;
        TgState s; tg_state(h, t, &s);
        snprintf(ln, sizeof ln, "%s%s (Rust target %s)\n", n++ ? "\n" : "", t->id, t->triple); buf_str(b, ln);
        const char *exe = t->os == TGO_WINDOWS ? "app.exe" : "app", *fl = t->os == TGO_WINDOWS ? " -static" : t->os == TGO_ANDROID ? " -Wl,-z,max-page-size=16384" : t->os == TGO_MACOS ? " -mmacosx-version-min=11.0" : "";
        if (s.c) {
            snprintf(ln, sizeof ln, "  C: %s%s%s\n", s.c == 2 ? "ready" : "partial, needs ", s.c == 2 ? "" : s.cmiss, ""); buf_str(b, ln);
            if (!strcmp(t->id, "android-apk") || t->os == TGO_IOS) snprintf(ln, sizeof ln, "  this is an app, not one command: use the project of action new and sh build.sh %s\n", t->id);
            else snprintf(ln, sizeof ln, "  one file: %s -O2 -Wall%s -o %s main.c\n", s.cc, fl, exe);
            buf_str(b, ln);
        } else { snprintf(ln, sizeof ln, "  C: missing: %s\n", s.cmiss); buf_str(b, ln); }
        if (s.r) {
            char up[64]; snprintf(up, sizeof up, "%s", t->triple); for (char *c = up; *c; c++) *c = *c == '-' ? '_' : (char)toupper((unsigned char)*c);
            if (t->os == TGO_MACOS || t->os == TGO_IOS) snprintf(ln, sizeof ln, "  Rust: ready: cargo build --release --target %s\n", t->triple);
            else snprintf(ln, sizeof ln, "  Rust: ready: CARGO_TARGET_%s_LINKER=%s cargo build --release --target %s\n", up, s.cc, t->triple);
        } else snprintf(ln, sizeof ln, "  Rust: missing: %s\n", !strcmp(s.rmiss, "Rust") ? "rustc and cargo (https://rustup.rs)" : s.rmiss);
        buf_str(b, ln);
        const int nat = t->os == h->host_os && !strcmp(t->arch, h->host_arch);
        const char *run = nat ? "./app" : t->os == TGO_LINUX && !strcmp(t->arch, "arm64") ? (diag_which("qemu-aarch64", NULL, 0) ? "qemu-aarch64 -L /usr/aarch64-linux-gnu ./app" : "copy it to an arm64 Linux, or install qemu-user")
            : t->os == TGO_WINDOWS ? (diag_which("wine", NULL, 0) ? "wine app.exe" : "copy it to a Windows machine (wine is not installed here)")
            : !strcmp(t->id, "android-apk") ? "adb install -r dist/android-apk/NAME.apk, with a phone or emulator connected"
            : t->os == TGO_ANDROID ? "adb push app /data/local/tmp/ && adb shell /data/local/tmp/app, with a phone or emulator connected"
            : !strcmp(t->id, "ios-sim-arm64") ? "on the Mac: xcrun simctl install booted NAME.app && xcrun simctl launch booted BUNDLE_ID"
            : t->os == TGO_IOS ? "on the Mac, signed: xcrun devicectl device install app --device ID NAME.app" : "only on a machine of that kind";
        snprintf(ln, sizeof ln, "  run: %s\n", run); buf_str(b, ln);
        if (!s.c && (t->os == TGO_MACOS || t->os == TGO_IOS)) { buf_str(b, "  "); buf_str(b, TG_APPLE); }
        snprintf(ln, sizeof ln, "  steps: skill build-%s\n", TG_OSN[t->os]); buf_str(b, ln);
    }
    if (!n) { char k[400]; tg_known(k, sizeof k); snprintf(ln, sizeof ln, "error: unknown target \"%.60s\". Use a system (linux, windows, macos, android, ios) or one of: %s", want ? want : "", k); buf_str(b, ln); }
}

/* ---- projeto minimo ---- */
static int tg_name_ok(const char *n) {
    if (!islower((unsigned char)n[0]) || strlen(n) > 40) return 0;
    for (const char *p = n; *p; p++) if (!islower((unsigned char)*p) && !isdigit((unsigned char)*p) && *p != '-' && *p != '_') return 0;
    static const char *const no[] = {"platform", "test", "core", "std", "alloc", "self", "super", "crate", "main", "build", "dist", "fn", "mod", "use", "let", "if", "else", "for", "while", "loop", "match", "struct", "enum",
        "impl", "trait", "type", "pub", "ref", "mut", "static", "const", "async", "await", "dyn", "move", "return", "unsafe", "where", "extern", "as", "in", "break", "continue", "true", "false", NULL};
    for (int i = 0; no[i]; i++) if (!strcmp(n, no[i])) return 0;      /* o cargo recusa, ou bate com um nome do proprio modelo */
    return 1;
}
static void tg_fill(Buf *o, const char *t, const char *name, const char *lang) {      /* troca @NAME@, @IDENT@ e @LANG@ */
    char id[64]; size_t k = 0;
    for (const char *p = name; *p && k + 1 < sizeof id; p++) if (isalnum((unsigned char)*p)) id[k++] = *p;      /* id de aplicativo: nem - nem _ valem nos dois sistemas */
    id[k] = 0;
    while (*t) {
        const char *a = strchr(t, '@');
        if (!a) { buf_str(o, t); return; }
        buf_add(o, t, (size_t)(a - t));
        if (!strncmp(a, "@NAME@", 6)) { buf_str(o, name); t = a + 6; }
        else if (!strncmp(a, "@IDENT@", 7)) { buf_str(o, id); t = a + 7; }
        else if (!strncmp(a, "@LANG@", 6)) { buf_str(o, lang); t = a + 6; }
        else { buf_add(o, "@", 1); t = a + 1; }
    }
}
#define TG_NF ((int)(sizeof g_tg_files / sizeof g_tg_files[0]))
/* grava os arquivos do tipo em dir; 1 ok. Com raw, sem o undo nem o indice (pasta temporaria do try) */
static int tg_write(const char *dir, int kind, const char *name, int raw, char *out, size_t cap) {
    for (int i = 0; i < TG_NF; i++) {
        if (!(g_tg_files[i].kind & kind)) continue;
        char p[4600]; snprintf(p, sizeof p, "%.4300s/%s", dir, g_tg_files[i].path);
        Buf t = {0}; tg_fill(&t, g_tg_files[i].text, name, kind == TGF_RUST ? "rust" : "c");
        int ok;
        if (raw) { mkdir_parents(p); FILE *f = fopen(p, "wb"); ok = f && fwrite(t.p, 1, t.n, f) == t.n; if (f && fclose(f) != 0) ok = 0; if (!ok) snprintf(out, cap, "error: cannot write %s", p); }
        else ok = ct_f_save(p, t.p, t.n, out, cap);
        free(t.p);
        if (!ok) return 0;
        const size_t l = strlen(p); if (l > 3 && !strcmp(p + l - 3, ".sh")) chmod(p, 0755);
    }
    return 1;
}
static void tg_new(const char *lang, const char *path, const char *name0, int ci, char *out, size_t cap) {
    static char abs[4300]; char err[1400], name[200], ex[4700];
    const int kind = ci ? TGF_CI : lang && !strcasecmp(lang, "rust") ? TGF_RUST : lang && !strcasecmp(lang, "c") ? TGF_C : 0;
    if (!kind) { snprintf(out, cap, "error: new needs lang: c or rust"); return; }
    if (!path || !*path) { if (ci) path = "."; else if (name0 && *name0) path = name0; else { snprintf(out, cap, "error: new needs path (the folder to create) or name"); return; } }
    if (!ct_f_abs_w(path, abs, sizeof abs, err, sizeof err)) { snprintf(out, cap, "%s", err); return; }
    { size_t l = strlen(abs); while (l > 1 && abs[l - 1] == '/') abs[--l] = 0; if (l > 2 && !strcmp(abs + l - 2, "/.")) abs[l - 2] = 0; }
    snprintf(name, sizeof name, "%.190s", name0 && *name0 ? name0 : strrchr(abs, '/') ? strrchr(abs, '/') + 1 : abs);
    if (!ci && !tg_name_ok(name)) { snprintf(out, cap, "error: \"%.60s\" cannot be the program name: use name with lower-case letters, digits, - or _, starting with a letter, and not a reserved word (platform, test, core, build...)", name); return; }
    if (ci) { snprintf(ex, sizeof ex, "%.4300s/build.sh", abs); if (access(ex, R_OK) != 0) { snprintf(out, cap, "error: %s has no build.sh; the workflow calls `sh build.sh TARGET` (action new writes one)", abs); return; } }
    for (int i = 0; i < TG_NF; i++) if (g_tg_files[i].kind & kind) {
        snprintf(ex, sizeof ex, "%.4300s/%s", abs, g_tg_files[i].path);
        if (access(ex, F_OK) == 0) { snprintf(out, cap, "error: %s already exists and nothing was written; choose another folder", ex); return; }
    }
    char what[4500]; snprintf(what, sizeof what, ci ? "criar o fluxo de compilacao em %s" : "criar um projeto em %s", abs);
    if (!agent_act(what, kind == TGF_RUST ? "Rust" : ci ? ".github/workflows/build.yml" : "C")) { snprintf(out, cap, "error: the user denied this action"); return; }
    if (!tg_write(abs, kind, name, 0, out, cap)) return;
    if (ci) {
        snprintf(out, cap, "Wrote %s/.github/workflows/build.yml. It builds Linux, Windows and Android on a hosted Linux and macOS and iOS on a hosted Mac, and keeps each dist/TARGET as a download. "
                 "Nothing runs until the user pushes the repository; on a private repository the minutes are billed (macOS costs more). The iOS device build is not signed. This workflow was not run by katana.", abs);
        return;
    }
    Buf b = {0}; char ln[4700];
    snprintf(ln, sizeof ln, "Project %s (%s) written in %s:\n", name, kind == TGF_RUST ? "Rust" : "C", abs); buf_str(&b, ln);
    for (int i = 0; i < TG_NF; i++) if (g_tg_files[i].kind & kind) { snprintf(ln, sizeof ln, "  %s\n", g_tg_files[i].path); buf_str(&b, ln); }
    snprintf(ln, sizeof ln, "Test here: %s. Build here: sh build.sh. Another system: sh build.sh TARGET (result in dist/TARGET/). ", kind == TGF_RUST ? "cargo test" : "make test"); buf_str(&b, ln);
    TgHave *h = (TgHave *)malloc(sizeof *h); tg_have(h);
    int n = 0;
    for (int i = 0; i < TG_N; i++) { TgState s; tg_state(h, &g_tg[i], &s); if ((kind == TGF_RUST ? s.r : s.c) == 2) { buf_str(&b, n++ ? ", " : "Ready on this machine: "); buf_str(&b, g_tg[i].id); } }
    buf_str(&b, n ? ".\n" : "No target is ready on this machine yet: see action status.\n");
    buf_str(&b, "The program lives in src/; android/ and apple/ hold the app shells, which only call platform_describe().");
    snprintf(out, cap, "%s", b.p);
    free(b.p); free(h);
}

/* ---- inspect: o formato do arquivo pelo cabecalho ---- */
static uint32_t tg_u32(const unsigned char *p, int be) { return be ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3] : ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0]; }
static uint32_t tg_u16(const unsigned char *p, int be) { return be ? ((uint32_t)p[0] << 8) | p[1] : ((uint32_t)p[1] << 8) | p[0]; }
static int tg_find(const unsigned char *b, size_t n, const char *s) { const size_t l = strlen(s); for (size_t i = 0; i + l <= n; i++) if (b[i] == (unsigned char)s[0] && !memcmp(b + i, s, l)) return 1; return 0; }
static const char *tg_macho_cpu(uint32_t c) { return c == 0x0100000C ? "arm64" : c == 0x01000007 ? "x86_64" : c == 12 ? "armv7" : "other"; }
/* os e arch: palavras dos alvos ("linux", "arm64"); desc: a frase. 1 se reconheceu */
static int tg_inspect(const char *path, char *os, char *arch, char *desc, size_t cap) {
    os[0] = arch[0] = 0;
    FILE *f = fopen(path, "rb"); if (!f) { snprintf(desc, cap, "error: cannot open %s (%s)", path, strerror(errno)); return 0; }
    static unsigned char b[262144]; const size_t n = fread(b, 1, sizeof b, f);
    const char *kind = "file";
    int ok = 0;
    if (n >= 64 && !memcmp(b, "\x7f" "ELF", 4)) {
        const int is64 = b[4] == 2, be = b[5] == 2; const uint32_t ty = tg_u16(b + 16, be), m = tg_u16(b + 18, be);
        const size_t po = is64 ? (size_t)tg_u32(b + 32, be) : (size_t)tg_u32(b + 28, be), pe = tg_u16(b + (is64 ? 54 : 42), be), pn = tg_u16(b + (is64 ? 56 : 44), be);
        char interp[80] = ""; int android = 0, dyn = 0;
        for (size_t i = 0; i < pn && po + (i + 1) * pe <= n && pe >= 32; i++) {
            const unsigned char *p = b + po + i * pe; const uint32_t pt = tg_u32(p, be);
            const size_t off = is64 ? tg_u32(p + 8, be) : tg_u32(p + 4, be), sz = is64 ? tg_u32(p + 32, be) : tg_u32(p + 16, be);
            if (pt == 2) dyn = 1;
            if (off >= n || sz > n - off) continue;
            if (pt == 3) snprintf(interp, sizeof interp, "%.*s", (int)(sz < 79 ? sz : 79), (const char *)b + off);
            if (pt == 4 && tg_find(b + off, sz, "Android")) android = 1;
        }
        if (strstr(interp, "/system/bin/linker")) android = 1;
        snprintf(os, 16, "%s", android ? "android" : "linux");
        snprintf(arch, 16, "%s", m == 183 ? "arm64" : m == 62 ? "x86_64" : m == 40 ? "armv7" : m == 3 ? "x86" : m == 243 ? "riscv" : "other");
        kind = ty == 1 ? "object file" : ty == 2 || interp[0] ? "program" : ty == 3 && !dyn ? "program" : "shared library";
        snprintf(desc, cap, "%s: ELF, %s %s %s%s%s%s", path, android ? "Android" : "Linux", arch, kind, interp[0] ? ", loader " : ty == 2 ? ", static" : "", interp,
                 ty == 1 && !android ? " (an object does not say Android or Linux)" : "");
        ok = 1;
    } else if (n >= 64 && b[0] == 'M' && b[1] == 'Z') {
        const size_t pe = tg_u32(b + 60, 0);
        if (pe < n && n - pe > 96 && !memcmp(b + pe, "PE\0\0", 4)) {
            const uint32_t m = tg_u16(b + pe + 4, 0), ch = tg_u16(b + pe + 22, 0), sub = tg_u16(b + pe + 24 + 68, 0);
            snprintf(os, 16, "windows"); snprintf(arch, 16, "%s", m == 0x8664 ? "x86_64" : m == 0xAA64 ? "arm64" : m == 0x14c ? "x86" : "other");
            snprintf(desc, cap, "%s: PE, Windows %s %s", path, arch, ch & 0x2000 ? "DLL" : sub == 2 ? "program with windows" : sub == 3 ? "console program" : "program");
            ok = 1;
        }
    } else if (n >= 32 && (tg_u32(b, 0) == 0xFEEDFACF || tg_u32(b, 0) == 0xFEEDFACE)) {
        const int is64 = tg_u32(b, 0) == 0xFEEDFACF; const uint32_t nc = tg_u32(b + 16, 0), ty = tg_u32(b + 12, 0);
        const char *pl = "macos"; size_t o = is64 ? 32 : 28;
        for (uint32_t i = 0; i < nc && o + 16 <= n; i++) {
            const uint32_t c = tg_u32(b + o, 0), sz = tg_u32(b + o + 4, 0);
            if (c == 0x32) { const uint32_t p = tg_u32(b + o + 8, 0); pl = p == 1 ? "macos" : p == 2 ? "ios" : p == 7 ? "ios-sim" : "other"; }      /* LC_BUILD_VERSION */
            else if (c == 0x25) pl = "ios";                                                                                                            /* LC_VERSION_MIN_IPHONEOS */
            if (sz < 8 || sz > n - o) break;
            o += sz;
        }
        snprintf(os, 16, "%s", pl); snprintf(arch, 16, "%s", tg_macho_cpu(tg_u32(b + 4, 0)));
        snprintf(desc, cap, "%s: Mach-O, %s %s %s", path, !strcmp(pl, "macos") ? "macOS" : !strcmp(pl, "ios") ? "iOS device" : !strcmp(pl, "ios-sim") ? "iOS simulator" : "Apple", arch, ty == 2 ? "program" : ty == 6 ? "shared library" : ty == 1 ? "object file" : "file");
        ok = 1;
    } else if (n >= 48 && tg_u32(b, 1) == 0xCAFEBABE && tg_u32(b + 4, 1) > 0 && tg_u32(b + 4, 1) < 20) {      /* o .class do Java tem a versao aqui, sempre 45 ou mais */
        snprintf(os, 16, "macos"); snprintf(arch, 16, "universal");
        size_t l = (size_t)snprintf(desc, cap, "%s: Mach-O universal:", path);
        for (uint32_t i = 0; i < tg_u32(b + 4, 1) && 8 + (i + 1) * 20 <= n && l < cap; i++) l += (size_t)snprintf(desc + l, cap - l, " %s", tg_macho_cpu(tg_u32(b + 8 + i * 20, 1)));
        ok = 1;
    } else if (n >= 30 && !memcmp(b, "PK\3\4", 4)) {
        size_t tn = n;                                   /* o indice do ZIP fica no fim */
        const int andr = tg_find(b, n, "AndroidManifest.xml") || (fseek(f, -(long)sizeof b, SEEK_END) == 0 && (tn = fread(b, 1, sizeof b, f)) > 0 && tg_find(b, tn, "AndroidManifest.xml"));
        if (andr) {
            static const char *const abi[] = {"arm64-v8a", "armeabi-v7a", "x86_64"};
            snprintf(os, 16, "android"); snprintf(arch, 16, "%s", tg_find(b, tn, "lib/arm64-v8a/") ? "arm64" : "");
            size_t l = (size_t)snprintf(desc, cap, "%s: APK, Android package%s", path, tg_find(b, tn, "APK Sig Block 42") ? ", signed" : ", no v2 signature found"); int k = 0;
            for (int i = 0; i < 3 && l < cap; i++) { char s[40]; snprintf(s, sizeof s, "lib/%s/", abi[i]); if (tg_find(b, tn, s)) l += (size_t)snprintf(desc + l, cap - l, "%s%s", k++ ? ", " : ", native code for ", abi[i]); }
            ok = 1;
        }
    } else if (n >= 8 && !memcmp(b, "!<arch>\n", 8)) { snprintf(desc, cap, "%s: static library (.a); inspect one of its objects (ar x) to see the system", path); fclose(f); return 1; }
    fclose(f);
    if (!ok) snprintf(desc, cap, "%s: not a program or library of these systems%s", path, n > 2 && b[0] == '#' && b[1] == '!' ? " (it is a script)" : "");
    return ok;
}

/* ---- try: compila de verdade o projeto minimo ---- */
static void tg_try(const char *want, const char *lang, char *out, size_t cap) {
    TgHave *h = (TgHave *)malloc(sizeof *h); tg_have(h);
    Buf b = {0}; int ran = 0, bad = 0, known = 0; char ln[3000];
    const int only = lang && *lang ? (!strcasecmp(lang, "rust") ? TGF_RUST : !strcasecmp(lang, "c") ? TGF_C : -1) : 0;
    if (only < 0) { snprintf(out, cap, "error: lang must be c or rust"); free(h); return; }
    const char *td = getenv("TMPDIR"); if (!td || !*td) td = "/tmp";
    char top[900]; snprintf(top, sizeof top, "%.800s/katana-targets-XXXXXX", td);
    if (!mkdtemp(top)) { snprintf(out, cap, "error: cannot create a temporary folder in %s", td); free(h); return; }
    for (int k = TGF_C; k <= TGF_RUST; k++) {
        if (only && only != k) continue;
        char dir[1000], qd[2100], err[600]; snprintf(dir, sizeof dir, "%s/%s", top, k == TGF_C ? "c" : "rust");
        int wrote = 0;
        for (int i = 0; i < TG_N; i++) {
            if (!tg_match(h, &g_tg[i], want)) continue;
            known++;
            TgState s; tg_state(h, &g_tg[i], &s);
            if ((k == TGF_C ? s.c : s.r) != 2) {
                if (want && *want && strcasecmp(want, "all")) { snprintf(ln, sizeof ln, "skip %-4s %-15s missing: %s\n", k == TGF_C ? "C" : "Rust", g_tg[i].id, k == TGF_C ? s.cmiss : s.rmiss); buf_str(&b, ln); }
                continue;
            }
            if (!wrote && !tg_write(dir, k, "hello", 1, err, sizeof err)) { snprintf(ln, sizeof ln, "%s\n", err); buf_str(&b, ln); bad++; break; }
            wrote = 1;
            const int nat = g_tg[i].os == h->host_os && !strcmp(g_tg[i].arch, h->host_arch);
            if (!shq(dir, qd, sizeof qd)) break;
            char cmd[2600]; int rc = 0;
            snprintf(cmd, sizeof cmd, "cd %s && sh build.sh %s%s 2>&1", qd, g_tg[i].id, nat ? " run" : "");
            char *o = run_collect(cmd, 300, 60000, &rc);
            char file[1400], os[16], arch[16], desc[1700]; ran++;
            snprintf(file, sizeof file, "%s/dist/%s/hello%s", dir, g_tg[i].id, g_tg[i].os == TGO_WINDOWS ? ".exe" : !strcmp(g_tg[i].id, "android-apk") ? ".apk" : g_tg[i].os == TGO_IOS ? ".app/hello" : "");
            const int seen = tg_inspect(file, os, arch, desc, sizeof desc);
            const char *const wos = strcmp(g_tg[i].id, "ios-sim-arm64") ? TG_OSN[g_tg[i].os] : "ios-sim";
            const int good = rc == 0 && seen && !strcmp(os, wos) && !strcmp(arch, g_tg[i].arch) && (!nat || (o && strstr(o, "hello from ")));
            const char *d2 = strstr(desc, ": ");
            if (good) snprintf(ln, sizeof ln, "ok   %-4s %-15s %s%s\n", k == TGF_C ? "C" : "Rust", g_tg[i].id, d2 ? d2 + 2 : desc, nat ? "; it ran" : "; not run");
            else { bad++; const char *t = o ? tail_lines(o, strlen(o), 8, 1500) : ""; snprintf(ln, sizeof ln, "FAIL %-4s %-15s exit code %d%s%s\n%s\n", k == TGF_C ? "C" : "Rust", g_tg[i].id, rc, rc == 0 && d2 ? ", wrong result: " : "", rc == 0 && d2 ? d2 + 2 : "", t); }
            buf_str(&b, ln); free(o);
        }
    }
    ex_rmtree(top);
    if (!known) { char kn[400]; tg_known(kn, sizeof kn); snprintf(out, cap, "error: unknown target \"%.60s\". Targets: %s", want ? want : "", kn); }
    else if (!ran && !bad) snprintf(out, cap, "%sNothing was compiled: no matching target is ready (action status says what is missing).", b.p ? b.p : "");
    else snprintf(out, cap, "%s%d compiled, %d failed.", b.p ? b.p : "", ran - bad < 0 ? 0 : ran - bad, bad);
    free(b.p); free(h);
}

static void tg_action(const char *action, const char *target, const char *lang, const char *path, const char *name, char *out, size_t cap) {
    if (!action || !*action) action = "status";
    if (!strcmp(action, "status") || !strcmp(action, "show")) {
        if (!strcmp(action, "show") && (!target || !*target)) { snprintf(out, cap, "error: show needs target (linux, windows, macos, android, ios, or one id of action status)"); return; }
        TgHave *h = (TgHave *)malloc(sizeof *h); Buf b = {0}; tg_have(h);
        if (action[1] == 't') tg_status(h, target, &b); else tg_show(h, target, &b);
        while (b.n && b.p[b.n - 1] == '\n') b.p[--b.n] = 0;
        snprintf(out, cap, "%s", b.p ? b.p : "");
        free(b.p); free(h);
    } else if (!strcmp(action, "new")) tg_new(lang, path, name, 0, out, cap);
    else if (!strcmp(action, "ci")) tg_new(lang, path, name, 1, out, cap);
    else if (!strcmp(action, "try")) tg_try(target, lang, out, cap);
    else if (!strcmp(action, "inspect")) {
        char os[16], arch[16];
        if (!path || !*path) snprintf(out, cap, "error: inspect needs path (the file)");
        else tg_inspect(path, os, arch, out, cap);
    } else snprintf(out, cap, "error: unknown action \"%.40s\": use status, show, new, try, ci or inspect", action);
}
static void ct_targets(const char *js, const char *end, char *out, size_t cap) {
    char *a = ct_str(js, end, "action"), *t = ct_str(js, end, "target"), *l = ct_str(js, end, "lang"), *p = ct_str(js, end, "path"), *n = ct_str(js, end, "name");
    tg_action(a, t, l, p, n, out, cap);
    free(a); free(t); free(l); free(p); free(n);
}
/* katana targets [status [ALVO] | show ALVO | new c|rust PASTA [NOME] | try [ALVO] [c|rust] | ci [PASTA] | inspect ARQ] */
static int targets_cli(int argc, char **argv) {
    static char out[65536];
    const char *a = argc > 0 ? argv[0] : "status", *x = argc > 1 ? argv[1] : NULL, *y = argc > 2 ? argv[2] : NULL, *z = argc > 3 ? argv[3] : NULL;
    if (!strcmp(a, "--help") || !strcmp(a, "-h") || !strcmp(a, "help")) {
        printf("usage: katana targets [status [TARGET]]          what this machine can compile, by target\n"
               "       katana targets show TARGET                compiler, commands and what is missing\n"
               "       katana targets new c|rust FOLDER [NAME]   a minimal project that builds for every target\n"
               "       katana targets try [TARGET] [c|rust]      compile it for real, in a temporary folder\n"
               "       katana targets ci [FOLDER]                workflow that builds everything on hosted machines\n"
               "       katana targets inspect FILE               which system and processor a binary is for\n");
        return 0;
    }
    if (!strcmp(a, "new")) tg_action(a, NULL, x, y, z, out, sizeof out);
    else if (!strcmp(a, "ci") || !strcmp(a, "inspect")) tg_action(a, NULL, NULL, x, NULL, out, sizeof out);
    else if (!strcmp(a, "try")) { const int l1 = x && (!strcmp(x, "c") || !strcmp(x, "rust")); tg_action(a, l1 ? NULL : x, l1 ? x : y, NULL, NULL, out, sizeof out); }
    else tg_action(a, x, NULL, NULL, NULL, out, sizeof out);
    const int bad = !strncmp(out, "error:", 6) || (!strcmp(a, "try") && !strstr(out, ", 0 failed"));
    fprintf(bad && !strncmp(out, "error:", 6) ? stderr : stdout, "%s\n", out);
    return bad;
}
#else
static void ct_targets(const char *js, const char *end, char *out, size_t cap) {
    (void)js; (void)end;
    snprintf(out, cap, "error: Targets does not run on Windows yet; the guide is docs/targets.md");
}
static int targets_cli(int argc, char **argv) {
    (void)argc; (void)argv;
    fprintf(stderr, "katana targets does not run on Windows yet; the guide is docs/targets.md\n");
    return 1;
}
#endif
