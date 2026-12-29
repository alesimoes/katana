/* ---------- body/wear_surf.c: a base do guarda-roupa: o corpo que veste, o que ja esta vestido e a malha de um pano (docs/body/wardrobe.md) ----------
 * O pano nasce da malha "helper-tights" do MakeHuman (CC0): um corpo liso, sem dedos nem umbigo, com os mesmos pesos e que ja acompanha toda forma de pessoa.
 * Aqui nao ha nada de uma peca em particular: so cortar, costurar, arredondar, soltar para cair e medir. */
enum { WA_NECK, WA_HEM, WA_CUFF, WA_N };      /* distancia (m) ate a gola ou a frente aberta, a barra, o punho */
typedef struct { int n, cn, nt, ct, nb; BdV *p, *r; float *w, *a; int *t, *ch; double *uv; } WrMesh;      /* p: posicao; r: molde antes de cair; w: nb pesos por vertice; ch: molde de cada triangulo; uv: 6 por triangulo, em metros */
enum { WR_TORSO = 1, WR_ARML = 2, WR_ARMR = 4, WR_LEGL = 8, WR_LEGR = 16, WR_HEAD = 32, WR_ARMS = 6, WR_LEGS = 24, WR_ALL = 63 };
typedef struct {
    const HbObj *base; const BdV *p; const HuBone *B; int nb; const int *J; const double *W; int woman; double age;
    char grp[HU_NB]; int side[HU_NB];      /* grp: WR_* por osso, sem o lado; side: 0 esquerdo, 1 direito, -1 meio */
    BdV arm[2][4], leg[2][4], neck, head; double waist, crotch, knee, ankle, floor, zc[64], z0, z1;      /* arm: ombro, cotovelo, punho, ponta; leg: quadril, joelho, tornozelo, dedos; zc: meio do tronco por altura */
    WrMesh *skin;      /* o corpo liso, em triangulos de ~1,4 cm */
    BdMesh sol; char *reg; int csol, ctri; BdBvh *bvh;      /* solido: corpo mais o que ja foi vestido */
} WrBody;

