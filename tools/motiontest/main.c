/* ---------- tools/motiontest/main.c: colisao, movimento e marchas contra casos com resposta conhecida ----------
 * Cada caso compara com uma conta fechada (geometria, cinematica, Coulomb) ou com um segundo metodo independente
 * (forca bruta, SAT contra EPA, ida e volta da cinematica). Com uma pasta no argumento, grava os .glb la. */
#include "body/all.c"
#include <unistd.h>
static int g_n, g_bad;
static void ok(int c, const char *fmt, ...) {
    g_n++; if (c) return;
    g_bad++; va_list a; va_start(a, fmt); printf("FAIL "); vprintf(fmt, a); printf("\n"); va_end(a);
}
static void near(double a, double b, double tol, const char *what) { ok(fabs(a - b) <= tol, "%s: got %.9g, expected %.9g (tol %.2g)", what, a, b, tol); }
static MoX rx(double r) { MoX x; x.p = mo_rv(r); x.q = mo_rq(); return x; }

static void t_broad(void) {
    enum { N = 700 }; static MoBB bb[N]; static int leaf[N]; MoTree t; mo_tree_init(&t, 0.05); g_mo_seed = 11;
    for (int i = 0; i < N; i++) { const MoV c = mo_rv(10), e = mo_v(mo_rr(.05, .8), mo_rr(.05, .8), mo_rr(.05, .8)); bb[i].lo = mo_sub(c, e); bb[i].hi = mo_add(c, e); leaf[i] = mo_tree_add(&t, bb[i], i); }
    for (int round = 0; round < 6; round++) {
        MoPairs a = {0}, b = {0}, c = {0};
        for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) if (mo_bb_hit(bb[i], bb[j])) mo_pair(&a, i, j);
        mo_sap(bb, N, &b); qsort(b.v, (size_t)b.n, sizeof *b.v, mo_pair_cmp);
        ok(a.n == b.n && !memcmp(a.v, b.v, (size_t)a.n * sizeof *a.v), "sweep and prune: %d pairs, brute force %d", b.n, a.n);
        mo_tree_pairs(&t, &c); int k = 0;      /* a arvore tem folga: filtra e compara */
        for (int i = 0; i < c.n; i++) if (mo_bb_hit(bb[c.v[i].a], bb[c.v[i].b])) c.v[k++] = c.v[i];
        qsort(c.v, (size_t)k, sizeof *c.v, mo_pair_cmp);
        ok(a.n == k && !memcmp(a.v, c.v, (size_t)a.n * sizeof *a.v), "tree: %d pairs, brute force %d", k, a.n);
        ok(t.v[t.root].height <= 20, "tree height %d", t.v[t.root].height);
        free(a.v); free(b.v); free(c.v);
        for (int i = 0; i < N; i++) { const MoV d = mo_rv(0.4); bb[i].lo = mo_add(bb[i].lo, d); bb[i].hi = mo_add(bb[i].hi, d); mo_tree_move(&t, leaf[i], bb[i]); }
        for (int i = 0; i < 40; i++) { const int j = (int)(mo_rand() * N); mo_tree_del(&t, leaf[j]); leaf[j] = mo_tree_add(&t, bb[j], j); }
    }
    mo_tree_free(&t);
}
static void t_narrow(void) {
    g_mo_seed = 21; MoShape s1, s2; MoHit h;
    for (int i = 0; i < 3000; i++) {        /* esferas: distancia fechada, separadas ou nao */
        s1 = mo_sphere(mo_rr(.1, 1)); s2 = mo_sphere(mo_rr(.1, 1)); const MoX a = rx(2), b = rx(2); h = mo_collide(&s1, a, &s2, b);
        near(h.dist, mo_len(mo_sub(a.p, b.p)) - s1.r - s2.r, 1e-9, "sphere-sphere distance");
        ok(mo_dot(h.n, mo_sub(a.p, b.p)) > 0, "sphere-sphere normal side");
    }
    for (int i = 0; i < 3000; i++) {        /* ponto a caixa: conta por eixo */
        const MoV e = mo_v(mo_rr(.1, 1), mo_rr(.1, 1), mo_rr(.1, 1)); s1 = mo_sphere(mo_rr(.05, .5)); s2 = mo_box(e.x, e.y, e.z); const MoX a = rx(2.5), b = rx(1);
        const MoV l = mo_xinv(b, a.p), q = mo_v(fmax(fabs(l.x) - e.x, 0), fmax(fabs(l.y) - e.y, 0), fmax(fabs(l.z) - e.z, 0)); double d = mo_len(q);
        if (d == 0) d = -fmin(e.x - fabs(l.x), fmin(e.y - fabs(l.y), e.z - fabs(l.z)));
        h = mo_collide(&s1, a, &s2, b); near(h.dist, d - s1.r, 1e-8, "sphere-box distance");
        near(mo_dot(mo_sub(h.pa, h.pb), h.n), h.dist, 1e-8, "witness points");
    }
    for (int i = 0; i < 2000; i++) {        /* capsulas: segmento a segmento por busca fina (convexa) */
        s1 = mo_capsule(.2, mo_rr(.1, 1)); s2 = mo_capsule(.3, mo_rr(.1, 1)); const MoX a = rx(2), b = rx(2); double best = MO_INF;
        double lo = -s1.h, hi = s1.h;
        for (int k = 0; k < 200; k++) {
            const double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3; double f[2];
            for (int z = 0; z < 2; z++) { const MoV p = mo_xinv(b, mo_xp(a, mo_v(0, z ? m2 : m1, 0))); f[z] = hypot(hypot(p.x, p.z), fmax(fabs(p.y) - s2.h, 0)); }
            if (f[0] < f[1]) hi = m2; else lo = m1;
            best = fmin(best, fmin(f[0], f[1]));
        }
        if (best < 1e-4) continue;
        h = mo_collide(&s1, a, &s2, b); near(h.dist, best - .5, 1e-6, "capsule-capsule distance");
    }
    int over = 0, multi = 0;
    for (int i = 0; i < 20000; i++) {       /* caixas: SAT e GJK/EPA sao metodos independentes */
        const MoV e = mo_v(mo_rr(.1, 1), mo_rr(.1, 1), mo_rr(.1, 1)), f = mo_v(mo_rr(.1, 1), mo_rr(.1, 1), mo_rr(.1, 1)); s1 = mo_box(e.x, e.y, e.z); s2 = mo_box(f.x, f.y, f.z);
        const MoX a = rx(1), b = rx(1); MoManifold m; const int hit = mo_sat_box(e, a, f, b, &m); h = mo_collide(&s1, a, &s2, b);
        ok(hit == (h.dist < 0) || fabs(h.dist) < 1e-7, "box-box: SAT %d, GJK distance %g", hit, h.dist);
        if (!hit) continue;
        over++; multi += m.count > 1; ok(m.pen >= -h.dist - 1e-7 && m.pen <= -h.dist * 1.002 + 1e-7, "box-box depth: SAT %.9g, EPA %.9g", m.pen, -h.dist);
        MoX a2 = a; a2.p = mo_mad(a.p, h.n, -h.dist + 1e-6); const MoHit h2 = mo_collide(&s1, a2, &s2, b);
        ok(h2.dist > -1e-7 && h2.dist < 3e-6, "EPA push separates: left %g", h2.dist);
        for (int k = 0; k < m.count; k++) { const MoV p = mo_xinv(a, m.p[k]), q = mo_xinv(b, m.p[k]); const double z = m.depth[k] / 2 + 1e-6; ok(fabs(p.x) <= e.x + z && fabs(p.y) <= e.y + z && fabs(p.z) <= e.z + z && fabs(q.x) <= f.x + z && fabs(q.y) <= f.y + z && fabs(q.z) <= f.z + z, "contact point outside a box"); }
    }
    ok(over > 5000 && multi > 1000, "too few overlaps tested: %d, %d with a face", over, multi);
    { MoManifold m; mo_sat_box(mo_v(.5, .5, .5), mo_xat(mo_v(0, .99, 0)), mo_v(.5, .5, .5), mo_xat(mo_v(0, 0, 0)), &m); ok(m.count == 4 && m.n.y > .999, "stacked boxes: %d contacts", m.count); near(m.pen, .01, 1e-12, "stacked boxes depth"); }
    { s1 = mo_sphere(.5); h = mo_collide(&s1, mo_xat(mo_v(0, 0, 0)), &s1, mo_xat(mo_v(0, 0, 0))); near(h.dist, -1, 1e-9, "same centre"); near(mo_len(h.n), 1, 1e-9, "same centre normal"); }
    { s1 = mo_capsule(.1, 1); s2 = s1; MoX b = mo_xat(mo_v(0, 0, 0)); b.q = mo_qaxis(mo_v(0, 0, 1), MO_PI / 2); h = mo_collide(&s1, mo_xat(mo_v(0, 0, 0)), &s2, b); near(h.dist, -.2, 1e-9, "crossed capsules"); near(fabs(h.n.z), 1, 1e-9, "crossed capsules normal"); }
}
static void t_sweep(void) {
    g_mo_seed = 31; int hits = 0;
    for (int i = 0; i < 40000; i++) {        /* esferas: raiz da equacao do segundo grau */
        const MoShape a = mo_sphere(mo_rr(.1, .6)), b = mo_sphere(mo_rr(.1, .6)); const MoV p = mo_rv(3), q = mo_rv(3), d = mo_rv(6), o = mo_sub(p, q); const double R = a.r + b.r;
        if (mo_len(o) < R + .01) continue;
        const double A = mo_len2(d), B = mo_dot(o, d), C = mo_len2(o) - R * R, D = B * B - A * C; double t = D > 0 ? (-B - sqrt(D)) / A : -1; const int want = D > 0 && t >= 0 && t <= 1;
        if (fabs(D) < 1e-2 * A || fabs(t - 1) < 1e-4) continue;      /* raspao: a resposta depende da tolerancia */
        MoCast c; const int got = mo_sweep(&a, mo_xat(p), d, &b, mo_xat(q), &c); ok(got == want, "sphere sweep hit %d, expected %d", got, want);
        if (got && want) { hits++; near(c.t, t, 2e-6 / fabs(mo_dot(d, c.n)) + 1e-9, "sphere sweep time"); ok(c.t <= t, "sweep went past the touch"); }
    }
    ok(hits > 200, "too few sweep hits: %d", hits);
    /* bala: 300 m/s, parede de 2 cm, quadro de 1/60 s: o teste por quadro nao ve, a varredura ve */
    const MoShape bul = mo_sphere(.005), wall = mo_box(1, 1, .01); const MoV d = mo_v(0, 0, 5); MoCast c;
    ok(mo_collide(&bul, mo_xat(mo_v(0, 0, -2.5)), &wall, mo_xat(mo_v(0, 0, 0))).dist > 0 && mo_collide(&bul, mo_xat(mo_v(0, 0, 2.5)), &wall, mo_xat(mo_v(0, 0, 0))).dist > 0, "bullet: discrete test must miss");
    ok(mo_sweep(&bul, mo_xat(mo_v(0, 0, -2.5)), d, &wall, mo_xat(mo_v(0, 0, 0)), &c), "bullet: sweep must hit"); near(c.t, (2.5 - .015) / 5, 1e-6, "bullet time"); near(c.n.z, -1, 1e-9, "bullet normal");
    /* barra girando sobre o centro: a ponta alcanca o piso quando sen(a) L = h */
    const MoShape bar = mo_box(1, .001, .001), fl = mo_box(5, .5, 5); ok(mo_toi(&bar, mo_xat(mo_v(0, .5, 0)), mo_v(0, 0, 0), mo_v(0, 0, 2), &fl, mo_xat(mo_v(0, -.5, 0)), 3, &c), "spinning bar must hit");
    near(c.t, asin(.5) / 2, 2e-3, "spinning bar time");
    MoWorld w; mo_world_init(&w); mo_world_ground(&w, "slope:30", -5, 20, 0, 0); MoTrace t;
    ok(mo_world_ray(&w, mo_v(0, 10, 3), mo_v(0, -20, 0), &t), "ray on the ramp"); near(t.p.y, 3 * tan(30 * MO_DEG), 1e-9, "ray height"); near(t.n.y, cos(30 * MO_DEG), 1e-9, "ray normal"); mo_world_free(&w);
}
static void t_rigid(void) {
    const int def = mo_surf("default"); const double mus = g_mo_surf[def].mus, muk = g_mo_surf[def].muk, dt = 1 / 60.0; MoSim s;
    const double an[4] = {20, 33, 37, 45};          /* tan do angulo critico = 0,70: 34,99 graus */
    for (int i = 0; i < 4; i++) {
        const MoQ q = mo_qaxis(mo_v(1, 0, 0), an[i] * MO_DEG); mo_sim_init(&s);
        mo_sim_add(&s, mo_box(5, .5, 50), mo_rot(q, mo_v(0, -.5, 0)), q, 0, def); const int b = mo_sim_add(&s, mo_box(.5, .25, .5), mo_rot(q, mo_v(0, .25, 0)), q, 10, def);
        const MoV p0 = s.b[b].x.p; for (int k = 0; k < 60; k++) mo_sim_step(&s, dt);
        const double run = mo_len(mo_sub(s.b[b].x.p, p0)), a = mo_slope_accel(an[i] * MO_DEG, mus, muk); char n[64]; snprintf(n, sizeof n, "box on a %g degree ramp", an[i]); near(run, a / 2, .015 + .02 * a / 2, n); mo_sim_free(&s);
    }
    mo_sim_init(&s); mo_sim_add(&s, mo_box(50, .5, 50), mo_v(0, -.5, 0), mo_qid, 0, def); int b = mo_sim_add(&s, mo_box(.5, .2, .5), mo_v(0, .2, 0), mo_qid, 10, def); s.b[b].v.z = 5;
    for (int k = 0; k < 180; k++) mo_sim_step(&s, dt);
    near(s.b[b].x.p.z, mo_stop_distance(5, muk), .04, "stopping distance"); near(mo_len(s.b[b].v), 0, 1e-3, "at rest"); mo_sim_free(&s);
    /* quique: v' = e v, altura e^2 h */
    const int rub = mo_surf("rubber"); mo_sim_init(&s); s.sub = 16; mo_sim_add(&s, mo_box(5, .5, 5), mo_v(0, -.5, 0), mo_qid, 0, rub); b = mo_sim_add(&s, mo_sphere(.1), mo_v(0, 1.1, 0), mo_qid, 1, rub);
    double top = 0; int down = 0; for (int k = 0; k < 90; k++) { mo_sim_step(&s, dt); if (s.b[b].v.y > 0) down = 1; if (down) top = fmax(top, s.b[b].x.p.y - .1); }
    near(top, .75 * .75, .03, "bounce height"); mo_sim_free(&s);
    /* pilha de 5 caixas parada por 5 s */
    mo_sim_init(&s); mo_sim_add(&s, mo_box(5, .5, 5), mo_v(0, -.5, 0), mo_qid, 0, def); for (int k = 0; k < 5; k++) mo_sim_add(&s, mo_box(.25, .25, .25), mo_v(0, .25 + .5 * k, 0), mo_qid, 5, def);
    for (int k = 0; k < 300; k++) mo_sim_step(&s, dt);
    near(s.b[5].x.p.y, 2.25, .02, "stack height"); near(hypot(s.b[5].x.p.x, s.b[5].x.p.z), 0, .02, "stack drift"); mo_sim_free(&s);
    /* choque no vazio: momento linear conservado */
    mo_sim_init(&s); s.g = 0; mo_sim_add(&s, mo_sphere(.5), mo_v(-1, 0, 0), mo_qid, 2, def); mo_sim_add(&s, mo_sphere(.5), mo_v(1, .3, 0), mo_qid, 3, def); s.b[0].v.x = 4; for (int k = 0; k < 60; k++) mo_sim_step(&s, dt);
    near(2 * s.b[0].v.x + 3 * s.b[1].v.x, 8, 1e-9, "momentum x"); near(2 * s.b[0].v.y + 3 * s.b[1].v.y, 0, 1e-9, "momentum y"); ok(s.b[1].v.x > .5, "no collision"); mo_sim_free(&s);
    for (int k = 0; k < 2; k++) {        /* bala contra parede fina: sem e com varredura */
        mo_sim_init(&s); s.g = 0; mo_sim_add(&s, mo_box(1, 1, .01), mo_v(0, 0, 0), mo_qid, 0, def); b = mo_sim_add(&s, mo_sphere(.005), mo_v(0, 0, -1.03), mo_qid, .01, def); s.b[b].v.z = 300; s.b[b].bullet = k;
        mo_sim_step(&s, dt); mo_sim_step(&s, dt); ok((s.b[b].x.p.z < 0) == k, "bullet flag %d ended at %g", k, s.b[b].x.p.z); mo_sim_free(&s);
    }
}
static double walk(MoWorld *w, MoChar *c, MoV wish, double secs) { const double x = c->pos.z; for (int i = 0; i < (int)(secs * 60 + .5); i++) mo_char_move(c, w, wish, 0, 1 / 60.0); return c->pos.z - x; }
static void t_char(void) {
    MoWorld w; MoChar c; const MoV f = mo_v(0, 0, 1); char sp[48];
    mo_world_init(&w); mo_world_ground(&w, "flat", -5, 60, 0, mo_surf("concrete")); mo_char_init(&c, mo_v(0, .01, 0)); walk(&w, &c, mo_v(0, 0, 0), .2);
    ok(c.ground, "standing on flat ground"); walk(&w, &c, f, 1); near(walk(&w, &c, f, 2), 8, 1e-6, "flat speed"); near(c.pos.y, c.gap, 1e-6, "flat height");
    walk(&w, &c, mo_v(0, 0, 0), 1); near(mo_len(c.vel), 0, 1e-9, "stops");
    { double y0 = c.pos.y, top = 0, t = 0; mo_char_move(&c, &w, mo_v(0, 0, 0), 1, 1 / 60.0); while (!c.ground && t < 3) { top = fmax(top, c.pos.y - y0); mo_char_move(&c, &w, mo_v(0, 0, 0), 0, 1 / 60.0); t += 1 / 60.0; } near(top, c.jump * c.jump / (2 * MO_G), .002, "jump height"); near(t, 2 * c.jump / MO_G, .034, "jump time"); }
    mo_world_free(&w);
    const double an[6] = {10, 30, 40, 46, 60, -30};
    for (int i = 0; i < 6; i++) {
        mo_world_init(&w); snprintf(sp, sizeof sp, "slope:%g", an[i]); mo_world_ground(&w, sp, -5, 60, 2, mo_surf("concrete")); g_mo_seed = 1; mo_char_init(&c, mo_v(0, .01, 0)); c.sole = mo_surf("rubber"); walk(&w, &c, f, 1.5);
        const double z0 = c.pos.z, y0 = c.pos.y, d = walk(&w, &c, f, 1);
        if (an[i] < 45) { near(d, 4, .02, sp); near(c.pos.y - y0, d * tan(an[i] * MO_DEG), .01, sp); ok(c.ground, "%s: left the ground", sp); } else ok(c.pos.z < 2.2 && c.pos.y < .2 && z0 < 2.2, "%s: climbed to z %g y %g", sp, c.pos.z, c.pos.y);
        mo_world_free(&w);
    }
    const double st[4] = {.17, .34, .36, .8};
    for (int i = 0; i < 4; i++) {        /* degrau maximo 0,35 */
        mo_world_init(&w); snprintf(sp, sizeof sp, "stairs:%gx%g", st[i], i == 0 ? .29 : 1.0); mo_world_ground(&w, sp, -5, 30, 2, mo_surf("concrete")); mo_char_init(&c, mo_v(0, .01, 0)); walk(&w, &c, f, 3);
        if (i < 2) ok(c.pos.z > 6 && c.pos.y > 1 && c.ground, "%s: stopped at z %g y %g", sp, c.pos.z, c.pos.y); else ok(c.pos.z < 2 && c.pos.y < .05, "%s: climbed to z %g y %g", sp, c.pos.z, c.pos.y);
        if (i == 0) { int air = 0; for (int k = 0; k < 90; k++) { mo_char_move(&c, &w, mo_v(0, 0, -1), 0, 1 / 60.0); air += !c.ground; } ok(!air, "going down stairs: %d frames in the air", air); }
        mo_world_free(&w);
    }
    /* parede a 30 graus do movimento: desliza com v cos(30) */
    mo_world_init(&w); mo_world_ground(&w, "flat", -50, 80, 0, mo_surf("concrete")); { MoX x = mo_xat(mo_v(1.2, 1, 5)); x.q = mo_qaxis(mo_v(0, 1, 0), -30 * MO_DEG); mo_world_add(&w, mo_box(.1, 2, 40), x, 0); }
    mo_char_init(&c, mo_v(0, .01, 0)); c.pos.x = 0; walk(&w, &c, f, 3); { const MoV p0 = c.pos; walk(&w, &c, f, 1); const MoV d = mo_sub(c.pos, p0); ok(mo_len(d) > .5 && fabs(atan2(-d.x, d.z) - 30 * MO_DEG) < .01, "wall slide: direction %g, length %g", atan2(-d.x, d.z) / MO_DEG, mo_len(d)); }
    mo_world_free(&w);
    /* gelo: a frenagem e limitada pelo atrito dinamico medio com a sola */
    mo_world_init(&w); mo_world_ground(&w, "flat", -5, 200, 0, mo_surf("ice")); mo_char_init(&c, mo_v(0, .002, 0)); c.ground = 1; mo_char_move(&c, &w, mo_v(0, 0, 0), 0, 1 / 60.0); c.sole = mo_surf("ice"); c.vel = mo_v(0, 0, 3); walk(&w, &c, mo_v(0, 0, 0), 20);
    near(c.pos.z, mo_stop_distance(3, g_mo_surf[mo_surf("ice")].muk), .1, "ice stop"); mo_world_free(&w);
    /* caixas ao acaso: nunca termina dentro de nada, nem a 60 m/s */
    g_mo_seed = 41; double worst = 0;
    for (int r = 0; r < 12; r++) {
        mo_world_init(&w); mo_world_add(&w, mo_box(30, .5, 30), mo_xat(mo_v(0, -.5, 0)), 0);
        for (int i = 0; i < 4; i++) mo_world_add(&w, i < 2 ? mo_box(.5, 500, 30) : mo_box(30, 500, .5), mo_xat(i < 2 ? mo_v(i ? 10 : -10, 400, 0) : mo_v(0, 400, i == 2 ? 10 : -10)), 0);      /* altos: a 60 m/s uma caixa inclinada joga para cima */
        for (int i = 0; i < 60; i++) { MoX x; x.p = mo_v(mo_rr(-9, 9), mo_rr(0, 1.5), mo_rr(-9, 9)); if (hypot(x.p.x, x.p.z) < 2) continue; x.q = r & 1 ? mo_rq() : mo_qaxis(mo_v(0, 1, 0), mo_rr(0, 3)); mo_world_add(&w, mo_box(mo_rr(.1, 1), mo_rr(.1, 1), mo_rr(.1, 1)), x, 0); }
        mo_char_init(&c, mo_v(0, .1, 0)); if (r > 7) c.speed = 60, c.accel = 1000;
        for (int k = 0; k < 900; k++) {
            const double t = k / 90 * 2.4; mo_char_move(&c, &w, mo_v(sin(t), 0, cos(t)), k % 97 == 0, 1 / 60.0); const MoShape cs = mo_char_shape(&c); MoHit h;
            if (mo_world_deepest(&w, &cs, mo_char_x(&c, c.pos), 0, &h) >= 0) worst = fmin(worst, h.dist);
        }
        ok(fabs(c.pos.x) < 10 && fabs(c.pos.z) < 10 && c.pos.y > -.01 && c.pos.y < 400, "random boxes %d: escaped to %g %g %g", r, c.pos.x, c.pos.y, c.pos.z); mo_world_free(&w);
    }
    ok(worst > -.02, "random boxes: penetration %g", worst);
}
static void t_ik(void) {
    g_mo_seed = 51;
    for (int i = 0; i < 3000; i++) {
        const MoV a = mo_rv(1); MoV t = mo_add(a, mo_mul(mo_norm(mo_rv(1)), mo_rr(.35, .85))); const MoV t0 = t, k = mo_ik2(a, &t, .5, .4, mo_v(0, 0, 1), NULL);
        near(mo_len(mo_sub(k, a)), .5, 1e-9, "upper length"); near(mo_len(mo_sub(t, k)), .4, 1e-9, "lower length"); near(mo_len(mo_sub(t, t0)), 0, 1e-9, "target reached");
        ok(mo_dot(mo_sub(k, mo_lerp(a, t, .5)), mo_v(0, 0, 1)) > -1e-9 || fabs(mo_norm(mo_sub(t, a)).z) > .2, "knee side");
        MoV p[5]; for (int j = 0; j < 5; j++) p[j] = mo_v(.01 * j * j, .3 * j, 0);
        double l[4]; for (int j = 0; j < 4; j++) l[j] = mo_len(mo_sub(p[j + 1], p[j]));
        const MoV g = mo_mul(mo_norm(mo_rv(1)), mo_rr(.2, 1.1)); if (mo_norm(g).y < -.95) continue;
        near(mo_fabrik(p, 5, g, 1e-6, 500), 0, 1e-5, "FABRIK target"); for (int j = 0; j < 4; j++) near(mo_len(mo_sub(p[j + 1], p[j])), l[j], 1e-9, "FABRIK length");
    }
}
/* o corpo que o modulo de anatomia entregaria: aqui, montado das nossas tabelas, com outra escala e dedos a mais */
static void fake_body(AnBody *b, const MoSkel *s) {
    memset(b, 0, sizeof *b); b->par.species = s->cre; b->mass = s->mass; b->nb = s->n;
    for (int i = 0; i < s->n; i++) {
        AnBone *o = &b->bone[i]; snprintf(o->name, sizeof o->name, "%s", s->b[i].name); snprintf(o->role, sizeof o->role, "%s", s->b[i].role); o->parent = s->b[i].parent;
        const MoV h = s->b[i].p, t = s->b[i].tail; o->head[0] = (float)h.x; o->head[1] = (float)h.y; o->head[2] = (float)h.z; o->tail[0] = (float)t.x; o->tail[1] = (float)t.y; o->tail[2] = (float)t.z; o->radius = (float)s->b[i].r0;
        for (int k = 0; k < 3; k++) { const MoV c = mo_rot(s->b[i].rest, mo_v(k == 0, k == 1, k == 2)); o->rot[3 * k] = (float)c.x; o->rot[3 * k + 1] = (float)c.y; o->rot[3 * k + 2] = (float)c.z; }
    }
}
static void t_gait_one(const MoSkel *s, const char *name, double speed, int show) {
    MoGait g; char w[80]; snprintf(w, sizeof w, "%s %s", g_mo_cre[s->cre].name, name); if (!mo_gait_init(&g, s, name, speed)) { ok(0, "%s: missing", w); return; }
    double slip = 0, under = 0, miss = 0, F = 0, bone = 0, ylo = 1e9, yhi = -1e9; MoV held[4]; int was[4] = {0}, air = 0; enum { N = 1000 };
    for (int k = 0; k <= 2 * N; k++) {
        const double ph = (double)k / N, t = ph * g.T; MoPose p; MoX x[MO_MAXB]; miss = fmax(miss, mo_gait_pose(&g, ph, &p)); mo_pose_world(s, &p, x); int down = 0;
        ylo = fmin(ylo, p.pelp.y); yhi = fmax(yhi, p.pelp.y);
        for (int i = 0; i < s->nl; i++) {
            const MoLeg *l = &s->leg[i]; const MoFoot f = mo_gait_foot(&g, i, ph); down += f.down; const MoV b = x[l->toe].p;
            /* ponto de apoio: calcanhar com a ponta erguida, senao a junta dos dedos */
            MoV c = l->plant && f.pitch < 0 ? mo_xp(x[l->meta], mo_sub(l->heel, s->b[l->meta].p)) : b; const int kind = f.down ? (l->plant && f.pitch < 0 ? 1 : 2) : 0; c.z += g.speed * t;
            if (kind && was[i] == kind) slip = fmax(slip, mo_len(mo_sub(c, held[i])));
            if (kind != was[i]) held[i] = c;
            was[i] = kind; under = fmin(under, fmin(b.y - s->b[l->toe].p.y, mo_bone_tail(s, x, l->toe).y));
            if (k < N) F += (s->nl == 4 ? (l->front ? .3 : .2) : .5) * mo_grf(mo_frac(ph - g.d.ph[i]), g.duty, g.d.q) / N;
        }
        if (k < N) air += !down;
        for (int i = 1; i < s->n; i++) if (s->b[i].parent > 0) bone = fmax(bone, fabs(mo_len(mo_sub(x[i].p, x[s->b[i].parent].p)) - mo_len(mo_sub(s->b[i].p, s->b[s->b[i].parent].p))));
    }
    const double h = s->hip; ok(slip < 2e-3 * h, "%s: planted foot slips %g m", w, slip); ok(under > -2e-3 * h, "%s: foot below the ground %g m", w, under); ok(miss < 1e-3 * h, "%s: leg too short by %g m", w, miss);
    near(F, 1, 1e-3, "mean ground force over body weight"); ok(bone < 1e-9, "%s: bone changed length by %g", w, bone); ok(yhi - ylo < .2 * h, "%s: hip moves %g m", w, yhi - ylo);
    ok(g.crouch < .3 * h, "%s: crouch %g of hip %g", w, g.crouch, h);
    if (!strcmp(name, "walk")) ok(!air, "%s: walk has a flight phase", w);
    if (strstr("run trot gallop canter", name)) ok(air > 0, "%s: no flight phase", w);
    MoPose a, b; mo_gait_pose(&g, 0, &a); mo_gait_pose(&g, 1, &b); double e = mo_len(mo_sub(a.pelp, b.pelp)); for (int i = 0; i < s->n; i++) e = fmax(e, 1 - fabs(mo_qdot(a.q[i], b.q[i]))); ok(e < 1e-9, "%s: loop does not close, %g", w, e);
    /* no ar, o centro do corpo cai com g: segunda diferenca da altura integrada */
    if (air > N / 25) { int n = 0; double acc = 0; const double dt = g.T / MO_NPH; for (int k = 1; k < MO_NPH; k++) { int d = 0; for (int q = -2; q <= 2; q++) for (int i = 0; i < s->nl; i++) d += mo_frac((double)(k + q) / MO_NPH - g.d.ph[i]) < g.duty; if (!d) { acc += (g.y[k + 1] - 2 * g.y[k] + g.y[k - 1]) / (dt * dt); n++; } } if (n) near(acc / n, -MO_G, .1, "free fall in the flight phase"); }
    if (show) printf("  %-14s %5.2f m/s  Fr %5.2f  stride %5.2f m  %4.2f s  duty %.2f  crouch %4.1f%%  hip travel %4.1f cm  air %2.0f%%\n", w, g.speed, g.fr, g.stride, g.T, g.duty, 100 * g.crouch / h, 100 * (yhi - ylo), 100.0 * air / N);
}
static void t_gait(void) {
    static MoSkel s, s2; static AnBody body; static const char *const q[] = {"walk", "trot", "pace", "canter", "gallop"}, *const b[] = {"walk", "run", "hop"};
    for (int c = 0; c < MO_NCRE; c++) for (int k = 0; k < 3; k++) {
        mo_skel_init(&s, (MoCre)c, k == 0 ? 1 : k == 1 ? .4 : 2.5); ok(s.nl == (c == MO_HUMAN || c == MO_BIRD ? 2 : 4), "%s: parts missing", g_mo_cre[c].name);
        for (int i = 0; i < (s.nl == 4 ? 5 : 3); i++) t_gait_one(&s, s.nl == 4 ? q[i] : b[i], 0, k == 0);
        if (k) continue;
        t_gait_one(&s, "walk", .5 * sqrt(.2 * MO_G * s.hip), 0); t_gait_one(&s, "run", 1.5 * sqrt(2 * MO_G * s.hip), 0);
        fake_body(&body, &s); ok(mo_skel_from_body(&s2, &body), "%s: AnBody not accepted", g_mo_cre[c].name); t_gait_one(&s2, "walk", 0, 0); t_gait_one(&s2, "run", 0, 0);
        double e = 0; for (int i = 0; i < s.n; i++) e = fmax(e, 1 - fabs(mo_qdot(s.b[i].rest, s2.b[i].rest))); ok(e < 1e-6, "%s: rest axes %g", g_mo_cre[c].name, e);
        for (int i = 0; i < 6; i++) {
            const MoKeyClip *kc = mo_key_find(&s, g_mo_std[i < 1 ? 0 : i + 2]); if (!kc) { ok(0, "%s: missing %s", g_mo_cre[c].name, g_mo_std[i < 1 ? 0 : i + 2]); continue; }
            double low = 1e9, jump = 0; MoPose p, last = {0}; for (int f = 0; f <= 240; f++) { mo_key_pose(&s, kc, kc->k[kc->n - 1].t * f / 240, &p); low = fmin(low, mo_pose_low(&s, &p)); if (f) for (int z = 1; z < s.n; z++) jump = fmax(jump, 2 * acos(fmin(1, fabs(mo_qdot(p.q[z], last.q[z]))))); last = p; }
            ok(low > -.03 * s.hip, "%s %s: %g m below the ground", g_mo_cre[c].name, kc->name, low); ok(jump < 25 * MO_DEG, "%s %s: a bone jumps %g degrees in one step", g_mo_cre[c].name, kc->name, jump / MO_DEG);
        }
        if (c == MO_BIRD) { MoFly f; mo_fly_init(&f, &s); printf("  bird fly: span %.2f m, area %.3f m2, %.1f beats/s, %.1f m/s, amplitude %.0f degrees\n", f.span, f.area, f.freq, f.speed, f.amp / MO_DEG); near(.5 * 1.225 * f.speed * f.speed * f.area * .5, s.mass * MO_G, 1e-9, "lift equals weight"); near(f.freq * f.span * sin(f.amp) / f.speed, .25, 1e-6, "Strouhal number"); }
    }
    /* pes no terreno: rampa e escada */
    mo_skel_init(&s, MO_HUMAN, 1); static MoSkel dog; mo_skel_init(&dog, MO_DOG, 1); const char *const gr[3] = {"slope:12", "waves:0.12x3", "stairs:0.12x0.6"};
    for (int m = 0; m < 2; m++) for (int k = 0; k < 3; k++) {
        const MoSkel *z = m ? &dog : &s; MoWorld w; mo_world_init(&w); mo_world_ground(&w, gr[k], -5, 40, 0, 0); MoGait g; mo_gait_init(&g, z, "walk", 0); double off = 0;
        for (int i = 0; i < 400; i++) {
            const double t = i / 60.0; MoPose p; mo_gait_pose(&g, t / g.T, &p); MoTrace r; const double at = g.speed * t; mo_world_ray(&w, mo_v(0, 50, at), mo_v(0, -100, 0), &r);
            const MoX me = mo_xat(mo_v(0, r.p.y, at)); mo_foot_ik(z, &p, &w, me, .6, 40 * MO_DEG); MoX x[MO_MAXB]; mo_pose_world(z, &p, x);
            for (int j = 0; j < z->nl; j++) if (mo_gait_foot(&g, j, t / g.T).down && mo_gait_foot(&g, j, t / g.T).pitch >= 0) { const MoV b2 = mo_xp(me, x[z->leg[j].toe].p); mo_world_ray(&w, mo_add(b2, mo_v(0, 1, 0)), mo_v(0, -3, 0), &r); off = fmax(off, fabs(mo_dot(mo_sub(b2, r.p), r.n) - z->b[z->leg[j].toe].p.y)); }
        }
        ok(off < .02 * z->hip, "%s feet on %s: %g m off", g_mo_cre[z->cre].name, gr[k], off); mo_world_free(&w);
    }
}
static void t_maker(const char *dir) {
    static const char *const kinds[] = {"human_rig", "dog_rig", "cat_rig", "horse_rig", "bird_rig"}, *const extra[] = {"", ",\"trot\",\"pace\",\"canter\",\"gallop\"", ",\"trot\",\"gallop\"", ",\"trot\",\"canter\",\"gallop\"", ",\"hop\",\"fly\",\"glide\""};
    char tmp[] = "/tmp/motiontestXXXXXX"; if (!dir) dir = mkdtemp(tmp);
    if (!dir) { ok(0, "no temporary folder"); return; }
    for (int i = 0; i < 5; i++) {
        char out[2][600], sp[300]; static char d[2][1 << 21]; size_t n[2] = {0, 0}; snprintf(sp, sizeof sp, "{\"kind\":\"%s\",\"color\":\"#8a6f55\",\"clips\":[\"idle\",\"walk\",\"run\",\"jump\",\"fall\",\"hit\",\"die\",\"attack\"%s]}", kinds[i], extra[i]);
        for (int k = 0; k < 2; k++) { snprintf(out[k], sizeof out[k], "%s/%s%s", dir, kinds[i], k ? ".again" : ".glb"); StAsk a = {"x", kinds[i], sp, out[k], {0, 0, 0}, 1, 20000}; StGot g; memset(&g, 0, sizeof g); ok(mo_make_body(&a, &g), "%s: %s; %s", kinds[i], g.error, g.next); if (!k) printf("  %s\n", g.note); FILE *f = fopen(out[k], "rb"); if (f) { n[k] = fread(d[k], 1, sizeof d[k], f); fclose(f); } unlink(k ? out[k] : ""); }
        ok(n[0] > 1000 && n[0] == n[1] && !memcmp(d[0], d[1], n[0]), "%s: the same request gives other bytes", kinds[i]);
        if (dir == tmp) unlink(out[0]);
    }
    static const char *const bad[] = {"{\"clips\":[\"swim\"]}", "{\"clips\":\"walk\"}", "{\"walk_speed\":\"fast\"}", "{\"color\":\"red\"}", "{\"clips\":[]}"};
    for (int i = 0; i < 5; i++) { StAsk a = {"x", "dog_rig", bad[i], "/nonexistent/x.glb", {0, 0, 0}, 1, 20000}; StGot g; memset(&g, 0, sizeof g); ok(!mo_make_body(&a, &g) && g.error[0] && g.next[0], "bad request accepted: %s", bad[i]); }
    { StAsk a = {"x", "dog_rig", "{}", "/nonexistent/x.glb", {0, 0, 0}, 1, 50}; StGot g; memset(&g, 0, sizeof g); ok(!mo_make_body(&a, &g) && strstr(g.next, "triangles"), "tiny budget accepted"); a.max_tris = 0; ok(!mo_make_body(&a, &g), "bad path accepted"); a.size[1] = 1000; ok(!mo_make_body(&a, &g) && strstr(g.error, "size"), "huge size accepted"); }
    if (dir == tmp) rmdir(tmp);
}
int main(int argc, char **argv) {
    #define T(f) do { const int b = g_bad, n = g_n; f; printf("%-10s %6d checks, %d failures\n", #f, g_n - n, g_bad - b); fflush(stdout); } while (0)
    T(t_broad()); T(t_narrow()); T(t_sweep()); T(t_rigid()); T(t_char()); T(t_ik()); T(t_gait()); T(t_maker(argc > 1 ? argv[1] : NULL));
    printf("motiontest: %d checks, %d failures\n", g_n, g_bad);
    return g_bad != 0;
}
