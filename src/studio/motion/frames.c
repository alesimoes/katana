/* ---------- studio/motion/frames.c: do movimento aos quadros: fisica, biblioteca de fora, jeito de cada pessoa ----------
 * MvClip guarda as poses inteiras; tudo o que mexe no corpo depois (peso, idade, humor, pe no chao) trabalha nelas. */
#define MV_FPS 30
#define MV_MAXF 400
typedef struct { MvPose *f; int n, loop; double dur, speed, dir; double slip, zmp, fall, dig; char src; } MvClip;      /* speed: m/s no chao; src: l biblioteca, c codigo */
static void mv_clipfree(MvClip *c) { free(c->f); memset(c, 0, sizeof *c); }

/* ---- peso do corpo: fracao da massa e onde fica em cada segmento (Winter) ---- */
static SiV mv_com(const MvRig *r, const MvPose *o) {
    static const struct { int a, b; double m, k; } S[] = {{SH_HIPS, SH_NECK, 0.497, 0.45}, {SH_HEAD, -1, 0.081, 0}, {SH_LUA, SH_LLA, 0.028, 0.436}, {SH_LLA, SH_LHAND, 0.022, 0.682}, {SH_RUA, SH_RLA, 0.028, 0.436}, {SH_RLA, SH_RHAND, 0.022, 0.682}, {SH_LUL, SH_LLL, 0.1, 0.433}, {SH_LLL, SH_LFOOT, 0.061, 0.606}, {SH_RUL, SH_RLL, 0.1, 0.433}, {SH_RLL, SH_RFOOT, 0.061, 0.606}};
    SiV c = {0, 0, 0}; const int *q = r->map; for (size_t i = 0; i < sizeof S / sizeof *S; i++) { int b = S[i].b < 0 ? -1 : q[S[i].b]; if (S[i].b == SH_NECK && b < 0) b = q[SH_HEAD]; SiV p = o->P[q[S[i].a]]; if (b >= 0) p = si_mix(p, o->P[b], S[i].k); else p = si_add(p, si_qrot(o->D[q[S[i].a]], si_v(0, 0.045 * r->H, 0.01 * r->H))); c = si_add(c, si_mul(p, S[i].m)); } return c;
}
/* ---- o que um braco faz ---- no espaco do peito: quanto o cotovelo vai para tras do ombro (abaixado 60 graus; aberto 35; erguido por cima do ombro, so 8: dai ele nao da a volta por tras da cabeca) e quanto passa disso, quanto
 * cruza o peito (55; erguido 20, que e encostar na cabeca), quanto o umero torce em volta de si desde o descanso (100), e quanto gira de um quadro ao outro (1500 graus por segundo) */
enum { MVQ_BACK, MVQ_CROSS, MVQ_TWIST, MVQ_SNAP, MVQ_N };
static const double MVQ_LIM[MVQ_N] = {0, 55, 100, 1500};
static void mv_armuse(SiQ q, SiV rest, SiV d, double sg, double *x) {      /* d: do ombro para a mao, no peito. Mao por cima e atras do ombro (aljava, arma nas costas): o cotovelo fica na frente dela, nunca atras do ombro tambem */
    const SiV u = si_qrot(q, rest); const double over = si_clamp((u.y - 0.10) / 0.60, 0, 1), hb = si_max(over, si_clamp((d.y - 0.30) / 0.30, 0, 1) * si_clamp((0.35 - d.z) / 0.35, 0, 1)), lim = u.y < -0.75 ? 60 : u.y > -0.4 ? 35 - 27 * hb : 35 + 25 * (-0.4 - u.y) / 0.35; const SiQ tw = si_qmul(si_qinv(si_qarc(rest, u)), q); double t = 2 * atan2(tw.x * rest.x + tw.y * rest.y + tw.z * rest.z, tw.w); t -= 2 * SI_PI * floor(t / (2 * SI_PI) + 0.5);
    x[MVQ_BACK] = asin(si_clamp(-u.z, -1, 1)) / MV_DG - lim; x[MVQ_CROSS] = asin(si_clamp(-sg * u.x, -1, 1)) / MV_DG + 35 * over; x[MVQ_TWIST] = fabs(t) / MV_DG; x[MVQ_SNAP] = over;
}
typedef struct { double v[MVQ_N], t[MVQ_N]; char side[MVQ_N]; } MvArmCheck;
static void mv_armcheck(const MvRig *r, const MvClip *c, MvArmCheck *o) {
    memset(o, 0, sizeof *o); const int top = r->spine[r->ns - 1]; const double dt = c->dur / (c->n - 1);
    for (int s = 0; s < 2; s++) { SiQ was = {0, 0, 0, 1}; const int a = r->map[s ? SH_RUA : SH_LUA]; const SiV rest = si_unit(si_sub(r->J[r->map[s ? SH_RLA : SH_LLA]], r->J[a]));
        for (int i = 0; i < c->n; i++) { const SiQ q = si_qnorm(si_qmul(si_qinv(c->f[i].D[top]), c->f[i].D[a])); double x[MVQ_N]; mv_armuse(q, rest, si_unit(si_qrot(si_qinv(c->f[i].D[top]), si_sub(c->f[i].P[r->map[s ? SH_RHAND : SH_LHAND]], c->f[i].P[a]))), s ? -1 : 1, x); x[MVQ_SNAP] = i ? mv_angle(si_qmul(si_qinv(was), q)) / MV_DG / dt : 0; was = q; for (int k = 0; k < MVQ_N; k++) if (x[k] > o->v[k] || (!i && !s)) { o->v[k] = x[k]; o->t[k] = i * dt; o->side[k] = s ? 'R' : 'L'; } } }
}
/* quanto o umero u aponta para dentro do corpo alem do que a mao pede: d, direcao da mao, no peito. Mao do seu lado ou no meio do corpo: o cotovelo nao passa do ombro; mao
 * que cruza leva o cotovelo ate perto da linha dela */
static double mv_inward(SiV u, SiV d, double sg) { return si_max(0, -sg * u.x - 0.08 - 0.75 * si_clamp(-sg * d.x - 0.35, 0, 1)); }
/* cotovelo para dentro, no clipe pronto: over, quantos graus o umero passa do que a mao pede; often, em que parte dos quadros ele passa de 12 graus ou aponta para dentro da linha ombro-mao.
 * Braco quase reto ou sem vida nao conta. long_: o maior tempo seguido, em segundos, com a mao do lado ou acima do ombro e o cotovelo mais de 20 graus para o meio do corpo */
static void mv_elbowin(const MvRig *r, const MvClip *c, double *over, double *often, char *side, double *long_) {
    *over = *often = *long_ = 0; *side = '-'; const int *q = r->map, top = r->spine[r->ns - 1]; for (int s = 0; s < 2; s++) { int n = 0, bad = 0, run = 0; double most = 0; const double sg = s ? -1 : 1; for (int i = 0; i < c->n; i++) { const MvPose *p = &c->f[i]; if (p->dead > 0.05) continue; n++; const SiV A = p->P[q[s ? SH_RUA : SH_LUA]], E = p->P[q[s ? SH_RLA : SH_LLA]], H = p->P[q[s ? SH_RHAND : SH_LHAND]]; const SiQ iv = si_qinv(p->D[top]); const SiV u = si_unit(si_qrot(iv, si_sub(E, A))), d = si_unit(si_qrot(iv, si_sub(H, A)));
            if (si_dot(si_unit(si_sub(E, A)), si_unit(si_sub(H, E))) > 0.95) continue; const double in = asin(si_clamp(mv_inward(u, d, sg), 0, 1)) / MV_DG; const SiV o = si_unit(si_sub(u, si_mul(d, si_dot(u, d)))); most = si_max(most, in); bad += in > 12 || (sg * o.x < -0.35 && sg * u.x < 0.35); run = sg * u.x < -0.34 && sg * d.x > -0.15 && !(d.y > 0.4 && d.z < -0.12) /* a mao na aljava, atras do ombro */ ? run + 1 : 0; *long_ = si_max(*long_, run * c->dur / (c->n - 1)); }
        const double f = n ? (double)bad / c->n : 0; if (f > *often) { *often = f; *over = most; *side = s ? 'R' : 'L'; } }
}
/* com o ombro e a mao no lugar, o cotovelo ainda pode girar em volta da linha entre os dois. Escolher esse giro quadro a quadro fazia o braco virar de repente e ir para
 * onde ombro nenhum vai; aqui ele e escolhido para o movimento inteiro: 72 posicoes por quadro, e o caminho mais barato entre passar do limite, girar depressa e
 * afastar-se de onde a pose pedia */
