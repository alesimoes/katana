/* ---------- studio/gpu/surf.c: luz nas superficies da referencia, por classe de material ----------
 * Pele: difusa que sangra no vermelho, dois brilhos, labio e borda da palpebra umidos. Olho: cornea saltada sobre a iris funda (a vista
 * entorta na cornea), esclera, reflexo da caixa de luz, sombra das palpebras. O resto: GGX. Sombra dos solidos por mapa, penumbra pela distancia. */
static VwV3 sg_lerp3(const VwV3 *a, const uint32_t *x, const float *b) { return vw3_add(vw3_mul(a[x[0]], 1 - b[0] - b[1]), vw3_add(vw3_mul(a[x[1]], b[0]), vw3_mul(a[x[2]], b[1]))); }
#define SG_SUN_N 2048
typedef struct { int n; float *z; } SgSun;
static void sg_sun_make(SgSun *s, const SgLight *L, const SgSurf *m, int n) {
    s->n = n; s->z = xalloc((size_t)n * n, sizeof(float)); for (long i = 0; i < (long)n * n; i++) s->z[i] = 1e9f;
    for (int t = 0; t < m->nt; t++) {
        const uint32_t *x = m->ix + t * 3L; float p[3][3]; for (int k = 0; k < 3; k++) sg_light_uv(L, n, m->p[x[k]], p[k]); const float A = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]); if (fabsf(A) < 1e-9f) continue;
        int x0 = (int)floorf(fminf(p[0][0], fminf(p[1][0], p[2][0]))), x1 = (int)fmaxf(p[0][0], fmaxf(p[1][0], p[2][0])) + 1, y0 = (int)floorf(fminf(p[0][1], fminf(p[1][1], p[2][1]))), y1 = (int)fmaxf(p[0][1], fmaxf(p[1][1], p[2][1])) + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= n) x1 = n - 1; if (y1 >= n) y1 = n - 1;
        for (int Y = y0; Y <= y1; Y++) for (int X = x0; X <= x1; X++) { const float px = (float)X + .5f, py = (float)Y + .5f, b2 = ((p[1][0] - p[0][0]) * (py - p[0][1]) - (p[1][1] - p[0][1]) * (px - p[0][0])) / A, b1 = ((px - p[0][0]) * (p[2][1] - p[0][1]) - (py - p[0][1]) * (p[2][0] - p[0][0])) / A; if (b1 < 0 || b2 < 0 || b1 + b2 > 1) continue; const float z = p[0][2] + (p[1][2] - p[0][2]) * b1 + (p[2][2] - p[0][2]) * b2; float *d = &s->z[(size_t)Y * n + X]; if (z < *d) *d = z; }
    }
}
static float sg_sun_tap(const SgSun *s, float x, float y) { const int X = (int)floorf(x), Y = (int)floorf(y); return X < 0 || Y < 0 || X >= s->n || Y >= s->n ? 1e9f : s->z[(size_t)Y * s->n + X]; }
/* fio: quanto do corpo tapa, na mesma medida do cabelo (n fios) */
static float sg_sun_fiber(const SgLight *L, const SgSun *s, VwV3 p) {
    if (!s->z) return 0; float q[3], v = 0; sg_light_uv(L, s->n, p, q); static const float K[5][2] = {{0, 0}, {-3, -1}, {1, -3}, {3, 1}, {-1, 3}}; for (int i = 0; i < 5; i++) v += sg_sun_tap(s, q[0] + K[i][0], q[1] + K[i][1]) < q[2] - .005f; return v * 1.6f;
}
#define SG_SUN_TAPS 20
static float sg_sun_soft(const SgLight *L, const SgSun *s, VwV3 p, VwV3 n, float jit) {      /* quanto da luz passa pelos solidos; penumbra de caixa de luz */
    if (!s->z) return 1; float q[3], zb = 0, nb = 0, v = 0; sg_light_uv(L, s->n, vw3_add(p, vw3_mul(n, .0012f)), q); const float tx = 2 * L->ext / (float)s->n, bias = .0006f;
    for (int i = 0; i < SG_SUN_TAPS; i++) { const float r = sqrtf(((float)i + .5f) / SG_SUN_TAPS) * .010f / tx, a = 2.399963f * (float)i + 2 * SG_PI * jit, z = sg_sun_tap(s, q[0] + r * cosf(a), q[1] + r * sinf(a)); if (z < q[2] - bias) { zb += q[2] - z; nb++; } }
    if (nb < 1) return 1; const float R = vw_clampf(zb / nb * .22f, .0006f, .016f) / tx;
    for (int i = 0; i < SG_SUN_TAPS; i++) { const float r = sqrtf(((float)i + .5f) / SG_SUN_TAPS) * R, a = 2.399963f * (float)i + 2 * SG_PI * jit; v += sg_sun_tap(s, q[0] + r * cosf(a), q[1] + r * sinf(a)) >= q[2] - bias - r * tx * .5f; } return v / SG_SUN_TAPS;
}
/* brilho GGX alargado pelo tamanho da lampada, com a energia mantida */
static float sg_ggx(VwV3 n, VwV3 v, VwV3 l, float rough, float f0) {
    const VwV3 h = vw3_norm(vw3_add(l, v)); const float a = fmaxf(rough * rough, .002f), b = vw_clampf(a + .07f, 0, 1), nh = fmaxf(0, vw3_dot(n, h)), hl = fmaxf(.05f, vw3_dot(h, l)), nl = fmaxf(0, vw3_dot(n, l)), nv = fmaxf(.02f, fabsf(vw3_dot(n, v))), d = nh * nh * (b * b - 1) + 1;
    const float D = a * a / (SG_PI * d * d) * (a * a > 0 ? (b * b) / (a * a) * (a / b) * (a / b) : 1), k = a * .5f, G = 1 / (4 * (nl * (1 - k) + k) * (nv * (1 - k) + k)); return D * G * (f0 + (1 - f0) * powf(1 - hl, 5)) * nl;
}
/* a caixa de luz vista no espelho */
static float sg_box(const SgLight *L, VwV3 r, float soft) {
    if (vw3_dot(r, vw_v3(L->dir[0], L->dir[1], L->dir[2])) <= 0) return 0; const float x = fabsf(vw3_dot(r, vw_v3(L->r[0], L->r[1], L->r[2]))), y = fabsf(vw3_dot(r, vw_v3(L->u[0], L->u[1], L->u[2])));
    return sg_smooth(.17f + soft, .17f - soft, x) * sg_smooth(.24f + soft, .24f - soft, y) / (4 * .17f * .24f);
}
static VwV3 sg_col(const SgLight *L) { return vw_v3(L->col[0], L->col[1], L->col[2]); }
static void sg_uv_at(const VwPrim *p, const VwSlot *l, const uint32_t v[3], const float *b, float *uv) { const float *U = p->uv[l->uv]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = U[v[0] * 2 + k] * (1 - b[0] - b[1]) + U[v[1] * 2 + k] * b[0] + U[v[2] * 2 + k] * b[1]; }
typedef struct { const SgFrame *f; const SgVol *vol; const SgDom *dom; const SgSun *sun; const SgChar *c; } SgSurfCtx;
/* luz que chega a pele por entre n fios: a que passa direto mais a que os fios espalham para a frente, na cor deles (Zinke et al. 2008) */
static VwV3 sg_through(const SgFrame *f, float n) { const float d = expf(-n); return vw3_add(vw_v3(d, d, d), vw3_mul(sg_pow3(sg_tabat(f->tab, .3f), n), .7f * (1 - d))); }
static VwV3 sg_surf_shade(const SgSurfCtx *S, int t, const float *b, VwV3 p, VwV3 V, float jit) {
    const SgFrame *f = S->f; const SgChar *c = S->c; const uint32_t *x = c->all.ix + t * 3L; const VwV3 P0 = c->all.p[x[0]], e1 = vw3_sub(c->all.p[x[1]], P0), e2 = vw3_sub(c->all.p[x[2]], P0); const float w0 = 1 - b[0] - b[1];
    VwV3 n = vw3_norm(sg_lerp3(c->all.n, x, b)), alb = vw_v3(.42f, .30f, .24f), o = vw_v3(0, 0, 0); if (vw3_dot(n, V) < 0) n = vw3_mul(n, -1); const VwV3 ng = n; float rough = .5f, metal = 0, occ = 1; int cls = SG_C_SKIN; const float ao = c->fx[x[0]][0] * w0 + c->fx[x[1]][0] * b[0] + c->fx[x[2]][0] * b[1]; float wet = c->fx[x[0]][1] * w0 + c->fx[x[1]][1] * b[0] + c->fx[x[2]][1] * b[1];
    const SgEye *E = NULL; VwV3 en = n, ro = vw_v3(0, 0, 0); float ck = 0;
    if (c->on) {
        const VwTri *tr = &c->g.tri[c->tri[t]]; const VwInst *in = &c->g.inst[tr->inst]; const VwPrim *pr = &c->s.prim[in->prim]; const VwMat *m = &c->s.mat[pr->mat]; const uint32_t v[3] = {tr->v[0] - in->v0, tr->v[1] - in->v0, tr->v[2] - in->v0}; float uv[6], q[4]; cls = c->cls[tr->inst]; alb = vw_v3(m->base[0], m->base[1], m->base[2]); rough = m->rough; metal = m->metal;
        const float *U = pr->uv[0]; float u1 = 0, v1 = 0, u2 = 0, v2 = 0, D = 0; if (U) { u1 = U[v[1] * 2] - U[v[0] * 2]; v1 = U[v[1] * 2 + 1] - U[v[0] * 2 + 1]; u2 = U[v[2] * 2] - U[v[0] * 2]; v2 = U[v[2] * 2 + 1] - U[v[0] * 2 + 1]; D = u1 * v2 - u2 * v1; }
        float du = 0, dv = 0;
        if (cls == SG_C_EYE && c->eye[p.x > c->head.c.x].r > 0) {      /* iris no fundo: a vista entorta na cornea e bate num plano atras dela */
            E = &c->eye[p.x > c->head.c.x]; const VwV3 d = vw3_norm(vw3_sub(p, E->c)); const float ca = vw3_dot(d, E->ax), th = acosf(vw_clampf(ca, -1, 1)); const VwV3 l = vw3_sub(d, vw3_mul(E->ax, ca)); ck = sg_smooth(E->iris + .05f, E->iris - .07f, th); en = vw3_norm(vw3_add(d, vw3_mul(l, 1.25f * ck)));
            const float nv = vw3_dot(en, V), g = 1 / 1.336f, k = 1 - g * g * (1 - nv * nv);
            if (ck > 0 && nv > 0 && k > 0) {
                const VwV3 T = vw3_sub(vw3_mul(en, g * nv - sqrtf(k)), vw3_mul(V, g)); const float dz = E->r * cosf(E->iris) * .97f - vw3_dot(vw3_sub(p, E->c), E->ax), ta = vw3_dot(T, E->ax), s = ta < -.05f ? fmaxf(0, dz / ta) : 0; VwV3 q3 = vw3_sub(vw3_add(p, vw3_mul(T, s)), E->c); q3 = vw3_sub(q3, vw3_mul(E->ax, vw3_dot(q3, E->ax)));
                float r = vw3_len(q3); const float mx = E->r * sinf(E->iris); if (r > mx) { q3 = vw3_mul(q3, mx / r); r = mx; } ro = vw3_mul(q3, 1 / mx); const VwV3 to = vw3_add(q3, vw3_mul(E->ax, sqrtf(E->r * E->r - r * r))), dp = vw3_mul(vw3_sub(vw3_add(E->c, to), p), ck);
                const float a11 = vw3_dot(e1, e1), a12 = vw3_dot(e1, e2), a22 = vw3_dot(e2, e2), r1 = vw3_dot(dp, e1), r2 = vw3_dot(dp, e2), dt = a11 * a22 - a12 * a12; if (dt > 1e-20f) { const float A = (r1 * a22 - r2 * a12) / dt, B = (r2 * a11 - r1 * a12) / dt; du = A * u1 + B * u2; dv = A * v1 + B * v2; }
            }
        }
        if (m->sb.tex >= 0 && pr->uv[m->sb.uv]) { sg_uv_at(pr, &m->sb, v, b, uv); for (int k = 0; k < 6; k += 2) { uv[k] += du; uv[k + 1] += dv; } vw_tex(&c->s, &m->sb, uv, 1, q); alb = vw3_had(alb, vw_v3(q[0], q[1], q[2])); }
        if (m->smr.tex >= 0 && pr->uv[m->smr.uv]) { sg_uv_at(pr, &m->smr, v, b, uv); vw_tex(&c->s, &m->smr, uv, 0, q); rough *= q[1]; metal *= q[2]; }
        if (m->so.tex >= 0 && pr->uv[m->so.uv]) { sg_uv_at(pr, &m->so, v, b, uv); vw_tex(&c->s, &m->so, uv, 0, q); occ = 1 + m->occ * (q[0] - 1); }
        if (m->sn.tex >= 0 && pr->uv[m->sn.uv] && !E && fabsf(D) > 1e-14f) {
            sg_uv_at(pr, &m->sn, v, b, uv); vw_tex(&c->s, &m->sn, uv, 0, q); const float sg = D < 0 ? -1.f : 1.f; VwV3 T = vw3_mul(vw3_sub(vw3_mul(e1, v2), vw3_mul(e2, v1)), sg); T = vw3_norm(vw3_sub(T, vw3_mul(n, vw3_dot(n, T)))); const VwV3 B = vw3_mul(vw3_cross(n, T), -sg);
            if (vw3_len(T) > .5f) n = vw3_norm(vw3_add(vw3_add(vw3_mul(T, (2 * q[0] - 1) * m->nscale), vw3_mul(B, (2 * q[1] - 1) * m->nscale)), vw3_mul(n, 2 * q[2] - 1)));
        }
    }
    rough = vw_clampf(rough, .08f, 1); const int skin = cls == SG_C_SKIN; float lip = 0, root = 0;
    if (skin) {
        const float r = root = (c->root[x[0]] * w0 + c->root[x[1]] * b[0] + c->root[x[2]] * b[1]); const VwV3 hc = vw3_had(c->skin, vw_v3(.74f, .68f, .64f)), l = vw_v3((p.x - c->head.c.x) / c->head.r.x, (p.y - c->head.c.y) / c->head.r.y, (p.z - c->head.c.z) / c->head.r.z);
        lip = c->on ? sg_smooth(.50f, .38f, alb.y / fmaxf(alb.x, 1e-3f)) * sg_smooth(.62f, .45f, fabsf(l.x)) * sg_smooth(-.95f, -.85f, l.y) * sg_smooth(-.38f, -.48f, l.y) * sg_smooth(.55f, .7f, l.z) : 0;
        alb = sg_mix(alb, hc, r);      /* a raiz dos fios escurece a pele */ alb = sg_mix(alb, vw3_had(alb, vw_v3(1.0f, .72f, .70f)), fmaxf(lip * .55f, wet * .3f)); rough = vw_clampf(rough, .32f, .9f);
    }
    float nn[6]; sg_vol_dir(S->vol, vw3_add(p, vw3_mul(ng, 2.2f * S->vol->h)), nn, 0); const float cav = occ * (E ? ao : 1);
    const VwV3 wn = E ? en : n; VwV3 amb = vw_v3(0, 0, 0); for (int d = 0; d < 6; d++) { const VwV3 a = vw_v3(SG_AX[d][0], SG_AX[d][1], SG_AX[d][2]); const float w = fmaxf(0, vw3_dot(n, a)); amb = vw3_add(amb, vw3_mul(vw3_had(sg_env(f, a), sg_through(f, 7 * (1 - expf(-nn[d] / 7)))), w * w)); }
    o = vw3_mul(vw3_had(alb, amb), (1 - metal) * cav);
    { const float nv = fmaxf(0, vw3_dot(wn, V)), F = (E ? .025f : .04f) + .96f * powf(1 - nv, 5) * (E ? 1 : (1 - rough * .8f) * (skin ? .3f : 1)); const VwV3 R = vw3_sub(vw3_mul(wn, 2 * vw3_dot(wn, V)), V); float open = 0; for (int d = 0; d < 6; d++) { const float w = fmaxf(0, vw3_dot(R, vw_v3(SG_AX[d][0], SG_AX[d][1], SG_AX[d][2]))); open += w * w * expf(-nn[d]); } o = vw3_add(o, vw3_mul(vw3_had(sg_env(f, R), sg_mix(vw_v3(F, F, F), alb, metal)), open * cav * (E || metal > .5f ? 1 : .55f))); }
    /* agua nao e lisa: o labio tem gomos, a lagrima treme */
    const VwV3 wv = vw_v3(sinf(p.x * 5200 + 3 * sinf(p.y * 2300)), sinf(p.y * 4100 + 2 * sinf(p.x * 3100)), 0), ln = vw3_norm(vw3_add(n, vw3_mul(wv, lip > wet ? .10f : .16f))); const float film = fmaxf(lip * .75f, wet);
    for (int l = 0; l < f->nlight; l++) {
        const SgLight *L = &f->light[l]; const VwV3 d = vw_v3(L->dir[0], L->dir[1], L->dir[2]); const float nl = vw3_dot(n, d); if (vw3_dot(ng, d) < -.35f) continue;
        const float hs = sg_dom_soft(f, L, &S->dom[l], p), sh = sg_sun_soft(L, &S->sun[l], p, ng, jit); const VwV3 hv = sg_through(f, -logf(fmaxf(hs, 1e-9f))); VwV3 k; const VwV3 C = sg_col(L); float sp = 0;
        if (skin || E) { static const float W[3] = {.30f, .12f, .06f}; float a[3]; for (int i = 0; i < 3; i++) { const float w = E ? W[i] * .8f : W[i], g = fmaxf(0, (nl + w) / ((1 + w) * (1 + w))), s = powf(sh * (i == 0 ? hv.x : i == 1 ? hv.y : hv.z), i == 0 ? .72f : i == 1 ? .95f : 1.05f); a[i] = g * s; } k = vw_v3(a[0], a[1], a[2]); }      /* a luz que entra na pele sai ao lado, mais vermelha */
        else { k = vw3_mul(hv, fmaxf(0, nl) * sh); }
        if (E) {
            const VwV3 la = vw3_sub(d, vw3_mul(E->ax, vw3_dot(d, E->ax))); const float ir = fmaxf(0, .35f + .65f * vw3_dot(d, E->ax)) * (1.5f + 1.7f * vw_clampf(-vw3_dot(la, ro), 0, 1)) * sh * hs;      /* a cornea junta a luz do lado oposto ao da lampada */
            k = vw3_add(vw3_mul(k, 1 - ck), vw_v3(ir * ck, ir * ck, ir * ck)); const VwV3 R = vw3_sub(vw3_mul(en, 2 * vw3_dot(en, V)), V); const float F = .025f + .975f * powf(1 - fmaxf(0, vw3_dot(en, V)), 5);
            sp = sg_box(L, R, .035f) * F * fminf(1, sh * 1.5f) * hs; { const VwV3 m = vw3_norm(vw3_add(d, V)); (void)m; }
            if (wet > 0) sp += wet * sg_ggx(vw3_norm(vw3_add(vw3_add(en, vw_v3(0, .75f, 0)), vw3_mul(wv, .1f))), V, d, .16f, .025f) * sh * hs * 1.6f;      /* linha d'agua: a lagrima sobe pela palpebra */
        } else if (skin) {
            sp = (.80f * sg_ggx(n, V, d, vw_clampf(rough * 1.15f, 0, 1), .028f) + .20f * sg_ggx(n, V, d, rough * .62f, .028f)) * (1 - .6f * film); if (film > 0) sp += film * sg_ggx(ln, V, d, lip > wet ? .24f : .15f, .03f); sp *= sh * hs * (.3f + .7f * occ) * sg_smooth(-.02f, .35f, vw3_dot(ng, d)) * (1 - .85f * root);      /* entre as raizes o couro cabeludo nao brilha */
        } else sp = sg_ggx(n, V, d, rough, .04f * (1 - metal)) * sh * hs;
        o = vw3_add(o, vw3_had(C, vw3_add(vw3_mul(vw3_had(alb, k), (1 - metal) * (E ? .35f + .65f * ao : 1) / SG_PI), vw_v3(sp, sp, sp)))); if (metal > 0) o = vw3_add(o, vw3_mul(vw3_had(C, alb), metal * sg_ggx(n, V, d, rough, 1) * sh * hs));
    }
    return o;
}
