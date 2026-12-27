/* x86 AMX (AMX-TILE + AMX-INT8): bloco de produto de matrizes int8 -> int32 em registradores de tile.
 * Para: Intel Xeon Sapphire Rapids em diante (servidor). A documentacao de CPUID da AMD nao tem AMX; conferir sempre pelo CPUID.
 * Compilar: gcc -O2 -mamx-tile -mamx-int8.
 * Ideias: 8 tiles (tmm0-tmm7), cada um ate 16 linhas x 64 bytes; TDPBSSD faz, para cada linha i de A e cada linha l de B,
 *   C[i][j] += A[i][4l+0]*B[l][4j+0] + A[i][4l+1]*B[l][4j+1] + A[i][4l+2]*B[l][4j+2] + A[i][4l+3]*B[l][4j+3]
 * ou seja, um bloco inteiro 16 x 64 por 16 x 64 numa instrucao. B precisa estar re-empacotado nesse layout (grupos de 4).
 * Armadilhas: (1) no Linux o processo precisa pedir permissao antes do primeiro uso: arch_prctl(ARCH_REQ_XCOMP_PERM,
 * XFEATURE_XTILEDATA); sem isso a primeira instrucao de tile mata o processo com SIGILL. (2) o estado de tile e grande
 * (8 KiB): _tile_release() ao terminar, senao toda troca de contexto salva e restaura esse estado.
 * Fonte: Intel Intrinsics Guide (_tile_loadconfig, _tile_loadd, _tile_dpbssd, _tile_stored, _tile_release);
 * Linux: https://docs.kernel.org/arch/x86/xstate.html
 * Conferido: SO compilado nesta maquina. NAO executado: esta CPU (Tiger Lake) nao tem AMX; o teste sai com "skip". */
#include <immintrin.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t palette, start_row, rsv[14]; uint16_t colsb[16]; uint8_t rows[16]; } __attribute__((packed, aligned(64))) TileCfg;

/* C (16 x 16 int32) += A (16 x 64 int8) "vezes" B (16 x 64 int8, layout de grupos de 4 descrito acima) */
void amx_block_16x64(int32_t C[16][16], const int8_t A[16][64], const int8_t B[16][64]) {
    TileCfg cfg; memset(&cfg, 0, sizeof cfg);
    cfg.palette = 1;
    for (int t = 0; t < 3; t++) { cfg.colsb[t] = 64; cfg.rows[t] = 16; }
    _tile_loadconfig(&cfg);
    _tile_loadd(0, C, 64);       /* tmm0 = C; o ultimo argumento e o passo entre linhas, em bytes */
    _tile_loadd(1, A, 64);
    _tile_loadd(2, B, 64);
    _tile_dpbssd(0, 1, 2);       /* tmm0 += tmm1 (.) tmm2, bytes com sinal dos dois lados */
    _tile_stored(0, C, 64);
    _tile_release();
}

#ifdef HW_TEST
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <cpuid.h>
#define ARCH_REQ_XCOMP_PERM 0x1023
#define XFEATURE_XTILEDATA 18
int main(void) {
    unsigned a, b, c, d;
    if (!__get_cpuid_count(7, 0, &a, &b, &c, &d) || !(d & (1u << 24)) || !(d & (1u << 25))) { puts("skip x86_amx_int8 (CPU has no AMX-TILE/AMX-INT8)"); return 77; }
    if (syscall(SYS_arch_prctl, ARCH_REQ_XCOMP_PERM, XFEATURE_XTILEDATA) != 0) { puts("skip x86_amx_int8 (kernel refused AMX permission)"); return 77; }
    static int8_t A[16][64], B[16][64]; static int32_t C[16][16], R[16][16];
    for (int i = 0; i < 16; i++) for (int j = 0; j < 64; j++) { A[i][j] = (int8_t)(i * 7 + j * 3 - 50); B[i][j] = (int8_t)(i * 5 - j * 11 + 20); }
    for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) { C[i][j] = R[i][j] = i - j; }
    for (int i = 0; i < 16; i++) for (int l = 0; l < 16; l++) for (int j = 0; j < 16; j++) for (int k = 0; k < 4; k++)
        R[i][j] += (int32_t)A[i][4 * l + k] * (int32_t)B[l][4 * j + k];
    amx_block_16x64(C, A, B);
    const int bad = memcmp(C, R, sizeof C) != 0;
    puts(bad ? "FAIL x86_amx_int8" : "ok x86_amx_int8");
    return bad;
}
#endif
