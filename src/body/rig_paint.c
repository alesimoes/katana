/* ---------- body/rig_paint.c: conserto da cor na propria textura da peca, ponto a ponto (docs/body/models.md) ----------
 * Trocar a cor de triangulos inteiros deixa remendos facetados. Aqui cada triangulo marcado e pintado dentro da imagem, com a cor passando de um vertice
 * ao outro; o que precisa de pontos novos (a malha que fecha um buraco) ganha um lugar livre na mesma imagem. */
typedef struct { RgbaImg im; double *uv; int f, n, img, dirty; char *own; } RfAtlas;      /* f, n: pontos da parte; img: qual imagem do arquivo; own: pontos da imagem que algum triangulo usa */
/* chama o corpo para cada ponto da imagem do triangulo T (e ate `pad` pontos em volta, se de ninguem); w: pesos dos cantos, at: o indice do ponto */
#define RF_TEXELS(A, T, pad, ...) { const int *q_ = (T); double U_[3], V_[3]; for (int e_ = 0; e_ < 3; e_++) { U_[e_] = (A)->uv[2 * (q_[e_] - (A)->f)] * (A)->im.w; V_[e_] = (A)->uv[2 * (q_[e_] - (A)->f) + 1] * (A)->im.h; } \
    const double D_ = (U_[1] - U_[0]) * (V_[2] - V_[0]) - (U_[2] - U_[0]) * (V_[1] - V_[0]); if (fabs(D_) > 1e-9) { \
    const int x0_ = (int)bd_clamp(floor(fmin(U_[0], fmin(U_[1], U_[2])) - (pad)), 0, (A)->im.w - 1), x1_ = (int)bd_clamp(ceil(fmax(U_[0], fmax(U_[1], U_[2])) + (pad)), 0, (A)->im.w - 1), y0_ = (int)bd_clamp(floor(fmin(V_[0], fmin(V_[1], V_[2])) - (pad)), 0, (A)->im.h - 1), y1_ = (int)bd_clamp(ceil(fmax(V_[0], fmax(V_[1], V_[2])) + (pad)), 0, (A)->im.h - 1); \
    for (int y_ = y0_; y_ <= y1_; y_++) for (int x_ = x0_; x_ <= x1_; x_++) { const double a_ = x_ + .5 - U_[0], b_ = y_ + .5 - V_[0]; double w[3]; w[1] = (a_ * (V_[2] - V_[0]) - (U_[2] - U_[0]) * b_) / D_; w[2] = ((U_[1] - U_[0]) * b_ - a_ * (V_[1] - V_[0])) / D_; w[0] = 1 - w[1] - w[2]; \
        const size_t at = (size_t)y_ * (A)->im.w + x_; const int in_ = w[0] >= 0 && w[1] >= 0 && w[2] >= 0; if (!in_) { if (!((pad) > 0) || (A)->own[at]) continue; double s_ = 0; for (int e_ = 0; e_ < 3; e_++) { w[e_] = fmax(w[e_], 0); s_ += w[e_]; } for (int e_ = 0; e_ < 3; e_++) w[e_] /= s_; } __VA_ARGS__ } } }
