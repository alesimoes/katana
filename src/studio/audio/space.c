/* ---------- studio/audio/space.c: lugar do som: reverberacao, posicao em 3D e nivel final ---------- */
#define SND_ROOMS "none|room|bathroom|hall|cathedral|cave|corridor|tunnel|forest|canyon|dungeon"
typedef struct { float x, y, z, rt, bright, wet; } SndRoom;      /* medidas em metros, tempo ate cair 60 dB nos graves, fracao dele nos agudos, mistura padrao */
static const SndRoom snd_rooms[] = {{0}, {5, 2.7f, 4, .45f, .5f, .22f}, {2.4f, 2.5f, 2, .7f, .75f, .35f}, {28, 11, 18, 1.9f, .45f, .28f}, {60, 24, 26, 5.5f, .35f, .38f}, {22, 9, 15, 3.2f, .4f, .40f},
    {14, 2.8f, 2.2f, .9f, .5f, .30f}, {70, 5, 7, 2.6f, .4f, .40f}, {40, 30, 40, .55f, .2f, .12f}, {130, 60, 45, 2.2f, .25f, .30f}, {9, 3.5f, 7, 1.7f, .45f, .33f}};
/* cauda: rede de 8 atrasos com realimentacao de Householder; cada atraso perde por volta o que falta para dar o tempo pedido (Jot),
 * mais nos agudos. Sem modulacao, para que o loop seja exato. Primeiras reflexoes: fontes imagem ate a ordem 2 numa caixa. */
