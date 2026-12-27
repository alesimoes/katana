/* ---------- body/anatomy_field.c: a carne como campo implicito ----------
 * Cada parte do corpo e uma soma suave de pecas. Peca principal: o tubo de secoes, um eixo reto com estacoes que dao meia largura,
 * profundidade a frente e atras e o expoente da secao (2 = elipse, maior = mais quadrada). Musculos sao fusos por cima do tubo.
 * Os grupos formam uma arvore: o grupo filho funde so com o pai, nunca com os irmaos, para dedo nao grudar em dedo nem braco em tronco.
 * O campo e negativo dentro e perto da superficie vale mais ou menos a distancia em metros. So o lado x >= 0 e descrito; o outro e espelho. */
#define AN_MAXKEY 16
#define AN_MAXPRIM 420
#define AN_MAXGRP 24
#define AN_MAXWARP 24
enum { AN_TUBE, AN_ELL, AN_SPIN, AN_CUT };
typedef struct { double t, w, f, b, n, cu, cv; } AnKey;      /* t: 0..1 no eixo; w: meia largura (u); f, b: para +v e -v; n: expoente; cu, cv: desvio do centro */
typedef struct {
    int type, grp, bone, nk, warp;
    AnV o, u, v, w; double L;       /* origem e base; w ao longo do eixo */
    AnKey key[AN_MAXKEY];
    double r[3];                    /* elipsoide e corte: semieixos em u, v, w. fuso: r[0] largura, r[1] espessura, r[2] posicao do ventre */
    double cap0, cap1;              /* comprimento das pontas arredondadas */
    double k;                       /* raio da fusao com o que ja existe no grupo */
    AnV lo, hi;
} AnPrim;
typedef struct { int parent; double k; AnV lo, hi; int used; } AnGrp;
typedef struct { AnV o, w, u, v; double L; int n; double t[AN_MAXKEY], s[AN_MAXKEY]; } AnWarp;      /* escala radial ao longo de um eixo: a calibracao dos perimetros */
typedef struct { AnPrim p[AN_MAXPRIM]; int np; AnGrp g[AN_MAXGRP]; int ng; AnWarp wp[AN_MAXWARP]; int nw; int over; } AnField;

