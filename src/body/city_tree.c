/* ---------- body/city_tree.c: arvores com galhos e folhas de verdade ----------
 * Crescimento em niveis: tronco, galhos, ramos, raminhos, folhas uma a uma. Cada arvore e um .glb proprio; a cidade usa poucos exemplares, repetidos por
 * referencia (studio/city/tool.c os entrega como modelos), entao o detalhe entra no arquivo uma vez so. Modelo do usuario sempre vem antes. */
enum { CT_BROAD, CT_ROUND, CT_PINE, CT_PALM, CT_SHRUB, CT_KINDS };
typedef struct { int seg, sides, kids; double from, len, angle, wob, up, thin; } CtLv;      /* kids: filhos por galho deste nivel; from: onde comecam; len: comprimento do filho / o deste; angle: abertura; up: quanto sobe */
typedef struct { int lv; CtLv l[4]; double trunk, r, leaf, wide, fold; int per; double col[3]; } CtKind;
static const CtKind g_ctk_kind[CT_KINDS] = {
    [CT_BROAD] = {4, {{14, 20, 11, 0.42, 0.78, 0.95, 0.09, 0.12, 0.45}, {10, 12, 8, 0.22, 0.46, 0.85, 0.16, 0.08, 0.3}, {7, 7, 7, 0.15, 0.42, 0.8, 0.22, 0.05, 0.3}, {5, 4, 0, 0, 0, 0, 0.25, -0.02, 0.3}}, 5.0, 0.17, 0.17, 0.46, 0.35, 17, {0.085, 0.2, 0.035}},
    [CT_ROUND] = {4, {{14, 20, 12, 0.5, 0.52, 0.8, 0.05, 0.12, 0.5}, {9, 12, 8, 0.2, 0.46, 0.8, 0.14, 0.12, 0.3}, {6, 7, 7, 0.12, 0.42, 0.8, 0.2, 0.05, 0.3}, {5, 4, 0, 0, 0, 0, 0.22, 0, 0.3}}, 5.6, 0.12, 0.15, 0.52, 0.35, 17, {0.1, 0.23, 0.04}},
    [CT_PINE] = {3, {{26, 18, 74, 0.14, 0.27, 1.45, 0.015, 0.2, 0.08}, {9, 8, 15, 0.12, 0.36, 0.95, 0.05, -0.012, 0.25}, {5, 4, 0, 0, 0, 0, 0.08, 0.02, 0.3}, {0}}, 9.6, 0.15, 0.13, 0.09, 0, 46, {0.03, 0.1, 0.035}},
    [CT_SHRUB] = {3, {{6, 8, 9, 0.12, 0.55, 0.8, 0.14, 0.08, 0.35}, {6, 5, 8, 0.12, 0.42, 0.85, 0.2, 0.05, 0.3}, {5, 4, 0, 0, 0, 0, 0.25, 0, 0.3}, {0}}, 1.1, 0.02, 0.085, 0.5, 0.35, 15, {0.08, 0.19, 0.04}},
};
static struct { const CtKind *k; int bark, leaf; WoV c; double R; } g_ctk;
static void ct_side(WoV d, WoV *a, WoV *b) { *a = wo_norm(wo_cross(fabs(d.y) > 0.9 ? wo_v(1, 0, 0) : wo_v(0, 1, 0), d)); *b = wo_cross(d, *a); }
static void ct_tube(const WoV *p, const double *r, int n, int sides) {      /* aneis soldados, normais lisas */
    WoMesh *m = &g_sc.m[g_ctk.bark]; int was = -1; WoV a = {0, 0, 0}, b;
    for (int i = 0; i < n; i++) {
        const WoV d = wo_norm(wo_sub(p[i + 1 < n ? i + 1 : i], p[i ? i - 1 : 0])); if (!i) ct_side(d, &a, &b); a = wo_norm(wo_sub(a, wo_mul(d, wo_dot(a, d)))); b = wo_cross(d, a); int first = 0;
        for (int s = 0; s <= sides; s++) { const double t = 6.283185307179586 * (s % sides) / sides; const WoV o = wo_add(wo_mul(a, cos(t)), wo_mul(b, sin(t))); const int v = wo_vtx(m, wo_add(p[i], wo_mul(o, r[i])), o, NULL); if (!s) first = v; }
        if (was >= 0) for (int s = 0; s < sides; s++) { wo_tri(m, was + s, was + s + 1, first + s); wo_tri(m, first + s, was + s + 1, first + s + 1); }
        was = first;
    }
}
static void ct_leaf(WoV p, WoV d, WoV up, double L, double W, double fold, const double *base, WoRng *r) {      /* folha em losango dobrada na nervura; a normal puxa para fora da copa */
    WoMesh *m = &g_sc.m[g_ctk.leaf]; WoV s = wo_cross(d, up); if (wo_len(s) < 1e-3) s = wo_v(1, 0, 0); s = wo_norm(s); WoV n = wo_norm(wo_cross(s, d)); if (n.y < 0) n = wo_mul(n, -1);
    const WoV mid = wo_add(p, wo_mul(d, L * 0.42)), out = wo_norm(wo_sub(p, g_ctk.c)), nn = wo_norm(wo_add(wo_mul(n, 0.55), wo_mul(out, 0.6))); const double in = wo_clamp(wo_len(wo_sub(p, g_ctk.c)) / g_ctk.R, 0.2, 1.05), k = (0.35 + 0.75 * in) * wo_r(r, 0.72, 1.28), y = wo_r(r, 0.85, 1.25); const double c[3] = {base[0] * k * y / 0.07, base[1] * k / 0.17, base[2] * k / 0.035};
    const int a = wo_vtx(m, p, nn, c), b = wo_vtx(m, wo_add(wo_add(mid, wo_mul(s, W / 2)), wo_mul(n, W * fold)), nn, c), t = wo_vtx(m, wo_add(p, wo_mul(wo_sub(d, wo_v(0, 0.12, 0)), L)), nn, c), e = wo_vtx(m, wo_add(wo_add(mid, wo_mul(s, -W / 2)), wo_mul(n, W * fold)), nn, c);
    wo_tri(m, a, b, t); wo_tri(m, a, t, e);
}
static void ct_grow(WoV p, WoV d, double L, double r0, int lv, WoRng *r) {
    const CtKind *K = g_ctk.k; const CtLv *q = &K->l[lv]; WoV P[30], D[30]; double R[30]; const int n = q->seg + 1, pine = K == &g_ctk_kind[CT_PINE]; const WoV bend = wo_v(wo_r(r, -1, 1), wo_r(r, -0.4, 0.4), wo_r(r, -1, 1));
    for (int i = 0; i < n; i++) { const double t = (double)i / q->seg; P[i] = p; D[i] = d; R[i] = r0 * (1 - t * (1 - q->thin)) * (lv ? 1 : 1 + 0.7 * exp(-t * 22)); d = wo_norm(wo_add(wo_add(d, wo_mul(wo_add(bend, wo_v(wo_r(r, -1, 1), wo_r(r, -1, 1), wo_r(r, -1, 1))), q->wob * 0.6)), wo_v(0, q->up, 0))); p = wo_add(p, wo_mul(d, L / q->seg)); }
    ct_tube(P, R, n, q->sides);
    const double az0 = wo_r(r, 0, 6.28);
    for (int c = 0; lv + 1 < K->lv && c < q->kids; c++) {
        const double t = q->from + (0.99 - q->from) * (c + wo_r(r, 0.1, 0.9)) / q->kids, u = t * q->seg, f = (t - q->from) / (1 - q->from); const int i = (int)wo_min(q->seg - 1, u); const WoV at = wo_add(P[i], wo_mul(wo_sub(P[i + 1], P[i]), u - i)); WoV a, b; ct_side(D[i], &a, &b); double az = az0 + 2.399963 * c + wo_r(r, -0.3, 0.3); if (lv && pine) az = c & 1 ? 0 : 3.14159;
        const double g = q->angle * wo_r(r, 0.8, 1.15) * (lv ? 1 : wo_lerp(1.15, 0.6, f)); const WoV o = wo_add(wo_mul(a, cos(az)), wo_mul(b, sin(az))), dir = wo_norm(wo_add(wo_mul(D[i], cos(g)), wo_mul(o, sin(g)))); const double shape = pine && !lv ? 1.04 - f : lv ? 1.1 - 0.55 * f : 0.75 + 0.5 * sin(3.14 * wo_min(1, f * 0.9 + 0.2)) - 0.35 * f;
        ct_grow(at, dir, L * q->len * shape * wo_r(r, 0.85, 1.12), wo_max(0.003, wo_min(R[i] * 0.62, r0 * (lv ? 0.5 : 0.42) * (0.5 + 0.5 * shape))), lv + 1, r);
    }
    if (lv + 1 < K->lv - !pine) return;
    for (int c = 0; c < K->per; c++) { const double t = wo_lerp(lv + 1 == K->lv ? 0.12 : 0.45, 1, (c + wo_u(r)) / K->per), u = t * q->seg; const int i = (int)wo_min(q->seg - 1, u); WoV a, b; ct_side(D[i], &a, &b); const double az = 2.399963 * c + wo_r(r, -0.5, 0.5), g = wo_r(r, 0.6, 1.25); const WoV o = wo_add(wo_mul(a, cos(az)), wo_mul(b, sin(az))), dir = wo_norm(wo_add(wo_mul(D[i], cos(g)), wo_mul(o, sin(g)))); const double S = K->leaf * wo_r(r, 0.7, 1.2); ct_leaf(wo_add(P[i], wo_mul(wo_sub(P[i + 1], P[i]), u - i)), dir, wo_v(wo_r(r, -0.5, 0.5), 1, wo_r(r, -0.5, 0.5)), S, S * K->wide, K->fold, K->col, r); }
}
static void ct_palm(WoRng *r) {      /* tronco com aneis e folhas de foliolos */
    enum { N = 90, S = 22 }; const double H = 6.6, lean = wo_r(r, 0.1, 0.6), a0 = wo_r(r, 0, 6.28); WoV P[N]; double R[N];
    for (int i = 0; i < N; i++) { const double t = (double)i / (N - 1); P[i] = wo_v(cos(a0) * lean * t * t, -0.2 + (H + 0.2) * t, sin(a0) * lean * t * t); R[i] = 0.15 * (1 - 0.35 * t) * (1 + 0.6 * exp(-t * 14)) + (i % 3 ? 0 : 0.012); }
    ct_tube(P, R, N, 24); const WoV top = P[N - 1]; g_ctk.c = wo_add(top, wo_v(0, -0.6, 0)); g_ctk.R = 2.6; static const double col[3] = {0.09, 0.2, 0.045}, dry[3] = {0.2, 0.17, 0.06};
    for (int f = 0; f < 26; f++) {
        const double t = (double)f / 25, az = f * 2.399963 + wo_r(r, -0.15, 0.15), el = wo_lerp(1.35, -0.35, pow(t, 0.8)) + wo_r(r, -0.1, 0.1), L = wo_lerp(2.0, 2.9, sin(3.14 * wo_min(1, t + 0.15))) * wo_r(r, 0.92, 1.08); WoV q[S], D[S], d = wo_v(cos(az) * cos(el), sin(el), sin(az) * cos(el)), p = top; double w[S];
        for (int i = 0; i < S; i++) { q[i] = p; D[i] = d; w[i] = 0.022 * (1 - 0.8 * i / S); p = wo_add(p, wo_mul(d, L / S)); d = wo_norm(wo_add(d, wo_v(0, -0.085, 0))); }
        ct_tube(q, w, S, 5);
        for (int i = 0; i < 84; i++) { const double u = 0.12 + 0.87 * (i / 2) / 42, v = u * (S - 1); const int k = (int)wo_min(S - 2, v); const double sg = i & 1 ? 1 : -1, l = 0.62 * sin(3.14 * wo_clamp(u * 0.86 + 0.14, 0, 1)) + 0.12; const WoV side = wo_norm(wo_cross(D[k], wo_v(0, 1, 0))), dir = wo_norm(wo_add(wo_add(wo_mul(side, sg), wo_mul(D[k], 0.55)), wo_v(0, -0.22 + wo_r(r, -0.12, 0.12), 0))); ct_leaf(wo_add(q[k], wo_mul(wo_sub(q[k + 1], q[k]), v - k)), dir, wo_v(0, 1, 0), l, 0.05, 0.3, t > 0.93 ? dry : col, r); }
    }
}
/* StMake: kind = broad, round, pine, palm ou shrub. Altura no tamanho proprio da especie: quem coloca ajusta a do lugar */
static int city_tree(const StAsk *ask, StGot *got) {
    static const char *const N[CT_KINDS] = {"broad", "round", "pine", "palm", "shrub"}; memset(got, 0, sizeof *got); wo_mem_begin((size_t)600 << 20); g_wo.err[0] = g_wo.next[0] = 0;
    if (setjmp(g_wo.jb)) { snprintf(got->error, sizeof got->error, "%s", g_wo.err); snprintf(got->next, sizeof got->next, "%s", g_wo.next); wo_mem_end(); memset(&g_sc, 0, sizeof g_sc); return 0; }
    int k = 0; while (k < CT_KINDS && strcmp(N[k], ask->kind)) k++;
    if (k == CT_KINDS) wo_fail("kind: no such plant");
    wo_scene_begin(ask->seed); g_wo_style = 0; g_wo_uv = 0; WoRng r = wo_rng(ask->seed, 300 + (uint64_t)k); wo_mesh("bark", WM_BARK, 0, 1); wo_mesh("leaves", WM_LEAF, 1, 0); g_ctk.bark = 0; g_ctk.leaf = 1; g_ctk.k = &g_ctk_kind[k];
    if (k == CT_PALM) ct_palm(&r);
    else if (k == CT_SHRUB) { g_ctk.c = wo_v(0, 0.35, 0); g_ctk.R = 0.85; for (int i = 0; i < 8; i++) { const double a = i * 2.399963, t = wo_r(&r, 0.15, 0.75); ct_grow(wo_v(cos(a) * 0.05, -0.06, sin(a) * 0.05), wo_norm(wo_v(cos(a) * t, 1, sin(a) * t)), g_ctk_kind[k].trunk * wo_r(&r, 0.7, 1), g_ctk_kind[k].r, 0, &r); } }
    else { const double T = g_ctk_kind[k].trunk; g_ctk.c = wo_v(0, T * (k == CT_PINE ? 0.45 : 0.85), 0); g_ctk.R = k == CT_PINE ? 4.5 : T * 0.72; ct_grow(wo_v(0, -0.25, 0), wo_v(0, 1, 0), T, g_ctk_kind[k].r, 0, &r); }
    double box[6]; const long n = wo_count_tris(); wo_write_glb(ask->out, "tree", 0, box); snprintf(got->note, sizeof got->note, "%s, %ld triangles, %.1f m", N[k], n, box[4]); wo_mem_end(); memset(&g_sc, 0, sizeof g_sc); return 1;
}
