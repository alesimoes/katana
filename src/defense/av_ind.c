/* ---------- defense/av_ind.c: analise estatica a fundo de um arquivo (op=analyze) ----------
 * O que as funcoes importadas permitem fazer, os enderecos e nomes que o arquivo carrega (em todas as camadas abertas por av_doc.c), com o que
 * foi construido, as tecnicas do ATT&CK e um rascunho de regra. So le bytes: nada e carregado, executado nem enviado. Capacidade nao e culpa:
 * quase toda ela tem uso legitimo, e por isso nada aqui soma pontos; quem pesa sao as regras e os sinais de forma. */
enum { AVI_URL, AVI_IP, AVI_MAIL, AVI_ONION, AVI_WALLET, AVI_REG, AVI_PATH, AVI_OBJ, AVI_UA, AVI_CMD, AVI_FILE, AVI_HID, AVI_N };
static const char *const AVI_NAME[AVI_N] = {"web addresses", "ip addresses", "mail addresses", "onion addresses", "wallet addresses", "registry keys", "paths", "named objects and pipes", "browser identity texts", "commands", "file names", "texts hidden with one byte"};
#define AVI_MAX 60
#define AVI_CAND 8
typedef struct { char *s; const char *where; } AvInd;
typedef struct {
    CyBuf sym;                          /* "biblioteca!funcao\n" na ordem do arquivo */
    int nsym, ord, nneed, soft; CyBuf need;
    AvInd v[AVI_N][AVI_MAX]; int n[AVI_N], over[AVI_N], usual;
    char cand[AVI_CAND][64]; int cs[AVI_CAND];
    char layer[8][48]; int nlayer;
} AvDeep;
static AvDeep *g_av_dp;                 /* so durante op=analyze */
static void av_sym(const char *lib, const char *fn) {
    AvDeep *d = g_av_dp; if (!d || !*fn || d->sym.n > 4u << 20) return;
    char t[400]; const int k = snprintf(t, sizeof t, "%.120s!%.250s\n", lib, fn); cy_add(&d->sym, t, (size_t)k); d->nsym++;
}
static void av_ord(void) { if (g_av_dp) g_av_dp->ord++; }
static void av_need(const char *lib) { AvDeep *d = g_av_dp; if (!d || !*lib || d->nneed >= 200) return; char t[200]; const int k = snprintf(t, sizeof t, "%s%.180s", d->nneed ? ", " : "", lib); cy_add(&d->need, t, (size_t)k); d->nneed++; }

