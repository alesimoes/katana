/* ---------- body/deform_feather.c: penas em cartoes, na direcao do corpo ----------
 * Cabelo, sobrancelha, cilio e pelo nao saem daqui: sao curvas, em outro modulo (docs/studio/hair.md). */
/* pontos espalhados pela superficie onde keep[v] > 0: sorteio por area, ficando o candidato mais longe dos outros (Mitchell, 1991) */
typedef struct { int tri; double b[3]; BdV p; } BdSeed;
static int bd_scatter(const BdMesh *m, const double *keep, int want, BdSeed *out, double *area) {
    double *cum = BD_NEW(double, m->nt + 1); for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const double k = keep[t[0]] <= 0 || keep[t[1]] <= 0 || keep[t[2]] <= 0 ? 0 : (keep[t[0]] + keep[t[1]] + keep[t[2]]) / 3; cum[i + 1] = cum[i] + k * 0.5 * bv_len(bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]]))); }
    *area = cum[m->nt]; if (*area <= 0) { bd_free(cum); return 0; }
    for (int i = 0; i < want; i++) {
        double far = -1; const int cand = want > 1500 ? 4 : 8;
        for (int c = 0; c < cand; c++) {
            const double r = bd_rand() * *area; int lo = 0, hi = m->nt; while (hi - lo > 1) { const int q = (lo + hi) / 2; if (cum[q] <= r) lo = q; else hi = q; }
            BdSeed s; s.tri = lo; double u = bd_rand(), v = bd_rand(), d = 1e9; if (u + v > 1) { u = 1 - u; v = 1 - v; } s.b[0] = 1 - u - v; s.b[1] = u; s.b[2] = v; s.p = bd_bary(m, m->p, lo, s.b);
            for (int k = 0; k < i; k++) { const BdV e = bv_sub(out[k].p, s.p); const double x = bv_dot(e, e); if (x < d) d = x; } if (d > far) { far = d; out[i] = s; }
        }
        if (i % 64 == 0) bd_tick("placing feathers");
    }
    bd_free(cum); return want;
}
/* cartao ao longo de pts (np pontos): 2 vertices por ponto; nrm: normal da pele, para a luz do conjunto */
typedef struct { BdMesh m; int cv, ct; } BdCards;
static void bd_card(BdCards *k, const BdV *pts, int np, BdV nrm, double w0, double w1, double u0, double u1) {
    BdMesh *m = &k->m; const int b = m->n; if (m->n + 2 * np > k->cv) { k->cv = (m->n + 2 * np) * 2 + 512; m->p = bd_realloc(m->p, sizeof(BdV) * (size_t)k->cv); m->vn = bd_realloc(m->vn, sizeof(BdV) * (size_t)k->cv); m->uv = bd_realloc(m->uv, sizeof(double) * 2 * (size_t)k->cv); } if (3 * (m->nt + 2 * np) > k->ct) { k->ct = 6 * (m->nt + 2 * np) + 512; m->t = bd_realloc(m->t, sizeof(int) * (size_t)k->ct); }
    BdV side = bv_norm(bv_cross(bv_sub(pts[1], pts[0]), nrm));
    for (int i = 0; i < np; i++) {
        const BdV t = bv_norm(bv_sub(pts[i + 1 < np ? i + 1 : i], pts[i ? i - 1 : 0])), s = bv_mad(side, t, -bv_dot(side, t)); if (bv_len(s) > 0.05) side = bv_norm(s); const double f = (double)i / (np - 1), w = 0.5 * (w0 + (w1 - w0) * f); const BdV c = bv_norm(bv_cross(side, t)), n = bv_norm(bv_add(bv_mul(c, bv_dot(c, nrm) < 0 ? -1 : 1), bv_mul(nrm, 0.8)));
        for (int q = 0; q < 2; q++) { const int v = m->n++; m->p[v] = bv_mad(pts[i], side, q ? w : -w); m->vn[v] = n; m->uv[2 * v] = q ? u1 : u0; m->uv[2 * v + 1] = f; }
        if (i) { const int q[6] = {b + 2 * i - 2, b + 2 * i - 1, b + 2 * i, b + 2 * i - 1, b + 2 * i + 1, b + 2 * i}; memcpy(m->t + 3 * m->nt, q, sizeof q); m->nt += 2; }
    }
}
