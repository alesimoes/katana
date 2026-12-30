/* ---------- studio/tech/mesh.c: malha, formas neutras, normais, curvatura, leitura e gravacao de GLB ---------- */
typedef struct { uint8_t *px; int w, h; } TqTex;      /* RGBA8 em sRGB; repete nas bordas */
typedef struct {
    int nv, nt; TqV *p, *n; float (*uv)[2]; int (*t)[3];
    float *k;                    /* por vertice: relevo local, -1 fundo de canto .. +1 quina (tq_mesh_curve); pode faltar */
    uint16_t *m;                 /* por triangulo: material; pode faltar */
} TqMesh;
static void tq_mesh_alloc(TqMesh *m, int nv, int nt) { memset(m, 0, sizeof *m); m->nv = nv; m->nt = nt; m->p = xalloc((size_t)nv, sizeof(TqV)); m->n = xalloc((size_t)nv, sizeof(TqV)); m->uv = xalloc((size_t)nv, sizeof *m->uv); m->t = xalloc((size_t)nt, sizeof *m->t); }
static void tq_mesh_free(TqMesh *m) { free(m->p); free(m->n); free(m->uv); free(m->t); free(m->k); free(m->m); memset(m, 0, sizeof *m); }
static void *tq_grow(void *p, size_t n, size_t sz) { p = realloc(p, n * sz + 1); if (!p) die("studio: out of memory"); return p; }
static void tq_mesh_box(const TqMesh *m, TqV *lo, TqV *hi) { *lo = tq_g(1e9f); *hi = tq_g(-1e9f); for (int i = 0; i < m->nv; i++) { *lo = tq_vmin(*lo, m->p[i]); *hi = tq_vmax(*hi, m->p[i]); } }
/* o mesmo ponto com outra normal ou outro uv vira um numero so: id[i] = primeiro vertice naquela posicao */
static int *tq_weld(const TqMesh *m) {
    size_t cap = 16; while (cap < (size_t)m->nv * 2) cap *= 2; int *tab = xalloc(cap, 4), *id = xalloc((size_t)m->nv, 4);
    for (int i = 0; i < m->nv; i++) {
        const TqV q = {m->p[i].x + 0.f, m->p[i].y + 0.f, m->p[i].z + 0.f}; uint32_t b[3]; memcpy(b, &q, 12); for (int k = 0; k < 3; k++) if (b[k] == 0x80000000u) b[k] = 0; size_t h = tq_hash2(tq_hash2(b[0], b[1]), b[2]) & (cap - 1);
        for (;; h = (h + 1) & (cap - 1)) { if (!tab[h]) { tab[h] = i + 1; id[i] = i; break; } const TqV *o = &m->p[tab[h] - 1]; if (o->x == q.x && o->y == q.y && o->z == q.z) { id[i] = tab[h] - 1; break; } }
    }
    free(tab); return id;
}
/* normais suaves pesadas pelo angulo; crease (graus) separa: vertices no mesmo ponto so se juntam se as normais ficarem a menos disso */
static void tq_mesh_normals(TqMesh *m, float crease) {
    int *id = tq_weld(m); TqV *own = xalloc((size_t)m->nv, sizeof(TqV)); const float cr = cosf(crease * TQ_PI / 180);
    for (int f = 0; f < m->nt; f++) {
        const int *t = m->t[f]; const TqV a = m->p[t[0]], n = tq_cross(tq_sub(m->p[t[1]], a), tq_sub(m->p[t[2]], a)); if (tq_dot(n, n) < 1e-30f) continue; const TqV u = tq_norm(n);
        for (int k = 0; k < 3; k++) { const TqV c = m->p[t[k]]; const float w = acosf(tq_clamp(tq_dot(tq_norm(tq_sub(m->p[t[(k + 1) % 3]], c)), tq_norm(tq_sub(m->p[t[(k + 2) % 3]], c))), -1, 1)); own[t[k]] = tq_mad(own[t[k]], u, w); }
    }
    int *next = xalloc((size_t)m->nv, 4), *head = xalloc((size_t)m->nv, 4); for (int i = 0; i < m->nv; i++) head[i] = -1;
    for (int i = 0; i < m->nv; i++) { next[i] = head[id[i]]; head[id[i]] = i; }
    for (int i = 0; i < m->nv; i++) { TqV s = {0}; const TqV u = tq_norm(own[i]); for (int j = head[id[i]]; j >= 0; j = next[j]) if (j == i || tq_dot(u, tq_norm(own[j])) >= cr) s = tq_add(s, own[j]); m->n[i] = tq_norm(s); }
    free(id); free(own); free(next); free(head);
}
/* quinas e cantos: a superficie menos ela mesma alisada numa vizinhanca de raio r (difusao no grafo da malha), em unidades de r */
static void tq_mesh_curve(TqMesh *m, float r) {
    int *id = tq_weld(m); double el = 0; for (int f = 0; f < m->nt; f++) el += tq_len(tq_sub(m->p[m->t[f][0]], m->p[m->t[f][1]])); el /= m->nt > 0 ? m->nt : 1;
    int it = (int)(3 * r * r / (el * el + 1e-20)); if (it < 1) it = 1; if (it > 400) it = 400;
    TqV *a = xalloc((size_t)m->nv, sizeof(TqV)), *b = xalloc((size_t)m->nv, sizeof(TqV)); float *w = xalloc((size_t)m->nv, 4); memcpy(a, m->p, (size_t)m->nv * sizeof(TqV));
    for (int s = 0; s < it; s++) {
        memset(b, 0, (size_t)m->nv * sizeof(TqV)); memset(w, 0, (size_t)m->nv * 4);
        for (int f = 0; f < m->nt; f++) for (int k = 0; k < 3; k++) { const int i = id[m->t[f][k]], j = id[m->t[f][(k + 1) % 3]]; b[i] = tq_add(b[i], a[j]); w[i]++; b[j] = tq_add(b[j], a[i]); w[j]++; }
        for (int i = 0; i < m->nv; i++) if (w[i] > 0) a[i] = tq_mix(a[i], tq_mul(b[i], 1 / w[i]), .5f);
    }
    if (!m->k) m->k = xalloc((size_t)m->nv, 4);
    for (int i = 0; i < m->nv; i++) { const float q = 4 * tq_dot(tq_sub(m->p[i], a[id[i]]), m->n[i]) / r; m->k[i] = tq_clamp(q > .12f ? (q - .12f) * 1.15f : q < -.12f ? (q + .12f) * 1.15f : 0, -1, 1); }      /* faceta de malha grossa nao e quina */
    free(id); free(a); free(b); free(w);
}
static void tq_mesh_move(TqMesh *m, float s, TqV d) { for (int i = 0; i < m->nv; i++) m->p[i] = tq_mad(d, m->p[i], s); }
static void tq_mesh_turn(TqMesh *m, TqV axis, float deg) {      /* Rodrigues */
    axis = tq_norm(axis); const float c = cosf(deg * TQ_PI / 180), s = sinf(deg * TQ_PI / 180);
    for (int i = 0; i < m->nv; i++) for (int k = 0; k < 2; k++) { TqV *q = k ? &m->n[i] : &m->p[i]; *q = tq_add(tq_add(tq_mul(*q, c), tq_mul(tq_cross(axis, *q), s)), tq_mul(axis, tq_dot(axis, *q) * (1 - c))); }
}

