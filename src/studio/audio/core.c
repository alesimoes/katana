/* ---------- studio/audio/core.c: base do som do estudio (docs/studio/audio.md) ----------
 * Memoria contada, erros, buffers, gerador de numeros por semente, filtros, osciladores sem serrilhado, modos ressonantes, bolhas, FFT, JSON.
 * Tudo e deterministico: a mesma semente e os mesmos parametros dao os mesmos bytes. Um erro sai por longjmp ate snd_make, que solta a memoria:
 * o modulo nunca encerra o processo nem escreve no terminal. */
#define SND_PI 3.14159265358979323846
#define SND_SR 44100                      /* taxa do formato comum do estudio */
#define SND_MAXSEC 180                    /* teto de duracao, em segundos */
#define SND_MAXMEM ((size_t)768 << 20)

typedef struct { float *d; int n, ch, rate, loop; } SndBuf;      /* amostras intercaladas; loop: repete do comeco ao fim */
typedef struct SndMem { struct SndMem *prev, *next; size_t sz, pad; } SndMem;
static _Thread_local struct { jmp_buf jb; SndMem *mem; size_t used; char err[300], next[200]; } g_snd;

/* falha: o que esta errado e, em `next`, a acao com um valor que funciona */
static _Noreturn void snd_die(const char *next, const char *f, ...) {
    va_list a; va_start(a, f); vsnprintf(g_snd.err, sizeof g_snd.err, f, a); va_end(a);
    snprintf(g_snd.next, sizeof g_snd.next, "%s", next); longjmp(g_snd.jb, 1);
}
static void *snd_alloc(size_t n, size_t sz) {
    const size_t want = (n ? n : 1) * sz; SndMem *m = NULL;
    if (g_snd.used + want <= SND_MAXMEM) m = calloc(1, want + sizeof *m);
    if (!m) snd_die("use a shorter \"seconds\", for example 5", "the sound does not fit in memory");
    m->sz = want; m->next = g_snd.mem; if (g_snd.mem) g_snd.mem->prev = m;
    g_snd.mem = m; g_snd.used += want; return m + 1;
}
static void snd_drop(void *p) {
    if (!p) return;
    SndMem *m = (SndMem *)p - 1; if (m->prev) m->prev->next = m->next; else g_snd.mem = m->next;
    if (m->next) m->next->prev = m->prev;
    g_snd.used -= m->sz; free(m);
}
static void snd_drop_all(void) { while (g_snd.mem) snd_drop(g_snd.mem + 1); g_snd.used = 0; }

static SndBuf snd_newn(int n, int ch) {
    SndBuf b; b.n = n > 0 ? n : 1; b.ch = ch; b.rate = SND_SR; b.loop = 0; b.d = snd_alloc((size_t)b.n * ch, sizeof(float)); return b;
}
static SndBuf snd_new(double sec, int ch) {
    if (!(sec > 0.001)) sec = 0.001;
    if (sec > SND_MAXSEC) sec = SND_MAXSEC;
    return snd_newn((int)(sec * SND_SR + 0.5), ch);
}
static void snd_free(SndBuf *b) { snd_drop(b->d); b->d = NULL; b->n = 0; }

