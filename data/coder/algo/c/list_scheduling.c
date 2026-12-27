/* Escalonamento de instrucoes por lista: ordena um bloco para esconder latencias, com prioridade pelo caminho critico.
 * Entrada: dependencias (so para instrucoes anteriores), latencia de cada uma e quantas o processador inicia por ciclo. */

#define LS_MAX 128
typedef struct { int lat, ndep, dep[4]; } LsIns;

/* start[i] = ciclo em que i comeca; devolve o total de ciclos, ou -1 se n for grande demais */
int list_schedule(const LsIns *v, int n, int width, int *start) {
    int prio[LS_MAX], left = n, end = 0; if (n > LS_MAX || width < 1) return -1;
    for (int i = 0; i < n; i++) { prio[i] = v[i].lat; start[i] = -1; }
    for (int i = n - 1; i >= 0; i--) for (int k = 0; k < v[i].ndep; k++) { int d = v[i].dep[k]; if (prio[d] < v[d].lat + prio[i]) prio[d] = v[d].lat + prio[i]; }     /* maior caminho ate o fim */
    for (int t = 0; left; t++) for (int w = 0; w < width; w++) {
        int b = -1;
        for (int i = 0; i < n; i++) {
            if (start[i] >= 0 || (b >= 0 && prio[i] <= prio[b])) continue;
            int ok = 1; for (int k = 0; k < v[i].ndep && ok; k++) { int d = v[i].dep[k]; ok = start[d] >= 0 && start[d] + v[d].lat <= t; }
            if (ok) b = i;
        }
        if (b < 0) break;
        start[b] = t; left--; if (t + v[b].lat > end) end = t + v[b].lat;
    }
    return end;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    /* duas leituras (3 ciclos) e seus usos: em ordem 8 ciclos; intercaladas, 5 */
    LsIns a[4] = {{3, 0, {0}}, {1, 1, {0}}, {3, 0, {0}}, {1, 1, {2}}}; int st[LS_MAX]; assert(list_schedule(a, 4, 1, st) == 5 && list_schedule(a, 4, 2, st) == 4 && list_schedule(a, 0, 1, st) == 0);
    unsigned s = 1;
    for (int t = 0; t < 500; t++) {
        LsIns v[60]; int w = 1 + t % 4, sum = 0, crit = 0, far[60], use[2000] = {0};
        for (int i = 0; i < 60; i++) { s = s * 1103515245u + 12345u; v[i].lat = 1 + (s >> 8) % 5; v[i].ndep = i ? (s >> 12) % 4 : 0; far[i] = 0; for (int k = 0; k < v[i].ndep; k++) { s = s * 1103515245u + 12345u; v[i].dep[k] = (int)((s >> 8) % (unsigned)i); if (far[v[i].dep[k]] > far[i]) far[i] = far[v[i].dep[k]]; } far[i] += v[i].lat; if (far[i] > crit) crit = far[i]; sum += v[i].lat; }
        int len = list_schedule(v, 60, w, st); assert(len >= crit && len >= 60 / w && len <= sum);
        for (int i = 0; i < 60; i++) { assert(++use[st[i]] <= w); for (int k = 0; k < v[i].ndep; k++) assert(st[i] >= st[v[i].dep[k]] + v[v[i].dep[k]].lat); }
    }
    puts("ok"); return 0;
}
