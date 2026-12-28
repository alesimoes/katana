#pragma once
/* a CRT nao usa double _Complex: tem estes registros, e as funcoes os recebem */
typedef struct _C_double_complex { double _Val[2]; } _Dcomplex; typedef struct _C_float_complex { float _Val[2]; } _Fcomplex;
#define complex _complex
#define I _Cbuild(0.0f, 1.0f)
_Dcomplex cexp(_Dcomplex); _Dcomplex csqrt(_Dcomplex); _Dcomplex cpow(_Dcomplex, _Dcomplex); _Dcomplex clog(_Dcomplex); _Dcomplex csin(_Dcomplex); _Dcomplex ccos(_Dcomplex); _Dcomplex conj(_Dcomplex); double cabs(_Dcomplex); double carg(_Dcomplex); double creal(_Dcomplex); double cimag(_Dcomplex); _Fcomplex _Cbuild(float, float);
_Dcomplex ctan(_Dcomplex); _Dcomplex casin(_Dcomplex); _Dcomplex cacos(_Dcomplex); _Dcomplex catan(_Dcomplex); _Dcomplex csinh(_Dcomplex); _Dcomplex ccosh(_Dcomplex); _Dcomplex ctanh(_Dcomplex); _Dcomplex casinh(_Dcomplex); _Dcomplex cacosh(_Dcomplex); _Dcomplex catanh(_Dcomplex); 
