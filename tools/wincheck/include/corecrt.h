/* Cabecalhos proprios, so com assinaturas, para conferir o ramo _WIN32 do katana com o clang do Linux (tools/wincheck/check.sh).
 * Nao sao os do SDK: valem como verificacao de tipos e de nomes, nao substituem a compilacao no Windows.
 * O que a CRT do Windows nao tem (unistd.h, mmap, getline, strptime...) fica de fora de proposito, para dar erro aqui tambem. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <vadefs.h>
#define _CRTIMP __declspec(dllimport)
#define __STDC_SECURE_LIB__ 200411L
typedef int errno_t;
typedef size_t rsize_t;
typedef long long __time64_t;
typedef long __time32_t;
typedef __time64_t time_t;
typedef struct __crt_locale_pointers *_locale_t;
struct timespec { time_t tv_sec; long tv_nsec; };
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
