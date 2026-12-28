/* ---------- body/motion_narrow.c: fase estreita ----------
 * GJK (Gilbert, Johnson e Keerthi 1988): distancia entre dois convexos pela diferenca de Minkowski A - B.
 * EPA (van den Bergen 2001): profundidade quando os nucleos se cruzam.
 * SAT com recorte de face: caixa contra caixa, com ate 4 pontos de contato para o empilhamento.
 * Varredura por avanco conservador (Mirtich 1996): instante do primeiro toque, sem atravessar parede fina.
 * Convencao unica: a normal n aponta de B para A (mover A por n afasta); dist < 0 e penetracao. */
typedef struct { double dist; MoV n, pa, pb; int iter; } MoHit;     /* pa e pb: pontos mais proximos, no mundo */
typedef struct { MoV w, a, b; } MoSV;
typedef struct { MoSV v[4]; double l[4]; int n; } MoSimplex;

static MoSV mo_sv(const MoShape *a, MoX xa, const MoShape *b, MoX xb, MoV d) {
    MoSV s; s.a = mo_support_w(a, xa, d); s.b = mo_support_w(b, xb, mo_neg(d)); s.w = mo_sub(s.a, s.b);
    return s;
}
/* coordenadas do ponto do espaco afim de k pontos mais proximo da origem; 0 se degenerado */
static int mo_affine(const MoV *p, int k, double *l) {
    if (k == 1) { l[0] = 1; return 1; }
    const MoV e1 = mo_sub(p[1], p[0]);
    if (k == 2) {
        const double d = mo_len2(e1); if (d < 1e-30) return 0;
        l[1] = -mo_dot(p[0], e1) / d; l[0] = 1 - l[1]; return 1;
    }
    const MoV e2 = mo_sub(p[2], p[0]);
    if (k == 3) {
        const MoV n = mo_cross(e1, e2); const double d = mo_len2(n);
        if (d < 1e-24 * mo_len2(e1) * mo_len2(e2) || d <= 0) return 0;
        const MoV m = mo_neg(p[0]);
        l[1] = mo_dot(mo_cross(m, e2), n) / d; l[2] = mo_dot(mo_cross(e1, m), n) / d; l[0] = 1 - l[1] - l[2];
        return 1;
    }
    const MoV e3 = mo_sub(p[3], p[0]), m = mo_neg(p[0]);
    const double det = mo_dot(e1, mo_cross(e2, e3));
    if (fabs(det) < 1e-13 * mo_len(e1) * mo_len(e2) * mo_len(e3) || det == 0) return 0;
    l[1] = mo_dot(m, mo_cross(e2, e3)) / det; l[2] = mo_dot(e1, mo_cross(m, e3)) / det; l[3] = mo_dot(e1, mo_cross(e2, m)) / det;
    l[0] = 1 - l[1] - l[2] - l[3];
    return 1;
}
/* reduz o simplexo a face que contem o ponto mais proximo da origem (todas as faces, sem ramos especiais) */
static MoV mo_reduce(MoSimplex *s) {
    double best = MO_INF; int bm = 1; double bl[4] = {1, 0, 0, 0}; MoV bv = s->v[0].w;
    for (int m = 1; m < 1 << s->n; m++) {
        MoV p[4]; double l[4] = {0, 0, 0, 0}; int k = 0, ok = 1;
        for (int i = 0; i < s->n; i++) if (m >> i & 1) p[k++] = s->v[i].w;
        if (!mo_affine(p, k, l)) continue;
        for (int i = 0; i < k; i++) if (l[i] < 0) { ok = 0; break; }
        if (!ok) continue;
        MoV v = {0, 0, 0};
        if (k < 4) for (int i = 0; i < k; i++) v = mo_mad(v, p[i], l[i]);
        const double d = mo_len2(v);
        if (d < best) { best = d; bm = m; bv = v; memcpy(bl, l, sizeof bl); }
    }
    int k = 0;
    for (int i = 0; i < s->n; i++) if (bm >> i & 1) { s->v[k] = s->v[i]; s->l[k] = bl[k]; k++; }
    s->n = k;
    return bv;
}
/* distancia entre os nucleos; 1 = separados (v = a - b), 0 = cruzados ou encostados */
static int mo_gjk(const MoShape *a, MoX xa, const MoShape *b, MoX xb, MoSimplex *s, MoV *vout, int *iter) {
    MoV d = mo_sub(xb.p, xa.p); if (mo_len2(d) < 1e-20) d = mo_v(1, 0, 0);
    memset(s, 0, sizeof *s); s->n = 1; s->l[0] = 1; s->v[0] = mo_sv(a, xa, b, xb, d);
    MoV v = s->v[0].w;
    int it = 0;
    for (; it < 64; it++) {
        const double vv = mo_len2(v);
        if (vv < 1e-22 || s->n == 4) { *iter = it; *vout = v; return 0; }
        const MoSV w = mo_sv(a, xa, b, xb, mo_neg(v));
        if (vv - mo_dot(v, w.w) <= 1e-13 * vv) break;
        int dup = 0; for (int i = 0; i < s->n; i++) if (mo_len2(mo_sub(s->v[i].w, w.w)) == 0) dup = 1;
        if (dup) break;
        const MoSimplex old = *s;
        s->v[s->n++] = w;
        const MoV nv = mo_reduce(s);
        if (s->n < 4 && mo_len2(nv) >= vv) { *s = old; break; }      /* sem progresso: limite da precisao */
        v = nv;
    }
    *iter = it; *vout = v;
    return 1;
}

