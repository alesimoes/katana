/* ---------- studio/finish/prep.c: o que se ve de fora, limpeza e malha nova ----------
 * A malha alta fica no SiModel, com material e textura; a de trabalho e uma GeoMesh sem atributo nenhum, com mat = parte * 4 + grupo. */
enum { SMF_SOLID, SMF_CUT, SMF_GLASS };      /* grupo: opaco, recorte, transparente */
#define SMF_THREADS 4
typedef struct { char name[64], bone[32]; SiV c; double r, width; int wheel, front; } SmfPart;      /* c: origem do no */
typedef struct { int solid, carry;      /* solid: pessoa; carry: o desenho da foto vai tambem para o lado que ela nao mostra */
    SiModel m; Img *tx; int *code; SmfPart *part; int np;      /* code: por triangulo da alta */
    SiCar car; int two[3]; long hidden, turned;
} SmfHigh;
static void smf_high_free(SmfHigh *h) { for (int i = 0; h->tx && i < h->m.ni; i++) { free(h->tx[i].rgb); free(h->tx[i].alpha); } free(h->tx); free(h->code); free(h->part); si_free(&h->m); memset(h, 0, sizeof *h); }
/* roda fn(ctx, i) para i em 0..n-1 */
typedef struct { void (*fn)(void *, int); void *ctx; int n, next; } SmfPool;
static void *smf_pool_run(void *q) { SmfPool *p = q; for (int i; (i = __atomic_fetch_add(&p->next, 1, __ATOMIC_RELAXED)) < p->n;) p->fn(p->ctx, i); return NULL; }
static void smf_each(int n, void (*fn)(void *, int), void *ctx) { SmfPool p = {fn, ctx, n, 0}; pthread_t th[SMF_THREADS]; int k = 0; for (int i = 1; i < SMF_THREADS; i++) if (!pthread_create(&th[k], NULL, smf_pool_run, &p)) k++; smf_pool_run(&p); for (int i = 0; i < k; i++) pthread_join(th[i], NULL); }

static void smf_open(SmfHigh *h) {      /* todas as imagens que os materiais em uso pedem */
    SiModel *m = &h->m; char *on = xalloc((size_t)m->nm + 1, 1), *need = xalloc((size_t)m->ni + 1, 1); h->tx = xalloc((size_t)m->ni + 1, sizeof *h->tx);
    for (int t = 0; t < m->nt; t++) on[m->T[t].mat] = 1;
    for (int i = 0; i < m->nm; i++) if (on[i]) { const int r[4] = {m->M[i].tb, m->M[i].tmr, m->M[i].tn, m->M[i].te}; for (int k = 0; k < 4; k++) if (r[k] >= 0 && r[k] < m->ni) need[r[k]] = 1; }
    const int w = im_want_alpha; im_want_alpha = 1;
    for (int i = 0; i < m->ni; i++) if (need[i]) { char e[160] = ""; if (!img_decode(m->I[i].p, m->I[i].n, &h->tx[i], 0, e, sizeof e)) { memset(&h->tx[i], 0, sizeof h->tx[i]); si_note(m, "DEFECT: texture %s cannot be opened (%s)", m->I[i].name, e); } }
    im_want_alpha = w; free(on); free(need);
}
static const Img *smf_tex(const SmfHigh *h, int i) { return i >= 0 && i < h->m.ni && h->tx[i].rgb ? &h->tx[i] : NULL; }
static float g_smf_lin[256];
static void smf_lut(void) { if (!(g_smf_lin[255] > 0)) for (int i = 0; i < 256; i++) { const float c = (float)i / 255; g_smf_lin[i] = c <= .04045f ? c / 12.92f : powf((c + .055f) / 1.055f, 2.4f); } }
/* bilinear, com repeticao; lin: cor (sRGB para linear). o[3] = alfa */
static void smf_tap(const Img *im, float u, float v, int lin, float *o) {
    u -= floorf(u); v -= floorf(v); const float x = u * (float)im->w - .5f, y = v * (float)im->h - .5f; const int x0 = (int)floorf(x), y0 = (int)floorf(y); const float fx = x - (float)x0, fy = y - (float)y0; o[0] = o[1] = o[2] = o[3] = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        const int X = (x0 + i + im->w) % im->w, Y = (y0 + j + im->h) % im->h; const size_t id = (size_t)Y * (size_t)im->w + (size_t)X; const float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy); const uint8_t *p = im->rgb + 3 * id;
        for (int c = 0; c < 3; c++) o[c] += w * (lin ? g_smf_lin[p[c]] : (float)p[c] / 255); o[3] += w * (im->alpha ? (float)im->alpha[id] / 255 : 1);
    }
}
static float smf_alpha(const SmfHigh *h, int t, float a, float b, float c) {
    const SiModel *m = &h->m; const SiT *q = &m->T[t]; const SiMat *M = &m->M[q->mat]; const SiVx *x = &m->V[q->v[0]], *y = &m->V[q->v[1]], *z = &m->V[q->v[2]]; float al = M->base[3]; const Img *im = smf_tex(h, M->tb);
    if (im && im->alpha) { float o[4]; smf_tap(im, a * x->t[0] + b * y->t[0] + c * z->t[0], a * x->t[1] + b * y->t[1] + c * z->t[1], 0, o); al *= o[3]; }
    if (m->has_c) al *= (a * x->c[3] + b * y->c[3] + c * z->c[3]) / 65535;
    if (M->alpha == 2 && strstr(M->ext, "transmission") && al > .99f) al = .35f; return al;
}
/* grupo por triangulo: ha gerador que marca o material inteiro como transparente; vale o que a textura diz. Uma votacao com os vizinhos tira o chuvisco */
static void smf_groups(SmfHigh *h) {
    SiModel *m = &h->m; uint8_t *g = xalloc((size_t)m->nt + 1, 1); int any = 0;
    for (int t = 0; t < m->nt; t++) { const SiMat *M = &m->M[m->T[t].mat]; if (!M->alpha && !strstr(M->ext, "transmission")) continue; if (M->alpha == 1) { g[t] = SMF_CUT; any = 1; continue; } const float a = (smf_alpha(h, t, .6f, .2f, .2f) + smf_alpha(h, t, .2f, .6f, .2f) + smf_alpha(h, t, .2f, .2f, .6f)) / 3; if (a < .92f || strstr(M->ext, "transmission")) { g[t] = SMF_GLASS; any = 1; } }
    if (any) {
        int np, ne, f, *pid = si_posid(m, &np); SiEd *e = si_edges(m, pid, &ne); int8_t *v = xalloc(3 * (size_t)m->nt + 3, 1);
        for (int it = 0; it < 2; it++) {
            memset(v, 0, 3 * (size_t)m->nt); for (int i = 0, j; i < ne; i = j) { j = si_edrun(e, ne, i, &f); if (j - i != 2) continue; const int a = e[i].t < 0 ? ~e[i].t : e[i].t, b = e[i + 1].t < 0 ? ~e[i + 1].t : e[i + 1].t; if (m->T[a].mat != m->T[b].mat) continue; v[3 * a + g[b]]++; v[3 * b + g[a]]++; }
            for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) if (k != g[t] && v[3 * t + k] >= 2) g[t] = (uint8_t)k;
        }
        free(v); free(e); free(pid);
    }
    h->code = xalloc((size_t)m->nt + 1, sizeof *h->code); for (int t = 0; t < m->nt; t++) h->code[t] = m->T[t].obj * 4 + g[t]; free(g);
}

