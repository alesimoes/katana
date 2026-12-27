/* x86 AVX-512F: produto interno de float32 com cauda por mascara.
 * Para: Intel Skylake-SP/Ice Lake/Tiger Lake/Sapphire Rapids, AMD Zen 4 e Zen 5. Compilar: gcc -O2 -mavx512f.
 * Ideias: 16 floats por zmm; a cauda nao precisa de laco escalar: uma mascara k (bit i = elemento i ativo) com
 * _mm512_maskz_loadu_ps le so os elementos ativos (os mascarados nao tocam a memoria e nao geram falha de pagina).
 * Fonte: Intel Intrinsics Guide (_mm512_fmadd_ps, _mm512_maskz_loadu_ps, _mm512_reduce_add_ps),
 * https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html
 * Conferido: compilado e executado nesta maquina (Tiger Lake, AVX-512). */
#include <immintrin.h>
#include <stddef.h>

float dot_avx512(const float *a, const float *b, size_t n) {
    __m512 s0 = _mm512_setzero_ps(), s1 = _mm512_setzero_ps();
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        s0 = _mm512_fmadd_ps(_mm512_loadu_ps(a + i), _mm512_loadu_ps(b + i), s0);
        s1 = _mm512_fmadd_ps(_mm512_loadu_ps(a + i + 16), _mm512_loadu_ps(b + i + 16), s1);
    }
    if (i + 16 <= n) { s0 = _mm512_fmadd_ps(_mm512_loadu_ps(a + i), _mm512_loadu_ps(b + i), s0); i += 16; }
    if (i < n) {      /* cauda de 1 a 15 elementos: mascara com os n - i bits baixos ligados */
        const __mmask16 k = (__mmask16)((1u << (n - i)) - 1u);
        s1 = _mm512_fmadd_ps(_mm512_maskz_loadu_ps(k, a + i), _mm512_maskz_loadu_ps(k, b + i), s1);
    }
    return _mm512_reduce_add_ps(_mm512_add_ps(s0, s1));
}

#ifdef HW_TEST
#include <stdio.h>
#include <math.h>
int main(void) {
    static float a[1003], b[1003];
    int bad = 0;
    if (!__builtin_cpu_supports("avx512f")) { puts("skip x86_avx512_dot (CPU has no AVX-512F)"); return 77; }
    for (int i = 0; i < 1003; i++) { a[i] = (float)((i * 37) % 101) / 50.0f - 1.0f; b[i] = (float)((i * 53) % 89) / 40.0f - 1.0f; }
    for (size_t n = 0; n <= 1003; n += (n < 70 ? 1 : 107)) {
        double ref = 0; for (size_t i = 0; i < n; i++) ref += (double)a[i] * b[i];
        float got = dot_avx512(a, b, n);
        if (fabs(got - ref) > 1e-3 * (1 + fabs(ref))) { printf("FAIL n=%zu got=%g ref=%g\n", n, got, ref); bad = 1; }
    }
    puts(bad ? "FAIL x86_avx512_dot" : "ok x86_avx512_dot");
    return bad;
}
#endif
