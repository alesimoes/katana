/* wincompat.h: nomes POSIX usados pelo codigo comum, sobre a CRT e o Win32. So entra no Windows (base.c).
 * Aqui ficam so traducoes de nome e de assinatura; o que depende de fork, pty, sinais ou sockets POSIX
 * continua sob #ifndef _WIN32 no proprio modulo. */
#ifndef KATANA_WINCOMPAT_H
#define KATANA_WINCOMPAT_H
#include <io.h>
#include <direct.h>
#include <process.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/types.h>
#include <sys/stat.h>

/* nomes curtos que o windows.h toma e que aqui sao variaveis e funcoes comuns */
#undef small
#undef near
#undef far
#undef NEAR                     /* o winsock2.h usa FAR nas macros FD_*, e FAR leva a far */
#undef FAR
#define NEAR
#define FAR
#undef hyper
#undef interface
#undef ERROR
#undef IN
#undef OUT
#undef OPTIONAL
#undef min
#undef max
#undef SendMessage
#undef GetObject
#undef GetMessage
#undef OPAQUE
#undef TRANSPARENT
#undef ABSOLUTE
#undef RELATIVE
#undef DELETE
#undef Yield

typedef intptr_t ssize_t;
typedef int pid_t;
typedef unsigned short mode_t;

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define F_OK 0
#define W_OK 2
#define R_OK 4
#define X_OK 0                 /* a CRT nao tem bit de execucao: vale a existencia */

#define mkdir(p, m) _mkdir(p)
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#define strtok_r strtok_s
#define getpid _getpid
#define fsync _commit
#define usleep(us) Sleep((DWORD)(((us) + 999) / 1000))
#define fdatasync _commit
/* o _isatty da CRT diz sim para qualquer dispositivo de caracteres, e o NUL e um deles: entrada vazia parecia uma pessoa no teclado */
static inline int wc_isatty(int fd) { DWORD m; return _isatty(fd) && GetConsoleMode((HANDLE)_get_osfhandle(fd), &m); }
#define isatty wc_isatty
#define timegm _mkgmtime
#define getuid() 1000            /* sem uid no Windows: nunca 0 (o katana recusa coisas como root) */
#define geteuid() 1000
#define chmod(p, m) wc_chmod(p)  /* sem bits POSIX: quem guarda o arquivo e a ACL da pasta do usuario */
#define fchmod(f, m) ((void)(f), 0)
#define sleep(s) Sleep((DWORD)(s) * 1000)
#define localtime_r(t, o) (localtime_s((o), (t)) ? NULL : (o))
#define gmtime_r(t, o) (gmtime_s((o), (t)) ? NULL : (o))

static inline int setenv(const char *k, const char *v, int over) {
    if (!over && getenv(k)) return 0;
    return _putenv_s(k, v) ? -1 : 0;
}
static inline int unsetenv(const char *k) { return _putenv_s(k, "") ? -1 : 0; }

static inline char *strndup(const char *s, size_t n) {
    const size_t l = strnlen(s, n);
    char *r = (char *)malloc(l + 1);
    if (r) { memcpy(r, s, l); r[l] = 0; }
    return r;
}
static inline void *memmem(const void *h, size_t nh, const void *n, size_t nn) {
    if (!nn) return (void *)h;
    for (size_t i = 0; i + nn <= nh; i++) if (!memcmp((const char *)h + i, n, nn)) return (void *)((const char *)h + i);
    return NULL;
}
static inline char *strcasestr(const char *h, const char *n) {
    const size_t l = strlen(n);
    for (; *h; h++) if (!_strnicmp(h, n, l)) return (char *)h;
    return l ? NULL : (char *)h;
}

