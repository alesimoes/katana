/* ---------- studio/audio/music.c: musica instrumental composta e tocada por regras ----------
 * Harmonia por graus da escala com conducao de vozes; melodia de um motivo repetido, transposto e resolvido; baixo, arpejo e percussao por padroes.
 * Cinco camadas de mesmo tamanho exato, que o jogo sobe e desce conforme a intensidade. Sem voz (decisao do dono). */
#define SND_INSTR "pad|strings|pluck|piano|flute|brass|bell|bass|marimba|chip|organ|drums"
enum { AI_PAD, AI_STR, AI_PLUCK, AI_PIANO, AI_FLUTE, AI_BRASS, AI_BELL, AI_BASS, AI_MARIMBA, AI_CHIP, AI_ORGAN, AI_DRUMS };
#define SND_DRUMS "kick|snare|hat|open|tom|taiko|shaker|crash|rim"
enum { AD_KICK, AD_SNARE, AD_HAT, AD_OPEN, AD_TOM, AD_TAIKO, AD_SHAKER, AD_CRASH, AD_RIM };

/* soma no som; em loop, a cauda que passa do fim cai no comeco: a emenda e exata */
static void snd_mixw(SndBuf *b, int i, double v, double pan) { if (i >= b->n) { if (!b->loop) return; i %= b->n; } snd_pan(b, i, v, pan); }
static void snd_note(SndBuf *b, SndRng *r, int ins, double at, double len, double hz, double vel, double pan) {
    static const float A[] = {.35f, .07f, .001f, .002f, .05f, .035f, .001f, .006f, .001f, .003f, .02f}, R[] = {.9f, .25f, .25f, .22f, .12f, .12f, 1.2f, .08f, .3f, .03f, .08f};
    const int s = (int)at; const double rel = R[ins], att = fmin(A[ins], len * .5), T = len + rel; const int m = (int)(T * SND_SR), nv = ins == AI_PAD ? 5 : ins == AI_STR ? 4 : 1;
    double p[6], dt[6]; SndSvf f[2]; memset(f, 0, sizeof f); for (int k = 0; k < 6; k++) { p[k] = snd_u(r); dt[k] = hz / SND_SR * pow(2, (k - (nv - 1) / 2.) * .055 / 12); }
    if (hz > SND_SR * .4 || hz < 15) return;
    if (ins == AI_PLUCK) {      /* corda dedilhada (Karplus-Strong) com atraso fracionario */
        const double P = SND_SR / hz - .5, fr = P - floor(P), g = pow(10, -3 / (hz * (.8 + 260 / hz))); const int N = (int)P + 2; float *d = snd_alloc(N, sizeof *d); double z = 0, l = 0;
        for (int i = 0; i < N; i++) { l += (.25 + .6 * vel) * (snd_w(r) - l); d[i] = (float)l; }
        double mean = 0; for (int i = 0; i < N; i++) mean += d[i];
        for (int i = 0; i < N; i++) d[i] -= (float)(mean / N);
        for (int i = 0; i < m; i++) {
            const int w = i % N; const double y = (1 - fr) * d[(w + 2) % N] + fr * d[(w + 1) % N], o = .5 * (y + z) * g, t = (double)i / SND_SR; z = y; d[w] = (float)o;
            snd_mixw(b, s + i, .9 * vel * o * snd_clamp(t / .001, 0, 1) * (t > len ? pow(1 - (t - len) / rel, 2) : 1), pan);
        }
        snd_drop(d); return;
    }
    if (ins == AI_PIANO || ins == AI_MARIMBA) {
        static const float mm[] = {1, 3.93f, 9.6f}; const int H = ins == AI_PIANO ? 14 : 3;
        for (int k = 1; k <= H; k++) {
            const double fk = ins == AI_PIANO ? hz * k * sqrt(1 + .0004 * k * k) : hz * mm[k - 1]; if (fk > SND_SR * .42) break;
            const double amp = vel * .5 * (ins == AI_PIANO ? pow(k, -1.25 + .5 * vel) * fabs(sin(SND_PI * k / 7.8)) * 1.6 : 1. / (k * k * 1.2)), d = ins == AI_PIANO ? 3.4 * pow(220 / hz, .45) / (1 + .28 * k) : .55 * pow(330 / hz, .5) / (k * k);
            const double w = 2 * SND_PI * fk / SND_SR, de = exp(-6.9 / (d * SND_SR)), cw = 2 * cos(w); double e = amp, y1 = 0, y2 = -sin(w);
            for (int i = 0; i < m; i++) { const double t = (double)i / SND_SR, y = y1; y1 = cw * y - y2; y2 = y; snd_mixw(b, s + i, e * y * snd_clamp(t / .002, 0, 1) * (t > len ? pow(1 - (t - len) / rel, 2) : 1), pan); e *= de; }
        }
        return;
    }
    for (int i = 0; i < m; i++) {
        const double t = (double)i / SND_SR, en = snd_clamp(t / att, 0, 1) * (t > len ? pow(1 - (t - len) / rel, 2) : 1), vib = 1 + .005 * snd_clamp((t - .18) * 3, 0, 1) * sin(2 * SND_PI * 5.3 * t); double y = 0, l = 0;
        switch (ins) {
        case AI_PAD: case AI_STR:
            for (int k = 0; k < nv; k++) { const double v = snd_saw(snd_ph(&p[k], dt[k] * (ins == AI_STR ? vib : 1)), dt[k]); y += v; l += (k & 1 ? 1 : -1) * v; }
            { const double fc = ins == AI_PAD ? fmin(hz * 3.2 + 350, 3800) * (.7 + .3 * sin(2 * SND_PI * .11 * t + pan)) : fmin(hz * 4 + 900 * vel, 5200); y = .16 * snd_svf(&f[0], y, fc, .7, SND_LP); l = .10 * snd_svf(&f[1], l, fc, .7, SND_LP); } break;
        case AI_FLUTE: { const double q = 2 * SND_PI * snd_ph(&p[0], dt[0] * vib); y = .42 * (sin(q) + .22 * sin(2 * q) + .10 * sin(3 * q)) + .10 * snd_svf(&f[0], snd_w(r), hz * 2, 2, SND_BP) * (1 + 3 * exp(-t * 30)); break; }
        case AI_BRASS: { const double v = snd_saw(snd_ph(&p[0], dt[0] * vib), dt[0]) + snd_saw(snd_ph(&p[1], dt[1]), dt[1]); y = .26 * snd_svf(&f[0], v, hz * (1.5 + 6 * vel * snd_clamp(t / .07, 0, 1) * (.6 + .4 * exp(-t * 3))), .8, SND_LP); break; }
        case AI_BELL: { const double e = exp(-t * 2.6), q = 2 * SND_PI * snd_ph(&p[0], dt[0]), z = 2 * SND_PI * snd_ph(&p[1], dt[0] * 3.507); y = .38 * exp(-t * 1.7) * sin(q + 1.8 * e * vel * sin(z)); break; }
        case AI_BASS: { const double q = snd_ph(&p[0], dt[0]); y = .45 * sin(2 * SND_PI * q) + .30 * snd_svf(&f[0], snd_saw(q, dt[0]), 180 + hz * (1 + 6 * vel * exp(-t * 7)), 1, SND_LP); break; }
        case AI_CHIP: y = .24 * snd_square(snd_ph(&p[0], dt[0] * vib), dt[0]) * (.55 + .45 * exp(-t * 6)); break;
        default: { const double q = 2 * SND_PI * snd_ph(&p[0], dt[0]); y = .22 * (sin(q) + .7 * sin(2 * q) + .5 * sin(3 * q) + .35 * sin(4 * q) + .2 * sin(6 * q) + .15 * sin(8 * q)); break; }
        }
        y *= en * vel; l *= en * vel;
        if (b->ch > 1 && l != 0) { int q = s + i; if (q >= b->n) { if (!b->loop) return; q %= b->n; } const double a = (pan + 1) * SND_PI / 4; b->d[2 * (size_t)q] += (float)(y * cos(a) + l); b->d[2 * (size_t)q + 1] += (float)(y * sin(a) - l); }
        else snd_mixw(b, s + i, y, pan);
    }
}
static void snd_drum(SndBuf *b, SndRng *r, int k, double at, double vel) {
    static const float len[] = {.45f, .3f, .07f, .4f, .45f, 1.3f, .09f, 2.2f, .06f}, pan[] = {0, .05f, .3f, .3f, -.25f, 0, -.35f, .15f, -.2f}; const int m = (int)(len[k] * SND_SR), s = (int)at; double p = 0; SndSvf f[2]; memset(f, 0, sizeof f);
    const double f1 = k == AD_KICK ? 47 : k == AD_TOM ? 105 * snd_r(r, .8, 1.3) : k == AD_TAIKO ? 62 : 185;
    for (int i = 0; i < m; i++) {
        const double t = (double)i / SND_SR, w = snd_w(r), x = (double)i / m, tail = (1 - x) * snd_clamp(t / .0005, 0, 1); double y = 0;
        switch (k) {
        case AD_KICK: y = 1.1 * sin(2 * SND_PI * snd_ph(&p, f1 * (1 + 3.2 * exp(-t * 42)) / SND_SR)) * exp(-t * 9) + .25 * w * exp(-t * 300); break;
        case AD_SNARE: y = .5 * sin(2 * SND_PI * snd_ph(&p, f1 * (1 + .5 * exp(-t * 60)) / SND_SR)) * exp(-t * 26) + .75 * snd_svf(&f[0], w, 3600, .5, SND_BP) * exp(-t * 17); break;
        case AD_HAT: case AD_OPEN: y = .38 * snd_svf(&f[0], w, 8200, .8, SND_HP) * exp(-t * (k == AD_HAT ? 75 : 11)); break;
        case AD_TOM: y = .9 * sin(2 * SND_PI * snd_ph(&p, f1 * (1 + .6 * exp(-t * 25)) / SND_SR)) * exp(-t * 10) + .12 * w * exp(-t * 120); break;
        case AD_TAIKO: y = 1.2 * sin(2 * SND_PI * snd_ph(&p, f1 * (1 + .8 * exp(-t * 22)) / SND_SR)) * exp(-t * 4.5) + .5 * snd_svf(&f[0], w, 420, .7, SND_LP) * exp(-t * 22) + .12 * w * exp(-t * 150); break;
        case AD_SHAKER: y = .28 * snd_svf(&f[0], w, 6200, 1.2, SND_BP) * sin(SND_PI * pow(x, .6)); break;
        case AD_CRASH: y = .42 * (snd_svf(&f[0], w, 5200, .5, SND_HP) + .3 * snd_svf(&f[1], w, 2700, 2, SND_BP)) * exp(-t * 2.6); break;
        default: y = .6 * sin(2 * SND_PI * snd_ph(&p, 1720. / SND_SR)) * exp(-t * 110) + .2 * w * exp(-t * 260); break;
        }
        snd_mixw(b, s + i, y * vel * tail, pan[k]);
    }
}
static double snd_hz(double midi) { return 440 * pow(2, (midi - 69) / 12); }

