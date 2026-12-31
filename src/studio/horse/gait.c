/* ---------- studio/horse/gait.c: andamentos e movimentos do cavalo ----------
 * Uma pose sai de poucos controles: tronco, pescoco e onde esta cada casco. Os membros vem da anatomia: na dianteira a escapula desliza e o carpo so dobra no ar
 * (no apoio ele trava reto, e quem cede e o cotovelo); na traseira soldra e jarrete dobram juntos, como manda o aparelho reciproco. O boleto cede com o peso.
 * Contas no cavalo de referencia (1,60 m); a altura do pedido e a escala no fim. Patas: 0 dianteira E, 1 dianteira D, 2 traseira E, 3 traseira D. */
enum { HC_X, HC_Y, HC_Z, HC_PITCH, HC_ROLL, HC_YAW, HC_LOIN, HC_CHEST, HC_BEND, HC_NECK, HC_HEAD, HC_NYAW, HC_JAW, HC_EAR, HC_TAIL, HC_TSW, HC_MANE, HC_BACK, HC_STIR,
    HC_FOOT = 19 /* por pata: x, y, z (da ponta do casco, a partir do lugar em repouso), pitch, boleto, carpo, solta */, HC_NC = HC_FOOT + 28 };
static const char *const HC_NAME[] = {"x", "y", "z", "pitch", "roll", "yaw", "loin", "chest", "bend", "neck", "head", "nyaw", "jaw", "ear", "tail", "tsw", "mane", "back", "stir"};
typedef struct { SiQ D[HB_N]; GV3 P[HB_N]; double miss; } HzPose;      /* D: giro global desde o descanso */
#define HZ_RX(a) si_qaxis(si_v(1, 0, 0), (a) * HZ_DEG)
#define HZ_RY(a) si_qaxis(si_v(0, 1, 0), (a) * HZ_DEG)
#define HZ_RZ(a) si_qaxis(si_v(0, 0, 1), (a) * HZ_DEG)
static GV3 hz_r(int b) { return gv(HZ_B[b].x, HZ_B[b].y, HZ_B[b].z); }
static GV3 hz_rot(SiQ q, GV3 v) { return hz_gv(si_qrot(q, hz_si(v))); }
static GV3 hz_toe(int i) { return i < 2 ? gv(i ? -0.148 : 0.148, 0, 0.640) : gv(i == 3 ? -0.142 : 0.142, 0, -0.534); }
static double hz_psi(double y, double z) { return atan2(z, y) / HZ_DEG; }      /* angulo no plano do corpo; HZ_RX(a) soma a */
static void hz_yz(double a, double y, double z, double *oy, double *oz) { const double c = cos(a * HZ_DEG), s = sin(a * HZ_DEG); *oy = y * c - z * s; *oz = y * s + z * c; }
static double hz_wrapd(double a) { return a - 360 * floor((a + 180) / 360); }
static void hz_place(HzPose *o, int b) { const int p = HZ_B[b].par; o->P[b] = gv_add(o->P[p], hz_rot(o->D[p], gv_sub(hz_r(b), hz_r(p)))); }
static void hz_limb(HzPose *o, int i, const double *c, double chestp, double pelp) {
    const int hind = i > 1, sd = i & 1, BA0 = hind ? (sd ? HB_FEM_R : HB_FEM_L) : (sd ? HB_HUM_R : HB_HUM_L), UPB = hind ? HB_PELVIS : HB_CHEST; const double *q = c + HC_FOOT + 7 * i, air = geo_clamp(q[6], 0, 1), tp = hind ? pelp : chestp; const SiQ R = si_qmul(o->D[UPB], HZ_RX(-tp));
    /* ponta do casco no mundo: no chao, ou presa ao tronco quando a pata esta solta */
    const GV3 T0 = hz_toe(i), off = gv(q[0], q[1], q[2]), Tg = gv_add(T0, off), Ta = gv_add(o->P[UPB], hz_rot(o->D[UPB], gv_sub(gv_add(T0, off), hz_r(UPB)))); GV3 T = gv_lerp(Tg, Ta, air); if (air > 0) T.y = fmax(T.y, 0.045 * air); const SiQ hq = mv_slerp(HZ_RX(q[3]), si_qmul(o->D[UPB], HZ_RX(q[3])), air), pq = mv_slerp(HZ_RX(q[3] * 0.7 - q[4]), si_qmul(o->D[UPB], HZ_RX(q[3] * 0.7 - q[4])), air);
    const int bF = BA0 + 3, bC = BA0 + 4; const GV3 C = gv_add(T, hz_rot(hq, gv_sub(hz_r(bC), T0))), F = gv_add(C, hz_rot(pq, gv_sub(hz_r(bF), hz_r(bC))));
    if (!hind) { const int sc = BA0 - 1; hz_place(o, sc); const GV3 l = hz_rot(si_qinv(o->D[UPB]), gv_sub(F, o->P[sc])), l0 = gv_sub(hz_r(bF), hz_r(sc)); const double a = geo_clamp(hz_wrapd(hz_psi(l.y, l.z) - hz_psi(l0.y, l0.z)) * 0.42, -17, 14); o->D[sc] = si_qmul(o->D[UPB], HZ_RX(a)); }
    hz_place(o, BA0); const GV3 H = o->P[BA0], d = hz_rot(si_qinv(R), gv_sub(F, H)), h0 = hz_r(BA0), f0 = hz_r(bF); const double xo = f0.x - h0.x, r2 = d.x * d.x + d.y * d.y, Y = -sqrt(fmax(r2 - xo * xo, 1e-4)); double ab = (atan2(d.y, d.x) - atan2(Y, xo)) / HZ_DEG; ab = hz_wrapd(ab); if (fabs(ab) > 60) ab = ab > 0 ? 60 : -60; const SiQ S = si_qmul(R, HZ_RZ(ab)); const double Z = d.z, D = hypot(Y, Z), pt = hz_psi(Y, Z);
    const GV3 e0 = gv_sub(hz_r(BA0 + 1), h0), k0 = gv_sub(hz_r(BA0 + 2), hz_r(BA0 + 1)), w0 = gv_sub(f0, hz_r(BA0 + 2)); double A1, A2, A3;
    if (!hind) {
        const double a = hypot(e0.y, e0.z); double kp = fmax(0, q[5]), vy = 0, vz = 0, b = 0; for (int it = 0; it < 24; it++) { hz_yz(kp, w0.y, w0.z, &vy, &vz); vy += k0.y; vz += k0.z; b = hypot(vy, vz); if (D <= 0.985 * (a + b) || kp <= 0) break; kp = kp > 4 ? kp - 4 : 0; }
        if (T.y < 0.004) o->miss = fmax(o->miss, D - 0.997 * (a + b)); double E = fmin(D, 0.997 * (a + b)); E = fmax(E, fabs(a - b) * 1.02 + 0.01); const double al = acos(geo_clamp((a * a + E * E - b * b) / (2 * a * E), -1, 1)) / HZ_DEG; double ey, ez; A1 = pt + al - hz_psi(e0.y, e0.z); hz_yz(A1, e0.y, e0.z, &ey, &ez);
        const double ty = E * cos(pt * HZ_DEG), tz = E * sin(pt * HZ_DEG); A2 = hz_psi(ty - ey, tz - ez) - hz_psi(vy, vz); A3 = A2 + kp;
    } else {
        double lo = -42, hi = 100, vy = 0, vz = 0; for (int it = 0; it < 30; it++) { const double be = (lo + hi) / 2; double y1, z1; hz_yz(-1.04 * be, w0.y, w0.z, &y1, &z1); hz_yz(be, k0.y + y1, k0.z + z1, &vy, &vz); vy += e0.y; vz += e0.z; if (hypot(vy, vz) > D) lo = be; else hi = be; if (it == 29 && T.y < 0.004) o->miss = fmax(o->miss, D - hypot(vy, vz)); }
        const double be = (lo + hi) / 2; A1 = pt - hz_psi(vy, vz); A2 = A1 + be; A3 = A2 - 1.04 * be; }
    o->D[BA0] = si_qmul(S, HZ_RX(A1)); o->D[BA0 + 1] = si_qmul(S, HZ_RX(A2)); o->D[BA0 + 2] = si_qmul(S, HZ_RX(A3)); hz_place(o, BA0 + 1); hz_place(o, BA0 + 2); hz_place(o, bF); o->D[bF] = pq; hz_place(o, bC); o->D[bC] = hq;
}
static void hz_pose(const double *c, HzPose *o) {
    o->miss = 0; for (int i = 0; i < HB_N; i++) o->D[i] = (SiQ){0, 0, 0, 1}; o->P[HB_ROOT] = gv(0, 0, 0); o->P[HB_BODY] = gv_add(hz_r(HB_BODY), gv(c[HC_X], c[HC_Y], c[HC_Z]));
    const SiQ R = si_qmul(HZ_RY(c[HC_YAW]), HZ_RZ(c[HC_ROLL])); o->D[HB_BODY] = si_qmul(R, HZ_RX(c[HC_PITCH])); const double be = c[HC_BEND];
#define HZ_J(b, q) { hz_place(o, b); o->D[b] = si_qmul(o->D[HZ_B[b].par], q); }
    HZ_J(HB_LOIN, si_qmul(HZ_RY(-be * 0.3), HZ_RX(c[HC_LOIN] * 0.45))); HZ_J(HB_PELVIS, si_qmul(HZ_RY(-be * 0.3), HZ_RX(c[HC_LOIN] * 0.55))); HZ_J(HB_CHEST, si_qmul(HZ_RY(be * 0.4), HZ_RX(c[HC_CHEST])));
    static const double NK[4] = {0.40, 0.22, 0.18, 0.20}; for (int i = 0; i < 4; i++) HZ_J(HB_NECK1 + i, si_qmul(HZ_RY(c[HC_NYAW] * 0.22), HZ_RX(c[HC_NECK] * NK[i]))); HZ_J(HB_HEAD, si_qmul(HZ_RY(c[HC_NYAW] * 0.12), HZ_RX(c[HC_HEAD]))); HZ_J(HB_JAW, HZ_RX(c[HC_JAW])); for (int s = 0; s < 2; s++) HZ_J(HB_EAR_L + s, si_qmul(HZ_RY((s ? 1 : -1) * c[HC_EAR] * 0.6), HZ_RX(-c[HC_EAR])));
    for (int i = 0; i < 4; i++) hz_limb(o, i, c, c[HC_PITCH] + c[HC_CHEST], c[HC_PITCH] + c[HC_LOIN]);
    for (int i = 0; i < 6; i++) { static const double L[6] = {0.75, 0.45, -0.15, -0.10, -0.05, 0}, W[6] = {0.10, 0.18, 0.20, 0.20, 0.18, 0.14}; HZ_J(HB_TAIL1 + i, si_qmul(HZ_RZ(c[HC_TSW] * W[i] * 1.5), HZ_RX(c[HC_TAIL] * L[i]))); }
    for (int i = 0; i < 4; i++) HZ_J(HB_MANE1 + i, HZ_RX(c[HC_BACK])); HZ_J(HB_FORE, HZ_RX(-0.5 * c[HC_BACK] - 0.6 * c[HC_MANE])); HZ_J(HB_SADDLE, ((SiQ){0, 0, 0, 1})); HZ_J(HB_STIR_L, HZ_RX(c[HC_STIR])); HZ_J(HB_STIR_R, HZ_RX(c[HC_STIR])); HZ_J(HB_HOLD, ((SiQ){0, 0, 0, 1})); { const SiV f = si_qrot(o->D[HB_BODY], si_v(0, 0, 1)); const double up = geo_clamp(asin(geo_clamp(f.y, -1, 1)) / HZ_DEG, 0, 60); o->P[HB_HOLD] = gv_add(o->P[HB_HOLD], hz_rot(o->D[HB_SADDLE], gv(0, -0.0010 * up, 0.0030 * up))); }      /* ele empina, e a mao avanca pelo pescoco */
#undef HZ_J
}
typedef struct { char name[24]; int loop, n; double T, speed, *c, rise; HzPose *f; } HzClip;      /* n quadros, o ultimo no fim; speed: m/s de um cavalo de 1,60 m */
static void hz_clipfree(HzClip *k) { free(k->c); free(k->f); memset(k, 0, sizeof *k); }
static void hz_mane_side(HzClip *k, int side) {      /* a crina levanta para o lado em que cai */
    for (int i = 0; i < k->n; i++) { HzPose *o = &k->f[i]; const double *c = k->c + (size_t)i * HC_NC; for (int b = HB_MANE1; b <= HB_MANE4; b++) o->D[b] = si_qmul(o->D[HZ_B[b].par], si_qmul(HZ_RZ(side * c[HC_MANE]), HZ_RX(c[HC_BACK]))); }
}

