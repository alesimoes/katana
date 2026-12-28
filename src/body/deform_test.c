/* ---------- body/deform_test.c: casos simples conferiveis (so em tools/deformtest) ---------- */
static int g_bt_n, g_bt_f;
static void bt_ok(int ok, const char *fmt, ...) { char t[400]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap); g_bt_n++; g_bt_f += !ok; printf("%s %s\n", ok ? "ok  " : "FAIL", t); fflush(stdout); }
static double bt_sphere_f(void *u, BdV p) { return bv_dist(p, bv(0, 1, 0)) - *(double *)u; }
static BdMesh *bt_grid(int nx, int nz, double lx, double lz, BdV o) {
    BdMesh *m = BD_NEW(BdMesh, 1); m->n = (nx + 1) * (nz + 1); m->nt = 2 * nx * nz; m->p = BD_NEW(BdV, m->n); m->t = BD_NEW(int, 3 * m->nt); int k = 0;
    for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) m->p[j * (nx + 1) + i] = bv(o.x + lx * i / nx, o.y, o.z + lz * j / nz);
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1; const int q[2][6] = {{a, c, b, b, c, d}, {a, c, d, a, d, b}}; memcpy(m->t + k, q[(i + j) & 1], sizeof q[0]); k += 6; }
    return m;
}
static void bt_geometry(void) {
    BdV p[4], g[4], x[4]; double worst = 0; g_bd.rng = 7;
    for (int c = 0; c < 200; c++) {
        for (int i = 0; i < 4; i++) p[i] = bv(bd_rand(), bd_rand(), bd_rand()); p[1].x += 1; p[2].y += 1; p[3].y -= 1; bd_dihedral(p[0], p[1], p[2], p[3], g);
        for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) { BdV u[4], w[4]; memcpy(u, p, sizeof u); memcpy(w, p, sizeof w); *bv_at(u + i, k) += 1e-6; *bv_at(w + i, k) -= 1e-6; const double d = (bd_dihedral(u[0], u[1], u[2], u[3], x) - bd_dihedral(w[0], w[1], w[2], w[3], x)) / 2e-6, e = fabs(d - *bv_at(g + i, k)); if (e > worst) worst = e; }
    }
    bt_ok(worst < 1e-5, "gradiente do angulo entre faces contra diferenca finita: erro maximo %.2g", worst);
    double R = 0.3; BdMesh *s = bd_isosurface(bt_sphere_f, &R, bv(-.3, .7, -.3), bv(.3, 1.3, .3), 0.02); bd_mesh_update(s); int open = 0; for (int i = 0; i < 3 * s->nt; i++) open += s->adj[i] < 0; const double v = bd_volume(s, s->p), ex = 4 * BD_PI / 3 * R * R * R;
    bt_ok(!open && fabs(v / ex - 1) < 0.01, "esfera poligonizada: %d arestas abertas, volume %.4f do exato (positivo: faces para fora)", open, v / ex);
    BdBvh *b = bd_bvh_new(s); double e = 0; int sg = 0; for (int i = 0; i < 4000; i++) { const BdV q = bv(bd_rand() - .5, bd_rand() + .5, bd_rand() - .5); const double d = bt_sphere_f(&R, q); BdHit h; if (!bd_nearest(b, q, 2, &h)) { sg++; continue; } if (fabs(d - h.d) > e) e = fabs(d - h.d); }
    bt_ok(!sg && e < 0.0008, "distancia com sinal contra a formula da esfera: erro maximo %.5f m em 4000 pontos", e);
}
static void bt_skin(void) {      /* tubo de raio 5 cm com uma junta no meio, torcido */
    BdRig r; memset(&r, 0, sizeof r); BdM jm[2]; BdQ jq[2]; r.jm = jm; r.jq = jq; BdMesh m; memset(&m, 0, sizeof m); BdV p = bv(0.05, 0, 0), o; int jt[BD_K] = {0, 1}; double w[BD_K] = {0.5, 0.5}; m.n = 1; m.p = &p; m.jt = jt; m.w = w;
    for (int a = 90; a <= 170; a += 80) { jm[0] = bm_id(); jq[0] = bq(1, 0, 0, 0); jq[1] = bq_axis(bv(0, 1, 0), a * BD_PI / 180); jm[1] = bm_trs(bv(0, 0, 0), jq[1], bv(1, 1, 1)); bd_skin(&r, &m, 0, &o); const double l = bv_len(o) / 0.05; bd_skin(&r, &m, 1, &o); const double d = bv_len(o) / 0.05; bt_ok(fabs(l - cos(a * BD_PI / 360)) < 1e-9 && fabs(d - 1) < 1e-9, "torcao de %d graus: linear encolhe o raio para %.3f (cos %.3f), quaternio dual mantem %.6f", a, l, cos(a * BD_PI / 360), d); }
    const BdV c = bv(0.1, 0.2, 0.3); jq[1] = bq_axis(bv(1, 2, 0.5), 1.1); jm[1] = bm_trs(bv(1, 2, 3), jq[1], bv(1, 1, 1)); w[0] = 0; w[1] = 1; p = c; bd_skin(&r, &m, 1, &o); bt_ok(bv_dist(o, bm_pt(&jm[1], c)) < 1e-12, "quaternio dual com uma junta so = transformacao rigida"); jm[1] = bm_trs(bv(1, 2, 3), jq[1], bv(1.2, 1.2, 1.2)); bd_skin(&r, &m, 1, &o); bt_ok(bv_dist(o, bm_pt(&jm[1], c)) < 1e-9, "quaternio dual com escala na junta = matriz");
}
static void bt_soft(void) {
    double w = 0; for (int k = 0; k <= 10; k++) { const double L = 0.2 + 0.015 * k, r = bd_spindle(0.04, 0.3, L), v = 2.0 / 3 * BD_PI * r * r * L, v0 = 2.0 / 3 * BD_PI * 0.04 * 0.04 * 0.3; if (fabs(v / v0 - 1) > w) w = fabs(v / v0 - 1); } bt_ok(w < 1e-9, "volume do ventre do musculo com comprimento de 20 a 35 cm: desvio %.2g", w);
    const double t = 0.03, om = sqrt(BD_FAT_G / BD_FAT_RHO) / t; double x = 0.01, v = 0; int cr = 0; double t0 = 0, t1 = 0, px = x; for (int i = 1; i <= 4000; i++) { bd_osc(&x, &v, 0, om, 0.02, 0.001); if (px > 0 && x <= 0) { const double tc = (i - 1 + px / (px - x)) * 0.001; if (!cr++) t0 = tc; t1 = tc; } px = x; }
    const double f = (cr - 1) / (t1 - t0), fe = om * sqrt(1 - 0.0004) / (2 * BD_PI); bt_ok(fabs(f / fe - 1) < 1e-3, "gordura de 3 cm balanca a %.3f Hz (formula %.3f)", f, fe);
    x = v = 0; for (int i = 0; i < 4000; i++) bd_osc(&x, &v, 9.81, om, 0.25, 0.001); bt_ok(fabs(x / (BD_FAT_RHO * 9.81 * t * t / BD_FAT_G) - 1) < 1e-6, "e cede %.2f mm de lado sob o peso (rho g t^2 / G)", x * 1000);
}
static void bt_cloth_bend(void) {      /* tira em balanco: Peirce (1930), c^3 = B / w, c = L (cos(a/2) / (8 tan a))^(1/3) */
    static const char *fb[2] = {"cotton", "denim"};
    for (int k = 0; k < 2; k++) {
        BdFabric f = *bd_fabric(fb[k]); f.E = 20000; const double w = f.rho * 9.81, c = cbrt(f.B / w), L = 2.2 * c; const int n = 10; BdMesh *m = bt_grid(n + 2, 6, L * (n + 2) / n, L * 6 / n, bv(-2 * L / n, 1, 0)); BdCloth *q = bd_cloth_new(); q->air = 0; q->damp = 6; q->self = 0; bd_cloth_add(q, m, &f, 0);
        for (int i = 0; i < q->n; i++) if (q->x[i].x < 1e-9) q->im[i] = 0; bd_cloth_ready(q); q->nr = 0; for (int i = 0; i < 180; i++) bd_cloth_frame(q, NULL, 1 / 60.0, 240);
        const BdV tip = q->x[3 * (n + 3) + n + 2]; const double e = L / n / 2, a = atan2(1 - tip.y, tip.x + e), cm = (L + e) *       /* a dobradica do engaste vale por meia celula de cada lado */
            cbrt(cos(a / 2) / (8 * tan(a))), B = cm * cm * cm * w; bt_ok(fabs(B / f.B - 1) < 0.2, "tira de %s em balanco (%.1f cm): cai %.1f graus; rigidez medida pelo ensaio de Peirce %.3g N m, pedida %.3g", fb[k], L * 100, a * 180 / BD_PI, B, f.B);
    }
}
static void bt_cloth_friction(void) {  /* rampa: para se tan(angulo) < atrito, senao desce com g (sen - mu cos) */
    for (int k = 0; k < 2; k++) {
        const double ang = (k ? 35 : 20) * BD_PI / 180, mu = 0.5; BdMesh *r = bt_grid(4, 2, 4, 1, bv(-2, 0, -0.5)); for (int i = 0; i < r->n; i++) r->p[i] = bv(r->p[i].x * cos(ang), -r->p[i].x * sin(ang), r->p[i].z); BdCol *col = bd_col_new(r);
        BdFabric f = *bd_fabric("cotton"); f.mu = mu; BdMesh *m = bt_grid(5, 5, .2, .2, bv(-.1, 0, -.1)); for (int i = 0; i < m->n; i++) { const double x = m->p[i].x; m->p[i] = bv(x * cos(ang) + f.thick * sin(ang), -x * sin(ang) + f.thick * cos(ang), m->p[i].z); } BdCloth *q = bd_cloth_new(); q->air = q->damp = 0; q->self = 0; bd_cloth_add(q, m, &f, 0); bd_cloth_ready(q);
        const BdV a = q->x[14]; for (int i = 0; i < 30; i++) bd_cloth_frame(q, col, 1 / 60.0, 12); const double s = bv_dist(a, q->x[14]), ex = k ? 0.5 * 9.81 * (sin(ang) - mu * cos(ang)) * 0.25 : 0; bt_ok(k ? fabs(s / ex - 1) < 0.05 : s < 0.001, "pano em rampa de %d graus com atrito %.1f: andou %.4f m em 0,5 s (Coulomb: %.4f)", k ? 35 : 20, mu, s, ex);
    }
}
static void bt_cloth_sphere(void) {
    double R = 0.25; BdMesh *s = bd_isosurface(bt_sphere_f, &R, bv(-.25, .75, -.25), bv(.25, 1.25, .25), 0.03); BdCol *col = bd_col_new(s); const int n = 40; BdMesh *m = bt_grid(n, n, 1.1, 1.1, bv(-.55, 1.27, -.55)); BdCloth *q = bd_cloth_new(); bd_cloth_add(q, m, bd_fabric("cotton"), 0); bd_cloth_ready(q);
    const double t0 = bd_now(); int worst = 0; for (int i = 0; i < 180; i++) { bd_cloth_frame(q, col, 1 / 60.0, 12); const int c = bd_count_cross(q->t, q->nt, q->x, col->b); if (c > worst) worst = c; } double mean, mx, d = 1e9, vm = 0; bd_strain(q, &mean, &mx); for (int i = 0; i < q->n; i++) { const double x = bt_sphere_f(&R, q->x[i]), v = bv_len(q->v[i]); if (x < d) d = x; if (v > vm) vm = v; }
    bt_ok(!worst, "pano de 1,1 m sobre esfera: no pior dos 180 quadros, %d triangulos do pano cortam a esfera", worst); bt_ok(d > 0.0015, "menor distancia ate a esfera %.2f mm (espessura pedida %.1f)", d * 1000, bd_fabric("cotton")->thick * 1000);
    int hi = 0; for (int i = 0; i < q->ne; i++) hi += bv_dist(q->x[q->e[i].i], q->x[q->e[i].j]) > 1.05 * q->e[i].L; bt_ok(mean < 0.01 && hi < q->ne / 50, "alongamento medio %.2f%%, maximo %.2f%%, acima de 5%%: %d de %d arestas", mean * 100, mx * 100, hi, q->ne); bt_ok(q->x[n / 2 * (n + 1)].y < 1.0 && q->x[0].y < 0.85, "as pontas caem: meio do lado a %.2f m, canto a %.2f m (centro da esfera a 1 m)", q->x[n / 2 * (n + 1)].y, q->x[0].y); bt_ok(bd_self_cross(q->t, q->nt, q->x, q->n) <= q->nt / 100, "dobras: %d de %d triangulos se cruzam entre si; %.1f s de CPU, maior velocidade %.2f m/s", bd_self_cross(q->t, q->nt, q->x, q->n), q->nt, bd_now() - t0, vm);
}
static void bt_hair(void) {
    const double L = 0.03; BdHair *h = bd_hair_new(1, 10); bd_hair_strand(h, 0, bv(0, 1, 0), bv(1, 0, 0), L * 10 / 9, 0, 1); const BdM id = bm_id(); for (int i = 0; i < 3000; i++) bd_hair_substep(h, &id, bq(1, 0, 0, 0), NULL, 0, 1 / 2000.0);
    const double d = 1 - h->p[10].y, ex = BD_HAIR_ML * 9.81 * pow(L * (1 + 0.5 / 9), 4) / (8 * BD_HAIR_EI); bt_ok(fabs(d / ex - 1) < 0.2,        /* engaste no meio do primeiro trecho */
        "fio de cabelo de 3 cm em balanco: ponta cai %.3f mm (viga de Euler: %.3f)", d * 1000, ex * 1000);
    h = bd_hair_new(1, 20); bd_hair_strand(h, 0, bv(0, 1, 0), bv(1, 0, 0), 0.3, 0, 1); for (int i = 0; i < 6000; i++) bd_hair_substep(h, &id, bq(1, 0, 0, 0), NULL, 0, 1 / 1000.0); double len = 0; for (int i = 0; i < 20; i++) len += bv_dist(h->p[i], h->p[i + 1]); bt_ok(fabs(len / 0.3 - 1) < 0.01 && h->p[20].y < 0.76, "fio de 30 cm: comprimento %.4f m, ponta %.3f m abaixo da raiz", len, 1 - h->p[20].y);
}
static void bt_run(const char *name, void (*f)(void)) { g_bd.armed = 1; g_bd.t0 = bd_now(); if (setjmp(g_bd.jb)) bt_ok(0, "%s: %s", name, g_bd.err); else f(); g_bd.armed = 0; bd_free_all(); }
/* uma peca pelo contrato do estudio: deformtest make '<json>' saida.glb [triangulos] */
static int bt_make(const char *js, const char *out, long max) {
    char kind[24] = "dressed"; const char *k = strstr(js, "\"kind\""); if (k) sscanf(k, "\"kind\" : \"%23[a-z_]", kind); StAsk a; StGot g; memset(&a, 0, sizeof a); a.id = "test"; a.kind = kind; a.spec = js; a.out = out; a.max_tris = max; a.seed = 7;
    const double t = bd_now(); if (!(strstr("|dressed|cloth|", kind) ? bd_make : body_make)(&a, &g)) { printf("error: %s\nnext: %s\n", g.error, g.next); return 1; } printf("%s (%.1f s of CPU)\n", g.note, bd_now() - t); return 0;
}
