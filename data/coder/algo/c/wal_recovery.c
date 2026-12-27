/* Recuperacao por registro previo (WAL) com refazer e desfazer, versao resumida do ARIES. Regra: o registro vai para o disco
 * antes da pagina que ele descreve, e o commit so vale com o registro gravado. A recuperacao repete a historia (refaz tudo que a
 * pagina ainda nao tem, pelo LSN) e desfaz quem nao terminou, gravando compensacoes: cair no meio dela e seguro. */
#include <string.h>

#define WL_PAGES 8
#define WL_TXN 64
#define WL_MAX 4096
typedef enum { WL_WRITE, WL_COMMIT, WL_ABORT, WL_UNDO } WlKind;       /* ABORT = desfeita por completo; UNDO = compensacao */
typedef struct { WlKind kind; int txn, page, old, new, undo_of; } WlRec;    /* LSN = indice + 1 */
typedef struct { int val, lsn; } WlPage;                              /* lsn = ultimo registro aplicado */
typedef struct { WlRec log[WL_MAX]; int nlog; WlPage page[WL_PAGES]; } WlDb;

static int wl_append(WlDb *d, WlRec r) { d->log[d->nlog++] = r; return d->nlog; }
void wal_write(WlDb *d, int txn, int page, int val) {
    int lsn = wl_append(d, (WlRec){WL_WRITE, txn, page, d->page[page].val, val, 0}); d->page[page] = (WlPage){val, lsn};
}
void wal_commit(WlDb *d, int txn) { wl_append(d, (WlRec){.kind = WL_COMMIT, .txn = txn}); }      /* aqui: fsync do registro */
/* desfaz, do fim para o comeco, as escritas ainda nao compensadas de cada transacao marcada; limit = no maximo tantas (-1 = todas) */
static int wl_undo(WlDb *d, const char *lose, int limit) {
    static char done[WL_MAX + 1]; int n = d->nlog; memset(done, 0, sizeof done);
    for (int i = 0; i < n; i++) if (d->log[i].kind == WL_UNDO) done[d->log[i].undo_of] = 1;
    for (int i = n - 1; i >= 0; i--) {
        WlRec r = d->log[i]; if (r.kind != WL_WRITE || !lose[r.txn] || done[i + 1]) continue;
        if (!limit--) return 0;
        int lsn = wl_append(d, (WlRec){WL_UNDO, r.txn, r.page, r.new, r.old, i + 1}); d->page[r.page] = (WlPage){r.old, lsn};
    }
    for (int t = 0; t < WL_TXN; t++) if (lose[t]) wl_append(d, (WlRec){.kind = WL_ABORT, .txn = t});
    return 1;
}
void wal_abort(WlDb *d, int txn) { char l[WL_TXN] = {0}; l[txn] = 1; wl_undo(d, l, -1); }
/* chame ao abrir, com o registro e as paginas que estavam em disco */
int wal_recover(WlDb *d, int limit) {
    char open[WL_TXN] = {0};
    for (int i = 0; i < d->nlog; i++) {                               /* analise e refazer numa passada */
        WlRec r = d->log[i]; if (r.kind == WL_COMMIT || r.kind == WL_ABORT) { open[r.txn] = 0; continue; }
        open[r.txn] = 1; if (d->page[r.page].lsn < i + 1) d->page[r.page] = (WlPage){r.new, i + 1};
    }
    return wl_undo(d, open, limit);
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    unsigned s = 1; static WlDb d, disk;
#define R(k) (s = s * 1103515245u + 12345u, (int)((s >> 8) % (k)))
    for (int t = 0; t < 1000; t++) {
        memset(&d, 0, sizeof d); memset(&disk, 0, sizeof disk); int lock[WL_PAGES], good[WL_PAGES] = {0}, cur[4], nt = 4; char dead[WL_TXN] = {0};
        for (int i = 0; i < WL_PAGES; i++) lock[i] = -1;
        for (int i = 0; i < 4; i++) cur[i] = i;
        int steps = R(100);
        for (int i = 0; i < steps; i++) {
            int k = R(4), x = cur[k], p = R(WL_PAGES), a = R(10);
            if (a < 7) { if (lock[p] < 0 || lock[p] == x) { lock[p] = x; wal_write(&d, x, p, 1 + R(1000)); } }        /* trava por pagina ate o fim */
            else if (nt < WL_TXN) {
                if (a < 9) wal_commit(&d, x); else { wal_abort(&d, x); dead[x] = 1; }
                for (int q = 0; q < WL_PAGES; q++) if (lock[q] == x) { if (!dead[x]) good[q] = d.page[q].val; lock[q] = -1; }
                cur[k] = nt++;
            }
            if (R(4) == 0) { p = R(WL_PAGES); disk.page[p] = d.page[p]; }                   /* pagina vai ao disco a qualquer hora, ate suja */
        }
        memcpy(disk.log, d.log, sizeof d.log); disk.nlog = d.nlog;                          /* queda: memoria perdida */
        for (int c = R(4); c > 0; c--) wal_recover(&disk, R(3));                            /* quedas durante a recuperacao */
        wal_recover(&disk, -1); for (int q = 0; q < WL_PAGES; q++) assert(disk.page[q].val == good[q]);
        int n = disk.nlog; wal_recover(&disk, -1); assert(disk.nlog == n);                  /* repetir nao muda nada */
    }
    puts("ok"); return 0;
}