/* ---- o que se ve de fora: profundidade de 48 direcoes; so o opaco tapa ---- */
typedef struct { int n; const float (*p)[3]; const int (*t)[3]; const uint8_t *glass; float c[3], R; uint16_t *front, *back; } SmfSee;
#define SMF_VIEW 1000
static void smf_see_dir(void *q, int d) {
    SmfSee *s = q; const int N = 48, S = SMF_VIEW; const double y = 1 - 2 * (d + .5) / N, r = sqrt(1 - y * y), a = d * 2.399963229728653; const GV3 w = gv(r * cos(a), y, r * sin(a)), u = gv_perp(w), v = gv_cross(w, u);
    float *z = xalloc((size_t)S * S, 4); for (int i = 0; i < S * S; i++) z[i] = -1e30f; const double k = S / 2.0 / s->R * .995; const float eps = (float)(2.5 / k);
    for (int pass = 0; pass < 2; pass++) for (int t = 0; t < s->n; t++) {
        if (!pass && s->glass[t]) continue; double X[3], Y[3], Z[3]; for (int i = 0; i < 3; i++) { const float *p = s->p[s->t[t][i]]; const GV3 g = gv(p[0] - s->c[0], p[1] - s->c[1], p[2] - s->c[2]); X[i] = S / 2.0 + k * gv_dot(g, u); Y[i] = S / 2.0 + k * gv_dot(g, v); Z[i] = gv_dot(g, w); }
        const double A = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
        if (!pass) {
            if (fabs(A) < 1e-12) continue; const int x0 = (int)si_max(0, ceil(si_min(X[0], si_min(X[1], X[2])) - .5)), x1 = (int)si_min(S - 1, floor(si_max(X[0], si_max(X[1], X[2])) - .5)), y0 = (int)si_max(0, ceil(si_min(Y[0], si_min(Y[1], Y[2])) - .5)), y1 = (int)si_min(S - 1, floor(si_max(Y[0], si_max(Y[1], Y[2])) - .5));
            for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) { const double px = i + .5 - X[0], py = j + .5 - Y[0], b = (px * (Y[2] - Y[0]) - (X[2] - X[0]) * py) / A, c = ((X[1] - X[0]) * py - px * (Y[1] - Y[0])) / A; if (b < 0 || c < 0 || b + c > 1) continue; const float q = (float)(Z[0] + b * (Z[1] - Z[0]) + c * (Z[2] - Z[0])); float *o = &z[j * S + i]; if (q > *o) *o = q; }
            continue;
        }
        const double e = X[1] - X[0], f = Y[1] - Y[0], g = k * (Z[1] - Z[0]), l = X[2] - X[0], m = Y[2] - Y[0], n = k * (Z[2] - Z[0]), full = sqrt((f * n - g * m) * (f * n - g * m) + (g * l - e * n) * (g * l - e * n) + A * A); if (fabs(A) < .08 * full) continue;      /* de perfil: nao diz nada */
        static const double B[4][3] = {{1 / 3., 1 / 3., 1 / 3.}, {.8, .1, .1}, {.1, .8, .1}, {.1, .1, .8}}; int see = 0;
        for (int i = 0; i < 4 && !see; i++) { const int px = (int)(B[i][0] * X[0] + B[i][1] * X[1] + B[i][2] * X[2]), py = (int)(B[i][0] * Y[0] + B[i][1] * Y[1] + B[i][2] * Y[2]); if (px < 0 || py < 0 || px >= S || py >= S) continue; see = B[i][0] * Z[0] + B[i][1] * Z[1] + B[i][2] * Z[2] >= z[py * S + px] - eps; }
        if (see) __atomic_fetch_add(A > 0 ? &s->front[t] : &s->back[t], 1, __ATOMIC_RELAXED);
    }
    free(z);
}
static void smf_see(SmfSee *s) { smf_lut(); s->front = xalloc((size_t)s->n + 1, 2); s->back = xalloc((size_t)s->n + 1, 2); smf_each(48, smf_see_dir, s); }
/* tira da alta as pecas que ninguem ve, vira as que estao do avesso e diz que grupos se veem pelos dois lados */
static void smf_look(SmfHigh *h) {
    SiModel *m = &h->m; SiV lo, hi; si_box(m, &lo, &hi); const SiV c = si_mul(si_add(lo, hi), .5); float (*p)[3] = xalloc((size_t)m->nv + 1, 12); int (*t)[3] = xalloc((size_t)m->nt + 1, 12); uint8_t *gl = xalloc((size_t)m->nt + 1, 1);
    for (int i = 0; i < m->nv; i++) memcpy(p[i], m->V[i].p, 12); for (int i = 0; i < m->nt; i++) { memcpy(t[i], m->T[i].v, 12); gl[i] = (h->code[i] & 3) != SMF_SOLID; }
    SmfSee s = {m->nt, (const float (*)[3])p, (const int (*)[3])t, gl, {(float)c.x, (float)c.y, (float)c.z}, (float)(si_len(si_sub(hi, lo)) / 2), NULL, NULL}; smf_see(&s);
    int np, npc, *pid = si_posid(m, &np), *pc = si_pieces(m, pid, np, &npc); double *A = xalloc((size_t)npc + 1, 8), *V = xalloc((size_t)npc + 1, 8), *F = xalloc((size_t)npc + 1, 8), *B = xalloc((size_t)npc + 1, 8), ga[3] = {0}, gb[3] = {0};
    for (int i = 0; i < m->nt; i++) { const int k = pc[pid[m->T[i].v[0]]]; const double a = si_len(si_tn(m, i)); A[k] += a; if (s.front[i] + s.back[i]) V[k] += a; F[k] += a * s.front[i]; B[k] += a * s.back[i]; }
    char *turn = xalloc((size_t)m->nv + 1, 1); int k = 0;
    for (int i = 0; i < m->nt; i++) {
        const int q = pc[pid[m->T[i].v[0]]]; if (V[q] < .01 * A[q]) { h->hidden++; continue; } const int inv = B[q] > 4 * F[q], g = h->code[i] & 3; const double a = si_len(si_tn(m, i));
        ga[g] += a; if ((inv ? s.front[i] : s.back[i]) > 1) gb[g] += a; SiT x = m->T[i]; if (inv) { h->turned++; const int z = x.v[1]; x.v[1] = x.v[2]; x.v[2] = z; for (int e = 0; e < 3; e++) turn[x.v[e]] = 1; } m->T[k] = x; h->code[k++] = h->code[i];
    }
    m->nt = k; for (int i = 0; i < m->nv; i++) if (turn[i]) for (int e = 0; e < 3; e++) m->V[i].n[e] = -m->V[i].n[e];
    for (int g = 0; g < 3; g++) h->two[g] = gb[g] > .03 * ga[g]; free(turn); free(A); free(V); free(F); free(B); free(pid); free(pc); free(p); free(t); free(gl); free(s.front); free(s.back);
}
/* peca opaca: onde a rede disse "transparente" por engano (manchas na testa, nas bochechas) a cor sai preta, e nao e tinta. A cor ali vem dos vizinhos
 * opacos, camada por camada, e depois se alisa. Sem isto o rosto fica manchado, e a tabela de cor da foto aprende que preto e pele. Devolve quantos pontos mudou */
