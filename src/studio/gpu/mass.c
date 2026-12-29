/* ---------- studio/gpu/mass.c: a massa interna do penteado, em triangulos (docs/studio/hair.md) ----------
 * So entra onde nao se ve: uma celula e massa quando, em qualquer das 26 direcoes, ha pelo menos `deep` fios (area somada) ate o lado
 * de fora. A superficie disso e tirada por redes de superficie (Gibson 1998) e leva a direcao media dos fios para ser sombreada
 * como fio. Assim contorno, franja e fios soltos sao sempre curvas, em qualquer nivel de detalhe. */
typedef struct { int nv, nt; VwV3 *p, *n, *t; uint32_t *ix; } SgMass;
static void sg_mass_free(SgMass *m) { free(m->p); free(m->n); free(m->t); free(m->ix); memset(m, 0, sizeof *m); }

/* superficie f = 0 de um campo (dentro > 0), um vertice por celula */
static void sg_nets(const float *f, const int n[3], VwV3 o, float h, SgSurf *s) {
    const int nx = n[0], ny = n[1], nz = n[2]; const size_t sx = 1, sy = (size_t)nx, sz = sy * ny; int *id = xalloc(sz * nz, sizeof(int)); int cv = 1024, ct = 2048; memset(s, 0, sizeof *s);
    s->p = xalloc((size_t)cv, sizeof(VwV3)); s->ix = xalloc((size_t)ct * 3, 4); memset(id, 255, sz * nz * sizeof(int));
    for (int z = 0; z + 1 < nz; z++) for (int y = 0; y + 1 < ny; y++) for (int x = 0; x + 1 < nx; x++) {
        const size_t i = z * sz + y * sy + x; float v[8]; int m = 0; for (int c = 0; c < 8; c++) { v[c] = f[i + (c & 1) * sx + (c >> 1 & 1) * sy + (size_t)(c >> 2) * sz]; if (v[c] > 0) m |= 1 << c; } if (m == 0 || m == 255) continue;
        VwV3 a = vw_v3(0, 0, 0); int k = 0;
        for (int c = 0; c < 8; c++) for (int b = 1; b < 8; b <<= 1) if (!(c & b) && ((m >> c ^ m >> (c | b)) & 1)) { const float t = v[c] / (v[c] - v[c | b]); a = vw3_add(a, vw_v3((c & 1) + (b == 1 ? t : 0), (c >> 1 & 1) + (b == 2 ? t : 0), (c >> 2) + (b == 4 ? t : 0))); k++; }
        if (s->nv == cv) { cv *= 2; s->p = realloc(s->p, (size_t)cv * sizeof(VwV3)); if (!s->p) abort(); }
        a = vw3_mul(a, 1.f / (float)k); id[i] = s->nv; s->p[s->nv++] = vw_v3(o.x + ((float)x + a.x) * h, o.y + ((float)y + a.y) * h, o.z + ((float)z + a.z) * h);
    }
    const size_t st[3] = {sx, sy, sz};
    for (int z = 1; z + 1 < nz; z++) for (int y = 1; y + 1 < ny; y++) for (int x = 1; x + 1 < nx; x++) for (int a = 0; a < 3; a++) {
        const size_t i = z * sz + y * sy + x; const int in = f[i] > 0; if (in == (f[i + st[a]] > 0)) continue;
        const size_t u = st[(a + 1) % 3], w = st[(a + 2) % 3]; const int q[4] = {id[i - u - w], id[i - w], id[i], id[i - u]}; if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (s->nt + 2 > ct) { ct *= 2; s->ix = realloc(s->ix, (size_t)ct * 12); if (!s->ix) abort(); }
        uint32_t *t = s->ix + (size_t)s->nt * 3; const int r = !in; t[0] = (uint32_t)q[0]; t[1] = (uint32_t)q[r ? 2 : 1]; t[2] = (uint32_t)q[r ? 1 : 2]; t[3] = (uint32_t)q[0]; t[4] = (uint32_t)q[r ? 3 : 2]; t[5] = (uint32_t)q[r ? 2 : 3]; s->nt += 2;
    }
    free(id); s->n = xalloc((size_t)s->nv + 1, sizeof(VwV3));
    for (int t = 0; t < s->nt; t++) { const uint32_t *x = s->ix + (size_t)t * 3; const VwV3 c = vw3_cross(vw3_sub(s->p[x[1]], s->p[x[0]]), vw3_sub(s->p[x[2]], s->p[x[0]])); for (int k = 0; k < 3; k++) s->n[x[k]] = vw3_add(s->n[x[k]], c); }
    for (int i = 0; i < s->nv; i++) s->n[i] = vw3_norm(s->n[i]);
}
static void sg_surf_free(SgSurf *s) { free(s->p); free(s->n); free(s->ix); memset(s, 0, sizeof *s); }
static void sg_surf_smooth(SgSurf *s, int it, float shrink) {      /* media dos vizinhos, puxando para dentro para nunca sair do miolo */
    VwV3 *a = xalloc((size_t)s->nv + 1, sizeof *a); int *c = xalloc((size_t)s->nv + 1, sizeof(int));
    for (int k = 0; k < it; k++) {
        memset(a, 0, (size_t)s->nv * sizeof *a); memset(c, 0, (size_t)s->nv * sizeof(int)); for (int t = 0; t < s->nt; t++) for (int e = 0; e < 3; e++) { const uint32_t u = s->ix[t * 3 + e], v = s->ix[t * 3 + (e + 1) % 3]; a[u] = vw3_add(a[u], s->p[v]); a[v] = vw3_add(a[v], s->p[u]); c[u]++; c[v]++; }
        for (int i = 0; i < s->nv; i++) if (c[i]) s->p[i] = sg_mix(s->p[i], vw3_mul(a[i], 1.f / (float)c[i]), .6f);
    }
    for (int i = 0; i < s->nv; i++) s->p[i] = vw3_sub(s->p[i], vw3_mul(s->n[i], shrink));
    free(a); free(c);
}
static void sg_mass_big(SgSurf *s) {      /* pedacinho solto da massa apareceria entre fios esparsos: fica so o que e grande */
    int *r = xalloc((size_t)s->nv + 1, sizeof(int)), *c = xalloc((size_t)s->nv + 1, sizeof(int)), k = 0; for (int i = 0; i < s->nv; i++) r[i] = i;
    #define SG_ROOT(x) ({ int a_ = (x); while (r[a_] != a_) a_ = r[a_] = r[r[a_]]; a_; })
    for (int t = 0; t < s->nt; t++) for (int e = 1; e < 3; e++) { const int a = SG_ROOT((int)s->ix[t * 3L]), b = SG_ROOT((int)s->ix[t * 3L + e]); if (a != b) r[a > b ? a : b] = a > b ? b : a; }
    for (int t = 0; t < s->nt; t++) c[SG_ROOT((int)s->ix[t * 3L])]++; for (int t = 0; t < s->nt; t++) if (c[SG_ROOT((int)s->ix[t * 3L])] >= 150) { memmove(s->ix + k * 3L, s->ix + t * 3L, 12); k++; } s->nt = k; free(r); free(c);
}
static int sg_mass_make(SgMass *m, const SgVol *v, const SgSdf *sdf, float deep) {
    const int nx = v->n[0], ny = v->n[1], nz = v->n[2]; const size_t N = (size_t)nx * ny * nz; float *mn = xalloc(N, sizeof(float)), *r = xalloc(N, sizeof(float)); uint8_t *in = xalloc(N, 1); memset(m, 0, sizeof *m);
    for (int z = 0; z < nz; z++) for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) in[sg_vi(v, x, y, z)] = sdf && sg_sdf_at(sdf, vw_v3(v->o.x + ((float)x + .5f) * v->h, v->o.y + ((float)y + .5f) * v->h, v->o.z + ((float)z + .5f) * v->h), NULL) < 0;
    for (size_t i = 0; i < N; i++) mn[i] = 1e6f;
    for (int d = 0; d < 27; d++) {
        const int dx = d % 3 - 1, dy = d / 3 % 3 - 1, dz = d / 9 - 1; if (!dx && !dy && !dz) continue; const float l = v->h * sqrtf((float)(dx * dx + dy * dy + dz * dz));
        for (int a = 0; a < nz; a++) { const int z = dz > 0 ? nz - 1 - a : a; for (int b = 0; b < ny; b++) { const int y = dy > 0 ? ny - 1 - b : b; for (int c = 0; c < nx; c++) {
            const int x = dx > 0 ? nx - 1 - c : c, X = x + dx, Y = y + dy, Z = z + dz; const size_t i = sg_vi(v, x, y, z); const float q = X >= 0 && Y >= 0 && Z >= 0 && X < nx && Y < ny && Z < nz ? r[sg_vi(v, X, Y, Z)] : 0;
            r[i] = in[i] ? 1e6f : q + v->rho[i] * l; if (q < mn[i]) mn[i] = q;      /* conta so o que esta entre a celula e o lado de fora */
        } } }
    }
    for (size_t i = 0; i < N; i++) r[i] = v->rho[i] * v->h < .25f ? 0 : fminf(mn[i], 3 * deep);      /* so onde ha fios */
    for (size_t i = 0; i < N; i++) r[i] -= deep;
    for (size_t i = 0; i < N; i++) if (in[i]) r[i] = -.01f * deep;
    SgSurf s; sg_nets(r, v->n, vw_v3(v->o.x + .5f * v->h, v->o.y + .5f * v->h, v->o.z + .5f * v->h), v->h, &s); sg_mass_big(&s); if (s.nt) sg_surf_smooth(&s, 4, v->h * .6f);
    m->nv = s.nv; m->nt = s.nt; m->p = s.p; m->n = s.n; m->ix = s.ix; m->t = xalloc((size_t)s.nv + 1, sizeof(VwV3));
    for (int i = 0; i < s.nv; i++) {
        const int x = (int)((s.p[i].x - v->o.x) / v->h), y = (int)((s.p[i].y - v->o.y) / v->h), z = (int)((s.p[i].z - v->o.z) / v->h); VwV3 t = vw_v3(0, 1, 0);
        if (x >= 0 && y >= 0 && z >= 0 && x < nx && y < ny && z < nz) { const float *q = v->tan + sg_vi(v, x, y, z) * 3; const VwV3 e = vw_v3(q[0], q[1], q[2]); if (vw3_len(e) > 1e-6f) t = vw3_norm(e); }
        m->t[i] = t;
    }
    free(mn); free(r); free(in); return m->nt;
}

