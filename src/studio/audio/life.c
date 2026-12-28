/* ---------- studio/audio/life.c: vozes de animais, motores e ambientes ---------- */
/* ---- animais: fonte (pregas vocais: pulsos com tremor) e filtro (ressonancias da garganta que se movem); passaros e corujas: tom quase puro.
 * Cada linha descreve uma emissao; `reps` repete com intervalo. Curvas: valores igualmente espacados na duracao. */
#define SND_ANIMAL_TYPES "dog|dog_growl|wolf|cat|cat_hiss|horse|horse_snort|cow|sheep|pig|lion|rooster|crow|owl|bird|duck|frog|hoof_walk|hoof_gallop"
typedef struct { float len; int reps; float gap; float f0[5], amp[5]; float fa[3], fb[3], fc[3]; float noise, rough, rhz, vib, vhz; int pure; } SndVoice;
static const SndVoice snd_voices[] = {
    /*dog*/     {.22f, 2, .24f, {260, 480, 560, 430, 240}, {.8f, 1, .9f, .5f, 0}, {500, 950, 550}, {1100, 1700, 1200}, {2700, 3000, 2700}, .30f, .35f, 70, 0, 0, 0},
    /*growl*/   {1.6f, 1, 0, {82, 92, 96, 92, 84}, {0, .8f, 1, .9f, 0}, {350, 420, 360}, {900, 1000, 900}, {2300, 2400, 2300}, .45f, .85f, 27, .02f, 4, 0},
    /*wolf*/    {3.6f, 1, 0, {290, 520, 610, 590, 380}, {0, .8f, 1, .9f, 0}, {480, 640, 480}, {980, 1150, 950}, {2500, 2600, 2500}, .06f, .04f, 40, .012f, 4.5f, 0},
    /*cat*/     {.75f, 1, 0, {480, 690, 740, 640, 450}, {0, .7f, 1, .8f, 0}, {550, 1100, 600}, {2300, 1800, 1300}, {3600, 3500, 3200}, .06f, .05f, 60, .01f, 7, 0},
    /*hiss*/    {.8f, 1, 0, {300, 300, 300, 300, 300}, {0, 1, .9f, .6f, 0}, {2200, 2500, 2300}, {4600, 5000, 4700}, {8000, 8500, 8000}, 3.f, 0, 0, 0, 0, 2},
    /*horse*/   {1.7f, 1, 0, {620, 1150, 980, 720, 380}, {.0f, 1, .9f, .6f, 0}, {900, 1100, 700}, {1900, 2100, 1500}, {3300, 3400, 3000}, .22f, .55f, 13, .06f, 13, 0},
    /*snort*/   {.7f, 1, 0, {60, 60, 55, 50, 45}, {0, 1, .7f, .5f, 0}, {600, 500, 400}, {1500, 1300, 1100}, {3000, 2800, 2600}, 1.6f, .8f, 32, 0, 0, 2},
    /*cow*/     {1.8f, 1, 0, {105, 135, 150, 145, 110}, {0, .8f, 1, .9f, 0}, {260, 560, 480}, {750, 1000, 900}, {2200, 2300, 2200}, .10f, .12f, 30, .01f, 5, 0},
    /*sheep*/   {.95f, 1, 0, {290, 340, 335, 315, 280}, {0, 1, .9f, .8f, 0}, {650, 750, 650}, {1500, 1600, 1500}, {2700, 2800, 2700}, .16f, .45f, 8.5f, .035f, 8.5f, 0},
    /*pig*/     {.24f, 3, .33f, {125, 165, 150, 130, 110}, {.5f, 1, .9f, .6f, 0}, {420, 520, 400}, {1250, 1400, 1200}, {2500, 2600, 2500}, .8f, .7f, 38, 0, 0, 0},
    /*lion*/    {2.6f, 1, 0, {95, 165, 185, 150, 80}, {0, .9f, 1, .7f, 0}, {280, 520, 330}, {800, 1050, 800}, {2100, 2300, 2100}, .5f, .75f, 24, .02f, 5, 0},
    /*rooster*/ {1.7f, 1, 0, {520, 820, 1040, 1010, 560}, {.0f, .9f, 1, .9f, 0}, {900, 1300, 900}, {2000, 2400, 2000}, {3700, 3900, 3700}, .12f, .3f, 55, .012f, 9, 0},
    /*crow*/    {.32f, 3, .48f, {420, 560, 550, 500, 420}, {.6f, 1, 1, .7f, 0}, {1100, 1350, 1200}, {1900, 2100, 1900}, {3400, 3600, 3400}, .6f, .8f, 85, 0, 0, 0},
    /*owl*/     {.42f, 3, .62f, {330, 365, 360, 350, 320}, {0, .9f, 1, .8f, 0}, {360, 360, 360}, {760, 760, 760}, {1500, 1500, 1500}, .03f, 0, 0, .012f, 6, 1},
    /*bird*/    {.09f, 6, .14f, {3200, 4600, 3900, 5200, 3400}, {0, 1, .8f, 1, 0}, {3000, 3000, 3000}, {5000, 5000, 5000}, {8000, 8000, 8000}, 0, 0, 0, .02f, 32, 1},
    /*duck*/    {.17f, 4, .25f, {250, 285, 275, 255, 230}, {.7f, 1, 1, .7f, 0}, {900, 1150, 950}, {1700, 1900, 1700}, {2900, 3000, 2900}, .35f, .5f, 48, 0, 0, 0},
    /*frog*/    {.32f, 3, .5f, {150, 185, 195, 190, 170}, {.4f, 1, 1, .8f, 0}, {420, 520, 450}, {1100, 1300, 1150}, {2400, 2500, 2400}, .1f, .9f, 34, 0, 0, 0},
};
static void snd_voice(SndBuf *b, SndRng *r, const SndVoice *v, double t0, double pitch, double amp, double pan) {
    const int a = (int)(t0 * SND_SR), m = (int)(v->len * snd_r(r, .92, 1.08) * SND_SR); double p = snd_u(r), pr = 0, lp = 0, jit = 0; SndSvf s[4]; memset(s, 0, sizeof s);
    const double tune = pitch * snd_r(r, .96, 1.04), kf = pow(pitch, .6); SndWalk w; snd_walk_set(&w, r, 60);
    for (int i = 0; i < m && a + i < b->n; i++) {
        const double x = (double)i / m, t = (double)i / SND_SR; double f = snd_curve(v->f0, 5, x) * tune, y;
        jit = snd_walk(&w, r); f *= 1 + v->vib * sin(2 * SND_PI * v->vhz * t) + (v->pure ? 0 : .012 + .03 * v->rough) * jit;
        const double dt = f / SND_SR, ph = snd_ph(&p, dt), rg = 1 - v->rough * (.5 + .5 * cos(2 * SND_PI * snd_ph(&pr, v->rhz * (1 + .15 * jit) / SND_SR)));
        const double e = amp * snd_curve(v->amp, 5, x) * rg * snd_clamp(t / .008, 0, 1), n = snd_w(r) * v->noise;
        if (v->pure == 1) y = sin(2 * SND_PI * ph) + .12 * sin(4 * SND_PI * ph) + .04 * sin(6 * SND_PI * ph) + .3 * n;
        else {
            lp += .35 * ((v->pure == 2 ? 0 : snd_saw(ph, dt)) - lp);                        /* as pregas nao fecham num degrau perfeito */
            const double src = lp + n * (v->pure == 2 ? 1 : .35 + .65 * (ph < .4));        /* o sopro acompanha a abertura */
            y = 1.5 * snd_svf(&s[0], src, snd_curve(v->fa, 3, x) * kf, 5, SND_BP) + 1.1 * snd_svf(&s[1], src, snd_curve(v->fb, 3, x) * kf, 7, SND_BP)
              + .6 * snd_svf(&s[2], src, snd_curve(v->fc, 3, x) * kf, 8, SND_BP) + .15 * snd_svf(&s[3], src, 220 * kf, .7, SND_LP);
        }
        snd_pan(b, a + i, e * tanh(1.3 * y), pan);
    }
}
static SndBuf snd_mk_animal(int type, const SndJ *j, SndRng *r) {
    const double k = sndj_num(j, "size_factor", 1, .3, 4); const int nv = (int)(sizeof snd_voices / sizeof snd_voices[0]);
    if (type >= nv) {      /* cascos: passo de 4 tempos ou galope de 3 e suspensao, no chao pedido */
        const int gal = type > nv; const double st = gal ? .46 : 1.1, L = sndj_num(j, "seconds", gal ? 2.8 : 4.4, .5, 30); static const float w[] = {0, .25f, .5f, .75f}, g[] = {0, .22f, .25f, .46f};
        const int fl = snd_pick("surface", sndj_s(j, "surface", "gravel"), SND_STEP_TYPES); SndBuf b = snd_new(L, 1);
        for (double t = .01; t < L - .5; t += st) for (int i = 0; i < 4; i++) {
            const double q = t + (gal ? g : w)[i] * st * snd_r(r, .98, 1.02), a = snd_r(r, .7, 1);
            snd_contact(&b, r, &snd_floors[fl], q, .06, .55 * a, 1.5 * k, 1.6); snd_strike(&b, r, q, snd_r(r, 560, 640) / k, snd_block, 5, .04, .4, .0005, a, .03, 0);
        }
        return b;
    }
    const SndVoice *v = &snd_voices[type]; const int reps = (int)sndj_num(j, "repeat", v->reps, 1, 20); double t = .005;
    SndBuf b = snd_new(.02 + v->len * 1.1 + (reps - 1) * v->gap * 1.15, 1);
    for (int i = 0; i < reps; i++) { snd_voice(&b, r, v, t, (type == 14 ? snd_r(r, .8, 1.15) : 1) / k, snd_r(r, .8, 1), 0); t += v->gap * snd_r(r, .9, 1.12); }
    return b;
}

