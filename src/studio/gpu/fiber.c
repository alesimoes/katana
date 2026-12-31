/* ---------- studio/gpu/fiber.c: a luz no fio e dentro do penteado (igual a shaders/fiber.glsl) ----------
 * Um fio: Marschner et al. 2003 na forma que conserva energia de Chiang et al. 2016 (reflexo, passagem, reflexo interno e o resto).
 * Muitos fios: espalhamento duplo de Zinke et al. 2008 sobre a densidade medida por mapas de opacidade (Yuksel e Keyser 2008). */
#define SG_NTAB 32
#define SG_NLIGHT 4
#define SG_DOM 8                 /* camadas do mapa de opacidade */
typedef struct { float dir[3], z0; float col[3], ext; float r[4], u[4], f[4]; } SgLight;      /* dir: para a luz; r,u,f: eixos do mapa (w = deslocamento); ext: meio lado em metros */
typedef struct {
    float eye[4], R[4], U[4], F[4];       /* R.w, U.w: centro em pixels; F.w: foco em pixels */
    float sky[4], gnd[4];                 /* luz do ambiente; sky.w: exposicao */
    float sigma[4], v[4];                 /* absorcao, e parte dos fios que e escura; variancias dos lobos 0..2; v.w: s da logistica */
    float alpha[4];                       /* seno e cosseno da inclinacao; z: profundidade do mapa de opacidade; w: lado da celula de densidade */
    float grid[4]; int32_t gdim[4];       /* origem da grade de densidade; medidas */
    int32_t w, h, nlight, dom;            /* imagem; luzes; lado do mapa de opacidade */
    int32_t ns, np, sub, slices;          /* fios, pontos por fio, partes por trecho, fatias de profundidade */
    float zn, zf, wscale, flags;
    SgLight light[SG_NLIGHT];
    float tab[SG_NTAB][4], tabb[SG_NTAB][4];      /* atenuacao media para a frente e para tras por |seno| do angulo */
} SgFrame;

