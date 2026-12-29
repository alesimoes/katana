/* ---------- body/wear_shell.c: o que tem forma propria: placa, cinto, cano de bota, colarinho, coroa, chapeu, elmo, luva, sola (docs/body/wardrobe.md) ----------
 * Uma casca mede, por raios, o corpo ja vestido em volta de um eixo (tronco, cabeca, braco, perna) ou de uma junta, estica essa medida como uma chapa e a afasta.
 * Lamelas, vinco, abas e pontas sao numeros da mesma casca. Metal fica preso a um osso so; couro e pano acompanham a pele. */
#define P_(n) (s->v[WP_##n])
typedef struct { BdV a, b, f; int mask, side; const char *bone; } WrAxis;      /* a..b: eixo; f: direcao do angulo 0 */
static int wr_axis(const WrBody *b, const char *limb, int side, WrAxis *x) {      /* 0 = nao ha este lugar */
    static const char *const BN[] = {"upper_arm", "forearm", "thigh", "shin", "foot"}; memset(x, 0, sizeof *x); x->side = side; x->f = bv(0, 0, 1); x->bone = NULL; const double sx = side ? -1 : 1;
    if (!strcmp(limb, "torso")) { x->a = bv(0, b->neck.y, wr_zc(b, b->waist)); x->b = bv(0, b->waist, x->a.z); x->mask = WR_TORSO | WR_LEGS; return 1; }
    if (!strcmp(limb, "neck")) { x->a = bv(0, b->head.y - .01, b->head.z - .035); x->b = bv(0, b->neck.y, b->neck.z - .01); x->mask = WR_HEAD | WR_TORSO; return 1; }
    if (!strcmp(limb, "head")) { double top = -9; for (int i = 0; i < b->sol.n; i++) if (fabs(b->sol.p[i].x) < .05) top = fmax(top, b->sol.p[i].y); x->b = bv(0, b->head.y + .070, b->head.z + .012); x->a = bv(0, fmax(top, b->head.y + .17), b->head.z - .004); x->mask = WR_HEAD; x->bone = "head"; return 1; }
    for (int i = 0; i < 5; i++) if (!strcmp(limb, i == 0 ? "arm" : BN[i])) { const BdV *L = i < 2 ? b->arm[side] : b->leg[side]; const int k = i < 2 ? i : i - 2; x->a = L[k]; x->b = L[k + 1]; const BdV d = bv_norm(bv_sub(x->b, x->a)); BdV f = i < 2 ? bv(sx, .6, 0) : i == 4 ? bv(0, 1, 0) : bv(0, 0, 1); x->f = bv_norm(bv_mad(f, d, -bv_dot(f, d))); x->mask = i < 2 ? (side ? WR_ARMR : WR_ARML) | (i == 0 ? WR_TORSO : 0) : side ? WR_LEGR : WR_LEGL; x->bone = BN[i]; return 1; }
    /* juntas: a casca e uma cupula */
    if (!strcmp(limb, "shoulder")) { x->b = b->arm[side][0]; x->a = bv_add(x->b, bv(sx * .10, .06, 0)); x->mask = (side ? WR_ARMR : WR_ARML) | WR_TORSO; x->bone = "upper_arm"; return 1; }
    if (!strcmp(limb, "elbow")) { x->b = b->arm[side][1]; const BdV u = bv_norm(bv_sub(b->arm[side][0], x->b)), v = bv_norm(bv_sub(b->arm[side][2], x->b)); BdV o = bv_mul(bv_norm(bv_add(u, v)), -1); if (bv_len(bv_add(u, v)) < .05) o = bv(0, 0, -1); x->a = bv_mad(x->b, o, .1); x->f = u; x->mask = side ? WR_ARMR : WR_ARML; x->bone = "forearm"; return 1; }
    if (!strcmp(limb, "knee")) { x->b = b->leg[side][1]; x->a = bv_add(x->b, bv(0, .01, .1)); x->f = bv(0, 1, 0); x->mask = side ? WR_LEGR : WR_LEGL; x->bone = "shin"; return 1; }
    return 0;
}
static int wr_two(const char *limb) { return strcmp(limb, "torso") && strcmp(limb, "neck") && strcmp(limb, "head"); }
static void wr_rigid(const WrBody *b, WrMesh *m, int v0, int v1, const char *bone, int side) {      /* um osso so; sem nome, a media dos pesos da peca */
    float av[HU_NB] = {0}; for (int i = 0; i < b->nb; i++) if (bone && !strncmp(b->B[i].name, bone, strlen(bone)) && (b->side[i] == side || b->side[i] < 0)) { av[i] = 1; break; } if (!bone) { for (int v = v0; v < v1; v++) for (int i = 0; i < b->nb; i++) av[i] += wm_w(m, v)[i]; float t = 0; for (int i = 0; i < b->nb; i++) t += av[i]; for (int i = 0; i < b->nb; i++) av[i] /= t > 0 ? t : 1; }
    for (int v = v0; v < v1; v++) memcpy(wm_w(m, v), av, (size_t)b->nb * 4);
}
static int wr_hard(const char *mat) { const WrMat *m = wr_mat(mat); return m && m->kind == WK_PLATE; }
/* borda virada: um cordao em relevo na beira da chapa */
static void wr_rim(WrMesh *m, const WrPart *s) { if (P_(rim) <= 0) return; BdV *n = wm_normals(m); const double w = P_(rim) / 1000 * 1.6; for (int v = 0; v < m->n; v++) { const double e = fmin(m->a[WA_N * v], fmin(m->a[WA_N * v + 1], m->a[WA_N * v + 2])); m->p[v] = bv_mad(m->p[v], n[v], .55 * w * exp(-pow((e - .6 * w) / w, 2))); } bd_free(n); }
static double wr_smax(double a, double b, double k) { const double h = fmax(k - fabs(a - b), 0) / k; return fmax(a, b) + h * h * k * .25; }
/* uma casca de um lado do corpo */
static WrMesh *wr_shell1(WrBody *b, const WrPart *s, int side) {
    WrAxis X; if (!wr_axis(b, s->limb, side, &X)) bd_fail("use limb=torso, neck, head, arm, forearm, thigh, shin, foot, shoulder, elbow or knee", "\"%s\" is not a place of the body", s->limb);
    const int cup = P_(dome) > 0, torso = !strcmp(s->limb, "torso"), head = !strcmp(s->limb, "head"), lames = (int)bd_clamp(P_(lames), 1, 12); const double K = .01 * wr_scale(b), gap = P_(gap) * K, gap2 = (P_(gap2) < 0 ? P_(gap) : P_(gap2)) * K, step = .007; const WrMat *mt = wr_mat(s->mat); const int metal = mt && mt->metal > .5, rigid = metal && mt->kind != WK_MAIL;
    const BdV ax = bv_norm(bv_sub(X.b, X.a)); BdV f = bv_norm(bv_mad(X.f, ax, -bv_dot(X.f, ax))); if (bv_len(bv_cross(X.f, ax)) < .05) f = bv_perp(ax); const BdV g = bv_cross(f, ax); const double L = bv_dist(X.a, X.b), turn = P_(turn) * BD_PI / 180 * (side ? -1 : 1), arc = bd_clamp(P_(arc), 3, 360) * BD_PI / 180; const int full = arc > 6.28; WrMesh *M = wm_new(b->nb);
    for (int lm = 0; lm < (cup ? 1 : lames); lm++) {
        WrMesh *m = wm_new(b->nb); double from = P_(from), to = P_(to); const double span = (to - from) / lames; if (!cup) { from += span * lm; to = from + span * (lm + 1 < lames ? 1.18 : 1); }
        /* medida: linhas ao longo, colunas em volta */
        double len; if (cup) len = P_(to) * BD_PI / 180 * .13; else if (torso) len = wr_level(b, from) - wr_level(b, to); else len = (to - from) * L; const int nv = (int)bd_clamp(ceil(fabs(len) / step), 2, 90), nu = (int)bd_clamp(ceil(arc * (torso ? .17 : head ? .11 : .075) / step), 6, 200); const int cols = full ? nu : nu + 1; double *R = BD_NEW(double, (nv + 1) * cols);
        BdV *O = BD_NEW(BdV, nv + 1), *D = BD_NEW(BdV, (nv + 1) * cols);
        for (int i = 0; i <= nv; i++) { const double t = from + (to - from) * i / nv; O[i] = cup ? bv_add(X.b, bv_mul(ax, -P_(at) * K)) : torso ? bv(0, wr_level(b, t), wr_zc(b, fmax(wr_level(b, t), b->crotch))) : head ? bv(X.b.x, X.b.y + (X.a.y - X.b.y) * t, X.b.z - .006) : bv_lerp(X.a, X.b, t);
            for (int j = 0; j < cols; j++) { const double a = turn + (full ? 2 * BD_PI * j / nu : arc * ((double)j / nu - .5)); BdV d = bv_add(bv_mul(f, cos(a)), bv_mul(g, sin(a))); if (cup) { const double th = P_(to) * BD_PI / 180 * fmax(i, .02) / nv; d = bv_add(bv_mul(ax, -cos(th)), bv_mul(bv_add(bv_mul(f, cos(a)), bv_mul(g, sin(a))), sin(th))); } D[i * cols + j] = d; const double h = wr_ray(b, O[i], d, torso ? .45 : head ? .30 : cup ? .16 : .15, X.mask, 1); R[i * cols + j] = h > 0 ? h : -1; } }
        /* buraco da medida (fora do corpo): o vizinho; depois estica como chapa */
        for (int it = 0; it < 60; it++) { int bad = 0; for (int i = 0; i <= nv; i++) for (int j = 0; j < cols; j++) if (R[i * cols + j] < 0) { double q = 0; int c = 0; const int nj[4][2] = {{i - 1, j}, {i + 1, j}, {i, full ? (j + 1) % cols : j + 1}, {i, full ? (j + cols - 1) % cols : j - 1}}; for (int z = 0; z < 4; z++) if (nj[z][0] >= 0 && nj[z][0] <= nv && nj[z][1] >= 0 && nj[z][1] < cols && R[nj[z][0] * cols + nj[z][1]] > 0) { q += R[nj[z][0] * cols + nj[z][1]]; c++; } if (c) R[i * cols + j] = q / c; else bad++; } if (!bad) break; } for (int i = 0; i < (nv + 1) * cols; i++) if (R[i] < 0) R[i] = .05;
        for (int it = 0; it < (int)P_(taut) * 6; it++) for (int i = 0; i <= nv; i++) for (int j = 0; j < cols; j++) { double q = 0; int c = 0; const int l = full ? (j + cols - 1) % cols : j - 1, r = full ? (j + 1) % cols : j + 1; if (l >= 0 && r < cols) { q += 2 * (R[i * cols + l] + R[i * cols + r]); c += 4; } if (i && i < nv) { q += R[(i - 1) * cols + j] + R[(i + 1) * cols + j]; c += 2; } if (c && q / c > R[i * cols + j]) R[i * cols + j] = q / c; }
        for (int it = 0; it < 6; it++) for (int i = 0; i <= nv; i++) for (int j = 0; j < cols; j++) { const int l = full ? (j + cols - 1) % cols : j ? j - 1 : j, r = full ? (j + 1) % cols : j + 1 < cols ? j + 1 : j, u = i ? i - 1 : i, d = i < nv ? i + 1 : i; const double q = (R[i * cols + l] + R[i * cols + r] + R[u * cols + j] + R[d * cols + j]) / 4; R[i * cols + j] += .5 * (q - R[i * cols + j]) + .0004; }
        /* forma: folga, vinco, bojo, aba da ponta, degrau de cada lamela, pontas em cima */
        int *id = BD_NEW(int, (nv + 1) * cols); for (int i = 0; i <= nv; i++) for (int j = 0; j < cols; j++) {
            const double t = (double)i / nv, a = full ? 2 * BD_PI * j / nu : arc * ((double)j / nu - .5), ac = a > BD_PI ? a - 2 * BD_PI : a, whole = cup ? t : (lm + t) / lames; double r = R[i * cols + j] + gap + (gap2 - gap) * whole; r += P_(ridge) * K * exp(-pow(ac / (cup ? .22 : .16), 2)) * (cup ? t * (2 - t) : 1) + P_(bulge) * K * sin(BD_PI * bd_clamp(whole, 0, 1)); r += P_(flute) * K * pow(t, 5) + (lames > 1 ? .0035 * t * t : 0); BdV o = O[i], d = D[i * cols + j]; BdV p = bv_mad(o, d, r);
            if (!cup && P_(points) > 0 && i == 0) {} if (P_(points) > 0 && !cup) { const double w = a / (2 * BD_PI) * P_(points), z = fabs(w - floor(w) - .5) * 2, hh = P_(point_h) * K * pow(1 - z, 1.0) * (1 - t); p.y += hh; }
            if (cup && (P_(peak) != 0 || P_(flat) > 0)) { const double k = pow(fmax(0, 1 - t), 1.3); p = bv_mad(p, ax, -P_(peak) * K * k); if (P_(peak) > 9 && P_(flat) <= 0) p.z -= P_(peak) * K * .35 * k * k; if (P_(flat) > 0) { const double y1 = X.a.y + P_(peak) * K * .9; p.y = y1 - log(1 + exp((y1 - p.y) / .006)) * .006; } }
            id[i * cols + j] = wm_vert(m, p);
        }
        for (int i = 0; i < nv; i++) for (int j = 0; j < nu; j++) { const int a = id[i * cols + j], c = id[i * cols + (j + 1) % cols], d = id[(i + 1) * cols + j], e = id[(i + 1) * cols + (j + 1) % cols], h = (full && j >= nu / 4 && j < nu * 3 / 4); if ((i + j) & 1) { wm_tri(m, a, d, c, h); wm_tri(m, c, d, e, h); } else { wm_tri(m, a, d, e, h); wm_tri(m, a, e, c, h); } }
        if (cup) { BdV q = bv(0, 0, 0); for (int j = 0; j < cols; j++) q = bv_mad(q, m->p[id[j]], 1. / cols); const int c = wm_vert(m, q); for (int j = 0; j < nu; j++) wm_tri(m, c, id[j], id[(j + 1) % cols], full && j >= nu / 4 && j < nu * 3 / 4); }
        /* para fora */
        { double v = 0; for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const BdV c = bv_mul(bv_add(bv_add(m->p[t[0]], m->p[t[1]]), m->p[t[2]]), 1. / 3), w = bv_sub(c, O[nv / 2]); v += bv_dot(bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]])), w); } if (v < 0) for (int i = 0; i < m->nt; i++) { const int t = m->t[3 * i]; m->t[3 * i] = m->t[3 * i + 1]; m->t[3 * i + 1] = t; } }
        /* aba de chapeu: continua a borda de baixo para fora */
        if (P_(brim) > 0 && cup) { const double w = P_(brim) * K, half = P_(brim_arc) * BD_PI / 360; const int nr = (int)fmax(4, w / step); int *pv = id + nv * cols; int *nw = NULL; const int flip = 0; (void)flip; int up = 0; { const int k = m->t[0]; (void)k; } for (int r = 1; r <= nr; r++) { nw = BD_NEW(int, cols); for (int j = 0; j < cols; j++) { const double a = 2 * BD_PI * j / nu, ac = a > BD_PI ? a - 2 * BD_PI : a, z = half > 3.1 ? 1 : sqrt(fmax(0, 1 - pow(ac / half, 2))), q = (double)r / nr; const BdV p0 = m->p[id[nv * cols + j]]; BdV d = bv(p0.x - X.b.x, 0, p0.z - X.b.z); if (half <= 3.1) d = bv(d.x * .45, 0, fabs(d.z) + .02); d = bv_norm(d); BdV p = bv_mad(p0, d, w * z * q); const double side_ = half <= 3.1 ? pow(p0.x / .075, 2) * .014 * q : 0; p.y += -P_(droop) * K * z * q * q - side_ * (z > 0) + (half > 3.1 && P_(droop) < 0 ? 0 : 0); nw[j] = wm_vert(m, p); if (z <= 0) { nw[j] = pv[j]; } }
              for (int j = 0; j < nu; j++) { const int a0 = pv[j], c0 = pv[(j + 1) % cols], d0 = nw[j], e0 = nw[(j + 1) % cols]; wm_tri(m, a0, d0, c0, 2 + 0 * up); wm_tri(m, c0, d0, e0, 2); } pv = nw; }
              /* mesma orientacao da copa: a face de cima da aba olha para cima */
              double v = 0; for (int i = 0; i < m->nt; i++) if (m->ch[i] == 2) { const int *t = m->t + 3 * i; v += bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]])).y; } if (v < 0) for (int i = 0; i < m->nt; i++) if (m->ch[i] == 2) { const int t = m->t[3 * i]; m->t[3 * i] = m->t[3 * i + 1]; m->t[3 * i + 1] = t; } wm_compact(m); }
        if (P_(slit) > 0 && head) { const double y0 = X.b.y + (X.a.y - X.b.y) * -.18, h = P_(slit) * K / 2; double *q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { const BdV p = m->p[i]; q[i] = p.z < X.b.z || fabs(p.x) > .068 ? .05 : fmax(fabs(p.y - y0) - h, .008 - fabs(p.x)); } wm_split(m, q, 1); bd_free(q); }
        if (X.mask == WR_LEGL || X.mask == WR_LEGR) for (int i = 0; i < m->n; i++) m->p[i].x = side ? fmin(m->p[i].x, -.004) : fmax(m->p[i].x, .004);      /* coxa grossa: a chapa de uma perna nao entra na outra */
        memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); for (int i = 0; i < m->n; i++) wr_skinw(b, g_wr_nude, m->p[i], wm_w(m, i)); if (rigid || head || (X.bone && strcmp(s->limb, "shin"))) wr_rigid(b, m, 0, m->n, !strcmp(s->limb, "shoulder") ? "upper_arm" : torso && P_(from) >= 0 ? "pelvis" : X.bone, side); else wm_ease(m, 12);
        wr_flatten(b, m); { double lo = 9; for (int i = 0; i < m->n; i++) lo = fmin(lo, m->r[i].y); wr_edges(b, m, lo, 0); }
        int ch = 0; for (int i = 0; i < M->nt; i++) if (M->ch[i] >= ch) ch = M->ch[i] + 1; wm_add(M, m, ch); wm_free(m); bd_free(R); bd_free(O); bd_free(D); bd_free(id);
    }
    return M;
}
static WrMesh *wr_shell(WrBody *b, const WrPart *s) {
    WrMesh *m = wr_shell1(b, s, 0); if (wr_two(s->limb) && P_(mirror) > 0) { WrMesh *o = wr_shell1(b, s, 1); int ch = 0; for (int i = 0; i < m->nt; i++) if (m->ch[i] >= ch) ch = m->ch[i] + 1; wm_add(m, o, ch); wm_free(o); } return m;
}
/* luva ou meia: a propria pele da mao, um pouco para fora. at: ate onde sobe (cm alem do punho) */
static WrMesh *wr_glove(WrBody *b, const WrPart *s) {
    WrMesh *m = wm_new(b->nb); const HbObj *o = b->base; const int nv = 13380; int *id = BD_NEW(int, nv); for (int i = 0; i < nv; i++) id[i] = -1; const double cut = 2 - P_(at) / 26;
    for (int f = 0; f < o->nf; f++) if (o->on[f]) { int c[6], k, side = 0; double a = 0; hm_quad(o, b->p, f, c, &k); float w[HU_NB] = {0}; const int v0 = o->f[4 * f]; for (int e = 0; e < BD_K; e++) w[b->J[v0 * BD_K + e]] += (float)b->W[v0 * BD_K + e]; a = wr_grp(b, w, WR_ARMS); side = b->p[v0].x < 0; if (a < .5 || wr_limb(b->arm[side], b->p[v0], NULL, NULL) < cut - .25) continue;
        for (int i = 0; i < k; i++) { int v[3]; double U[6]; for (int e = 0; e < 3; e++) { const int q = o->f[4 * f + c[3 * i + e]], t = o->fu[4 * f + c[3 * i + e]]; if (id[q] < 0) { id[q] = wm_vert(m, b->p[q]); float *z = wm_w(m, id[q]); for (int g = 0; g < BD_K; g++) z[b->J[q * BD_K + g]] += (float)b->W[q * BD_K + g]; } v[e] = id[q]; U[2 * e] = o->uv[2 * t]; U[2 * e + 1] = o->uv[2 * t + 1]; } const int z = wm_tri(m, v[0], v[1], v[2], side); if (z >= 0) memcpy(m->uv + 6 * z, U, 48); } }
    double A = 0, B = 0; for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const double *u = m->uv + 6 * i; A += bv_len(bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]]))); B += fabs((u[2] - u[0]) * (u[5] - u[1]) - (u[4] - u[0]) * (u[3] - u[1])); } const double k = sqrt(A / fmax(B, 1e-12)); for (int i = 0; i < 6 * m->nt; i++) m->uv[i] *= k;
    BdV *n = wm_normals(m); for (int i = 0; i < m->n; i++) m->p[i] = m->r[i] = bv_mad(m->p[i], n[i], .0012 + P_(gap) * .01); bd_free(n); wm_loop(m); wr_edges(b, m, -9, 9); bd_free(id); return m;
}
#undef P_
