/* ---------- video: cortes, movimento, quadros-chave e linha do tempo (docs/video.md) ----------
 * O plugin entrega a faixa pedida em amostras pequenas (ate 128x72, ate 4 por segundo). De cada uma ficam 16x9 blocos de cor media, um
 * histograma e quanto ela mudou desde a anterior; os pontos nao ficam. Com isso:
 *   corte      mudanca de blocos e de cores bem acima da vizinhanca (um clarao de uma amostra nao conta)
 *   gradual    trecho curto em que tudo muda aos poucos e o antes e o depois sao diferentes
 *   movimento  parte da imagem que muda entre amostras
 *   escolha    um quadro parado por cena; depois, enquanto houver vaga, a amostra mais diferente das ja escolhidas (ponto mais distante).
 *              Quadro igual a um ja escolhido nunca entra, entao tela parada ou cena repetida nao gasta token. */
#define VD_BX 16
#define VD_BY 9
#define VD_NB (VD_BX * VD_BY)
#define VD_NH 32
#define VD_MAXS 5000                 /* amostras por analise */
#define VD_MAXSEG 400
#define VD_MAXPICK 96
#define VD_DUP 0.12f                 /* abaixo disto dois quadros sao a mesma imagem */
typedef struct { float t, d, h, mv, det; float blk[VD_NB][3], hist[VD_NH]; } VdSamp;
typedef struct { int a, b, grad, same, dark; float mv; int rep; } VdSeg;      /* amostras a..b; same: cena anterior igual (-1: nenhuma) */
typedef struct {
    char path[4300]; long long size, mtime; double from, to, fps; int keys;
    VdSamp *s; int n; VdSeg *g; int ng;
    uint8_t *prev; int pw, ph;
} VdScan;

static float vd_luma(const uint8_t *p) { return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]; }
static void vd_soft(float *h, int n, float v) {      /* faixa com divisao entre vizinhas: um ponto na fronteira nao pula de faixa por ruido */
    v = v * n - 0.5f; int i = (int)floorf(v); const float f = v - i;
    h[i < 0 ? 0 : i >= n ? n - 1 : i] += 1 - f; i++; h[i < 0 ? 0 : i >= n ? n - 1 : i] += f;
}
static int vd_samp_cb(void *u, int i, const uint8_t *px, int w, int h) {
    VdScan *S = u; if (S->n >= VD_MAXS) return 0;
    VdSamp *s = &S->s[S->n]; memset(s, 0, sizeof *s);
    s->t = (float)(S->from + i / S->fps);
    int cnt[VD_NB] = {0}; const float inv = 1.0f / ((float)w * h); long chg = 0; double det = 0;
    const int cmp = S->prev && S->pw == w && S->ph == h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint8_t *p = px + 3 * ((size_t)y * w + x); const int b = (y * VD_BY / h) * VD_BX + x * VD_BX / w; const float l = vd_luma(p);
        for (int c = 0; c < 3; c++) s->blk[b][c] += p[c];
        cnt[b]++;
        vd_soft(s->hist, 16, l / 256); vd_soft(s->hist + 16, 8, (p[2] - l) / 460 + 0.5f); vd_soft(s->hist + 24, 8, (p[0] - l) / 460 + 0.5f);
        if (x) det += fabsf(l - vd_luma(p - 3));
        if (cmp) { const uint8_t *q = S->prev + 3 * ((size_t)y * w + x); if (fabsf(l - vd_luma(q)) > 14) chg++; }
    }
    for (int b = 0; b < VD_NB; b++) if (cnt[b]) for (int c = 0; c < 3; c++) s->blk[b][c] /= cnt[b];
    for (int k = 0; k < VD_NH; k++) s->hist[k] *= inv;
    s->mv = cmp ? chg * inv : 0; s->det = (float)(det * inv);
    if (!cmp) { free(S->prev); S->prev = malloc((size_t)w * h * 3); S->pw = w; S->ph = h; }
    if (S->prev) memcpy(S->prev, px, (size_t)w * h * 3);
    S->n++;
    return 1;
}
/* quanto dois quadros diferem: media dos blocos (0..1) e os 4 blocos que mais mudaram (0..1), e o histograma (0..1) */
static void vd_diff(const VdSamp *a, const VdSamp *b, float *mean, float *top, float *hist) {
    float sum = 0, t4[4] = {0}, h = 0;
    for (int i = 0; i < VD_NB; i++) {
        const float d = (fabsf(a->blk[i][0] - b->blk[i][0]) + fabsf(a->blk[i][1] - b->blk[i][1]) + fabsf(a->blk[i][2] - b->blk[i][2])) / 3;
        sum += d;
        for (int k = 0; k < 4; k++) if (d > t4[k]) { for (int j = 3; j > k; j--) t4[j] = t4[j - 1]; t4[k] = d; break; }
    }
    for (int i = 0; i < VD_NH; i++) h += fabsf(a->hist[i] - b->hist[i]);
    *mean = sum / VD_NB / 255; *top = (t4[0] + t4[1] + t4[2] + t4[3]) / 4 / 255; *hist = h / 6;
}
/* novidade de um quadro em relacao a outro: a mudanca geral, ou uma mudanca forte num canto (texto novo, uma peca que aparece) */
static float vd_nov(const VdSamp *a, const VdSamp *b) { float m, t, h; vd_diff(a, b, &m, &t, &h); m *= 6.4f; t *= 3.2f; return m > t ? m : t; }
/* forca de corte entre dois quadros, 0..1 */
static float vd_cutness(const VdSamp *a, const VdSamp *b) { float m, t, h; vd_diff(a, b, &m, &t, &h); m *= 5; h *= 1.7f; return 0.5f * (m > 1 ? 1 : m) + 0.5f * (h > 1 ? 1 : h); }