static int smf_unclear(SiModel *m) {
    if (!m->has_c) return 0; const float K = .93f; int np, *pid = si_posid(m, &np); float (*c)[6] = xalloc((size_t)np + 1, sizeof *c), (*s)[6] = xalloc((size_t)np + 1, sizeof *s); int *n = xalloc((size_t)np + 1, sizeof *n); uint8_t *ok = xalloc((size_t)np + 1, 1); long low = 0;      /* ok: 1 opaco, 2 preenchido */
    for (int i = 0; i < m->nv; i++) { float *q = c[pid[i]]; const float a = (float)m->V[i].c[3] / 65535; if (!n[pid[i]]++ || a > q[3]) { for (int e = 0; e < 3; e++) q[e] = (float)m->V[i].c[e]; q[3] = a; for (int e = 0; e < 2; e++) q[4 + e] = (float)m->V[i].mr[e]; } }      /* cor, alfa, metal e rugosidade */
    for (int i = 0; i < np; i++) { ok[i] = c[i][3] >= K; low += !ok[i]; }
    if (!low || low > np / 2) { free(pid); free(c); free(s); free(n); free(ok); return 0; }      /* quase toda transparente: nao ha de onde tirar a cor */
    for (int it = 0, fill = 1; it < 400 || fill; it++) {
        memset(s, 0, sizeof *s * (size_t)np); memset(n, 0, sizeof *n * (size_t)np); int any = 0;
        for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int a = pid[m->T[t].v[k]], b = pid[m->T[t].v[(k + 1) % 3]]; for (int z = 0; z < 2; z++) { const int x = z ? b : a, y = z ? a : b; if (ok[x] == 1 || !ok[y] || (fill && ok[x])) continue; for (int e = 0; e < 6; e++) s[x][e] += c[y][e]; n[x]++; } }
        for (int i = 0; i < np; i++) if (n[i]) { for (int e = 0; e < 6; e++) c[i][e] = s[i][e] / (float)n[i]; if (!ok[i]) { ok[i] = 2; any = 1; } }
        if (fill && !any) { fill = 0; it = 340; }      /* mais 60 voltas so alisando o que foi preenchido */
    }
    int done = 0; for (int i = 0; i < m->nv; i++) { const int q = pid[i]; if (ok[q] == 2) { for (int e = 0; e < 3; e++) m->V[i].c[e] = (uint16_t)(c[q][e] + .5f); for (int e = 0; e < 2; e++) m->V[i].mr[e] = (uint16_t)(c[q][4 + e] + .5f); done++; } m->V[i].c[3] = 65535; }
    free(pid); free(c); free(s); free(n); free(ok); return done;
}
/* farelo solto que a rede deixa em volta do objeto (so em malha de rede: metal e rugosidade por ponto): peca miuda e afastada das grandes.
 * Sai antes de medir o objeto, senao entra no tamanho e no pivo. Devolve quantas */