static float sg_i0(float x) { float r = 1, t = 1; const float q = x * x * .25f; for (int i = 1; i < 10; i++) { t *= q / (float)(i * i); r += t; } return r; }
static float sg_li0(float x) { return x > 12 ? x + .5f * (-1.837877066f + logf(1 / x) + 1 / (8 * x)) : logf(sg_i0(x)); }
static float sg_mp(float ci, float co, float si, float so, float v) {      /* distribuicao ao longo do fio (d'Eon et al. 2011) */
    const float a = ci * co / v, b = si * so / v;
    return v <= .1f ? expf(sg_li0(a) - b - 1 / v + .6931f + logf(1 / (2 * v))) : expf(-b) * sg_i0(a) / (sinhf(1 / v) * 2 * v);
}
static float sg_np(float phi, float s) {      /* logistica cortada em [-pi, pi] */
    phi -= 2 * SG_PI * floorf(phi / (2 * SG_PI) + .5f); const float e = expf(-fabsf(phi) / s), c = 1 / (1 + expf(-SG_PI / s)), n = c - (1 - c);
    return e / (s * (1 + e) * (1 + e)) / n;
}
static float sg_fresnel(float c, float eta) {
    c = vw_clampf(c, 0, 1); const float s2 = (1 - c * c) / (eta * eta), t = sqrtf(fmaxf(0, 1 - s2)); if (s2 >= 1) return 1;
    const float a = (eta * c - t) / (eta * c + t), b = (c - eta * t) / (c + eta * t); return .5f * (a * a + b * b);
}
typedef struct { VwV3 A[4][4]; float phi[4][4]; } SgAp;      /* por posicao h e por lobo; so depende de quem olha */
static void sg_ap(const SgFrame *f, float so, float co, float jit, SgAp *o) {
    const float eta = 1.55f, etap = sqrtf(eta * eta - so * so) / fmaxf(co, 1e-3f), st = so / eta, ct = sqrtf(1 - st * st);
    for (int k = 0; k < 4; k++) {
        const float h = -1 + 2 * (((float)k + jit) * .25f), go = asinf(vw_clampf(h, -1, 1)), sg = vw_clampf(h / etap, -1, 1), cg = sqrtf(1 - sg * sg), gt = asinf(sg), l = 2 * cg / ct;
        const VwV3 T = vw_v3(expf(-f->sigma[0] * l), expf(-f->sigma[1] * l), expf(-f->sigma[2] * l)); const float F = sg_fresnel(co * cosf(go), eta);
        o->A[k][0] = vw_v3(F, F, F); o->A[k][1] = vw3_mul(T, (1 - F) * (1 - F)); o->A[k][2] = vw3_mul(vw3_had(o->A[k][1], T), F);
        const VwV3 q = vw3_mul(vw3_had(o->A[k][2], T), F); o->A[k][3] = vw_v3(q.x / (1 - T.x * F), q.y / (1 - T.y * F), q.z / (1 - T.z * F));
        for (int p = 0; p < 3; p++) o->phi[k][p] = 2 * (float)p * gt - 2 * go + (float)p * SG_PI;
    }
}
static void sg_fiber_tab(SgFrame *f) {      /* quanto passa e quanto volta de um fio, somado em volta dele */
    for (int i = 0; i < SG_NTAB; i++) {
        const float s = fminf((float)i / (SG_NTAB - 1), .995f), c = sqrtf(1 - s * s); VwV3 fw = vw_v3(0, 0, 0), bk = fw; const int N = 90;
        for (int j = 0; j < 8; j++) {
            SgAp a; sg_ap(f, s, c, ((float)j + .5f) / 8, &a);
            for (int k = 0; k < 4; k++) for (int q = 0; q < N; q++) {
                const float ph = -SG_PI + 2 * SG_PI * ((float)q + .5f) / N; VwV3 r = vw3_mul(a.A[k][3], 1 / (2 * SG_PI)); for (int p = 0; p < 3; p++) r = vw3_add(r, vw3_mul(a.A[k][p], sg_np(ph - a.phi[k][p], f->v[3])));
                r = vw3_mul(r, 2 * SG_PI / N / 32); if (fabsf(ph) > SG_PI / 2) fw = vw3_add(fw, r); else bk = vw3_add(bk, r);
            }
        }
        f->tab[i][0] = fw.x; f->tab[i][1] = fw.y; f->tab[i][2] = fw.z; f->tabb[i][0] = bk.x; f->tabb[i][1] = bk.y; f->tabb[i][2] = bk.z;
    }
}
/* parte dos fios que e escura. Grisalho e mistura de fio escuro e fio claro, nao um tom so; e na barba, crespa e sem mechas, os fios variam mais que
 * no cabelo: com todos iguais a barba clara era uma mancha sem fio nenhum */
static int sg_is_beard(const SgStyle *st);      /* char.c */
static float sg_salt(const SgStyle *st) { return st->ph >= 0 ? 0 : .38f * sg_smooth(.08f, .40f, st->eu); }
static float sg_strand_tone(const SgStrand *s, float w) {      /* claridade do fio em volta da cor do penteado; shaders/hairshade.comp faz o mesmo */
    if (w <= 0) return 1; uint32_t c = 0; for (int k = 0; k < 3; k++) c = sg_hash(c ^ (uint32_t)((int)floorf(s->root[k] * 480.f) + 4096)); const float r = sg_rnd(s->seed, 72); return (sg_rnd(s->seed, 73) < w ? .30f + .25f * r : .85f + .40f * r) * (.62f + .76f * sg_rnd(c, 74));      /* o segundo fator e do tufo: 2 mm de pele */
}
static void sg_fiber_setup(SgFrame *f, const SgStyle *st) {
    f->sigma[3] = st->clump == 0 && st->flat == 1 && sg_is_beard(st) ? fmaxf(.16f, sg_salt(st)) : sg_salt(st);
    const float bm = st->bm, bn = st->bn, q = .726f * bm + .812f * bm * bm + 3.7f * powf(bm, 20);
    f->sigma[0] = st->eu * .419f + st->ph * .187f; f->sigma[1] = st->eu * .697f + st->ph * .4f; f->sigma[2] = st->eu * 1.37f + st->ph * 1.05f;
    f->v[0] = q * q; f->v[1] = .25f * f->v[0]; f->v[2] = 4 * f->v[0]; f->v[3] = .626657069f * (.265f * bn + 1.194f * bn * bn + 5.372f * powf(bn, 22));
    f->alpha[0] = sinf(st->alpha * SG_PI / 180); f->alpha[1] = cosf(st->alpha * SG_PI / 180); sg_fiber_tab(f);
}
static VwV3 sg_tabat(const float (*t)[4], float s) { s = fminf(fabsf(s), 1) * (SG_NTAB - 1); int i = (int)s; if (i > SG_NTAB - 2) i = SG_NTAB - 2; const float k = s - (float)i; return sg_mix(vw_v3(t[i][0], t[i][1], t[i][2]), vw_v3(t[i + 1][0], t[i + 1][1], t[i + 1][2]), k); }
static VwV3 sg_pow3(VwV3 a, float n) { return vw_v3(powf(fmaxf(a.x, 1e-6f), n), powf(fmaxf(a.y, 1e-6f), n), powf(fmaxf(a.z, 1e-6f), n)); }