/* ---- andamentos ---- fases de toque: dianteiras E e D, traseiras E e D */
typedef struct { const char *name; double T, v, ph[4], duty[2], up[2], carp, fold[2], drop, narrow, shift[2], y, yph, pit, pph, loin, lph, neck, head, nod, ears, tail, mane, back; int two; } HzGait;      /* y, pit: sobe e desce e inclinacao; two: 2 vezes por ciclo; indices 0 dianteira, 1 traseira */
static const HzGait HZ_GAITS[] = {
    {"walk", 1.08, 1.65, {0.24, 0.74, 0.00, 0.50}, {0.63, 0.62}, {0.10, 0.075}, 58, {62, 44}, 11, 0.030, {0.035, 0.050}, 0.012, 0.42, 0.9, 0.09, 1.2, 0.1, 9, -4, 3.2, 4, 6, 1.5, 1, 1},
    {"trot", 0.72, 3.70, {0.50, 0.00, 0.00, 0.50}, {0.42, 0.41}, {0.21, 0.15}, 82, {88, 62}, 20, 0.040, {0.050, 0.060}, 0.034, 0.455, 0.4, 0.2, 1.0, 0.2, 4, 0, 1.0, 0, 16, 5, 5, 1},
    {"canter", 0.60, 5.60, {0.52, 0.26, 0.24, 0.00}, {0.36, 0.36}, {0.27, 0.20}, 88, {92, 68}, 24, 0.050, {0.080, 0.090}, 0.048, 0.94, 5.0, 0.55, 6.0, 0.50, 7, -2, 4.0, 8, 26, 9, 10, 0},
    {"gallop", 0.46, 11.0, {0.50, 0.37, 0.12, 0.00}, {0.215, 0.215}, {0.36, 0.27}, 104, {100, 84}, 30, 0.075, {0.080, 0.130}, 0.040, 0.86, 3.6, 0.55, 11.0, 0.55, 24, -14, 5.0, 24, 48, 16, 24, 0} };
