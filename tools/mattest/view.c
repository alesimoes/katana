/* visor so de teste: bola e chao com o material, para olhar. Nao entra no katana (o visor do estudio e outro modulo).
 * GGX com Fresnel de Schlick, sombra de Smith, ceu com duas caixas de luz e uma lampada; a parte especular e amostrada por importancia. */
typedef struct { double x, y, z; } V3;
static V3 v3(double x, double y, double z) { return (V3){x, y, z}; }
static V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 vmul(V3 a, double k) { return v3(a.x * k, a.y * k, a.z * k); }
static double vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 vnorm(V3 a) { return vmul(a, 1 / sqrt(vdot(a, a))); }
static V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double env(V3 d) {
    double e = d.y > 0 ? 0.35 + 0.45 * d.y : 0.12 + 0.1 * (1 + d.y); 
    if (d.y > 0.1) { const double u = d.x / d.y, w = d.z / d.y; e += 3.2 * mtl_smooth(0, 0.15, 0.7 - fabs(u + 1.3)) * mtl_smooth(0, 0.15, 0.9 - fabs(w - 0.6)) + 1.5 * mtl_smooth(0, 0.1, 0.4 - fabs(u - 1.8)) * mtl_smooth(0, 0.15, 1.2 - fabs(w - 0.5)); }
    return e;
}
/* albedo especular: integra o GGX por importancia numa direcao de vista; white = ceu igual a 1 (teste da fornalha) */
static double spec_int(V3 N, V3 V, double rough, double f0, int S, double rot, int white, double *fres) {
    const double a = rough * rough, a2 = a * a, nv = fmax(vdot(N, V), 1e-3); double sum = 0, fs = 0;
    const V3 up = fabs(N.y) < 0.9 ? v3(0, 1, 0) : v3(1, 0, 0), T = vnorm(vcross(up, N)), B = vcross(N, T);
    for (int i = 0; i < S; i++) {
        const double u = (i + 0.5) / S, p = 2 * MTL_PI * (i * 0.6180339887 + rot), c = sqrt((1 - u) / (1 + (a2 - 1) * u)), s = sqrt(1 - c * c);
        const V3 H = vadd(vadd(vmul(T, s * cos(p)), vmul(B, s * sin(p))), vmul(N, c)); const double vh = vdot(V, H); const V3 L = vadd(vmul(H, 2 * vh), vmul(V, -1)); const double nl = vdot(N, L);
        if (nl <= 0 || vh <= 0) continue;
        const double g = 2 * nl * nv / (nl * sqrt(a2 + (1 - a2) * nv * nv) + nv * sqrt(a2 + (1 - a2) * nl * nl)), w = g * vh / (c * nv), F = pow(1 - vh, 5);
        const double E = white ? 1 : env(L); sum += w * E * (f0 < 0 ? 1 - F : f0 + (1 - f0) * F); fs += w * E * F;
    }
    if (fres) *fres = fs / S;
    return sum / S;
}
static V3 shade(const MtlMat *t, double u, double v, V3 N, V3 T, V3 V, double rot) {      /* u, v em repeticoes */
    const double x = u * t->w - 0.5, y = v * t->h - 0.5; const V3 B = vcross(N, T); V3 n = vadd(vadd(vmul(T, mtl_bil(&t->nrm, x, y, 0)), vmul(B, mtl_bil(&t->nrm, x, y, 1))), vmul(N, mtl_bil(&t->nrm, x, y, 2)));
    n = vnorm(n); if (vdot(n, V) < 0.02) n = vnorm(vadd(n, vmul(V, 0.05 - vdot(n, V))));
    const double r = mtl_bil(&t->m[MO_ROUGH], x, y, 0), me = mtl_bil(&t->m[MO_METAL], x, y, 0), ao = mtl_bil(&t->m[MO_AO], x, y, 0); double c[3], out[3], fr; const V3 L = vnorm(v3(-0.55, 0.75, 0.6)), H = vnorm(vadd(L, V));
    for (int k = 0; k < 3; k++) c[k] = mtl_lin(mtl_bil(&t->m[MO_ALBEDO], x, y, k));
    const double b0 = spec_int(n, V, r, -1, 24, rot, 0, &fr), nl = fmax(0, vdot(n, L)), nv = fmax(vdot(n, V), 1e-3), nh = vdot(n, H), a2 = r * r * r * r, dn = nh * nh * (a2 - 1) + 1, D = a2 / (MTL_PI * dn * dn), G = 0.5 / (nl * sqrt(a2 + (1 - a2) * nv * nv) + nv * sqrt(a2 + (1 - a2) * nl * nl) + 1e-6), F = pow(1 - vdot(V, H), 5);
    const double sky = 0.55 + 0.42 * n.y - 0.18 * n.x;
    for (int k = 0; k < 3; k++) { const double f0 = 0.04 * (1 - me) + c[k] * me; out[k] = ao * (c[k] * (1 - me) * sky * 0.96 + b0 * f0 + fr) + 2.2 * nl * (c[k] * (1 - me) * 0.96 + MTL_PI * D * G * (f0 + (1 - f0) * F)); if (t->m[MO_EMISSIVE].p) out[k] += t->p.emissive * mtl_lin(mtl_bil(&t->m[MO_EMISSIVE], x, y, k)); if (t->p.sheen[0] > 0) out[k] += mtl_lin(t->p.sheen[k]) * pow(1 - nv, 3) * sky * ao; }
    return v3(out[0], out[1], out[2]);
}
typedef struct { const MtlMat *t; float *px; int s; double rep; } ViewJob;
static void view_row(void *q, int y0, int y1) {      /* metade esquerda: bola; metade direita: chao inclinado com 2x2 repeticoes */
    const ViewJob *j = q; const int s = j->s;
    for (int y = y0; y < y1; y++) for (int x = 0; x < 2 * s; x++) {
        double a[3] = {0, 0, 0};
        for (int k = 0; k < 4; k++) {
            const double sx = x + 0.25 + 0.5 * (k & 1), sy = y + 0.25 + 0.5 * (k >> 1), rot = mtl_r((uint32_t)x, (uint32_t)y, (uint32_t)k); V3 c = v3(0.05, 0.05, 0.055);
            if (x < s) { const double px = (sx / s - 0.5) * 2.1, py = (0.5 - sy / s) * 2.1, r2 = px * px + py * py; if (r2 < 1) { const V3 N = v3(px, py, sqrt(1 - r2)), T = vnorm(v3(N.z, 0, -N.x)); const double u = atan2(N.x, N.z) / (2 * MTL_PI), v = acos(N.y) / MTL_PI; c = shade(j->t, u * 2 * j->rep, v * j->rep, N, T, v3(0, 0, 1), rot); } }
            else { const V3 e = v3(0, 1.5, 2.3), d = vnorm(v3((sx / s - 1.5) * 1.0, -0.62 - (sy / s - 0.5) * 0.9, -1.15)); const double h = -e.y / d.y; const V3 p = vadd(e, vmul(d, h)); c = shade(j->t, p.x * 0.75, p.z * 0.75, v3(0, 1, 0), v3(1, 0, 0), vmul(d, -1), rot); }
            a[0] += c.x; a[1] += c.y; a[2] += c.z;
        }
        for (int k = 0; k < 3; k++) { const double v = a[k] / 4 * 0.75; j->px[((size_t)y * (size_t)(2 * s) + (size_t)x) * 3 + (size_t)k] = mtl_srgb((float)(v * (1 + v / 9) / (1 + v * 0.55))); }
    }
}
