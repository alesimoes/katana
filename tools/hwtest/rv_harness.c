/* Arnes sem libc para rodar src/hw/kernels/riscv_rvv_dot.c no qemu-riscv64 (a maquina nao tem a libc de riscv64).
 * Compara dot_rvv com a soma escalar para varios tamanhos; sai com 0 se tudo confere. */
#include <stddef.h>
float dot_rvv(const float *a, const float *b, size_t n);
static long sys(long n, long a0, long a1, long a2) {
    register long x10 __asm__("a0") = a0, x11 __asm__("a1") = a1, x12 __asm__("a2") = a2, x17 __asm__("a7") = n;
    __asm__ volatile("ecall" : "+r"(x10) : "r"(x11), "r"(x12), "r"(x17) : "memory");
    return x10;
}
static float a[1003], b[1003];
void _start(void) {
    int bad = 0;
    for (int i = 0; i < 1003; i++) { a[i] = (float)((i * 37) % 101) / 50.0f - 1.0f; b[i] = (float)((i * 53) % 89) / 40.0f - 1.0f; }
    for (size_t n = 0; n <= 1003; n += (n < 140 ? 1 : 107)) {
        double ref = 0; for (size_t i = 0; i < n; i++) ref += (double)a[i] * b[i];
        double d = (double)dot_rvv(a, b, n) - ref, ar = ref < 0 ? -ref : ref;
        if (d < 0) d = -d;
        if (d > 1e-3 * (1 + ar)) bad = 1;
    }
    if (bad) sys(64, 1, (long)"FAIL riscv_rvv_dot\n", 19); else sys(64, 1, (long)"ok riscv_rvv_dot\n", 17);
    sys(93, bad, 0, 0);
    for (;;) {}
}