static int smf_dust(SiModel *m) {
    if (!m->nt || !m->nv || m->V[m->T[0].v[0]].mr[0] == 65535) return 0;
    int np, n, *pid = si_posid(m, &np), *pc = si_pieces(m, pid, np, &n), gone = 0, k = 0; double *A = xalloc((size_t)n + 1, 8), top = 0; SiV *lo = xalloc((size_t)n + 1, sizeof *lo), *hi = xalloc((size_t)n + 1, sizeof *hi), a, b; si_box(m, &a, &b); const double D = si_len(si_sub(b, a)); for (int i = 0; i < n; i++) { lo[i] = si_v(1e30, 1e30, 1e30); hi[i] = si_v(-1e30, -1e30, -1e30); }
    for (int t = 0; t < m->nt; t++) { const int i = pc[pid[m->T[t].v[0]]]; A[i] += si_len(si_tn(m, t)); for (int e = 0; e < 3; e++) { const float *p = m->V[m->T[t].v[e]].p; lo[i] = si_v(si_min(lo[i].x, p[0]), si_min(lo[i].y, p[1]), si_min(lo[i].z, p[2])); hi[i] = si_v(si_max(hi[i].x, p[0]), si_max(hi[i].y, p[1]), si_max(hi[i].z, p[2])); } }
    for (int i = 0; i < n; i++) top = si_max(top, A[i]); char *drop = xalloc((size_t)n + 1, 1); for (int i = 0; i < n; i++) if (A[i] > 0 && A[i] < .004 * top && si_len(si_sub(hi[i], lo[i])) < .08 * D) { drop[i] = 1; gone++; }
    if (gone) { for (int t = 0; t < m->nt; t++) if (!drop[pc[pid[m->T[t].v[0]]]]) m->T[k++] = m->T[t]; m->nt = k; char *on = xalloc((size_t)m->nv + 1, 1); int *to = xalloc((size_t)m->nv + 1, sizeof *to), nv = 0; for (int t = 0; t < k; t++) for (int e = 0; e < 3; e++) on[m->T[t].v[e]] = 1; for (int i = 0; i < m->nv; i++) if (on[i]) { to[i] = nv; m->V[nv++] = m->V[i]; } m->nv = nv; for (int t = 0; t < k; t++) for (int e = 0; e < 3; e++) m->T[t].v[e] = to[m->T[t].v[e]]; free(on); free(to); }
    free(pid); free(pc); free(A); free(lo); free(hi); free(drop); return gone;
}
/* pecas da malha de trabalho por posicao; devolve quantas */
static int smf_pieces(const GeoMesh *m, int *id) { int *u = GEO_NEW(int, m->nv), n = 0; for (int i = 0; i < m->nv; i++) u[i] = i; for (int t = 0; t < m->nt; t++) { uf_join(u, m->t[t][0], m->t[t][1]); uf_join(u, m->t[t][0], m->t[t][2]); } int *o = GEO_NEW(int, m->nv); for (int i = 0; i < m->nv; i++) { const int r = uf_find(u, i); o[i] = r == i ? n++ : o[r]; } for (int t = 0; t < m->nt; t++) id[t] = o[m->t[t][0]]; free(u); free(o); return n; }
/* tira as pecas menores que `size` e, com see, as que nao se veem; devolve quantas */
static int smf_crumbs(GeoMesh *m, double size, int see) {
    if (!m->nt) return 0; int *id = GEO_NEW(int, m->nt); const int n = smf_pieces(m, id); GV3 *lo = GEO_NEW(GV3, n), *hi = GEO_NEW(GV3, n); double *A = GEO_NEW(double, n), *V = GEO_NEW(double, n); uint8_t *keep = GEO_NEW(uint8_t, m->nt); int gone = 0; SmfSee s; memset(&s, 0, sizeof s); float (*p)[3] = NULL; uint8_t *gl = NULL;
    for (int i = 0; i < n; i++) { lo[i] = gv(1e300, 1e300, 1e300); hi[i] = gv(-1e300, -1e300, -1e300); }
    if (see) { GV3 a, b; geo_bounds(m, &a, &b); p = xalloc((size_t)m->nv + 1, 12); gl = xalloc((size_t)m->nt + 1, 1); for (int i = 0; i < m->nv; i++) { p[i][0] = (float)m->p[i].x; p[i][1] = (float)m->p[i].y; p[i][2] = (float)m->p[i].z; } for (int t = 0; t < m->nt; t++) gl[t] = (m->mat[t] & 3) != SMF_SOLID; s = (SmfSee){m->nt, (const float (*)[3])p, (const int (*)[3])m->t, gl, {(float)((a.x + b.x) / 2), (float)((a.y + b.y) / 2), (float)((a.z + b.z) / 2)}, (float)(gv_dist(a, b) / 2), NULL, NULL}; smf_see(&s); }
    for (int t = 0; t < m->nt; t++) { const int q = id[t]; const double a = gv_len(geo_tn(m, t)); A[q] += a; if (!see || s.front[t]) V[q] += a; for (int k = 0; k < 3; k++) { const GV3 x = m->p[m->t[t][k]]; lo[q] = gv(fmin(lo[q].x, x.x), fmin(lo[q].y, x.y), fmin(lo[q].z, x.z)); hi[q] = gv(fmax(hi[q].x, x.x), fmax(hi[q].y, x.y), fmax(hi[q].z, x.z)); } }
    uint8_t *ok = GEO_NEW(uint8_t, n); int left = 0; for (int i = 0; i < n; i++) { ok[i] = gv_dist(lo[i], hi[i]) >= size && V[i] >= .01 * A[i]; left += ok[i]; } if (left) { for (int t = 0; t < m->nt; t++) keep[t] = ok[id[t]]; geo_keep(m, keep); geo_compact(m); gone = n - left; }
    free(ok); free(id); free(lo); free(hi); free(A); free(V); free(keep); free(p); free(gl); free(s.front); free(s.back); return gone;
}

/* tira antenas, grades e enfeites (pecas com menos de 0,6% da area) antes da colisao: uma antena puxa o casco inteiro para cima */
static void smf_slight(GeoMesh *m) {
    int *id = GEO_NEW(int, m->nt); const int n = smf_pieces(m, id); double *A = GEO_NEW(double, n), all = 0, big = 0; uint8_t *k = GEO_NEW(uint8_t, m->nt); for (int t = 0; t < m->nt; t++) { const double a = gv_len(geo_tn(m, t)); A[id[t]] += a; all += a; } for (int i = 0; i < n; i++) if (A[i] > .006 * all) big += A[i];
    if (big > .6 * all) { for (int t = 0; t < m->nt; t++) k[t] = A[id[t]] > .006 * all; geo_keep(m, k); geo_compact(m); } free(id); free(A); free(k);
}

