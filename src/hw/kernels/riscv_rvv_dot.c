/* RISC-V V (RVV 1.0): produto interno de float32, agnostico ao tamanho do vetor.
 * Para: nucleos RISC-V com a extensao V 1.0 (obrigatoria no perfil RVA23). Compilar: clang --target=riscv64-linux-gnu -O2 -march=rv64gcv
 * (ou riscv64-linux-gnu-gcc -march=rv64gcv). Em tempo de execucao: syscall riscv_hwprobe (RISCV_HWPROBE_IMA_V) no Linux.
 * Ideias: VLEN nao e conhecido ao compilar. vsetvl(resto) devolve quantos elementos esta volta processa (vl), entao o laco
 * nao tem cauda escalar: a ultima volta so recebe um vl menor.
 * Armadilha: na ultima volta os elementos alem de vl do destino nao sao preservados pela politica padrao (tail agnostic);
 * um acumulador que atravessa as voltas precisa da variante _tu (tail undisturbed), senao a soma parcial se perde.
 * Fonte: RISC-V "V" Vector Extension 1.0, https://docs.riscv.org/reference/isa/v20260120/unpriv/v-st-ext.html ;
 * intrinsics: https://github.com/riscv-non-isa/rvv-intrinsic-doc
 * Conferido: compilado com clang para riscv64 e executado em emulacao (qemu-riscv64, VLEN 128, 256 e 1024) por um arnes
 * sem libc (tools/hwtest/rv_harness.c); nao em hardware RISC-V. */
#include <riscv_vector.h>
#include <stddef.h>

float dot_rvv(const float *a, const float *b, size_t n) {
    const size_t vlmax = __riscv_vsetvlmax_e32m1();
    vfloat32m1_t acc = __riscv_vfmv_v_f_f32m1(0.0f, vlmax);
    for (size_t vl; n > 0; n -= vl, a += vl, b += vl) {
        vl = __riscv_vsetvl_e32m1(n);
        acc = __riscv_vfmacc_vv_f32m1_tu(acc, __riscv_vle32_v_f32m1(a, vl), __riscv_vle32_v_f32m1(b, vl), vl);
    }
    const vfloat32m1_t zero = __riscv_vfmv_v_f_f32m1(0.0f, vlmax);
    return __riscv_vfmv_f_s_f32m1_f32(__riscv_vfredusum_vs_f32m1_f32m1(acc, zero, vlmax));
}