/* ---- numeros ---- */
typedef struct { uint64_t s; } SndRng;
static uint64_t snd_next(SndRng *r) {
    uint64_t z = (r->s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
static double snd_u(SndRng *r) { return (double)(snd_next(r) >> 11) * (1.0 / 9007199254740992.0); }
static double snd_r(SndRng *r, double a, double b) { return a + (b - a) * snd_u(r); }
static double snd_rl(SndRng *r, double a, double b) { return a * pow(b / a, snd_u(r)); }      /* uniforme no logaritmo: frequencias */
static double snd_w(SndRng *r) { return 2 * snd_u(r) - 1; }
static int snd_i(SndRng *r, int n) { return n > 0 ? (int)(snd_next(r) % (uint64_t)n) : 0; }
static double snd_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double snd_db(double db) { return pow(10, db / 20); }
static double snd_todb(double a) { return a > 1e-9 ? 20 * log10(a) : -180; }
static double snd_poisson(SndRng *r, double rate) { return -log(1 - snd_u(r)) / (rate > 1e-6 ? rate : 1e-6); }      /* tempo ate o proximo evento */

/* curva por pontos igualmente espacados (x de 0 a 1), suave nas emendas */
static double snd_curve(const float *p, int n, double x) {
    x = snd_clamp(x, 0, 1) * (n - 1); const int i = (int)x; if (i >= n - 1) return p[n - 1];
    double f = x - i; f = f * f * (3 - 2 * f);
    return p[i] + (p[i + 1] - p[i]) * f;
}
/* passeio aleatorio suave entre -1 e 1, com `hz` alvos por segundo */
typedef struct { double a, b, x, dx; } SndWalk;
static void snd_walk_set(SndWalk *w, SndRng *r, double hz) { w->a = snd_w(r); w->b = snd_w(r); w->x = snd_u(r); w->dx = hz / SND_SR; }
static double snd_walk(SndWalk *w, SndRng *r) {
    w->x += w->dx; if (w->x >= 1) { w->x -= 1; w->a = w->b; w->b = snd_w(r); }
    const double f = w->x * w->x * (3 - 2 * w->x); return w->a + (w->b - w->a) * f;
}

/* ---- filtros ---- */
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } SndBq;
enum { SND_LP, SND_HP, SND_BP, SND_HS };
static void snd_bq_set(SndBq *f, int t, double rate, double fc, double q, double db) {
    fc = snd_clamp(fc, 5, rate * 0.49);
    const double w = 2 * SND_PI * fc / rate, c = cos(w), s = sin(w), al = s / (2 * q), A = pow(10, db / 40);
    double b0, b1, b2, a0, a1, a2;
    if (t == SND_LP) { b1 = 1 - c; b0 = b2 = b1 / 2; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (t == SND_HP) { b1 = -(1 + c); b0 = b2 = -b1 / 2; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (t == SND_BP) { b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else {
        const double r = 2 * sqrt(A) * al;
        b0 = A * ((A + 1) + (A - 1) * c + r); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - r);
        a0 = (A + 1) - (A - 1) * c + r; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - r;
    }
    f->b0 = b0 / a0; f->b1 = b1 / a0; f->b2 = b2 / a0; f->a1 = a1 / a0; f->a2 = a2 / a0;
}
static double snd_bq(SndBq *f, double x) {
    const double y = f->b0 * x + f->z1; f->z1 = f->b1 * x - f->a1 * y + f->z2; f->z2 = f->b2 * x - f->a2 * y; return y;
}
/* filtro de estado variavel (trapezoidal): aguenta corte mudando a cada amostra */
typedef struct { double s1, s2, fc, g; } SndSvf;      /* fc, g: ultimo corte e sua tangente, refeita so quando ele muda 0,2% */
static double snd_svf(SndSvf *f, double x, double fc, double q, int t) {
    if (fabs(fc - f->fc) > 0.002 * f->fc) { f->fc = fc; f->g = tan(SND_PI * snd_clamp(fc, 10, SND_SR * 0.45) / SND_SR); }
    const double g = f->g, k = 1 / q, h = 1 / (1 + g * (g + k));
    const double hp = (x - (g + k) * f->s1 - f->s2) * h, bp = g * hp + f->s1, lp = g * bp + f->s2;
    f->s1 = g * hp + bp; f->s2 = g * bp + lp;
    return t == SND_LP ? lp : t == SND_HP ? hp : bp * k;
}
static double snd_op_a(double fc) { return 1 - exp(-2 * SND_PI * snd_clamp(fc, 0.01, SND_SR * 0.49) / SND_SR); }      /* um polo: y += a (x - y) */
typedef struct { double b0, b1, b2, b3, b4, b5, b6; } SndPink;
static double snd_pink(SndPink *p, double w) {
    p->b0 = 0.99886 * p->b0 + w * 0.0555179; p->b1 = 0.99332 * p->b1 + w * 0.0750759; p->b2 = 0.96900 * p->b2 + w * 0.1538520;
    p->b3 = 0.86650 * p->b3 + w * 0.3104856; p->b4 = 0.55000 * p->b4 + w * 0.5329522; p->b5 = -0.7616 * p->b5 - w * 0.0168980;
    const double y = p->b0 + p->b1 + p->b2 + p->b3 + p->b4 + p->b5 + p->b6 + w * 0.5362; p->b6 = w * 0.115926; return y * 0.11;
}

/* ---- osciladores: dente de serra e quadrada com o degrau corrigido (polyBLEP) ---- */
static double snd_blep(double p, double dt) {
    if (p < dt) { p /= dt; return p + p - p * p - 1; }
    if (p > 1 - dt) { p = (p - 1) / dt; return p * p + p + p + 1; }
    return 0;
}
static double snd_saw(double p, double dt) { return 2 * p - 1 - snd_blep(p, dt); }
static double snd_square(double p, double dt) {
    double q = p + 0.5; if (q >= 1) q -= 1;
    return (p < 0.5 ? 1 : -1) + snd_blep(p, dt) - snd_blep(q, dt);
}
static double snd_ph(double *p, double dt) { const double v = *p; *p += dt; *p -= floor(*p); return v; }

/* ---- eventos somados a um som ---- */
static void snd_pan(SndBuf *b, int i, double v, double pan) {      /* pan de -1 a 1, potencia constante; em mono nao faz nada */
    if (i < 0 || i >= b->n) return;
    if (b->ch == 1) { b->d[i] += (float)v; return; }
    const double a = (pan + 1) * SND_PI / 4; b->d[2 * (size_t)i] += (float)(v * cos(a)); b->d[2 * (size_t)i + 1] += (float)(v * sin(a));
}
/* senoide amortecida: um modo de um corpo batido. t60 em segundos; df: subida de tom em Hz por segundo (bolhas) */
static void snd_ring(SndBuf *b, double t0, double f, double t60, double amp, double df, double pan) {
    if (f < 10 || f > SND_SR * 0.45 || t60 <= 0) return;
    const int s = (int)(t0 * SND_SR); int m = (int)(t60 * 1.2 * SND_SR); if (m > b->n - s) m = b->n - s;
    const double k = exp(-6.9078 / (t60 * SND_SR)), a = (pan + 1) * SND_PI / 4, l = b->ch > 1 ? cos(a) : 1, r = sin(a), dw = 2 * SND_PI * df / SND_SR / SND_SR;
    double e = amp, ph = 0, w = 2 * SND_PI * f / SND_SR;
    for (int i = 0; i < m; i++) {
        if (s + i >= 0) { float *o = b->d + (size_t)(s + i) * b->ch; const double v = e * sin(ph); o[0] += (float)(v * l); if (b->ch > 1) o[1] += (float)(v * r); }
        e *= k; ph += w; w += dw; if (w > SND_PI * 0.9) break;
    }
}
/* corpo batido: razoes dos modos, amortecimento que cresce com a frequencia, contato de duracao tc (quanto mais mole, menos agudo) */
static void snd_strike(SndBuf *b, SndRng *r, double t0, double f1, const float *ratio, int nr, double t60, double damp, double tc, double amp, double spread, double pan) {
    const double at = snd_r(r, 0.12, 0.45);      /* ponto batido: cada modo responde conforme a forma dele ali */
    for (int i = 0; i < nr; i++) {
        const double f = f1 * ratio[i] * (1 + spread * snd_w(r)), x = f * tc;
        snd_ring(b, t0, f, t60 / (1 + damp * (ratio[i] - 1)), amp / (1 + 4 * x * x) * (0.3 + 0.7 * fabs(sin(SND_PI * (i + 1) * at))), 0, pan);
    }
}
static void snd_burst(SndBuf *b, SndRng *r, double t0, double at, double t60, double fc, double q, int type, double amp, double pan) {      /* ruido filtrado */
    SndSvf f = {0}; const int s = (int)(t0 * SND_SR); int m = (int)((at + t60 * 1.2) * SND_SR); if (m > b->n - s) m = b->n - s;
    for (int i = 0; i < m; i++) {
        const double t = (double)i / SND_SR, e = t < at ? t / at : exp(-6.9078 * (t - at) / t60);
        snd_pan(b, s + i, amp * e * snd_svf(&f, snd_w(r), fc, q, type), pan);
    }
}
/* bolha de ar na agua: frequencia de Minnaert pelo raio, tom que sobe quando ela se aproxima da superficie */
static void snd_bubble(SndBuf *b, SndRng *r, double t0, double radius_mm, double amp, double pan) {
    const double f = 3260 / radius_mm, d = 0.043 * f + 0.0014 * pow(f, 1.5); snd_ring(b, t0, f, 6.9 / d, amp, f * d * 0.1 * snd_u(r), pan);
}
static void snd_fade(SndBuf *b, double in, double out) {
    int a = (int)(in * b->rate), z = (int)(out * b->rate); if (a > b->n / 2) a = b->n / 2;
    if (z > b->n / 2) z = b->n / 2;
    for (int i = 0; i < a; i++) for (int c = 0; c < b->ch; c++) b->d[(size_t)i * b->ch + c] *= (float)(0.5 - 0.5 * cos(SND_PI * i / a));
    for (int i = 0; i < z; i++) for (int c = 0; c < b->ch; c++) b->d[(size_t)(b->n - 1 - i) * b->ch + c] *= (float)(0.5 - 0.5 * cos(SND_PI * i / z));
}
static double snd_peak(const SndBuf *b) { double p = 0; for (size_t i = 0; i < (size_t)b->n * b->ch; i++) { const double a = fabs(b->d[i]); if (a > p) p = a; } return p; }
static void snd_gain(SndBuf *b, double g) { for (size_t i = 0; i < (size_t)b->n * b->ch; i++) b->d[i] = (float)(b->d[i] * g); }
static void snd_mean0(SndBuf *b) {          /* tira a media: uma constante, nao estraga o loop */
    for (int c = 0; c < b->ch; c++) {
        double s = 0; for (int i = 0; i < b->n; i++) s += b->d[(size_t)i * b->ch + c];
        s /= b->n; for (int i = 0; i < b->n; i++) b->d[(size_t)i * b->ch + c] -= (float)s;
    }
}
static SndBuf snd_mono(const SndBuf *b) {
    SndBuf o = snd_newn(b->n, 1); o.loop = b->loop;
    for (int i = 0; i < b->n; i++) { double s = 0; for (int c = 0; c < b->ch; c++) s += b->d[(size_t)i * b->ch + c]; o.d[i] = (float)(s / b->ch); }
    return o;
}
static void snd_filter(SndBuf *b, int type, double fc, double q) {      /* num loop, a primeira volta so aquece o filtro */
    for (int c = 0; c < b->ch; c++) {
        SndBq f = {0}; snd_bq_set(&f, type, b->rate, fc, q, 0);
        if (b->loop) for (int i = 0; i < b->n; i++) snd_bq(&f, b->d[(size_t)i * b->ch + c]);
        for (int i = 0; i < b->n; i++) { float *p = b->d + (size_t)i * b->ch + c; *p = (float)snd_bq(&f, *p); }
    }
}
/* o que passa de n volta fundido no comeco, em potencia constante: serve para ruido, em que as duas pontas nao se parecem */
static void snd_loop_xfade(SndBuf *b, int n) {
    const int xf = b->n - n;
    for (int i = 0; i < xf; i++) {
        const double x = (double)i / xf * SND_PI / 2, g = sin(x), h = cos(x);
        for (int c = 0; c < b->ch; c++) { float *p = b->d + (size_t)i * b->ch + c; *p = (float)(*p * g + b->d[(size_t)(n + i) * b->ch + c] * h); }
    }
    b->n = n; b->loop = 1;
}
/* FFT de potencia de dois, no lugar */
static void snd_fft(double *re, double *im, int n) {
    for (int i = 1, j = 0; i < n; i++) {
        int k = n >> 1; for (; j & k; k >>= 1) j ^= k;
        j ^= k; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) for (int k = 0; k < len / 2; k++) {
        const double c = cos(-2 * SND_PI * k / len), s = sin(-2 * SND_PI * k / len);
        for (int i = k; i < n; i += len) {
            const int j = i + len / 2; const double x = re[j] * c - im[j] * s, y = re[j] * s + im[j] * c;
            re[j] = re[i] - x; im[j] = im[i] - y; re[i] += x; im[i] += y;
        }
    }
}
/* espectro de potencia medio em mono; m potencia de dois; devolve m/2 valores */
static double *snd_spectrum(const SndBuf *b, int m) {
    double *o = snd_alloc(m / 2, sizeof *o), *re = snd_alloc(m, sizeof *re), *im = snd_alloc(m, sizeof *im);
    for (int s = 0; s == 0 || s + m <= b->n; s += m / 2) {
        for (int i = 0; i < m; i++) {
            double v = 0; if (s + i < b->n) for (int c = 0; c < b->ch; c++) v += b->d[(size_t)(s + i) * b->ch + c];
            re[i] = v / b->ch * (0.5 - 0.5 * cos(2 * SND_PI * i / m)); im[i] = 0;
        }
        snd_fft(re, im, m); for (int i = 0; i < m / 2; i++) o[i] += re[i] * re[i] + im[i] * im[i];
    }
    snd_drop(re); snd_drop(im); return o;
}

/* ---- JSON: leitura minima do pedido ---- */
typedef struct SndJ { int t; double num; char *s, *key; struct SndJ *kid, *next; } SndJ;      /* t: n numero, s texto, a lista, o objeto, b logico, z nulo */
static void sndj_ws(const char **p) { while (**p == ' ' || **p == '\n' || **p == '\t' || **p == '\r') (*p)++; }
static _Noreturn void sndj_bad(void) { snd_die("send one JSON object, like {\"kind\":\"sound_step\",\"type\":\"gravel\"}", "the part is not valid JSON"); }
static char *sndj_str(const char **p) {
    const char *q = ++*p; while (*q && *q != '"') { if (*q == '\\' && q[1]) q++; q++; }
    if (*q != '"') sndj_bad();
    char *o = snd_alloc((size_t)(q - *p) + 1, 1); size_t n = 0;
    for (const char *c = *p; c < q; c++) {
        if (*c != '\\') { o[n++] = *c; continue; }
        c++;
        if (*c == 'n') o[n++] = '\n'; else if (*c == 't') o[n++] = '\t'; else if (*c == 'u') { o[n++] = '?'; c += q - c > 4 ? 4 : 0; } else o[n++] = *c;
    }
    *p = q + 1; return o;
}
static SndJ *sndj_val(const char **p, int depth) {
    sndj_ws(p); if (depth > 40) sndj_bad();
    SndJ *j = snd_alloc(1, sizeof *j);
    if (**p == '{' || **p == '[') {
        const char close = **p == '{' ? '}' : ']'; j->t = **p == '{' ? 'o' : 'a'; (*p)++; SndJ **tail = &j->kid;
        for (;;) {
            char *key = NULL;
            sndj_ws(p); if (**p == close) { (*p)++; return j; }
            if (j->kid) { if (**p != ',') sndj_bad(); (*p)++; sndj_ws(p); }
            if (j->t == 'o') { if (**p != '"') sndj_bad(); key = sndj_str(p); sndj_ws(p); if (**p != ':') sndj_bad(); (*p)++; }
            SndJ *k = sndj_val(p, depth + 1); k->key = key; *tail = k; tail = &k->next;
        }
    }
    if (**p == '"') { j->t = 's'; j->s = sndj_str(p); return j; }
    if (!strncmp(*p, "true", 4)) { j->t = 'b'; j->num = 1; *p += 4; return j; }
    if (!strncmp(*p, "false", 5)) { j->t = 'b'; *p += 5; return j; }
    if (!strncmp(*p, "null", 4)) { j->t = 'z'; *p += 4; return j; }
    char *e; j->t = 'n'; j->num = strtod(*p, &e); if (e == *p || !(fabs(j->num) < 1e15)) sndj_bad();
    *p = e; return j;
}
#include "studio/asked.c"
static const SndJ *sndj_get(const SndJ *j, const char *k) { if (j && j->t == 'o') for (const SndJ *i = j->kid; i; i = i->next) if (!strcmp(i->key, k)) { asked_got(k); return i->t == 'z' ? NULL : i; } return NULL; }
/* numero com faixa: fora dela e erro com a faixa escrita, nunca um corte calado */
static double sndj_num(const SndJ *j, const char *k, double d, double lo, double hi) {
    const SndJ *v = sndj_get(j, k); char nx[120]; if (!v) return d;
    if ((v->t != 'n' && v->t != 'b') || v->num < lo || v->num > hi) { snprintf(nx, sizeof nx, "set \"%s\" to %g", k, d); snd_die(nx, "\"%s\" must be a number from %g to %g", k, lo, hi); }
    return v->num;
}
static const char *sndj_s(const SndJ *j, const char *k, const char *d) {
    const SndJ *v = sndj_get(j, k); char nx[120]; if (!v) return d;
    if (v->t != 's') { snprintf(nx, sizeof nx, "set \"%s\" to \"%s\"", k, d ? d : "..."); snd_die(nx, "\"%s\" must be a text", k); }
    return v->s;
}
static int sndj_arr(const SndJ *a, double *o, int max) { int n = 0; if (a && a->t == 'a') for (const SndJ *i = a->kid; i && n < max; i = i->next) if (i->t == 'n') o[n++] = i->num; return n; }
/* escolha numa lista "a|b|c": igual, ou contida no texto pedido ("wet gravel" -> gravel); senao, erro com a lista */
static int snd_pick(const char *key, const char *want, const char *list) {
    int i = 0, part = -1; const size_t w = strlen(want); char one[48], nx[200];
    for (const char *p = list;; i++) {
        const size_t n = strcspn(p, "|"); snprintf(one, sizeof one, "%.*s", (int)n, p);
        if (w == n && !strcmp(one, want)) return i;
        if (part < 0 && (strstr(want, one) || (w > 2 && strstr(one, want)))) part = i;
        if (!p[n]) break;
        p += n + 1;
    }
    if (part >= 0) return part;
    snprintf(nx, sizeof nx, "set \"%s\" to \"%.*s\"", key, (int)strcspn(list, "|"), list);
    snd_die(nx, "\"%s\": \"%.40s\" does not exist; use %s", key, want, list);
}
