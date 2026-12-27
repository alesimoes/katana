/* ---------- studio/audio/sfx.c: efeitos curtos: passos, batidas, objetos e armas, interface ----------
 * Tres modelos fisicos simples cobrem quase tudo: corpo que ressoa (modos amortecidos), monte de graos (colisoes ao acaso no ritmo da forca)
 * e agua (bolhas). As tabelas dizem quanto de cada um. */
static const float snd_bar[] = {1, 2.757f, 5.404f, 8.933f, 13.34f, 18.64f}, snd_plate[] = {1, 1.42f, 2.05f, 2.31f, 2.92f, 3.47f, 4.12f, 4.89f, 5.53f, 6.62f, 7.95f, 9.31f, 11.2f, 13.1f},
    snd_glass[] = {1, 2.32f, 4.25f, 6.63f, 9.38f, 12.2f}, snd_block[] = {1, 1.58f, 2.14f, 2.65f, 3.36f, 4.1f, 5.2f}, snd_box[] = {1, 1.31f, 1.72f, 2.28f, 2.61f, 3.4f, 4.3f, 5.7f};

/* ---- passos ---- */
#define SND_STEP_TYPES "concrete|wood|metal|tile|gravel|sand|snow|grass|leaves|mud|water|carpet"
typedef struct { float thump, tf, modal, f1, t60, damp, tc; float grain, rate, flo, fhi, gt; float noise, nf, bub; } SndFloor;
static const SndFloor snd_floors[] = {
    /*            baque  Hz   modos f1    t60   amort contato  graos  /s    de    a      dur s    ruido Hz   bolhas */
    /*concrete*/ {.55f,  85, .35f, 420, .035f, .6f, .0011f,   .10f,  300, 1500, 6000, .0040f,  .30f, 2600,  0},
    /*wood*/     {.60f, 110, .90f, 165, .16f,  .5f, .0016f,   .03f,  120,  900, 3500, .0060f,  .16f, 1500,  0},
    /*metal*/    {.40f,  95, .85f, 260, .65f, .18f, .0005f,   .03f,  120, 2500, 8000, .0060f,  .12f, 3500,  0},
    /*tile*/     {.35f, 100, .55f, 900, .045f, .4f, .0004f,   .04f,  150, 3000, 9000, .0030f,  .22f, 4200,  0},
    /*gravel*/   {.35f,  75, .00f, 300, .03f,  .5f, .0010f,  1.00f, 1100, 1200, 7500, .0055f,  .22f, 3000,  0},
    /*sand*/     {.40f,  65, .00f, 300, .03f,  .5f, .0010f,   .35f, 3500, 2500, 9000, .0018f,  .45f, 3400,  0},
    /*snow*/     {.40f,  70, .00f, 300, .03f,  .5f, .0010f,   .90f,  900,  700, 3200, .0080f,  .22f, 1500,  0},
    /*grass*/    {.40f,  70, .00f, 300, .03f,  .5f, .0010f,   .30f,  900, 2500, 9500, .0030f,  .42f, 4300,  0},
    /*leaves*/   {.25f,  70, .00f, 300, .03f,  .5f, .0010f,  1.00f,  420, 1800,11000, .0100f,  .25f, 5200,  0},
    /*mud*/      {.50f,  60, .00f, 300, .03f,  .5f, .0010f,   .10f,  300,  400, 1500, .0090f,  .55f,  650, .45f},
    /*water*/    {.25f,  70, .00f, 300, .03f,  .5f, .0010f,   .10f,  500, 1500, 6000, .0040f,  .70f, 1900, 1.0f},
    /*carpet*/   {.70f,  70, .00f, 300, .03f,  .5f, .0040f,   .05f,  300,  800, 2500, .0030f,  .16f,  700,  0},
};
/* um apoio do pe: `press` segundos de pressao a partir de t0, com a forca subindo rapido e caindo devagar */
static void snd_contact(SndBuf *b, SndRng *r, const SndFloor *f, double t0, double press, double amp, double size, double hard) {
    if (f->thump > 0) snd_ring(b, t0, f->tf / size * snd_r(r, .93, 1.07), .11 * size, f->thump * amp, -f->tf * 2, 0);
    if (f->modal > 0) snd_strike(b, r, t0, f->f1 / sqrt(size) * snd_r(r, .94, 1.06), snd_block, 7, f->t60, f->damp, f->tc / hard, f->modal * amp * .8, .03, 0);
    if (f->grain > 0) for (double t = snd_poisson(r, f->rate * 2); t < press;) {
        const double x = t / press, force = pow(x, .3) * (1 - x) * 1.6, e = amp * f->grain * force * pow(snd_u(r), 2.2);
        const double fq = snd_rl(r, f->flo, f->fhi); snd_ring(b, t0 + t, fq, f->gt * 6.9 * sqrt(f->flo * 2 / fq) * snd_r(r, .5, 1.5), e, 0, 0);
        t += snd_poisson(r, f->rate * (.15 + force));
    }
    if (f->noise > 0) snd_burst(b, r, t0, press * .12, press * .9, f->nf / sqrt(size), .7, f->nf < 2000 ? SND_LP : SND_BP, f->noise * amp, 0);
    if (f->bub > 0) for (double t = snd_poisson(r, 90); t < press * 1.8; t += snd_poisson(r, 90 * f->bub)) snd_bubble(b, r, t0 + t, snd_rl(r, 1.6, 8), .30 * f->bub * amp * snd_u(r), 0);
}
static SndBuf snd_mk_step(int type, const SndJ *j, SndRng *r) {
    const double weight = sndj_num(j, "weight", 1, .2, 5), speed = sndj_num(j, "speed", 1, .4, 3), size = pow(weight, .33);
    const SndFloor *f = &snd_floors[type]; const double roll = .115 / speed, press = snd_clamp(.13 / sqrt(speed), .05, .22) * size;
    SndBuf b = snd_new(.08 + roll + press * 2 + f->t60 + .12, 1);
    snd_contact(&b, r, f, .004, press * .7, snd_r(r, .85, 1.1), size, speed);                /* calcanhar */
    snd_contact(&b, r, f, .004 + roll * snd_r(r, .9, 1.1), press, snd_r(r, .45, .65) * (speed > 1.5 ? 1.5 : 1), size * .8, speed);      /* planta */
    return b;
}