/* ---- malha ---- */
static WrMesh *wm_new(int nb) { WrMesh *m = BD_NEW(WrMesh, 1); m->nb = nb; return m; }
static void wm_room(WrMesh *m, int n, int nt) {
    if (n > m->cn) { const size_t c = (size_t)(n * 3 / 2 + 256); m->p = bd_realloc(m->p, c * sizeof(BdV)); m->r = bd_realloc(m->r, c * sizeof(BdV)); m->w = bd_realloc(m->w, c * (size_t)m->nb * 4); m->a = bd_realloc(m->a, c * WA_N * 4); m->cn = (int)c; }
    if (nt > m->ct) { const size_t c = (size_t)(nt * 3 / 2 + 256); m->t = bd_realloc(m->t, c * 12); m->ch = bd_realloc(m->ch, c * 4); m->uv = bd_realloc(m->uv, c * 48); m->ct = (int)c; }
}
static float *wm_w(const WrMesh *m, int v) { return m->w + (size_t)v * (size_t)m->nb; }
static int wm_vert(WrMesh *m, BdV p) { wm_room(m, m->n + 1, 0); m->p[m->n] = m->r[m->n] = p; memset(wm_w(m, m->n), 0, (size_t)m->nb * 4); memset(m->a + WA_N * m->n, 0, WA_N * 4); return m->n++; }
static int wm_tri(WrMesh *m, int a, int b, int c, int ch) { if (a == b || b == c || a == c) return -1; wm_room(m, 0, m->nt + 1); int *t = m->t + 3 * m->nt; t[0] = a; t[1] = b; t[2] = c; m->ch[m->nt] = ch; memset(m->uv + 6 * m->nt, 0, 48); return m->nt++; }
static int wm_mid(WrMesh *m, int a, int b, double k) {      /* ponto entre a e b, com tudo o que os vertices levam */
    const int v = wm_vert(m, bv_lerp(m->p[a], m->p[b], k)); m->r[v] = bv_lerp(m->r[a], m->r[b], k); const float f = (float)k; float *o = wm_w(m, v); const float *x = wm_w(m, a), *y = wm_w(m, b); for (int i = 0; i < m->nb; i++) o[i] = x[i] + (y[i] - x[i]) * f; for (int i = 0; i < WA_N; i++) m->a[WA_N * v + i] = m->a[WA_N * a + i] + (m->a[WA_N * b + i] - m->a[WA_N * a + i]) * f; return v;
}
static WrMesh *wm_copy(const WrMesh *s) { WrMesh *m = wm_new(s->nb); wm_room(m, s->n, s->nt); m->n = s->n; m->nt = s->nt; memcpy(m->p, s->p, sizeof(BdV) * (size_t)s->n); memcpy(m->r, s->r, sizeof(BdV) * (size_t)s->n); memcpy(m->w, s->w, (size_t)s->n * (size_t)s->nb * 4); memcpy(m->a, s->a, (size_t)s->n * WA_N * 4); memcpy(m->t, s->t, 12 * (size_t)s->nt); memcpy(m->ch, s->ch, 4 * (size_t)s->nt); memcpy(m->uv, s->uv, 48 * (size_t)s->nt); return m; }
static void wm_free(WrMesh *m) { if (!m) return; bd_free(m->p); bd_free(m->r); bd_free(m->w); bd_free(m->a); bd_free(m->t); bd_free(m->ch); bd_free(m->uv); bd_free(m); }
static void wm_compact(WrMesh *m) {
    int *id = BD_NEW(int, m->n), n = 0; for (int i = 0; i < 3 * m->nt; i++) id[m->t[i]] = 1;
    for (int i = 0; i < m->n; i++) if (id[i]) { if (n != i) { m->p[n] = m->p[i]; m->r[n] = m->r[i]; memcpy(wm_w(m, n), wm_w(m, i), (size_t)m->nb * 4); memcpy(m->a + WA_N * n, m->a + WA_N * i, WA_N * 4); } id[i] = n++; }
    for (int i = 0; i < 3 * m->nt; i++) m->t[i] = id[m->t[i]]; m->n = n; bd_free(id);
}
static void wm_add(WrMesh *m, const WrMesh *s, int chart) {      /* junta s a m; os moldes dele comecam em chart */
    const int n = m->n, nt = m->nt; wm_room(m, n + s->n, nt + s->nt); memcpy(m->p + n, s->p, sizeof(BdV) * (size_t)s->n); memcpy(m->r + n, s->r, sizeof(BdV) * (size_t)s->n); memcpy(wm_w(m, n), s->w, (size_t)s->n * (size_t)s->nb * 4); memcpy(m->a + WA_N * n, s->a, (size_t)s->n * WA_N * 4); memcpy(m->uv + 6 * nt, s->uv, 48 * (size_t)s->nt);
    for (int i = 0; i < 3 * s->nt; i++) m->t[3 * nt + i] = n + s->t[i]; for (int i = 0; i < s->nt; i++) m->ch[nt + i] = chart + s->ch[i]; m->n += s->n; m->nt += s->nt;
}
static BdMesh wm_bd(const WrMesh *m) { BdMesh b; memset(&b, 0, sizeof b); b.n = m->n; b.nt = m->nt; b.p = m->p; b.t = m->t; return b; }
static BdV *wm_normals(const WrMesh *m) {
    BdV *n = BD_NEW(BdV, m->n); for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const BdV f = bv_norm(bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]]))); for (int e = 0; e < 3; e++) { const BdV a = bv_norm(bv_sub(m->p[t[(e + 1) % 3]], m->p[t[e]])), b = bv_norm(bv_sub(m->p[t[(e + 2) % 3]], m->p[t[e]])); n[t[e]] = bv_mad(n[t[e]], f, acos(bd_clamp(bv_dot(a, b), -1, 1))); } }
    for (int i = 0; i < m->n; i++) n[i] = bv_norm(n[i]); return n;
}
/* arestas: lado de triangulo -> lado gemeo, ou -1 na borda */
static int *wm_twins(const WrMesh *m) {
    BdKV *e = BD_NEW(BdKV, 3 * m->nt); int *tw = BD_NEW(int, 3 * m->nt); for (int i = 0; i < 3 * m->nt; i++) { e[i].k = bd_ekey(m->t[i], m->t[i % 3 == 2 ? i - 2 : i + 1]); e[i].v = i; tw[i] = -1; }
    qsort(e, (size_t)(3 * m->nt), sizeof *e, bkv_cmp); for (int i = 0; i + 1 < 3 * m->nt; i++) if (e[i].k == e[i + 1].k) { tw[e[i].v] = e[i + 1].v; tw[e[i + 1].v] = e[i].v; i++; } bd_free(e); return tw;
}
#define WM_NEXT(i) ((i) % 3 == 2 ? (i) - 2 : (i) + 1)
/* corta a malha onde s = 0 (o corte vira aresta) e, com drop, joga fora s < 0. Vertice quase no corte escorrega ate ele: sem lascas */
static void wm_split(WrMesh *m, double *s, int drop) {
    const BdMesh b = wm_bd(m); const BdNbr nb = bd_neighbors(&b); int any = 0; for (int i = 0; i < m->n; i++) any |= s[i] < 0;
    if (!any) { bd_free(nb.off); bd_free(nb.v); return; }
    for (int i = 0; i < m->n; i++) if (s[i] != 0) { int bj = -1; double bt = .34; for (int k = nb.off[i]; k < nb.off[i + 1]; k++) { const int j = nb.v[k]; if (s[i] * s[j] < 0) { const double t = s[i] / (s[i] - s[j]); if (t < bt) { bt = t; bj = j; } } } if (bj >= 0) { m->p[i] = bv_lerp(m->p[i], m->p[bj], bt); m->r[i] = bv_lerp(m->r[i], m->r[bj], bt); float *x = wm_w(m, i); const float *y = wm_w(m, bj); for (int k = 0; k < m->nb; k++) x[k] += (float)bt * (y[k] - x[k]); s[i] = 0; } }
    bd_free(nb.off); bd_free(nb.v); int H = 1; while (H < 2 * m->n + 64) H *= 2; BdKV *h = BD_NEW(BdKV, H); const int nt0 = m->nt; int *src = m->t, *sc = m->ch; m->t = NULL; m->ch = NULL; bd_free(m->uv); m->uv = NULL; m->ct = 0; m->nt = 0; wm_room(m, 0, nt0 + 64);
    for (int i = 0; i < nt0; i++) {
        const int *t = src + 3 * i; int pos[4], np = 0, neg[4], ng = 0; int has = 0; for (int k = 0; k < 3; k++) has |= s[t[k]] < 0 ? 2 : s[t[k]] > 0 ? 1 : 0;
        if (has != 3) { if (has != 2 || !drop) wm_tri(m, t[0], t[1], t[2], sc[i]); continue; }
        for (int k = 0; k < 3; k++) {
            const int a = t[k], c = t[(k + 1) % 3]; if (s[a] >= 0) pos[np++] = a; if (s[a] <= 0) neg[ng++] = a;
            if (s[a] * s[c] < 0) { const uint64_t key = bd_ekey(a, c) + 1; unsigned q = (unsigned)(key * 0x9E3779B97F4A7C15ull >> 40) & (unsigned)(H - 1); while (h[q].k && h[q].k != key) q = (q + 1) & (unsigned)(H - 1); if (!h[q].k) { const int lo = a < c ? a : c, hi = a < c ? c : a; h[q].k = key; h[q].v = wm_mid(m, lo, hi, s[lo] / (s[lo] - s[hi])); } pos[np++] = neg[ng++] = h[q].v; }
        }
        for (int k = 1; k + 1 < np; k++) wm_tri(m, pos[0], pos[k], pos[k + 1], sc[i]); if (!drop) for (int k = 1; k + 1 < ng; k++) wm_tri(m, neg[0], neg[k], neg[k + 1], sc[i]);
    }
    bd_free(h); bd_free(src); bd_free(sc); if (drop) wm_compact(m);
}
/* uma volta da regra de Loop: cada triangulo vira quatro; borda como curva; pesos e UV por media simples */
static void wm_loop(WrMesh *m) {
    const int n0 = m->n, nt0 = m->nt; int *tw = wm_twins(m), *ed = BD_NEW(int, 3 * nt0), *deg = BD_NEW(int, n0); BdV *sum = BD_NEW(BdV, n0), *bs = BD_NEW(BdV, n0), *np = BD_NEW(BdV, n0); char *bo = BD_NEW(char, n0);
    for (int i = 0; i < 3 * nt0; i++) { const int a = m->t[i], b = m->t[WM_NEXT(i)]; if (tw[i] < 0) { bo[a]++; bo[b]++; bs[a] = bv_add(bs[a], m->p[b]); bs[b] = bv_add(bs[b], m->p[a]); } if (tw[i] < i) { deg[a]++; deg[b]++; sum[a] = bv_add(sum[a], m->p[b]); sum[b] = bv_add(sum[b], m->p[a]); } }
    for (int i = 0; i < n0; i++) { if (bo[i]) np[i] = bo[i] == 2 ? bv_mad(bv_mul(m->p[i], .75), bs[i], .125) : m->p[i]; else if (deg[i]) { const double c = .375 + .25 * cos(2 * BD_PI / deg[i]), b = (.625 - c * c) / deg[i]; np[i] = bv_mad(bv_mul(m->p[i], 1 - deg[i] * b), sum[i], b); } else np[i] = m->p[i]; }
    for (int i = 0; i < 3 * nt0; i++) ed[i] = -1;
    for (int i = 0; i < 3 * nt0; i++) if (ed[i] < 0) { const int a = m->t[i], b = m->t[WM_NEXT(i)], v = wm_mid(m, a, b, .5); if (tw[i] >= 0) { const int c = m->t[WM_NEXT(WM_NEXT(i))], d = m->t[WM_NEXT(WM_NEXT(tw[i]))]; m->p[v] = bv_add(bv_mul(bv_add(m->p[a], m->p[b]), .375), bv_mul(bv_add(m->p[c], m->p[d]), .125)); ed[tw[i]] = v; } ed[i] = v; }
    memcpy(m->p, np, sizeof(BdV) * (size_t)n0); int *t0 = m->t, *c0 = m->ch; double *u0 = m->uv; m->t = NULL; m->ch = NULL; m->uv = NULL; m->ct = 0; m->nt = 0; wm_room(m, 0, 4 * nt0);
    for (int i = 0; i < nt0; i++) { const int *t = t0 + 3 * i, *e = ed + 3 * i; const double *u = u0 + 6 * i; double z[12]; memcpy(z, u, 48); for (int k = 0; k < 3; k++) for (int c = 0; c < 2; c++) z[6 + 2 * k + c] = (u[2 * k + c] + u[2 * ((k + 1) % 3) + c]) / 2; const int v[6] = {t[0], t[1], t[2], e[0], e[1], e[2]}; static const int Q[4][3] = {{0, 3, 5}, {3, 1, 4}, {5, 4, 2}, {3, 4, 5}}; for (int q = 0; q < 4; q++) { const int k = m->nt++; for (int c = 0; c < 3; c++) { m->t[3 * k + c] = v[Q[q][c]]; memcpy(m->uv + 6 * k + 2 * c, z + 2 * Q[q][c], 16); } m->ch[k] = c0[i]; } }
    bd_free(t0); bd_free(c0); bd_free(u0); bd_free(tw); bd_free(ed); bd_free(deg); bd_free(sum); bd_free(bs); bd_free(np); bd_free(bo);
}
/* media com os vizinhos, `it` voltas; k: quanto por vertice (NULL = tudo). A borda so corre sobre ela mesma */
static void wm_smooth(WrMesh *m, int it, const double *k, double f) {
    int *tw = wm_twins(m), *c = BD_NEW(int, m->n), *cb = BD_NEW(int, m->n); BdV *s = BD_NEW(BdV, m->n), *q = BD_NEW(BdV, m->n);
    for (int z = 0; z < it; z++) {
        memset(c, 0, 4 * (size_t)m->n); memset(cb, 0, 4 * (size_t)m->n); memset(s, 0, sizeof(BdV) * (size_t)m->n); memset(q, 0, sizeof(BdV) * (size_t)m->n);
        for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < i) { const int a = m->t[i], b = m->t[WM_NEXT(i)]; s[a] = bv_add(s[a], m->p[b]); s[b] = bv_add(s[b], m->p[a]); c[a]++; c[b]++; if (tw[i] < 0) { q[a] = bv_add(q[a], m->p[b]); q[b] = bv_add(q[b], m->p[a]); cb[a]++; cb[b]++; } }
        for (int i = 0; i < m->n; i++) if (c[i]) m->p[i] = bv_lerp(m->p[i], cb[i] ? bv_mul(q[i], 1. / cb[i]) : bv_mul(s[i], 1. / c[i]), f * (k ? k[i] : 1)); }
    bd_free(tw); bd_free(c); bd_free(cb); bd_free(s); bd_free(q);
}
/* pedacos soltos que sobrariam de uma peca quase toda coberta (menos de 100 triangulos) tambem ficam cobertos */
static void wm_crumbs(const WrMesh *m, char *hid) {
    int *r = BD_NEW(int, m->n), *c = BD_NEW(int, m->n), live = 0; for (int i = 0; i < m->n; i++) r[i] = i;
    for (int pass = 0; pass < 3; pass++) for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; if (hid[t[0]] && hid[t[1]] && hid[t[2]]) continue; int q[3]; for (int e = 0; e < 3; e++) { q[e] = t[e]; while (r[q[e]] != q[e]) q[e] = r[q[e]] = r[r[q[e]]]; } if (!pass) { r[q[1]] = q[0]; int z = t[2]; while (r[z] != z) z = r[z]; if (z != q[0]) r[z] = q[0]; } else if (pass == 1) { c[q[0]]++; live++; } else if (c[q[0]] < 100) hid[t[0]] = hid[t[1]] = hid[t[2]] = 2; }
    (void)live; bd_free(r); bd_free(c);
}
/* so o maior pedaco fica: o corte do capuz deixava um disco dentro do peito */
static void wm_largest(WrMesh *m) {
    int *r = BD_NEW(int, m->n), *c = BD_NEW(int, m->n), top = 0, k = 0; for (int i = 0; i < m->n; i++) r[i] = i;
    for (int pass = 0; pass < 3; pass++) for (int i = 0; i < m->nt; i++) { int q[3]; for (int e = 0; e < 3; e++) { int z = m->t[3 * i + e]; while (r[z] != z) z = r[z] = r[r[z]]; q[e] = z; if (!pass && e) { r[z] = q[0]; q[e] = q[0]; } } if (pass == 1) { if (++c[q[0]] > c[top]) top = q[0]; } else if (pass == 2 && q[0] == top) { memmove(m->t + 3 * k, m->t + 3 * i, 12); memmove(m->uv + 6 * k, m->uv + 6 * i, 48); m->ch[k++] = m->ch[i]; } }
    m->nt = k; bd_free(r); bd_free(c); wm_compact(m);
}
static void wm_ease(WrMesh *m, int it) {      /* pesos: a passagem de um osso ao outro fica gradual */
    const size_t S = (size_t)m->n * (size_t)m->nb; float *s = BD_NEW(float, S); int *tw = wm_twins(m), *c = BD_NEW(int, m->n);
    for (int z = 0; z < it; z++) { memset(s, 0, S * 4); memset(c, 0, 4 * (size_t)m->n);
        for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < i) { const int a = m->t[i], b = m->t[WM_NEXT(i)]; float *x = s + (size_t)a * (size_t)m->nb, *y = s + (size_t)b * (size_t)m->nb; const float *p = wm_w(m, a), *q = wm_w(m, b); c[a]++; c[b]++; for (int k = 0; k < m->nb; k++) { x[k] += q[k]; y[k] += p[k]; } }
        for (int i = 0; i < m->n; i++) if (c[i]) { float *p = wm_w(m, i), *x = s + (size_t)i * (size_t)m->nb; for (int k = 0; k < m->nb; k++) p[k] += .5f * (x[k] / (float)c[i] - p[k]); } }
    bd_free(s); bd_free(tw); bd_free(c);
}
/* faixa de triangulos entre duas linhas de pontos (a em cima, b embaixo), pelo comprimento andado; ring: fechadas */
static void wm_zip(WrMesh *m, const int *a, int na, const int *b, int nb, int ring, int ch) {
    double la = 0, lb = 0; for (int i = 0; i < na - !ring; i++) la += bv_dist(m->p[a[i]], m->p[a[(i + 1) % na]]); for (int i = 0; i < nb - !ring; i++) lb += bv_dist(m->p[b[i]], m->p[b[(i + 1) % nb]]);
    int i = 0, j = 0; double x = 0, y = 0; const int A = na - !ring, B = nb - !ring;
    while (i < A || j < B) { const double dx = i < A ? bv_dist(m->p[a[i]], m->p[a[(i + 1) % na]]) / la : 9, dy = j < B ? bv_dist(m->p[b[j]], m->p[b[(j + 1) % nb]]) / lb : 9; if (j >= B || (i < A && x + dx <= y + dy)) { wm_tri(m, a[i % na], b[j % nb], a[(i + 1) % na], ch); i++; x += dx; } else { wm_tri(m, a[i % na], b[j % nb], b[(j + 1) % nb], ch); j++; y += dy; } }
}