#define HZ_NGAIT 4
static double hz_keyed(const double (*k)[2], int n, double t) {      /* chaves (tempo, valor) com curva que nao passa do valor */
    if (t <= k[0][0]) return k[0][1]; if (t >= k[n - 1][0]) return k[n - 1][1]; int i = 0; while (t > k[i + 1][0]) i++; double m[2]; for (int e = 0; e < 2; e++) { const int j = i + e; if (j == 0 || j == n - 1) { m[e] = 0; continue; } const double a = (k[j][1] - k[j - 1][1]) / (k[j][0] - k[j - 1][0]), b = (k[j + 1][1] - k[j][1]) / (k[j + 1][0] - k[j][0]); m[e] = a * b <= 0 ? 0 : 2 * a * b / (a + b); }
    const double h = k[i + 1][0] - k[i][0], u = (t - k[i][0]) / h, u2 = u * u, u3 = u2 * u; return (2 * u3 - 3 * u2 + 1) * k[i][1] + (u3 - 2 * u2 + u) * h * m[0] + (3 * u2 - 2 * u3) * k[i + 1][1] + (u3 - u2) * h * m[1];
}
/* a pata no ar: u de 0 a 1 entre a saida e o toque; z0, z1 no espaco do corpo; vz: velocidade do chao vezes o tempo no ar */
static void hz_swing(double *q, int hind, double u, double z0, double z1, double vz, double up, double carp, double fold, double p0) {
    const double t = -0.30 * vz, u2 = u * u, u3 = u2 * u, a = 1.0, b = hind ? 1.15 : 1.45, m = a / (a + b), nm = pow(m, a) * pow(1 - m, b); q[2] = (2 * u3 - 3 * u2 + 1) * z0 + (u3 - 2 * u2 + u) * t + (3 * u2 - 2 * u3) * z1 + (u3 - u2) * t; q[1] = up * pow(u, a) * pow(1 - u, b) / nm;
    const double kp[5][2] = {{0, p0}, {hind ? 0.28 : 0.34, fold}, {0.84, -5}, {0.95, -2}, {1, 0}}, kc[5][2] = {{0, 6}, {0.40, carp}, {0.84, 4}, {0.92, 0}, {1, 0}}; q[3] = hz_keyed(kp, 5, u); q[5] = hz_keyed(kc, 5, u); q[4] = 0;
}
static void hz_gait_at(const HzGait *g, double ph, double crouch, double scale, double *c) {
    memset(c, 0, HC_NC * sizeof *c); const double w = 2 * GEO_PI, n = g->two ? 2 : 1; c[HC_Y] = g->y * cos(n * w * (ph - g->yph)) - crouch; c[HC_PITCH] = g->pit * cos(n * w * (ph - g->pph)); c[HC_LOIN] = g->loin * cos(n * w * (ph - g->lph)); c[HC_CHEST] = -0.25 * c[HC_LOIN];
    c[HC_NECK] = g->neck + g->nod * cos(n * w * (ph - (g->two ? 0.30 : 0.62))) - 0.7 * c[HC_PITCH]; c[HC_HEAD] = g->head - 0.4 * g->nod * cos(n * w * (ph - (g->two ? 0.34 : 0.66))); c[HC_EAR] = g->ears; c[HC_TAIL] = g->tail + 0.12 * g->tail * cos(n * w * (ph - 0.2)); c[HC_TSW] = (g->two ? 9 : 5) * sin(w * ph); c[HC_MANE] = g->mane * (1 + 0.7 * sin(n * w * (ph - g->yph))); c[HC_BACK] = g->back * (1 + 0.35 * cos(n * w * (ph - g->yph))); c[HC_STIR] = 0.5 * g->pit * sin(n * w * ph);
    if (g->two) { c[HC_ROLL] = 1.6 * sin(w * (ph - 0.06)); c[HC_BEND] = 2.4 * sin(w * (ph + 0.05)); c[HC_NYAW] = -1.5 * sin(w * ph); }
    for (int i = 0; i < 4; i++) { const int h = i > 1; double *q = c + HC_FOOT + 7 * i; const double D = g->duty[h], x = ph - g->ph[i], u = x - floor(x), sw = g->v * g->T * D * scale, z0 = g->shift[h] + sw / 2, z1 = g->shift[h] - sw / 2, pe = h ? 30 : 34; q[0] = (i & 1 ? 1 : -1) * g->narrow;
        if (u < D) { const double t = u / D; q[2] = z0 - sw * t; q[4] = g->drop * pow(sin(GEO_PI * pow(t, 0.9)), 1.0); q[3] = pe * pow(hz_step(0.80, 1.12, t) / hz_step(0.80, 1.12, 1), 1.2); } else hz_swing(q, h, (u - D) / (1 - D), z1, z0, g->v * g->T * (1 - D) * scale, g->up[h], g->carp, g->fold[h], pe); }
}
static void hz_gait(const HzGait *g, HzClip *k, double back) {      /* back: -1 anda para tras */
    memset(k, 0, sizeof *k); snprintf(k->name, sizeof k->name, "%s", g->name); k->loop = 1; k->T = g->T; k->n = (int)fmax(60, ceil(g->T * 40)) + 1; k->c = xalloc((size_t)k->n * HC_NC, sizeof(double)); k->f = xalloc((size_t)k->n, sizeof *k->f); double cr = 0.004, sc = 1; HzPose p; double c[HC_NC];
    for (int it = 0; it < 80; it++) { double miss = 0; for (int i = 0; i < 96; i++) { const double ph = i / 96.0; hz_gait_at(g, ph, cr, sc, c); int any = 0; for (int f = 0; f < 4; f++) { const double x = ph - g->ph[f]; any |= x - floor(x) < g->duty[f > 1]; } if (!any) continue; hz_pose(c, &p); miss = fmax(miss, p.miss); } if (miss < 0.0015) break; if (cr < 0.085) cr += fmax(0.002, 0.6 * miss); else sc *= 0.985; }
    k->speed = g->v * sc * back; for (int i = 0; i < k->n; i++) { double ph = (double)i / (k->n - 1); if (back < 0) ph = 1 - ph; hz_gait_at(g, ph, cr, sc, c); memcpy(k->c + (size_t)i * HC_NC, c, sizeof c); hz_pose(c, &k->f[i]); } k->f[k->n - 1] = k->f[0]; k->rise = cr;
}

