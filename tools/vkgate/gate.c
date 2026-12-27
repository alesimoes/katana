/* sonda do portao do kvk (kvk_gate_rec): sem modelo, alguns segundos de placa.
   Para cada tipo (1 evento do Vulkan esperado na placa, 2 laco no shader sobre memoria da CPU) mede:
     a) se o portao segura mesmo a fila (trabalho depois dele nao termina antes de a CPU abrir);
     b) o tempo da abertura ate o fim do trabalho, com a placa ja parada no portao, contra o caminho de hoje
        (gravar o despacho, enviar e esperar): mediana, p90 e maximo;
     c) portao segurado por 0,2 s, 1 s e 3 s (processo parado, depurador): continua valendo ou perde o dispositivo;
     d) tipo 2: tempo de uma desistencia inteira (para escolher o limite de voltas) e se a desistencia nao roda nada.
   Compilar (na raiz): gcc -O2 -I vk/include -I vk tools/vkgate/gate.c -o /mnt/dados/work-katana/presubmit/vkgate -ldl -lm
   Rodar: vkgate [tipo=0 (os dois)] [repeticoes=2000]. Durante (c) e (d) a placa fica presa por ate 3 s: a tela pode engasgar */
#define KVK_IMPL
#include "kvk.h"
#include "addc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void pause_s(double s) { const double t = now() + s; while (now() < t) ; }      /* espera ocupada, como o laco de geracao */
static int cmp(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static void stat3(const char *name, double *v, int n) {
    qsort(v, (size_t)n, sizeof *v, cmp);
    printf("   %-46s mediana %7.1f us, p90 %7.1f, max %8.1f (%d)\n", name, 1e6 * v[n / 2], 1e6 * v[n * 9 / 10], 1e6 * v[n - 1], n);
}

static KvkPipe P;
static KvkBuf D, IND;
enum { N = 64 };
static const struct { float c; uint32_t n; } PC = { 1.0f, N };

static float value(void) { float v[N]; if (!kvk_buf_read(D, 0, v, sizeof v)) { printf("   leitura falhou: %s\n", kvk_error()); exit(1); } return v[0]; }
/* grava portao + trabalho indireto e envia; a placa fica parada nele */
static int post(int kind) { return kvk_gate_rec(kind, IND) && kvk_dispatch_ind(P, &D, 1, &PC, sizeof PC, IND, 0) && kvk_flush(); }
static int open_gate(void) { uint32_t *a = kvk_gate_args(); a[0] = 1; a[1] = 1; a[2] = 1; a[3] = a[4] = a[5] = 0; return kvk_gate_open(); }

static int probe(int kind, int reps) {
    printf("portao tipo %d (%s)\n", kind, kind == 1 ? "vkCmdWaitEvents + vkSetEvent" : "laco no shader sobre memoria da CPU");
    float z[N] = { 0 };
    if (!kvk_buf_write(D, 0, z, sizeof z)) return 0;
    /* a) segura a fila? */
    if (!post(kind)) { printf("   gravacao falhou: %s\n", kvk_error()); return 0; }
    pause_s(0.05);
    const int held = kvk_busy() > 0;
    printf("   segura a fila por 50 ms: %s\n", held ? "sim" : "NAO (o driver nao espera: nao serve)");
    if (!open_gate()) { printf("   abrir falhou: %s\n", kvk_error()); return 0; }
    const int ps = kvk_gate_passed();
    const float v = value();
    printf("   depois de abrir: passou %d, valor %.0f (esperado 1)\n", ps, v);
    if (!held || ps != 1 || v != 1.0f) return 0;
    /* b) latencia */
    double *a = malloc(sizeof(double) * (size_t)reps), *b = malloc(sizeof(double) * (size_t)reps), *c = malloc(sizeof(double) * (size_t)reps);
    for (int i = 0; i < reps; i++) {
        if (!post(kind)) return 0;
        pause_s(200e-6);                 /* a placa chega ao portao e para */
        const double t0 = now();
        if (!open_gate()) return 0;
        const int p2 = kvk_gate_passed();
        const double t1 = now();
        while (kvk_busy() > 0) ;
        a[i] = now() - t0; c[i] = t1 - t0;
        if (p2 != 1) { printf("   repeticao %d: o portao desistiu\n", i); return 0; }
        if (!kvk_wait()) return 0;
        const double t2 = now();         /* caminho de hoje: grava, envia, espera */
        if (!kvk_dispatch(P, &D, 1, &PC, sizeof PC, 1, 1, 1) || !kvk_flush()) return 0;
        while (kvk_busy() > 0) ;
        b[i] = now() - t2;
        if (!kvk_wait()) return 0;
    }
    stat3("abrir -> trabalho pronto (portao)", a, reps);
    if (kind == 2) stat3("abrir -> a CPU ve que a placa passou", c, reps);
    stat3("gravar + enviar -> trabalho pronto (hoje)", b, reps);
    const float v2 = value();
    printf("   valor %.0f (esperado %d)\n", v2, 1 + 2 * reps);
    if (v2 != (float)(1 + 2 * reps)) return 0;
    /* d) desistencia (so tipo 2): nao abre; mede as voltas */
    if (kind == 2) {
        if (!kvk_buf_write(D, 0, z, sizeof z)) return 0;
        for (uint32_t lim = 1u << 16; lim <= 1u << 24; lim <<= 4) {
            kvk_gate_limit(lim);
            const double t0 = now();
            if (!post(kind)) return 0;
            const int p3 = kvk_gate_passed();
            const double dt = now() - t0;
            printf("   desistencia com %u voltas: %.3f ms (%.1f ns por volta), passou %d, valor %.0f (esperado 0)\n", lim, 1e3 * dt, 1e9 * dt / lim, p3, value());
            if (dt > 2.0) break;
        }
        kvk_gate_limit(0);
    }
    /* c) portao segurado */
    static const double hold[3] = { 0.2, 1.0, 3.0 };
    if (!kvk_buf_write(D, 0, z, sizeof z)) return 0;
    for (int i = 0; i < 3; i++) {
        if (kind == 2) kvk_gate_limit(0xffffffffu);
        if (!post(kind)) { printf("   segurar %.1f s: gravacao falhou: %s\n", hold[i], kvk_error()); return 0; }
        struct timespec ts = { (time_t)hold[i], (long)((hold[i] - (time_t)hold[i]) * 1e9) };
        nanosleep(&ts, NULL);
        const int ok = open_gate();
        const int p4 = ok ? kvk_gate_passed() : -1;
        const int w = kvk_wait();
        printf("   segurado %.1f s: abrir %d, passou %d, espera %d%s%s\n", hold[i], ok, p4, w, w ? "" : " erro: ", w ? "" : kvk_error());
        if (!w) return 0;
        printf("      valor %.0f (esperado %d se passou)\n", value(), i + 1);
    }
    kvk_gate_limit(0);
    free(a); free(b); free(c);
    return 1;
}

int main(int argc, char **argv) {
    const int kind = argc > 1 ? atoi(argv[1]) : 0, reps = argc > 2 ? atoi(argv[2]) : 2000;
    KvkInfo I;
    if (!kvk_init(&I)) { printf("kvk_init: %s\n", kvk_error()); return 1; }
    printf("dispositivo: %s\n", I.name);
    const uint32_t sid = 0, sv = N;
    P = kvk_pipe_create(addc_spv, sizeof addc_spv, 1, 8, &sid, &sv, 1);
    D = kvk_buf_create(N * 4, KVK_USAGE_RW); IND = kvk_buf_create(24, KVK_USAGE_IND);
    if (!P.p || !D.b || !IND.b) { printf("preparo: %s\n", kvk_error()); return 1; }
    int ok = 1;
    for (int k = 1; k <= 2; k++) if (!kind || kind == k) { const int r = probe(k, reps); printf("tipo %d: %s\n", k, r ? "ok" : "FALHOU"); ok &= r; }
    kvk_shutdown();
    return !ok;
}