/* ---- composicao ---- */
#define SND_MOODS "explore|calm|village|mystery|tension|combat|boss|chase|sad|victory|menu|horror|desert|space|winter"
#define SND_LAYERS "pad|bass|melody|drums|intense|mix|stinger"
#define SND_NL 5
static const double snd_enter[SND_NL] = {0, .15, .35, .55, .78};      /* intensidade em que cada camada comeca a entrar; cheia 0,12 depois */
typedef struct { int scale, bpm, bpb, minor; int pad, arp, lead, ost; int drum; float dens; } SndMood;
static const int snd_scales[][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 11}, {0, 1, 4, 5, 7, 8, 10}};
static const SndMood snd_moods[] = {      /* escala, tempo, tempos por compasso, familia de acordes (0 maior, 1 menor, 2 escura), instrumentos, bateria, notas da melodia */
    {2, 96, 4, 1, AI_STR, AI_PLUCK, AI_FLUTE, AI_STR, 1, .55f}, {0, 72, 4, 0, AI_PAD, AI_PIANO, AI_FLUTE, AI_PLUCK, 0, .35f}, {5, 108, 3, 0, AI_STR, AI_PLUCK, AI_FLUTE, AI_MARIMBA, 2, .7f},
    {4, 78, 4, 1, AI_PAD, AI_BELL, AI_FLUTE, AI_MARIMBA, 0, .35f}, {3, 88, 4, 2, AI_PAD, AI_MARIMBA, AI_STR, AI_STR, 3, .3f}, {6, 140, 4, 1, AI_STR, AI_STR, AI_BRASS, AI_BRASS, 4, .7f},
    {3, 152, 4, 2, AI_STR, AI_STR, AI_BRASS, AI_BRASS, 4, .65f}, {1, 164, 4, 1, AI_PAD, AI_CHIP, AI_STR, AI_STR, 5, .7f}, {1, 66, 4, 1, AI_STR, AI_PIANO, AI_FLUTE, AI_STR, 0, .35f},
    {0, 120, 4, 0, AI_STR, AI_PIANO, AI_BRASS, AI_BRASS, 1, .65f}, {4, 90, 4, 0, AI_PAD, AI_PIANO, AI_BELL, AI_STR, 2, .45f}, {3, 60, 4, 2, AI_PAD, AI_BELL, AI_STR, AI_STR, 3, .2f},
    {7, 100, 4, 2, AI_STR, AI_PLUCK, AI_FLUTE, AI_PLUCK, 2, .6f}, {4, 84, 4, 0, AI_PAD, AI_CHIP, AI_BELL, AI_PAD, 5, .35f}, {1, 80, 3, 1, AI_PAD, AI_BELL, AI_FLUTE, AI_STR, 0, .45f}};