/* ---- motores: um periodo exato. Tudo o que e aleatorio vem de tabelas do tamanho do loop; duas voltas, fica a segunda, com os filtros
 * ja no regime: a emenda e exata, sem fusao. O jogo muda o tom conforme a rotacao e cruza os arquivos de rotacoes vizinhas. */
#define SND_ENGINE_TYPES "car|sports|truck|motorcycle|boat|helicopter|jet|electric|generator"
typedef struct { int cyl; float rpm, tau, pipe, refl, mech, uneven; } SndMotor;
static const SndMotor snd_motors[] = {{4, 850, .0016f, 2.4f, .62f, .10f, 0}, {8, 950, .0011f, 1.7f, .72f, .12f, .10f}, {6, 650, .0028f, 3.4f, .60f, .22f, 0},
    {2, 1100, .0014f, 1.1f, .70f, .14f, .30f}, {4, 750, .0024f, 2.0f, .5f, .08f, 0}, {0}, {0}, {0}, {1, 3000, .0014f, .7f, .6f, .25f, 0}};
static SndBuf snd_mk_engine(int type, const SndJ *j, SndRng *r) {
    const double def = type == 5 ? 260 : type == 6 ? 9000 : type == 7 ? 3000 : snd_motors[type].rpm, rpm = sndj_num(j, "rpm", def, 60, 20000), load = sndj_num(j, "load", .4, 0, 1), want = sndj_num(j, "seconds", 3, 1, 20);
    const double cyc = type == 5 ? 60 / rpm : 120 / rpm; const int K = (int)ceil(want / cyc), n = (int)(K * cyc * SND_SR + .5); SndBuf b = snd_newn(n, 1); b.loop = 1;
    float *nz = snd_alloc(n, sizeof *nz), *var = snd_alloc((size_t)K * 8, sizeof *var), *dl; for (int i = 0; i < n; i++) nz[i] = (float)snd_w(r);
    double cylg[8]; for (int i = 0; i < K * 8; i++) var[i] = (float)(1 + (.12 - .07 * load) * snd_w(r));
    for (int i = 0; i < 8; i++) cylg[i] = 1 + .1 * snd_w(r);
    if (type >= 5 && type <= 7) {
        SndSvf s[3]; memset(s, 0, sizeof s); const double T = (double)n / SND_SR;      /* frequencias arredondadas para voltas inteiras no loop */
        #define SND_WH(f) (2 * SND_PI * floor((f) * T + .5) / n)
        for (int i = 0; i < 2 * n; i++) {
            const int q = i % n; const double w = nz[q], x = (double)q * K / n, fr = x - floor(x); double y;
            if (type == 5) {      /* duas pas por volta; cada passagem comprime o ar, mais turbina ao fundo */
                const double ph = 2 * fr - floor(2 * fr), sl = pow(.5 + .5 * cos(2 * SND_PI * ph), 6);
                y = .9 * sl * sin(2 * SND_PI * 3 * ph) + (.25 + .9 * sl) * snd_svf(&s[0], w, 420 + 500 * load, .7, SND_LP) + .05 * sin(SND_WH(1240) * q) + .03 * sin(SND_WH(2510) * q) * (1 + .5 * sl);
            } else if (type == 6) {
                y = 1.1 * snd_svf(&s[0], w, 300 + 700 * load, .6, SND_LP) + .35 * snd_svf(&s[1], w, 2600, .7, SND_BP); const double f = rpm / 60 * 14;
                y += (.10 - .04 * load) * (sin(SND_WH(f) * q) + .5 * sin(SND_WH(f * 1.37) * q) + .4 * sin(SND_WH(f * 2) * q));
            } else {
                const double f = rpm / 60; y = 0; static const int h[] = {4, 8, 12, 24, 48}; static const float g[] = {.25f, .5f, .22f, .30f, .12f};
                for (int k = 0; k < 5; k++) if (f * h[k] < SND_SR * .4) y += g[k] * sin(SND_WH(f * h[k]) * q + k);
                y = y * (.4 + .6 * load) + .03 * sin(SND_WH(8000) * q) + .15 * snd_svf(&s[0], w, 900, .6, SND_BP);
            }
            if (i >= n) b.d[q] = (float)y;
        }
        #undef SND_WH
    } else {
        const SndMotor *m = &snd_motors[type]; const int L = (int)(m->pipe * 2 / 343 * SND_SR), L2 = (int)(L * .37) + 3; dl = snd_alloc((size_t)L + L2, sizeof *dl);
        double lp = 0, lp2 = 0; const double al = snd_op_a(1400 + 3200 * load), tau = m->tau * (1.25 - .5 * load) * SND_SR, spc = (double)n / K; SndSvf s[3]; memset(s, 0, sizeof s);
        for (int i = 0; i < 2 * n; i++) {
            const int q = i % n; const double x = (double)q * K / n; double pu = 0, tick = 0;
            for (int c = 0; c < m->cyl; c++) {      /* uma explosao por cilindro a cada ciclo de duas voltas */
                double at = (c + (c & 1 ? m->uneven : 0)) / m->cyl, d = x - at; const int k = ((int)floor(d) % K + K) % K; d -= floor(d);
                const double z = d * spc / tau; if (z < 30) pu += z * exp(1 - z) * cylg[c] * var[k * 8 + c];
                const double z2 = d * spc / (.0012 * SND_SR); if (z2 < 12) tick += exp(-z2);
            }
            const double w = nz[q], src = pu * (.8 + .35 * w * (.3 + load)) + .05 * load * w;
            lp += al * (dl[i % L] - lp); lp2 += al * (dl[L + i % L2] - lp2);      /* escape: tubo aberto (reflexao invertida) e abafador */
            const double y1 = src - m->refl * lp, y2 = y1 + .35 * lp2; dl[i % L] = (float)y1; dl[L + i % L2] = (float)y1;
            double y = tanh(.9 * y2 * (.7 + .8 * load)) + m->mech * snd_svf(&s[0], w * tick, 3200, .9, SND_BP) + .25 * load * snd_svf(&s[1], w * (.4 + pu), 750, .8, SND_BP);
            if (i >= n) b.d[q] = (float)y;
        }
        snd_drop(dl);
    }
    snd_drop(nz); snd_drop(var); return b;
}

