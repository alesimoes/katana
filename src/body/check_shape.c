/* ---------- body/check_shape.c: pecas soltas, pernas, simetria, membros e roupa que atravessam, buracos ---------- */
typedef struct { int k[3], m, id; } BckVox;
static int bck_voxcmp(const void *a, const void *b) { return memcmp(a, b, 12); }
static int bck_voxfind(const BckVox *v, int n, const int *k) { int a = 0, b = n - 1; while (a <= b) { const int c = (a + b) / 2, r = memcmp(v[c].k, k, 12); if (!r) return c; if (r < 0) a = c + 1; else b = c - 1; } return -1; }
static int bck_voxuniq(BckVox *v, size_t n) { if (!n) return 0; qsort(v, n, sizeof *v, bck_voxcmp); size_t w = 1; for (size_t i = 1; i < n; i++) if (memcmp(v[i].k, v[w - 1].k, 12)) v[w++] = v[i]; return (int)w; }
/* celulas ocupadas pela superficie entre y0 e y1, uma entrada por celula */
static int bck_voxels(const BckScene *S, const uint8_t *use, double cell, double y0, double y1, BckVox **out) {
    size_t cap = 65536, n = 0; BckVox *v = xalloc(cap, sizeof *v);
    for (int i = 0; i < S->nm; i++) if (!use || use[i]) for (int t = 0; t < S->m[i].nt; t++) {
        double p[3][3]; bck_tri(&S->m[i], t, p); double l = 0; for (int k = 0; k < 3; k++) l = fmax(l, bck_dist(p[k], p[(k + 1) % 3]));
        if (fmax(p[0][1], fmax(p[1][1], p[2][1])) < y0 || fmin(p[0][1], fmin(p[1][1], p[2][1])) > y1) continue;
        int d = (int)ceil(l / (0.7 * cell)); if (d < 1) d = 1; if (d > 400) d = 400;
        for (int a = 0; a <= d; a++) for (int b = 0; a + b <= d; b++) {
            double q[3]; for (int c = 0; c < 3; c++) q[c] = p[0][c] + (p[1][c] - p[0][c]) * a / d + (p[2][c] - p[0][c]) * b / d;
            if (q[1] < y0 || q[1] > y1) continue;
            int k[3]; for (int c = 0; c < 3; c++) k[c] = (int)floor(q[c] / cell);
            if (n && !memcmp(v[n - 1].k, k, 12)) continue;
            if (n == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); if (!v) die("body check: out of memory"); }
            memcpy(v[n].k, k, 12); v[n].id = 0; v[n++].m = i;
        }
    }
    *out = v; return bck_voxuniq(v, n);
}
static void bck_link(BckVox *v, int n) {                    /* junta celulas vizinhas; id = grupo */
    int *u = xalloc((size_t)n + 1, sizeof(int)); for (int i = 0; i < n; i++) u[i] = i;
    for (int i = 0; i < n; i++) for (int q = 14; q < 27; q++) { const int k[3] = { v[i].k[0] + q / 9 - 1, v[i].k[1] + q / 3 % 3 - 1, v[i].k[2] + q % 3 - 1 }, j = bck_voxfind(v, n, k); if (j >= 0) u[bck_find(u, j)] = bck_find(u, i); }
    for (int i = 0; i < n; i++) v[i].id = bck_find(u, i);
    free(u);
}
static void bck_loose(Bck *C) {
    const double cell = 0.005 * C->H; BckVox *v; const int n = bck_voxels(&C->S, NULL, cell, -1e30, 1e30, &v); char fx[420], wh[64]; bck_link(v, n);
    int *cnt = xalloc((size_t)n + 1, sizeof(int)); memset(cnt, 0, ((size_t)n + 1) * sizeof(int)); int big = 0, said = 0, more = 0; for (int i = 0; i < n; i++) if (++cnt[v[i].id] > cnt[big]) big = v[i].id;
    for (int g = 0; g < n; g++) if (cnt[g] && g != big) {
        double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, gap = 1e30, c[3], at[3] = { 0 }; int m = -1, k = 0; const int st = cnt[g] / 200 + 1;
        for (int i = 0; i < n; i++) if (v[i].id == g) { m = v[i].m; for (int x = 0; x < 3; x++) { const double p = (v[i].k[x] + 0.5) * cell; if (p < lo[x]) lo[x] = p; if (p > hi[x]) hi[x] = p; }
            if (k++ % st == 0) for (int j = 0; j < n; j++) if (v[j].id == big) { const double a = v[i].k[0] - v[j].k[0], b = v[i].k[1] - v[j].k[1], d = v[i].k[2] - v[j].k[2], q = a * a + b * b + d * d; if (q < gap) { gap = q; for (int x = 0; x < 3; x++) at[x] = (v[i].k[x] + 0.5) * cell; } } }
        for (int x = 0; x < 3; x++) c[x] = (lo[x] + hi[x]) / 2;
        gap = sqrt(gap) * cell; const int kind = C->S.m[m].kind; const double sz = fmax(hi[0] - lo[0], fmax(hi[1] - lo[1], hi[2] - lo[2]));
        if ((kind == BK_EYE || kind == BK_HAIR) && gap < 0.03 * C->H) continue;
        int in = 0; BckHit h; for (int q = 0; q < 6; q++) in += bck_ray(&C->T, c, bck_six[q], sz, 5 * C->H, C->body, &h); if (in >= 5 && gap < 0.03 * C->H) continue;       /* dentro do corpo (lingua, dentes): nao aparece */
        if (said >= 6) { more++; continue; }
        if (!strncmp(C->S.m[m].name, "halo", 4)) continue;      /* a aureola flutua de proposito */
        said++; bck_where(C, c, wh, sizeof wh);
        /* vestida, a pele coberta nao existe: o antebraco dentro de uma manga larga fica solto, perto do pano */
        bck_add(C, (kind == BK_BODY && !C->ncloth) || (kind != BK_BODY && sz > 0.15 * C->H) || gap > 0.03 * C->H ? BF_ERROR : BF_WARN, "body.loose", at, kind == BK_BODY ? "move the part until it enters the body, then join the surfaces (boolean union or voxel remesh); compute its position from the bone, not from a fixed number" : BFIX("move it about %.1f cm towards the body, or fit it with a Shrinkwrap modifier", gap * 100), "a piece of \"%s\" (%.0f cm) floats %.1f cm away from the rest, near the %s", C->S.m[m].name, sz * 100, gap * 100, wh);
    }
    if (more) bck_add(C, BF_WARN, "body.loose", NULL, "delete loose geometry, or join it to the body", "%d more loose pieces", more);
    free(cnt); free(v);
}
static void bck_legs(Bck *C) {
    const int want = C->R.quad ? 4 : 2; const double cell = 0.006 * C->H, y = C->floor + 0.09 * (C->W > 0 ? C->W : C->H); BckVox *v; int n = bck_voxels(&C->S, C->solid, cell, y - cell, y + cell, &v), g = 0;
    for (int i = 0; i < n; i++) v[i].k[1] = 0;
    n = bck_voxuniq(v, (size_t)n); if (n < 4) { free(v); return; }
    bck_link(v, n); for (int i = 0; i < n; i++) if (v[i].id == i) { int c = 0; for (int j = 0; j < n; j++) c += v[j].id == i; g += c >= 4 && c * 20 >= n; }
    free(v);
    if (g < want) bck_add(C, C->R.quad ? BF_ERROR : BF_WARN, "body.legs", NULL, C->R.quad ? "model the missing leg, or separate legs that merged (remesh with a smaller voxel)" : "separate the legs (smaller voxel in the remesh, feet further apart); ignore this if it wears a long skirt", "%d separate leg(s) near the ground; a %s has %d", g, bck_species[C->R.sp], want);
    else if (g > want) bck_add(C, BF_NOTE, "body.legs", NULL, "ignore this if it carries something that touches the ground", "%d separate parts near the ground; a %s has %d legs", g, bck_species[C->R.sp], want);
}
static void bck_symmetry(Bck *C, const BckPt *pt, int np) {
    const double H = C->H; double cx = 0; const double *hip = bck_P(C, BCR_HIPS, 0); char wh[64]; if (!np) return;
    if (hip) cx = hip[0]; else { for (int i = 0; i < np; i++) cx += pt[i].p[0]; cx /= np; if (fabs(cx) < 0.02 * H) cx = 0; }
    if (fabs(cx) > 0.02 * H) bck_add(C, BF_WARN, "orient.centre", NULL, "move the armature so that x = 0 is the middle of the body, then apply the location", "the character is %.1f cm off the centre (x = 0)", cx * 100);
    for (int r = BCR_UARM; r <= BCR_FOOT; r++) { const double *l = bck_P(C, r, 0), *q = bck_P(C, r, 1); if (!l || !q) continue; const double m[3] = { 2 * cx - q[0], q[1], q[2] }; if (bck_dist(l, m) > 0.035 * H) { bck_add(C, BF_NOTE, "sym.posed", NULL, "to check the symmetry of the body, export it in a T or A pose", "the pose is not symmetric: the shape of the two sides was not compared"); return; } }
    double worst = 0, at[3] = { 0 }, g[3] = { 0 }; long off = 0, gone = 0;
    np = np / 3 * 3; if (!np) return;
    for (int i = 0; i < np; i += 3) { const double p[3] = { 2 * cx - pt[i].p[0], pt[i].p[1], pt[i].p[2] }, d = bck_near(&C->T, p, 0.12 * H, C->body, NULL); off += d > 0.015 * H; if (d > worst) { worst = d; memcpy(at, p, 24); } if (d > 0.06 * H) { gone++; for (int c = 0; c < 3; c++) g[c] += p[c]; } }
    np /= 3;
    if (gone > np / 150) { for (int c = 0; c < 3; c++) g[c] /= gone; bck_add(C, C->stylized ? BF_NOTE : BF_ERROR, "body.missing", g, "model the missing side: Mirror modifier over x = 0, with clipping, before binding", "a part exists on one side only: nothing at the %s (%.0f%% of the body has no counterpart)", bck_where(C, g, wh, sizeof wh), 100.0 * gone / np); }
    else if (off > np / 25) bck_add(C, off > np / 6 ? BF_ERROR : BF_WARN, "sym.shape", at, "model one half and use a Mirror modifier over x = 0; add scars and asymmetric details after", "%.0f%% of the body differs from its mirror image; the largest difference is %.1f cm at the %s", 100.0 * off / np, worst * 100, bck_where(C, at, wh, sizeof wh));
}
/* braco ou perna dentro de outra parte: do ponto para fora, a primeira face do corpo e vista por tras.
 * 0 tronco, 1 e 2 antebraco e mao, 3 e 4 perna, 10 e 11 braco (o ombro toca o tronco: nao conta) */
