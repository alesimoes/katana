/* ============================ audio: do som ao texto ===============================
 * Janelas de 30 s. Em cada uma: mel, codificador, idioma (so na primeira, quando nao foi dado), passada gulosa com as regras dos
 * tokens de tempo, e os trechos entre pares de tempos. A proxima janela comeca no ultimo tempo fechado, nao em 30 s fixos: uma frase
 * cortada no fim e ouvida de novo inteira. Passada ruim (repetitiva ou improvavel) e refeita com temperatura crescente. */
#define ASR_BAD -1.0f       /* media do log da probabilidade abaixo disto: passada ruim */
#define ASR_QUIET 0.6f      /* probabilidade de nao haver fala acima disto, com passada ruim: janela pulada */

static float asr_lse(const float *x, int n) {      /* log da soma das exponenciais */
    float mx = x[0]; double s = 0;
    for (int i = 1; i < n; i++) if (x[i] > mx) mx = x[i];
    for (int i = 0; i < n; i++) s += exp((double)(x[i] - mx));
    return mx + (float)log(s);
}
#define ASR_NO -1e30f
static void asr_ban(float *lg, int a, int b) { for (int i = a; i < b; i++) lg[i] = ASR_NO; }
/* regras sobre os logits depois dos tokens tk[0..n) ja gerados nesta janela; deixa em lg o log da probabilidade */
static void asr_rules(const Asr *a, const int *tk, int n, float *lg) {
    const int V = a->vocab, tb = a->tsb;
    for (int i = 0; i < a->nsup; i++) if (a->sup[i] >= 0 && a->sup[i] < V) lg[a->sup[i]] = ASR_NO;
    asr_ban(lg, a->eot + 1, tb);                   /* marcas de controle e idiomas nunca saem no meio do texto */
    if (!n) {
        for (int i = 0; i < a->nbsup; i++) if (a->bsup[i] >= 0 && a->bsup[i] < V) lg[a->bsup[i]] = ASR_NO;
        asr_ban(lg, 0, tb);                        /* comeca por um tempo, ate 1 s */
        if (tb + 51 < V) asr_ban(lg, tb + 51, V);
    } else {
        const int last = tk[n - 1] >= tb, pen = n < 2 || tk[n - 2] >= tb;
        if (last) { if (pen) asr_ban(lg, tb, V); else asr_ban(lg, 0, a->eot); }      /* tempos em pares: fim de um trecho, comeco do outro */
        for (int i = n - 1; i >= 0; i--) if (tk[i] >= tb) { asr_ban(lg, tb, last && !pen ? tk[i] : tk[i] + 1); break; }      /* nunca voltam */
    }
    const float z = asr_lse(lg, V);
    for (int i = 0; i < V; i++) lg[i] -= z;
    float mt = lg[0]; for (int i = 1; i < tb; i++) if (lg[i] > mt) mt = lg[i];
    if (asr_lse(lg + tb, V - tb) > mt) {           /* os tempos somados ganham de qualquer texto: sai um tempo */
        asr_ban(lg, 0, tb);
        const float y = asr_lse(lg + tb, V - tb);
        for (int i = tb; i < V; i++) lg[i] -= y;
    }
}
static uint64_t asr_rand(uint64_t *s) { *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s; }
static int asr_pick(const float *lp, int V, float temp, uint64_t *seed) {
    int b = 0;
    for (int i = 1; i < V; i++) if (lp[i] > lp[b]) b = i;
    if (temp <= 0.0f) return b;
    double s = 0, r = (double)(asr_rand(seed) >> 11) / 9007199254740992.0;
    for (int i = 0; i < V; i++) if (lp[i] > ASR_NO / 2) s += exp((lp[i] - lp[b]) / temp);
    r *= s;
    for (int i = 0; i < V; i++) if (lp[i] > ASR_NO / 2) { r -= exp((lp[i] - lp[b]) / temp); if (r < 0) return i; }
    return b;
}
/* texto preso num laco: menos da metade das sequencias de quatro tokens e distinta */
static int asr_loops(const int *tk, int n) {
    const int m = n - 3; int uniq = 0;
    if (m < 20) return 0;
    for (int i = 0; i < m; i++) { int j = 0; while (j < i && memcmp(tk + i, tk + j, 4 * sizeof(int))) j++; uniq += j == i; }
    return uniq * 2 < m;
}
typedef struct { int tk[4096], n; float avg, quiet, temp; int loops; } AsrTry;
/* uma passada: prefixo pre[0..np) (contexto, inicio, idioma, tarefa) e geracao ate o fim ou metade do contexto */
static void asr_pass(Asr *a, const int *pre, int np, int sot_at, float temp, uint64_t *seed, float *lg, AsrTry *r) {
    const int max = a->tctx / 2 < a->tctx - np ? a->tctx / 2 : a->tctx - np; double sum = 0; float *l0 = lg + a->vocab;
    if (sot_at) asr_decode(a, pre, sot_at, 0, lg, NULL);
    asr_decode(a, pre + sot_at, np - sot_at, sot_at, lg, l0);
    r->quiet = expf(l0[a->nots - 1] - asr_lse(l0, a->vocab));      /* a marca "sem fala" vem logo antes de "sem tempos" */
    r->n = 0; r->temp = temp;
    for (;;) {
        asr_rules(a, r->tk, r->n, lg);
        const int t = asr_pick(lg, a->vocab, temp, seed);
        sum += lg[t];
        if (t == a->eot) break;
        r->tk[r->n++] = t;
        if (r->n >= max) break;
        asr_decode(a, &t, 1, np + r->n - 1, lg, NULL);
    }
    r->avg = (float)(sum / (r->n + 1)); r->loops = asr_loops(r->tk, r->n);
}

