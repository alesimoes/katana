/* ---------- studio/audio/check.c: conferencia de um som, por conta e sem ouvir ----------
 * Volume (BS.1770), pico verdadeiro, corte, media, silencio e emenda do loop. Quem quiser conferir um arquivo chama snd_check_file;
 * o criador (make.c) nao se aprova sozinho. */
typedef struct { double peak, truepeak, lufs, dc, seam, seam_db, sec, start, end; int clip, bad; } SndStat;

/* pico verdadeiro: 4 pontos por amostra, seno cardinal com janela de 24 amostras */
static double snd_truepeak(const SndBuf *b) {
    static _Thread_local double h[4][24]; static _Thread_local int ready;
    if (!ready) {
        for (int p = 0; p < 4; p++) { double s = 0; for (int k = 0; k < 24; k++) { const double x = k - 11 - p / 4.0, z = SND_PI * x; h[p][k] = (fabs(x) < 1e-9 ? 1 : sin(z) / z) * (0.5 + 0.5 * cos(SND_PI * snd_clamp(x / 12.5, -1, 1))); s += h[p][k]; } for (int k = 0; k < 24; k++) h[p][k] /= s; }
        ready = 1;
    }
    double m = snd_peak(b); const double gate = m * 0.6;      /* longe do pico nao ha o que procurar */
    for (int c = 0; c < b->ch; c++) for (int i = 0; i < b->n; i++) {
        if (fabs(b->d[(size_t)i * b->ch + c]) < gate) continue;
        for (int p = 1; p < 8; p++) {
            const int base = p < 4 ? i : i - 1, q = p < 4 ? p : p - 4; double s = 0; if (!q) continue;
            for (int k = 0; k < 24; k++) { int j = base + k - 11; if (j < 0 || j >= b->n) { if (!b->loop) continue; j = ((j % b->n) + b->n) % b->n; } s += h[q][k] * b->d[(size_t)j * b->ch + c]; }
            if (fabs(s) > m) m = fabs(s);
        }
    }
    return m;
}
/* volume integrado com os dois portoes da BS.1770; som curto demais para um bloco de 400 ms vira um bloco so */
static double snd_lufs(const SndBuf *b) {
    const double K = tan(SND_PI * 1681.974450955533 / b->rate), Q = 0.7071752369554196, Vh = pow(10, 3.999843853973347 / 20), Vb = pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
    const double K2 = tan(SND_PI * 38.13547087602444 / b->rate), Q2 = 0.5003270373238773, c0 = 1 + K2 / Q2 + K2 * K2;
    int blk = (int)(0.4 * b->rate), hop = blk / 4; if (b->n < blk) { blk = b->n; hop = blk; }
    const int nb = (b->n - blk) / hop + 1; double *pw = snd_alloc(b->n + 1, sizeof *pw), *e = snd_alloc(nb, sizeof *e);
    for (int c = 0; c < b->ch; c++) {
        SndBq s = {(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0, 0, 0};
        SndBq h = {1, -2, 1, 2 * (K2 * K2 - 1) / c0, (1 - K2 / Q2 + K2 * K2) / c0, 0, 0};
        for (int i = 0; i < b->n; i++) { const double y = snd_bq(&h, snd_bq(&s, b->d[(size_t)i * b->ch + c])); pw[i + 1] += y * y; }
    }
    for (int i = 0; i < b->n; i++) pw[i + 1] += pw[i];
    double th = 1e-7, m = 0;      /* -70 LUFS */
    for (int i = 0; i < nb; i++) e[i] = (pw[i * hop + blk] - pw[i * hop]) / blk;
    for (int pass = 0; pass < 2; pass++) {
        double s = 0; int k = 0; for (int i = 0; i < nb; i++) if (e[i] > th) { s += e[i]; k++; }
        m = k ? s / k : 0; if (m * 0.1 > th) th = m * 0.1;
    }
    snd_drop(pw); snd_drop(e); return m > 0 ? -0.691 + 10 * log10(m) : -120;
}
/* emenda do loop: a quebra (segunda diferenca) no ponto em que o fim encontra o comeco, dividida pela maior quebra que o proprio som
 * tem nos 60 ms em volta. Perto de 1: a emenda nao se distingue do resto. Acima de 2,5 com degrau audivel: estalo. */
static void snd_seam(const SndBuf *b, SndStat *s) {
    const int n = b->n; int w = (int)(0.03 * b->rate); if (w > n / 3) w = n / 3;
    for (int c = 0; c < b->ch; c++) {
        double in = 0, out = 1e-5;
        for (int k = -w; k < w; k++) {
            const double a = b->d[(size_t)((k - 1 + n) % n) * b->ch + c], m = b->d[(size_t)((k + n) % n) * b->ch + c], z = b->d[(size_t)((k + 1 + n) % n) * b->ch + c], d = fabs(a - 2 * m + z);
            if (k == -1 || k == 0) { if (d > in) in = d; } else if (d > out) out = d;
        }
        if (in / out > s->seam) { s->seam = in / out; s->seam_db = snd_todb(in); }
    }
}
static SndStat snd_stat(const SndBuf *b) {
    SndStat s; memset(&s, 0, sizeof s); int run = 0; s.sec = (double)b->n / b->rate;
    for (size_t i = 0; i < (size_t)b->n * b->ch; i++) if (!isfinite(b->d[i])) s.bad++;
    if (s.bad) return s;
    for (int c = 0; c < b->ch; c++) {
        double m = 0;
        for (int i = 0; i < b->n; i++) {
            const double x = b->d[(size_t)i * b->ch + c]; m += x; run = fabs(x) >= 0.999 ? run + 1 : 0; if (run >= 3) s.clip++;
        }
        if (fabs(m / b->n) > s.dc) s.dc = fabs(m / b->n);
        const double a = fabs(b->d[c]), z = fabs(b->d[(size_t)(b->n - 1) * b->ch + c]); if (a > s.start) s.start = a;
        if (z > s.end) s.end = z;
    }
    s.peak = snd_todb(snd_peak(b)); s.truepeak = snd_todb(snd_truepeak(b)); s.lufs = snd_lufs(b); if (b->n > 200) snd_seam(b, &s);
    return s;
}
/* devolve 1 se passa; `why` diz a primeira falha */
static int snd_judge(const SndBuf *b, const SndStat *s, char *why, size_t cap) {
    why[0] = 0;
    if (s->bad) snprintf(why, cap, "%d samples are not numbers", s->bad);
    else if (b->rate != SND_SR) snprintf(why, cap, "%d Hz instead of %d", b->rate, SND_SR);
    else if (s->peak < -50) snprintf(why, cap, "silent (peak %.1f dBFS)", s->peak);
    else if (s->clip) snprintf(why, cap, "clipped in %d places", s->clip);
    else if (s->truepeak > -0.9) snprintf(why, cap, "peak %.2f dBFS, above -1", s->truepeak);
    else if (s->dc > 0.01) snprintf(why, cap, "the average is %.3f instead of 0", s->dc);
    else if (b->loop && s->seam > 2.5 && s->seam_db > -60) snprintf(why, cap, "the loop clicks: the seam is %.1f times rougher than the sound around it", s->seam);
    else if (!b->loop && (s->start > 0.03 || s->end > 0.01)) snprintf(why, cap, "it starts or ends abruptly (%.3f, %.3f)", s->start, s->end);
    return !why[0];
}
/* para quem confere os arquivos dos outros: 1 = passa, 0 = falha (motivo em why) */
static int snd_check_file(const char *path, char *why, size_t cap) {
    if (setjmp(g_snd.jb)) { snprintf(why, cap, "%.150s", g_snd.err); snd_drop_all(); return 0; }
    const SndBuf b = snd_wav_read(path); const SndStat s = snd_stat(&b); const int ok = snd_judge(&b, &s, why, cap);
    snd_drop_all(); return ok;
}