/* ---- formas neutras ---- */
static void tq_grid(TqMesh *m, int nu, int nv) {      /* uma folha (nu+1) x (nv+1) com uv e triangulos; quem chama poe as posicoes */
    tq_mesh_alloc(m, (nu + 1) * (nv + 1), nu * nv * 2); int f = 0;
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) { float *u = m->uv[j * (nu + 1) + i]; u[0] = (float)i / nu; u[1] = (float)j / nv; }
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { const int a = j * (nu + 1) + i, b = a + 1, c = a + nu + 1, d = c + 1; const int q[2][3] = {{a, c, b}, {b, c, d}}, r[2][3] = {{a, c, d}, {a, d, b}}; memcpy(m->t[f], (i + j) & 1 ? r : q, sizeof q); f += 2; }
}
/* plano em xz virado para cima, centro na origem */
static void tq_plane(TqMesh *m, float w, float d, int nu, int nv) { tq_grid(m, nu, nv); for (int i = 0; i < m->nv; i++) { m->p[i] = tq_v((m->uv[i][0] - .5f) * w, 0, (m->uv[i][1] - .5f) * d); m->n[i] = tq_v(0, 1, 0); } }
/* capsula em pe (h = trecho reto; h 0 = esfera). uv em metros reais nao cabe numa esfera: u da a volta, v sobe pelo comprimento do perfil */
static void tq_capsule(TqMesh *m, float r, float h, int nu, int nv) {
    tq_grid(m, nu, nv); const float L = TQ_PI * r + h;
    for (int i = 0; i < m->nv; i++) {
        const float a = 2 * TQ_PI * m->uv[i][0], s = (1 - m->uv[i][1]) * L; float y, c, ny; if (s < TQ_PI * r / 2) { const float q = s / r - TQ_PI / 2; ny = sinf(q); c = cosf(q); y = -h / 2 + r * ny; } else if (s < TQ_PI * r / 2 + h) { ny = 0; c = 1; y = s - TQ_PI * r / 2 - h / 2; } else { const float q = (s - h) / r - TQ_PI / 2; ny = sinf(q); c = cosf(q); y = h / 2 + r * ny; }
        const int seam = m->uv[i][0] >= 1; const float ca = seam ? 1 : cosf(a), sa = seam ? 0 : sinf(a); if (m->uv[i][1] <= 0 || m->uv[i][1] >= 1) c = 0;
        m->n[i] = tq_norm(tq_v(c * ca, ny, -c * sa)); m->p[i] = tq_v(r * c * ca, y, -r * c * sa);
    }
}
/* bloco com quinas arredondadas: cubo cheio de pontos, cada um puxado para a distancia r do bloco menor */
static void tq_block(TqMesh *m, TqV size, float r, int n) {
    tq_mesh_alloc(m, 6 * (n + 1) * (n + 1), 12 * n * n); int v = 0, f = 0; const TqV hs = tq_mul(size, .5f), in = tq_v(hs.x - r, hs.y - r, hs.z - r);
    for (int s = 0; s < 6; s++) {
        const int ax = s / 2, base = v; const float sg = s & 1 ? 1.f : -1.f;
        for (int j = 0; j <= n; j++) for (int i = 0; i <= n; i++, v++) {
            /* mais pontos perto das quinas, onde esta o raio */
            const float a = -cosf(TQ_PI * (float)i / n), b = -cosf(TQ_PI * (float)j / n); float q[3]; q[ax] = sg; q[(ax + 1) % 3] = 2 * i == n ? 0 : a; q[(ax + 2) % 3] = 2 * j == n ? 0 : b; const TqV c = tq_v(q[0] * hs.x, q[1] * hs.y, q[2] * hs.z), k = tq_v(tq_clamp(c.x, -in.x, in.x), tq_clamp(c.y, -in.y, in.y), tq_clamp(c.z, -in.z, in.z));
            m->n[v] = tq_norm(tq_sub(c, k)); m->p[v] = tq_mad(k, m->n[v], r); m->uv[v][0] = (float)i / n; m->uv[v][1] = (float)j / n;
        }
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) { const int a = base + j * (n + 1) + i, b = a + 1, c = a + n + 1, d = c + 1; if (s & 1) { const int q[2][3] = {{a, b, d}, {a, d, c}}; memcpy(m->t[f], q, sizeof q); } else { const int q[2][3] = {{a, d, b}, {a, c, d}}; memcpy(m->t[f], q, sizeof q); } f += 2; }
    }
}
/* chao que sobe em curva ate a parede de fundo: sem linha de horizonte */
static void tq_sweep(TqMesh *m, float w, float front, float back, float r, float h) {
    const int nv = 72; tq_grid(m, 1, nv);
    for (int i = 0; i < m->nv; i++) { const int j = i / 2; TqV p, n; const float x = (m->uv[i][0] - .5f) * w; if (j == nv) { p = tq_v(x, 0, front); n = tq_v(0, 1, 0); } else if (j == 0) { p = tq_v(x, h, -back); n = tq_v(0, 0, 1); } else { const float a = (float)(j - 1) / (nv - 2) * TQ_PI / 2; p = tq_v(x, r - r * sinf(a), -back + r - r * cosf(a)); n = tq_v(0, sinf(a), cosf(a)); } m->p[i] = p; m->n[i] = n; }
}
static void tq_mesh_add(TqMesh *d, const TqMesh *s, int mat) {      /* junta s em d */
    const int v0 = d->nv, t0 = d->nt; d->nv += s->nv; d->nt += s->nt;
    d->p = tq_grow(d->p, (size_t)d->nv, sizeof(TqV)); d->n = tq_grow(d->n, (size_t)d->nv, sizeof(TqV)); d->uv = tq_grow(d->uv, (size_t)d->nv, sizeof *d->uv); d->k = tq_grow(d->k, (size_t)d->nv, 4); d->t = tq_grow(d->t, (size_t)d->nt, sizeof *d->t); d->m = tq_grow(d->m, (size_t)d->nt, 2);
    memcpy(d->p + v0, s->p, (size_t)s->nv * sizeof(TqV)); memcpy(d->n + v0, s->n, (size_t)s->nv * sizeof(TqV)); memcpy(d->uv + v0, s->uv, (size_t)s->nv * sizeof *d->uv); if (s->k) memcpy(d->k + v0, s->k, (size_t)s->nv * 4); else memset(d->k + v0, 0, (size_t)s->nv * 4);
    for (int i = 0; i < s->nt; i++) { for (int k = 0; k < 3; k++) d->t[t0 + i][k] = s->t[i][k] + v0; d->m[t0 + i] = (uint16_t)(mat < 0 ? (s->m ? s->m[i] : 0) : mat); }
}

