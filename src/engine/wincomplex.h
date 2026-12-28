/* wincomplex.h: funcoes de double _Complex no Windows. O complex.h da CRT nao conhece o tipo do C (usa registros _Dcomplex, passados de
 * outro jeito), entao cada funcao passa pelo registro. No Linux este arquivo so inclui <complex.h>. */
#ifndef KATANA_WINCOMPLEX_H
#define KATANA_WINCOMPLEX_H
#include <complex.h>
#ifdef _WIN32
#undef complex
#undef I
#define WCX1(f) static inline double _Complex wcx_##f(double _Complex z) { _Dcomplex a; memcpy(&a, &z, sizeof a); a = f(a); memcpy(&z, &a, sizeof a); return z; }
WCX1(cexp) WCX1(csqrt) WCX1(clog) WCX1(csin) WCX1(ccos) WCX1(ctan) WCX1(casin) WCX1(cacos) WCX1(catan)
WCX1(csinh) WCX1(ccosh) WCX1(ctanh) WCX1(casinh) WCX1(cacosh) WCX1(catanh)
static inline double _Complex wcx_cpow(double _Complex x, double _Complex y) { _Dcomplex a, b; memcpy(&a, &x, sizeof a); memcpy(&b, &y, sizeof b); a = cpow(a, b); memcpy(&x, &a, sizeof a); return x; }
static inline double wcx_cabs(double _Complex z) { return hypot(__real__ z, __imag__ z); }
static inline double wcx_carg(double _Complex z) { return atan2(__imag__ z, __real__ z); }
static inline double _Complex wcx_conj(double _Complex z) { __imag__ z = -__imag__ z; return z; }
#define cexp wcx_cexp
#define csqrt wcx_csqrt
#define clog wcx_clog
#define csin wcx_csin
#define ccos wcx_ccos
#define ctan wcx_ctan
#define casin wcx_casin
#define cacos wcx_cacos
#define catan wcx_catan
#define csinh wcx_csinh
#define ccosh wcx_ccosh
#define ctanh wcx_ctanh
#define casinh wcx_casinh
#define cacosh wcx_cacosh
#define catanh wcx_catanh
#define cpow wcx_cpow
#define cabs wcx_cabs
#define carg wcx_carg
#define conj wcx_conj
#define creal(z) ((double)__real__(z))
#define cimag(z) ((double)__imag__(z))
#endif
#endif
