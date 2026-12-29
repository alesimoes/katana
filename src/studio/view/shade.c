/* ---------- estudio, ver: cor de um ponto e uma vista inteira (docs/studio/view.md) ----------
 * Material de metal e rugosidade: GGX, Smith correlacionado, Schlick. Uma luz principal com sombra, presa a camera (acima, a esquerda),
 * uma de contorno por tras, e um ceu claro com chao escuro no lugar de um ambiente fotografado. O tom final preserva a cor do material
 * (curva neutra da Khronos), para a cor na imagem poder ser comparada com a pedida. */
typedef struct {
    const VwScene *s; const VwGeo *g; VwCam cam, lit; int mode, ss, w, h; float ground, grid; int showground;
    VwRas ras, sh; VwV3 key, rim; float *img; long hit, inside;
    int *blend; int nblend, noshadow; float bias; VwRoomL *room;      /* room: luz de dentro (light.c); a cor fica sem o tom final ate o fim */
} VwShot;

static VwV3 vw_env(VwV3 d, float rough) {      /* claridade que chega de uma direcao */
    const float k = 0.15f + 0.85f * rough, u = vw_clampf(0.5f + 0.5f * d.y / k, 0, 1), t = u * u * (3 - 2 * u);
    return vw_v3(0.22f + (0.92f - 0.22f) * t, 0.21f + (0.95f - 0.21f) * t, 0.20f + (1.02f - 0.20f) * t);
}
static float vw_shadow(const VwShot *S, VwV3 p, VwV3 n) {
    if (S->noshadow) return 1;
    const VwCam *c = &S->lit; const VwV3 q = vw3_add(p, vw3_mul(n, S->bias)); const float *m = c->vp.m;
    const float x = (m[0] * q.x + m[4] * q.y + m[8] * q.z + m[12]) * 0.5f + 0.5f, y = 0.5f - (m[1] * q.x + m[5] * q.y + m[9] * q.z + m[13]) * 0.5f, z = m[2] * q.x + m[6] * q.y + m[10] * q.z + m[14] - 0.0015f;
    const float fx = x * (float)c->w - 0.5f, fy = y * (float)c->h - 0.5f; const int ix = (int)floorf(fx), iy = (int)floorf(fy); const float ax = fx - (float)ix, ay = fy - (float)iy; float sum = 0;
    for (int j = -1; j <= 2; j++) for (int i = -1; i <= 2; i++) {      /* 3x3 com as pontas interpoladas */
        const int X = ix + i, Y = iy + j; if (X < 0 || Y < 0 || X >= c->w || Y >= c->h) { sum += (i == -1 ? 1 - ax : i == 2 ? ax : 1) * (j == -1 ? 1 - ay : j == 2 ? ay : 1); continue; }
        if (S->sh.z[(size_t)Y * c->w + X] >= z) sum += (i == -1 ? 1 - ax : i == 2 ? ax : 1) * (j == -1 ? 1 - ay : j == 2 ? ay : 1);
    }
    return sum / 9;
}
static VwV3 vw_brdf(VwV3 n, VwV3 v, VwV3 l, VwV3 dif, VwV3 f0, float a) {
    const float nl = vw3_dot(n, l), nv = vw_clampf(vw3_dot(n, v), 1e-3f, 1); if (nl <= 0) return vw_v3(0, 0, 0);
    const VwV3 h = vw3_norm(vw3_add(l, v)); const float nh = vw_clampf(vw3_dot(n, h), 0, 1), vh = vw_clampf(vw3_dot(v, h), 0, 1), a2 = a * a, q = nh * nh * (a2 - 1) + 1;
    const float D = a2 / (3.14159265f * q * q), G = 0.5f / (nl * sqrtf(nv * nv * (1 - a2) + a2) + nv * sqrtf(nl * nl * (1 - a2) + a2)), f = powf(1 - vh, 5), sp = D * G;
    const VwV3 F = vw3_add(f0, vw3_mul(vw3_sub(vw_v3(1, 1, 1), f0), f));
    return vw3_mul(vw3_add(vw3_mul(vw3_had(dif, vw3_sub(vw_v3(1, 1, 1), F)), 1 / 3.14159265f), vw3_mul(F, sp)), nl);
}
static VwV3 vw_tone(VwV3 c) {      /* curva neutra: ate 0,76 a cor passa quase sem mudar; acima, comprime e dessatura */
    const float x = c.x < c.y ? (c.x < c.z ? c.x : c.z) : c.y < c.z ? c.y : c.z, off = x < 0.08f ? x - 6.25f * x * x : 0.04f, sc = 0.8f - 0.04f; c = vw3_sub(c, vw_v3(off, off, off));
    const float pk = c.x > c.y ? (c.x > c.z ? c.x : c.z) : c.y > c.z ? c.y : c.z; if (pk < sc) return c;
    const float d = 1 - sc, np = 1 - d * d / (pk + d - sc), g = 1 - 1 / (0.15f * (pk - np) + 1); c = vw3_mul(c, np / pk);
    return vw3_add(vw3_mul(c, 1 - g), vw_v3(np * g, np * g, np * g));
}
static VwV3 vw_hue(uint32_t k) { k = (k + 1) * 2654435761u; const float h = (float)(k >> 8 & 0xFFFF) / 65536 * 6; const float a = 0.12f, b = 0.75f; return vw_v3(a + b * vw_clampf(fabsf(h - 3) - 1, 0, 1), a + b * vw_clampf(2 - fabsf(h - 2), 0, 1), a + b * vw_clampf(2 - fabsf(h - 4), 0, 1)); }

