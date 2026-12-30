/* ============================ trellis: decodificador esparso (forma e material) e a malha ===============================
 * O latente de forma (voxels esparsos de 32 canais numa grade de 32 ou 64) vira, depois de 4 ampliacoes de 2x, um valor por voxel fino:
 * 7 para a forma (vertice dual, 3 marcas de aresta, peso de corte), 6 para o material (cor base, metalico, rugosidade, alfa).
 *
 *   h = from_latent(z)
 *   nivel i (canais 1024, 512, 256, 128, 64): blocks.i.j com `conv` = bloco ConvNeXt:  x += mlp2( silu( mlp0( LN( conv(x) ) ) ) )
 *                                             blocks.i.j com `conv1` = ampliacao (ultima do nivel), abaixo
 *   saida = output_layer( LN(h) sem ganho, eps 1e-5 )
 * Ampliacao (canais C -> Co, grade 2x): to_subdiv(x) da 8 logitos por voxel: o filho s existe se o logito e > 0 e fica em
 * 2 * coordenada + (s & 1, s >> 1 & 1, s >> 2 & 1). y = conv1( silu( LN(x) ) ) tem 8 * Co canais: o filho s leva y[s * Co ..]; o atalho
 * repete cada canal de x 8 * Co / C vezes e reparte do mesmo jeito. Depois: filho = conv2( silu( LN(filho) sem ganho ) ) + atalho.
 * O decodificador de material nao tem to_subdiv: usa os filhos que o de forma previu (guide). As normas dos blocos usam eps 1e-6.
 * A convolucao e a de tlvox.c (tabela de vizinhos), aqui com a tabela montada so com os voxels ocupados (um hash das coordenadas):
 * o vizinho k = (a*3 + b)*3 + c e o deslocamento (a-1, b-1, c-1) em (x, y, z); vizinho ausente conta como zero.
 *
 * Malha (grade dual flexivel): o vertice do voxel fica em (coordenada + 2 * sigmoid(v) - 0.5) / lado - 0.5 (margem de meio voxel). Cada aresta marcada
 * (logito > 0) do voxel, ao longo de x, y ou z, da um quadrilatero com os 4 voxels em volta dela; se um deles nao existe, nada.
 * O quadrilatero e cortado pela diagonal 0-2 se peso0 * peso2 > peso1 * peso3, senao pela 1-3 (peso = softplus).
 *
 * As convolucoes e o MLP dos blocos vao para a placa (tlshape_cu.c, tlshape_vk.c); o resto, e tudo quando nao ha placa, na CPU. Estado: ver docs/trellis.md. */

/* ---------- hash das coordenadas e tabela de vizinhos ---------- */
typedef struct { uint64_t *k; int32_t *v; size_t mask; } TlsHash;
static uint64_t tls_key(int x, int y, int z) { return ((uint64_t)(uint32_t)x << 42) | ((uint64_t)(uint32_t)y << 21) | (uint64_t)(uint32_t)z; }
static size_t tls_mix(uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ULL; k ^= k >> 33; return (size_t)k; }
static void tls_hash_build(TlsHash *H, const int *co, int n) {
    size_t cap = 16; while (cap < (size_t)n * 2 + 2) cap <<= 1;
    H->mask = cap - 1; H->k = xalloc(cap, sizeof(uint64_t)); H->v = xalloc(cap, sizeof(int32_t));
    memset(H->k, 0xFF, cap * sizeof(uint64_t));
    for (int i = 0; i < n; i++) {
        const uint64_t key = tls_key(co[3 * i], co[3 * i + 1], co[3 * i + 2]);
        size_t p = tls_mix(key) & H->mask;
        while (H->k[p] != ~(uint64_t)0 && H->k[p] != key) p = (p + 1) & H->mask;
        H->k[p] = key; H->v[p] = i;
    }
}
static int tls_hash_get(const TlsHash *H, int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0) return -1;
    const uint64_t key = tls_key(x, y, z);
    size_t p = tls_mix(key) & H->mask;
    while (H->k[p] != ~(uint64_t)0) { if (H->k[p] == key) return H->v[p]; p = (p + 1) & H->mask; }
    return -1;
}
static void tls_hash_free(TlsHash *H) { free(H->k); free(H->v); H->k = NULL; H->v = NULL; }
typedef struct { const TlsHash *H; const int *co; int *nb; } TlsNb;
static void tls_nb_job(void *cx, int i0, int i1) {
    const TlsNb *j = cx;
    for (int i = i0; i < i1; i++) {
        const int *c = j->co + 3 * (size_t)i; int *row = j->nb + 27 * (size_t)i;
        for (int k = 0; k < 27; k++) row[k] = k == 13 ? i : tls_hash_get(j->H, c[0] + k / 9 - 1, c[1] + k / 3 % 3 - 1, c[2] + k % 3 - 1);
    }
}
/* tabela [n][27] dos voxels de coordenadas co [n][3] (memoria nova) */
static int *tls_neighbors(const int *co, int n) {
    TlsHash H; tls_hash_build(&H, co, n);
    int *nb = xalloc((size_t)n * 27, sizeof(int));
    TlsNb j = { &H, co, nb }; pool_for(tls_nb_job, &j, n, 256);
    tls_hash_free(&H);
    return nb;
}