/* bytes dos tokens de texto em UTF-8 valido (sequencia quebrada vira U+FFFD), sem espacos nas pontas */
static char *asr_text(const Asr *a, const int *tk, int n) {
    size_t len = 0, o = 0; for (int i = 0; i < n; i++) if (tk[i] < a->ntok && tk[i] < a->eot) len += (size_t)a->toklen[tk[i]];
    uint8_t *b = xalloc(len + 1, 1); len = 0;
    for (int i = 0; i < n; i++) if (tk[i] < a->ntok && tk[i] < a->eot) { memcpy(b + len, a->tok[tk[i]], (size_t)a->toklen[tk[i]]); len += (size_t)a->toklen[tk[i]]; }
    char *s = xalloc(len * 3 + 1, 1);
    for (size_t i = 0; i < len; ) {
        const uint8_t c = b[i]; int k = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        for (int j = 1; j < k; j++) if (i + j >= len || (b[i + j] & 0xC0) != 0x80) k = 0;
        if (k == 3 && ((c == 0xE0 && b[i + 1] < 0xA0) || (c == 0xED && b[i + 1] > 0x9F))) k = 0;
        if (k == 4 && ((c == 0xF0 && b[i + 1] < 0x90) || (c == 0xF4 && b[i + 1] > 0x8F))) k = 0;
        if (k) { memcpy(s + o, b + i, (size_t)k); o += (size_t)k; i += (size_t)k; } else { memcpy(s + o, "\xEF\xBF\xBD", 3); o += 3; i++; }
    }
    free(b);
    while (o && (unsigned char)s[o - 1] <= ' ') o--;
    s[o] = 0;
    size_t z = 0; while (s[z] && (unsigned char)s[z] <= ' ') z++;
    memmove(s, s + z, o - z + 1);
    return s;
}
/* 0 = quem chamou pediu para parar */
static int asr_emit(const Asr *a, AsrResult *r, const AsrOpts *o, const int *tk, int n, double t0, double t1, const AsrTry *y) {
    if (t1 > r->dur) t1 = r->dur;                  /* na ultima janela o modelo pode fechar depois do fim do audio */
    char *s = asr_text(a, tk, n);
    if (!*s || t1 <= t0) { free(s); return 1; }
    if (r->n == r->cap) { r->cap = r->cap ? r->cap * 2 : 32; r->seg = realloc(r->seg, (size_t)r->cap * sizeof *r->seg); if (!r->seg) die("audio: sem memoria"); }
    r->seg[r->n] = (AsrSeg){ t0 + o->t_off, t1 + o->t_off, s, y->avg, y->quiet, y->temp };
    if (o->on_seg && !o->on_seg(o->ud, &r->seg[r->n])) { r->n++; r->stopped = 1; return 0; }
    r->n++;
    return 1;
}
static void asr_result_free(AsrResult *r) { for (int i = 0; i < r->n; i++) free(r->seg[i].text); free(r->seg); memset(r, 0, sizeof *r); }