static const signed char snd_prog[3][5][4] = {      /* graus de 0 a 6 */
    {{0, 4, 5, 3}, {0, 3, 0, 4}, {0, 5, 3, 4}, {0, 2, 3, 4}, {3, 0, 4, 5}}, {{0, 5, 2, 6}, {0, 3, 4, 0}, {0, 6, 5, 6}, {0, 5, 3, 4}, {0, 2, 6, 3}}, {{0, 1, 0, 6}, {0, 0, 1, 1}, {0, 5, 1, 0}, {0, 3, 1, 0}, {0, 6, 1, 0}}};
static int snd_key(const char *k) {      /* "D", "F#", "Bb" -> 0 a 11 */
    static const int s[] = {9, 11, 0, 2, 4, 5, 7}; const int c = toupper((unsigned char)k[0]);
    if (c < 'A' || c > 'G' || (k[1] && k[1] != '#' && k[1] != 'b')) snd_die("set \"key\" to \"D\"", "\"key\" must be a note from A to G, with # or b");
    return (s[c - 'A'] + (k[1] == '#') - (k[1] == 'b') + 12) % 12;
}
static int snd_deg(const SndMood *m, int root, int d) { const int o = d >= 0 ? d / 7 : -((6 - d) / 7); return root + 12 * o + snd_scales[m->scale][d - 7 * o]; }      /* grau (qualquer oitava) -> altura */