static void vd_addseg(VdScan *S, int a, int b, int grad) {
    if (b < a || S->ng >= VD_MAXSEG) { if (S->ng && b >= a) S->g[S->ng - 1].b = b; return; }
    VdSeg *g = &S->g[S->ng++]; memset(g, 0, sizeof *g); g->a = a; g->b = b; g->grad = grad; g->same = -1;
}
static void vd_segment(VdScan *S) {
    const int n = S->n; VdSamp *s = S->s; S->ng = 0; if (!n) return;
    unsigned char *cut = calloc((size_t)n + 1, 1);      /* 1 corte seco, 2 meio de uma transicao gradual, 3 o resto dela */
    for (int i = 1; i < n; i++) s[i].d = vd_cutness(&s[i - 1], &s[i]);
    const int longest = (int)(3 * S->fps) + 1;
    for (int i = 1; i < n; ) {                                      /* gradual: uma corrida curta de mudancas entre dois trechos calmos, sem um salto que explique tudo */
        if (s[i].d < 0.03f) { i++; continue; }
        int j = i; float top = 0; while (j < n && s[j].d >= 0.03f) { if (s[j].d > top) top = s[j].d; j++; }
        const float all = vd_cutness(&s[i - 1], &s[j < n ? j : n - 1]);
        if (j - i >= 2 && j - i <= longest && j < n && i > 1 && all >= 0.3f && top < 0.7f * all) { for (int k = i; k < j; k++) cut[k] = 3; cut[(i + j) / 2] = 2; }
        i = j;
    }
    for (int i = 1; i < n; i++) {
        if (cut[i] || s[i].d < 0.22f) continue;
        float nb = 0; int k = 0;
        for (int j = i - 4; j <= i + 4; j++) if (j >= 1 && j < n && j != i) { nb += s[j].d < 0.5f ? s[j].d : 0.5f; k++; }
        if (k && s[i].d < 0.6f && s[i].d < 2.5f * nb / k) continue;
        if (i + 1 < n && vd_cutness(&s[i - 1], &s[i + 1]) < 0.1f && s[i + 1].d > 0.15f) { i++; continue; }      /* clarao: volta ao que era */
        cut[i] = 1;
    }
    int a = 0, gr = 0;
    for (int i = 1; i <= n; i++) if (i == n || cut[i] == 1 || cut[i] == 2) { vd_addseg(S, a, i - 1, gr); a = i; gr = i < n && cut[i] == 2; }
    free(cut);
    for (int k = 0; k < S->ng; k++) {
        VdSeg *g = &S->g[k]; double mv = 0; for (int i = g->a + 1; i <= g->b; i++) mv += s[i].mv;
        g->mv = g->b > g->a ? (float)(mv / (g->b - g->a)) : 0;
        const int l = g->b - g->a + 1, lo = g->a + l / 5, hi = g->b - l / 5; float best = -1e9f; const float mid = (lo + hi) * 0.5f;
        for (int i = lo; i <= hi; i++) {                            /* o quadro mais parado e nitido do miolo; empate: o do meio */
            const float q = s[i].det * 0.02f - 2 * (s[i].mv + (i < g->b ? s[i + 1].mv : 0)) * (i > g->a) - 0.02f * fabsf(i - mid) / l;
            if (q > best) { best = q; g->rep = i; }
        }
        g->dark = s[g->rep].det < 0.6f && s[g->rep].hist[0] + s[g->rep].hist[1] > 0.95f;
        for (int j = 0; j < k && g->same < 0; j++) if (vd_nov(&s[S->g[j].rep], &s[g->rep]) < VD_DUP) g->same = S->g[j].same >= 0 ? S->g[j].same : j;
    }
}
static int vd_icmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
/* escolhe ate max amostras (indices em ordem de tempo) */
static int vd_pick(const VdScan *S, int max, int *out) {
    if (max > VD_MAXPICK) max = VD_MAXPICK;
    if (!S->n || max < 1) return 0;
    float *near = malloc(sizeof(float) * (size_t)S->n), *tn = malloc(sizeof(float) * (size_t)S->n); unsigned char *rep = calloc((size_t)S->n, 1); int k = 0;
    if (!near || !tn || !rep) { free(near); free(tn); free(rep); return 0; }
    const float span = S->s[S->n - 1].t - S->s[0].t + 0.001f;
    for (int i = 0; i < S->n; i++) near[i] = tn[i] = 1e9f;
    int first = 0; for (int g = 1; g < S->ng; g++) if ((S->g[g].b - S->g[g].a) * !S->g[g].dark > (S->g[first].b - S->g[first].a) * !S->g[first].dark) first = g;
    for (int g = 0; g < S->ng; g++) rep[S->g[g].rep] = S->g[g].dark ? 0 : 1;
    int c = S->g[first].rep;
    while (c >= 0 && k < max) {
        out[k++] = c; float best = 0; int nx = -1;
        for (int i = 0; i < S->n; i++) {
            const float d = vd_nov(&S->s[c], &S->s[i]), t = fabsf(S->s[c].t - S->s[i].t) / span; if (d < near[i]) near[i] = d; if (t < tn[i]) tn[i] = t;
            if (near[i] < VD_DUP) continue;
            const float tw = tn[i] * max < 1 ? tn[i] * max : 1;      /* longe no tempo do que ja foi escolhido vale um pouco mais */
            const float v = ((near[i] > 2 ? 2 : near[i]) + 0.3f * tw) * (1 - 0.5f * (S->s[i].mv > 1 ? 1 : S->s[i].mv)) + (rep[i] ? 4 : 0);      /* as cenas primeiro */
            if (v > best) { best = v; nx = i; }
        }
        c = nx;
    }
    free(near); free(tn); free(rep);
    qsort(out, (size_t)k, sizeof *out, vd_icmp);
    return k;
}
static void vd_clock(char *o, size_t cap, double t) {
    const long ds = (long)(t * 10 + 0.5), s = ds / 10;
    if (s >= 3600) snprintf(o, cap, "%ld:%02ld:%02ld.%ld", s / 3600, s / 60 % 60, s % 60, ds % 10); else snprintf(o, cap, "%02ld:%02ld.%ld", s / 60, s % 60, ds % 10);
}
/* "12.5", "12s", "1:05", "1:02:03.5"; -1 = nao e um tempo */
static double vd_time(const char *s) {
    double v = 0; int parts = 0;
    while (*s == ' ') s++;
    for (;;) {
        char *e; if (!isdigit((unsigned char)*s)) return -1;
        const double x = strtod(s, &e); v = v * 60 + x; parts++; s = e;
        if (*s != ':' || parts > 2) break;
        s++;
    }
    if (*s == 's') s++;
    while (*s == ' ') s++;
    return *s || !(v < 1e7) ? -1 : v;
}
#ifndef _WIN32
static VdScan g_vd;      /* a ultima analise: a pergunta seguinte sobre o mesmo trecho nao decodifica de novo */
static VdScan *vd_scan(const char *path, const VdMeta *m, double from, double to, char *err, size_t ecap) {
    VdScan *S = &g_vd;
    if (S->n && !strcmp(S->path, path) && S->size == m->size && S->mtime == m->mtime && S->from == from && S->to == to) return S;
    free(S->s); free(S->g); free(S->prev); memset(S, 0, sizeof *S);
    char run[1500]; if (!vd_plugin(run, sizeof run)) { snprintf(err, ecap, VD_NOPLUG); return NULL; }
    const double len = to - from;
    S->fps = len * 4 <= VD_MAXS - 50 ? 4 : (VD_MAXS - 50) / len; if (len < 8) S->fps = 8;
    if (m->fps > 0 && S->fps > m->fps) S->fps = m->fps;
    S->keys = len > 1200;                                            /* acima de 20 minutos: so os quadros-chave do proprio arquivo, muito mais rapido */
    if (S->keys && S->fps > 1) S->fps = 1;
    S->from = from; S->to = to; S->size = m->size; S->mtime = m->mtime; snprintf(S->path, sizeof S->path, "%s", path);
    S->s = malloc(sizeof(VdSamp) * VD_MAXS); S->g = malloc(sizeof(VdSeg) * VD_MAXSEG);
    char a[32], b[32], r[32], w[8] = "128", h[8] = "128"; snprintf(a, sizeof a, "%.3f", from); snprintf(b, sizeof b, "%.3f", to); snprintf(r, sizeof r, "%.6f", S->fps);
    S->fps = atof(r);
    char *av[] = { run, (char *)"frames", (char *)path, a, b, r, w, h, S->keys ? (char *)"keys" : NULL, NULL };
    int nf = 0; const int ok = S->s && S->g && vd_run(av, 1800, vd_samp_cb, S, NULL, 0, &nf, err, ecap);
    if (!ok || !S->n) { if (ok) snprintf(err, ecap, "the video decoder returned no picture for this part"); free(S->s); free(S->g); free(S->prev); memset(S, 0, sizeof *S); return NULL; }
    free(S->prev); S->prev = NULL;
    vd_segment(S);
    return S;
}
static const char *vd_motion(float mv) { return mv < 0.004f ? "still" : mv < 0.04f ? "little motion" : mv < 0.2f ? "motion" : "strong motion"; }
/* metadados numa linha */
static size_t vd_info_text(const char *name, const VdMeta *m, char *o, size_t cap) {
    char d[32], nm[200]; vd_clock(d, sizeof d, m->dur); vd_text(nm, sizeof nm, (const uint8_t *)name, strlen(name)); size_t n = 0;
#define VP(...) do { if (n < cap) n += (size_t)snprintf(o + n, cap - n, __VA_ARGS__); } while (0)
    VP("[video %s: %s", nm, m->dur > 0 ? d : "unknown length");
    if (m->w > 0) VP(", %dx%d", m->w, m->h);
    if (m->fps > 0) VP(", %.4g frames/s", m->fps);
    VP(", %s", m->kind);
    if (m->vcodec[0]) VP(" %s", vd_codec_name(m->vcodec));
    if (m->rot) VP(", rotated %d degrees by the player", m->rot);
    if (m->acodec[0]) VP(", audio %s %d Hz %d ch (not heard: katana has no speech recognition)", vd_codec_name(m->acodec), m->arate, m->ach); else VP(", no audio");
    VP(", %.1f MB", m->size / 1048576.0);
    if (m->made[0]) VP(", made %s", m->made);
    if (m->title[0]) VP(", title \"%s\"", m->title);
    VP("]\n");
    return n < cap ? n : cap - 1;
}
/* a linha do tempo; mais de `max` cenas: as vizinhas mais curtas dividem a linha */
static size_t vd_timeline(const VdScan *S, int max, char *o, size_t cap) {
    char a[32], b[32]; size_t n = 0; const VdSamp *s = S->s; vd_clock(a, sizeof a, S->from); vd_clock(b, sizeof b, S->to);
    VP("Timeline %s-%s, %d scene%s (from %d samples, %.2g per second%s):\n", a, b, S->ng, S->ng == 1 ? "" : "s", S->n, S->fps, S->keys ? "; only the file's own key pictures, so short events can be missing: use from and to for a closer look" : "");
    const int per = S->ng > max ? (S->ng + max - 1) / max : 1;
    for (int i = 0; i < S->ng; i += per) {
        const int j = i + per - 1 < S->ng ? i + per - 1 : S->ng - 1; const VdSeg *g = &S->g[i];
        float mv = 0; for (int k = i; k <= j; k++) if (S->g[k].mv > mv) mv = S->g[k].mv;
        vd_clock(a, sizeof a, s[g->a].t); vd_clock(b, sizeof b, j + 1 < S->ng ? s[S->g[j + 1].a].t : S->to);
        if (j > i) VP("#%d-%d %s-%s: %d short scenes, up to %s (%.0f%% of the picture changes between samples)\n", i + 1, j + 1, a, b, j - i + 1, vd_motion(mv), mv * 100);
        else {
            VP("#%d %s-%s: %s", i + 1, a, b, vd_motion(mv));
            if (mv >= 0.004f) VP(" (%.*f%% changes)", mv < 0.1f, mv * 100);
            if (g->grad) VP(", starts with a gradual transition");
            if (g->dark) VP(", dark or empty");
            if (g->same >= 0) VP(", same picture as #%d", g->same + 1);
            VP("\n");
        }
    }
    return n < cap ? n : cap - 1;
}
#undef VP
#endif
