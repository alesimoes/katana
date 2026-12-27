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
#include <stdarg.h>
#include <sys/types.h>
#include <sys/stat.h>

/* o stat padrao da CRT tem st_size de 32 bits e falha em arquivo acima de 2 GB (todo modelo): usa o de 64 */
#define stat _stat64
#define fstat _fstat64

typedef intptr_t ssize_t;
typedef int pid_t;
typedef unsigned short mode_t;

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif
#define F_OK 0
#define W_OK 2
#define R_OK 4
#define X_OK 0                 /* a CRT nao tem bit de execucao: vale a existencia */

#define mkdir(p, m) _mkdir(p)
#define lstat stat
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#define strtok_r strtok_s
#define popen _popen
#define pclose _pclose
#define getpid _getpid
#define fsync _commit
#define usleep(us) Sleep((DWORD)(((us) + 999) / 1000))
#define sleep(s) Sleep((DWORD)(s) * 1000)
#define localtime_r(t, o) (localtime_s((o), (t)) ? NULL : (o))
#define gmtime_r(t, o) (gmtime_s((o), (t)) ? NULL : (o))

static inline int setenv(const char *k, const char *v, int over) {
    if (!over && getenv(k)) return 0;
    return _putenv_s(k, v) ? -1 : 0;
}
static inline int unsetenv(const char *k) { return _putenv_s(k, "") ? -1 : 0; }

static inline char *realpath(const char *p, char *out) {
    char *r = _fullpath(out, p, out ? PATH_MAX : 0);
    if (r && GetFileAttributesA(r) == INVALID_FILE_ATTRIBUTES) { if (!out) free(r); errno = ENOENT; return NULL; }
    return r;
}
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

/* so o caminho do proprio executavel (kb.c e outros leem /proc/self/exe) */
static inline ssize_t readlink(const char *p, char *out, size_t cap) {
    if (strcmp(p, "/proc/self/exe")) { errno = EINVAL; return -1; }
    const DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    if (!n || n >= cap) return -1;
    for (DWORD i = 0; i < n; i++) if (out[i] == '\\') out[i] = '/';
    return (ssize_t)n;
}
/* temporarios: nome unico pela CRT e criacao em seguida */
static inline int mkstemp(char *tmpl) {
    return _mktemp_s(tmpl, strlen(tmpl) + 1) ? -1 : _open(tmpl, _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY, 0600);
}
static inline char *mkdtemp(char *tmpl) { return _mktemp_s(tmpl, strlen(tmpl) + 1) || _mkdir(tmpl) ? NULL : tmpl; }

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
    d->e.d_type = d->f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ? DT_LNK : d->f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? DT_DIR : DT_REG;
    snprintf(d->e.d_name, sizeof d->e.d_name, "%s", d->f.cFileName);
    return &d->e;
}
static inline int closedir(DIR *d) {
    if (!d) return -1;
    FindClose(d->h); free(d);
    return 0;
}

/* o pouco de pthread usado fora do pool: mutex e thread solta */
typedef SRWLOCK pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER SRWLOCK_INIT
#define pthread_mutex_lock(m) AcquireSRWLockExclusive(m)
#define pthread_mutex_unlock(m) ReleaseSRWLockExclusive(m)
#define pthread_mutex_trylock(m) (TryAcquireSRWLockExclusive(m) ? 0 : EBUSY)
typedef HANDLE pthread_t;
typedef struct { void *(*fn)(void *); void *arg; } WcThread;
static DWORD WINAPI wc_thread(LPVOID p) {
    const WcThread t = *(WcThread *)p;
    free(p); t.fn(t.arg);
    return 0;
}
static inline int pthread_create(pthread_t *th, const void *attr, void *(*fn)(void *), void *arg) {
    (void)attr;
    WcThread *t = (WcThread *)malloc(sizeof *t);
    if (!t) return ENOMEM;
    t->fn = fn; t->arg = arg;
    *th = CreateThread(NULL, 0, wc_thread, t, 0, NULL);
    if (!*th) { free(t); return EAGAIN; }
    return 0;
}
#define pthread_detach(t) CloseHandle(t)
#endif
