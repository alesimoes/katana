#pragma once
#include <corecrt.h>
#define HUGE_VAL ((double)1e+300 * 1e+300)
#define INFINITY ((float)(1e+300 * 1e+300))
#define NAN (-(float)(INFINITY * 0.0F))
#define FP_INFINITE 1
#define FP_NAN 2
#define FP_NORMAL (-1)
#define FP_SUBNORMAL (-2)
#define FP_ZERO 0
typedef float float_t; typedef double double_t;
#define DOMAIN 1
#define SING 2
#define OVERFLOW 3
#define UNDERFLOW 4
#define TLOSS 5
#define PLOSS 6
struct _exception { int type; char *name; double arg1, arg2, retval; };
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define isnormal(x) __builtin_isnormal(x)
#define signbit(x) __builtin_signbit(x)
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
#define isgreater(x, y) ((x) > (y))
#define isless(x, y) ((x) < (y))
double sin(double);
double cos(double);
double tan(double);
double asin(double);
double acos(double);
double atan(double);
double sinh(double);
double cosh(double);
double tanh(double);
double asinh(double);
double acosh(double);
double atanh(double);
double exp(double);
double exp2(double);
double expm1(double);
double log(double);
double log2(double);
double log10(double);
double log1p(double);
double logb(double);
double sqrt(double);
double cbrt(double);
double ceil(double);
double floor(double);
double trunc(double);
double round(double);
double rint(double);
double nearbyint(double);
double fabs(double);
double erf(double);
double erfc(double);
double lgamma(double);
double tgamma(double);
double pow(double, double);
double atan2(double, double);
double fmod(double, double);
double remainder(double, double);
double hypot(double, double);
double fmin(double, double);
double fmax(double, double);
double fdim(double, double);
double copysign(double, double);
double nextafter(double, double);
double fma(double, double, double); double ldexp(double, int); double scalbn(double, int); double scalbln(double, long); double frexp(double, int *); double modf(double, double *); int ilogb(double); long lround(double); long lrint(double); long long llround(double); long long llrint(double); double nan(const char *); double remquo(double, double, int *);
float sinf(float);
float cosf(float);
float tanf(float);
float asinf(float);
float acosf(float);
float atanf(float);
float sinhf(float);
float coshf(float);
float tanhf(float);
float asinhf(float);
float acoshf(float);
float atanhf(float);
float expf(float);
float exp2f(float);
float expm1f(float);
float logf(float);
float log2f(float);
float log10f(float);
float log1pf(float);
float logbf(float);
float sqrtf(float);
float cbrtf(float);
float ceilf(float);
float floorf(float);
float truncf(float);
float roundf(float);
float rintf(float);
float nearbyintf(float);
float fabsf(float);
float erff(float);
float erfcf(float);
float lgammaf(float);
float tgammaf(float);
float powf(float, float);
float atan2f(float, float);
float fmodf(float, float);
float remainderf(float, float);
float hypotf(float, float);
float fminf(float, float);
float fmaxf(float, float);
float fdimf(float, float);
float copysignf(float, float);
float nextafterf(float, float);
float fmaf(float, float, float); float ldexpf(float, int); float scalbnf(float, int); float scalblnf(float, long); float frexpf(float, int *); float modff(float, float *); int ilogbf(float); long lroundf(float); long lrintf(float); long long llroundf(float); long long llrintf(float); float nanf(const char *); float remquof(float, float, int *);
long double sinl(long double);
long double cosl(long double);
long double tanl(long double);
long double asinl(long double);
long double acosl(long double);
long double atanl(long double);
long double sinhl(long double);
long double coshl(long double);
long double tanhl(long double);
long double asinhl(long double);
long double acoshl(long double);
long double atanhl(long double);
long double expl(long double);
long double exp2l(long double);
long double expm1l(long double);
long double logl(long double);
long double log2l(long double);
long double log10l(long double);
long double log1pl(long double);
long double logbl(long double);
long double sqrtl(long double);
long double cbrtl(long double);
long double ceill(long double);
long double floorl(long double);
long double truncl(long double);
long double roundl(long double);
long double rintl(long double);
long double nearbyintl(long double);
long double fabsl(long double);
long double erfl(long double);
long double erfcl(long double);
long double lgammal(long double);
long double tgammal(long double);
long double powl(long double, long double);
long double atan2l(long double, long double);
long double fmodl(long double, long double);
long double remainderl(long double, long double);
long double hypotl(long double, long double);
long double fminl(long double, long double);
long double fmaxl(long double, long double);
long double fdiml(long double, long double);
long double copysignl(long double, long double);
long double nextafterl(long double, long double);
long double fmal(long double, long double, long double); long double ldexpl(long double, int); long double scalbnl(long double, int); long double scalblnl(long double, long); long double frexpl(long double, int *); long double modfl(long double, long double *); int ilogbl(long double); long lroundl(long double); long lrintl(long double); long long llroundl(long double); long long llrintl(long double); long double nanl(const char *); long double remquol(long double, long double, int *);
double j0(double); double j1(double); double jn(int, double); double y0(double); double y1(double); double yn(int, double); double _j0(double); double _j1(double); double _jn(int, double); double _y0(double); double _y1(double); double _yn(int, double); int abs(int);
#if defined(_USE_MATH_DEFINES) && !defined(M_PI)   /* a CRT so define as constantes M_* com esta macro */
#define M_E 2.71828182845904523536
#define M_LOG2E 1.44269504088896340736
#define M_LOG10E 0.434294481903251827651
#define M_LN2 0.693147180559945309417
#define M_LN10 2.30258509299404568402
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.785398163397448309616
#define M_1_PI 0.318309886183790671538
#define M_2_PI 0.636619772367581343076
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.707106781186547524401
#endif