/* ---- malha de trabalho ---- */
typedef struct { GeoCheck before, after; int holes, shell, dropped; double broken; } SmfFix;
static void smf_tidy(GeoMesh *m, SmfFix *f) {      /* solda, emendas, sentido, buracos pequenos: nada muda de forma */
    const double D = geo_diag(m), eps = D * 1e-5; geo_weld(m, 0); if (geo_check(m, 0).open_edges) geo_weld(m, eps); geo_drop_bad(m, NULL, NULL); if (geo_check(m, 0).open_edges) { geo_fix_tjunctions(m, eps); geo_drop_bad(m, NULL, NULL); }
    f->before = geo_check(m, 0); if (f->before.flipped_edges > .002 * f->before.edges) { geo_orient(m); }
    geo_split_nonmanifold(m); f->holes += geo_fill_loops(m, 0, .12 * D); geo_split_nonmanifold(m); f->after = geo_check(m, 0); f->broken = f->before.edges ? (double)(f->after.open_edges + f->before.nonmanifold_edges + f->after.flipped_edges) / f->before.edges : 0;
}
/* casca: a superficie a distancia off da malha, vista de fora. O lado de fora e o que a agua alcanca a partir da borda da grade, entao furo menor que 2 * off
 * nao deixa entrar e o miolo some; nao depende do sentido das faces nem de a malha fechar */
typedef struct { const GeoBvh *b; GV3 o; double cell, off; int n[3]; float *d; int grid; } SmfWrap;      /* grid: o campo so existe na grade */
static void smf_wrap_slice(void *q, int z) { SmfWrap *w = q; const int X = w->n[0], Y = w->n[1]; for (int y = 0; y < Y; y++) for (int x = 0; x < X; x++) { const double far = 1.8 * w->cell + w->off, d = geo_nearest(w->b, gv(w->o.x + x * w->cell, w->o.y + y * w->cell, w->o.z + z * w->cell), far, NULL); w->d[((size_t)z * Y + y) * X + x] = (float)((d < 0 ? far : d) - w->off); } }
/* fecha as aberturas por onde nao passa uma bola de raio off (palhinha, tela, filigrana): fora e a uniao das bolas vazias com centro onde a agua chega.
 * Com o peso ao quadrado, a uniao se faz um eixo por vez (envoltoria de parabolas). skin: folga, para uma folha sem espessura nao sumir */
