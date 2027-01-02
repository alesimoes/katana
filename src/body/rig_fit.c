/* ---------- body/rig_fit.c: poe o nosso esqueleto numa peca parada com forma de gente (a que sai da geracao 3D) ----------
 * Um corpo nosso, com esqueleto e pesos, e levado ate as medidas da peca (maos, cotovelos, virilha, joelhos) e cada ponto da peca copia dele a que
 * ossos responde. A peca mantem malha, textura e material; ganha JOINTS_0, WEIGHTS_0 e a pele "rig" (docs/body/models.md). A peca: Y para cima,
 * de frente para +Z, bracos afastados do corpo. */
typedef struct { BdGlb *g; BdV *p, *n; int *tri; int nv, nt, cv, ct, np; struct { BdJ *prim, *mesh; int first, count; } part[64]; } RfMesh;
typedef struct { double m[16]; } RfM;
static RfM rf_id(void) { RfM r = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; return r; }
static RfM rf_mul(const RfM *a, const RfM *b) { RfM r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { double s = 0; for (int k = 0; k < 4; k++) s += a->m[4 * i + k] * b->m[4 * k + j]; r.m[4 * i + j] = s; } return r; }
static BdV rf_pt(const RfM *m, BdV p, double w) { return bv(m->m[0] * p.x + m->m[1] * p.y + m->m[2] * p.z + w * m->m[3], m->m[4] * p.x + m->m[5] * p.y + m->m[6] * p.z + w * m->m[7], m->m[8] * p.x + m->m[9] * p.y + m->m[10] * p.z + w * m->m[11]); }
static RfM rf_node(const BdJ *n) {
    RfM r = rf_id(); const BdJ *mx = bj_get(n, "matrix");
    if (mx && mx->nv == 16) { for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) r.m[4 * k + c] = mx->v[4 * c + k]->n; return r; }
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1}; const BdJ *a = bj_get(n, "translation"), *b = bj_get(n, "rotation"), *c = bj_get(n, "scale");
    for (int i = 0; a && i < 3 && i < a->nv; i++) t[i] = a->v[i]->n; for (int i = 0; b && i < 4 && i < b->nv; i++) q[i] = b->v[i]->n; for (int i = 0; c && i < 3 && i < c->nv; i++) s[i] = c->v[i]->n;
    const double x = q[0], y = q[1], z = q[2], w = q[3], R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) r.m[4 * i + j] = R[3 * i + j] * s[j]; r.m[4 * i + 3] = t[i]; } return r;
}
static void rf_walk(RfMesh *M, int id, const RfM *up) {
    const BdJ *nodes = bj_get(M->g->root, "nodes"), *n = bj_at(nodes, id); if (!n) return; const RfM l = rf_node(n), w = rf_mul(up, &l);
    const int mi = bj_i(n, "mesh", -1); BdJ *mesh = mi >= 0 ? bj_at(bj_get(M->g->root, "meshes"), mi) : NULL;
    if (bj_get(n, "skin")) bd_fail("give a piece without a skeleton", "the piece already has a skeleton");
    const BdJ *pr = mesh ? bj_get(mesh, "primitives") : NULL;
    for (int q = 0; pr && q < pr->nv && M->np < 64; q++) {
        BdJ *p = pr->v[q], *at = bj_get(p, "attributes"); int nv = 0, nn = 0, ni = 0; double *P = bd_acc_read(M->g, bj_i(at, "POSITION", -1), 3, &nv), *N = bj_get(at, "NORMAL") ? bd_acc_read(M->g, bj_i(at, "NORMAL", -1), 3, &nn) : NULL, *I = bj_get(p, "indices") ? bd_acc_read(M->g, bj_i(p, "indices", -1), 1, &ni) : NULL; if (!I) ni = nv;
        if (M->nv + nv > M->cv) { M->cv = (M->nv + nv) * 2; M->p = bd_realloc(M->p, sizeof(BdV) * (size_t)M->cv); M->n = bd_realloc(M->n, sizeof(BdV) * (size_t)M->cv); }
        if (M->nt + ni / 3 > M->ct) { M->ct = (M->nt + ni / 3) * 2; M->tri = bd_realloc(M->tri, sizeof(int) * 3 * (size_t)M->ct); }
        for (int v = 0; v < nv; v++) { M->p[M->nv + v] = rf_pt(&w, bv(P[3 * v], P[3 * v + 1], P[3 * v + 2]), 1); M->n[M->nv + v] = N ? bv_norm(rf_pt(&w, bv(N[3 * v], N[3 * v + 1], N[3 * v + 2]), 0)) : bv(0, 0, 0); }
        for (int t = 0; t < ni / 3; t++) for (int e = 0; e < 3; e++) { const int k = I ? (int)I[3 * t + e] : 3 * t + e; if (k < 0 || k >= nv) bd_fail(g_bd_bad, "bad index in the piece"); M->tri[3 * (M->nt) + e] = M->nv + k; if (e == 2) M->nt++; }
        M->part[M->np].prim = p; M->part[M->np].mesh = mesh; M->part[M->np].first = M->nv; M->part[M->np].count = nv; M->np++; M->nv += nv; bd_free(P); bd_free(N); bd_free(I);
    }
    const BdJ *ch = bj_get(n, "children"); for (int i = 0; ch && i < ch->nv; i++) rf_walk(M, (int)ch->v[i]->n, &w);
}
/* centro dos pontos numa fatia de altura, de um lado; 0 se nao ha nenhum */
static int rf_slab(const BdV *p, int n, double y, double dy, double cx, int side, double reach, BdV *o) {
    BdV s = bv(0, 0, 0); int c = 0; for (int i = 0; i < n; i++) { const double x = p[i].x - cx; if (fabs(p[i].y - y) > dy || (side && x * side < 0) || fabs(x) > reach) continue; s = bv_add(s, p[i]); c++; } if (!c) return 0; *o = bv_mul(s, 1.0 / c); return 1;
}
typedef struct { double floor, top, crotch, cx, cz, H; BdV hand[2]; } RfBody;      /* hand: 0 esquerda (+X), 1 direita */
static RfBody rf_measure(const BdV *p, int n) {
    RfBody b; memset(&b, 0, sizeof b); double lo = 1e9, hi = -1e9, x0 = 1e9, x1 = -1e9; for (int i = 0; i < n; i++) { lo = fmin(lo, p[i].y); hi = fmax(hi, p[i].y); x0 = fmin(x0, p[i].x); x1 = fmax(x1, p[i].x); } b.cx = (x0 + x1) / 2; b.floor = lo;
    const double R = hi - lo; double top = lo; for (int i = 0; i < n; i++) if (fabs(p[i].x - b.cx) < .015 * R) top = fmax(top, p[i].y); b.top = top; b.H = top - lo;      /* o alto da cabeca, no meio: chifre e aba nao contam */
    b.crotch = lo + .47 * b.H; double cr = 1e9; for (int i = 0; i < n; i++) if (fabs(p[i].x - b.cx) < .006 * b.H && p[i].y > lo + .30 * b.H && p[i].y < lo + .58 * b.H) cr = fmin(cr, p[i].y); if (cr < 1e8) b.crotch = cr;
    { double z0 = 1e9, z1 = -1e9; for (int i = 0; i < n; i++) if (fabs(p[i].y - lo - .66 * b.H) < .03 * b.H && fabs(p[i].x - b.cx) < .08 * b.H) { z0 = fmin(z0, p[i].z); z1 = fmax(z1, p[i].z); } b.cz = z1 > z0 ? (z0 + z1) / 2 : 0; }      /* o meio entre a frente e as costas: a media dos pontos vai para o lado que tem mais triangulos (camisa com botoes) */
    for (int s = 0; s < 2; s++) { const int side = s ? -1 : 1; double far = 0; for (int i = 0; i < n; i++) { const double y = (p[i].y - lo) / b.H, x = (p[i].x - b.cx) * side; if (y > .33 && y < .64) far = fmax(far, x); }
        BdV sum = bv(0, 0, 0); int m = 0; for (int i = 0; i < n; i++) { const double y = (p[i].y - lo) / b.H, x = (p[i].x - b.cx) * side; if (y > .33 && y < .64 && x > far - .055 * b.H) { sum = bv_add(sum, p[i]); m++; } }
        if (!m) bd_fail("draw the figure standing, with the arms away from the body", "no hand was found on one side"); b.hand[s] = bv_mul(sum, 1.0 / m); }
    return b;
}
static int rf_bone(const HuBone *B, int nb, const char *name, int s) { char n[40]; if (s >= 0) snprintf(n, sizeof n, "%s_%c", name, s ? 'R' : 'L'); else snprintf(n, sizeof n, "%s", name); for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, n)) return i; return -1; }
/* leva um ponto preso ao osso a-b ate o osso na-nb: gira, estica ao longo e engrossa por k */
typedef struct { BdV a, na; RfM rot; BdV d; double k, along; } RfBoneMap;
static RfBoneMap rf_map(BdV a, BdV b, BdV na, BdV nbv, double k) {
    RfBoneMap m; m.a = a; m.na = na; m.k = k; const double l = bv_dist(a, b), nl = bv_dist(na, nbv); m.along = l > 1e-6 ? bd_clamp(nl / (k * l), .6, 1.7) : 1; m.d = l > 1e-6 ? bv_norm(bv_sub(b, a)) : bv(0, 1, 0);
    const BdM r = bm_trs(bv(0, 0, 0), bq_between(m.d, nl > 1e-6 ? bv_norm(bv_sub(nbv, na)) : m.d), bv(1, 1, 1)); m.rot = rf_id(); memcpy(m.rot.m, r.m, sizeof r.m); return m;      /* BdM tem 12 numeros; a ultima linha fica 0 0 0 1 */
}
static BdV rf_apply(const RfBoneMap *m, BdV x) { BdV r = bv_mul(bv_sub(x, m->a), m->k); r = bv_mad(r, m->d, bv_dot(r, m->d) * (m->along - 1)); return bv_add(m->na, rf_pt(&m->rot, r, 0)); }
/* a mao: do punho ao meio dela (d), a largura para o lado do polegar (w, virada para a frente) e o comprimento */
typedef struct { BdV d, w, o; double len; } RfHand;
static RfHand rf_hand(const BdV *p, const char *in, int n, BdV wrist) {
    RfHand h; BdV c = bv(0, 0, 0); int m = 0; for (int i = 0; i < n; i++) if (in[i]) { c = bv_add(c, p[i]); m++; } c = m ? bv_mul(c, 1.0 / m) : bv_add(wrist, bv(0, -1, 0)); h.d = bv_norm(bv_sub(c, wrist)); h.len = 0;
    BdV u = bv(0, 0, 1); u = bv_norm(bv_mad(u, h.d, -bv_dot(u, h.d))); const BdV v = bv_norm(bv(h.d.y * u.z - h.d.z * u.y, h.d.z * u.x - h.d.x * u.z, h.d.x * u.y - h.d.y * u.x));
    double suu = 0, svv = 0, suv = 0; for (int i = 0; i < n; i++) if (in[i]) { const BdV r = bv_sub(p[i], c); const double a = bv_dot(r, u), b = bv_dot(r, v); suu += a * a; svv += b * b; suv += a * b; h.len = fmax(h.len, bv_dot(bv_sub(p[i], wrist), h.d)); }
    double t = .5 * atan2(2 * suv, suu - svv); if (cos(t) < 0) t += 3.14159265358979; h.w = bv_norm(bv_mad(bv_mul(u, cos(t)), v, sin(t))); h.o = bv_norm(bv(h.d.y * h.w.z - h.d.z * h.w.y, h.d.z * h.w.x - h.d.x * h.w.z, h.d.x * h.w.y - h.d.y * h.w.x)); return h;
}
static RfBoneMap rf_hand_map(RfHand a, RfHand b, BdV wa, BdV wb, double k) {
    RfBoneMap m; m.a = wa; m.na = wb; m.along = 1; m.d = a.d; m.k = a.len > 1e-6 && b.len > 1e-6 ? bd_clamp(b.len / a.len, .7 * k, 1.5 * k) : k; m.rot = rf_id();
    const BdV A[3] = {a.d, a.w, a.o}, B[3] = {b.d, b.w, b.o}; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { double s = 0; for (int e = 0; e < 3; e++) { const double br = r == 0 ? B[e].x : r == 1 ? B[e].y : B[e].z, ac = c == 0 ? A[e].x : c == 1 ? A[e].y : A[e].z; s += br * ac; } m.rot.m[4 * r + c] = s; } return m;
}
static int rf_under(const HuBone *B, int i, int root) { while (i >= 0 && i != root) i = B[i].parent; return i == root; }
static unsigned rf_cell(int x, int y, int z, unsigned mask) { return ((unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u) & mask; }

/* pontos no mesmo lugar viram um; up: o lugar de cada um */
static int *rf_weld(const BdV *p, int n, double e, BdV *up, int *nu) {
    const unsigned hs = 1u << 19; int *weld = BD_NEW(int, n), *head = BD_NEW(int, hs), *next = BD_NEW(int, n), k = 0; for (unsigned i = 0; i < hs; i++) head[i] = -1;
    for (int v = 0; v < n; v++) { const unsigned c = rf_cell((int)floor(p[v].x / (e * 4)), (int)floor(p[v].y / (e * 4)), (int)floor(p[v].z / (e * 4)), hs - 1); int u = head[c]; while (u >= 0 && bv_dist(up[u], p[v]) > e) u = next[u]; if (u < 0) { u = k++; up[u] = p[v]; next[u] = head[c]; head[c] = u; } weld[v] = u; }
    bd_free(head); bd_free(next); *nu = k; return weld;
}

/* ---------- as maos: a rede da poucos pontos a uma mao (dedos grudados e curtos). Quando a mao da peca tem cor de pele, ela sai e entra a do corpo
 * doador, que ja esta no lugar dela (dp), com os mesmos ossos e a cor tirada da propria peca; mao de outra cor (luva, metal, monstro) fica ---------- */
static int rf_skin(const uint8_t *c) { const double y = .3 * c[0] + .6 * c[1] + .1 * c[2]; return c[0] > c[1] && c[1] >= c[2] && y > 95; }
static int rf_texture(const BdGlb *g, const BdJ *prim, const char *tmp, RgbaImg *im) {
    const BdJ *mt = bj_at(bj_get(g->root, "materials"), bj_i(prim, "material", -1)), *bt = bj_get(bj_get(mt, "pbrMetallicRoughness"), "baseColorTexture"); if (!bt) return 0;
    const BdJ *tx = bj_at(bj_get(g->root, "textures"), bj_i(bt, "index", -1)), *img = bj_at(bj_get(g->root, "images"), bj_i(tx, "source", -1)), *v = bj_at(bj_get(g->root, "bufferViews"), bj_i(img, "bufferView", -1)); if (!v) return 0;
    FILE *f = fopen(tmp, "wb"); if (!f) return 0; fwrite(g->bin.p + (size_t)bj_d(v, "byteOffset", 0), 1, (size_t)bj_d(v, "byteLength", 0), f); fclose(f); const int ok = rgba_load(tmp, im); remove(tmp); return ok;
}
static char *rf_skins(const RfMesh *M, const char *tmp) {      /* quais pontos tem cor de pele na textura da peca */
    char *o = BD_NEW(char, M->nv);
    for (int q = 0; q < M->np; q++) { const int f = M->part[q].first; const BdJ *at = bj_get(M->part[q].prim, "attributes"); RgbaImg im; int nu = 0; if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &im)) continue; double *uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu);
        for (int v = 0; v < nu && v < M->part[q].count; v++) { const int x = (int)(bd_clamp(uv[2 * v], 0, .9999) * im.w), y = (int)(bd_clamp(uv[2 * v + 1], 0, .9999) * im.h); o[f + v] = (char)rf_skin(im.rgba + 4 * ((size_t)y * im.w + x)); }
        bd_free(uv); free(im.rgba); }
    return o;
}
/* o tom da pele da personagem: a mediana da pele na frente do rosto (bochechas e nariz). A textura das maos da rede sai mais rosada que o rosto, e
 * maos e rosto tem que ser a mesma pele. 0 quando o rosto nao mostra pele (elmo, mascara): quem chama fica com a cor das maos da peca */