/* ---------- o decodificador ---------- */
typedef struct {
    int n, res, C; int *co; float *f;          /* voxels finais: coordenadas [n][3] e valores [n][C] (f = NULL se a ida parou nas coordenadas) */
    int nsub; uint8_t *sub[8]; int subn[8];    /* por ampliacao: quais dos 8 filhos de cada voxel existem, [subn][8] */
} TlsOut;
static void tls_out_free(TlsOut *o) { free(o->co); free(o->f); for (int i = 0; i < o->nsub; i++) free(o->sub[i]); memset(o, 0, sizeof *o); }

static int tls_has(const SdgFile *g, const char *fmt, int a, int b) { char nm[120]; snprintf(nm, sizeof nm, fmt, a, b); return sdg_find(g, nm) != NULL; }
/* norma com ganho e vies de <base>, eps 1e-6, e SiLU se pedido: X [n][C] no lugar */
static int tls_norm(const SdgFile *g, const char *base, float *X, int n, int C, int silu) {
    float *w = tl_vec(g, (uint64_t)C, "%s.weight", base), *b = tl_vec(g, (uint64_t)C, "%s.bias", base);
    const int ok = w && b;
    if (ok) tl_ln(X, X, n, C, 1e-6, w, b, silu);
    free(w); free(b);
    return ok;
}
typedef struct { float *X; size_t n; } TlsAct;
static void tls_silu_job(void *cx, int r0, int r1) { const TlsAct *j = cx; for (size_t i = (size_t)r0 * 4096; i < (size_t)r1 * 4096 && i < j->n; i++) j->X[i] = j->X[i] / (1.0f + expf(-j->X[i])); }
static int tls_width(const SdgFile *g, const char *nm, int d) { const SdgInfo *t = sdg_find(g, nm); return t && d < t->nd ? (int)t->dim[d] : 0; }

/* z [n0][latente] nos voxels co0 [n0][3] de uma grade de lado res0. stop = -1: a ida inteira; stop = k: para depois de k ampliacoes e
 * devolve so as coordenadas (a ultima ampliacao so calcula os filhos). guide = saida do decodificador de forma, para o de material
 * (que nao preve os filhos). 1 = ok; o chamador libera com tls_out_free */