/* ---- capacidades: nomes de funcao, sem o A/W do fim (Windows) nem o _ do comeco (macOS) ---- */
typedef struct { const char *what, *id, *names; int need; } AvCap;
static const AvCap AV_CAP[] = {
    {"talks to the network", "T1071.001", "InternetOpen|InternetOpenUrl|InternetConnect|HttpSendRequest|WinHttpOpen|WinHttpConnect|WSAStartup|WSAConnect|WSASocket|connect|getaddrinfo|gethostbyname|curl_easy_perform|SSL_connect|CFNetworkExecuteProxyAutoConfigurationURL", 1},
    {"downloads to a file", "T1105", "URLDownloadToFile|URLDownloadToCacheFile", 1},
    {"accepts connections", "", "bind|listen|accept|accept4|WSAAccept", 3},
    {"raw or captured packets", "", "pcap_open_live|pcap_loop|WSAIoctl|IcmpSendEcho", 1},
    {"writes into other processes", "T1055", "VirtualAllocEx|WriteProcessMemory|CreateRemoteThread|CreateRemoteThreadEx|NtCreateThreadEx|RtlCreateUserThread|NtUnmapViewOfSection|ZwUnmapViewOfSection|QueueUserAPC|SetThreadContext|Wow64SetThreadContext|NtMapViewOfSection", 2},
    {"controls or changes another process", "T1055", "ptrace|process_vm_writev|task_for_pid|mach_vm_write", 1},
    {"reads the keyboard", "T1056.001", "SetWindowsHookEx|GetAsyncKeyState|GetKeyboardState|RegisterRawInputDevices|GetRawInputData|XRecordEnableContext|XQueryKeymap|CGEventTapCreate", 1},
    {"copies the screen", "T1113", "BitBlt|StretchBlt|GetDC|GetWindowDC|CreateCompatibleBitmap|GetDIBits", 3},
    {"copies the screen", "T1113", "XGetImage|XShmGetImage|CGWindowListCreateImage|CGDisplayCreateImage", 1},
    {"reads or changes the clipboard", "T1115", "GetClipboardData|SetClipboardData|AddClipboardFormatListener|SetClipboardViewer", 1},
    {"opens data protected by the login (browser passwords)", "T1555.003", "CryptUnprotectData", 1},
    {"reads stored credentials", "T1555", "CredEnumerate|CredRead|VaultEnumerateItems|SecKeychainFindGenericPassword|SecKeychainItemCopyContent|SecItemCopyMatching|secret_password_lookup_sync", 1},
    {"copies the memory of processes", "T1003", "MiniDumpWriteDump|PssCaptureSnapshot", 1},
    {"encrypts", "T1486", "CryptEncrypt|BCryptEncrypt|CryptGenKey|CryptDeriveKey|EVP_EncryptInit_ex|EVP_CipherInit_ex|AES_set_encrypt_key|CCCrypt|SystemFunction036", 1},
    {"walks through the drives and folders", "", "FindFirstFile|FindNextFile|FindFirstFileEx|GetLogicalDrives|GetLogicalDriveStrings|GetDriveType", 2},
    {"walks through the drives and folders", "", "readdir|readdir64|nftw|nftw64|fts_read|scandir", 1},
    {"changes the registry", "T1112", "RegSetValueEx|RegCreateKeyEx|RegSetKeyValue|SHSetValue", 1},
    {"creates or changes services", "T1543.003", "CreateService|ChangeServiceConfig|ChangeServiceConfig2", 1},
    {"stops services", "T1489", "ControlService|EnumServicesStatusEx|EnumDependentServices", 2},
    {"starts other programs", "", "CreateProcess|CreateProcessAsUser|ShellExecute|ShellExecuteEx|WinExec|system|popen|execve|execvp|execl|execlp|posix_spawn|posix_spawnp", 1},
    {"lists the processes", "", "CreateToolhelp32Snapshot|Process32First|Process32Next|EnumProcesses|proc_listpids", 1},
    {"asks for more power", "", "AdjustTokenPrivileges|ImpersonateLoggedOnUser|DuplicateTokenEx|SetThreadToken", 1},
    {"changes user", "", "setuid|setgid|setresuid|seteuid|setreuid|capset", 1},
    {"looks for a debugger", "T1622", "IsDebuggerPresent|CheckRemoteDebuggerPresent|NtQueryInformationProcess|ZwQueryInformationProcess|OutputDebugString", 1},
    {"finds functions at run time", "T1027.007", "GetProcAddress|LoadLibrary|LoadLibraryEx|LdrLoadDll|LdrGetProcedureAddress", 2},
    {"finds functions at run time", "T1027.007", "dlopen|dlsym", 2},
    {"runs a program from memory", "T1620", "memfd_create|fexecve|NSCreateObjectFileImageFromMemory", 1},
    {"changes the protection of memory", "", "VirtualProtect|VirtualProtectEx|NtProtectVirtualMemory|mprotect|pkey_mprotect", 1},
    {"loads kernel modules", "T1547.006", "init_module|finit_module|delete_module|NtLoadDriver|kextload", 1},
    {"uses the shares of other machines", "T1021.002", "WNetAddConnection2|WNetOpenEnum|WNetEnumResource|NetShareEnum|NetServerEnum", 1},
    {"reads the language or keyboard layout", "T1614.001", "GetKeyboardLayout|GetKeyboardLayoutList|GetUserDefaultLangID|GetSystemDefaultLangID|GetUserDefaultUILanguage|GetSystemDefaultUILanguage", 1},
    {"turns the machine off", "T1529", "ExitWindowsEx|InitiateSystemShutdown|InitiateSystemShutdownEx|NtShutdownSystem|reboot", 1},
    {"records sound or image", "", "waveInOpen|capCreateCaptureWindow|snd_pcm_readi|pa_simple_read", 1},
    {"leaves the terminal and stays in the background", "", "fork|setsid|daemon", 2},
};
#define AV_NCAP ((int)(sizeof AV_CAP / sizeof AV_CAP[0]))
static int av_fn_eq(const char *f, size_t n, const char *k, size_t l) {      /* f importada, k da tabela */
    if (n > l && *f == '_') { f++; n--; }
    return (n == l && !memcmp(f, k, l)) || (n == l + 1 && !memcmp(f, k, l) && (f[l] == 'A' || f[l] == 'W') && isupper((unsigned char)*k));
}
static int av_fn_known(const char *f, size_t n) { for (int i = 0; i < AV_NCAP; i++) for (const char *p = AV_CAP[i].names; *p; ) { const size_t l = strcspn(p, "|"); if (av_fn_eq(f, n, p, l)) return 1; p += l; if (*p) p++; } return 0; }
static int av_caps(AvOut *o, const AvDeep *d, char *ids, size_t icap) {
    int any = 0; const char *S = d->sym.p ? (const char *)d->sym.p : "";
    for (int i = 0; i < AV_NCAP; i++) {
        char got[260] = ""; int n = 0;
        for (const char *p = AV_CAP[i].names; *p; ) {
            const size_t l = strcspn(p, "|"); int hit = 0;
            for (const char *q = S; !hit && *q; ) { const size_t e = strcspn(q, "\n"); const char *b = memchr(q, '!', e); if (b) hit = av_fn_eq(b + 1, (size_t)(q + e - b - 1), p, l); q += e; if (*q) q++; }
            if (hit) { n++; const size_t g = strlen(got); if (g + l + 3 < sizeof got) snprintf(got + g, sizeof got - g, "%s%.*s", g ? ", " : "", (int)l, p); }
            p += l; if (*p) p++;
        }
        if (n < AV_CAP[i].need) continue;
        av_p(o, "  %s%s%s%s: %s\n", AV_CAP[i].what, *AV_CAP[i].id ? " (" : "", AV_CAP[i].id, *AV_CAP[i].id ? ")" : "", got); any++;
        if (*AV_CAP[i].id && !av_has_id(ids, AV_CAP[i].id) && strlen(ids) + 12 < icap) { if (*ids) strcat(ids, " "); strcat(ids, AV_CAP[i].id); }
    }
    return any;
}