#define MO_EPA_F 1024
typedef struct { int v[3]; MoV n; double d; } MoFace;
typedef struct { MoSV v[160]; int nv; MoFace f[MO_EPA_F]; int nf; MoV in; } MoPoly;
static void mo_face(MoPoly *p, int a, int b, int c) {
    if (p->nf >= MO_EPA_F) return;
    MoFace *f = &p->f[p->nf++]; f->v[0] = a; f->v[1] = b; f->v[2] = c;
    const MoV A = p->v[a].w, e = mo_sub(p->v[b].w, A), g = mo_sub(p->v[c].w, A), n = mo_cross(e, g);
    const double l = mo_len(n);
    if (l < 1e-14 * (mo_len2(e) + mo_len2(g))) { f->n = mo_v(0, 0, 0); f->d = MO_INF; return; }    /* face sem area: nunca escolhida */
    f->n = mo_mul(n, 1 / l);
    if (mo_dot(f->n, mo_sub(A, p->in)) < 0) { f->n = mo_neg(f->n); f->v[1] = c; f->v[2] = b; }
    f->d = mo_dot(f->n, A);
}
/* Nucleos cruzados. Comeca por um tetraedro qualquer da diferenca de Minkowski e expande a face de menor distancia
 * com sinal; por isso a origem nao precisa estar dentro do tetraedro inicial. Diferenca plana ou menor: profundidade 0. */