#define MV_SW 72
/* quanto pesam o umero torcido e o pulso dobrado. Com as duas maos no cabo nao ha um peso bom para todo corpo e todo golpe: mvl_clip experimenta estes, na ordem, ate o movimento caber */
#define MV_MIXES 5
static const double MV_MIX[MV_MIXES][2] = {{0.5, 1.6}, {0, 1.6}, {0.5, 5}, {0, 5}, {0, 15}};
static void mv_swivel(const MvRig *r, const MvHold *h0, MvClip *o, int s) {
    const int n = o->n, N = o->loop ? 2 * (n - 1) : n, a = r->map[s ? SH_RUA : SH_LUA], b = r->map[s ? SH_RLA : SH_LLA], h = r->map[s ? SH_RHAND : SH_LHAND], top = r->spine[r->ns - 1]; const double l1 = si_len(si_sub(r->J[b], r->J[a])), l2 = si_len(si_sub(r->J[h], r->J[b])), dt = o->dur / (n - 1), sg = s ? -1 : 1;
    int planted = 0; if (!h0) for (int i = 0; i < n; i++) planted |= o->f[i].wm[s] == 2;      /* mao que apoia o corpo: ele passa por cima dela, e o cotovelo com ele */
    const SiV r0 = si_sub(r->J[b], r->J[a]), rest = si_unit(r0), Z = {0, 0, -1}; SiQ (*q)[MV_SW] = xalloc((size_t)n, sizeof *q); SiV (*pl)[MV_SW] = xalloc((size_t)n, sizeof *pl); float (*tw)[MV_SW] = xalloc((size_t)n, sizeof *tw), (*own)[MV_SW] = xalloc((size_t)n, sizeof *own), *cost = xalloc(MV_SW * 2, sizeof *cost); uint8_t (*from)[MV_SW] = xalloc((size_t)N, sizeof *from);
    for (int i = 0; i < n; i++) {
        const MvPose *p = &o->f[i]; const SiQ iv = si_qinv(p->D[top]); const SiV t = si_qrot(iv, si_sub(p->tg[s], p->sh[s])), d = si_unit(t), p0 = mv_orth(p->pole[s], d);
        for (int k = 0; k < MV_SW; k++) { const double an = 2 * SI_PI * k / MV_SW, off = (k > MV_SW / 2 ? MV_SW - k : k) * 360.0 / MV_SW; const SiV po = si_qrot(si_qaxis(d, an), p0); SiV e; const SiV u = si_unit(mv_ik(si_v(0, 0, 0), t, l1, l2, po, 0.97, mv_fold(h0), &e)); q[i][k] = mv_align(r0, Z, u, mv_bendside(u, d, po)); pl[i][k] = po; double x[MVQ_N]; mv_armuse(q[i][k], rest, d, sg, x);
            double w = off * off / 4900.0; if (h0 && h0->hands == 2 && p->two > 0.5) x[MVQ_CROSS] -= 35 * x[MVQ_SNAP];      /* as duas maos no cabo: a de tras vai onde ele esta; o que passar do ombro, fit.c acerta */ for (int e2 = 0; e2 < MVQ_SNAP; e2++) { const double z = si_max(0, x[e2] - MVQ_LIM[e2] + 6) / 12.0; w += 3 * z * z; } { const double um = x[MVQ_TWIST] / 75; w += MV_MIX[h0 ? h0->mix : 0][0] * um * um; }      /* sem osso de torcao, umero torcido estraga a pele do ombro */
            { double at; const SiV E = si_add(p->sh[s], si_qrot(p->D[top], si_mul(u, l1))), K = p->P[h]; const double z = mvg_inpos(r, p, s, E, K, K, 2, &at, NULL); w += 2.0 * si_min(z / 0.02, 6) * si_min(z / 0.02, 6); }      /* o cotovelo nao entra na roupa */
            if (p->dead > 0 && p->low) { const double up = p->sh[s].y + si_qrot(p->D[top], si_mul(u, l1)).y - 0.07, near = si_clamp((0.24 * r->H - p->sh[s].y) / (0.08 * r->H), 0, 1); if (up > 0) w += 2.5 * p->dead * near * si_min(up / 0.08, 3) * si_min(up / 0.08, 3); }      /* sem vida o cotovelo nao fica em pe */
            if (p->wm[s]) { const SiV fo = si_unit(si_sub(e, si_mul(u, l1))), pf = mv_bendside(fo, d, po); SiV hd, th; if (p->wm[s] == 1 && h0) mv_wield(h0, fo, pf, p->wd[s], &hd, &th); else { hd = si_qrot(p->wq[s], r->hd[s]); th = si_qrot(p->wq[s], r->th[s]); } double an[3]; double z = mv_wrist(s, fo, pf, &hd, &th, 0, p->hook[s] ? -1 : h0 && (h0->level || h0->str == 2) ? 12 : h0 && h0->tilt >= 30 ? 10 : 0, an, 0); tw[i][k] = (float)an[0]; if (p->wm[s] == 1 && h0) { const double g = (acos(si_clamp(si_dot(fo, p->wd[s]), -1, 1)) / MV_DG - (90 - h0->tilt)), lo = h0->tilt >= 30 ? -48 : -38, y = g < lo ? g - lo : g > 22 ? g - 22 : 0; z += y * y / 144; } w += MV_MIX[h0 ? h0->mix : 0][1] * si_min(z, 25); }
            { const double in = mv_inward(u, d, sg) / 0.20, side = si_max(0, -sg * po.x - 0.10) * si_len(si_sub(u, si_mul(d, si_dot(u, d)))); w += (p->low || planted ? 0 : 1) * (1 - p->dead) * (1 - 0.85 * si_clamp((d.y - 0.4) / 0.35, 0, 1)) * (h0 && (h0->str || h0->level) ? (h0->str == 2 ? 0 : 0.1) : h0 && h0->hands == 2 ? 0.12 : p->wm[s] == 2 ? 0 : 1) * (5 * in * in + 14 * side * side); }      /* o cotovelo fica do lado do ombro: para dentro, so quando a mao cruza o peito */
            { const double hi = u.y - si_max(0.10, d.y + 0.35); if (hi > 0) w += hi * hi * 14; }      /* cotovelo de asa, mais alto que a mao e o ombro pedem */
            own[i][k] = (float)(!o->loop && (i < 2 || i > n - 3) ? 10 * w : w); /* as pontas sao a pose de guarda: o braco chega nela como a pose inteira pede */ } }
    float *c0 = cost, *c1 = cost + MV_SW; for (int k = 0; k < MV_SW; k++) c0[k] = own[0][k];
    for (int i = 1; i < N; i++) { const int f = o->loop ? i % (n - 1) : i, g = o->loop ? (i - 1) % (n - 1) : i - 1; for (int k = 0; k < MV_SW; k++) { double best = 1e30; int at = 0; for (int j = 0; j < MV_SW; j++) { const SiQ x = q[g][j], y = q[f][k]; const double dq = si_min(1, fabs(x.x * y.x + x.y * y.y + x.z * y.z + x.w * y.w)), v = 2 * sqrt(2 * (1 - dq)) / MV_DG / dt / 700, a = fabs(tw[f][k] - tw[g][j]) / dt / 1100, w = c0[j] + v * v * 0.5 + (v > 1.7 ? 60.0 * (v - 1.7) * (v - 1.7) : 0) + 0.25 * a * a + (a > 1.2 ? 8 * (a - 1.2) * (a - 1.2) : 0); if (w < best) { best = w; at = j; } } c1[k] = (float)(best + own[f][k]); from[i][k] = (uint8_t)at; } float *z = c0; c0 = c1; c1 = z; }
    int k = 0; for (int j = 1; j < MV_SW; j++) if (c0[j] < c0[k]) k = j; int *way = xalloc((size_t)N, sizeof *way); for (int i = N - 1; i >= 0; i--) { way[i] = k; if (i) k = from[i][k]; }
    for (int i = 0; i < n; i++) { const int at = o->loop ? (i % (n - 1)) + (i % (n - 1) < (n - 1) / 2 ? n - 1 : 0) : i; o->f[i].pole[s] = pl[o->loop ? i % (n - 1) : i][way[at]]; }
    /* as 72 posicoes deixam degraus: alisa em 5 quadros */
    SiV *sm = xalloc((size_t)n, sizeof *sm); for (int i = 0; i < n; i++) { SiV v = {0, 0, 0}; for (int e = -2; e <= 2; e++) { int j = i + e; if (o->loop) j = (j + 2 * (n - 1)) % (n - 1); else j = j < 0 ? 0 : j > n - 1 ? n - 1 : j; v = si_add(v, si_mul(o->f[j].pole[s], (3 - abs(e)) * si_clamp(2 * si_dot(o->f[j].pole[s], o->f[i].pole[s]) - 1, 0, 1))); } sm[i] = si_len(v) > 1e-3 ? si_unit(v) : o->f[i].pole[s]; }
    for (int i = 0; i < n; i++) { o->f[i].pole[s] = sm[i]; o->f[i].poled |= (char)(1 << s); } free(sm); free(way); free(from); free(cost); free(own); free(tw); free(pl); free(q);
}
/* "side": o mesmo movimento virado para um lado (90: esquerda). O corpo gira depressa no comeco, faz tudo virado e volta a olhar para onde olhava; o caminho ja sai de lado */
static void mv_aside(const MvRig *r, const SiBone *B, MvClip *o, double side) {
    const SiQ way = si_qaxis(si_v(0, 1, 0), side * MV_DG); for (int i = 0; i < o->n; i++) {
        MvPose *p = &o->f[i]; const double t = (double)i / (o->n - 1), a = si_clamp((t - 0.01) / 0.17, 0, 1), z = si_clamp((t - 0.74) / 0.24, 0, 1), w = a * a * (3 - 2 * a) * (1 - z * z * (3 - 2 * z)); const SiQ q = si_qaxis(si_v(0, 1, 0), side * w * MV_DG);
        const SiV g = si_v(p->go[0], 0, p->go[1]), g2 = si_qrot(way, g); for (int b = 0; b < r->nb; b++) if (B[b].parent >= 0 || p->on[b] || b == r->map[SH_HIPS]) p->D[b] = si_qnorm(si_qmul(q, p->D[b])); p->hip = si_add(g2, si_qrot(q, si_sub(p->hip, g))); p->go[0] = g2.x; p->go[1] = g2.z; mv_walk(r, B, p); }
}
/* ---- o corpo entre as chaves ---- as chaves de um movimento mudam todos os controles no mesmo instante e param juntas, e isso e que faz boneco. Aqui cada parte tem
 * massa: vira uma mola amortecida que persegue a curva escrita, com o atraso dela descontado. A bacia sai antes, o peito vem depois, a cabeca e as maos por ultimo; o que
 * para, passa um pouco e volta. Num golpe a curva escrita manda na hora do impacto, e o embalo aparece logo depois. Pernas, chao, corda e dedos ficam como escritos */
