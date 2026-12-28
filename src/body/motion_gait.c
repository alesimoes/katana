/* ---------- body/motion_gait.c: marchas, voo e as outras animacoes ----------
 * Uma marcha e: a fase em que cada pe toca o chao (Hildebrand 1965), a fracao do ciclo em que ele fica no chao e a
 * velocidade. O resto sai da fisica: a passada vem do numero de Froude Fr = v^2/(g h) (Alexander e Jayes 1983), e o
 * sobe e desce do corpo vem da integral das forcas dos pes, cuja soma em um ciclo da o peso (Alexander 1980).
 * O pe apoiado fica parado no chao; as pernas saem da cinematica inversa. */
#define MO_NPH 360
typedef struct {
    const char *name; double ph[4];      /* toque: humano e ave E, D; quadrupede traseira E, D, dianteira E, D */
    double duty, fr;                     /* fracao de apoio; Froude padrao */
    double a, b;                         /* passada relativa: L/h = a Fr^b */
    double q;                            /* forma da forca: cos(x) - q cos(3x); q > 0 da os dois picos do passo */
    double flex;                         /* flexao da coluna, em graus */
} MoGaitDef;
static const MoGaitDef g_mo_biped[] = {
    {"walk", {0, .5},  .62, .20, 2.3, .30, .40, 0},
    {"run",  {0, .5},  .34, 1.3, 2.3, .30, .00, 0},
    {"hop",  {0, .02}, .45, .60, 1.15, .30, .00, 0},
};
static const MoGaitDef g_mo_quad[] = {
    {"walk",   {0, .50, .25, .75}, .64, .20, 2.4, .34, .30, 0},        /* sequencia lateral, 4 tempos */
    {"trot",   {0, .50, .50, 0},   .42, 1.0, 2.4, .34, .00, 0},        /* pares diagonais, 2 tempos */
    {"pace",   {0, .50, .02, .52}, .44, .90, 2.4, .34, .00, 0},        /* pares laterais */
    {"canter", {0, .28, .32, .60}, .36, 2.5, 1.9, .40, .00, 5},        /* 3 tempos e uma suspensao */
    {"gallop", {0, .13, .42, .56}, .25, 5.0, 1.9, .40, .00, 7},        /* transverso, do cavalo */
    {"gallop", {0, .11, .56, .45}, .24, 4.0, 1.9, .40, .00, 16},       /* rotatorio, de cachorro e gato: duas suspensoes */
};
typedef struct {
    const MoSkel *s; MoGaitDef d; double speed, fr, stride, T, duty, crouch, clear, hr, land, foldh, foldf, shift[2];
    double y[MO_NPH + 1], pit[MO_NPH + 1];        /* altura (m) e inclinacao (rad) do corpo por fase */
} MoGait;

static double mo_smooth(double x) { x = mo_clamp(x, 0, 1); return x * x * x * (x * (6 * x - 15) + 10); }
static double mo_frac(double x) { return x - floor(x); }
static double mo_bump(double u) { return u <= 0 || u >= 1 ? 0 : 16 * u * u * (1 - u) * (1 - u); }
static MoQ mo_rx(double a) { return mo_qaxis(mo_v(1, 0, 0), a); }
static MoQ mo_ry(double a) { return mo_qaxis(mo_v(0, 1, 0), a); }
static MoQ mo_rz(double a) { return mo_qaxis(mo_v(0, 0, 1), a); }
/* reparte uma rotacao (y e x) por uma cadeia de n ossos */
static void mo_chain(MoPose *p, const int *ix, int n, double y, double x) { for (int i = 0; i < n; i++) p->q[ix[i]] = mo_qmul(mo_ry(y / n), mo_rx(x / n)); }
/* forca vertical de um pe na fase q do ciclo, com area 1 no ciclo */
static double mo_grf(double q, double duty, double k) {
    if (q >= duty) return 0;
    const double x = MO_PI * (q / duty - 0.5);
    return (cos(x) - k * cos(3 * x)) / (duty * (2 / MO_PI) * (1 + k / 3));
}
/* integra duas vezes uma aceleracao periodica, tirando as medias: o resultado fecha o ciclo e tem media zero */
static void mo_periodic2(const double *a, double *y, double T) {
    double v[MO_NPH + 1], m = 0, mv = 0, my = 0; const double dt = T / MO_NPH;
    for (int k = 0; k < MO_NPH; k++) m += a[k] / MO_NPH;
    v[0] = 0; for (int k = 0; k < MO_NPH; k++) v[k + 1] = v[k] + ((a[k] + a[(k + 1) % MO_NPH]) / 2 - m) * dt;
    for (int k = 0; k < MO_NPH; k++) mv += v[k] / MO_NPH;
    y[0] = 0; for (int k = 0; k < MO_NPH; k++) y[k + 1] = y[k] + ((v[k] + v[k + 1]) / 2 - mv) * dt;
    for (int k = 0; k < MO_NPH; k++) my += y[k] / MO_NPH;
    for (int k = 0; k <= MO_NPH; k++) y[k] -= my;
}
static double mo_at(const double *y, double ph) { const double x = mo_frac(ph) * MO_NPH; const int k = (int)x < MO_NPH ? (int)x : MO_NPH - 1; return y[k] + (y[k + 1] - y[k]) * (x - k); }
static void mo_gait_body(MoGait *g) {
    const MoSkel *s = g->s; double a[MO_NPH], m[MO_NPH]; const int quad = s->nl == 4;
    const double I = quad ? s->mass * pow(0.48 * s->len, 2) : 1;
    for (int k = 0; k < MO_NPH; k++) {
        double F = 0, M = 0;
        for (int i = 0; i < s->nl; i++) {
            const double w = quad ? (s->leg[i].front ? 0.30 : 0.20) : 0.5, f = w * mo_grf(mo_frac((double)k / MO_NPH - g->d.ph[i]), g->duty, g->d.q);
            F += f; M += quad ? f * (s->leg[i].front ? -0.4 : 0.6) * s->len : 0;       /* peso 60% na frente; + = nariz desce */
        }
        a[k] = MO_G * (F - 1); m[k] = s->mass * MO_G * M / I;
    }
    mo_periodic2(a, g->y, g->T); mo_periodic2(m, g->pit, g->T);
    double top = 0; for (int k = 0; k < MO_NPH; k++) top = fmax(top, fabs(g->pit[k]));
    if (top > 6 * MO_DEG) for (int k = 0; k <= MO_NPH; k++) g->pit[k] *= 6 * MO_DEG / top;      /* a coluna e o pescoco absorvem o resto */
}