/* ---- ambientes: loops longos de ruido e eventos soltos; as pontas sao fundidas em potencia constante ---- */
#define SND_AMB_TYPES "wind|rain|storm|sea|stream|fire|forest|night|city|cave|underwater|swamp|desert|factory|space"
static SndBuf snd_mk_amb(int type, const SndJ *j, SndRng *r) {
    enum { WIND, RAIN, STORM, SEA, STREAM, FIRE, FOREST, NIGHT, CITY, CAVE, UNDER, SWAMP, DESERT, FACTORY, SPACE };
    const double L = sndj_num(j, "seconds", 14, 4, 120), k = sndj_num(j, "intensity", .5, 0, 1); const int ch = (int)sndj_num(j, "channels", 1, 1, 2);
    const double xf = snd_clamp(L * .2, 1, 3), T = L + xf; const int n = (int)(L * SND_SR + .5); SndBuf b = snd_newn(n + (int)(xf * SND_SR), ch); SndBuf *o = &b;
    /* camadas continuas: quanto de cada uma por ambiente */
    static const float wind[] = {1, .15f, .6f, .25f, 0, .08f, .28f, .12f, .05f, .10f, 0, .12f, .8f, 0, 0};
    for (int c = 0; c < ch; c++) {
        SndPink pk = {0}, pk2 = {0}; SndSvf s[6]; memset(s, 0, sizeof s); SndWalk g, g2, g3; snd_walk_set(&g, r, .35); snd_walk_set(&g2, r, .8); snd_walk_set(&g3, r, 7); double lp = 0, lp2 = 0, p1 = 0, p2 = 0, wp = snd_u(r); const double al = snd_op_a(90);
        const double per = floor(L / 7.5 + .5) < 1 ? L : L / floor(L / 7.5 + .5);
        for (int i = 0; i < b.n; i++) {
            const double w = snd_w(r), pi = snd_pink(&pk, w), a = .5 + .5 * snd_walk(&g, r), a2 = .5 + .5 * snd_walk(&g2, r), a3 = snd_walk(&g3, r); double y = 0; lp += al * (w - lp);
            if (wind[type] > 0) { const double gu = .15 + a * a * (.5 + k) * (.7 + .3 * a2), f = 180 + (500 + 500 * k) * a * (.7 + .3 * a2) + 20 * a3; y += wind[type] * gu * (3 * snd_svf(&s[0], pi, f, .9, SND_BP) + .7 * snd_svf(&s[1], pi, f * 2.6, 6 - 2 * k, SND_BP) + 2 * lp); }
            switch (type) {
            case RAIN: case STORM: y += (.10 + .45 * k) * (.9 + .1 * a2) * (.6 * snd_svf(&s[2], w, 5200, .5, SND_BP) + .5 * snd_svf(&s[3], w, 1100, .5, SND_BP)); break;
            case SEA: { const double x = snd_ph(&wp, 1 / (per * SND_SR)), sw = x < .35 ? pow(x / .35, 2.5) : pow(1 - (x - .35) / .65, 2.2), sz = sw * (.6 + .4 * a);
                y += (.5 + k) * (.12 + sz) * snd_svf(&s[2], pi, 350 + 5200 * sz, .55, SND_LP) + 2.5 * lp * (.3 + sz); break; }
            case STREAM: y += (.2 + .5 * k) * (.45 * snd_svf(&s[2], w, 900 + 250 * a3, .8, SND_BP) + .22 * snd_svf(&s[3], w, 3200, .6, SND_BP)); break;
            case FIRE: y += (.5 + k) * (.75 + .25 * a3) * (2.2 * lp + .16 * snd_svf(&s[2], w, 700 + 300 * a, .6, SND_BP)) + .02 * w * a2; break;
            case FOREST: case NIGHT: case SWAMP: y += .035 * snd_svf(&s[2], w, 6000, .5, SND_BP) * (.5 + a); break;
            case CITY: lp2 += al * .6 * (lp - lp2); y += (1.2 + k) * (6 * lp2 + .10 * snd_svf(&s[2], pi, 420, .5, SND_BP) + .05 * pi); break;
            case CAVE: y += .8 * lp * (.5 + .5 * a) + .25 * snd_svf(&s[2], pi, 130 + 30 * a, 5, SND_BP); break;
            case UNDER: y += 1.4 * snd_svf(&s[2], pi, 170 + 120 * a, 1.2, SND_LP) + 1.5 * lp; break;
            case DESERT: y += .07 * a * a * snd_svf(&s[2], w, 6500, .7, SND_BP); break;
            case FACTORY: { const double h = snd_ph(&p1, 58.0 / SND_SR), m = snd_ph(&p2, 2.0 / SND_SR); y += .20 * tanh(2 * sin(2 * SND_PI * h)) + .08 * sin(6 * SND_PI * h) + (.3 + .4 * k) * exp(-9 * m) * snd_svf(&s[2], w, 1900, .6, SND_BP) + .9 * lp + .10 * pi; break; }
            case SPACE: { const double pk3 = snd_pink(&pk2, snd_w(r)); y += .9 * snd_svf(&s[2], pi, 90 + 60 * a, 4, SND_BP) + .35 * snd_svf(&s[3], pk3, 420 + 300 * a2, 12, SND_BP) + .22 * snd_svf(&s[4], pk3, 830 + 80 * a, 20, SND_BP); break; }
            default: break;
            }
            b.d[(size_t)i * ch + c] = (float)y;
        }
    }
    /* eventos soltos */
    #define SND_EACH(rate) for (double t = snd_poisson(r, rate); t < T; t += snd_poisson(r, rate))
    if (type == RAIN || type == STORM) { SND_EACH(60 + 340 * k) { if (snd_u(r) < .5) snd_bubble(o, r, t, snd_rl(r, .5, 2), .16 * snd_u(r), snd_w(r)); else snd_ring(o, t, snd_rl(r, 1500, 9000), .006, .2 * pow(snd_u(r), 2), 0, snd_w(r)); } }
    if (type == STORM) SND_EACH(.12) { double at = t; const double pan = .7 * snd_w(r); for (int i = 0; i < 8 && at < T; i++) { snd_burst(o, r, at, .03 + .05 * i, 1.6 + .3 * i, 900 / (1 + i), .5, SND_LP, 1.5 * snd_r(r, .4, 1) / (1 + .2 * i), pan); at += snd_r(r, .05, .4); } }
    if (type == STREAM) SND_EACH(130 + 200 * k) snd_bubble(o, r, t, snd_rl(r, .9, 6), .22 * pow(snd_u(r), 1.6), snd_w(r));
    if (type == UNDER) SND_EACH(.7 + k) { const double R = snd_rl(r, 2.5, 9), pan = .8 * snd_w(r); double u = t; for (int i = 0; i < 7; i++) { snd_bubble(o, r, u, R * snd_r(r, .7, 1.2), .25 * snd_u(r), pan); u += snd_r(r, .03, .1); } }
    if (type == FIRE) SND_EACH(5 + 14 * k) { const double pan = .6 * snd_w(r); double u = t; for (int i = 1 + snd_i(r, 5); i > 0; i--) { snd_burst(o, r, u, .0004, snd_rl(r, .003, .018), snd_rl(r, 900, 6500), 1.2, SND_BP, .9 * pow(snd_u(r), 2), pan); u += snd_r(r, .004, .05); } }
    if (type == FOREST) SND_EACH(.45 + .8 * k) { const double p = snd_r(r, .62, 1.25), pan = .9 * snd_w(r), a = .22 * snd_r(r, .15, 1); double u = t; for (int i = 2 + snd_i(r, 6); i > 0; i--) { snd_voice(o, r, &snd_voices[14], u, p * snd_r(r, .92, 1.08), a, pan); u += snd_r(r, .1, .2); } }
    if (type == NIGHT || type == SWAMP) for (int c = 0; c < 3; c++) {      /* grilos: trens de tres estalos agudos, cada um no seu ritmo */
        const double f = snd_r(r, 3900, 4900), per = snd_r(r, .45, .8), pan = snd_w(r), a = snd_r(r, .03, .09) * (.5 + k);
        for (double t = snd_u(r) * per; t < T; t += per * snd_r(r, .97, 1.03)) for (int i = 0; i < 3; i++) { const int s0 = (int)((t + i * .032) * SND_SR), m = (int)(.022 * SND_SR); for (int q = 0; q < m; q++) snd_pan(o, s0 + q, a * sin(SND_PI * q / m) * sin(2 * SND_PI * f * q / SND_SR), pan); }
    }
    if (type == NIGHT) SND_EACH(.07) { const double pan = .8 * snd_w(r); for (int i = 0; i < 3; i++) snd_voice(o, r, &snd_voices[13], t + i * .6, 1, .10, pan); }
    if (type == SWAMP) { SND_EACH(.7 + k) { const double pan = .9 * snd_w(r), p = snd_r(r, .7, 1.4); for (int i = 0; i < 3; i++) snd_voice(o, r, &snd_voices[16], t + i * .45, p, .16, pan); } SND_EACH(2) snd_bubble(o, r, t, snd_rl(r, 5, 14), .22 * snd_u(r), snd_w(r)); }
    if (type == CITY) SND_EACH(.15 + .3 * k) {      /* carro que passa: ruido de pneu que cresce e some, de um lado ao outro */
        const double d = snd_r(r, 2.5, 5), dir = snd_u(r) < .5 ? 1 : -1, a = snd_r(r, .2, .5); SndSvf s = {0}; const int s0 = (int)(t * SND_SR), m = (int)(d * SND_SR);
        for (int q = 0; q < m; q++) { const double x = (double)q / m, e = pow(sin(SND_PI * x), 3); snd_pan(o, s0 + q, a * e * snd_svf(&s, snd_w(r), 500 + 900 * e, .6, SND_BP), dir * (2 * x - 1)); }
    }
    if (type == CAVE) SND_EACH(.8 + 1.5 * k) { const double R = snd_rl(r, 1.4, 3.4), pan = .8 * snd_w(r); for (int e = 0; e < 6; e++) snd_bubble(o, r, t + e * .19, R, .4 * pow(.5, e), pan * (e & 1 ? -1 : 1)); }
    if (type == FACTORY) SND_EACH(.4 + k) snd_hit(o, r, 1, t, snd_rl(r, .7, 3), .6, .18 * snd_u(r), .8 * snd_w(r));
    #undef SND_EACH
    snd_loop_xfade(&b, n); return b;
}
