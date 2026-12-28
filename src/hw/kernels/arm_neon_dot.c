/* AArch64 NEON (Advanced SIMD): produto interno de float32.
 * Para: todo processador ARM de 64 bits (Cortex-A, Neoverse, Apple, Snapdragon, Exynos); NEON e obrigatorio no AArch64.
 * Compilar: aarch64-linux-gnu-gcc -O2 (nenhuma opcao extra).
 * Ideias: 4 floats por registrador de 128 bits; vfmaq_f32(acc, x, y) = acc + x*y fundido; quatro acumuladores independentes
 * (a soma de um nao espera a do outro: a latencia do FMA limita um acumulador so); vaddvq_f32 soma as 4 faixas.
 * Fonte: Arm Intrinsics Reference (vfmaq_f32, vaddvq_f32, vld1q_f32), https://arm-software.github.io/acle/neon_intrinsics/advsimd.html
 * Conferido: compilado cruzado e executado em emulacao (qemu-aarch64), nao em hardware ARM. */
#include <arm_neon.h>
#include <stddef.h>

float dot_neon(const float *a, const float *b, size_t n) {
    float32x4_t s0 = vdupq_n_f32(0), s1 = s0, s2 = s0, s3 = s0;
    size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        s0 = vfmaq_f32(s0, vld1q_f32(a + i), vld1q_f32(b + i));
        s1 = vfmaq_f32(s1, vld1q_f32(a + i + 4), vld1q_f32(b + i + 4));
        s2 = vfmaq_f32(s2, vld1q_f32(a + i + 8), vld1q_f32(b + i + 8));
        s3 = vfmaq_f32(s3, vld1q_f32(a + i + 12), vld1q_f32(b + i + 12));
    }
    for (; i + 4 <= n; i += 4) s0 = vfmaq_f32(s0, vld1q_f32(a + i), vld1q_f32(b + i));
    float s = vaddvq_f32(vaddq_f32(vaddq_f32(s0, s1), vaddq_f32(s2, s3)));
    for (; i < n; i++) s += a[i] * b[i];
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
        float got = dot_neon(a, b, n);
        if (fabs(got - ref) > 1e-3 * (1 + fabs(ref))) { printf("FAIL n=%zu got=%g ref=%g\n", n, got, ref); bad = 1; }
    }
    puts(bad ? "FAIL arm_neon_dot" : "ok arm_neon_dot");
    return bad;
}
#endif