static int rf_byte_cmp(const void *x, const void *y) { return (int)*(const uint8_t *)x - (int)*(const uint8_t *)y; }
static int rf_face_tone(const RfMesh *M, const char *tmp, BdV head, double H, double rgb[3]) {
    uint8_t *px = BD_NEW(uint8_t, 3 * (size_t)M->nv); int n = 0;
    for (int q = 0; q < M->np; q++) { const int f = M->part[q].first; const BdJ *at = bj_get(M->part[q].prim, "attributes"); RgbaImg im; int nu = 0; if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &im)) continue; double *uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu);
        for (int v = 0; v < nu && v < M->part[q].count; v++) { const BdV p = M->p[f + v]; if (p.y < head.y || p.y > head.y + .055 * H || fabs(p.x - head.x) > .03 * H || p.z < head.z || M->n[f + v].z < .5) continue;
            const int x = (int)(bd_clamp(uv[2 * v], 0, .9999) * im.w), y = (int)(bd_clamp(uv[2 * v + 1], 0, .9999) * im.h); const uint8_t *c = im.rgba + 4 * ((size_t)y * im.w + x); if (!rf_skin(c)) continue; for (int k = 0; k < 3; k++) px[(size_t)k * M->nv + n] = c[k]; n++; }
        bd_free(uv); free(im.rgba); }
    const int ok = n > 60; for (int k = 0; ok && k < 3; k++) { qsort(px + (size_t)k * M->nv, (size_t)n, 1, rf_byte_cmp); rgb[k] = px[(size_t)k * M->nv + n / 2] / 255.; }
    bd_free(px); return ok;
}
/* ---------- o punho: onde a mao nova entra, a peca e cortada por um plano, ponto a ponto, e nao triangulo por triangulo ----------
 * A borda da manga e achada pela cor em volta do braco (ultimo pano antes da pele, so a camada de fora) e o plano passa um pouco antes dela. Sem manga
 * (braco nu) o plano fica no punho. R: raio da peca no corte, por setor; u, v, ax: eixos do punho; c: centro; s > 0 e o lado da mao. */