static int rf_atlas(const RfMesh *M, int q, const char *tmp, RfAtlas *a) {
    memset(a, 0, sizeof *a); const BdJ *at = bj_get(M->part[q].prim, "attributes"); if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &a->im)) return 0; int nu = 0; a->uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu); a->f = M->part[q].first; a->n = M->part[q].count;
    const BdJ *bt = bj_get(bj_get(bj_at(bj_get(M->g->root, "materials"), bj_i(M->part[q].prim, "material", -1)), "pbrMetallicRoughness"), "baseColorTexture"); a->img = bj_i(bj_at(bj_get(M->g->root, "textures"), bj_i(bt, "index", -1)), "source", -1);
    a->own = BD_NEW(char, (size_t)a->im.w * a->im.h); for (int i = 0; i < M->nt; i++) { const int *t = M->tri + 3 * i; if (t[0] >= a->f && t[0] < a->f + a->n) RF_TEXELS(a, t, 0, { a->own[at] = 1; }) }
    return nu == a->n;
}
static void rf_png(BdBuf *o, const uint8_t *px, int ch, int W, int H) {      /* px: ch bytes por ponto (3 ou 4; sai sem transparencia) */
    const size_t row = (size_t)W * 3, sz = (row + 1) * (size_t)H; uint8_t *raw = BD_NEW(uint8_t, sz);
    for (int y = 0; y < H; y++) { uint8_t *d = raw + (size_t)y * (row + 1); const uint8_t *s = px + (size_t)ch * (size_t)y * W; d[0] = 2; for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) d[1 + 3 * x + c] = (uint8_t)(s[ch * x + c] - (y ? s[ch * x + c - (long)ch * W] : 0)); }      /* filtro: diferenca para a linha de cima */
    CyBuf z = {0}; cy_compress(&z, raw, sz, CYZ_ZLIB); BdBuf Z = {0}, h = {0}, e = {0}; bb_put(&Z, z.p, z.n); cy_free(&z); const unsigned char ih[13] = {(unsigned char)(W >> 24), (unsigned char)(W >> 16), (unsigned char)(W >> 8), (unsigned char)W, (unsigned char)(H >> 24), (unsigned char)(H >> 16), (unsigned char)(H >> 8), (unsigned char)H, 8, 2, 0, 0, 0};
    bb_put(&h, ih, 13); bb_put(o, "\x89PNG\r\n\x1a\n", 8); bd_png_chunk(o, "IHDR", &h); bd_png_chunk(o, "IDAT", &Z); bd_png_chunk(o, "IEND", &e); bd_free(raw); bd_free(Z.p); bd_free(h.p);
}
static void rf_atlas_end(BdGlb *g, RfAtlas *a) {      /* grava a imagem de volta, se mudou */
    BdJ *im = bj_at(bj_get(g->root, "images"), a->img);
    if (a->dirty && im) { BdBuf o = {0}; rf_png(&o, a->im.rgba, 4, a->im.w, a->im.h); bj_set(im, "bufferView", bj_num(bd_view_add(g, o.p, o.n, 0))); bj_set(im, "mimeType", bj_str("image/png")); bd_free(o.p); }
    free(a->im.rgba); bd_free(a->uv); bd_free(a->own); memset(a, 0, sizeof *a);
}
static double rf_grain(size_t i) { unsigned h = (unsigned)i * 2654435761u; h ^= h >> 15; h *= 0x5bd1e995u; h ^= h >> 13; return (h & 1023) / 511.5 - 1; }
/* tinta por ponto da malha: a cor (0..255), quanto cobre (0..1) e, com lim > -90, so o que na imagem for mais claro que lim (log) */
typedef struct { float c[3], k; } RfInk;
static void rf_ink(RfAtlas *a, const RfMesh *M, const RfInk *ink, double lim, double grain) {
    for (int i = 0; i < M->nt; i++) { const int *t = M->tri + 3 * i; if (t[0] < a->f || t[0] >= a->f + a->n || ink[t[0]].k + ink[t[1]].k + ink[t[2]].k <= 0) continue;
        RF_TEXELS(a, t, 2, { uint8_t *p = a->im.rgba + 4 * at; double k = 0, c[3] = {0, 0, 0}, s = 0; for (int e = 0; e < 3; e++) { const RfInk *q = ink + t[e]; k += w[e] * q->k; const double m = w[e] * fmax(q->k, .001); s += m; for (int z = 0; z < 3; z++) c[z] += m * q->c[z]; }
            if (lim > -90) k *= bd_smooth(lim - .25, lim + .1, log((.3 * p[0] + .6 * p[1] + .1 * p[2] + 4) / 255)); if (k <= 0) continue; const double g = 1 + grain * rf_grain(at); for (int z = 0; z < 3; z++) p[z] = (uint8_t)bd_clamp(p[z] + k * (g * c[z] / s - p[z]) + .5, 0, 255); a->dirty = 1; })
    }
}
/* grade de pontos, para achar o mais perto sem olhar todos */
typedef struct { double cell; const BdV *p; int *head, *next; } RfGrid;
enum { RF_GH = 1 << 17 };
static RfGrid rf_grid(const BdV *p, const char *on, int n, double cell) { RfGrid g = {cell, p, BD_NEW(int, RF_GH), BD_NEW(int, n)}; for (int i = 0; i < RF_GH; i++) g.head[i] = -1; for (int v = 0; v < n; v++) if (on[v]) { const unsigned c = rf_cell((int)floor(p[v].x / cell), (int)floor(p[v].y / cell), (int)floor(p[v].z / cell), RF_GH - 1); g.next[v] = g.head[c]; g.head[c] = v; } return g; }
static void rf_grid_free(RfGrid *g) { bd_free(g->head); bd_free(g->next); }
/* soma e conta os pontos a menos de r (r <= cell): quantos sao de cada marca */
static void rf_grid_count(const RfGrid *g, BdV q, double r, const char *mark, int n[3]) { const int X = (int)floor(q.x / g->cell), Y = (int)floor(q.y / g->cell), Z = (int)floor(q.z / g->cell); n[0] = n[1] = n[2] = 0; for (int z = -1; z < 2; z++) for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) for (int v = g->head[rf_cell(X + x, Y + y, Z + z, RF_GH - 1)]; v >= 0; v = g->next[v]) if ((int)floor(g->p[v].x / g->cell) == X + x && (int)floor(g->p[v].y / g->cell) == Y + y && (int)floor(g->p[v].z / g->cell) == Z + z && bv_dist(g->p[v], q) < r) n[(int)mark[v]]++; }
/* espalha a cor de quem tem (k 1) para quem falta (k 0, so onde need), de vizinho em vizinho, e alisa so o que foi espalhado */
static void rf_flow(const RfMesh *M, const int *weld, int nu, RfInk *u, const char *need, int times) {
    float (*s)[4] = (float (*)[4])BD_NEW(float, 4 * (size_t)nu); char *got = BD_NEW(char, nu); for (int i = 0; i < nu; i++) got[i] = u[i].k > 0;
    for (int it = 0, left = times; left > 0 && it < 600; it++) { memset(s, 0, sizeof(float) * 4 * (size_t)nu); int any = 0;
        for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { const int a = weld[M->tri[3 * t + e]], b = weld[M->tri[3 * t + (e + 1) % 3]]; if (a == b) continue; for (int z = 0; z < 2; z++) { const int x = z ? b : a, y = z ? a : b; if (!need[x] || !got[y]) continue; for (int c = 0; c < 3; c++) s[x][c] += u[y].c[c]; s[x][3]++; } }
        for (int i = 0; i < nu; i++) if (s[i][3] > 0) { for (int c = 0; c < 3; c++) u[i].c[c] = s[i][c] / s[i][3]; if (!got[i]) got[i] = 1, any = 1; } if (!any) left--; }
    for (int i = 0; i < nu; i++) if (need[i] && got[i]) u[i].k = 1; bd_free(s); bd_free(got);
}
static void rf_ink_at(const RfAtlas *a, int v, float c[3]) { const int x = (int)(bd_clamp(a->uv[2 * (v - a->f)], 0, .9999) * a->im.w), y = (int)(bd_clamp(a->uv[2 * (v - a->f) + 1], 0, .9999) * a->im.h); const uint8_t *p = a->im.rgba + 4 * ((size_t)y * a->im.w + x); for (int k = 0; k < 3; k++) c[k] = p[k]; }

/* pele que aparece entre os fios, no alto e atras da cabeca. So com cabelo bem diferente da pele; quem esta cercado de cabelo toma a cor dele, ponto a ponto da
 * imagem (um ponto claro menor que um triangulo tambem). Careca fica careca, e a nuca raspada tambem */