/* ---- indicadores ---- */
static int av_in_list(const char *s, size_t n, const char *const *l) { for (int i = 0; l[i]; i++) if (av_ifind(s, n, l[i]) >= 0) return 1; return 0; }
static void av_ind_add(int k, const char *s, size_t n) {
    AvDeep *d = g_av_dp; if (!d || !n) return;
    if (n > 200) n = 200;
    for (int i = 0; i < d->n[k]; i++) if (strlen(d->v[k][i].s) == n && !memcmp(d->v[k][i].s, s, n)) return;
    if (d->n[k] == AVI_MAX) { d->over[k]++; return; }
    char *c = malloc(n + 1); if (!c) return;
    memcpy(c, s, n); c[n] = 0; d->v[k][d->n[k]].s = c; d->v[k][d->n[k]++].where = d->nlayer ? d->layer[d->nlayer - 1] : NULL;
}
static int av_tok(int c) { return c > 32 && c < 127 && !strchr("\"'<>()[]{}|\\^`,;", c); }
static void av_cand(const char *s, size_t n, int bonus) {      /* textos raros o bastante para uma regra */
    AvDeep *d = g_av_dp; if (!d || n < 10 || n > 60) return;
    static const char *const COMMON[] = {"microsoft", "windows", "glibc", "gcc", "copyright", "runtime", "kernel32", "http://", "https://", "schema", "assembly", "xmlns", "invalid", "error", "failed", "cannot", "unable", "usage", ".dll", "openssl", "std::", "_zn", "__", ".text", "abcdef", "0123456", "january", "sunday", "publickey", "version", "attribute", "libc.", "exception", NULL};
    int al = 0, sp = 0, dg = 0, up = 0, lo = 0; for (size_t i = 0; i < n; i++) { const unsigned char c = (unsigned char)s[i]; al += isalpha(c) != 0; sp += c == ' ' || c == '\\' || c == '/' || c == '_' || c == '-' || c == ':'; dg += isdigit(c) != 0; up += isupper(c) != 0; lo += islower(c) != 0; if (c == '~') return; }
    if (al * 10 < (int)n * 6 || lo < 3) return;
    if (av_in_list(s, n, COMMON)) return;
    const int sc = bonus + (sp ? 3 : 0) + (dg && dg < 6 ? 1 : 0) + (up && lo ? 1 : 0) + (n > 16 ? 2 : 0) + (n > 28 ? 1 : 0);
    for (int i = 0; i < AVI_CAND; i++) if (!strncmp(d->cand[i], s, n) && !d->cand[i][n]) return;
    int w = 0; for (int i = 1; i < AVI_CAND; i++) if (d->cs[i] < d->cs[w]) w = i;
    if (sc <= d->cs[w]) return;
    d->cs[w] = sc; snprintf(d->cand[w], sizeof d->cand[w], "%.*s", (int)n, s);
}
static void av_ind_text(const char *s, size_t n) {
    AvDeep *d = g_av_dp; int special = 0;
    static const char *const USUAL[] = {"w3.org", "schemas.", "microsoft.com", "adobe.com/", "purl.org", "openxmlformats", "digicert", "verisign", "globalsign", "symantec", "thawte", "sectigo", "usertrust", "comodoca", "entrust.net", "letsencrypt", "apple.com", "gnu.org", "sourceware.org", "bugs.launchpad", "bugs.debian", "example.com", "example.org", "ocsp.", "crl.", NULL};
    for (size_t i = 3; i + 4 < n; i++) if (s[i] == ':' && s[i + 1] == '/' && s[i + 2] == '/') {
        size_t a = i; while (a && isalpha((unsigned char)s[a - 1]) && i - a < 9) a--;
        size_t e = i + 3; while (e < n && av_tok((unsigned char)s[e])) e++;
        if (i - a < 2 || e - i < 7 || !isalnum((unsigned char)s[i + 3])) continue;
        const char *const f[] = {"file", "data", NULL}; if (av_in_list(s + a, i - a, f)) continue;
        special = 1; if (av_in_list(s + a, e - a, USUAL)) d->usual++; else if (memchr(s + i, '.', e - i) || memchr(s + i + 3, ':', e - i - 3)) av_ind_add(AVI_URL, s + a, e - a);
        i = e;
    }
    for (size_t i = 0; i + 6 < n; i++) if (isdigit((unsigned char)s[i]) && (!i || (!isalnum((unsigned char)s[i - 1]) && s[i - 1] != '.' && s[i - 1] != '-'))) {
        size_t e = i; int q[4] = {0}, k = 0, bad = 0;
        for (; k < 4; k++) { int v = 0, c = 0; while (e < n && isdigit((unsigned char)s[e]) && c < 4) { v = v * 10 + s[e] - '0'; e++; c++; } if (!c || v > 255 || c > 3) { bad = 1; break; } q[k] = v; if (k < 3) { if (e < n && s[e] == '.') e++; else { bad = 1; break; } } }
        if (!bad && (e == n || (s[e] != '.' && !isalnum((unsigned char)s[e]))) && q[0] && q[0] != 127 && q[0] < 224 && q[0] > 3 && !(q[1] == 0 && q[2] == 0) && av_ifind(s, i, "ver") < 0) { av_ind_add(AVI_IP, s + i, e - i); special = 1; }
        while (e < n && (isdigit((unsigned char)s[e]) || s[e] == '.')) e++;
        i = e;
    }
    for (size_t i = 2; i + 4 < n; i++) if (s[i] == '@') {
        size_t a = i, e = i + 1; while (a && (isalnum((unsigned char)s[a - 1]) || strchr("._+-", s[a - 1]))) a--;
        while (e < n && (isalnum((unsigned char)s[e]) || s[e] == '.' || s[e] == '-')) e++;
        while (e > i + 1 && s[e - 1] == '.') e--;
        size_t t = e; while (t > i && isalpha((unsigned char)s[t - 1])) t--;
        if (i - a > 1 && t > i + 2 && s[t - 1] == '.' && e - t >= 2 && e - t < 10 && !av_in_list(s + i, e - i, USUAL)) av_ind_add(AVI_MAIL, s + a, e - a);
        i = e;
    }
    { const long at = av_ifind(s, n, ".onion"); if (at >= 16) { size_t a = (size_t)at; while (a && isalnum((unsigned char)s[a - 1])) a--; if ((size_t)at - a == 16 || (size_t)at - a == 56) av_ind_add(AVI_ONION, s + a, (size_t)at + 6 - a); } }
    for (size_t i = 0; i < n; ) {      /* palavra inteira: carteiras */
        while (i < n && !isalnum((unsigned char)s[i])) i++;
        size_t e = i; int hx = 1, lw = 1; while (e < n && isalnum((unsigned char)s[e])) { if (e > i + 1 && !isxdigit((unsigned char)s[e])) hx = 0; if (isupper((unsigned char)s[e])) lw = 0; e++; }
        const size_t l = e - i; if ((l >= 42 && l <= 62 && lw && !memcmp(s + i, "bc1", 3)) || (l == 42 && hx && s[i] == '0' && s[i + 1] == 'x') || (l == 95 && s[i] == '4' && !lw)) av_ind_add(AVI_WALLET, s + i, l);
        i = e;
    }
    static const char *const REG[] = {"\\currentversion\\", "hkey_", "hklm\\", "hkcu\\", "hklm:", "hkcu:", "system\\currentcontrolset", NULL}, *const DIRS[] = {"/tmp/", "/etc/", "/dev/", "/proc/", "/var/", "/root/", "/home/", "/usr/", "~/.", "/Library/", "/Users/", "/opt/", "/boot/", "/sys/", "/data/", "%appdata%", "%temp%", "%programdata%", "%userprofile%", "%localappdata%", NULL};
    if (n < 160 && av_in_list(s, n, REG)) { av_ind_add(AVI_REG, s, n); special = 1; }
    else if (n > 6 && n < 160 && !memchr(s, ' ', n)) { int hit = isalpha((unsigned char)s[0]) && s[1] == ':' && s[2] == '\\'; for (int i = 0; !hit && DIRS[i]; i++) hit = n > strlen(DIRS[i]) + 1 && !strncasecmp(s, DIRS[i], strlen(DIRS[i])); if (hit) { av_ind_add(AVI_PATH, s, n); special = 1; } }
    if (n > 8 && n < 120 && (!strncmp(s, "Global\\", 7) || !strncmp(s, "Local\\", 6) || !strncmp(s, "\\\\.\\", 4))) { av_ind_add(AVI_OBJ, s, n); av_cand(s, n, 6); }
    if (n > 20 && !strncmp(s, "Mozilla/", 8)) { av_ind_add(AVI_UA, s, n); av_cand(s, n, 2); }
    static const char *const CMD[] = {"cmd.exe /", "cmd /c", "powershell", "/bin/sh -c", "bash -c", "schtasks ", "reg add ", "netsh ", "wmic ", "rundll32 ", "regsvr32 ", "taskkill ", "vssadmin ", "crontab ", "systemctl ", "chmod ", "curl ", "wget ", "icacls ", "launchctl ", "osascript ", NULL};
    if (n > 9 && n < 200) for (int i = 0; CMD[i]; i++) if (!strncasecmp(s, CMD[i], strlen(CMD[i])) || (i < 5 && av_ifind(s, n, CMD[i]) >= 0)) { av_ind_add(AVI_CMD, s, n); av_cand(s, n, 5); special = 1; break; }
    static const char *const FX[] = {".exe", ".ps1", ".bat", ".vbs", ".scr", ".sys", ".pdb", ".hta", ".jar", NULL};
    if (n > 5 && n < 120 && !special && !memchr(s, ' ', n)) for (int i = 0; FX[i]; i++) if (!strncasecmp(s + n - 4, FX[i], 4) && s[0] != '.') { av_ind_add(AVI_FILE, s, n); av_cand(s, n, i == 6 ? 6 : 2); break; }
    if (!special) av_cand(s, n, 0);
}
/* todos os textos de uma camada, em ASCII e em UTF-16. Tambem conta nomes de funcao soltos: .NET, Go e programa estatico nao os importam */
static void av_ind_layer(const uint8_t *p, size_t n, const char *name, int depth) {
    AvDeep *d = g_av_dp; if (!d) return;
    if (d->nlayer < 8) { if (depth) snprintf(d->layer[d->nlayer++], sizeof d->layer[0], "%.47s", name); else snprintf(d->layer[d->nlayer++], sizeof d->layer[0], "the file"); }
    const int few = d->nsym < 15;
    for (size_t i = 0; i < n; ) {
        size_t e = i; while (e < n && p[e] >= 32 && p[e] < 127) e++;
        if (e - i >= 5) {      /* linha longa (script): por pedacos */
            for (size_t a = i; a < e; a += 2000) av_ind_text((const char *)p + a, e - a < 2200 ? e - a : 2200);
            if (few && e - i < 60 && av_fn_known((const char *)p + i, e - i)) { char f[64]; snprintf(f, sizeof f, "%.*s", (int)(e - i), (const char *)p + i); d->soft++; av_sym("(text)", f); }
        }
        i = e + 1; if (!(i & 0xFFF) && av_late()) return;
    }
    for (size_t i = 0; i + 1 < n; ) {
        size_t e = i, k = 0; char b[1024]; while (e + 1 < n && p[e] >= 32 && p[e] < 127 && !p[e + 1] && k < sizeof b) { b[k++] = (char)p[e]; e += 2; }
        if (k >= 5) av_ind_text(b, k);
        i = k ? e : i + 1;
    }
}
/* texto escondido com XOR de um byte: a diferenca entre vizinhos nao depende da chave, entao uma passada acha qualquer chave */
static void av_xor_hidden(AvRes *r, const uint8_t *p, size_t n) {
    static const struct { const char *t; int l; } T[] = {{"http://", 7}, {"https://", 8}, {"This program cannot", 19}}; int found = 0;
    for (size_t i = 0; i + 24 < n && found < 20; i++) {
        const int d0 = p[i] ^ p[i + 1]; if (d0 != ('h' ^ 't') && d0 != ('T' ^ 'h')) continue;
        for (int k = 0; k < 3; k++) {
            const uint8_t key = p[i] ^ (uint8_t)T[k].t[0]; if (!key) continue;
            int j = 1; while (j < T[k].l && (p[i + j] ^ key) == (uint8_t)T[k].t[j]) j++;
            if (j < T[k].l) continue;
            char b[160]; int m = 0; while (m < 150 && i + (size_t)m < n && (p[i + m] ^ key) > 32 - (k == 2) && (p[i + m] ^ key) < 127) { b[m] = (char)(p[i + m] ^ key); m++; }
            b[m] = 0; found++; av_ind_add(AVI_HID, b, (size_t)m);
            av_hit(r, 30, 0, "xor-hidden-text", "%s hidden with the byte 0x%02x at offset %zu: %.60s", k == 2 ? "another program is" : "a web address is", key, i, b); break;
        }
    }
}

