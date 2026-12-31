/* ---------- studio/horse/body.c: o corpo do cavalo como campo (docs/studio/horse.md) ----------
 * O cavalo de referencia tem 1,60 m na cernelha, olha para +Z, pisa em y = 0 e tem a esquerda em +X. O contorno sai de tubos com secoes medidas (tronco,
 * pescoco, cabeca, canelas); os musculos e as pontas de osso sao formas menores somadas ou tiradas com transicao suave. Cada forma sabe de que osso e, e
 * por isso o peso da pele sai do mesmo campo que da a superficie. Tudo muda com o porte antes de virar malha; a altura e uma escala no fim. */
#define HZ_W 1.60      /* cernelha do cavalo de referencia */
#define HZ_DEG (GEO_PI / 180)
enum { HB_ROOT, HB_BODY, HB_LOIN, HB_PELVIS, HB_CHEST, HB_NECK1, HB_NECK2, HB_NECK3, HB_NECK4, HB_HEAD, HB_JAW, HB_EAR_L, HB_EAR_R,
    HB_SCAP_L, HB_HUM_L, HB_RAD_L, HB_CAN_L, HB_PAS_L, HB_HOOF_L, HB_SCAP_R, HB_HUM_R, HB_RAD_R, HB_CAN_R, HB_PAS_R, HB_HOOF_R,
    HB_FEM_L, HB_TIB_L, HB_MET_L, HB_HPAS_L, HB_HHOOF_L, HB_FEM_R, HB_TIB_R, HB_MET_R, HB_HPAS_R, HB_HHOOF_R,
    HB_TAIL1, HB_TAIL2, HB_TAIL3, HB_TAIL4, HB_TAIL5, HB_TAIL6, HB_MANE1, HB_MANE2, HB_MANE3, HB_MANE4, HB_FORE,
    HB_SADDLE, HB_STIR_L, HB_STIR_R, HB_HOLD, HB_N };
typedef struct { const char *name; int par; double x, y, z; } HzBone;
static const HzBone HZ_B[HB_N] = {
    {"horse", -1, 0, 0, 0}, {"body", HB_ROOT, 0, 1.36, 0.06}, {"loin", HB_BODY, 0, 1.41, -0.14}, {"pelvis", HB_LOIN, 0, 1.42, -0.36}, {"chest", HB_BODY, 0, 1.36, 0.22},
    {"neck_1", HB_CHEST, 0, 1.33, 0.58}, {"neck_2", HB_NECK1, 0, 1.49, 0.725}, {"neck_3", HB_NECK2, 0, 1.66, 0.845}, {"neck_4", HB_NECK3, 0, 1.82, 0.955}, {"head", HB_NECK4, 0, 1.955, 1.075}, {"jaw", HB_HEAD, 0, 1.865, 1.115},
    {"ear_L", HB_HEAD, 0.052, 2.045, 1.075}, {"ear_R", HB_HEAD, -0.052, 2.045, 1.075},
    {"scapula_L", HB_CHEST, 0.085, 1.49, 0.40}, {"humerus_L", HB_SCAP_L, 0.165, 1.135, 0.700}, {"radius_L", HB_HUM_L, 0.155, 0.955, 0.445}, {"cannon_L", HB_RAD_L, 0.150, 0.485, 0.474}, {"pastern_L", HB_CAN_L, 0.148, 0.205, 0.474}, {"hoof_L", HB_PAS_L, 0.148, 0.095, 0.540},
    {"scapula_R", HB_CHEST, -0.085, 1.49, 0.40}, {"humerus_R", HB_SCAP_R, -0.165, 1.135, 0.700}, {"radius_R", HB_HUM_R, -0.155, 0.955, 0.445}, {"cannon_R", HB_RAD_R, -0.150, 0.485, 0.474}, {"pastern_R", HB_CAN_R, -0.148, 0.205, 0.474}, {"hoof_R", HB_PAS_R, -0.148, 0.095, 0.540},
    {"femur_L", HB_PELVIS, 0.130, 1.255, -0.550}, {"tibia_L", HB_FEM_L, 0.165, 0.965, -0.410}, {"hind_cannon_L", HB_TIB_L, 0.145, 0.585, -0.685}, {"hind_pastern_L", HB_MET_L, 0.142, 0.222, -0.698}, {"hind_hoof_L", HB_HPAS_L, 0.142, 0.100, -0.632},
    {"femur_R", HB_PELVIS, -0.130, 1.255, -0.550}, {"tibia_R", HB_FEM_R, -0.165, 0.965, -0.410}, {"hind_cannon_R", HB_TIB_R, -0.145, 0.585, -0.685}, {"hind_pastern_R", HB_MET_R, -0.142, 0.222, -0.698}, {"hind_hoof_R", HB_HPAS_R, -0.142, 0.100, -0.632},
    {"tail_1", HB_PELVIS, 0, 1.495, -0.735}, {"tail_2", HB_TAIL1, 0, 1.455, -0.835}, {"tail_3", HB_TAIL2, 0, 1.31, -0.885}, {"tail_4", HB_TAIL3, 0, 1.12, -0.895}, {"tail_5", HB_TAIL4, 0, 0.90, -0.895}, {"tail_6", HB_TAIL5, 0, 0.66, -0.89},
    {"mane_1", HB_NECK1, 0, 1.66, 0.53}, {"mane_2", HB_NECK2, 0, 1.79, 0.69}, {"mane_3", HB_NECK3, 0, 1.90, 0.82}, {"mane_4", HB_NECK4, 0, 2.00, 0.94}, {"forelock", HB_HEAD, 0, 2.05, 1.12},
    {"saddle", HB_BODY, 0, 1.52, 0.06}, {"stirrup_L", HB_SADDLE, 0.24, 1.42, 0.12}, {"stirrup_R", HB_SADDLE, -0.24, 1.42, 0.12},
    {"rein_hold", HB_SADDLE, 0, 1.730, 0.365} };