enum { RF_SEC = 32, RF_BIN = 64 };
typedef struct { BdV c, ax, u, v, at, n; double R[RF_SEC], tone, w[HU_NB]; int bare, full; } RfCuff;      /* w: os pesos medios da barra */
static int rf_sector(const RfCuff *q, BdV p, double *r) { const BdV d = bv_sub(p, q->c); const double x = bv_dot(d, q->u), y = bv_dot(d, q->v); if (r) *r = hypot(x, y); int k = (int)floor((atan2(y, x) / (2 * BD_PI) + .5) * RF_SEC); return k < 0 ? 0 : k >= RF_SEC ? RF_SEC - 1 : k; }
static double rf_beyond(const RfCuff *q, BdV p) { return bv_dot(bv_sub(p, q->at), q->n); }
static uint8_t *rf_colors(const RfMesh *M, const char *tmp) {      /* a cor da textura em cada ponto (r g b e se ha) */
    uint8_t *o = BD_NEW(uint8_t, 4 * (size_t)M->nv);
    for (int q = 0; q < M->np; q++) { const int f = M->part[q].first; const BdJ *at = bj_get(M->part[q].prim, "attributes"); RgbaImg im; int nu = 0; if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &im)) continue; double *uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu);
        for (int v = 0; v < nu && v < M->part[q].count; v++) { const int x = (int)(bd_clamp(uv[2 * v], 0, .9999) * im.w), y = (int)(bd_clamp(uv[2 * v + 1], 0, .9999) * im.h); memcpy(o + 4 * (size_t)(f + v), im.rgba + 4 * ((size_t)y * im.w + x), 3); o[4 * (size_t)(f + v) + 3] = 1; }
        bd_free(uv); free(im.rgba); }
    return o;
}
static double rf_luma(const uint8_t *c) { return .3 * c[0] + .6 * c[1] + .1 * c[2]; }
static int rf_num_cmp(const void *x, const void *y) { const double a = *(const double *)x, b = *(const double *)y; return a < b ? -1 : a > b; }
/* arm: os triangulos do braco e da mao; d: do cotovelo ao punho */
static RfCuff rf_cuff(const RfMesh *M, const uint8_t *col, const char *arm, BdV wrist, BdV d, double H) {
    RfCuff q; memset(&q, 0, sizeof q); q.c = wrist; q.ax = d; double tone = 0, ta = 0; BdV mid[2] = {bv(0, 0, 0), bv(0, 0, 0)}; double ma[2] = {0, 0};
    for (int t = 0; t < M->nt; t++) { if (!arm[t]) continue; const int *v = M->tri + 3 * t; const BdV c = bv_mul(bv_add(bv_add(M->p[v[0]], M->p[v[1]]), M->p[v[2]]), 1. / 3); const double a = bv_len(bv_cross(bv_sub(M->p[v[1]], M->p[v[0]]), bv_sub(M->p[v[2]], M->p[v[0]]))), x = bv_dot(bv_sub(c, wrist), d) / H;
        if (x > .03 && rf_skin(col + 4 * (size_t)v[0])) { tone += a * rf_luma(col + 4 * (size_t)v[0]); ta += a; } const int k = x > -.09 && x < -.05 ? 0 : x > -.04 && x < 0 ? 1 : -1; if (k >= 0) { mid[k] = bv_add(mid[k], bv_mul(c, a)); ma[k] += a; } }
    tone = q.tone = ta > 0 ? tone / ta : 0; for (int k = 0; k < 2; k++) if (ma[k] > 0) mid[k] = bv_mul(mid[k], 1 / ma[k]);
    if (ma[1] > 0) { if (ma[0] > 0) { const BdV e = bv_norm(bv_sub(mid[1], mid[0])); if (bv_dot(e, d) > .9) q.ax = e; } q.c = bv_mad(mid[1], q.ax, bv_dot(bv_sub(wrist, mid[1]), q.ax)); }
    q.u = bv_perp(q.ax); q.v = bv_cross(q.ax, q.u);
    /* o que se ve de fora, por setor e distancia ao longo do braco: pano ou pele */
    const double lo = -.08 * H, bin = .0025 * H; double (*far_)[RF_BIN] = (double (*)[RF_BIN])BD_NEW(double, RF_SEC * RF_BIN); char (*is)[RF_BIN] = (char (*)[RF_BIN])BD_NEW(char, RF_SEC * RF_BIN);      /* 1 pele, 2 pano */
    for (int t = 0; t < M->nt; t++) { if (!arm[t]) continue; const int *v = M->tri + 3 * t; const BdV *p[3] = {M->p + v[0], M->p + v[1], M->p + v[2]}; int sk = 0; for (int e = 0; e < 3; e++) { const uint8_t *c = col + 4 * (size_t)v[e]; sk += rf_skin(c) && rf_luma(c) > .62 * tone; }
        const int n = (int)bd_clamp(ceil(fmax(bv_dist(*p[0], *p[1]), fmax(bv_dist(*p[1], *p[2]), bv_dist(*p[2], *p[0]))) / (.7 * bin)), 1, 16);
        for (int i = 0; i <= n; i++) for (int j = 0; j <= n - i; j++) { const double a = (double)i / n, b = (double)j / n; const BdV x = bv_add(bv_add(bv_mul(*p[0], 1 - a - b), bv_mul(*p[1], a)), bv_mul(*p[2], b)); double r; const int s = rf_sector(&q, x, &r), k = (int)floor((bv_dot(bv_sub(x, q.c), q.ax) - lo) / bin); if (k < 0 || k >= RF_BIN || r <= far_[s][k]) continue; far_[s][k] = r; is[s][k] = sk >= 2 ? 1 : 2; } }
    double X[RF_SEC][3]; int n = 0;
    for (int s = 0; s < RF_SEC; s++) { int skin = 0, cloth = 0; for (int k = 0; k < RF_BIN; k++) cloth += is[s][k] == 2; int best = cloth, at = 0, before = 0, got = 0; for (int k = 0; k < RF_BIN; k++) { if (is[s][k] == 1) skin++; else if (is[s][k] == 2) { cloth--; before++; } if (skin + cloth < best) { best = skin + cloth; at = k + 1; got = before; } }
        if (got < 5) continue; const double a = (s + .5) / RF_SEC * 2 * BD_PI - BD_PI, r = far_[s][at - 1]; X[n][0] = r * cos(a); X[n][1] = r * sin(a); X[n++][2] = lo + at * bin; }
    double a = -.004 * H, b = 0, c = 0; q.bare = n < RF_SEC / 2;
    if (!q.bare) { double z[RF_SEC]; for (int i = 0; i < n; i++) z[i] = X[i][2]; qsort(z, (size_t)n, sizeof *z, rf_num_cmp); a = z[n / 2];
        for (int it = 0; it < 12; it++) { double A[3][4] = {{0}}; for (int i = 0; i < n; i++) { const double e = (X[i][2] - a - b * X[i][0] - c * X[i][1]) / (.006 * H), w = 1 / (1 + e * e), f[4] = {1, X[i][0], X[i][1], X[i][2]}; for (int r = 0; r < 3; r++) for (int k = 0; k < 4; k++) A[r][k] += w * f[r] * f[k]; } A[1][1] += 1e-5 * H * H * n; A[2][2] += 1e-5 * H * H * n;
            for (int r = 0; r < 3; r++) { for (int k = 3; k >= r; k--) A[r][k] /= A[r][r]; for (int o = 0; o < 3; o++) if (o != r) for (int k = 3; k >= r; k--) A[o][k] -= A[o][r] * A[r][k]; } a = A[0][3]; b = A[1][3]; c = A[2][3]; const double g = hypot(b, c); if (g > .7) { b *= .7 / g; c *= .7 / g; } }
        for (int i = 0; i < n; i++) z[i] = X[i][2] - a - b * X[i][0] - c * X[i][1]; qsort(z, (size_t)n, sizeof *z, rf_num_cmp); a += fmax(z[n / 12], -.018 * H) - .003 * H; a = bd_clamp(a, -.06 * H, .04 * H); }
    q.at = bv_mad(q.c, q.ax, a); q.n = bv_norm(bv_mad(bv_mad(q.ax, q.u, -b), q.v, -c)); bd_free(far_); bd_free(is); return q;
}
/* um ponto do corte: entre os pontos a e b da peca, a f do caminho */
typedef struct { int a, b; double f; } RfCut;
typedef struct { BdV p, n; RfCut c; } RfRim;      /* os do corte; a barra vai numa lista a parte, com cor lisa: a textura da peca nao tem desenho para ela */
/* corta a peca no plano: gone recebe o que sai; os triangulos no meio do plano voltam cortados, com a barra da manga virada para dentro, numa parte nova */
static void rf_trim(RfMesh *M, RfCuff *q, const uint8_t *col, const char *arm, char *gone, const int *weld, const float *acc, int nb, double H) {
    double out[RF_SEC]; memset(out, 0, sizeof out); BdGlb *g = M->g;
    for (int t = 0; t < M->nt; t++) if (arm[t]) for (int e = 0; e < 3; e++) { const BdV p = M->p[M->tri[3 * t + e]], r = M->p[M->tri[3 * t + (e + 1) % 3]]; const double s = rf_beyond(q, p), z = rf_beyond(q, r); if ((s > 0) == (z > 0)) continue; double d; const int k = rf_sector(q, bv_lerp(p, r, s / (s - z)), &d); out[k] = fmax(out[k], d); for (int i = 0; i < nb; i++) q->w[i] += acc[(size_t)weld[M->tri[3 * t + e]] * nb + i]; }
    { double sum = 0; for (int i = 0; i < nb; i++) sum += q->w[i]; for (int i = 0; i < nb; i++) q->w[i] /= fmax(sum, 1e-12); }
    for (int k = 0; k < RF_SEC; k++) q->full += out[k] > 0; for (int it = 0; it < RF_SEC; it++) for (int k = 0; k < RF_SEC; k++) if (!(out[k] > 0)) out[k] = fmax(out[(k + 1) % RF_SEC], out[(k + RF_SEC - 1) % RF_SEC]); for (int k = 0; k < RF_SEC; k++) q->R[k] = (out[(k + RF_SEC - 1) % RF_SEC] + 2 * out[k] + out[(k + 1) % RF_SEC]) / 4;
    for (int pt = 0; pt < M->np; pt++) { const int f = M->part[pt].first, n = M->part[pt].count; RfRim *o = NULL, *lip = NULL; int no = 0, co = 0, nl = 0, cl = 0; double tint[4] = {0, 0, 0, 0};
        #define RF_ADD(o, no, co, P, N, C) do { if (no == co) { co = co ? 2 * co : 600; o = bd_realloc(o, sizeof *o * (size_t)co); } o[no++] = (RfRim){P, N, C}; } while (0)
        for (int t = 0; t < M->nt; t++) { const int *v = M->tri + 3 * t; if (!arm[t] || gone[t] || v[0] < f || v[0] >= f + n) continue; double s[3]; int over = 0; BdV mid = bv(0, 0, 0); for (int e = 0; e < 3; e++) { s[e] = rf_beyond(q, M->p[v[e]]); over += s[e] > 0; mid = bv_mad(mid, M->p[v[e]], 1. / 3); }
            if (!q->bare) { double r; const int k = rf_sector(q, mid, &r); const double b = rf_beyond(q, mid); int sk = 0; for (int e = 0; e < 3; e++) { const uint8_t *c = col + 4 * (size_t)v[e]; sk += rf_skin(c) && rf_luma(c) > .62 * q->tone; } if (b > -.05 * H && r < (sk >= 2 ? .85 : .45) * q->R[k]) { gone[t] = 1; continue; } }      /* toco da mao antiga dentro da manga */
            if (!over) continue; gone[t] = 1; if (over == 3) continue; RfCut c[4], cut[2]; int m = 0, nc = 0;
            for (int e = 0; e < 3; e++) { const int w = (e + 1) % 3; if (s[e] <= 0) c[m++] = (RfCut){v[e], v[e], 0}; if ((s[e] > 0) != (s[w] > 0)) { c[m] = (RfCut){v[e], v[w], s[e] / (s[e] - s[w])}; cut[nc++] = c[m++]; } }
            #define RF_AT(C) bv_lerp(M->p[(C).a], M->p[(C).b], (C).f)
            #define RF_NR(C) bv_norm(bv_lerp(M->n[(C).a], M->n[(C).b], (C).f))
            for (int k = 2; k < m; k++) { const int id[3] = {0, k - 1, k}; for (int e = 0; e < 3; e++) RF_ADD(o, no, co, RF_AT(c[id[e]]), RF_NR(c[id[e]]), c[id[e]]); }
            if (q->bare || nc < 2) continue; BdV P[2][3], in[2]; for (int e = 0; e < 2; e++) { P[e][0] = RF_AT(cut[e]); BdV r = bv_sub(q->at, P[e][0]); r = bv_norm(bv_mad(r, q->n, -bv_dot(r, q->n))); in[e] = r; P[e][1] = bv_mad(P[e][0], r, .0026 * H); P[e][2] = bv_mad(P[e][1], q->n, -.014 * H); }      /* a espessura da barra e a volta por dentro */
            for (int e = 0; e < 2; e++) { const uint8_t *x = col + 4 * (size_t)cut[e].a; if (rf_skin(x) && rf_luma(x) > .62 * q->tone) continue; for (int k = 0; k < 3; k++) tint[k] += pow(x[k] / 255., 2.2); tint[3]++; }
            for (int k = 0; k < 2; k++) { const BdV n0 = k ? in[0] : q->n, n1 = k ? in[1] : q->n; const int flip = bv_dot(bv_cross(bv_sub(P[1][k], P[0][k]), bv_sub(P[1][k + 1], P[0][k])), n0) < 0;      /* a face olha para o lado da normal */
                const RfRim w[4] = {{P[0][k], n0, cut[0]}, {P[1][k], n1, cut[1]}, {P[1][k + 1], n1, cut[1]}, {P[0][k + 1], n0, cut[0]}}; static const int I[2][6] = {{0, 1, 2, 0, 2, 3}, {0, 2, 1, 0, 3, 2}}; for (int e = 0; e < 6; e++) { const RfRim *x = &w[I[flip][e]]; RF_ADD(lip, nl, cl, x->p, x->n, x->c); } } }
        #undef RF_ADD
        #undef RF_AT
        #undef RF_NR
        int mat = bj_i(M->part[pt].prim, "material", -1); for (int pass = 0; pass < 2; pass++, o = lip, no = nl) { if (!no) { bd_free(o); continue; } const BdJ *at = bj_get(M->part[pt].prim, "attributes"); int nu = 0, ng = 0; double *uv = !pass && bj_get(at, "TEXCOORD_0") ? bd_acc_read(g, bj_i(at, "TEXCOORD_0", -1), 2, &nu) : NULL, *tg = !pass && bj_get(at, "TANGENT") ? bd_acc_read(g, bj_i(at, "TANGENT", -1), 4, &ng) : NULL;
        double *P = BD_NEW(double, 3 * no), *N = BD_NEW(double, 3 * no), *U = BD_NEW(double, 2 * no), *T = BD_NEW(double, 4 * no), *jd = BD_NEW(double, 4 * no), *wd = BD_NEW(double, 4 * no), *ix = BD_NEW(double, no);
        for (int i = 0; i < no; i++) { const RfRim *r = o + i; const int a = r->c.a, b = r->c.b; const double x = r->c.f; ix[i] = i; P[3 * i] = r->p.x; P[3 * i + 1] = r->p.y; P[3 * i + 2] = r->p.z; N[3 * i] = r->n.x; N[3 * i + 1] = r->n.y; N[3 * i + 2] = r->n.z;
            if (uv) for (int e = 0; e < 2; e++) U[2 * i + e] = uv[2 * (a - f) + e] * (1 - x) + uv[2 * (b - f) + e] * x; if (tg) { for (int e = 0; e < 4; e++) T[4 * i + e] = tg[4 * (a - f) + e]; const double l = bd_clamp(T[4 * i] * r->n.x + T[4 * i + 1] * r->n.y + T[4 * i + 2] * r->n.z, -1, 1); BdV k = bv_mad(bv(T[4 * i], T[4 * i + 1], T[4 * i + 2]), r->n, -l); k = bv_len(k) > .05 ? bv_norm(k) : bv_perp(r->n); T[4 * i] = k.x; T[4 * i + 1] = k.y; T[4 * i + 2] = k.z; }
            double w[HU_NB]; for (int e = 0; e < nb; e++) w[e] = acc[(size_t)weld[a] * nb + e] * (1 - x) + acc[(size_t)weld[b] * nb + e] * x; int j4[4]; double w4[4]; hu_four(w, nb, j4, w4); for (int e = 0; e < 4; e++) { jd[4 * i + e] = j4[e]; wd[4 * i + e] = w4[e]; } }
        BdJ *pr = bj_new(BJ_OBJ), *a = bj_new(BJ_OBJ); bj_set(a, "POSITION", bj_num(bd_acc_add(g, P, no, "VEC3", 5126, 34962, 1))); bj_set(a, "NORMAL", bj_num(bd_acc_add(g, N, no, "VEC3", 5126, 34962, 0))); if (uv) bj_set(a, "TEXCOORD_0", bj_num(bd_acc_add(g, U, no, "VEC2", 5126, 34962, 0))); if (tg) bj_set(a, "TANGENT", bj_num(bd_acc_add(g, T, no, "VEC4", 5126, 34962, 0)));
        bj_set(a, "JOINTS_0", bj_num(bd_acc_add(g, jd, no, "VEC4", 5123, 34962, 0))); bj_set(a, "WEIGHTS_0", bj_num(bd_acc_add(g, wd, no, "VEC4", 5126, 34962, 0))); bj_set(pr, "attributes", a); bj_set(pr, "indices", bj_num(bd_acc_add(g, ix, no, "SCALAR", 5125, 34963, 0))); if (pass) { BdJ *mt = bj_new(BJ_OBJ), *pb = bj_new(BJ_OBJ), *mats = bj_need(g->root, "materials", BJ_ARR); double lin[4] = {.03, .02, .015, 1}; for (int k = 0; k < 3 && tint[3] > 0; k++) lin[k] = .6 * tint[k] / tint[3]; bj_set(mt, "name", bj_str("cuff_edge")); bj_set(mt, "doubleSided", bj_bool(1)); bj_set(pb, "baseColorFactor", bj_darr(lin, 4)); bj_set(pb, "metallicFactor", bj_num(0)); bj_set(pb, "roughnessFactor", bj_num(.8)); bj_set(mt, "pbrMetallicRoughness", pb); bj_push(mats, mt); mat = mats->nv - 1; }
        if (mat >= 0) bj_set(pr, "material", bj_num(mat)); bj_push(bj_get(M->part[pt].mesh, "primitives"), pr);
        bd_free(P); bd_free(N); bd_free(U); bd_free(T); bd_free(jd); bd_free(wd); bd_free(ix); bd_free(uv); bd_free(tg); bd_free(o); } }
}
/* o punho do doador no corte: dentro da manga, mais fino que ela; no braco nu, da mesma grossura da peca */
static BdV rf_wrist_fit(const RfCuff *q, BdV p, double H) {
    const double s = rf_beyond(q, p); if (q->full < RF_SEC / 2 || s > .04 * H) return p; double r; const int k = rf_sector(q, p, &r); if (r < 1e-9) return p;
    const BdV d = bv_sub(p, q->c), on = bv_mad(q->c, q->ax, bv_dot(d, q->ax)); const double a = (atan2(bv_dot(d, q->v), bv_dot(d, q->u)) / (2 * BD_PI) + .5) * RF_SEC - k - .5; const double R = q->R[k] + fabs(a) * (q->R[(k + (a < 0 ? RF_SEC - 1 : 1)) % RF_SEC] - q->R[k]); double to;
    if (q->bare) to = r + (.985 * R - r) * bd_smooth(.035 * H, 0, s); else { const double lim = fmax(.3 * R, .8 * R - .0045 * H) + fmax(0, s) * 1.2;      /* R e a face de fora: a parede da manga e a folga do braco ficam de fora */ to = fmin(r, lim); } return bv_lerp(on, p, to / r);
}
/* tira os triangulos de mao da peca e poe as maos do doador na parte 0; devolve quantas maos trocou. NA: os ossos da mao andam com ela */
static int rf_hands(RfMesh *M, const char *tmp, const int *weld, const float *acc, const HuBone *B, int nb, const HbObj *base, const BdV *dp, const int *J, const double *W, int nd, BdV *NA, double H) {
    int done = 0; double rgb[2][3]; char swap[2] = {0, 0}; RfCuff cuff[2]; memset(cuff, 0, sizeof cuff); uint8_t *col = rf_colors(M, tmp); char *gone = BD_NEW(char, M->nt);
    for (int s = 0; s < 2; s++) { const int ha = rf_bone(B, nb, "hand", s); if (ha < 0) continue;
        char *under = BD_NEW(char, nb); for (int i = 0; i < nb; i++) under[i] = rf_under(B, i, ha);
        /* a mao nova (pontos do doador) e para onde ela aponta: o que sobra da antiga ali sai pela posicao e cor, ligado a que osso for */
        BdV *hv = BD_NEW(BdV, nd), mid = bv(0, 0, 0); int nhv = 0; for (int v = 0; v < nd; v++) { double w = 0; for (int e = 0; e < BD_K; e++) if (W[v * BD_K + e] > 0 && under[J[v * BD_K + e]]) w += W[v * BD_K + e]; if (w > .2) { hv[nhv++] = dp[v]; mid = bv_add(mid, dp[v]); } }
        const BdV d0 = bv_norm(bv_sub(nhv ? bv_mul(mid, 1.0 / nhv) : NA[ha], NA[ha]));
        double sum[3] = {0, 0, 0}; int total = 0, skin = 0; char *arm = BD_NEW(char, M->nt); const int fa = rf_bone(B, nb, "forearm", s); for (int i = 0; i < nb; i++) if (rf_under(B, i, fa)) under[i] |= 2;
        for (int q = 0; q < M->np; q++) { const int f = M->part[q].first, n = M->part[q].count; const BdJ *at = bj_get(M->part[q].prim, "attributes"); RgbaImg im; int nu = 0; if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &im)) continue; double *uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu);
            for (int t = 0; t < M->nt; t++) { if (M->tri[3 * t] < f || M->tri[3 * t] >= f + n) continue; int in = 1, fore = 1, sk = 0; double far_ = 0; BdV c3 = bv(0, 0, 0);
                for (int e = 0; e < 3; e++) { const int v = M->tri[3 * t + e]; double w = 0; double wf = 0; for (int i = 0; i < nb; i++) { const double a = acc[(size_t)weld[v] * nb + i]; if (under[i] & 1) w += a; if (under[i]) wf += a; } if (w <= .5) in = 0; if (wf <= .5) fore = 0; c3 = bv_add(c3, bv_mul(M->p[v], 1.0 / 3)); }
                const double along = bv_dot(bv_sub(c3, NA[ha]), d0); far_ = bv_dist(c3, NA[ha]);
                if (far_ > .17 * H) continue; arm[t] = (char)fore; int near = 0; if (along > -.035 * H) for (int k = 0; k < nhv && !near; k++) near = bv_dist(hv[k], c3) < .035 * H;
                if (!in && !near) continue; int here = 0; for (int e = 0; e < 3; e++) { const int v = M->tri[3 * t + e] - f; const int x = (int)(bd_clamp(uv[2 * v], 0, .9999) * im.w), y = (int)(bd_clamp(uv[2 * v + 1], 0, .9999) * im.h); const uint8_t *c = im.rgba + 4 * ((size_t)y * im.w + x); if (rf_skin(c)) { sk++; here++; if (in) for (int k = 0; k < 3; k++) sum[k] += c[k]; } if (in) total++; }
                if (near && (here >= 2 || along > .045 * H)) arm[t] = 1; if (in) skin += sk; }
            bd_free(uv); free(im.rgba); }
        if (total > 60 && skin > total / 3) { swap[s] = 1; done++; for (int k = 0; k < 3; k++) rgb[s][k] = sum[k] / skin / 255; cuff[s] = rf_cuff(M, col, arm, NA[ha], bv_norm(bv_sub(NA[ha], NA[fa])), H); rf_trim(M, &cuff[s], col, arm, gone, weld, acc, nb, H); }
        bd_free(under); bd_free(arm); bd_free(hv); }
    bd_free(col); if (!done) { bd_free(gone); return 0; }
    { const int head_ = rf_bone(B, nb, "head", -1); double tone[3]; if (head_ >= 0 && rf_face_tone(M, tmp, NA[head_], H, tone)) for (int s = 0; s < 2; s++) memcpy(rgb[s], tone, sizeof tone); }      /* a cor das maos e a do rosto */
    /* a peca sem as maos antigas: indices novos, mesmos pontos */
    BdGlb *g = M->g;
    for (int q = 0; q < M->np; q++) { const int f = M->part[q].first, n = M->part[q].count; double *ix = BD_NEW(double, 3 * M->nt); int ni = 0; for (int t = 0; t < M->nt; t++) if (!gone[t] && M->tri[3 * t] >= f && M->tri[3 * t] < f + n) for (int e = 0; e < 3; e++) ix[ni++] = M->tri[3 * t + e] - f; if (ni) bj_set(M->part[q].prim, "indices", bj_num(bd_acc_add(g, ix, ni, "SCALAR", 5125, 34963, 0))); bd_free(ix); }
    /* as maos do doador */
    for (int s = 0; s < 2; s++) { if (!swap[s]) continue; const int ha = rf_bone(B, nb, "hand", s); const RfCuff *cf = &cuff[s]; int *to = BD_NEW(int, nd); BdV move = bv(0, 0, 0);
        if (cf->full >= RF_SEC / 2) {      /* a mao entra no meio da manga: o punho estimado pode estar fora dela */
            BdV hole = bv(0, 0, 0), sec = hole; int m = 0; for (int k = 0; k < RF_SEC; k++) { const double a = (k + .5) / RF_SEC * 2 * BD_PI - BD_PI; hole = bv_add(hole, bv_mad(bv_mul(cf->u, cf->R[k] * cos(a) / RF_SEC), cf->v, cf->R[k] * sin(a) / RF_SEC)); }
            for (int v = 0; v < nd; v++) if (bv_dist(dp[v], NA[ha]) < .07 * H && fabs(rf_beyond(cf, dp[v])) < .012 * H) { sec = bv_add(sec, bv_sub(dp[v], cf->c)); m++; }
            if (m > 5) { sec = bv_mul(sec, 1.0 / m); BdV d = bv_sub(hole, sec); d = bv_mad(d, cf->ax, -bv_dot(d, cf->ax)); const double l = bv_len(d); if (l > 1e-9) move = bv_mul(d, bd_clamp(l, 0, .04 * H) / l); } }
        for (int i = 0; i < nb; i++) if (rf_under(B, i, ha)) NA[i] = bv_add(NA[i], move);
        for (int v = 0; v < nd; v++) { double w = 0; for (int e = 0; e < BD_K; e++) if (W[v * BD_K + e] > 0 && rf_under(B, J[v * BD_K + e], ha)) w += W[v * BD_K + e]; to[v] = w > .2 ? -2 : -1;
            if (to[v] == -1) { const int fa = rf_bone(B, nb, "forearm", s); double wf = 0; for (int e = 0; e < BD_K; e++) if (W[v * BD_K + e] > 0 && rf_under(B, J[v * BD_K + e], fa)) wf += W[v * BD_K + e]; if (wf > .6 && bv_dist(dp[v], NA[ha]) < .11 * H) to[v] = -2; }
            if (cf->full >= RF_SEC / 2 && rf_beyond(cf, bv_add(dp[v], move)) < (cf->bare ? -.012 : -.035) * H) to[v] = -1; }
        double *ix = BD_NEW(double, 6 * base->nf); int ni = 0, nv = 0;
        for (int f = 0; f < base->nf; f++) { const int *c = base->f + 4 * f; int in = 1, m = c[3] < 0 ? 3 : 4; for (int e = 0; e < m; e++) in &= c[e] >= 0 && c[e] < nd && to[c[e]] != -1; if (!in) continue; for (int e = 0; e < m; e++) if (to[c[e]] == -2) to[c[e]] = nv++;
            for (int k = 2; k < m; k++) { ix[ni++] = to[c[0]]; ix[ni++] = to[c[k - 1]]; ix[ni++] = to[c[k]]; } }
        if (ni) { double *P = BD_NEW(double, 3 * nv), *N = BD_NEW(double, 3 * nv), *jd = BD_NEW(double, 4 * nv), *wd = BD_NEW(double, 4 * nv); BdV *q3 = BD_NEW(BdV, nv), *nn = BD_NEW(BdV, nv);
            for (int v = 0; v < nd; v++) { const int k = to[v]; if (k < 0) continue; q3[k] = rf_wrist_fit(cf, bv_add(dp[v], move), H);
                double a[HU_NB]; memset(a, 0, sizeof a); for (int e = 0; e < BD_K; e++) if (W[v * BD_K + e] > 0) a[J[v * BD_K + e]] += W[v * BD_K + e]; if (!cf->bare && cf->full >= RF_SEC / 2) { const double f = bd_smooth(.004 * H, .028 * H, rf_beyond(cf, bv_add(dp[v], move))); for (int i = 0; i < nb; i++) a[i] = f * a[i] + (1 - f) * cf->w[i]; }      /* dentro da manga a pele anda com ela: a mao so dobra para fora da barra */ int j4[4]; double w4[4]; hu_four(a, nb, j4, w4); for (int e = 0; e < 4; e++) { jd[4 * k + e] = j4[e]; wd[4 * k + e] = w4[e]; } }
            for (int i = 0; i < ni; i += 3) { const int a = (int)ix[i], b = (int)ix[i + 1], c = (int)ix[i + 2]; const BdV x = bv_sub(q3[b], q3[a]), y = bv_sub(q3[c], q3[a]), z = bv(x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x); nn[a] = bv_add(nn[a], z); nn[b] = bv_add(nn[b], z); nn[c] = bv_add(nn[c], z); }
            for (int k = 0; k < nv; k++) { const BdV z = bv_norm(nn[k]); P[3 * k] = q3[k].x; P[3 * k + 1] = q3[k].y; P[3 * k + 2] = q3[k].z; N[3 * k] = z.x; N[3 * k + 1] = z.y; N[3 * k + 2] = z.z; }
            BdJ *mt = bj_new(BJ_OBJ), *pb = bj_new(BJ_OBJ); double lin[4] = {pow(rgb[s][0], 2.2), pow(rgb[s][1], 2.2), pow(rgb[s][2], 2.2), 1}; bj_set(mt, "name", bj_str("hand_skin")); bj_set(mt, "doubleSided", bj_bool(1)); bj_set(pb, "baseColorFactor", bj_darr(lin, 4)); bj_set(pb, "metallicFactor", bj_num(0)); bj_set(pb, "roughnessFactor", bj_num(.62)); bj_set(mt, "pbrMetallicRoughness", pb); BdJ *mats = bj_need(g->root, "materials", BJ_ARR); bj_push(mats, mt);
            BdJ *pr = bj_new(BJ_OBJ), *a = bj_new(BJ_OBJ); bj_set(a, "POSITION", bj_num(bd_acc_add(g, P, nv, "VEC3", 5126, 34962, 1))); bj_set(a, "NORMAL", bj_num(bd_acc_add(g, N, nv, "VEC3", 5126, 34962, 0))); bj_set(a, "JOINTS_0", bj_num(bd_acc_add(g, jd, nv, "VEC4", 5123, 34962, 0))); bj_set(a, "WEIGHTS_0", bj_num(bd_acc_add(g, wd, nv, "VEC4", 5126, 34962, 0))); bj_set(pr, "attributes", a); bj_set(pr, "indices", bj_num(bd_acc_add(g, ix, ni, "SCALAR", 5125, 34963, 0))); bj_set(pr, "material", bj_num(mats->nv - 1)); bj_push(bj_get(M->part[0].mesh, "primitives"), pr);
            bd_free(P); bd_free(N); bd_free(jd); bd_free(wd); bd_free(q3); bd_free(nn); }
        bd_free(ix); bd_free(to); }
    bd_free(gone); return done;
}
#include "body/rig_bust.c"      /* o busto por dentro da roupa */
#include "body/rig_paint.c"      /* conserto da cor na textura */
#include "body/rig_arm.c"      /* manga e tronco perto da axila */
static int rf_rig(const char *in, const char *out, int woman, char *note, size_t cap) {
    char err[400]; if (!hb_need(err, sizeof err)) bd_fail("connect to the internet once: the body files are downloaded", "%s", err);
    /* a peca */
    RfMesh *M = BD_NEW(RfMesh, 1); M->g = bd_glb_load(in);
    { const BdJ *sc = bj_at(bj_get(M->g->root, "scenes"), bj_i(M->g->root, "scene", 0)), *ns = bj_get(sc, "nodes"); const RfM I = rf_id(); for (int i = 0; ns && i < ns->nv; i++) rf_walk(M, (int)ns->v[i]->n, &I); }
    if (!M->nt) bd_fail("give a .glb with a mesh", "the piece has no triangles");
    /* o corpo doador */
    HwAsk *q = xalloc(1, sizeof *q); hw_put(q, "sex", woman ? "female" : "male", 2); hw_put(q, "age", "30", 2); hw_put(q, "build", "athletic", 2); hw_put(q, "muscle", "average", 2); hw_fill(q, 7); HuMan *h = BD_NEW(HuMan, 1); hu_make(h, q, 7); HuBone *B = BD_NEW(HuBone, HU_NB); int nb = hu_rig(h, B); int *J; double *W; hu_weights(h, B, nb, &J, &W);
    const int nd = 13380 < h->base->n ? 13380 : h->base->n; const RfBody D = rf_measure(h->p, nd), T = rf_measure(M->p, M->nv); const double k = T.H / D.H;
    #define RF_Y(y) ((y) < D.crotch ? T.floor + ((y) - D.floor) * (T.crotch - T.floor) / (D.crotch - D.floor) : T.crotch + ((y) - D.crotch) * (T.top - T.crotch) / (D.top - D.crotch))
    #define RF_BODY(P) bv(T.cx + ((P).x - D.cx) * k, RF_Y((P).y), T.cz + ((P).z - D.cz) * k)
    BdV *NA = BD_NEW(BdV, HU_NB), *NB = BD_NEW(BdV, HU_NB); for (int i = 0; i < nb; i++) { NA[i] = RF_BODY(B[i].a); NB[i] = RF_BODY(B[i].b); }
    RfBoneMap *mp = BD_NEW(RfBoneMap, HU_NB); char *done = BD_NEW(char, nb);
    for (int s = 0; s < 2; s++) { const int side = s ? -1 : 1;
        const int ua = rf_bone(B, nb, "upper_arm", s), fa = rf_bone(B, nb, "forearm", s), ha = rf_bone(B, nb, "hand", s), th = rf_bone(B, nb, "thigh", s), sh = rf_bone(B, nb, "shin", s), ft = rf_bone(B, nb, "foot", s), cl = rf_bone(B, nb, "clavicle", s);
        if (ua < 0 || fa < 0 || ha < 0 || th < 0 || sh < 0 || ft < 0) bd_fail("report this", "the donor skeleton lacks a bone");
        /* braco: do ombro ate a mao achada */
        const double wide = bd_clamp(1 + .5 * (fabs(T.hand[s].x - T.cx) / (fabs(D.hand[s].x - D.cx) * k + 1e-9) - 1), .85, 1.2); BdV S = NA[ua]; S.x = T.cx + (S.x - T.cx) * wide;
        const double ld = bv_dist(B[ua].a, D.hand[s]), fw = bv_dist(B[ua].a, B[ha].a) / ld, fe = bv_dist(B[ua].a, B[fa].a) / bv_dist(B[ua].a, B[ha].a); BdV Wr = bv_lerp(S, T.hand[s], fw); BdV E = bv_lerp(S, Wr, fe);
        { const BdV d = bv_norm(bv_sub(Wr, S)); BdV sum = bv(0, 0, 0); int c = 0; for (int i = 0; i < M->nv; i++) { const BdV r = bv_sub(M->p[i], E); const double a = bv_dot(r, d); if (fabs(a) < .012 * T.H && bv_len(bv_mad(r, d, -a)) < .075 * T.H) { sum = bv_add(sum, M->p[i]); c++; } } if (c > 8) E = bv_lerp(E, bv_mul(sum, 1.0 / c), .8); }
        { const BdV d = bv_norm(bv_sub(Wr, E)), a1 = bv_perp(d), a2 = bv_cross(d, a1), w0 = Wr;      /* o punho no meio da manga, e nao na linha reta ate a mao */
          for (int it = 0; it < 4; it++) { double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (int i = 0; i < M->nv; i++) { const BdV r = bv_sub(M->p[i], Wr); const double x = bv_dot(r, a1), y = bv_dot(r, a2); if (fabs(bv_dot(r, d)) > .01 * T.H || hypot(x, y) > .045 * T.H) continue; x0 = fmin(x0, x); x1 = fmax(x1, x); y0 = fmin(y0, y); y1 = fmax(y1, y); } if (x1 < x0) break;
            BdV m = bv_sub(bv_mad(bv_mad(Wr, a1, (x0 + x1) / 2), a2, (y0 + y1) / 2), w0); const double l = bv_len(m); if (l > .03 * T.H) m = bv_mul(m, .03 * T.H / l); Wr = bv_add(w0, m); } }
        NA[ua] = S; NB[ua] = NA[fa] = E; NB[fa] = NA[ha] = Wr; if (cl >= 0) NB[cl] = S;
        mp[ua] = rf_map(B[ua].a, B[fa].a, S, E, k); mp[fa] = rf_map(B[fa].a, B[ha].a, E, Wr, k); { char *di = BD_NEW(char, nd), *ti = BD_NEW(char, M->nv); for (int v = 0; v < nd; v++) { double w = 0; for (int e = 0; e < BD_K; e++) if (W[v * BD_K + e] > 0 && rf_under(B, J[v * BD_K + e], ha)) w += W[v * BD_K + e]; di[v] = w > .6; }
          const BdV d0 = bv_norm(bv_sub(T.hand[s], Wr)); for (int i = 0; i < M->nv; i++) { const BdV r = bv_sub(M->p[i], Wr); const double a = bv_dot(r, d0); ti[i] = a > .005 * T.H && a < .13 * T.H && bv_len(bv_mad(r, d0, -a)) < .065 * T.H; }
          mp[ha] = rf_hand_map(rf_hand(h->p, di, nd, B[ha].a), rf_hand(M->p, ti, M->nv, Wr), B[ha].a, Wr, k); bd_free(di); bd_free(ti); mp[ha].k = bd_clamp(mp[ha].k, .96 * k, 1.12 * k); } NB[ha] = rf_apply(&mp[ha], B[ha].b); done[ua] = done[fa] = done[ha] = 1;
        /* perna: joelho e tornozelo no meio do que a peca tem naquela altura */
        BdV K = NA[sh], An = NA[ft], c;
        if (rf_slab(M->p, M->nv, K.y, .012 * T.H, T.cx, side, .17 * T.H, &c)) { K.x = c.x; K.z = c.z; }
        if (rf_slab(M->p, M->nv, An.y, .012 * T.H, T.cx, side, .20 * T.H, &c)) { An.x = c.x; An.z = c.z; }
        BdV Hp = NA[th]; const double dk = fabs(B[sh].a.x - D.cx) * k; if (dk > 1e-6) Hp.x = T.cx + (Hp.x - T.cx) * bd_clamp(sqrt(fabs(K.x - T.cx) / dk), .85, 1.2);
        const BdV foot_off = bv_sub(An, NA[ft]); NA[th] = Hp; NB[th] = NA[sh] = K; NB[sh] = NA[ft] = An; NB[ft] = bv_add(NB[ft], foot_off);
        mp[th] = rf_map(B[th].a, B[sh].a, Hp, K, k); mp[sh] = rf_map(B[sh].a, B[ft].a, K, An, k); mp[ft] = rf_map(B[ft].a, B[ft].b, An, NB[ft], k); done[th] = done[sh] = done[ft] = 1;
    }
    /* o resto: dedos seguem a mao (ja alinhada) ou o pe; o tronco segue a altura */
    for (int i = 0; i < nb; i++) if (!done[i]) {
        int a = B[i].parent; while (a >= 0 && strncmp(B[a].name, "hand_", 5) && strncmp(B[a].name, "foot_", 5)) a = B[a].parent;
        if (a >= 0) { mp[i] = mp[a]; NA[i] = rf_apply(&mp[a], B[i].a); NB[i] = rf_apply(&mp[a], B[i].b); } else mp[i] = rf_map(B[i].a, B[i].b, NA[i], NB[i], k);
    }
    /* cabelo comprido da cabeca gerada a parte: uma corrente de ossos de cada lado, presa na cabeca; o studio life grava o balanco em cada movimento */
    enum { RF_HL = 6 }; char *ishair = NULL; int hair0 = -1; double htop[2] = {0, 0}, hend[2] = {0, 0}; BdV hline[2][RF_HL + 1];
    { const int head_ = rf_bone(B, nb, "head", -1), neck = rf_bone(B, nb, "neck_1", -1); char *hv = BD_NEW(char, M->nv); ishair = BD_NEW(char, M->nv); for (int q2 = 0; q2 < M->np; q2++) if (!strcmp(bj_s(bj_get(M->part[q2].prim, "extras"), "piece", ""), "head")) for (int v = M->part[q2].first; v < M->part[q2].first + M->part[q2].count; v++) hv[v] = 1;
      for (int v = 0; v < M->nv; v++) ishair[v] = hv[v];
      double low[2] = {1e9, 1e9}; for (int v = 0; v < M->nv; v++) if (hv[v] && fabs(M->p[v].x - T.cx) > .028 * T.H) { const int sd = M->p[v].x > T.cx; low[sd] = fmin(low[sd], M->p[v].y); }
      if (head_ >= 0 && neck >= 0 && nb + 2 * RF_HL <= HU_NB && low[0] < NA[neck].y - .05 * T.H && low[1] < NA[neck].y - .05 * T.H) { hair0 = nb;
          for (int sd = 0; sd < 2; sd++) { htop[sd] = NA[head_].y; hend[sd] = low[sd]; BdV node[RF_HL + 1];
              for (int e = 0; e <= RF_HL; e++) { const double y = htop[sd] + (hend[sd] - htop[sd]) * e / RF_HL; BdV c3 = bv(0, 0, 0); int c = 0; for (int v = 0; v < M->nv; v++) { const BdV p = M->p[v]; if (hv[v] && (p.x > T.cx) == sd && fabs(p.x - T.cx) > .028 * T.H && fabs(p.y - y) < .025 * T.H) { c3 = bv_add(c3, p); c++; } } node[e] = c ? bv_mul(c3, 1.0 / c) : e ? bv_add(node[e - 1], bv(0, (hend[sd] - htop[sd]) / RF_HL, 0)) : NA[head_]; node[e].y = y; }
              rf_trace(M->p, hv, M->nv, sd, T.cx, low[sd], htop[sd], T.H, RF_HL, node); memcpy(hline[sd], node, sizeof node);
              for (int e = 0; e < RF_HL; e++) { HuBone *o = B + nb; memset(o, 0, sizeof *o); snprintf(o->name, sizeof o->name, "hair_%d_%d", sd, e); snprintf(o->role, sizeof o->role, "cloth"); o->parent = e ? nb - 1 : head_; o->src = -1; o->a = node[e]; o->b = node[e + 1]; o->m = hu_axes(o->a, o->b, 0); NA[nb] = o->a; NB[nb] = o->b; mp[nb].rot = rf_id(); nb++; } } }
      bd_free(hv); }
    BdV *dp = BD_NEW(BdV, nd); for (int v = 0; v < nd; v++) { BdV s = bv(0, 0, 0); double all = 0; for (int e = 0; e < BD_K; e++) { const double w = W[v * BD_K + e]; if (w <= 0) continue; s = bv_add(s, bv_mul(rf_apply(&mp[J[v * BD_K + e]], h->p[v]), w)); all += w; } dp[v] = all > 0 ? bv_mul(s, 1.0 / all) : RF_BODY(h->p[v]); }
    /* pontos da peca no mesmo lugar viram um so, para as costuras da textura nao abrirem */
    int nu = 0; BdV *up = BD_NEW(BdV, M->nv), *un = BD_NEW(BdV, M->nv); int *weld = rf_weld(M->p, M->nv, 1e-5 * T.H, up, &nu); for (int v = 0; v < M->nv; v++) un[weld[v]] = bv_add(un[weld[v]], M->n[v]);
    { const int neck = rf_bone(B, nb, "neck_1", -1); if (neck >= 0 && hair0 >= 0) rf_tear(M, weld, up, un, &nu, hline[0], RF_HL + 1, T.cx, NA[neck].z, T.H); }
    /* cada ponto copia os pesos dos pontos do doador mais perto, do mesmo lado */
    float *acc = BD_NEW(float, (size_t)nu * (size_t)nb);
    { int *side = BD_NEW(int, nd); for (int v = 0; v < nd; v++) { double sw[2] = {0, 0}; for (int e = 0; e < BD_K; e++) { const char *n = B[J[v * BD_K + e]].name; const size_t l = strlen(n); if (l > 2 && n[l - 2] == '_') sw[n[l - 1] == 'R'] += W[v * BD_K + e]; } side[v] = sw[0] > .5 ? 1 : sw[1] > .5 ? -1 : 0; }
      const double cell = .04 * T.H; const unsigned hs = 1u << 16; int *head = BD_NEW(int, hs), *next = BD_NEW(int, nd); for (unsigned i = 0; i < hs; i++) head[i] = -1; for (int v = 0; v < nd; v++) { const unsigned c = rf_cell((int)floor(dp[v].x / cell), (int)floor(dp[v].y / cell), (int)floor(dp[v].z / cell), hs - 1); next[v] = head[c]; head[c] = v; }
      enum { NEAR = 6 };
      for (int u = 0; u < nu; u++) { const BdV p = up[u]; const double px = p.x - T.cx; const int ps = fabs(px) > .03 * T.H ? (px > 0 ? 1 : -1) : 0; const int ix = (int)floor(p.x / cell), iy = (int)floor(p.y / cell), iz = (int)floor(p.z / cell); int id[NEAR]; double d2[NEAR]; int got = 0; const BdV nn = bv_norm(un[u]);
          for (int r = 1; r <= 8 && got < NEAR; r *= 2) { got = 0; for (int x = ix - r; x <= ix + r; x++) for (int y = iy - r; y <= iy + r; y++) for (int z = iz - r; z <= iz + r; z++) for (int v = head[rf_cell(x, y, z, hs - 1)]; v >= 0; v = next[v]) {
                      if (ps && side[v] && side[v] != ps) continue; if ((int)floor(dp[v].x / cell) != x || (int)floor(dp[v].y / cell) != y || (int)floor(dp[v].z / cell) != z) continue; const BdV d = bv_sub(dp[v], p); const double q2 = bv_dot(d, d) * (bv_dot(h->p[v], h->p[v]) > 0 && bv_dot(d, nn) > .02 * T.H ? 2.5 : 1);
                      if (got < NEAR) { id[got] = v; d2[got++] = q2; } else { int w = 0; for (int i = 1; i < NEAR; i++) if (d2[i] > d2[w]) w = i; if (q2 < d2[w]) { id[w] = v; d2[w] = q2; } } } }
          if (!got) { int best = 0; double bd2 = 1e30; for (int v = 0; v < nd; v++) { const BdV d = bv_sub(dp[v], p); const double q2 = bv_dot(d, d); if (q2 < bd2) { bd2 = q2; best = v; } } id[0] = best; d2[0] = bd2; got = 1; }
          for (int i = 0; i < got; i++) { const double w = 1 / (d2[i] + 4e-6 * T.H * T.H); for (int e = 0; e < BD_K; e++) { const double x = W[id[i] * BD_K + e]; if (x > 0) acc[(size_t)u * nb + J[id[i] * BD_K + e]] += (float)(w * x); } } }
      bd_free(head); bd_free(next); bd_free(side); }
    /* acima do pescoco so a cabeca (capacete e rosto ficam inteiros) */
    const int head_b = rf_bone(B, nb, "head", -1);
    for (int u = 0; u < nu; u++) { float *a = acc + (size_t)u * nb; double all = 0; for (int i = 0; i < nb; i++) all += a[i]; if (all > 0) for (int i = 0; i < nb; i++) a[i] /= (float)all; }
    /* suaviza pela superficie */
    char *finger = BD_NEW(char, nu); for (int u = 0; u < nu; u++) { double w = 0; for (int i = 0; i < nb; i++) { int q3 = B[i].parent; while (q3 >= 0 && strncmp(B[q3].name, "hand_", 5)) q3 = B[q3].parent; if (q3 >= 0) w += acc[(size_t)u * nb + i]; } finger[u] = w > .25; }
    { float *sum = BD_NEW(float, (size_t)nu * (size_t)nb); int *deg = BD_NEW(int, nu);
      for (int it = 0; it < 8; it++) { memset(sum, 0, sizeof(float) * (size_t)nu * (size_t)nb); memset(deg, 0, sizeof(int) * (size_t)nu); for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { const int a = weld[M->tri[3 * t + e]], c = weld[M->tri[3 * t + (e + 1) % 3]]; if (a == c) continue; for (int i = 0; i < nb; i++) { sum[(size_t)a * nb + i] += acc[(size_t)c * nb + i]; sum[(size_t)c * nb + i] += acc[(size_t)a * nb + i]; } deg[a]++; deg[c]++; }
          for (int u = 0; u < nu; u++) if (deg[u] && (!finger[u] || !it)) for (int i = 0; i < nb; i++) acc[(size_t)u * nb + i] = .5f * acc[(size_t)u * nb + i] + .5f * sum[(size_t)u * nb + i] / (float)deg[u]; }
      bd_free(sum); bd_free(deg); }
    char tex_[1200]; snprintf(tex_, sizeof tex_, "%s.tex.tmp", out); const int pit = rf_pit(M, tex_, weld, up, nu, acc, B, nb, NA, T.H);
    char *mine = rf_arms(M, weld, up, nu, acc, B, nb, dp, J, W, nd, NA, T.top, T.H);
    /* antebraco e mao so puxam o que esta neles: a mao parada fica junto da saia e da tunica, e sem isto elas iriam junto */
    { char *cut = BD_NEW(char, nu), *limb = BD_NEW(char, nu); int *root = BD_NEW(int, nu), *own = BD_NEW(int, nu), *other = BD_NEW(int, nu); for (int u = 0; u < nu; u++) { const float *a = acc + (size_t)u * nb; root[u] = u;
        for (int s = 0; s < 2; s++) { const int ua = rf_bone(B, nb, "upper_arm", s), fa = rf_bone(B, nb, "forearm", s), ha = rf_bone(B, nb, "hand", s); if (ua < 0 || fa < 0 || ha < 0) continue; double w = 0, wu = 0; for (int i = 0; i < nb; i++) if (a[i] > 0) { if (rf_under(B, i, fa)) w += a[i]; if (rf_under(B, i, ua)) wu += a[i]; } if (wu > .3) limb[u] = 1; if (w <= 0 || mine[u] >> s & 1) continue;
            const BdV tip = bv_mad(NA[ha], bv_norm(bv_sub(T.hand[s], NA[ha])), .12 * T.H), P[3] = {NA[fa], NA[ha], tip}; double best = 1e9, in = 0;
            for (int q3 = 0; q3 < 2; q3++) { const BdV d = bv_sub(P[q3 + 1], P[q3]); const double t = bd_clamp(bv_dot(bv_sub(up[u], P[q3]), d) / fmax(bv_dot(d, d), 1e-9), 0, 1); const BdV c = bv_mad(P[q3], d, t); const double r = bv_dist(up[u], c); if (r < best) { best = r; in = (c.x - up[u].x) * (s ? -1 : 1); } }
            if (best > .055 * T.H || (in > .024 * T.H && best > .03 * T.H)) cut[u] |= 1 << s; } }
      /* manga larga tambem fica longe do osso: um pedaco cercado de braco e braco, e so o que continua na roupa do corpo e solto. Solto no meio da manga ele
       * ficaria parado enquanto o braco anda, em laminas esticadas */
      #define RF_ROOT(x) while (root[x] != x) { root[x] = root[root[x]]; x = root[x]; }
      for (int pass = 0; pass < 2; pass++) for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { int a = weld[M->tri[3 * t + e]], c = weld[M->tri[3 * t + (e + 1) % 3]]; if (a == c) continue; if (!pass) { if (!cut[a] || !cut[c]) continue; RF_ROOT(a) RF_ROOT(c) root[a] = c; continue; }
          if (!cut[a] == !cut[c]) continue; if (!cut[a]) { const int x = a; a = c; c = x; } const int l = limb[c]; RF_ROOT(a) if (l) own[a]++; else other[a]++; }
      const int pv = rf_bone(B, nb, "pelvis", -1), sp = rf_bone(B, nb, "spine_2", -1);
      for (int u = 0; u < nu; u++) { if (!cut[u]) continue; int r = u; RF_ROOT(r) if (own[r] >= other[r] && own[r]) continue; float *a = acc + (size_t)u * nb; for (int s = 0; s < 2; s++) if (cut[u] >> s & 1) { const int fa = rf_bone(B, nb, "forearm", s); for (int i = 0; i < nb; i++) if (rf_under(B, i, fa)) a[i] = 0; }
          double all = 0; for (int i = 0; i < nb; i++) all += a[i]; if (all > .05) { for (int i = 0; i < nb; i++) a[i] /= (float)all; } else { memset(a, 0, sizeof(float) * (size_t)nb); const double t = bd_smooth(NA[pv].y, NA[sp].y, up[u].y); a[pv] = (float)(1 - t); a[sp] += (float)t; } }
      #undef RF_ROOT
      bd_free(cut); bd_free(mine); bd_free(limb); bd_free(root); bd_free(own); bd_free(other); }
    if (head_b >= 0) { const double y0 = NA[head_b].y + .012 * T.H; for (int u = 0; u < nu; u++) { const double t = bd_smooth(y0 - .02 * T.H, y0 + .01 * T.H, up[u].y); if (t <= 0 || fabs(up[u].x - T.cx) > .14 * T.H) continue; float *a = acc + (size_t)u * nb; for (int i = 0; i < nb; i++) a[i] *= (float)(1 - t); a[head_b] += (float)t; } }
    /* a cabeca gerada a parte e um bloco so, com o osso da cabeca (rosto, orelhas e cabelo nao se separam nem borram); so a base do pescoco acompanha o pescoco */
    { const int neck = rf_bone(B, nb, "neck_1", -1);
      if (head_b >= 0 && neck >= 0) for (int q2 = 0; q2 < M->np; q2++) { if (strcmp(bj_s(bj_get(M->part[q2].prim, "extras"), "piece", ""), "head")) continue;
          for (int v = M->part[q2].first; v < M->part[q2].first + M->part[q2].count; v++) { const BdV p = M->p[v]; const double w = hypot(p.x - T.cx, p.z - NA[neck].z) < .04 * T.H ? bd_smooth(NA[neck].y - .02 * T.H, NA[neck].y + .02 * T.H, p.y) : 1; float *a = acc + (size_t)weld[v] * nb; memset(a, 0, sizeof(float) * (size_t)nb); a[head_b] = (float)w; a[neck] += (float)(1 - w);
              const int sd = p.x > T.cx; if (hair0 < 0 || !ishair[v] || p.y >= htop[sd] - .02 * T.H) continue; const double in = bd_smooth(htop[sd] - .02 * T.H, htop[sd] - .09 * T.H, p.y) * fmax(bd_smooth(.016 * T.H, .038 * T.H, fabs(p.x - T.cx)), bd_smooth(NA[neck].y - .02 * T.H, NA[neck].y - .06 * T.H, p.y)); if (in <= 0) continue;      /* sem degrau entre o que balanca e o que nao: um degrau vira fio espetado */
              double s0 = 0, near_ = 1e9; for (int e = 0; e < RF_HL; e++) { const BdV a0 = hline[sd][e], d = bv_sub(hline[sd][e + 1], a0); const double t = bd_clamp(bv_dot(bv_sub(p, a0), d) / fmax(bv_dot(d, d), 1e-9), 0, 1), l = bv_dist(p, bv_mad(a0, d, t)); if (l < near_) { near_ = l; s0 = e + t; } }      /* o lugar ao longo da tranca, e nao a altura */
              const double u = bd_clamp(s0 - .5, 0, RF_HL - 1); const int e0 = (int)u, e1 = e0 + 1 < RF_HL ? e0 + 1 : e0; const double f = u - e0;
              for (int i = 0; i < nb; i++) a[i] *= (float)(1 - in); a[hair0 + sd * RF_HL + e0] += (float)(in * (1 - f)); a[hair0 + sd * RF_HL + e1] += (float)(in * f); } } }
    if (hair0 >= 0) rf_even(M, weld, nu, acc, nb, "head", 10);
    { const int neck = rf_bone(B, nb, "neck_1", -1); rf_collar_weights(M, weld, up, nu, acc, nb, head_b, neck, rf_bone(B, nb, "chest", -1), NA, T.H); rf_shoulder(M, weld, up, nu, acc, B, nb, NA, T.H); rf_bust_weights(M, weld, up, nu, acc, nb, head_b, neck, NA, T.H); if (head_b >= 0 && neck >= 0) rf_neck_ring(M, weld, up, nu, acc, nb, head_b, hair0, 2 * RF_HL, NA, T.cx, NA[neck].z, T.H); }
    /* grava: atributos novos em cada parte, ossos e a pele */
    BdGlb *g = M->g;
    for (int q2 = 0; q2 < M->np; q2++) { const int f = M->part[q2].first, n = M->part[q2].count; double *P = BD_NEW(double, 3 * n), *N = BD_NEW(double, 3 * n), *jd = BD_NEW(double, 4 * n), *wd = BD_NEW(double, 4 * n); double a[HU_NB];
        for (int v = 0; v < n; v++) { const BdV p = M->p[f + v], nn = M->n[f + v]; P[3 * v] = p.x; P[3 * v + 1] = p.y; P[3 * v + 2] = p.z; N[3 * v] = nn.x; N[3 * v + 1] = nn.y; N[3 * v + 2] = nn.z; memset(a, 0, sizeof a); for (int i = 0; i < nb; i++) a[i] = acc[(size_t)weld[f + v] * nb + i]; int j4[4]; double w4[4]; hu_four(a, nb, j4, w4); for (int e = 0; e < 4; e++) { jd[4 * v + e] = j4[e]; wd[4 * v + e] = w4[e]; } }
        BdJ *at = bj_get(M->part[q2].prim, "attributes"); bj_set(at, "POSITION", bj_num(bd_acc_add(g, P, n, "VEC3", 5126, 34962, 1))); if (bj_get(at, "NORMAL")) bj_set(at, "NORMAL", bj_num(bd_acc_add(g, N, n, "VEC3", 5126, 34962, 0))); bj_set(at, "JOINTS_0", bj_num(bd_acc_add(g, jd, n, "VEC4", 5123, 34962, 0))); bj_set(at, "WEIGHTS_0", bj_num(bd_acc_add(g, wd, n, "VEC4", 5126, 34962, 0))); bd_free(P); bd_free(N); bd_free(jd); bd_free(wd); }
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s.tex.tmp", out); const int hands = rf_hands(M, tmp, weld, acc, B, nb, h->base, dp, J, W, nd, NA, T.H);
    bj_set(g->root, "nodes", bj_new(BJ_ARR)); BdJ *scs = bj_new(BJ_ARR); bj_push(scs, bj_new(BJ_OBJ)); bj_set(g->root, "scenes", scs); bj_set(g->root, "scene", bj_num(0));
    BdJ *rn = bj_new(BJ_OBJ), *x = bj_new(BJ_OBJ), *bo = bj_new(BJ_OBJ); bj_set(bo, "species", bj_str("human")); bj_set(bo, "sex", bj_str(woman ? "female" : "male")); bj_set(bo, "age", bj_num(30)); bj_set(bo, "height", bj_num(round(T.H * 1e4) / 1e4)); bj_set(x, "body", bo); bj_set(rn, "name", bj_str("rig")); bj_set(rn, "extras", x);
    const int rig = bd_node_add(g, rn, -1); int *id = BD_NEW(int, nb); double *ib = BD_NEW(double, 16 * nb); BdJ *jo = bj_new(BJ_ARR); BdM *world = BD_NEW(BdM, nb);
    for (int i = 0; i < nb; i++) {      /* o eixo de cada osso gira com ele */
        RfM old = rf_id(); memcpy(old.m, B[i].m.m, sizeof B[i].m.m); old.m[3] = old.m[7] = old.m[11] = 0; RfM r = rf_mul(&mp[i].rot, &old); r.m[3] = NA[i].x; r.m[7] = NA[i].y; r.m[11] = NA[i].z; memcpy(world[i].m, r.m, sizeof world[i].m);
        BdM l = world[i], inv; if (B[i].parent >= 0) { bm_inv(&world[B[i].parent], &inv); l = bm_mul(&inv, &world[i]); } const BdQ qr = bm_quat(&l); const double Tl[3] = {l.m[3], l.m[7], l.m[11]}, Q[4] = {qr.x, qr.y, qr.z, qr.w}; BdJ *n = bj_new(BJ_OBJ), *e = bj_new(BJ_OBJ); bj_set(e, "role", bj_str(B[i].role)); bj_set(n, "name", bj_str(B[i].name)); bj_set(n, "translation", bj_darr(Tl, 3)); bj_set(n, "rotation", bj_darr(Q, 4)); bj_set(n, "extras", e);
        id[i] = bd_node_add(g, n, B[i].parent >= 0 ? id[B[i].parent] : rig); bj_push(jo, bj_num(id[i])); bm_inv(&world[i], &inv); for (int c = 0; c < 4; c++) for (int kk = 0; kk < 4; kk++) ib[16 * i + 4 * c + kk] = kk < 3 ? inv.m[4 * kk + c] : c == 3;
    }
    BdJ *sk = bj_new(BJ_OBJ), *sks = bj_new(BJ_ARR); bj_set(sk, "name", bj_str("rig")); bj_set(sk, "inverseBindMatrices", bj_num(bd_acc_add(g, ib, nb, "MAT4", 5126, 0, 0))); bj_set(sk, "joints", jo); bj_push(sks, sk); bj_set(g->root, "skins", sks);
    const BdJ *meshes = bj_get(g->root, "meshes"); BdJ *last = NULL; for (int i = 0; i < M->np; i++) { if (M->part[i].mesh == last) continue; last = M->part[i].mesh; int mi = 0; while (mi < meshes->nv && meshes->v[mi] != last) mi++; BdJ *n = bj_new(BJ_OBJ); bj_set(n, "name", bj_str("body")); bj_set(n, "mesh", bj_num(mi)); bj_set(n, "skin", bj_num(0)); bd_node_add(g, n, rig); }
    bd_glb_save(g, out);
    snprintf(note, cap, "%d bones on a piece %.2f m tall, %d triangles; each finger has its own bones; %d of 2 hands replaced by ours; %d points repainted at the armpits", nb, T.H, M->nt, hands, pit);
    return 1;
    #undef RF_Y
    #undef RF_BODY
}
/* ---------- a cabeca gerada a parte (a rede da o corpo todo com poucos pontos no rosto) entra no lugar da cabeca do corpo ---------- */
static RfMesh *rf_open(const char *path) {
    RfMesh *M = BD_NEW(RfMesh, 1); M->g = bd_glb_load(path); const BdJ *sc = bj_at(bj_get(M->g->root, "scenes"), bj_i(M->g->root, "scene", 0)), *ns = bj_get(sc, "nodes"); const RfM I = rf_id(); for (int i = 0; ns && i < ns->nv; i++) rf_walk(M, (int)ns->v[i]->n, &I); if (!M->nt) bd_fail("give a .glb with a mesh", "%s has no triangles", path); return M;
}
static void rf_ends(const BdV *p, int n, double *lo, double *top, double *cx) { double a = 1e9, b = -1e9, x0 = 1e9, x1 = -1e9; for (int i = 0; i < n; i++) { a = fmin(a, p[i].y); b = fmax(b, p[i].y); x0 = fmin(x0, p[i].x); x1 = fmax(x1, p[i].x); } *lo = a; *cx = (x0 + x1) / 2; double t = a; for (int i = 0; i < n; i++) if (fabs(p[i].x - *cx) < .015 * (b - a)) t = fmax(t, p[i].y); *top = t; }
/* escala e posicao (sem girar: os dois olham para +Z) que poem a cabeca nova sobre a do corpo: ponto mais perto, sem os 30% piores */
typedef struct { double d; int a, b; } RfPair;
static int rf_pair_cmp(const void *x, const void *y) { const double a = ((const RfPair *)x)->d, b = ((const RfPair *)y)->d; return a < b ? -1 : a > b; }
static double rf_icp(const BdV *bp, int nb, const BdV *hp, int nh, double *s, BdV *t) {
    RfPair *pr = BD_NEW(RfPair, nb); double err = 1e9;
    for (int it = 0; it < 25; it++) {
        for (int i = 0; i < nb; i++) { double best = 1e18; int at = 0; const BdV q = bv_mul(bv_sub(bp[i], *t), 1 / *s); for (int j = 0; j < nh; j++) { const BdV d = bv_sub(hp[j], q); const double v = bv_dot(d, d); if (v < best) { best = v; at = j; } } pr[i].d = sqrt(best) * *s; pr[i].a = i; pr[i].b = at; }
        qsort(pr, (size_t)nb, sizeof *pr, rf_pair_cmp); const int m = nb * 7 / 10; BdV bm = bv(0, 0, 0), hm = bm; err = 0; for (int k = 0; k < m; k++) { bm = bv_add(bm, bp[pr[k].a]); hm = bv_add(hm, hp[pr[k].b]); err += pr[k].d * pr[k].d; } bm = bv_mul(bm, 1.0 / m); hm = bv_mul(hm, 1.0 / m); err = sqrt(err / m);
        double num = 0, den = 0; for (int k = 0; k < m; k++) { const BdV h = bv_sub(hp[pr[k].b], hm); num += bv_dot(h, bv_sub(bp[pr[k].a], bm)); den += bv_dot(h, h); } if (den > 1e-12) *s = bd_clamp(num / den, .3, 1.6); *t = bv_sub(bm, bv_mul(hm, *s));
    }
    bd_free(pr); return err;
}
static void rf_offset(BdJ *o, int tex) { for (int i = 0; o && i < o->nv; i++) { BdJ *v = o->v[i]; if (!v || (v->t != BJ_OBJ && v->t != BJ_ARR)) continue; const size_t l = v->key ? strlen(v->key) : 0; if (l > 7 && !strcmp(v->key + l - 7, "Texture")) bj_set(v, "index", bj_num(bj_i(v, "index", 0) + tex)); rf_offset(v, tex); } }
/* uma parte com os triangulos que ficam, so com os vertices usados, ja no lugar (escala s, posicao t) */
static void rf_part(BdGlb *g, BdGlb *src, const RfMesh *M, int q, const char *keep, double s, BdV t, int mat, const char *piece, BdJ *prims) {
    const int f = M->part[q].first, n = M->part[q].count; const BdJ *at = bj_get(M->part[q].prim, "attributes"); int *to = BD_NEW(int, n), nv = 0, ni = 0, nu = 0, ng = 0; double *ix = BD_NEW(double, 3 * M->nt); for (int i = 0; i < n; i++) to[i] = -1;
    for (int i = 0; i < M->nt; i++) { if (!keep[i] || M->tri[3 * i] < f || M->tri[3 * i] >= f + n) continue; for (int e = 0; e < 3; e++) { const int v = M->tri[3 * i + e] - f; if (to[v] < 0) to[v] = nv++; ix[ni++] = to[v]; } } if (!ni) return;
    double *uv = bj_get(at, "TEXCOORD_0") ? bd_acc_read(src, bj_i(at, "TEXCOORD_0", -1), 2, &nu) : NULL, *tg = bj_get(at, "TANGENT") ? bd_acc_read(src, bj_i(at, "TANGENT", -1), 4, &ng) : NULL; double *P = BD_NEW(double, 3 * nv), *N = BD_NEW(double, 3 * nv), *U = BD_NEW(double, 2 * nv), *T = BD_NEW(double, 4 * nv);
    for (int v = 0; v < n; v++) { const int k = to[v]; if (k < 0) continue; const BdV p = bv_add(bv_mul(M->p[f + v], s), t), nn = M->n[f + v]; P[3 * k] = p.x; P[3 * k + 1] = p.y; P[3 * k + 2] = p.z; N[3 * k] = nn.x; N[3 * k + 1] = nn.y; N[3 * k + 2] = nn.z; if (uv) { U[2 * k] = uv[2 * v]; U[2 * k + 1] = uv[2 * v + 1]; } if (tg) for (int e = 0; e < 4; e++) T[4 * k + e] = tg[4 * v + e]; }
    BdJ *pr = bj_push(prims, bj_new(BJ_OBJ)), *a = bj_new(BJ_OBJ); bj_set(a, "POSITION", bj_num(bd_acc_add(g, P, nv, "VEC3", 5126, 34962, 1))); bj_set(a, "NORMAL", bj_num(bd_acc_add(g, N, nv, "VEC3", 5126, 34962, 0))); if (uv) bj_set(a, "TEXCOORD_0", bj_num(bd_acc_add(g, U, nv, "VEC2", 5126, 34962, 0))); if (tg) bj_set(a, "TANGENT", bj_num(bd_acc_add(g, T, nv, "VEC4", 5126, 34962, 0)));
    if (piece) { BdJ *x = bj_new(BJ_OBJ); bj_set(x, "piece", bj_str(piece)); bj_set(pr, "extras", x); }      /* o esqueleto trata a cabeca a parte */
    bj_set(pr, "attributes", a); bj_set(pr, "indices", bj_num(bd_acc_add(g, ix, ni, "SCALAR", 5125, 34963, 0))); if (mat >= 0) bj_set(pr, "material", bj_num(mat));
}
/* cabelo comprido da peca da cabeca (abaixo do corte, dos lados do pescoco, na frente) nao entra no corpo: cada lado gira inteiro para a
 * frente em torno de um eixo atras da orelha, o tanto que livra a roupa; girar mantem o comprimento e o formato da tranca */