typedef struct { SmfWrap *w; const float *f; float *o; int ax; double skin; } SmfShut;
static void smf_shut_line(void *q, int k) {
    SmfShut *s = q; const int *n = s->w->n, ax = s->ax, L = n[ax], a = ax ? 0 : 1, M = n[a]; const size_t st[3] = {1, (size_t)n[0], (size_t)n[0] * n[1]}; const double c2 = s->w->cell * s->w->cell; int *v = xalloc((size_t)L, sizeof *v); double *e = xalloc((size_t)L + 1, sizeof *e), *g = xalloc((size_t)L, sizeof *g);
    const int b = 3 - ax - a; for (int i = 0; i < M; i++) {
        const size_t at = (size_t)i * st[a] + (size_t)k * st[b]; int m = -1; for (int x = 0; x < L; x++) g[x] = s->f[at + (size_t)x * st[ax]];
        for (int x = 0; x < L; x++) { if (g[x] > 1e29) continue; double t = -1e30; while (m >= 0) { t = ((g[x] - g[v[m]]) / c2 + (double)x * x - (double)v[m] * v[m]) / (2. * (x - v[m])); if (t > e[m]) break; m--; } if (m < 0) t = -1e30; v[++m] = x; e[m] = t; }
        for (int x = 0, j = 0; x < L; x++) { if (m < 0) { s->o[at + (size_t)x * st[ax]] = 1e30f; continue; } while (j < m && e[j + 1] < x) j++; s->o[at + (size_t)x * st[ax]] = (float)(g[v[j]] + c2 * (x - v[j]) * (x - v[j])); }
    }
    free(v); free(e); free(g);
}
static void smf_shut(SmfWrap *w, const uint8_t *out, double skin) {      /* w->d: distancia - off nas celulas de fora; vira o campo fechado */
    const size_t N = (size_t)w->n[0] * w->n[1] * w->n[2]; float *a = xalloc(N, 4), *b = xalloc(N, 4); for (size_t i = 0; i < N; i++) { const double d = w->d[i] + w->off - skin; a[i] = out[i] && d > 0 ? (float)(-d * d) : 1e30f; }
    for (int ax = 0; ax < 3; ax++) { SmfShut s = {w, a, b, ax, skin}; smf_each(w->n[ax == 2 ? 1 : 2], smf_shut_line, &s); float *t = a; a = b; b = t; }
    for (size_t i = 0; i < N; i++) w->d[i] = a[i] > 1e29f ? (float)-w->cell : (float)si_clamp(-a[i] / (2 * w->off), -w->cell, w->cell); free(a); free(b); w->grid = 1;
}
static double smf_wrap_at(GV3 p, void *q) {
    const SmfWrap *w = q; const double x = (p.x - w->o.x) / w->cell, y = (p.y - w->o.y) / w->cell, z = (p.z - w->o.z) / w->cell, i = floor(x + .5), j = floor(y + .5), k = floor(z + .5);
    if (fabs(x - i) + fabs(y - j) + fabs(z - k) < 1e-4) { if (i < 0 || j < 0 || k < 0 || i >= w->n[0] || j >= w->n[1] || k >= w->n[2]) return w->cell; return w->d[((size_t)k * w->n[1] + (size_t)j) * w->n[0] + (size_t)i]; }
    if (w->grid) {      /* entre os pontos da grade: media dos oito */
        const int X = w->n[0], Y = w->n[1], x0 = (int)si_clamp(floor(x), 0, X - 2), y0 = (int)si_clamp(floor(y), 0, Y - 2), z0 = (int)si_clamp(floor(z), 0, w->n[2] - 2); double v = 0;
        for (int c = 0; c < 8; c++) { const int a = c & 1, b = c >> 1 & 1, e = c >> 2; v += (a ? x - x0 : 1 - x + x0) * (b ? y - y0 : 1 - y + y0) * (e ? z - z0 : 1 - z + z0) * w->d[((size_t)(z0 + e) * Y + (size_t)(y0 + b)) * X + (size_t)(x0 + a)]; } return v;
    }
    const double far = 1.8 * w->cell + w->off, d = geo_nearest(w->b, p, far, NULL); return (d < 0 ? far : d) - w->off;
}
static GeoMesh *smf_wrap(const GeoMesh *m, const GeoBvh *b, double cell, double off, double skin) {      /* skin > 0: fecha o que a bola de raio off nao atravessa, e a superficie volta a skin da original */
    GV3 lo, hi; geo_bounds(m, &lo, &hi); const double e = off + 2 * cell; SmfWrap w = {b, gv(lo.x - e, lo.y - e, lo.z - e), cell, off, {0}, NULL, 0}; w.n[0] = (int)ceil((hi.x - lo.x + 2 * e) / cell) + 1; w.n[1] = (int)ceil((hi.y - lo.y + 2 * e) / cell) + 1; w.n[2] = (int)ceil((hi.z - lo.z + 2 * e) / cell) + 1;
    const int X = w.n[0], Y = w.n[1], Z = w.n[2]; const size_t N = (size_t)X * Y * Z; if (N > 200000000) { geo_fail("the grid is too large"); return NULL; } w.d = xalloc(N, 4); smf_each(Z, smf_wrap_slice, &w);
    uint8_t *out = xalloc(N, 1); size_t *st = xalloc(N, sizeof *st), n = 0; out[0] = 1; st[n++] = 0;      /* vizinhanca igual a das arestas dos tetraedros de geo_from_field */
    while (n) { const size_t c = st[--n]; const int x = (int)(c % X), y = (int)(c / X % Y), z = (int)(c / X / Y); for (int k = 1; k < 8; k++) for (int s = -1; s < 2; s += 2) { const int i = x + s * (k & 1), j = y + s * (k >> 1 & 1), l = z + s * (k >> 2); if (i < 0 || j < 0 || l < 0 || i >= X || j >= Y || l >= Z) continue; const size_t q = ((size_t)l * Y + j) * X + i; if (out[q] || w.d[q] <= 0) continue; out[q] = 1; st[n++] = q; } }
    for (size_t i = 0; i < N; i++) if (!out[i] && w.d[i] > 0) w.d[i] = (float)-cell; free(st); if (skin > 0) smf_shut(&w, out, skin); free(out);
    GeoMesh *r = geo_from_field(smf_wrap_at, &w, gv(w.o.x + cell, w.o.y + cell, w.o.z + cell), gv(w.o.x + (X - 1) * cell, w.o.y + (Y - 1) * cell, w.o.z + (Z - 1) * cell), cell); free(w.d); if (r && !r->nt) { geo_free(r); r = NULL; } return r;
}
/* encosta a casca na original: todos os vertices andam; onde uma face viraria, os dela voltam a meio caminho */
typedef struct { GeoMesh *m; const GeoBvh *b; GV3 *to; double cell, span; } SmfSnap;      /* span: quem esta mais longe cobre uma abertura fechada, e fica */
static void smf_snap_job(void *q, int i) { SmfSnap *s = q; const int a = (int)((long)s->m->nv * i / 64), b = (int)((long)s->m->nv * (i + 1) / 64); for (int v = a; v < b; v++) { GeoHit h; const GV3 p = s->m->p[v]; const double d = geo_nearest(s->b, p, 3 * s->cell, &h); s->to[v] = d > 1e-9 ? gv_mad(h.p, gv_sub(p, h.p), .12 * s->cell / d) : p; if (s->span > 0 && d > s->span) s->to[v] = p; } }
static void smf_snap(GeoMesh *m, const GeoBvh *b, double cell, double span) {
    SmfSnap s = {m, b, GEO_NEW(GV3, m->nv), cell, span}; smf_each(64, smf_snap_job, &s); GV3 *p0 = GEO_NEW(GV3, m->nv), *n0 = GEO_NEW(GV3, m->nt); uint8_t *bad = GEO_NEW(uint8_t, m->nv);
    for (int t = 0; t < m->nt; t++) n0[t] = gv_norm(geo_tn(m, t)); memcpy(p0, m->p, sizeof(GV3) * (size_t)m->nv); memcpy(m->p, s.to, sizeof(GV3) * (size_t)m->nv);
    for (int it = 0; it < 6; it++) { memset(bad, 0, (size_t)m->nv); int any = 0; for (int t = 0; t < m->nt; t++) { const GV3 n = geo_tn(m, t); if (gv_dot(n, n0[t]) < 0) { any = 1; for (int k = 0; k < 3; k++) bad[m->t[t][k]] = 1; } } if (!any) break; for (int v = 0; v < m->nv; v++) if (bad[v]) m->p[v] = gv_lerp(m->p[v], p0[v], it == 5 ? 1 : .35); }
    free(p0); free(n0); free(bad); free(s.to);
}
/* figura: o fechamento tambem enche os cantos fundos (asa do nariz, labios, olhos, raiz do cabelo) com um patamar de borda serrilhada. Aqui a casca desce
 * aos poucos ate a superficie de verdade; no furo de verdade ela para na beira e continua tampando. Quem ainda esta longe se alisa com os vizinhos */