static int asr_run(Asr *a, const float *pcm, int64_t n, int rate, const AsrOpts *opt, AsrResult *r, char *err, size_t cap) {
    static const AsrOpts zero; const AsrOpts *o = opt ? opt : &zero;
    memset(r, 0, sizeof *r);
    if (n < 1 || rate < 1000 || rate > 768000) { snprintf(err, cap, "no audio, or a sample rate outside 1000 to 768000 Hz"); return 0; }
    int lang = -1; char want[12] = "";
    if (o->lang && *o->lang && strcmp(o->lang, "auto")) {
        for (size_t i = 0; i < sizeof want - 1 && o->lang[i] && o->lang[i] != '-' && o->lang[i] != '_'; i++) want[i] = (char)tolower((unsigned char)o->lang[i]);
        for (int i = 0; i < a->nlang; i++) if (!strcmp(a->lang[i], want)) lang = i;
        if (lang < 0) { snprintf(err, cap, "the speech model does not know the language '%s' (use a code such as pt, en, es, or auto)", o->lang); return 0; }
    }
    int64_t ns; float *x = asr_resample(pcm, n, rate, &ns);
    if (!x) { snprintf(err, cap, "not enough memory for the audio"); return 0; }
    const int FR = 2 * a->actx, V = a->vocab, room = a->tctx / 2 - 1; const double tick = 2.0 * ASR_HOP / ASR_SR;
    float *mel = vt_alloc((size_t)FR * a->nm * 4), *enc = vt_alloc((size_t)a->actx * a->d * 4), *lg = vt_alloc((size_t)V * 2 * 4);
    AsrTry *cur = xalloc(1, sizeof *cur), *best = xalloc(1, sizeof *best);
    int *pre = xalloc((size_t)a->tctx + 8, sizeof(int)), *hist = xalloc((size_t)a->tctx, sizeof(int)), nh = 0;
    const int64_t total = ns / ASR_HOP;
    uint64_t seed = 0x9E3779B97F4A7C15ull;
    r->dur = (double)ns / ASR_SR;
    for (int64_t at = 0; at + 10 <= total && !r->stopped; ) {      /* sobra de menos de 0,1 s nao vira janela */
        const int64_t size = total - at < FR ? total - at : FR; const double base = (double)at * ASR_HOP / ASR_SR;
        const float *w = x + at * ASR_HOP; float pk = 0.0f;
        for (int64_t i = 0; i < size * ASR_HOP; i++) { const float v = fabsf(w[i]); if (v > pk) pk = v; }
        if (pk < 1e-4f) { at += size; continue; }                  /* silencio digital (-80 dB): o modelo inventaria texto */
        asr_mel(&a->mel, w, ns - at * ASR_HOP, FR, mel);
        asr_encode(a, mel, enc); asr_cross(a, enc);
        if (lang < 0) {
            asr_decode(a, &a->sot, 1, 0, lg, NULL);
            float s[512]; const int m = a->nlang < 512 ? a->nlang : 512;
            for (int i = 0; i < m; i++) s[i] = lg[a->lang_id[i]];
            lang = 0; for (int i = 1; i < m; i++) if (s[i] > s[lang]) lang = i;
            r->lang_p = expf(s[lang] - asr_lse(s, m));
        }
        int np = 0, sot_at = 0;
        if (o->context && nh) { pre[np++] = a->prev; const int k = nh < room ? nh : room; memcpy(pre + 1, hist + nh - k, (size_t)k * sizeof(int)); np += k; sot_at = np; }
        pre[np++] = a->sot; pre[np++] = a->lang_id[lang]; pre[np++] = o->translate ? a->translate : a->transcribe;
        int have = 0, good = 0;
        for (int k = 0; k <= (o->no_fallback ? 0 : 5) && !good; k++) {
            asr_pass(a, pre, np, sot_at, 0.2f * (float)k, &seed, lg, cur);
            good = (!cur->loops && cur->avg >= ASR_BAD) || (cur->quiet > ASR_QUIET && cur->avg < ASR_BAD);
            if (!have || good || cur->loops < best->loops || (cur->loops == best->loops && cur->avg > best->avg)) { AsrTry *t = best; best = cur; cur = t; have = 1; }
        }
        if (!o->no_fallback && best->quiet > ASR_QUIET && best->avg < ASR_BAD) { at += size; continue; }
        /* trechos: cada par de tempos seguidos fecha um e abre o outro */
        const int *tk = best->tk, m = best->n; const int single = m >= 2 && tk[m - 1] >= a->tsb && tk[m - 2] < a->tsb;
        int from = 0; int64_t step = size;
        for (int i = 1; i <= m && !r->stopped; i++) {
            const int cut = i < m ? tk[i] >= a->tsb && tk[i - 1] >= a->tsb : single && from;
            if (!cut) continue;
            asr_emit(a, r, o, tk + from, i - from, base + (tk[from] - a->tsb) * tick, base + (tk[i - 1] - a->tsb) * tick, best);
            from = i;
            if (!single) step = 2 * (int64_t)(tk[i - 1] - a->tsb);
        }
        if (!from && !r->stopped) {      /* nenhum par: a janela inteira e um trecho, ate o ultimo tempo dito */
            double end = (double)size * ASR_HOP / ASR_SR, t0 = m && tk[0] >= a->tsb ? (tk[0] - a->tsb) * tick : 0;
            for (int i = m - 1; i > 0; i--) if (tk[i] >= a->tsb) { if (tk[i] > a->tsb) end = (tk[i] - a->tsb) * tick; break; }
            asr_emit(a, r, o, tk, m, base + t0, base + end, best);
        }
        nh = best->temp > 0.5f ? 0 : nh;                          /* texto sorteado nao serve de contexto */
        if (best->temp <= 0.5f) for (int i = 0; i < m; i++) { if (nh == a->tctx) { memmove(hist, hist + 1, (size_t)(nh - 1) * sizeof(int)); nh--; } hist[nh++] = tk[i]; }
        at += step > 0 && step <= size ? step : size;
    }
    if (lang >= 0) snprintf(r->lang, sizeof r->lang, "%s", a->lang[lang]);
    vt_free(mel); vt_free(enc); vt_free(lg); free(cur); free(best); free(pre); free(hist); free(x);
    return 1;
}