/* cor linear, ja no tom final, e a opacidade; t = distancia no raio */
static VwV3 vw_shade(const VwShot *S, int id, float px, float py, float *alpha, float *dist) {
    const VwGeo *g = S->g; const VwScene *s = S->s; const VwTri *t = &g->tri[id]; const VwInst *in = &g->inst[t->inst]; const VwPrim *p = &s->prim[in->prim]; const VwMat *m = &s->mat[p->mat];
    float bs[3][3]; VwV3 dir; *alpha = 1; *dist = 1e18f;
    if (!vw_bary3(g, &S->cam, t, px, py, bs, dist, &dir)) { *alpha = 0; return vw_v3(0, 0, 0); }
    float b[3]; float sum = 0; for (int k = 0; k < 3; k++) { b[k] = vw_clampf(bs[0][k], 0, 1); sum += b[k]; } for (int k = 0; k < 3; k++) b[k] /= sum;
    const VwV3 A = g->p[t->v[0]], B = g->p[t->v[1]], C = g->p[t->v[2]], v = vw3_mul(vw3_norm(dir), -1), P = vw3_add(vw3_add(vw3_mul(A, b[0]), vw3_mul(B, b[1])), vw3_mul(C, b[2]));
    const VwV3 gn = vw3_norm(vw3_cross(vw3_sub(B, A), vw3_sub(C, A))); const int back = vw3_dot(gn, v) < 0;
    VwV3 n = vw3_norm(vw3_add(vw3_add(vw3_mul(g->n[t->v[0]], b[0]), vw3_mul(g->n[t->v[1]], b[1])), vw3_mul(g->n[t->v[2]], b[2]))); if (vw3_len(n) < 0.5f) n = gn;
    const size_t l0 = t->v[0] - in->v0, l1 = t->v[1] - in->v0, l2 = t->v[2] - in->v0; const int full = S->mode == VW_SHADED;
    float base[4] = { 0.55f, 0.55f, 0.55f, 1 }, metal = 0, rough = 0.75f, occ = 1; VwV3 emis = vw_v3(0, 0, 0);
    if (S->mode == VW_FACES) { base[0] = back ? 0.85f : 0.12f; base[1] = back ? 0.08f : 0.30f; base[2] = back ? 0.05f : 0.65f; }
    else if (S->mode == VW_UV) {
        if (!p->uv[0]) { base[0] = 0.8f; base[1] = 0; base[2] = 0.8f; }
        else { float uv[6]; vw_uv3(g, p, t, 0, bs, uv); const float u = uv[0] - floorf(uv[0]), w = uv[1] - floorf(uv[1]); const int ck = ((int)floorf(u * 16) + (int)floorf(w * 16)) & 1; const float k = ck ? 1.f : 0.35f; base[0] = (0.1f + 0.8f * u) * k; base[1] = (0.1f + 0.8f * w) * k; base[2] = 0.35f * k; }
    } else if (S->mode == VW_WEIGHTS) {
        VwV3 c = vw_v3(0, 0, 0); float q = 0; if (p->jnt) for (int e = 0; e < 3; e++) { const size_t l = e == 0 ? l0 : e == 1 ? l1 : l2; for (int k = 0; k < 4; k++) { const float w = p->wgt[l * 4 + k] * b[e]; if (w > 0) { c = vw3_add(c, vw3_mul(vw_hue(p->jnt[l * 4 + k]), w)); q += w; } } }
        if (q > 1e-4f) { base[0] = c.x / q; base[1] = c.y / q; base[2] = c.z / q; }
    } else if (full) {
        float uv[6], c[4]; memcpy(base, m->base, sizeof base); metal = m->metal; rough = m->rough;
        if (m->sb.tex >= 0 && p->uv[m->sb.uv]) { vw_uv3(g, p, t, m->sb.uv, bs, uv); vw_tex(s, &m->sb, uv, 1, c); for (int k = 0; k < 4; k++) base[k] *= c[k]; }
        if (p->col) for (int k = 0; k < 4; k++) base[k] *= b[0] * p->col[l0 * 4 + k] + b[1] * p->col[l1 * 4 + k] + b[2] * p->col[l2 * 4 + k];
        if (m->mode == VW_BLEND) *alpha = vw_clampf(base[3], 0, 1);
        if (m->unlit) return vw_v3(base[0], base[1], base[2]);
        if (m->smr.tex >= 0 && p->uv[m->smr.uv]) { vw_uv3(g, p, t, m->smr.uv, bs, uv); vw_tex(s, &m->smr, uv, 0, c); rough *= c[1]; metal *= c[2]; }
        if (m->so.tex >= 0 && p->uv[m->so.uv]) { vw_uv3(g, p, t, m->so.uv, bs, uv); vw_tex(s, &m->so, uv, 0, c); occ = 1 + m->occ * (c[0] - 1); }
        emis = vw_v3(m->emis[0], m->emis[1], m->emis[2]); if (m->se.tex >= 0 && p->uv[m->se.uv]) { vw_uv3(g, p, t, m->se.uv, bs, uv); vw_tex(s, &m->se, uv, 1, c); emis = vw3_had(emis, vw_v3(c[0], c[1], c[2])); }
        if (m->sn.tex >= 0 && p->uv[m->sn.uv]) {
            const float *U = p->uv[m->sn.uv], *T0 = g->tan + (size_t)t->v[0] * 4, *T1 = g->tan + (size_t)t->v[1] * 4, *T2 = g->tan + (size_t)t->v[2] * 4; VwV3 T, Bt; int ok = 1;
            vw_uv3(g, p, t, m->sn.uv, bs, uv); vw_tex(s, &m->sn, uv, 0, c);
            if (T0[3] != 0 && T1[3] != 0 && T2[3] != 0) { T = vw_v3(T0[0] * b[0] + T1[0] * b[1] + T2[0] * b[2], T0[1] * b[0] + T1[1] * b[1] + T2[1] * b[2], T0[2] * b[0] + T1[2] * b[1] + T2[2] * b[2]); T = vw3_norm(vw3_sub(T, vw3_mul(n, vw3_dot(n, T)))); Bt = vw3_mul(vw3_cross(n, T), T0[3]); }
            else {      /* sem tangentes no arquivo: T segue o u da face; o verde do glTF aponta para cima na imagem, ou seja, para -v */
                const float u1 = U[l1 * 2] - U[l0 * 2], v1 = U[l1 * 2 + 1] - U[l0 * 2 + 1], u2 = U[l2 * 2] - U[l0 * 2], v2 = U[l2 * 2 + 1] - U[l0 * 2 + 1], d = u1 * v2 - u2 * v1; const VwV3 e1 = vw3_sub(B, A), e2 = vw3_sub(C, A);
                ok = fabsf(d) > 1e-14f; T = vw3_mul(vw3_sub(vw3_mul(e1, v2), vw3_mul(e2, v1)), d < 0 ? -1.f : 1.f); T = vw3_norm(vw3_sub(T, vw3_mul(n, vw3_dot(n, T)))); Bt = vw3_mul(vw3_cross(n, T), d < 0 ? 1.f : -1.f);
            }
            if (ok && vw3_len(T) > 0.5f) n = vw3_norm(vw3_add(vw3_add(vw3_mul(T, (2 * c[0] - 1) * m->nscale), vw3_mul(Bt, (2 * c[1] - 1) * m->nscale)), vw3_mul(n, 2 * c[2] - 1)));
        }
    }
    if (back) n = vw3_mul(n, -1);
    if (S->mode == VW_NORMALS) return vw_v3(g_vw_lin[(int)(127.5f + 127.4f * vw_clampf(n.x, -1, 1))], g_vw_lin[(int)(127.5f + 127.4f * vw_clampf(n.y, -1, 1))], g_vw_lin[(int)(127.5f + 127.4f * vw_clampf(n.z, -1, 1))]);
    rough = vw_clampf(rough, 0.045f, 1); metal = vw_clampf(metal, 0, 1);
    const VwV3 alb = vw_v3(base[0], base[1], base[2]), dif = vw3_mul(alb, 1 - metal), f0 = vw3_add(vw_v3(0.04f * (1 - metal), 0.04f * (1 - metal), 0.04f * (1 - metal)), vw3_mul(alb, metal)); const float a = rough * rough;
    if (S->room) return vw_room_shade(S->room, px, py, P, n, back ? vw3_mul(gn, -1) : gn, v, dif, f0, rough, occ, emis);
    VwV3 c = vw3_mul(vw_brdf(n, v, S->key, dif, f0, a), 2.6f * vw_shadow(S, P, back ? vw3_mul(gn, -1) : gn));
    c = vw3_add(c, vw3_mul(vw_brdf(n, v, S->rim, dif, f0, a), 0.8f));
    const float nv = vw_clampf(vw3_dot(n, v), 0, 1); const VwV3 r = vw3_sub(vw3_mul(n, 2 * vw3_dot(n, v)), v);      /* reflexo do ambiente: ajuste analitico do termo de Fresnel e geometria */
    const float q0 = 1 - rough, q1 = -0.0275f * rough + 0.0425f, q2 = -0.572f * rough + 1.04f, q3 = 0.022f * rough - 0.04f, e4 = exp2f(-9.28f * nv), a004 = (q0 * q0 < e4 ? q0 * q0 : e4) * q0 + q1, sa = -1.04f * a004 + q2, sb = 1.04f * a004 + q3;
    c = vw3_add(c, vw3_mul(vw3_add(vw3_mul(vw3_had(dif, vw_env(n, 1)), 0.62f), vw3_mul(vw3_had(vw3_add(vw3_mul(f0, sa), vw_v3(sb, sb, sb)), vw_env(r, rough)), 0.9f)), occ));
    c = vw_tone(vw3_add(c, emis));
    if (S->mode == VW_WIRE) {
        float e = 1e9f; for (int k = 0; k < 3; k++) { const float dx = bs[1][k] - bs[0][k], dy = bs[2][k] - bs[0][k], l = sqrtf(dx * dx + dy * dy); if (l > 1e-12f && b[k] / l < e) e = b[k] / l; }
        const float k = vw_clampf(1.1f - e / (float)S->ss * 1.2f, 0, 1); c = vw3_add(vw3_mul(c, 1 - k), vw_v3(0.01f * k, 0.03f * k, 0.12f * k));
    }
    return c;
}
static VwV3 vw_back(const VwShot *S, float px, float py, float tmax, VwV3 front, int hashit) {      /* fundo, chao com quadriculado e sombra */
    VwV3 o, d; vw_ray(&S->cam, px, py, &o, &d); if (S->room) return hashit ? front : vw_sky(vw3_norm(d)); const float f = py / (float)S->cam.h; VwV3 c = hashit ? front : vw_v3(0.40f - 0.14f * f, 0.42f - 0.14f * f, 0.46f - 0.15f * f);
    if (!S->showground) return c;
    if (S->cam.ortho && fabsf(d.y) < 1e-3f) {      /* de frente: o chao e uma linha */
        const float u = (o.y - S->ground) / (2 * S->cam.ty / (float)S->cam.h) / (float)S->ss;
        if (!hashit && u < 0.75f) c = vw3_mul(c, u > -0.75f ? 0.35f : 0.8f);
        return c;
    }
    if (d.y > -1e-4f) return c;
    const float t = (S->ground - o.y) / d.y; if (t <= 0 || (hashit && t > tmax)) return c;
    const VwV3 P = vw3_add(o, vw3_mul(d, t)); const VwV3 mid = vw3_mul(vw3_add(S->g->lo, S->g->hi), 0.5f), ext = vw3_sub(S->g->hi, S->g->lo); const float R = 1.6f * vw3_len(ext), rr = sqrtf((P.x - mid.x) * (P.x - mid.x) + (P.z - mid.z) * (P.z - mid.z)), fade = vw_clampf(1.6f - 1.6f * rr / R, 0, 1);
    VwV3 o2, d2; vw_ray(&S->cam, px, py + 1, &o2, &d2); const float t2 = d2.y < -1e-5f ? (S->ground - o2.y) / d2.y : t; const VwV3 Q = vw3_add(o2, vw3_mul(d2, t2)); vw_ray(&S->cam, px + 1, py, &o2, &d2); const float t3 = d2.y < -1e-5f ? (S->ground - o2.y) / d2.y : t; const VwV3 Q3 = vw3_add(o2, vw3_mul(d2, t3));
    const float wx = (fabsf(Q.x - P.x) + fabsf(Q3.x - P.x)) * (float)S->ss, wz = (fabsf(Q.z - P.z) + fabsf(Q3.z - P.z)) * (float)S->ss, gx = fabsf(P.x / S->grid - floorf(P.x / S->grid + 0.5f)) * S->grid, gz = fabsf(P.z / S->grid - floorf(P.z / S->grid + 0.5f)) * S->grid;
    const float lx = vw_clampf(1.2f - gx / (wx * 0.6f + 1e-9f), 0, 1) * vw_clampf(1.5f - 4 * wx / S->grid, 0, 1), lz = vw_clampf(1.2f - gz / (wz * 0.6f + 1e-9f), 0, 1) * vw_clampf(1.5f - 4 * wz / S->grid, 0, 1);
    const float k = (0.42f + 0.58f * vw_shadow(S, P, vw_v3(0, 1, 0))) * (1 - 0.45f * (lx > lz ? lx : lz)); const VwV3 gc = vw3_mul(vw_v3(0.42f, 0.42f, 0.43f), k); const float op = fade * (hashit ? 0.7f : 1);      /* o que afunda no chao aparece por baixo, esmaecido */
    return vw3_add(vw3_mul(c, 1 - op), vw3_mul(gc, op));
}
static void vw_shade_rows(void *cx, int y0, int y1) {
    VwShot *S = cx; const int W = S->cam.w; long hit = 0;
    for (int y = y0; y < y1; y++) for (int x = 0; x < W; x++) {
        const size_t i = (size_t)y * W + x; const int id = S->ras.id[i]; const float px = (float)x + 0.5f, py = (float)y + 0.5f; VwV3 c = vw_v3(0, 0, 0); float a, t = 1e18f;
        if (id >= 0) { c = vw_shade(S, id, px, py, &a, &t); hit++; }
        c = vw_back(S, px, py, t, c, id >= 0); S->img[i * 3] = c.x; S->img[i * 3 + 1] = c.y; S->img[i * 3 + 2] = c.z;
    }
    __sync_fetch_and_add(&S->hit, hit);
}
typedef struct { VwShot *S; int id; long hit; } VwBl;
static void vw_blpix(void *cx, int x, int y, float z) {
    VwBl *k = cx; VwShot *S = k->S; const size_t i = (size_t)y * S->cam.w + (size_t)x; if (z > S->ras.z[i] || z < -1) return;
    float a, t; if (S->cam.cut != 0) { float bs[3][3]; VwV3 d; const VwTri *q = &S->g->tri[k->id]; const VwV3 *P = S->g->p; if (!vw_bary3(S->g, &S->cam, q, (float)x + 0.5f, (float)y + 0.5f, bs, &t, &d) || bs[0][0] * P[q->v[0]].y + bs[0][1] * P[q->v[1]].y + bs[0][2] * P[q->v[2]].y > S->cam.cut) return; } const VwV3 c = vw_shade(S, k->id, (float)x + 0.5f, (float)y + 0.5f, &a, &t); float *o = S->img + i * 3; if (a > 0.05f && S->ras.id[i] < 0) { S->ras.id[i] = k->id; k->hit++; }      /* vidro tambem e modelo: conta uma vez por ponto */
    if (S->room) { const VwMat *m = &S->s->mat[S->s->prim[S->g->inst[S->g->tri[k->id].inst].prim].mat]; const float q = 0.12f * a; o[0] = o[0] * (1 - q * (1 - m->base[0])) + 0.05f * c.x; o[1] = o[1] * (1 - q * (1 - m->base[1])) + 0.05f * c.y; o[2] = o[2] * (1 - q * (1 - m->base[2])) + 0.05f * c.z; return; }      /* vidro fino: quase tudo passa */
    o[0] += (c.x - o[0]) * a; o[1] += (c.y - o[1]) * a; o[2] += (c.z - o[2]) * a;
}
static void vw_blend_rows(void *cx, int b0, int b1) {
    VwShot *S = cx; VwBl k = { S, 0, 0 };
    for (int b = b0; b < b1; b++) for (int i = 0; i < S->nblend; i++) {
        const int y0 = b * VW_BAND, y1 = y0 + VW_BAND < S->cam.h ? y0 + VW_BAND : S->cam.h; k.id = S->blend[i]; const VwTri *t = &S->g->tri[k.id];
        vw_tri_scan(&S->ras, t, y0, y1, vw_blpix, &k, S->ras.cull && !S->s->mat[S->s->prim[S->g->inst[t->inst].prim].mat].dbl);
    }
    __atomic_fetch_add(&S->hit, k.hit, __ATOMIC_RELAXED);
}
typedef struct { float d; int id; } VwOrd;
static int vw_ord_cmp(const void *a, const void *b) { const VwOrd *x = a, *y = b; return x->d != y->d ? (x->d > y->d ? -1 : 1) : x->id - y->id; }