typedef struct { GeoMesh *m; const GeoBvh *b; GV3 *to; uint8_t *far_; double cell, reach; } SmfSink;
static void smf_sink_job(void *q, int i) { SmfSink *s = q; const int a = (int)((long)s->m->nv * i / 64), b = (int)((long)s->m->nv * (i + 1) / 64); for (int v = a; v < b; v++) { GeoHit h; const GV3 p = s->m->p[v]; const double d = geo_nearest(s->b, p, s->reach, &h); s->to[v] = p; s->far_[v] = d > .5 * s->cell; if (d > .12 * s->cell) s->to[v] = gv_lerp(p, gv_mad(h.p, gv_sub(p, h.p), .12 * s->cell / d), .5); } }
static void smf_sink(GeoMesh *m, const GeoBvh *b, double cell, double R) {
    SmfSink s = {m, b, GEO_NEW(GV3, m->nv), GEO_NEW(uint8_t, m->nv), cell, 2 * R + 3 * cell}; GV3 *sum = GEO_NEW(GV3, m->nv); int *n = GEO_NEW(int, m->nv);
    for (int it = 0; it < 10; it++) { smf_each(64, smf_sink_job, &s); memcpy(m->p, s.to, sizeof(GV3) * (size_t)m->nv); memset(sum, 0, sizeof(GV3) * (size_t)m->nv); memset(n, 0, sizeof(int) * (size_t)m->nv);
        for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int a = m->t[t][k], c = m->t[t][(k + 1) % 3]; sum[a] = gv_add(sum[a], m->p[c]); n[a]++; } for (int v = 0; v < m->nv; v++) if (s.far_[v] && n[v]) m->p[v] = gv_lerp(m->p[v], gv_mul(sum[v], 1. / n[v]), .5); }
    free(sum); free(n); free(s.to); free(s.far_);
}
/* uma malha fechada nova por parte, com a forma do que se ve; o transparente fica como esta. 0 = nao deu (m nao muda) */
static long smf_genus(const GeoMesh *m) { const GeoCheck c = geo_check(m, 0); return c.components - c.euler / 2; }      /* alcas de uma malha fechada */
static int smf_shell(GeoMesh **pm, int np, int res, int snap, long want, double *shut, int figure) {      /* want: triangulos que o objeto vai ter; shut: maior abertura fechada, ou 0; res: celulas no lado maior; snap 0: fica a folga, para as copias de longe */
    GeoMesh *m = *pm, *out = geo_new(); uint8_t *keep = GEO_NEW(uint8_t, m->nt); int bad = 0;
    for (int p = 0; p <= np && !bad; p++) {
        int n = 0; for (int t = 0; t < m->nt; t++) { const int solid = (m->mat[t] & 3) == SMF_SOLID; keep[t] = p == np ? !solid : solid && m->mat[t] / 4 == p; n += keep[t]; } if (!n) continue;
        GeoMesh *a = geo_copy(m); geo_keep(a, keep); geo_compact(a); if (p == np) { geo_append(out, a, NULL); geo_free(a); continue; }
        GV3 lo, hi; geo_bounds(a, &lo, &hi); const double own = fmax(hi.x - lo.x, fmax(hi.y - lo.y, hi.z - lo.z)) / res, cell = fmax(own, geo_diag(m) / (2.5 * res)); GeoBvh *b = geo_bvh(a); GeoMesh *v = b ? smf_wrap(a, b, cell, .7 * cell, 0) : NULL; double span = 0, ball = 0;
        /* cada furo custa dezenas de triangulos e a reducao nao o desfaz: com furo demais para o orcamento, as pernas pagam pela palhinha. Fecha os miudos */
        for (int i = 0; v && want > 0 && i < 4 && smf_genus(v) > 6 + want / (figure ? 200 : 400); i++) { const double R = fmax((1.5 + i) * cell, (double[]){.006, .010, .015, .022}[i] * geo_diag(a)); GeoMesh *c = smf_wrap(a, b, cell, R, .7 * cell); if (!c) break; geo_free(v); v = c; span = 1.5 * cell; ball = R; if (shut) *shut = fmax(*shut, 2 * R); }
        if (v) { if (snap && figure && ball > 0) { smf_sink(v, b, cell, ball); span = .5 * cell; } if (snap) smf_snap(v, b, cell, span); for (int t = 0; t < v->nt; t++) v->mat[t] = 4 * p; smf_crumbs(v, 8 * cell, 1); geo_append(out, v, NULL); geo_free(v); } else bad = 1;
        geo_bvh_free(b); geo_free(a);
    }
    free(keep); if (bad || !out->nt) { geo_free(out); return 0; } geo_free(m); *pm = out; return 1;
}
/* lamina da rede: o fio sai com farpas de um ou dois pontos da grade. Alisa sem encolher (um passo para dentro, outro para fora); o relevo miudo
 * continua no mapa de normais, que vem da malha original */
static void smf_sand(GeoMesh *m, int turns) {
    GV3 *s = GEO_NEW(GV3, m->nv); int *n = GEO_NEW(int, m->nv);
    for (int it = 0; it < 2 * turns; it++) { memset(s, 0, sizeof *s * (size_t)m->nv); memset(n, 0, sizeof *n * (size_t)m->nv); for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int a = m->t[t][k], b = m->t[t][(k + 1) % 3]; s[a] = gv_add(s[a], m->p[b]); n[a]++; }
        for (int v = 0; v < m->nv; v++) if (n[v]) m->p[v] = gv_lerp(m->p[v], gv_mul(s[v], 1. / n[v]), it & 1 ? -.52 : .5); }
    free(s); free(n);
}
/* lasca: saliencia pequena e sozinha (um rebite que a rede fez em farrapos). O que sobra mais de `high` acima da superficie alisada, numa mancha de ate `wide`,
 * desce para ela; a borda de uma aba tambem sobra, mas numa mancha comprida, e fica. Devolve quantas sairam */