typedef struct { SndBuf l[SND_NL], sting; int n, bar, bars, bpb; double bpm; } SndSong;
static SndSong snd_compose(int mood, int key, double bpm, int bars, int ch, uint64_t seed) {
    const SndMood *m = &snd_moods[mood]; SndRng R = {seed ^ (uint64_t)(mood + 1) * 0x9E37ull}, *r = &R; SndSong s; memset(&s, 0, sizeof s); if (bpm <= 0) bpm = m->bpm;
    const int six = (int)(SND_SR * 15 / bpm + .5), bt = 4 * six, bar = m->bpb * bt; s.bar = bar; s.bars = bars; s.bpb = m->bpb; s.bpm = 60. * SND_SR / bt; s.n = bar * bars;
    for (int i = 0; i < SND_NL; i++) { s.l[i] = snd_newn(s.n, ch); s.l[i].loop = 1; }
    const double beat = (double)bt / SND_SR; const int root = 48 + key - (key > 7 ? 12 : 0); int deg[64], v[4] = {root + 7, root + 12, root + 16, root + 19}; const int pa = snd_i(r, 5), pb = (pa + 1 + snd_i(r, 4)) % 5;
    for (int i = 0; i < bars; i++) deg[i] = snd_prog[m->minor][(i / 4) % 2 ? pb : pa][i % 4];
    if (bars >= 4) deg[bars - 1] = m->minor == 2 ? 1 : 4;      /* o ultimo compasso pede a volta ao primeiro */
    deg[0] = 0;
    /* motivo: ritmo de dois compassos em semicolcheias e passos entre as notas */
    int on[32] = {0}, stp[32]; const int sb = m->bpb * 4; for (int i = 0; i < 2 * sb; i++) { const double p = i % 4 == 0 ? .95 : i % 2 == 0 ? .75 : .12; on[i] = snd_u(r) < p * m->dens * (i >= 2 * sb - 4 ? .25 : 1.2); stp[i] = (int[]){-2, -1, -1, 1, 1, 2, 3}[snd_i(r, 7)]; }
    on[0] = 1; const int arpp = snd_i(r, 3), ost = snd_i(r, 2); int mel = 7 + 2 * snd_i(r, 3);
    for (int i = 0; i < bars; i++) {
        const int b0 = i * bar, d = deg[i], major5 = m->minor == 1 && d == 4 && m->scale != 6; int pcs[4], nv[4];
        for (int k = 0; k < 4; k++) pcs[k] = snd_deg(m, root, d + 2 * k) + (major5 && k == 1 ? 1 : 0);      /* dominante com a sensivel */
        for (int k = 0; k < 4; k++) {      /* conducao de vozes: cada voz vai a nota do acorde mais proxima; o baixo do acorde sempre presente */
            int best = 99, bn = v[k]; for (int q = 0; q < 3; q++) { const int c = (k + q) % 3; for (int o = -24; o <= 36; o += 12) { const int z = pcs[c] + o, dd = abs(z - v[k]) + q * 2; if (z >= root + 4 && z <= root + 28 && dd < best) { int dup = 0; for (int u = 0; u < k; u++) dup |= nv[u] == z; if (!dup) { best = dd; bn = z; } } } }
            nv[k] = bn;
        }
        for (int k = 0; k < 4; k++) { v[k] = nv[k]; snd_note(&s.l[0], r, m->pad, b0, bar / (double)SND_SR * .98, snd_hz(v[k]), .5, (k - 1.5) * .35); }
        const int br = snd_deg(m, root - 12, d) - (snd_deg(m, root - 12, d) > 48 ? 12 : 0);      /* baixo */
        if (m->bpm < 85) { snd_note(&s.l[1], r, AI_BASS, b0, beat * (m->bpb - .2), snd_hz(br), .75, 0); }
        else for (int q = 0; q < m->bpb * 2; q++) if (m->bpm > 130 || q == 0 || q == 3 || (q == 5 && m->bpb == 4)) snd_note(&s.l[1], r, AI_BASS, b0 + q * 2 * six, beat * (m->bpm > 130 ? .4 : 1.1), snd_hz(br + (m->bpm > 130 && q % 4 == 3 ? 12 : 0)), q % 4 ? .6 : .8, 0);
        const int st = m->bpm > 130 ? 1 : 2;      /* arpejo */
        for (int q = 0; q < sb; q += st) { static const int pt[3][8] = {{0, 1, 2, 3, 2, 1, 2, 1}, {0, 2, 1, 3, 0, 2, 1, 3}, {0, 1, 2, 1, 3, 2, 1, 2}}; const int c = pt[arpp][(q / st) % 8]; if (m->dens < .4 && (q / st) % 2) continue; snd_note(&s.l[1], r, m->arp, b0 + q * six, beat * (m->arp == AI_STR ? .2 : .7), snd_hz(pcs[c % 3] + 12 * (c / 3) + 12), (q % 4 ? .30 : .42), .35 * (c - 1.5) / 1.5); }
        /* melodia: AABA de dois compassos; tempos fortes caem em nota do acorde */
        const int ph = (i / 2) % 4, h = (i & 1) * sb;
        for (int q = 0; q < sb; q++) {
            const int ix = h + q; if (!on[ix] || (ph == 2 && ix % 4 && snd_u(r) < .4)) continue;
            int len = 1; while (ix + len < 2 * sb && !on[ix + len] && len < 8) len++;
            mel += ph == 2 ? -stp[ix] : stp[ix]; if (mel > 14) mel -= 4;
            if (mel < 5) mel += 4;
            if (q % 4 == 0) { int best = 9, bm = mel; for (int z = mel - 2; z <= mel + 2; z++) { const int c = ((z - d) % 7 + 7) % 7; if ((c == 0 || c == 2 || c == 4) && abs(z - mel) < best) { best = abs(z - mel); bm = z; } } mel = bm; }
            if (i == bars - 1 && q >= sb - 4) mel = d + (mel > d + 4 ? 7 : 0);
            const int lift = major5 && ((mel - d) % 7 + 7) % 7 == 2; snd_note(&s.l[2], r, m->lead, b0 + q * six, len * beat / 4 * .92, snd_hz(snd_deg(m, root + 12, mel) + lift), q % 4 ? .62 : .78, .1);
        }
        for (int q = 0; q < sb; q++) {      /* percussao e a camada intensa */
            const int at = b0 + q * six, fill = i % 4 == 3 && q >= sb - 4; const double hu = snd_r(r, .85, 1); SndBuf *P = &s.l[3], *X = &s.l[4];
            switch (m->drum) {
            case 0: if (q % 4 == 2) snd_drum(P, r, AD_SHAKER, at, .5 * hu); if (q == 0) snd_drum(P, r, AD_TOM, at, .4 * hu); break;
            case 1: if (q == 0 || q == 10) snd_drum(P, r, AD_KICK, at, .7 * hu); if (q % 8 == 4) snd_drum(P, r, AD_SNARE, at, .45 * hu); if (q % 2 == 0) snd_drum(P, r, AD_HAT, at, .45 * hu); break;
            case 2: if (q == 0) snd_drum(P, r, AD_KICK, at, .6 * hu); if (q % 4 == 0 && q) snd_drum(P, r, AD_RIM, at, .5 * hu); if (q % 2 == 0) snd_drum(P, r, AD_SHAKER, at, (q % 4 ? .6 : .35) * hu); break;
            case 3: if (q == 0 || q == 3) snd_drum(P, r, AD_TAIKO, at, (q ? .4 : .7) * hu); if (q % 8 == 6) snd_drum(P, r, AD_RIM, at, .3 * hu); break;
            case 4: if (q == 0 || q == 6 || q == 8 || q == 14) snd_drum(P, r, AD_TAIKO, at, (q ? .55 : .85) * hu); if (q % 8 == 4) snd_drum(P, r, AD_SNARE, at, .5 * hu); if (q % 2 == 0) snd_drum(P, r, AD_HAT, at, .35 * hu); break;
            default: if (q % 4 == 0) snd_drum(P, r, AD_KICK, at, .75 * hu); if (q % 8 == 4) snd_drum(P, r, AD_SNARE, at, .5 * hu); if (q % 4 == 2) snd_drum(P, r, AD_OPEN, at, .3 * hu); if (q % 4 != 2) snd_drum(P, r, AD_HAT, at, .35 * hu); break;
            }
            if (fill) snd_drum(P, r, m->drum == 4 || m->drum == 3 ? AD_TAIKO : AD_TOM, at, .35 + .08 * (q % 4));
            if (i % 4 == 0 && q == 0) snd_drum(X, r, AD_CRASH, at, .6);
            if (q % 4 == 0 || q % 4 == 3) snd_drum(X, r, AD_TOM, at, .45 * hu);
            if (q % 2 == 0) snd_note(X, r, m->ost, at, beat * .3, snd_hz(pcs[ost ? (q / 2) % 3 : q % 8 == 6 ? 1 : 0] + (m->ost == AI_BRASS ? 0 : 12)), q % 4 ? .35 : .5, -.3);
        }
        for (int k = 0; k < 2; k++) if (i % 2 == 0) snd_note(&s.l[4], r, m->bpm > 110 ? AI_BRASS : AI_STR, b0, beat * 1.6, snd_hz(pcs[k * 2]), .55, .3 - .6 * k);
    }
    s.sting = snd_new(3.2, ch);      /* chamada curta no acorde de repouso, para uma troca de estado */
    for (int k = 0; k < 4; k++) snd_note(&s.sting, r, k < 2 ? AI_BRASS : m->pad, .02 * SND_SR, 1.1, snd_hz(snd_deg(m, root, 2 * k)), .7, (k - 1.5) * .3);
    snd_drum(&s.sting, r, AD_TAIKO, .02 * SND_SR, .9); snd_drum(&s.sting, r, AD_CRASH, .02 * SND_SR, .6);
    static const float lv[SND_NL] = {.62f, .85f, .95f, .70f, .60f}; const int room = mood == 11 || mood == 3 ? 5 : 3;
    for (int i = 0; i < SND_NL; i++) { SndBuf w = snd_reverb(&s.l[i], room, i == 1 || i == 3 ? .16 : .30); snd_free(&s.l[i]); snd_filter(&w, SND_HP, 32, .707); snd_mean0(&w); snd_gain(&w, lv[i]); s.l[i] = w; }
    { SndBuf w = snd_reverb(&s.sting, room, .3); snd_free(&s.sting); s.sting = w; }
    /* um ganho so para todas as camadas, medido em cada camada e em cada soma: a proporcao se mantem e nenhuma soma estoura */
    SndBuf sum = snd_newn(s.n, ch); double top = 0; sum.loop = 1;
    for (int i = 0; i < SND_NL; i++) { for (size_t q = 0; q < (size_t)s.n * ch; q++) sum.d[q] += s.l[i].d[q]; top = fmax(top, fmax(snd_truepeak(&s.l[i]), snd_truepeak(&sum))); }
    double g = snd_db(-2) / top; { const double v = snd_db(-16 - snd_lufs(&sum)); if (v < g) g = v; } snd_free(&sum);
    for (int i = 0; i < SND_NL; i++) snd_gain(&s.l[i], g);
    snd_level(&s.sting, -16, -2); return s;
}
static double snd_layer_gain(int i, double intensity) { return i ? sin(snd_clamp((intensity - snd_enter[i]) / .12, 0, 1) * SND_PI / 2) : 1; }