static MoHit mo_epa(const MoShape *a, MoX xa, const MoShape *b, MoX xb) {
    MoHit h; memset(&h, 0, sizeof h);
    MoPoly p; p.nf = 0; p.nv = 0;
    #define MO_EPA_S(d) mo_sv(a, xa, b, xb, d)
    p.v[0] = MO_EPA_S(mo_v(1, 0, 0));
    h.pa = p.v[0].a; h.pb = p.v[0].b; h.n = mo_v(0, 1, 0);
    double best = 0;
    for (int i = 0; i < 6; i++) {
        MoV d = {0, 0, 0}; mo_set(&d, i / 2, i & 1 ? -1 : 1);
        const MoSV s = MO_EPA_S(d); const double l = mo_len2(mo_sub(s.w, p.v[0].w));
        if (l > best) { best = l; p.v[1] = s; }
    }
    if (best < 1e-18) return h;                             /* dois pontos no mesmo lugar */
    const MoV u = mo_norm(mo_sub(p.v[1].w, p.v[0].w)), q1 = mo_perp(u), q2 = mo_cross(u, q1);
    best = 0;
    for (int i = 0; i < 8; i++) {
        const double t = i * MO_PI / 4; const MoSV s = MO_EPA_S(mo_add(mo_mul(q1, cos(t)), mo_mul(q2, sin(t))));
        MoV r = mo_sub(s.w, p.v[0].w); r = mo_mad(r, u, -mo_dot(r, u));
        if (mo_len2(r) > best) { best = mo_len2(r); p.v[2] = s; }
    }
    MoSimplex sx; MoV v; int it;
    if (best < 1e-18) { h.n = q1; goto flat; }              /* segmentos na mesma reta */
    const MoV n = mo_norm(mo_cross(u, mo_sub(p.v[2].w, p.v[0].w)));
    const MoSV s1 = MO_EPA_S(n), s2 = MO_EPA_S(mo_neg(n));
    const double h1 = mo_dot(mo_sub(s1.w, p.v[0].w), n), h2 = -mo_dot(mo_sub(s2.w, p.v[0].w), n);
    if (h1 < 1e-9 && h2 < 1e-9) {                           /* planos: o cruzamento de dois segmentos, por exemplo */
        h.n = mo_dot(n, mo_sub(xa.p, xb.p)) < 0 ? mo_neg(n) : n;
    flat:
        mo_gjk(a, xa, b, xb, &sx, &v, &it); h.pa = h.pb = mo_v(0, 0, 0);
        for (int i = 0; i < sx.n; i++) { h.pa = mo_mad(h.pa, sx.v[i].a, sx.l[i]); h.pb = mo_mad(h.pb, sx.v[i].b, sx.l[i]); }
        return h;
    }
    p.v[3] = h1 > h2 ? s1 : s2; p.nv = 4;
    p.in = mo_mul(mo_add(mo_add(p.v[0].w, p.v[1].w), mo_add(p.v[2].w, p.v[3].w)), 0.25);
    mo_face(&p, 0, 1, 2); mo_face(&p, 0, 1, 3); mo_face(&p, 0, 2, 3); mo_face(&p, 1, 2, 3);
    MoFace f; int edge[MO_EPA_F][2];
    for (it = 0;; it++) {
        int bi = 0; for (int i = 1; i < p.nf; i++) if (p.f[i].d < p.f[bi].d) bi = i;
        f = p.f[bi];
        if (it >= 128 || p.nv >= 160 || f.d >= MO_INF) break;
        const MoSV s = MO_EPA_S(f.n);
        if (mo_dot(s.w, f.n) - f.d < 1e-10) break;
        const int nv = p.nv++; p.v[nv] = s;
        int ne = 0, k = 0;
        for (int i = 0; i < p.nf; i++) {
            const MoFace g = p.f[i];
            if (g.d >= MO_INF || mo_dot(g.n, s.w) - g.d <= 1e-12) { p.f[k++] = g; continue; }
            for (int j = 0; j < 3; j++) {                  /* horizonte: aresta que aparece uma vez so */
                const int e0 = g.v[j], e1 = g.v[(j + 1) % 3]; int q = 0;
                for (; q < ne; q++) if (edge[q][0] == e1 && edge[q][1] == e0) break;
                if (q < ne) { ne--; edge[q][0] = edge[ne][0]; edge[q][1] = edge[ne][1]; }
                else if (ne < MO_EPA_F) { edge[ne][0] = e0; edge[ne][1] = e1; ne++; }
            }
        }
        p.nf = k;
        for (int i = 0; i < ne; i++) mo_face(&p, edge[i][0], edge[i][1], nv);
        if (!p.nf) break;
    }
    #undef MO_EPA_S
    if (f.d >= MO_INF) return h;
    MoV t[3]; double l[3]; const MoV c = mo_mul(f.n, f.d);
    for (int i = 0; i < 3; i++) t[i] = mo_sub(p.v[f.v[i]].w, c);
    if (!mo_affine(t, 3, l)) { l[0] = 1; l[1] = l[2] = 0; }
    h.pa = h.pb = mo_v(0, 0, 0);
    for (int i = 0; i < 3; i++) { h.pa = mo_mad(h.pa, p.v[f.v[i]].a, l[i]); h.pb = mo_mad(h.pb, p.v[f.v[i]].b, l[i]); }
    /* a origem esta a d da face: mover A por -n * d desfaz a sobreposicao */
    h.dist = -(f.d > 0 ? f.d : 0); h.n = mo_neg(f.n); h.iter = it;
    return h;
}
/* distancia com sinal entre duas formas quaisquer */
static MoHit mo_collide(const MoShape *a, MoX xa, const MoShape *b, MoX xb) {
    MoHit h; memset(&h, 0, sizeof h);
    MoSimplex s; MoV v; int it;
    if (mo_gjk(a, xa, b, xb, &s, &v, &it)) {
        const double l = mo_len(v);
        for (int i = 0; i < s.n; i++) { h.pa = mo_mad(h.pa, s.v[i].a, s.l[i]); h.pb = mo_mad(h.pb, s.v[i].b, s.l[i]); }
        h.n = mo_mul(v, 1 / l); h.dist = l; h.iter = it;
    } else h = mo_epa(a, xa, b, xb);
    h.pa = mo_mad(h.pa, h.n, -a->r); h.pb = mo_mad(h.pb, h.n, b->r); h.dist -= a->r + b->r;
    return h;
}