/* ---- batidas entre corpos ---- */
#define SND_HIT_TYPES "wood|metal|glass|stone|plastic|flesh|ceramic|dirt"
typedef struct { const float *m; int n; float f1, t60, damp, tc, noise, nf, nt, thump; } SndMat;
static const SndMat snd_mats[] = {
    {snd_bar,    6,  310, .16f, .45f, .0009f, .25f, 2200, .020f, .35f}, {snd_plate, 14,  520, 1.70f, .22f, .0002f, .15f, 6000, .012f, .10f},
    {snd_glass,  6, 1650, .75f, .25f, .0001f, .12f, 8000, .008f, .02f}, {snd_block,  7,  700, .045f, .35f, .0004f, .55f, 2800, .030f, .50f},
    {snd_box,    8,  420, .060f, .30f, .0008f, .20f, 2500, .012f, .15f}, {snd_block, 3,  120, .050f, .80f, .0040f, .55f,  900, .050f, 1.0f},
    {snd_glass,  6, 1050, .30f, .35f, .0002f, .20f, 6000, .010f, .05f}, {snd_block,  3,  150, .040f, .80f, .0040f, .70f,  700, .070f, .90f},
};
static void snd_hit(SndBuf *b, SndRng *r, int m, double t, double size, double force, double amp, double pan) {
    const SndMat *a = &snd_mats[m];
    snd_strike(b, r, t, a->f1 / size * snd_r(r, .96, 1.04), a->m, a->n, a->t60 * sqrt(size), a->damp, a->tc * size / force, amp * .7, .015, pan);
    snd_burst(b, r, t, .0006, a->nt * (.6 + .4 * size), a->nf * sqrt(force) / sqrt(size), .7, a->nf < 1000 ? SND_LP : SND_BP, amp * a->noise * force, pan);
    if (a->thump > 0) snd_ring(b, t, 95 / size, .09 * size, amp * a->thump, -120 / size, pan);
}
static SndBuf snd_mk_hit(int type, const SndJ *j, SndRng *r) {
    const double size = sndj_num(j, "size_factor", 1, .1, 10), force = sndj_num(j, "force", 1, .1, 3), broken = sndj_num(j, "break", 0, 0, 1);
    SndBuf b = snd_new(.12 + snd_mats[type].t60 * sqrt(size) * 1.25 + (broken > 0 ? .9 + .3 * size : 0), 1);
    snd_hit(&b, r, type, .002, size, force, 1, 0);
    if (broken > 0) {      /* quebra: rajada de estalos e pedacos cada vez menores que caem e quicam */
        const int n = (int)(14 + 40 * broken);
        for (int i = 0; i < n; i++) {
            const double s = size * snd_rl(r, .08, .45); double t = .004 + .7 * pow(snd_u(r), 2.4) * (.6 + .4 * size), v = .55 * snd_u(r) * pow(s / size, .4);
            for (int k = 0; k < 3; k++) { snd_hit(&b, r, type, t, s, force, v, 0); t += .11 * snd_u(r) * (3 - k); v *= .45; }
        }
        snd_burst(&b, r, .002, .002, .16 * size, 2500, .6, SND_BP, .7 * broken, 0);
    }
    return b;
}

