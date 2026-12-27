/* x86 AVX2 + FMA: produto interno de float32.
 * Para: Intel Haswell (2013) em diante, AMD Zen em diante. Compilar: gcc -O2 -mavx2 -mfma (ou target("avx2,fma") + despacho por CPUID).
 * Ideias: 8 floats por registrador ymm; dois acumuladores para quebrar a cadeia de dependencia do FMA
 * (a latencia do FMA limita um acumulador so); cauda escalar; reducao horizontal no fim.
 * Fonte: Intel Intrinsics Guide (_mm256_fmadd_ps, _mm256_loadu_ps), https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html
 * Conferido: compilado e executado nesta maquina (tools/hwtest/run.sh). */
#include <immintrin.h>
#include <stddef.h>

float dot_avx2(const float *a, const float *b, size_t n) {
    __m256 s0 = _mm256_setzero_ps(), s1 = _mm256_setzero_ps();
    size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        s0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), s0);
        s1 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 8), _mm256_loadu_ps(b + i + 8), s1);
    }
    if (i + 8 <= n) { s0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), s0); i += 8; }
    s0 = _mm256_add_ps(s0, s1);
    __m128 r = _mm_add_ps(_mm256_castps256_ps128(s0), _mm256_extractf128_ps(s0, 1));
    r = _mm_add_ps(r, _mm_movehl_ps(r, r));
    r = _mm_add_ss(r, _mm_shuffle_ps(r, r, 1));
    float s = _mm_cvtss_f32(r);
    for (; i < n; i++) s += a[i] * b[i];      /* cauda: menos de 8 elementos */
    return s;
}

#ifdef HW_TEST
#include <stdio.h>
#include <math.h>
int main(void) {
    static float a[1003], b[1003];
    int bad = 0;
    for (int i = 0; i < 1003; i++) { a[i] = (float)((i * 37) % 101) / 50.0f - 1.0f; b[i] = (float)((i * 53) % 89) / 40.0f - 1.0f; }
    for (size_t n = 0; n <= 1003; n += (n < 40 ? 1 : 107)) {
        double ref = 0; for (size_t i = 0; i < n; i++) ref += (double)a[i] * b[i];
        float got = dot_avx2(a, b, n);
        if (fabs(got - ref) > 1e-3 * (1 + fabs(ref))) { printf("FAIL n=%zu got=%g ref=%g\n", n, got, ref); bad = 1; }
    }
    puts(bad ? "FAIL x86_avx2_dot" : "ok x86_avx2_dot");
    return bad;
}
#endif