static int tls_decode(const FxDit *F, const float *z, const int *co0, int n0, int res0, int stop, const TlsOut *guide, TlsOut *o) {
    const SdgFile *g = &F->g;
    memset(o, 0, sizeof *o);
    int C = tls_width(g, "from_latent.weight", 1), n = n0, res = res0, ok = 0; char nm[160];
    if (!C || n < 1) { fprintf(stderr, "trellis: decodificador sem from_latent, ou nenhum voxel\n"); return 0; }
    int *co = xalloc((size_t)n * 3, sizeof(int)); memcpy(co, co0, (size_t)n * 3 * sizeof(int));
    float *x = xalloc((size_t)n * C, 4), *t = NULL, *u = NULL; int *nb = NULL;
    if (!tl_lin(F, x, z, n, tls_width(g, "from_latent.weight", 0), 1, "from_latent")) goto done;
    for (int lev = 0; lev < 16; lev++) {
        int j = 0;
        if (tls_has(g, "blocks.%d.%d.conv.weight", lev, 0)) {
            nb = tls_neighbors(co, n);
            const int Mh = tls_width(g, (snprintf(nm, sizeof nm, "blocks.%d.0.mlp.0.weight", lev), nm), 1);
            t = xalloc((size_t)n * C, 4); u = xalloc((size_t)n * (size_t)(Mh > C ? Mh : C), 4);
            for (; tls_has(g, "blocks.%d.%d.conv.weight", lev, j); j++) {
                const double t0 = sdt_now();
                char cv[176]; snprintf(cv, sizeof cv, "blocks.%d.%d.conv", lev, j); snprintf(nm, sizeof nm, "blocks.%d.%d", lev, j);
                if (tsc_conv(g, cv, t, x, n, nb, C, 0, nm) != C) {      /* o bloco inteiro na placa (tsc_conv, tlshape_vk.c); senao, na CPU */
                    if (tlv_conv(g, cv, t, x, n, nb, C) != C) goto done;
                    snprintf(nm, sizeof nm, "blocks.%d.%d.norm", lev, j); if (!tls_norm(g, nm, t, n, C, 0)) goto done;
                    if (!tl_lin(F, u, t, n, C, 1, "blocks.%d.%d.mlp.0", lev, j)) goto done;
                    { TlsAct a = { u, (size_t)n * Mh }; pool_for(tls_silu_job, &a, (int)(((size_t)n * Mh + 4095) / 4096), 4); }
                    if (!tl_lin(F, t, u, n, Mh, 1, "blocks.%d.%d.mlp.2", lev, j)) goto done;
                }
                for (size_t i = 0; i < (size_t)n * C; i++) x[i] += t[i];
                if (getenv("KATANA_TRELLIS_VERBOSE")) fprintf(stderr, "  decodificador: nivel %d bloco %d, %d voxels x %d canais, %.1f s\n", lev, j, n, C, sdt_now() - t0);
            }
            free(t); free(u); t = u = NULL;
        }
        if (!tls_has(g, "blocks.%d.%d.conv1.weight", lev, j)) { free(nb); nb = NULL; break; }      /* ultimo nivel: sem ampliacao */
        /* ---- ampliacao ---- */
        const double t0 = sdt_now();
        snprintf(nm, sizeof nm, "blocks.%d.%d.conv2.weight", lev, j);
        const int Co = tls_width(g, nm, 2), ks = o->nsub;
        if (!Co || (8 * Co) % C || ks >= 8) { fprintf(stderr, "trellis: ampliacao %d.%d com canais %d -> %d\n", lev, j, C, Co); goto done; }
        uint8_t *mask = xalloc((size_t)n * 8, 1);
        o->sub[ks] = mask; o->subn[ks] = n; o->nsub = ks + 1;
        if (guide) {
            if (ks >= guide->nsub || guide->subn[ks] != n) { fprintf(stderr, "trellis: a guia dos filhos nao casa na ampliacao %d (%d voxels)\n", ks, n); goto done; }
            memcpy(mask, guide->sub[ks], (size_t)n * 8);
        } else {
            float *lg = xalloc((size_t)n * 8, 4);
            const int r = tl_lin(F, lg, x, n, C, 1, "blocks.%d.%d.to_subdiv", lev, j);
            for (size_t i = 0; i < (size_t)n * 8; i++) mask[i] = lg[i] > 0;
            free(lg);
            if (!r) goto done;
        }
        size_t nc = 0; for (size_t i = 0; i < (size_t)n * 8; i++) nc += mask[i];
        if (nc < 1 || nc > 0x7FFFFF00u / 27) { fprintf(stderr, "trellis: a ampliacao %d deu %zu voxels\n", ks, nc); goto done; }
        int *cc = xalloc(nc * 3, sizeof(int)), *par = xalloc(nc, sizeof(int)); uint8_t *cs = xalloc(nc, 1); size_t q = 0;
        for (int i = 0; i < n; i++) for (int s = 0; s < 8; s++) if (mask[(size_t)i * 8 + s]) {
            cc[3 * q] = 2 * co[3 * i] + (s & 1); cc[3 * q + 1] = 2 * co[3 * i + 1] + (s >> 1 & 1); cc[3 * q + 2] = 2 * co[3 * i + 2] + (s >> 2 & 1);
            par[q] = i; cs[q] = (uint8_t)s; q++;
        }
        if (stop == ks + 1) {
            free(par); free(cs); free(co); co = cc; n = (int)nc; res *= 2;
            free(x); x = NULL; free(nb); nb = NULL; ok = 1; goto done;
        }
        float *h = xalloc((size_t)n * C, 4); memcpy(h, x, (size_t)n * C * 4);
        snprintf(nm, sizeof nm, "blocks.%d.%d.norm1", lev, j);
        if (!nb) nb = tls_neighbors(co, n);
        float *y = xalloc((size_t)n * 8 * Co, 4);
        snprintf(nm, sizeof nm, "blocks.%d.%d.norm1", lev, j);
        int r = tls_norm(g, nm, h, n, C, 1);
        snprintf(nm, sizeof nm, "blocks.%d.%d.conv1", lev, j);
        r = r && tlv_conv(g, nm, y, h, n, nb, C) == 8 * Co;
        free(h); free(nb); nb = NULL;
        float *hc = xalloc(nc * Co, 4), *xc = xalloc(nc * Co, 4);
        const int rep = 8 * Co / C;
        for (size_t c = 0; c < nc; c++) {
            const float *ys = y + ((size_t)par[c] * 8 + cs[c]) * Co, *xs = x + (size_t)par[c] * C; const int b0 = cs[c] * Co;
            memcpy(hc + c * Co, ys, (size_t)Co * 4);
            float *d = xc + c * Co;
            for (int k = 0; k < Co; k++) d[k] = xs[(b0 + k) / rep];
        }
        free(y); free(x); free(par); free(cs); free(co);
        x = xc; co = cc; n = (int)nc; res *= 2;
        if (!r) { free(hc); goto done; }
        tl_ln(hc, hc, n, Co, 1e-6, NULL, NULL, 1);
        nb = tls_neighbors(co, n);
        t = xalloc((size_t)n * Co, 4);
        snprintf(nm, sizeof nm, "blocks.%d.%d.conv2", lev, j);
        r = tlv_conv(g, nm, t, hc, n, nb, Co) == Co;
        free(hc); free(nb); nb = NULL;
        if (!r) goto done;
        for (size_t i = 0; i < (size_t)n * Co; i++) x[i] += t[i];
        free(t); t = NULL;
        C = Co;
        if (getenv("KATANA_TRELLIS_VERBOSE")) fprintf(stderr, "  decodificador: ampliacao %d -> %d voxels x %d canais (grade %d), %.1f s\n", ks, n, C, res, sdt_now() - t0);
    }
    if (stop >= 0) { fprintf(stderr, "trellis: o decodificador tem menos de %d ampliacoes\n", stop); goto done; }
    {
        const int Cf = tls_width(g, "output_layer.weight", 1);
        if (!Cf) goto done;
        tl_ln(x, x, n, C, 1e-5, NULL, NULL, 0);
        float *out = xalloc((size_t)n * Cf, 4);
        if (!tl_lin(F, out, x, n, C, 1, "output_layer")) { free(out); goto done; }
        o->f = out; o->C = Cf; ok = 1;
    }
done:
    free(x); free(t); free(u); free(nb);
    if (ok) { o->co = co; o->n = n; o->res = res; } else { free(co); tls_out_free(o); }
    return ok;
}