static SndBuf snd_reverb(const SndBuf *in, int room, double wet) {
    const SndRoom *R = &snd_rooms[room]; const int ext = in->loop ? 0 : (int)(R->rt * SND_SR); SndBuf o = snd_newn(in->n + ext, in->ch); o.loop = in->loop;
    static const double ra[8] = {1, 1.137, 1.279, 1.423, 1.571, 1.733, 1.879, 2.069}; static const int apl[3] = {142, 379, 107};
    const double V = R->x * R->y * R->z, S = 2 * (R->x * R->y + R->y * R->z + R->x * R->z), base = snd_clamp(4 * V / S / 343 * .6, .011, .045);
    int L[8]; float *dl[8], *ap[2][3]; double g[8], bb[8], st[8] = {0}, apn = .62;
    for (int k = 0; k < 8; k++) {
        L[k] = (int)(base * ra[k] * SND_SR) | 1; dl[k] = snd_alloc(L[k], sizeof(float));
        const double lo = pow(10, -3.0 * L[k] / (SND_SR * R->rt)), hi = pow(10, -3.0 * L[k] / (SND_SR * R->rt * R->bright)), q = hi / lo;
        bb[k] = (1 - q) / (1 + q); g[k] = lo * (1 - bb[k]);
    }
    for (int c = 0; c < 2; c++) for (int k = 0; k < 3; k++) ap[c][k] = snd_alloc((size_t)apl[k] + c * 23, sizeof(float));
    int en = 0, et[64]; double eg[64], ep[64];      /* quem ouve no centro, a fonte um pouco a frente e ao lado */
    for (int a = -2; a <= 2; a++) for (int u = -2; u <= 2; u++) for (int d = -2; d <= 2; d++) {
        const int ord = abs(a) + abs(u) + abs(d); if (ord < 1 || ord > 2) continue;
        const double sx = a * R->x + (a & 1 ? -1 : 1) * .09 * R->x, sy = u * R->y + .02 * R->y, sz = d * R->z + (d & 1 ? -1 : 1) * .17 * R->z, r = sqrt(sx * sx + sy * sy + sz * sz);
        et[en] = (int)(r / 343 * SND_SR); eg[en] = pow(.72, ord) / (1 + r * .35) * 1.3; ep[en++] = -sx / r;
    }
    const int total = in->loop ? 2 * o.n : o.n;
    for (int i = 0; i < total; i++) {      /* no loop, a primeira volta enche a rede */
        const int q = i % o.n; double x[2] = {0, 0}, el = 0, er = 0, s = 0, y[8], l = 0, rr = 0;
        if (q < in->n) for (int c = 0; c < 2; c++) x[c] = in->d[(size_t)q * in->ch + (in->ch > 1 ? c : 0)];
        for (int k = 0; k < en; k++) {
            int j = q - et[k]; if (j < 0) { if (!in->loop) continue; j = ((j % in->n) + in->n) % in->n; } if (j >= in->n) continue;
            double m = in->d[(size_t)j * in->ch]; if (in->ch > 1) m = .5 * (m + in->d[(size_t)j * 2 + 1]);
            el += m * eg[k] * (1 - .7 * ep[k]); er += m * eg[k] * (1 + .7 * ep[k]);
        }
        for (int c = 0; c < 2; c++) for (int k = 0; k < 3; k++) { const int len = apl[k] + c * 23; float *z = &ap[c][k][i % len]; const double v = x[c] + apn * *z, w = *z - apn * v; *z = (float)v; x[c] = w; }
        for (int k = 0; k < 8; k++) { st[k] = g[k] * dl[k][i % L[k]] + bb[k] * st[k]; y[k] = st[k]; s += y[k]; }
        for (int k = 0; k < 8; k++) { dl[k][i % L[k]] = (float)(.35 * x[k & 1] + y[k] - .25 * s); if (k & 1) rr += k & 2 ? -y[k] : y[k]; else l += k & 2 ? -y[k] : y[k]; }
        if (i < total - o.n) continue;
        for (int c = 0; c < o.ch; c++) {
            const double dry = q < in->n ? in->d[(size_t)q * in->ch + c] : 0, we = o.ch > 1 ? (c ? er + rr : el + l) : .5 * (el + er) + .7 * (l + rr);
            o.d[(size_t)q * o.ch + c] = (float)(dry * (1 - .5 * wet) + we * wet);
        }
    }
    for (int k = 0; k < 8; k++) snd_drop(dl[k]);
    for (int c = 0; c < 2; c++) for (int k = 0; k < 3; k++) snd_drop(ap[c][k]);
    return o;
}
/* corta o silencio do fim, para um efeito nao ocupar a voz do jogo sem soar */
static void snd_trim(SndBuf *b, double db) {
    const double th = snd_peak(b) * snd_db(db); int n = b->n; if (b->loop) return;
    for (; n > SND_SR / 50; n--) { double m = 0; for (int c = 0; c < b->ch; c++) m = fmax(m, fabs(b->d[(size_t)(n - 1) * b->ch + c])); if (m > th) break; }
    n += (int)(.01 * SND_SR); if (n < b->n) b->n = n;
}
/* limitador que olha 4 ms a frente: o ganho ja desceu quando o pico chega */
static void snd_limit(SndBuf *b, double ceil_db) {
    const double c = snd_db(ceil_db); const int w = (int)(.004 * SND_SR), n = b->n; float *g = snd_alloc((size_t)n + w, sizeof *g); double e = 1, sum = 0; const double rel = snd_op_a(3);
    if (snd_peak(b) <= c) { snd_drop(g); return; }
    for (int i = 0; i < n + w; i++) { double m = 0; if (i < n) for (int k = 0; k < b->ch; k++) m = fmax(m, fabs(b->d[(size_t)i * b->ch + k])); g[i] = (float)(m > c ? c / m : 1); }
    float *mn = snd_alloc((size_t)n + w, sizeof *mn); int *dq = snd_alloc((size_t)n + w, sizeof *dq), h = 0, t = 0;
    for (int i = 0; i < n + w; i++) { while (t > h && g[dq[t - 1]] >= g[i]) t--; dq[t++] = i; if (dq[h] <= i - w) h++; const double v = g[dq[h]]; e = v < e ? v : e + rel * (v - e); mn[i] = (float)e; }
    /* media de w pontos do minimo de w pontos: nunca passa do teto */
    for (int k = 0; k < w; k++) sum += mn[k];
    for (int i = 0; i < n; i++) { const double v = sum / w; for (int k = 0; k < b->ch; k++) b->d[(size_t)i * b->ch + k] *= (float)v; sum += mn[i + w] - mn[i]; }
    snd_drop(g); snd_drop(mn); snd_drop(dq);
}
/* nivel: volume pedido em LUFS (ou so pico, com lufs >= 0), sem passar do pico verdadeiro dado */
static double snd_level(SndBuf *b, double lufs, double peak_db) {
    const double tp = snd_truepeak(b); double g; if (tp < 1e-7) return 0;
    g = snd_db(peak_db) / tp; if (lufs < 0) { const double v = snd_db(lufs - snd_lufs(b)); if (v < g) g = v; }
    snd_gain(b, g); return g;
}

/* ---- posicao em 3D ----
 * Eixos do estudio: Y para cima, quem olha para +Z tem a direita em -X. Um som em movimento percorre a reta de `a` ate `z` durante a cena.
 * Dois canais: atraso e sombra da cabeca por ouvido (modelo estrutural de Brown e Duda) e ecos da orelha que mudam com a altura.
 * O atraso segue a distancia de verdade: o efeito Doppler sai dele. Um canal: distancia, ar e Doppler, sem direcao. */