static int an_group(AnField *f, int parent, double k) { if (f->ng >= AN_MAXGRP) { f->over = 1; return 0; } AnGrp *g = &f->g[f->ng]; memset(g, 0, sizeof *g); g->parent = parent; g->k = k; return f->ng++; }
static AnPrim *an_prim(AnField *f, int type, int grp, int bone, double k) {
    if (f->np >= AN_MAXPRIM) { f->over = 1; f->np--; }
    AnPrim *p = &f->p[f->np++]; memset(p, 0, sizeof *p);
    p->type = type; p->grp = grp; p->bone = bone; p->k = k; p->warp = -1; return p;
}
/* tubo de a ate b; front = direcao "para a frente" da secao (+v); u = v x w, que da +X para um eixo vertical com frente em +Z */
static AnPrim *an_tube(AnField *f, int grp, int bone, AnV a, AnV b, AnV front, const AnKey *k, int nk, double cap0, double cap1, double blend) {
    AnPrim *p = an_prim(f, AN_TUBE, grp, bone, blend);
    p->o = a; p->L = an_len(an_sub(b, a)); p->w = an_unit(an_sub(b, a)); p->v = an_perp(front, p->w); p->u = an_cross(p->v, p->w);
    if (p->u.x < -1e-6) p->u = an_mul(p->u, -1);          /* u sempre aponta para fora (x crescente) */
    p->nk = nk > AN_MAXKEY ? AN_MAXKEY : nk; memcpy(p->key, k, sizeof *k * (size_t)p->nk);
    p->cap0 = cap0; p->cap1 = cap1; return p;
}
static AnPrim *an_ell(AnField *f, int type, int grp, int bone, AnV c, AnV u, AnV v, double ru, double rv, double rw, double blend) {
    AnPrim *p = an_prim(f, type, grp, bone, blend);
    p->o = c; p->u = an_unit(u); p->v = an_perp(v, p->u); p->w = an_cross(p->u, p->v); p->r[0] = ru; p->r[1] = rv; p->r[2] = rw; return p;
}
static AnPrim *an_ball(AnField *f, int grp, int bone, AnV c, double r, double blend) { return an_ell(f, AN_ELL, grp, bone, c, an_v(1, 0, 0), an_v(0, 1, 0), r, r, r, blend); }
/* fuso: de a ate b, ventre com meia largura rw e meia espessura rt (na direcao out), ventre em mid (0..1) */
static AnPrim *an_spin(AnField *f, int grp, int bone, AnV a, AnV b, AnV out, double rw, double rt, double mid, double blend) {
    AnPrim *p = an_prim(f, AN_SPIN, grp, bone, blend);
    p->o = a; p->L = an_len(an_sub(b, a)); p->w = an_unit(an_sub(b, a)); p->v = an_perp(out, p->w); p->u = an_cross(p->v, p->w);
    p->r[0] = rw; p->r[1] = rt; p->r[2] = mid; return p;
}
static AnPrim *an_cap(AnField *f, int grp, int bone, AnV a, AnV b, double r0, double r1, double blend) {
    const AnKey k[2] = {{0, r0, r0, r0, 2, 0, 0}, {1, r1, r1, r1, 2, 0, 0}};
    const AnV w = an_unit(an_sub(b, a));
    return an_tube(f, grp, bone, a, b, fabs(w.z) > .8 ? an_v(0, 1, 0) : an_v(0, 0, 1), k, 2, r0, r1, blend);
}
/* chaves interpoladas uma vez por avaliacao; as pontas ficam com a estacao da ponta */
static void an_keyat(const AnPrim *p, double t, AnKey *o) {
    const int n = p->nk; const AnKey *k = p->key;
    if (n == 1 || t <= k[0].t) { *o = k[0]; return; }
    if (t >= k[n - 1].t) { *o = k[n - 1]; return; }
    int i = 0; while (i < n - 2 && t > k[i + 1].t) i++;
    const double h = k[i + 1].t - k[i].t, x = (t - k[i].t) / h, x2 = x * x, x3 = x2 * x;
    const double a = 2 * x3 - 3 * x2 + 1, b = (x3 - 2 * x2 + x) * h, c = 1 - a, d = (x3 - x2) * h;
    const double *y0 = &k[i].w, *y1 = &k[i + 1].w, *yp = i > 0 ? &k[i - 1].w : NULL, *yn = i + 2 < n ? &k[i + 2].w : NULL; double *r = &o->w;
    for (int j = 0; j < 6; j++) {
        const double s = (y1[j] - y0[j]) / h; double m0 = s, m1 = s;
        if (yp) { const double q = (y0[j] - yp[j]) / (k[i].t - k[i - 1].t); m0 = q * s <= 0 ? 0 : 2 * q * s / (q + s); }
        if (yn) { const double q = (yn[j] - y1[j]) / (k[i + 2].t - k[i + 1].t); m1 = q * s <= 0 ? 0 : 2 * q * s / (q + s); }
        r[j] = a * y0[j] + b * m0 + c * y1[j] + d * m1;
    }
    o->t = t;
}
static double an_warpat(const AnWarp *w, double t) { return w->n ? an_curve(w->t, w->s, w->n, t) : 1; }
static double an_primval(const AnField *f, const AnPrim *p, AnV q) {
    double ws = 1;
    if (p->warp >= 0) {
        const AnWarp *w = &f->wp[p->warp]; const AnV d = an_sub(q, w->o); const double s = an_dot(d, w->w);
        ws = an_warpat(w, s / w->L); const AnV c = an_mad(w->o, w->w, s); q = an_mad(c, an_sub(q, c), 1 / ws);
    }
    const AnV d = an_sub(q, p->o); double x = an_dot(d, p->u), y = an_dot(d, p->v), z = an_dot(d, p->w);
    if (p->type == AN_ELL || p->type == AN_CUT) {
        const double a = x / p->r[0], b = y / p->r[1], c = z / p->r[2], rho = sqrt(a * a + b * b + c * c);
        if (rho < 1e-6) return -ws * fmin(p->r[0], fmin(p->r[1], p->r[2]));
        const double g = sqrt(a * a / (p->r[0] * p->r[0]) + b * b / (p->r[1] * p->r[1]) + c * c / (p->r[2] * p->r[2])) / rho;
        return ws * (rho - 1) / g;                       /* primeira ordem: certa na superficie em qualquer direcao */
    }
    if (p->type == AN_SPIN) {
        const double t = z / p->L, tc = an_clamp(t, 0, 1), m = p->r[2];
        const double e = tc < m ? tc / m : (1 - tc) / (1 - m), prof = .12 + .88 * e * e * (3 - 2 * e) ;
        const double a = p->r[0] * prof, b = p->r[1] * prof, dz = t < 0 ? z : t > 1 ? z - p->L : 0;
        const double X = x / a, Y = y / b, Z = dz / b, rho = sqrt(X * X + Y * Y + Z * Z);
        if (rho < 1e-6) return -ws * fmin(a, b);
        return ws * (rho - 1) * rho / sqrt(X * X / (a * a) + Y * Y / (b * b) + Z * Z / (b * b));
    }
    AnKey k; an_keyat(p, z / p->L, &k);
    x -= k.cu; y -= k.cv;
    const double t0 = p->key[0].t * p->L, t1 = p->key[p->nk - 1].t * p->L;
    const double dz = z < t0 ? (t0 - z) / p->cap0 : z > t1 ? (z - t1) / p->cap1 : 0, cz = z < t0 ? p->cap0 : p->cap1;
    const double by = y > 0 ? k.f : k.b, X = fabs(x) / k.w, Y = fabs(y) / by;
    double rho, gx, gy;
    if (k.n < 2.02) { rho = sqrt(X * X + Y * Y); gx = X / k.w; gy = Y / by; if (rho > 1e-9) { gx /= rho; gy /= rho; } }
    else { const double a = pow(X, k.n - 1), b = pow(Y, k.n - 1), s = a * X + b * Y; rho = pow(s, 1 / k.n); const double q = s > 1e-12 ? rho / s : 0; gx = a * q / k.w; gy = b * q / by; }
    if (dz > 0) { const double R = sqrt(rho * rho + dz * dz), q = rho / R; gx *= q; gy *= q; const double gz = dz / R / cz; return ws * (R - 1) / sqrt(gx * gx + gy * gy + gz * gz + 1e-12); }
    if (rho < .02) return -ws * fmin(k.w, fmin(k.f, k.b));
    return ws * (rho - 1) / sqrt(gx * gx + gy * gy + 1e-12);
}
static double an_smin(double a, double b, double k) {
    if (k <= 0) return a < b ? a : b;
    const double h = k - fabs(a - b); return (a < b ? a : b) - (h > 0 ? h * h * .25 / k : 0);
}
enum { AN_RAW = 0x1000 };      /* somado a only: nao espelha; para medir um membro sem ver o do outro lado */
/* avalia o campo com um subconjunto de pecas (idx); only >= 0 limita a um grupo. owner recebe o osso da peca mais funda */
static double an_eval_set(const AnField *f, AnV q, const uint16_t *idx, int n, int only, int *owner) {
    double g[AN_MAXGRP], best = 1e9; int own = -1; const double FAR = 1e3;
    if (only & AN_RAW && only >= 0) only &= ~AN_RAW; else q.x = fabs(q.x);
    for (int i = 0; i < f->ng; i++) g[i] = FAR;
    for (int i = 0; i < n; i++) {
        const AnPrim *p = &f->p[idx ? idx[i] : i];
        if (only >= 0 && p->grp != only) continue;
        const double d = an_primval(f, p, q);
        if (p->type == AN_CUT) { g[p->grp] = -an_smin(-g[p->grp], d, p->k); continue; }
        if (d < best) { best = d; own = p->bone; }
        g[p->grp] = g[p->grp] >= FAR ? d : an_smin(g[p->grp], d, p->k);
    }
    if (owner) *owner = own;
    if (only >= 0) return g[only];
    /* filhos tem indice maior que o pai: funde de tras para a frente, cada filho com o valor proprio do pai */
    double base[AN_MAXGRP]; memcpy(base, g, sizeof g);
    for (int i = f->ng - 1; i > 0; i--) { const int p = f->g[i].parent; const double v = base[p] >= FAR ? g[i] : an_smin(base[p], g[i], f->g[i].k); if (v < g[p]) g[p] = v; }
    return f->ng ? g[0] : FAR;
}
static double an_eval(const AnField *f, AnV q) { return an_eval_set(f, q, NULL, f->np, -1, NULL); }
/* caixas das pecas, com folga da fusao e do ajuste radial */
static void an_bounds(AnField *f) {
    for (int i = 0; i < f->np; i++) {
        AnPrim *p = &f->p[i]; double s = 1;
        if (p->warp >= 0) for (int j = 0; j < f->wp[p->warp].n; j++) if (f->wp[p->warp].s[j] > s) s = f->wp[p->warp].s[j];
        p->lo = an_v(1e9, 1e9, 1e9); p->hi = an_v(-1e9, -1e9, -1e9);
        const int n = p->type == AN_TUBE ? p->nk + 2 : p->type == AN_SPIN ? 2 : 1;
        for (int j = 0; j < n; j++) {
            AnV c = p->o; double r;
            if (p->type == AN_TUBE) {
                const AnKey *k = &p->key[j < p->nk ? j : j == p->nk ? 0 : p->nk - 1];
                const double ext = j < p->nk ? 0 : j == p->nk ? -p->cap0 : p->cap1;
                c = an_mad(an_mad(an_mad(c, p->w, k->t * p->L + ext), p->u, k->cu), p->v, k->cv); r = fmax(k->w, fmax(k->f, k->b)) * 1.12;
            } else if (p->type == AN_SPIN) { if (j) c = an_mad(c, p->w, p->L); r = fmax(p->r[0], p->r[1]); }
            else r = fmax(p->r[0], fmax(p->r[1], p->r[2]));
            r = r * s + p->k + f->g[p->grp].k; if (p->warp >= 0) r += .25 * r * (s - 1);
            p->lo = an_v(fmin(p->lo.x, c.x - r), fmin(p->lo.y, c.y - r), fmin(p->lo.z, c.z - r));
            p->hi = an_v(fmax(p->hi.x, c.x + r), fmax(p->hi.y, c.y + r), fmax(p->hi.z, c.z + r));
        }
    }
}
static int an_pick(const AnField *f, AnV c, double r, uint16_t *idx) {
    int n = 0; c.x = fabs(c.x);
    for (int i = 0; i < f->np; i++) { const AnPrim *p = &f->p[i]; if (c.x + r > p->lo.x && c.x - r < p->hi.x && c.y + r > p->lo.y && c.y - r < p->hi.y && c.z + r > p->lo.z && c.z - r < p->hi.z) idx[n++] = (uint16_t)i; }
    return n;
}
static AnV an_grad(const AnField *f, AnV p, const uint16_t *idx, int n, double h) {
    return an_mul(an_v(an_eval_set(f, an_v(p.x + h, p.y, p.z), idx, n, -1, NULL) - an_eval_set(f, an_v(p.x - h, p.y, p.z), idx, n, -1, NULL),
                an_eval_set(f, an_v(p.x, p.y + h, p.z), idx, n, -1, NULL) - an_eval_set(f, an_v(p.x, p.y - h, p.z), idx, n, -1, NULL),
                an_eval_set(f, an_v(p.x, p.y, p.z + h), idx, n, -1, NULL) - an_eval_set(f, an_v(p.x, p.y, p.z - h), idx, n, -1, NULL)), .5 / h);
}
/* perimetro de fita (casco convexo) do grupo no plano (c, w); grp < 0 = corpo todo */
static double an_girth(const AnField *f, int grp, AnV c, AnV w, AnV ref, double rmax) {
    enum { N = 72 }; double x[N], y[N]; const AnV u = an_perp(ref, w), v = an_cross(w, u); int n = 0;
    uint16_t idx[AN_MAXPRIM]; int ni = 0;
    for (int i = 0; i < f->np; i++) if (grp < 0 || f->p[i].grp == grp) idx[ni++] = (uint16_t)i;
    if (grp >= 0 && c.x > .01) grp |= AN_RAW;
    for (int i = 0; i < N; i++) {
        const double a = 2 * M_PI * i / N; const AnV d = an_add(an_mul(u, cos(a)), an_mul(v, sin(a)));
        /* de fora para dentro, a passos do tamanho da distancia: acha a superficie mais externa */
        double lo = rmax, e = 1;
        for (int j = 0; j < 60 && lo > 0; j++) { e = an_eval_set(f, an_mad(c, d, lo), idx, ni, grp, NULL); if (e < 2e-5) break; lo -= fmin(e, .5) * .85; }
        if (lo <= 0 || e >= 2e-5) continue;
        x[n] = lo * cos(a); y[n++] = lo * sin(a);
    }
    if (n < 8) return 0;
    /* casco por embrulho */
    int s = 0; for (int i = 1; i < n; i++) if (x[i] < x[s]) s = i;
    double g = 0; int p = s, it = 0;
    do { int q = (p + 1) % n; for (int i = 0; i < n; i++) if ((x[q] - x[p]) * (y[i] - y[p]) - (y[q] - y[p]) * (x[i] - x[p]) < 0) q = i; g += hypot(x[q] - x[p], y[q] - y[p]); p = q; } while (p != s && ++it < n);
    return g;
}
static int an_warp(AnField *f, AnV a, AnV b, AnV ref) {
    if (f->nw >= AN_MAXWARP) { f->over = 1; return 0; }
    AnWarp *w = &f->wp[f->nw]; memset(w, 0, sizeof *w); w->o = a; w->L = an_len(an_sub(b, a)); w->w = an_unit(an_sub(b, a)); w->u = an_perp(ref, w->w); w->v = an_cross(w->w, w->u); return f->nw++;
}
/* pedido de perimetro numa estacao do ajuste; an_fit itera ate bater */
static void an_want(AnField *f, int w, double t) { AnWarp *p = &f->wp[w]; if (p->n < AN_MAXKEY) { p->t[p->n] = t; p->s[p->n++] = 1; } }
static double an_fit(AnField *f, int w, int grp, const double *girth, double rmax) {
    AnWarp *p = &f->wp[w]; double worst = 0;
    for (int it = 0; it < 7; it++) {
        worst = 0;
        double s[AN_MAXKEY];
        for (int i = 0; i < p->n; i++) {
            s[i] = p->s[i]; if (girth[i] <= 0) continue;
            const double g = an_girth(f, grp, an_mad(p->o, p->w, p->t[i] * p->L), p->w, p->u, rmax);
            if (g <= 0) continue;
            worst = fmax(worst, fabs(g / girth[i] - 1)); s[i] = an_clamp(p->s[i] * girth[i] / g, .35, 2.8);
        }
        if (worst < .004) break;
        memcpy(p->s, s, sizeof(double) * (size_t)p->n);
    }
    return worst;
}
