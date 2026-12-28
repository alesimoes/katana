/* ============================ katana asr ===============================
 * Linha de comando da transcricao, etapas para a referencia (tools/asrtest) e conferencias que nao precisam de modelo. */
static void asr_stamp(FILE *f, double t, int comma, int hours) {
    const int64_t ms = (int64_t)(t * 1000.0 + 0.5); const int h = (int)(ms / 3600000), m = (int)(ms / 60000 % 60), s = (int)(ms / 1000 % 60);
    if (hours || h) fprintf(f, "%02d:", h);
    fprintf(f, "%02d:%02d%c%03d", m, s, comma ? ',' : '.', (int)(ms % 1000));
}
static void asr_jstr(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') fprintf(f, "\\%c", c); else if (c < 32) fprintf(f, "\\u%04x", c); else fputc(c, f); }
    fputc('"', f);
}
enum { ASR_TXT, ASR_TIMES, ASR_SRT, ASR_VTT, ASR_JSON };
typedef struct { FILE *f; int fmt, n; } AsrOut;
static int asr_out_seg(void *ud, const AsrSeg *s) {
    AsrOut *o = ud; FILE *f = o->f; o->n++;
    if (o->fmt == ASR_TXT) fprintf(f, "%s\n", s->text);
    else if (o->fmt == ASR_TIMES) { fputc('[', f); asr_stamp(f, s->t0, 0, 0); fputs(" - ", f); asr_stamp(f, s->t1, 0, 0); fprintf(f, "] %s\n", s->text); }
    else if (o->fmt == ASR_SRT || o->fmt == ASR_VTT) {
        const int srt = o->fmt == ASR_SRT;
        if (srt) fprintf(f, "%d\n", o->n);
        asr_stamp(f, s->t0, srt, 1); fputs(" --> ", f); asr_stamp(f, s->t1, srt, 1); fprintf(f, "\n%s\n\n", s->text);
    } else {
        fprintf(f, "%s\n  {\"start\": %.3f, \"end\": %.3f, \"text\": ", o->n > 1 ? "," : "", s->t0, s->t1); asr_jstr(f, s->text);
        fprintf(f, ", \"logprob\": %.4f, \"no_speech\": %.4f, \"temperature\": %.1f}", s->logprob, s->nospeech, s->temp);
    }
    fflush(f);
    return !ferror(f);
}
static int asr_cmd_run(int argc, char **argv) {
    const char *in = NULL, *model = NULL, *out = NULL; AsrOpts o = {0}; AsrOut w = { stdout, ASR_TXT, 0 };
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i]; const int more = i + 1 < argc;
        if (!strcmp(a, "--model") && more) model = argv[++i];
        else if (!strcmp(a, "--lang") && more) o.lang = argv[++i];
        else if (!strcmp(a, "--out") && more) out = argv[++i];
        else if (!strcmp(a, "--translate")) o.translate = 1;
        else if (!strcmp(a, "--context")) o.context = 1;
        else if (!strcmp(a, "--no-fallback")) o.no_fallback = 1;
        else if (!strcmp(a, "--format") && more) {
            static const char *const F[] = { "text", "times", "srt", "vtt", "json" }; const char *v = argv[++i]; int k = 0;
            while (k < 5 && strcmp(v, F[k])) k++;
            if (k == 5) { fprintf(stderr, "asr: formato %s desconhecido (text, times, srt, vtt, json)\n", v); return 2; }
            w.fmt = k;
        } else if (a[0] == '-' && a[1]) { fprintf(stderr, "asr: opcao %s desconhecida ou sem valor\n", a); return 2; }
        else if (!in) in = a; else { fprintf(stderr, "asr: um arquivo por vez\n"); return 2; }
    }
    if (!in) { fprintf(stderr, "uso: katana asr run <audio.wav | -> [--model f.gguf] [--lang pt] [--translate] [--context] [--no-fallback] [--format text|times|srt|vtt|json] [--out arquivo]\n"); return 2; }
    char err[1600]; int64_t n; int rate;
    float *x = asr_wav_read(in, &n, &rate, err, sizeof err);
    if (!x) { fprintf(stderr, "asr: %s\n", err); return 1; }
    Asr *a = asr_open(model, err, sizeof err);
    if (!a) { fprintf(stderr, "asr: %s\n", err); free(x); return 1; }
    if (out && !(w.f = fopen(out, "wb"))) { fprintf(stderr, "asr: nao consegui gravar %s\n", out); free(x); asr_close(a); return 1; }
    AsrResult r; o.on_seg = asr_out_seg; o.ud = &w;
    if (w.fmt == ASR_VTT) fputs("WEBVTT\n\n", w.f);
    if (w.fmt == ASR_JSON) fputs("{\"segments\": [", w.f);
    const double t0 = now_sec(); const int ok = asr_run(a, x, n, rate, &o, &r, err, sizeof err);
    if (w.fmt == ASR_JSON) { fprintf(w.f, "%s], \"language\": ", w.n ? "\n" : ""); asr_jstr(w.f, ok ? r.lang : ""); fprintf(w.f, ", \"duration\": %.3f}\n", ok ? r.dur : 0.0); }
    if (ok) fprintf(stderr, "asr: %.1f s de audio em %.1f s, idioma %s, %d trechos\n", r.dur, now_sec() - t0, r.lang[0] ? r.lang : "?", r.n); else fprintf(stderr, "asr: %s\n", err);
    const int bad = !ok || r.stopped; 
    if (w.f != stdout && fclose(w.f)) { fprintf(stderr, "asr: erro ao gravar %s\n", out); return 1; }
    asr_result_free(&r); asr_close(a); free(x);
    return bad;
}

