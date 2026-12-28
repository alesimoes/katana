/* ---------- studio/finish/prep.c: o que se ve de fora, limpeza e malha nova ----------
 * A malha alta fica no SiModel, com material e textura; a de trabalho e uma GeoMesh sem atributo nenhum, com mat = parte * 4 + grupo. */
enum { SMF_SOLID, SMF_CUT, SMF_GLASS };      /* grupo: opaco, recorte, transparente */
#define SMF_THREADS 4
typedef struct { char name[64], bone[32]; SiV c; double r, width; int wheel, front; } SmfPart;      /* c: origem do no */
typedef struct {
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
    if (m->has_c) al *= (a * x->c[3] + b * y->c[3] + c * z->c[3]) / 255;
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

/* ---- malha de trabalho ---- */
typedef struct { GeoCheck before, after; int holes, shell, dropped; double broken; } SmfFix;
static void smf_tidy(GeoMesh *m, SmfFix *f) {      /* solda, emendas, sentido, buracos pequenos: nada muda de forma */
    const double D = geo_diag(m), eps = D * 1e-5; geo_weld(m, 0); if (geo_check(m, 0).open_edges) geo_weld(m, eps); geo_drop_bad(m, NULL, NULL); if (geo_check(m, 0).open_edges) { geo_fix_tjunctions(m, eps); geo_drop_bad(m, NULL, NULL); }
    f->before = geo_check(m, 0); if (f->before.flipped_edges > .002 * f->before.edges) { geo_orient(m); }
    geo_split_nonmanifold(m); f->holes += geo_fill_loops(m, 0, .12 * D); geo_split_nonmanifold(m); f->after = geo_check(m, 0); f->broken = f->before.edges ? (double)(f->after.open_edges + f->before.nonmanifold_edges + f->after.flipped_edges) / f->before.edges : 0;
}
/* encosta os vertices da malha nova na original, sem virar face */
static void smf_snap(GeoMesh *m, const GeoBvh *b, double cell) {
    int *hd = GEO_NEW(int, m->nv), *nx = GEO_NEW(int, 3 * (size_t)m->nt); memset(hd, 0xff, sizeof(int) * (size_t)m->nv); for (int h = 0; h < 3 * m->nt; h++) { const int v = m->t[h / 3][h % 3]; nx[h] = hd[v]; hd[v] = h; }
    for (int it = 0; it < 3; it++) for (int v = 0; v < m->nv; v++) {
        GeoHit h; const GV3 p = m->p[v]; const double d = geo_nearest(b, p, 2.5 * cell, &h); if (d <= .03 * cell) continue; const GV3 q = gv_mad(h.p, gv_sub(p, h.p), .02 * cell / d);      /* folga: chapa sem espessura fica com duas faces */
        for (double s = 1; s > .2; s /= 2) {
            const GV3 x = gv_lerp(p, q, s); int ok = 1;
            for (int e = hd[v]; e >= 0 && ok; e = nx[e]) { const GV3 a = m->p[m->t[e / 3][(e % 3 + 1) % 3]], c = m->p[m->t[e / 3][(e % 3 + 2) % 3]], o = gv_norm(geo_tn(m, e / 3)), n = gv_cross(gv_sub(a, x), gv_sub(c, x)); if (gv_dot(n, o) < .4 * gv_len(n) || gv_len(n) < .01 * cell * cell) ok = 0; }
            if (ok) { m->p[v] = x; break; }
        }
    }
    free(hd); free(nx);
}
/* uma malha fechada nova por parte, com a forma do que se ve; o transparente fica como esta. 0 = nao deu (m nao muda) */
static int smf_shell(GeoMesh **pm, int np, int res) {
    GeoMesh *m = *pm, *out = geo_new(); uint8_t *keep = GEO_NEW(uint8_t, m->nt); int bad = 0;
    for (int p = 0; p <= np && !bad; p++) {
        int n = 0; for (int t = 0; t < m->nt; t++) { const int solid = (m->mat[t] & 3) == SMF_SOLID; keep[t] = p == np ? !solid : solid && m->mat[t] / 4 == p; n += keep[t]; } if (!n) continue;
        GeoMesh *a = geo_copy(m); geo_keep(a, keep); geo_compact(a); if (p == np) { geo_append(out, a, NULL); geo_free(a); continue; }
        GV3 lo, hi; geo_bounds(a, &lo, &hi); const double cell = fmax(hi.x - lo.x, fmax(hi.y - lo.y, hi.z - lo.z)) / res; GeoBvh *b = geo_bvh(a); GeoMesh *v = b ? geo_voxel(a, cell, .6 * cell) : NULL;
        if (v) { smf_snap(v, b, cell); for (int t = 0; t < v->nt; t++) v->mat[t] = 4 * p; smf_crumbs(v, 3 * cell, 1); geo_append(out, v, NULL); geo_free(v); } else bad = 1;
        geo_bvh_free(b); geo_free(a);
    }
    free(keep); if (bad || !out->nt) { geo_free(out); return 0; } geo_free(m); *pm = out; return 1;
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
