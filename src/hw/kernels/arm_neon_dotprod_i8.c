/* AArch64 NEON com DotProd: produto interno inteiro s8 x s8 -> int32.
 * Para: nucleos com DotProd (opcional antes do Armv8.4, obrigatorio a partir dele): conferir antes de usar.
 * Compilar: aarch64-linux-gnu-gcc -O2 -march=armv8.2-a+dotprod. Em tempo de execucao conferir HWCAP_ASIMDDP (Linux).
 * Ideias: SDOT (vdotq_s32) multiplica 16 pares de bytes com sinal e acumula 4 produtos em cada faixa de 32 bits, numa
 * instrucao; sem DotProd sao vmull_s8 + vpadalq_s16 (duas instrucoes e metade da largura). Para u8 x s8 existe USDOT
 * (vusdotq_s32), que precisa de outra extensao: I8MM.
 * Fonte: Arm Intrinsics Reference (vdotq_s32, vaddvq_s32), https://arm-software.github.io/acle/neon_intrinsics/advsimd.html
 * Conferido: compilado cruzado e executado em emulacao (qemu-aarch64 -cpu max), resultado exato; nao em hardware ARM. */
#include <arm_neon.h>
#include <stddef.h>
#include <stdint.h>

int32_t dot_s8_neon(const int8_t *a, const int8_t *b, size_t n) {
    int32x4_t s0 = vdupq_n_s32(0), s1 = s0;
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        s0 = vdotq_s32(s0, vld1q_s8(a + i), vld1q_s8(b + i));
        s1 = vdotq_s32(s1, vld1q_s8(a + i + 16), vld1q_s8(b + i + 16));
    }
    if (i + 16 <= n) { s0 = vdotq_s32(s0, vld1q_s8(a + i), vld1q_s8(b + i)); i += 16; }
    int32_t s = vaddvq_s32(vaddq_s32(s0, s1));
    for (; i < n; i++) s += (int32_t)a[i] * (int32_t)b[i];
    return s;
}

#ifdef HW_TEST
#include <stdio.h>
int main(void) {
    static int8_t a[1000], b[1000];
    int bad = 0;
    for (int i = 0; i < 1000; i++) { a[i] = (int8_t)(i * 37 + 11); b[i] = (int8_t)(i * 53 - 97); }
    for (size_t n = 0; n <= 1000; n += (n < 70 ? 1 : 43)) {
        int32_t ref = 0; for (size_t i = 0; i < n; i++) ref += (int32_t)a[i] * (int32_t)b[i];
        const int32_t got = dot_s8_neon(a, b, n);
        if (got != ref) { printf("FAIL n=%zu got=%d ref=%d\n", n, got, ref); bad = 1; }
    }
    puts(bad ? "FAIL arm_neon_dotprod_i8" : "ok arm_neon_dotprod_i8");
    return bad;
}
#endif
