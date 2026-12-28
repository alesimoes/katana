#pragma once
typedef struct __declspec(align(16)) _SETJMP_FLOAT128 { unsigned __int64 Part[2]; } _JBTYPE;
typedef _JBTYPE jmp_buf[16];
#define setjmp _setjmp
int _setjmp(jmp_buf); __declspec(noreturn) void longjmp(jmp_buf, int);
