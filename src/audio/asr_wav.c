/* ============================ audio: leitura de WAV e reamostragem ===============================
 * O arquivo vem de fora: todo tamanho lido e conferido contra o que resta. Tamanho 0 ou 0xFFFFFFFF no bloco data (gravacao por cano,
 * RF64) vale "ate o fim do arquivo". */
#define ASR_SR 16000

static uint32_t asr_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t asr_le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

static float asr_alaw(uint8_t v) {
    v ^= 0x55;
    int t = (v & 15) << 4; const int s = (v >> 4) & 7;
    t += s ? 0x108 : 8; if (s > 1) t <<= s - 1;
    return (float)((v & 0x80) ? t : -t) / 32768.0f;
}
static float asr_ulaw(uint8_t v) {
    v = (uint8_t)~v;
    const int t = ((((v & 15) << 3) + 0x84) << ((v >> 4) & 7)) - 0x84;
    return (float)((v & 0x80) ? -t : t) / 32768.0f;
}
/* uma amostra em float; fmt: 1 inteiro, 3 float, 6 A-law, 7 mu-law */
static float asr_smp(const uint8_t *p, int fmt, int bits) {
    if (fmt == 6) return asr_alaw(*p);
    if (fmt == 7) return asr_ulaw(*p);
    if (fmt == 3) {
        double v;
        if (bits == 32) { float f; memcpy(&f, p, 4); uint32_t u; memcpy(&u, p, 4); if ((u & 0x7f800000u) == 0x7f800000u) return 0.0f; v = f; }
        else { memcpy(&v, p, 8); uint64_t u; memcpy(&u, p, 8); if ((u >> 52 & 0x7ff) == 0x7ff) return 0.0f; }      /* infinito e NaN viram silencio */
        return (float)(v > 8.0 ? 8.0 : v < -8.0 ? -8.0 : v);
    }
    if (bits == 8) return ((float)*p - 128.0f) / 128.0f;
    if (bits == 16) return (float)(int16_t)asr_le16(p) / 32768.0f;
    if (bits == 24) return (float)((int32_t)(((uint32_t)p[0] << 8) | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8) / 8388608.0f;
    return (float)((double)(int32_t)asr_le32(p) / 2147483648.0);
}

static void asr_mono(float *dst, const float *inter, int64_t frames, int channels) {
    for (int64_t i = 0; i < frames; i++) { float s = 0.0f; for (int c = 0; c < channels; c++) s += inter[i * channels + c]; dst[i] = s / (float)channels; }
}

static float *asr_wav_mem(const uint8_t *b, size_t size, int64_t *n, int *rate, char *err, size_t cap) {
    if (size < 12 || (memcmp(b, "RIFF", 4) && memcmp(b, "RF64", 4)) || memcmp(b + 8, "WAVE", 4)) {
        snprintf(err, cap, "not a WAV file (convert it first: 16-bit PCM WAV, any rate)"); return NULL;
    }
    int fmt = 0, ch = 0, bits = 0; uint32_t sr = 0;
    for (size_t at = 12; size - at >= 8; ) {
        const uint8_t *h = b + at; const uint32_t len = asr_le32(h + 4); const size_t left = size - at - 8;
        if (!memcmp(h, "fmt ", 4)) {
            if (len < 16 || len > left) { snprintf(err, cap, "WAV: damaged fmt block"); return NULL; }
            fmt = (int)asr_le16(h + 8); ch = (int)asr_le16(h + 10); sr = asr_le32(h + 12); bits = (int)asr_le16(h + 22);
            if (fmt == 0xFFFE && len >= 40) fmt = (int)asr_le16(h + 32);      /* extensivel: o formato de verdade abre o GUID */
        } else if (!memcmp(h, "data", 4)) {
            const int ok = (fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && (bits == 32 || bits == 64)) || ((fmt == 6 || fmt == 7) && bits == 8);
            if (!ok || ch < 1 || ch > 64 || sr < 1000 || sr > 768000) { snprintf(err, cap, "WAV: format %d, %d bits, %d channels, %u Hz is not supported", fmt, bits, ch, sr); return NULL; }
            const size_t bytes = len == 0 || len > left ? left : len, fr = (size_t)ch * (size_t)(bits / 8), cnt = bytes / fr;
            if (!cnt) { snprintf(err, cap, "WAV: no samples"); return NULL; }
            float *x = malloc(cnt * sizeof *x);
            if (!x) { snprintf(err, cap, "not enough memory"); return NULL; }
            const uint8_t *p = h + 8;
            for (size_t i = 0; i < cnt; i++) {
                float s = 0.0f;
                for (int c = 0; c < ch; c++, p += bits / 8) s += asr_smp(p, fmt, bits);
                x[i] = s / (float)ch;
            }
            *n = (int64_t)cnt; *rate = (int)sr;
            return x;
        }
        const size_t step = (size_t)len + (len & 1);
        if (step > left) break;
        at += 8 + step;
    }
    snprintf(err, cap, "WAV: no data block");
    return NULL;
}

static float *asr_wav_read(const char *path, int64_t *n, int *rate, char *err, size_t cap) {
    FILE *f = strcmp(path, "-") ? fopen(path, "rb") : stdin;
    if (!f) { snprintf(err, cap, "cannot open %s", path); return NULL; }
#ifdef _WIN32
    if (f == stdin) _setmode(_fileno(stdin), _O_BINARY);
#endif
    size_t len = 0, room = 1 << 20; uint8_t *b = malloc(room);
    for (size_t k; b && (k = fread(b + len, 1, room - len, f)) > 0; ) {
        len += k;
        if (len == room) { uint8_t *t = realloc(b, room *= 2); if (!t) free(b); b = t; }
    }
    if (f != stdin) fclose(f);
    if (!b) { snprintf(err, cap, "not enough memory"); return NULL; }
    float *x = asr_wav_mem(b, len, n, rate, err, cap);
    free(b);
    return x;
}

/* ---- reamostragem: seno cardinal com janela de Kaiser, em fases (L/M reduzido); 32 cruzamentos de cada lado ---- */
static double asr_bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 60; k++) { t *= x / (2.0 * k); s += t * t; if (t * t < s * 1e-17) break; } return s; }
typedef struct { const float *x, *h; float *y; int64_t n; int L, M, taps; } AsrRsJob;
static void asr_rs_job(void *cx, int b0, int b1) {
    const AsrRsJob *j = cx;
    for (int64_t i = (int64_t)b0 * 4096; i < (int64_t)b1 * 4096 && i < j->n * j->L / j->M; i++) {
        const int64_t c = i * j->M / j->L; const int ph = (int)(i * j->M % j->L);
        const float *h = j->h + (size_t)ph * j->taps; const int64_t s0 = c - j->taps / 2 + 1;
        double s = 0;
        for (int k = 0; k < j->taps; k++) { const int64_t at = s0 + k; if (at >= 0 && at < j->n) s += (double)j->x[at] * h[k]; }
        j->y[i] = (float)s;
    }
}
static float *asr_resample(const float *x, int64_t n, int rate, int64_t *n_out) {
    if (rate == ASR_SR) { float *y = malloc((size_t)(n ? n : 1) * 4); if (y) memcpy(y, x, (size_t)n * 4); *n_out = n; return y; }
    int a = ASR_SR, b = rate; while (b) { const int t = a % b; a = b; b = t; }
    const int L = ASR_SR / a, M = rate / a, half = (int)ceil(32.0 * (M > L ? (double)M / L : 1.0)), taps = 2 * half;
    const double fc = (M > L ? (double)L / M : 1.0) * 0.95, ib = 1.0 / asr_bessel0(9.0);      /* corte em 95% da menor metade da taxa */
    float *h = malloc((size_t)L * taps * 4); const int64_t m = n * L / M; float *y = malloc((size_t)(m ? m : 1) * 4);
    if (!h || !y) { free(h); free(y); return NULL; }
    for (int p = 0; p < L; p++) {
        double sum = 0; float *o = h + (size_t)p * taps;
        for (int k = 0; k < taps; k++) {
            const double t = (double)(k - half + 1) - (double)p / L, u = t / half;
            const double w = u > -1 && u < 1 ? asr_bessel0(9.0 * sqrt(1 - u * u)) * ib : 0, z = 3.14159265358979323846 * fc * t;
            const double v = (fabs(z) < 1e-12 ? 1.0 : sin(z) / z) * w;
            o[k] = (float)v; sum += v;
        }
        for (int k = 0; k < taps; k++) o[k] = (float)(o[k] / sum);      /* ganho 1 em todas as fases */
    }
    AsrRsJob j = { x, h, y, n, L, M, taps };
    pool_for(asr_rs_job, &j, (int)((m + 4095) / 4096), 1);
    free(h);
    *n_out = m;
    return y;
}
