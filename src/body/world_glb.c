/* ---------- body/world_glb.c: da cena para um GLB so (docs/studio/architecture.md, secao 3) ----------
 * Tudo que nao se mexe vira uma malha, com uma primitiva por material (poucas chamadas de desenho); cada folha de porta e um no com a
 * origem na dobradica. Em extras da raiz: collision (contrato), colliders (caixas exatas com a superficie), portas, comodos, vaos e ponto de partida. */
typedef struct { float *v; int nv, ncol; uint32_t *ix; int ni; float *uv; } WoPrim;      /* v: 6 ou 9 floats por vertice */
static float g_wo_puv[2];
static void wo_pv(WoPrim *q, const double p[3], const double n[3]) { if (g_wo_uv) { q->uv = wo_grow(q->uv, (size_t)q->nv * 8, (size_t)(q->nv + 1) * 8); memcpy(q->uv + q->nv * 2, g_wo_puv, 8); } q->v = wo_grow(q->v, (size_t)q->nv * 24, (size_t)(q->nv + 1) * 24); for (int k = 0; k < 3; k++) { q->v[q->nv * 6 + k] = (float)p[k]; q->v[q->nv * 6 + 3 + k] = (float)n[k]; } q->nv++; }
static void wo_pt(WoPrim *q, int a, int b, int c) { *WO_PUSH(q->ix, q->ni) = (uint32_t)a; *WO_PUSH(q->ix, q->ni) = (uint32_t)b; *WO_PUSH(q->ix, q->ni) = (uint32_t)c; }
static void wo_loc(const WoPart *p, const double *l, int dir, double *o) { for (int k = 0; k < 3; k++) o[k] = (dir ? 0 : p->c[k]) + p->r[k] * l[0] + p->r[3 + k] * l[1] + p->r[6 + k] * l[2]; }
/* poligono convexo plano, na ordem anti-horaria vista de fora */
static void wo_poly(WoPrim *q, const WoPart *p, const double (*l)[3], int n) {
    const WoV a = wo_v(l[0][0], l[0][1], l[0][2]), nn = wo_norm(wo_cross(wo_sub(wo_v(l[1][0], l[1][1], l[1][2]), a), wo_sub(wo_v(l[2][0], l[2][1], l[2][2]), a))); const double ln[3] = {nn.x, nn.y, nn.z}; double w[3], nw[3]; wo_loc(p, ln, 1, nw); const int v = q->nv;
    int sw = 0; const WoV N = wo_v(nw[0], nw[1], nw[2]); const double off = g_wo_uv ? (double)(wo_mix((uint64_t)p->ent * 77) & 1023) / 128 : 0;
    if (g_wo_uv && wq_wood(p->mat)) { float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, e[2]; for (int i = 0; i < n; i++) { wo_loc(p, l[i], 0, w); wo_plane(wo_v(w[0], w[1], w[2]), N, 0, e); for (int k = 0; k < 2; k++) { if (e[k] < lo[k]) lo[k] = e[k]; if (e[k] > hi[k]) hi[k] = e[k]; } } sw = hi[0] - lo[0] > hi[1] - lo[1]; }
    for (int i = 0; i < n; i++) { wo_loc(p, l[i], 0, w); if (g_wo_uv) { wo_plane(wo_v(w[0], w[1], w[2]), N, sw, g_wo_puv); g_wo_puv[0] += (float)off; if (sw) g_wo_puv[1] += (float)off; } wo_pv(q, w, nw); }
    for (int i = 2; i < n; i++) wo_pt(q, v, v + i - 1, v + i);
}
static void wo_emit(const WoPart *p, WoPrim *pr) {
    const double x = p->h[0], y = p->h[1], z = p->h[2]; WoPrim *q = &pr[p->mat];
    switch (p->shape) {
        case WP_BOX: {
            const double f[6][4][3] = {{{x, -y, -z}, {x, y, -z}, {x, y, z}, {x, -y, z}}, {{-x, -y, z}, {-x, y, z}, {-x, y, -z}, {-x, -y, -z}}, {{-x, y, z}, {x, y, z}, {x, y, -z}, {-x, y, -z}}, {{-x, -y, -z}, {x, -y, -z}, {x, -y, z}, {-x, -y, z}}, {{-x, -y, z}, {x, -y, z}, {x, y, z}, {-x, y, z}}, {{x, -y, -z}, {-x, -y, -z}, {-x, y, -z}, {x, y, -z}}};
            for (int i = 0; i < 6; i++) if (p->faces >> i & 1) wo_poly(&pr[p->mask2 >> i & 1 ? p->mat2 : p->mat], p, f[i], 4);
        } break;
        case WP_CYL: {
            const int n = p->seg; const double m = wo_max(1, p->k), r0 = x / m, r1 = x / m * p->k; const int v = q->nv, cone = p->k <= 0.001;
            for (int i = 0; i <= n; i++) { const double a = 6.283185307179586 * (i % n) / n, c = cos(a), s = sin(a); const WoV nn = wo_norm(wo_v(c, (r0 - r1) / (2 * y), s)); const double l0[3] = {c * r0, -y, s * r0}, l1[3] = {c * r1, y, s * r1}, ln[3] = {nn.x, nn.y, nn.z}; double w[3], nw[3]; g_wo_puv[0] = (float)(i * 2.0 / n * wo_max(1, floor(3.14159 * r0 + 0.5))); g_wo_puv[1] = (float)y; wo_loc(p, ln, 1, nw); wo_loc(p, l0, 0, w); wo_pv(q, w, nw); g_wo_puv[1] = (float)-y; wo_loc(p, l1, 0, w); wo_pv(q, w, nw); }
            for (int i = 0; i < n; i++) { const int a = v + 2 * i; wo_pt(q, a, a + 1, a + 2); if (!cone) wo_pt(q, a + 2, a + 1, a + 3); }
            double cap[32][3]; for (int e = 0; e < 2; e++) { if (e ? cone || !(p->faces & WQ_PY) : !(p->faces & WQ_NY)) continue; for (int i = 0; i < n; i++) { const double a = 6.283185307179586 * i / n * (e ? -1 : 1), r = e ? r1 : r0; cap[i][0] = cos(a) * r; cap[i][1] = e ? y : -y; cap[i][2] = sin(a) * r; } wo_poly(q, p, (const double (*)[3])cap, n); }
        } break;
        case WP_BLOB: {
            static const double G = 1.618033988749895; static const int F[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
            const double V[12][3] = {{-1, G, 0}, {1, G, 0}, {-1, -G, 0}, {1, -G, 0}, {0, -1, G}, {0, 1, G}, {0, -1, -G}, {0, 1, -G}, {G, 0, -1}, {G, 0, 1}, {-G, 0, -1}, {-G, 0, 1}};
            for (int i = 0; i < 20; i++) {
                WoV t[6]; for (int k = 0; k < 3; k++) t[k] = wo_norm(wo_v(V[F[i][k]][0], V[F[i][k]][1], V[F[i][k]][2]));
                for (int k = 0; k < 3; k++) t[3 + k] = wo_norm(wo_add(t[k], t[(k + 1) % 3]));
                static const int S[4][3] = {{0, 3, 5}, {3, 1, 4}, {5, 4, 2}, {3, 4, 5}}; const int ns = p->seg ? 4 : 1;
                for (int s = 0; s < ns; s++) { double l[3][3]; for (int k = 0; k < 3; k++) { const WoV u = t[ns == 1 ? k : S[s][k]]; const uint64_t h = wo_mix(p->seed ^ (uint64_t)(int64_t)floor(u.x * 500 + 0.5) * 73856093u ^ (uint64_t)(int64_t)floor(u.y * 500 + 0.5) * 19349663u ^ (uint64_t)(int64_t)floor(u.z * 500 + 0.5) * 83492791u); const double r = 1 - p->k * (double)(h & 0xffff) / 65535; l[k][0] = u.x * x * r; l[k][1] = u.y * y * r; l[k][2] = u.z * z * r; } wo_poly(q, p, (const double (*)[3])l, 3); }
            }
        } break;
        case WP_GABLE: {
            const double a[3][3] = {{-x, -y, z}, {x, -y, z}, {0, y, z}}, b[3][3] = {{x, -y, -z}, {-x, -y, -z}, {0, y, -z}}, c[4][3] = {{x, -y, z}, {x, -y, -z}, {0, y, -z}, {0, y, z}}, d[4][3] = {{-x, -y, -z}, {-x, -y, z}, {0, y, z}, {0, y, -z}}, e[4][3] = {{-x, -y, -z}, {x, -y, -z}, {x, -y, z}, {-x, -y, z}};
            wo_poly(q, p, a, 3); wo_poly(q, p, b, 3); wo_poly(q, p, c, 4); wo_poly(q, p, d, 4); if (p->faces & WQ_NY) wo_poly(q, p, e, 4);
        } break;
        case WP_WEDGE: {
            const double a[4][3] = {{-x, -y, -z}, {-x, y, z}, {x, y, z}, {x, -y, -z}}, b[4][3] = {{-x, -y, z}, {x, -y, z}, {x, y, z}, {-x, y, z}}, c[3][3] = {{x, -y, -z}, {x, y, z}, {x, -y, z}}, d[3][3] = {{-x, -y, -z}, {-x, -y, z}, {-x, y, z}}, e[4][3] = {{-x, -y, -z}, {x, -y, -z}, {x, -y, z}, {-x, -y, z}};
            wo_poly(q, p, a, 4); wo_poly(q, p, b, 4); wo_poly(q, p, c, 3); wo_poly(q, p, d, 3); if (p->faces & WQ_NY) wo_poly(q, p, e, 4);
        } break;
        case WP_QUARTER: for (int i = 0; i < p->seg; i++) {
            const double a = 1.5707963267948966 * i / p->seg, b = 1.5707963267948966 * (i + 1) / p->seg, ax = -x + 2 * x * cos(a), az = -z + 2 * z * sin(a), bx = -x + 2 * x * cos(b), bz = -z + 2 * z * sin(b);
            const double t[3][3] = {{-x, y, -z}, {bx, y, bz}, {ax, y, az}}, s[4][3] = {{ax, -y, az}, {ax, y, az}, {bx, y, bz}, {bx, -y, bz}}; wo_poly(q, p, t, 3); wo_poly(&pr[WM_CURB], p, s, 4);
        } break;
        case WP_MESH: { const WoShape *m = &g_sc.x[p->mesh]; const int v = q->nv; for (int i = 0; i < m->nv; i++) { double w[3], nw[3]; wo_loc(p, m->v + (size_t)i * 6, 0, w); wo_loc(p, m->v + (size_t)i * 6 + 3, 1, nw); if (m->uv) memcpy(g_wo_puv, m->uv + i * 2, 8); wo_pv(q, w, nw); } for (int i = 0; i + 2 < m->ni; i += 3) wo_pt(q, v + (int)m->ix[i], v + (int)m->ix[i + 1], v + (int)m->ix[i + 2]); } break;
        default: { const double a[4][3] = {{x * 0.35, -y, -z}, {-x * 0.35, -y, -z}, {-x, y, 0}, {x, y, 0}}, b[4][3] = {{x, y, 0}, {-x, y, 0}, {-x * 0.12, -y, z}, {x * 0.12, -y, z}}; wo_poly(q, p, a, 4); wo_poly(q, p, b, 4); }
    }
}
/* texto que cresce */
typedef struct { char *p; size_t n; } WoStr;
static void wo_sf(WoStr *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void wo_sf(WoStr *s, const char *fmt, ...) { char t[700]; va_list ap; va_start(ap, fmt); const int k = vsnprintf(t, sizeof t, fmt, ap); va_end(ap); s->p = wo_grow(s->p, s->n + 1, s->n + (size_t)k + 1); memcpy(s->p + s->n, t, (size_t)k + 1); s->n += (size_t)k; }
typedef struct { WoStr mesh, view, acc; unsigned char *bin; size_t nb; int nv, na, nmesh; } WoOut;
static void wo_put(WoOut *o, const void *d, size_t n, int target) { wo_sf(&o->view, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":%d}", o->nv ? "," : "", o->nb, n, target); o->bin = wo_grow(o->bin, o->nb, o->nb + n + 4); memcpy(o->bin + o->nb, d, n); o->nb += n; while (o->nb & 3) o->bin[o->nb++] = 0; o->nv++; }
static void wo_prim(WoOut *o, const WoPrim *q, int mat, int first) {
    const int k = q->ncol ? 9 : 6; float *t = wo_alloc((size_t)(q->nv + 1) * 12); float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; int at = o->na;
    for (int a = 0; a < k / 3; a++) {
        for (int i = 0; i < q->nv; i++) for (int c = 0; c < 3; c++) { float f = q->v[i * k + a * 3 + c]; if (f == 0) f = 0; t[i * 3 + c] = f; if (!a) { if (f < lo[c]) lo[c] = f; if (f > hi[c]) hi[c] = f; } }
        wo_put(o, t, (size_t)q->nv * 12, 34962); wo_sf(&o->acc, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\"", o->na ? "," : "", o->nv - 1, q->nv);
        if (!a) wo_sf(&o->acc, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        wo_sf(&o->acc, "}"); o->na++;
    }
    if (q->uv) { wo_put(o, q->uv, (size_t)q->nv * 8, 34962); wo_sf(&o->acc, ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%d,\"type\":\"VEC2\"}", o->nv - 1, q->nv); o->na++; }
    if (q->nv < 65535) { uint16_t *s = wo_alloc((size_t)q->ni * 2 + 2); for (int i = 0; i < q->ni; i++) s[i] = (uint16_t)q->ix[i]; wo_put(o, s, (size_t)q->ni * 2, 34963); wo_free(s); } else wo_put(o, q->ix, (size_t)q->ni * 4, 34963);
    wo_sf(&o->acc, ",{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"SCALAR\"}", o->nv - 1, q->nv < 65535 ? 5123 : 5125, q->ni); o->na++;
    wo_sf(&o->mesh, "%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d", first ? "" : ",", at, at + 1); if (q->ncol) wo_sf(&o->mesh, ",\"COLOR_0\":%d", at + 2); if (q->uv) wo_sf(&o->mesh, ",\"TEXCOORD_0\":%d", at + k / 3);
    wo_sf(&o->mesh, "},\"indices\":%d,\"material\":%d}", o->na - 1, mat); wo_free(t);
}
/* almofadas em relevo nas duas faces e macaneta do lado livre. ax: coluna do eixo da largura (0 ou 6); hinge: lado da dobradica */
static void wo_door_trim(const WoPart *leaf, int ax, int hinge, WoPrim *one) {
    const int wi = ax ? 2 : 0, ti = ax ? 0 : 2; const double hw = leaf->h[wi], hh = leaf->h[1], ht = leaf->h[ti];
    for (int side = -1; side <= 1; side += 2) {
#define TRIM(u0, u1, v0, v1, d, mt) do { WoPart b_ = *leaf; b_.mat = b_.mat2 = (unsigned char)(mt); b_.mask2 = 0; b_.faces = WQ_ALL; const double l_[3] = {ax ? side * (ht + (d) / 2) : ((u0) + (u1)) / 2, ((v0) + (v1)) / 2, ax ? ((u0) + (u1)) / 2 : side * (ht + (d) / 2)}; \
    for (int k_ = 0; k_ < 3; k_++) b_.c[k_] += leaf->r[k_] * l_[0] + leaf->r[3 + k_] * l_[1] + leaf->r[6 + k_] * l_[2]; b_.h[wi] = ((u1) - (u0)) / 2; b_.h[1] = ((v1) - (v0)) / 2; b_.h[ti] = (d) / 2; wo_emit(&b_, one); } while (0)
        if (g_wo_uv) {      /* porta de tabuas: duas ferragens da dobradica, cravos e argola */
            for (int k = 0; k < 2; k++) { const double y = k ? hh * 0.62 : -hh * 0.62; TRIM(wo_min(hinge * hw, -hinge * hw * 0.6), wo_max(hinge * hw, -hinge * hw * 0.6), y - 0.028, y + 0.028, 0.007, WM_IRON); for (int q = 0; q < 5; q++) { const double u = hinge * hw * (0.88 - 0.34 * q); TRIM(u - 0.014, u + 0.014, y - 0.014, y + 0.014, 0.015, WM_IRON); } }
            const double u = -hinge * (hw - 0.12), y = -hh + 1.05; TRIM(u - 0.035, u + 0.035, y - 0.05, y + 0.05, 0.008, WM_IRON); TRIM(u - 0.05, u + 0.05, y - 0.075, y - 0.055, 0.03, WM_IRON); TRIM(u - 0.05, u - 0.032, y - 0.06, y + 0.01, 0.03, WM_IRON); TRIM(u + 0.032, u + 0.05, y - 0.06, y + 0.01, 0.03, WM_IRON); continue;
        }
        for (int k = 0; k < 2; k++) { const double a = -hw + 0.1, z = hw - 0.1, c = k ? 0.02 : -hh + 0.14, d = k ? hh - 0.13 : -0.12;
            TRIM(a, z, c, c + 0.035, 0.01, leaf->mat); TRIM(a, z, d - 0.035, d, 0.01, leaf->mat); TRIM(a, a + 0.035, c + 0.035, d - 0.035, 0.01, leaf->mat); TRIM(z - 0.035, z, c + 0.035, d - 0.035, 0.01, leaf->mat); }
        const double u = -hinge * (hw - 0.07), y = -hh + 1.02;
        TRIM(u - 0.022, u + 0.022, y - 0.09, y + 0.09, 0.008, WM_METAL); TRIM(wo_min(u, u + hinge * 0.12), wo_max(u, u + hinge * 0.12), y - 0.01, y + 0.01, 0.055, WM_METAL);
#undef TRIM
    }
}
/* grava a cena; dy desloca tudo na vertical. caixa final em box (min, max) */
static void wo_write_glb(const char *path, const char *kind, double dy, double box[6]) {
    WoOut o; memset(&o, 0, sizeof o); WoStr node = {0}, ex = {0}, j = {0}; WoPrim *pr = wo_alloc(WM_N * sizeof *pr), *one = wo_alloc(WM_N * sizeof *one); int used[WM_N] = {0}, id[WM_N], nid = 0, nn = 1;
    for (int k = 0; k < 3; k++) { box[k] = 1e9; box[3 + k] = -1e9; }
    for (int i = 0; i < g_sc.np; i++) g_sc.p[i].c[1] += dy;
    for (int i = 0; i < g_wo_nspot; i++) g_wo_spot[i].y += dy;
    for (int i = 0; i < g_sc.nl; i++) g_sc.l[i].p.y += dy;
    for (int i = 0; i < g_sc.nnm; i++) g_sc.nm2[i].p.y += dy;
    free(g_wo_mix); g_wo_mix = NULL; g_wo_nmix = 0;
    for (int i = 0; i < g_sc.nm; i++) if (g_sc.m[i].mat == WM_TERRAIN && (g_wo_mix = malloc((size_t)g_sc.m[i].nv * 20 + 1))) { g_wo_nmix = g_sc.m[i].nv; for (int k = 0; k < g_wo_nmix; k++) memcpy(g_wo_mix + k * 5, g_sc.m[i].v[k].w, 20); break; }
    for (int i = 0; i < g_sc.nm; i++) for (int k = 0; k < g_sc.m[i].nv; k++) g_sc.m[i].v[k].p[1] += (float)dy;
    for (int i = 0; i < g_sc.np; i++) if (g_sc.p[i].flags & WF_HIDE) continue; else if (!(g_sc.p[i].flags & WF_LEAF)) wo_emit(&g_sc.p[i], pr); else used[g_sc.p[i].mat] = 1;
    for (int i = 0; i < WM_N; i++) used[i] |= pr[i].ni > 0;
    const int trim = g_wo_uv ? WM_IRON : WM_METAL; if (g_wo_style || g_wo_uv) for (int i = 0; i < g_sc.np; i++) if ((g_sc.p[i].flags & WF_LEAF) && !(g_sc.p[i].flags & WF_HIDE)) used[trim] = 1;
    for (int i = 0; i < g_sc.nm; i++) used[g_sc.m[i].mat] |= g_sc.m[i].ni > 0;
    for (int i = 0; i < WM_N; i++) id[i] = used[i] ? nid++ : -1;
#define GROWBOX(q, k, dx, d1, dz) do { const double off[3] = {dx, d1, dz}; for (int v_ = 0; v_ < (q)->nv; v_++) for (int c_ = 0; c_ < 3; c_++) { const double t_ = (q)->v[v_ * (k) + c_] + off[c_]; box[c_] = wo_min(box[c_], t_); box[3 + c_] = wo_max(box[3 + c_], t_); } } while (0)
    int any = 0; for (int i = 0; i < WM_N; i++) any |= pr[i].ni > 0;
    if (any) { wo_sf(&o.mesh, "{\"name\":\"static\",\"primitives\":["); int f = 1; for (int i = 0; i < WM_N; i++) if (pr[i].ni) { wo_prim(&o, &pr[i], id[i], f); GROWBOX(&pr[i], 6, 0, 0, 0); f = 0; } wo_sf(&o.mesh, "]}"); wo_sf(&node, ",{\"name\":\"static\",\"mesh\":%d}", o.nmesh++); nn++; }
    for (int i = 0; i < g_sc.nm; i++) {
        const WoMesh *m = &g_sc.m[i]; if (!m->ni) continue;
        WoPrim q = {(float *)0, m->nv, m->color, m->ix, m->ni, NULL}; const int k = m->color ? 9 : 6; q.v = wo_alloc((size_t)m->nv * k * 4); for (int v = 0; v < m->nv; v++) { memcpy(q.v + v * k, m->v[v].p, 12); memcpy(q.v + v * k + 3, m->v[v].n, 12); if (k == 9) memcpy(q.v + v * k + 6, m->v[v].c, 12); }
        wo_sf(&o.mesh, "%s{\"name\":\"%s\",\"primitives\":[", o.nmesh ? "," : "", m->name); wo_prim(&o, &q, id[m->mat], 1); wo_sf(&o.mesh, "]}"); GROWBOX(&q, k, 0, 0, 0); wo_sf(&node, ",{\"name\":\"%s\",\"mesh\":%d,\"extras\":{\"solid\":%s}}", m->name, o.nmesh++, m->solid ? "true" : "false"); nn++;
    }
    for (int i = 0, d = 0; i < g_sc.np; i++) {      /* folhas de porta */
        const WoPart *p = &g_sc.p[i]; if (!(p->flags & WF_LEAF) || (p->flags & WF_HIDE)) continue;
        const int ax = p->h[0] > p->h[2] ? 0 : 6; const double w = ax ? p->h[2] : p->h[0]; WoPart q = *p; const double hx = p->c[0] + p->r[ax] * w * p->k, hy = p->c[1] - p->h[1], hz = p->c[2] + p->r[ax + 2] * w * p->k; q.c[0] -= hx; q.c[1] -= hy; q.c[2] -= hz; for (int k = 0; k < WM_N; k++) one[k].nv = one[k].ni = 0;
        wo_emit(&q, one); if (g_wo_style || g_wo_uv) wo_door_trim(&q, ax, (int)p->k, one);
        wo_sf(&o.mesh, "%s{\"name\":\"door\",\"primitives\":[", o.nmesh ? "," : ""); wo_prim(&o, &one[p->mat], id[p->mat], 1); if (one[trim].ni && p->mat != trim) wo_prim(&o, &one[trim], id[trim], 0); wo_sf(&o.mesh, "]}"); GROWBOX(&one[p->mat], 6, hx, hy, hz);
        wo_sf(&node, ",{\"name\":\"door_%d\",\"mesh\":%d,\"translation\":[%.6g,%.6g,%.6g],\"extras\":{\"hinge\":[0,1,0],\"open\":%.4f,\"collision\":{\"shape\":\"box\",\"size\":[%.4g,%.4g,%.4g],\"mass\":25}}}", d++, o.nmesh++, hx, hy, hz, 1.5708 * p->k, ax ? 2 * p->h[0] : 2 * w, 2 * p->h[1], ax ? 2 * w : 2 * p->h[2]); nn++;
    }
    for (int i = 0; i < g_sc.nl; i++) { const WoLight *l = &g_sc.l[i]; wo_sf(&node, ",{\"name\":\"light_%d\",\"translation\":[%.5g,%.5g,%.5g],\"extensions\":{\"KHR_lights_punctual\":{\"light\":%d}}}", i, l->p.x, l->p.y, l->p.z, i); nn++; }      /* lampadas dos comodos */
    /* extras da raiz */
    wo_sf(&ex, "{\"collision\":{\"shape\":\"box\",\"size\":[%.4g,%.4g,%.4g],\"mass\":0},\"world\":{\"kind\":\"%s\",\"spawn\":[%.4g,%.4g,%.4g],\"surfaces\":{", box[3] - box[0], box[4] - box[1], box[5] - box[2], kind, g_sc.spawn.x, g_sc.spawn.y + dy, g_sc.spawn.z);
    { int f = 1; for (int i = 0; i < WM_N; i++) if (used[i]) { int dup = 0; for (int k = 0; k < i; k++) dup |= used[k] && !strcmp(g_wm[k].surface, g_wm[i].surface); if (dup) continue; wo_sf(&ex, "%s\"%s\":%.2f", f ? "" : ",", g_wm[i].surface, g_wm[i].friction); f = 0; } }
    wo_sf(&ex, "}"); if (g_sc.nnm) { wo_sf(&ex, ",\"spots\":{"); for (int i = 0; i < g_sc.nnm; i++) wo_sf(&ex, "%s\"%s\":[%.5g,%.5g,%.5g]", i ? "," : "", g_sc.nm2[i].name, g_sc.nm2[i].p.x, g_sc.nm2[i].p.y, g_sc.nm2[i].p.z); wo_sf(&ex, "}"); }
    wo_sf(&ex, ",\"colliders\":["); int f = 1;
    for (int i = 0; i < g_sc.np; i++) {      /* centro, meias medidas, quaternio (x y z w), superficie */
        const WoPart *p = &g_sc.p[i]; if (!(p->flags & WF_SOLID) || (p->flags & (WF_LEAF | WF_DECAL))) continue;
        const double *r = p->r, tr = r[0] + r[4] + r[8]; double w, x, y, z;
        if (tr > 0) { const double s = sqrt(tr + 1) * 2; w = s / 4; x = (r[5] - r[7]) / s; y = (r[6] - r[2]) / s; z = (r[1] - r[3]) / s; } else if (r[0] > r[4] && r[0] > r[8]) { const double s = sqrt(1 + r[0] - r[4] - r[8]) * 2; w = (r[5] - r[7]) / s; x = s / 4; y = (r[3] + r[1]) / s; z = (r[6] + r[2]) / s; }
        else if (r[4] > r[8]) { const double s = sqrt(1 + r[4] - r[0] - r[8]) * 2; w = (r[6] - r[2]) / s; x = (r[3] + r[1]) / s; y = s / 4; z = (r[7] + r[5]) / s; } else { const double s = sqrt(1 + r[8] - r[0] - r[4]) * 2; w = (r[1] - r[3]) / s; x = (r[6] + r[2]) / s; y = (r[7] + r[5]) / s; z = s / 4; }
        static const char *const sh[] = {"box", "cylinder", "blob", "gable", "wedge", "quarter", "leaf"}; wo_sf(&ex, "%s[\"%s\",%.5g,%.5g,%.5g,%.4g,%.4g,%.4g,%.4g,%.4g,%.4g,%.4g,\"%s\"]", f ? "" : ",", sh[p->shape], p->c[0], p->c[1], p->c[2], p->h[0], p->h[1], p->h[2], x, y, z, w, g_wm[p->mat].surface); f = 0;
    }
    wo_sf(&ex, "],\"rooms\":["); for (int i = 0; i < g_sc.nt; i++) { const WoTarget *t = &g_sc.t[i]; wo_sf(&ex, "%s[\"%s\",%.4g,%.4g,%.4g,%.4g,%.4g]", i ? "," : "", g_wr_name[t->type], t->x0, t->x1, t->y + dy, t->z0, t->z1); }
    if (g_sc.nsp) {      /* comodos com altura e vaos com os dois cantos: quem corta o interior em salas (studio/fivem/mlo.c) parte daqui */
        static const char *const op[] = {"", "door", "window", "void", "shopwindow", "entry", "lift"}; wo_sf(&ex, "],\"spaces\":[");
        for (int i = 0; i < g_sc.nsp; i++) { const WoSpace *s = &g_sc.sp[i]; wo_sf(&ex, "%s[\"%s\",%.5g,%.5g,%.5g,%.5g,%.5g,%.5g]", i ? "," : "", g_wr_name[s->type], s->x0, s->x1, s->y0 + dy, s->y1 + dy, s->z0, s->z1); }
        wo_sf(&ex, "],\"openings\":["); for (int i = 0; i < g_sc.nop; i++) { const WoOpen *o = &g_sc.op[i]; wo_sf(&ex, "%s[\"%s\",%.5g,%.5g,%.5g,%.5g,%.5g,%.5g]", i ? "," : "", op[o->type], o->a.x, o->a.y + dy, o->a.z, o->b.x, o->b.y + dy, o->b.z); }
    }
    wo_sf(&ex, "]}}");
    wo_sf(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana world\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":\"%s\",\"children\":[", kind); for (int i = 1; i < nn; i++) wo_sf(&j, "%s%d", i > 1 ? "," : "", i);
    wo_sf(&j, "],\"extras\":"); 
#define WO_CAT(s) (j.p = wo_grow(j.p, j.n + 1, j.n + (s).n + 1), memcpy(j.p + j.n, (s).p, (s).n + 1), j.n += (s).n)
    WO_CAT(ex); wo_sf(&j, "}"); WO_CAT(node); wo_sf(&j, "]");
    { int glow = 0; for (int i = 0; i < WM_N; i++) glow |= used[i] && g_wm[i].glow[3] > 1; if (glow || g_sc.nl) wo_sf(&j, ",\"extensionsUsed\":[%s%s%s]", g_sc.nl ? "\"KHR_lights_punctual\"" : "", glow && g_sc.nl ? "," : "", glow ? "\"KHR_materials_emissive_strength\"" : ""); }
    if (g_sc.nl) { wo_sf(&j, ",\"extensions\":{\"KHR_lights_punctual\":{\"lights\":["); for (int i = 0; i < g_sc.nl; i++) wo_sf(&j, "%s{\"type\":\"point\",\"color\":[1,0.83,0.64],\"intensity\":%.4g,\"range\":%.3g}", i ? "," : "", g_sc.l[i].cd, g_sc.l[i].range); wo_sf(&j, "]}}"); }
    wo_sf(&j, ",\"meshes\":["); WO_CAT(o.mesh); wo_sf(&j, "],\"materials\":["); f = 1;
    for (int i = 0; i < WM_N; i++) if (used[i]) { const WoMat *m = &g_wm[i]; const int leaf = !strcmp(m->surface, "foliage") || i == WM_GLASS || i == WM_WATER; wo_sf(&j, "%s{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.4g,%.4g,%.4g,%.4g],\"metallicFactor\":%.3g,\"roughnessFactor\":%.3g}%s%s,\"extras\":{\"surface\":\"%s\",\"friction\":%.3g}}", f ? "" : ",", m->name, m->c[0], m->c[1], m->c[2], m->c[3], m->metal, m->rough, m->c[3] < 1 ? ",\"alphaMode\":\"BLEND\"" : "", leaf ? ",\"doubleSided\":true" : "", m->surface, m->friction); f = 0;
        if (m->glow[3] > 0) { j.n--; while (j.p[j.n] != '}') j.n--; wo_sf(&j, ",\"emissiveFactor\":[%.3g,%.3g,%.3g]", m->glow[0], m->glow[1], m->glow[2]); if (m->glow[3] > 1) wo_sf(&j, ",\"extensions\":{\"KHR_materials_emissive_strength\":{\"emissiveStrength\":%.3g}}", m->glow[3]); wo_sf(&j, "}"); } }
    wo_sf(&j, "],\"accessors\":["); WO_CAT(o.acc); wo_sf(&j, "],\"bufferViews\":["); WO_CAT(o.view); wo_sf(&j, "],\"buffers\":[{\"byteLength\":%zu}]}", o.nb); while (j.n & 3) wo_sf(&j, " ");
    FILE *fp = fopen(path, "wb"); if (!fp) { wo_next_step("check that the folder of the output file exists and can be written"); wo_fail("cannot write %.200s", path); }
    const uint32_t hd[5] = {0x46546C67u, 2, (uint32_t)(28 + j.n + o.nb), (uint32_t)j.n, 0x4E4F534Au}, bh[2] = {(uint32_t)o.nb, 0x004E4942u}; int ok = fwrite(hd, 4, 5, fp) == 5 && fwrite(j.p, 1, j.n, fp) == j.n && fwrite(bh, 4, 2, fp) == 2 && fwrite(o.bin, 1, o.nb, fp) == o.nb; ok &= fclose(fp) == 0;
    if (!ok) { remove(path); wo_next_step("free some disk space and ask again"); wo_fail("the disk did not take the whole file"); }
#undef WO_CAT
#undef GROWBOX
}
