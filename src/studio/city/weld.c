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
static int cw_file(const char *path) {      /* se algo falhar, o arquivo fica como estava */
    pthread_mutex_lock(&g_mtl_mx); static MtlGlb g; volatile int ok = 0; memset(&g, 0, sizeof g); g_mtl_jmp_on = 1;
    if (!setjmp(g_mtl_jmp) && mtl_glb_read(path, &g)) { ok = 1; MTL_FOR(m, g.j, "meshes") MTL_FOR(p, m, "primitives") if (ok) ok = cw_prim(&g, p); if (ok) { mtl_prune(&g); ok = mtl_glb_write(path, &g); } }
    g_mtl_jmp_on = 0; cy_free(&g.bin); mtl_drop(); mtl_free_all(); pthread_mutex_unlock(&g_mtl_mx); return ok;
}