/* ---- GLB: malhas na pose de descanso (com a pele aplicada), cor e textura de base. Arquivo de fora: tudo conferido ---- */
typedef struct { char name[64]; TqV base, emit; float metal, rough, cut, metal1, rough1; int tex, blend, mr, nrm, emi; } TqGMat;      /* metal1, rough1: os fatores do arquivo; mr, nrm, emi: imagens lidas so com g_tq_maps */
static int g_tq_maps;
typedef struct { TqMesh mesh; int nmat, ntex; TqGMat *mat; TqTex *tex; char (*part)[64]; int npart; uint16_t *pt; } TqGlb;      /* pt: parte (nome da malha) de cada triangulo */
static void tq_glb_free(TqGlb *g) { tq_mesh_free(&g->mesh); for (int i = 0; i < g->ntex; i++) free(g->tex[i].px); free(g->tex); free(g->mat); free(g->part); free(g->pt); memset(g, 0, sizeof *g); }
typedef struct { JV js; const uint8_t *bin; size_t nbin; } TqGF;
static const JV *tq_gat(const JV *js, const char *k, int i) { const JV *v = jget(js, k); return v && v->t == J_ARR && i >= 0 && (size_t)i < v->n && v->v[i].t == J_OBJ ? &v->v[i] : NULL; }
static int tq_gint(const JV *o, const char *k, int def) { const double d = jnum(o, k, def); return d > -2e9 && d < 2e9 ? (int)d : def; }
static float *tq_gacc(const TqGF *g, int i, int want, int *count) {      /* acessor como float, want por elemento */
    const JV *a = tq_gat(&g->js, "accessors", i), *bv = a ? tq_gat(&g->js, "bufferViews", tq_gint(a, "bufferView", -1)) : NULL; if (!bv || tq_gint(bv, "buffer", 0)) return NULL;
    const char *ty = jstr(a, "type"); const int n = tq_gint(a, "count", 0), ct = tq_gint(a, "componentType", 0), nc = !ty ? 0 : !strcmp(ty, "SCALAR") ? 1 : !strcmp(ty, "VEC2") ? 2 : !strcmp(ty, "VEC3") ? 3 : !strcmp(ty, "VEC4") ? 4 : !strcmp(ty, "MAT4") ? 16 : 0, cs = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : ct == 5121 || ct == 5120 ? 1 : 0;
    const JV *nm = jget(a, "normalized"); const int norm = nm && nm->t == J_BOOL && nm->i; int st = tq_gint(bv, "byteStride", 0); if (st <= 0) st = nc * cs; const double off = jnum(a, "byteOffset", 0) + jnum(bv, "byteOffset", 0);
    if (n < 1 || n > 50000000 || !nc || !cs || off < 0 || off + (double)st * (n - 1) + nc * cs > (double)g->nbin) return NULL;
    float *o = xalloc((size_t)n * want, 4); const uint8_t *p = g->bin + (size_t)off;
    for (int e = 0; e < n; e++, p += st) for (int k = 0; k < want && k < nc; k++) {
        const uint8_t *q = p + k * cs; float v = 0; uint32_t u4; uint16_t u2;
        if (ct == 5126) { memcpy(&u4, q, 4); if ((u4 >> 23 & 255) != 255) memcpy(&v, q, 4); } else if (ct == 5125) { memcpy(&u4, q, 4); v = (float)u4; if (u4 > 16777216u) { free(o); return NULL; } } else if (ct == 5123) { memcpy(&u2, q, 2); v = norm ? u2 / 65535.f : u2; } else if (ct == 5122) { memcpy(&u2, q, 2); v = norm ? fmaxf((int16_t)u2 / 32767.f, -1) : (int16_t)u2; } else if (ct == 5121) v = norm ? *q / 255.f : *q; else v = norm ? fmaxf((int8_t)*q / 127.f, -1) : (int8_t)*q;
        o[(size_t)e * want + k] = v;
    }
    *count = n; return o;
}
static void tq_m4mul(const float *a, const float *b, float *o) { float r[16]; for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) r[c * 4 + i] = a[i] * b[c * 4] + a[4 + i] * b[c * 4 + 1] + a[8 + i] * b[c * 4 + 2] + a[12 + i] * b[c * 4 + 3]; memcpy(o, r, 64); }
static void tq_gfloats(const JV *o, const char *k, float *d, int n) { const JV *v = jget(o, k); if (v && v->t == J_ARR && v->n == (size_t)n) for (int i = 0; i < n; i++) if (v->v[i].t == J_NUM) d[i] = (float)v->v[i].num; }
static void tq_gworld(const JV *js, int i, const int *par, float *w, uint8_t *done, int depth) {
    if (done[i] || depth > 512) return;
    const JV *n = tq_gat(js, "nodes", i); float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (n && jget(n, "matrix")) tq_gfloats(n, "matrix", m, 16);
    else if (n) { float t[3] = {0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1}; tq_gfloats(n, "translation", t, 3); tq_gfloats(n, "rotation", q, 4); tq_gfloats(n, "scale", s, 3); const float x = q[0], y = q[1], z = q[2], v = q[3];
        const float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * v), 2 * (x * z - y * v), 2 * (x * y - z * v), 1 - 2 * (x * x + z * z), 2 * (y * z + x * v), 2 * (x * z + y * v), 2 * (y * z - x * v), 1 - 2 * (x * x + y * y)}; for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) m[c * 4 + k] = r[c * 3 + k] * s[c]; memcpy(m + 12, t, 12); }
    done[i] = 1; if (par[i] >= 0) { tq_gworld(js, par[i], par, w, done, depth + 1); tq_m4mul(w + 16 * par[i], m, w + 16 * i); } else memcpy(w + 16 * i, m, 64);
}
static TqV tq_m4p(const float *m, TqV p, float w) { return tq_v(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12] * w, m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13] * w, m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14] * w); }
static void tq_gprim(TqGlb *o, const TqGF *g, const JV *pr, const float *world, const float *jm, int nj, int part) {
    const JV *at = jget(pr, "attributes"); int nv, ni, nn, nu, nw, nk; if (tq_gint(pr, "mode", 4) != 4) return; float *p = tq_gacc(g, tq_gint(at, "POSITION", -1), 3, &nv); if (!p) return;
    float *id = tq_gacc(g, tq_gint(pr, "indices", -1), 1, &ni), *nr = tq_gacc(g, tq_gint(at, "NORMAL", -1), 3, &nn), *uv = tq_gacc(g, tq_gint(at, "TEXCOORD_0", -1), 2, &nu), *jo = tq_gacc(g, tq_gint(at, "JOINTS_0", -1), 4, &nk), *we = tq_gacc(g, tq_gint(at, "WEIGHTS_0", -1), 4, &nw);
    if (!id) ni = nv;
    const int skin = jm && jo && we && nk == nv && nw == nv; TqMesh m; tq_mesh_alloc(&m, nv, ni / 3); int f = 0;
    for (int i = 0; i < nv; i++) {
        float b[16]; memcpy(b, world, 64); if (skin) { float s = 0; memset(b, 0, 64); for (int k = 0; k < 4; k++) { const int j = (int)jo[4 * i + k]; const float w = we[4 * i + k]; if (w <= 0 || j < 0 || j >= nj) continue; s += w; for (int c = 0; c < 16; c++) b[c] += w * jm[16 * j + c]; } if (s > 0) for (int c = 0; c < 16; c++) b[c] /= s; else memcpy(b, world, 64); }
        m.p[i] = tq_m4p(b, tq_v(p[3 * i], p[3 * i + 1], p[3 * i + 2]), 1); if (nr && nn == nv) m.n[i] = tq_norm(tq_m4p(b, tq_v(nr[3 * i], nr[3 * i + 1], nr[3 * i + 2]), 0)); if (uv && nu == nv) { m.uv[i][0] = uv[2 * i]; m.uv[i][1] = uv[2 * i + 1]; }
    }
    for (int i = 0; i + 2 < ni; i += 3) { int ok = 1; for (int k = 0; k < 3; k++) { const int v = id ? (int)id[i + k] : i + k; if (v < 0 || v >= nv) ok = 0; m.t[f][k] = v; } f += ok; }
    m.nt = f; if (!nr || nn != nv) tq_mesh_normals(&m, 180);
    const int t0 = o->mesh.nt; int mt = tq_gint(pr, "material", -1); if (mt < 0 || mt >= o->nmat) mt = 0; tq_mesh_add(&o->mesh, &m, mt); o->pt = tq_grow(o->pt, (size_t)o->mesh.nt, 2); for (int i = t0; i < o->mesh.nt; i++) o->pt[i] = (uint16_t)part;
    tq_mesh_free(&m); free(p); free(id); free(nr); free(uv); free(jo); free(we);
}
static int tq_glb_load(TqGlb *o, const char *path, char *err, size_t cap) {
    memset(o, 0, sizeof *o); int64_t sz = 0; const uint8_t *b = map_file(path, &sz); if (!b) { snprintf(err, cap, "cannot open %s", path); return 0; }
    TqGF g = {0}; int ok = 0; float *w = NULL; int *par = NULL; uint8_t *dn = NULL;
    if (sz < 28 || memcmp(b, "glTF", 4)) { snprintf(err, cap, "%s is not a .glb file", path); goto end; }
    const uint32_t jn = im_le32(b + 12); if (jn > sz - 28) { snprintf(err, cap, "%s is cut short", path); goto end; }
    JP jp = {(const char *)b + 20, (const char *)b + 20 + jn, 0}; jp_value(&jp, &g.js, 0); g.bin = b + 28 + jn; g.nbin = im_le32(b + 20 + jn); if (jp.err || g.nbin > (size_t)(sz - 28 - jn)) { snprintf(err, cap, "%s: damaged header", path); goto end; }
    const JV *js = &g.js, *a = jget(js, "materials"); o->nmat = a && a->t == J_ARR && a->n ? (int)a->n : 1; o->mat = xalloc((size_t)o->nmat, sizeof *o->mat); a = jget(js, "images"); o->ntex = a && a->t == J_ARR ? (int)a->n : 0; o->tex = xalloc((size_t)o->ntex, sizeof *o->tex);
    for (int i = 0; i < o->nmat; i++) {
        TqGMat *m = &o->mat[i]; const JV *q = tq_gat(js, "materials", i), *pb = jget(q, "pbrMetallicRoughness"); float c[4] = {1, 1, 1, 1}; const char *nm = jstr(q, "name"), *am = jstr(q, "alphaMode"); snprintf(m->name, sizeof m->name, "%s", nm ? nm : ""); tq_gfloats(pb, "baseColorFactor", c, 4);
        m->base = tq_v(c[0], c[1], c[2]); m->metal = (float)jnum(pb, "metallicFactor", 1); m->rough = (float)jnum(pb, "roughnessFactor", 1); m->blend = am && strcmp(am, "OPAQUE"); m->cut = (float)jnum(q, "alphaCutoff", .5);
        const JV *t = tq_gat(js, "textures", tq_gint(jget(pb, "baseColorTexture"), "index", -1)); m->tex = t ? tq_gint(t, "source", -1) : -1; if (m->tex >= o->ntex) m->tex = -1;
        m->metal1 = m->metal; m->rough1 = m->rough; m->mr = m->nrm = m->emi = -1; { float ef[3] = {0}; tq_gfloats(q, "emissiveFactor", ef, 3); m->emit = tq_v(ef[0], ef[1], ef[2]); }
        if (g_tq_maps) { const JV *x[3] = {jget(pb, "metallicRoughnessTexture"), jget(q, "normalTexture"), jget(q, "emissiveTexture")}; int *o3[3] = {&m->mr, &m->nrm, &m->emi}; for (int k = 0; k < 3; k++) { const JV *y = tq_gat(js, "textures", tq_gint(x[k], "index", -1)); if (y) *o3[k] = tq_gint(y, "source", -1); if (*o3[k] >= o->ntex) *o3[k] = -1; } }
        if (jget(pb, "metallicRoughnessTexture") && m->rough >= 1) { m->rough = .6f; m->metal = 0; }      /* so a cor e lida das texturas */
    }
    for (int i = 0; i < o->ntex; i++) {
        int used = 0; for (int k = 0; k < o->nmat; k++) used |= o->mat[k].tex == i || (g_tq_maps && (o->mat[k].mr == i || o->mat[k].nrm == i || o->mat[k].emi == i)); const JV *im = tq_gat(js, "images", i), *bv = tq_gat(js, "bufferViews", tq_gint(im, "bufferView", -1)); if (!used || !bv) continue;
        const double of = jnum(bv, "byteOffset", 0), ln = jnum(bv, "byteLength", 0); if (of < 0 || ln < 8 || of + ln > (double)g.nbin) continue; Img px; char e[200] = ""; memset(&px, 0, sizeof px); im_want_alpha = 1; const int good = img_decode(g.bin + (size_t)of, (size_t)ln, &px, 0, e, sizeof e); im_want_alpha = 0; if (!good) continue;
        TqTex *t = &o->tex[i]; t->w = px.w; t->h = px.h; t->px = xalloc((size_t)px.w * px.h, 4); for (size_t q = 0; q < (size_t)px.w * px.h; q++) { memcpy(t->px + 4 * q, px.rgb + 3 * q, 3); t->px[4 * q + 3] = px.alpha ? px.alpha[q] : 255; } free(px.rgb); free(px.alpha);
    }
    a = jget(js, "nodes"); const int nn = a && a->t == J_ARR ? (int)a->n : 0; w = xalloc((size_t)nn, 64); par = xalloc((size_t)nn, 4); dn = xalloc((size_t)nn, 1); for (int i = 0; i < nn; i++) par[i] = -1;
    for (int i = 0; i < nn; i++) { const JV *c = jget(tq_gat(js, "nodes", i), "children"); if (c && c->t == J_ARR) for (size_t k = 0; k < c->n; k++) { const int j = (int)c->v[k].i; if (j >= 0 && j < nn && j != i) par[j] = i; } }
    for (int i = 0; i < nn; i++) tq_gworld(js, i, par, w, dn, 0);
    a = jget(js, "meshes"); o->npart = a && a->t == J_ARR ? (int)a->n : 0; o->part = xalloc((size_t)o->npart, 64);
    for (int i = 0; i < nn; i++) {
        const JV *no = tq_gat(js, "nodes", i); const int mi = tq_gint(no, "mesh", -1); const JV *me = tq_gat(js, "meshes", mi), *ps = jget(me, "primitives"), *sk = tq_gat(js, "skins", tq_gint(no, "skin", -1)), *jl = jget(sk, "joints"); if (!ps || ps->t != J_ARR) continue; const char *nm = jstr(me, "name"); snprintf(o->part[mi], 64, "%s", nm ? nm : "");
        float *jm = NULL; int nj = 0; if (jl && jl->t == J_ARR) { nj = (int)jl->n; int nb; float *ib = tq_gacc(&g, tq_gint(sk, "inverseBindMatrices", -1), 16, &nb); jm = xalloc((size_t)nj, 64); for (int k = 0; k < nj; k++) { const int j = (int)jl->v[k].i; if (j < 0 || j >= nn) continue; if (ib && k < nb) tq_m4mul(w + 16 * j, ib + 16 * k, jm + 16 * k); else memcpy(jm + 16 * k, w + 16 * j, 64); } free(ib); }
        for (size_t k = 0; k < ps->n; k++) tq_gprim(o, &g, &ps->v[k], w + 16 * i, jm, nj, mi);
        free(jm);
    }
    ok = o->mesh.nt > 0; if (!ok) snprintf(err, cap, "%s has no triangles", path);
end:
    free(w); free(par); free(dn); jv_free(&g.js);
    munmap((void *)(uintptr_t)b, (size_t)sz);
    if (!ok) tq_glb_free(o);
    return ok;
}
/* grava uma malha num GLB de uma peca so */
static int tq_glb_save(const TqMesh *m, const char *path, const char *name, TqV base, float metal, float rough) {
    TqV lo, hi; tq_mesh_box(m, &lo, &hi); const size_t a = (size_t)m->nv * 12, b = (size_t)m->nv * 8, c = (size_t)m->nt * 12, nb = 2 * a + b + c; char j[1800];
    int n = snprintf(j, sizeof j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana studio\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"%.60s\"}],\"meshes\":[{\"name\":\"%.60s\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},\"indices\":3,\"material\":0}]}],"
        "\"materials\":[{\"doubleSided\":true,\"pbrMetallicRoughness\":{\"baseColorFactor\":[%g,%g,%g,1],\"metallicFactor\":%g,\"roughnessFactor\":%g}}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]},{\"bufferView\":1,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":%d,\"type\":\"VEC2\"},{\"bufferView\":3,\"componentType\":5125,\"count\":%d,\"type\":\"SCALAR\"}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},"
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}],\"buffers\":[{\"byteLength\":%zu}]}", name, name, base.x, base.y, base.z, metal, rough, m->nv, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, m->nv, m->nv, m->nt * 3, a, a, a, 2 * a, b, 2 * a + b, c, nb);
    for (; n & 3; n++) j[n] = ' ';
    if (28 + (size_t)n + nb > 0xffffffffu) return 0;
    FILE *f = fopen(path, "wb"); if (!f) return 0; const uint32_t h[5] = {0x46546C67u, 2, (uint32_t)(28 + (size_t)n + nb), (uint32_t)n, 0x4E4F534Au}, q[2] = {(uint32_t)nb, 0x004E4942u};
    fwrite(h, 4, 5, f); fwrite(j, 1, (size_t)n, f); fwrite(q, 4, 2, f); fwrite(m->p, 1, a, f); fwrite(m->n, 1, a, f); fwrite(m->uv, 1, b, f); fwrite(m->t, 1, c, f); const int e = ferror(f); return fclose(f) == 0 && !e;
}
