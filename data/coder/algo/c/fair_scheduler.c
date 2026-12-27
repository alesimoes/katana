/* Escalonador justo por tempo virtual: roda sempre a tarefa que menos recebeu CPU em proporcao ao peso.
 * Procura linear; com muitas tarefas, guarde-as numa arvore ordenada ou num heap por vtime. */
#include <stdint.h>

#define FS_N 64
#define FS_UNIT 1024                  /* peso normal */
typedef struct { uint64_t vtime; uint32_t weight; int runnable; } FsTask;
typedef struct { FsTask t[FS_N]; int n; uint64_t min; } FairSched;

/* devolve o id, ou -1 */
int fs_add(FairSched *s, uint32_t weight) {
    if (s->n == FS_N || !weight) return -1;
    s->t[s->n] = (FsTask){s->min, weight, 1}; return s->n++;
}
/* quem dormiu nao acumula credito: volta no minimo atual, senao tomaria a CPU por muito tempo */
void fs_wake(FairSched *s, int id) { FsTask *t = &s->t[id]; if (t->runnable) return; t->runnable = 1; if (t->vtime < s->min) t->vtime = s->min; }
void fs_sleep(FairSched *s, int id) { s->t[id].runnable = 0; }
/* proxima tarefa, ou -1 se nada para rodar */
int fs_pick(FairSched *s) {
    int b = -1; for (int i = 0; i < s->n; i++) if (s->t[i].runnable && (b < 0 || s->t[i].vtime < s->t[b].vtime)) b = i;
    if (b >= 0 && s->t[b].vtime > s->min) s->min = s->t[b].vtime;        /* so cresce */
    return b;
}
/* cobra o tempo usado (ns): peso maior, relogio virtual mais lento */
void fs_charge(FairSched *s, int id, uint64_t ns) { s->t[id].vtime += ns * FS_UNIT / s->t[id].weight; }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void) {
    static FairSched s; double got[3] = {0}; assert(fs_pick(&s) == -1);
    fs_add(&s, 1024); fs_add(&s, 2048); fs_add(&s, 1024);
    for (int i = 0; i < 40000; i++) { int k = fs_pick(&s); got[k] += 1000; fs_charge(&s, k, 1000); }
    assert(fabs(got[1] / got[0] - 2) < 0.01 && fabs(got[2] / got[0] - 1) < 0.01);     /* proporcional ao peso */
    fs_sleep(&s, 0); for (int i = 0; i < 10000; i++) { int k = fs_pick(&s); assert(k != 0); fs_charge(&s, k, 1000); }
    fs_wake(&s, 0); int run = 0, best = 0;
    for (int i = 0; i < 1000; i++) { int k = fs_pick(&s); run = k == 0 ? run + 1 : 0; if (run > best) best = run; fs_charge(&s, k, 1000); }
    assert(best <= 3);                                       /* quem acordou nao monopoliza */
    puts("ok"); return 0;
}