static int smf_burrs(GeoMesh *m, double high, double wide) {
    const int n = m->nv; GV3 *s = GEO_NEW(GV3, n), *q = GEO_NEW(GV3, n), *nn = GEO_NEW(GV3, n); int *d = GEO_NEW(int, n), *u = GEO_NEW(int, n), out = 0; uint8_t *on = GEO_NEW(uint8_t, n); memcpy(s, m->p, sizeof(GV3) * (size_t)n);
#define SMF_RING(src) { memset(q, 0, sizeof(GV3) * (size_t)n); memset(d, 0, sizeof(int) * (size_t)n); for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int a = m->t[t][k], b = m->t[t][(k + 1) % 3]; q[a] = gv_add(q[a], (src)[b]); q[b] = gv_add(q[b], (src)[a]); d[a]++; d[b]++; } }
    double edge = 0; for (int t = 0; t < m->nt; t++) edge += gv_len(gv_sub(m->p[m->t[t][0]], m->p[m->t[t][1]])) / m->nt; const double far_ = .3 * wide / fmax(edge, 1e-12); const int turns = (int)si_clamp(far_ * far_ / .3, 8, 200);      /* alisa na escala da lasca, seja qual for a grade */
    for (int it = 0; it < turns; it++) { SMF_RING(s) for (int v = 0; v < n; v++) if (d[v]) s[v] = gv_lerp(s[v], gv_mul(q[v], 1. / d[v]), .6); }
    for (int t = 0; t < m->nt; t++) { const int *v = m->t[t]; const GV3 f = gv_cross(gv_sub(s[v[1]], s[v[0]]), gv_sub(s[v[2]], s[v[0]])); for (int k = 0; k < 3; k++) nn[v[k]] = gv_add(nn[v[k]], f); }
    for (int v = 0; v < n; v++) { u[v] = v; on[v] = gv_dot(gv_sub(m->p[v], s[v]), gv_norm(nn[v])) > high; }
    for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int a = m->t[t][k], b = m->t[t][(k + 1) % 3]; if (on[a] && on[b]) uf_join(u, a, b); }
    GV3 *lo = GEO_NEW(GV3, n), *hi = GEO_NEW(GV3, n); for (int v = 0; v < n; v++) lo[v] = gv(1e9, 1e9, 1e9), hi[v] = gv(-1e9, -1e9, -1e9);
    for (int v = 0; v < n; v++) if (on[v]) { const int r = uf_find(u, v); const GV3 p = m->p[v]; lo[r] = gv(fmin(lo[r].x, p.x), fmin(lo[r].y, p.y), fmin(lo[r].z, p.z)); hi[r] = gv(fmax(hi[r].x, p.x), fmax(hi[r].y, p.y), fmax(hi[r].z, p.z)); }
    for (int v = 0; v < n; v++) if (on[v]) { const int r = uf_find(u, v); if (gv_len(gv_sub(hi[r], lo[r])) > wide) on[v] = 0; else out += r == v; }
    for (int g = 0; g < 4; g++) { for (int t = 0; t < m->nt; t++) { const int *v = m->t[t]; if (on[v[0]] == 1 || on[v[1]] == 1 || on[v[2]] == 1) for (int k = 0; k < 3; k++) if (!on[v[k]]) on[v[k]] = 2; } for (int v = 0; v < n; v++) on[v] = on[v] != 0; }
    for (int v = 0; v < n; v++) if (on[v]) m->p[v] = s[v];      /* so ate a superficie alisada: relaxar mais encolhe e come a borda da gola */
    for (int it = 0; it < 4 && out; it++) { SMF_RING(m->p) for (int v = 0; v < n; v++) if (on[v] && d[v]) m->p[v] = gv_lerp(m->p[v], gv_mul(q[v], 1. / d[v]), .5); }
#undef SMF_RING
    free(s); free(q); free(nn); free(d); free(u); free(on); free(lo); free(hi); return out;
}
static GeoMesh *smf_work(const SmfHigh *h) {
    const SiModel *m = &h->m; GeoMesh *w = geo_new(); geo_reserve(w, m->nv, m->nt); for (int i = 0; i < m->nv; i++) geo_vert(w, gv(m->V[i].p[0], m->V[i].p[1], m->V[i].p[2])); for (int t = 0; t < m->nt; t++) geo_tri(w, m->T[t].v[0], m->T[t].v[1], m->T[t].v[2], h->code[t]); geo_compact(w); return w;
}
/* normais: quina so onde a dobra passa de deg E a textura ja esta cortada ali; quina no meio de um recorte deixaria risco no mapa assado */
static void smf_normals(GeoMesh *m, double deg) {
    geo_attr(m, GEO_NR); const int n = 3 * m->nt; int *opp = geo_opposites(m), *u = GEO_NEW(int, n); GV3 *fn = GEO_NEW(GV3, m->nt), *s = GEO_NEW(GV3, n); const double c = cos(deg * GEO_PI / 180); for (int t = 0; t < m->nt; t++) fn[t] = gv_norm(geo_tn(m, t)); for (int h = 0; h < n; h++) u[h] = h;
    for (int h = 0; h < n; h++) if (opp[h] > h) {
        const int o = opp[h], a = h / 3 * 3 + (h + 1) % 3, b = o / 3 * 3 + (o + 1) % 3; int cut = 0; if (m->uv) for (int k = 0; k < 2; k++) cut |= fabsf(m->uv[h][k] - m->uv[b][k]) > 1e-5f || fabsf(m->uv[a][k] - m->uv[o][k]) > 1e-5f; else cut = 1;
        if (cut && gv_dot(fn[h / 3], fn[o / 3]) < c) continue; uf_join(u, h, b); uf_join(u, a, o);
    }
    for (int h = 0; h < n; h++) { const int *v = m->t[h / 3], k = h % 3, r = uf_find(u, h); const GV3 p = m->p[v[k]], e = gv_sub(m->p[v[(k + 1) % 3]], p), f = gv_sub(m->p[v[(k + 2) % 3]], p); s[r] = gv_mad(s[r], fn[h / 3], geo_angle(e, f) * gv_len(gv_cross(e, f))); }
    for (int h = 0; h < n; h++) { GV3 x = gv_norm(s[uf_find(u, h)]); if (gv_len(x) < .5) x = fn[h / 3]; if (gv_len(x) < .5) x = gv(0, 1, 0); m->nr[h][0] = (float)x.x; m->nr[h][1] = (float)x.y; m->nr[h][2] = (float)x.z; }
    free(opp); free(u); free(fn); free(s);
}
/* desvio da alta para a baixa: maior e medio, por amostra */
static void smf_dev(const SmfHigh *h, const GeoMesh *l, double *mx, double *mean) { GeoBvh *b = geo_bvh(l); *mx = *mean = 0; if (!b) return; const int st = h->m.nt > 30000 ? h->m.nt / 30000 : 1; long n = 0; for (int t = 0; t < h->m.nt; t += st) { GV3 c = gv(0, 0, 0); for (int k = 0; k < 3; k++) { const float *p = h->m.V[h->m.T[t].v[k]].p; c = gv_add(c, gv(p[0] / 3., p[1] / 3., p[2] / 3.)); } const double d = geo_nearest(b, c, 0, NULL); *mean += d; if (d > *mx) *mx = d; n++; } *mean /= n ? (double)n : 1; geo_bvh_free(b); }
