/* ---------- studio/motion/sheet.c: uma folha de quadros de um movimento, com a arma na mao, para olhar antes de usar ---------- */
static void mv_shown(const SiModel *m, const MvRig *r, const MvPose *p, SiV *v, SiV *n) {
    for (int i = 0; i < m->nv; i++) { const SiVx *x = &m->V[i]; SiV a = {0, 0, 0}, b = {0, 0, 0}; const SiV q0 = si_sub(si_f3(x->p), si_v(0, r->gy, 0)), n0 = si_f3(x->n); for (int k = 0; k < 4; k++) if (x->w[k] > 0) { const int j = x->j[k]; a = si_add(a, si_mul(si_add(p->P[j], si_qrot(p->D[j], si_sub(q0, r->J[j]))), x->w[k])); b = si_add(b, si_mul(si_qrot(p->D[j], n0), x->w[k])); } v[i] = a; n[i] = si_unit(b); }
}
/* o que vai na mao: modelo e arma; ammo: a flecha ou o virote dela */
typedef struct { SiModel *m; const MvArm *a; int ammo; double t0, t1; } MvProp;      /* t0, t1: na mao so nesse tempo; 0 0 = sempre */
static void mv_join(SiModel *all, SiTx *tx, const SiModel *w0) { SiModel w_ = *w0, *w = &w_;      /* soma uma malha: assim uma tapa a outra */
    SiTx t = si_textures(w, 1); const int bv = all->nv, bt = all->nt, bm = all->nm; all->V = realloc(all->V, (size_t)(bv + w->nv) * sizeof *all->V); all->T = realloc(all->T, (size_t)(bt + w->nt) * sizeof *all->T); all->M = realloc(all->M, (size_t)(bm + w->nm) * sizeof *all->M); tx->t = realloc(tx->t, (size_t)(tx->n + t.n + 1) * sizeof *tx->t); if (!all->V || !all->T || !all->M || !tx->t) die("out of memory");
    memcpy(all->V + bv, w->V, (size_t)w->nv * sizeof *w->V); if (!w->has_c) for (int i = 0; i < w->nv; i++) memset(all->V[bv + i].c, 255, 8); all->nv += w->nv; for (int i = 0; i < w->nt; i++) { SiT q = w->T[i]; for (int k = 0; k < 3; k++) q.v[k] += bv; q.mat += bm; all->T[bt + i] = q; } all->nt += w->nt; for (int i = 0; i < w->nm; i++) { all->M[bm + i] = w->M[i]; if (w->M[i].tb >= 0) all->M[bm + i].tb += tx->n; } all->nm += w->nm; memcpy(tx->t + tx->n, t.t, (size_t)t.n * sizeof *t.t); tx->n += t.n; free(t.t); all->has_c = 1;
}
/* desenha a folha; quem chama grava ou empilha. frames quadros; em cima de lado, embaixo de tres quartos. big: tamanho do quadro, 1 = 230 x 260 */
static SiPic mv_strip(const SiModel *m, const MvRig *r, const MvClip *c, const MvProp *pr, int np, int frames, double big, double y0, double y1) {
    const int W = (int)(230 * big), H = (int)(260 * big); SiModel all; memset(&all, 0, sizeof all); SiTx tx = {0}; mv_join(&all, &tx, m); for (int k = 0; k < np; k++) mv_join(&all, &tx, pr[k].m); all.has_n = 1; SiPic o = si_pic(frames * W, 2 * H); SiV *v = xalloc((size_t)all.nv, sizeof *v), *n = xalloc((size_t)all.nv, sizeof *n);
    double hi = r->H; for (int i = 0; i < c->n; i++) for (int k = 0; k < SH_N; k++) if (r->map[k] >= 0) hi = si_max(hi, c->f[i].P[r->map[k]].y + 0.12); const double sp = 1.24 * hi;
    for (int i = 0; i < frames; i++) {
        const MvPose *p = &c->f[(int)((double)i * (c->n - 1) / (c->loop ? frames : si_max(1, frames - 1)) + 0.5)]; mv_shown(m, r, p, v, n); int b = m->nv;
        for (int k = 0; k < np; k++) { const SiModel *w = pr[k].m; const MvArm *a = pr[k].a; MvAt at = pr[k].ammo ? mva_ammo(r, p, a) : mv_weapon_at(r, p, &a->h); if (pr[k].ammo && !(a->h.str == 1 ? p->string > 0.5 : p->draw > 0.95 && p->string < 0.5)) at.p.y -= 50; if (pr[k].t1 > 0) { const double t = c->dur * (double)(p - c->f) / (c->n - 1); if (t < pr[k].t0 || t > pr[k].t1) at.p.y -= 50; }
            for (int q = 0; q < w->nv; q++) { SiV x = si_f3(w->V[q].p); if (w->nmo && w->V[q].mid) x = si_add(x, si_mul(si_f3(w->mod + (size_t)w->V[q].mid * (size_t)w->nmo * 6), p->draw)); v[b + q] = si_add(at.p, si_qrot(at.q, x)); n[b + q] = si_qrot(at.q, si_f3(w->V[q].n)); } b += w->nv; }
        const SiV ce = si_v(p->go[0], 0.47 * sp, p->go[1]); for (int e = 0; e < 2; e++) { si_view1(&o, i * W, e * H, W, H, &all, &tx, v, n, e ? y1 : y0, 6, ce, sp); const int gy = e * H + (int)(H / 2.0 + 0.47 * sp * cos(6 * MV_DG) * H / sp); for (int x = 0; x < W; x++) { uint8_t *d = o.px + 3 * ((size_t)gy * o.w + i * W + x); if (gy < o.h && d[0] > 140 && d[1] > 140) d[0] = d[1] = d[2] = 120; } if (i) for (int y = 0; y < H; y++) { uint8_t *d = o.px + 3 * ((size_t)(e * H + y) * o.w + i * W); d[0] = d[1] = d[2] = 235; } }
    }
    free(all.V); free(all.T); free(all.M); free(v); free(n); si_txfree(&tx); return o;
}
static int mv_sheet(const SiModel *m, const MvRig *r, const MvClip *c, const MvProp *pr, int np, int frames, double big, double y0, double y1, const char *path) { SiPic o = mv_strip(m, r, c, pr, np, frames, big, y0, y1); const int ok = si_png(path, o.px, o.w, o.h, 3); free(o.px); return ok; }
