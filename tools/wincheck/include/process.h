#pragma once
#include <corecrt.h>
#define _P_WAIT 0
#define _P_NOWAIT 1
#define _P_OVERLAY 2
#define _P_NOWAITO 3
#define _P_DETACH 4
#define P_WAIT _P_WAIT
#define P_NOWAIT _P_NOWAIT
int _getpid(void); int getpid(void); intptr_t _spawnvp(int, const char *, const char *const *); intptr_t spawnvp(int, const char *, char *const *); intptr_t _execvp(const char *, const char *const *); intptr_t execvp(const char *, char *const *); intptr_t execv(const char *, char *const *); intptr_t execl(const char *, const char *, ...); intptr_t execlp(const char *, const char *, ...); intptr_t cwait(int *, intptr_t, int); intptr_t _cwait(int *, intptr_t, int);
uintptr_t _beginthreadex(void *, unsigned, unsigned(__stdcall *)(void *), void *, unsigned, unsigned *); __declspec(noreturn) void _exit(int); __declspec(noreturn) void exit(int); int system(const char *);