/* ---- o corpo contra o chao ---- bolas dentro das formas do corpo, cada uma no seu osso */
typedef struct { GV3 c; double r; int b; } HzBall;
static HzBall g_hz_ball[400]; static int g_hz_nball;
static void hz_balls(const HzField *f) {
    g_hz_nball = 0; for (int i = 0; i < f->nt; i++) for (int q = 0; q < f->t[i].n; q += HZ_SUB / 2) { const HzSt *s = &f->t[i].s[q]; const double r = fmin(s->w, fmin(s->rf, s->rb)), e = (s->rf - s->rb) / 2; const int k = (int)floor(s->b + 0.5); if (g_hz_nball < 400) g_hz_ball[g_hz_nball++] = (HzBall){gv(s->x, s->y + e * f->t[i].tz[q], s->z - e * f->t[i].ty[q]), r, f->t[i].bone[k]}; }
}
static double hz_low(const HzPose *o, int *who) { double y = 9; for (int i = 0; i < g_hz_nball; i++) { const HzBall *q = &g_hz_ball[i]; const double v = o->P[q->b].y + hz_rot(o->D[q->b], gv_sub(q->c, hz_r(q->b))).y - q->r; if (v < y) { y = v; if (who) *who = q->b; } } return y; }
/* ---- movimentos por chaves ---- "tempo: controle=valor ..."; o que nao e dito continua na curva. Patas: lf rf lh rh + x y z p (pitch) d (boleto) k (carpo) a (solta) */
typedef struct { const char *name; int loop; double T; const char *keys; } HzMove;
static const HzMove HZ_MOVES[] = {
    {"idle", 1, 6.0, "0: y=-.004 neck=6 rhy=.0 tsw=0 ear=0|0.9: ear=14 nyaw=3|1.5: y=-.010 tsw=16 ear=2|2.0: tsw=-20 nyaw=8 neck=9|2.6: tsw=4 y=-.006|3.2: neck=8 nyaw=2 ear=10|4.1: y=-.012 nyaw=-7 tsw=-10 head=3|4.7: tsw=14 ear=0|5.3: tsw=-3 nyaw=-3 neck=6 head=0|6.0: y=-.004 tsw=0 nyaw=0 ear=0"},
    {"rest", 1, 5.0, "0: y=-.018 x=-.022 roll=1.5 neck=26 head=-10 ear=30 lhz=.13 lhy=.012 lhp=38 lhd=-6|1.6: neck=29 y=-.022 tsw=8|2.6: tsw=-10 ear=22|3.4: neck=27 ear=32 tsw=4|5.0: neck=26 y=-.018 tsw=0 ear=30"},
    {"graze", 1, 5.0, "0: neck=96 head=-30 pitch=3 chest=3 y=-.030 lfz=.16 rfz=-.12 ear=10 jaw=0|0.5: jaw=5|0.9: jaw=0 nyaw=3|1.3: jaw=5|1.7: jaw=0 neck=94|2.3: jaw=5 nyaw=-4 tsw=14|2.8: jaw=0 tsw=-12|3.3: jaw=5|3.8: jaw=0 neck=97 tsw=3|4.3: jaw=5 nyaw=1|5.0: jaw=0 nyaw=0 neck=96 tsw=0"},
    {"rear", 0, 2.6, "0: y=-.004 neck=6|0.30: y=-.075 pitch=-3 loin=-7 neck=-4 head=8 lhz=.10 rhz=.08 lfa=0 rfa=0 lfk=0 rfk=0 lfy=0 rfy=0 lfz=0 rfz=0 lfp=0 rfp=0 ear=10|0.62: pitch=-27 y=.115 z=-.05 loin=-12 lfa=1 rfa=1 lfy=.18 rfy=.10 lfz=-.02 rfz=.02 lfk=60 rfk=45 lfp=50 rfp=45 lhz=.20 rhz=.17|1.05: pitch=-50 y=.300 z=-.19 loin=-14 neck=8 head=16 lfy=.44 rfy=.34 lfz=.02 rfz=.14 lfk=98 rfk=70 lfp=75 rfp=60 ear=30 tail=22 mane=12|1.32: lfy=.30 rfy=.46 lfz=.20 rfz=.00 lfk=60 rfk=100 lfp=45 rfp=75|1.58: pitch=-49 y=.292 z=-.18 lfy=.42 rfy=.34 lfz=.05 rfz=.15 lfk=95 rfk=72 lfp=70 rfp=55 neck=6 mane=4|2.05: pitch=-17 y=.040 z=-.03 loin=-9 lfa=.65 rfa=.65 lfy=.12 rfy=.10 lfk=25 rfk=20 lfp=15 rfp=12 lfz=.05 rfz=.05 head=8 neck=0 tail=12|2.24: pitch=0 y=-.060 z=0 lfa=0 rfa=0 lfy=0 rfy=0 lfk=0 rfk=0 lfp=0 rfp=0 lfz=.02 rfz=.01 lfd=24 rfd=24 loin=-3 neck=12 lhz=.12 rhz=.10|2.6: y=-.004 lfd=0 rfd=0 loin=0 neck=6 head=0 lhz=0 rhz=0 lfz=0 rfz=0 ear=0 tail=0 mane=0"},
    {"kick", 0, 1.25, "0: y=-.004 neck=6|0.22: y=-.040 pitch=4 neck=30 z=.04 lhz=0 rhz=0 lha=0 rha=0 lhy=0 rhy=0 lhp=0 rhp=0 ear=60|0.46: pitch=17 y=-.055 z=.08 loin=10 lha=1 rha=1 lhy=.24 rhy=.22 lhz=.16 rhz=.16 lhp=50 rhp=50 neck=40|0.62: pitch=22 y=-.045 loin=16 lhy=.42 rhy=.40 lhz=-.74 rhz=-.72 lhp=78 rhp=78 tail=40|0.80: pitch=14 loin=4 lhy=.22 rhy=.20 lhz=.05 rhz=.05 lhp=40 rhp=40|0.98: pitch=1 y=-.050 z=.03 loin=0 lha=0 rha=0 lhy=0 rhy=0 lhz=.02 rhz=.02 lhp=0 rhp=0 neck=14 tail=12|1.25: pitch=0 y=-.004 z=0 lhz=0 rhz=0 neck=6 ear=0 tail=0"},
    {"hit", 0, 0.75, "0: y=-.004 neck=6|0.10: y=-.075 z=-.045 pitch=-3 roll=3 neck=-16 head=20 ear=60 lfk=0|0.26: y=-.060 roll=-2 neck=0 head=8 tsw=30|0.75: y=-.004 z=0 pitch=0 roll=0 neck=6 head=0 ear=0 tsw=0"},
    {"die", 0, 2.4, "0: y=-.004 neck=6 roll=0 x=0|0.22: y=-.12 pitch=2 neck=-12 head=18 ear=60 lfz=0 rfz=0 lhz=.05 rhz=.08 lfa=0 rfa=0 lha=0 rha=0 lfk=0 rfk=0 lfy=0 rfy=0 lhy=0 rhy=0 lfp=0 rfp=0 lhp=0 rhp=0 lfx=0 rfx=0 lhx=0 rhx=0|0.60: y=-.44 pitch=11 roll=4 neck=10 lfz=-.20 rfz=-.24 lfp=70 rfp=72 lfk=100 rfk=104 lfy=.05 rfy=.05 lhz=.22 rhz=.26 loin=-10 nyaw=0|0.95: y=-.76 pitch=5 roll=20 x=-.10 neck=22 head=4 lfa=.7 rfa=.7 lha=.7 rha=.7 lfz=-.05 rfz=-.10 lfy=.52 rfy=.50 lhz=.22 rhz=.24 lhy=.46 rhy=.44 rfx=.05 rhx=.05|1.30: y=-1.00 roll=74 x=-.26 pitch=0 neck=16 head=0 nyaw=4 lfa=1 rfa=1 lha=1 rha=1 lfy=.42 rfy=.30 lfz=.10 rfz=.02 lfk=50 rfk=62 lfp=20 rfp=30 lhy=.34 rhy=.22 lhz=.12 rhz=.10 lhp=20 rhp=20 loin=-4 lfx=0 lhx=0 rfx=0 rhx=0|1.55: roll=87 y=-1.06 neck=6 head=-6 lfy=.30 nyaw=-19 lfx=.04 lhx=.03|1.78: lfx=-.24 lhx=-.20 nyaw=-14|1.95: roll=90 neck=14 head=0 nyaw=-17 lfx=-.20 lhx=-.17 rfx=-.05 rhx=-.05 lfy=.22 rfy=.16 lfk=32 rfk=40 lhy=.17 rhy=.12 tsw=0 ear=20|2.4: lfx=-.23 lhx=-.20 lfy=.18 rfy=.14 lfk=26 rfk=34 lhy=.14 rhy=.10 lhz=.08 rhz=.06 neck=16 lfz=.06 rfz=0 nyaw=-17"} };