typedef struct { double a[3], z[3], muffled; } SndPath;
static double snd_read(const SndBuf *s, double x) {      /* interpolacao cubica; fora do som, zero (num loop, a volta seguinte) */
    const double f0 = floor(x), f = x - f0; double v[4]; if (!s->loop && (x < -2 || x > s->n + 2)) return 0;
    for (int k = 0; k < 4; k++) { long j = (long)f0 - 1 + k; if (s->loop) j = ((j % s->n) + s->n) % s->n; v[k] = j < 0 || j >= s->n ? 0 : s->d[j]; }
    return v[1] + .5 * f * (v[2] - v[0] + f * (2 * v[0] - 5 * v[1] + 4 * v[2] - v[3] + f * (3 * (v[1] - v[2]) + v[3] - v[0])));
}
static void snd_place(SndBuf *out, const SndBuf *s, double t0, double gain, const double ear[3], double yaw, const SndPath *p, int from, int to) {
    enum { STEP = 32, RING = 64 }; const double head = .0875, c = 343, w0 = 2 * c / head, K = 2 * SND_SR; const int ch = out->ch;
    double d0[2] = {0}, g0 = 0, lpz[2] = {0}, hx[2] = {0}, hy[2] = {0}, ring[2][RING]; memset(ring, 0, sizeof ring); int first = 1, rp = 0;
    for (int i = from; i < to; i += STEP) {
        const double f = (double)(i + STEP) / out->n; double v[3], d2 = 0; for (int k = 0; k < 3; k++) { v[k] = p->a[k] + (p->z[k] - p->a[k]) * f - ear[k]; d2 += v[k] * v[k]; }
        const double d = fmax(sqrt(d2), .15), rt = (-cos(yaw) * v[0] + sin(yaw) * v[2]) / d, fw = (sin(yaw) * v[0] + cos(yaw) * v[2]) / d, up = v[1] / d;
        const double g = gain / fmax(d, 1), air = snd_op_a(20000 / (1 + d / 45) * pow(.03, p->muffled) * (fw < 0 && ch > 1 ? 1 + .35 * fw : 1)), occ = snd_db(-9 * p->muffled); double d1[2], al[2];
        for (int e = 0; e < ch; e++) {
            const double ct = ch == 1 ? 0 : e ? rt : -rt, th = acos(snd_clamp(ct, -1, 1));
            d1[e] = (d + (ch == 1 ? 0 : th < SND_PI / 2 ? -head * cos(th) : head * (th - SND_PI / 2))) / c * SND_SR;
            al[e] = 1.05 + .95 * cos(th / (150 * SND_PI / 180) * SND_PI);      /* 2 no ouvido voltado para a fonte, 0,1 do outro lado */
        }
        if (first) { for (int e = 0; e < ch; e++) d0[e] = d1[e]; g0 = g; first = 0; }
        for (int q = 0; q < STEP && i + q < to; q++) {
            const double m = (double)q / STEP;
            for (int e = 0; e < ch; e++) {
                double x = snd_read(s, i + q - t0 * SND_SR - (d0[e] + (d1[e] - d0[e]) * m)) * (g0 + (g - g0) * m) * occ;
                x = lpz[e] += air * (x - lpz[e]);
                if (ch > 1) {
                    const double y = ((w0 + al[e] * K) * x + (w0 - al[e] * K) * hx[e] - (w0 - K) * hy[e]) / (w0 + K); hx[e] = x; hy[e] = y;
                    static const double pr[5] = {.5, -1, .5, -.25, .25}, pa[5] = {1, 5, 5, 5, 5}, pb[5] = {2, 4, 7, 11, 13}, pd[5] = {1, .5, .5, .5, .5};
                    ring[e][rp] = y; x = y; const double el = asin(snd_clamp(up, -1, 1)), az = fabs(asin(snd_clamp(rt, -1, 1)));
                    for (int k = 0; k < 5; k++) { const double tau = pa[k] * cos(az / 2) * sin(pd[k] * (SND_PI / 2 - el)) + pb[k]; const int a = (int)tau; const double fr = tau - a; x += .35 * pr[k] * ((1 - fr) * ring[e][(rp - a + RING) % RING] + fr * ring[e][(rp - a - 1 + RING) % RING]); }
                }
                out->d[(size_t)(i + q) * ch + e] += (float)x;
            }
            rp = (rp + 1) % RING;
        }
        for (int e = 0; e < ch; e++) d0[e] = d1[e];
        g0 = g;
    }
}
