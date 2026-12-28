#pragma once
#include <corecrt.h>
#include <limits.h>
#define NULL ((void *)0)
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 0x7fff
#define MB_CUR_MAX 1
#define _MAX_PATH 260
typedef struct { int quot, rem; } div_t; typedef struct { long quot, rem; } ldiv_t; typedef struct { long long quot, rem; } lldiv_t;
#if !defined(max) && !defined(NOMINMAX)
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
void *malloc(size_t); void *calloc(size_t, size_t); void *realloc(void *, size_t); void free(void *); void *_aligned_malloc(size_t, size_t); void _aligned_free(void *); void *_aligned_realloc(void *, size_t, size_t);
__declspec(noreturn) void exit(int); __declspec(noreturn) void _exit(int); __declspec(noreturn) void abort(void); int atexit(void (*)(void)); int system(const char *);
int abs(int); long labs(long); long long llabs(long long); div_t div(int, int); ldiv_t ldiv(long, long); lldiv_t lldiv(long long, long long);
int atoi(const char *); long atol(const char *); long long atoll(const char *); double atof(const char *); __int64 _atoi64(const char *);
long strtol(const char *, char **, int); unsigned long strtoul(const char *, char **, int); long long strtoll(const char *, char **, int); unsigned long long strtoull(const char *, char **, int);
float strtof(const char *, char **); double strtod(const char *, char **); long double strtold(const char *, char **);
char *getenv(const char *); int _putenv(const char *); int putenv(const char *); errno_t _putenv_s(const char *, const char *); wchar_t *_wgetenv(const wchar_t *);
int rand(void); void srand(unsigned); errno_t rand_s(unsigned *);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *)); void qsort_s(void *, rsize_t, rsize_t, int (*)(void *, const void *, const void *), void *); void *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
char *_fullpath(char *, const char *, size_t); char *itoa(int, char *, int); char *ltoa(long, char *, int); char *ultoa(unsigned long, char *, int); char *_itoa(int, char *, int);
void swab(char *, char *, int); char *ecvt(double, int, int *, int *); char *fcvt(double, int, int *, int *); char *gcvt(double, int, char *);
unsigned short _byteswap_ushort(unsigned short); unsigned long _byteswap_ulong(unsigned long); unsigned __int64 _byteswap_uint64(unsigned __int64); unsigned _rotl(unsigned, int); unsigned _rotr(unsigned, int); unsigned __int64 _rotl64(unsigned __int64, int); unsigned __int64 _rotr64(unsigned __int64, int);
int mblen(const char *, size_t); size_t mbstowcs(wchar_t *, const char *, size_t); size_t wcstombs(char *, const wchar_t *, size_t); int mbtowc(wchar_t *, const char *, size_t);
char ***__p__environ(void); int *__p___argc(void); char ***__p___argv(void);
#define _environ (*__p__environ())
#define environ _environ
#define __argc (*__p___argc())
#define __argv (*__p___argv())
__declspec(noreturn) void _Exit(int);
