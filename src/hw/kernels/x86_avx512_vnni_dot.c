/* x86 AVX-512 VNNI: produto interno inteiro u8 x s8 -> int32 (o nucleo de produtos quantizados em 8 bits).
 * Para: Intel Cascade Lake/Ice Lake/Tiger Lake/Sapphire Rapids, AMD Zen 4 e Zen 5. Compilar: gcc -O2 -mavx512f -mavx512bw -mavx512vnni.
 * Ideias: VPDPBUSD multiplica 4 bytes SEM sinal de `a` por 4 bytes COM sinal de `b`, soma os 4 produtos e acumula na
 * faixa de 32 bits, numa instrucao (sem VNNI sao tres: maddubs + madd + add, e maddubs satura em 16 bits).
 * Armadilha: a ordem dos operandos importa (primeiro sem sinal, segundo com sinal); a versao sem saturacao estoura em
 * silencio se o acumulador de 32 bits passar de 2^31 (64 elementos por iteracao somam no maximo 16 * 4 * 255 * 128 por faixa).
 * Fonte: Intel Intrinsics Guide (_mm512_dpbusd_epi32, AVX512_VNNI), https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html
 * Conferido: compilado e executado nesta maquina (Tiger Lake, AVX512_VNNI), resultado exato contra o escalar. */
#include <immintrin.h>
#include <stddef.h>
#include <stdint.h>

int32_t dot_u8s8_vnni(const uint8_t *a, const int8_t *b, size_t n) {
    __m512i s = _mm512_setzero_si512();
    size_t i = 0;
    for (; i + 64 <= n; i += 64)
        s = _mm512_dpbusd_epi32(s, _mm512_loadu_si512((const void *)(a + i)), _mm512_loadu_si512((const void *)(b + i)));
    if (i < n) {      /* cauda de 1 a 63 bytes por mascara de bytes (AVX512BW) */
        const __mmask64 k = ~0ULL >> (64 - (n - i));
        s = _mm512_dpbusd_epi32(s, _mm512_maskz_loadu_epi8(k, a + i), _mm512_maskz_loadu_epi8(k, b + i));
    }
    return _mm512_reduce_add_epi32(s);
}

#ifdef HW_TEST
#include <stdio.h>
int main(void) {
    static uint8_t a[1000]; static int8_t b[1000];
    int bad = 0;
    if (!__builtin_cpu_supports("avx512vnni") || !__builtin_cpu_supports("avx512bw")) { puts("skip x86_avx512_vnni_dot (CPU has no AVX512_VNNI)"); return 77; }
    for (int i = 0; i < 1000; i++) { a[i] = (uint8_t)(i * 37 + 11); b[i] = (int8_t)(i * 53 - 97); }
    for (size_t n = 0; n <= 1000; n += (n < 140 ? 1 : 43)) {
        int32_t ref = 0; for (size_t i = 0; i < n; i++) ref += (int32_t)a[i] * (int32_t)b[i];
        const int32_t got = dot_u8s8_vnni(a, b, n);
        if (got != ref) { printf("FAIL n=%zu got=%d ref=%d\n", n, got, ref); bad = 1; }
    }
    puts(bad ? "FAIL x86_avx512_vnni_dot" : "ok x86_avx512_vnni_dot");
    return bad;
}
#endif
