/* ---------- studio/motion/check.c: confere cada movimento em numeros, sem desenhar nada (katana studio life check) ----------
 * Corpo dentro do chao, joelho, cotovelo, quadril e ombro fora do que um corpo faz, tranco entre dois quadros, comeco e fim fora da pose que o
 * movimento seguinte espera, e a mao: palma no cabo, dedos em volta dele sem entrar, a segunda mao no ponto. */
typedef struct { double dig, knee, elbow, hip, jump, seam, palm, into, open, loop, back, cross, twist, in, front, still; char at[80]; } MvCheck;
static double mvc_ang(SiV a, SiV b) { return acos(si_clamp(si_dot(si_unit(a), si_unit(b)), -1, 1)) / MV_DG; }
/* a mao s em volta do eixo (p, d) de raio R: quanto a pele entra no cabo e quanto os dedos ficam longe dele */
static void mvc_hand(const MvRig *r, const SiModel *m, const MvPose *o, int s, SiV p, SiV d, double R, int from, MvCheck *k) {      /* from: 2 quando o indicador esta no gatilho */
    const int hb = r->map[s ? SH_RHAND : SH_LHAND]; char *mine = xalloc((size_t)m->nb, 1); mine[hb] = 1; for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) if (r->fin[s][f][j] >= 0) mine[r->fin[s][f][j]] = 1; char *used = xalloc((size_t)m->nv + 1, 1); for (int i = 0; i < m->nt; i++) for (int j = 0; j < 3; j++) used[m->T[i].v[j]] = 1; double in[64]; int nin = 0;
    for (int i = 0; i < m->nv; i++) { const SiVx *x = &m->V[i]; if (!used[i]) continue; int ok = 1; for (int j = 0; j < 4 && ok; j++) if (x->w[j] > 0.02 && !mine[x->j[j]]) ok = 0; if (!ok) continue; const SiV q0 = si_sub(si_f3(x->p), si_v(0, r->gy, 0)); SiV a = {0, 0, 0}; for (int j = 0; j < 4; j++) if (x->w[j] > 0) { const int b = x->j[j]; a = si_add(a, si_mul(si_add(o->P[b], si_qrot(o->D[b], si_sub(q0, r->J[b]))), x->w[j])); }
        const SiV v = si_sub(a, p); const double t = si_dot(v, d); if (fabs(t) > 0.05) continue; const double e = R - si_len(si_sub(v, si_mul(d, t))); if (e > 0) { int z = nin < 64 ? nin++ : 63; if (z == 63 && nin == 64 && in[63] >= e) continue; in[z] = e; while (z && in[z - 1] < in[z]) { const double c = in[z]; in[z] = in[z - 1]; in[--z] = c; } } }
    if (nin > 12) k->into = si_max(k->into, in[12]); free(used); free(mine);      /* os 12 pontos mais fundos sao ruido da pele dobrada */
    for (int f = from; f < 5; f++) for (int j = 1; j < 3; j++) { const int b = r->fin[s][f][j]; if (b < 0) continue; const SiV v = si_sub(o->P[b], p); k->open = si_max(k->open, si_len(si_sub(v, si_mul(d, si_dot(v, d)))) - R - r->fat[s]); }
}
static void mvc_note(MvCheck *k, const char *what, double t) { if (!k->at[0]) snprintf(k->at, sizeof k->at, "%s at %.2f s", what, t); }
/* braco de pau: a mao solta anda, e o cotovelo, o pulso ou os dedos ficam parados, ou a clavicula gira por eles. x: a maior diferenca entre dois quadros, em graus, de clavicula, umero, dobra do
 * cotovelo, giro do antebraco, pulso e dedos (soma das falanges do medio); path: o caminho da mao em volta do peito, em bracos */
