/* Construcao de SSA: phis na fronteira de dominancia iterada e renomeacao pela arvore de dominadores (Cytron e outros).
 * Entrada: blocos com instrucoes dst = op(a, b) sobre variaveis; saida: cada definicao vira uma versao (valor) nova.
 * Forma minima: pode haver phi morto; use a analise de vida para podar. Valor 0 = indefinido. */
#include <string.h>

#define SS_B 16                               /* blocos */
#define SS_V 16                               /* variaveis */
#define SS_I 16                               /* instrucoes por bloco */
typedef struct { int dst, a, b; } SsIns;      /* -1 = ausente; entram variaveis, saem valores */
typedef struct { int n; SsIns ins[SS_I]; int nsucc, succ[2]; int npred, pred[SS_B]; int phi[SS_V]; int arg[SS_V][SS_B]; } SsBlock;   /* phi[v] = valor (0 = nao ha) */
typedef struct { int nb, nv, nval; SsBlock b[SS_B]; int idom[SS_B]; } SsFunc;

static void ss_order(SsFunc *f, int x, int *num, int *ord, int *k) {
    num[x] = 0;
    for (int i = 0; i < f->b[x].nsucc; i++) if (num[f->b[x].succ[i]] < 0) ss_order(f, f->b[x].succ[i], num, ord, k);
    num[x] = *k; ord[(*k)++] = x;
}
static void ss_idom(SsFunc *f) {
    int num[SS_B], ord[SS_B], k = 0; memset(num, -1, sizeof num); memset(f->idom, -1, sizeof f->idom);
    ss_order(f, 0, num, ord, &k); f->idom[0] = 0;
    for (int ch = 1; ch;) {
        ch = 0;
        for (int i = k - 2; i >= 0; i--) {
            int d = -1; const SsBlock *x = &f->b[ord[i]];
            for (int j = 0; j < x->npred; j++) {
                int a = x->pred[j]; if (f->idom[a] < 0) continue;
                if (d < 0) { d = a; continue; }
                while (a != d) { while (num[a] < num[d]) a = f->idom[a]; while (num[d] < num[a]) d = f->idom[d]; }
            }
            if (f->idom[ord[i]] != d) { f->idom[ord[i]] = d; ch = 1; }
        }
    }
}
static void ss_rename(SsFunc *f, int x, const int *in) {
    int cur[SS_V]; memcpy(cur, in, sizeof cur); SsBlock *b = &f->b[x];
    for (int v = 0; v < f->nv; v++) if (b->phi[v]) cur[v] = b->phi[v] = ++f->nval;
    for (int i = 0; i < b->n; i++) {
        SsIns *s = &b->ins[i];
        if (s->a >= 0) s->a = cur[s->a];
        if (s->b >= 0) s->b = cur[s->b];
        if (s->dst >= 0) s->dst = cur[s->dst] = ++f->nval;
    }
    for (int i = 0; i < b->nsucc; i++) {
        SsBlock *y = &f->b[b->succ[i]];
        for (int p = 0; p < y->npred; p++) if (y->pred[p] == x) for (int v = 0; v < f->nv; v++) if (y->phi[v]) y->arg[v][p] = cur[v];
    }
    for (int y = 1; y < f->nb; y++) if (f->idom[y] == x) ss_rename(f, y, cur);
}
/* preencha nb, nv, ins, n, succ, nsucc. O bloco 0 nao pode ter predecessores (crie uma entrada vazia se tiver). */
void ssa_build(SsFunc *f) {
    for (int i = 0; i < f->nb; i++) f->b[i].npred = 0;
    for (int i = 0; i < f->nb; i++) for (int j = 0; j < f->b[i].nsucc; j++) {
        SsBlock *y = &f->b[f->b[i].succ[j]]; int dup = 0;
        for (int p = 0; p < y->npred; p++) dup |= y->pred[p] == i;
        if (!dup) y->pred[y->npred++] = i;
    }
    ss_idom(f);
    char df[SS_B][SS_B] = {{0}};
    for (int x = 0; x < f->nb; x++) if (f->idom[x] >= 0) for (int p = 0; p < f->b[x].npred; p++)
        if (f->idom[f->b[x].pred[p]] >= 0) for (int a = f->b[x].pred[p]; a != f->idom[x]; a = f->idom[a]) df[a][x] = 1;
    for (int v = 0; v < f->nv; v++) {
        char def[SS_B] = {0};
        for (int x = 0; x < f->nb; x++) { f->b[x].phi[v] = 0; for (int i = 0; i < f->b[x].n; i++) def[x] |= f->b[x].ins[i].dst == v; }
        for (int ch = 1; ch;) {                /* um phi tambem e uma definicao: repete ate parar */
            ch = 0;
            for (int x = 0; x < f->nb; x++) if (def[x]) for (int y = 0; y < f->nb; y++) if (df[x][y] && !f->b[y].phi[v]) { f->b[y].phi[v] = 1; def[y] = 1; ch = 1; }
        }
    }
    int cur[SS_V] = {0}; f->nval = 0; ss_rename(f, 0, cur);
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
/* executa os dois programas pelo mesmo caminho: os valores lidos tem de ser iguais */
int main(void) {
    unsigned s = 4; int phis = 0;
#define R(k) (s = s * 1103515245u + 12345u, (int)((s >> 8) % (k)))
    for (int t = 0; t < 500; t++) {
        static SsFunc o, f; memset(&o, 0, sizeof o); o.nb = 8; o.nv = 4;
        for (int i = 0; i < 8; i++) {
            o.b[i].n = R(4); for (int k = 0; k < o.b[i].n; k++) o.b[i].ins[k] = (SsIns){R(4), R(4), R(4)};
            o.b[i].nsucc = i ? R(3) : 1; for (int k = 0; k < o.b[i].nsucc; k++) o.b[i].succ[k] = 1 + R(7);
        }
        f = o; ssa_build(&f);
        char def[400] = {0};
        for (int i = 0; i < 8; i++) if (f.idom[i] >= 0) {
            for (int v = 0; v < 4; v++) if (f.b[i].phi[v]) { phis++; assert(!def[f.b[i].phi[v]]++); }
            for (int k = 0; k < f.b[i].n; k++) assert(!def[f.b[i].ins[k].dst]++);        /* definicao unica */
        }
        long var[4] = {0}, val[400] = {0}; long tick = 0; int x = 0, from = -1;
        for (int step = 0; step < 60; step++) {
            long tmp[4];
            for (int v = 0; v < 4; v++) if (f.b[x].phi[v]) { int p = 0; while (f.b[x].pred[p] != from) p++; tmp[v] = val[f.b[x].arg[v][p]]; }
            for (int v = 0; v < 4; v++) if (f.b[x].phi[v]) { val[f.b[x].phi[v]] = tmp[v]; assert(tmp[v] == var[v]); }
            for (int k = 0; k < o.b[x].n; k++) {
                SsIns a = o.b[x].ins[k], b = f.b[x].ins[k];
                assert(var[a.a] == val[b.a] && var[a.b] == val[b.b]);
                var[a.dst] = val[b.dst] = ++tick;
            }
            if (!o.b[x].nsucc) break;
            from = x; x = o.b[x].succ[R(o.b[x].nsucc)];
        }
    }
    assert(phis > 100); puts("ok"); return 0;
}
