/* ---------- studio/hard/panel.c: painel de chapa: fresta, borda arredondada, aba para dentro, forro ---------- */
typedef int HsI3[3], HsI8[8];
typedef struct { double roll, depth, lift, tol; int steps, mat, edge, back; } HsSheet;      /* raio da borda; aba; afastamento da superficie-mae; erro do corte; edge: material da aba; back: -1 sem forro */
/* bordas abertas como pares (a, b) no sentido do triangulo */
static int (*hs_border(const HsSurf *s, int *n))[3] { GeoMap g; gm_init(&g, (size_t)s->nt * 2 + 8); int nw; for (int i = 0; i < s->nt; i++) for (int k = 0; k < 3; k++) { int *v = gm_put(&g, hs_ekey(s->t[i][k], s->t[i][(k + 1) % 3]), &nw); *v = nw ? 1 : *v + 1; } int (*o)[3] = GEO_NEW(HsI3, s->nt * 3 + 1); *n = 0; for (int i = 0; i < s->nt; i++) for (int k = 0; k < 3; k++) if (*gm_put(&g, hs_ekey(s->t[i][k], s->t[i][(k + 1) % 3]), &nw) == 1) { o[*n][0] = s->t[i][k]; o[*n][1] = s->t[i][(k + 1) % 3]; o[(*n)++][2] = i; } gm_free(&g); return o; }
/* regiao da superficie-mae cortada por todos os cortes, ja recuada pela metade da fresta e pelo raio da borda */
HS_API HsSurf hs_region(const HsSurf *mother, unsigned tags, int side, const HsCut *c, int nc, double inset, double tol) { HsSurf s = hs_copy(mother); hs_keep_tag(&s, tags); if (side) hs_keep_side(&s, side); for (int i = 0; i < nc; i++) hs_clip(&s, &c[i], c[i].gap + inset, tol); return s; }
/* veste a regiao: a chapa, a borda e a aba vao para `out` */
HS_API void hs_sheet(HsSurf *out, const HsSurf *r, const HsCut *c, int nc, double inset, const HsSheet *o) {
    if (!r->nt) return; const int b0 = out->nv, K = o->steps > 0 ? o->steps : 1; int ne; int (*e)[3] = hs_border(r, &ne); GV3 *d = GEO_NEW(GV3, r->nv + 1), *dm = GEO_NEW(GV3, r->nv + 1), *en = GEO_NEW(GV3, r->nv + 1); int *ring = GEO_NEW(int, r->nv + 1);
    for (int i = 0; i < r->nv; i++) { hs_v(out, gv_mad(r->p[i], r->n[i], o->lift), r->n[i], r->st[i][0], r->st[i][1]); out->h[b0 + i] = r->h[i]; out->q[b0 + i] = r->q[i]; ring[i] = -1; }
    for (int i = 0; i < r->nt; i++) hs_t(out, b0 + r->t[i][0], b0 + r->t[i][1], b0 + r->t[i][2], o->mat < 0 ? r->mat[i] : o->mat, r->tag[i]);
    if (o->back >= 0) { const int b1 = out->nv; for (int i = 0; i < r->nv; i++) { hs_v(out, gv_mad(r->p[i], r->n[i], o->lift - o->depth), gv_mul(r->n[i], -1), r->st[i][0], r->st[i][1]); out->h[b1 + i] = r->h[i]; out->q[b1 + i] = r->q[i]; } for (int i = 0; i < r->nt; i++) hs_t(out, b1 + r->t[i][0], b1 + r->t[i][2], b1 + r->t[i][1], o->back, r->tag[i]); }
    if (o->depth <= 0 && o->roll <= 0) goto end;
    for (int i = 0; i < ne; i++) { const int a = e[i][0], b = e[i][1]; const GV3 t = gv_norm(gv_sub(r->p[b], r->p[a])); for (int k = 0; k < 2; k++) { const int v = e[i][k]; en[v] = gv_add(en[v], gv_cross(t, r->n[v])); ring[v] = 0; } }
    for (int i = 0; i < r->nv; i++) if (!ring[i]) {      /* para onde a borda dobra: o gradiente dos cortes que passam por aqui; em canto, a bissetriz esticada */
        GV3 g[2]; int n = 0; const double st[2] = {r->st[i][0], r->st[i][1]}; for (int k = 0; k < nc && n < 2; k++) if (fabs(hs_cut_at(&c[k], r->p[i], r->n[i], st, c[k].gap + inset)) < 6e-5) { GV3 q; if (hs_cut_grad(&c[k], r->p[i], r->n[i], st, &q) < .05) continue; if (n && gv_dot(q, g[0]) > .996) continue; g[n++] = q; }
        const GV3 ed = gv_norm(gv_mad(en[i], r->n[i], -gv_dot(en[i], r->n[i])));
        if (!n || (n == 1 && gv_dot(g[0], ed) < .3)) { d[i] = dm[i] = ed; } else if (n == 1) d[i] = dm[i] = g[0]; else { const GV3 m = gv_norm(gv_add(g[0], g[1])); d[i] = m; dm[i] = gv_mul(m, 1 / fmax(.45, gv_dot(m, g[0]))); }
    }
    const int rows = (o->roll > 0 ? K : 0) + (o->depth > 0 ? 1 : 0); int (*rw)[8] = GEO_NEW(HsI8, r->nv + 1);
    for (int i = 0; i < r->nv; i++) if (!ring[i]) {
        const GV3 P = gv_mad(r->p[i], r->n[i], o->lift), N = r->n[i]; int k = 0;
        if (o->roll > 0) for (int j = 1; j <= K; j++) { const double a = GEO_PI / 2 * j / K; const int v = hs_v(out, gv_mad(gv_mad(P, dm[i], o->roll * sin(a)), N, -o->roll * (1 - cos(a))), gv_norm(gv_mad(gv_mul(N, cos(a)), d[i], sin(a))), r->st[i][0], r->st[i][1]); out->h[v] = r->h[i]; out->q[v] = gv_mad(r->q[i], dm[i], o->roll * sin(a)); rw[i][k++] = v; }
        if (o->depth > 0) {      /* sem borda, a aba comeca numa copia do vertice com a normal para fora */
            if (o->roll <= 0) { const int v = hs_v(out, P, d[i], r->st[i][0], r->st[i][1]); out->h[v] = r->h[i]; out->q[v] = r->q[i]; rw[i][k++] = v; }
            const int v = hs_v(out, gv_mad(gv_mad(P, dm[i], o->roll), N, -fmax(o->depth, o->roll * 1.01)), d[i], r->st[i][0], r->st[i][1]); out->h[v] = r->h[i]; out->q[v] = gv_mad(r->q[i], dm[i], o->roll + .0012); rw[i][k++] = v;
        }
    }
    for (int i = 0; i < ne; i++) { const int a = e[i][0], b = e[i][1], M = o->mat < 0 ? r->mat[e[i][2]] : o->mat, T = r->tag[e[i][2]]; int p = b0 + a, q = b0 + b, n = rows + (o->roll <= 0 && o->depth > 0), k = 0; if (o->roll <= 0) { p = rw[a][0]; q = rw[b][0]; k = 1; } for (; k < n; k++) { const int last = k == n - 1 && o->depth > 0; hs_quad(out, q, p, rw[a][k], rw[b][k], last && o->edge >= 0 ? o->edge : M, T); p = rw[a][k]; q = rw[b][k]; } }
    free(rw);
end: free(e); free(d); free(dm); free(en); free(ring);
}
/* os dois passos juntos */
HS_API void hs_panel(HsSurf *out, const HsSurf *mother, unsigned tags, int side, const HsCut *c, int nc, const HsSheet *o) { HsSurf r = hs_region(mother, tags, side, c, nc, o->roll, o->tol > 0 ? o->tol : 4e-4); hs_sheet(out, &r, c, nc, o->roll, o); hs_free(&r); }
/* recorta e afasta a superficie-mae, sem borda: estrutura por baixo dos paineis, fundo de farol; flip: vista por dentro */
HS_API void hs_offset(HsSurf *out, const HsSurf *r, double lift, int mat, int flip) { const int b = out->nv; for (int i = 0; i < r->nv; i++) { hs_v(out, gv_mad(r->p[i], r->n[i], lift), flip ? gv_mul(r->n[i], -1) : r->n[i], r->st[i][0], r->st[i][1]); out->h[b + i] = r->h[i]; out->q[b + i] = r->q[i]; } for (int i = 0; i < r->nt; i++) if (flip) hs_t(out, b + r->t[i][0], b + r->t[i][2], b + r->t[i][1], mat, r->tag[i]); else hs_t(out, b + r->t[i][0], b + r->t[i][1], b + r->t[i][2], mat, r->tag[i]); }
/* poco: a regiao afunda; paredes para dentro e fundo. Farol, grade, macaneta, tomada de ar. wall/floor -1 = sem */
HS_API void hs_well(HsSurf *out, const HsSurf *r, double from, double depth, double draft, int wall, int floor_) {
    int ne; int (*e)[3] = hs_border(r, &ne); GV3 *en = GEO_NEW(GV3, r->nv + 1); for (int i = 0; i < ne; i++) { const GV3 t = gv_norm(gv_sub(r->p[e[i][1]], r->p[e[i][0]])); for (int k = 0; k < 2; k++) en[e[i][k]] = gv_add(en[e[i][k]], gv_cross(t, r->n[e[i][k]])); }
    int *a = GEO_NEW(int, r->nv + 1), *b = GEO_NEW(int, r->nv + 1); for (int i = 0; i < r->nv; i++) { a[i] = b[i] = -1; en[i] = gv_norm(en[i]); }
    const int f0 = out->nv; if (floor_ >= 0) { for (int i = 0; i < r->nv; i++) { hs_v(out, gv_mad(gv_mad(r->p[i], r->n[i], from - depth), en[i], -draft), r->n[i], r->st[i][0], r->st[i][1]); } for (int i = 0; i < r->nt; i++) hs_t(out, f0 + r->t[i][0], f0 + r->t[i][1], f0 + r->t[i][2], floor_, r->tag[i]); }
    if (wall >= 0) for (int i = 0; i < ne; i++) { for (int k = 0; k < 2; k++) { const int v = e[i][k]; if (a[v] < 0) { const GV3 n = gv_mul(en[v], -1); a[v] = hs_v(out, gv_mad(r->p[v], r->n[v], from), n, 0, 0); b[v] = hs_v(out, gv_mad(gv_mad(r->p[v], r->n[v], from - depth), en[v], -draft), n, 0, 0); } } hs_quad(out, a[e[i][0]], a[e[i][1]], b[e[i][1]], b[e[i][0]], wall, 0); }
    free(e); free(en); free(a); free(b);
}