/* luz de uma lampada refletida pelo fio para quem olha; n = fios entre o ponto e a lampada; sol = o que os solidos tapam. Quanto mais o cabelo assenta,
 * mais fios se escondem uns atras dos outros: para a luz espalhada a conta satura (ha frestas), senao o penteado rente fica preto. O .08 e o .22 abrem a luz espalhada: na mecha os fios nunca correm todos na mesma direcao */
#define SG_NSAT 2.5f
static VwV3 sg_fiber_light(const SgFrame *f, const SgAp *ap, VwV3 T, VwV3 V, float so, float co, VwV3 L, float n, float sol) {
    const float si = vw_clampf(vw3_dot(L, T), -.999f, .999f), ci = sqrtf(1 - si * si); const VwV3 Lp = vw3_sub(L, vw3_mul(T, si)), Vp = vw3_sub(V, vw3_mul(T, so));
    const float cp = vw_clampf(vw3_dot(Lp, Vp) / fmaxf(ci * co, 1e-6f), -1, 1), phi = acosf(cp), sd = .5f * (so - si);      /* seno do angulo de diferenca */
    const VwV3 af = sg_tabat(f->tab, sd), ab = sg_tabat(f->tabb, sd); const float sa = f->alpha[0], ca = f->alpha[1], s2 = 2 * sa * ca, c2 = ca * ca - sa * sa, s4 = 2 * s2 * c2, c4 = c2 * c2 - s2 * s2;
    const float sp[3] = {so * c2 - co * s2, so * ca + co * sa, so * c4 + co * s4}, cq[3] = {fabsf(co * c2 + so * s2), fabsf(co * ca - so * sa), fabsf(co * c4 - so * s4)};
    const float dirf = expf(-n - sol), vf = fminf(.08f + n * f->v[1], .35f), sw = fmaxf(f->v[3], .75f); VwV3 d = vw_v3(0, 0, 0), g = d; const float mr = sg_mp(ci, co, si, so, f->v[2]) / (2 * SG_PI);
    for (int p = 0; p < 3; p++) {
        const float m = sg_mp(ci, cq[p], si, sp[p], f->v[p]), mg = sg_mp(ci, cq[p], si, sp[p], f->v[p] + vf); VwV3 a = vw_v3(0, 0, 0), b = a;
        for (int k = 0; k < 4; k++) { a = vw3_add(a, vw3_mul(ap->A[k][p], .125f * (sg_np(phi - ap->phi[k][p], f->v[3]) + sg_np(-phi - ap->phi[k][p], f->v[3])))); b = vw3_add(b, vw3_mul(ap->A[k][p], .25f * sg_np(phi - ap->phi[k][p], sw))); }
        d = vw3_add(d, vw3_mul(a, m)); g = vw3_add(g, vw3_mul(b, mg));
    }
    for (int k = 0; k < 4; k++) { const VwV3 r = vw3_mul(ap->A[k][3], .25f * mr); d = vw3_add(d, r); g = vw3_add(g, r); }
    const VwV3 a2 = vw3_had(af, af), k1 = vw_v3(1 / fmaxf(1 - a2.x, .02f), 1 / fmaxf(1 - a2.y, .02f), 1 / fmaxf(1 - a2.z, .02f)), ab3 = vw3_had(ab, vw3_had(ab, ab));
    const VwV3 Ab = vw3_add(vw3_had(vw3_had(ab, a2), k1), vw3_had(vw3_had(ab3, a2), vw3_had(k1, vw3_had(k1, k1)))); const VwV3 back = vw3_mul(Ab, .7f * sg_mp(ci, co, si, so, f->v[0] + f->v[2] * .5f + .22f) * (1 + cp) / (2 * SG_PI));
    const VwV3 tf = vw3_mul(sg_pow3(af, SG_NSAT * (1 - expf(-n / SG_NSAT))), expf(-sol)), s = vw3_mul(vw3_had(tf, vw3_add(g, back)), .7f * (1 - dirf)); return vw3_add(vw3_mul(vw3_add(d, back), dirf), s);
}