/* relogios: QueryPerformanceCounter para o monotonico, tempo de CPU da thread para o outro */
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define CLOCK_THREAD_CPUTIME_ID 3
static inline int clock_gettime(int id, struct timespec *t) {
    if (id == CLOCK_REALTIME) return timespec_get(t, TIME_UTC) ? 0 : -1;
    if (id == CLOCK_THREAD_CPUTIME_ID) {
        FILETIME c, e, k, u;
        if (!GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) return -1;
        const unsigned long long n = (((unsigned long long)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((unsigned long long)u.dwHighDateTime << 32) | u.dwLowDateTime);
        t->tv_sec = (time_t)(n / 10000000ULL); t->tv_nsec = (long)(n % 10000000ULL) * 100;
        return 0;
    }
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    t->tv_sec = (time_t)(c.QuadPart / f.QuadPart);
    t->tv_nsec = (long)((c.QuadPart % f.QuadPart) * 1000000000LL / f.QuadPart);
    return 0;
}

/* ---- arquivos ----
 * Tamanhos: o long do Windows tem 32 bits, e com ele ftell, fseek, lseek e o st_size do stat padrao param em 2 GB (todo modelo passa
 * disso). Aqui tudo e de 64 bits; quem guarda o tamanho num `long` do proprio codigo continua limitado (use long long ou size_t). */
#undef off_t
#define off_t long long
#define ftell _ftelli64
#define fseek _fseeki64
#define ftello _ftelli64
#define fseeko _fseeki64
#define lseek _lseeki64

/* stat com tamanho de 64 bits, data em 100 ns e identidade do arquivo (st_dev, st_ino) */
struct wc_stat { unsigned long long st_dev, st_ino; unsigned st_mode, st_nlink, st_uid, st_gid; long long st_size; struct timespec st_atim, st_mtim, st_ctim; };
#define st_atime st_atim.tv_sec
#define st_mtime st_mtim.tv_sec
#define st_ctime st_ctim.tv_sec
#undef S_IFMT
#undef S_IFDIR
#undef S_IFREG
#undef S_IFCHR
#define S_IFMT 0xF000
#define S_IFDIR 0x4000
#define S_IFREG 0x8000
#define S_IFLNK 0xA000
#define S_IFCHR 0x2000
#define S_IFIFO 0x1000
#define S_IFSOCK 0xC000
#undef S_ISDIR
#undef S_ISREG
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#define S_ISCHR(m) (((m) & S_IFMT) == S_IFCHR)
#define S_ISFIFO(m) (((m) & S_IFMT) == S_IFIFO)
#define S_IXUSR 0100
#define S_ISUID 04000
#define S_ISGID 02000
#define S_ISVTX 01000
#define S_IRUSR 0400
#define S_IWUSR 0200

static inline int wc_err(void) {                /* GetLastError -> errno; devolve -1 */
    switch (GetLastError()) {
        case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: errno = ENOENT; break;
        case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: errno = EACCES; break;
        case ERROR_LOCK_VIOLATION: case ERROR_IO_PENDING: errno = EWOULDBLOCK; break;
        case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: errno = EEXIST; break;
        case 17: errno = EXDEV; break;          /* ERROR_NOT_SAME_DEVICE */
        case 39: case 112: errno = ENOSPC; break;
        case 145: errno = ENOTEMPTY; break;
        case 8: case 14: errno = ENOMEM; break;
        default: errno = EINVAL;
    }
    return -1;
}
/* link simbolico ou juncao; outros pontos de nova analise (arquivo do OneDrive, WSL) contam como arquivo comum */
static inline int wc_is_link(DWORD attr, DWORD tag) { return (attr & FILE_ATTRIBUTE_REPARSE_POINT) && (tag == 0xA000000CUL || tag == 0xA0000003UL); }
static inline struct timespec wc_ts(FILETIME f) {
    struct timespec t; const long long n = (long long)(((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime) - 116444736000000000LL;
    t.tv_sec = (time_t)(n / 10000000); t.tv_nsec = (long)(n % 10000000) * 100; return t;
}
static inline FILETIME wc_ft(long long sec, long nsec) {
    const unsigned long long n = (unsigned long long)(sec * 10000000LL + nsec / 100 + 116444736000000000LL); FILETIME f = { (DWORD)n, (DWORD)(n >> 32) }; return f;
}
static inline int wc_fhstat(HANDLE h, struct wc_stat *st) {
    BY_HANDLE_FILE_INFORMATION b;
    memset(st, 0, sizeof *st);
    const DWORD ty = GetFileType(h);
    if (ty == FILE_TYPE_CHAR || ty == FILE_TYPE_PIPE) { st->st_mode = (ty == FILE_TYPE_CHAR ? S_IFCHR : S_IFIFO) | 0600; st->st_nlink = 1; return 0; }
    if (!GetFileInformationByHandle(h, &b)) return wc_err();
    const int dir = (b.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    st->st_dev = b.dwVolumeSerialNumber; st->st_ino = ((unsigned long long)b.nFileIndexHigh << 32) | b.nFileIndexLow;
    st->st_mode = dir ? S_IFDIR | 0755 : S_IFREG | (b.dwFileAttributes & FILE_ATTRIBUTE_READONLY ? 0444 : 0644);
    st->st_nlink = b.nNumberOfLinks; st->st_uid = st->st_gid = 1000;
    st->st_size = dir ? 0 : (long long)(((unsigned long long)b.nFileSizeHigh << 32) | b.nFileSizeLow);
    st->st_atim = wc_ts(b.ftLastAccessTime); st->st_mtim = wc_ts(b.ftLastWriteTime); st->st_ctim = wc_ts(b.ftCreationTime);
    return 0;
}
static inline int wc_exec_name(const char *p) { const char *e = strrchr(p, '.'); return e && (!_stricmp(e, ".exe") || !_stricmp(e, ".bat") || !_stricmp(e, ".cmd") || !_stricmp(e, ".com")); }
static inline char *wc_slashes(char *p) { for (char *q = p; *q; q++) if (*q == '\\') *q = '/'; if (p[0] >= 'a' && p[0] <= 'z' && p[1] == ':') p[0] = (char)(p[0] - 32); return p; }
/* os caminhos que o bash do Git escreve, na forma do Windows: /c/pasta -> C:/pasta, /tmp/x -> a pasta temporaria do usuario. Devolve buf ou p */
static inline const char *wc_msys(const char *p, char *buf, size_t cap) {
    if (p[0] != '/') return p;
    if (isalpha((unsigned char)p[1]) && (p[2] == '/' || !p[2])) { snprintf(buf, cap, "%c:/%s", toupper((unsigned char)p[1]), p[2] ? p + 3 : ""); return buf; }
    if (!strncmp(p, "/tmp", 4) && (p[4] == '/' || !p[4])) {
        char t[MAX_PATH + 2]; const DWORD n = GetTempPathA(sizeof t, t); if (!n || n >= sizeof t) return p;
        wc_slashes(t); snprintf(buf, cap, "%s%s", t, p[4] ? p + 5 : ""); return buf;
    }
    return p;
}
static inline int wc_statx(const char *p, struct wc_stat *st, int follow) {
    /* 0 de acesso: so os atributos, abre ate o que outro processo tem aberto com exclusividade */
    const HANDLE h = CreateFileA(p, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), NULL);
    if (h == INVALID_HANDLE_VALUE) return wc_err();
    const int r = wc_fhstat(h, st);
    CloseHandle(h);
    if (r == 0 && S_ISREG(st->st_mode) && wc_exec_name(p)) st->st_mode |= 0111;
    return r;
}
static inline int wc_stat(const char *p, struct wc_stat *st) { char b[PATH_MAX + 8]; return wc_statx(wc_msys(p, b, sizeof b), st, 1); }
static inline int lstat(const char *p, struct wc_stat *st) {
    char b[PATH_MAX + 8]; p = wc_msys(p, b, sizeof b);
    WIN32_FIND_DATAA f; const DWORD a = GetFileAttributesA(p);
    if (a == INVALID_FILE_ATTRIBUTES) return wc_err();
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
        const HANDLE h = FindFirstFileA(p, &f);
        if (h != INVALID_HANDLE_VALUE) {
            FindClose(h);
            if (wc_is_link(f.dwFileAttributes, f.dwReserved0)) { const int r = wc_statx(p, st, 0); if (r == 0) { st->st_mode = S_IFLNK | 0777; st->st_size = 0; } return r; }
        }
    }
    return wc_statx(p, st, 1);
}
static inline int wc_fstat(int fd, struct wc_stat *st) { return wc_fhstat((HANDLE)_get_osfhandle(fd), st); }
#define stat wc_stat
#define fstat wc_fstat

/* pasta atual com barras normais e a letra do disco maiuscula: o resto do codigo compara caminhos byte a byte com '/' */
static inline char *wc_getcwd(char *out, size_t cap) { char *r = _getcwd(out, cap > 0x7fffffff ? 0x7fffffff : (int)cap); return r ? wc_slashes(r) : NULL; }
#define getcwd wc_getcwd
/* caminho final, com links e juncoes resolvidos e a grafia que esta no disco (C:\Users e c:\users sao a mesma pasta) */
static inline char *realpath(const char *p, char *out) {
    char t[PATH_MAX + 8];
    const HANDLE h = CreateFileA(p, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h == INVALID_HANDLE_VALUE) { wc_err(); return NULL; }
    const DWORD n = GetFinalPathNameByHandleA(h, t, sizeof t, 0);
    CloseHandle(h);
    if (!n || n >= sizeof t) { errno = ENAMETOOLONG; return NULL; }
    char *s = t;
    if (!strncmp(s, "\\\\?\\UNC\\", 8)) { s += 6; s[0] = '\\'; } else if (!strncmp(s, "\\\\?\\", 4)) s += 4;
    wc_slashes(s);
    if (strlen(s) >= PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
    if (!out && !(out = (char *)malloc(PATH_MAX))) return NULL;
    memcpy(out, s, strlen(s) + 1);      /* quem chama reserva PATH_MAX (4096) ou mais */
    return out;
}
/* caminho absoluto: /x, \\x, C:/x, C:\x */
static inline int wc_abs(const char *p) { return p[0] == '/' || p[0] == '\\' || (isalpha((unsigned char)p[0]) && p[1] == ':' && (p[2] == '/' || p[2] == '\\')); }

#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#define O_NOFOLLOW 0
#define O_DIRECTORY 0
#define O_NONBLOCK 0
/* abre sempre em binario; /dev/null vira NUL. Uma pasta nao abre (devolve -1): fsync de pasta nao existe no Windows */
static inline const char *wc_dev(const char *p, char *b, size_t cap) { return !strcmp(p, "/dev/null") ? "NUL" : wc_msys(p, b, cap); }
static inline int wc_open(const char *p, int fl, ...) { char b[PATH_MAX + 8]; return _open(wc_dev(p, b, sizeof b), fl | _O_BINARY, _S_IREAD | _S_IWRITE); }
#define open wc_open
static inline FILE *wc_fopen(const char *p, const char *m) {
    char b[PATH_MAX + 8], mm[12]; size_t n = 0; int bin = 0;
    for (; *m && n < 9; m++) { if (*m == 'e') continue; if (*m == 'b') bin = 1; if (*m == 't') bin = 1; mm[n++] = *m; }
    if (!bin) mm[n++] = 'b';                    /* sem traducao de \n: tamanhos, posicoes e hashes ficam iguais aos do Linux */
    mm[n] = 0;
    return fopen(wc_dev(p, b, sizeof b), mm);
}
#define fopen wc_fopen
static inline ssize_t wc_read(int fd, void *b, size_t n) { return _read(fd, b, n > 0x40000000 ? 0x40000000u : (unsigned)n); }
static inline ssize_t wc_write(int fd, const void *b, size_t n) { return _write(fd, b, n > 0x40000000 ? 0x40000000u : (unsigned)n); }
#define read wc_read             /* sem parametros: um campo de struct chamado read muda de nome junto, em todo lugar */
#define write wc_write
static inline int ftruncate(int fd, long long n) { const errno_t e = _chsize_s(fd, n); if (e) { errno = e; return -1; } return 0; }
static inline int wc_chmod(const char *p) { return _access(p, 0); }

/* rename troca o destino, como no POSIX (o da CRT falha se ele existe, e toda gravacao "escreve ao lado e troca" pararia na segunda vez).
 * Um leitor com o destino aberto (antivirus, outro katana) segura a troca por instantes: tenta de novo por ate ~1 s */
static inline int wc_rename(const char *a, const char *b) {
    for (int i = 0;; i++) {
        if (MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
        const DWORD e = GetLastError();
        if ((e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION) || i >= 20) { SetLastError(e); return wc_err(); }
        Sleep(i < 5 ? 5 : 60);
    }
}
#define rename wc_rename
/* apaga arquivo, link ou pasta vazia, tambem os so de leitura (objetos do git) */
static inline int wc_remove(const char *p) {
    const DWORD a = GetFileAttributesA(p);
    if (a == INVALID_FILE_ATTRIBUTES) return wc_err();
    if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesA(p, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    return (a & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryA(p) : DeleteFileA(p)) ? 0 : wc_err();
}
#define remove wc_remove
#define unlink wc_remove
/* link simbolico pede o modo de desenvolvedor ou administrador; sem isso falha com EACCES e quem chama segue sem o link */
static inline int symlink(const char *to, const char *at) {
    const DWORD a = GetFileAttributesA(to);
    return CreateSymbolicLinkA(at, to, 2 /* ALLOW_UNPRIVILEGED_CREATE */ | (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0)) ? 0 : wc_err();
}
/* link fixo: so no mesmo disco e em NTFS; sem isso falha e quem chama copia */
static inline int link(const char *from, const char *to) {
    char a[PATH_MAX + 8], b[PATH_MAX + 8];
    return CreateHardLinkA(wc_msys(to, b, sizeof b), wc_msys(from, a, sizeof a), NULL) ? 0 : wc_err();
}
static inline int wc_settime(const char *p, long long sec, long nsec) {
    const HANDLE h = CreateFileA(p, 0x0100 /* FILE_WRITE_ATTRIBUTES */, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h == INVALID_HANDLE_VALUE) return wc_err();
    const FILETIME f = wc_ft(sec, nsec); const BOOL ok = SetFileTime(h, NULL, &f, &f);
    CloseHandle(h);
    return ok ? 0 : wc_err();
}
static inline int gettimeofday(struct timeval *tv, void *z) { struct timespec t; (void)z; timespec_get(&t, TIME_UTC); tv->tv_sec = (long)t.tv_sec; tv->tv_usec = t.tv_nsec / 1000; return 0; }
static inline int utimes(const char *p, const struct timeval *tv) {
    if (tv) return wc_settime(p, tv[1].tv_sec, tv[1].tv_usec * 1000);
    struct timespec t; timespec_get(&t, TIME_UTC); return wc_settime(p, t.tv_sec, t.tv_nsec);
}
static inline int futimens(int fd, const struct timespec *ts) { const FILETIME f = wc_ft(ts[1].tv_sec, ts[1].tv_nsec); return SetFileTime((HANDLE)_get_osfhandle(fd), NULL, &f, &f) ? 0 : wc_err(); }
#define fchown(f, u, g) ((void)(f), (void)(u), (void)(g), 0)      /* o dono e quem grava */
#define AT_FDCWD (-100)
static inline int utimensat(int d, const char *p, const struct timespec *ts, int fl) {
    (void)d; (void)fl;
    if (ts) return wc_settime(p, ts[1].tv_sec, ts[1].tv_nsec);
    struct timespec t; timespec_get(&t, TIME_UTC); return wc_settime(p, t.tv_sec, t.tv_nsec);
}
static inline int nanosleep(const struct timespec *t, struct timespec *r) { (void)r; Sleep((DWORD)(t->tv_sec * 1000 + (t->tv_nsec + 999999) / 1000000)); return 0; }

/* trava de arquivo entre processos. No Windows a trava e obrigatoria (quem le o trecho travado falha), entao fica num byte muito depois do fim */
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
static inline int flock(int fd, int op) {
    const HANDLE h = (HANDLE)_get_osfhandle(fd); OVERLAPPED o; memset(&o, 0, sizeof o); o.Offset = 0; o.OffsetHigh = 0x7ffffff0;
    if (op & LOCK_UN) return UnlockFileEx(h, 0, 1, 0, &o) ? 0 : wc_err();
    return LockFileEx(h, (op & LOCK_EX ? LOCKFILE_EXCLUSIVE_LOCK : 0) | (op & LOCK_NB ? LOCKFILE_FAIL_IMMEDIATELY : 0), 0, 1, 0, &o) ? 0 : wc_err();
}

/* mapa de arquivo so de leitura (o unico uso no codigo comum) */
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FAILED ((void *)-1)
#define MADV_RANDOM 1
#define MADV_SEQUENTIAL 2
#define MADV_WILLNEED 3
#define MADV_DONTNEED 4
#define madvise(p, n, a) ((void)(p), (void)(n), 0)
static inline void *mmap(void *at, size_t n, int prot, int flags, int fd, long long off) {
    (void)at; (void)flags;
    if (prot & PROT_WRITE || fd < 0) { errno = ENOTSUP; return MAP_FAILED; }
    const HANDLE m = CreateFileMappingA((HANDLE)_get_osfhandle(fd), NULL, PAGE_READONLY, 0, 0, NULL);
    if (!m) { wc_err(); return MAP_FAILED; }
    void *p = MapViewOfFile(m, FILE_MAP_READ, (DWORD)((unsigned long long)off >> 32), (DWORD)off, n);
    if (!p) wc_err();
    CloseHandle(m);                             /* a vista segura o mapa */
    return p ? p : MAP_FAILED;
}
static inline int munmap(void *p, size_t n) { (void)n; return UnmapViewOfFile(p) ? 0 : wc_err(); }

/* ---- aleatoriedade ----
 * getrandom: a fonte do sistema (RtlGenRandom). A funcao devolve BOOLEAN, de 1 byte: declarada como int, os outros bytes do registrador
 * seriam lixo e uma falha passaria por sucesso. */
unsigned char __stdcall SystemFunction036(void *, unsigned long);
static inline ssize_t getrandom(void *b, size_t n, unsigned fl) {
    (void)fl; if (n > (1u << 20)) n = 1u << 20;
    if (!SystemFunction036(b, (unsigned long)n)) { errno = EIO; return -1; }
    return (ssize_t)n;
}
/* rand: o da CRT tem 15 bits e um estado por thread, que comeca igual em todas (dois pedidos do servidor sorteariam a mesma sequencia) */
static volatile LONG64 g_wc_rand = 0x2545F4914F6CDD1DLL;
static inline int wc_rand(void) {
    unsigned long long z = (unsigned long long)InterlockedExchangeAdd64(&g_wc_rand, (LONG64)0x9E3779B97F4A7C15ULL) + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return (int)((z ^ (z >> 31)) & 0x7fffffff);
}
static inline void wc_srand(unsigned s) { g_wc_rand = (LONG64)s; }
#undef RAND_MAX
#define RAND_MAX 0x7fffffff
#define rand wc_rand
#define srand wc_srand

/* temporarios: o sufixo XXXXXX vem da fonte do sistema (o _mktemp_s da CRT so tem 26 nomes por processo). Um modelo "/tmp/..." vale na
 * raiz do disco atual, com a pasta criada na hora */
static inline int wc_tmpname(char *t) {
    static const char A[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    unsigned char r[6]; const size_t l = strlen(t);
    if (l < 6 || getrandom(r, 6, 0) != 6) { errno = EINVAL; return 0; }
    for (int i = 0; i < 6; i++) t[l - 6 + (size_t)i] = A[r[i] % 36];
    if (!strncmp(t, "/tmp/", 5)) _mkdir("/tmp");
    return 1;
}
static inline int mkstemp(char *t) {
    const size_t l = strlen(t); if (l < 6 || strcmp(t + l - 6, "XXXXXX")) { errno = EINVAL; return -1; }
    for (int i = 0; i < 50 && wc_tmpname(t); i++) { const int fd = _open(t, _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY | _O_NOINHERIT, _S_IREAD | _S_IWRITE); if (fd >= 0 || errno != EEXIST) return fd; }
    return -1;
}
/* como mkstemp, com um sufixo fixo de n bytes depois dos XXXXXX */
static inline int mkstemps(char *t, int n) {
    const size_t l = strlen(t); if (n < 0 || l < 6 + (size_t)n || strncmp(t + l - n - 6, "XXXXXX", 6)) { errno = EINVAL; return -1; }
    char *s = t + l - n; char tail[64]; if ((size_t)n >= sizeof tail) { errno = EINVAL; return -1; }
    memcpy(tail, s, (size_t)n + 1);
    for (int i = 0; i < 50; i++) {
        *s = 0; const int ok = wc_tmpname(t); memcpy(s, tail, (size_t)n + 1); if (!ok) break;
        const int fd = _open(t, _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY | _O_NOINHERIT, _S_IREAD | _S_IWRITE); if (fd >= 0 || errno != EEXIST) return fd;
    }
    return -1;
}
static inline char *mkdtemp(char *t) {
    const size_t l = strlen(t); if (l < 6 || strcmp(t + l - 6, "XXXXXX")) { errno = EINVAL; return NULL; }
    for (int i = 0; i < 50 && wc_tmpname(t); i++) { if (!_mkdir(t)) return t; if (errno != EEXIST) return NULL; }
    return NULL;
}

/* ---- diversos ---- */
struct statvfs { unsigned long long f_bavail, f_bfree, f_blocks, f_files, f_ffree, f_favail; unsigned long f_frsize, f_bsize; };
static inline int statvfs(const char *p, struct statvfs *v) {
    ULARGE_INTEGER av, tot, fr; memset(v, 0, sizeof *v);
    if (!GetDiskFreeSpaceExA(p, &av, &tot, &fr)) return wc_err();
    v->f_frsize = v->f_bsize = 4096; v->f_bavail = av.QuadPart / 4096; v->f_bfree = fr.QuadPart / 4096; v->f_blocks = tot.QuadPart / 4096;
    v->f_files = v->f_ffree = v->f_favail = 1ULL << 40;      /* o NTFS nao tem teto fixo de arquivos */
    return 0;
}
struct statfs { unsigned long f_type; };
static inline int statfs(const char *p, struct statfs *s) {      /* so distingue pasta de rede (numero do SMB no Linux) */
    char r[4] = "A:/"; if (isalpha((unsigned char)p[0]) && p[1] == ':') r[0] = p[0]; else r[0] = 0;
    s->f_type = (p[0] == '/' || p[0] == '\\') && p[1] == p[0] ? 0xFF534D42ul : r[0] && GetDriveTypeA(r) == 4 /* DRIVE_REMOTE */ ? 0xFF534D42ul : 0;
    return 0;
}
struct utsname { char sysname[16], nodename[64], release[32], version[32], machine[16]; };
static inline int uname(struct utsname *u) { memset(u, 0, sizeof *u); strcpy(u->sysname, "Windows"); strcpy(u->machine, "x86_64"); return 0; }
struct sockaddr_un { unsigned short sun_family; char sun_path[108]; };      /* afunix.h */
typedef unsigned useconds_t;
#define SHUT_RDWR SD_BOTH
/* inet_aton: as mesmas formas curtas e em octal ou hexadecimal que o curl aceita (127.1, 0x7f000001) */
static inline int inet_aton(const char *s, struct in_addr *a) { a->s_addr = inet_addr(s); return a->s_addr != INADDR_NONE || !strcmp(s, "255.255.255.255"); }
static inline ssize_t getline(char **b, size_t *cap, FILE *f) {
    size_t n = 0; int c;
    while ((c = fgetc(f)) != EOF) {
        if (n + 2 > *cap) { const size_t k = *cap ? *cap * 2 : 256; char *q = (char *)realloc(*b, k); if (!q) return -1; *b = q; *cap = k; }
        (*b)[n++] = (char)c; if (c == '\n') break;
    }
    if (!n) return -1;
    (*b)[n] = 0; return (ssize_t)n;
}
#define _SC_NPROCESSORS_ONLN 1
#define _SC_PAGESIZE 2
#define _SC_PHYS_PAGES 3
#define _SC_AVPHYS_PAGES 4
static inline long long sysconf(int k) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    if (k == _SC_NPROCESSORS_ONLN) return si.dwNumberOfProcessors;
    if (k == _SC_PAGESIZE) return si.dwPageSize;
    MEMORYSTATUSEX m; m.dwLength = sizeof m; if (!GlobalMemoryStatusEx(&m)) return -1;
    return (long long)((k == _SC_PHYS_PAGES ? m.ullTotalPhys : m.ullAvailPhys) / si.dwPageSize);
}
/* lgamma da CRT usa um estado global para o sinal; aqui o sinal sai do argumento (gama e negativa entre -1 e 0, -3 e -2, ...) */
static inline double lgamma_r(double x, int *sg) { *sg = x < 0 && fmod(floor(x), 2.0) != 0 ? -1 : 1; return lgamma(x); }
/* sinais e processos: so o que tem sentido por pid. Um pid negativo (grupo) nao existe aqui: winproc.c usa objetos de trabalho */
#define SIGKILL 9
#define SIGHUP 1
#define SIGPIPE 13               /* nao existe aqui: a escrita num cano fechado so devolve erro */
#define signal(sig, fn) ((sig) == SIGPIPE ? SIG_DFL : (signal)((sig), (fn)))
#define F_SETFD 2
#define FD_CLOEXEC 1
/* so "nao passar aos filhos" */
static inline int fcntl(int fd, int cmd, int v) { return cmd == F_SETFD && SetHandleInformation((HANDLE)_get_osfhandle(fd), HANDLE_FLAG_INHERIT, v & FD_CLOEXEC ? 0 : HANDLE_FLAG_INHERIT) ? 0 : -1; }
static inline int kill(long pid, int sig) {
    if (pid <= 0) { errno = ESRCH; return -1; }
    const HANDLE h = OpenProcess(sig ? PROCESS_TERMINATE : SYNCHRONIZE, FALSE, (DWORD)pid);
    if (!h) { errno = GetLastError() == ERROR_ACCESS_DENIED ? EPERM : ESRCH; return -1; }
    int r = 0;
    if (sig) r = TerminateProcess(h, 128 + (UINT)sig) ? 0 : -1;
    else if (WaitForSingleObject(h, 0) == WAIT_OBJECT_0) { errno = ESRCH; r = -1; }
    CloseHandle(h);
    return r;
}

/* so o caminho do proprio executavel (kb.c e outros leem /proc/self/exe); de um link simbolico devolve EINVAL */
static inline ssize_t readlink(const char *p, char *out, size_t cap) {
    if (strcmp(p, "/proc/self/exe")) { errno = EINVAL; return -1; }
    const DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    if (!n || n >= cap) return -1;
    for (DWORD i = 0; i < n; i++) if (out[i] == '\\') out[i] = '/';
    return (ssize_t)n;
}
/* bibliotecas carregadas em execucao, com o nome que elas tem no Linux trocado pelo daqui */
#define RTLD_NOW 0
#define RTLD_LAZY 0
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 0
static inline void *dlopen(const char *name, int fl) { (void)fl; return (void *)LoadLibraryA(!strncmp(name, "libvulkan.so", 12) ? "vulkan-1.dll" : name); }
static inline void *dlsym(void *lib, const char *name) { return (void *)(uintptr_t)GetProcAddress((HMODULE)lib, name); }
static inline int dlclose(void *lib) { return FreeLibrary((HMODULE)lib) ? 0 : -1; }
static inline char *dlerror(void) { static char e[60]; snprintf(e, sizeof e, "error %lu", (unsigned long)GetLastError()); return e; }
/* fnmatch: * e ?, sem diferenca de maiusculas (como os nomes de arquivo daqui); 0 = casou. Classes [...] nao sao usadas no codigo */
static inline int fnmatch(const char *p, const char *s, int fl) {
    for (; *p; p++, s++) {
        if (*p == '*') { for (;; s++) { if (!fnmatch(p + 1, s, fl)) return 0; if (!*s) return 1; } }
        if (!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s))) return 1;
    }
    return *s != 0;
}
/* dirent sobre FindFirstFileA */
#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8
#define DT_LNK 10
struct dirent { unsigned char d_type; char d_name[MAX_PATH]; };
typedef struct { HANDLE h; WIN32_FIND_DATAA f; struct dirent e; int first; } DIR;

static inline DIR *opendir(const char *path) {
    char pat[PATH_MAX];
    const int n = snprintf(pat, sizeof pat, "%s\\*", path);
    if (n < 0 || n >= (int)sizeof pat) { errno = ENAMETOOLONG; return NULL; }
    DIR *d = (DIR *)malloc(sizeof *d);
    if (!d) return NULL;
    d->h = FindFirstFileA(pat, &d->f);
    if (d->h == INVALID_HANDLE_VALUE) { free(d); errno = ENOENT; return NULL; }
    d->first = 1;
    return d;
}
static inline struct dirent *readdir(DIR *d) {
    if (!d->first && !FindNextFileA(d->h, &d->f)) return NULL;
    d->first = 0;
    d->e.d_type = wc_is_link(d->f.dwFileAttributes, d->f.dwReserved0) ? DT_LNK : d->f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? DT_DIR : DT_REG;
    snprintf(d->e.d_name, sizeof d->e.d_name, "%s", d->f.cFileName);
    return &d->e;
}
static inline int closedir(DIR *d) {
    if (!d) return -1;
    FindClose(d->h); free(d);
    return 0;
}
static int alphasort(const struct dirent **a, const struct dirent **b) { return strcoll((*a)->d_name, (*b)->d_name); }
/* scandir: a lista (e cada entrada) sai de malloc, quem chama solta; -1 sem a pasta ou sem memoria */
static inline int scandir(const char *path, struct dirent ***out, int (*sel)(const struct dirent *), int (*cmp)(const struct dirent **, const struct dirent **)) {
    DIR *d = opendir(path); if (!d) return -1;
    struct dirent **v = NULL, *e; int n = 0, cap = 0, ok = 1;
    while (ok && (e = readdir(d))) {
        if (sel && !sel(e)) continue;
        if (n == cap) { cap = cap * 2 + 32; struct dirent **q = (struct dirent **)realloc(v, (size_t)cap * sizeof *q); if (!q) { ok = 0; break; } v = q; }
        if (!(v[n] = (struct dirent *)malloc(sizeof **v))) { ok = 0; break; }
        *v[n++] = *e;
    }
    closedir(d);
    if (!ok) { while (n) free(v[--n]); free(v); errno = ENOMEM; return -1; }
    if (cmp && n > 1) qsort(v, (size_t)n, sizeof *v, (int (*)(const void *, const void *))cmp);
    *out = v;
    return n;
}

#include "wincompat_thread.h"
#endif
