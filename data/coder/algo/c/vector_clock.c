/* Relogio vetorial: diz se um evento aconteceu antes de outro ou se foram concorrentes (conflito a resolver). */

#define VC_N 8                        /* processos */
typedef struct { unsigned c[VC_N]; } VClock;                  /* comece zerado */
typedef enum { VC_EQUAL, VC_BEFORE, VC_AFTER, VC_CONCURRENT } VcOrder;

void vc_tick(VClock *v, int me) { v->c[me]++; }               /* evento local ou envio (mande uma copia depois do tick) */
void vc_receive(VClock *v, int me, const VClock *msg) { for (int i = 0; i < VC_N; i++) if (msg->c[i] > v->c[i]) v->c[i] = msg->c[i]; v->c[me]++; }
VcOrder vc_compare(const VClock *a, const VClock *b) {
    int less = 0, more = 0; for (int i = 0; i < VC_N; i++) { less |= a->c[i] < b->c[i]; more |= a->c[i] > b->c[i]; }
    return less ? (more ? VC_CONCURRENT : VC_BEFORE) : more ? VC_AFTER : VC_EQUAL;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    enum { E = 200 }; static char hb[E][E]; static VClock at[E]; unsigned s = 1;
    for (int t = 0; t < 30; t++) {                            /* contra o fecho transitivo de "aconteceu antes" */
        VClock v[VC_N]; int last[VC_N]; memset(v, 0, sizeof v); memset(hb, 0, sizeof hb); for (int i = 0; i < VC_N; i++) last[i] = -1;
        for (int e = 0; e < E; e++) {
            s = s * 1103515245u + 12345u; int p = (s >> 8) % VC_N, m = (s >> 16) % 3 && e ? (int)((s >> 18) % (unsigned)e) : -1;
            if (m >= 0) vc_receive(&v[p], p, &at[m]); else vc_tick(&v[p], p);
            for (int k = 0; k < 2; k++) { int f = k ? m : last[p]; if (f < 0) continue; hb[f][e] = 1; for (int x = 0; x < e; x++) hb[x][e] |= hb[x][f]; }
            at[e] = v[p]; last[p] = e;
        }
        for (int a = 0; a < E; a++) for (int b = 0; b < E; b++) assert(vc_compare(&at[a], &at[b]) == (a == b ? VC_EQUAL : hb[a][b] ? VC_BEFORE : hb[b][a] ? VC_AFTER : VC_CONCURRENT));
    }
    puts("ok"); return 0;
}
