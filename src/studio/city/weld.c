/* ---------- studio/city/weld.c: o mesmo desenho num arquivo menor ----------
 * As superficies com textura saem do vestir com tres vertices por triangulo. Aqui vertices iguais viram um so, com indices, e a cor passa de
 * quatro numeros de 32 bits para quatro de 16. Prefixo cw_. */
static int cw_prim(MtlGlb *g, MtlJ *p) {
    static const char *const K[4] = {"POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0"}; MtlJ *at = mtl_jget(p, "attributes"); if (mtl_jget(p, "indices") || mtl_jlen(at) > 4) return 1;
    MtlAcc A[4]; int id[4], nf = 0, of[4], n = -1; for (int k = 0; k < 4; k++) { id[k] = (int)mtl_jnum(at, K[k], -1); of[k] = nf; if (id[k] < 0) continue; if (!mtl_acc_get(g, id[k], &A[k]) || A[k].ct != 5126 || (n >= 0 && A[k].n != n)) return 1; n = A[k].n; nf += A[k].nc; }
    if (id[0] < 0 || n < 300 || nf > 14) return 1;
    n -= n % 3; size_t cap = 1; while (cap < (size_t)n * 2) cap *= 2; int *h = mtl_alloc(cap * sizeof *h); float *v = mtl_alloc((size_t)n * (size_t)nf * 4); uint32_t *ix = mtl_alloc((size_t)n * 4); int m = 0;
    for (int i = 0; i < n; i++) {
        float q[14]; for (int k = 0; k < 4; k++) if (id[k] >= 0) memcpy(q + of[k], A[k].p + (size_t)A[k].stride * (size_t)i, (size_t)A[k].nc * 4);
        size_t s = stu_hash(q, (size_t)nf * 4); s ^= s >> 29; for (s &= cap - 1; h[s] && memcmp(v + (size_t)(h[s] - 1) * (size_t)nf, q, (size_t)nf * 4); s = (s + 1) & (cap - 1)) ;
        if (!h[s]) { memcpy(v + (size_t)m * (size_t)nf, q, (size_t)nf * 4); h[s] = ++m; } ix[i] = (uint32_t)h[s] - 1;
    }
    float *o = mtl_alloc((size_t)m * 16);
    for (int k = 0; k < 4; k++) if (id[k] >= 0) {
        const int c = A[k].nc; for (int i = 0; i < m; i++) memcpy(o + (size_t)i * (size_t)c, v + (size_t)i * (size_t)nf + of[k], (size_t)c * 4);
        char ty[8]; snprintf(ty, sizeof ty, "VEC%d", c); int a;
        if (k == 3) { uint16_t *u = (uint16_t *)mtl_alloc((size_t)m * 8); for (int i = 0; i < m; i++) for (int e = 0; e < 4; e++) { const float x = e < c ? o[i * c + e] : 1; u[i * 4 + e] = (uint16_t)((x < 0 ? 0 : x > 1 ? 1 : x) * 65535 + .5f); } a = mtl_acc(g, mtl_view(g, u, (size_t)m * 8, 0, 34962), 5123, m, "VEC4", NULL, 0); mtl_jset(mtl_jat(mtl_jget(g->j, "accessors"), a), "normalized", mtl_jfmt("true")); mtl_free(u); }
        else a = mtl_acc(g, mtl_view(g, o, (size_t)m * (size_t)c * 4, 0, 34962), 5126, m, ty, k ? NULL : o, k ? 0 : 3);
        mtl_jset(at, K[k], mtl_jn(a));
    }
    int ia; if (m < 65535) { uint16_t *u = mtl_alloc((size_t)n * 2); for (int i = 0; i < n; i++) u[i] = (uint16_t)ix[i]; ia = mtl_acc(g, mtl_view(g, u, (size_t)n * 2, 0, 34963), 5123, n, "SCALAR", NULL, 0); mtl_free(u); } else ia = mtl_acc(g, mtl_view(g, ix, (size_t)n * 4, 0, 34963), 5125, n, "SCALAR", NULL, 0);
    mtl_jset(p, "indices", mtl_jn(ia)); mtl_free(o); mtl_free(h); mtl_free(v); mtl_free(ix); return 1;
}
/* a cor de cada parede sai do vertice e vai para o material: muito programa ignora cor de vertice e mostraria tudo branco. Ate CW_PAL cores por
 * superficie; o que sobra de diferenca (telha a telha) continua no vertice, como fator perto de 1 */
