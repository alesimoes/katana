/* ---------- studio/vehicle/hull.c: a superficie-mae da carroceria ----------
 * Duas voltas e duas tampas: a volta de baixo (frente, lado, traseira) sobe por um perfil de alturas e recuos; a tampa de baixo e capo e porta-malas;
 * a volta de cima e a cabine de vidro; a tampa de cima e o teto. Na picape em cunha so ha a volta de baixo e uma tampa que faz tudo. */
enum { VT_RING = 1, VT_DECK, VT_GREEN, VT_ROOF };
#define VT(x) (1u << (x))
typedef struct { double yf, ym, yr, df, ds, dr, r; } VhGuide;      /* altura na frente, no meio e atras; recuo da frente, do lado e da traseira; r como em HsCP */
typedef struct {
    VhSpec s; double zf, zr, ax[2]; HsFn deck, roof, plan, railx, beltx; double crown, dome;
    HsSurf hull; GeoBvh *bvh; double arcF, arcR; double kS; VhGuide g[8]; int ng; double detail;
    GV2 *un; int nun; double gw0, gw1, gzf0, gzf1, gzr0, gzr1; double Ltot;
} VhCar;
static double vh_y3(double a, double m, double b, double u) { return a * u * (2 * u - 1) + b * (1 - u) * (1 - 2 * u) + 4 * m * u * (1 - u); }      /* u 1 = frente, .5 = meio, 0 = tras */
static double vh_half(const VhCar *c, double z) { return hs_at(&c->plan, z); }
static double vh_deck_y(const VhCar *c, double x, double z) {
    const double w = fmax(.3, vh_half(c, geo_clamp(z, c->zr + .15, c->zf - .15))), t = geo_clamp(fabs(x) / w, 0, 1.1); double y = hs_at(&c->deck, z);
    if (c->s.body == VB_WEDGE) return y;
    y -= c->crown * pow(t, 2.4); if (c->dome > 0) y += c->dome * hs_step(.62, .44, t) * hs_step(c->zf + .05, c->zf - .45, z) * hs_step(c->s.cowl - .4, c->s.cowl + .3, z);
    return y;
}
static double vh_zin(const VhCar *c, double z, double df, double dr) { const double e = z > 0 ? c->zf : -c->zr, a = fabs(z), i = .42 * e; if (a <= i) return z; const double t = (a - i) / (e - i), d = (z > 0 ? df : dr) * t * t; return z > 0 ? z - d : z + d; }
/* junta alturas z extras aos pontos do caminho: dobras do perfil de cima caem numa coluna da malha */
static int vh_cmpd(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? 1 : x > y ? -1 : 0; }
static void vh_ring(VhCar *c, HsSurf *S, const HsCP *plan, int np) {
    const VhSpec *s = &c->s; const double h = .045 / c->detail; int span[16], k = 0; for (int i = 0, a = 0; i < np; i++) if (i && (i == np - 1 || plan[i].r >= 0)) { double l = 0; for (int j = a; j < i; j++) l += hypot(plan[j + 1].x - plan[j].x, plan[j + 1].y - plan[j].y); span[k++] = (int)fmax(3, ceil(l / h)); a = i; }
    const int fil = c->detail > .6 ? 6 : c->detail > .3 ? 3 : 2; int n = hs_curve_n(plan, np, span, fil); GV2 *p = GEO_NEW(GV2, n + 400); hs_curve(plan, np, span, fil, p);
    {      /* colunas nas dobras da tampa */
        GV2 *q = GEO_NEW(GV2, n + 400); int m = 0; for (int i = 0; i < n; i++) { q[m++] = p[i]; if (i + 1 < n && p[i].y > p[i + 1].y + 1e-9) { double z[64]; int nz = 0; for (int j = 1; j + 1 < c->deck.n && nz < 60; j++) { const GV2 a = c->deck.p[j - 1], b = c->deck.p[j], d = c->deck.p[j + 1]; const double t0 = atan2(b.y - a.y, b.x - a.x), t1 = atan2(d.y - b.y, d.x - b.x); if (fabs(t1 - t0) > .004 && b.x < p[i].y - .004 && b.x > p[i + 1].y + .004 && fabs(p[i].x) > .75 * s->W / 2 && fabs(b.x) < .8 * c->zf) z[nz++] = b.x; }
            qsort(z, (size_t)nz, sizeof *z, vh_cmpd); for (int j = 0; j < nz && m < n + 398; j++) { const double t = (p[i].y - z[j]) / (p[i].y - p[i + 1].y); q[m++] = hs2(hs_mix(p[i].x, p[i + 1].x, t), z[j]); } } }
        free(p); p = q; n = m;
    }
    double *arc = GEO_NEW(double, n); for (int i = 1; i < n; i++) arc[i] = arc[i - 1] + hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y); const double tot = arc[n - 1];
    HsCP q[12]; int sp[12], nq = c->ng + 2, rows = 0; GV2 pr[400]; int *id = NULL; GV3 *top = GEO_NEW(GV3, n);
    for (int j = 0; j < c->ng; j++) sp[j] = 0;
    { int kk = 0; double l = 0; for (int j = 1; j < nq; j++) { l += j < c->ng ? fabs(c->g[j].ym - c->g[j - 1].ym) : j == c->ng ? .25 : .10; if (j == nq - 1 || j == c->ng || c->g[j].r >= 0) { sp[kk++] = (int)fmax(2, ceil(l / h)); l = 0; } } }
    const double rt = s->body == VB_WEDGE ? s->crease : s->body == VB_PICKUP ? .045 : .055;
    for (int i = 0; i < n; i++) {
        const double z = p[i].y, u = (z - c->zr) / (c->zf - c->zr), w = s->W / 2; const VhGuide *g = c->g, *e = &c->g[c->ng - 1];
        for (int j = 0; j < c->ng; j++) q[j] = (HsCP){0, vh_y3(g[j].yf, g[j].ym, g[j].yr, u), j ? g[j].r : 0};
        /* o topo do lado encontra a tampa: resolve a altura no ponto ja recuado */
        const double ye = q[c->ng - 1].y, kF = s->body == VB_WEDGE ? .5 : .55, kR = s->body == VB_WEDGE ? .22 : s->body == VB_PICKUP ? .10 : .35;      /* a tampa da cacamba e quase em pe */
         double yt = ye + .1, dy = 0; GV3 T = {0, 0, 0}; for (int it = 0; it < 8; it++) { dy = fmax(.004, yt - ye); T = gv(p[i].x * (1 - (e->ds + c->kS * dy) / w), 0, vh_zin(c, z, e->df + kF * dy, e->dr + kR * dy)); yt = vh_deck_y(c, T.x, T.z); }
        T.y = yt = fmax(yt, ye + .004); q[c->ng] = (HsCP){1, yt, rt}; q[c->ng + 1] = (HsCP){2, yt, 0};
        /* perfil num plano (recuo medio, altura); os recuos de lado e de ponta sao aplicados depois, pela fracao entre guias */
        GV3 P[12]; for (int j = 0; j < c->ng; j++) P[j] = gv(p[i].x * (1 - g[j].ds / w), q[j].y, vh_zin(c, z, g[j].df, g[j].dr)); P[c->ng] = T;
        const GV3 in = gv_norm(gv(-T.x / w * fabs(T.x) / w * 1.2, 0, (T.z > 0 ? -1 : 1) * pow(fabs(T.z) / (T.z > 0 ? c->zf : -c->zr), 14))); GV3 I = gv_mad(T, gv_len(in) > .5 ? in : gv(0, 0, z > 0 ? -1 : 1), .10); I.y = vh_deck_y(c, I.x, I.z); P[c->ng + 1] = I; q[c->ng + 1].y = I.y;      /* a ultima faixa sobe ate a tampa: plana, deixava um degrau na ponta do capo */
        /* a mesma curva em cada eixo: hs_curve trabalha em 2D, entao anda em (distancia horizontal ao topo, altura) e volta para 3D pela posicao */
        GV3 H = gv(P[0].x - I.x, 0, P[0].z - I.z); const double hl = fmax(1e-6, gv_len(H)); H = gv_mul(H, 1 / hl); GV3 off[12]; for (int j = 0; j < nq; j++) { const GV3 d = gv_sub(P[j], I); const double a = d.x * H.x + d.z * H.z; q[j].x = a; off[j] = gv(d.x - a * H.x, 0, d.z - a * H.z); }
        const int m = hs_curve(q, nq, sp, fil, pr); if (!rows) { rows = m; id = GEO_NEW(int, (size_t)n * m); }
        for (int r = 0; r < m; r++) {
            int j = 0; while (j < nq - 2 && pr[r].y > q[j + 1].y) j++; double f = geo_clamp((pr[r].y - q[j].y) / fmax(1e-6, q[j + 1].y - q[j].y), 0, 1); if (j == nq - 2 || pr[r].x < q[c->ng].x) { j = nq - 2; f = geo_clamp((pr[r].x - q[j].x) / (q[j + 1].x - q[j].x), 0, 1); } const GV3 o = gv_lerp(off[j], off[j + 1], f); GV3 v = gv(I.x + H.x * pr[r].x + o.x, pr[r].y, I.z + H.z * pr[r].x + o.z); if (i == 0 || i == n - 1) v.x = 0;
            if (s->body != VB_WEDGE) for (int a = 0; a < 2; a++) { const double t = (v.z - c->ax[a]) / (s->R * 2.1), b = exp(-t * t) * hs_step(s->clear, s->R * 1.4, v.y) * hs_step(s->belt + .02, s->R * 2.1, v.y); v.x += (s->body == VB_SPORT ? .045 : .022) * b * fabs(v.x) / w; }
            id[i * m + r] = hs_v(S, v, gv(0, 1, 0), arc[i], tot - arc[i]);
        }
        top[i] = S->p[id[i * m + m - 1]];
    }
    for (int i = 0; i + 1 < n; i++) for (int r = 0; r + 1 < rows; r++) hs_quad(S, id[i * rows + r], id[(i + 1) * rows + r], id[(i + 1) * rows + r + 1], id[i * rows + r + 1], VM_PAINT, VT_RING);
    /* tampa de baixo: colunas da borda ate a linha do meio */
    const int nq2 = (int)fmax(4, ceil(s->W / 2 / h)); int *dk = GEO_NEW(int, (size_t)n * (nq2 + 1)); int cf = 0, cr = n - 1; for (int i = 0; i < n; i++) { if (top[i].z > c->zf - .42 && top[i].x > .7 * s->W / 2) cf = i; if (top[i].z < c->zr + .42 && top[i].x > .7 * s->W / 2 && cr == n - 1) cr = i; }
    const double zt = top[0].z, zb = top[n - 1].z;
    for (int i = 0; i < n; i++) { double zs = top[i].z; if (i <= cf && cf) zs = hs_mix(zt, top[cf].z, arc[i] / arc[cf]); if (i >= cr && cr < n - 1) zs = hs_mix(top[cr].z, zb, (arc[i] - arc[cr]) / (tot - arc[cr]));
        for (int k2 = 0; k2 <= nq2; k2++) { const double t = (double)k2 / nq2; if (!k2) { dk[i * (nq2 + 1)] = id[i * rows + rows - 1]; continue; } const double x = top[i].x * (1 - t), zz = hs_mix(top[i].z, zs, t); dk[i * (nq2 + 1) + k2] = hs_v(S, gv(k2 == nq2 ? 0 : x, vh_deck_y(c, x, zz), zz), gv(0, 1, 0), arc[i], tot - arc[i]); } }
    for (int i = 0; i + 1 < n; i++) for (int r = 0; r < nq2; r++) hs_quad(S, dk[i * (nq2 + 1) + r], dk[(i + 1) * (nq2 + 1) + r], dk[(i + 1) * (nq2 + 1) + r + 1], dk[i * (nq2 + 1) + r + 1], VM_PAINT, VT_DECK);
    /* tabela da borda de cima: meia largura por z */
    c->railx.n = 0; c->railx.p = GEO_NEW(GV2, n); for (int i = n - 1; i >= 0; i--) { const GV3 v = top[i]; if (c->railx.n && v.z <= c->railx.p[c->railx.n - 1].x + 1e-6) { if (v.x > c->railx.p[c->railx.n - 1].y) c->railx.p[c->railx.n - 1].y = v.x; continue; } c->railx.p[c->railx.n++] = hs2(v.z, v.x); }
    c->arcF = c->arcR = tot; free(p); free(arc); free(id); free(dk); free(top);
}
static double vh_roof_y(const VhCar *c, double x, double z) { const double t = geo_clamp(fabs(x) / c->s.wroof, 0, 1.2); return hs_at(&c->roof, z) - .045 * pow(t, 2.2); }
/* cabine: contorno arredondado que encolhe da cintura ate o teto */
static GV3 vh_green_at(const VhCar *c, GV2 un, double v) {      /* un: contorno unitario (x 0..1, z -1..1) */
    const double zf = hs_mix(c->gzf0, c->gzf1, v) + .035 * sin(GEO_PI * v), zr = hs_mix(c->gzr0, c->gzr1, v) - .045 * sin(GEO_PI * v), w = hs_mix(c->gw0, c->gw1, pow(v, 1.12)), zm = (zf + zr) / 2, z = zm + un.y * (zf - zr) / 2, u = (z - c->zr) / (c->zf - c->zr); const double tap = 1 - .10 * hs_step(-.1, -1, un.y) * (c->s.body == VB_PICKUP ? .2 : 1);
    GV3 p = gv(un.x * w * tap, 0, z); const double y0 = vh_y3(c->s.belt, (c->s.belt + c->s.beltr) / 2, c->s.beltr, u) - .03, y1 = vh_roof_y(c, p.x, geo_clamp(z, c->gzr1, c->gzf1)); p.y = hs_mix(y0, y1, v); return p;
}
static void vh_green(VhCar *c, HsSurf *S) {
    const VhSpec *s = &c->s; const double h = .045 / c->detail, r = s->corner; const HsCP u[] = {{0, 1, 0}, {.55, .965, -1}, {.93, .86, s->body == VB_PICKUP ? .12 : .16}, {1, .35, -1}, {1, -.35, -1}, {.93, s->body == VB_PICKUP ? -.93 : -.84, s->body == VB_PICKUP ? .10 : .16}, {.55, -.965, -1}, {0, -1, 0}}; (void)r;
    int sp[3] = {(int)fmax(4, ceil(s->W / 2 / h)), (int)fmax(6, ceil((c->gzf0 - c->gzr0) / h)), (int)fmax(4, ceil(s->W / 2 / h))}; const int fil = c->detail > .6 ? 8 : 4, n = hs_curve_n(u, 8, sp, fil); GV2 *p = GEO_NEW(GV2, n); hs_curve(u, 8, sp, fil, p);
    const int nv = (int)fmax(4, ceil((s->H - s->belt) * 1.3 / h)), nf = c->detail > .6 ? 6 : 3, rows = nv + nf + 1; int *id = GEO_NEW(int, (size_t)n * rows); double a = 0, tot = 0; GV3 pv = {0, 0, 0}; for (int i = 0; i < n; i++) { const GV3 q = vh_green_at(c, p[i], 0); if (i) tot += gv_dist(q, pv); pv = q; }
    const double R = .055; GV3 *top = GEO_NEW(GV3, n);
    for (int i = 0; i < n; i++) {
        const GV3 q0 = vh_green_at(c, p[i], 0), q1 = vh_green_at(c, p[i], 1), qa = vh_green_at(c, p[i], .97); if (i) a += gv_dist(q0, pv); pv = q0; const double L = gv_dist(q0, q1), v1 = 1 - R / L; const GV3 cm = gv(0, 0, geo_clamp(q1.z, c->gzr1 + .25, c->gzf1 - .25)), in = gv_norm(gv(cm.x - q1.x, 0, cm.z - q1.z)); GV3 e = gv_mad(q1, in, R); e.y = vh_roof_y(c, e.x, e.z); (void)qa;
        const GV3 b = vh_green_at(c, p[i], v1);
        for (int k = 0; k < rows; k++) { GV3 P; if (k <= nv) P = vh_green_at(c, p[i], v1 * k / nv); else { const double t = (double)(k - nv) / nf, w = 1 - t; P = gv_add(gv_add(gv_mul(b, w * w), gv_mul(q1, 2 * w * t)), gv_mul(e, t * t)); } if (i == 0 || i == n - 1) P.x = 0; id[i * rows + k] = hs_v(S, P, gv(0, 1, 0), a, tot - a); }
        top[i] = S->p[id[i * rows + rows - 1]];
    }
    for (int i = 0; i + 1 < n; i++) for (int k = 0; k + 1 < rows; k++) hs_quad(S, id[i * rows + k], id[(i + 1) * rows + k], id[(i + 1) * rows + k + 1], id[i * rows + k + 1], VM_PAINT, VT_GREEN);
    const int nq = (int)fmax(4, ceil(c->gw1 / h)); int *dk = GEO_NEW(int, (size_t)n * (nq + 1)); const double zt = top[0].z, zb = top[n - 1].z;
    for (int i = 0; i < n; i++) { const double zs = hs_mix(zb, zt, geo_clamp((p[i].y + 1) / 2, 0, 1)); for (int k = 0; k <= nq; k++) { if (!k) { dk[i * (nq + 1)] = id[i * rows + rows - 1]; continue; } const double t = (double)k / nq, x = top[i].x * (1 - t), z = hs_mix(top[i].z, zs, t); dk[i * (nq + 1) + k] = hs_v(S, gv(k == nq ? 0 : x, vh_roof_y(c, x, z), z), gv(0, 1, 0), 0, 0); } }
    for (int i = 0; i + 1 < n; i++) for (int k = 0; k < nq; k++) hs_quad(S, dk[i * (nq + 1) + k], dk[(i + 1) * (nq + 1) + k], dk[(i + 1) * (nq + 1) + k + 1], dk[i * (nq + 1) + k + 1], VM_PAINT, VT_ROOF);
    c->un = p; c->nun = n; free(id); free(dk); free(top);
}
static void vh_hull(VhCar *c) {
    VhSpec *s = &c->s; c->zf = s->L / 2; c->zr = -s->L / 2; c->ax[0] = s->zc + s->wb / 2; c->ax[1] = s->zc - s->wb / 2; const double w = s->W / 2; HsSurf S = hs_new();
    if (s->body == VB_WEDGE) {
        const HsCP pl[] = {{0, c->zf, 0}, {.80 * w, c->zf - .055, .05}, {w, c->zf - .36, .06}, {w, c->zr + .85, .8}, {.945 * w, c->zr + .02, .03}, {0, c->zr, 0}}; const HsCP dk[] = {{c->zf, s->hood, 0}, {s->cowl, s->hood + .30 * (s->H - s->hood), .5}, {s->rooff, s->H, .10}, {c->zr, s->deck, 0}};
        const HsCP hw[] = {{c->zf, .8 * w, 0}, {c->zf - .36, w, 0}, {c->zr + .85, w, 0}, {c->zr, .945 * w, 0}}; c->plan = hs_fn(hw, 4, 4, 4); c->deck = hs_fn(dk, 4, 10, 6); c->kS = .40;
        const VhGuide g[] = {{s->clear + .03, s->clear + .02, s->clear + .12, .06, .055, .10, 0}, {.72, .70, .74, .0, .008, .03, .02}, {s->hood - .045, 1.085, s->deck - .13, .012, 0, .0, .006}}; c->ng = 3; memcpy(c->g, g, sizeof g);
        vh_ring(c, &S, pl, 6);
    } else {
        const int pk = s->body == VB_PICKUP, sp = s->body == VB_SPORT; const double bow = pk ? .10 : sp ? .26 : .20, rr = pk ? .06 : .13;
        const HsCP pl[] = {{0, c->zf, 0}, {.52 * w, c->zf - .28 * bow, -1}, {.90 * w, c->zf - bow - .03, pk ? .16 : .34}, {.985 * w, c->zf - .85, -1}, {w, c->ax[0] - .5, -1}, {w, c->ax[1] + .4, -1}, {.985 * w, c->zr + .75, -1}, {(pk ? .965 : .90) * w, c->zr + rr, pk ? .07 : .28}, {.5 * w, c->zr + .25 * rr, -1}, {0, c->zr, 0}};
        const HsCP hw[] = {{c->zf, .80 * w, 0}, {c->zf - .5, .96 * w, -1}, {c->ax[0] - .5, w, -1}, {c->ax[1] + .4, w, -1}, {c->zr + .5, .97 * w, -1}, {c->zr, .84 * w, 0}}; c->plan = hs_fn(hw, 6, 40, 4);
        const double hc = pk ? .035 : .055; c->crown = hc; c->dome = pk ? .022 : .012; const double yc = s->belt + hc - (pk ? .005 : .012), yr = s->beltr + hc - .02;
        const HsCP dk[] = {{c->zf, s->hood + hc, 0}, {c->zf - .30, s->hood + hc + (pk ? .05 : .075), -1}, {s->cowl + .25, yc - .015, -1}, {s->cowl - .35, yc + .012, -1}, {-.3, (yc + yr) / 2 + .01, -1}, {s->glassr - .1, yr + .01, -1}, {(s->glassr + c->zr) / 2 - .1, s->deck + hc, -1}, {c->zr, s->deck + hc - (pk ? 0 : .025), 0}}; c->deck = hs_fn(dk, 8, 60, 4);
        const double cl = s->clear, bf = s->hood, m1 = hs_mix(cl, s->belt, .30), m2 = hs_mix(cl, s->belt, .62), m3 = hs_mix(cl, s->belt, .86); c->kS = pk ? .22 : .32;
        const VhGuide g[] = {{cl + .02, cl + .03, cl + .06, .10, .095, pk ? .03 : .11, 0}, {hs_mix(cl, bf, .25), hs_mix(cl, m1, .75), cl + .22, .015, .050, .02, -1}, {hs_mix(cl, bf, .55), m1 + .10, hs_mix(cl, s->beltr, .50), .0, .034, .0, -1}, {hs_mix(cl, bf, .74), m2, hs_mix(cl, s->beltr, .66), .03, .004, .015, -1}, {hs_mix(cl, bf, .86), m3 - .015, hs_mix(cl, s->beltr, .84), .065, .0, pk ? .012 : .035, pk ? .015 : .018}, {bf - .04, m3 + .045, s->beltr - .05, .11, .022, pk ? .015 : .055, -1}}; c->ng = 6; memcpy(c->g, g, sizeof g);
        const HsCP rf[] = {{s->rooff + .25, s->H - .055, 0}, {s->rooff, s->H - .030, -1}, {hs_mix(s->rooff, s->roofr, .45), s->H, -1}, {s->roofr, s->H - (pk ? .02 : .055), -1}, {s->roofr - .35, s->H - (pk ? .04 : .13), 0}}; c->roof = hs_fn(rf, 5, 40, 4);
        c->gzf0 = s->cowl; c->gzf1 = s->rooff; c->gzr1 = s->roofr; c->gzr0 = s->glassr; vh_ring(c, &S, pl, 10); c->gw0 = hs_at(&c->railx, (s->cowl + s->glassr) / 2) - .015; c->gw1 = s->wroof; vh_green(c, &S);
    }
    HsSurf M = hs_mirror(&S); hs_add(&S, &M); hs_free(&M); hs_weld(&S); hs_normals(&S);
    for (int i = 0; i < S.nt; i++) if (S.tag[i] == VT_DECK || S.tag[i] == VT_ROOF) for (int k = 0; k < 3; k++) { const int v = S.t[i][k]; if (S.n[v].y > .3) continue; const double e = .004, x = S.p[v].x, z = S.p[v].z; const int R = S.tag[i] == VT_ROOF;      /* leque fechado perto do meio: a normal sai da funcao de altura */
#define VH_Y(a, b) (R ? vh_roof_y(c, a, b) : vh_deck_y(c, a, b))
        S.n[v] = S.h[v] = gv_norm(gv((VH_Y(x - e, z) - VH_Y(x + e, z)) / (2 * e), 1, (VH_Y(x, z - e) - VH_Y(x, z + e)) / (2 * e))); }
    c->hull = S; GeoMesh *gm = hs_geo(&S); c->bvh = geo_bvh(gm); geo_free(gm);
}
/* ponto da superficie visto de lado, de frente ou de cima */
static int vh_hit(const VhCar *c, GV3 o, GV3 d, GV3 *p, GV3 *n) { GeoHit h; if (!geo_ray(c->bvh, o, d, 1e9, &h)) return 0; if (p) *p = h.p; if (n) { const int *t = c->hull.t[h.tri]; *n = gv_norm(gv_add(gv_add(gv_mul(c->hull.n[t[0]], 1 - h.u - h.v), gv_mul(c->hull.n[t[1]], h.u)), gv_mul(c->hull.n[t[2]], h.v))); } return 1; }
static int vh_side(const VhCar *c, double z, double y, GV3 *p, GV3 *n) { return vh_hit(c, gv(5, y, z), gv(-1, 0, 0), p, n); }
