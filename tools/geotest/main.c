/* invariantes da geometria do estudio: sh tools/geotest/build.sh && ./geotest [pasta para gravar GLB] [parte] [repeticoes] */
#include <time.h>
#include "../../src/studio/geo/all.c"
static int g_ok, g_bad, g_rep = 60; static double g_t0;
static double now(void) { struct timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
#define T(c, ...) { if (c) g_ok++; else { g_bad++; printf("FALHOU %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf(" [%s]\n", geo_err()); } }
#define SEC(n) { if (g_t0 > 0) printf("  %.2f s\n", now() - g_t0); printf("%s\n", n); g_t0 = now(); }
static int near(double a, double b, double tol) { return fabs(a - b) <= tol * (1 + fabs(b)); }
static uint64_t rs = 12345; static double rnd(void) { rs = rs * 6364136223846793005ull + 1442695040888963407ull; return (double)(rs >> 11) / 9007199254740992.0; }
static GeoXf rxf(double tr) { GV3 a = gv(rnd() - .5, rnd() - .5, rnd() - .5); GeoXf x = geo_xf_axis(a, rnd() * 6.28); x.m[3] = (rnd() - .5) * tr; x.m[7] = (rnd() - .5) * tr; x.m[11] = (rnd() - .5) * tr; return x; }
/* fechada, sem autointersecao, volume (vol < 0 = nao confere) */
static int g_thin;      /* 1 = laminas sem area sao aceitas */
static void solid(const char *n, GeoMesh *m, double vol, double tol, int euler) {
    if (!m) { T(0, "%s nao foi feita", n) return; }
    GeoCheck c = geo_check(m, 1); T(c.closed, "%s aberta: borda %d, >2 faces %d, vertices %d, sentido %d, nt %d", n, c.open_edges, c.nonmanifold_edges, c.nonmanifold_verts, c.flipped_edges, c.nt)
    if (g_thin && c.self_hits > 0) {                 /* laminas: perto da costura as duas faces ficam a menos de eps uma da outra; so atravessar e erro */
        int (*pr)[2] = malloc(8 * (size_t)c.self_hits), k = 0; geo_self_hits(m, pr, c.self_hits); for (int i = 0; i < c.self_hits; i++) { GV3 q[2][3]; for (int s = 0; s < 2; s++) for (int j = 0; j < 3; j++) q[s][j] = m->p[m->t[pr[i][s]][j]]; k += geo_tt_hit(q[0], q[1], geo_diag(m) * 1e-9) == 1; } free(pr); c.self_hits = k; }
    T(c.self_hits == 0, "%s com %d cruzamentos (nt %d)", n, c.self_hits, c.nt) T((g_thin || !c.degenerate) && !c.duplicate, "%s: %d sem area, %d repetidos", n, c.degenerate, c.duplicate)
    if (vol >= 0) T(near(c.volume, vol, tol), "%s volume %.9g, esperado %.9g", n, c.volume, vol)
    if (euler > -999) T(c.euler == euler, "%s euler %d, esperado %d", n, c.euler, euler)
}
static void t_prim(void) {
    SEC("primitivas")
    GeoMesh *m; double pi = GEO_PI;
    m = geo_box(1, 2, 3, 1); solid("caixa", m, 6, 1e-12, 2); T(m->nv == 8 && m->nt == 12, "caixa %d %d", m->nv, m->nt) GV3 a, b; geo_bounds(m, &a, &b); T(a.y == 0 && b.y == 2, "caixa fora do chao") geo_free(m);
    m = geo_box(1, 2, 3, 5); solid("caixa dividida", m, 6, 1e-12, 2); geo_free(m);
    m = geo_round_box(1, 1, 1, .1, 4); solid("caixa redonda", m, -1, 0, 2); T(geo_volume(m) > .97 && geo_volume(m) < 1, "volume %g", geo_volume(m)) geo_free(m);
    m = geo_round_box(1, 1, 1, .5, 6); solid("caixa redonda esfera", m, pi / 6, .02, 2); geo_free(m);
    m = geo_round_box(1, .2, 2, .1, 3); solid("caixa redonda fina", m, -1, 0, 2); geo_free(m);
    m = geo_sphere(1, 64, 32); solid("esfera", m, 4 * pi / 3, .005, 2); geo_free(m);
    m = geo_icosphere(1, 4); solid("icosfera", m, 4 * pi / 3, .005, 2); geo_free(m);
    m = geo_cylinder(1, 2, 64); solid("cilindro", m, 32 * sin(2 * pi / 64) * 2, 1e-9, 2); geo_free(m);
    m = geo_cone(1, 0, 3, 64); solid("cone", m, 32 * sin(2 * pi / 64), 1e-9, 2); geo_free(m);
    m = geo_capsule(.5, 2, 32); solid("capsula", m, pi * .25 + pi / 6, .02, 2); geo_free(m);
    m = geo_torus(2, .5, 64, 32); solid("toro", m, 2 * pi * pi * 2 * .25, .01, 0); geo_free(m);
    m = geo_tube(1, .5, 1, 64); solid("tubo", m, 32 * sin(2 * pi / 64) * .75, 1e-9, 0); geo_free(m);
    m = geo_wedge(1, 1, 2); solid("rampa", m, 1, 1e-12, 2); geo_free(m);
    m = geo_stairs(1, 1, 2, 5); solid("escada", m, 2 * .6, 1e-9, 2); geo_free(m);
    float h[30]; for (int i = 0; i < 30; i++) h[i] = 1 + .3f * sinf(i * 1.7f); m = geo_heightfield(h, 6, 5, 5, 4, 0); solid("terreno", m, -1, 0, 2); T(geo_volume(m) > 0, "terreno do avesso") geo_free(m);
    GV2 o[4] = {{0, 0}, {4, 0}, {4, 4}, {0, 4}}, i1[4] = {{1, 1}, {1, 2}, {2, 2}, {2, 1}}, i2[3] = {{2.5, 2.5}, {3.5, 2.5}, {3, 3.5}}; GeoLoop l[3] = {{4, o}, {4, i1}, {3, i2}}; GeoExtrude e = {.depth = 2};
    m = geo_extrude(l, 3, &e); solid("extrusao com furos", m, 2 * (16 - 1 - .5), 1e-12, -2); geo_free(m);
    e.bevel = .1; e.bevel_steps = 3; m = geo_extrude(l, 3, &e); solid("extrusao chanfrada", m, -1, 0, -2); geo_free(m);
    e.bevel = 0; e.twist = 1.5; e.scale = .5; m = geo_extrude(l, 1, &e); solid("extrusao torcida", m, -1, 0, 2); geo_free(m);
    GV2 x[4] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}}; GeoLoop lx = {4, x}; int (*tr)[3], nt; T(!geo_triangulate(&lx, 1, &tr, &nt), "contorno cruzado aceito")
    GV2 p[3] = {{0, 0}, {1, .5}, {0, 1}}; m = geo_lathe(p, 3, 16, 1.5); solid("torno parcial", m, -1, 0, 2); geo_free(m);
    GV3 kn[96]; for (int i = 0; i < 96; i++) { double t = 2 * pi * i / 96; kn[i] = gv(sin(t) + 2 * sin(2 * t), cos(t) - 2 * cos(2 * t), -sin(3 * t)); } GV2 c[8]; for (int i = 0; i < 8; i++) { c[i].x = .3 * cos(pi * i / 4); c[i].y = .3 * sin(pi * i / 4); }
    m = geo_sweep(c, 8, kn, 96, NULL, NULL, 1); solid("no de trevo", m, -1, 0, 0); geo_free(m);
    m = geo_sweep(c, 8, kn, 20, NULL, NULL, 0); solid("varredura aberta", m, -1, 0, 2); T(m && geo_volume(m) > 0, "varredura do avesso") geo_free(m);
    /* estrela com muitos pontos: area da triangulacao = area do contorno */
    GV2 st[400]; for (int i = 0; i < 400; i++) { double r = i & 1 ? .3 + rnd() : 2 + rnd(); st[i].x = r * cos(2 * pi * i / 400); st[i].y = r * sin(2 * pi * i / 400); } GeoLoop ls = {400, st}; T(geo_triangulate(&ls, 1, &tr, &nt) && nt == 398, "estrela %d", nt)
    double A = 0; for (int i = 0; i < nt; i++) { GV2 q[3] = {st[tr[i][0]], st[tr[i][1]], st[tr[i][2]]}; double w = gl_area(q, 3); T(w > 0, "triangulo virado") A += w; } T(near(A, gl_area(st, 400), 1e-9), "area %g %g", A, gl_area(st, 400)) free(tr);
}
static void t_bvh(void) {
    SEC("BVH")
    GeoMesh *m = geo_icosphere(1, 3); GeoBvh *b = geo_bvh(m); int bad = 0;
    for (int i = 0; i < 2000; i++) {
        GV3 o = gv(rnd() * 4 - 2, rnd() * 4 - 2, rnd() * 4 - 2), d = gv_norm(gv(rnd() - .5, rnd() - .5, rnd() - .5)); GeoHit h; int r = geo_ray(b, o, d, 0, &h); double best = 1e300, bn = 1e300;
        for (int t = 0; t < m->nt; t++) { GV3 q[3] = {m->p[m->t[t][0]], m->p[m->t[t][1]], m->p[m->t[t][2]]}; double u, v; bn = fmin(bn, gv_dist(o, geo_closest(o, q, &u, &v))); GV3 e1 = gv_sub(q[1], q[0]), e2 = gv_sub(q[2], q[0]), p = gv_cross(d, e2); double D = gv_dot(e1, p); GV3 s = gv_sub(o, q[0]); u = gv_dot(s, p) / D; GV3 k = gv_cross(s, e1); v = gv_dot(d, k) / D; double w = gv_dot(e2, k) / D; if (u >= 0 && v >= 0 && u + v <= 1 && w >= 0 && w < best) best = w; }
        if (r != (best < 1e299) || (r && fabs(h.t - best) > 1e-12)) bad++;
        if (fabs(geo_nearest(b, o, 0, NULL) - bn) > 1e-12) bad++;
        double l = gv_len(o); if (l < .98 && geo_signed_dist(b, o) >= 0) bad++; if (l > 1 && geo_signed_dist(b, o) <= 0) bad++;
        if (l < .98 && fabs(geo_winding(b, o) - 1) > .02) bad++;
    }
    T(!bad, "%d diferencas da busca direta", bad) geo_bvh_free(b); geo_free(m);
}
/* identidades de volume das quatro operacoes: valem para quaisquer dois solidos */
static void ids(const char *n, const GeoMesh *a, const GeoMesh *b, double tol) {
    char s[120]; double va = fabs(geo_volume(a)), vb = fabs(geo_volume(b)), v[5]; GeoMesh *r[5]; static const char *N[5] = {"uniao", "diferenca", "intersecao", "ou-exclusivo", "diferenca inversa"};
    for (int i = 0; i < 5; i++) { r[i] = i < 4 ? geo_bool(a, b, (GeoOp)i) : geo_bool(b, a, GEO_DIFF); snprintf(s, sizeof s, "%s: %s", n, N[i]); if (r[i] && !r[i]->nt) { v[i] = 0; continue; } solid(s, r[i], -1, 0, -1000); v[i] = r[i] ? geo_volume(r[i]) : -1; }
    T(near(v[0] + v[2], va + vb, tol), "%s: uniao+intersecao %.9g, a+b %.9g", n, v[0] + v[2], va + vb) T(near(v[1] + v[2], va, tol), "%s: diferenca+intersecao %.9g, a %.9g", n, v[1] + v[2], va) T(near(v[4] + v[2], vb, tol), "%s: inversa+intersecao %.9g, b %.9g", n, v[4] + v[2], vb) T(near(v[3], v[1] + v[4], tol), "%s: ou-exclusivo %.9g, %.9g", n, v[3], v[1] + v[4])
    for (int i = 0; i < 5; i++) geo_free(r[i]);
}
static void t_bool(void) {
    SEC("booleanas: casos exatos")
    GeoMesh *a = geo_box(2, 2, 2, 1), *b = geo_box(2, 2, 2, 1), *r; GeoXf x = geo_xf_id();
#define MV(X, Y, Z) geo_free(b); b = geo_box(2, 2, 2, 1); x.m[3] = X; x.m[7] = Y; x.m[11] = Z; geo_transform(b, x);
#define OP(n, op, v, e) r = geo_bool(a, b, op); if (v > 0) solid(n, r, v, 1e-6, e); else T(r && r->nt == 0, "%s devia ser vazia: %d", n, r ? r->nt : -1) geo_free(r);
    MV(1, 1, 1) OP("canto uniao", GEO_UNION, 15, 2) OP("canto diferenca", GEO_DIFF, 7, 2) OP("canto intersecao", GEO_INTER, 1, 2)
    MV(1, 0, 0) OP("faces no mesmo plano, uniao", GEO_UNION, 12, 2) OP("mesmo plano, diferenca", GEO_DIFF, 4, 2) OP("mesmo plano, intersecao", GEO_INTER, 4, 2)
    MV(2, 0, 0) OP("encostadas, uniao", GEO_UNION, 16, 2) OP("encostadas, diferenca", GEO_DIFF, 8, 2) OP("encostadas, intersecao", GEO_INTER, 0, 0)
    MV(2, 1, 0) OP("encostadas deslocadas, uniao", GEO_UNION, 16, 2) OP("encostadas deslocadas, diferenca", GEO_DIFF, 8, 2)
    MV(0, 0, 0) OP("iguais, uniao", GEO_UNION, 8, 2) OP("iguais, diferenca", GEO_DIFF, 0, 0) OP("iguais, intersecao", GEO_INTER, 8, 2)
    MV(2, 2, 0) OP("so uma aresta, uniao", GEO_UNION, 16, 4) MV(2, 2, 2) OP("so um vertice, uniao", GEO_UNION, 16, 4)
    MV(5, 0, 0) OP("separadas, uniao", GEO_UNION, 16, 4) OP("separadas, diferenca", GEO_DIFF, 8, 2)
    geo_free(b); b = geo_box(1, 1, 1, 1); x.m[3] = x.m[11] = 0; x.m[7] = .5; geo_transform(b, x); OP("oco", GEO_DIFF, 7, 4) OP("dentro, uniao", GEO_UNION, 8, 2) OP("dentro, intersecao", GEO_INTER, 1, 2)
    geo_free(b); b = geo_box(1, 4, 1, 1); x.m[7] = -1; geo_transform(b, x); OP("furo passante", GEO_DIFF, 6, 0) OP("cruz", GEO_UNION, 10, 2)
    /* tabuleiro: cubos que so dividem arestas */
    GeoMesh *c = geo_new(); for (int i = 0; i < 27; i++) { int X = i % 3, Y = i / 3 % 3, Z = i / 9; if ((X + Y + Z) & 1) continue; GeoMesh *q = geo_box(1, 1, 1, 1); GeoXf t = geo_xf_id(); t.m[3] = X; t.m[7] = Y; t.m[11] = Z; geo_append(c, q, &t); geo_free(q); }
    r = geo_union_self(c); solid("tabuleiro", r, 14, 1e-6, -1000); geo_free(r); geo_free(c);
    /* pinca com as pontas dentro do solido */
    c = geo_new(); static const int V[6][3] = {{0, 0, 1}, {1, 1, 1}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}}; for (int i = 0; i < 6; i++) { GeoMesh *q = geo_box(1, 1, 1, 1); GeoXf t = geo_xf_id(); t.m[3] = V[i][0]; t.m[7] = V[i][1]; t.m[11] = V[i][2]; geo_append(c, q, &t); t.m[11] = 2; if (i > 1) geo_append(c, q, &t); geo_free(q); }
    r = geo_union_self(c); solid("pinca", r, 10, 1e-6, -1000); geo_free(r); geo_free(c);
    /* malha aberta: recusada com o lugar */
    c = geo_box(1, 1, 1, 1); c->nt--; r = geo_bool(a, c, GEO_UNION); T(!r && strstr(geo_err(), "not closed"), "malha aberta aceita") geo_free(r); geo_free(c);
    SEC("booleanas: identidades de volume")
    geo_free(a); geo_free(b); a = geo_icosphere(1, 3); b = geo_icosphere(1, 3); x = geo_xf_id(); x.m[3] = .7; geo_transform(b, x); ids("esferas", a, b, 1e-6); ids("esfera com ela mesma", a, a, 1e-6);
    geo_free(b); b = geo_torus(1, .3, 32, 16); ids("esfera e toro", a, b, 1e-6); geo_free(b); b = geo_cylinder(.5, 3, 24); x.m[3] = 0; x.m[7] = -1.5; geo_transform(b, x); ids("esfera e cilindro", a, b, 1e-6);
    for (int i = 0; i < g_rep; i++) {                   /* poses ao acaso, pares ao acaso */
        geo_free(a); geo_free(b); GeoMesh **w[2] = {&a, &b}; for (int k = 0; k < 2; k++) { int s = (int)(rnd() * 5); GeoMesh *q = s == 0 ? geo_box(1, 1, 1, 1 + (int)(rnd() * 4)) : s == 1 ? geo_icosphere(.6, 2) : s == 2 ? geo_torus(.6, .2, 16, 8) : s == 3 ? geo_cylinder(.4, 1.2, 12) : geo_stairs(1, 1, 1, 4); geo_transform(q, rxf(.8)); *w[k] = q; }
        char n[40]; snprintf(n, sizeof n, "acaso %d", i); ids(n, a, b, 1e-6);
    }
    /* grade inteira: quase tudo cai em plano comum, aresta comum ou vertice comum */
    for (int i = 0; i < g_rep; i++) {
        geo_free(a); geo_free(b); GeoMesh **w[2] = {&a, &b}; for (int k = 0; k < 2; k++) { int s = (int)(rnd() * 3); GeoMesh *q = s == 0 ? geo_box(1 + (int)(rnd() * 3), 1 + (int)(rnd() * 3), 1 + (int)(rnd() * 3), 1 + (int)(rnd() * 2)) : s == 1 ? geo_wedge(2, 2, 2) : geo_stairs(2, 3, 3, 3); GeoXf t = geo_xf_axis(gv(0, 1, 0), 0); double g = (int)(rnd() * 4); static const double C[4] = {1, 0, -1, 0}; t.m[0] = t.m[10] = C[(int)g]; t.m[2] = C[((int)g + 3) % 4]; t.m[8] = -t.m[2]; t.m[3] = (int)(rnd() * 4) * .5; t.m[7] = (int)(rnd() * 3) * .5; t.m[11] = (int)(rnd() * 4) * .5; geo_transform(q, t); *w[k] = q; }
        char n[40]; snprintf(n, sizeof n, "grade %d", i); ids(n, a, b, 1e-6);
    }
    /* quase no mesmo plano: giros e deslocamentos de 1e-9 a 1e-3 */
    g_thin = 1; for (int i = 0; i < 80; i++) { geo_free(a); geo_free(b); a = geo_box(1, 1, 1, 1 + i % 3); b = i & 1 ? geo_box(1, 1, 1, 1 + i % 2) : geo_cylinder(.5, 1, 16); if (!(i & 1)) { geo_free(a); a = geo_cylinder(.5, 1, 16); } double k = pow(10, -9 + i % 7); x = geo_xf_axis(gv(rnd() - .5, rnd() - .5, rnd() - .5), k * rnd()); x.m[3] = k * rnd(); x.m[7] = k * rnd(); geo_transform(b, x); char n[40]; snprintf(n, sizeof n, "quase igual %d", i); ids(n, a, b, 1e-6); } g_thin = 0;
    geo_free(a); geo_free(b);
    SEC("booleanas: em cadeia e pesada")
    a = geo_box(4, 1, 4, 1); double v = 16; for (int i = 0; i < 40; i++) { b = geo_cylinder(.12, 2, 12); x = geo_xf_id(); x.m[3] = -1.75 + (i % 8) * .5; x.m[7] = -.5; x.m[11] = -1.5 + i / 8 * .7; geo_transform(b, x); r = geo_bool(a, b, GEO_DIFF); geo_free(a); geo_free(b); a = r; v -= 6 * sin(2 * GEO_PI / 12) * .0144; if (!a) break; }
    solid("40 furos", a, v, 1e-6, 2 - 80); printf("  40 furos: %d triangulos\n", a ? a->nt : 0); geo_free(a);
    c = geo_new(); for (int i = 0; i < 60; i++) { b = geo_icosphere(.3, 2); GeoXf t = rxf(2); geo_append(c, b, &t); geo_free(b); } r = geo_union_self(c); solid("60 bolas numa malha", r, -1, 0, -1000); GeoBvh *bv = geo_bvh(r); int bad = 0; GeoBvh *bc = geo_bvh(c); for (int i = 0; i < 3000; i++) { GV3 q = gv(rnd() * 3 - 1.5, rnd() * 3 - 1.5, rnd() * 3 - 1.5); if (geo_nearest(bc, q, 0, NULL) > .02 && (geo_winding(bc, q) > .5) != (geo_winding(bv, q) > .5)) bad++; } T(!bad, "uniao de bolas: %d pontos do lado errado", bad) geo_bvh_free(bv); geo_bvh_free(bc); geo_free(r); geo_free(c);
    a = geo_icosphere(1, 6); b = geo_icosphere(1, 6); x = geo_xf_axis(gv(1, 2, 3), .5); x.m[3] = .3; geo_transform(b, x); double t0 = now(); r = geo_bool(a, b, GEO_UNION); printf("  duas esferas de %d triangulos: %.2f s\n", a->nt, now() - t0); solid("esferas densas", r, -1, 0, 2); geo_free(r); geo_free(a); geo_free(b);
}
static void t_sub(void) {
    SEC("subdivisao")
    GeoMesh *m = geo_box(1, 1, 1, 1), *r = geo_subdivide(m, 3, 0, 0); solid("divisao", r, 1, 1e-12, 2); T(r->nt == 12 * 64, "nt %d", r->nt) geo_free(r);
    r = geo_subdivide(m, 4, 1, 0); solid("loop", r, -1, 0, 2); T(geo_volume(r) > .2 && geo_volume(r) < .7, "volume %g", geo_volume(r)) geo_free(r); r = geo_subdivide(m, 3, 1, 45); solid("loop com vincos", r, 1, 1e-9, 2); geo_free(r);
    GeoPoly *q = geo_quads(m, 1); T(q->nf == 6, "quadrilateros %d", q->nf) GeoPoly *c = geo_catmull(q, 3, 0); T(c->nf == 24 * 16, "faces %d", c->nf) r = geo_from_poly(c); solid("catmull", r, -1, 0, 2); T(geo_volume(r) > .2 && geo_volume(r) < .7, "volume %g", geo_volume(r)) geo_free(r); geo_poly_free(c); c = geo_catmull(q, 2, 45); r = geo_from_poly(c); solid("catmull com vincos", r, 1, 1e-9, 2); geo_free(r); geo_poly_free(c); geo_poly_free(q); geo_free(m);
}
static double edge_ok(const GeoMesh *m, double L) { int n = 0; for (int h = 0; h < 3 * m->nt; h++) { double d = gv_dist(m->p[m->t[h / 3][h % 3]], m->p[m->t[h / 3][(h + 1) % 3]]); n += d > L * .5 && d < L * 1.5; } return (double)n / (3 * m->nt); }
static double minang(const GeoMesh *m) { double w = 180; for (int h = 0; h < 3 * m->nt; h++) { GV3 p = m->p[m->t[h / 3][h % 3]]; w = fmin(w, geo_angle(gv_sub(m->p[m->t[h / 3][(h + 1) % 3]], p), gv_sub(m->p[m->t[h / 3][(h + 2) % 3]], p)) * 180 / GEO_PI); } return w; }
static double field_blob(GV3 p, void *u) { (void)u; double a = gv_len(gv_sub(p, gv(-.4, 0, 0))) - .5, b = gv_len(gv_sub(p, gv(.4, 0, 0))) - .5, k = .2, h = geo_clamp(.5 + .5 * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h); }
static void t_remesh(void) {
    SEC("remesh e campos")
    GeoMesh *m = geo_box(1, 1, 1, 1), *r = geo_remesh(m, .1, 6, 40); solid("remesh da caixa", r, 1, 1e-9, 2); T(edge_ok(r, .1) > .97, "arestas %.3f", edge_ok(r, .1)) printf("  caixa: %d triangulos, menor angulo %.1f\n", r->nt, minang(r)); geo_free(r); geo_free(m);
    m = geo_sphere(1, 48, 24); r = geo_remesh(m, .12, 6, 40); solid("remesh da esfera", r, geo_volume(m), .02, 2); T(edge_ok(r, .12) > .95, "arestas %.3f", edge_ok(r, .12)) printf("  esfera: %d triangulos, menor angulo %.1f\n", r->nt, minang(r)); geo_free(r); geo_free(m);
    m = geo_cylinder(.5, 1, 48); r = geo_remesh(m, .08, 6, 40); solid("remesh do cilindro", r, geo_volume(m), .01, 2); geo_free(r); GeoMesh *b = geo_box(.5, 2, .5, 1); r = geo_bool(m, b, GEO_DIFF); GeoMesh *q = geo_remesh(r, .06, 6, 40); solid("remesh depois de booleana", q, geo_volume(r), .01, 0); geo_free(q); geo_free(r); geo_free(b);
    r = geo_voxel(m, .03, 0); solid("voxel do cilindro", r, geo_volume(m), .02, 2); geo_free(r); r = geo_voxel(m, .04, .1); solid("engrossar", r, -1, 0, 2); T(geo_volume(r) > geo_volume(m) * 1.3, "nao engrossou") geo_free(r);
    m->nt -= 5; r = geo_voxel(m, .04, 0); solid("voxel de malha aberta", r, GEO_PI * .25, .05, 2); geo_free(r); geo_free(m);
    r = geo_from_field(field_blob, NULL, gv(-1, -1, -1), gv(1, 1, 1), .06); solid("campo", r, -1, 0, 2); T(geo_volume(r) > 0, "campo do avesso") geo_free(r);
}
static void t_simpl(void) {
    SEC("simplificacao")
    GeoMesh *m = geo_icosphere(1, 5); geo_unwrap(m, NULL, NULL); geo_normals(m, 0); GeoMesh *l[4]; double r[4] = {.5, .25, .1, .03}, e[4]; T(geo_lods(m, r, 4, l, e), "lods")
    for (int i = 0; i < 4; i++) { solid("nivel da esfera", l[i], -1, 0, 2); int f, o; T(l[i]->nt <= m->nt * r[i] + 1, "nt %d", l[i]->nt) geo_uv_check(l[i], &f, &o); T(!f, "nivel %d com %d UV viradas", i, f) printf("  %d triangulos, desvio %.4f m\n", l[i]->nt, e[i]); T(e[i] < .12, "desvio %g", e[i]) geo_free(l[i]); }
    geo_free(m); m = geo_box(1, 1, 1, 10); GeoSimplify s = {12, 1e-9, 0}; double er; geo_drop(m, GEO_UV); T(geo_simplify(m, &s, &er) && m->nt == 12 && er < 1e-9, "caixa parou em %d, %g", m->nt, er) solid("caixa simplificada", m, 1, 1e-9, 2); geo_free(m);
    m = geo_plane(1, 1, 10, 10); geo_drop(m, GEO_UV); s.lock_border = 1; s.target = 2; geo_simplify(m, &s, &er); GeoCheck c = geo_check(m, 1); T(c.open_edges == 40 && !c.self_hits, "borda %d", c.open_edges) T(near(c.area, 1, 1e-12), "area %g", c.area) geo_free(m);
}
static void uvcase(const char *n, GeoMesh *m, int tex) {
    GeoUnwrap o = {60, 4, tex}; GeoUvInfo i; int f = -1, x = -1; T(geo_unwrap(m, &o, &i), "%s sem planificar", n) T(geo_uv_check(m, &f, &x), "%s: %d virados, %d sobrepostos", n, f, x) printf("  %-22s %4d recortes, ocupa %.0f%%, esticamento %.3f\n", n, i.charts, 100 * i.fill, i.stretch); T(i.fill > .3, "%s ocupa pouco: %.2f", n, i.fill)
    geo_normals(m, 40); T(geo_tangents(m), "tangentes") int bad = 0; for (int h = 0; h < 3 * m->nt; h++) { float *a = m->nr[h], *t = m->tg[h]; if (fabs(a[0] * a[0] + a[1] * a[1] + a[2] * a[2] - 1) > 1e-5 || fabs(t[0] * t[0] + t[1] * t[1] + t[2] * t[2] - 1) > 1e-5 || fabs(a[0] * t[0] + a[1] * t[1] + a[2] * t[2]) > 1e-5 || fabs(t[3]) != 1) bad++; } T(!bad, "%s: %d normais ou tangentes ruins", n, bad)
}
static void t_uv(void) {
    SEC("UV, normais, tangentes")
    GeoMesh *a = geo_box(1, 1, 1, 1), *b, *r; uvcase("caixa", a, 1024); GeoUvInfo i; geo_unwrap(a, NULL, &i); T(i.charts <= 6 && near(i.stretch, 1, 1e-6), "caixa: %d recortes, %.6f", i.charts, i.stretch)
    b = geo_icosphere(.62, 4); GeoXf x = geo_xf_id(); x.m[7] = .5; geo_transform(b, x); uvcase("esfera", b, 1024); r = geo_bool(a, b, GEO_DIFF); uvcase("caixa menos esfera", r, 1024); geo_free(r); geo_free(b); b = geo_torus(1, .3, 48, 24); uvcase("toro", b, 1024); geo_free(b); b = geo_stairs(1, 2, 3, 12); uvcase("escada", b, 1024); geo_free(b); geo_free(a);
    float h[40 * 40]; for (int k = 0; k < 1600; k++) h[k] = (float)(2 + sin(k % 40 * .4) + cos(k / 40 * .3)); a = geo_heightfield(h, 40, 40, 20, 20, 0); uvcase("terreno", a, 2048); geo_free(a);
    a = geo_cylinder(1, 2, 32); geo_normals(a, 40); int bad = 0; for (int t = 0; t < a->nt; t++) { GV3 n = gv_norm(geo_tn(a, t)); for (int k = 0; k < 3; k++) { float *q = a->nr[3 * t + k]; if (fabs(n.y) > .9 ? fabs(q[1]) < .999 : fabs(q[1]) > 1e-6) bad++; } } T(!bad, "cilindro: %d normais atravessam a quina", bad) geo_free(a);
}
static void t_repair(void) {
    SEC("reparo")
    GeoFix f; GeoMesh *m = geo_icosphere(1, 3), *s = geo_new(); double v = geo_volume(m);
    for (int t = 0; t < m->nt; t++) { if (t % 37 == 5) continue; int q[3]; for (int k = 0; k < 3; k++) { GV3 p = m->p[m->t[t][k]]; p.x += (rnd() - .5) * 1e-7; q[k] = geo_vert(s, p); } if (rnd() < .3) geo_tri(s, q[0], q[2], q[1], 0); else geo_tri(s, q[0], q[1], q[2], 0); }
    geo_tri(s, 0, 1, 2, 0); geo_tri(s, 0, 0, 1, 0); T(geo_repair(&s, 0, 0, &f), "sopa de triangulos") solid("sopa consertada", s, v, .02, 2); printf("  sopa: %d fundidos, %d virados, %d furos\n", f.welded, f.flipped, f.holes); geo_free(s); geo_free(m);
    /* juncao em T: metade da caixa mais dividida que a outra */
    m = geo_box(1, 1, 1, 1); s = geo_box(1, 1, 1, 4); GeoMesh *q = geo_new(); for (int i = 0; i < 8; i++) geo_vert(q, m->p[i]); for (int t = 0; t < m->nt; t++) if (geo_tn(m, t).y > .5) geo_tri(q, m->t[t][0], m->t[t][1], m->t[t][2], 0); uint8_t *k = GEO_NEW(uint8_t, s->nt); for (int t = 0; t < s->nt; t++) k[t] = !(geo_tn(s, t).y > .01); geo_keep(s, k); free(k); geo_drop(s, GEO_UV); geo_append(q, s, NULL); T(geo_repair(&q, 0, 0, &f) && f.tjunctions, "juncao em T: %d", f.tjunctions) solid("juncao em T", q, 1, 1e-9, 2); geo_free(q); geo_free(s);
    /* duas partes que se atravessam numa malha so */
    GeoXf x = geo_xf_axis(gv(1, 1, 0), .7); x.m[3] = .3; geo_append(m, m, &x); T(geo_repair(&m, 0, 0, &f) && f.resolved, "partes cruzadas") solid("partes cruzadas", m, -1, 0, -1000); geo_free(m);
    /* oco: a casca de dentro continua do avesso */
    m = geo_box(2, 2, 2, 1); s = geo_box(1, 1, 1, 1); geo_flip(s); x = geo_xf_id(); x.m[7] = .5; geo_append(m, s, &x); T(geo_repair(&m, 0, 0, &f), "oco") solid("oco", m, 7, 1e-9, 4); geo_free(m); geo_free(s);
    m = geo_box(1, 1, 1, 1); geo_flip(m); geo_repair(&m, 0, 0, &f); solid("do avesso", m, 1, 1e-12, 2); geo_free(m);
}
static void t_glb(const char *dir) {
    SEC("GLB")
    GeoMesh *m = geo_box(1, 1, 1, 1), *b = geo_cylinder(.3, 2, 24); for (int t = 0; t < b->nt; t++) b->mat[t] = 1; GeoMesh *r = geo_bool(m, b, GEO_DIFF); int c0 = 0, c1 = 0; for (int t = 0; t < r->nt; t++) if (r->mat[t]) c1++; else c0++; T(c0 && c1, "material da ferramenta nao passou")
    geo_unwrap(r, NULL, NULL); geo_normals(r, 40); geo_tangents(r); geo_attr(r, GEO_COL | GEO_SKIN); for (int v = 0; v < r->nv; v++) { r->col[v][0] = r->col[v][3] = 1; r->jn[v][0] = 1; r->wt[v][0] = .75f; r->wt[v][1] = .25f; }
    GeoScene *s = geo_scene(); float red[4] = {1, .1f, .1f, 1}, gr[4] = {.5f, .5f, .5f, .4f}; geo_scene_mat(s, "a \"red\"", red, 0, .5f); geo_scene_mat(s, "steel", gr, 1, .3f); static const uint8_t png[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10}; s->mat[0].tex_base = geo_scene_image(s, png, 8, "image/png");
    double v0 = geo_volume(r); int n = geo_scene_node(s, "root", -1, -1), k = geo_scene_node(s, "body", n, geo_scene_mesh(s, r, "body")), j0 = geo_scene_node(s, "hip", n, -1), j1 = geo_scene_node(s, "leg", j0, -1), J[2] = {j0, j1}; s->node[n].extras = geo_dup("{\"collision\":{\"shape\":\"box\",\"size\":[1,1,1],\"mass\":5}}"); s->node[j1].t[1] = .5; s->node[k].skin = geo_scene_skin(s, "rig", J, NULL, 2);
    int a = geo_scene_anim(s, "walk"); float t[3] = {0, .5f, 1}, q[12] = {0, 0, 0, 1, 0, .1f, 0, .995f, 0, 0, 0, 1}; geo_anim_chan(s, a, j1, 1, 0, t, q, 3);
    size_t l1, l2; uint8_t *d1 = geo_glb_mem(s, &l1); T(d1 != NULL, "gravar") GeoScene *z = geo_glb_parse(d1, l1); T(z != NULL, "ler") if (z) {
        T(z->nmesh == 1 && z->nnode == 4 && z->nmat == 2 && z->nimg == 1 && z->nskin == 1 && z->nanim == 1, "partes da cena") solid("ida e volta", z->mesh[0], v0, 1e-5, 0); T(z->mesh[0]->nt == r->nt && z->mesh[0]->uv && z->mesh[0]->tg && z->mesh[0]->jn && z->mesh[0]->col, "atributos") T(!strcmp(z->mat[0].name, "a \"red\"") && z->mat[0].tex_base == 0 && z->mat[1].alpha == 2, "materiais") T(z->node[0].extras && !strcmp(z->node[0].extras, s->node[0].extras), "extras: %s", z->node[0].extras) T(z->node[3].t[1] == .5 && z->node[3].parent == 2, "nos") T(z->anim[0].nc == 1 && z->anim[0].ch[0].nk == 3, "animacao")
        uint8_t *d2 = geo_glb_mem(z, &l2); GeoScene *y = geo_glb_parse(d2, l2); T(y && y->mesh[0]->nt == r->nt, "segunda volta") geo_scene_free(y); free(d2); }
    d1[0] = 'g'; int crash = 0; for (int i = 0; i < 4000; i++) { size_t p = 12 + (size_t)(rnd() * (l1 < 4000 ? l1 - 12 : 4000)); uint8_t o = d1[p]; d1[p] = (uint8_t)(rnd() * 256); GeoScene *w = geo_glb_parse(d1, rnd() < .1 ? (size_t)(rnd() * l1) : l1); geo_scene_free(w); d1[p] = o; crash++; } T(crash == 4000, "arquivo estragado")
    if (dir) { char p[600]; snprintf(p, sizeof p, "%s/scene.glb", dir); T(geo_glb_save(s, p), "gravar") GeoScene *w = geo_glb_load(p); T(w != NULL, "reler") geo_scene_free(w); }
    free(d1); geo_scene_free(z); geo_scene_free(s); geo_free(m); geo_free(b);
}
#ifdef ST_MAKER_GEO
static void t_kinds(const char *dir);
#endif
int main(int argc, char **argv) {
    const char *dir = argc > 1 && *argv[1] ? argv[1] : NULL, *only = argc > 2 ? argv[2] : ""; if (argc > 3) g_rep = atoi(argv[3]); setvbuf(stdout, NULL, _IOLBF, 0);
#define R(n, c) if (!*only || !strcmp(only, n)) c;
    R("prim", t_prim()) R("bvh", t_bvh()) R("bool", t_bool()) R("sub", t_sub()) R("remesh", t_remesh()) R("simpl", t_simpl()) R("uv", t_uv()) R("repair", t_repair()) R("glb", t_glb(dir))
#ifdef ST_MAKER_GEO
    R("kinds", t_kinds(dir))
#endif
    printf("  %.2f s\n%d certos, %d errados\n", now() - g_t0, g_ok, g_bad); return g_bad != 0;
}
#ifdef ST_MAKER_GEO
static void t_kinds(const char *dir) {
    SEC("tipos pedidos pelo modelo")
    char p[600], q[600]; snprintf(p, sizeof p, "%s/kind", dir ? dir : "."); StGot g;
    static const char *S[][2] = {{"crystal", "{\"count\":5}"}, {"rock", "{}"}, {"crate", "{}"}, {"barrel", "{}"}, {"pillar", "{}"}, {"tower", "{}"}, {"tower", "{\"roof\":\"#aa3322\",\"sides\":8}"}, {"wall", "{\"doors\":1,\"windows\":2,\"length\":8}"}, {"arch", "{}"}, {"stairs", "{}"}, {"coin", "{}"}, {"key", "{}"}, {"gear", "{}"}, {"vase", "{}"}, {"chest", "{}"}, {"terrain", "{}"}, {"solid", "{\"parts\":{\"a\":{\"shape\":\"box\"},\"b\":{\"shape\":\"sphere\",\"size\":[1.3,1.3,1.3],\"at\":[0,-0.15,0],\"op\":\"keep\"},\"c\":{\"shape\":\"cylinder\",\"size\":[0.5,2,0.5],\"at\":[0,-0.5,0],\"op\":\"cut\",\"color\":\"#ff0000\"}}}"}};
    for (size_t i = 0; i < sizeof S / sizeof *S; i++) for (int seed = 0; seed < 4; seed++) for (int big = 0; big < 2; big++) {
        StAsk a = {.id = S[i][0], .kind = S[i][0], .spec = S[i][1], .out = p, .seed = (uint64_t)seed, .max_tris = big ? 2000 : 20000}; if (big) { a.size[0] = 2; a.size[1] = 3; a.size[2] = 1.5; }
        snprintf(q, sizeof q, "%s/%s%zu%s.glb", dir ? dir : ".", S[i][0], i, big ? "b" : ""); a.out = q; int ok = geo_make(&a, &g); T(ok, "%s semente %d: %s / %s", S[i][0], seed, g.error, g.next) if (!ok) continue;
        if (!seed) printf("  %s\n", g.note);
        size_t n1, n2; GeoScene *s = geo_glb_load(q); T(s != NULL, "%s nao rele", q) if (!s) continue;
        GeoMesh *m = geo_flatten(s); GV3 lo, hi; geo_bounds(m, &lo, &hi); char nm[60]; snprintf(nm, sizeof nm, "%s %d/%d", S[i][0], seed, big); solid(nm, m, -1, 0, -1000); T(m->nt <= a.max_tris, "%s passa do teto", nm) T(fabs(lo.y) < 1e-5 && fabs(lo.x + hi.x) < 1e-4 && fabs(lo.z + hi.z) < 1e-4, "%s fora da origem", nm) if (big) T(near(hi.x - lo.x, 2, .01) && near(hi.y, 3, .01) && near(hi.z - lo.z, 1.5, .01), "%s com tamanho %g %g %g", nm, hi.x - lo.x, hi.y, hi.z - lo.z) T(geo_volume(m) > 0, "%s do avesso", nm) if (!big && !strcmp(S[i][0], "chest")) T(near(hi.x - lo.x, 1, .01), "tampa fora do lugar: bau com %g m de largura", hi.x - lo.x)
        geo_free(m); uint8_t *d1 = geo_glb_mem(s, &n1); geo_scene_free(s); FILE *f = fopen(q, "rb"); fseek(f, 0, SEEK_END); long l1 = ftell(f); rewind(f); uint8_t *x = malloc((size_t)l1), *y; T(fread(x, 1, (size_t)l1, f) == (size_t)l1, "leitura") fclose(f); geo_make(&a, &g); f = fopen(q, "rb"); y = malloc((size_t)l1); n2 = fread(y, 1, (size_t)l1, f); fclose(f); T(n2 == (size_t)l1 && !memcmp(x, y, n2), "%s: bytes diferentes com a mesma semente", nm) free(x); free(y); free(d1); if (!dir) remove(q);
    }
    static const char *B[][2] = {{"crystal", "{\"sides\":900}"}, {"crystal", "{\"sides\":\"x\"}"}, {"crate", "{\"color\":\"red\"}"}, {"wall", "{\"windows\":9}"}, {"solid", "{}"}, {"solid", "{\"parts\":{\"a\":{\"op\":\"cut\"}}}"}, {"solid", "{\"parts\":{\"a\":{},\"b\":{\"size\":[3,3,3],\"at\":[0,-1,0],\"op\":\"cut\"}}}"}, {"nada", "{}"}, {"rock", "{"}};
    for (size_t i = 0; i < sizeof B / sizeof *B; i++) { StAsk a = {.id = "x", .kind = B[i][0], .spec = B[i][1], .out = "/dev/null"}; T(!geo_make(&a, &g) && g.error[0] && g.next[0], "pedido ruim %zu aceito", i) printf("  %s -> %s\n", g.error, g.next); }
}
#endif