/* ---- densidade: grade de voxels e, por eixo, quantos fios ha ate o lado de fora ---- */
typedef struct { int n[3]; VwV3 o; float h; float *rho; float *dir, *body; float *tan; } SgVol;      /* dir: 6 por celula (+x -x +y -y +z -z), so fios; body: idem, o quanto o corpo tapa; tan: direcao media dos fios */
static void sg_vol_free(SgVol *v) { free(v->rho); free(v->dir); free(v->body); free(v->tan); memset(v, 0, sizeof *v); }
static size_t sg_vi(const SgVol *v, int x, int y, int z) { return ((size_t)z * v->n[1] + y) * v->n[0] + x; }
static void sg_vol_soft(SgVol *v);
#define SG_FAR(d) expf(-(d) / .07f)
static void sg_vol_make(SgVol *v, const float (*pt)[4], int ns, int np, const SgSdf *sdf, float h, const VwV3 *box) {
    VwV3 lo = vw_v3(1e9f, 1e9f, 1e9f), hi = vw_v3(-1e9f, -1e9f, -1e9f); for (long i = 0; i < (long)ns * np; i++) { const VwV3 p = vw_v3(pt[i][0], pt[i][1], pt[i][2]); lo = vw3_min(lo, p); hi = vw3_max(hi, p); } if (box) { lo = vw3_min(lo, box[0]); hi = vw3_max(hi, box[1]); }
    v->h = h; v->o = vw3_sub(lo, vw_v3(2 * h, 2 * h, 2 * h)); v->n[0] = (int)((hi.x - lo.x) / h) + 5; v->n[1] = (int)((hi.y - lo.y) / h) + 5; v->n[2] = (int)((hi.z - lo.z) / h) + 5;
    const size_t N = (size_t)v->n[0] * v->n[1] * v->n[2]; v->rho = xalloc(N, sizeof(float)); v->dir = xalloc(N * 6, sizeof(float)); v->body = xalloc(N * 6, sizeof(float)); v->tan = xalloc(N * 3, sizeof(float));
    for (int s = 0; s < ns; s++) for (int k = 0; k + 1 < np; k++) {      /* cada trecho soma sua area de sombra no meio dele, repartida pelas 8 celulas */
        const float *a = pt[(long)s * np + k], *b = a + 4; const VwV3 e = vw_v3(b[0] - a[0], b[1] - a[1], b[2] - a[2]); const float l = vw3_len(e), w = l * (a[3] + b[3]) / (h * h * h);
        const float fx = ((a[0] + b[0]) * .5f - v->o.x) / h - .5f, fy = ((a[1] + b[1]) * .5f - v->o.y) / h - .5f, fz = ((a[2] + b[2]) * .5f - v->o.z) / h - .5f; const int x = (int)fx, y = (int)fy, z = (int)fz; const float tx = fx - (float)x, ty = fy - (float)y, tz = fz - (float)z;
        for (int c = 0; c < 8; c++) { const float q = w * (c & 1 ? tx : 1 - tx) * (c & 2 ? ty : 1 - ty) * (c & 4 ? tz : 1 - tz); const size_t i = sg_vi(v, x + (c & 1), y + (c >> 1 & 1), z + (c >> 2)); v->rho[i] += q; const float *t = v->tan + i * 3; const float sg = t[0] * e.x + t[1] * e.y + t[2] * e.z < 0 ? -q / (l + 1e-9f) : q / (l + 1e-9f); v->tan[i * 3] += e.x * sg; v->tan[i * 3 + 1] += e.y * sg; v->tan[i * 3 + 2] += e.z * sg; }
    }
    for (int d = 0; d < 6; d++) {
        const int ax = d / 2, up = !(d & 1), st = ax == 0 ? 1 : ax == 1 ? v->n[0] : v->n[0] * v->n[1];      /* d = para onde se olha: soma do ponto ate la */
        for (int z = 0; z < v->n[2]; z++) for (int y = 0; y < v->n[1]; y++) for (int x = 0; x < v->n[0]; x++) {
            const int X = up && ax == 0 ? v->n[0] - 1 - x : x, Y = up && ax == 1 ? v->n[1] - 1 - y : y, Z = up && ax == 2 ? v->n[2] - 1 - z : z; const size_t i = sg_vi(v, X, Y, Z); const int c = ax == 0 ? X : ax == 1 ? Y : Z; float r = v->rho[i] * h * .5f, w = 1;
            if (up ? c < v->n[ax] - 1 : c > 0) { const size_t j = up ? i + (size_t)st : i - (size_t)st; r += v->dir[j * 6 + (size_t)d] + v->rho[j] * h * .5f; w = v->body[j * 6 + (size_t)d]; } if (v->rho[i] <= 0) r = fminf(r, 6) * SG_FAR(h);      /* longe do cabelo ele tapa cada vez menos ceu */
            if (sdf && sg_sdf_at(sdf, vw_v3(v->o.x + ((float)X + .5f) * h, v->o.y + ((float)Y + .5f) * h, v->o.z + ((float)Z + .5f) * h), NULL) < -h) w = 0;
            v->dir[i * 6 + (size_t)d] = r; v->body[i * 6 + (size_t)d] = w;
        }
    }
    sg_vol_soft(v);
}
static void sg_vol_soft(SgVol *v) {      /* a sombra do corpo vem de 6 direcoes so: borrada, para nao desenhar degraus */
    const size_t N = (size_t)v->n[0] * v->n[1] * v->n[2], st[3] = {1, (size_t)v->n[0], (size_t)v->n[0] * v->n[1]}; float *t = xalloc(N * 6, sizeof(float));
    for (int it = 0; it < 9; it++) { const int a = it % 3; for (int z = 0; z < v->n[2]; z++) for (int y = 0; y < v->n[1]; y++) for (int x = 0; x < v->n[0]; x++) { const size_t i = sg_vi(v, x, y, z); const int c = a == 0 ? x : a == 1 ? y : z; const size_t l = c ? i - st[a] : i, r = c + 1 < v->n[a] ? i + st[a] : i; for (int d = 0; d < 6; d++) t[i * 6 + (size_t)d] = .25f * v->body[l * 6 + (size_t)d] + .5f * v->body[i * 6 + (size_t)d] + .25f * v->body[r * 6 + (size_t)d]; } float *s = v->body; v->body = t; t = s; }
    free(t); for (size_t i = 0; i < N * 6; i++) v->body[i] = -logf(fmaxf(v->body[i], 1e-4f));
}
static void sg_vol_dir(const SgVol *v, VwV3 p, float o[6], float body) {
    const float f[3] = {(p.x - v->o.x) / v->h - .5f, (p.y - v->o.y) / v->h - .5f, (p.z - v->o.z) / v->h - .5f}; int c[3]; float t[3];
    for (int k = 0; k < 3; k++) { const float q = vw_clampf(f[k], 0, (float)v->n[k] - 1.001f); c[k] = (int)q; t[k] = q - (float)c[k]; }
    for (int d = 0; d < 6; d++) o[d] = 0;
    for (int q = 0; q < 8; q++) { const float w = (q & 1 ? t[0] : 1 - t[0]) * (q & 2 ? t[1] : 1 - t[1]) * (q & 4 ? t[2] : 1 - t[2]); const float *s = v->dir + sg_vi(v, c[0] + (q & 1), c[1] + (q >> 1 & 1), c[2] + (q >> 2)) * 6; const float *e = v->body + (s - v->dir); for (int d = 0; d < 6; d++) o[d] += w * (s[d] + body * e[d]); }
    if (body <= 0) { float q2 = 0; for (int k = 0; k < 3; k++) { const float e = (f[k] - vw_clampf(f[k], 0, (float)v->n[k] - 1.001f)) * v->h; q2 += e * e; } if (q2 > 0) for (int d = 0; d < 6; d++) o[d] *= SG_FAR(sqrtf(q2)); }
}
static const float SG_AX[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
static VwV3 sg_env(const SgFrame *f, VwV3 d) { const float k = .5f + .5f * d.y; return sg_mix(vw_v3(f->gnd[0], f->gnd[1], f->gnd[2]), vw_v3(f->sky[0], f->sky[1], f->sky[2]), k); }
static VwV3 sg_fiber_amb(const SgFrame *f, const SgVol *v, VwV3 p, VwV3 T) {
    float n[6]; sg_vol_dir(v, p, n, 1); for (int d = 0; d < 6; d++) n[d] = 7 * (1 - expf(-n[d] / 7));      /* sempre ha frestas e luz devolvida: seis eixos exageram o escuro */
    VwV3 s = vw_v3(0, 0, 0);
    for (int d = 0; d < 6; d++) { const VwV3 w = vw_v3(SG_AX[d][0], SG_AX[d][1], SG_AX[d][2]); const float si = vw3_dot(w, T); const VwV3 af = sg_tabat(f->tab, si), ab = sg_tabat(f->tabb, si); s = vw3_add(s, vw3_mul(vw3_had(sg_env(f, w), vw3_had(sg_pow3(af, n[d]), vw3_add(af, ab))), .25f * (1 - si * si))); }
    return s;
}

/* ---- mapa de opacidade em profundidade: por lampada, z do primeiro fio e SG_DOM camadas de fios somados ---- */
typedef struct { int n; float *z, *l; } SgDom;
static float sg_dom_t(const SgFrame *f, int k) { const float q = (float)(k + 1) / SG_DOM; return f->alpha[2] * q * sqrtf(q); }
static void sg_light_uv(const SgLight *L, int n, VwV3 p, float o[3]) {
    o[0] = ((p.x * L->r[0] + p.y * L->r[1] + p.z * L->r[2] - L->r[3]) / L->ext * .5f + .5f) * (float)n; o[1] = ((p.x * L->u[0] + p.y * L->u[1] + p.z * L->u[2] - L->u[3]) / L->ext * .5f + .5f) * (float)n; o[2] = p.x * L->f[0] + p.y * L->f[1] + p.z * L->f[2] - L->f[3];
}
static void sg_light_make(SgLight *L, VwV3 to, VwV3 col, VwV3 lo, VwV3 hi) {
    const VwV3 d = vw3_norm(to), c = vw3_mul(vw3_add(lo, hi), .5f); VwV3 r = vw3_norm(vw3_cross(fabsf(d.y) < .95f ? vw_v3(0, 1, 0) : vw_v3(1, 0, 0), d)), u = vw3_cross(d, r); const float R = vw3_len(vw3_sub(hi, lo)) * .5f; const VwV3 f = vw3_mul(d, -1);
    const SgLight o = {{d.x, d.y, d.z}, 0, {col.x, col.y, col.z}, R * 1.02f, {r.x, r.y, r.z, vw3_dot(c, r)}, {u.x, u.y, u.z, vw3_dot(c, u)}, {f.x, f.y, f.z, vw3_dot(c, f) - R}}; *L = o;
}
static void sg_dom_make(const SgFrame *f, const SgLight *L, SgDom *m, const float (*pt)[4], int ns, int np, float wscale) {
    const int n = f->dom; m->n = n; m->z = xalloc((size_t)n * n, sizeof(float)); m->l = xalloc((size_t)n * n * SG_DOM, sizeof(float)); for (long i = 0; i < (long)n * n; i++) m->z[i] = 1e9f;
    const float tx = 2 * L->ext / (float)n; float th[SG_DOM]; for (int k = 0; k < SG_DOM; k++) th[k] = sg_dom_t(f, k);
    for (int pass = 0; pass < 2; pass++) for (int s = 0; s < ns; s++) for (int k = 0; k + 1 < np; k++) {
        const float *a = pt[(long)s * np + k], *b = a + 4; float p[3], q[3]; sg_light_uv(L, n, vw_v3(a[0], a[1], a[2]), p); sg_light_uv(L, n, vw_v3(b[0], b[1], b[2]), q);
        const float dx = q[0] - p[0], dy = q[1] - p[1], len = sqrtf(dx * dx + dy * dy); const int N = (int)ceilf(len) + 1; const float cov = len * (a[3] + b[3]) * wscale / tx / (float)N;
        for (int i = 0; i < N; i++) {
            const float t = ((float)i + .5f) / (float)N, x = p[0] + dx * t, y = p[1] + dy * t, z = p[2] + (q[2] - p[2]) * t; const int X = (int)x, Y = (int)y; if (x < 0 || y < 0 || X >= n || Y >= n) continue;
            const size_t c = (size_t)Y * n + X; if (!pass) { if (z < m->z[c]) m->z[c] = z; } else for (int j = SG_DOM - 1; j >= 0 && z <= m->z[c] + th[j]; j--) m->l[c * SG_DOM + (size_t)j] += cov;
        }
    }
}
/* fios entre a lampada e o ponto, com filtro 3x3 */
static float sg_dom_at(const SgFrame *f, const SgLight *L, const SgDom *m, VwV3 p) {
    float q[3], s = 0; sg_light_uv(L, m->n, p, q); const int X = (int)floorf(q[0] - .5f), Y = (int)floorf(q[1] - .5f); const float fx = q[0] - .5f - (float)X, fy = q[1] - .5f - (float)Y;
    static const float K[4] = {0, 1, 1, 0}; (void)K; const float wx[4] = {(1 - fx) / 3, 1.f / 3, 1.f / 3, fx / 3}, wy[4] = {(1 - fy) / 3, 1.f / 3, 1.f / 3, fy / 3};
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
        const int x = X - 1 + i, y = Y - 1 + j; if (x < 0 || y < 0 || x >= m->n || y >= m->n) continue;
        const size_t c = (size_t)y * m->n + x; const float d = q[2] - m->z[c]; if (d <= 0) continue;
        float t0 = 0, l0 = 0, v = m->l[c * SG_DOM + SG_DOM - 1]; for (int k = 0; k < SG_DOM; k++) { const float t1 = sg_dom_t(f, k), l1 = m->l[c * SG_DOM + (size_t)k]; if (d < t1) { v = l0 + (l1 - l0) * (d - t0) / (t1 - t0); break; } t0 = t1; l0 = l1; }
        s += v * wx[i] * wy[j];
    }
    return s;
}
/* o mesmo para superficies: a sombra fica mais larga quanto mais longe o cabelo esta */
static const float SG_DISC[12][2] = {{-.326f, -.406f}, {-.840f, -.074f}, {-.696f, .457f}, {-.203f, .621f}, {.962f, -.195f}, {.473f, -.480f}, {.519f, .767f}, {.185f, -.893f}, {.507f, .064f}, {.896f, .412f}, {-.322f, -.933f}, {-.792f, -.598f}};
static float sg_dom_soft(const SgFrame *f, const SgLight *L, const SgDom *m, VwV3 p) {      /* devolve quanto da luz passa */
    float q[3]; sg_light_uv(L, m->n, p, q); const float tx = 2 * L->ext / (float)m->n; float zs = 0, zn = 0, s = 0;
    for (int i = 0; i < 12; i++) { const int x = (int)(q[0] + SG_DISC[i][0] * .02f / tx), y = (int)(q[1] + SG_DISC[i][1] * .02f / tx); if (x < 0 || y < 0 || x >= m->n || y >= m->n) continue; const float z = m->z[(size_t)y * m->n + x]; if (z < q[2]) { zs += q[2] - z; zn++; } }
    const float r = zn > 0 ? vw_clampf(zs / zn * .07f, .0012f, .012f) : .0012f;
    for (int i = 0; i < 12; i++) s += expf(-sg_dom_at(f, L, m, vw3_add(p, vw3_add(vw3_mul(vw_v3(L->r[0], L->r[1], L->r[2]), SG_DISC[i][0] * r), vw3_mul(vw_v3(L->u[0], L->u[1], L->u[2]), SG_DISC[i][1] * r)))));
    return s / 12;
}