static void rf_crown(const RfMesh *M, RfAtlas *a, const RfTones *tn, double s, BdV t, BdV c, double top, double H) {
    const double far_ = fmax(fabs(tn->hair[0] - tn->skin[0]) / .10, fabs(tn->hair[1] - tn->skin[1]) / .12); if (!tn->two || (far_ < 2 && tn->hair[2] - tn->skin[2] > -1)) return;
    const double lim = tn->hair[2] + .35 * (tn->skin[2] - tn->hair[2]); char *on = BD_NEW(char, M->nv), *mark = BD_NEW(char, M->nv); BdV *P = BD_NEW(BdV, M->nv); int ng = 0, nb = 0;
    for (int v = a->f; v < a->f + a->n; v++) { const BdV p = P[v] = bv_add(bv_mul(M->p[v], s), t); if (p.y < top - .105 * H || p.z > c.z + .04 * H - (top - p.y) * .6) continue; on[v] = 1; mark[v] = tn->f[v][2] > lim ? 2 : 1; if (mark[v] == 2) nb++; else ng++; }
    if (ng > 200) {
        const double r = .011 * H; RfGrid g = rf_grid(P, on, M->nv, r); BdV *up = BD_NEW(BdV, M->nv); int nu = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu); RfInk *u = BD_NEW(RfInk, nu), *ink = BD_NEW(RfInk, M->nv); char *need = BD_NEW(char, nu);
        for (int v = 0; v < M->nv; v++) if (on[v]) { const int k = weld[v]; if (mark[v] == 1 && tn->f[v][2] < tn->hair[2] + .2) { rf_ink_at(a, v, u[k].c); u[k].k = 1; } else need[k] = 1; } for (int k = 0; k < nu; k++) if (need[k]) u[k].k = 0;
        rf_flow(M, weld, nu, u, need, 6);
        for (int v = 0; v < M->nv; v++) { if (!on[v]) continue; const int k = weld[v]; if (u[k].k > 0) memcpy(ink[v].c, u[k].c, sizeof ink[v].c); else { const float h = expf((float)tn->hair[2]) * 255; ink[v].c[0] = h; ink[v].c[1] = h * (float)tn->hair[0]; ink[v].c[2] = h * (float)tn->hair[1]; }
            int n[3]; rf_grid_count(&g, P[v], r, mark, n); const double here = (double)n[1] / (n[1] + n[2] + 1e-9); ink[v].k = (float)bd_smooth(.45, .65, here); if (nb < ng && top - P[v].y < .045 * H && P[v].z < c.z + .015 * H - (top - P[v].y) * .3) ink[v].k = 1; }
        rf_ink(a, M, ink, lim, .18); rf_grid_free(&g); bd_free(up); bd_free(weld); bd_free(u); bd_free(ink); bd_free(need);
    }
    bd_free(on); bd_free(mark); bd_free(P);
}
/* o que o desenho nao mostra (nuca, costas do busto) sai da rede sem cor de pele: toma a da pele boa da frente, na mesma altura, em media (sem emenda nem degrau) */
static void rf_nape(const RfMesh *M, RfAtlas *a, const char *skin, const RfTones *tn, double s, BdV t, BdV c, double top, double H) {
    const double chin = top - .128 * H; int *good = BD_NEW(int, 2000), ng = 0, all = 0, back = 0, pale = 0; char *ok = BD_NEW(char, M->nv), *bad = BD_NEW(char, M->nv);
    for (int v = a->f; v < a->f + a->n; v++) {
        if (skin[v] != 1) continue; const BdV p = bv_add(bv_mul(M->p[v], s), t); const double off = fmax(fabs(tn->f[v][0] - tn->skin[0]) / .10, fabs(tn->f[v][1] - tn->skin[1]) / .13), dark = tn->f[v][2] - tn->skin[2];
        if (p.y < chin && M->n[v].z > .25 && off < .8 && dark > -.35 && dark < .3) { ok[v] = 1; all++; }
        else if ((p.y < chin && p.z < c.z + .02 * H) || (p.y < chin + .05 * H && p.z < c.z - .01 * H && fabs(p.x - c.x) < .045 * H)) bad[v] = off > 1 || dark < -.8 || dark > .35 || M->n[v].z < -.1;
        if (M->n[v].z > -.1 || p.z > c.z - .01 * H || fabs(p.x - c.x) > .045 * H || p.y > chin + .05 * H || p.y < chin - .07 * H) continue; back++; pale += tn->f[v][0] > tn->skin[0] + .1 && tn->f[v][1] > tn->skin[1] + .13 && tn->f[v][2] > tn->skin[2] - .4;
    }
    if (all >= 60 && pale >= back / 6) {      /* a nuca que saiu com cor fica como esta */
        float (*gc)[3] = (float (*)[3])BD_NEW(float, 6000); for (int v = 0, k = 0; v < M->nv && ng < 2000; v++) if (ok[v] && k++ % (all / 2000 + 1) == 0) { rf_ink_at(a, v, gc[ng]); good[ng++] = v; }
        BdV *up = BD_NEW(BdV, M->nv); int nu = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu), *deg = BD_NEW(int, nu); float *k = BD_NEW(float, nu), *q = BD_NEW(float, nu); char *may = BD_NEW(char, nu); for (int v = 0; v < M->nv; v++) if (skin[v] == 1) { may[weld[v]] = 1; if (bad[v]) k[weld[v]] = 1; }
        float *k0 = BD_NEW(float, nu); memcpy(k0, k, sizeof(float) * (size_t)nu);      /* a borda do que se pinta some aos poucos na pele boa */
        for (int it = 0; it < 10; it++) { memset(q, 0, sizeof(float) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu); for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; q[x] += k[y]; q[y] += k[x]; deg[x]++; deg[y]++; } for (int u = 0; u < nu; u++) if (deg[u] && may[u]) k[u] = fmaxf(k0[u], .5f * k[u] + .5f * q[u] / (float)deg[u]); }
        RfInk *ink = BD_NEW(RfInk, M->nv); const double w2 = 2 * pow(.012 * H, 2);
        for (int v = a->f; v < a->f + a->n; v++) { ink[v].k = (float)bd_smooth(.02, .9, k[weld[v]]); if (!(k[weld[v]] > .01)) continue; const BdV m = bv_add(bv_mul(M->p[v], s), t); double sum = 0, cc[3] = {0, 0, 0}, near_ = 1e18; double d[2000];
            for (int i = 0; i < ng; i++) { const BdV g = bv_add(bv_mul(M->p[good[i]], s), t); const double x = g.y - m.y, b = fabs(g.x - c.x) - fabs(m.x - c.x); d[i] = x * x + .5 * b * b; near_ = fmin(near_, d[i]); }
            for (int i = 0; i < ng; i++) { const double w = exp(-(d[i] - near_) / w2); sum += w; for (int z = 0; z < 3; z++) cc[z] += w * gc[i][z]; } for (int z = 0; z < 3; z++) ink[v].c[z] = (float)(cc[z] / sum); }
        rf_ink(a, M, ink, -99, .012); bd_free(ink); bd_free(k); bd_free(k0); bd_free(q); bd_free(may); bd_free(deg); bd_free(up); bd_free(weld); bd_free(gc);
    }
    bd_free(ok); bd_free(bad); bd_free(good);
}
static void rf_ink_uv(const RfAtlas *a, double u, double v, float c[3]) { const double x = bd_clamp(u * a->im.w - .5, 0, a->im.w - 1.001), y = bd_clamp(v * a->im.h - .5, 0, a->im.h - 1.001); const int X = (int)x, Y = (int)y; const double fx = x - X, fy = y - Y; const uint8_t *p = a->im.rgba + 4 * ((size_t)Y * a->im.w + X), *q = p + 4 * (size_t)a->im.w; for (int k = 0; k < 3; k++) c[k] = (float)((1 - fy) * ((1 - fx) * p[k] + fx * p[4 + k]) + fy * ((1 - fx) * q[k] + fx * q[4 + k])); }
/* vista de um lado, com profundidade: o que esta mais para fora ganha. h: altura (-1e9: nada), c: cor */
typedef struct { int w, h; double u0, v0, e; float *z, (*c)[3]; } RfView;
static RfView rf_view(double u0, double v0, double u1, double v1, double e) { RfView V = {(int)ceil((u1 - u0) / e) + 2, (int)ceil((v1 - v0) / e) + 2, u0, v0, e, NULL, NULL}; const int n = V.w * V.h; V.z = BD_NEW(float, n); V.c = (float (*)[3])BD_NEW(float, 3 * (size_t)n); for (int i = 0; i < n; i++) V.z[i] = -1e9f; return V; }
static void rf_view_tri(RfView *V, const double q[3][3], const RfAtlas *a, const int *t) {
    const double D = (q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (q[1][1] - q[0][1]); if (fabs(D) < 1e-14) return;
    const int x0 = (int)bd_clamp(floor((fmin(q[0][0], fmin(q[1][0], q[2][0])) - V->u0) / V->e), 0, V->w - 1), x1 = (int)bd_clamp(ceil((fmax(q[0][0], fmax(q[1][0], q[2][0])) - V->u0) / V->e), 0, V->w - 1), y0 = (int)bd_clamp(floor((fmin(q[0][1], fmin(q[1][1], q[2][1])) - V->v0) / V->e), 0, V->h - 1), y1 = (int)bd_clamp(ceil((fmax(q[0][1], fmax(q[1][1], q[2][1])) - V->v0) / V->e), 0, V->h - 1);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const double X = V->u0 + x * V->e - q[0][0], Y = V->v0 + y * V->e - q[0][1], w1 = (X * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * Y) / D, w2 = ((q[1][0] - q[0][0]) * Y - X * (q[1][1] - q[0][1])) / D, w0 = 1 - w1 - w2; if (w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6) continue;
        const int i = y * V->w + x; const double z = w0 * q[0][2] + w1 * q[1][2] + w2 * q[2][2]; if (z <= V->z[i]) continue; V->z[i] = (float)z; if (a) { const double *p0 = a->uv + 2 * (t[0] - a->f), *p1 = a->uv + 2 * (t[1] - a->f), *p2 = a->uv + 2 * (t[2] - a->f); rf_ink_uv(a, w0 * p0[0] + w1 * p1[0] + w2 * p2[0], w0 * p0[1] + w1 * p1[1] + w2 * p2[1], V->c[i]); } }
}
static void rf_view_free(RfView *V) { bd_free(V->z); bd_free(V->c); }
static double rf_view_tap(const RfView *V, double u, double v, float c[3]) { const double x = bd_clamp((u - V->u0) / V->e, 0, V->w - 1.001), y = bd_clamp((v - V->v0) / V->e, 0, V->h - 1.001); const int X = (int)x, Y = (int)y; double s = 0, z = 0, o[3] = {0, 0, 0}; for (int k = 0; k < 4; k++) { const int i = (Y + k / 2) * V->w + X + k % 2; const double w = (k % 2 ? x - X : 1 - x + X) * (k / 2 ? y - Y : 1 - y + Y) + 1e-9; if (V->z[i] < -1e8f) continue; s += w; z += w * V->z[i]; if (c) for (int e = 0; e < 3; e++) o[e] += w * V->c[i][e]; } if (!(s > 0)) return -1e9; if (c) for (int e = 0; e < 3; e++) c[e] = (float)(o[e] / s); return z / s; }
static double rf_rim(const BdV *s, int n, BdV p) { double o = 1e9; for (int i = 0; i < n; i++) { const BdV d = bv_sub(s[2 * i + 1], s[2 * i]); o = fmin(o, bv_dist(p, bv_mad(s[2 * i], d, bd_clamp(bv_dot(bv_sub(p, s[2 * i]), d) / fmax(bv_dot(d, d), 1e-18), 0, 1)))); } return o; }
/* a tampa de um buraco da tranca (rf_darn) era um leque liso, uma cor por triangulo. Aqui ela copia a propria tranca: vista de frente para o buraco, o trecho
 * inteiro mais parecido, adiante ou atras ao longo do fio, da a cor e o relevo; na beira a tampa encosta no que ja existe. hole: o buraco de cada triangulo
 * de D; kh: a tranca que fica. Devolve a textura (uma imagem nova) ou -1 */