/* katana asr stages <f.gguf> <audio.wav> <pasta> <tokens separados por virgula>: grava pcm, mel, enc e logits (float32) da primeira janela */
static int asr_dump(const char *dir, const char *nm, const float *x, size_t n) {
    char p[1200]; snprintf(p, sizeof p, "%s/%s.f32", dir, nm); FILE *f = fopen(p, "wb");
    if (!f) { fprintf(stderr, "asr: nao consegui gravar %s\n", p); return 0; }
    const int ok = fwrite(x, 4, n, f) == n;
    return !fclose(f) && ok;
}
static int asr_cmd_stages(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "uso: katana asr stages <f.gguf> <audio.wav> <pasta> <t1,t2,...>\n"); return 2; }
    char err[1600]; int64_t n, m; int rate; float *x = asr_wav_read(argv[1], &n, &rate, err, sizeof err); Asr *a = x ? asr_open(argv[0], err, sizeof err) : NULL;
    if (!a) { fprintf(stderr, "asr: %s\n", err); return 1; }
    float *y = asr_resample(x, n, rate, &m); const int FR = 2 * a->actx;
    float *mel = vt_alloc((size_t)FR * a->nm * 4), *enc = vt_alloc((size_t)a->actx * a->d * 4);
    asr_mel(&a->mel, y, m, FR, mel); asr_encode(a, mel, enc); asr_cross(a, enc);
    int tk[512], nt = 0; for (char *s = argv[3], *e; nt < 512 && nt < a->tctx && *s; s = *e ? e + 1 : e) { tk[nt++] = (int)strtol(s, &e, 10); if (e == s || tk[nt - 1] < 0 || tk[nt - 1] >= a->vocab) { fprintf(stderr, "asr: token invalido\n"); return 2; } }
    float *lg = vt_alloc((size_t)(nt + 2) * a->vocab * 4);
    int ok = asr_dump(argv[2], "pcm", y, (size_t)m) && asr_dump(argv[2], "mel", mel, (size_t)FR * a->nm) && asr_dump(argv[2], "enc", enc, (size_t)a->actx * a->d);
    for (int i = 0; i < nt; i++) asr_decode(a, tk + i, 1, i, lg + (size_t)i * a->vocab, NULL);                    /* um por vez, com o cache */
    asr_decode(a, tk, nt, 0, lg + (size_t)nt * a->vocab, lg + (size_t)(nt + 1) * a->vocab);                       /* tudo junto: ultimo e primeiro */
    ok = ok && asr_dump(argv[2], "logits", lg, (size_t)(nt + 2) * a->vocab);
    vt_free(mel); vt_free(enc); vt_free(lg); free(x); free(y); asr_close(a);
    return !ok;
}