/* asa: f = 1 dobrada junto ao corpo, 0 aberta; flap = elevacao; twist = bordo de ataque para baixo */
static void mo_wing(const MoSkel *s, MoPose *p, double f, double flap, double twist) {
    for (int k = 0; k < 2; k++) if (s->wing[k][0] >= 0) {
        const double sd = k ? -1 : 1;
        p->q[s->wing[k][0]] = mo_qmul(mo_rz(sd * (flap * (1 - f) - 70 * MO_DEG * f)), mo_qmul(mo_ry(sd * 72 * MO_DEG * f), mo_rx(twist)));
        p->q[s->wing[k][1]] = mo_qmul(mo_ry(-sd * 148 * MO_DEG * f), mo_rz(sd * 0.25 * flap * (1 - f)));
        p->q[s->wing[k][2]] = mo_qmul(mo_ry(sd * 150 * MO_DEG * f), mo_rz(sd * 0.25 * flap * (1 - f)));
    }
}
/* alvo e angulos do pe i na fase ph, no espaco do personagem (que anda com velocidade v) */
typedef struct { MoV ball; double pitch, toe; int down; } MoFoot;
static MoFoot mo_gait_foot(const MoGait *g, int i, double ph) {
    const MoSkel *s = g->s; const MoLeg *l = &s->leg[i]; const double q = mo_frac(ph - g->d.ph[i]), D = g->duty, sweep = g->speed * g->T * D;
    MoFoot f; f.ball = s->b[l->toe].p; f.down = q < D; f.toe = 0;
    if (s->nl == 4) f.ball.z += g->shift[l->front];
    const double fold = l->front ? g->foldf : g->foldh, hr = l->front ? 0.8 * g->hr : g->hr, ahead = l->plant && g->duty < 0.5 ? 0.42 : 0.5;
    if (f.down) {
        const double t = q / D; f.ball.z += sweep * (ahead - t);
        /* quem pisa com a planta rola do calcanhar aos dedos; nos outros o metatarso acompanha a perna o tempo todo */
        f.pitch = l->plant ? g->land * (1 - mo_smooth(t / 0.18)) + hr * mo_smooth((t - 0.55) / 0.45) : g->land + (hr - g->land) * t;
    } else {
        const double u = (q - D) / (1 - D); f.ball.z += sweep * (ahead - 1) + g->stride * mo_smooth(u) - g->speed * g->T * (1 - D) * u;
        f.ball.y += g->clear * mo_bump(u);
        f.pitch = hr * (1 - mo_smooth(u / 0.5)) + fold * mo_bump(pow(u, 0.85)) + g->land * mo_smooth((u - 0.6) / 0.4);
        f.toe = 0.6 * f.pitch * mo_smooth(u / 0.25) * (1 - mo_smooth((u - 0.7) / 0.3));
    }
    if (l->plant && f.pitch < 0) f.toe = f.pitch;
    if (l->plant && f.pitch < 0) {      /* dedos para cima: o calcanhar e o apoio */
        const MoV hb = mo_sub(s->b[l->toe].p, l->heel); f.ball = mo_add(f.ball, mo_sub(mo_rot(mo_rx(f.pitch), hb), hb));
    }
    const double tl = mo_len(mo_sub(s->b[l->toe].tail, s->b[l->toe].p));
    f.toe = fmin(f.toe, asin(mo_clamp((f.ball.y - s->b[l->toe].p.y) / tl, 0, 0.95)));      /* a ponta nao entra no chao */
    return f;
}
/* pose na fase ph; devolve a maior falta de alcance das pernas apoiadas (0 = pes no lugar) */
static double mo_gait_pose(const MoGait *g, double ph, MoPose *p) {
    const MoSkel *s = g->s; const double w = 2 * MO_PI, h = s->hip; const int run = g->duty < 0.5;
    mo_pose_rest(s, p);
    const double c1 = cos(w * (ph - g->d.ph[0])); p->pelp.y += mo_at(g->y, ph) - g->crouch;
    if (s->nl == 2) {
        const int hop = g->d.ph[1] < 0.25, hum = s->cre == MO_HUMAN;
        const double yaw = hop ? 0 : -(run ? 7 : 5) * MO_DEG * c1, sway = cos(w * (ph - g->d.ph[0] - g->duty / 2)), lean = (hum ? (run ? 6 : 1.5) : (run ? 8 : 0)) * MO_DEG;
        const double roll = hop ? 0 : 3 * MO_DEG * sway;      /* o quadril cai do lado da perna no ar */
        if (!hop) p->pelp.x += (run ? 0.008 : 0.022) * h * sway;
        p->q[s->pelvis] = mo_qmul(mo_ry(yaw), mo_qmul(mo_rx(lean), mo_rz(roll)));
        if (hum) {
            for (int k = 0; k < s->nspine; k++) p->q[s->spine[k]] = mo_qmul(mo_ry(-1.4 * yaw / s->nspine), mo_rz(-1.2 * roll / s->nspine));
            p->q[s->chest] = mo_ry(-0.7 * yaw); mo_chain(p, s->neck, s->nneck, 0.6 * yaw, 0); p->q[s->head] = mo_qmul(mo_ry(0.5 * yaw), mo_rx(-lean));
            const double A = (run ? 32 : 20 * sqrt(fmin(g->fr / 0.2, 2.5))) * MO_DEG, el = (run ? 80 : 14) * MO_DEG;
            for (int k = 0; k < 2; k++) {                     /* o braco vai para a frente com a perna do outro lado */
                const double sw = hop ? 0 : (k ? -1 : 1) * c1;
                p->q[s->arm[k][0]] = mo_qmul(mo_rx(A * sw + (run ? 8 : 0) * MO_DEG), mo_rz((k ? -1 : 1) * (run ? 8 : 3) * MO_DEG));
                p->q[s->arm[k][1]] = mo_rx(-el - (run ? 12 : 10) * MO_DEG * (1 - sw));
            }
        } else {
            /* cabeca de ave: parada no mundo enquanto o corpo avanca, depois um avanco rapido; pescoco por FABRIK */
            const MoX cw = mo_bone_world(s, p, s->chest); MoV j[10]; int n = s->nneck, ch[10];
            for (int k = 0; k <= n; k++) ch[k] = k < n ? s->neck[k] : s->head;
            const double r = mo_frac(2 * ph), A = hop ? 0 : fmin(0.7 * g->speed * g->T / 2, 0.30 * s->unit), z = r < 0.7 ? A * (0.5 - r / 0.7) : A * (-0.5 + mo_smooth((r - 0.7) / 0.3));
            for (int k = 0; k <= n; k++) j[k] = mo_xp(cw, mo_sub(s->b[ch[k]].p, s->b[s->chest].p));
            MoV t = s->b[s->head].p; t.z += z; t.y -= 0.04 * s->unit;
            mo_fabrik(j, n + 1, t, 1e-7, 60);
            MoQ par = cw.q; for (int k = 0; k < n; k++) { const MoQ q = mo_qfromto(mo_norm(mo_sub(s->b[ch[k + 1]].p, s->b[ch[k]].p)), mo_norm(mo_sub(j[k + 1], j[k]))); p->q[ch[k]] = mo_qmul(mo_qconj(par), q); par = q; }
            p->q[s->head] = mo_qconj(par);
            mo_wing(s, p, 1, 0, 0);
        }
    } else {
        const double pit = mo_at(g->pit, ph), fl = g->d.flex * MO_DEG * cos(w * (ph + 0.04)), sway = g->d.flex > 0 ? 0 : 2.5 * MO_DEG * c1;
        /* recolhido (fl > 0) quando as traseiras tocam na frente; esticado ao empurrar */
        p->q[s->pelvis] = mo_qmul(mo_ry(-sway), mo_rx(pit - fl)); p->pelp.y += sin(pit) * s->len / 2 - 0.12 * s->len * sin(fl);
        mo_chain(p, s->spine, s->nspine, 1.6 * sway, 1.4 * fl); p->q[s->chest] = mo_qmul(mo_ry(-0.6 * sway), mo_rx(-0.4 * fl));
        const int gal = g->d.flex > 0; const double nod = (g->d.q > 0 ? 3 : 1.5) * MO_DEG * cos(2 * w * (ph - g->d.ph[2])), low = (s->cre == MO_HORSE ? (gal ? 18 : 4) : (gal ? 22 : 8)) * MO_DEG;
        mo_chain(p, s->neck, s->nneck, 0, low + nod - pit); p->q[s->head] = mo_rx(-low - nod);
        for (int k = 0; k < s->ntail; k++) {
            const double at = (double)k / s->ntail, sh = 3.0 / s->ntail;
            p->q[s->tail[k]] = mo_qmul(mo_ry(sh * (s->cre == MO_HORSE ? 3 : 6) * MO_DEG * sin(w * ph - 2.4 * at)), mo_rx(sh * (run ? (s->cre == MO_HORSE ? 6 : 3) : 0) * MO_DEG));
        }
    }
    mo_pose_arms(s, p);
    double miss = 0;
    for (int i = 0; i < s->nl; i++) {
        const MoLeg *l = &s->leg[i]; const MoFoot f = mo_gait_foot(g, i, ph);
        if (l->scap >= 0) p->q[l->scap] = mo_rx(-0.45 * atan2(f.ball.z - s->b[l->toe].p.z, 0.9 * h));
        const double m = mo_leg_solve(s, p, l, f.ball, f.pitch, f.toe, mo_qid);
        if (f.down) miss = fmax(miss, m);                     /* no ar a perna pode so esticar na direcao do alvo */
    }
    return miss;
}
/* speed 0 = a do Froude padrao. Devolve 0 se a criatura nao tem a marcha */
static int mo_gait_init(MoGait *g, const MoSkel *s, const char *name, double speed) {
    memset(g, 0, sizeof *g); g->s = s; const MoGaitDef *d = NULL;
    if (s->nl == 2) { for (int i = 0; i < 3; i++) if (!strcmp(name, g_mo_biped[i].name)) d = &g_mo_biped[i]; }
    else {
        if (!strcmp(name, "run") || !strcmp(name, "gallop")) d = &g_mo_quad[s->cre == MO_HORSE ? 4 : 5];
        else for (int i = 0; i < 4; i++) if (!strcmp(name, g_mo_quad[i].name)) d = &g_mo_quad[i];
    }
    if (!d) return 0;
    g->d = *d; const double h = s->hip;
    g->speed = speed > 0 ? speed : sqrt(d->fr * MO_G * h); g->fr = g->speed * g->speed / (MO_G * h);
    g->stride = d->a * pow(g->fr, d->b) * h; g->T = g->stride / g->speed;
    const int run = d->duty < 0.5, quad = s->nl == 4;
    /* mais rapido que o padrao: menos tempo no chao */
    g->duty = d->duty * pow(mo_clamp(g->fr / d->fr, 0.1, 10), run ? -0.14 : -0.05); g->duty = mo_clamp(g->duty, 0.12, run ? 0.49 : 0.75);
    g->clear = (s->cre == MO_HUMAN ? (run ? 0.16 : 0.055) : s->cre == MO_BIRD ? 0.22 : run ? 0.16 : 0.09) * h;
    if (s->cre == MO_HUMAN) { g->hr = (run ? 42 : 34) * MO_DEG; g->land = (run ? -5 : -16) * MO_DEG; g->foldh = (run ? 55 : 14) * MO_DEG; }
    else if (s->cre == MO_BIRD) { g->hr = 25 * MO_DEG; g->land = -12 * MO_DEG; g->foldh = 35 * MO_DEG; }
    else { g->hr = (run ? 34 : 26) * MO_DEG; g->land = (run ? -26 : -18) * MO_DEG; g->foldh = (run ? 38 : 22) * MO_DEG; g->foldf = (run ? 85 : 55) * MO_DEG; }
    /* o meio do apoio fica entre o casco em repouso e a prumada do ombro ou do quadril */
    if (quad) for (int i = 0; i < 4; i += 2) g->shift[s->leg[i].front] = 0.6 * (s->b[s->leg[i].up].p.z - s->b[s->leg[i].toe].p.z);
    for (int tries = 0; tries < 60; tries++) {
        mo_gait_body(g); g->crouch = 0;
        for (int it = 0; it < 60; it++) {                     /* agacha ate todos os pes alcancarem, em todas as fases */
            double miss = 0; MoPose p; for (int k = 0; k < 96; k++) miss = fmax(miss, mo_gait_pose(g, k / 96.0, &p));
            for (int k = 0; k < s->nl; k++) {                 /* o pior caso e o instante do toque ou da saida */
                miss = fmax(miss, mo_gait_pose(g, g->d.ph[k] + 1e-9, &p)); miss = fmax(miss, mo_gait_pose(g, g->d.ph[k] + g->duty - 1e-9, &p));
            }
            if (miss < 1e-5 * h || g->crouch > 0.3 * h) break;
            g->crouch += miss * 1.05 + 1e-6 * h;
        }
        if (g->crouch < (quad ? 0.15 : 0.16) * h) break;
        /* passada longa demais para a perna: apoio mais curto ate um limite, depois passos menores e mais rapidos */
        if (g->duty > (run ? 0.6 : 0.88) * d->duty) g->duty *= 0.95; else { g->stride *= 0.95; g->T = g->stride / g->speed; }
    }
    return 1;
}

