/* AArch64 SVE: produto interno de float32, agnostico ao tamanho do vetor.
 * Para: nucleos com SVE/SVE2 (Neoverse V1/N2/V2, Cortex-X2 em diante, Fujitsu A64FX). Compilar: aarch64-linux-gnu-gcc -O2 -march=armv8-a+sve.
 * Em tempo de execucao conferir HWCAP_SVE (Linux).
 * Ideias: o tamanho do vetor nao e conhecido ao compilar (128 a 2048 bits); svcntw() diz quantos float32 cabem. O laco
 * nao tem cauda escalar: svwhilelt_b32(i, n) gera o predicado dos elementos ainda validos, a carga com predicado nao le
 * alem de n, e svmla_f32_m so atualiza as faixas ativas (as inativas ficam com o acumulador).
 * Armadilha: nunca declarar vetor SVE em struct ou array nem assumir largura fixa (sizeof nao existe para svfloat32_t).
 * Fonte: Arm C Language Extensions for SVE (svwhilelt_b32, svld1_f32, svmla_f32_m, svaddv_f32, svcntw),
 * https://learn.arm.com/insights/sve/ e https://arm-software.github.io/acle/main/acle.html
 * Conferido: compilado cruzado e executado em emulacao (qemu-aarch64 -cpu max) com vetores de 128, 256, 512 e 2048 bits;
 * nao em hardware ARM. */
#include <arm_sve.h>
#include <stddef.h>
#include <stdint.h>

float dot_sve(const float *a, const float *b, size_t n) {
    svfloat32_t acc = svdup_n_f32(0);
    const uint64_t step = svcntw();
    for (uint64_t i = 0; i < n; i += step) {
        const svbool_t pg = svwhilelt_b32_u64(i, (uint64_t)n);
        acc = svmla_f32_m(pg, acc, svld1_f32(pg, a + i), svld1_f32(pg, b + i));
    }
    return svaddv_f32(svptrue_b32(), acc);
}

#ifdef HW_TEST
#include <stdio.h>
#include <math.h>
int main(void) {
    static float a[1003], b[1003];
    int bad = 0;
    for (int i = 0; i < 1003; i++) { a[i] = (float)((i * 37) % 101) / 50.0f - 1.0f; b[i] = (float)((i * 53) % 89) / 40.0f - 1.0f; }
    for (size_t n = 0; n <= 1003; n += (n < 140 ? 1 : 107)) {
        double ref = 0; for (size_t i = 0; i < n; i++) ref += (double)a[i] * b[i];
        float got = dot_sve(a, b, n);
        if (fabs(got - ref) > 1e-3 * (1 + fabs(ref))) { printf("FAIL n=%zu got=%g ref=%g\n", n, got, ref); bad = 1; }
    }
    printf("%s arm_sve_dot (vector = %d bits)\n", bad ? "FAIL" : "ok", (int)svcntb() * 8);
    return bad;
}
#endif
