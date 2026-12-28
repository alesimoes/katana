/* ---------- body/deform_hair.c: cabelo (fios guia simulados e mechas), pelo e penas (cartoes com a direcao do pelo) ----------
 * Fio como haste de Cosserat por posicoes e orientacoes: Kugelstadt e Schomer, "Position and Orientation Based Cosserat Rods" (2016),
 * com complacencia fisica l / (E I) pelo XPBD. Mechas a partir dos guias: Kim e Neumann, "Interactive Multiresolution Hair Modeling and Editing" (2002).
 * Suavizacao de velocidade entre fios vizinhos por grade: Petrovic, Henne e Anderson, "Volumetric Methods for Simulation and Rendering of Hair" (2005). */
#define BD_HAIR_EI 8.0e-9      /* N m2: queratina a 4 GPa, fio de 80 um de diametro */
#define BD_HAIR_ML 6.5e-6      /* kg/m */
typedef struct { int ns, np; BdV *p, *o, *v; BdQ *q, *rest; double *l, *gap; BdV *root, *lb; double EI; } BdHair;       /* np pontos por fio, np-1 trechos */
static BdHair *bd_hair_new(int ns, int seg) { BdHair *h = BD_NEW(BdHair, 1); h->ns = ns; h->np = seg + 1; const int n = ns * h->np; h->p = BD_NEW(BdV, n); h->o = BD_NEW(BdV, n); h->v = BD_NEW(BdV, n); h->q = BD_NEW(BdQ, n); h->rest = BD_NEW(BdQ, n); h->l = BD_NEW(double, ns); h->gap = BD_NEW(double, n); h->root = BD_NEW(BdV, ns); h->lb = BD_NEW(BdV, h->np); h->EI = BD_HAIR_EI; return h; }
/* fio reto (ou em helice de raio curl e passo pitch) saindo da raiz na direcao dir; a forma inicial e a de repouso */
static void bd_hair_strand(BdHair *h, int s, BdV root, BdV dir, double len, double curl, double pitch) {
    const int seg = h->np - 1; const BdV a = bv_perp(dir), b = bv_cross(dir, a); BdV *p = h->p + s * h->np; BdQ *q = h->q + s * h->np, *r = h->rest + s * h->np; const double k = curl > 0 ? 2 * BD_PI / pitch : 0, st = 1 / sqrt(1 + curl * curl * k * k);
    for (int i = 0; i <= seg; i++) { const double z = len * i / seg * st, w = bd_smooth(0, 0.25 * len, z); p[i] = bv_mad(bv_mad(bv_mad(root, dir, z), a, w * curl * (cos(k * z) - 1)), b, w * curl * sin(k * z)); }
    h->root[s] = root; h->l[s] = len / seg;
    for (int i = 0; i < seg; i++) { const BdV d = bv_norm(bv_sub(p[i + 1], p[i])); if (!i) { r[0] = q[0] = bq_between(bv(0, 0, 1), d); continue; } q[i] = bq_norm(bq_mul(bq_between(bq_rot(q[i - 1], bv(0, 0, 1)), d), q[i - 1])); r[i] = bq_mul(bq_conj(q[i - 1]), q[i]); }
    for (int i = 0; i < seg; i++) p[i + 1] = bv_mad(p[i], bq_rot(q[i], bv(0, 0, 1)), h->l[s]);
}
/* head: movimento da cabeca em relacao a pose de ligacao; a raiz fica engastada no couro cabeludo */
static void bd_hair_substep(BdHair *h, const BdM *head, BdQ hq, const BdCol *col, double radius, double dt) {
    const int np = h->np, seg = np - 1; const double idt2 = 1 / (dt * dt), dm = exp(-3.0 * dt);
    for (int s = 0; s < h->ns; s++) {
        BdV *p = h->p + s * np, *o = h->o + s * np, *v = h->v + s * np; BdQ *q = h->q + s * np, *r = h->rest + s * np; const double l = h->l[s], m = BD_HAIR_ML * l, wp = 1 / m, ab = l / (4 * h->EI) * idt2, wf = 1 / (m * l * l / 3), wq = wf < ab ? wf : ab;        /* inercia de giro do fio e desprezivel; limitada para o passo unico nao amolecer a haste */
        memset(h->lb, 0, sizeof(BdV) * (size_t)np); double *gap = h->gap + s * np;
        for (int i = 0; i < np; i++) { o[i] = p[i]; if (i > 1) { v[i] = bv_mul(bv_mad(v[i], bv(0, -9.81, 0), dt), dm); const double sp = bv_len(v[i]) * dt; if (sp > 0.02) v[i] = bv_mul(v[i], 0.02 / sp); p[i] = bv_mad(p[i], v[i], dt); } }
        q[0] = bq_mul(hq, r[0]); p[0] = bm_pt(head, h->root[s]); p[1] = bv_mad(p[0], bq_rot(q[0], bv(0, 0, 1)), l);
        for (int it = 0; it < 8; it++) {
            for (int i = 1; i < seg; i++) {                             /* esticar e cisalhar: (p2 - p1) / l = R(q) e3 */
                const double w0 = i > 1 ? wp : 0; const BdQ a = q[i]; BdV c = bv_sub(bv_mul(bv_sub(p[i + 1], p[i]), 1 / l), bq_rot(a, bv(0, 0, 1))); c = bv_mul(c, 1 / ((w0 + wp) / l + 4 * wq * l)); p[i] = bv_mad(p[i], c, w0); p[i + 1] = bv_mad(p[i + 1], c, -wp);
                q[i] = bq_norm(bq_mad(a, bq_mul(bq(0, c.x, c.y, c.z), bq(a.z, -a.y, a.x, -a.w)), 2 * wq * l));
            }
            for (int i = 1; i < seg; i++) {                             /* dobrar e torcer: conj(q0) q1 = repouso */
                const BdQ a = q[i - 1], b = q[i], O = bq_mul(bq_conj(a), b), R = r[i]; const double sg = bq_dot(O, R) < 0 ? 1 : -1, w0 = i > 1 ? wq : 0, k = 1 / (w0 + wq + ab); BdV *lb = h->lb + i; const BdQ w = bq(0, (O.x + sg * R.x - ab * lb->x) * k, (O.y + sg * R.y - ab * lb->y) * k, (O.z + sg * R.z - ab * lb->z) * k); *lb = bv_add(*lb, bv(w.x, w.y, w.z));       /* lambda acumulado (com o sinal trocado) */
                if (i > 1) q[i - 1] = bq_norm(bq_mad(a, bq_mul(b, w), w0));
                q[i] = bq_norm(bq_mad(b, bq_mul(a, w), -wq));
            }
        }
        if (col) for (int i = 2; i < np; i++) {
            BdHit t; gap[i] -= bv_dist(p[i], o[i]) + col->step; if (gap[i] > 0) continue; if (!bd_nearest(col->b, p[i], 0.10, &t)) { gap[i] = 0.10 - radius; continue; } if (t.d >= radius) { gap[i] = t.d - radius; continue; }
            gap[i] = 0; const double dn = radius - t.d; BdV rel = bv_sub(bv_sub(p[i], o[i]), bv_sub(t.p, bd_bary(&col->m, col->old, t.tri, t.b))); rel = bv_mad(rel, t.n, -bv_dot(rel, t.n)); const double tl = bv_len(rel), f = tl > 1e-12 ? (0.35 * dn < tl ? 0.35 * dn / tl : 1) : 0; p[i] = bv_mad(bv_mad(p[i], t.n, dn), rel, -f);
        }
        for (int i = 0; i < np; i++) v[i] = bv_mul(bv_sub(p[i], o[i]), 1 / dt);
    }
}
static void bd_hair_share(BdHair *h, double cell, double k) {           /* fios vizinhos andam juntos: media da velocidade na celula */
    const int n = h->ns * h->np, H = n * 2 + 1; BdV *sv = BD_NEW(BdV, H); int *c = BD_NEW(int, H), *id = BD_NEW(int, n);
    for (int i = 0; i < n; i++) { const BdV p = h->p[i]; id[i] = (int)(((uint32_t)(int)floor(p.x / cell) * 73856093u ^ (uint32_t)(int)floor(p.y / cell) * 19349663u ^ (uint32_t)(int)floor(p.z / cell) * 83492791u) % (uint32_t)H); sv[id[i]] = bv_add(sv[id[i]], h->v[i]); c[id[i]]++; }
    for (int i = 0; i < n; i++) h->v[i] = bv_lerp(h->v[i], bv_mul(sv[id[i]], 1.0 / c[id[i]]), k);
    bd_free(sv); bd_free(c); bd_free(id);
}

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
        if (i % 64 == 0) bd_tick("placing hair");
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