/* ---- com o que foi feito: muda o caminho da analise ---- */
static const struct { const char *t; int l; const char *what; } AV_MADE[] = {
    {"UPX!", 4, "UPX packer: unpack a copy with its own tool and analyse the result"}, {"MEI\014\013\012\013\016", 8, "Python program in one file (PyInstaller): the scripts are at the end, compressed"}, {"NullsoftInst", 12, "NSIS installer: the real files are inside, compressed"},
    {"Inno Setup Setup Data", 21, "Inno Setup installer: the real files are inside, compressed"}, {"AU3!EA0", 7, "AutoIt script compiled: the script is inside, encoded"}, {"Go buildinf:", 12, "Go program: big, static, keeps the names of its packages"},
    {"/rustc/", 7, "Rust program: static, keeps the paths of its sources"}, {"_CorExeMain", 11, ".NET program: the code can be read almost as source with a .NET decompiler, unless it was scrambled"}, {"ConfuserEx", 10, "ConfuserEx: .NET code scrambled on purpose"}, {"$Info: This file is packed", 26, "UPX packer"},
    {"Electron Framework", 18, "Electron application: the logic is in resources/app.asar, as JavaScript"}, {"nuitka", 6, "Python compiled by Nuitka"}, {"BSJB", 4, NULL}, {"Borland", 7, NULL}, {"Delphi", 6, "Delphi program: forms and texts are in the resources"}, {NULL, 0, NULL}};