static void rf_braids(const RfMesh *B, const char *kb, RfMesh *C, const char *skin, double s, BdV t, BdV c, double cut, double H) {
    enum { NB = 96, GX = 64 }; const double dy = .008 * H, cell = .01 * H, yp = cut + .03 * H; double *front = BD_NEW(double, (size_t)GX * NB); for (int i = 0; i < GX * NB; i++) front[i] = -1e9;
    for (int i = 0; i < B->nt; i++) { if (!kb[i]) continue; for (int e = 0; e < 3; e++) { const BdV p = B->p[B->tri[3 * i + e]]; const int x = (int)floor((p.x - c.x) / cell) + GX / 2, y = (int)floor((cut - p.y) / dy); if (x >= 0 && x < GX && y >= 0 && y < NB && p.z > front[(size_t)y * GX + x]) front[(size_t)y * GX + x] = p.z; } }
    double zp[2] = {0, 0}; int zn[2] = {0, 0}; for (int v = 0; v < C->nv; v++) { if (skin[v]) continue; const BdV p = bv_add(bv_mul(C->p[v], s), t); if (fabs(p.y - yp) < .02 * H && fabs(p.x - c.x) > .036 * H) { const int sd = p.x > c.x; zp[sd] += p.z; zn[sd]++; } }
    double ang[2] = {0, 0}; for (int sd = 0; sd < 2; sd++) zp[sd] = zn[sd] ? zp[sd] / zn[sd] : c.z;
    for (int v = 0; v < C->nv; v++) { if (skin[v]) continue; const BdV p = bv_add(bv_mul(C->p[v], s), t); const int y = (int)floor((cut - p.y) / dy), x = (int)floor((p.x - c.x) / cell) + GX / 2, sd = p.x > c.x; if (y < 0 || y >= NB || x < 0 || x >= GX || fabs(p.x - c.x) < .04 * H || p.z < zp[sd] - .01 * H) continue; const double f = front[(size_t)y * GX + x]; if (f < -1e8) continue; const double need = f + .002 * H - p.z, a = need > 0 ? atan2(need, yp - p.y) : 0; if (a > ang[sd]) ang[sd] = a; }
    for (int sd = 0; sd < 2; sd++) ang[sd] = fmin(ang[sd], .38);
    for (int v = 0; v < C->nv; v++) { const BdV p = bv_add(bv_mul(C->p[v], s), t); const int sd = p.x > c.x; if (skin[v] || p.y >= yp || p.z < c.z - .02 * H) continue;
        const double w = bd_clamp((fabs(p.x - c.x) - .032 * H) / (.012 * H), 0, 1) * bd_clamp((yp - p.y) / (.07 * H), 0, 1); if (w <= 0) continue; const double a = ang[sd] * w, ca = cos(a), sa = sin(a), ry = p.y - yp, rz = p.z - zp[sd];
        const BdV q = bv(p.x, yp + ry * ca + rz * sa, zp[sd] + rz * ca - ry * sa), n = C->n[v]; C->p[v] = bv_mul(bv_sub(q, t), 1 / s); C->n[v] = bv(n.x, n.y * ca + n.z * sa, n.z * ca - n.y * sa); }
    bd_free(front);
}
static void rf_head(const char *body, const char *head, const char *out, char *note, size_t cap) {
    RfMesh *B = rf_open(body), *C = rf_open(head); double lo, top, cx, hlo, htop, hcx; rf_ends(B->p, B->nv, &lo, &top, &cx); rf_ends(C->p, C->nv, &hlo, &htop, &hcx); const double H = top - lo, Hh = htop - hlo;
    BdV c = bv(cx, 0, 0); { BdV m; if (rf_slab(B->p, B->nv, top - .06 * H, .02 * H, cx, 0, .08 * H, &m)) c = m; }
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s.tex.tmp", out); char *bs = rf_skins(B, tmp), *cs = rf_skins(C, tmp); int nbs = 0, ncs = 0;      /* rosto com rosto: o cabelo nao entra no encaixe */
    for (int i = 0; i < B->nv; i++) nbs += bs[i] && B->p[i].y > top - .125 * H && fabs(B->p[i].x - c.x) < .06 * H;
    for (int i = 0; i < C->nv; i++) ncs += cs[i];
    const int by_skin = nbs > 200 && ncs > 600;
    BdV *bp = BD_NEW(BdV, 900), *hp = BD_NEW(BdV, 5000); int nb = 0, nh = 0, all = 0; for (int i = 0; i < B->nv; i++) all += (!by_skin || bs[i]) && B->p[i].y > top - .125 * H && hypot(B->p[i].x - c.x, B->p[i].z - c.z) < .075 * H; const int sb = all / 900 + 1; for (int i = 0, k = 0; i < B->nv && nb < 900; i++) if ((!by_skin || bs[i]) && B->p[i].y > top - .125 * H && hypot(B->p[i].x - c.x, B->p[i].z - c.z) < .075 * H && k++ % sb == 0) bp[nb++] = B->p[i];
    if (nb < 60) bd_fail("check the body", "no head was found on the body");
    const double chin = rf_chin(B, 1, bv(0, 0, 0), c.x, top, H); static const double part[5] = { 1.0, .78, .6, .46, .36 }; const int sh = C->nv / 5000 + 1; double best = 1e9, s = 1; BdV t = bv(0, 0, 0);
    for (int f = 0; f < 5; f++) { const double Hf = part[f] * Hh; nh = 0; for (int i = 0; i < C->nv && nh < 5000; i += sh) if ((!by_skin || cs[i]) && C->p[i].y > htop - Hf) hp[nh++] = C->p[i]; if (nh < 200) continue; BdV hm; if (!rf_slab(C->p, C->nv, htop - .28 * Hf, .05 * Hf, hcx, 0, Hh, &hm)) hm = bv(hcx, 0, 0);
        for (int k = 0; k < 9; k++) { const double sk = (.14 + .02 * k) * H / (.6 * Hf); double s1 = sk; BdV t1 = bv(c.x - sk * hm.x, top - sk * htop, c.z - sk * hm.z); double e = rf_icp(bp, nb, hp, nh, &s1, &t1); const double ch = chin > 0 ? rf_chin(C, s1, t1, c.x, htop * s1 + t1.y, H) : 0; if (ch > 0) e += .3 * fabs(ch - chin);      /* entre dois encaixes quase iguais, o que da a altura de rosto da cabeca antiga */ if (e < best) { best = e; s = s1; t = t1; } } }
    const double cut = top - .128 * H;      /* logo abaixo do queixo: gola, ombros e o resto do cabelo ficam os do corpo */
    RfTones tn, tb; char *skin = rf_bare(C, tmp, s, t, c, htop * s + t.y, H, 0, &tn), *neck = rf_bare(B, tmp, 1, bv(0, 0, 0), c, top, H, 1, &tb), *kb = BD_NEW(char, B->nt), *kh = BD_NEW(char, C->nt), *ks = BD_NEW(char, C->nt); int gone = 0;
    for (int i = 0; i < B->nt; i++) { BdV m = bv(0, 0, 0); for (int e = 0; e < 3; e++) m = bv_add(m, B->p[B->tri[3 * i + e]]); m = bv_mul(m, 1.0 / 3); const double r = hypot(m.x - c.x, m.z - c.z); const int *q = B->tri + 3 * i; kb[i] = rf_collar(&tb, q, m, c, cut, H) || !((m.y > cut && fabs(m.x - c.x) < .075 * H && m.z > c.z - .11 * H && m.z < c.z + .16 * H) || (m.y > cut && r < .09 * H) || (m.y > top - .17 * H && r < .036 * H) || (neck[q[0]] + neck[q[1]] + neck[q[2]] > 1 && m.y < cut + .01 * H && m.y > top - .25 * H && fabs(m.x - c.x) < .08 * H && (m.z > c.z || r < .05 * H)));      /* o pescoco e o colo antigos saem ate a gola: o busto passa por dentro dela */}
    { char *off = BD_NEW(char, B->nt); for (int i = 0; i < B->nt; i++) off[i] = !kb[i]; float *nf = rf_soften(B, off, 24, .2f); bd_free(off); bd_free(rf_cleave(B, &nf)); bd_free(kb); kb = BD_NEW(char, B->nt); for (int i = 0; i < B->nt; i++) { const int *q = B->tri + 3 * i; kb[i] = !(nf[q[0]] + nf[q[1]] + nf[q[2]] > 0); gone += !kb[i]; } bd_free(nf); }      /* a pele antiga sai por uma linha lisa, e nao triangulo a triangulo */
    gone += rf_loose(B, kb, cut) + rf_chips(B, kb, c, top, H);
    { BdV *p0 = BD_NEW(BdV, C->nv); memcpy(p0, C->p, sizeof(BdV) * (size_t)C->nv); rf_braids(B, kb, C, skin, s, t, c, cut, H); rf_glide(C, p0, skin, .014 * H / s); memcpy(p0, C->p, sizeof(BdV) * (size_t)C->nv); rf_lift(B, kb, C, skin, s, t, c, top, cut, H); rf_glide(C, p0, skin, .008 * H / s); bd_free(p0); }
    char left[160]; rf_tuck(B, kb, C, skin, s, t, c, top, cut, H, left, sizeof left);
    { char *out_ = BD_NEW(char, C->nv); for (int v = 0; v < C->nv; v++) out_[v] = skin[v] == 2; float *lf = rf_edge(C, out_, 9); RfCut *cc = rf_cleave(C, &lf); char *sk = BD_NEW(char, C->nv); for (int v = 0; v < C->nv; v++) { const char x = skin[cc[v].a], y = skin[cc[v].b]; sk[v] = lf[v] > 0 ? 2 : x == 2 ? (y == 2 ? 1 : y) : x; }
      rf_tones_cut(&tn, cc, C->nv); bd_free(skin); skin = sk; bd_free(out_); bd_free(lf); bd_free(cc); bd_free(kh); bd_free(ks); kh = BD_NEW(char, C->nt); ks = BD_NEW(char, C->nt); }      /* a borda do que entrou na roupa tambem */
    rf_chest(B, kb, C, skin, s, t, c, top, H);
    for (int i = 0; i < C->nt; i++) { int n = 0, lost = 0; double y = 0; for (int e = 0; e < 3; e++) { const int v = C->tri[3 * i + e]; n += skin[v] == 1; lost |= skin[v] == 2; y += (C->p[v].y * s + t.y) / 3; } ks[i] = !lost && n == 3 && y < cut; kh[i] = !lost && !ks[i] && (y >= cut - .01 * H || !n); }      /* abaixo do queixo o cabelo se solta da pele: um balanca, a outra anda com a roupa */
    int *hole, nhole; RfMesh darn = rf_darn(C, kh, s, t, c, cut, H, &hole, &nhole); RfAtlas at[64];
    for (int q = 0; q < C->np; q++) if (rf_atlas(C, q, tmp, &at[q])) { rf_nape(C, &at[q], skin, &tn, s, t, c, top, H); rf_crown(C, &at[q], &tn, s, t, c, htop * s + t.y, H); }
    BdJ *prims = bj_new(BJ_ARR); const int patch = bj_need(B->g->root, "materials", BJ_ARR)->nv + bj_need(C->g->root, "materials", BJ_ARR)->nv;
    BdJ *mend = bj_new(BJ_ARR); const int patch_tex = rf_mend(B->g, C, at, &darn, hole, nhole, kh, s, t, cut + .05 * H, H, patch, mend);
    for (int q = 0; q < C->np; q++) if (at[q].uv) rf_atlas_end(C->g, &at[q]);
    /* um arquivo so: o binario, os acessos e o material da cabeca vao atras dos do corpo */
    BdGlb *g = B->g, *hg = C->g; const int nmat = bj_need(g->root, "materials", BJ_ARR)->nv, ntex = bj_need(g->root, "textures", BJ_ARR)->nv, nimg = bj_need(g->root, "images", BJ_ARR)->nv, nsmp = bj_need(g->root, "samplers", BJ_ARR)->nv;
    BdJ *himg = bj_need(hg->root, "images", BJ_ARR);
    for (int i = 0; i < himg->nv; i++) { BdJ *im = himg->v[i]; const BdJ *v = bj_at(bj_get(hg->root, "bufferViews"), bj_i(im, "bufferView", -1)); if (!v) bd_fail("finish the head again", "the head texture is not inside the file"); const int bv_ = bd_view_add(g, hg->bin.p + (size_t)bj_d(v, "byteOffset", 0), (size_t)bj_d(v, "byteLength", 0), 0); bj_set(im, "bufferView", bj_num(bv_)); bj_push(bj_need(g->root, "images", BJ_ARR), im); }
    BdJ *htex = bj_need(hg->root, "textures", BJ_ARR), *hsm = bj_need(hg->root, "samplers", BJ_ARR), *hmt = bj_need(hg->root, "materials", BJ_ARR);
    for (int i = 0; i < hsm->nv; i++) bj_push(bj_need(g->root, "samplers", BJ_ARR), hsm->v[i]);
    for (int i = 0; i < htex->nv; i++) { BdJ *x = htex->v[i]; bj_set(x, "source", bj_num(bj_i(x, "source", 0) + nimg)); if (bj_get(x, "sampler")) bj_set(x, "sampler", bj_num(bj_i(x, "sampler", 0) + nsmp)); bj_push(bj_need(g->root, "textures", BJ_ARR), x); }
    for (int i = 0; i < hmt->nv; i++) { rf_offset(hmt->v[i], ntex); bj_push(bj_need(g->root, "materials", BJ_ARR), hmt->v[i]); }
    { BdJ *m = bj_new(BJ_OBJ), *pb = bj_new(BJ_OBJ); bj_set(m, "name", bj_str("hair_patch")); bj_set(m, "doubleSided", bj_bool(1)); if (patch_tex >= 0) { BdJ *x = bj_new(BJ_OBJ); bj_set(x, "index", bj_num(patch_tex)); bj_set(pb, "baseColorTexture", x); } bj_set(pb, "metallicFactor", bj_num(0)); bj_set(pb, "roughnessFactor", bj_num(.6)); bj_set(m, "pbrMetallicRoughness", pb); bj_push(bj_need(g->root, "materials", BJ_ARR), m); }
    for (int q = 0; q < B->np; q++) rf_part(g, B->g, B, q, kb, 1, bv(0, 0, 0), bj_i(B->part[q].prim, "material", -1), NULL, prims);
    for (int q = 0; q < C->np; q++) { const int mt = bj_i(C->part[q].prim, "material", 0) + nmat; rf_part(g, hg, C, q, kh, s, t, mt, "head", prims); rf_part(g, hg, C, q, ks, s, t, mt, "bust", prims);}
    for (int i = 0; i < mend->nv; i++) bj_push(prims, mend->v[i]);
    BdJ *ms = bj_new(BJ_ARR), *me = bj_new(BJ_OBJ), *no = bj_new(BJ_OBJ), *ns = bj_new(BJ_ARR), *scs = bj_new(BJ_ARR), *sc = bj_new(BJ_OBJ), *rn = bj_new(BJ_ARR);
    bj_set(me, "name", bj_str("body")); bj_set(me, "primitives", prims); bj_push(ms, me); bj_set(g->root, "meshes", ms); bj_set(no, "name", bj_str("body")); bj_set(no, "mesh", bj_num(0)); bj_push(ns, no); bj_set(g->root, "nodes", ns); bj_push(rn, bj_num(0)); bj_set(sc, "nodes", rn); bj_push(scs, sc); bj_set(g->root, "scenes", scs); bj_set(g->root, "scene", bj_num(0));
    bd_glb_save(g, out); snprintf(note, cap, "head fitted: scale %.3f, %.1f mm from the old one, %d triangles of the old head removed; %d triangles close the holes of the hair; %s", s, 1000 * best, gone, darn.nt, left);
}
/* ---------- a arma da rede entra na biblioteca: girada, dimensionada e posta como a arma feita por codigo (pegada na origem, ponta +Y, fio +Z) ---------- */
static void rf_axes(const RfMesh *M, BdV *c, BdV *e1, BdV *e2) {      /* eixos principais pela area */
    BdV m = bv(0, 0, 0); double A = 0; for (int t = 0; t < M->nt; t++) { const BdV a = M->p[M->tri[3 * t]], x = bv_sub(M->p[M->tri[3 * t + 1]], a), y = bv_sub(M->p[M->tri[3 * t + 2]], a); const double w = bv_len(bv(x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x)); m = bv_mad(m, bv_add(a, bv_mul(bv_add(x, y), 1. / 3)), w); A += w; } *c = bv_mul(m, 1 / fmax(A, 1e-12));
    double C[3][3] = {{0}}; for (int t = 0; t < M->nt; t++) { const BdV a = M->p[M->tri[3 * t]], x = bv_sub(M->p[M->tri[3 * t + 1]], a), y = bv_sub(M->p[M->tri[3 * t + 2]], a); const double w = bv_len(bv(x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x)); const BdV d = bv_sub(bv_add(a, bv_mul(bv_add(x, y), 1. / 3)), *c); const double r[3] = {d.x, d.y, d.z}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) C[i][j] += w * r[i] * r[j]; }
    BdV e[2]; for (int k = 0; k < 2; k++) { double v[3] = {1, .7, .4}; for (int it = 0; it < 200; it++) { double n[3] = {0, 0, 0}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) n[i] += C[i][j] * v[j]; if (k) { const double d = n[0] * e[0].x + n[1] * e[0].y + n[2] * e[0].z; n[0] -= d * e[0].x; n[1] -= d * e[0].y; n[2] -= d * e[0].z; } const double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (l < 1e-30) break; for (int i = 0; i < 3; i++) v[i] = n[i] / l; } e[k] = bv(v[0], v[1], v[2]); }
    *e1 = e[0]; *e2 = e[1];
}
enum { RF_BINS = 24 };
static void rf_profile(const double *y, const double *z, int n, double *lo, double *len, double prof[RF_BINS][2]) {      /* ao longo do eixo maior: de onde a onde vai o menor */
    double a = 1e9, b = -1e9; for (int i = 0; i < n; i++) { a = fmin(a, y[i]); b = fmax(b, y[i]); } *lo = a; *len = fmax(b - a, 1e-9); for (int k = 0; k < RF_BINS; k++) { prof[k][0] = 1e9; prof[k][1] = -1e9; }
    for (int i = 0; i < n; i++) { const int k = (int)bd_clamp((y[i] - a) / *len * RF_BINS, 0, RF_BINS - 1); prof[k][0] = fmin(prof[k][0], z[i] / *len); prof[k][1] = fmax(prof[k][1], z[i] / *len); }
    for (int k = 0; k < RF_BINS; k++) if (prof[k][0] > prof[k][1]) prof[k][0] = prof[k][1] = 0;
}
/* pontos espalhados pela superficie: uma malha de poucos triangulos (a feita por codigo) tem vertices so nas quinas */
static BdV *rf_samples(const RfMesh *M, double step, int *out) {
    int cap = 1 << 16, n = 0; BdV *o = BD_NEW(BdV, cap);
    for (int t = 0; t < M->nt; t++) { const BdV a = M->p[M->tri[3 * t]], b = M->p[M->tri[3 * t + 1]], c = M->p[M->tri[3 * t + 2]]; const int q = 1 + (int)fmin(200, fmax(bv_dist(a, b), fmax(bv_dist(a, c), bv_dist(b, c))) / step);
        for (int i = 0; i <= q; i++) for (int j = 0; i + j <= q; j++) { if (n >= cap) { cap *= 2; o = bd_realloc(o, sizeof(BdV) * (size_t)cap); } o[n++] = bv_mad(bv_mad(a, bv_sub(b, a), (double)i / q), bv_sub(c, a), (double)j / q); } }
    *out = n; return o;
}
static int rf_wide_half(double prof[RF_BINS][2]) { int at = 0; for (int k = 1; k < RF_BINS; k++) if (prof[k][1] - prof[k][0] > prof[at][1] - prof[at][0]) at = k; return at >= RF_BINS / 2; }      /* a parte mais larga esta na metade de cima? */
/* a silhueta em RF_SL fatias ao longo de Y: meio e largura em X e em Z (pontos da superficie); fatia vazia copia a vizinha */
#define RF_SL 48
static void rf_slices(const BdV *p, int n, double lo, double len, double o[RF_SL][4]) {
    double mn[RF_SL][2], mx[RF_SL][2]; for (int k = 0; k < RF_SL; k++) for (int a = 0; a < 2; a++) { mn[k][a] = 1e9; mx[k][a] = -1e9; }
    for (int i = 0; i < n; i++) { const int k = (int)bd_clamp((p[i].y - lo) / len * RF_SL, 0, RF_SL - 1); mn[k][0] = fmin(mn[k][0], p[i].x); mx[k][0] = fmax(mx[k][0], p[i].x); mn[k][1] = fmin(mn[k][1], p[i].z); mx[k][1] = fmax(mx[k][1], p[i].z); }
    for (int k = 0; k < RF_SL; k++) { int f = k; for (int d = 1; mx[f][0] < mn[f][0] && d < RF_SL; d++) { if (k - d >= 0 && mx[k - d][0] >= mn[k - d][0]) f = k - d; else if (k + d < RF_SL && mx[k + d][0] >= mn[k + d][0]) f = k + d; }
        for (int a = 0; a < 2; a++) { o[k][a] = .5 * (mn[f][a] + mx[f][a]); o[k][2 + a] = fmax(mx[f][a] - mn[f][a], 1e-4); } }
}
/* cabeca larga no alto de um cabo (machado, clava): a primeira fatia dela; -1 se a arma nao tem. cw recebe o meio (x, z) do cabo logo abaixo */
static int rf_wtop(double o[RF_SL][4], double cw[2]) {
    double w[RF_SL / 2]; for (int k = 0; k < RF_SL / 2; k++) { double v = o[k][3]; int i = k; for (; i > 0 && w[i - 1] > v; i--) w[i] = w[i - 1]; w[i] = v; } const double shaft = w[RF_SL / 4];
    int top = RF_SL - 1; for (int k = RF_SL * 6 / 10; k < RF_SL; k++) if (o[k][3] > o[top][3]) top = k; if (top < RF_SL * 6 / 10 || o[top][3] < 2.5 * shaft) return -1;
    int h = top; while (h > RF_SL / 2 && o[h - 1][3] > 1.7 * shaft) h--; cw[0] = cw[1] = 0; for (int k = h - 4; k < h - 1; k++) { cw[0] += o[k][0] / 3; cw[1] += o[k][1] / 3; } return h;
}
static void rf_weapon(const char *in, const char *tpl, const char *out, char *note, size_t cap) {
    RfMesh *M = rf_open(in), *T = rf_open(tpl); BdV c, e1, e2; rf_axes(M, &c, &e1, &e2); const BdV e3 = bv(e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x);
    double ex0 = 0; for (int i = 0; i < T->nv; i++) ex0 = fmax(ex0, fabs(T->p[i].y)); const double step = fmax(ex0, .05) * .012; int nts = 0, nms = 0; BdV *ts = rf_samples(T, step, &nts), *ms_ = rf_samples(M, step, &nms);
    double *ty = BD_NEW(double, nts), *tz = BD_NEW(double, nts), *u = BD_NEW(double, nms), *v = BD_NEW(double, nms); for (int i = 0; i < nts; i++) { ty[i] = ts[i].y; tz[i] = ts[i].z; }
    double tlo, tlen, tp[RF_BINS][2]; rf_profile(ty, tz, nts, &tlo, &tlen, tp);
    double best = 1e18, su = 1, sv = 1; for (int q = 0; q < 4; q++) { const double a = q & 1 ? -1 : 1, b = q & 2 ? -1 : 1; for (int i = 0; i < nms; i++) { const BdV d = bv_sub(ms_[i], c); u[i] = a * bv_dot(d, e1); v[i] = b * bv_dot(d, e2); } double lo, len, mp_[RF_BINS][2]; rf_profile(u, v, nms, &lo, &len, mp_); double err = 0; for (int k = 0; k < RF_BINS; k++) err += fabs((mp_[k][1] - mp_[k][0]) - (tp[k][1] - tp[k][0])) + .5 * fabs((mp_[k][1] + mp_[k][0]) - (tp[k][1] + tp[k][0])); if (rf_wide_half(mp_) != rf_wide_half(tp)) err += 1000;      /* a guarda (ou a lamina do machado) do mesmo lado */
        if (err < best) { best = err; su = a; sv = b; } }
    const BdV ey = bv_mul(e1, su), ez = bv_mul(e2, sv), ex = bv_mul(e3, su * sv); double mlo = 1e9, mhi = -1e9; for (int i = 0; i < M->nv; i++) { const double y = bv_dot(bv_sub(M->p[i], c), ey); mlo = fmin(mlo, y); mhi = fmax(mhi, y); } const double k = tlen / fmax(mhi - mlo, 1e-9);
    BdV *q3 = BD_NEW(BdV, M->nv); for (int i = 0; i < M->nv; i++) { const BdV d = bv_sub(M->p[i], c); q3[i] = bv(k * bv_dot(d, ex), tlo + k * (bv_dot(d, ey) - mlo), k * bv_dot(d, ez)); }
    { double gx = 0, gz = 0, hx = 0, hz = 0; int n = 0, m = 0; for (int i = 0; i < M->nv; i++) if (fabs(q3[i].y) < .035 * tlen) { gx += q3[i].x; gz += q3[i].z; n++; } for (int i = 0; i < T->nv; i++) if (fabs(T->p[i].y) < .035 * tlen) { hx += T->p[i].x; hz += T->p[i].z; m++; } if (n) { const double dx = (m ? hx / m : 0) - gx / n, dz = (m ? hz / m : 0) - gz / n; for (int i = 0; i < M->nv; i++) { q3[i].x += dx; q3[i].z += dz; } } }
    /* a mao fecha no cabo do modelo de referencia: a peca da rede toma as medidas dele. Primeiro a guarda vai para a altura da guarda (o cabo gerado
     * pode ser o dobro do comprimento), depois cada fatia toma o meio e a largura da mesma fatia da referencia; a textura fica */
    int guard = -1;      /* fatia da guarda, quando a arma tem uma */
    { int a = 0, b = 0; for (int i = 1; i < T->nv; i++) if (fabs(T->p[i].z) > fabs(T->p[a].z)) a = i; for (int i = 1; i < M->nv; i++) if (fabs(q3[i].z) > fabs(q3[b].z)) b = i;
        const double gt = T->p[a].y, gm = q3[b].y, hi = tlo + tlen;
        if (gt < tlo + .55 * tlen && gm < tlo + .65 * tlen && gm > tlo + .02 * tlen && gt > tlo + .02 * tlen) for (int i = (guard = (int)((gt - tlo) / tlen * RF_SL), 0); i < M->nv; i++) q3[i].y = q3[i].y <= gm ? tlo + (q3[i].y - tlo) * (gt - tlo) / (gm - tlo) : gt + (q3[i].y - gm) * (hi - gt) / (hi - gm); }
    { RfMesh Q = *M; Q.p = q3; int nq = 0; BdV *qs = rf_samples(&Q, step, &nq); double st[RF_SL][4], sm[RF_SL][4], k[RF_SL][2], tc[2], mc[2]; rf_slices(ts, nts, tlo, tlen, st); rf_slices(qs, nq, tlo, tlen, sm); bd_free(qs);
        const int th = rf_wtop(st, tc); int mh = th < 0 ? -1 : rf_wtop(sm, mc);
        if (mh >= 0) { const double yt = tlo + tlen * th / RF_SL, ym = tlo + tlen * mh / RF_SL, hi = tlo + tlen;      /* a cabeca vai para a altura da cabeca: o cabo estica, ela nao se parte */
            for (int i = 0; i < M->nv; i++) q3[i].y = q3[i].y <= ym ? tlo + (q3[i].y - tlo) * (yt - tlo) / (ym - tlo) : yt + (q3[i].y - ym) * (hi - yt) / (hi - ym);
            qs = rf_samples(&Q, step, &nq); rf_slices(qs, nq, tlo, tlen, sm); bd_free(qs); mh = rf_wtop(sm, mc); }
        for (int q = 0; q < RF_SL; q++) { k[q][1] = st[q][3] / sm[q][3]; k[q][0] = fmax(st[q][2] / sm[q][2], fmin(k[q][1], .006 / sm[q][2])); }      /* lamina fina demais sumia de frente: nao menos de 6 mm */
        if (guard >= 0 && mh < 0 && guard + 3 < RF_SL) { double w[2][2] = {{0}}, m[2][2] = {{0}}; const int h = guard + 2;      /* a lamina inteira com uma escala so: o desenho dela (ponta, gumes) fica */
            for (int q = h; q < RF_SL; q++) for (int a = 0; a < 2; a++) { w[a][0] = fmax(w[a][0], st[q][2 + a]); w[a][1] = fmax(w[a][1], sm[q][2 + a]); m[a][0] += st[q][a] / (RF_SL - h); m[a][1] += sm[q][a] / (RF_SL - h); }
            for (int q = h; q < RF_SL; q++) for (int a = 0; a < 2; a++) { st[q][a] = m[a][0]; sm[q][a] = m[a][1]; k[q][a] = fmax(w[a][0] / w[a][1], a ? 0 : fmin(w[1][0] / w[1][1], .006 / w[0][1])); } }
        /* a fatia da guarda e larga: as vizinhas herdavam a escala dela e o pe da lamina abria em leque. O miolo (lamina em cima, cabo embaixo) segue com
         * a escala dele ate a guarda; so o que passa do miolo estica ate a largura da guarda do modelo */
        double gm[2] = {0}, gt[2] = {0}; const int core = guard >= 2 && mh < 0 && guard + 3 < RF_SL;
        if (core) { const int a = guard - 2, b = guard + 2; for (int q = a + 1; q < b; q++) { const double f = (q - a) / (double)(b - a); for (int e = 0; e < 2; e++) { gt[e] = fmax(gt[e], .5 * st[q][2 + e]); st[q][e] = st[a][e] * (1 - f) + st[b][e] * f; sm[q][e] = sm[a][e] * (1 - f) + sm[b][e] * f; sm[q][2 + e] = sm[a][2 + e] * (1 - f) + sm[b][2 + e] * f; k[q][e] = k[a][e] * (1 - f) + k[b][e] * f; } }
            for (int i = 0; i < M->nv; i++) { const int q = (int)bd_clamp((q3[i].y - tlo) / tlen * RF_SL, 0, RF_SL - 1); if (q > a && q < b) { gm[0] = fmax(gm[0], fabs(q3[i].x - sm[q][0])); gm[1] = fmax(gm[1], fabs(q3[i].z - sm[q][1])); } } }
        if (mh >= 0) { double rt = 0, rm = 0, xt = 0, xm = 0; const int h = th < mh ? th : mh;      /* a cabeca inteira com uma escala so, presa no meio do cabo: o desenho dela fica */
            for (int q = h; q < RF_SL; q++) { rt = fmax(rt, st[q][1] + .5 * st[q][3] - tc[1]); rm = fmax(rm, sm[q][1] + .5 * sm[q][3] - mc[1]); xt = fmax(xt, st[q][2]); xm = fmax(xm, sm[q][2]); }
            for (int q = h; q < RF_SL; q++) { st[q][0] = tc[0]; st[q][1] = tc[1]; sm[q][0] = mc[0]; sm[q][1] = mc[1]; k[q][0] = xt / xm; k[q][1] = rt / fmax(rm, 1e-4); } }
        for (int i = 0; i < M->nv; i++) { const double u_ = bd_clamp((q3[i].y - tlo) / tlen * RF_SL - .5, 0, RF_SL - 1); const int e0 = (int)u_, e1_ = e0 + 1 < RF_SL ? e0 + 1 : e0; const double f = u_ - e0;
            const double cx = sm[e0][0] * (1 - f) + sm[e1_][0] * f, cz = sm[e0][1] * (1 - f) + sm[e1_][1] * f, dx = st[e0][0] * (1 - f) + st[e1_][0] * f, dz = st[e0][1] * (1 - f) + st[e1_][1] * f;
const double r[2] = {q3[i].x - cx, q3[i].z - cz}; double o[2]; const int in_ = core && e1_ > guard - 2 && e0 < guard + 2;
            for (int e = 0; e < 2; e++) { const double ke = k[e0][e] * (1 - f) + k[e1_][e] * f, c_ = .54 * (sm[e0][2 + e] * (1 - f) + sm[e1_][2 + e] * f), w = fabs(r[e]); o[e] = r[e] * ke; if (in_ && w > c_ && gm[e] > 1.05 * c_) o[e] = copysign(ke * c_ + (w - c_) * fmax((gt[e] - ke * c_) / (gm[e] - c_), .2 * ke), r[e]); }
            q3[i].x = dx + o[0]; q3[i].z = dz + o[1];
        } }
    BdGlb *g = M->g; BdJ *prims = bj_new(BJ_ARR);
    for (int p_ = 0; p_ < M->np; p_++) { const int f = M->part[p_].first, n = M->part[p_].count; double *P = BD_NEW(double, 3 * n), *N = BD_NEW(double, 3 * n); for (int i = 0; i < n; i++) { const BdV p = q3[f + i], nn = M->n[f + i]; P[3 * i] = p.x; P[3 * i + 1] = p.y; P[3 * i + 2] = p.z; N[3 * i] = bv_dot(nn, ex); N[3 * i + 1] = bv_dot(nn, ey); N[3 * i + 2] = bv_dot(nn, ez); }
        BdJ *pr = M->part[p_].prim, *at = bj_get(pr, "attributes"); bj_set(at, "POSITION", bj_num(bd_acc_add(g, P, n, "VEC3", 5126, 34962, 1))); bj_set(at, "NORMAL", bj_num(bd_acc_add(g, N, n, "VEC3", 5126, 34962, 0)));
        if (bj_get(at, "TANGENT")) { int nt_ = 0; double *tg = bd_acc_read(g, bj_i(at, "TANGENT", -1), 4, &nt_); for (int i = 0; i < nt_; i++) { const BdV t = bv(tg[4 * i], tg[4 * i + 1], tg[4 * i + 2]); tg[4 * i] = bv_dot(t, ex); tg[4 * i + 1] = bv_dot(t, ey); tg[4 * i + 2] = bv_dot(t, ez); } bj_set(at, "TANGENT", bj_num(bd_acc_add(g, tg, nt_, "VEC4", 5126, 34962, 0))); bd_free(tg); }
        bj_push(prims, pr); bd_free(P); bd_free(N); }
    /* o metal da rede sai quase preto onde falta o que refletir (a lamina sumia): a arma da biblioteca e meio metal */
    for (int i = 0;; i++) { BdJ *mt = bj_at(bj_get(g->root, "materials"), i), *pbr = mt ? bj_get(mt, "pbrMetallicRoughness") : NULL; if (!mt) break; if (pbr) bj_set(pbr, "metallicFactor", bj_num(.5)); }
    const BdJ *tsc = bj_at(bj_get(T->g->root, "scenes"), 0), *tn = bj_at(bj_get(T->g->root, "nodes"), (int)bj_get(tsc, "nodes")->v[0]->n); const char *name = bj_s(tn, "name", "weapon");
    BdJ *ms = bj_new(BJ_ARR), *me = bj_new(BJ_OBJ), *ns = bj_new(BJ_ARR), *a = bj_new(BJ_OBJ), *b = bj_new(BJ_OBJ), *kids = bj_new(BJ_ARR), *scs = bj_new(BJ_ARR), *sc = bj_new(BJ_OBJ), *rn = bj_new(BJ_ARR);
    bj_set(me, "name", bj_str(name)); bj_set(me, "primitives", prims); bj_push(ms, me); bj_set(g->root, "meshes", ms); bj_set(a, "name", bj_str(name)); if (bj_get(tn, "extras")) bj_set(a, "extras", bj_get(tn, "extras")); bj_push(kids, bj_num(1)); bj_set(a, "children", kids); bj_set(b, "name", bj_str(name)); bj_set(b, "mesh", bj_num(0)); bj_push(ns, a); bj_push(ns, b); bj_set(g->root, "nodes", ns); bj_push(rn, bj_num(0)); bj_set(sc, "nodes", rn); bj_push(scs, sc); bj_set(g->root, "scenes", scs); bj_set(g->root, "scene", bj_num(0));
    bd_glb_save(g, out); snprintf(note, cap, "%s: %.2f m long, set like the template (grip at the origin, tip +Y)", name, tlen);
}
static int body_weapon_main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: katana body weapon <made.glb> <template.glb> <out.glb>   sets a weapon from the 3D network like the library one (grip, tip, size)\n"); return 2; }
    StAsk a; StGot g; memset(&a, 0, sizeof a); memset(&g, 0, sizeof g); a.id = "weapon"; a.spec = "{}"; a.out = argv[2]; a.seed = 1; char note[300] = "";
    bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 1; }
    rf_weapon(argv[0], argv[1], argv[2], note, sizeof note); bd_end(&g, 1); printf("saved %s\n%s\n", argv[2], note); return 0;
}
static int body_head_main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: katana body head <body.glb> <head.glb> <out.glb>   puts a head made on its own (more detail) on a standing figure (docs/body/models.md)\n"); return 2; }
    StAsk a; StGot g; memset(&a, 0, sizeof a); memset(&g, 0, sizeof g); a.id = "head"; a.spec = "{}"; a.out = argv[2]; a.seed = 1; char note[300] = "";
    bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 1; }
    rf_head(argv[0], argv[1], argv[2], note, sizeof note); bd_end(&g, 1); printf("saved %s\n%s\n", argv[2], note); return 0;
}
static int body_rig_main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: katana body rig <piece.glb> <out.glb> [woman]   puts our skeleton on a standing figure without one (docs/body/models.md)\n"); return 2; }
    StAsk a; StGot g; memset(&a, 0, sizeof a); memset(&g, 0, sizeof g); a.id = "rig"; a.spec = "{}"; a.out = argv[1]; a.seed = 1; char note[300] = "";
    bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 1; }
    rf_rig(argv[0], argv[1], argc > 2 && !strcmp(argv[2], "woman"), note, sizeof note); bd_end(&g, 1); printf("saved %s\n%s\n", argv[1], note); return 0;
}