/* ---- SAT de caixas, com superficie de contato ---- */
typedef struct { MoV n; int count; MoV p[4]; double depth[4]; double pen; int axis; } MoManifold;    /* p: no meio da penetracao */
static int mo_clip(MoV *poly, int n, MoV pn, double pd) {      /* fica o lado dot(pn, x) <= pd (Sutherland-Hodgman) */
    MoV out[16]; int k = 0;
    for (int i = 0; i < n; i++) {
        const MoV a = poly[i], b = poly[(i + 1) % n]; const double da = mo_dot(pn, a) - pd, db = mo_dot(pn, b) - pd;
        if (da <= 0 && k < 16) out[k++] = a;
        if (da * db < 0 && k < 16) out[k++] = mo_lerp(a, b, da / (da - db));
    }
    memcpy(poly, out, (size_t)k * sizeof *out);
    return k;
}
static int mo_sat_box(MoV ea, MoX xa, MoV eb, MoX xb, MoManifold *m) {
    MoV A[3], B[3]; const double a[3] = {ea.x, ea.y, ea.z}, b[3] = {eb.x, eb.y, eb.z};
    for (int i = 0; i < 3; i++) { const MoV u = mo_v(i == 0, i == 1, i == 2); A[i] = mo_rot(xa.q, u); B[i] = mo_rot(xb.q, u); }
    const MoV d = mo_sub(xa.p, xb.p);
    double best = MO_INF; int bi = 0; MoV bn = {0, 1, 0};
    memset(m, 0, sizeof *m);
    for (int i = 0; i < 15; i++) {
        MoV n = i < 3 ? A[i] : i < 6 ? B[i - 3] : mo_cross(A[(i - 6) / 3], B[(i - 6) % 3]);
        const double l = mo_len(n);
        if (l < 1e-8) continue;                             /* arestas paralelas: as faces ja cobrem */
        n = mo_mul(n, 1 / l);
        double r = 0; for (int k = 0; k < 3; k++) r += a[k] * fabs(mo_dot(A[k], n)) + b[k] * fabs(mo_dot(B[k], n));
        const double s = mo_dot(d, n), pen = r - fabs(s);
        if (pen < 0) return 0;                              /* eixo separador */
        /* a aresta so ganha com folga: a face da mais pontos e nao troca de quadro a quadro */
        if (pen < best - (i >= 6 ? 1e-9 + 1e-3 * best : 1e-9)) { best = pen; bi = i; bn = s < 0 ? mo_neg(n) : n; }
    }
    m->n = bn; m->pen = best; m->axis = bi;
    if (bi >= 6) {                                          /* aresta com aresta: o ponto entre as duas retas */
        MoV pa = xa.p, pb = xb.p; const int ia = (bi - 6) / 3, ib = (bi - 6) % 3;
        for (int k = 0; k < 3; k++) {
            if (k != ia) pa = mo_mad(pa, A[k], mo_dot(A[k], bn) > 0 ? -a[k] : a[k]);
            if (k != ib) pb = mo_mad(pb, B[k], mo_dot(B[k], bn) > 0 ? b[k] : -b[k]);
        }
        const MoV u = A[ia], v = B[ib], w = mo_sub(pa, pb); const double uv = mo_dot(u, v), dd = 1 - uv * uv;
        const double s = (uv * mo_dot(v, w) - mo_dot(u, w)) / dd, t = (mo_dot(v, w) - uv * mo_dot(u, w)) / dd;
        m->p[0] = mo_mul(mo_add(mo_mad(pa, u, s), mo_mad(pb, v, t)), 0.5); m->depth[0] = best; m->count = 1;
        return 1;
    }
    /* face de referencia R, face incidente I recortada pelos lados de R */
    const int refA = bi < 3; const MoV *R = refA ? A : B, *I = refA ? B : A;
    const double *r = refA ? a : b, *q = refA ? b : a; const MoV rc = refA ? xa.p : xb.p, ic = refA ? xb.p : xa.p;
    const int ax = bi % 3; const MoV rn = refA ? mo_neg(bn) : bn;       /* normal para fora de R, na direcao do outro */
    int in = 0; double top = -1; for (int k = 0; k < 3; k++) { const double t = fabs(mo_dot(I[k], rn)); if (t > top + 1e-12) { top = t; in = k; } }
    const double sg = mo_dot(I[in], rn) > 0 ? -1 : 1; const int i1 = (in + 1) % 3, i2 = (in + 2) % 3;
    const MoV fc = mo_mad(ic, I[in], sg * q[in]);
    MoV poly[16]; int n = 4;
    for (int k = 0; k < 4; k++) poly[k] = mo_mad(mo_mad(fc, I[i1], (k == 0 || k == 3 ? 1 : -1) * q[i1]), I[i2], (k < 2 ? 1 : -1) * q[i2]);
    for (int k = 1; k < 3; k++) {
        const int s = (ax + k) % 3; const double c = mo_dot(R[s], rc);
        n = mo_clip(poly, n, R[s], c + r[s]);
        n = mo_clip(poly, n, mo_neg(R[s]), -c + r[s]);
    }
    const double pd = mo_dot(rn, rc) + r[ax]; MoV pt[16]; double dp[16]; int k = 0;
    for (int i = 0; i < n; i++) { const double e = pd - mo_dot(rn, poly[i]); if (e >= -1e-9) { pt[k] = mo_mad(poly[i], rn, e / 2); dp[k++] = e; } }
    if (k > 4) {      /* 4 pontos: o mais fundo, o mais longe dele e os extremos de area dos dois lados */
        int c[4] = {0, 0, -1, -1}; double v = -MO_INF, hi = 0, lo = 0;
        for (int i = 0; i < k; i++) if (dp[i] > v + 1e-9) { v = dp[i]; c[0] = i; }
        v = -1; for (int i = 0; i < k; i++) { const double t = mo_len2(mo_sub(pt[i], pt[c[0]])); if (t > v) { v = t; c[1] = i; } }
        for (int i = 0; i < k; i++) {
            const double t = mo_dot(rn, mo_cross(mo_sub(pt[c[1]], pt[c[0]]), mo_sub(pt[i], pt[c[0]])));
            if (t > hi) { hi = t; c[2] = i; }
            if (t < lo) { lo = t; c[3] = i; }
        }
        MoV p2[4]; double d2[4]; int w = 0;
        for (int i = 0; i < 4; i++) if (c[i] >= 0) { p2[w] = pt[c[i]]; d2[w++] = dp[c[i]]; }
        k = w; memcpy(pt, p2, (size_t)w * sizeof *p2); memcpy(dp, d2, (size_t)w * sizeof *d2);
    }
    m->count = k; for (int i = 0; i < k; i++) { m->p[i] = pt[i]; m->depth[i] = dp[i]; }
    return k > 0;
}