static const struct { int at, n; double hz, damp, lead; } MV_MASS[] = {      /* lead: segundos a frente (+) ou atras (-) do que foi escrito */
    {MV_PELVIS, 3, 4.2, 0.78, 0.030}, {MV_CHEST, 3, 3.4, 0.62, -0.012}, {MV_HEAD, 3, 3.6, 0.72, -0.020}, {MV_HAND, 6, 4.0, 0.62, -0.024}, {MV_REACH, 6, 4.2, 0.62, -0.020}, {MV_ELBOW, 2, 3.4, 0.70, -0.030}, {MV_PALM, 2, 3.6, 0.66, -0.040}, {MV_BLADE, 2, 4.2, 0.58, -0.016}, {MV_ANKLE, 2, 5.0, 0.60, -0.024}};
static void mv_mass(const MvBook *b, const MvRig *r, const MvMove *m, int n, double dt, double (*c)[MV_NC]) {
    double hit[MV_MAXK]; int nh = 0; for (int q = 0; q < MV_NC; q++) for (int k = 0; k < m->nk[q]; k++) if (m->k[q][k].hit == 1) { int had = 0; for (int e = 0; e < nh; e++) had |= fabs(hit[e] - m->k[q][k].t) < 0.02; if (!had && nh < MV_MAXK) hit[nh++] = m->k[q][k].t; }
    const double dur = (n - 1) * dt; const int sub = 4, turns = m->loop ? 3 : 1; double *x = xalloc((size_t)n, sizeof *x);
    for (size_t g = 0; g < sizeof MV_MASS / sizeof *MV_MASS; g++) for (int q = MV_MASS[g].at; q < MV_MASS[g].at + MV_MASS[g].n; q++) { if (m->nk[q] < 2 || (m->loop && m->dur / m->nk[q] < 0.13)) continue;      /* tremor e rajada sao mais rapidos que a mola: ficam como escritos */
        const double w = 2 * SI_PI * MV_MASS[g].hz, z = MV_MASS[g].damp, lead = 2 * z / w + MV_MASS[g].lead, h = dt / sub; double p = c[0][q], v = 0;
        for (int u = 0; u < turns; u++) for (int i = 0; i < n; i++) { if (i || (u && m->loop)) x[i] = p; else x[i] = p; if (i + 1 < n) for (int e = 0; e < sub; e++) { double t = i * dt + e * h + lead; if (m->loop) t -= dur * floor(t / dur); const double a = w * w * (mv_curve(m->k[q], m->nk[q], t, m->dur, m->loop) - p) - 2 * z * w * v; v += a * h; p += v * h; } }
        if (m->loop) x[n - 1] = x[0]; else { const double miss = c[n - 1][q] - x[n - 1], T = si_min(0.3, 0.5 * dur); for (int i = 0; i < n; i++) { const double f = si_clamp((i * dt - (dur - T)) / T, 0, 1); x[i] += miss * f * f * (3 - 2 * f); } }
        for (int i = 0; i < n; i++) { double k = 1; for (int e = 0; e < nh; e++) { const double d = i * dt - hit[e], y = d < 0 ? si_clamp(-d / 0.10, 0, 1) : si_clamp((d - 0.02) / 0.10, 0, 1); k = si_min(k, y * y * (3 - 2 * y)); } if (MV_MASS[g].at == MV_PELVIS) k = 0.5 + 0.5 * k; c[i][q] += k * (x[i] - c[i][q]); } }
    free(x); (void)b; (void)r;
}
/* quem fica parado respira, balanca de leve sobre os pes e nunca segura as maos no mesmo lugar: ondas lentas, com um numero inteiro de voltas no ciclo */
static void mv_breathe(const MvMove *m, int n, double dt, double (*c)[MV_NC]) {
    const double dur = (n - 1) * dt; if (!m->loop || m->hasgait || dur < 1.5 || m->speed > 0) return; double busy = 0; for (int s = 0; s < 2; s++) for (int k = 0; k < 3; k++) { double lo = 1e9, hi = -1e9; for (int i = 0; i < n; i++) { const double x = c[i][MV_HAND + 3 * s + k] + c[i][MV_REACH + 3 * s + k]; lo = si_min(lo, x); hi = si_max(hi, x); } busy = si_max(busy, hi - lo); }
    const double a = si_clamp(1.2 - 4 * busy, 0, 1) * (m->rest ? 0.4 : m->hold[0] ? 1.7 : 1); /* em guarda, com arma na mao, o corpo nunca assenta */ if (a <= 0) return; const int k = (int)si_max(1, floor(dur / 3.4 + 0.5)), k2 = (int)si_max(1, floor(dur / 5.5 + 0.5)); 
    for (int i = 0; i < n; i++) { const double t = 2 * SI_PI * i / (n - 1), br = sin(k * t) - 0.25 * sin(2 * k * t), sw = sin(k2 * t + 0.9), s2 = sin((k2 + 1) * t + 2.1); double *o = c[i];
        o[MV_CHEST + 1] -= 0.9 * a * br; o[MV_CHEST] += 0.7 * a * s2; o[MV_CHEST + 2] -= 0.5 * a * sw; o[MV_PELVIS + 2] += 0.4 * a * sw; o[MV_PELVIS] += 0.5 * a * sw; if (!m->rest) { o[MV_HIP] += 0.007 * a * sw; o[MV_HIP + 2] += 0.005 * a * s2; o[MV_HIP + 1] -= 0.0015 * a * (1 + br); } o[MV_HEAD] += 1.2 * a * s2; o[MV_HEAD + 1] += 0.7 * a * sin(k * t - 0.7);
        for (int s = 0; s < 2; s++) { const double p = s ? 1.7 : 0; for (int e = 0; e < 2; e++) { double *q = o + (e ? MV_REACH : MV_HAND) + 3 * s; q[1] += a * (0.007 * sin(k * t - 0.5) + 0.004 * sin(k2 * t + p)); q[2] += a * 0.006 * sin((k2 + 1) * t + p + 0.6); if (!strcmp(m->group, "stance") && !m->hold[0]) { const double g = 2 * k * t + (s ? SI_PI : 0); q[2] += 0.045 * sin(g); q[1] += 0.030 * sin(g - 0.9); } q[0] += a * 0.004 * sin(k2 * t + 2 * p + 1); } } }
}
/* a mao solta vem depois do braco: ombro, cotovelo, pulso, dedos. O punho escrito saia preso ao antebraco e os dedos numa pose so, e o braco era um pau que so mexia no ombro.
 * Aqui a mao fica para tras quando o corpo anda (o cotovelo cede), o pulso dobra contra o giro do antebraco e os dedos vem por ultimo; tudo volta por molas, e no golpe e nas pontas vale o escrito */