/* ---- voo ---- */
typedef struct { const MoSkel *s; double span, area, freq, speed, amp, T, heave; } MoFly;
/* frequencia: Pennycuick 1996, f = m^(3/8) g^(1/2) b^(-23/24) S^(-1/3) rho^(-3/8). Velocidade: sustentacao = peso com
 * CL 0,5. Amplitude: numero de Strouhal f A / U = 0,25, dentro da faixa 0,2 a 0,4 do voo de cruzeiro (Taylor 2003). */
static void mo_fly_init(MoFly *f, const MoSkel *s) {
    const double rho = 1.225; f->s = s; f->area = 0;
    for (int j = 0; j < 3; j++) { const MoBone *b = &s->b[s->wing[0][j]]; f->area += 2 * fabs(b->tail.x - b->p.x) * b->chord; }
    const MoBone *a = &s->b[s->wing[0][0]]; f->area += 2 * a->p.x * a->chord; f->span = 2 * s->b[s->wing[0][2]].tail.x;
    f->freq = pow(s->mass, 3.0 / 8) * sqrt(MO_G) * pow(f->span, -23.0 / 24) * pow(f->area, -1.0 / 3) * pow(rho, -3.0 / 8);
    f->speed = sqrt(2 * s->mass * MO_G / (rho * f->area * 0.5)); f->T = 1 / f->freq;
    f->amp = asin(mo_clamp(0.25 * f->speed / f->freq / f->span, 0.1, 0.94));
    f->heave = MO_G / pow(2 * MO_PI * f->freq, 2);
}
static void mo_fly_pose(const MoFly *f, double ph, int glide, MoPose *p) {
    const MoSkel *s = f->s; const double w = 2 * MO_PI; mo_pose_rest(s, p);
    p->q[s->pelvis] = mo_rx(-4 * MO_DEG);
    if (glide) { p->pelp.y += 0.01 * s->unit * sin(w * ph); mo_wing(s, p, 0.04, (7 + sin(w * ph)) * MO_DEG, 2 * MO_DEG); }
    else {
        /* desce na primeira metade do ciclo; na subida a asa fecha um pouco e o bordo de ataque levanta */
        const double up = ph > 0.5 ? pow(sin(MO_PI * (2 * ph - 1)), 2) : 0;
        p->pelp.y -= f->heave * cos(w * (ph - 0.25)); mo_wing(s, p, 0.28 * up, 6 * MO_DEG + f->amp * cos(w * ph), 12 * MO_DEG * sin(w * ph));
    }
    mo_chain(p, s->neck, s->nneck, 0, 50 * MO_DEG); p->q[s->head] = mo_rx(-46 * MO_DEG);
    const MoX x = mo_bone_world(s, p, s->pelvis);             /* pernas recolhidas para tras */
    for (int i = 0; i < s->nl; i++) {
        const MoV r = mo_sub(s->b[s->leg[i].toe].p, s->b[s->pelvis].p);
        mo_leg_solve(s, p, &s->leg[i], mo_xp(x, mo_v(r.x, r.y * 0.38, r.z - 0.55 * s->hip)), 60 * MO_DEG, 50 * MO_DEG, x.q);
    }
}