#define CW_PAL 40
static void cw_drop(MtlJ *o, const char *k) { MtlJ **q = &o->c, *l = NULL; while (*q) { if (!strcmp((*q)->k, k)) *q = (*q)->next; else { l = *q; q = &l->next; } } o->last = l; }
static int cw_bin(const float *c) { int b = 0; for (int k = 0; k < 3; k++) { const float x = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k]; b = b << 4 | (int)(powf(x, 1 / 2.2f) * 15 + .5f); } return b; }
static int cw_tint(MtlGlb *g) {
    MtlJ *ma = mtl_jget(g->j, "materials"); const int nm = mtl_jlen(ma);
    for (int mi = 0; mi < nm; mi++) {
        const MtlJ *nj = mtl_jget(mtl_jat(ma, mi), "name"); if (nj && nj->s && !strncmp(nj->s, "ground_", 7)) continue;
        int np = 0; MTL_FOR(m, g->j, "meshes") MTL_FOR(p, m, "primitives") np += (int)mtl_jnum(p, "material", -1) == mi && !mtl_jget(p, "indices") && mtl_jget(mtl_jget(p, "attributes"), "COLOR_0"); if (!np) continue;
        MtlJ **L = mtl_alloc((size_t)np * sizeof *L), **in = mtl_alloc((size_t)np * sizeof *in); np = 0; MTL_FOR(m, g->j, "meshes") MTL_FOR(p, m, "primitives") if ((int)mtl_jnum(p, "material", -1) == mi && !mtl_jget(p, "indices") && mtl_jget(mtl_jget(p, "attributes"), "COLOR_0")) { L[np] = p; in[np++] = m; }
        double (*h)[4] = mtl_alloc(4096 * sizeof *h); MtlAcc C;
        for (int i = 0; i < np; i++) { if (!mtl_acc_get(g, (int)mtl_jnum(mtl_jget(L[i], "attributes"), "COLOR_0", -1), &C) || C.ct != 5126) return 1; for (int t = 0; t + 2 < C.n; t += 3) { float c[3]; memcpy(c, C.p + (size_t)C.stride * (size_t)t, 12); double *q = h[cw_bin(c)]; q[0]++; for (int k = 0; k < 3; k++) q[1 + k] += c[k]; } }
        int pal[CW_PAL], n = 0, *map = mtl_alloc(4096 * sizeof *map), mat[CW_PAL]; float col[CW_PAL][3]; for (int i = 0; i < 4096; i++) map[i] = -1;
        for (; n < CW_PAL; n++) { int b = -1; for (int i = 0; i < 4096; i++) if (h[i][0] > 0 && map[i] < 0 && (b < 0 || h[i][0] > h[b][0])) b = i; if (b < 0) break; map[b] = n; pal[n] = b; mat[n] = -1; for (int k = 0; k < 3; k++) col[n][k] = (float)(h[b][1 + k] / h[b][0]); }
        for (int i = 0; i < 4096; i++) if (h[i][0] > 0 && map[i] < 0) { int bd = 1 << 30; for (int k = 0; k < n; k++) { const int a = (i >> 8) - (pal[k] >> 8), b = (i >> 4 & 15) - (pal[k] >> 4 & 15), c = (i & 15) - (pal[k] & 15), d = 2 * a * a + 3 * b * b + 2 * c * c; if (d < bd) { bd = d; map[i] = k; } } }
        for (int i = 0; i < np; i++) {
            static const char *const K[4] = {"POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0"}; MtlAcc A[4]; int id[4], tn = 0, bad = 0; for (int k = 0; k < 4; k++) { id[k] = (int)mtl_jnum(mtl_jget(L[i], "attributes"), K[k], -1); if (id[k] >= 0 && (!mtl_acc_get(g, id[k], &A[k]) || A[k].ct != 5126)) bad = 1; } if (bad || id[0] < 0) continue;
            tn = A[0].n / 3; uint8_t *w = mtl_alloc((size_t)tn + 1); int cnt[CW_PAL] = {0}, first = 1; float *src[4] = {0}; int nc[4] = {0};
            for (int k = 0; k < 4; k++) if (id[k] >= 0) { nc[k] = A[k].nc; src[k] = mtl_alloc((size_t)tn * 3 * (size_t)nc[k] * 4); for (int v = 0; v < tn * 3; v++) memcpy(src[k] + (size_t)v * (size_t)nc[k], A[k].p + (size_t)A[k].stride * (size_t)v, (size_t)nc[k] * 4); }      /* copia: o buffer cresce abaixo */
            for (int t = 0; t < tn; t++) cnt[w[t] = (uint8_t)map[cw_bin(src[3] + t * 3 * nc[3])]]++;
            MtlJ *keep = wd_clone(L[i]);
            for (int q = 0; q < n; q++) if (cnt[q]) {
                if (mat[q] < 0) { MtlJ *c = wd_clone(mtl_jat(ma, mi)), *pb = mtl_jget(c, "pbrMetallicRoughness"); char nn[80]; snprintf(nn, sizeof nn, "%.60s_%02d", nj && nj->s ? nj->s : "color", q); mtl_jset(c, "name", mtl_js(nn)); const MtlJ *was = mtl_jget(pb, "baseColorFactor"); double f[3]; for (int k = 0; k < 3; k++) f[k] = mtl_jval(mtl_jat(was, k), 1) * col[q][k]; mtl_jset(pb, "baseColorFactor", mtl_jfmt("[%.4g,%.4g,%.4g,1]", f[0], f[1], f[2])); mat[q] = mtl_jlen(ma); mtl_jadd(ma, NULL, c); }
                MtlJ *p = first ? L[i] : wd_clone(keep), *at = mtl_jget(p, "attributes"); if (!first) mtl_jadd(mtl_jget(in[i], "primitives"), NULL, p); first = 0; float *o = mtl_alloc((size_t)cnt[q] * 48);
                for (int k = 0; k < 4; k++) if (id[k] >= 0) {
                    int m = 0, plain = k == 3; for (int t = 0; t < tn; t++) if (w[t] == q) { memcpy(o + (size_t)m * (size_t)nc[k], src[k] + (size_t)t * 3 * (size_t)nc[k], (size_t)nc[k] * 12); m += 3; }
                    if (k == 3) { for (int v = 0; v < m; v++) for (int e = 0; e < 3; e++) { float *x = &o[v * nc[3] + e]; const float r = *x / fmaxf(col[q][e], 1e-4f); if (fabsf(r - 1) > .09f) plain = 0; *x = r > 1 ? 1 : r; } if (plain) { cw_drop(at, "COLOR_0"); continue; } }
                    char ty[8]; snprintf(ty, sizeof ty, "VEC%d", nc[k]); mtl_jset(at, K[k], mtl_jn(mtl_acc(g, mtl_view(g, o, (size_t)m * (size_t)nc[k] * 4, 0, 34962), 5126, m, ty, k ? NULL : o, k ? 0 : 3)));
                }
                mtl_jset(p, "material", mtl_jn(mat[q])); mtl_free(o);
            }
            for (int k = 0; k < 4; k++) mtl_free(src[k]); mtl_free(w);
        }
    }
    return 1;
}
static int cw_file(const char *path) {      /* se algo falhar, o arquivo fica como estava */
    pthread_mutex_lock(&g_mtl_mx); static MtlGlb g; volatile int ok = 0; memset(&g, 0, sizeof g); g_mtl_jmp_on = 1;
    if (!setjmp(g_mtl_jmp) && mtl_glb_read(path, &g)) { ok = cw_tint(&g); MTL_FOR(m, g.j, "meshes") MTL_FOR(p, m, "primitives") if (ok) ok = cw_prim(&g, p); if (ok) { mtl_prune(&g); ok = mtl_glb_write(path, &g); } }
    g_mtl_jmp_on = 0; cy_free(&g.bin); mtl_drop(); mtl_free_all(); pthread_mutex_unlock(&g_mtl_mx); return ok;
}