/* ---- corpo que veste ---- */
static double wr_grp(const WrBody *b, const float *w, int mask) { double s = 0; for (int i = 0; i < b->nb; i++) if (w[i] > 0) { const int g = b->grp[i], k = b->side[i]; const int bit = g == 1 ? k == 1 ? WR_ARMR : WR_ARML : g == 2 ? k == 1 ? WR_LEGR : WR_LEGL : g == 3 ? WR_HEAD : WR_TORSO; if (bit & mask) s += w[i]; } return s; }
static double wr_zc(const WrBody *b, double y) { const double t = bd_clamp((y - b->z0) / (b->z1 - b->z0), 0, 1) * 63; const int i = t >= 63 ? 62 : (int)t; return b->zc[i] + (t - i) * (b->zc[i + 1] - b->zc[i]); }
/* quanto do braco ou da perna ja passou: 0 ombro, 1 cotovelo, 2 punho; at: ponto do eixo; ax: direcao */
static double wr_limb(const BdV *L, BdV p, BdV *at, BdV *ax) {
    double best = 1e9, r = 0; for (int i = 0; i < 2; i++) { const BdV d = bv_sub(L[i + 1], L[i]); const double t = bv_dot(bv_sub(p, L[i]), d) / bv_dot(d, d), c = bd_clamp(t, i ? 0 : -1, i ? 2 : 1); const BdV q = bv_mad(L[i], d, c); const double e = bv_dist(p, q); if (e < best) { best = e; r = i + c; if (at) *at = q; if (ax) *ax = bv_norm(d); } } return r;
}
static double wr_front(const WrBody *b, const float *w, BdV p) {      /* > 0 na metade da frente: do tronco, do braco ou da perna */
    double f = 0, s = 0; for (int k = 0; k < 2; k++) {
        const double a = wr_grp(b, w, k ? WR_ARMR : WR_ARML), l = wr_grp(b, w, k ? WR_LEGR : WR_LEGL); BdV at, ax;
        if (a > 1e-3) { wr_limb(b->arm[k], p, &at, &ax); const BdV u = bv_norm(bv_cross(ax, bv(0, 0, 1))); f += a * bv_dot(bv_sub(p, at), bv_norm(bv_mul(bv_cross(u, ax), k ? 1 : 1))); s += a; }
        if (l > 1e-3) { wr_limb(b->leg[k], p, &at, &ax); f += l * (p.z - at.z); s += l; } }
    return f + (1 - bd_clamp(s, 0, 1)) * (p.z - wr_zc(b, p.y));
}
static void wr_solid(WrBody *b, const BdV *p, int n, const int *t, int nt, const char *reg) {      /* mais uma camada: o que vier depois fica por fora dela */
    const int n0 = b->sol.n, t0 = b->sol.nt; b->sol.p = bd_realloc(b->sol.p, sizeof(BdV) * (size_t)(n0 + n)); b->sol.t = bd_realloc(b->sol.t, 12 * (size_t)(t0 + nt)); b->reg = bd_realloc(b->reg, (size_t)(t0 + nt)); memcpy(b->sol.p + n0, p, sizeof(BdV) * (size_t)n); for (int i = 0; i < 3 * nt; i++) b->sol.t[3 * t0 + i] = n0 + t[i]; memcpy(b->reg + t0, reg, (size_t)nt); b->sol.n += n; b->sol.nt += nt;
    if (b->bvh) bd_bvh_free(b->bvh); bd_free(b->sol.adj); bd_free(b->sol.vn); bd_free(b->sol.fn); bd_free(b->sol.en); b->sol.adj = NULL; b->sol.vn = b->sol.fn = b->sol.en = NULL; bd_mesh_update(&b->sol); b->bvh = bd_bvh_new(&b->sol);
}
static int wr_bit(const WrBody *b, const float *w) { int best = WR_TORSO; double m = -1; for (int k = 1; k < 64; k *= 2) { const double g = wr_grp(b, w, k); if (g > m) { m = g; best = k; } } return best; }
static void wr_wear(WrBody *b, const WrMesh *m) { char *reg = BD_NEW(char, m->nt); for (int i = 0; i < m->nt; i++) reg[i] = (char)wr_bit(b, wm_w(m, m->t[3 * i])); wr_solid(b, m->p, m->n, m->t, m->nt, reg); bd_free(reg); }
/* distancia do raio ate a superficie das regioes de `mask`; far: a ultima antes de maxd; -1 = nada */
static double wr_ray(const WrBody *b, BdV o, BdV d, double maxd, int mask, int far_) {
    int st[128], sp = 0; double best = far_ ? -1 : maxd; int hit = 0; st[sp++] = 0; const double *O = &o.x, *D = &d.x;
    while (sp) {
        const BdNode *n = b->bvh->nd + st[--sp]; const double *lo = &n->lo.x, *hi = &n->hi.x; double a = 0, z = far_ ? maxd : best; for (int k = 0; k < 3; k++) { if (fabs(D[k]) < 1e-12) { if (O[k] < lo[k] || O[k] > hi[k]) { a = 1; z = 0; break; } continue; } double x = (lo[k] - O[k]) / D[k], y = (hi[k] - O[k]) / D[k]; if (x > y) { const double t = x; x = y; y = t; } if (x > a) a = x; if (y < z) z = y; } if (a > z + 1e-9 || (far_ && z < best)) continue;
        if (!n->n) { st[sp++] = n->a; st[sp++] = n->a + 1; continue; }
        for (int k = n->a; k < n->a + n->n; k++) { const int i = b->bvh->ord[k], *t = b->sol.t + 3 * i; if (!(b->reg[i] & mask)) continue; const BdV A = b->sol.p[t[0]], e1 = bv_sub(b->sol.p[t[1]], A), e2 = bv_sub(b->sol.p[t[2]], A), h = bv_cross(d, e2); const double det = bv_dot(e1, h); if (fabs(det) < 1e-16) continue; const BdV s = bv_sub(o, A); const double u = bv_dot(s, h) / det; if (u < -1e-9 || u > 1 + 1e-9) continue; const BdV q = bv_cross(s, e1); const double v = bv_dot(d, q) / det; if (v < -1e-9 || u + v > 1 + 1e-9) continue; const double w = bv_dot(e2, q) / det; if (w <= 0 || w > maxd) continue; if (far_ ? w > best : w < best) { best = w; hit = 1; } }
    }
    return hit ? best : -1;
}
/* pesos do ponto do corpo nu mais proximo */
static void wr_skinw(const WrBody *b, const BdBvh *v, BdV p, float *w) { BdHit h; memset(w, 0, (size_t)b->nb * 4); if (!bd_nearest(v, p, 2, &h)) return; for (int c = 0; c < 3; c++) { const int k = v->m->t[3 * h.tri + c]; for (int e = 0; e < BD_K; e++) w[b->J[k * BD_K + e]] += (float)(h.b[c] * b->W[k * BD_K + e]); } }