static int bck_limb(const Bck *C, int b) { if (b < 0) return 0; const int r = C->S.nd[b].role, s = C->S.nd[b].side < 0; return r == BCR_UARM ? 10 + s : r == BCR_FARM || r == BCR_HAND || r == BCR_FINGER ? 1 + s : r == BCR_THIGH || r == BCR_SHIN || r == BCR_FOOT || r == BCR_TOE ? 3 + s : 0; }
static void bck_crossing(Bck *C, const BckPt *pt, int np) {
    if (!C->S.njoint || C->inverted > 0.2) return;
    char a[64], b[64]; double area[5] = { 0 }, deep[5] = { 0 }, at[5][3]; int oth[5] = { 0 }, own[5] = { 0 }; const double min = 4e-4 * C->H * C->H;
    for (int i = 0; i < np; i++) {
        const int me = bck_vbone(C, &C->S.m[pt[i].m], pt[i].v), l = bck_limb(C, me); if (l < 1 || l > 4) continue;
        BckHit h, g; if (!bck_ray(&C->T, pt[i].p, pt[i].n, 0.0005 * C->H, 0.3 * C->H, C->body, &h) || !h.back) continue;
        const int ob = bck_vbone(C, &C->S.m[h.m], C->S.m[h.m].t[h.tri * 3]), o = bck_limb(C, ob); if (o == l || o == 9 + l || (o == 0 && l >= 3)) continue;
        const double d[3] = { pt[i].n[0] + 0.3, pt[i].n[1] - 0.2, pt[i].n[2] + 0.25 }; if (!bck_ray(&C->T, pt[i].p, d, 0.0005 * C->H, C->H, C->body, &g) || !g.back) continue;
        area[l] += pt[i].area; if (h.t > deep[l]) { deep[l] = h.t; memcpy(at[l], pt[i].p, 24); oth[l] = ob; own[l] = me; }
    }
    for (int l = 1; l <= 4; l++) if (area[l] > min) { if (l == 4 && area[3] > min && bck_limb(C, oth[4]) == 3) continue;       /* perna com perna: uma linha */
        bck_add(C, deep[l] > 0.01 * C->H ? BF_ERROR : BF_WARN, "body.cross", at[l], "open the pose (A pose, arms 30 to 45 degrees from the body, feet as wide as the hips) or move the part out", "the %s goes into the %s: %.0f cm2, up to %.1f cm deep", bck_bone_txt(C, own[l], a, sizeof a), bck_bone_txt(C, oth[l], b, sizeof b), area[l] * 1e4, deep[l] * 100); }
}
/* pele que aparece por fora da roupa: logo abaixo da pele ha roupa virada para o mesmo lado, e acima nao ha nenhuma */
typedef struct { double area, deep, p[3]; int m, r; } BckPoke;
static int bck_pokecmp(const void *a, const void *b) { const double x = ((const BckPoke *)a)->area, y = ((const BckPoke *)b)->area; return x > y ? -1 : x < y; }
static BckPoke *bck_pokeget(BckPoke *k, int *n, int m, int r) { int q = 0; while (q < *n && (k[q].m != m || k[q].r != r)) q++; if (q == *n) { if (*n == 512) return NULL; memset(&k[q], 0, sizeof *k); k[q].m = m; k[q].r = r; ++*n; } return &k[q]; }
static void bck_clothes(Bck *C, const BckPt *pt, int np) {
    BckScene *S = &C->S; const double H = C->H, u = H * H; char wh[64], fx[420]; BckPoke *k = xalloc(512, sizeof *k); int nk = 0;
    if (C->ncloth && C->inverted < 0.2) for (int i = 0; i < np; i++) {
        BckHit c, b, o; const double in[3] = { -pt[i].n[0], -pt[i].n[1], -pt[i].n[2] };
        if (!bck_ray(&C->T, pt[i].p, in, 0.0002 * H, 0.025 * H, C->cloth, &c) || c.back) continue;
        if (bck_ray(&C->T, pt[i].p, in, 0.0002 * H, 0.1 * H, C->body, &b) && b.t * 0.6 < c.t) continue;
        if (bck_ray(&C->T, pt[i].p, pt[i].n, 1e-5 * H, 0.05 * H, C->cloth, &o)) continue;
        const int nb = bck_nearbone(C, pt[i].p, NULL);
        if (nb >= 0) {                  /* a roupa tem de estar entre a pele e o osso: do outro lado dele e a palmilha ou o forro do calcanhar vistos por dentro */
            const double *A = S->nd[nb].pos, *B = S->nd[nb].tail; double l = 0, t = 0, e = 0; for (int x = 0; x < 3; x++) { l += (B[x] - A[x]) * (B[x] - A[x]); t += (pt[i].p[x] - A[x]) * (B[x] - A[x]); } t = l > 0 ? fmax(0, fmin(1, t / l)) : 0;
            for (int x = 0; x < 3; x++) e += (A[x] + t * (B[x] - A[x]) - pt[i].p[x]) * in[x];
            if (c.t > 0.8 * e) continue;
        } else if (pt[i].n[1] > 0.3 && c.t > 0.005 * H && pt[i].p[1] < C->floor + 0.1 * H) continue;
        int sky = 0; for (int x = 0; x < 6; x++) { double d[3]; for (int y = 0; y < 3; y++) d[y] = pt[i].n[y] + 0.8 * bck_six[x][y]; sky += !bck_ray(&C->T, pt[i].p, d, 0.0003 * H, 10 * H, NULL, &o); } if (sky < 3) continue;      /* escondida num vao da roupa */
        BckPoke *q = bck_pokeget(k, &nk, c.m, nb); if (!q) continue;
        q->area += pt[i].area; if (c.t > q->deep) { q->deep = c.t; memcpy(q->p, pt[i].p, 24); }
    }
    qsort(k, (size_t)nk, sizeof *k, bck_pokecmp); int said = 0; double rest = 0;
    for (int i = 0; i < nk; i++) { if (k[i].area < 1.2e-4 * u) continue; if (said++ >= 8) { rest += k[i].area; continue; }
        bck_add(C, k[i].area > 1e-3 * u && k[i].deep > 0.003 * H ? BF_ERROR : BF_WARN, "cloth.poke", k[i].p, BFIX("push \"%s\" out by %.1f cm there (Shrinkwrap, mode Outside Surface, offset %.3f), and delete or mask the skin that is always covered", S->m[k[i].m].name, k[i].deep * 100 + 0.3, fmax(0.003, 0.002 * H)), "the skin comes through \"%s\" at the %s: %.0f cm2, up to %.1f cm", S->m[k[i].m].name, bck_where(C, k[i].p, wh, sizeof wh), k[i].area * 1e4, k[i].deep * 100); }
    if (said > 8) bck_add(C, BF_WARN, "cloth.poke", NULL, "same as above", "%d more places where the skin comes through, %.0f cm2 in all", said - 8, rest * 1e4);
    /* duas superficies no mesmo lugar piscam */
    nk = 0; BckPt *q; uint8_t *one = xalloc((size_t)S->nm, 1); const int nq = C->nbody + C->ncloth > 1 ? bck_samples(S, C->solid, 30000, &q) : (q = NULL, 0);
    for (int i = 0; i < nq; i++) {
        BckHit h, o; memcpy(one, C->solid, (size_t)S->nm); one[q[i].m] = 0; const double e = 0.0004 * H, nn[3] = { -q[i].n[0], -q[i].n[1], -q[i].n[2] };
        double a[3]; for (int c = 0; c < 3; c++) a[c] = q[i].p[c] + e * q[i].n[c];
        if (!bck_ray(&C->T, a, nn, 0, 2 * e, one, &h) || h.back) continue;
        double v[3][3], n[3]; bck_tri(&S->m[h.m], h.tri, v); bck_cross(v, n); if (n[0] * q[i].n[0] + n[1] * q[i].n[1] + n[2] * q[i].n[2] < 0.97 || bck_ray(&C->T, a, q[i].n, 1e-5 * H, 5 * H, NULL, &o)) continue;
        BckPoke *z = bck_pokeget(k, &nk, q[i].m < h.m ? q[i].m : h.m, q[i].m < h.m ? h.m : q[i].m); if (!z) continue;
        if (z->area == 0) memcpy(z->p, q[i].p, 24);
        z->area += q[i].area;
    }
    qsort(k, (size_t)nk, sizeof *k, bck_pokecmp);
    for (int i = 0; i < nk && i < 4; i++) if (k[i].area > 1e-3 * u) bck_add(C, BF_WARN, "cloth.flicker", k[i].p, "separate them by at least 2 mm, or delete the covered surface", "\"%s\" and \"%s\" lie on the same surface over %.0f cm2: they will flicker", S->m[k[i].m].name, S->m[k[i].r].name, k[i].area * 1e4);
    free(q); free(k);
    /* borda aberta do corpo longe de qualquer outra peca: um buraco que se ve */
    for (int i = 0; i < S->nm; i++) if (C->body[i]) {
        long n = 0; double p[3], w[3] = { 0 }; const BckMesh *m = &S->m[i]; for (int x = 0; x < S->nm; x++) one[x] = x != i;
        for (int v = 0; v < m->nv; v++) if (C->topo[i].border[v]) { for (int c = 0; c < 3; c++) p[c] = m->p[v * 3 + c]; if (S->nm > 1 && bck_near(&C->T, p, 0.02 * H, one, NULL) < 0.0199 * H) continue; const int b = bck_vbone(C, m, v); if (b >= 0 && S->nd[b].role == BCR_FACE) continue;
            BckHit h; int sky = 0; for (int q = 0; q < 6; q++) sky += !bck_ray(&C->T, p, bck_six[q], 0.002 * H, 10 * H, NULL, &h); if (sky < 2) continue;      /* debaixo da roupa: nao se ve */
            if (!n++) memcpy(w, p, 24); }
        if (n > 8) bck_add(C, n > 24 && n > m->nv / 400 ? BF_WARN : BF_NOTE, "body.hole", w, "close it (mesh.fill_holes, or grid fill), or cover the border with clothing", "\"%s\" has an open border that nothing covers (%ld vertices), first at the %s", m->name, n, bck_where(C, w, wh, sizeof wh)); }
    free(one);
}