static int rf_mend(BdGlb *g, const RfMesh *C, const RfAtlas *at, const RfMesh *D, const int *hole, int nh, const char *kh, double s, BdV t, double low, double H, int mat, BdJ *prims) {
    if (!D->nt) return -1; enum { WIDE = 1024, TALL = 4096 }; const double e = .0004 * H, L = .0024 * H; BdV *P = BD_NEW(BdV, C->nv); for (int v = 0; v < C->nv; v++) P[v] = bv_add(bv_mul(C->p[v], s), t); uint8_t *px = BD_NEW(uint8_t, 3 * (size_t)WIDE * TALL); int row = 0, n = 0, cap = 4096; double *X = BD_NEW(double, 3 * cap), *N = BD_NEW(double, 3 * cap), *U = BD_NEW(double, 2 * cap);
    for (int h = 0; h < nh; h++) {
        int k = 0, nv = 0, room; for (int i = 0; i < D->nt; i++) k += hole[i] == h; if (!k) continue; room = 64 * k + 3000; int *T = BD_NEW(int, 3 * room), *from = BD_NEW(int, room); BdV *Q = BD_NEW(BdV, room), *nn = BD_NEW(BdV, room), bn = bv(0, 0, 0); char *rim = BD_NEW(char, room); k = 0;
        for (int i = 0; i < D->nt; i++) if (hole[i] == h) { for (int z = 0; z < 3; z++) { const int v = D->tri[3 * i + z]; int j = 0; while (j < nv && from[j] != v) j++; if (j == nv) { from[nv] = v; Q[nv++] = P[v]; } T[3 * k + z] = j; } bn = bv_add(bn, bv_cross(bv_sub(Q[T[3 * k + 1]], Q[T[3 * k]]), bv_sub(Q[T[3 * k + 2]], Q[T[3 * k]]))); k++; }
        const int given = nv; BdV *seg = BD_NEW(BdV, 6 * k); int *sv = BD_NEW(int, 3 * k), ns = 0; for (int i = 0; i < k; i++) for (int z = 0; z < 3; z++) { const int a = T[3 * i + z], b = T[3 * i + (z + 1) % 3]; int twin = 0; for (int j = 0; j < k && !twin; j++) for (int f = 0; f < 3; f++) twin |= T[3 * j + f] == b && T[3 * j + (f + 1) % 3] == a; if (!twin) { seg[2 * ns] = Q[a]; seg[2 * ns + 1] = Q[b]; sv[ns++] = from[a]; } }
        BdV mid = bv(0, 0, 0); for (int i = 0; i < nv; i++) mid = bv_mad(mid, Q[i], 1. / nv); double ext = 0; for (int i = 0; i < nv; i++) ext = fmax(ext, 2 * bv_dist(Q[i], mid)); bn = bv_norm(bn);
        /* para onde corre o fio: o eixo maior da tranca em volta */
        double K[6] = {0}; BdV m = bv(0, 0, 0); int c = 0; const double rad = fmax(.035 * H, .8 * ext); for (int q = 0; q < 2; q++) { for (int i = 0; i < C->nt; i++) if (kh[i]) { const BdV p = P[C->tri[3 * i]]; if (p.y > low || bv_dist(p, mid) > rad) continue; if (!q) { m = bv_add(m, p); c++; } else { const BdV d = bv_sub(p, m); K[0] += d.x * d.x; K[1] += d.x * d.y; K[2] += d.x * d.z; K[3] += d.y * d.y; K[4] += d.y * d.z; K[5] += d.z * d.z; } } if (!q && c) m = bv_mul(m, 1. / c); }
        BdV ax = bv(.3, -.8, .5); for (int it = 0; it < 80; it++) { const BdV d = bv(K[0] * ax.x + K[1] * ax.y + K[2] * ax.z, K[1] * ax.x + K[3] * ax.y + K[4] * ax.z, K[2] * ax.x + K[4] * ax.y + K[5] * ax.z); if (bv_len(d) < 1e-15) break; ax = bv_norm(d); } ax = bv_mad(ax, bn, -bv_dot(ax, bn)); if (bv_len(ax) < .2) ax = bv_cross(bn, fabs(bn.y) < .9 ? bv(0, 1, 0) : bv(1, 0, 0)); ax = bv_norm(ax); const BdV cr = bv_cross(bn, ax);
        #define RF_UVW(p, o) { const BdV d_ = bv_sub(p, mid); (o)[0] = bv_dot(d_, ax); (o)[1] = bv_dot(d_, cr); (o)[2] = bv_dot(d_, bn); }
        double u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9; for (int i = 0; i < nv; i++) { double o[3]; RF_UVW(Q[i], o) u0 = fmin(u0, o[0]); u1 = fmax(u1, o[0]); v0 = fmin(v0, o[1]); v1 = fmax(v1, o[1]); }
        const double far_ = 1.3 * (u1 - u0) + .03 * H, side = .02 * H; RfView own = rf_view(u0, v0, u1, v1, 2 * e), src = rf_view(u0 - far_, v0 - side, u1 + far_, v1 + side, e);
        for (int i = 0; i < k; i++) { double q[3][3]; for (int z = 0; z < 3; z++) RF_UVW(Q[T[3 * i + z]], q[z]) rf_view_tri(&own, q, NULL, NULL); }
        for (int i = 0; i < C->nt; i++) { if (!kh[i]) continue; const int *w = C->tri + 3 * i; if (P[w[0]].y > low || bv_dist(P[w[0]], mid) > ext + far_) continue; if (bv_dot(bv_cross(bv_sub(P[w[1]], P[w[0]]), bv_sub(P[w[2]], P[w[0]])), bn) <= 0) continue; double q[3][3]; for (int z = 0; z < 3; z++) RF_UVW(P[w[z]], q[z]) if (fabs(q[0][2]) > .045 * H) continue; for (int a = 0; a < C->np; a++) if (at[a].uv && w[0] >= at[a].f && w[0] < at[a].f + at[a].n) { rf_view_tri(&src, q, &at[a], w); break; } }
        /* o deslocamento em que ha tranca inteira e de forma parecida */
        double su = 0, sw = 0, best = 1e18, lift = 0; for (int a = -30; a <= 30; a++) for (int b = -4; b <= 4; b++) { const double du = a / 30. * far_, dv = b / 4. * side; if (fabs(du) < .35 * (u1 - u0) + .004 * H) continue; double s1 = 0, s2 = 0; int got = 0, all = 0; for (int y = 0; y < own.h; y += 2) for (int x = 0; x < own.w; x += 2) { const double z = own.z[y * own.w + x]; if (z < -1e8) continue; all++; const double w = rf_view_tap(&src, own.u0 + x * own.e + du, own.v0 + y * own.e + dv, NULL); if (w < -1e8) continue; got++; s1 += w - z; s2 += (w - z) * (w - z); } if (got < 8) continue; s1 /= got; const double sd = sqrt(fmax(0, s2 / got - s1 * s1)), cost = sd + .15 * fabs(s1 - .004 * H) + .03 * fabs(du) + .1 * fabs(dv) + .06 * H * (1 - (double)got / all); if (cost < best) { best = cost; su = du; sw = dv; lift = s1; } }
        const int found = best < 1e17;      /* relevo: so a diferenca, menos onde o trecho combina pouco; a cor vai sempre */
        if (getenv("RF_DBG")) fprintf(stderr, "hole %d: %d triangles, %.0f x %.0f mm, copy from %.0f %.0f mm, cost %.1f mm, lift %.1f mm\n", h, k, 1000 * (u1 - u0), 1000 * (v1 - v0), 1000 * su, 1000 * sw, found ? 1000 * best : -1, 1000 * lift);
        /* parte as arestas compridas, sempre a mesma nos dois lados */
        for (int pass = 0; pass < 7; pass++) { const int k0 = k; int cut = 0, hs = 1; while (hs < 8 * k) hs *= 2; int *hk = BD_NEW(int, 3 * hs); for (int i = 0; i < hs; i++) hk[3 * i] = -1;
            for (int i = 0; i < k0; i++) { int w[3], d[3]; memcpy(w, T + 3 * i, sizeof w); for (int z = 0; z < 3; z++) { const int a = w[z], b = w[(z + 1) % 3]; d[z] = -1; if (bv_dist(Q[a], Q[b]) <= L) continue; const int lo = a < b ? a : b, hi = a < b ? b : a; unsigned q = rf_cell(lo, hi, 0, hs - 1); while (hk[3 * q] >= 0 && (hk[3 * q] != lo || hk[3 * q + 1] != hi)) q = (q + 1) & (hs - 1); if (hk[3 * q] < 0) { if (nv == room) continue; hk[3 * q] = lo; hk[3 * q + 1] = hi; hk[3 * q + 2] = nv; Q[nv++] = bv_lerp(Q[lo], Q[hi], .5); } d[z] = hk[3 * q + 2]; }
                const int nd = (d[0] >= 0) + (d[1] >= 0) + (d[2] >= 0); if (!nd || k + nd > room) { if (nd) continue; continue; } cut++; int o = 0; int R[12];
                if (nd == 3) { const int r3[12] = {w[0], d[0], d[2], d[0], w[1], d[1], d[2], d[1], w[2], d[0], d[1], d[2]}; memcpy(R, r3, sizeof R); }
                else if (nd == 1) { while (d[o] < 0) o++; const int a = w[o], b = w[(o + 1) % 3], f = w[(o + 2) % 3], r1[6] = {a, d[o], f, d[o], b, f}; memcpy(R, r1, sizeof r1); }
                else { while (d[o] >= 0) o++; const int a = w[o], b = w[(o + 1) % 3], f = w[(o + 2) % 3], x = d[(o + 1) % 3], y = d[(o + 2) % 3], r2[9] = {x, f, y, a, b, x, a, x, y}; memcpy(R, r2, sizeof r2); }
                memcpy(T + 3 * i, R, 3 * sizeof(int)); memcpy(T + 3 * k, R + 3, 3 * (size_t)nd * sizeof(int)); k += nd; }
            bd_free(hk); if (!cut) break; }
        const double fit = fmin(1, fmin((WIDE - 4) * e / (u1 - u0), 1)); const int rw = (int)ceil((u1 - u0) * fit / e) + 4; int rh = (int)ceil((v1 - v0) * fit / e) + 4; if (row + rh > TALL) { row = 0; rh = rh > TALL ? TALL : rh; }
        for (int y = 0; y < rh; y++) for (int x = 0; x < rw && x < WIDE; x++) { const double u = u0 + (x - 1.5) * e / fit, v = v0 + (y - 1.5) * e / fit; BdV p = bv_mad(bv_mad(mid, ax, u), cr, v); double b2 = 1e18; int nb = 0; for (int i = 0; i < ns; i++) { double o[3]; RF_UVW(seg[2 * i], o) const double d = pow(o[0] - u, 2) + pow(o[1] - v, 2); if (d < b2) { b2 = d; nb = i; } } float rc[3] = {0, 0, 0}, cc[3]; for (int a = 0; a < C->np; a++) if (at[a].uv && sv[nb] >= at[a].f && sv[nb] < at[a].f + at[a].n) rf_ink_at(&at[a], sv[nb], rc); (void)p;
            const double z = found ? rf_view_tap(&src, u + su, v + sw, cc) : -1e9; const double b = z < -1e8 ? 0 : bd_smooth(0, .0035 * H, sqrt(b2)); uint8_t *o = px + 3 * ((size_t)(row + y) * WIDE + x); for (int q = 0; q < 3; q++) o[q] = (uint8_t)bd_clamp((1 - b) * rc[q] + b * (z < -1e8 ? 0 : cc[q]) + .5, 0, 255); }
        double *uv = BD_NEW(double, 2 * nv), *rd = BD_NEW(double, nv), deep = 1e-6; for (int i = given; i < nv; i++) { rd[i] = rf_rim(seg, ns, Q[i]); deep = fmax(deep, rd[i]); } const double dome = fmin(.7 * deep, .009 * H);      /* a tampa reta passava por dentro da tranca: ela arredonda para fora, como o fio */
        for (int i = 0; i < nv; i++) { double o[3]; RF_UVW(Q[i], o) uv[2 * i] = (1.5 + (o[0] - u0) * fit / e + .5) / WIDE; uv[2 * i + 1] = row + 2 + (o[1] - v0) * fit / e; const double r = rd[i], q = 1 - fmin(1, r / deep); rim[i] = r < 1e-7; if (rim[i]) continue; Q[i] = bv_mad(Q[i], bn, dome * sqrt(1 - q * q)); if (!found) continue; const double z = rf_view_tap(&src, o[0] + su, o[1] + sw, NULL); if (z > -1e8) Q[i] = bv_mad(Q[i], bn, bd_smooth(0, .008 * H, r) * bd_clamp(z - o[2] - lift, -.004 * H, .004 * H) * (.4 + .6 * bd_smooth(.016 * H, .005 * H, best))); } row += rh;
        for (int i = 0; i < k; i++) { const BdV z = bv_cross(bv_sub(Q[T[3 * i + 1]], Q[T[3 * i]]), bv_sub(Q[T[3 * i + 2]], Q[T[3 * i]])); for (int q = 0; q < 3; q++) nn[T[3 * i + q]] = bv_add(nn[T[3 * i + q]], z); }
        while (n + 3 * k > cap) { cap *= 2; X = bd_realloc(X, sizeof(double) * 3 * (size_t)cap); N = bd_realloc(N, sizeof(double) * 3 * (size_t)cap); U = bd_realloc(U, sizeof(double) * 2 * (size_t)cap); }
        for (int i = 0; i < 3 * k; i++, n++) { const int v = T[i]; BdV z = bv_norm(nn[v]); if (v < given && bv_dot(C->n[from[v]], z) > 0) z = C->n[from[v]]; X[3 * n] = Q[v].x; X[3 * n + 1] = Q[v].y; X[3 * n + 2] = Q[v].z; N[3 * n] = z.x; N[3 * n + 1] = z.y; N[3 * n + 2] = z.z; U[2 * n] = uv[2 * v]; U[2 * n + 1] = uv[2 * v + 1]; }
        #undef RF_UVW
        bd_free(uv); bd_free(rd); bd_free(T); bd_free(from); bd_free(Q); bd_free(nn); bd_free(rim); bd_free(seg); bd_free(sv); rf_view_free(&own); rf_view_free(&src);
    }
    int tall = 64; while (tall < row) tall *= 2; for (int i = 0; i < n; i++) U[2 * i + 1] /= tall; BdBuf o = {0}; rf_png(&o, px, 3, WIDE, tall); BdJ *im = bj_new(BJ_OBJ), *tx = bj_new(BJ_OBJ); bj_set(im, "bufferView", bj_num(bd_view_add(g, o.p, o.n, 0))); bj_set(im, "mimeType", bj_str("image/png")); bj_set(im, "name", bj_str("hair_patch")); BdJ *ims = bj_need(g->root, "images", BJ_ARR), *txs = bj_need(g->root, "textures", BJ_ARR); bj_push(ims, im); bj_set(tx, "source", bj_num(ims->nv - 1)); bj_push(txs, tx); bd_free(o.p); bd_free(px);
    double *ix = BD_NEW(double, n); for (int i = 0; i < n; i++) ix[i] = i; BdJ *pr = bj_push(prims, bj_new(BJ_OBJ)), *ao = bj_new(BJ_OBJ), *x = bj_new(BJ_OBJ); bj_set(ao, "POSITION", bj_num(bd_acc_add(g, X, n, "VEC3", 5126, 34962, 1))); bj_set(ao, "NORMAL", bj_num(bd_acc_add(g, N, n, "VEC3", 5126, 34962, 0))); bj_set(ao, "TEXCOORD_0", bj_num(bd_acc_add(g, U, n, "VEC2", 5126, 34962, 0)));
    bj_set(x, "piece", bj_str("head")); bj_set(pr, "extras", x); bj_set(pr, "attributes", ao); bj_set(pr, "indices", bj_num(bd_acc_add(g, ix, n, "SCALAR", 5125, 34963, 0))); bj_set(pr, "material", bj_num(mat));
    bd_free(ix); bd_free(X); bd_free(N); bd_free(U); bd_free(P); return txs->nv - 1;
}
/* corta a malha na linha onde o campo F troca de sinal, por dentro dos triangulos: uma borda lisa, e nao os dentes da malha. Devolve, por ponto novo, de que dois
 * pontos antigos ele saiu e a que altura (RfCut); F passa a ter o valor dos pontos novos (0 no corte). UV e tangente vao junto */