/* subdivisao de Catmull e Clark da malha de quadrilateros [v0, v1) da base; depois triangulos alternados */
static WrMesh *wr_tights(const WrBody *b, int v0, int v1) {
    const HbObj *o = b->base; const int n = v1 - v0; int nq = 0, *q = NULL, cq = 0; for (int f = 0; f < o->nf; f++) { int ok = 1; for (int e = 0; e < 4; e++) ok &= o->f[4 * f + e] >= v0 && o->f[4 * f + e] < v1; if (!ok) continue; for (int e = 0; e < 4; e++) { int k = 4 * nq + e; BD_PUSH(q, k, cq); q[4 * nq + e] = o->f[4 * f + e] - v0; } nq++; }
    WrMesh *m = wm_new(b->nb); for (int i = 0; i < n; i++) { wm_vert(m, b->p[v0 + i]); float *w = wm_w(m, i); double s = 0; for (int e = 0; e < BD_K; e++) s += b->W[(v0 + i) * BD_K + e]; for (int e = 0; e < BD_K && s > 0; e++) w[b->J[(v0 + i) * BD_K + e]] += (float)(b->W[(v0 + i) * BD_K + e] / s); }
    BdKV *k = BD_NEW(BdKV, 4 * nq); for (int i = 0; i < 4 * nq; i++) { k[i].k = bd_ekey(q[i], q[i % 4 == 3 ? i - 3 : i + 1]); k[i].v = i; } qsort(k, (size_t)(4 * nq), sizeof *k, bkv_cmp);
    int *fp = BD_NEW(int, nq), *ep = BD_NEW(int, 4 * nq), *val = BD_NEW(int, n); BdV *F = BD_NEW(BdV, n), *R = BD_NEW(BdV, n), *Bd = BD_NEW(BdV, n); char *bo = BD_NEW(char, n);
    for (int f = 0; f < nq; f++) { const int x = wm_mid(m, q[4 * f], q[4 * f + 2], .5), y = wm_mid(m, q[4 * f + 1], q[4 * f + 3], .5); fp[f] = wm_mid(m, x, y, .5); }
    for (int i = 0, j; i < 4 * nq; i = j) { for (j = i + 1; j < 4 * nq && k[j].k == k[i].k; j++) {} const int s = k[i].v, a = q[s], c = q[s % 4 == 3 ? s - 3 : s + 1], v = wm_mid(m, a, c, .5); const BdV mid = m->p[v]; if (j - i > 1) { m->p[v] = bv_mul(bv_add(bv_add(m->p[a], m->p[c]), bv_add(m->p[fp[k[i].v / 4]], m->p[fp[k[i + 1].v / 4]])), .25); R[a] = bv_add(R[a], mid); R[c] = bv_add(R[c], mid); } else { bo[a]++; bo[c]++; Bd[a] = bv_add(Bd[a], mid); Bd[c] = bv_add(Bd[c], mid); } val[a]++; val[c]++; for (int z = i; z < j; z++) ep[k[z].v] = v; }
    for (int f = 0; f < nq; f++) for (int e = 0; e < 4; e++) F[q[4 * f + e]] = bv_add(F[q[4 * f + e]], m->p[fp[f]]);
    for (int i = 0; i < n; i++) if (val[i]) { const double c = val[i]; m->p[i] = bo[i] ? bo[i] == 2 ? bv_add(bv_mul(m->p[i], .5), bv_mul(Bd[i], .25)) : m->p[i] : bv_add(bv_add(bv_mul(F[i], 1 / (c * c)), bv_mul(R[i], 2 / (c * c))), bv_mul(m->p[i], (c - 3) / c)); }
    for (int f = 0; f < nq; f++) for (int e = 0; e < 4; e++) { const int a = q[4 * f + e], u = ep[4 * f + e], c = fp[f], d = ep[4 * f + (e + 3) % 4]; wm_tri(m, a, u, c, 0); wm_tri(m, a, c, d, 0); }
    bd_free(q); bd_free(k); bd_free(fp); bd_free(ep); bd_free(val); bd_free(F); bd_free(R); bd_free(Bd); bd_free(bo); wm_compact(m); memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); return m;
}
static BdBvh *g_wr_nude;      /* o corpo nu, para pesos */
static WrBody *wr_body(const HuMan *h, const HuBone *B, int nb, const int *J, const double *W) {
    WrBody *b = BD_NEW(WrBody, 1); b->base = h->base; b->p = h->p; b->B = B; b->nb = nb; b->J = J; b->W = W; b->woman = h->woman; b->age = h->age; b->floor = 9;
    for (int i = 0; i < nb; i++) {
        const char *n = B[i].name; const size_t l = strlen(n); const int s = l > 2 && n[l - 2] == '_' ? n[l - 1] == 'R' ? 1 : n[l - 1] == 'L' ? 0 : -1 : -1; b->side[i] = s;
        #define WR_IS(x) (!strncmp(n, x, sizeof(x) - 1))
        b->grp[i] = WR_IS("upper_arm") || WR_IS("forearm") || WR_IS("hand") || WR_IS("index") || WR_IS("middle") || WR_IS("ring") || WR_IS("pinky") || WR_IS("thumb") ? 1 : WR_IS("thigh") || WR_IS("shin") || WR_IS("foot") || WR_IS("toes") ? 2 : WR_IS("neck") || WR_IS("head") ? 3 : 0;
        if (s >= 0) { if (WR_IS("upper_arm")) b->arm[s][0] = B[i].a; if (WR_IS("forearm")) b->arm[s][1] = B[i].a; if (WR_IS("hand")) { b->arm[s][2] = B[i].a; b->arm[s][3] = B[i].b; } if (WR_IS("thigh")) b->leg[s][0] = B[i].a; if (WR_IS("shin")) b->leg[s][1] = B[i].a; if (WR_IS("foot")) b->leg[s][2] = B[i].a; if (WR_IS("toes")) b->leg[s][3] = B[i].b; }
        if (WR_IS("neck_1")) b->neck = B[i].a; if (WR_IS("head")) b->head = B[i].a; if (WR_IS("spine_1")) b->waist = B[i].a.y + .015;
    }
    b->knee = (b->leg[0][1].y + b->leg[1][1].y) / 2; b->ankle = (b->leg[0][2].y + b->leg[1][2].y) / 2; for (int i = 0; i < 13380 && i < b->base->n; i++) b->floor = fmin(b->floor, b->p[i].y);
    int *t = BD_NEW(int, 6 * b->base->nf), nt = 0; for (int f = 0; f < b->base->nf; f++) if (b->base->on[f]) { int c[6], k; hm_quad(b->base, b->p, f, c, &k); for (int i = 0; i < k; i++) { for (int e = 0; e < 3; e++) t[3 * nt + e] = b->base->f[4 * f + c[3 * i + e]]; nt++; } }
    char *reg = BD_NEW(char, nt); float w[HU_NB]; for (int i = 0; i < nt; i++) { memset(w, 0, sizeof w); for (int e = 0; e < BD_K; e++) w[J[t[3 * i] * BD_K + e]] += (float)W[t[3 * i] * BD_K + e]; reg[i] = (char)wr_bit(b, w); } int nv = 0; for (int i = 0; i < 3 * nt; i++) if (t[i] >= nv) nv = t[i] + 1; wr_solid(b, b->p, nv, t, nt, reg);
    BdMesh *nu = BD_NEW(BdMesh, 1); nu->n = nv; nu->nt = nt; nu->t = t; nu->p = BD_NEW(BdV, nv); memcpy(nu->p, b->p, sizeof(BdV) * (size_t)nv); bd_mesh_update(nu); g_wr_nude = bd_bvh_new(nu); bd_free(reg);
    b->skin = wr_tights(b, 15328, 18002); double lo[64], hi[64]; b->z0 = b->leg[0][0].y - .1; b->z1 = b->neck.y; for (int i = 0; i < 64; i++) { lo[i] = 9; hi[i] = -9; } b->crotch = 9;
    for (int i = 0; i < b->skin->n; i++) { const BdV p = b->skin->p[i]; if (fabs(p.x) < .012 && p.y < b->crotch) b->crotch = p.y; const int k = (int)((p.y - b->z0) / (b->z1 - b->z0) * 63 + .5); if (k < 0 || k > 63 || wr_grp(b, wm_w(b->skin, i), WR_ARMS) > .3) continue; lo[k] = fmin(lo[k], p.z); hi[k] = fmax(hi[k], p.z); }
    for (int i = 0; i < 64; i++) b->zc[i] = hi[i] > lo[i] ? (lo[i] + hi[i]) / 2 : i ? b->zc[i - 1] : 0; for (int it = 0; it < 30; it++) for (int i = 1; i < 63; i++) b->zc[i] = (b->zc[i - 1] + 2 * b->zc[i] + b->zc[i + 1]) / 4; return b;
}
/* altura de uma medida de comprimento: 0 cintura, 1 virilha, 2 joelho, 3 tornozelo, 3.4 chao */
static double wr_level(const WrBody *b, double k) { const double y[5] = {b->waist, b->crotch, b->knee, b->ankle, b->floor + .012}; if (k <= 0) return y[0] - k * (b->neck.y - b->waist); if (k < 3) { const int i = (int)k; return y[i] + (k - i) * (y[i + 1] - y[i]); } return y[3] + bd_clamp((k - 3) / .4, 0, 1) * (y[4] - y[3]); }
/* empurra para fora de tudo o que ja esta vestido */
static double wr_scale(const WrBody *b) { return bd_clamp((b->neck.y - b->floor) / 1.51, .4, 1.3); }      /* tamanho do corpo, 1 = 1,80 m: folga e enfeite de crianca sao menores */
static void wr_push(const WrBody *b, WrMesh *m, double gap, int it) { for (int z = 0; z < it; z++) { int hit = 0; for (int i = 0; i < m->n; i++) { BdHit h; if (bd_nearest(b->bvh, m->p[i], .06, &h) && h.d < gap) { m->p[i] = bv_mad(m->p[i], h.n, gap - h.d); hit++; } } if (!hit) break; } }