static SndBuf snd_mk_music(int mood, const SndJ *j, uint64_t seed, char *note, size_t cap) {
    const int key = snd_key(sndj_s(j, "key", "D")), bars = (int)sndj_num(j, "bars", 8, 2, 32), ch = (int)sndj_num(j, "channels", 1, 1, 2), layer = snd_pick("layer", sndj_s(j, "layer", "mix"), SND_LAYERS); const double bpm = sndj_num(j, "bpm", 0, 0, 240), it = sndj_num(j, "intensity", .7, 0, 1);
    if (bpm > 0 && bpm < 40) snd_die("set \"bpm\" to 90", "\"bpm\" must be a number from 40 to 240");
    { const double b = bpm > 0 ? bpm : snd_moods[mood].bpm; if (bars * snd_moods[mood].bpb * 60 / b > SND_MAXSEC) snd_die("set \"bars\" to 8", "%d bars at %g bpm pass the limit of %d s", bars, b, SND_MAXSEC); }
    const SndJ *cv = sndj_get(j, "curve");
    if (!cv) {
        SndSong s = snd_compose(mood, key, bpm, bars, ch, seed); snprintf(note, cap, "%d bars of %d, %.2f bpm", bars, s.bpb, s.bpm);
        if (layer == 6) return s.sting;
        if (layer < SND_NL) return s.l[layer];
        for (int i = 0; i < SND_NL; i++) { const double g = snd_layer_gain(i, it); if (i) for (size_t q = 0; q < (size_t)s.n * ch; q++) s.l[0].d[q] += (float)(g * s.l[i].d[q]); }
        return s.l[0];
    }
    /* musica que acompanha uma cena: [[segundo, intensidade, "mood" opcional], ...]. A intensidade anda no maximo de 0 a 1 em 2 s; o mood troca no compasso. */
    double t[32], v[32]; int md[32], n = 0, cur = mood, next = -1; SndSong so[4]; int sm[4], ns = 0;
    if (cv->t != 'a') snd_die("set \"curve\" to [[0,0.2],[8,0.9]]", "\"curve\" must be a list of [second, intensity]");
    for (const SndJ *i = cv->kid; i && n < 32; i = i->next, n++) {
        double a[2]; if (sndj_arr(i, a, 2) < 2 || a[0] < 0 || a[1] < 0 || a[1] > 1 || (n && a[0] <= t[n - 1])) snd_die("set \"curve\" to [[0,0.2],[8,0.9]]", "\"curve\" point %d must be [second, intensity 0 to 1], in order of time", n + 1);
        t[n] = a[0]; v[n] = a[1]; const SndJ *k = i->kid->next->next; md[n] = k && k->t == 's' ? snd_pick("curve", k->s, SND_MOODS) : n ? md[n - 1] : mood;
    }
    if (!n) snd_die("set \"curve\" to [[0,0.2],[8,0.9]]", "\"curve\" is empty");
    const double L = sndj_num(j, "seconds", fmin(t[n - 1] + 8, SND_MAXSEC), 1, SND_MAXSEC); SndBuf o = snd_new(L, ch);
    for (int i = 0; i < n; i++) { int k = 0; while (k < ns && sm[k] != md[i]) k++; if (k == ns) { if (ns == 4) snd_die("use at most 4 moods in \"curve\"", "\"curve\" has too many moods"); sm[ns] = md[i]; so[ns++] = snd_compose(md[i], key, bpm, bars, ch, seed); } md[i] = k; }
    cur = md[0]; double I = v[0], fade = 1; int start = 0, prev = -1, pstart = 0; const int fl = SND_SR / 2;
    for (int i = 0; i < o.n; i++) {
        const double T = (double)i / SND_SR; int k = 0; while (k + 1 < n && T >= t[k + 1]) k++;
        I += snd_clamp(v[k] - I, -.5 / SND_SR, .5 / SND_SR); next = md[k]; const int pos = i - start;
        if (next != cur && fade >= 1 && pos % so[cur].bar == 0) {
            prev = cur; pstart = start; cur = next; start = i; fade = 0;
            for (int q = 0; q < so[cur].sting.n && i + q < o.n; q++) for (int c = 0; c < ch; c++) o.d[(size_t)(i + q) * ch + c] += .6f * so[cur].sting.d[(size_t)q * ch + c];
        }
        if (fade < 1) fade = fmin(1, fade + 1. / fl);
        for (int l = 0; l < SND_NL; l++) {
            const double g = snd_layer_gain(l, I); if (g <= 0) continue;
            for (int c = 0; c < ch; c++) {
                double y = so[cur].l[l].d[(size_t)((i - start) % so[cur].n) * ch + c] * (prev < 0 ? 1 : sin(fade * SND_PI / 2)); if (fade < 1) y += cos(fade * SND_PI / 2) * so[prev].l[l].d[(size_t)((i - pstart) % so[prev].n) * ch + c];
                o.d[(size_t)i * ch + c] += (float)(g * y);
            }
        }
    }
    snd_fade(&o, .01, 1.2); snd_limit(&o, -2.5); snprintf(note, cap, "%d moods, intensity over %.0f s", ns, L); return o;
}

