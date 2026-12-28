/* ---------- studio/gpu/sim.c: movimento das guias, por posicoes (docs/studio/hair.md); igual a shaders/sim.comp ----------
 * Muller et al. 2007 (PBD) e 2012 (fio que nao estica: cada ponto segue o de cima, com a velocidade corrigida). O penteado em repouso ja
 * inclui o peso, entao so entram o vento, a inercia, a volta ao repouso e a batida no corpo. Dois pontos na raiz nao se mexem. */
typedef struct { float wind[3], t0, dt, back; int32_t ng, steps, first; } SgSim;      /* back: forca da volta ao penteado */
static VwV3 sg_gust(const SgSim *s, VwV3 p, float t) {      /* vento com rajadas que passam pela cabeca */
    const float a = p.x * 9 + p.z * 7 - t * 5.1f, b = p.y * 11 - p.x * 6 - t * 8.3f, g = .72f + .30f * sinf(a) + .22f * sinf(b + 1.7f * sinf(a * .5f)), l = sqrtf(s->wind[0] * s->wind[0] + s->wind[1] * s->wind[1] + s->wind[2] * s->wind[2]); return vw_v3(s->wind[0] * g + l * .13f * sinf(b * 1.3f), s->wind[1] * g + l * .10f * sinf(a * 1.7f + 2), s->wind[2] * g + l * .13f * sinf(a * 1.1f + b));
}
static VwV3 sg_turn(VwV3 v, VwV3 a, VwV3 b) {      /* gira v pela menor rotacao que leva a em b (unitarios) */
    const VwV3 c = vw3_cross(a, b); const float d = vw3_dot(a, b); if (d < -.99f) return v; return vw3_add(vw3_add(vw3_mul(v, d), vw3_cross(c, v)), vw3_mul(c, vw3_dot(c, v) / (1 + d)));
}
static void sg_sim_guide(const SgSim *s, const SgSdf *sdf, const float (*rest)[4], VwV3 *x, VwV3 *v) {
    VwV3 r[SG_GP], p[SG_GP], corr[SG_GP]; for (int i = 0; i < SG_GP; i++) r[i] = vw_v3(rest[i][0], rest[i][1], rest[i][2]);
    for (int q = 0; q < s->steps; q++) {
        const float t = s->t0 + (float)q * s->dt; p[0] = r[0]; p[1] = r[1]; corr[0] = corr[1] = vw_v3(0, 0, 0);
        for (int i = 2; i < SG_GP; i++) {
            const VwV3 w = sg_gust(s, x[i], t), T = vw3_norm(vw3_sub(x[i], x[i - 1])), rel = vw3_sub(w, v[i]), drag = vw3_sub(rel, vw3_mul(T, .8f * vw3_dot(rel, T)));      /* o ar empurra de lado, quase nada ao longo do fio */
            VwV3 y = vw3_add(x[i], vw3_mul(vw3_add(v[i], vw3_mul(drag, 3.2f * s->dt)), s->dt)); const VwV3 rv = vw3_sub(r[i], r[i - 1]), dir = sg_turn(rv, vw3_norm(vw3_sub(r[i - 1], r[i - 2])), vw3_norm(vw3_sub(p[i - 1], p[i - 2]))); const float u = (float)i / (SG_GP - 1), k = s->back * (1 - .85f * u);
            y = sg_mix(y, vw3_add(p[i - 1], dir), .10f * k); y = sg_mix(y, r[i], .012f * k);      /* curvatura local e penteado inteiro */
            const float L = vw3_len(rv); const VwV3 z = vw3_add(p[i - 1], vw3_mul(vw3_norm(vw3_sub(y, p[i - 1])), L)); corr[i] = vw3_sub(z, y); p[i] = sg_push(sdf, z, .003f);
        }
        for (int i = 2; i < SG_GP; i++) { VwV3 n = vw3_mul(vw3_sub(p[i], x[i]), 1 / s->dt); if (i + 1 < SG_GP) n = vw3_sub(n, vw3_mul(corr[i + 1], .85f / s->dt)); n = vw3_mul(n, .985f); const float l = vw3_len(n); v[i] = l > 6 ? vw3_mul(n, 6 / l) : n; x[i] = p[i]; } x[0] = r[0]; x[1] = r[1];
    }
}
typedef struct { const SgSim *s; const SgSdf *sdf; const float (*rest)[4]; float (*gp)[4]; } SgSimJob;
static void sg_sim_job(void *c, int g) { const SgSimJob *j = c; VwV3 x[SG_GP], v[SG_GP]; const float (*r)[4] = j->rest + (size_t)g * SG_GP; for (int i = 0; i < SG_GP; i++) { x[i] = vw_v3(r[i][0], r[i][1], r[i][2]); v[i] = vw_v3(0, 0, 0); } sg_sim_guide(j->s, j->sdf, r, x, v); for (int i = 0; i < SG_GP; i++) { float *o = j->gp[(size_t)g * SG_GP + (size_t)i]; o[0] = x[i].x; o[1] = x[i].y; o[2] = x[i].z; } }
static float (*sg_sim_cpu(SgGroom *g, const SgSim *s, const SgSdf *sdf))[4] {      /* devolve o repouso; g fica na pose movida */
    float (*rest)[4] = xalloc((size_t)g->ng * SG_GP, sizeof *rest); memcpy(rest, g->gp, (size_t)g->ng * SG_GP * sizeof *rest); SgSimJob j = {s, sdf, (const float (*)[4])rest, g->gp}; sg_par(g->ng, sg_sim_job, &j); return rest;
}