/* ---------- a malha ---------- */
typedef struct { int nv, nt; float *v; int *t, *vox; } TlsMesh;      /* vox [nv]: o voxel de cada vertice */
static void tls_mesh_free(TlsMesh *m) { free(m->v); free(m->t); free(m->vox); memset(m, 0, sizeof *m); }
/* voxels co [n][3] com os 7 valores f [n][7] numa grade de lado res -> vertices em [-0.5, 0.5]^3 e triangulos (so os vertices usados) */
static void tls_mesh(const int *co, const float *f, int n, int res, TlsMesh *m) {
    static const int off[3][4][3] = { { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 0 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 0, 1 }, { 0, 0, 1 } }, { { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 }, { 1, 0, 0 } } };
    TlsHash H; tls_hash_build(&H, co, n);
    size_t cap = 1024, nt = 0; int *tr = xalloc(cap * 3, sizeof(int));
    int *use = xalloc((size_t)n, sizeof(int)); for (int i = 0; i < n; i++) use[i] = -1;
    for (int i = 0; i < n; i++) for (int a = 0; a < 3; a++) {
        if (!(f[(size_t)i * 7 + 3 + a] > 0)) continue;
        int id[4], miss = 0; double w[4];
        for (int k = 0; k < 4; k++) {
            id[k] = tls_hash_get(&H, co[3 * i] + off[a][k][0], co[3 * i + 1] + off[a][k][1], co[3 * i + 2] + off[a][k][2]);
            if (id[k] < 0) { miss = 1; break; }
            const double s = f[(size_t)id[k] * 7 + 6]; w[k] = s > 20 ? s : log1p(exp(s));
        }
        if (miss) continue;
        if (nt + 2 > cap) { cap *= 2; tr = realloc(tr, cap * 3 * sizeof(int)); if (!tr) die("trellis: sem memoria"); }
        static const int s1[6] = { 0, 1, 2, 0, 2, 3 }, s2[6] = { 0, 1, 3, 3, 1, 2 };
        const int *sp = w[0] * w[2] > w[1] * w[3] ? s1 : s2;
        for (int k = 0; k < 6; k++) tr[nt * 3 + k] = id[sp[k]];
        nt += 2;
    }
    tls_hash_free(&H);
    int nv = 0;
    for (size_t k = 0; k < nt * 3; k++) { if (use[tr[k]] < 0) use[tr[k]] = nv++; }
    float *v = xalloc((size_t)(nv ? nv : 1) * 3, 4); int *vox = xalloc((size_t)(nv ? nv : 1), sizeof(int));
    for (int i = 0; i < n; i++) if (use[i] >= 0) vox[use[i]] = i;
    for (int i = 0; i < n; i++) if (use[i] >= 0)
        for (int a = 0; a < 3; a++) v[(size_t)use[i] * 3 + a] = (float)(((double)co[3 * i + a] + 2.0 / (1.0 + exp(-(double)f[(size_t)i * 7 + a])) - 0.5) / res - 0.5);
    for (size_t k = 0; k < nt * 3; k++) tr[k] = use[tr[k]];
    free(use);
    m->nv = nv; m->nt = (int)nt; m->v = v; m->t = tr; m->vox = vox;
}
static int tls_obj_write(const char *path, const TlsMesh *m) {
    FILE *fo = fopen(path, "wb");
    if (!fo) { fprintf(stderr, "trellis: nao consegui gravar %s\n", path); return 0; }
    for (int i = 0; i < m->nv; i++) fprintf(fo, "v %.6f %.6f %.6f\n", m->v[3 * i], m->v[3 * i + 1], m->v[3 * i + 2]);
    for (int i = 0; i < m->nt; i++) fprintf(fo, "f %d %d %d\n", m->t[3 * i] + 1, m->t[3 * i + 1] + 1, m->t[3 * i + 2] + 1);
    return fclose(fo) == 0;
}
