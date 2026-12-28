/* ---------- estudio, ver o que foi criado: contas de vetor, quaternio e matriz (docs/studio/view.md) ----------
 * Matrizes 4x4 por coluna, como no glTF. O binario e compilado com -ffast-math: isnan e isinf nao valem nada aqui, por isso
 * todo numero que vem de um arquivo passa por vw_fin, que olha os bits. */
typedef struct { float x, y, z; } VwV3;
typedef struct { float m[16]; } VwM4;

static float vw_fin(float f, long *bad) { uint32_t u; memcpy(&u, &f, 4); if ((u & 0x7F800000u) != 0x7F800000u && ((u >> 23) & 255) < 127 + 60) return f; if (bad) ++*bad; return 0; }
static float vw_clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static VwV3 vw_v3(float x, float y, float z) { VwV3 r = {x, y, z}; return r; }
static VwV3 vw3_add(VwV3 a, VwV3 b) { return vw_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static VwV3 vw3_sub(VwV3 a, VwV3 b) { return vw_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static VwV3 vw3_mul(VwV3 a, float k) { return vw_v3(a.x * k, a.y * k, a.z * k); }
static VwV3 vw3_had(VwV3 a, VwV3 b) { return vw_v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static float vw3_dot(VwV3 a, VwV3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static VwV3 vw3_cross(VwV3 a, VwV3 b) { return vw_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float vw3_len(VwV3 a) { return sqrtf(vw3_dot(a, a)); }
static VwV3 vw3_norm(VwV3 a) { const float l = vw3_len(a); return l > 1e-18f ? vw3_mul(a, 1 / l) : vw_v3(0, 0, 0); }
static VwV3 vw3_min(VwV3 a, VwV3 b) { return vw_v3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z); }
static VwV3 vw3_max(VwV3 a, VwV3 b) { return vw_v3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z); }

static VwM4 vwm_id(void) { VwM4 r = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}}; return r; }
static VwM4 vwm_mul(const VwM4 *a, const VwM4 *b) {
    VwM4 r;
    for (int c = 0; c < 4; c++) for (int l = 0; l < 4; l++)
        r.m[c * 4 + l] = a->m[l] * b->m[c * 4] + a->m[4 + l] * b->m[c * 4 + 1] + a->m[8 + l] * b->m[c * 4 + 2] + a->m[12 + l] * b->m[c * 4 + 3];
    return r;
}
static VwV3 vwm_dir(const VwM4 *a, VwV3 p) {
    const float *m = a->m;
    return vw_v3(m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z);
}
static VwV3 vwm_pt(const VwM4 *a, VwV3 p) { return vw3_add(vwm_dir(a, p), vw_v3(a->m[12], a->m[13], a->m[14])); }
/* normal: matriz de cofatores da parte 3x3 (a inversa transposta sem dividir pelo determinante; serve com escala desigual) */
static VwM4 vwm_cof(const VwM4 *a) {
    const float *m = a->m; const VwV3 x = vw_v3(m[0], m[1], m[2]), y = vw_v3(m[4], m[5], m[6]), z = vw_v3(m[8], m[9], m[10]);
    VwV3 a0 = vw3_cross(y, z), a1 = vw3_cross(z, x), a2 = vw3_cross(x, y); const float d = vw3_dot(x, a0) < 0 ? -1.f : 1.f;
    VwM4 r = {{ a0.x * d, a0.y * d, a0.z * d, 0, a1.x * d, a1.y * d, a1.z * d, 0, a2.x * d, a2.y * d, a2.z * d, 0, 0, 0, 0, 1 }};
    return r;
}
static float vwm_det3(const VwM4 *a) { const float *m = a->m; return vw3_dot(vw_v3(m[0], m[1], m[2]), vw3_cross(vw_v3(m[4], m[5], m[6]), vw_v3(m[8], m[9], m[10]))); }
static VwM4 vwm_trs(const float *t, const float *q, const float *s) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    VwM4 r = {{ (1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0,
              2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0,
              2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0, t[0], t[1], t[2], 1 }};
    return r;
}
static void vw_qnorm(float *q) {
    const float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l < 1e-12f) { q[0] = q[1] = q[2] = 0; q[3] = 1; return; }
    for (int i = 0; i < 4; i++) q[i] /= l;
}
static void vw_slerp(const float *a, const float *b, float t, float *o) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; const float sg = d < 0 ? -1.f : 1.f; d *= sg;
    float ka = 1 - t, kb = t;
    if (d < 0.9995f) { const float th = acosf(d), s = sinf(th); ka = sinf(ka * th) / s; kb = sinf(kb * th) / s; }
    for (int i = 0; i < 4; i++) o[i] = ka * a[i] + kb * sg * b[i];
    vw_qnorm(o);
}
static VwM4 vwm_look(VwV3 eye, VwV3 at, VwV3 up) {      /* camera olhando para -Z */
    const VwV3 f = vw3_norm(vw3_sub(at, eye)); VwV3 s = vw3_cross(f, up);
    if (vw3_len(s) < 1e-3f) s = vw3_cross(f, vw_v3(0, 0, -1));      /* vista de cima ou de baixo: -Z do mundo para o alto da imagem */
    s = vw3_norm(s); const VwV3 u = vw3_cross(s, f);
    VwM4 r = {{ s.x, u.x, -f.x, 0, s.y, u.y, -f.y, 0, s.z, u.z, -f.z, 0, -vw3_dot(s, eye), -vw3_dot(u, eye), vw3_dot(f, eye), 1 }};
    return r;
}
static VwM4 vwm_ortho(float hw, float hh, float zn, float zf) {
    VwM4 r = {{ 1 / hw, 0, 0, 0, 0, 1 / hh, 0, 0, 0, 0, -2 / (zf - zn), 0, 0, 0, -(zf + zn) / (zf - zn), 1 }};
    return r;
}
static VwM4 vwm_persp(float tan_half, float aspect, float zn, float zf) {
    VwM4 r = {{ 1 / (tan_half * aspect), 0, 0, 0, 0, 1 / tan_half, 0, 0, 0, 0, -(zf + zn) / (zf - zn), -1, 0, 0, -2 * zf * zn / (zf - zn), 0 }};
    return r;
}
