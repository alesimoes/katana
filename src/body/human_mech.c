/* ---------- body/human_mech.c: ciborgue: no lugar do braco e da perna, o mecanismo montado sobre o esqueleto; no meio rosto, a lente e os cabos ----------
 * Nao e a pele pintada: estrutura central, pistoes, cabos, juntas e chapas que deixam ver dentro, e dedos em gomos. Cada peca e rigida no osso dela,
 * e por isso dobra como maquina com as mesmas animacoes (docs/body/models.md). */
enum { MCH_STEEL, MCH_DARK, MCH_RUBBER, MCH_CHROME, MCH_LENS, MCH_N };
typedef struct { HmMesh *m; int cv, ct, bone; } Mech;
static int mch_v(Mech *k, BdV p, BdV n) {
    HmMesh *m = k->m; if (m->n >= k->cv) { k->cv = k->cv * 2 + 4096; const size_t c = (size_t)k->cv; m->p = bd_realloc(m->p, c * sizeof(BdV)); m->nm = bd_realloc(m->nm, c * sizeof(BdV)); m->uv = bd_realloc(m->uv, c * 16); m->j = bd_realloc(m->j, c * 16); m->w = bd_realloc(m->w, c * 32); m->src = bd_realloc(m->src, c * 4); }
    const int i = m->n++; m->p[i] = p; m->nm[i] = bv_norm(n); m->uv[2 * i] = m->uv[2 * i + 1] = 0; m->src[i] = i; for (int e = 0; e < 4; e++) { m->j[4 * i + e] = e ? 0 : k->bone; m->w[4 * i + e] = e ? 0 : 1; } return i;
}
static void mch_t(Mech *k, int a, int b, int c, int mat) {      /* a volta certa sai das normais */
    HmMesh *m = k->m; if (m->nt >= k->ct) { k->ct = k->ct * 2 + 8192; m->t = bd_realloc(m->t, (size_t)k->ct * 12); m->mat = bd_realloc(m->mat, (size_t)k->ct * 4); }
    if (bv_dot(bv_cross(bv_sub(m->p[b], m->p[a]), bv_sub(m->p[c], m->p[a])), bv_add(m->nm[a], bv_add(m->nm[b], m->nm[c]))) < 0) { const int z = b; b = c; c = z; } int *t = m->t + 3 * m->nt; t[0] = a; t[1] = b; t[2] = c; m->mat[m->nt++] = mat;
}
static void mch_quad(Mech *k, int a, int b, int c, int d, int mat) { mch_t(k, a, b, c, mat); mch_t(k, a, c, d, mat); }
/* cilindro (ou cone) com tampas chanfradas */
static void mch_rod(Mech *k, BdV a, BdV b, double r0, double r1, int mat) {
    enum { N = 24 }; const BdV d = bv_norm(bv_sub(b, a)), u = bv_perp(d), v = bv_cross(d, u); const double L = bv_dist(a, b), c = fmin(.22 * fmin(r0, r1), L * .2); if (L < 1e-5) return;
    const double at[4] = {0, c, L - c, L}, rr[4] = {r0 - c, r0, r1, r1 - c}; int row[3][2][N];
    for (int s = 0; s < 3; s++) for (int e = 0; e < 2; e++) for (int j = 0; j < N; j++) { const double an = 2 * BD_PI * j / N; const BdV o = bv_add(bv_mul(u, cos(an)), bv_mul(v, sin(an))), n = s == 1 ? o : bv_add(o, bv_mul(d, s ? 1 : -1)); row[s][e][j] = mch_v(k, bv_mad(bv_mad(a, d, at[s + e]), o, rr[s + e]), n); }
    for (int s = 0; s < 3; s++) for (int j = 0; j < N; j++) mch_quad(k, row[s][0][j], row[s][0][(j + 1) % N], row[s][1][(j + 1) % N], row[s][1][j], mat);
    for (int e = 0; e < 2; e++) { const BdV n = bv_mul(d, e ? 1 : -1), q = e ? b : a; const int mid = mch_v(k, q, n); int ring[N]; for (int j = 0; j < N; j++) { const double an = 2 * BD_PI * j / N; ring[j] = mch_v(k, bv_mad(q, bv_add(bv_mul(u, cos(an)), bv_mul(v, sin(an))), (e ? r1 : r0) - c), n); } for (int j = 0; j < N; j++) mch_t(k, mid, ring[j], ring[(j + 1) % N], mat); }
}
static void mch_ball(Mech *k, BdV c, double r, int mat) {
    enum { N = 20, M = 12 }; int id[M + 1][N]; for (int i = 0; i <= M; i++) for (int j = 0; j < N; j++) { const double t = BD_PI * i / M, a = 2 * BD_PI * j / N; const BdV n = bv(sin(t) * cos(a), cos(t), sin(t) * sin(a)); id[i][j] = mch_v(k, bv_mad(c, n, r), n); }
    for (int i = 0; i < M; i++) for (int j = 0; j < N; j++) { if (i) mch_t(k, id[i][j], id[i][(j + 1) % N], id[i + 1][j], mat); if (i + 1 < M) mch_t(k, id[i][(j + 1) % N], id[i + 1][(j + 1) % N], id[i + 1][j], mat); }
}
/* cabo: um tubo por uma curva suave pelos pontos */
static void mch_cable(Mech *k, const BdV *q, int nq, double r, int mat) {
    enum { N = 10, S = 10 }; int prev[N]; BdV side = bv(0, 0, 0), last = q[0];
    for (int i = 0; i <= (nq - 1) * S; i++) { const int s = i / S >= nq - 1 ? nq - 2 : i / S; const double t = (double)(i - s * S) / S; const BdV p0 = q[s ? s - 1 : 0], p1 = q[s], p2 = q[s + 1], p3 = q[s + 2 < nq ? s + 2 : nq - 1];
        BdV p = bv_mul(p1, 2); p = bv_mad(p, bv_sub(p2, p0), t); p = bv_mad(p, bv_add(bv_mad(bv_mad(bv_mul(p0, 2), p1, -5), p2, 4), bv_mul(p3, -1)), t * t); p = bv_mad(p, bv_add(bv_mad(bv_mad(bv_mul(p0, -1), p1, 3), p2, -3), p3), t * t * t); p = bv_mul(p, .5);
        BdV d = bv_norm(bv_sub(i ? p : q[1], i ? last : q[0])); side = bv_len(side) < .5 ? bv_perp(d) : bv_norm(bv_mad(side, d, -bv_dot(side, d))); const BdV up = bv_cross(d, side); int row[N]; for (int j = 0; j < N; j++) { const double a = 2 * BD_PI * j / N; const BdV n = bv_add(bv_mul(side, cos(a)), bv_mul(up, sin(a))); row[j] = mch_v(k, bv_mad(p, n, r), n); }
        if (i) for (int j = 0; j < N; j++) mch_quad(k, prev[j], prev[(j + 1) % N], row[(j + 1) % N], row[j], mat); memcpy(prev, row, sizeof row); last = p;
    }
}
static void mch_ring(Mech *k, BdV c, BdV axis, double R, double r, int mat) { const BdV d = bv_norm(axis), u = bv_perp(d), v = bv_cross(d, u); BdV q[19]; for (int i = 0; i < 19; i++) { const double a = 2 * BD_PI * i / 16; q[i] = bv_mad(bv_mad(c, u, R * cos(a)), v, R * sin(a)); } mch_cable(k, q, 19, r, mat); }
/* o raio do membro ao longo do osso, medido na pele desta pessoa */
typedef struct { BdV a, b, d, u, f; double L, R[8]; } MchLimb;
static MchLimb mch_limb(const HbObj *o, const BdV *p, const int *J, const double *W, const HuBone *B, int bone) {
    MchLimb m; memset(&m, 0, sizeof m); m.a = B[bone].a; m.b = B[bone].b; m.d = bv_norm(bv_sub(m.b, m.a)); m.L = bv_dist(m.a, m.b); const double sx = m.a.x < 0 ? -1 : 1; m.u = bv(sx, 0, 0); m.u = bv_norm(bv_mad(m.u, m.d, -bv_dot(m.u, m.d))); m.f = bv_cross(m.d, m.u); if (m.f.z < 0) m.f = bv_mul(m.f, -1);      /* u: para fora do corpo; f: para a frente */
    double s[8] = {0}; int c[8] = {0}; for (int v = 0; v < 13380 && v < o->n; v++) { double w = 0; for (int e = 0; e < BD_K; e++) if (J[v * BD_K + e] == bone) w += W[v * BD_K + e]; if (w < .5) continue; const BdV q = bv_sub(p[v], m.a); const double t = bv_dot(q, m.d) / (m.L + 1e-9); if (t < 0 || t >= 1) continue; const int i = (int)(t * 8); s[i] += bv_len(bv_mad(q, m.d, -t * m.L)); c[i]++; }
    double all = 0; int n = 0; for (int i = 0; i < 8; i++) if (c[i]) { all += s[i] / c[i]; n++; } const double mean = n ? all / n : .04; for (int i = 0; i < 8; i++) m.R[i] = c[i] ? s[i] / c[i] : mean; return m;
}
static double mch_r(const MchLimb *m, double t) { const double x = bd_clamp(t * 8 - .5, 0, 7); const int i = (int)x; return m->R[i] + (m->R[i < 7 ? i + 1 : 7] - m->R[i]) * (x - i); }
static BdV mch_at(const MchLimb *m, double t, double ang, double r) { return bv_mad(bv_mad(bv_mad(m->a, m->d, t * m->L), m->u, r * cos(ang)), m->f, r * sin(ang)); }
/* chapa curva com espessura: do comprimento t0 a t1 e do angulo a0 a a1 (0 = para fora); k: parte do raio do membro */
static void mch_plate(Mech *K, const MchLimb *m, double t0, double t1, double a0, double a1, double k, int mat) {
    enum { NT = 14, NA = 22 }; const double th = .0045; int id[2][NT + 1][NA + 1];
    for (int s = 0; s < 2; s++) for (int i = 0; i <= NT; i++) for (int j = 0; j <= NA; j++) { const double u = (double)i / NT, v = (double)j / NA, cut = .16 * pow(fabs(2 * v - 1), 3), t = t0 + (t1 - t0) * (cut + u * (1 - 2 * cut)), a = a0 + (a1 - a0) * v, edge = fmin(fmin(u, 1 - u) * (t1 - t0) * m->L, fmin(v, 1 - v) * (a1 - a0) * mch_r(m, t)), r = mch_r(m, t) * k - (s ? th : 0) - (s ? 0 : .0028 * (1 - bd_smooth(0, .006, edge))); const BdV o = bv_add(bv_mul(m->u, cos(a)), bv_mul(m->f, sin(a))); id[s][i][j] = mch_v(K, mch_at(m, t, a, r), s ? bv_mul(o, -1) : o); }
    for (int s = 0; s < 2; s++) for (int i = 0; i < NT; i++) for (int j = 0; j < NA; j++) mch_quad(K, id[s][i][j], id[s][i + 1][j], id[s][i + 1][j + 1], id[s][i][j + 1], s ? MCH_DARK : mat);
    for (int side = 0; side < 4; side++) { const int along = side < 2, last = side & 1, n = along ? NT : NA; for (int i = 0; i < n; i++) { const int a = along ? id[0][i][last ? NA : 0] : id[0][last ? NT : 0][i], b = along ? id[0][i + 1][last ? NA : 0] : id[0][last ? NT : 0][i + 1], c = along ? id[1][i + 1][last ? NA : 0] : id[1][last ? NT : 0][i + 1], d = along ? id[1][i][last ? NA : 0] : id[1][last ? NT : 0][i];
        const BdV in = along ? K->m->p[id[0][i][last ? NA - 1 : 1]] : K->m->p[id[0][last ? NT - 1 : 1][i]], out = bv_norm(bv_sub(K->m->p[a], in)); mch_quad(K, mch_v(K, K->m->p[a], out), mch_v(K, K->m->p[b], out), mch_v(K, K->m->p[c], out), mch_v(K, K->m->p[d], out), mat); } }
}
/* um gomo do braco ou da perna: estrutura, tirantes, pistoes, cabos e chapas */
static void mch_segment(Mech *K, const MchLimb *m, int upper, double full) {
    const double R = mch_r(m, .45); const BdV a = m->a, d = m->d; const double L = m->L;
    mch_rod(K, a, m->b, R * .26, R * .22, MCH_DARK); for (int i = 0; i < 4; i++) mch_rod(K, bv_mad(a, d, L * (.30 + .12 * i)), bv_mad(a, d, L * (.325 + .12 * i)), R * .36, R * .36, MCH_STEEL);
    for (int s = 0; s < 2; s++) {      /* pistao na frente e atras: camisa escura, haste cromada e os olhais */
        const double an = s ? -BD_PI / 2 - .35 : BD_PI / 2 + .35; const BdV p0 = mch_at(m, .10, an, R * .56), p1 = mch_at(m, .52, an, R * .60), p2 = mch_at(m, .90, an, mch_r(m, .9) * .52);
        mch_rod(K, p0, p1, R * .15, R * .15, MCH_DARK); mch_rod(K, p1, p2, R * .075, R * .075, MCH_CHROME); mch_rod(K, bv_lerp(p0, p1, .93), bv_lerp(p0, p1, 1.04), R * .18, R * .18, MCH_STEEL); mch_ball(K, p0, R * .15, MCH_CHROME); mch_ball(K, p2, R * .13, MCH_CHROME); mch_rod(K, p0, bv_mad(a, d, L * .10), R * .07, R * .07, MCH_STEEL); mch_rod(K, p2, bv_mad(a, d, L * .90), R * .07, R * .07, MCH_STEEL);
    }
    for (int i = 0; i < 4; i++) { const double an = BD_PI + (i - 1.5) * .30; BdV q[5]; for (int j = 0; j < 5; j++) { const double t = .03 + .235 * j; q[j] = mch_at(m, t, an + .35 * sin(j * 1.9 + i), mch_r(m, t) * (.52 + .10 * sin(j * 2.7 + i * 2))); } mch_cable(K, q, 5, R * (i & 1 ? .055 : .075), i == 2 ? MCH_CHROME : MCH_RUBBER); }
    mch_plate(K, m, .10, .48, -1.75, 1.15, full, MCH_STEEL); mch_plate(K, m, .53, .90, -1.35, 1.55, full, MCH_STEEL); mch_plate(K, m, upper ? .22 : .58, upper ? .44 : .86, 1.75, 2.55, full - .08, MCH_DARK);
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) for (int e = 0; e < 2; e++) { const double t = i ? (e ? .84 : .59) : (e ? .42 : .16), an = j ? (i ? 1.35 : .95) : (i ? -1.15 : -1.55); const BdV c = mch_at(m, t, an, mch_r(m, t) * (full - .005)), n = bv_add(bv_mul(m->u, cos(an)), bv_mul(m->f, sin(an))); mch_rod(K, c, bv_mad(c, n, .0028), .0045, .0038, MCH_DARK); }
    mch_ring(K, bv_mad(a, d, L * .06), d, mch_r(m, .06) * .70, R * .07, MCH_STEEL); mch_ring(K, bv_mad(a, d, L * .94), d, mch_r(m, .94) * .62, R * .07, MCH_STEEL);
}
/* a junta: disco no eixo de dobra, com tampa e parafusos dos dois lados */
static void mch_joint(Mech *K, const MchLimb *m, BdV c, double R) {
    const BdV x = m->u; mch_rod(K, bv_mad(c, x, -R * .70), bv_mad(c, x, R * .70), R * .46, R * .46, MCH_DARK); mch_ball(K, c, R * .50, MCH_RUBBER);
    for (int s = -1; s <= 1; s += 2) { const BdV o = bv_mad(c, x, s * R * .70); mch_rod(K, o, bv_mad(o, x, s * R * .14), R * .40, R * .34, MCH_STEEL); mch_rod(K, bv_mad(o, x, s * R * .10), bv_mad(o, x, s * R * .24), R * .13, R * .11, MCH_CHROME); for (int i = 0; i < 5; i++) { const double a = 2 * BD_PI * i / 5; const BdV q = bv_mad(bv_mad(o, m->f, R * .27 * cos(a)), m->d, R * .27 * sin(a)); mch_rod(K, q, bv_mad(q, x, s * R * .18), R * .05, R * .05, MCH_DARK); } }
}
static int mch_find(const HuBone *B, int nb, const char *name, int side) { char n[40]; snprintf(n, sizeof n, "%s_%c", name, side ? 'R' : 'L'); for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, n)) return i; return -1; }
static int mch_find_mid(const HuBone *B, int nb, const char *name) { for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, name)) return i; return -1; }
/* braco (leg = 0) ou perna de um lado */
static void mch_member(Mech *K, const HbObj *o, const BdV *p, const int *J, const double *W, const HuBone *B, int nb, int side, int leg) {
    const int up = mch_find(B, nb, leg ? "thigh" : "upper_arm", side), lo = mch_find(B, nb, leg ? "shin" : "forearm", side), end = mch_find(B, nb, leg ? "foot" : "hand", side); if (up < 0 || lo < 0 || end < 0) return;
    const MchLimb U = mch_limb(o, p, J, W, B, up), L = mch_limb(o, p, J, W, B, lo);
    K->bone = up; mch_segment(K, &U, 1, leg ? .72 : 1.06); mch_ball(K, mch_at(&U, .02, 0, 0), mch_r(&U, .05) * .66, MCH_DARK); mch_rod(K, mch_at(&U, -.01, 0, 0), mch_at(&U, .07, 0, 0), mch_r(&U, .05) * (leg ? .70 : .96), mch_r(&U, .07) * (leg ? .66 : .90), MCH_DARK); mch_ring(K, mch_at(&U, .075, 0, 0), U.d, mch_r(&U, .07) * (leg ? .68 : .92), .004, MCH_CHROME);
    mch_joint(K, &U, U.b, mch_r(&U, .9) * .95); K->bone = lo; mch_segment(K, &L, 0, leg ? .98 : 1.06); mch_joint(K, &L, L.b, mch_r(&L, .92) * .90);
    K->bone = end;
    if (!leg) {
        static const char *const F[5] = {"thumb", "index", "middle", "ring", "pinky"}; const BdV w = B[end].a; const double rw = mch_r(&L, .92);
        for (int f = 0; f < 5; f++) { BdV from = w; double r = rw * .34 * (f == 0 ? 1.15 : f == 4 ? .85 : 1);
            for (int s = 1; s <= 3; s++) { char n[24]; snprintf(n, sizeof n, "%s_%d", F[f], s); const int b = mch_find(B, nb, n, side); if (b < 0) continue;
                if (s == 1) { K->bone = end; mch_rod(K, bv_lerp(w, B[b].a, .15), B[b].a, r * .55, r * .70, MCH_STEEL); mch_rod(K, w, B[b].a, r * .28, r * .28, MCH_DARK); }
                K->bone = b; const BdV a = B[b].a, z = B[b].b; mch_ball(K, a, r * .78, MCH_RUBBER); mch_rod(K, bv_lerp(a, z, .14), bv_lerp(a, z, .90), r * .80, r * .64, MCH_STEEL); mch_rod(K, a, z, r * .36, r * .30, MCH_DARK); if (s == 3) { mch_rod(K, bv_lerp(a, z, .88), bv_lerp(a, z, 1.12), r * .52, r * .14, MCH_DARK); } r *= .86; from = z; } (void)from; }
        K->bone = end; const int i1 = mch_find(B, nb, "index_1", side), p1 = mch_find(B, nb, "pinky_1", side); if (i1 >= 0 && p1 >= 0) { mch_rod(K, B[i1].a, B[p1].a, rw * .17, rw * .17, MCH_CHROME); mch_rod(K, bv_lerp(w, B[i1].a, .5), bv_lerp(w, B[p1].a, .5), rw * .22, rw * .22, MCH_DARK); }
    } else {
        const int toe = mch_find(B, nb, "toes", side); const BdV an = B[end].a, z = B[end].b; const double r = mch_r(&L, .92);
        mch_rod(K, an, bv_lerp(an, z, .92), r * .52, r * .38, MCH_STEEL); mch_rod(K, bv_add(an, bv(0, 0, -r * .6)), bv_lerp(an, z, .6), r * .16, r * .12, MCH_CHROME); mch_ball(K, z, r * .42, MCH_RUBBER);
        for (int s = -1; s <= 1; s++) { const BdV off = bv(s * r * .55, 0, 0); mch_rod(K, bv_add(an, bv_mul(off, .5)), bv_add(z, off), r * .16, r * .14, MCH_DARK); if (toe >= 0) { K->bone = toe; mch_rod(K, bv_add(B[toe].a, off), bv_add(B[toe].b, off), r * .24, r * .14, MCH_STEEL); K->bone = end; } }
    }
}
/* o ponto da pele da cabeca mais perto do alvo, um pouco para fora */
static BdV mch_skin(const HbObj *o, const BdV *p, const BdV *nr, BdV t, double out) { int best = 0; double d = 9; for (int v = 0; v < 13380 && v < o->n; v++) { const double e = bv_dist(p[v], t); if (e < d) { d = e; best = v; } } return bv_mad(p[best], nr[best], out); }
/* meio rosto, no lado esquerdo: lente saliente, dobradica da mandibula, haste e cabos que descem pelo pescoco */
static void mch_face(Mech *K, const HbObj *o, const BdV *p, const HuBone *B, int nb, BdV eye) {
    int head = -1, neck = -1; for (int i = 0; i < nb; i++) { if (!strcmp(B[i].name, "head")) head = i; if (!strncmp(B[i].name, "neck", 4) && neck < 0) neck = i; } if (head < 0) return; BdV *nr = hm_normals(o, p); K->bone = head;
    const BdV z = bv(0, 0, 1), c = bv(eye.x, eye.y + .001, eye.z + .0125); mch_ring(K, c, z, .0150, .0034, MCH_DARK); mch_ring(K, bv_add(c, bv(0, 0, .004)), z, .0095, .0021, MCH_CHROME); mch_rod(K, bv_add(c, bv(0, 0, -.006)), bv_add(c, bv(0, 0, .0055)), .0082, .0074, MCH_RUBBER); mch_ball(K, bv_add(c, bv(0, 0, .0048)), .0046, MCH_LENS);
    for (int i = 0; i < 4; i++) { const double a = BD_PI / 4 + BD_PI / 2 * i; const BdV q = bv(c.x + .0185 * cos(a), c.y + .0185 * sin(a), c.z - .002); mch_rod(K, bv_add(q, bv(0, 0, -.004)), bv_add(q, bv(0, 0, .002)), .0026, .0022, MCH_CHROME); }
    const BdV hinge = mch_skin(o, p, nr, bv(eye.x + .040, eye.y - .052, eye.z - .072), .002), jaw = mch_skin(o, p, nr, bv(eye.x + .004, eye.y - .084, eye.z - .012), .0025), mid = bv_lerp(hinge, jaw, .55);
    mch_rod(K, bv_add(hinge, bv(-.006, 0, 0)), bv_add(hinge, bv(.005, 0, 0)), .0115, .0100, MCH_DARK); mch_rod(K, bv_add(hinge, bv(.004, 0, 0)), bv_add(hinge, bv(.009, 0, 0)), .0048, .0040, MCH_CHROME); mch_rod(K, hinge, mid, .0046, .0046, MCH_STEEL); mch_rod(K, mid, jaw, .0027, .0027, MCH_CHROME); mch_ball(K, jaw, .0048, MCH_DARK);
    for (int i = 0; i < 3; i++) { const double dx = .007 * i; const BdV q[4] = {bv_add(hinge, bv(0, -.008 - .004 * i, -.004 * i)), mch_skin(o, p, nr, bv(eye.x + .030 - dx, eye.y - .115, eye.z - .065 + .006 * i), .006), mch_skin(o, p, nr, bv(eye.x + .022 - dx, eye.y - .150, eye.z - .055 + .007 * i), .005), mch_skin(o, p, nr, bv(eye.x + .022 - dx, eye.y - .180, eye.z - .055 + .007 * i), -.006)}; mch_cable(K, q, 4, i == 1 ? .0022 : .0032, i == 1 ? MCH_CHROME : MCH_RUBBER); }
    { const BdV e = mch_skin(o, p, nr, bv(eye.x + .075, eye.y - .018, eye.z - .095), 0); mch_rod(K, bv_add(e, bv(-.004, 0, 0)), bv_add(e, bv(.006, 0, 0)), .019, .016, MCH_STEEL); mch_ring(K, bv_add(e, bv(.007, 0, 0)), bv(1, 0, 0), .0115, .0024, MCH_DARK); mch_rod(K, bv_add(e, bv(.004, 0, 0)), bv_add(e, bv(.010, 0, 0)), .0062, .0054, MCH_CHROME); mch_rod(K, bv_add(e, bv(.005, .012, -.004)), bv_add(e, bv(.006, .044, -.016)), .0022, .0014, MCH_DARK); }
    bd_free(nr); (void)neck;
}
