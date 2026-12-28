/* Protocolo MESI de coerencia de cache, uma linha de memoria e varios nucleos. Mostra por que duas variaveis quentes na mesma
 * linha (falso compartilhamento) custam uma invalidacao a cada escrita. */

typedef enum { M_I, M_S, M_E, M_M } Mesi;                    /* invalida, compartilhada, exclusiva limpa, modificada */
#define MS_CPUS 8
typedef struct { Mesi st[MS_CPUS]; int data[MS_CPUS], mem, ncpu; long bus_reads, invalidations, writebacks; } MesiLine;    /* zere e defina ncpu */

int mesi_read(MesiLine *l, int c) {
    if (l->st[c] != M_I) return l->data[c];
    int shared = 0; l->bus_reads++;
    for (int i = 0; i < l->ncpu; i++) if (i != c && l->st[i] != M_I) {
        if (l->st[i] == M_M) { l->mem = l->data[i]; l->writebacks++; }      /* o dono entrega e grava na memoria */
        l->st[i] = M_S; shared = 1;
    }
    l->data[c] = l->mem; l->st[c] = shared ? M_S : M_E; return l->data[c];
}
void mesi_write(MesiLine *l, int c, int v) {
    if (l->st[c] == M_I || l->st[c] == M_S) {                /* precisa da posse: derruba as outras copias */
        if (l->st[c] == M_I) l->bus_reads++;
        for (int i = 0; i < l->ncpu; i++) if (i != c && l->st[i] != M_I) {
            if (l->st[i] == M_M) { l->mem = l->data[i]; l->writebacks++; }
            l->st[i] = M_I; l->invalidations++;
        }
    }
    l->st[c] = M_M; l->data[c] = v;                          /* de E para M nao ha trafego */
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    MesiLine l = {.ncpu = 4, .mem = 7}; assert(mesi_read(&l, 0) == 7 && l.st[0] == M_E); mesi_write(&l, 0, 8); assert(l.st[0] == M_M && !l.invalidations && l.mem == 7);
    assert(mesi_read(&l, 1) == 8 && l.st[0] == M_S && l.st[1] == M_S && l.mem == 8); mesi_write(&l, 1, 9); assert(l.st[0] == M_I && l.invalidations == 1 && mesi_read(&l, 0) == 9);
    MesiLine f = {.ncpu = 2}; for (int i = 0; i < 1000; i++) mesi_write(&f, i & 1, i); assert(f.invalidations == 999);       /* pingue-pongue */
    MesiLine g = {.ncpu = 2}; for (int i = 0; i < 1000; i++) mesi_write(&g, 0, i); assert(!g.invalidations && g.bus_reads == 1);
    unsigned s = 1; int last = 0; MesiLine r = {.ncpu = 8};
    for (int i = 0; i < 100000; i++) {
        s = s * 1103515245u + 12345u; int c = (s >> 8) % 8; if ((s >> 16) % 3) assert(mesi_read(&r, c) == last); else mesi_write(&r, c, last = i);
        int own = 0, any = 0; for (int k = 0; k < 8; k++) { own += r.st[k] >= M_E; any += r.st[k] != M_I; if (r.st[k] != M_I) assert(r.data[k] == last); }
        assert(own <= 1 && (!own || any == 1));              /* quem tem posse esta sozinho; ninguem le valor velho */
        if (!own) assert(r.mem == last || !any);
    }
    puts("ok"); return 0;
}