#define HZ_NMOVE ((int)(sizeof HZ_MOVES / sizeof *HZ_MOVES))
static const char HZ_FK[] = "xyzpdka";
static void hz_moveclip(const HzMove *m, HzClip *k) {
    memset(k, 0, sizeof *k); snprintf(k->name, sizeof k->name, "%s", m->name); k->loop = m->loop; k->T = m->T; k->n = (int)ceil(m->T * 30) + 1; k->c = xalloc((size_t)k->n * HC_NC, sizeof(double)); k->f = xalloc((size_t)k->n, sizeof *k->f);
    static double K[HC_NC][24][2]; int n[HC_NC]; memset(n, 0, sizeof n); const char *s = m->keys; while (*s) { char *e; const double t = strtod(s, &e); s = e; if (*s == ':') s++; while (*s && *s != '|') { while (*s == ' ') s++; char nm[12]; int j = 0; while (*s && *s != '=' && j < 11) nm[j++] = *s++; nm[j] = 0; if (*s != '=') break; const double v = strtod(s + 1, &e); s = e; int c = -1; for (int i = 0; i < 19; i++) if (!strcmp(nm, HC_NAME[i])) c = i; if (c < 0) { const int sd = nm[0] == 'r', hd = nm[1] == 'h'; const char *q = strchr(HZ_FK, nm[2]); if ((nm[0] == 'l' || nm[0] == 'r') && q) c = HC_FOOT + 7 * (2 * hd + sd) + (int)(q - HZ_FK); } if (c < 0) { char e[120]; snprintf(e, sizeof e, "horse: control %s of %s", nm, m->name); die(e); } if (!n[c] && t > 0) { K[c][0][0] = 0; K[c][0][1] = 0; n[c] = 1; } K[c][n[c]][0] = t; K[c][n[c]++][1] = v; } if (*s == '|') s++; }
    for (int i = 0; i < k->n; i++) { double *c = k->c + (size_t)i * HC_NC; const double t = k->T * i / (k->n - 1); for (int q = 0; q < HC_NC; q++) c[q] = n[q] ? hz_keyed((const double (*)[2])K[q], n[q], t) : 0; hz_pose(c, &k->f[i]); }
    if (g_hz_nball && !strcmp(m->name, "die")) for (int i = 0; i < k->n; i++) { double *c = k->c + (size_t)i * HC_NC; for (int r = 0; r < 4; r++) { const double y = hz_low(&k->f[i], NULL); if (y > -0.004 && (y < 0.004 || c[HC_ROLL] < 80)) break; c[HC_Y] -= y; hz_pose(c, &k->f[i]); } }
}
/* ---- salto ---- por apoios no tempo, com o chao passando a v */
static void hz_jump(HzClip *k) {
    static const double v = 5.6, T = 1.60; static const double S[4][2][2] = {{{-0.08, 0.10}, {1.10, 1.27}}, {{-0.16, 0.03}, {1.02, 1.19}}, {{0.20, 0.375}, {1.29, 1.47}}, {{0.175, 0.35}, {1.24, 1.42}}};      /* apoios de cada pata: antes e depois do obstaculo */
    memset(k, 0, sizeof *k); snprintf(k->name, sizeof k->name, "jump"); k->T = T; k->speed = v; k->n = 65; k->c = xalloc((size_t)k->n * HC_NC, sizeof(double)); k->f = xalloc((size_t)k->n, sizeof *k->f);
    static const double y[][2] = {{0, -0.05}, {0.16, -0.10}, {0.28, -0.03}, {0.40, 0.17}, {0.55, 0.42}, {0.71, 0.55}, {0.87, 0.42}, {1.01, 0.15}, {1.16, -0.07}, {1.32, -0.09}, {1.60, -0.05}}, p[][2] = {{0, 2}, {0.12, -6}, {0.30, -22}, {0.42, -21}, {0.71, 0}, {0.98, 15}, {1.12, 9}, {1.32, -4}, {1.60, 2}}, lo[][2] = {{0, 0}, {0.18, -12}, {0.40, 8}, {0.62, -6}, {0.95, -4}, {1.24, -10}, {1.60, 0}}, nk[][2] = {{0, 8}, {0.16, -4}, {0.36, 6}, {0.71, 26}, {0.98, 12}, {1.14, -2}, {1.35, 12}, {1.60, 8}}, tl[][2] = {{0, 26}, {0.40, 10}, {0.80, 50}, {1.2, 20}, {1.60, 26}};
#define HK(a, t) hz_keyed(a, (int)(sizeof a / sizeof *a), t)
    for (int i = 0; i < k->n; i++) { double *c = k->c + (size_t)i * HC_NC; const double t = T * i / (k->n - 1); c[HC_Y] = HK(y, t); c[HC_PITCH] = HK(p, t); c[HC_LOIN] = HK(lo, t); c[HC_NECK] = HK(nk, t); c[HC_HEAD] = -0.3 * c[HC_NECK] + 2; c[HC_TAIL] = HK(tl, t); c[HC_EAR] = -4; c[HC_MANE] = 8 + 14 * hz_step(0.5, 1.0, t) * hz_step(1.3, 1.05, t); c[HC_BACK] = 10; c[HC_STIR] = -0.4 * c[HC_PITCH];
        for (int f = 0; f < 4; f++) { const int h = f > 1; double *q = c + HC_FOOT + 7 * f; q[0] = (f & 1 ? 1 : -1) * 0.045; static const double SH[2][2] = {{0.06, 0.10}, {0.02, 0.12}}; int st = -1; for (int e = 0; e < 2; e++) if (t >= S[f][e][0] && t <= S[f][e][1]) st = e;
            if (st >= 0) { const double a = S[f][st][0], b = S[f][st][1], u = (t - a) / (b - a); q[2] = SH[h][st] + v * ((a + b) / 2 - t); q[4] = 26 * sin(GEO_PI * u); q[3] = 30 * hz_step(0.8, 1.0, u); continue; }
            double a, b, z0, z1; int fly = 0; if (t < S[f][0][0]) { a = S[f][0][0] - 0.38; b = S[f][0][0]; } else if (t < S[f][1][0]) { a = S[f][0][1]; b = S[f][1][0]; fly = 1; } else { a = S[f][1][1]; b = a + 0.40; } const int s0 = t < S[f][0][0] ? 0 : t < S[f][1][0] ? 0 : 1, s1 = t < S[f][0][0] ? 0 : 1; z0 = SH[h][s0] - v * (S[f][s0][1] - S[f][s0][0]) / 2; z1 = SH[h][s1] + v * (S[f][s1][1] - S[f][s1][0]) / 2; const double u = geo_clamp((t - a) / (b - a), 0, 1);
            if (!fly) { hz_swing(q, h, u, z0, z1, v * 0.35, h ? 0.18 : 0.25, 85, h ? 60 : 88, 30); continue; }
            /* por cima do obstaculo: dianteiras recolhidas sob o peito, traseiras dobradas atras */
            const double air = hz_step(0, 0.30, u) * hz_step(1, 0.78, u), z[5][2] = {{0, z0}, {0.42, h ? -0.22 : 0.10}, {0.62, h ? -0.16 : 0.16}, {0.88, h ? 0.30 : 0.40}, {1, z1}}, yy[5][2] = {{0, 0}, {0.38, h ? 0.36 : 0.48}, {0.62, h ? 0.44 : 0.42}, {0.86, 0.12}, {1, 0}}, pp[4][2] = {{0, 30}, {0.42, h ? 88 : 98}, {0.88, -4}, {1, 0}}, kk[4][2] = {{0, 6}, {0.45, 112}, {0.86, 5}, {1, 0}}; q[2] = HK(z, u); q[1] = HK(yy, u); q[3] = HK(pp, u); q[5] = HK(kk, u); q[6] = air; } hz_pose(c, &k->f[i]); }
#undef HK
}
#define HZ_NCLIP (HZ_NGAIT + HZ_NMOVE + 2)
static const char *hz_clipname(int i) { return i < HZ_NGAIT ? HZ_GAITS[i].name : i < HZ_NGAIT + HZ_NMOVE ? HZ_MOVES[i - HZ_NGAIT].name : i == HZ_NGAIT + HZ_NMOVE ? "jump" : "back"; }
static void hz_clip(int i, int side, HzClip *k) { if (i < HZ_NGAIT) hz_gait(&HZ_GAITS[i], k, 1); else if (i < HZ_NGAIT + HZ_NMOVE) hz_moveclip(&HZ_MOVES[i - HZ_NGAIT], k); else if (i == HZ_NGAIT + HZ_NMOVE) hz_jump(k); else { HzGait g = HZ_GAITS[0]; g.T = 1.25; g.v = 0.95; g.name = "back"; g.neck = 2; hz_gait(&g, k, -1); } hz_mane_side(k, side ? side : -1); }
/* ---- para o arquivo ---- */
static void hz_track(SiClip *a, int bone, int path, int n, double T, const float *v) { const int w = path == 1 ? 4 : 3; a->tr = realloc(a->tr, (size_t)(a->n + 1) * sizeof *a->tr); SiTrack *t = &a->tr[a->n++]; *t = (SiTrack){bone, path, n, 0, xalloc((size_t)n, 4), xalloc((size_t)n * w, 4)}; for (int i = 0; i < n; i++) t->tm[i] = (float)(T * i / (n - 1)); memcpy(t->val, v, (size_t)n * w * 4); }
static void hz_store(SiModel *m, const HzClip *k, double scale) {
    m->C = realloc(m->C, (size_t)(m->nc + 1) * sizeof *m->C); SiClip *a = &m->C[m->nc++]; memset(a, 0, sizeof *a); snprintf(a->name, sizeof a->name, "%s", k->name); a->dur = k->T; float *v = xalloc((size_t)k->n * 4, 4);
    for (int b = 1; b < HB_N; b++) { double mv = 0; const int p = HZ_B[b].par; SiQ last = {0, 0, 0, 1}; for (int i = 0; i < k->n; i++) { SiQ q = si_qnorm(si_qmul(si_qinv(k->f[i].D[p]), k->f[i].D[b])); if (q.x * last.x + q.y * last.y + q.z * last.z + q.w * last.w < 0) q = (SiQ){-q.x, -q.y, -q.z, -q.w}; last = q; v[4 * i] = (float)q.x; v[4 * i + 1] = (float)q.y; v[4 * i + 2] = (float)q.z; v[4 * i + 3] = (float)q.w; mv = fmax(mv, 1 - fabs(q.w)); } if (mv > 1e-9) hz_track(a, b, 1, k->n, k->T, v); }
    for (int i = 0; i < k->n; i++) si_put3(v + 3 * i, hz_si(gv_mul(k->f[i].P[HB_BODY], scale))); hz_track(a, HB_BODY, 0, k->n, k->T, v); double far_ = 0; for (int i = 0; i < k->n; i++) { const HzPose *o = &k->f[i]; const GV3 l = hz_rot(si_qinv(o->D[HB_SADDLE]), gv_sub(o->P[HB_HOLD], o->P[HB_SADDLE])); far_ = fmax(far_, gv_dist(l, gv_sub(hz_r(HB_HOLD), hz_r(HB_SADDLE)))); si_put3(v + 3 * i, hz_si(gv_mul(l, scale))); } if (far_ > 1e-4) hz_track(a, HB_HOLD, 0, k->n, k->T, v); free(v);
}

