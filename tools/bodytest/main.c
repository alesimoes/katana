#include <unistd.h>
/* ---------- tools/bodytest/main.c: invariantes da anatomia (src/body/anatomy_*.c), fora do binario ----------
 * bodytest [pasta]                     todas as conferencias; com pasta, deixa la os GLB feitos
 * bodytest make <kind> <json> <glb> [altura]    um pedido como o do estudio
 * bodytest view <kind> <raca|-> <prefixo> [h m idade mulher]   duas folhas PPM (corpo e detalhes) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#define BODY_ALONE
#include "body/all.c"
#include "view.h"
static int g_n, g_bad;
#define CHECK(c, ...) do { g_n++; if (!(c)) { g_bad++; printf("  FALHOU: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int near_(double a, double b, double rel) { return fabs(a - b) <= rel * fmax(fabs(a), fabs(b)) + 1e-12; }

static void t_skeleton(const AnBody *b, const char *w) {
    static const char *const ROLE[] = {"root", "pelvis", "spine", "chest", "neck", "head", "jaw", "eye", "ear", "tail", "girdle", "fore_1", "fore_2", "fore_3", "fore_4", "fore_5", "finger", "hind_1", "hind_2", "hind_3", "hind_4", "hind_5"};
    double sum = 0;
    for (int i = 0; i < b->nb; i++) {
        const AnBone *o = &b->bone[i]; int known = 0; for (size_t k = 0; k < sizeof ROLE / sizeof *ROLE; k++) known |= !strcmp(o->role, ROLE[k]);
        CHECK(known, "%s: %s tem papel desconhecido '%s'", w, o->name, o->role); CHECK(i ? o->parent >= 0 && o->parent < i : o->parent == -1, "%s: pai de %s", w, o->name);
        for (int k = 0; k < i; k++) CHECK(strcmp(b->bone[k].name, o->name), "%s: nome repetido %s", w, o->name);
        const AnV x = an_axis(o, 0), y = an_axis(o, 1), z = an_axis(o, 2); CHECK(an_len(an_sub(an_cross(x, y), z)) < 1e-4 && fabs(an_dot(x, y)) < 1e-4 && fabs(an_len(x) - 1) < 1e-4, "%s: eixos de %s", w, o->name);
        CHECK(an_blen(o) > 0 && an_len(an_sub(an_mad(an_f3(o->head), y, an_blen(o)), an_f3(o->tail))) < 1e-4 * (1 + b->height), "%s: Y de %s nao segue o osso", w, o->name);
        for (int a = 0; a < 3; a++) CHECK(o->lim[a][0] <= 0 && o->lim[a][1] >= 0, "%s: o repouso esta fora do limite de %s, eixo %d: %.1f a %.1f", w, o->name, a, o->lim[a][0], o->lim[a][1]);
        CHECK(o->mass >= 0, "%s: massa negativa em %s", w, o->name); sum += o->mass;
        const size_t l = strlen(o->name);
        if (l > 2 && !strcmp(o->name + l - 2, "_L")) {
            char n[24]; snprintf(n, sizeof n, "%s", o->name); n[l - 1] = 'R'; const int r = an_bone(b, n); CHECK(r >= 0, "%s: falta %s", w, n); if (r < 0) continue; const AnBone *q = &b->bone[r];
            CHECK(fabs(o->head[0] + q->head[0]) < 1e-5 && fabs(o->head[1] - q->head[1]) < 1e-5 && fabs(o->head[2] - q->head[2]) < 1e-5 && o->head[0] > 0, "%s: %s nao espelha", w, o->name); CHECK(near_(o->mass, q->mass, 1e-4), "%s: massa de %s", w, o->name);
            CHECK(near_(o->lim[0][1], q->lim[0][1], 1e-4) && near_(o->lim[1][1], -q->lim[1][0], 1e-4) && near_(o->lim[2][1], -q->lim[2][0], 1e-4), "%s: limites de %s nao espelham", w, o->name); }
    }
    CHECK(near_(sum, b->mass, .01), "%s: os ossos somam %.4g kg de %.4g", w, sum, b->mass); CHECK(near_(b->fat_kg + b->muscle_kg + b->other_kg, b->mass, .001) && b->fat_kg > 0 && b->muscle_kg > 0 && b->other_kg > 0, "%s: composicao %.3g + %.3g + %.3g de %.4g", w, b->fat_kg, b->muscle_kg, b->other_kg, b->mass);
    double mv = 0; for (int i = 0; i < b->nm; i++) { const AnMuscle *u = &b->musc[i]; mv += u->vol; CHECK(u->b0 >= 0 && u->b1 >= 0 && u->b0 < b->nb && u->b1 < b->nb && u->vol > 0 && u->len > 0 && u->belly > 0, "%s: musculo %s", w, u->name); }
    CHECK(mv * 1060 < b->muscle_kg * 1.05, "%s: os musculos listados pesam %.3g kg, mais que os %.3g do corpo", w, mv * 1060, b->muscle_kg);
    for (int i = 0; i < b->nk; i++) CHECK(b->mark[i].bone >= 0, "%s: ponto %s sem osso", w, b->mark[i].name);
}
typedef struct { float p[3]; int id; } Wd;
static int wcmp(const void *a, const void *b) { return memcmp(a, b, 12); }
static int ecmp(const void *a, const void *b) { const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static void t_mesh(const AnBody *b, const char *w, long max) {
    const AnMesh *m = &b->mesh; CHECK(m->nt > 0 && m->nt <= max, "%s: %d triangulos de %ld", w, m->nt, max);
    int bn = 0, bw = 0, bj = 0, bi = 0; double lo = 1e9, hi = -1e9;
    for (int i = 0; i < m->nv; i++) { const double l = an_len(an_f3(m->nrm + 3 * i)); bn += !(fabs(l - 1) < 1e-3); double s = 0; for (int k = 0; k < 4; k++) { s += m->weight[4 * i + k]; bj += m->joint[4 * i + k] >= b->nb; bw += k && m->weight[4 * i + k] > m->weight[4 * i + k - 1] + 1e-6; } bw += !(fabs(s - 1) < 1e-4); lo = fmin(lo, m->pos[3 * i + 1]); hi = fmax(hi, m->pos[3 * i + 1]); bi += !(m->fat[i] >= 0 && m->fat[i] < .2); }
    int root = 0; for (int i = 0; i < m->nv; i++) root += m->joint[4 * i] == 0; CHECK(!root, "%s: %d vertices presos na raiz (peso sem solucao)", w, root);
    CHECK(!bn, "%s: %d normais", w, bn); CHECK(!bw && !bj, "%s: pesos %d, juntas %d", w, bw, bj); CHECK(!bi, "%s: gordura em %d vertices", w, bi); CHECK(fabs(lo) < .02 * b->height, "%s: o chao esta em %.4f m", w, lo);
    /* pele fechada: vertices soldados pela posicao, cada aresta usada uma vez em cada sentido */
    Wd *d = malloc(sizeof *d * (size_t)m->nv); int *id = malloc(sizeof(int) * (size_t)m->nv); for (int i = 0; i < m->nv; i++) { for (int k = 0; k < 3; k++) d[i].p[k] = m->pos[3 * i + k] + 0.0f; d[i].id = i; } qsort(d, (size_t)m->nv, sizeof *d, wcmp); int c = -1; for (int i = 0; i < m->nv; i++) { if (!i || wcmp(&d[i], &d[i - 1])) c = i; id[d[i].id] = c; }
    uint64_t *e = malloc(8 * 3 * (size_t)m->nt), *r = malloc(8 * 3 * (size_t)m->nt); int n = 0, deg = 0, flip = 0; double vol = 0, area0 = 0;
    for (int i = 0; i < m->nt; i++) { const uint32_t *t = m->idx + 3 * i; const AnV p = an_f3(m->pos + 3 * t[0]), q = an_f3(m->pos + 3 * t[1]), s = an_f3(m->pos + 3 * t[2]), a = an_cross(an_sub(q, p), an_sub(s, p)); area0 = an_len(a); deg += area0 < 1e-14; if (m->part[i] == 2) continue; vol += m->part[i] == 1 ? 0 : an_dot(p, an_cross(q, s)) / 6;
        flip += an_dot(an_unit(a), an_unit(an_add(an_add(an_f3(m->nrm + 3 * t[0]), an_f3(m->nrm + 3 * t[1])), an_f3(m->nrm + 3 * t[2])))) < 0; for (int k = 0; k < 3; k++) { const uint64_t x = (uint64_t)id[t[k]], y = (uint64_t)id[t[(k + 1) % 3]]; e[n] = x << 32 | y; r[n++] = y << 32 | x; } }
    qsort(e, (size_t)n, 8, ecmp); qsort(r, (size_t)n, 8, ecmp); int open = 0, dup = 0; for (int i = 0; i < n; i++) { open += e[i] != r[i]; dup += i && e[i] == e[i - 1]; }
    CHECK(!deg, "%s: %d triangulos sem area", w, deg); CHECK(!open && !dup, "%s: arestas abertas %d, repetidas %d", w, open, dup); CHECK(flip <= m->nt / 200, "%s: %d faces contra a normal", w, flip);
    CHECK(near_(vol * b->density, b->mass, .06), "%s: o volume da pele da %.4g kg de %.4g", w, vol * b->density, b->mass);
    free(d); free(id); free(e); free(r);
}
/* [LEVA] fracao da massa e posicao do centro de massa (fracao do comprimento a partir da ponta proximal), mulher e homem */
enum { AL_HEAD, AL_TRUNK, AL_UPPERARM, AL_FOREARM, AL_HAND, AL_THIGH, AL_SHANK, AL_FOOT, AL_N };
static const float AN_LEVA[AL_N][4] = {{.0668f, .0694f, .5894f, .5976f}, {.4257f, .4346f, .4151f, .4486f}, {.0255f, .0271f, .5754f, .5772f}, {.0138f, .0162f, .4559f, .4574f}, {.0056f, .0061f, .7474f, .7900f}, {.1478f, .1416f, .3612f, .4095f}, {.0481f, .0433f, .4416f, .4459f}, {.0129f, .0137f, .4014f, .4415f}};
/* fracao da massa por segmento do adulto contra [LEVA]; o corte entre segmentos nao e o mesmo, entao a folga e larga */
static void t_segments(const AnBody *b, int f) {
    double s[AL_N] = {0}; static const char *const N[AL_N] = {"cabeca", "tronco", "braco", "antebraco", "mao", "coxa", "perna", "pe"};
    for (int i = 0; i < b->nb; i++) { const char *r = b->bone[i].role; const int k = !strcmp(r, "head") || !strcmp(r, "jaw") || !strcmp(r, "eye") || !strcmp(r, "neck") ? AL_HEAD : !strcmp(r, "fore_1") ? AL_UPPERARM : !strcmp(r, "fore_2") ? AL_FOREARM : !strcmp(r, "fore_3") || !strcmp(r, "finger") ? AL_HAND : !strcmp(r, "hind_1") ? AL_THIGH : !strcmp(r, "hind_2") ? AL_SHANK : !strncmp(r, "hind_", 5) ? AL_FOOT : AL_TRUNK; s[k] += b->bone[i].mass / b->mass / (k == AL_HEAD || k == AL_TRUNK ? 1 : 2); }
    for (int k = 0; k < AL_N; k++) { const double x = AN_LEVA[k][f ? 0 : 1]; printf("  %s %-9s %.1f %% da massa, publicado %.1f\n", f ? "mulher" : "homem ", N[k], 100 * s[k], 100 * x); CHECK(near_(s[k], x, .40), "massa de %s", N[k]); }
}
static char g_dir[3000];
static void t_make(const char *kind, const char *spec, double h, int want) {
    char out[3300], w[400]; snprintf(w, sizeof w, "%s %s", kind, spec); static int seq; snprintf(out, sizeof out, "%s/%02d_%s.glb", g_dir, seq++, kind); StAsk a = {"t", kind, spec, out, {0, h, 0}, 7, 20000}; StGot g; const double t = now(); const int ok = an_make(&a, &g);
    printf("%-6s %s\n         %s%s%s [%.1f s]\n", ok ? "ok" : "recusa", w, ok ? g.note : g.error, ok ? "" : " -> ", ok ? "" : g.next, now() - t); CHECK(ok == want, "%s: devolveu %d", w, ok); if (!ok) { CHECK(g.error[0] && g.next[0], "%s: recusa sem motivo ou sem proximo passo", w); CHECK(access(out, F_OK) != 0, "%s: recusou e gravou", w); }
}
static int params(const char *kind, const char *breed, AnParams *p) { memset(p, 0, sizeof *p); p->fat = -1; p->muscle = 1; p->max_tris = 20000; for (size_t i = 0; i < sizeof AN_KIND / sizeof *AN_KIND; i++) if (!strcmp(kind, AN_KIND[i].kind)) { p->species = AN_KIND[i].sp; p->age = AN_KIND[i].age; p->female = AN_KIND[i].female > 0; snprintf(p->breed, sizeof p->breed, "%s", breed ? breed : AN_KIND[i].breed); return 1; } return 0; }
static void view(const AnBody *b, const char *pre) {
    const double H = b->height; const int sp = b->par.species; char f[3300]; const double r = sp == AN_HUMAN ? H * .56 : sp == AN_BIRD ? H * 1.0 : H * .95, y = sp ? H * .62 : H / 2; const AnBone *q = &b->bone[an_bone(b, "head")]; const double cy = sp ? (q->head[1] + q->tail[1]) / 2 : H * .93, cz = sp ? (q->head[2] + q->tail[2]) / 2 : 0, R = sp ? an_blen(q) * .95 : H * .09;
    const View a[4] = {{90, 0, y, 0, r}, {0, 0, y, 0, r}, {180, 0, y, 0, r}, {40, 0, y, 0, r}}, h[4] = {{90, 0, cy, cz, R}, {0, 0, cy, cz, R}, {40, 0, cy, cz, R}, {60, 0, H * .2, 0, H * .3}};
    const int hd = an_bone(b, sp ? sp == AN_BIRD ? "tarsometatarsus_L" : "fore_paw_L" : "hand_L"); if (hd >= 0) { const AnBone *o = &b->bone[hd]; const double x = (o->head[0] + o->tail[0]) / 2, yy = (o->head[1] + o->tail[1]) / 2, z = (o->head[2] + o->tail[2]) / 2, s = sp ? H * .15 : H * .075;
        const View d[4] = {{90, x, yy, z, s}, {0, x, yy, z, s}, {-90, x, yy, z, s}, {45, x, yy, z, s}}; snprintf(f, sizeof f, "%s_hand.ppm", pre); view_sheet(b, d, 4, 620, 620, 0, f); }      /* a mao inteira, dos dois lados */
    snprintf(f, sizeof f, "%s_body.ppm", pre); view_sheet(b, a, 4, 700, 700, 0, f); snprintf(f, sizeof f, "%s_head.ppm", pre); view_sheet(b, h, 4, 620, 620, 0, f); snprintf(f, sizeof f, "%s_weights.ppm", pre); view_sheet(b, a, 4, 700, 700, 1, f);
}
int main(int c, char **v) {
    char err[200]; AnBody *b = calloc(1, sizeof *b); AnParams p;
    if (c >= 5 && !strcmp(v[1], "make")) { StAsk a = {"t", v[2], v[3], v[4], {0, c > 5 ? atof(v[5]) : 0, 0}, 1, 20000}; StGot g; const int ok = an_make(&a, &g); printf("%s\n", ok ? g.note : g.error); if (!ok) printf("next: %s\n", g.next); return !ok; }
    if (c >= 5 && !strcmp(v[1], "view")) { if (!params(v[2], !strcmp(v[3], "-") ? NULL : v[3], &p)) return 2; if (c > 5) p.height = atof(v[5]); if (c > 6) p.mass = atof(v[6]); if (c > 7) p.age = atof(v[7]); if (c > 8) p.female = atof(v[8]); if (!an_build(&p, b, err, sizeof err)) { printf("%s\n", err); return 1; } view(b, v[4]); return 0; }
    snprintf(g_dir, sizeof g_dir, "%s", c > 1 ? v[1] : getenv("TMPDIR") ? getenv("TMPDIR") : "."); setvbuf(stdout, NULL, _IOLBF, 0);
    printf("esqueleto e composicao, sem malha\n");
    static const struct { const char *k, *br; double h, m, age, fem; } S[] = {{"human", 0, 0, 0, 0, 0}, {"human", 0, 0, 0, 0, 1}, {"human", 0, 1.95, 110, 45, 0}, {"human", 0, 1.50, 44, 70, 1}, {"human", 0, 0, 0, 2, 0}, {"human", 0, 0, 0, 5, 1}, {"human", 0, 0, 0, 11, 0}, {"human", 0, 0, 0, 16, 1}, {"dog", "shepherd", 0, 0, 0, 0}, {"dog", "labrador", 0, 0, 0, 1}, {"dog", "greyhound", 0, 0, 0, 0}, {"dog", "dachshund", 0, 0, 0, 0}, {"dog", "chihuahua", 0, 0, 0, 0}, {"dog", "mastiff", 0, 0, 0, 0}, {"dog", "terrier", 0, 0, 0, 0}, {"dog", 0, 0, 0, .2, 0}, {"cat", "cat", 0, 0, 0, 0}, {"cat", "siamese", 0, 0, 0, 1}, {"cat", "persian", 0, 0, 0, 0}, {"horse", "horse", 0, 0, 0, 0}, {"horse", "thoroughbred", 0, 0, 0, 0}, {"horse", "draft", 0, 0, 0, 0}, {"horse", "pony", 0, 0, 0, 0}, {"horse", 0, 0, 0, .1, 0}, {"pigeon", 0, 0, 0, 0, 0}, {"sparrow", 0, 0, 0, 0, 0}, {"crow", 0, 0, 0, 0, 0}, {"eagle", 0, 0, 0, 0, 1}, {"chicken", 0, 0, 0, 0, 0}};
    for (size_t i = 0; i < sizeof S / sizeof *S; i++) { char w[90]; snprintf(w, sizeof w, "%s %s %.4g anos%s", S[i].k, S[i].br ? S[i].br : "", S[i].age, S[i].fem ? " femea" : ""); params(S[i].k, S[i].br, &p); p.height = S[i].h; p.mass = S[i].m; p.age = S[i].age; p.female = S[i].fem; p.no_mesh = 1; const int ok = an_build(&p, b, err, sizeof err); CHECK(ok, "%s: %s", w, err); if (ok) { t_skeleton(b, w); if (p.mass > 0) CHECK(near_(b->mass, p.mass, .001), "%s: massa %.4g", w, b->mass); } an_free(b); }
    /* perimetros do adulto contra a regressao publicada */
    for (int f = 0; f < 2; f++) { params(f ? "woman" : "man", NULL, &p); p.no_mesh = 1; if (!an_build(&p, b, err, sizeof err)) continue; static const struct { const char *m; int a; double tol; } G[] = {{"chest", AD_CHESTCIRCUMFERENCE, .08}, {"waist", AD_WAISTCIRCUMFERENCE, .08}, {"hip", AD_BUTTOCKCIRCUMFERENCE, .08}, {"thigh_L", AD_THIGHCIRCUMFERENCE, .10}, {"calf_L", AD_CALFCIRCUMFERENCE, .10}, {"neck", AD_NECKCIRCUMFERENCE, .10}, {"wrist_L", AD_WRISTCIRCUMFERENCE, .12}, {"ankle_L", AD_ANKLECIRCUMFERENCE, .12}};
        t_segments(b, f); for (size_t i = 0; i < sizeof G / sizeof *G; i++) for (int k = 0; k < b->nk; k++) if (!strcmp(b->mark[k].name, G[i].m)) { const double x = an_ansur(G[i].a, f, b->height, b->mass); printf("  %s %-8s %.1f cm, regressao %.1f\n", f ? "mulher" : "homem ", G[i].m, 100 * b->mark[k].girth, 100 * x); CHECK(near_(b->mark[k].girth, x, G[i].tol), "perimetro %s", G[i].m); } an_free(b); }
    printf("malha\n");
    static const struct { const char *k, *br; double age, fem; long tris; } M[] = {{"man", 0, 0, 0, 20000}, {"woman", 0, 0, 1, 6000}, {"child", 0, 6, 0, 20000}, {"dog", "shepherd", 0, 0, 20000}, {"dog", "chihuahua", 0, 0, 8000}, {"dog", "shepherd", 0, 0, 9000}, {"dog", "greyhound", 0, 0, 4000}, {"cat", 0, 0, 0, 20000}, {"horse", 0, 0, 0, 20000}, {"sparrow", 0, 0, 0, 20000}, {"eagle", 0, 0, 0, 20000}, {"chicken", 0, 0, 0, 14000}};
    for (size_t i = 0; i < sizeof M / sizeof *M; i++) { char w[90]; snprintf(w, sizeof w, "%s %s %ld", M[i].k, M[i].br ? M[i].br : "", M[i].tris); params(M[i].k, M[i].br, &p); p.age = M[i].age; p.female = M[i].fem; p.max_tris = M[i].tris; const double t = now(); const int ok = an_build(&p, b, err, sizeof err); CHECK(ok, "%s: %s", w, err); printf("  %s: %d vertices, %d triangulos, %.1f s\n", w, b->mesh.nv, b->mesh.nt, now() - t); if (ok) { t_skeleton(b, w); t_mesh(b, w, M[i].tris); } an_free(b); }
    printf("pedidos do estudio\n");
    t_make("woman", "{\"age\":30,\"build\":\"athletic\",\"color\":\"#4f8fd8\",\"wear\":[\"shirt\"]}", 0, 1); t_make("human", "{\"sex\":\"male\",\"build\":\"heavy\",\"skin\":\"#805640\"}", .9, 1); t_make("dog", "{\"breed\":\"labrador\",\"coat\":\"#2a2422\"}", 0, 1); t_make("cat", "{}", 0, 1); t_make("horse", "{\"breed\":\"draft\"}", 0, 1); t_make("eagle", "{\"height\":0.7}", 0, 1);
    t_make("dragon", "{}", 0, 0); t_make("human", "{\"age\":1}", 0, 0); t_make("human", "{\"age\":\"old\"}", 0, 0); t_make("human", "{\"height\":1.75,\"mass\":300}", 0, 0); t_make("child", "{\"height\":1.9}", 0, 0); t_make("dog", "{\"breed\":\"poodle\"}", 0, 0); t_make("human", "{\"skin\":\"brown\"}", 0, 0); t_make("human", "{\"sex\":\"x\"}", 0, 0); t_make("human", "{\"build\":\"huge\"}", 0, 0); t_make("horse", "{\"mass\":20}", 0, 0);
    { char o[2][3300]; AnBuf d[2] = {{0}, {0}}; for (int i = 0; i < 2; i++) { snprintf(o[i], sizeof o[i], "%s/same%d.glb", g_dir, i); StAsk a = {"t", "sparrow", "{}", o[i], {0, .3, 0}, 5, 20000}; StGot g; CHECK(an_make(&a, &g), "repeticao: %s", g.error); FILE *f = fopen(o[i], "rb"); char t[65536]; size_t n; while (f && (n = fread(t, 1, sizeof t, f)) > 0) an_put(&d[i], t, n); if (f) fclose(f); remove(o[i]); } CHECK(d[0].n && d[0].n == d[1].n && !memcmp(d[0].p, d[1].p, d[0].n), "o mesmo pedido gravou bytes diferentes"); free(d[0].p); free(d[1].p); }
    printf("%d conferencias, %d falhas\n", g_n, g_bad); free(b); return g_bad != 0;
}