static double mvc_span(const SiQ *a, int n) { double x = 0; for (int i = 0; i < n; i += 2) for (int j = i + 2; j < n; j += 2) x = si_max(x, mv_angle(si_qmul(si_qinv(a[i]), a[j]))); return x / MV_DG; }
static int mvc_still(const MvRig *r, const MvMove *k, const MvClip *g, int s, double *x, double *path) {
    const int *q = r->map, top = r->spine[r->ns - 1], cl = q[s ? SH_RSHO : SH_LSHO], a = q[s ? SH_RUA : SH_LUA], e = q[s ? SH_RLA : SH_LLA], h = q[s ? SH_RHAND : SH_LHAND]; double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9}; int held = 0; *path = 0; memset(x, 0, 6 * sizeof *x); if (cl < 0) return 0; SiQ *b[3]; for (int i = 0; i < 3; i++) b[i] = xalloc((size_t)g->n, sizeof(SiQ));
    for (int f = 0; f < g->n; f++) { const MvPose *p = &g->f[f]; held += p->wm[s] != 0; b[0][f] = si_qmul(si_qinv(p->D[top]), p->D[cl]); b[1][f] = si_qmul(si_qinv(p->D[cl]), p->D[a]); b[2][f] = si_qarc(si_qrot(si_qinv(p->D[e]), si_qrot(p->D[h], r->hd[s])), r->hd[s]); double y[3] = {acos(si_clamp(si_dot(si_unit(si_sub(p->P[e], p->P[a])), si_unit(si_sub(p->P[h], p->P[e]))), -1, 1)) / MV_DG, p->tw[s] / MV_DG, 0};
        for (int o = 0, was = h; o < 3 && r->fin[s][2][o] >= 0; o++) { const int bn = r->fin[s][2][o]; y[2] += mv_angle(si_qmul(si_qinv(p->D[was]), p->D[bn])) / MV_DG; was = bn; } for (int i = 0; i < 3; i++) lo[i] = si_min(lo[i], y[i]), hi[i] = si_max(hi[i], y[i]);
        if (f) *path += si_len(si_sub(si_qrot(si_qinv(p->D[top]), si_sub(p->P[h], p->P[top])), si_qrot(si_qinv(p[-1].D[top]), si_sub(p[-1].P[h], p[-1].P[top])))) / r->A; }
    x[0] = mvc_span(b[0], g->n); x[1] = mvc_span(b[1], g->n); x[2] = hi[0] - lo[0]; x[3] = hi[1] - lo[1]; x[4] = mvc_span(b[2], g->n); x[5] = hi[2] - lo[2]; for (int i = 0; i < 3; i++) free(b[i]);
    return !k->rest && !k->firm && !held && *path > 0.9 && (x[0] > si_max(14, 0.4 * x[1]) || x[2] < 10 || x[4] < 6 || (r->fin[s][2][0] >= 0 && x[5] < 2 && lo[2] < 180 /* punho fechado */));
}
static MvCheck mvc_run(const MvBook *b, const MvRig *r, const SiModel *m, const MvMove *k, const MvArm *w, const MvClip *c) {
    MvCheck o; memset(&o, 0, sizeof o); const int *q = r->map, top = r->spine[r->ns - 1]; const double dt = c->dur / (c->n - 1); int nh = 0;
    for (int i = 0; i < c->n; i++) {
        const MvPose *p = &c->f[i]; const double t = i * dt; int who = 0; const double low = mvg_all(r, p, &who); if (-low > o.dig) { o.dig = -low; if (o.dig > 0.045) { char s[60]; snprintf(s, sizeof s, "%.40s in the floor", m->B[who].name); mvc_note(&o, s, t); } }
        for (int s = 0; s < 2; s++) {
            const SiV ul = p->P[q[s ? SH_RUL : SH_LUL]], ll = p->P[q[s ? SH_RLL : SH_LLL]], ft = p->P[q[s ? SH_RFOOT : SH_LFOOT]], ua = p->P[q[s ? SH_RUA : SH_LUA]], la = p->P[q[s ? SH_RLA : SH_LLA]], hn = p->P[q[s ? SH_RHAND : SH_LHAND]];
            o.knee = si_max(o.knee, mvc_ang(si_sub(ll, ul), si_sub(ft, ll))); o.elbow = si_max(o.elbow, mvc_ang(si_sub(la, ua), si_sub(hn, la))); const SiV th = si_qrot(si_qinv(p->D[q[SH_HIPS]]), si_unit(si_sub(ll, ul))); const double back = atan2(-th.z, -th.y) / MV_DG; if (th.z < 0 && th.y < 0.3) { if (back > o.hip) o.hip = back; if (back > 60) mvc_note(&o, "thigh too far back", t); }
            if (i) { static const int K[] = {SH_LUL, SH_LLL, SH_LUA, SH_LLA, SH_LHAND}; for (int e = 0; e < 5; e++) { const int g = q[K[e] + (s ? (e < 2 ? 4 : 4) : 0)]; const double v = mv_angle(si_qmul(si_qmul(si_qinv(p->D[top]), p->D[g]), si_qinv(si_qmul(si_qinv(c->f[i - 1].D[top]), c->f[i - 1].D[g])))) / MV_DG / dt; if (v > o.jump) { o.jump = v; if (v > 2600) { char z[60]; snprintf(z, sizeof z, "%.40s jumps", m->B[g].name); mvc_note(&o, z, t); } } } }
        }
        if (w && p->armed > 0.97 && (i % 6 == 0 || i == c->n - 1) && nh < 12) {
            const MvAt a = mv_weapon_at(r, p, &w->h); const int s = w->h.hand, gun = w->h.level || w->h.str == 2; mvc_hand(r, m, p, s, a.p, si_qrot(a.q, gun ? si_v(0, 0, 1) : si_v(0, 1, 0)), w->h.thick, gun ? 2 : 1, &o); nh++;
            if (p->two > 0.97 && w->h.hands == 2 && p->string < 0.03) { const SiV x = si_add(a.p, si_qrot(a.q, si_v(0, w->h.second - mv_slide(r, s, &w->h), mv_under(&w->h)))), y = si_qrot(a.q, si_v(0, 1, 0)); const int hb = q[s ? SH_LHAND : SH_RHAND]; const double miss = si_len(si_sub(si_add(p->P[hb], si_qrot(p->D[hb], mv_palm(r, !s, w->h.thick2, gun))), x)); if (miss > o.palm) { o.palm = miss; if (miss > 0.02) mvc_note(&o, "second hand off the handle", t); } if (w->h.second > 0.05 || w->h.second < -0.05 || !w->h.level) mvc_hand(r, m, p, !s, x, y, w->h.thick2, 1, &o); }
        }
    }
    { MvArmCheck a; mv_armcheck(r, c, &a); o.back = a.v[MVQ_BACK]; o.cross = a.v[MVQ_CROSS]; o.twist = a.v[MVQ_TWIST]; for (int e = 0; e < MVQ_SNAP; e++) if (a.v[e] > MVQ_LIM[e] + 15) { char z[60]; snprintf(z, sizeof z, "shoulder %c", a.side[e]); mvc_note(&o, z, a.t[e]); } }
    if (c->loop) for (int e = 0; e < SH_N; e++) if (q[e] >= 0) o.loop = si_max(o.loop, si_len(si_sub(c->f[0].P[q[e]], c->f[c->n - 1].P[q[e]])));
    for (int e = 0; e < 2 && c->src == 'c' && !k->hasgait && !k->loop; e++) {      /* o movimento espelhado comeca e acaba na pose espelhada */
        const MvStance *z = mv_stance((MvBook *)b, e ? k->end : k->base); double s = 1e9; for (int fl = 0; fl <= (k->mirror[0] != 0); fl++) {
            static MvPose u; double g[MV_NC]; if (fl) mv_flip(z->c, g); else memcpy(g, z->c, sizeof g); u.gait = 0; u.low = (char)k->rest; mv_solve(r, m->B, g, NULL, &u); for (int it = 0; k->rest && it < 5; it++) { const double low = mvg_low(r, &u, 1); if (low > -0.0008) break; g[MV_HIP + 1] -= low / r->L; mv_solve(r, m->B, g, NULL, &u); }
            const MvPose *p = &c->f[e ? c->n - 1 : 0]; const SiV d = si_sub(si_sub(p->P[q[SH_HIPS]], si_v(p->go[0], p->rise, p->go[1])), u.P[q[SH_HIPS]]); s = si_min(s, si_len(d) + 0.25 * mv_angle(si_qmul(p->D[top], si_qinv(u.D[top])))); }
        if (e && k->rest && !k->loop && c->src == 'c' && k->nk[MV_LIMP] && k->k[MV_LIMP][k->nk[MV_LIMP] - 1].v > 0.5) s = 0;      /* corpo sem vida assenta sozinho: a pose escrita e so o ponto de partida */
        if (s > o.seam) { o.seam = s; if (s > 0.12) mvc_note(&o, e ? "the end is not the pose written" : "the start is not the pose written", e ? c->dur : 0); } }
    if (!k->rest) { double ov; char sd; mv_elbowin(r, c, &ov, &o.in, &sd, &o.front); if (o.in > 0.35) { char z[40]; snprintf(z, sizeof z, "elbow %c", sd); mvc_note(&o, z, 0); } for (int e = 0; e < 2; e++) { double x[6], path; o.still += mvc_still(r, k, c, e, x, &path); } }
    return o;
}
/* devolve quantas coisas estao fora do limite e escreve quais */
static int mvc_bad(const MvCheck *o, const MvMove *k, const MvClip *c, char *s, size_t cap) {
    int n = 0; size_t z = 0; s[0] = 0; const struct { const char *w; double v, lim, k; const char *u; } T[] = {{"floor", o->dig, 0.050, 1000, "mm"}, {"knee", o->knee, 160, 1, "deg"}, {"elbow", o->elbow, 155, 1, "deg"}, {"hip back", o->hip, 60, 1, "deg"}, {"jump", o->jump, 2600, 1, "deg/s"}, {"shoulder back over", o->back, 15, 1, "deg"}, {"shoulder across", o->cross, 70, 1, "deg"}, {"shoulder twist", o->twist, 115, 1, "deg"}, {"elbow into the body", o->in, 0.35, 100, "% of the time"}, {"elbow in front of the chest with the hand out", o->front, 0.13, 1000, "ms"}, {"arm like a stick", o->still, 0.5, 1, "arm"}, {"seam", o->seam, 0.12, 1000, "mm"}, {"loop", o->loop, 0.004, 1000, "mm"}, {"second hand", o->palm, 0.02, 1000, "mm"}, {"skin in handle", o->into, 0.015, 1000, "mm"}, {"fingers open", o->open, 0.022, 1000, "mm"}};
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (T[i].v > T[i].lim) { n++; if (z < cap) z += (size_t)snprintf(s + z, cap - z, " %s %.0f %s;", T[i].w, T[i].v * T[i].k, T[i].u); } if (c->dur < 0.15 || c->dur > 12) { n++; if (z < cap) z += (size_t)snprintf(s + z, cap - z, " lasts %.2f s;", c->dur); } (void)k; if (n && o->at[0] && z < cap) snprintf(s + z, cap - z, " (%s)", o->at); return n;
}