static RfCut *rf_cleave(RfMesh *M, float **field) {
    float *F = *field; int nt = 0, nv = 0; const int nt0 = M->nt; int most = 0; for (int i = 0; i < nt0; i++) { const int *t = M->tri + 3 * i, k = (F[t[0]] > 0) + (F[t[1]] > 0) + (F[t[2]] > 0); most += k == 1 || k == 2; }
    const unsigned hs = 1u << 18; int *hd = BD_NEW(int, hs), *nx = BD_NEW(int, 2 * most + 1), *base = BD_NEW(int, M->nv); RfCut *c = BD_NEW(RfCut, M->nv + 2 * most + 1); int *T = BD_NEW(int, 3 * (nt0 + 2 * most + 1));
    for (int q = 0; q < M->np; q++) { const int f = M->part[q].first, n = M->part[q].count, nf = nv; for (unsigned i = 0; i < hs; i++) hd[i] = -1; for (int v = f; v < f + n; v++) { base[v] = nv; c[nv++] = (RfCut){v, v, 0}; } const int e0 = nv;
        for (int i = 0; i < nt0; i++) { const int *t = M->tri + 3 * i; if (t[0] < f || t[0] >= f + n) continue; const int s[3] = {F[t[0]] > 0, F[t[1]] > 0, F[t[2]] > 0}, k = s[0] + s[1] + s[2]; if (k == 0 || k == 3) { for (int e = 0; e < 3; e++) T[3 * nt + e] = base[t[e]]; nt++; continue; }
            int o = 0; while (s[o] != (k == 1)) o++; const int v[3] = {t[o], t[(o + 1) % 3], t[(o + 2) % 3]}; int m[2];      /* v[0]: o canto que ficou sozinho */
            for (int e = 0; e < 2; e++) { const int A = v[0] < v[1 + e] ? v[0] : v[1 + e], B = v[0] < v[1 + e] ? v[1 + e] : v[0]; const unsigned h = rf_cell(A, B, 0, hs - 1); int z = hd[h]; while (z >= 0 && (c[e0 + z].a != A || c[e0 + z].b != B)) z = nx[z]; if (z < 0) { z = nv - e0; c[nv++] = (RfCut){A, B, bd_clamp(F[A] / (F[A] - F[B] + (F[A] == F[B])), .02, .98)}; nx[z] = hd[h]; hd[h] = z; } m[e] = e0 + z; }
            const int a = base[v[0]], b = base[v[1]], d = base[v[2]], R[9] = {a, m[0], m[1], m[0], b, d, m[0], d, m[1]}; memcpy(T + 3 * nt, R, sizeof R); nt += 3; }
        BdJ *at = bj_get(M->part[q].prim, "attributes"); static const char *const AN[2] = {"TEXCOORD_0", "TANGENT"}; for (int k = 0; k < 2 && nv > e0; k++) { const int w = k ? 4 : 2; if (!bj_get(at, AN[k])) continue; int g = 0; double *x = bd_acc_read(M->g, bj_i(at, AN[k], -1), w, &g), *y = BD_NEW(double, (size_t)w * (size_t)(nv - nf)); for (int i = nf; i < nv; i++) for (int e = 0; e < w; e++) y[w * (i - nf) + e] = x[w * (c[i].a - f) + e] * (1 - c[i].f) + x[w * (c[i].b - f) + e] * c[i].f; if (k) for (int i = nf; i < nv; i++) y[4 * (i - nf) + 3] = x[4 * (c[i].a - f) + 3]; bj_set(at, AN[k], bj_num(bd_acc_add(M->g, y, nv - nf, k ? "VEC4" : "VEC2", 5126, 34962, 0))); bd_free(x); bd_free(y); }
        M->part[q].first = nf; M->part[q].count = nv - nf; }
    BdV *P = BD_NEW(BdV, nv), *N = BD_NEW(BdV, nv); float *G = BD_NEW(float, nv); for (int i = 0; i < nv; i++) { P[i] = bv_lerp(M->p[c[i].a], M->p[c[i].b], c[i].f); N[i] = bv_norm(bv_lerp(M->n[c[i].a], M->n[c[i].b], c[i].f)); G[i] = c[i].a == c[i].b ? F[c[i].a] : 0; }
    bd_free(M->p); bd_free(M->n); bd_free(M->tri); M->p = P; M->n = N; M->tri = T; M->nv = M->cv = nv; M->nt = M->ct = nt; bd_free(F); *field = G; bd_free(hd); bd_free(nx); bd_free(base); return c;
}
/* +1 onde is, -1 fora, alisado pela malha: a linha do zero e a borda sem dentes. only: so a malha marcada conta (NULL: toda) */
static float *rf_edge(const RfMesh *M, const char *is, int times) {
    BdV *up = BD_NEW(BdV, M->nv); int nu = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu), *deg = BD_NEW(int, nu); float *a = BD_NEW(float, nu), *b = BD_NEW(float, nu), *o = BD_NEW(float, M->nv); for (int u = 0; u < nu; u++) a[u] = -1; for (int v = 0; v < M->nv; v++) if (is[v]) a[weld[v]] = 1;
    for (int it = 0; it < times; it++) { memset(b, 0, sizeof(float) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu); for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; b[x] += a[y]; b[y] += a[x]; deg[x]++; deg[y]++; } for (int u = 0; u < nu; u++) if (deg[u]) a[u] = .4f * a[u] + .6f * b[u] / (float)deg[u]; }
    for (int v = 0; v < M->nv; v++) o[v] = a[weld[v]]; bd_free(up); bd_free(weld); bd_free(deg); bd_free(a); bd_free(b); return o;
}
static void rf_tones_cut(RfTones *t, const RfCut *c, int nv) { RfTone *f = BD_NEW(RfTone, nv); for (int v = 0; v < nv; v++) for (int e = 0; e < 3; e++) f[v][e] = (float)(t->f[c[v].a][e] * (1 - c[v].f) + t->f[c[v].b][e] * c[v].f); bd_free(t->f); t->f = f; }
/* os triangulos marcados viram um campo alisado (-1 fora, +1 marcado), para a borda deles deixar de ter dentes */
static float *rf_soften(const RfMesh *M, const char *on, int times, float more) {
    BdV *up = BD_NEW(BdV, M->nv); int nu = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu), *deg = BD_NEW(int, nu); float *a = BD_NEW(float, nu), *b = BD_NEW(float, nu), *o = BD_NEW(float, M->nv); for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int u = weld[M->tri[3 * i + e]]; a[u] += on[i] ? 1 : -1; deg[u]++; } for (int u = 0; u < nu; u++) a[u] = deg[u] ? a[u] / (float)deg[u] : -1;
    for (int it = 0; it < times; it++) { memset(b, 0, sizeof(float) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu); for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; b[x] += a[y]; b[y] += a[x]; deg[x]++; deg[y]++; } for (int u = 0; u < nu; u++) if (deg[u]) a[u] = .4f * a[u] + .6f * b[u] / (float)deg[u]; }
    for (int v = 0; v < M->nv; v++) o[v] = a[weld[v]] + more; bd_free(up); bd_free(weld); bd_free(deg); bd_free(a); bd_free(b); return o;
}
/* dobra da axila: parada, a peca nao mostra aquele pedaco, e a rede o pinta de outra cor (sombra, camisa); com o braco erguido aparece uma faixa. Se em volta a
 * roupa e de uma cor so, o que destoa ali toma a cor dela. arm: quanto cada ponto e do braco, de cada lado */
