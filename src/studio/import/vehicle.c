/* ---------- studio/import/vehicle.c: veiculo de uma peca so -> carroceria e rodas que giram ----------
 * A roda e procurada de lado: um circulo apoiado no chao cuja banda de rodagem aponta para fora (o para-lama aponta para dentro e nao conta).
 * O que esta no cilindro da roda e recortado; numa malha fundida o pedaco que falta atras do para-lama e fechado com um tambor escuro. */
#define SI_MAXW 10
typedef struct { SiV c; double r, x0, x1, cover; int obj, front, side, cut; char name[24]; } SiWheel;      /* side: +1 esquerda (+X), -1 direita, 0 moto; cut: foi recortada de uma malha fundida */
typedef struct { SiWheel w[SI_MAXW]; int n, bike; double L, W, H, mass; char cls[16]; } SiCar;
static const struct { const char *n; double len; int bike; } SI_CLS[] = {{"car", 4.2, 0}, {"hatch", 3.9, 0}, {"sedan", 4.6, 0}, {"suv", 4.7, 0}, {"pickup", 5.2, 0}, {"van", 4.9, 0}, {"truck", 6.5, 0}, {"bus", 10.5, 0}, {"moto", 2.05, 1}, {"bicycle", 1.75, 1}};
#define SI_NCLS ((int)(sizeof SI_CLS / sizeof *SI_CLS))
typedef struct { double z, r, cov, x0, x1; } SiHit;
/* cobertura do circulo (z, r) apoiado no chao pelos triangulos da banda, em 48 fatias; so os do lado `s` (0 = todos) */
static double si_tread(const SiModel *m, const int *cand, const SiV *nn, int nc, double z, double r, int s, double *x0, double *x1, char *used) {
    uint8_t bin[48] = {0}; double b0[48], b1[48]; const double tol = 0.035 * r; for (int i = 0; i < 48; i++) { b0[i] = 1e9; b1[i] = -1e9; } int n = 0;
    for (int i = 0; i < nc; i++) {
        const int t = cand[i]; double ang[3]; int ok = 1; SiV c = {0, 0, 0}; double lo = 1e9, hi = -1e9; for (int k = 0; k < 3; k++) { const float *p = m->V[m->T[t].v[k]].p; const double dz = p[2] - z, dy = p[1] - r; if (fabs(sqrt(dz * dz + dy * dy) - r) > tol) { ok = 0; break; } ang[k] = atan2(dy, dz); c = si_add(c, si_v(p[0], dy, dz)); lo = si_min(lo, p[0]); hi = si_max(hi, p[0]); }
        if (!ok || (s && c.x * s < 0) || (nn[i].y * c.y + nn[i].z * c.z) < 0.8 * sqrt(c.y * c.y + c.z * c.z)) continue;
        double d1 = ang[1] - ang[0], d2 = ang[2] - ang[0]; if (d1 > SI_PI) d1 -= 2 * SI_PI; if (d1 < -SI_PI) d1 += 2 * SI_PI; if (d2 > SI_PI) d2 -= 2 * SI_PI; if (d2 < -SI_PI) d2 += 2 * SI_PI; const double u0 = si_min(0, si_min(d1, d2)), u1 = si_max(0, si_max(d1, d2)); if (u1 - u0 > 1.2) continue;
        for (double u = u0;; u += SI_PI / 24) { const double q = (si_min(u, u1) + ang[0]) / (2 * SI_PI); const int e = (int)((q - floor(q)) * 48) % 48; bin[e] = 1; b0[e] = si_min(b0[e], lo); b1[e] = si_max(b1[e], hi); if (u >= u1) break; } if (used) used[t] = 1;
    }
    for (int i = n = 0; i < 48; i++) n += bin[i]; if (x0) {      /* largura: mediana das fatias, para um pedal ou descanso encostado nao contar */
        int k = 0; for (int i = 0; i < 48; i++) if (bin[i]) { b0[k] = b0[i]; b1[k++] = b1[i]; } for (int w = 0; w < 2; w++) { double *q = w ? b1 : b0; for (int i = 1; i < k; i++) for (int j = i; j && q[j] < q[j - 1]; j--) { const double t = q[j]; q[j] = q[j - 1]; q[j - 1] = t; } } *x0 = k ? b0[k / 2] : 0; *x1 = k ? b1[k / 2] : 0;
    } return n / 48.0;
}
static int si_find_wheels(const SiModel *m, SiCar *c, int side, SiHit *out, int max) {
    int *cand = xalloc((size_t)m->nt + 1, sizeof *cand), nc = 0; SiV *nn = xalloc((size_t)m->nt + 1, sizeof *nn); const double L = c->L, rmax = si_min(0.21 * L, 0.36 * c->H + (c->bike ? 0.1 * L : 0)), rmin = si_max(0.028 * L, 0.10 * c->H);
    for (int t = 0; t < m->nt; t++) { const SiV n = si_unit(si_tn(m, t)); const float *p = m->V[m->T[t].v[0]].p; if (fabs(n.x) > 0.6 || p[1] > 2.1 * rmax || (side && p[0] * side < 0.12 * c->W)) continue; nn[nc] = n; cand[nc++] = t; }
    SiHit *h = NULL; int nh = 0, n = 0; const double dz = L / 220, dr = L / 420;
    for (double z = -L / 2 + rmin; z <= L / 2 - rmin; z += dz) { SiHit b = {z, 0, 0, 0, 0}; for (double r = rmin; r <= rmax; r += dr) { if (fabs(z) + r > L / 2 * 1.02) break; const double k = si_tread(m, cand, nn, nc, z, r, side, NULL, NULL, NULL); if (k * (1 + 0.15 * r / rmax) > b.cov * (1 + 0.15 * b.r / rmax)) { b.cov = k; b.r = r; } } if (b.cov > 0.3) { h = realloc(h, (size_t)(nh + 1) * sizeof *h); h[nh++] = b; } }
    double best = 0; for (;;) { int k = -1; for (int i = 0; i < nh; i++) if (h[i].cov > 0 && (k < 0 || h[i].cov > h[k].cov)) k = i; if (k < 0 || n == max) break; SiHit b = h[k]; if (b.cov < si_max(0.33, 0.5 * best)) break;
        for (double st = 0.5; st > 0.05; st *= 0.5) for (int g = 0; g < 2; g++) { const double z0 = b.z, r0 = b.r; for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) { const double k2 = si_tread(m, cand, nn, nc, z0 + i * st * dz, r0 + j * st * dr, side, NULL, NULL, NULL); if (k2 > b.cov) { b.cov = k2; b.z = z0 + i * st * dz; b.r = r0 + j * st * dr; } } }
        /* centro das solucoes empatadas: a tolerancia deixa um patamar */
        double sz = 0, sr = 0, sn = 0; for (int i = -6; i <= 6; i++) for (int j = -6; j <= 6; j++) { const double z = b.z + i * 0.006 * b.r, r = b.r + j * 0.006 * b.r; if (si_tread(m, cand, nn, nc, z, r, side, NULL, NULL, NULL) >= b.cov - 1e-9) { sz += z; sr += r; sn++; } } if (sn > 0) { b.z = sz / sn; b.r = sr / sn; }
        best = si_max(best, b.cov); si_tread(m, cand, nn, nc, b.z, b.r, side, &b.x0, &b.x1, NULL); int clash = 0; for (int i = 0; i < n; i++) if (fabs(out[i].z - b.z) < 0.9 * (out[i].r + b.r)) clash = 1; if (!clash) out[n++] = b; for (int i = 0; i < nh; i++) if (fabs(h[i].z - b.z) < 0.9 * b.r) h[i].cov = 0; }
    free(h); free(cand); free(nn); return n;
}
/* corta o triangulo t pelo plano n.p = d: o pedaco de fora vira triangulos novos (mesmo objeto); devolve o poligono de dentro em v[0..] */
static SiVx si_vlerp(const SiVx *a, const SiVx *b, double f) { SiVx r = *a; for (int k = 0; k < 3; k++) { r.p[k] = (float)(a->p[k] + f * (b->p[k] - a->p[k])); r.n[k] = (float)(a->n[k] + f * (b->n[k] - a->n[k])); r.c[k] = (uint16_t)(a->c[k] + f * (b->c[k] - a->c[k]) + 0.5); if (k < 2 && a->mr[k] != 65535 && b->mr[k] != 65535) r.mr[k] = (uint16_t)(a->mr[k] + f * (b->mr[k] - a->mr[k]) + 0.5); } for (int k = 0; k < 2; k++) r.t[k] = (float)(a->t[k] + f * (b->t[k] - a->t[k])); return r; }
static int si_split(SiModel *m, SiVx *v, int n, SiV pn, double d, int mat, int obj) {
    SiVx in[48], out[48]; int ni = 0, no = 0; for (int i = 0; i < n; i++) { const SiVx *a = &v[i], *b = &v[(i + 1) % n]; const double da = si_dot(pn, si_f3(a->p)) - d, db = si_dot(pn, si_f3(b->p)) - d; if (da <= 0) in[ni++] = *a; if (da >= 0) out[no++] = *a; if (da * db < 0) { const int lt = memcmp(a->p, b->p, 12) < 0; const SiVx x = lt ? si_vlerp(a, b, da / (da - db)) : si_vlerp(b, a, db / (db - da)); in[ni++] = x; out[no++] = x; } }      /* a mesma conta nos dois triangulos da aresta: sem fresta */
    if (no >= 3) { int id[48]; for (int i = 0; i < no; i++) id[i] = si_vadd(m, &out[i]); for (int i = 1; i + 1 < no; i++) si_tadd(m, id[0], id[i], id[i + 1], mat, obj); } memcpy(v, in, (size_t)ni * sizeof *in); return ni >= 3 ? ni : 0;
}
static void si_drum(SiModel *m, const SiWheel *w, double r, double x0, double x1, double a0, double a1, int inside, int mat, int obj) {      /* cilindro ao redor do eixo; inside: visto por dentro */
    const int N = 28; const int b = m->nv; const double sg = w->side ? w->side : 1; for (int i = 0; i <= N; i++) { const double a = a0 + (a1 - a0) * i / N; for (int e = 0; e < 2; e++) { SiVx v = si_vx0(); const SiV n = si_v(0, sin(a), cos(a)); si_put3(v.p, si_v(e ? x1 : x0, w->c.y + r * n.y, w->c.z + r * n.z)); si_put3(v.n, si_mul(n, inside ? -1 : 1)); si_vadd(m, &v); } }
    for (int i = 0; i < N; i++) { const int p = b + 2 * i; const int fl = (x1 > x0) == !inside; if (fl) { si_tadd(m, p, p + 1, p + 3, mat, obj); si_tadd(m, p, p + 3, p + 2, mat, obj); } else { si_tadd(m, p, p + 3, p + 1, mat, obj); si_tadd(m, p, p + 2, p + 3, mat, obj); } }
    for (int e = 0; e < 2; e++) { if (inside && e == (x1 * sg > x0 * sg)) continue; const double x = e ? x1 : x0; double nx = (e ? x1 > x0 : x0 > x1) ? 1 : -1; if (inside) nx = -nx; const int q = m->nv; SiVx c = si_vx0(); si_put3(c.p, si_v(x, w->c.y, w->c.z)); si_put3(c.n, si_v(nx, 0, 0)); si_vadd(m, &c); for (int i = 0; i <= N; i++) { SiVx v = m->V[b + 2 * i + e]; si_put3(v.n, si_v(nx, 0, 0)); si_vadd(m, &v); } for (int i = 0; i < N; i++) { if (nx < 0) si_tadd(m, q, q + 1 + i, q + 2 + i, mat, obj); else si_tadd(m, q, q + 2 + i, q + 1 + i, mat, obj); } }      /* (y,z) = (sen,cos): anti-horario visto de -X */
}
static void si_cut_wheels(SiModel *m, SiCar *c) {
    int np, npc; int *pid = si_posid(m, &np), *pc = si_pieces(m, pid, np, &npc); const int nt0 = m->nt, nv0 = m->nv; int *tp = xalloc((size_t)nt0 + 1, sizeof *tp), *size = xalloc((size_t)npc + 1, sizeof *size); for (int t = 0; t < nt0; t++) { tp[t] = pc[pid[m->T[t].v[0]]]; size[tp[t]]++; } free(pid); free(pc);
    int *cand = xalloc((size_t)nt0 + 1, sizeof *cand); SiV *nn = xalloc((size_t)nt0 + 1, sizeof *nn); for (int t = 0; t < nt0; t++) { cand[t] = t; nn[t] = si_unit(si_tn(m, t)); } char *dead = xalloc((size_t)nt0 + 1, 1); int rub = -1, dark = -1;
    for (int k = 0; k < c->n; k++) {
        SiWheel *w = &c->w[k]; w->obj = si_oadd(m, w->name); si_put3(m->O[w->obj].piv, w->c); char *tr = xalloc((size_t)nt0 + 1, 1); si_tread(m, cand, nn, nt0, w->c.z, w->c.y, w->side, NULL, NULL, tr); int *hit = xalloc((size_t)npc + 1, sizeof *hit), *in = xalloc((size_t)npc + 1, sizeof *in), all = 0; for (int t = 0; t < nt0; t++) if (tr[t]) { hit[tp[t]]++; all++; }
        const double wd = w->x1 - w->x0, go = (c->bike ? 0.25 : 0.4) * wd, gi = (c->bike ? 0.25 : 0.2) * wd, xa = w->x0 - (w->side < 0 ? go : gi), xb = w->x1 + (w->side < 0 ? gi : go), R = 1.045 * w->r;
#define SI_INW(p_, R_, g_) ({ const float *q_ = (p_); const double y_ = q_[1] - w->c.y, z_ = q_[2] - w->c.z; y_ * y_ + z_ * z_ <= (R_) * (R_) && q_[0] >= xa - (g_) && q_[0] <= xb + (g_); })
        for (int t = 0; t < nt0; t++) if (!dead[t] && SI_INW(m->V[m->T[t].v[0]].p, R, 0.5 * wd) && SI_INW(m->V[m->T[t].v[1]].p, R, 0.5 * wd) && SI_INW(m->V[m->T[t].v[2]].p, R, 0.5 * wd)) in[tp[t]]++;
        for (int t = 0; t < nt0; t++) {
            if (dead[t]) continue; const int p = tp[t]; SiT *q = &m->T[t]; if (in[p] == size[p]) { q->obj = w->obj; dead[t] = 2; continue; }      /* peca inteira dentro da roda */
            if (hit[p] < 0.08 * all) continue; w->cut = 1; int o = 0; for (int e = 0; e < 3; e++) o += SI_INW(m->V[q->v[e]].p, 0.99 * R * cos(SI_PI / 32), 0); if (o == 3) { q->obj = w->obj; dead[t] = 2; continue; }
            SiVx v[48]; for (int e = 0; e < 3; e++) v[e] = m->V[q->v[e]]; int far = 0; { double z0 = 1e9, z1 = -1e9, y0 = 1e9, x0 = 1e9, x1 = -1e9; for (int e = 0; e < 3; e++) { z0 = si_min(z0, v[e].p[2]); z1 = si_max(z1, v[e].p[2]); y0 = si_min(y0, v[e].p[1]); x0 = si_min(x0, v[e].p[0]); x1 = si_max(x1, v[e].p[0]); } far = z0 > w->c.z + R || z1 < w->c.z - R || y0 > w->c.y + R || x0 > xb || x1 < xa; } if (far) continue;
            /* so corta se o que sobra dentro existe: primeiro numa copia */
            const int nv = m->nv, nt = m->nt, mt = q->mat, ob = q->obj; int n = 3; n = si_split(m, v, n, si_v(1, 0, 0), xb, mt, ob); if (n) n = si_split(m, v, n, si_v(-1, 0, 0), -xa, mt, ob); for (int e = 0; e < 32 && n; e++) { const double a = 2 * SI_PI * (e + 0.5) / 32; const SiV pn = si_v(0, sin(a), cos(a)); n = si_split(m, v, n, pn, si_dot(pn, w->c) + R * cos(SI_PI / 32), mt, ob); }
            if (!n) { m->nv = nv; m->nt = nt; continue; } int id[48]; for (int e = 0; e < n; e++) id[e] = si_vadd(m, &v[e]); for (int e = 1; e + 1 < n; e++) si_tadd(m, id[0], id[e], id[e + 1], mt, w->obj); dead[t] = 1;
        }
#undef SI_INW
        free(tr); free(hit); free(in);
    }
    /* as sobras novas podem ainda cruzar outra roda so se as rodas se tocassem, o que a busca impede */
    int j = 0; for (int t = 0; t < m->nt; t++) if (t >= nt0 || dead[t] != 1) m->T[j++] = m->T[t]; m->nt = j; (void)nv0;
    for (int k = 0; k < c->n; k++) { SiWheel *w = &c->w[k]; if (!w->cut) continue; if (rub < 0) { SiMat a = si_mat0("tyre_fill"); a.base[0] = a.base[1] = a.base[2] = 0.025f; a.rough = 0.9f; rub = si_madd(m, a); a = si_mat0("arch_fill"); a.base[0] = a.base[1] = a.base[2] = 0.01f; a.rough = 1; dark = si_madd(m, a); }
        const double wd = w->x1 - w->x0, sg = w->side ? w->side : 1, xi = sg > 0 ? w->x0 : w->x1, xo = sg > 0 ? w->x1 : w->x0; if (c->bike) si_drum(m, w, 0.975 * w->r, w->x0 + 0.3 * wd, w->x1 - 0.3 * wd, 0, 2 * SI_PI, 0, rub, w->obj); else { si_drum(m, w, 0.975 * w->r, xi, xo - sg * 0.35 * wd, 0, 2 * SI_PI, 0, rub, w->obj); si_drum(m, w, 1.05 * w->r, xi - sg * 0.12 * wd, xo - sg * 0.12 * wd, -0.1 * SI_PI, 1.1 * SI_PI, 1, dark, 0); } }
    free(tp); free(size); free(cand); free(nn); free(dead);
}
static int si_vehicle(SiModel *m, SiCar *c, const char *cls, double length, const char *front) {
    si_dropbones(m); memset(c, 0, sizeof *c); SiV f, lo, hi; int ci = -1; for (int i = 0; i < SI_NCLS; i++) if (cls && !strcmp(cls, SI_CLS[i].n)) ci = i;
    if (cls && *cls && ci < 0) return si_fail("use one of: car hatch sedan suv pickup van truck bus moto bicycle", "\"%s\" is not a vehicle class", cls);
    if (front && *front) { if (!si_axis(front, &f) || f.y != 0) return si_fail("use --front +z, -z, +x or -x", "\"%s\" is not a horizontal direction", front); si_front(m, f); } else { si_box(m, &lo, &hi); if (hi.x - lo.x > hi.z - lo.z) si_front(m, si_v(1, 0, 0)); }
    si_ground(m); si_box(m, &lo, &hi); const double L0 = hi.z - lo.z; if (L0 <= 0 || hi.y <= 0 || hi.x <= 0) return si_fail("check the model", "the model is flat"); if (hi.x * 2 > 1.2 * L0) si_note(m, "the model is wider than long: is the direction right? Use --front");
    if (ci < 0) { double a = 0, s = 0; for (int t = 0; t < m->nt; t++) { const float *p = m->V[m->T[t].v[0]].p; if (p[1] < 0.03 * hi.y) { const double k = si_len(si_tn(m, t)); a += k; s += k * fabs(p[0]); } } const double wl = 2 * hi.x / L0, hl = hi.y / L0; ci = a > 0 && s / a < 0.3 * hi.x ? 8 : wl < 0.32 && hl < 0.42 ? 7 : 0; }
    c->bike = SI_CLS[ci].bike; snprintf(c->cls, sizeof c->cls, "%s", SI_CLS[ci].n); const double want = length > 0 ? length : SI_CLS[ci].len, un = m->unit > 0 ? m->unit : 1; double k = want / L0; if (!(length > 0)) { if (L0 * un > 0.62 * want && L0 * un < 1.6 * want) k = un; else si_note(m, "size: taken as a %s of %.2f m; use --length for the real one", c->cls, want); }
    si_xform(m, (SiQ){0, 0, 0, 1}, k, si_v(0, 0, 0)); si_box(m, &lo, &hi); c->L = hi.z - lo.z; c->W = hi.x - lo.x; c->H = hi.y - lo.y; c->mass = floor(c->L * c->W * c->H * (c->bike ? 95 : 110) / 10 + 0.5) * 10; if (!strcmp(c->cls, "bicycle")) c->mass = 15;
    SiHit h[2][5]; int n[2]; if (c->bike) { n[0] = si_find_wheels(m, c, 0, h[0], 2); n[1] = 0; } else { n[0] = si_find_wheels(m, c, 1, h[0], 5); n[1] = si_find_wheels(m, c, -1, h[1], 5); }
    if (n[0] + n[1] == 0) return si_fail("use a model whose wheels are round and visible, standing on the ground; or --front if it lies sideways", "no wheel was found");
    for (int s = 0; s < 2; s++) for (int i = 0; i < n[s]; i++) {
        SiHit a = h[s][i], b = a; int j = -1; if (!c->bike) { for (int q = 0; q < n[1 - s]; q++) if (fabs(h[1 - s][q].z - a.z) < 0.5 * a.r) j = q; if (j >= 0 && s) continue; if (j >= 0) { b = h[1][j]; const double z = (a.z + b.z) / 2, r = (a.r + b.r) / 2; a.z = b.z = z; a.r = b.r = r; const double x0 = (a.x0 - b.x1) / 2, x1 = (a.x1 - b.x0) / 2; a.x0 = x0; a.x1 = x1; } else { if (n[1 - s] >= 2 && a.cov < 0.5) continue; si_note(m, "one wheel was found only on the %s side: the other side was mirrored", s ? "right" : "left"); if (s) { const double t = a.x0; a.x0 = -a.x1; a.x1 = -t; } } }
        for (int e = 0; e < (c->bike ? 1 : 2) && c->n < SI_MAXW; e++) { SiWheel *w = &c->w[c->n++]; w->side = c->bike ? 0 : e ? -1 : 1; w->r = a.r; w->cover = e ? b.cov : a.cov; w->x0 = e ? -a.x1 : a.x0; w->x1 = e ? -a.x0 : a.x1; w->c = si_v((w->x0 + w->x1) / 2, a.r, a.z); }
    }
    for (int i = 0; i < c->n; i++) for (int j = i + 1; j < c->n; j++) if (c->w[j].c.z > c->w[i].c.z + 1e-6 || (fabs(c->w[j].c.z - c->w[i].c.z) <= 1e-6 && c->w[j].side > c->w[i].side)) { const SiWheel t = c->w[i]; c->w[i] = c->w[j]; c->w[j] = t; }
    if (c->n < (c->bike ? 2 : 4)) si_note(m, "DEFECT: only %d wheels were found: look at the picture", c->n);
    if (!(front && *front)) {      /* a cabine fica atras do capo; na moto o guidao e o ponto alto da frente */
        /* retrovisores e guidao sao o que ha de mais largo, e ficam na frente do meio; sem eles, a cabine fica atras do capo */
        double a = 0, s = 0, all = 0, a2 = 0, s2 = 0; const double zm = (c->w[0].c.z + c->w[c->n - 1].c.z) / 2;
        for (int t = 0; t < m->nt; t++) { const float *p = m->V[m->T[t].v[0]].p; const double q = si_len(si_tn(m, t)); all += q; if (fabs(p[0]) > (c->bike ? 0.8 : 0.93) * c->W / 2) { a2 += q; s2 += q * (p[2] - zm); } if (p[1] > 0.75 * c->H) { a += q; s += q * (p[2] - zm); } }
        const int wide = a2 > 0 && a2 < (c->bike ? 0.12 : 0.03) * all; const double d = wide ? -s2 / a2 / c->L : a > 0 ? s / a / c->L : 0; int turn = d > 0; int named = 0;
        for (int o = 0; o < m->no && c->n >= 2; o++) { const char *q = m->O[o].name; const int fr = strcasestr(q, "front") || strcasestr(q, "_fl") || strcasestr(q, "_DE") || strcasestr(q, "dianteir") || !strcasecmp(q, "roda_D"), wh = strcasestr(q, "wheel") || strcasestr(q, "roda") || strcasestr(q, "tire"); if (fr && wh) { turn = m->O[o].piv[2] < zm; named = 1; } }
        if (!named && fabs(d) < 0.03) si_note(m, "which end is the front was not clear: look at the picture, use --front -z if it drives backwards"); if (turn) { si_xform(m, si_qaxis(si_v(0, 1, 0), SI_PI), 1, si_v(0, 0, 0)); for (int i = 0; i < c->n; i++) { SiWheel *w = &c->w[i]; const double x = w->x0; w->x0 = -w->x1; w->x1 = -x; w->c.x = -w->c.x; w->c.z = -w->c.z; w->side = -w->side; } for (int i = 0, j = c->n - 1; i < j; i++, j--) { const SiWheel t = c->w[i]; c->w[i] = c->w[j]; c->w[j] = t; } }
    }
    int ax = 0; for (int i = 0; i < c->n; i++) { SiWheel *w = &c->w[i]; if (i && fabs(w->c.z - c->w[i - 1].c.z) > 1e-6) ax++; w->front = ax == 0; if (c->bike) snprintf(w->name, sizeof w->name, "wheel_%s", ax ? "r" : "f"); else if (ax < 2) snprintf(w->name, sizeof w->name, "wheel_%c%c", ax ? 'r' : 'f', w->side > 0 ? 'l' : 'r'); else snprintf(w->name, sizeof w->name, "wheel_r%c%d", w->side > 0 ? 'l' : 'r', ax); }
    for (int o = 0; o < m->no; o++) memset(m->O[o].piv, 0, sizeof m->O[o].piv); for (int t = 0; t < m->nt; t++) m->T[t].obj = 0; m->no = 1; snprintf(m->O[0].name, sizeof m->O[0].name, "body"); si_cut_wheels(m, c); si_compact(m);
    int cut = 0; for (int i = 0; i < c->n; i++) cut += c->w[i].cut; if (cut) si_note(m, "%d wheels were part of the body mesh: they were cut out, and what was hidden behind the arches was closed with dark filler", cut); if (c->bike) si_note(m, "the fork and handlebar are part of the body: only the front wheel turns when steering"); return 1;
}
/* versao com ossos (Unreal): root + um osso por roda */
static void si_vehicle_bones(SiModel *m, const SiCar *c) {
    si_dropbones(m); m->nb = c->n + 1; m->B = xalloc((size_t)m->nb, sizeof *m->B); for (int i = 0; i < m->nb; i++) { SiBone *b = &m->B[i]; b->q[3] = b->s[0] = b->s[1] = b->s[2] = 1; b->parent = i ? 0 : -1; snprintf(b->name, sizeof b->name, "%s", i ? c->w[i - 1].name : "root"); if (i) memcpy(b->t, m->O[c->w[i - 1].obj].piv, 12); }
    si_compact(m); for (int t = 0; t < m->nt; t++) { int b = 0; for (int i = 0; i < c->n; i++) if (c->w[i].obj == m->T[t].obj) b = i + 1; for (int k = 0; k < 3; k++) { SiVx *v = &m->V[m->T[t].v[k]]; if (v->w[0] > 0 && v->j[0] != b) { SiVx x = *v; x.j[0] = (uint16_t)b; m->T[t].v[k] = si_vadd(m, &x); } else { v->j[0] = (uint16_t)b; v->w[0] = 1; } } m->T[t].obj = 0; }
}
static int si_vehicle_sheet(SiModel *m, const SiCar *c, const char *path) {      /* em cima: rodas da frente viradas; embaixo: so a carroceria, so as rodas, por cima, por baixo */
    SiTx tx = si_textures(m, 1); const int W = 420, H = 300; SiPic o = si_pic(4 * W, 2 * H); SiV lo, hi; si_box(m, &lo, &hi); const SiV ct = si_mul(si_add(lo, hi), 0.5); const double sp = 1.08 * si_max(hi.y, sqrt(c->L * c->L + c->W * c->W) * H / W);
    SiV *p = xalloc((size_t)m->nv + 1, sizeof *p), *n = xalloc((size_t)m->nv + 1, sizeof *n); for (int i = 0; i < m->nv; i++) { p[i] = si_f3(m->V[i].p); n[i] = si_f3(m->V[i].n); }
    for (int k = 0; k < c->n; k++) { const SiQ q = si_qmul(c->w[k].front ? si_qaxis(si_v(0, 1, 0), 0.45) : (SiQ){0, 0, 0, 1}, si_qaxis(si_v(1, 0, 0), 0.7)); char *dn = xalloc((size_t)m->nv + 1, 1); for (int t = 0; t < m->nt; t++) if (m->T[t].obj == c->w[k].obj) for (int e = 0; e < 3; e++) { const int v = m->T[t].v[e]; if (dn[v]) continue; dn[v] = 1; p[v] = si_add(c->w[k].c, si_qrot(q, si_sub(p[v], c->w[k].c))); n[v] = si_qrot(q, n[v]); } free(dn); }
    static const double A[4][2] = {{35, 14}, {90, 0}, {0, 4}, {215, 14}}; for (int i = 0; i < 4; i++) si_view1(&o, i * W, 0, W, H, m, &tx, p, n, A[i][0], A[i][1], ct, sp);
    SiModel b = si_copy(m); int j = 0; for (int t = 0; t < m->nt; t++) if (m->T[t].obj == 0) b.T[j++] = m->T[t]; b.nt = j; si_view1(&o, 0, H, W, H, &b, &tx, NULL, NULL, 60, 6, ct, sp); j = 0; for (int t = 0; t < m->nt; t++) if (m->T[t].obj) b.T[j++] = m->T[t]; b.nt = j; si_view1(&o, W, H, W, H, &b, &tx, NULL, NULL, 35, 14, ct, sp); si_copyfree(&b);
    si_view1(&o, 2 * W, H, W, H, m, &tx, NULL, NULL, 90, 89, ct, sp); si_view1(&o, 3 * W, H, W, H, m, &tx, NULL, NULL, 35, -35, ct, sp); const int ok = si_png(path, o.px, o.w, o.h, 3); free(o.px); free(p); free(n); si_txfree(&tx); return ok;
}