/* ---- partitura escrita pelo modelo: {"bpm":120,"loop":true,"tracks":{"lead":{"instrument":"piano","notes":"C4:1 E4:.5 [C4 E4 G4]:2 r:1"}}} ---- */
static int snd_pitch(const char **p) {      /* "C#4" -> 61; -1 se nao e nota */
    static const int s[] = {9, 11, 0, 2, 4, 5, 7}; const char *q = *p; const int c = toupper((unsigned char)*q); if (c < 'A' || c > 'G') return -1;
    int n = s[c - 'A']; q++; if (*q == '#') { n++; q++; } else if (*q == 'b') { n--; q++; }
    if (*q < '0' || *q > '8') return -1;
    n += 12 * (*q - '0' + 1); *p = q + 1; return n;
}
static SndBuf snd_mk_tune(const SndJ *j, SndRng *r, char *note, size_t cap) {
    const char *ex = "set \"notes\" to \"C4:1 E4:1 [C4 E4 G4]:2 r:1\""; const SndJ *tr = sndj_get(j, "tracks"); const double bpm = sndj_num(j, "bpm", 110, 30, 300), bt = floor(SND_SR * 60 / bpm + .5); double end = 0; SndBuf b = {0}; int cnt = 0;
    const int ch = (int)sndj_num(j, "channels", 1, 1, 2), loop = sndj_num(j, "loop", 1, 0, 1) > 0; SndJ one = {0}, ob = {0}; if (!tr && sndj_get(j, "notes")) { one = *j; one.key = "notes"; one.next = NULL; ob.t = 'o'; ob.kid = &one; tr = &ob; }
    if (!tr || (tr->t != 'o' && tr->t != 'a') || !tr->kid) snd_die("add \"tracks\":{\"lead\":{\"instrument\":\"piano\",\"notes\":\"C4:1 E4:1 G4:2\"}}", "a tune needs \"tracks\" with at least one track");
    for (int pass = 0; pass < 2; pass++) {      /* a primeira mede, a segunda toca */
        if (pass) { const double beats = sndj_num(j, "beats", ceil(end - 1e-6), .25, 4000); if (beats * bt / SND_SR > SND_MAXSEC) snd_die("write fewer notes or raise \"bpm\"", "the tune passes the limit of %d s", SND_MAXSEC); b = snd_newn((int)(beats * bt) + (loop ? 0 : (int)(1.5 * SND_SR)), ch); b.loop = loop; }
        for (const SndJ *i = tr->kid; i; i = i->next) {
            const char *tn = i->key ? i->key : "track", *p = sndj_s(i, "notes", ""); const int ins = snd_pick("instrument", sndj_s(i, "instrument", "piano"), SND_INSTR); const double g = snd_db(sndj_num(i, "gain_db", 0, -40, 12)), pan = sndj_num(i, "pan", 0, -1, 1); double at = sndj_num(i, "start", 0, 0, 4000);
            while (*p) {
                int ns[8], k = 0, drum = -1; double len = 1; p += strspn(p, " \t\n,|"); if (!*p) break; const char *t0 = p;
                if (*p == '[') { p++; while (*p && *p != ']') { p += strspn(p, " ,"); const int q = snd_pitch(&p); if (q < 0 || k == 8) goto bad; ns[k++] = q; p += strspn(p, " ,"); } if (*p != ']') goto bad; p++; }
                else if (*p == 'r' && (p[1] == ':' || !p[1] || strchr(" \t\n,|", p[1]))) p++;
                else if (ins == AI_DRUMS) { char w[12]; const int n = (int)strspn(p, "abcdefghijklmnopqrstuvwxyz"); if (!n || n > 10) goto bad; snprintf(w, sizeof w, "%.*s", n, p); drum = snd_pick("notes", w, SND_DRUMS); p += n; }
                else { const int q = snd_pitch(&p); if (q < 0) goto bad; ns[k++] = q; }
                if (*p == ':') { char *e; len = strtod(p + 1, &e); if (e == p + 1 || !(len > 0) || len > 256) goto bad; p = e; }
                if (*p && !strchr(" \t\n,|", *p)) goto bad;
                if (pass && (int)(at * bt) < b.n) { if (drum >= 0) snd_drum(&b, r, drum, at * bt, .8 * g); for (int q = 0; q < k; q++) if (ins != AI_DRUMS) snd_note(&b, r, ins, at * bt, len * bt / SND_SR * .95, snd_hz(ns[q]), .7 * g, pan); }
                at += len; if (!pass) cnt++;
                continue;
            bad: snd_die(ex, "track \"%.30s\": cannot read the note at \"%.16s\"", tn, t0);
            }
            if (at > end) end = at;
        }
        if (!cnt) snd_die(ex, "the tune has no notes");
    }
    snprintf(note, cap, "%d notes, %.2f bpm, %g beats", cnt, 60 * SND_SR / bt, end); return b;
}
