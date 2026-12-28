/* ============================ audio: espectrograma mel ===============================
 * O que o modelo espera: 16 kHz, janela de Hann periodica de 400 amostras, passo 160, bordas espelhadas, potencia, filtros
 * triangulares na escala de Slaney (area normalizada), log10 com piso, faixa de 8 decadas abaixo do maximo da janela, (x + 4) / 4. */
#define ASR_NFFT 400
#define ASR_HOP 160
#define ASR_BINS (ASR_NFFT / 2 + 1)

typedef struct { double re, im; } AsrCx;
/* transformada de Fourier de n pontos, n | 400 (fatores 2 e 5): divide no tempo, junta com a tabela de giros de 400 */
static void asr_fft(const AsrCx *x, int stride, AsrCx *y, int n, const AsrCx *tw) {
    if (n == 1) { y[0] = x[0]; return; }
    const int p = n % 5 ? 2 : 5, m = n / p, f = ASR_NFFT / n;
    for (int r = 0; r < p; r++) asr_fft(x + r * stride, stride * p, y + r * m, m, tw);
    for (int k = 0; k < m; k++) {
        AsrCx t[5];
        for (int r = 0; r < p; r++) { const AsrCx a = y[r * m + k], w = tw[r * k * f]; t[r] = (AsrCx){ a.re * w.re - a.im * w.im, a.re * w.im + a.im * w.re }; }
        for (int q = 0; q < p; q++) {
            AsrCx s = t[0];
            for (int r = 1; r < p; r++) { const AsrCx w = tw[(r * q % p) * (ASR_NFFT / p)]; s.re += t[r].re * w.re - t[r].im * w.im; s.im += t[r].re * w.im + t[r].im * w.re; }
            y[q * m + k] = s;
        }
    }
}
static double asr_hz2mel(double f) { return f < 1000.0 ? f * 3.0 / 200.0 : 15.0 + log(f / 1000.0) * 27.0 / log(6.4); }
static double asr_mel2hz(double m) { return m < 15.0 ? m * 200.0 / 3.0 : 1000.0 * exp((m - 15.0) * log(6.4) / 27.0); }

typedef struct { int nm; AsrCx tw[ASR_NFFT]; double win[ASR_NFFT]; float *fb; int (*rg)[2]; } AsrMel;      /* fb[nm][ASR_BINS]; rg: faixa nao nula */
static void asr_mel_init(AsrMel *m, int nm) {
    const double pi2 = 6.28318530717958647693;
    m->nm = nm; m->fb = xalloc((size_t)nm * ASR_BINS, 4); m->rg = xalloc((size_t)nm, sizeof *m->rg);
    for (int i = 0; i < ASR_NFFT; i++) { m->tw[i] = (AsrCx){ cos(pi2 * i / ASR_NFFT), -sin(pi2 * i / ASR_NFFT) }; m->win[i] = 0.5 - 0.5 * cos(pi2 * i / ASR_NFFT); }
    const double top = asr_hz2mel(ASR_SR / 2.0);
    for (int i = 0; i < nm; i++) {
        const double a = asr_mel2hz(top * i / (nm + 1)), b = asr_mel2hz(top * (i + 1) / (nm + 1)), c = asr_mel2hz(top * (i + 2) / (nm + 1));
        m->rg[i][0] = ASR_BINS; m->rg[i][1] = 0;
        for (int k = 0; k < ASR_BINS; k++) {
            const double f = (double)k * ASR_SR / ASR_NFFT, up = (f - a) / (b - a), dn = (c - f) / (c - b), v = up < dn ? up : dn;
            if (v <= 0) continue;
            m->fb[(size_t)i * ASR_BINS + k] = (float)(v * 2.0 / (c - a));
            if (k < m->rg[i][0]) m->rg[i][0] = k;
            m->rg[i][1] = k + 1;
        }
    }
}
static void asr_mel_free(AsrMel *m) { free(m->fb); free(m->rg); m->fb = NULL; m->rg = NULL; }

typedef struct { const AsrMel *m; const float *x; int64_t n, total; float *out; } AsrMelJob;
static void asr_mel_job(void *cx, int t0, int t1) {
    const AsrMelJob *j = cx; const AsrMel *m = j->m;
    AsrCx in[ASR_NFFT], sp[ASR_NFFT]; double pw[ASR_BINS];
    for (int t = t0; t < t1; t++) {
        for (int i = 0; i < ASR_NFFT; i++) {
            int64_t at = (int64_t)t * ASR_HOP - ASR_NFFT / 2 + i;
            if (at < 0) at = -at; else if (at >= j->total) at = 2 * (j->total - 1) - at;      /* espelha sem repetir a borda */
            in[i] = (AsrCx){ at < j->n ? j->x[at] * m->win[i] : 0.0, 0.0 };
        }
        asr_fft(in, 1, sp, ASR_NFFT, m->tw);
        for (int k = 0; k < ASR_BINS; k++) pw[k] = sp[k].re * sp[k].re + sp[k].im * sp[k].im;
        for (int b = 0; b < m->nm; b++) {
            double s = 0; const float *f = m->fb + (size_t)b * ASR_BINS;
            for (int k = m->rg[b][0]; k < m->rg[b][1]; k++) s += pw[k] * f[k];
            j->out[(size_t)t * m->nm + b] = (float)log10(s > 1e-10 ? s : 1e-10);
        }
    }
}
/* out[frames][nm] de uma janela: n amostras de x (o resto ate frames * passo e silencio) */
static void asr_mel(const AsrMel *m, const float *x, int64_t n, int frames, float *out) {
    const int64_t total = (int64_t)frames * ASR_HOP;
    AsrMelJob j = { m, x, n < total ? n : total, total, out };
    pool_for(asr_mel_job, &j, frames, 16);
    const size_t c = (size_t)frames * m->nm; float mx = out[0];
    for (size_t i = 1; i < c; i++) if (out[i] > mx) mx = out[i];
    for (size_t i = 0; i < c; i++) out[i] = ((out[i] > mx - 8.0f ? out[i] : mx - 8.0f) + 4.0f) * 0.25f;
}
