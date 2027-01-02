/* ---------- studio/motion/strap.c: a alca da aljava: uma tira da rede, dobrada em volta do tronco (docs/studio/motion.md, Quiver) ----------
 * A peca e uma tira de couro reta, com fivela, feita pela rede como a aljava (gear/quiver_strap.glb, em pe). O caminho sai do corpo: da boca do tubo, por
 * cima do ombro direito, atravessa o peito, passa pela cintura esquerda e volta ao tubo pelas costas. Sao dois cortes do tronco, e em cada um a envoltoria convexa (a tira
 * esticada, que nao entra em nada), medida em cinco planos para a tira assentar na largura toda. Cada fileira da tira anda com a pele de baixo; onde algum
 * movimento empurra a roupa contra ela, ela ja sai afastada. Sem fivela no meio, ou sem tronco para dar a volta, a aljava fica sem alca e isso e dito. */
enum { MQS_ANG = 360, MQS_ROWS = 420, MQS_RAIL = 5 };
typedef struct { SiV c, t, b, n; double lift; int j[4]; double w[4]; } MqsRow;
typedef struct { int on, n; MqsRow r[MQS_ROWS]; double ds, width, left; char worst[24]; } MvStrap;      /* left: quanto a roupa ainda passa da face de dentro */
typedef struct { double x, y; } Mqs2;
static int mqs_cmp2(const void *a, const void *b) { const Mqs2 *p = a, *q = b; return p->x < q->x ? -1 : p->x > q->x ? 1 : p->y < q->y ? -1 : p->y > q->y; }
static int mqs_cmpf(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static int mqs_hull(Mqs2 *p, int n, Mqs2 *o) {
    qsort(p, (size_t)n, sizeof *p, mqs_cmp2); int k = 0;
    for (int s = 0; s < 2; s++) { const int base = k; for (int i = 0; i < n; i++) { const Mqs2 q = p[s ? n - 1 - i : i]; while (k >= base + 2 && (o[k - 1].x - o[k - 2].x) * (q.y - o[k - 2].y) - (o[k - 1].y - o[k - 2].y) * (q.x - o[k - 2].x) <= 0) k--; o[k++] = q; } k--; }
    return k;
}
/* distancia do centro ate a envoltoria na direcao a */
static double mqs_reach(const Mqs2 *h, int n, Mqs2 c, double a) {
    const double dx = cos(a), dy = sin(a); double best = 0; for (int i = 0; i < n; i++) { const Mqs2 p = h[i], q = h[(i + 1) % n]; const double ex = q.x - p.x, ey = q.y - p.y, d = dx * ey - dy * ex; if (fabs(d) < 1e-12) continue; const double t = ((p.x - c.x) * ey - (p.y - c.y) * ex) / d, u = ((p.x - c.x) * dy - (p.y - c.y) * dx) / d; if (t > 0 && u >= -1e-9 && u <= 1 + 1e-9) best = si_max(best, t); } return best;
}
/* um trecho do caminho: o corte do tronco pelo plano em pe que passa por O e to, da direcao de a ate a de b. over: por cima do ombro, e so ate a linha de b
 * (abaixo dela o saiote abre e levaria a tira para o quadril) */
static int mqs_arc(const SiModel *m, const char *body, SiV O, SiV to, SiV a, SiV b, int over, double h, SiV *C, SiV *B) {
    const SiV e2 = si_v(0, 0, 1); SiV e1 = si_sub(to, O); e1.z = 0; e1 = si_unit(e1); const SiV N = si_cross(e1, e2); const double lim = si_dot(si_sub(b, O), e1); Mqs2 *pt[MQS_RAIL], *hl[MQS_RAIL]; int np[MQS_RAIL] = {0}, nh[MQS_RAIL], ok = 1; const size_t cap = 3 * (size_t)m->nt + 8;
    for (int q = 0; q < MQS_RAIL; q++) { pt[q] = xalloc(cap, sizeof **pt); hl[q] = xalloc(2 * cap, sizeof **hl); }
    for (int t = 0; t < m->nt; t++) { const int *v = m->T[t].v; if (!body[v[0]] || !body[v[1]] || !body[v[2]]) continue; SiV p[3]; double d[3]; for (int e = 0; e < 3; e++) { p[e] = si_sub(si_f3(m->V[v[e]].p), O); d[e] = si_dot(p[e], N); }
        for (int q = 0; q < MQS_RAIL; q++) { const double at = h * (q - 2) / 2; for (int e = 0; e < 3; e++) { const int f = (e + 1) % 3; const double x = d[e] - at, y = d[f] - at; if ((x > 0) == (y > 0)) continue; const SiV z = si_mix(p[e], p[f], x / (x - y)); const Mqs2 o = {si_dot(z, e1), z.z}; if (!over || o.x <= lim) pt[q][np[q]++] = o; } } }
    const SiV w[2] = {si_sub(a, O), si_sub(b, O)}; for (int q = 0; q < MQS_RAIL; q++) { ok &= np[q] >= 12; for (int e = 0; e < 2; e++) pt[q][np[q]++] = (Mqs2){si_dot(w[e], e1), w[e].z}; nh[q] = mqs_hull(pt[q], np[q], hl[q]); ok &= nh[q] > 5; }
    if (ok) {
        double lx = 1e9, hx = -1e9, ly = 1e9, hy = -1e9; for (int i = 0; i < nh[2]; i++) { lx = si_min(lx, hl[2][i].x); hx = si_max(hx, hl[2][i].x); ly = si_min(ly, hl[2][i].y); hy = si_max(hy, hl[2][i].y); } const Mqs2 c = {(lx + hx) / 2, (ly + hy) / 2}; double an[2]; for (int e = 0; e < 2; e++) an[e] = atan2(w[e].z - c.y, si_dot(w[e], e1) - c.x);
        double go = remainder(an[1] - an[0], 2 * SI_PI); if (over && sin(an[0] + go / 2) < 0) go += go > 0 ? -2 * SI_PI : 2 * SI_PI;      /* pela frente */
        for (int i = 0; i <= MQS_ANG; i++) { const double g = an[0] + go * i / MQS_ANG; double R[MQS_RAIL]; for (int q = 0; q < MQS_RAIL; q++) R[q] = mqs_reach(hl[q], nh[q], c, g); const double mid = si_max(si_max(R[1], R[3]), si_max(R[2], (R[0] + R[4]) / 2)), slope = si_clamp((R[4] - R[0]) / (2 * h), -.8, .8);
            const SiV out = si_add(si_mul(e1, cos(g)), si_mul(e2, sin(g))); C[i] = si_add(O, si_add(si_add(si_mul(e1, c.x), si_mul(e2, c.y)), si_mul(out, mid))); B[i] = si_unit(si_add(N, si_mul(out, slope))); } }
    for (int q = 0; q < MQS_RAIL; q++) { free(pt[q]); free(hl[q]); } return ok;
}
/* o caminho e os pesos; 0: nao da a volta */
static int mqs_path(MvStrap *s, const MvQuiver *u, const SiModel *m, const MvRig *r) {
    const double k = si_clamp(r->H / 1.75, .4, 1.5), h = .021 * k; s->width = 2 * h; char *part = xalloc((size_t)m->nb, 1), *body = xalloc((size_t)m->nv + 1, 1); mqv_parts(m, r, part); for (int i = 0; i < r->nn; i++) part[r->neck[i]] = 1;      /* o pescoco fica de fora: a tira passa ao lado dele */
    for (int i = 0; i < m->nv; i++) body[i] = part[mqv_main(&m->V[i])] == 0; free(part);
    const SiV gy = si_v(0, r->gy, 0), ch = si_add(r->J[u->bone], gy), sh = si_add(r->J[r->map[SH_RUA]], gy), hp = si_add(r->J[r->map[SH_HIPS]], gy); const double side = sh.x < ch.x ? -1 : 1, ax = ch.x + .58 * (sh.x - ch.x), yw = hp.y + .42 * (sh.y - hp.y);
    const SiV U = si_add(u->o, si_qrot(u->q, si_v(0, u->y1 - .05 * k, -.85 * u->rad))), D = si_add(u->o, si_qrot(u->q, si_v(0, u->y0 + .02 * k, -.85 * u->rad))); SiV A = si_v(0, -1e9, 0), W = si_v(side * 1e9, 0, 0);      /* as pontas, na parede do tubo que olha para as costas; A: alto do ombro; W: cintura do outro lado */
    for (int i = 0; i < m->nv; i++) { if (!body[i]) continue; const SiV p = si_f3(m->V[i].p); if (fabs(p.x - ax) < .015 * k && p.y > A.y) A = p; if (fabs(p.y - yw) < .02 * k && -side * p.x > -side * W.x) W = p; }
    int ok = A.y > sh.y - .1 * k && fabs(W.x) < 1e8; if (ok) W.z = (W.z + A.z) / 2; enum { MQS_ALL = 2 * MQS_ANG + 1 }; static SiV P[MQS_ALL + 1], B[MQS_ALL + 1];
    ok = ok && mqs_arc(m, body, A, W, U, W, 1, h, P, B) && mqs_arc(m, body, W, D, W, D, 0, h, P + MQS_ANG + 1, B + MQS_ANG + 1);
    if (ok) {
        const SiV turn = P[MQS_ANG]; if (si_dot(B[MQS_ANG], B[MQS_ANG + 1]) < 0) for (int i = MQS_ANG + 1; i <= MQS_ALL; i++) B[i] = si_mul(B[i], -1); double len = 0;
        for (int i = 1; i <= MQS_ALL; i++) len += si_len(si_sub(P[i], P[i - 1])); s->ds = si_max(.008 * k, len / (MQS_ROWS - 1)); s->n = (int)(len / s->ds) + 1; double at = 0; int z = 0;
        for (int i = 0; i < s->n; i++) { const double want = len * i / (s->n - 1); while (z < MQS_ALL - 1 && at + si_len(si_sub(P[z + 1], P[z])) < want) { at += si_len(si_sub(P[z + 1], P[z])); z++; } const double f = si_clamp((want - at) / si_max(si_len(si_sub(P[z + 1], P[z])), 1e-9), 0, 1); s->r[i].c = si_mix(P[z], P[z + 1], f); s->r[i].b = si_mix(B[z], B[z + 1], f); } s->ds = len / (s->n - 1);
        /* as pontas chegam ao tubo, que nao esta bem no plano do corte */
        const SiV du = si_sub(U, s->r[0].c), dd = si_sub(D, s->r[s->n - 1].c); int jn = 0; double near = 1e9; for (int i = 0; i < s->n; i++) { const double a = si_clamp(1 - i * s->ds / (.2 * k), 0, 1), b = si_clamp(1 - (s->n - 1 - i) * s->ds / (.2 * k), 0, 1); s->r[i].c = si_add(s->r[i].c, si_add(si_mul(du, a * a * (3 - 2 * a)), si_mul(dd, b * b * (3 - 2 * b)))); const double d = si_len(si_sub(s->r[i].c, turn)); if (d < near) { near = d; jn = i; } }
        for (int it = 0; it < 60; it++) { SiV lc = s->r[0].c, lb = s->r[0].b; for (int i = 1; i + 1 < s->n; i++) { const double e = (i - jn) * s->ds / (.07 * k), w = si_max(exp(-e * e), it < 8 ? .15 : 0); const SiV oc = s->r[i].c, ob = s->r[i].b; s->r[i].c = si_mix(oc, si_mul(si_add(lc, s->r[i + 1].c), .5), w / 2); s->r[i].b = si_mix(ob, si_mul(si_add(lb, s->r[i + 1].b), .5), .5); lc = oc; lb = ob; } }      /* na cintura os dois trechos viram um arco */
        SiV mid = si_v(0, 0, 0); for (int i = 0; i < s->n; i++) mid = si_add(mid, si_mul(s->r[i].c, 1. / s->n));
        for (int i = 0; i < s->n; i++) { MqsRow *o = &s->r[i]; o->t = si_unit(si_sub(s->r[i + 1 < s->n ? i + 1 : i].c, s->r[i ? i - 1 : 0].c)); const SiV b = si_unit(si_sub(o->b, si_mul(o->t, si_dot(o->b, o->t)))); o->b = b; o->n = si_cross(b, o->t); o->lift = .002 * k; }
        { double out = 0; for (int i = 0; i < s->n; i++) out += si_dot(s->r[i].n, si_sub(s->r[i].c, mid)); if (out < 0) for (int i = 0; i < s->n; i++) { s->r[i].n = si_mul(s->r[i].n, -1); s->r[i].b = si_mul(s->r[i].b, -1); } }
        /* a pele de baixo: a media dos pesos em volta, alisada ao longo da tira; nas pontas, o osso da aljava */
        float *acc = xalloc((size_t)s->n * (size_t)m->nb, sizeof *acc), *tmp = xalloc((size_t)s->n * (size_t)m->nb, sizeof *tmp);
        for (int i = 0; i < s->n; i++) { for (double R = .03 * k; R < .5 * k; R *= 1.5) { double sum = 0; for (int v = 0; v < m->nv; v++) { if (!body[v]) continue; const SiV d = si_sub(si_f3(m->V[v].p), s->r[i].c); if (fabs(d.x) > R || fabs(d.y) > R || fabs(d.z) > R) continue; const double l = si_len(d); if (l >= R) continue; const double w = 1 - l / R; sum += w; for (int e = 0; e < 4; e++) acc[(size_t)i * m->nb + m->V[v].j[e]] += (float)(w * m->V[v].w[e]); } if (sum > 3) { for (int b = 0; b < m->nb; b++) acc[(size_t)i * m->nb + b] /= (float)sum; break; } memset(acc + (size_t)i * m->nb, 0, (size_t)m->nb * sizeof *acc); } }
        const int reach = (int)(.05 * k / s->ds) + 1; for (int i = 0; i < s->n; i++) { double sum = 0; for (int o = -reach; o <= reach; o++) { const int q = i + o < 0 ? 0 : i + o >= s->n ? s->n - 1 : i + o; const double w = reach + 1 - abs(o); sum += w; for (int b = 0; b < m->nb; b++) tmp[(size_t)i * m->nb + b] += (float)w * acc[(size_t)q * m->nb + b]; } for (int b = 0; b < m->nb; b++) tmp[(size_t)i * m->nb + b] /= (float)sum; }
        for (int i = 0; i < s->n; i++) { float *w = tmp + (size_t)i * m->nb; const double e = (i < s->n - 1 - i ? i : s->n - 1 - i) * s->ds, f = si_clamp((e - .06 * k) / (.10 * k), 0, 1); for (int b = 0; b < m->nb; b++) w[b] *= (float)f; w[u->bone] += (float)(1 - f); double sum = 0; for (int q = 0; q < 4; q++) { int top = 0; for (int b = 1; b < m->nb; b++) if (w[b] > w[top]) top = b; s->r[i].j[q] = top; s->r[i].w[q] = w[top]; sum += w[top]; w[top] = 0; } for (int q = 0; q < 4; q++) s->r[i].w[q] /= si_max(sum, 1e-9); }
        free(acc); free(tmp);
    }
    free(body); return ok && s->n > 20;
}
static SiM mqs_blend(const SiM *S, const int *j, const double *w) { SiM o; memset(&o, 0, sizeof o); for (int e = 0; e < 4; e++) if (w[e] > 0) for (int z = 0; z < 16; z++) o.m[z] += w[e] * S[j[e]].m[z]; return o; }
/* em seis instantes de cada movimento, quanto a roupa de baixo passa da face de dentro de cada fileira; a tira sai afastada o que cobre 97% deles */
static void mqs_settle(MvStrap *s, const SiModel *m, const MvRig *r) {
    const double k = si_clamp(r->H / 1.75, .4, 1.5); char *part = xalloc((size_t)m->nb, 1); mqv_parts(m, r, part); typedef struct { int v, row; } Near; Near *q = NULL; int n = 0, cap = 0; const int step = 2;
    for (int v = 0; v < m->nv; v++) { if (part[mqv_main(&m->V[v])]) continue; const SiV p = si_f3(m->V[v].p); int at = -1; double best = 1e9; for (int i = 0; i < s->n; i += step) { const SiV d = si_sub(p, s->r[i].c); const double l = si_len(d); if (l < best) { best = l; at = i; } } if (at < 0 || best > .08 * k) continue;
        const SiV d = si_sub(p, s->r[at].c); if (fabs(si_dot(d, s->r[at].b)) > .5 * s->width || fabs(si_dot(d, s->r[at].t)) > 2 * s->ds) continue; if (n == cap) { cap = cap ? 2 * cap : 4096; q = realloc(q, (size_t)cap * sizeof *q); if (!q) die("out of memory"); } q[n++] = (Near){v, at}; }
    int np = 0; for (int c = 0; c < m->nc; c++) np += 6; float *deep = xalloc((size_t)s->n * (size_t)(np + 1), sizeof *deep); SiM *G = xalloc((size_t)m->nb, sizeof *G), *N = xalloc((size_t)m->nb, sizeof *N), *S = xalloc((size_t)m->nb, sizeof *S), *M = xalloc((size_t)s->n, sizeof *M); si_globals(m, G); for (int b = 0; b < m->nb; b++) G[b] = si_minv(G[b]); double *up = xalloc((size_t)s->n, sizeof *up);
    for (int pass = 0; pass < 2; pass++) {
        memset(deep, 0, (size_t)s->n * (size_t)(np + 1) * sizeof *deep); int z = 0; s->left = 0; s->worst[0] = 0;
        for (int c = 0; c < m->nc; c++) for (int e = 0; e < 6; e++, z++) { si_pose(m, &m->C[c], m->C[c].dur * e / 6, N); for (int b = 0; b < m->nb; b++) S[b] = si_mm(N[b], G[b]); for (int i = 0; i < s->n; i += step) M[i] = mqs_blend(S, s->r[i].j, s->r[i].w);
            for (int i = 0; i < n; i++) { const SiVx *v = &m->V[q[i].v]; const MqsRow *o = &s->r[q[i].row]; int j[4]; double w[4]; for (int a = 0; a < 4; a++) { j[a] = v->j[a]; w[a] = v->w[a]; } const SiM X = mqs_blend(S, j, w); const SiV p = si_mp(&X, si_f3(v->p)), a = si_mp(&M[q[i].row], si_add(o->c, si_mul(o->n, o->lift))); const double in = si_dot(si_sub(p, a), si_unit(si_md(&M[q[i].row], o->n))); float *d = &deep[(size_t)q[i].row * (size_t)(np + 1) + (size_t)z]; if (in > *d) *d = (float)in; } }
        for (int i = 0; i < s->n; i++) { up[i] = 0; if (i % step || !np) continue; float *d = deep + (size_t)i * (size_t)(np + 1); int w = 0; for (int e = 1; e < np; e++) if (d[e] > d[w]) w = e; if (d[w] > s->left) { s->left = d[w]; snprintf(s->worst, sizeof s->worst, "%.23s", m->C[w / 6].name); } qsort(d, (size_t)np, sizeof *d, mqs_cmpf); up[i] = d[np * 97 / 100]; }
        if (pass) { s->left = 0; for (int i = 0; i < s->n; i++) s->left = si_max(s->left, up[i]); break; }
        const int R = (int)(.05 * k / s->ds) + 1; for (int i = 0; i < s->n; i++) { double top = 0; for (int o = -R; o <= R; o++) if (i + o >= 0 && i + o < s->n) top = si_max(top, up[i + o] * (1 - .5 * abs(o) / R)); s->r[i].lift += si_min(top, .010 * k); }
        for (int it = 0; it < 8; it++) { double last = s->r[0].lift; for (int i = 1; i + 1 < s->n; i++) { const double o = s->r[i].lift; s->r[i].lift = .5 * o + .25 * (last + s->r[i + 1].lift); last = o; } }
    }
    free(part); free(q); free(deep); free(G); free(N); free(S); free(M); free(up);
}
/* fatia o triangulo t (pos, no sistema da peca) em lo <= y <= hi e soma as partes, ja na tira: s = s0 + dir * (y - y0) */
typedef struct { double x, y, z; SiVx v; } MqsPt;
static MqsPt mqs_lerp(const MqsPt *a, const MqsPt *b, double t) { MqsPt o = *a; o.x += (b->x - a->x) * t; o.y += (b->y - a->y) * t; o.z += (b->z - a->z) * t; for (int e = 0; e < 3; e++) o.v.n[e] += (float)((b->v.n[e] - a->v.n[e]) * t); for (int e = 0; e < 2; e++) o.v.t[e] += (float)((b->v.t[e] - a->v.t[e]) * t); return o; }
static int mqs_cut(const MqsPt *in, int n, double at, int above, MqsPt *o) { int k = 0; for (int i = 0; i < n; i++) { const MqsPt *a = &in[i], *b = &in[(i + 1) % n]; const double da = above ? a->y - at : at - a->y, db = above ? b->y - at : at - b->y; if (da >= 0) o[k++] = *a; if ((da >= 0) != (db >= 0)) o[k++] = mqs_lerp(a, b, da / (da - db)); } return k; }
/* a tira pronta entra no modelo como um objeto proprio, "quiver_strap", com os pesos do caminho */
static int mqs_add(SiModel *m, const MvStrap *s, SiModel *g, double k) {
    SiV lo, hi; si_box(g, &lo, &hi); const double H = hi.y - lo.y; const int wide = fabs(log((hi.x - lo.x) / (.16 * H) + 1e-6)) <= fabs(log((hi.z - lo.z) / (.16 * H) + 1e-6));      /* a tira e pedida com a largura de um sexto do comprimento; a rede as vezes inventa uma profundidade de tijolo, e o acabamento vira o lado largo para a frente */ if (!g->nt || H < 2 * (wide ? hi.x - lo.x : hi.z - lo.z)) return 0;
    enum { B = 64 }; double mn[B], mx[B], w0[B], w1[B]; for (int i = 0; i < B; i++) { mn[i] = w0[i] = 1e9; mx[i] = w1[i] = -1e9; } MqsPt *p = xalloc((size_t)g->nv + 1, sizeof *p);
    for (int i = 0; i < g->nv; i++) { const float *q = g->V[i].p, *nn = g->V[i].n; MqsPt *o = &p[i]; o->v = g->V[i]; o->x = wide ? q[0] - (lo.x + hi.x) / 2 : (lo.z + hi.z) / 2 - q[2]; o->z = wide ? q[2] : q[0]; o->y = q[1] - lo.y; if (!wide) { const float a = -nn[2], b = nn[0]; o->v.n[0] = a; o->v.n[2] = b; } const int b = (int)si_clamp(o->y / H * B, 0, B - 1); mn[b] = si_min(mn[b], o->z); mx[b] = si_max(mx[b], o->z); w0[b] = si_min(w0[b], o->x); w1[b] = si_max(w1[b], o->x); }
    float th[B], wd[B], bk[B]; for (int i = 0; i < B; i++) { if (mx[i] < mn[i]) { mn[i] = i ? mn[i - 1] : 0; mx[i] = i ? mx[i - 1] : 0; w0[i] = i ? w0[i - 1] : 0; w1[i] = i ? w1[i - 1] : 0; } th[i] = (float)(mx[i] - mn[i]); wd[i] = (float)(w1[i] - w0[i]); bk[i] = (float)mn[i]; }
    float a[B], b[B], c[B]; memcpy(a, th, sizeof a); memcpy(b, wd, sizeof b); memcpy(c, bk, sizeof c); qsort(a, B, sizeof *a, mqs_cmpf); qsort(b, B, sizeof *b, mqs_cmpf); qsort(c, B, sizeof *c, mqs_cmpf); const double T = si_max(a[B * 2 / 5], 1e-4), sc = s->width / si_max(b[B * 2 / 5], 1e-4), sz = si_min(sc, .0045 * k / T); double back = c[B / 2];
    { float f[B], g2[B]; for (int i = 0; i < B; i++) f[i] = g2[i] = (float)mx[i]; qsort(g2, B, sizeof *g2, mqs_cmpf); double out = 0, in = 0; for (int i = B / 4; i < B * 3 / 4; i++) { out = si_max(out, f[i] - g2[B / 2]); in = si_max(in, back - mn[i]); }
      if (in > 1.3 * out && in > .5 * T) { for (int i = 0; i < g->nv; i++) { p[i].x = -p[i].x; p[i].z = -p[i].z; p[i].v.n[0] = -p[i].v.n[0]; p[i].v.n[2] = -p[i].v.n[2]; } back = -g2[B / 2]; } }      /* a peca veio de costas */
    /* a fivela: o trecho grosso perto do meio; o resto, ate perto da ponta, se repete espelhado */
    const double W = s->width / sc; float fr[B], big[B]; for (int i = 0; i < B; i++) { fr[i] = -1e9f; big[i] = (float)si_max(th[i] / T, 1 + 3 * (wd[i] / W - 1)); } for (int i = 0; i < g->nv; i++) { const int b = (int)si_clamp(p[i].y / H * B, 0, B - 1); fr[b] = si_max(fr[b], (float)p[i].z); } qsort(fr, B, sizeof *fr, mqs_cmpf); const double face = si_max(fr[B / 2], back + .5 * T); double out = 0; for (int i = 0; i < g->nv; i++) if (p[i].y > .2 * H && p[i].y < .8 * H) out = si_max(out, p[i].z - face);
    const double flat = si_min((face - back) * sz, .0045 * k), zb = flat / (face - back), zo = si_min(sc, .006 * k / si_max(out, 1e-6));      /* atras nada sai do plano; na frente so a fivela, ate 6 mm */
    int f0 = B / 2, f1 = B / 2, top = B / 2; for (int i = B / 4; i < B * 3 / 4; i++) if (big[i] > big[top]) top = i; if (big[top] > 1.2) { f0 = f1 = top; while (f0 > B / 5 && (big[f0 - 1] > 1.12 || big[f0 - 2] > 1.12)) f0--; while (f1 < B * 4 / 5 && (big[f1 + 1] > 1.12 || big[f1 + 2] > 1.12)) f1++; }
    const double ya = H * (f0 - .5) / B, yb = H * (f1 + 1.5) / B, ye[2] = {.05 * H, .95 * H}; const double len = s->ds * (s->n - 1), s0 = len * .42;      /* a fivela fica no peito */
    const int mat = m->nm, img = m->ni, obj = si_oadd(m, "quiver_strap"); for (int i = 0; i < g->ni; i++) { SiImg x = g->I[i]; uint8_t *cp = xalloc(x.n, 1); memcpy(cp, x.p, x.n); si_iadd(m, cp, x.n, x.name); }
    for (int i = 0; i < g->nm; i++) { SiMat x = g->M[i]; int *tx[5] = {&x.tb, &x.tmr, &x.tn, &x.to, &x.te}; for (int e = 0; e < 5; e++) if (*tx[e] >= 0) *tx[e] += img; x.two = 1; si_madd(m, x); }
    const double y0 = (ya + yb) / 2; const int base = m->nt;
    for (int sd = -1; sd <= 1; sd += 2) { const double edge = sd > 0 ? yb : ya, end = sd > 0 ? ye[1] : ye[0], run = sd > 0 ? s->ds * (s->n - 1) - s0 : s0; double at = 0; int turn = 0; if (fabs(end - edge) < .1 * H) { free(p); return 0; }
        while (at < run) {      /* cada volta: um trecho da peca, de y = from, no sentido dir */
            const double from = !turn ? y0 : turn & 1 ? end : edge, to = !turn ? end : turn & 1 ? edge : end, dir = to > from ? 1 : -1, L = fabs(to - from) * sc;
            for (int cell = 0; cell * s->ds < L && at + cell * s->ds < run; cell++) {
                const double a0 = cell * s->ds, a1 = si_min(si_min(a0 + s->ds, L), run - at), ylo = si_min(from + dir * a0 / sc, from + dir * a1 / sc), yhi = si_max(from + dir * a0 / sc, from + dir * a1 / sc);
                for (int t = 0; t < g->nt; t++) { MqsPt q[3], u1[8], u2[8]; double tl = 1e9, tt = -1e9; for (int e = 0; e < 3; e++) { q[e] = p[g->T[t].v[e]]; tl = si_min(tl, q[e].y); tt = si_max(tt, q[e].y); } if (tt < ylo || tl > yhi) continue; int n = mqs_cut(q, 3, ylo, 1, u1); n = mqs_cut(u1, n, yhi, 0, u2); if (n < 3) continue; int id[8];
                    for (int e = 0; e < n; e++) { const double way = si_clamp((s0 + sd * (at + dir * (u2[e].y - from) * sc)) / s->ds, 0, s->n - 1.0001); const int i = (int)way; const double fr = way - i; const MqsRow *ra = &s->r[i], *rb = &s->r[i + 1]; const int flip = sd * dir < 0; SiVx v = u2[e].v; if (!g->has_c) memset(v.c, 255, sizeof v.c); v.mid = 0;
                        const SiV C = si_mix(ra->c, rb->c, fr), X = si_unit(si_mix(ra->b, rb->b, fr)), Y = si_unit(si_mix(ra->t, rb->t, fr)), Z = si_unit(si_mix(ra->n, rb->n, fr)); const double lift = ra->lift + (rb->lift - ra->lift) * fr;
                        si_put3(v.p, si_add(C, si_add(si_mul(X, u2[e].x * sc), si_mul(Z, lift + (u2[e].z < back ? 0 : u2[e].z < face ? (u2[e].z - back) * zb : flat + (u2[e].z - face) * zo))))); si_put3(v.n, si_unit(si_add(si_mul(X, v.n[0]), si_add(si_mul(Y, (flip ? -1 : 1) * v.n[1]), si_mul(Z, v.n[2] * sc / zb)))));
                        const MqsRow *ro = fr < .5 ? ra : rb; double sum = 0; for (int q4 = 0; q4 < 4; q4++) { double w = ro->w[q4] * (fr < .5 ? 1 - fr : fr); const MqsRow *ot = fr < .5 ? rb : ra; for (int o4 = 0; o4 < 4; o4++) if (ot->j[o4] == ro->j[q4]) w += ot->w[o4] * (fr < .5 ? fr : 1 - fr); v.j[q4] = (uint16_t)ro->j[q4]; v.w[q4] = (float)w; sum += w; } for (int q4 = 0; q4 < 4; q4++) v.w[q4] = (float)(v.w[q4] / si_max(sum, 1e-9)); id[e] = si_vadd(m, &v); }
                    const int flip = sd * dir < 0; for (int e = 2; e < n; e++) si_tadd(m, id[0], id[flip ? e : e - 1], id[flip ? e - 1 : e], mat + g->T[t].mat, obj); }
            }
            at += L; turn++; }
    }
    free(p); return m->nt > base;
}