static void mv_trail(const MvRig *r, const MvMove *m, int n, double dt, double (*c)[MV_NC], MvPose *f) {
    double hit[MV_MAXK]; int nh = 0; for (int q = 0; q < MV_NC; q++) for (int k = 0; k < m->nk[q]; k++) if (m->k[q][k].hit == 1 && nh < MV_MAXK) hit[nh++] = m->k[q][k].t;
    const int N = m->loop ? n - 1 : n, turns = m->loop ? 3 : 1, sub = 4; const double h = dt / sub, dur = (n - 1) * dt; if (N < 5) return; SiV *a = xalloc((size_t)n, sizeof *a), *w = xalloc((size_t)n, sizeof *w), *g = xalloc((size_t)n, sizeof *g);
    #define MV_AT(i_) (m->loop ? ((i_) % N + N) % N : (i_) < 0 ? 0 : (i_) > n - 1 ? n - 1 : (i_))
    const int st = si_max(1, floor(0.034 / dt + 0.5)); const double ds = st * dt;
    for (int s = 0; s < 2; s++) { const int sj = r->map[s ? SH_RUA : SH_LUA], e = r->map[s ? SH_RLA : SH_LLA], hb = r->map[s ? SH_RHAND : SH_LHAND];
        for (int i = 0; i < n; i++) { const MvPose *p = &f[MV_AT(i - st)], *q = &f[MV_AT(i)], *z = &f[MV_AT(i + st)]; a[i] = si_mul(si_add(si_sub(p->P[sj], si_mul(q->P[sj], 2)), z->P[sj]), 1 / (ds * ds)); const SiV f0 = si_unit(si_sub(p->P[hb], p->P[e])), f1 = si_unit(si_sub(z->P[hb], z->P[e])); w[i] = si_mul(si_cross(f0, f1), 1 / (2 * ds)); if (m->fly[1] > m->fly[0] && i * dt > m->fly[0] - 0.05 && i * dt < m->fly[1] + 0.05) a[i] = si_v(0, 0, 0); }
        for (int i = 0; i < n; i++) g[i] = si_mul(si_sub(w[MV_AT(i + 1)], w[MV_AT(i - 1)]), 1 / (2 * dt));
        double *turn = xalloc((size_t)n, sizeof *turn), b0 = 1e9, b1 = -1e9; const int top = r->spine[r->ns - 1]; for (int i = 0; i < n; i++) { const MvPose *p = &f[MV_AT(i - st)], *q = &f[i], *z = &f[MV_AT(i + st)]; const SiV d0 = si_unit(si_qrot(si_qinv(p->D[top]), si_sub(p->P[hb], p->P[sj]))), d1 = si_unit(si_qrot(si_qinv(z->D[top]), si_sub(z->P[hb], z->P[sj]))); turn[i] = tanh(si_len(si_cross(d0, d1)) / (2 * ds) / 3); const double b = acos(si_clamp(si_dot(si_unit(si_sub(q->P[e], q->P[sj])), si_unit(si_sub(q->P[hb], q->P[e]))), -1, 1)) / MV_DG; b0 = si_min(b0, b); b1 = si_max(b1, b); }
        const double stiff = m->hasgait ? 0 : si_clamp((45 - (b1 - b0)) / 20, 0, 1);      /* a mao que gira em volta do ombro sempre a mesma distancia deixava o cotovelo parado: no meio do caminho ele dobra, no fim abre */
        SiV x = {0, 0, 0}, v = {0, 0, 0}, y = {0, 0, 0}, u = {0, 0, 0}; double cu = 0, cv = 0;
        for (int t = 0; t < turns; t++) for (int i = 0; i < N; i++) { MvPose *p = &f[i]; const SiQ D = p->D[hb]; const SiV hd = si_qrot(D, r->hd[s]), th = si_qrot(D, r->th[s]), pn = si_qrot(D, r->pn[s]);
            double k = 1; for (int b = 0; b < nh; b++) { const double d = i * dt - hit[b], z = d < 0 ? si_clamp((-d - 0.02) / 0.10, 0, 1) : si_clamp((d - 0.02) / 0.10, 0, 1); k = si_min(k, z); } if (!m->loop) k = si_min(k, si_clamp(si_min(i, n - 1 - i) * dt / si_min(0.16, 0.3 * dur), 0, 1)); k = k * k * (3 - 2 * k) * (1 - si_clamp(c[i][MV_FLOOR + s] * 4, 0, 1)) * (m->rest ? (1 - p->dead) * si_clamp((p->P[hb].y / r->H - 0.12) / 0.10, 0, 1) : 1) * (m->firm ? 0 : 1); const double fist = si_clamp((c[i][MV_GRIP + s] - 0.6) / 0.3, 0, 1);
            { const double l = si_len(x), M = 0.075 * r->H / 1.75; const double by = si_min(si_len(si_sub(p->P[hb], p->P[r->map[s ? SH_LHAND : SH_RHAND]])), 1.2 * si_len(si_sub(p->P[hb], p->P[r->map[SH_HEAD]]))) / r->H, near = si_clamp((by - 0.10) / 0.08, 0, 1);      /* perto da outra mao ou do rosto a mao tem onde estar */ p->sway[s] = p->wm[s] || m->rest ? si_v(0, 0, 0) : si_add(si_mul(x, l > 1e-6 ? k * near * M * tanh(l / M) / l : 0), si_mul(si_sub(p->tg[s], p->sh[s]), -0.17 * stiff * k * near * 0.25 * (turn[MV_AT(i - 1)] + 2 * turn[i] + turn[MV_AT(i + 1)]))); }
            { const double fx = si_dot(y, si_cross(hd, pn)), dv = si_dot(y, si_cross(hd, th)), F = 0.55 * (1 - 0.6 * fist), V = 0.26 * (1 - 0.6 * fist); p->flick[s][0] = k * F * tanh(fx / F); p->flick[s][1] = k * V * tanh(0.7 * dv / V); }
            { const double idle = (fist > 0.5 ? 0.05 : 0.07) * si_clamp((dur - 0.8) / 0.8, 0, 1) * (m->loop ? sin(2 * SI_PI * si_max(1, floor(dur / 2.6 + 0.5)) * i / N + (s ? 2.1 : 0.4)) : 0); p->curl[s] = p->wm[s] ? 0 : k * (si_clamp(cu, -0.22, 0.30) * (1 - 0.7 * fist) + idle - 0.05 * fist * (m->loop != 0)); if (c[i][MV_GRIP + s] + p->curl[s] < 0.04) p->curl[s] = 0.04 - c[i][MV_GRIP + s]; }
            for (int b = 0; b < sub; b++) { const double wa = 2 * SI_PI * 2.3, wy = 2 * SI_PI * 3.4, wc = 2 * SI_PI * 4; const SiV A = si_sub(si_add(si_mul(x, -wa * wa), si_mul(v, -2 * 0.55 * wa)), si_mul(a[i], 0.55)); v = si_add(v, si_mul(A, h)); x = si_add(x, si_mul(v, h));
                const SiV B = si_sub(si_add(si_mul(si_add(y, si_mul(w[i], 0.050)), -wy * wy), si_mul(u, -2 * 0.6 * wy)), si_mul(g[i], 0.45)); u = si_add(u, si_mul(B, h)); y = si_add(y, si_mul(u, h)); const double C = wc * wc * (0.45 * si_dot(y, si_cross(hd, pn)) - cu) - 2 * 0.6 * wc * cv; cv += C * h; cu += cv * h; } }
        if (m->loop) { f[n - 1].sway[s] = f[0].sway[s]; for (int b = 0; b < 2; b++) f[n - 1].flick[s][b] = f[0].flick[s][b]; f[n - 1].curl[s] = f[0].curl[s]; } free(turn); }
    #undef MV_AT
    free(a); free(w); free(g);
}
/* ---- escrito em controles -> poses, com a queda livre e o equilibrio ---- */
static int mv_down(const double *c, int s) { return c[MV_AIR + s] < 0.35 && c[MV_FOOT + 3 * s + 1] < 0.012; }
static void mv_code(const MvBook *b, const MvRig *r, const SiBone *B, const MvMove *m, const MvHold *h, MvClip *o) {
    const int n = m->hasgait ? 2 * (int)si_clamp(floor(m->dur * MV_FPS + 0.5), 4, MV_MAXF / 2 - 1) + 1 /* 60 por segundo e par: o meio do ciclo cai num quadro e as duas pernas saem iguais */ : (int)si_clamp(floor(m->dur * MV_FPS + 0.5) + 1, 2, MV_MAXF); memset(o, 0, sizeof *o); o->n = n; o->loop = m->loop; o->dur = m->dur; o->src = 'c'; o->f = xalloc((size_t)n, sizeof *o->f); double (*c)[MV_NC] = xalloc((size_t)n, sizeof *c); const double dt = m->dur / (n - 1), G = 9.81;
    for (int i = 0; i < n; i++) mv_eval(b, r, m, m->loop && i == n - 1 ? 0 : i * dt, c[i]);
    if (!m->hasgait) { mv_mass(b, r, m, n, dt, c); mv_breathe(m, n, dt, c); }
    for (int i = 0; i < n; i++) { o->f[i].gait = (char)m->hasgait; o->f[i].low = (char)m->rest; mv_solve(r, B, c[i], h, &o->f[i]); }
    if (m->rest) { if (!m->loop) mvg_lay(r, B, h, n, dt, c, o->f); mvg_rest(r, B, h, n, c, o->f); }
    /* passada: o quadril inteiro desce o que a perna mais esticada pede. Ceder so nos quadros em que falta perna daria um tranco a cada passo */
    if (m->hasgait) { double dr = 0; for (int i = 0; i < n; i++) dr = si_max(dr, o->f[i].drop); for (int i = 0; i < n; i++) { c[i][MV_HIP + 1] -= dr / r->L; mv_solve(r, B, c[i], h, &o->f[i]); } }
    SiV *cm = xalloc((size_t)n, sizeof *cm);
    /* no ar: o centro de massa segue a parabola entre a saida e a chegada, e anda sem mudar de velocidade */
    if (m->fly[1] > m->fly[0]) { const double ta = m->fly[0], tb = m->fly[1]; for (int it = 0; it < 3; it++) { for (int i = 0; i < n; i++) cm[i] = mv_com(r, &o->f[i]); const int a = (int)ceil(ta / dt - 1e-6), z = (int)floor(tb / dt + 1e-6); if (z - a < 2 || z >= n) break; const double T = (z - a) * dt, y0 = cm[a].y, y1 = cm[z].y, v = (y1 - y0) / T + G * T / 2; double top = 0;
            for (int i = a; i <= z; i++) { const double t = (i - a) * dt, y = y0 + v * t - G * t * t / 2, f = (double)(i - a) / (z - a); c[i][MV_HIP + 1] += (y - cm[i].y) / r->L; c[i][MV_HIP] += (cm[a].x + (cm[z].x - cm[a].x) * f - cm[i].x) / r->L; c[i][MV_HIP + 2] += (cm[a].z + (cm[z].z - cm[a].z) * f - cm[i].z) / r->L; top = si_max(top, y - y0); mv_solve(r, B, c[i], h, &o->f[i]); } o->fall = top; } }
    if (m->rest) { mvg_rest(r, B, h, n, c, o->f); mvg_limp(r, B, h, n, dt, c, o->f); }
    /* em pe: o ponto de apoio (centro de massa menos a aceleracao) tem de cair na area dos pes; o quadril cede ate caber */
    double last = 1e9; double (*was)[2] = xalloc((size_t)n, sizeof *was); for (int i = 0; i < n; i++) { was[i][0] = c[i][MV_HIP]; was[i][1] = c[i][MV_HIP + 2]; }
    if (!m->hasgait) for (int it = 0; it < 5; it++) {
        for (int i = 0; i < n; i++) cm[i] = mv_com(r, &o->f[i]); double *ex = xalloc((size_t)n * 2, sizeof *ex); double worst = 0;
        for (int i = 0; i < n; i++) {
            const double t = i * dt; if (m->fly[1] > m->fly[0] && t > m->fly[0] - 0.08 && t < m->fly[1] + 0.08) continue; const int w = 3, a = i - w < 0 ? 0 : i - w, z = i + w > n - 1 ? n - 1 : i + w; double ax = 0, az = 0; if (z - i == i - a && z > i) { const double q = (z - i) * dt * (z - i) * dt; ax = (cm[a].x + cm[z].x - 2 * cm[i].x) / q; az = (cm[a].z + cm[z].z - 2 * cm[i].z) / q; }
            const double k = si_max(0.3, cm[i].y) / G, px = cm[i].x - si_clamp(0.7 * k * ax, -0.10, 0.10), pz = cm[i].z - si_clamp(0.7 * k * az, -0.10, 0.10);      /* a aceleracao so conta ate 10 cm: alem disso a conta alimenta a si mesma */ SiV pt[8]; int np = 0; for (int s = 0; s < 2; s++) { if (mv_down(c[i], s)) { const SiV an = o->f[i].P[r->map[s ? SH_RFOOT : SH_LFOOT]], ba = o->f[i].P[r->map[s ? SH_RTOE : SH_LTOE]]; pt[np++] = ba; if (c[i][MV_TURN + 3 * s + 1] < 12) pt[np++] = si_add(an, si_mul(si_sub(an, ba), 0.25)); else pt[np++] = si_add(ba, si_mul(si_sub(ba, an), 0.35)); } if (c[i][MV_FLOOR + s] > 0.5) pt[np++] = o->f[i].P[r->map[s ? SH_RHAND : SH_LHAND]]; }
            if (!np) continue; double best = 1e9, bx = 0, bz = 0; for (int u = 0; u < np; u++) for (int v = u; v < np; v++) { const double ex2 = pt[v].x - pt[u].x, ez2 = pt[v].z - pt[u].z, l2 = ex2 * ex2 + ez2 * ez2, f = l2 > 1e-9 ? si_clamp(((px - pt[u].x) * ex2 + (pz - pt[u].z) * ez2) / l2, 0, 1) : 0, qx = pt[u].x + f * ex2, qz = pt[u].z + f * ez2, d = hypot(px - qx, pz - qz); if (d < best) { best = d; bx = qx; bz = qz; } }
            const double free_ = 0.07; if (best > free_) { ex[2 * i] = (bx - px) * (1 - free_ / best); ex[2 * i + 1] = (bz - pz) * (1 - free_ / best); worst = si_max(worst, best - free_); }
        }
        o->zmp = worst; if (worst < 0.01 || m->keep || worst > last * 1.02) { free(ex); break; } last = worst;
        for (int i = 0; i < n; i++) { double sx = 0, sz = 0, sw = 0; for (int e = -6; e <= 6; e++) { int q = i + e; if (m->loop) q = ((q % (n - 1)) + n - 1) % (n - 1); if (q < 0 || q >= n) continue; const double w = 1 + cos(SI_PI * e / 7.0); sx += w * ex[2 * q]; sz += w * ex[2 * q + 1]; sw += w; } double edge = 1; if (!m->loop) edge = si_min(1, si_min(i, n - 1 - i) / 4.0); if (m->fly[1] > m->fly[0] && i * dt >= m->fly[0] && i * dt <= m->fly[1]) edge = 0; c[i][MV_HIP] += 0.55 * edge * sx / sw / r->L; c[i][MV_HIP + 2] += 0.55 * edge * sz / sw / r->L; for (int k = 0; k < 2; k++) c[i][MV_HIP + 2 * k] = si_clamp(c[i][MV_HIP + 2 * k], was[i][k] - 0.14, was[i][k] + 0.14); mv_solve(r, B, c[i], h, &o->f[i]); }
        free(ex);
    }
    if (!m->rest && !m->hasgait) mvg_over(r, B, h, n, m->loop, c, o->f);
    if (!m->hasgait || !(m->g.arms > 0) || h) { const int first = h ? h->hand : 1; for (int e = 0; e < 2; e++) { mv_swivel(r, h, o, e ? !first : first); for (int i = 0; i < n; i++) mv_solve(r, B, c[i], h, &o->f[i]); } }      /* a outra mao pode seguir a arma: vem depois */
    mv_trail(r, m, n, dt, c, o->f); for (int i = 0; i < n; i++) mv_solve(r, B, c[i], h, &o->f[i]);
    if (mvg_clear(r, B, h, n, m->loop, c, o->f, 0)) for (int e = 0; e < 2; e++) mv_swivel(r, h, o, e), ({ for (int i = 0; i < n; i++) mv_solve(r, B, c[i], h, &o->f[i]); });
    mvg_calm(r, B, h, n, dt, m->loop, c, o->f);
    if (h && h->hands == 2) { const int first = h->hand; for (int it = 0; it < 2; it++) { for (int e = 0; e < 2; e++) { mv_swivel(r, h, o, e ? !first : first); for (int i = 0; i < n; i++) { MvPose *f = o->f; f[i].ov = i ? 3 : 1; if (i) { f[i].tw[0] = f[i - 1].tw[0]; f[i].tw[1] = f[i - 1].tw[1]; f[i].away[0] = f[i - 1].away[0]; f[i].away[1] = f[i - 1].away[1]; } mv_solve(r, B, c[i], h, &f[i]); f[i].ov = 0; } } } }      /* a palma acalmada muda onde o punho fica: o cotovelo e escolhido de novo, com as palmas presas */
    mvg_clear(r, B, h, n, m->loop, c, o->f, 1); mvg_flop(r, B, h, n, dt, m->loop, c, o->f); mvg_turn(r, B, h, n, dt, m->loop, c, o->f); mvg_meet(r, B, h, n, m->loop, c, o->f);
    if (m->rest) { mvg_lift(r, B, h, n, c, o->f); if (!h) mvg_slack(r, B, n, c, o->f); } if (!m->loop) mvg_cross(r, B, h, n, dt, m->rest, c, o->f); else if (!m->hasgait) mvg_close(r, n, o->f); if (!m->hasgait) mvg_feet(r, B, n, m->loop, m->rest, o->f);
    if (m->side) mv_aside(r, B, o, m->side);
    if (m->hasgait) { o->speed = m->g.v; o->dir = m->g.dir; }
    else if (m->loop && m->speed > 0) o->speed = m->speed;
    free(c); free(cm); free(was);
}