/* ---- conferencias sem modelo ---- */
static int asr_ck(const char *nm, double got, double lim) { const int ok = got <= lim; printf("%s %s: %.2e (limite %.0e)\n", ok ? "ok  " : "FAIL", nm, got, lim); return !ok; }
static size_t asr_mkwav(uint8_t *b, int fmt, int bits, int ch, int rate, const double *x, int n, int ext, int stream) {
    const int by = bits / 8, fl = ext ? 40 : 16; uint8_t *p = b;
#define W32(v) do { const uint32_t q = (uint32_t)(v); memcpy(p, &q, 4); p += 4; } while (0)
#define W16(v) do { const uint16_t q = (uint16_t)(v); memcpy(p, &q, 2); p += 2; } while (0)
    memcpy(p, "RIFF", 4); p += 4; W32(0); memcpy(p, "WAVELIST", 8); p += 8; W32(3); memcpy(p, "abc\0", 4); p += 4;      /* bloco impar antes: pulado com o byte de enchimento */
    memcpy(p, "fmt ", 4); p += 4; W32(fl); W16(ext ? 0xFFFE : fmt); W16(ch); W32(rate); W32(rate * ch * by); W16(ch * by); W16(bits);
    if (ext) { W16(22); W16(bits); W32(0); W16(fmt); memset(p, 0, 14); p += 14; }
    memcpy(p, "data", 4); p += 4; W32(stream ? 0xFFFFFFFFu : (uint32_t)(n * ch * by));
    for (int i = 0; i < n * ch; i++) {
        const double v = x[i];
        if (fmt == 3 && bits == 32) { const float f = (float)v; memcpy(p, &f, 4); }
        else if (fmt == 3) memcpy(p, &v, 8);
        else if (bits == 8) *p = (uint8_t)(lrint(v * 128) + 128);
        else { const int32_t q = (int32_t)llrint(v * (double)(1ll << (bits - 1))); for (int k = 0; k < by; k++) p[k] = (uint8_t)((uint32_t)q >> (8 * k)); }
        p += by;
    }
#undef W32
#undef W16
    return (size_t)(p - b);
}
static int asr_selftest(void) {
    int bad = 0; const double pi2 = 6.28318530717958647693; uint64_t s = 88172645463325252ull; char err[200];
    static AsrMel M; asr_mel_init(&M, 80);
    AsrCx in[ASR_NFFT], sp[ASR_NFFT]; double e = 0;
    for (int i = 0; i < ASR_NFFT; i++) in[i] = (AsrCx){ (double)(asr_rand(&s) % 2001) / 1000 - 1, (double)(asr_rand(&s) % 2001) / 1000 - 1 };
    asr_fft(in, 1, sp, ASR_NFFT, M.tw);
    for (int k = 0; k < ASR_NFFT; k++) {
        double re = 0, im = 0;
        for (int i = 0; i < ASR_NFFT; i++) { const double c = cos(pi2 * (i * k % ASR_NFFT) / ASR_NFFT), z = -sin(pi2 * (i * k % ASR_NFFT) / ASR_NFFT); re += in[i].re * c - in[i].im * z; im += in[i].re * z + in[i].im * c; }
        const double d = hypot(re - sp[k].re, im - sp[k].im); if (d > e) e = d;
    }
    bad += asr_ck("fft de 400 contra a soma direta", e, 1e-10);
    asr_mel_free(&M);
    /* WAV: ida e volta em cada formato, dois canais */
    double x[600]; static uint8_t b[8192]; for (int i = 0; i < 600; i++) x[i] = 0.9 * sin(i * 0.05 * (1 + i % 2));
    static const int F[][3] = { { 1, 8, 0 }, { 1, 16, 0 }, { 1, 24, 0 }, { 1, 32, 0 }, { 3, 32, 0 }, { 3, 64, 0 }, { 1, 16, 1 }, { 3, 32, 1 } };
    for (size_t f = 0; f < sizeof F / sizeof *F; f++) for (int st = 0; st < 2; st++) {
        const size_t len = asr_mkwav(b, F[f][0], F[f][1], 2, 44100, x, 300, F[f][2], st); int64_t n = 0; int r = 0; float *y = asr_wav_mem(b, len, &n, &r, err, sizeof err);
        double d = y && n == 300 && r == 44100 ? 0 : 9;
        if (d == 0) for (int i = 0; i < 300; i++) d = fmax(d, fabs(y[i] - (x[2 * i] + x[2 * i + 1]) / 2));
        char nm[80]; snprintf(nm, sizeof nm, "wav formato %d, %d bits%s%s", F[f][0], F[f][1], F[f][2] ? ", extensivel" : "", st ? ", sem tamanho" : "");
        bad += asr_ck(nm, d, F[f][0] == 1 && F[f][1] < 24 ? 1.0 / (1 << F[f][1]) + 1e-6 : 2e-7);
        free(y);
    }
    bad += asr_ck("A-law e mu-law: extremos e zero", fabs(asr_alaw(0xAA) - 32256 / 32768.0) + fabs(asr_alaw(0x2A) + 32256 / 32768.0) + fabs(asr_alaw(0xD5) - 8 / 32768.0) + fabs(asr_ulaw(0x80) - 32124 / 32768.0) + fabs(asr_ulaw(0x00) + 32124 / 32768.0) + fabs(asr_ulaw(0xFF)), 1e-6);
    /* arquivo danificado: qualquer corte ou byte trocado devolve erro ou amostras, sem ler fora (rodar com -fsanitize=address) */
    const size_t len = asr_mkwav(b, 1, 16, 2, 44100, x, 300, 1, 0); int64_t n; int r;
    for (int k = 0; k < 20000; k++) {
        const size_t l = asr_rand(&s) % (len + 1); uint8_t *c = malloc(l ? l : 1); memcpy(c, b, l);
        for (int j = 0; j < 3 && l; j++) c[asr_rand(&s) % (l < 100 ? l : 100)] = (uint8_t)asr_rand(&s);
        free(asr_wav_mem(c, l, &n, &r, err, sizeof err)); free(c);
    }
    printf("ok   20000 WAV danificados\n");
    /* reamostragem: um tom abaixo do corte sai igual; um tom acima da nova metade some */
    static const int R[] = { 8000, 11025, 22050, 32000, 44100, 48000, 96000 };
    for (size_t k = 0; k < sizeof R / sizeof *R; k++) {
        const int nn = R[k]; float *y = malloc((size_t)nn * 4); int64_t m = 0; double d = 0;
        for (int i = 0; i < nn; i++) y[i] = (float)(0.5 * sin(pi2 * 1000 * i / R[k]));
        float *z = asr_resample(y, nn, R[k], &m);
        if (m != 16000) d = 9; else for (int i = 1000; i < 15000; i++) d = fmax(d, fabs(z[i] - 0.5 * sin(pi2 * 1000 * i / 16000.0)));
        char nm[80]; snprintf(nm, sizeof nm, "tom de 1 kHz, %d -> 16000 Hz", R[k]); bad += asr_ck(nm, d, 1e-4);
        free(z);
        if (R[k] >= 32000) {
            for (int i = 0; i < nn; i++) y[i] = (float)(0.5 * sin(pi2 * 9000 * i / R[k]));
            z = asr_resample(y, nn, R[k], &m); d = 0;
            for (int i = 1000; i < 15000; i++) d = fmax(d, fabs(z[i]));
            snprintf(nm, sizeof nm, "tom de 9 kHz some, %d -> 16000 Hz", R[k]); bad += asr_ck(nm, d, 1e-3); free(z);
        }
        free(y);
    }
    printf("asr selftest: %d falhas\n", bad);
    return bad != 0;
}

static int asr_main(int argc, char **argv) {
    const char *c = argc > 0 ? argv[0] : "";
    if (!strcmp(c, "run")) return asr_cmd_run(argc - 1, argv + 1);
    if (!strcmp(c, "convert") && argc > 1) { char def[1200]; snprintf(def, sizeof def, "%s.gguf", argv[1]); return asr_convert(argv[1], argc > 2 ? argv[2] : def); }
    if (!strcmp(c, "stages")) return asr_cmd_stages(argc - 1, argv + 1);
    if (!strcmp(c, "selftest")) return asr_selftest();
    fprintf(stderr, "uso: katana asr run <audio.wav | -> [--lang pt] [--format text|times|srt|vtt|json] [--out arquivo] [--model f.gguf]\n"
                    "     katana asr convert <pasta do checkpoint> [saida.gguf]\n"
                    "     katana asr stages <f.gguf> <audio.wav> <pasta> <t1,t2,...>     etapas para a referencia (tools/asrtest)\n"
                    "     katana asr selftest                                           conferencias sem modelo\n");
    return 2;
}