/* uma vista: imagem de w x h em RGB de 8 bits. cam vem com olho, direcao, tamanho do quadro e profundidades */
static void vw_shot(const VwScene *s, const VwGeo *g, VwCam cam, int mode, int w, int h, float zn, float zf, float ground, int showground, uint8_t *rgb, long *hit, long *inside, int lamp) {
    const int ss = 2; VwShot S; memset(&S, 0, sizeof S); vw_tab(); S.noshadow = lamp;      /* lamp: camera dentro do modelo, luz sem sombra */
    S.s = s; S.g = g; S.mode = mode; S.ss = ss; S.w = w; S.h = h; S.cam = cam; S.cam.w = w * ss; S.cam.h = h * ss; vw_cam_done(&S.cam, zn, zf);
    const size_t np = (size_t)S.cam.w * S.cam.h; const VwV3 ext = vw3_sub(g->hi, g->lo), mid = vw3_mul(vw3_add(g->lo, g->hi), 0.5f); const float R = 0.5f * vw3_len(ext) + 1e-6f;
    S.ground = ground; S.showground = showground; S.grid = powf(10, floorf(log10f(2 * R / 1.5f)));
    VwV3 up = S.cam.sy; if (fabsf(S.cam.fw.y) > 0.9f) up = vw_v3(0, 1, 0);      /* de cima, a luz continua vindo do alto */
    S.key = vw3_norm(vw3_add(vw3_add(vw3_mul(S.cam.fw, -0.75f), vw3_mul(S.cam.sx, -0.55f)), vw3_mul(up, 0.9f))); if (S.cam.fw.y < 0.5f && S.key.y < 0.25f) { S.key.y = 0.25f; S.key = vw3_norm(S.key); }
    S.rim = vw3_norm(vw3_add(vw3_add(vw3_mul(S.cam.fw, 0.8f), vw3_mul(S.cam.sx, 0.7f)), vw3_mul(up, 0.5f)));
    if (lamp) { S.key = vw3_norm(vw3_add(vw3_add(vw3_mul(S.cam.fw, -0.5f), vw3_mul(S.cam.sx, -0.35f)), vw_v3(0, 0.75f, 0))); }
    VwCam *L = &S.lit; L->ortho = 1; L->w = L->h = 1536; L->tx = L->ty = R * 1.02f; L->fw = vw3_mul(S.key, -1); L->eye = vw3_add(mid, vw3_mul(S.key, 2 * R)); L->cut = S.cam.cut; vw_cam_done(L, R * 0.9f, R * 3.1f); S.bias = 3 * 2 * R / (float)L->w;
    S.sh = (VwRas){ s, g, &S.lit, 0, 2, xalloc((size_t)L->w * L->h, 4), NULL, xalloc((size_t)g->nv, 16) }; vw_raster(&S.sh);
    S.ras = (VwRas){ s, g, &S.cam, mode != VW_FACES, mode == VW_SHADED, xalloc(np, 4), xalloc(np, 4), xalloc((size_t)g->nv, 16) }; S.img = xalloc(np * 3, sizeof(float));
    if (inside) {      /* superficie virada para dentro: sem o corte das costas, o triangulo da frente e a face de tras de um material de um lado so */
        S.ras.cull = 0; vw_raster(&S.ras);
        for (size_t i = 0; i < np; i++) if (S.ras.id[i] >= 0) {
            const VwTri *t = &g->tri[S.ras.id[i]]; if (s->mat[s->prim[g->inst[t->inst].prim].mat].dbl) continue;
            VwV3 o, d; vw_ray(&S.cam, (float)(i % (size_t)S.cam.w) + 0.5f, (float)(i / (size_t)S.cam.w) + 0.5f, &o, &d); const VwV3 A = g->p[t->v[0]];
            if (vw3_dot(vw3_cross(vw3_sub(g->p[t->v[1]], A), vw3_sub(g->p[t->v[2]], A)), d) > 0) ++*inside;
        }
        S.ras.cull = mode != VW_FACES;
    }
    vw_raster(&S.ras);
    if (lamp && s->nlum && mode == VW_SHADED && cam.cut == 0) S.room = vw_room_make(s, (VwGeo *)g, &S.cam, S.ras.id, (w + 1) / 2, (h + 1) / 2, ss * 2);      /* luz indireta: um ponto a cada quatro da imagem */
    pool_for(vw_shade_rows, &S, S.cam.h, 8);
    if (mode == VW_SHADED) {
        VwOrd *o = NULL; int n = 0;
        for (int k = 0; k < g->nt; k++) if (s->mat[s->prim[g->inst[g->tri[k].inst].prim].mat].mode == VW_BLEND) n++;
        if (n) {
            o = xalloc((size_t)n, sizeof *o); S.blend = xalloc((size_t)n, sizeof(int)); n = 0;
            for (int k = 0; k < g->nt; k++) { const VwTri *t = &g->tri[k]; if (s->mat[s->prim[g->inst[t->inst].prim].mat].mode != VW_BLEND) continue; const VwV3 c = vw3_add(vw3_add(g->p[t->v[0]], g->p[t->v[1]]), g->p[t->v[2]]); o[n].d = vw3_dot(c, S.cam.fw); o[n++].id = k; }
            qsort(o, (size_t)n, sizeof *o, vw_ord_cmp); for (int k = 0; k < n; k++) S.blend[k] = o[k].id;
            S.nblend = n; pool_for(vw_blend_rows, &S, (S.cam.h + VW_BAND - 1) / VW_BAND, 1); free(o); free(S.blend);
        }
    }
    if (S.room) {      /* a camera se ajusta em parte a cor das lampadas, como a de um celular */
        VwV3 q = vw_v3(1e-6f, 1e-6f, 1e-6f), wb; for (int i = 0; i < S.room->nl; i++) q = vw3_add(q, S.room->l[i].c); wb = vw_v3(1, powf(q.x / q.y, 0.65f), powf(q.x / q.z, 0.65f)); wb = vw3_mul(wb, 3 / (wb.x + wb.y + wb.z));
        const float e = vw_expose(S.img, S.ras.id, np); for (size_t i = 0; i < np; i++) { const VwV3 c = vw_tone(vw_v3(S.img[i * 3] * e * wb.x, S.img[i * 3 + 1] * e * wb.y, S.img[i * 3 + 2] * e * wb.z)); S.img[i * 3] = c.x; S.img[i * 3 + 1] = c.y; S.img[i * 3 + 2] = c.z; } vw_room_free(S.room); }
    static const float D[4] = { -0.375f, 0.125f, 0.375f, -0.125f };      /* pontilhado fixo de um nivel: sem faixas no fundo */
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
        float v = 0; for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) v += vw_clampf(S.img[((size_t)(y * ss + j) * S.cam.w + (size_t)(x * ss + i)) * 3 + c], 0, 1);
        v /= (float)(ss * ss); v = v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1 / 2.4f) - 0.055f; rgb[((size_t)y * w + x) * 3 + c] = (uint8_t)vw_clampf(v * 255 + 0.5f + 0.5f * D[(y & 1) * 2 + (x & 1)], 0, 255);
    }
    if (hit) *hit += S.hit;
    free(S.sh.z); free(S.sh.cv); free(S.ras.z); free(S.ras.id); free(S.ras.cv); free(S.img);
}