typedef struct { double x, y, z, rf, rb, w, ef, eb, b; } HzSt;      /* centro; raio do lado de cima (ou da frente) e de baixo; meia largura; expoentes da secao; b: posicao na lista de ossos do tubo */
#define HZ_SUB 6
#define HZ_MAXST 24
typedef struct { HzSt s[(HZ_MAXST - 1) * HZ_SUB + 1]; double ty[(HZ_MAXST - 1) * HZ_SUB + 1], tz[(HZ_MAXST - 1) * HZ_SUB + 1]; int n, bone[8]; double k; GV3 lo, hi; } HzTube;
typedef struct { GV3 a, b; double ra[3], rb[3]; GV3 ax[3]; int ba, bb; double k, rmax; int cut, tag; GV3 mid; double half; } HzPrim;      /* a e b: pontas; raios nos eixos ax (0: lado, 1: atravessado, 2: ao longo); cut: tira em vez de somar */
#define HZ_MAXPR 160
typedef struct { HzTube t[12]; int nt; HzPrim p[HZ_MAXPR]; int np; double bulk, head, hoof, leg; } HzField;

static double hz_smin(double a, double b, double k) { const double h = fmax(k - fabs(a - b), 0) / k; return fmin(a, b) - h * h * k * 0.25; }
static double hz_step(double a, double b, double x) { x = geo_clamp((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static double hz_cr(double a, double b, double c, double d, double t) {      /* cubica que nao passa dos valores vizinhos */
    double m0 = (c - a) / 2, m1 = (d - b) / 2; const double s = c - b; if (s == 0) m0 = m1 = 0; else { if (m0 / s < 0) m0 = 0; if (m1 / s < 0) m1 = 0; if (m0 / s > 3) m0 = 3 * s; if (m1 / s > 3) m1 = 3 * s; }
    const double t2 = t * t, t3 = t2 * t; return (2 * t3 - 3 * t2 + 1) * b + (t3 - 2 * t2 + t) * m0 + (3 * t2 - 2 * t3) * c + (t3 - t2) * m1;
}
static void hz_tube(HzField *f, const HzSt *s, int n, double k, const int *bone, double mir) {
    HzTube *t = &f->t[f->nt++]; memset(t, 0, sizeof *t); t->k = k; memcpy(t->bone, bone, sizeof t->bone); t->n = (n - 1) * HZ_SUB + 1; t->lo = gv(1e9, 1e9, 1e9); t->hi = gv(-1e9, -1e9, -1e9);
    for (int i = 0; i < t->n; i++) {
        const int q = i / HZ_SUB < n - 1 ? i / HZ_SUB : n - 2; const double u = (double)(i - q * HZ_SUB) / HZ_SUB; const double *A = (const double *)&s[q > 0 ? q - 1 : 0], *B = (const double *)&s[q], *C = (const double *)&s[q + 1], *D = (const double *)&s[q + 2 < n ? q + 2 : n - 1]; double *o = (double *)&t->s[i];
        for (int c = 0; c < 9; c++) o[c] = c == 8 ? B[c] + (C[c] - B[c]) * u : hz_cr(A[c], B[c], C[c], D[c], u);
        t->s[i].x *= mir; const double r = fmax(fmax(t->s[i].rf, t->s[i].rb), t->s[i].w); t->lo = gv(fmin(t->lo.x, t->s[i].x - r), fmin(t->lo.y, t->s[i].y - r), fmin(t->lo.z, t->s[i].z - r)); t->hi = gv(fmax(t->hi.x, t->s[i].x + r), fmax(t->hi.y, t->s[i].y + r), fmax(t->hi.z, t->s[i].z + r));
    }
    for (int i = 0; i < t->n; i++) { const HzSt *a = &t->s[i ? i - 1 : 0], *b = &t->s[i + 1 < t->n ? i + 1 : i]; const double l = hypot(b->y - a->y, b->z - a->z); t->ty[i] = (b->y - a->y) / l; t->tz[i] = (b->z - a->z) / l; }
}
#define HZ_FAR 0.12
static double hz_boxd(GV3 p, GV3 lo, GV3 hi) { const double x = fmax(fmax(lo.x - p.x, p.x - hi.x), 0), y = fmax(fmax(lo.y - p.y, p.y - hi.y), 0), z = fmax(fmax(lo.z - p.z, p.z - hi.z), 0); return sqrt(x * x + y * y + z * z); }
static double hz_tube_d(const HzTube *t, GV3 p, double *b) {
    const double far = hz_boxd(p, t->lo, t->hi); *b = 0; if (far > HZ_FAR) return far;
    int bi = 0; double bd = 1e18, bu = 0, over = 0;
    for (int i = 0; i + 1 < t->n; i++) { const HzSt *a = &t->s[i], *c = &t->s[i + 1]; const double dy = c->y - a->y, dz = c->z - a->z, l2 = dy * dy + dz * dz; double u = ((p.y - a->y) * dy + (p.z - a->z) * dz) / l2; const double v = geo_clamp(u, 0, 1), ey = p.y - a->y - v * dy, ez = p.z - a->z - v * dz, d = ey * ey + ez * ez; if (d < bd) { bd = d; bi = i; bu = v; over = ((i == 0 && u < 0) ? -u : (i + 2 == t->n && u > 1) ? u - 1 : 0) * sqrt(l2); } }
    const HzSt *a = &t->s[bi], *c = &t->s[bi + 1];
#define HZ_L(f) (a->f + (c->f - a->f) * bu)
    double ty = t->ty[bi] + (t->ty[bi + 1] - t->ty[bi]) * bu, tz = t->tz[bi] + (t->tz[bi + 1] - t->tz[bi]) * bu; const double l = hypot(ty, tz); ty /= l; tz /= l;
    const double h = (p.y - HZ_L(y)) * tz - (p.z - HZ_L(z)) * ty, x = fabs(p.x - HZ_L(x)), w = HZ_L(w), r = h > 0 ? HZ_L(rf) : HZ_L(rb), e = h > 0 ? HZ_L(ef) : HZ_L(eb); *b = HZ_L(b);
#undef HZ_L
    const double q = pow(pow(x / w, e) + pow(fabs(h) / r, e), 1 / e), len = sqrt(x * x + h * h); double d = q < 1e-6 ? -fmin(w, r) : fmax(len * (1 - 1 / q), -fmin(w, r)); if (over > 0) d = d > 0 ? sqrt(d * d + over * over) : fmax(d, over - 0.01); return d;
}
static HzPrim *hz_prim(HzField *f, GV3 a, GV3 b, double rx0, double ry0, double rx1, double ry1, double k, int ba, int bb) {      /* rx: para o lado; ry: no plano do corpo, atravessado */
    if (f->np >= HZ_MAXPR) die("horse: too many shapes"); HzPrim *p = &f->p[f->np++]; memset(p, 0, sizeof *p); p->a = a; p->b = b; const double l = gv_dist(a, b); p->ax[2] = l > 1e-6 ? gv_mul(gv_sub(b, a), 1 / l) : gv(0, 0, 1); p->ax[1] = gv_norm(gv_cross(p->ax[2], gv(1, 0, 0))); p->ax[0] = gv_cross(p->ax[1], p->ax[2]);
    p->ra[0] = rx0; p->ra[1] = ry0; p->ra[2] = (rx0 + ry0) / 2; p->rb[0] = rx1; p->rb[1] = ry1; p->rb[2] = (rx1 + ry1) / 2; p->k = k; p->ba = ba; p->bb = bb; p->mid = gv_lerp(a, b, 0.5); p->half = l / 2; p->rmax = fmax(fmax(rx0, ry0), fmax(rx1, ry1)); return p;
}
static double hz_prim_d(const HzPrim *p, GV3 q, double *u) {
    *u = 0; const double far = gv_dist(q, p->mid) - p->half - p->rmax; if (far > HZ_FAR) return far;
    const GV3 v = gv_sub(q, p->a); const double L = 2 * p->half; double s = gv_dot(v, p->ax[2]), t = L > 1e-6 ? geo_clamp(s / L, 0, 1) : 0; *u = t; const double c[3] = {gv_dot(v, p->ax[0]), gv_dot(v, p->ax[1]), s - t * L}; double k0 = 0, k1 = 0;
    for (int i = 0; i < 3; i++) { const double r = p->ra[i] + (p->rb[i] - p->ra[i]) * t, a = c[i] / r; k0 += a * a; k1 += a * a / (r * r); } k0 = sqrt(k0); k1 = sqrt(k1); return k1 > 1e-9 ? k0 * (k0 - 1) / k1 : -p->rmax;
}
static void hz_pair(HzField *f, double x, double y, double z, double x2, double y2, double z2, double rx0, double ry0, double rx1, double ry1, double k, int ba, int bb, int cut) {      /* os dois lados; ossos dados pelo lado esquerdo */
    for (int s = 0; s < 2; s++) { const double g = s ? -1 : 1; int a = ba, b = bb; if (s) { const char *n = HZ_B[ba].name; if (n[strlen(n) - 2] == '_' && n[strlen(n) - 1] == 'L') a = ba >= HB_FEM_L && ba <= HB_HHOOF_L ? ba + 5 : ba >= HB_SCAP_L && ba <= HB_HOOF_L ? ba + 6 : ba + 1; n = HZ_B[bb].name; if (n[strlen(n) - 2] == '_' && n[strlen(n) - 1] == 'L') b = bb >= HB_FEM_L && bb <= HB_HHOOF_L ? bb + 5 : bb >= HB_SCAP_L && bb <= HB_HOOF_L ? bb + 6 : bb + 1; }
        HzPrim *p = hz_prim(f, gv(g * x, y, z), gv(g * x2, y2, z2), rx0, ry0, rx1, ry1, k, a, b); p->cut = cut; }
}
/* cabeca: ponto pelo comprimento s desde a nuca, altura h acima do eixo e lado x */
#define HZ_HY 1.985
#define HZ_HZ 1.085
#define HZ_HA 0.755      /* quanto o eixo desce */
#define HZ_HB 0.656      /* quanto avanca */
static GV3 hz_hd(const HzField *f, double s, double h, double x) { const double k = f->head; return gv(x * k, HZ_HY + k * (-HZ_HA * s + HZ_HB * h), HZ_HZ + k * (HZ_HB * s + HZ_HA * h)); }

static void hz_field(HzField *f, double bulk) {      /* bulk: -1 leve (puro-sangue, arabe) a 1 pesado (tracao) */
    memset(f, 0, sizeof *f); f->bulk = bulk; const double tw = 1 + 0.11 * bulk, lg = 1 + (bulk > 0 ? 0.30 : 0.10) * bulk, nk = 1 + 0.15 * bulk, mu = 1 + 0.10 * bulk; f->head = 1 + 0.045 * bulk; f->leg = lg; f->hoof = 1 + 0.22 * fmax(bulk, 0) + 0.05 * bulk;
    {   /* tronco: z, linha de cima, linha de baixo, meia largura; o eixo fica em 1,20 */
        static const double T[][6] = {{-0.815, 1.30, 1.12, 0.060, 2.0, 2.0}, {-0.775, 1.425, 1.04, 0.130, 2.0, 2.0}, {-0.70, 1.510, 0.985, 0.195, 2.0, 2.0}, {-0.58, 1.568, 0.955, 0.240, 2.0, 2.1}, {-0.44, 1.592, 0.950, 0.256, 1.95, 2.1}, {-0.30, 1.575, 0.930, 0.264, 1.95, 2.1}, {-0.15, 1.538, 0.890, 0.279, 2.0, 2.1}, {0.0, 1.512, 0.858, 0.283, 2.0, 2.1}, {0.15, 1.518, 0.838, 0.268, 1.9, 2.05}, {0.28, 1.558, 0.828, 0.240, 1.75, 2.0}, {0.40, 1.594, 0.832, 0.215, 1.6, 2.0}, {0.52, 1.575, 0.862, 0.198, 1.6, 2.0}, {0.64, 1.48, 0.910, 0.182, 1.8, 2.0}, {0.74, 1.36, 0.975, 0.150, 2.0, 2.0}, {0.80, 1.26, 1.06, 0.085, 2.0, 2.0}};
        static const double B[] = {0, 0, 0, 0, 0.15, 0.7, 1.5, 2, 2.2, 2.6, 3, 3, 3, 3, 3}; static const int bone[8] = {HB_PELVIS, HB_LOIN, HB_BODY, HB_CHEST}; HzSt s[15];
        for (int i = 0; i < 15; i++) { const double low = T[i][2] - (T[i][2] < 1 ? 0.02 * bulk : 0); s[i] = (HzSt){0, 1.20, T[i][0], T[i][1] - 1.20, 1.20 - low, T[i][3] * tw, T[i][4], T[i][5], B[i]}; }
        hz_tube(f, s, 15, 0.05, bone, 1); }
    {   /* pescoco: da cernelha a nuca; ponto da crina e ponto da garganta */
        static const double N[][7] = {{1.56, 0.36, 1.00, 0.74, 0.165, 1.8, 0}, {1.632, 0.475, 1.165, 0.838, 0.150, 1.65, 0.45}, {1.735, 0.615, 1.345, 0.888, 0.126, 1.6, 1.3}, {1.840, 0.745, 1.505, 0.945, 0.106, 1.6, 2.2}, {1.938, 0.868, 1.650, 1.012, 0.093, 1.65, 3.1}, {2.010, 0.975, 1.755, 1.068, 0.086, 1.75, 4}, {2.045, 1.060, 1.815, 1.105, 0.082, 2.0, 4.8}};
        static const int bone[8] = {HB_CHEST, HB_NECK1, HB_NECK2, HB_NECK3, HB_NECK4, HB_HEAD}; HzSt s[7]; for (int i = 0; i < 7; i++) { const double y = (N[i][0] + N[i][2]) / 2, z = (N[i][1] + N[i][3]) / 2, r = hypot(N[i][0] - N[i][2], N[i][1] - N[i][3]) / 2, g = 1 + (nk - 1) * (1 - i / 8.0); s[i] = (HzSt){0, y, z, r * g, r * g, N[i][4] * nk, N[i][5], 2.1, N[i][6]}; } hz_tube(f, s, 7, 0.07, bone, 1); }
    {   /* cabeca */
        static const double H[][6] = {{-0.035, 0.050, 0.050, 0.052, 2, 0}, {0.03, 0.074, 0.105, 0.078, 2.2, 0}, {0.11, 0.086, 0.158, 0.094, 2.4, 0}, {0.19, 0.087, 0.160, 0.099, 2.5, 0}, {0.27, 0.079, 0.134, 0.086, 2.4, 0}, {0.35, 0.069, 0.098, 0.066, 2.3, 0}, {0.43, 0.061, 0.072, 0.052, 2.2, 0}, {0.50, 0.058, 0.063, 0.050, 2.3, 0}, {0.555, 0.058, 0.064, 0.056, 2.3, 0}, {0.60, 0.047, 0.056, 0.051, 2.2, 0}, {0.632, 0.022, 0.030, 0.028, 2, 0}};
        static const int bone[8] = {HB_HEAD, HB_HEAD}; HzSt s[11]; for (int i = 0; i < 11; i++) { const GV3 c = hz_hd(f, H[i][0], 0, 0); const double k = f->head; s[i] = (HzSt){0, c.y, c.z, H[i][1] * k, H[i][2] * k, H[i][3] * k, H[i][4], 2.1, 0}; } hz_tube(f, s, 11, 0.035, bone, 1); }
    for (int g = 0; g < 2; g++) {
        const double m = g ? -1 : 1;
        {   static const double L[][7] = {{0.156, 0.985, 0.442, 0.092, 0.088, 0.070, 0}, {0.156, 0.89, 0.452, 0.080, 0.078, 0.062, 0}, {0.154, 0.76, 0.463, 0.060, 0.060, 0.050, 0}, {0.152, 0.63, 0.471, 0.046, 0.045, 0.041, 0}, {0.151, 0.54, 0.475, 0.044, 0.041, 0.043, 0.1}, {0.150, 0.487, 0.478, 0.047, 0.045, 0.046, 0.5}, {0.150, 0.435, 0.476, 0.039, 0.045, 0.040, 0.9}, {0.150, 0.39, 0.473, 0.0275, 0.040, 0.030, 1}, {0.149, 0.30, 0.471, 0.0255, 0.038, 0.027, 1}, {0.148, 0.245, 0.472, 0.028, 0.040, 0.031, 1.15}, {0.148, 0.205, 0.478, 0.034, 0.043, 0.036, 1.5}, {0.148, 0.165, 0.497, 0.030, 0.034, 0.033, 1.9}, {0.148, 0.125, 0.522, 0.032, 0.033, 0.036, 2.1}, {0.148, 0.090, 0.543, 0.042, 0.042, 0.043, 2.6}};
            const int bone[8] = {g ? HB_RAD_R : HB_RAD_L, g ? HB_CAN_R : HB_CAN_L, g ? HB_PAS_R : HB_PAS_L, g ? HB_HOOF_R : HB_HOOF_L}; HzSt s[14]; for (int i = 0; i < 14; i++) { const double k = i < 2 ? 1 + (lg - 1) * 0.6 : lg; s[i] = (HzSt){L[i][0], L[i][1], L[i][2], L[i][3] * k, L[i][4] * k, L[i][5] * k, 2, 2, L[i][6]}; } hz_tube(f, s, 14, 0.035, bone, m); }
        {   static const double L[][7] = {{0.165, 1.00, -0.405, 0.085, 0.110, 0.070, 0}, {0.162, 0.90, -0.455, 0.080, 0.092, 0.064, 0}, {0.156, 0.79, -0.537, 0.062, 0.066, 0.051, 0}, {0.150, 0.70, -0.603, 0.048, 0.050, 0.041, 0}, {0.147, 0.635, -0.650, 0.047, 0.048, 0.042, 0.15}, {0.145, 0.580, -0.682, 0.049, 0.052, 0.046, 0.55}, {0.144, 0.515, -0.694, 0.041, 0.050, 0.040, 0.95}, {0.143, 0.445, -0.697, 0.031, 0.043, 0.032, 1}, {0.143, 0.33, -0.699, 0.0275, 0.041, 0.029, 1}, {0.142, 0.262, -0.699, 0.030, 0.043, 0.033, 1.15}, {0.142, 0.222, -0.693, 0.036, 0.045, 0.038, 1.5}, {0.142, 0.178, -0.675, 0.032, 0.036, 0.034, 1.9}, {0.142, 0.135, -0.651, 0.033, 0.034, 0.036, 2.1}, {0.142, 0.092, -0.629, 0.042, 0.042, 0.042, 2.6}};
            const int bone[8] = {g ? HB_TIB_R : HB_TIB_L, g ? HB_MET_R : HB_MET_L, g ? HB_HPAS_R : HB_HPAS_L, g ? HB_HHOOF_R : HB_HHOOF_L}; HzSt s[14]; for (int i = 0; i < 14; i++) { const double k = i < 2 ? 1 + (lg - 1) * 0.6 : lg; s[i] = (HzSt){L[i][0], L[i][1], L[i][2], L[i][3] * k, L[i][4] * k, L[i][5] * k, 2, 2, L[i][6]}; } hz_tube(f, s, 14, 0.035, bone, m); }
    }
    {   /* sabugo do rabo */
        static const double T[][5] = {{1.505, -0.70, 0.045, 0.045, 0}, {1.485, -0.785, 0.038, 0.042, 0.3}, {1.42, -0.850, 0.031, 0.034, 1}, {1.30, -0.882, 0.026, 0.027, 2}, {1.16, -0.890, 0.018, 0.019, 2.6}, {1.08, -0.890, 0.010, 0.010, 3}}; static const int bone[8] = {HB_TAIL1, HB_TAIL2, HB_TAIL3, HB_TAIL4}; HzSt s[6]; for (int i = 0; i < 6; i++) s[i] = (HzSt){0, T[i][0], T[i][1], T[i][2], T[i][2], T[i][3], 2, 2, T[i][4]}; hz_tube(f, s, 6, 0.03, bone, 1); }

    /* ---- musculos e pontas de osso ---- */
    hz_pair(f, 0.105, 1.40, -0.44, 0.115, 1.34, -0.62, 0.142 * mu, 0.165, 0.110 * mu, 0.155, 0.08, HB_PELVIS, HB_PELVIS, 0);      /* gluteo */
    hz_pair(f, 0.100, 1.31, -0.690, 0.155, 0.985, -0.545, 0.088 * mu, 0.105, 0.058 * mu, 0.080, 0.06, HB_PELVIS, HB_FEM_L, 0);      /* posteriores da coxa */
    hz_pair(f, 0.155, 1.25, -0.45, 0.176, 1.00, -0.375, 0.090 * mu, 0.150, 0.062 * mu, 0.080, 0.06, HB_FEM_L, HB_FEM_L, 0);      /* quadriceps ate o joelho de tras */
    hz_pair(f, 0.128, 1.17, -0.575, 0.148, 0.93, -0.475, 0.092 * mu, 0.100, 0.054 * mu, 0.075, 0.09, HB_FEM_L, HB_FEM_L, 0);      /* biceps da coxa: enche o vao entre os dois */
    hz_pair(f, 0.172, 0.985, -0.352, 0.170, 0.955, -0.362, 0.036, 0.042, 0.034, 0.038, 0.04, HB_FEM_L, HB_TIB_L, 0);      /* patela */
    hz_pair(f, 0.212 * tw, 1.452, -0.325, 0.225 * tw, 1.418, -0.335, 0.026, 0.040, 0.022, 0.036, 0.05, HB_PELVIS, HB_PELVIS, 0);      /* ponta da anca */
    hz_pair(f, 0.075, 1.305, -0.782, 0.075, 1.285, -0.780, 0.035, 0.040, 0.035, 0.040, 0.06, HB_PELVIS, HB_PELVIS, 0);      /* ponta da nadega */
    hz_pair(f, 0.176, 0.93, -0.478, 0.156, 0.76, -0.575, 0.040 * lg, 0.070 * lg, 0.026 * lg, 0.034 * lg, 0.04, HB_TIB_L, HB_TIB_L, 0);      /* perna */
    hz_pair(f, 0.150, 0.80, -0.615, 0.145, 0.665, -0.742, 0.014 * lg, 0.017 * lg, 0.015 * lg, 0.016 * lg, 0.022, HB_TIB_L, HB_MET_L, 0);      /* tendao do jarrete */
    hz_pair(f, 0.150, 0.79, -0.600, 0.145, 0.655, -0.712, 0.013 * lg, 0.036 * lg, 0.014 * lg, 0.026 * lg, 0.03, HB_TIB_L, HB_MET_L, 0);      /* pele entre a perna e o tendao */
    hz_pair(f, 0.145, 0.668, -0.742, 0.144, 0.575, -0.728, 0.019 * lg, 0.021 * lg, 0.021 * lg, 0.024 * lg, 0.03, HB_MET_L, HB_MET_L, 0);      /* ponta do jarrete */
    hz_pair(f, 0.085, 1.45, 0.43, 0.150, 1.16, 0.675, 0.075 * mu, 0.090, 0.070 * mu, 0.105, 0.07, HB_SCAP_L, HB_SCAP_L, 0);      /* escapula */
    hz_pair(f, 0.160, 1.135, 0.715, 0.160, 1.09, 0.700, 0.048 * mu, 0.072, 0.044 * mu, 0.066, 0.06, HB_SCAP_L, HB_HUM_L, 0);      /* ponta do ombro */
    hz_pair(f, 0.125, 1.27, 0.46, 0.152, 1.03, 0.415, 0.078 * mu, 0.150, 0.058 * mu, 0.090, 0.06, HB_SCAP_L, HB_HUM_L, 0);      /* triceps */
    hz_pair(f, 0.148, 0.99, 0.362, 0.150, 0.955, 0.372, 0.026, 0.030, 0.026, 0.028, 0.045, HB_RAD_L, HB_RAD_L, 0);      /* cotovelo */
    hz_pair(f, 0.165, 0.935, 0.505, 0.158, 0.79, 0.500, 0.040 * lg, 0.042 * lg, 0.022 * lg, 0.024 * lg, 0.04, HB_RAD_L, HB_RAD_L, 0);      /* extensor do antebraco */
    hz_pair(f, 0.070, 1.13, 0.765, 0.085, 1.00, 0.690, 0.075 * mu, 0.075, 0.075 * mu, 0.080, 0.06, HB_CHEST, HB_CHEST, 0);      /* peito */
    hz_pair(f, 0.090, 1.00, 0.60, 0.115, 0.945, 0.46, 0.060, 0.075, 0.050, 0.060, 0.07, HB_CHEST, HB_CHEST, 0);      /* peito, por baixo */
    hz_pair(f, 0.066 * nk, 1.76, 1.000, 0.135, 1.23, 0.735, 0.034, 0.050, 0.055, 0.075, 0.06, HB_NECK4, HB_SCAP_L, 0);      /* braquiocefalico */
    hz_pair(f, 0.060 * nk, 1.72, 0.80, 0.105, 1.47, 0.52, 0.050, 0.080, 0.065, 0.10, 0.07, HB_NECK3, HB_SCAP_L, 0);      /* lateral do pescoco */
    hz_pair(f, 0.235 * tw, 1.05, -0.05, 0.215 * tw, 1.02, 0.18, 0.045, 0.13, 0.040, 0.12, 0.09, HB_BODY, HB_BODY, 0);      /* costelas */
    hz_pair(f, 0.045, 1.545, -0.36, 0.045, 1.50, -0.05, 0.045, 0.045, 0.045, 0.040, 0.05, HB_LOIN, HB_BODY, 0);      /* lombo, dos dois lados da espinha */
    hz_prim(f, gv(0, 1.37, 0.855), gv(0, 1.13, 0.795), 0.085, 0.050, 0.085, 0.050, 0.07, HB_NECK1, HB_CHEST);      /* base do pescoco, na frente */
    hz_prim(f, gv(0, 1.56, 0.905), gv(0, 1.20, 0.785), 0.080, 0.062, 0.100, 0.075, 0.08, HB_NECK2, HB_CHEST);      /* linha da frente do pescoco, lisa */
    hz_pair(f, 0.140, 1.05, 0.440, 0.150, 0.90, 0.455, 0.066 * mu, 0.092, 0.060 * lg, 0.078 * lg, 0.08, HB_HUM_L, HB_RAD_L, 0);      /* braco que entra no peito sem degrau */
    /* o que afunda */
    hz_pair(f, 0.118 * nk, 1.70, 1.045, 0.150, 1.29, 0.815, 0.012, 0.012, 0.016, 0.016, 0.045, HB_NECK1, HB_NECK1, 1);      /* sulco da jugular */
    hz_pair(f, 0.322 * tw, 1.31, -0.255, 0.318 * tw, 1.20, -0.275, 0.040, 0.055, 0.035, 0.050, 0.07, HB_LOIN, HB_LOIN, 1);      /* vazio */
    hz_pair(f, 0.236, 1.10, 0.545, 0.232, 1.26, 0.61, 0.018, 0.018, 0.014, 0.014, 0.05, HB_SCAP_L, HB_SCAP_L, 1);      /* entre a escapula e o triceps */
    hz_pair(f, 0.0, 1.16, 0.875, 0.0, 1.00, 0.80, 0.014, 0.020, 0.014, 0.024, 0.05, HB_CHEST, HB_CHEST, 1);      /* meio do peito */
    hz_pair(f, 0.0, 1.20, -0.86, 0.0, 0.98, -0.72, 0.022, 0.055, 0.020, 0.050, 0.05, HB_PELVIS, HB_PELVIS, 1);      /* entre as nadegas */

    /* ---- cabeca ---- */
#define HD(s_, h_, x_) hz_hd(f, s_, h_, x_).x, hz_hd(f, s_, h_, x_).y, hz_hd(f, s_, h_, x_).z
    const double hk = f->head;
    hz_pair(f, HD(0.135, -0.075, 0.062), HD(0.205, -0.080, 0.060), 0.034 * hk, 0.078 * hk, 0.030 * hk, 0.066 * hk, 0.03, HB_HEAD, HB_HEAD, 0);      /* ganacha */
    hz_pair(f, HD(0.150, 0.040, 0.078), HD(0.205, 0.036, 0.080), 0.022 * hk, 0.024 * hk, 0.022 * hk, 0.024 * hk, 0.03, HB_HEAD, HB_HEAD, 0);      /* arcada do olho */
    hz_pair(f, HD(0.225, -0.010, 0.082), HD(0.345, -0.012, 0.060), 0.010 * hk, 0.010 * hk, 0.007 * hk, 0.007 * hk, 0.025, HB_HEAD, HB_HEAD, 0);      /* crista da face */
    hz_pair(f, HD(0.555, 0.012, 0.045), HD(0.580, 0.004, 0.042), 0.016 * hk, 0.024 * hk, 0.015 * hk, 0.020 * hk, 0.02, HB_HEAD, HB_HEAD, 0);      /* narina, por fora */
    hz_prim(f, hz_hd(f, 0.592, -0.004, 0), hz_hd(f, 0.602, -0.006, 0), 0.049 * hk, 0.050 * hk, 0.047 * hk, 0.048 * hk, 0.03, HB_HEAD, HB_HEAD);      /* ponta do focinho, redonda */
    hz_pair(f, HD(0.105, 0.060, 0.088), HD(0.130, 0.058, 0.090), 0.010 * hk, 0.012 * hk, 0.010 * hk, 0.012 * hk, 0.03, HB_HEAD, HB_HEAD, 1);      /* cova acima do olho */
    hz_pair(f, HD(0.44, -0.004, 0.066), HD(0.31, 0.012, 0.086), 0.010 * hk, 0.018 * hk, 0.008 * hk, 0.014 * hk, 0.035, HB_HEAD, HB_HEAD, 1);      /* lado do focinho */
    hz_pair(f, HD(0.10, -0.170, 0), HD(0.32, -0.110, 0), 0.028 * hk, 0.045 * hk, 0.020 * hk, 0.030 * hk, 0.03, HB_JAW, HB_JAW, 1);      /* entre as ganachas */
    hz_pair(f, HD(0.548, 0.020, 0.064), HD(0.574, 0.004, 0.060), 0.0125 * hk, 0.0085 * hk, 0.013 * hk, 0.013 * hk, 0.010, HB_HEAD, HB_HEAD, 1);      /* narina */
    hz_pair(f, HD(0.172, 0.036, 0.096), HD(0.188, 0.034, 0.095), 0.0175 * hk, 0.0135 * hk, 0.0175 * hk, 0.0135 * hk, 0.007, HB_HEAD, HB_HEAD, 1);      /* abertura do olho */
    hz_pair(f, HD(0.500, -0.022, 0.058), HD(0.625, -0.020, 0.030), 0.010 * hk, 0.0028 * hk, 0.012 * hk, 0.0030 * hk, 0.008, HB_HEAD, HB_HEAD, 1);      /* boca */
    hz_pair(f, HD(0.555, -0.062, 0.0), HD(0.575, -0.052, 0.0), 0.026 * hk, 0.018 * hk, 0.026 * hk, 0.016 * hk, 0.02, HB_JAW, HB_JAW, 0);      /* queixo */
    for (int g = 0; g < 2; g++) {      /* orelha: concha virada para a frente e para fora */
        const double m = g ? -1 : 1; const int b = g ? HB_EAR_R : HB_EAR_L; const GV3 a = hz_hd(f, -0.010, 0.068, m * 0.050), t = gv(m * 0.078 * hk, a.y + 0.165 * hk, a.z + 0.030 * hk); const GV3 md = gv_lerp(a, t, 0.42); HzPrim *p;
        const GV3 e1 = gv(gv_lerp(a, t, 0.30).x + m * 0.007, gv_lerp(a, t, 0.30).y, gv_lerp(a, t, 0.30).z), e2 = gv(gv_lerp(a, t, 0.68).x + m * 0.007, gv_lerp(a, t, 0.68).y, gv_lerp(a, t, 0.68).z + 0.002);
        hz_prim(f, a, e1, 0.024 * hk, 0.024 * hk, 0.030 * hk, 0.023 * hk, 0.018, b, b); hz_prim(f, e1, e2, 0.030 * hk, 0.023 * hk, 0.023 * hk, 0.016 * hk, 0.012, b, b); hz_prim(f, e2, t, 0.023 * hk, 0.016 * hk, 0.005 * hk, 0.005 * hk, 0.010, b, b);
        p = hz_prim(f, gv(md.x + m * 0.012, md.y - 0.048, md.z + 0.023), gv(t.x + m * 0.002, t.y - 0.018, t.z + 0.009), 0.017 * hk, 0.019 * hk, 0.004 * hk, 0.006 * hk, 0.007, b, b); p->cut = 1; }
#undef HD
}
/* casco: tronco de cone inclinado, chato embaixo */
static const double HZ_HC[2][2] = {{0.540, 0.568}, {-0.632, -0.606}};      /* centro em z na coroa e na sola */
static double hz_hoof_d(const HzField *f, GV3 p, int hind) {
    const double hx = hind ? 0.142 : 0.148, H = 0.098, u = geo_clamp(p.y / H, 0, 1), c = HZ_HC[hind][1] + (HZ_HC[hind][0] - HZ_HC[hind][1]) * u, w = ((hind ? 0.064 : 0.067) + (0.053 - 0.066) * u) * f->hoof, l = ((hind ? 0.073 : 0.074) + (0.055 - 0.074) * u) * f->hoof, x = fabs(p.x) - hx, z = p.z - c, e = 2.3;
    const double q = pow(pow(fabs(x) / w, e) + pow(fabs(z) / l, e), 1 / e), len = hypot(x, z), d = q < 1e-6 ? -w : fmax(len * (1 - 1 / q), -w); return fmax(d * 0.93, fmax(-p.y, p.y - H));
}
/* o campo inteiro. part: 0 pele, 1 casco (de qual forma o ponto e) */
static double hz_eval(const HzField *f, GV3 p, int *part) {
    double d = 10, u; if (part) *part = 0; for (int i = 0; i < f->nt; i++) { const double e = hz_tube_d(&f->t[i], p, &u); if (e < d + f->t[i].k) d = hz_smin(d, e, f->t[i].k); }
    for (int i = 0; i < f->np; i++) if (!f->p[i].cut) { const double e = hz_prim_d(&f->p[i], p, &u); if (e < d + f->p[i].k) d = hz_smin(d, e, f->p[i].k); }
    for (int i = 0; i < f->np; i++) if (f->p[i].cut) { const double e = -hz_prim_d(&f->p[i], p, &u); if (e > d - f->p[i].k) d = -hz_smin(-d, -e, f->p[i].k); }
    if (p.y < 0.22) { const double h = hz_hoof_d(f, p, p.z < 0); if (part) *part = h < d; d = hz_smin(d, h, 0.010); d = fmax(d, -p.y); } return d;
}
static double hz_evalf(GV3 p, void *u) { return hz_eval((const HzField *)u, p, NULL); }
static GV3 hz_grad(const HzField *f, GV3 p, double e) { return gv_norm(gv(hz_eval(f, gv(p.x + e, p.y, p.z), NULL) - hz_eval(f, gv(p.x - e, p.y, p.z), NULL), hz_eval(f, gv(p.x, p.y + e, p.z), NULL) - hz_eval(f, gv(p.x, p.y - e, p.z), NULL), hz_eval(f, gv(p.x, p.y, p.z + e), NULL) - hz_eval(f, gv(p.x, p.y, p.z - e), NULL))); }
static GV3 hz_stick(const HzField *f, GV3 p, double off) { for (int i = 0; i < 6; i++) { const double d = hz_eval(f, p, NULL) - off; if (fabs(d) < 2e-4) break; p = gv_mad(p, hz_grad(f, p, 0.004), -geo_clamp(d, -0.05, 0.05)); } return p; }      /* leva o ponto para a pele, a off dela */
static int hz_ray(const HzField *f, GV3 o, GV3 d, double far, double off, GV3 *hit) {      /* de fora para dentro: primeiro ponto a off da pele */
    double t = 0; for (int i = 0; i < 400 && t < far; i++) { const GV3 p = gv_mad(o, d, t); const double e = hz_eval(f, p, NULL) - off; if (e < 1e-4) { *hit = p; return 1; } t += fmax(0.45 * e, 2e-4); } return 0;
}

/* ---- pesos ---- */
typedef struct { double w[HB_N]; } HzW;
static void hz_weights(const HzField *f, GV3 p, double sig, HzW *o) {
    memset(o, 0, sizeof *o); double d[12 + HZ_MAXPR], u[12 + HZ_MAXPR], lo = 1e9; int n = 0;
    for (int i = 0; i < f->nt; i++, n++) { d[n] = hz_tube_d(&f->t[i], p, &u[n]); lo = fmin(lo, d[n]); } for (int i = 0; i < f->np; i++, n++) { d[n] = f->p[i].cut ? 1e9 : hz_prim_d(&f->p[i], p, &u[n]); lo = fmin(lo, d[n]); }
    if (p.y < 0.10) { o->w[p.z < 0 ? (p.x > 0 ? HB_HHOOF_L : HB_HHOOF_R) : (p.x > 0 ? HB_HOOF_L : HB_HOOF_R)] = 1; return; }
    double sum = 0; for (int i = 0; i < n; i++) { const double e = d[i] - lo; if (e > 7 * sig) continue; const double w = exp(-e / sig); sum += w;
        if (i < f->nt) { const HzTube *t = &f->t[i]; const int k = (int)floor(u[i]); const double r = u[i] - k; o->w[t->bone[k]] += w * (1 - r); if (r > 0) o->w[t->bone[k + 1]] += w * r; }
        else { const HzPrim *q = &f->p[i - f->nt]; const double r = hz_step(0.2, 0.8, u[i]); o->w[q->ba] += w * (1 - r); o->w[q->bb] += w * r; } }
    for (int b = 0; b < HB_N; b++) o->w[b] /= sum;
    if (o->w[HB_HEAD] > 0) {      /* queixada: parte de baixo da cabeca */
        const double k = f->head, y = (p.y - HZ_HY) / k, z = (p.z - HZ_HZ) / k, s = -HZ_HA * y + HZ_HB * z, h = HZ_HB * y + HZ_HA * z, j = hz_step(-0.012, -0.045, h) * hz_step(0.10, 0.24, s); o->w[HB_JAW] += o->w[HB_HEAD] * j; o->w[HB_HEAD] *= 1 - j; }
}