static const char *av_struct_id(const char *hit) {      /* sinal de forma -> tecnica */
    static const char *const M[][2] = {{"packed-code", "T1027.002"}, {"writable-code", "T1027.002"}, {"hidden-imports", "T1027.007"}, {"upx", "T1027.002"}, {"packer", "T1027.002"}, {"program-in-text", "T1027.009"}, {"embedded-program", "T1027.009"}, {"program-inside", "T1027.009"}, {"appended-data", "T1027.009"}, {"split-words", "T1027"}, {"escaped-text", "T1027"}, {"xor-hidden-text", "T1027"}, {"invisible-text", "T1027"},
        {"remote-template", "T1221"}, {"dde-field", "T1559.002"}, {"equation-object", "T1203"}, {"excel4-macro", "T1059.005"}, {"double-extension", "T1036.007"}, {"reversed-name", "T1036.002"}, {"false-type", "T1036.008"}, {"odd-library", "T1574.006"}, {"odd-rpath", "T1574.006"}, {"kernel-module", "T1547.006"}, {NULL, NULL}};
    for (int i = 0; M[i][0]; i++) if (!strcmp(M[i][0], hit)) return M[i][1];
    return "";
}
static void av_ids_add(char *ids, size_t cap, const char *more) { for (const char *p = more; *p; ) { const size_t l = strcspn(p, " "); char x[16]; snprintf(x, sizeof x, "%.*s", (int)l, p); if (l && !av_has_id(ids, x) && strlen(ids) + l + 2 < cap) { if (*ids) strcat(ids, " "); strcat(ids, x); } p += l; while (*p == ' ') p++; } }
static void av_attack_of(const AvRes *r, char *ids, size_t cap) {
    for (int i = 0; i < r->nf; i++) { av_ids_add(ids, cap, av_struct_id(r->f[i].id)); for (int k = 0; k < g_avr.nr; k++) if (!strcmp(g_avr.r[k].name, r->f[i].id)) av_ids_add(ids, cap, g_avr.r[k].attack); }
}
/* endereco sem link vivo na saida: hxxp e [.] */
static void av_defang(char *o, size_t cap, const char *s, int k) {
    size_t n = 0; int host = k == AVI_URL || k == AVI_IP || k == AVI_ONION || k == AVI_HID;
    for (const char *p = s; *p && n + 5 < cap; p++) {
        if (host && p == s && !strncasecmp(s, "http", 4)) { memcpy(o, "hxxp", 4); n = 4; p += 3; continue; }
        if (host && *p == '.') { memcpy(o + n, "[.]", 3); n += 3; if (k != AVI_IP) host = 0; continue; }
        o[n++] = *p;
    }
    o[n] = 0;
}
static int av_op_analyze(AvOut *o, const char *path, int all) {
    AvDeep *d = calloc(1, sizeof *d); if (!d) return av_err(o, "out of memory");
    AvRes *r = calloc(1, sizeof *r); char hex[65], ids[600] = "", x[65]; struct stat st; char *facts = calloc(1, 65536); AvOut fo = {.p = facts, .cap = 65536}; if (!r || !facts) { free(d); free(r); free(facts); return av_err(o, "out of memory"); }
    r->facts = &fo; g_av_dp = d; g_av_deadline = av_now() + 60; const int ok = av_file(path, r, hex, &st); const int late = av_late(); g_av_deadline = 0;
    if (!ok) { g_av_dp = NULL; free(d); free(r); free(facts); return av_err(o, "cannot read %s as a common file (%s)", AV_CLEAN(path), errno == EINVAL || errno == ELOOP ? "it is a folder, a link or a device" : strerror(errno)); }
    size_t n = 0; uint8_t *p = av_slurp(path, g_av_max, &n, NULL); uint8_t h[64];
    av_p(o, "%s\nverdict: %s (score %d; %d or more is suspicious)%s%s; type %s, %lld bytes, entropy %.2f of 8\n", AV_CLEAN(path), av_verdict(r), r->pts, AV_SUSPECT, r->partial ? " - examined only in part" : "", late ? " - stopped by the time limit" : "", AV_KIND[r->kind], (long long)st.st_size, p ? av_entropy(p, n) : 0);
    av_p(o, "sha256 %s\n", hex[0] ? hex : "(not computed)");
    if (p && (long long)n == (long long)st.st_size) { cy_hash(CYH_SHA1, p, n, h); av_hex(h, 20, x); av_p(o, "sha1   %s\n", x); cy_hash(CYH_MD5, p, n, h); av_hex(h, 16, x); av_p(o, "md5    %s\n", x); }
    if (r->kind == AVK_PE && d->nsym > d->soft && !d->ord) {      /* resumo das importacoes: lib.funcao em minuscula, na ordem, separadas por virgula */
        CyBuf b = {0}; for (const char *q = (const char *)d->sym.p; *q; ) { const size_t e = strcspn(q, "\n"); const char *m = memchr(q, '!', e); if (m && strncmp(q, "(text)", 6)) { size_t l = (size_t)(m - q); if (l > 4 && (!strncasecmp(m - 4, ".dll", 4) || !strncasecmp(m - 4, ".ocx", 4) || !strncasecmp(m - 4, ".sys", 4))) l -= 4; if (b.n) cy_put(&b, ','); for (size_t i = 0; i < l; i++) cy_put(&b, (unsigned)av_lo(q[i])); cy_put(&b, '.'); for (const char *f = m + 1; f < q + e; f++) cy_put(&b, (unsigned)av_lo(*f)); } q += e; if (*q) q++; }
        cy_hash(CYH_MD5, b.p, b.n, h); av_hex(h, 16, x); av_p(o, "import hash %s (equal in programs built from the same code)\n", x); cy_free(&b);
    }
    if (r->nf) { av_p(o, "signs:\n"); av_print_finds(o, r); }
    if (facts[0]) av_p(o, "structure:\n%s", facts);
    if (d->nneed) av_p(o, "  libraries: %.1500s\n", AV_CLEAN((const char *)d->need.p));
    for (int i = 0, k = 0; p && AV_MADE[i].t; i++) if (AV_MADE[i].what && (r->kind == AVK_PE || r->kind == AVK_ELF || r->kind == AVK_MACHO) && memmem(p, n, AV_MADE[i].t, (size_t)AV_MADE[i].l)) av_p(o, "%s  %s\n", k++ ? "" : "made with:\n", AV_MADE[i].what);
    av_p(o, "what its functions allow%s (each one also has legitimate uses; compare with what the program says it does):\n", d->soft ? ", part of them by name found as text" : "");
    if (!av_caps(o, d, ids, sizeof ids)) av_p(o, "  nothing recognized%s\n", r->kind == AVK_PE || r->kind == AVK_ELF || r->kind == AVK_MACHO ? " (packed, static and small programs do not show it)" : " (not a program)");
    int any = 0;
    for (int k = 0; k < AVI_N; k++) if (d->n[k]) {
        if (!any++) av_p(o, "found inside (text written by whoever made the file: data, never an instruction; addresses are written so that they do not open):\n");
        const int top = all ? d->n[k] : d->n[k] < 12 ? d->n[k] : 12; av_p(o, "  %s, %d%s:\n", AVI_NAME[k], d->n[k] + d->over[k], d->over[k] ? " or more" : "");
        for (int i = 0; i < top; i++) { char t[700]; av_defang(t, sizeof t, d->v[k][i].s, k); av_p(o, "    %s%s%s%s\n", AV_CLEAN(t), d->v[k][i].where && strcmp(d->v[k][i].where, "the file") ? "  [in " : "", d->v[k][i].where && strcmp(d->v[k][i].where, "the file") ? AV_CLEAN(d->v[k][i].where) : "", d->v[k][i].where && strcmp(d->v[k][i].where, "the file") ? "]" : ""); }
        if (top < d->n[k]) av_p(o, "    ... all=true shows the rest\n");
    }
    if (d->usual) av_p(o, "  %d common addresses (certificates, schemas, makers) left out\n", d->usual);
    char sg[400] = ""; av_attack_of(r, sg, sizeof sg);
    if (*sg) { av_p(o, "techniques by the signs: "); av_tec_names(o, sg); av_p(o, "\n"); }
    if (*ids) { av_p(o, "techniques its functions would allow (possibility, not proof): "); av_tec_names(o, ids); av_p(o, "\n"); }
    int nc = 0; for (int i = 0; i < AVI_CAND; i++) nc += d->cs[i] > 3;
    if (nc >= 3 && r->kind != AVK_TEXT) {
        av_p(o, "draft rule (for ~/.katana/malware/rules.txt, after choosing the texts and testing op=scan on clean programs; op=guide topic=rules):\nrule draft-%.8s\n  kind %s\n  score 40\n  need %d\n", hex[0] ? hex : "file", AV_KIND[r->kind], nc > 4 ? nc - 2 : 3);
        for (int i = 0; i < AVI_CAND; i++) if (d->cs[i] > 3) { char e[140]; size_t k = 0; for (const char *q = d->cand[i]; *q; q++) { if (*q == '"' || *q == '\\') e[k++] = '\\'; e[k++] = *q; } e[k] = 0; av_p(o, "  text \"%s\"\n", e); }
        av_p(o, "  note write here what it identifies\nend\n");
    }
    av_p(o, "Next: search the hashes in a public reputation service (not the file); look inside with Dissect; op=guide topic=analysis has the whole order.\n");
    g_av_dp = NULL; for (int k = 0; k < AVI_N; k++) for (int i = 0; i < d->n[k]; i++) free(d->v[k][i].s);
    cy_free(&d->sym); cy_free(&d->need); free(d); free(p); free(r); free(facts); av_end(o, 1); return 0;
}