/* ---- biblioteca: um esqueleto de fora, com as animacoes dele ---- */
typedef struct { SiModel m; MvRig r; int ok; char file[1100]; } MvLib;
static const SiClip *mv_libclip(const MvLib *l, int n, const char *name, const MvLib **at) { for (int i = 0; i < n; i++) for (int k = 0; k < l[i].m.nc && l[i].ok; k++) if (!strcasecmp(l[i].m.C[k].name, name)) { *at = &l[i]; return &l[i].m.C[k]; } return NULL; }
static int mv_par(const MvRig *r, int b) { static const int K[][2] = {{SH_LUL, SH_LLL}, {SH_LLL, SH_LFOOT}, {SH_RUL, SH_RLL}, {SH_RLL, SH_RFOOT}, {SH_LUA, SH_LLA}, {SH_LLA, SH_LHAND}, {SH_RUA, SH_RLA}, {SH_RLA, SH_RHAND}}; for (int i = 0; i < 8; i++) if (K[i][0] == b) return r->map[K[i][1]]; return -1; }
static void mv_fixfeet(const MvRig *r, const SiBone *B, MvClip *o, int moving);
static void mv_retarget(const MvRig *r, const SiBone *B, const MvLib *l, const SiClip *k, const MvMove *m, MvClip *o) {
    const MvRig *s = &l->r; const double t0 = m->lib1 > m->lib0 ? m->lib0 : 0, t1 = m->lib1 > m->lib0 ? si_min(m->lib1, k->dur) : k->dur, ks = r->L / s->L, rate = m->dur > 0 ? (t1 - t0) / m->dur : 1; memset(o, 0, sizeof *o); o->dur = (t1 - t0) / rate; o->loop = m->loop; o->src = 'l'; o->n = (int)si_clamp(floor(o->dur * MV_FPS + 0.5) + 1, 2, MV_MAXF); o->f = xalloc((size_t)o->n, sizeof *o->f);
    SiM *N = xalloc((size_t)s->nb, sizeof *N); SiQ *S = xalloc((size_t)s->nb, sizeof *S), fit[SH_N], fm[2]; SiQ fa[2][5][3];
    for (int b = 0; b < SH_N; b++) { fit[b] = (SiQ){0, 0, 0, 1}; const int c = mv_par(r, b), d = mv_par(s, b); if (c < 0 || d < 0) continue; const SiV z = b >= SH_LUL ? si_v(0, 0, 1) : si_v(0, 0, -1); fit[b] = mv_align(si_sub(r->J[c], r->J[r->map[b]]), z, si_sub(s->J[d], s->J[s->map[b]]), z); }
    const SiQ trunk = si_qarc(si_sub(r->J[r->nn ? r->neck[0] : r->map[SH_HEAD]], r->J[r->map[SH_HIPS]]), si_sub(s->J[s->nn ? s->neck[0] : s->map[SH_HEAD]], s->J[s->map[SH_HIPS]]));      /* a coluna em repouso tem outra inclinacao em cada boneco */
    for (int e = 0; e < 2; e++) { fit[e ? SH_RHAND : SH_LHAND] = mv_align(r->hd[e], r->th[e], s->hd[e], s->th[e]); fm[e] = fit[e ? SH_RHAND : SH_LHAND]; for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) { const int a = r->fin[e][f][j], c = s->fin[e][f][j], a2 = j < 2 ? r->fin[e][f][j + 1] : -1, c2 = j < 2 ? s->fin[e][f][j + 1] : -1; if (a < 0 || c < 0) continue; fa[e][f][j] = a2 >= 0 && c2 >= 0 ? mv_align(si_sub(r->J[a2], r->J[a]), r->pn[e], si_sub(s->J[c2], s->J[c]), s->pn[e]) : j ? fa[e][f][j - 1] : fm[e]; } }
    for (int i = 0; i < o->n; i++) {
        MvPose *p = &o->f[i]; double t = t0 + i * (o->dur / (o->n - 1)) * rate; si_pose(&l->m, k, t, N); for (int b = 0; b < s->nb; b++) S[b] = si_qmul(si_mrot(&N[b]), si_qinv(s->G[b])); for (int b = 0; b < r->nb; b++) p->D[b] = (SiQ){0, 0, 0, 1};
        for (int b = 0; b < SH_N; b++) if (r->map[b] >= 0 && s->map[b] >= 0) { p->D[r->map[b]] = si_qmul(S[s->map[b]], fit[b]); p->on[r->map[b]] = 1; }
        for (int e = 0; e < 2; e++) for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) if (r->fin[e][f][j] >= 0 && s->fin[e][f][j] >= 0) { p->D[r->fin[e][f][j]] = si_qmul(S[s->fin[e][f][j]], fa[e][f][j]); p->on[r->fin[e][f][j]] = 1; }
        /* coluna e pescoco: a mesma curva, repartida pelos ossos que esta pessoa tem */
        const SiQ hp = S[s->map[SH_HIPS]], top = S[s->spine[s->ns - 1]], hd = S[s->map[SH_HEAD]]; for (int e = 0; e < r->ns; e++) { const double x = (e + 1.0) / r->ns * s->ns; const int a = (int)si_clamp(floor(x), 0, s->ns); const SiQ q0 = a ? S[s->spine[a - 1]] : hp, q1 = a < s->ns ? S[s->spine[a]] : top; p->D[r->spine[e]] = mv_slerp(q0, q1, si_clamp(x - a, 0, 1)); p->on[r->spine[e]] = 1; } p->D[r->spine[r->ns - 1]] = top; for (int e = 0; e < r->ns; e++) p->D[r->spine[e]] = si_qmul(p->D[r->spine[e]], mv_slerp((SiQ){0, 0, 0, 1}, trunk, (e + 1.0) / r->ns)); p->D[r->map[SH_HIPS]] = hp; p->on[r->map[SH_HIPS]] = 1;
        for (int e = 0; e < r->nn; e++) { p->D[r->neck[e]] = s->nn ? mv_slerp(S[s->neck[0]], hd, 0.35 * (e + 1.0) / r->nn) : mv_slerp(top, hd, 0.5); p->on[r->neck[e]] = 1; }
        SiV h = si_sub(si_col(&N[s->map[SH_HIPS]], 3), si_v(0, s->gy, 0)), ms = si_mul(si_add(s->J[s->map[SH_LUL]], s->J[s->map[SH_RUL]]), 0.5), mr = si_mul(si_add(r->J[r->map[SH_LUL]], r->J[r->map[SH_RUL]]), 0.5); SiV hm = si_add(h, si_qrot(hp, si_sub(ms, s->J[s->map[SH_HIPS]]))); hm = si_v(hm.x * ks, (hm.y - s->J[s->map[SH_LFOOT]].y) * ks + r->J[r->map[SH_LFOOT]].y, hm.z * ks); p->hip = si_add(hm, si_qrot(hp, si_sub(r->J[r->map[SH_HIPS]], mr))); p->two = p->armed = 0; mv_walk(r, B, p);
    }
    free(N); free(S); mv_fixfeet(r, B, o, m->loop && m->speed != 0);
}
/* pe apoiado: acha quando a bola do pe esta no chao, mede a velocidade do chao e prende o pe a ela; a perna sai de novo por cinematica inversa */
static void mv_relleg(const MvRig *r, const SiBone *B, MvPose *p, int s, SiV ankle) { const int a = r->map[s ? SH_RUL : SH_LUL], c = r->map[s ? SH_RFOOT : SH_LFOOT], t = r->map[s ? SH_RTOE : SH_LTOE]; SiV cap = si_qrot(p->D[a], si_v(0, 0, 1)); { const SiV d = si_unit(si_sub(p->P[c], p->P[a])), k = si_sub(p->P[r->map[s ? SH_RLL : SH_LLL]], p->P[a]), o = si_sub(k, si_mul(d, si_dot(k, d))); if (si_len(o) > 0.02) cap = o; }      /* joelho muito dobrado: a frente da coxa ja aponta para tras, e o joelho saltava de lado */ const SiQ f = p->D[c], z = p->D[t]; mv_leg(r, p, s, p->P[a], ankle, cap); p->D[c] = f; p->D[t] = z; mv_walk(r, B, p); }
static double mv_solelow(const MvRig *r, const MvPose *p, int s) { const int c = r->map[s ? SH_RFOOT : SH_LFOOT], t = r->map[s ? SH_RTOE : SH_LTOE]; return si_min(p->P[t].y - r->sole[s], p->P[c].y + si_qrot(p->D[c], r->heel[s]).y); }
static void mv_fixfeet(const MvRig *r, const SiBone *B, MvClip *o, int moving) {
    const int n = o->n; const double dt = o->dur / (n - 1); double *y = xalloc((size_t)n * 2, sizeof *y); char *on = xalloc((size_t)n * 2, 1); double low = 1e9; for (int s = 0; s < 2; s++) for (int i = 0; i < n; i++) low = si_min(low, y[2 * i + s] = mv_solelow(r, &o->f[i], s));
    /* contato: sola a menos de 2,5 cm do ponto mais baixo e sem subir */
    double vz = 0, vx = 0, vw = 0; for (int s = 0; s < 2; s++) for (int i = 0; i < n; i++) on[2 * i + s] = y[2 * i + s] < si_max(low, 0) + 0.022 * r->L / 0.85;
    if (moving) { for (int s = 0; s < 2; s++) for (int i = 0; i + 1 < n; i++) if (on[2 * i + s] && on[2 * i + 2 + s]) { const int t = r->map[s ? SH_RTOE : SH_LTOE]; vz += (o->f[i + 1].P[t].z - o->f[i].P[t].z) / dt; vx += (o->f[i + 1].P[t].x - o->f[i].P[t].x) / dt; vw++; } if (vw > 0) { vz /= vw; vx /= vw; } o->speed = hypot(vx, vz); o->dir = atan2(-vx, -vz) / MV_DG; }
    for (int s = 0; s < 2; s++) {
        const int t = r->map[s ? SH_RTOE : SH_LTOE], c = r->map[s ? SH_RFOOT : SH_LFOOT]; SiV *ofs = xalloc((size_t)n, sizeof *ofs); char *has = xalloc((size_t)n, 1);
        for (int i = 0; i < n; i++) if (moving && on[2 * i + s] && i + 1 < n) { const double v = (o->f[i + 1].P[t].z - o->f[i].P[t].z) / dt; if (v * vz < 0) on[2 * i + s] = 0; } if (!moving) for (int i = 0; i + 1 < n; i++) if (on[2 * i + s] && hypot(o->f[i + 1].P[t].x - o->f[i].P[t].x, o->f[i + 1].P[t].z - o->f[i].P[t].z) / dt > 0.35) on[2 * i + s] = 0;
        for (int i = 0; i < n;) { if (!on[2 * i + s]) { i++; continue; } int e = i; while (e + 1 < n && on[2 * (e + 1) + s]) e++; if (e - i >= 1) { double mx = 0, mz = 0; for (int q = i; q <= e; q++) { mx += o->f[q].P[t].x - vx * q * dt; mz += o->f[q].P[t].z - vz * q * dt; } mx /= e - i + 1; mz /= e - i + 1; for (int q = i; q <= e; q++) { const SiV p = o->f[q].P[t]; o->slip = si_max(o->slip, hypot(p.x - vx * q * dt - mx, p.z - vz * q * dt - mz)); ofs[q] = si_v(mx + vx * q * dt - p.x, -si_min(0, y[2 * q + s]) - si_max(0, y[2 * q + s]) * 0.9, mz + vz * q * dt - p.z); has[q] = 1; } } i = e + 1; }
        for (int i = 0; i < n; i++) if (!has[i]) { int a = i, z = i, da, dz; if (o->loop) { for (da = 1; da < n && !has[(i - da + 2 * (n - 1)) % (n - 1)]; da++) {} for (dz = 1; dz < n && !has[(i + dz) % (n - 1)]; dz++) {} a = (i - da + 2 * (n - 1)) % (n - 1); z = (i + dz) % (n - 1); if (da >= n) continue; } else { while (a >= 0 && !has[a]) a--; while (z < n && !has[z]) z++; if (a < 0 && z >= n) continue; da = i - a; dz = z - i; if (a < 0) { a = z; da = 1000; } if (z >= n) { z = a; dz = 1000; } }
            const double f = (double)da / (da + dz), w = f * f * (3 - 2 * f), e = o->loop ? 1 : si_max(si_max(0, 1 - da / 8.0) * (1 - w), si_max(0, 1 - dz / 8.0) * w) > 0 ? 1 : 0.5; ofs[i] = si_mul(si_mix(ofs[a], ofs[z], w), e); if (y[2 * i + s] + ofs[i].y < 0) ofs[i].y = -y[2 * i + s]; }
        if (o->loop) ofs[n - 1] = ofs[0];
        for (int i = 0; i < n; i++) { const SiV a = si_add(o->f[i].P[c], ofs[i]); mv_relleg(r, B, &o->f[i], s, a); } free(ofs); free(has);
    }
    free(y); free(on);
}