/* ---- varredura ---- */
#define MO_TOUCH 1e-6      /* metro: a varredura para nesta distancia */
typedef struct { double t; MoV n, p; int start; int iter; } MoCast;     /* t em [0,1]; start: ja comecou sobreposto */
/* A anda por d (so translacao). Cada passo usa o plano separador: nunca passa do primeiro toque. */
static int mo_sweep(const MoShape *a, MoX xa, MoV d, const MoShape *b, MoX xb, MoCast *c) {
    const MoV p0 = xa.p; double t = 0; MoHit h; memset(c, 0, sizeof *c); memset(&h, 0, sizeof h);
    for (int i = 0; i < 100; i++) {
        xa.p = mo_mad(p0, d, t);
        h = mo_collide(a, xa, b, xb); c->iter = i;
        const double close = -mo_dot(d, h.n);
        if (h.dist <= MO_TOUCH) {
            if (i == 0) { c->start = h.dist < 0; if (close <= 0) return 0; }     /* encostado e se afastando nao e toque */
            c->t = t; c->n = h.n; c->p = h.pb;
            return 1;
        }
        if (close <= 1e-12) return 0;
        t += (h.dist - 0.5 * MO_TOUCH) / close;
        if (t > 1) return 0;
    }
    /* raspao que nao convergiu: para aqui, sempre antes do toque; dizer que nao tocou deixaria atravessar */
    c->t = t; c->n = h.n; c->p = h.pb;
    return 1;
}
static MoX mo_integrate(MoX x, MoV v, MoV w, double t) {
    const double a = mo_len(w) * t;
    x.p = mo_mad(x.p, v, t);
    if (a > 0) x.q = mo_qnorm(mo_qmul(mo_qaxis(w, a), x.q));
    return x;
}
/* com rotacao: velocidades v (m/s) e w (rad/s) de A em relacao a B, janela [0, tmax] s; w * alcance limita o giro */
static int mo_toi(const MoShape *a, MoX xa, MoV v, MoV w, const MoShape *b, MoX xb, double tmax, MoCast *c) {
    const double spin = mo_len(w) * mo_reach(a); double t = 0; memset(c, 0, sizeof *c);
    for (int i = 0; i < 400; i++) {
        const MoHit h = mo_collide(a, mo_integrate(xa, v, w, t), b, xb); c->iter = i;
        if (h.dist <= MO_TOUCH) { c->start = i == 0; c->t = t; c->n = h.n; c->p = h.pb; return 1; }
        const double close = -mo_dot(v, h.n) + spin;
        if (close <= 1e-12) return 0;
        t += (h.dist - 0.5 * MO_TOUCH) / close;
        if (t > tmax) return 0;
    }
    return 0;
}
/* raio contra triangulo, dos dois lados (Moller e Trumbore 1997) */
static int mo_ray_tri(MoV o, MoV d, const MoV *t, double *out) {
    const MoV e1 = mo_sub(t[1], t[0]), e2 = mo_sub(t[2], t[0]), p = mo_cross(d, e2); const double det = mo_dot(e1, p);
    if (fabs(det) < 1e-14) return 0;
    const MoV s = mo_sub(o, t[0]); const double u = mo_dot(s, p) / det; if (u < -1e-9 || u > 1 + 1e-9) return 0;
    const MoV q = mo_cross(s, e1); const double v = mo_dot(d, q) / det; if (v < -1e-9 || u + v > 1 + 1e-9) return 0;
    const double r = mo_dot(e2, q) / det; if (r < 0) return 0;
    *out = r;
    return 1;
}