/* ---- poses por quadros-chave: idle, jump, fall, hit, die, attack ---- */
typedef struct {
    double t, dy, dz, pitch, roll, spine, head, arm, armr, elbow, out, wing, flap, lift, back, free;
} MoKey;  /* s; dy, dz, lift, back em alturas de quadril; graus; arm > 0 = frente; free: 0 pe no chao, 1 pe segue o quadril */
typedef struct { const char *name; int loop, n; MoKey k[6]; } MoKeyClip;
/*                 t    dy    dz  pitch roll spin head  arm armr elb out wing flap lift back free */
static const MoKeyClip g_mo_key_human[] = {
    {"idle", 1, 3, {{0,   -.010, 0,  0,  0,  0,  0,   2,   2, 10,  4}, {1.6, -.016, 0, 0, 0, 1.5, -1,  4,   4, 13,  5}, {3.2, -.010, 0, 0, 0, 0, 0, 2, 2, 10, 4}}},
    {"jump", 0, 4, {{0,   -.010, 0,  0,  0,  0,  0,   2,   2, 10,  4}, {.16, -.24, -.04, 18, 0, 14, -20, -45, -45, 25, 8}, {.30, .05, 0, 2, 0, -4, 0, 120, 120, 30, 14, 0, 0, .04, 0, .3}, {.55, .02, 0, 6, 0, 4, -4, 60, 60, 40, 35, 0, 0, .16, .05, 1}}},
    {"fall", 1, 3, {{0,    .02,  0,  6,  0,  4, -4,  60,  60, 40, 35, 0, 0, .16, .05, 1}, {.4, .02, 0, 8, 0, 5, -6, 72, 50, 46, 42, 0, 0, .20, .08, 1}, {.8, .02, 0, 6, 0, 4, -4, 60, 60, 40, 35, 0, 0, .16, .05, 1}}},
    {"hit",  0, 4, {{0,   -.010, 0,  0,  0,  0,  0,   2,   2, 10,  4}, {.08, -.05, -.09, -8, 0, -14, 18, 35, 20, 45, 14}, {.22, -.06, -.06, -3, 0, 6, 0, 22, 18, 40, 10}, {.45, -.010, 0, 0, 0, 0, 0, 2, 2, 10, 4}}},
    {"die",  0, 5, {{0,   -.010, 0,  0,  0,  0,  0,   2,   2, 10,  4}, {.20, -.12, -.10, -10, 4, -12, 20, 30, 20, 40, 14}, {.60, -.48, -.35, -40, 8, -10, 10, 40, 50, 40, 40, 0, 0, 0, 0, .25}, {.95, -.90, -.55, -86, 4, -2, 4, 20, 30, 20, 50, 0, 0, 0, 0, 1}, {1.3, -.90, -.55, -90, 0, 0, 0, 4, 6, 12, 40, 0, 0, 0, 0, 1}}},
    {"attack", 0, 5, {{0, -.010, 0,  0,  0,  0,  0,   2,   2, 10,  4}, {.12, -.05, -.04, -2, 0, -5, 3, 30, -40, 95, 10}, {.24, -.06, .10, 8, 0, 9, -14, 5, 88, 6, 6}, {.34, -.06, .10, 8, 0, 9, -14, 5, 86, 8, 6}, {.60, -.010, 0, 0, 0, 0, 0, 2, 2, 10, 4}}},
};
static const MoKeyClip g_mo_key_quad[] = {
    {"idle", 1, 3, {{0,   -.010, 0,  0,  0,  0,  0}, {1.5, -.016, 0, 0, 0, 1, 4}, {3.0, -.010, 0, 0, 0, 0, 0}}},
    {"jump", 0, 4, {{0,   -.010, 0,  0,  0,  0,  0}, {.16, -.18, -.08, -4, 0, 4, 4}, {.32, .02, .08, -16, 0, 0, 6, 0, 0, 0, 0, 0, 0, .10, .06, .6}, {.55, .02, 0, 2, 0, 0, 4, 0, 0, 0, 0, 0, 0, .22, .04, 1}}},
    {"fall", 1, 3, {{0,    .02,  0,  2,  0,  0,  4, 0, 0, 0, 0, 0, 0, .22, .04, 1}, {.4, .02, 0, 4, 0, 1, 7, 0, 0, 0, 0, 0, 0, .26, .06, 1}, {.8, .02, 0, 2, 0, 0, 4, 0, 0, 0, 0, 0, 0, .22, .04, 1}}},
    {"hit",  0, 4, {{0,   -.010, 0,  0,  0,  0,  0}, {.08, -.08, -.08, 3, 4, 5, -14}, {.22, -.05, -.05, 1, -1, 2, 10}, {.45, -.010, 0, 0, 0, 0, 0}}},
    {"die",  0, 5, {{0,   -.010, 0,  0,  0,  0,  0}, {.25, -.16, -.03, 3, 6, 3, 20}, {.60, -.50, 0, 0, 40, 2, 12, 0, 0, 0, 0, 0, 0, .1, 0, .6}, {.95, -.80, 0, 0, 86, 0, 6, 0, 0, 0, 0, 0, 0, .05, 0, 1}, {1.3, -.80, 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}},
    {"attack", 0, 5, {{0, -.010, 0,  0,  0,  0,  0}, {.14, -.10, -.12, -2, 0, 2, -12}, {.26, -.05, .16, 2, 0, -1, 16}, {.34, -.05, .15, 2, 0, -1, 24}, {.60, -.010, 0, 0, 0, 0, 0}}},
};
static const MoKeyClip g_mo_key_bird[] = {
    {"idle", 1, 3, {{0,   -.010, 0,  0,  0,  0,  0, 0, 0, 0, 0, 1}, {1.0, -.02, 0, 1, 0, 0, 7, 0, 0, 0, 0, 1}, {2.0, -.010, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}},
    {"jump", 0, 4, {{0,   -.010, 0,  0,  0,  0,  0, 0, 0, 0, 0, 1}, {.10, -.30, 0, 8, 0, 0, -6, 0, 0, 0, 0, .7, 20}, {.20, .05, 0, -14, 0, 0, 10, 0, 0, 0, 0, 0, 55, .05, 0, .4}, {.36, .05, 0, -6, 0, 0, 6, 0, 0, 0, 0, .1, 18, .30, .15, 1}}},
    {"fall", 1, 3, {{0,    .05,  0, -6,  0,  0,  6, 0, 0, 0, 0, .1, 18, .30, .15, 1}, {.25, .05, 0, -6, 0, 0, 6, 0, 0, 0, 0, .1, 30, .32, .18, 1}, {.5, .05, 0, -6, 0, 0, 6, 0, 0, 0, 0, .1, 18, .30, .15, 1}}},
    {"hit",  0, 4, {{0,   -.010, 0,  0,  0,  0,  0, 0, 0, 0, 0, 1}, {.07, -.12, -.12, -8, 0, 0, -16, 0, 0, 0, 0, .7, 25}, {.2, -.08, -.05, -2, 0, 0, 8, 0, 0, 0, 0, .9, 5}, {.4, -.010, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}},
    {"die",  0, 4, {{0,   -.010, 0,  0,  0,  0,  0, 0, 0, 0, 0, 1}, {.2, -.30, 0, 4, 10, 0, 20, 0, 0, 0, 0, .8, 15}, {.55, -.75, 0, 0, 80, 0, 25, 0, 0, 0, 0, .9, 0, .2, .1, 1}, {.8, -.75, 0, 0, 90, 0, 20, 0, 0, 0, 0, 1, 0, .2, .1, 1}}},
    {"attack", 0, 4, {{0, -.010, 0,  0,  0,  0,  0, 0, 0, 0, 0, 1}, {.10, -.03, -.08, -6, 0, 0, -22, 0, 0, 0, 0, 1}, {.18, -.15, .10, 24, 0, 0, 34, 0, 0, 0, 0, .92, 0}, {.45, -.010, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}},
};
static const MoKeyClip *mo_key_find(const MoSkel *s, const char *name) {
    const MoKeyClip *t = s->cre == MO_HUMAN ? g_mo_key_human : s->cre == MO_BIRD ? g_mo_key_bird : g_mo_key_quad;
    for (int i = 0; i < 6; i++) if (!strcmp(t[i].name, name)) return &t[i];
    return NULL;
}
static double mo_pose_low(const MoSkel *s, const MoPose *p) {      /* ponto mais baixo do corpo, com a grossura dos membros */
    MoX w[MO_MAXB]; mo_pose_world(s, p, w); double low = MO_INF;
    for (int j = 1; j < s->n; j++) if (s->b[j].r0 > 0) low = fmin(low, fmin(w[j].p.y - 0.8 * s->b[j].r0, mo_bone_tail(s, w, j).y - 0.8 * s->b[j].r1));
    for (int k = 0; k < 2; k++) for (int j = 0; j < 3; j++) if (s->wing[k][j] >= 0) {      /* a corda da asa, para tras do osso */
        const int b = s->wing[k][j]; const double c = 0.88 * s->b[b].chord * mo_rot(w[b].q, mo_v(0, 0, 1)).y;
        low = fmin(low, fmin(w[b].p.y, mo_bone_tail(s, w, b).y) - fmax(c, 0));
    }
    return low;
}
static void mo_key_pose(const MoSkel *s, const MoKeyClip *c, double t, MoPose *p) {
    int i = 0; while (i + 2 < c->n && t > c->k[i + 1].t) i++;
    const MoKey *A = &c->k[i], *B = &c->k[i + 1]; const double u = mo_smooth((t - A->t) / (B->t - A->t)), end = c->k[c->n - 1].t; MoKey k;
    #define MO_KMIX(f) k.f = A->f + (B->f - A->f) * u
    MO_KMIX(dy); MO_KMIX(dz); MO_KMIX(pitch); MO_KMIX(roll); MO_KMIX(spine); MO_KMIX(head); MO_KMIX(arm); MO_KMIX(armr); MO_KMIX(elbow); MO_KMIX(out); MO_KMIX(wing); MO_KMIX(flap); MO_KMIX(lift); MO_KMIX(back); MO_KMIX(free);
    #undef MO_KMIX
    const double h = s->hip; mo_pose_rest(s, p);
    p->pelp = mo_add(p->pelp, mo_v(0, k.dy * h, k.dz * h));
    p->q[s->pelvis] = mo_qmul(mo_rz(k.roll * MO_DEG), mo_rx(k.pitch * MO_DEG));
    if (s->nspine) mo_chain(p, s->spine, s->nspine, 0, k.spine * MO_DEG);
    mo_chain(p, s->neck, s->nneck, 0, 0.5 * k.head * MO_DEG); p->q[s->head] = mo_rx(0.5 * k.head * MO_DEG);
    for (int j = 0; j < 2; j++) if (s->arm[j][0] >= 0) {
        p->q[s->arm[j][0]] = mo_qmul(mo_rz((j ? -1 : 1) * k.out * MO_DEG), mo_rx(-(j ? k.armr : k.arm) * MO_DEG)); p->q[s->arm[j][1]] = mo_rx(-k.elbow * MO_DEG);
    }
    mo_pose_arms(s, p);
    if (s->wing[0][0] >= 0) mo_wing(s, p, k.wing, k.flap * MO_DEG, 0);
    if (s->cre == MO_CAT || s->cre == MO_DOG) for (int j = 0; j < s->ntail; j++)
        p->q[s->tail[j]] = mo_ry(18.0 / s->ntail * MO_DEG * (sin(2 * MO_PI * t / end - 2.4 * j / s->ntail) * (c->loop ? 1 : sin(MO_PI * mo_clamp(t / end, 0, 1)))));
    for (int pass = 0; pass < 4; pass++) {
        const MoX x = mo_bone_world(s, p, s->pelvis);
        for (int j = 0; j < s->nl; j++) {
            const MoLeg *l = &s->leg[j]; const MoV r = s->b[l->toe].p; const double tk = (l->front ? -1 : 1) * k.back * h;
            const MoV body = mo_xp(x, mo_add(mo_sub(r, s->b[s->pelvis].p), mo_v(0, k.lift * h, -tk))), t2 = mo_lerp(mo_add(r, mo_v(0, k.lift * h, 0)), body, k.free);
            MoQ g = x.q; if (g.w < 0) { g.x = -g.x; g.y = -g.y; g.z = -g.z; g.w = -g.w; }
            g.x *= k.free; g.y *= k.free; g.z *= k.free; g.w = 1 + (g.w - 1) * k.free;
            mo_leg_solve(s, p, l, t2, 0, 0, mo_qnorm(g));
        }
        if (pass == 3 || k.free <= 0) break;
        p->pelp.y -= fmin(0, mo_pose_low(s, p));              /* corpo no chao: sobe ate nada atravessar o piso */
    }
}

/* ---- clipe: qualquer animacao, amostrada ---- */
typedef struct { char name[16]; int loop, n; double T, speed, stride; double contact[MO_MAXL]; int ncontact; MoPose *f; } MoClip;    /* contact: fase do toque */
static const char *const g_mo_std[] = {"idle", "walk", "run", "jump", "fall", "hit", "die", "attack"};
static const char *mo_clip_names(MoCre c) {
    return c == MO_HUMAN ? "idle, walk, run, hop, jump, fall, hit, die, attack" : c == MO_BIRD ? "idle, walk, run, hop, fly, glide, jump, fall, hit, die, attack" :
           "idle, walk, trot, pace, canter, gallop, run, jump, fall, hit, die, attack";
}
static int mo_clip_make(MoClip *c, const MoSkel *s, const char *name, double speed) {
    memset(c, 0, sizeof *c); snprintf(c->name, sizeof c->name, "%.15s", name); int cap = 0;
    const MoKeyClip *k = mo_key_find(s, name);
    const int fly = s->cre == MO_BIRD && (!strcmp(name, "fly") || !strcmp(name, "glide")); MoFly fl; MoGait g;
    if (k) { c->T = k->k[k->n - 1].t; c->loop = k->loop; }
    else if (fly) { mo_fly_init(&fl, s); c->T = name[0] == 'g' ? 2 : fl.T; c->speed = fl.speed; c->stride = fl.speed * c->T; c->loop = 1; }
    else if (mo_gait_init(&g, s, name, speed)) {
        c->T = g.T; c->speed = g.speed; c->stride = g.stride; c->loop = 1;
        c->ncontact = s->nl; for (int i = 0; i < s->nl; i++) c->contact[i] = g.d.ph[i];
    } else return 0;
    c->n = (int)ceil(c->T * 30) + 1; if (!k && c->n < 49) c->n = 49;      /* no galope o apoio dura um setimo do ciclo: poucos quadros fariam o pe escorregar entre eles */
    if (c->n > 200) c->n = 200;
    c->f = mo_grow(NULL, &cap, c->n, sizeof *c->f);
    for (int i = 0; i < c->n; i++) {
        const double u = (double)i / (c->n - 1);
        if (k) mo_key_pose(s, k, u * c->T, &c->f[i]); else if (fly) mo_fly_pose(&fl, u, name[0] == 'g', &c->f[i]); else mo_gait_pose(&g, u, &c->f[i]);
    }
    if (c->loop) c->f[c->n - 1] = c->f[0];
    return 1;
}
static void mo_clip_free(MoClip *c) { free(c->f); c->f = NULL; }