/* ---- o jeito de cada pessoa ---- */
typedef struct { double weight, age, energy, female; char mood[12]; double pace, stride, sway, arms, open, stoop, chin, lift, guard; } MvWho;      /* weight: 0 magro, 1 normal, 2 pesado; os outros numeros saem deles */
static const struct { const char *name, *words; double pace, stride, sway, arms, stoop, chin, lift; } MV_MOOD[] = {
    {"calm", "calmo|calma|normal|neutro|tranquilo", 1, 1, 1, 1, 0, 0, 0}, {"happy", "feliz|alegre|animado|contente", 1.07, 1.05, 1.35, 1.25, -4, -4, 0.012}, {"sad", "triste|deprimido|cansado de tudo", 0.80, 0.82, 0.8, 0.45, 9, 20, -0.012}, {"angry", "bravo|raiva|irritado|furioso|zangado", 1.13, 1.08, 0.8, 1.1, 5, 6, 0}, {"tired", "cansado|exausto|sono", 0.78, 0.85, 1.4, 0.6, 11, 12, -0.02},
    {"proud", "orgulhoso|confiante|arrogante|heroi|heroico", 0.95, 1.08, 1.1, 1.1, -7, -7, 0.008}, {"scared", "medo|assustado|nervoso|ansioso", 1.12, 0.78, 0.7, 0.5, 8, -4, -0.02}, {"drunk", "bebado|tonto", 0.82, 0.85, 3.2, 1.2, 4, 8, -0.015}};