/* ---- conferencia em texto ---- casco no chao parado, pernas dentro do alcance, ciclo que fecha, angulos das juntas */
static GV3 hz_toe_at(const HzPose *o, int i, GV3 rest) { const int h = i > 1 ? (i == 3 ? HB_HHOOF_R : HB_HHOOF_L) : (i ? HB_HOOF_R : HB_HOOF_L); return gv_add(o->P[h], hz_rot(o->D[h], gv_sub(rest, hz_r(h)))); }
static double hz_joint(const HzPose *o, int a, int b, int c) { return acos(geo_clamp(gv_dot(gv_norm(gv_sub(o->P[a], o->P[b])), gv_norm(gv_sub(o->P[c], o->P[b]))), -1, 1)) / HZ_DEG; }
static int hz_check(int curves, const char *only) {
    int bad = 0; static HzField fd; hz_field(&fd, 0); hz_balls(&fd); for (int q = 0; q < HZ_NCLIP; q++) { if (only && strcmp(only, hz_clipname(q))) continue; HzClip k; hz_clip(q, -1, &k); double slip = 0, dig = 0, seam = 0, snap = 0, miss = 0, down[4] = {0}; int sb = 0, sf = 0, db = 0;
        for (int i = 0; i < k.n; i++) { const HzPose *o = &k.f[i]; const double dt = k.T / (k.n - 1); miss = fmax(miss, o->miss); for (int f = 0; f < 4; f++) { const GV3 r = hz_toe(f), t = hz_toe_at(o, f, r), h = hz_toe_at(o, f, gv(r.x, 0, r.z - 0.14)); dig = fmax(dig, -(o->D[HB_BODY].z > 0.3 ? 0 : fmin(t.y, h.y))); if (i && t.y < 0.0005) { const GV3 t0 = hz_toe_at(&k.f[i - 1], f, r); if (t0.y < 0.0005 && k.speed) { const double sl = fabs(t.z - t0.z + k.speed * dt); if (sl > 0.014) printf("  slide foot %d at %.3f s: %.0f mm, y %.1f %.1f\n", f, i * dt, sl * 1000, t0.y * 1000, t.y * 1000); slip = fmax(slip, sl); down[f] += 1.0 / (k.n - 1); } } }
            { int wb = 0; const double y = hz_low(o, &wb); if (-y > dig) { dig = -y; db = wb; } }
            if (i) for (int b = 1; b < HB_N; b++) { const double a = mv_angle(si_qmul(si_qinv(k.f[i - 1].D[b]), o->D[b])) / HZ_DEG / dt; if (a > snap) { snap = a; sb = b; sf = i; } } }
        if (k.loop) for (int b = 0; b < HB_N; b++) seam = fmax(seam, gv_dist(k.f[0].P[b], k.f[k.n - 1].P[b])); const int no = slip > 0.014 || dig > 0.012 || seam > 1e-3 || miss > 0.02 || snap > 2900; bad += no;
        printf("%s %-7s T %.2f v %.2f stride %.2f | slide %4.1f mm, under floor %4.1f mm (%s), reach %4.1f mm, seam %.1f mm, fastest %4.0f deg/s (%s %.2f s), lowered %.0f mm\n", no ? "FAIL" : "ok  ", k.name, k.T, k.speed, k.speed * k.T, slip * 1000, dig * 1000, HZ_B[db].name, miss * 1000, seam * 1000, snap, HZ_B[sb].name, sf * k.T / (k.n - 1), k.rise * 1000);
        if (curves) { static const struct { const char *n; int a, b, c; } J[] = {{"shoulder", HB_SCAP_L, HB_HUM_L, HB_RAD_L}, {"elbow", HB_HUM_L, HB_RAD_L, HB_CAN_L}, {"carpus", HB_RAD_L, HB_CAN_L, HB_PAS_L}, {"fetlockF", HB_CAN_L, HB_PAS_L, HB_HOOF_L}, {"stifle", HB_FEM_L, HB_TIB_L, HB_MET_L}, {"hock", HB_TIB_L, HB_MET_L, HB_HPAS_L}, {"fetlockH", HB_MET_L, HB_HPAS_L, HB_HHOOF_L}}; for (int j = 0; j < 7; j++) { printf("   %-9s", J[j].n); for (int e = 0; e < 16; e++) printf(" %4.0f", hz_joint(&k.f[e * (k.n - 1) / 15], J[j].a, J[j].b, J[j].c)); puts(""); }
            for (int f = 0; f < 4; f += 2) { printf("   toe %s y ", f ? "LH" : "LF"); for (int e = 0; e < 16; e++) printf(" %4.0f", 1000 * hz_toe_at(&k.f[e * (k.n - 1) / 15], f, hz_toe(f)).y); printf("\n        z   "); for (int e = 0; e < 16; e++) printf(" %4.0f", 1000 * hz_toe_at(&k.f[e * (k.n - 1) / 15], f, hz_toe(f)).z); puts(""); } }
        hz_clipfree(&k); }
    printf("horse: %d movements, %d past the limits\n", HZ_NCLIP, bad); return bad != 0;
}