static int rf_pit(RfMesh *M, const char *tmp, const int *weld, const BdV *up, int nu, const float *acc, const HuBone *B, int nb, const BdV *NA, double H) {
    int done = 0; uint8_t *col = rf_colors(M, tmp); RfInk *ink = BD_NEW(RfInk, M->nv), *u = BD_NEW(RfInk, nu); char *need = BD_NEW(char, nu); int any = 0;
    #define RF_OFFS(c, m) fmax(fmax(fabs(((c)[1] + 4.) / ((c)[0] + 4.) - (m)[0]) / .14, fabs(((c)[2] + 4.) / ((c)[0] + 4.) - (m)[1]) / .16), fmax((m)[2] - log((rf_luma(c) + 4) / 255), .7 * (log((rf_luma(c) + 4) / 255) - (m)[2])) / .9)
    for (int s = 0; s < 2; s++) { const int ua = rf_bone(B, nb, "upper_arm", s); if (ua < 0) continue; BdV pit = bv(0, 0, 0); int c = 0;
        for (int k = 0; k < nu; k++) { double w = 0; for (int i = 0; i < nb; i++) if (acc[(size_t)k * nb + i] > 0 && rf_under(B, i, ua)) w += acc[(size_t)k * nb + i]; if (w > .2 && w < .8 && up[k].y < NA[ua].y - .03 * H && bv_dist(up[k], NA[ua]) < .14 * H) { pit = bv_add(pit, up[k]); c++; } } if (c < 20) continue; pit = bv_mul(pit, 1. / c); const double r0 = .075 * H, r1 = .11 * H;
        double *z[3]; int n = 0, like = 0; for (int e = 0; e < 3; e++) z[e] = BD_NEW(double, M->nv);
        #define RF_MINE(v) (col[4 * (size_t)(v) + 3] && !own_[v])
        char *own_ = BD_NEW(char, M->nv); for (int q = 0; q < M->np; q++) if (rf_piece(M, q, "head") || rf_piece(M, q, "bust")) memset(own_ + M->part[q].first, 1, (size_t)M->part[q].count);
        for (int v = 0; v < M->nv; v++) if (RF_MINE(v)) { const double d = bv_dist(M->p[v], pit); if (d < r0 || d > r1) continue; const uint8_t *k = col + 4 * (size_t)v; z[0][n] = (k[1] + 4.) / (k[0] + 4.); z[1][n] = (k[2] + 4.) / (k[0] + 4.); z[2][n++] = log((rf_luma(k) + 4) / 255); }
        double m[3] = {0, 0, 0}; if (n > 60) for (int e = 0; e < 3; e++) { qsort(z[e], (size_t)n, sizeof(double), rf_num_cmp); m[e] = z[e][n / 2]; }
        if (n > 60) for (int v = 0; v < M->nv; v++) if (RF_MINE(v)) { const double d = bv_dist(M->p[v], pit); if (d >= r0 && d <= r1) like += RF_OFFS(col + 4 * (size_t)v, m) < 1; }
        if (getenv("RF_DBG")) fprintf(stderr, "pit %d at %.3f %.3f %.3f ring %d like %d median %.2f %.2f %.2f\n", s, pit.x, pit.y, pit.z, n, like, m[0], m[1], m[2]);
        if (n > 60 && like > .7 * n) for (int v = 0; v < M->nv; v++) if (RF_MINE(v)) { const double d = bv_dist(M->p[v], pit); if (d > r1) continue; const uint8_t *k = col + 4 * (size_t)v; const double off = RF_OFFS(k, m); const int g = weld[v]; if (off > .75 && d < r0) { need[g] = 1; u[g].k = 0; any++; } else if (off < .6 && !need[g]) { for (int e = 0; e < 3; e++) u[g].c[e] = k[e]; u[g].k = 1; } }
        for (int e = 0; e < 3; e++) bd_free(z[e]); bd_free(own_); done++; }
    if (any) { { char *more = BD_NEW(char, nu); for (int i = 0; i < M->nt; i++) { const int a = weld[M->tri[3 * i]], b = weld[M->tri[3 * i + 1]], c = weld[M->tri[3 * i + 2]]; if (need[a] || need[b] || need[c]) more[a] = more[b] = more[c] = 1; } memcpy(need, more, (size_t)nu); bd_free(more); }      /* a cor errada passa um pouco do ultimo ponto */
        for (int i = 0; i < nu; i++) if (need[i]) u[i].k = 0; rf_flow(M, weld, nu, u, need, 30); for (int v = 0; v < M->nv; v++) if (need[weld[v]] && u[weld[v]].k > 0) ink[v] = u[weld[v]]; else if (u[weld[v]].k > 0) { memcpy(ink[v].c, u[weld[v]].c, sizeof ink[v].c); }
        for (int q = 0; q < M->np; q++) { RfAtlas a; if (rf_piece(M, q, "head") || rf_piece(M, q, "bust") || !rf_atlas(M, q, tmp, &a)) continue; rf_ink(&a, M, ink, -99, .05); rf_atlas_end(M->g, &a); } }
    #undef RF_MINE
    #undef RF_OFFS
    bd_free(col); bd_free(ink); bd_free(u); bd_free(need); return any;
}