static void mv_who(MvWho *w) {
    const double old = si_clamp((w->age - 45) / 40, 0, 1.1), kid = si_clamp((13 - w->age) / 9, 0, 1), fat = si_clamp(w->weight - 1, 0, 1.2); int k = 0; for (size_t i = 0; i < sizeof MV_MOOD / sizeof *MV_MOOD; i++) if (!strcmp(MV_MOOD[i].name, w->mood)) k = (int)i;
    w->pace = MV_MOOD[k].pace * (1 - 0.24 * old) * (1 + 0.12 * kid) * (1 - 0.10 * fat); w->stride = MV_MOOD[k].stride * (1 - 0.30 * old) * (1 - 0.10 * fat); w->sway = MV_MOOD[k].sway * (1 + 0.5 * old + 0.9 * fat + 0.25 * w->female); w->arms = MV_MOOD[k].arms * (1 - 0.35 * old); w->open = 11 * fat + 3 * old - 2 * w->female; w->stoop = MV_MOOD[k].stoop + 15 * old; w->chin = MV_MOOD[k].chin - 9 * old; w->lift = MV_MOOD[k].lift - 0.03 * old; w->guard = 1 - 0.2 * old - 0.12 * fat;
}
/* peso 0..: o que e de cada um entra inteiro ao andar e parado, e so em parte num golpe (a postura muda, a mira nao) */
static void mv_vary(const MvRig *r, const SiBone *B, const MvWho *w, const MvMove *m, MvClip *o) {
    const int loco = !strcmp(m->group, "move") || !strcmp(m->group, "idle"), n = o->n; const double k = loco ? 1 : 0.3, still = o->speed < 0.05; const int *q = r->map; SiQ mean[2][3]; SiV hm = {0, 0, 0}; if (!strcmp(m->group, "floor") || m->rest || m->set[0]) return;
    if (loco && o->loop) { for (int s = 0; s < 2; s++) for (int e = 0; e < 3; e++) { SiQ a = {0, 0, 0, 0}, f0 = {0, 0, 0, 1}; const int b = q[(s ? SH_RUA : SH_LUA) + e]; for (int i = 0; i + 1 < n; i++) { SiQ x = si_qmul(si_qinv(o->f[i].D[r->spine[r->ns - 1]]), o->f[i].D[b]); if (!i) f0 = x; if (x.x * f0.x + x.y * f0.y + x.z * f0.z + x.w * f0.w < 0) { x.x = -x.x; x.y = -x.y; x.z = -x.z; x.w = -x.w; } a.x += x.x; a.y += x.y; a.z += x.z; a.w += x.w; } mean[s][e] = si_qnorm(a); } for (int i = 0; i + 1 < n; i++) hm = si_add(hm, si_mul(o->f[i].hip, 1.0 / (n - 1))); }
    for (int i = 0; i < n; i++) {
        MvPose *p = &o->f[i]; SiV an[2]; for (int s = 0; s < 2; s++) an[s] = p->P[q[s ? SH_RFOOT : SH_LFOOT]]; const SiQ top0 = p->D[r->spine[r->ns - 1]];
        if (loco && o->loop) { p->hip.x = hm.x + (p->hip.x - hm.x) * w->sway; }
        p->hip.y += k * (p->gait ? si_min(w->lift, 0) : w->lift) * r->L; const SiV right = si_qrot(p->D[q[SH_HIPS]], si_v(1, 0, 0)); const double st = k * w->stoop;
        for (int e = 0; e < r->ns; e++) p->D[r->spine[e]] = si_qmul(si_qaxis(right, st * (e + 1.0) / r->ns * MV_DG), p->D[r->spine[e]]);
        for (int e = 0; e < r->nn; e++) p->D[r->neck[e]] = si_qmul(si_qaxis(right, (st + 0.3 * k * w->chin) * MV_DG), p->D[r->neck[e]]); p->D[q[SH_HEAD]] = si_qmul(si_qaxis(right, k * (0.25 * w->stoop + w->chin) * MV_DG), p->D[q[SH_HEAD]]);
        const SiQ up = si_qmul(p->D[r->spine[r->ns - 1]], si_qinv(top0)); const SiV fr = si_qrot(p->D[r->spine[r->ns - 1]], si_v(0, 0, 1)); const int held = p->armed > 0.3 || p->two > 0.3;
        for (int s = 0; s < 2; s++) {
            const double sg = s ? -1 : 1; const int cl = q[s ? SH_RSHO : SH_LSHO]; if (cl >= 0) p->D[cl] = si_qmul(up, p->D[cl]); for (int e = 0; e < 3; e++) { const int b = q[(s ? SH_RUA : SH_LUA) + e]; SiQ x = p->D[b];
                if (loco && o->loop && !held) { const SiQ rel = si_qmul(si_qinv(mean[s][e]), si_qmul(si_qinv(top0), x)), a = mv_slerp((SiQ){0, 0, 0, 1}, rel, si_min(1, w->arms)), z = w->arms > 1 ? si_qmul(a, mv_slerp((SiQ){0, 0, 0, 1}, rel, w->arms - 1)) : a; x = si_qmul(top0, si_qmul(mean[s][e], z)); const double hang = si_clamp(-si_dot(si_qrot(top0, si_v(0, 1, 0)), si_qrot(x, si_unit(si_sub(r->J[q[(s ? SH_RLA : SH_LLA)]], r->J[q[s ? SH_RUA : SH_LUA]])))), 0, 1); x = si_qmul(si_qaxis(fr, sg * w->open * hang * MV_DG), x); }
                const SiQ d = si_qmul(si_qmul(up, x), si_qinv(p->D[b])); p->D[b] = si_qmul(up, x); if (e == 2) for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) if (r->fin[s][f][j] >= 0) p->D[r->fin[s][f][j]] = si_qmul(d, p->D[r->fin[s][f][j]]); } }
        mv_walk(r, B, p); const double sc = o->speed > 0 && o->src == 'l' ? w->stride : 1, wide = loco && !still && o->src == 'l' ? 1 + 0.35 * si_clamp(w->weight - 1, 0, 1) + 0.45 * si_clamp((w->age - 55) / 30, 0, 1) : 1;
        for (int s = 0; s < 2; s++) { SiV a = an[s]; const double rx = p->hip.x; if (loco && (o->speed > 0)) { const double c0 = r->J[q[SH_HIPS]].z; a.z = c0 + (a.z - c0) * sc; a.x = rx * 0 + a.x * wide; a.y = r->J[q[s ? SH_RFOOT : SH_LFOOT]].y + (a.y - r->J[q[s ? SH_RFOOT : SH_LFOOT]].y) * (0.45 + 0.55 * sc); } mv_relleg(r, B, p, s, a); const double low = mv_solelow(r, p, s); if (low < 0) { a.y -= low; mv_relleg(r, B, p, s, a); } }
    }
    if (o->src == 'l') o->speed *= w->stride; const double pace = loco ? w->pace : 1 - 0.5 * (1 - w->pace) * (m->hit != 0); o->dur /= pace; o->speed *= pace;
}