/* ---- objetos, armas, magia ---- */
#define SND_FX_TYPES "whoosh|sword|arrow|punch|gunshot|explosion|laser|magic|heal|jump|land|coin|door|door_open|chest|lock|lever|splash|thunder|rockfall|armor|cloth|heartbeat|teleport"
/* golpe no ar: ruido cujo tom acompanha a velocidade do objeto */
static void snd_whoosh(SndBuf *b, SndRng *r, double t0, double len, double f, double q, double amp) {
    SndSvf s = {0}, s2 = {0}; const int m = (int)(len * SND_SR), a = (int)(t0 * SND_SR);
    for (int i = 0; i < m; i++) {
        const double x = (double)i / m, v = pow(sin(SND_PI * pow(x, .75)), 2), w = snd_w(r);
        snd_pan(b, a + i, amp * v * v * (1.6 * snd_svf(&s, w, f * (.35 + .9 * v), q, SND_BP) + .5 * snd_svf(&s2, w, f * 2.7 * (.35 + .9 * v), q, SND_BP)), 0);
    }
}
/* atrito que prende e solta: pulsos irregulares numa tabua (dobradica) */
static void snd_creak(SndBuf *b, SndRng *r, double t0, double len, double rate, double amp) {
    SndWalk w; snd_walk_set(&w, r, 5);
    for (double t = 0; t < len;) {
        const double x = t / len, e = sin(SND_PI * x); double v = 0; for (int i = 0; i < 200; i++) v = snd_walk(&w, r);
        snd_strike(b, r, t0 + t, 410 * (1 + .12 * x), snd_box, 8, .035, .12, .0002, amp * e * snd_r(r, .5, 1), .01, 0);
        t += 1 / (rate * (1 + .7 * v) * (.5 + e) * snd_r(r, .9, 1.1));
    }
}
static void snd_jingle(SndBuf *b, SndRng *r, double t0, double len, double rate, double f, double amp) {      /* pecas de metal soltas */
    for (double t = snd_poisson(r, rate); t < len; t += snd_poisson(r, rate)) {
        const double e = sin(SND_PI * snd_clamp(t / len, 0, 1));
        snd_strike(b, r, t0 + t, f * snd_r(r, .7, 1.5), snd_plate, 8, snd_r(r, .04, .12), .1, .00005, amp * e * pow(snd_u(r), 1.8), .06, 0);
    }
}
static void snd_tone(SndBuf *b, double t0, double len, double f0, double f1, double amp, int shape) {      /* tom que desliza; forma: 0 seno, 1 triangulo, 2 quadrada, 3 sino */
    const int a = (int)(t0 * SND_SR), m = (int)(len * SND_SR); double p = 0, q = 0;
    for (int i = 0; i < m && a + i < b->n; i++) {
        const double x = (double)i / m, f = f0 * pow(f1 / f0, x), dt = f / SND_SR, y = snd_ph(&p, dt), at = snd_clamp(i / (.003 * SND_SR), 0, 1); double e = at * pow(1 - x, 1.6), v;
        if (shape == 0) v = sin(2 * SND_PI * y);
        else if (shape == 1) v = 1.2 * (sin(2 * SND_PI * y) - sin(6 * SND_PI * y) / 9 + sin(10 * SND_PI * y) / 25);
        else if (shape == 2) v = .5 * snd_square(y, dt);
        else { const double z = snd_ph(&q, dt * 3.51); v = sin(2 * SND_PI * y + 2.2 * (1 - x) * (1 - x) * sin(2 * SND_PI * z)); e = at * exp(-5 * x) * (1 - x); }
        snd_pan(b, a + i, amp * e * v, 0);
    }
}
static void snd_blast(SndBuf *b, SndRng *r, double t0, double len, double f0, double f1, double amp) {      /* rajada cujo agudo morre primeiro */
    SndSvf s = {0}; const int a = (int)(t0 * SND_SR), m = (int)(len * SND_SR);
    for (int i = 0; i < m && a + i < b->n; i++) {
        const double x = (double)i / m, e = snd_clamp(i / (.0008 * SND_SR), 0, 1) * exp(-6 * x) * (1 - x);
        snd_pan(b, a + i, tanh(2.2 * amp * e * snd_svf(&s, snd_w(r), f1 + (f0 - f1) * exp(-9 * x), .6, SND_LP)), 0);
    }
}
static SndBuf snd_mk_fx(int type, const SndJ *j, SndRng *r) {
    static const float len[] = {.45f, 1.7f, .7f, .32f, 1.6f, 3.6f, .45f, 1.7f, 1.5f, .3f, .4f, .75f, .9f, 1.6f, 1.6f, .35f, .5f, 1.3f, 6.5f, 2.8f, .7f, .5f, 1.0f, 1.3f};
    const double k = sndj_num(j, "size_factor", 1, .3, 4), L = sndj_num(j, "seconds", len[type] * sqrt(k), .1, 20), S = L / len[type]; SndBuf b = snd_new(L, 1); SndBuf *o = &b;
    switch (type) {
    case 0: snd_whoosh(o, r, .01, L * .9, 750 / k, 1.6, 1); break;
    case 1: snd_whoosh(o, r, 0, .16, 1500 / k, 2, .25); snd_strike(o, r, .1, 780 / k, snd_bar, 6, 1.2 * S, .07, .00005, .8, .02, 0); snd_strike(o, r, .1, 1130 / k, snd_plate, 14, .8 * S, .06, .00005, .5, .03, 0);
        for (double t = .102; t < .19; t += snd_r(r, .004, .012)) snd_strike(o, r, t, snd_rl(r, 1800, 4200), snd_bar, 5, .1, .1, .00003, .22 * snd_u(r), .05, 0);
        snd_burst(o, r, .1, .0005, .03, 5000, .7, SND_HP, .5, 0); break;
    case 2: snd_burst(o, r, .003, .002, .03, 1800, .8, SND_BP, .7, 0); snd_ring(o, .003, 190 / k, .16, .6, -60, 0); snd_whoosh(o, r, .02, .22 * S, 2600, 2.5, .35);
        snd_hit(o, r, 0, .3 * S, .7, 1.6, .9, 0); for (int i = 0; i < 9; i++) snd_ring(o, .3 * S + i * .018, 105, .03, .35 * (i % 2 ? -1 : 1) * exp(-i * .35), 0, 0); break;      /* haste vibrando no alvo */
    case 3: snd_ring(o, .003, 105 / k, .13, 1, -350, 0); snd_burst(o, r, .003, .001, .05, 1300, .7, SND_LP, 1.1, 0); snd_burst(o, r, .003, .0005, .018, 3200, .8, SND_BP, .5, 0); break;
    case 4: snd_blast(o, r, .002, .05, 16000, 3000, 1.6); snd_blast(o, r, .004, .5 * S, 5000, 250, 1.1); snd_ring(o, .003, 85 / k, .22, .9, -120, 0);
        for (int i = 0; i < 5; i++) snd_blast(o, r, .09 + .16 * i * snd_r(r, .8, 1.2), .7, 1400 / (1 + i), 200, .16 / (1 + i));
        break;
    case 5: snd_blast(o, r, .002, .09, 14000, 1500, 1.5); snd_blast(o, r, .004, L * .9, 2600 / k, 60, 1.6); snd_ring(o, .004, 62 / k, .9 * S, 1.1, -22, 0);
        for (double t = .25; t < L * .8; t += snd_poisson(r, 22)) snd_hit(o, r, 3, t, snd_rl(r, .25, 1.2), 1, .16 * snd_u(r) * (1 - t / L), 0);
        break;
    case 6: snd_tone(o, .001, L * .9, 2600 / k, 190 / k, .8, 2); snd_tone(o, .001, L * .7, 3900 / k, 240 / k, .4, 0); snd_burst(o, r, .001, .001, .03, 5000, .7, SND_HP, .3, 0); break;
    case 7: case 23: for (int i = 0; i < 26; i++) { const double x = i / 26., f = (type == 7 ? 520 : 260) * pow(2, (type == 7 ? x * 2 : 3 * x * x)) * pow(2, (double[]){0, 2, 4, 7, 9}[snd_i(r, 5)] / 12); snd_tone(o, .02 + x * L * .5, L * .45, f, f * 1.004, .16, 3); }
        snd_whoosh(o, r, .01, L * .75, type == 7 ? 3200 : 1200, 3, .6); if (type == 23) { snd_tone(o, .01, L * .55, 90, 1400, .35, 0); snd_ring(o, L * .55, 70, .3, .8, -60, 0); } break;
    case 8: for (int i = 0; i < 5; i++) snd_tone(o, .01 + i * .11 * S, L - .02 - i * .11 * S, 523.25 * pow(2, (double[]){0, 4, 7, 12, 16}[i] / 12), 523.25 * pow(2, (double[]){0, 4, 7, 12, 16}[i] / 12), .3, 3);
        break;
    case 9: snd_tone(o, .001, L * .85, 240 / k, 620 / k, .7, 1); snd_whoosh(o, r, 0, L * .8, 900, 1.5, .3); break;
    case 10: snd_ring(o, .002, 80 / k, .2, 1, -120, 0); snd_burst(o, r, .002, .002, .09, 900, .7, SND_LP, .8, 0); snd_contact(o, r, &snd_floors[4], .004, .1, .2, 1, 1); break;
    case 11: snd_strike(o, r, .001, 1975, snd_bar, 3, .35, .4, .00005, .45, .001, 0); snd_tone(o, .001, .08, 987.77, 987.77, .45, 1); snd_tone(o, .075, L - .08, 1318.5, 1318.5, .55, 1); break;
    case 12: snd_whoosh(o, r, 0, .22, 420, 1, .2); snd_strike(o, r, .2, 88 / k, snd_box, 8, .26, .3, .0014, 1.2, .02, 0); snd_burst(o, r, .2, .001, .09, 700, .7, SND_LP, .9, 0); snd_hit(o, r, 1, .235, .5, 1, .16, 0); break;
    case 13: snd_hit(o, r, 1, .01, .45, 1, .2, 0); snd_creak(o, r, .12, L - .4, 34, .8); break;
    case 14: snd_hit(o, r, 1, .01, .4, 1, .35, 0); snd_creak(o, r, .1, L * .5, 46, .6); snd_hit(o, r, 0, L * .68, 1.7, .7, .9, 0); snd_jingle(o, r, L * .7, .22, 60, 2600, .2); break;
    case 15: snd_hit(o, r, 1, .004, .3, 1.4, .5, 0); snd_hit(o, r, 1, .075, .42, 1.4, .8, 0); snd_burst(o, r, .075, .001, .02, 3000, .8, SND_BP, .5, 0); break;
    case 16: for (int i = 0; i < 5; i++) snd_hit(o, r, 1, .005 + i * .045, .4, 1, .25, 0);
        snd_hit(o, r, 1, .25, 1.1, 1, .8, 0); snd_ring(o, .25, 110, .12, .6, -60, 0); break;
    case 17: snd_ring(o, .002, 90 / k, .15, .7, -100, 0); snd_burst(o, r, .002, .012, .5 * S, 1700 / sqrt(k), .5, SND_BP, 1.3, 0); snd_burst(o, r, .05, .1, .5 * S, 4500, .6, SND_BP, .35, 0);
        for (double t = .03; t < L * .85; t += snd_poisson(r, 120 * (1 - t / L) + 5)) snd_bubble(o, r, t, snd_rl(r, 1.2, 9 * k), .35 * snd_u(r) * (1 - t / L), 0);
        break;
    case 18: { double t = .01; for (int i = 0; i < 14; i++) { const double far = (double)i / 14; snd_blast(o, r, t, 1.3 + 2 * far, (3200 - 2700 * far) / k, 45, (i ? .6 : 1.2) * (1 - .6 * far) * snd_r(r, .4, 1)); t += snd_r(r, .03, .1) + .35 * far * snd_u(r) * S; } break; }
    case 19: for (double t = .004; t < L * .8; t += snd_poisson(r, 26)) { const double x = t / L; snd_hit(o, r, 3, t, k * snd_rl(r, .4, 2.6), 1, sin(SND_PI * pow(x + .05, .6)) * pow(snd_u(r), 1.5), 0); }
        snd_burst(o, r, .002, .5, L * .8, 260, .6, SND_LP, 1.3, 0); break;
    case 20: snd_jingle(o, r, .002, L * .75, 130, 2300 / k, .8); snd_contact(o, r, &snd_floors[11], .01, .2, .15, 1, 1); break;
    case 21: { SndWalk w; SndSvf s = {0}; snd_walk_set(&w, r, 28); for (int i = 0; i < b.n; i++) { const double x = (double)i / b.n, g = pow(.5 + .5 * snd_walk(&w, r), 2); b.d[i] += (float)(sin(SND_PI * x) * (.15 + g) * snd_svf(&s, snd_w(r), 2600 + 2200 * g, .7, SND_BP)); } break; }
    case 22: snd_ring(o, .004, 58, .17, 1, -60, 0); snd_burst(o, r, .004, .01, .06, 160, .7, SND_LP, 1.5, 0); snd_ring(o, .29 * S, 68, .13, .7, -60, 0); snd_burst(o, r, .29 * S, .008, .05, 200, .7, SND_LP, 1, 0); break;
    }
    return b;
}

/* ---- interface: notas curtas numa tabela ---- */
#define SND_UI_TYPES "click|hover|confirm|cancel|error|open|close|notify|levelup|gameover|pause|tick"
typedef struct { float t, len, f0, f1, amp; int shape; } SndUi;
static const SndUi snd_ui[][6] = {
    {{0, .035f, 1900, 1100, .8f, 0}, {0, .012f, 4200, 3000, .4f, 0}}, {{0, .05f, 1200, 1350, .5f, 0}},
    {{0, .10f, 659, 659, .6f, 1}, {.075f, .22f, 988, 988, .7f, 1}}, {{0, .10f, 659, 640, .6f, 1}, {.075f, .20f, 440, 430, .6f, 1}},
    {{0, .13f, 196, 185, .7f, 2}, {.15f, .22f, 165, 155, .7f, 2}}, {{0, .18f, 330, 880, .6f, 1}, {.06f, .18f, 660, 1320, .25f, 0}},
    {{0, .18f, 880, 330, .6f, 1}, {.02f, .15f, 1320, 660, .25f, 0}}, {{0, .55f, 1047, 1047, .55f, 3}, {.13f, .7f, 1568, 1568, .5f, 3}},
    {{0, .16f, 523, 523, .5f, 2}, {.11f, .16f, 659, 659, .5f, 2}, {.22f, .16f, 784, 784, .5f, 2}, {.33f, .7f, 1047, 1047, .55f, 2}, {.33f, .8f, 1319, 1319, .35f, 3}},
    {{0, .30f, 440, 436, .6f, 1}, {.26f, .30f, 392, 388, .6f, 1}, {.52f, .30f, 330, 326, .6f, 1}, {.78f, .9f, 220, 212, .7f, 1}},
    {{0, .09f, 784, 784, .5f, 1}, {.09f, .16f, 523, 523, .5f, 1}}, {{0, .018f, 2400, 2100, .7f, 0}},
};
static SndBuf snd_mk_ui(int type, const SndJ *j, SndRng *r) {
    const double tune = pow(2, sndj_num(j, "semitones", 0, -24, 24) / 12) * (1 + .002 * snd_w(r)); double L = 0;
    for (int i = 0; i < 6; i++) if (snd_ui[type][i].t + snd_ui[type][i].len > L) L = snd_ui[type][i].t + snd_ui[type][i].len;
    SndBuf b = snd_new(L + .02, 1);
    for (int i = 0; i < 6 && snd_ui[type][i].len > 0; i++) { const SndUi *u = &snd_ui[type][i]; snd_tone(&b, .001 + u->t, u->len, u->f0 * tune, u->f1 * tune, u->amp, u->shape); }
    return b;
}
