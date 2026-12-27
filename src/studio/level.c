/* ---------- studio/level.c: fases geradas (uma casa = 1 m) ----------
 * Quem prova que a fase tem saida e o jogador automatico (runtime/bot.js); aqui so se evita o que nao teria chance. */
typedef struct { int w, h; char *c; struct { int th, x, y; } *t; int nt, sx, sy; char err[300], next[200]; } StLevel;      /* c: '#' ou '.' */
typedef struct { int seed_add; double speed; int enemies; } StTune;      /* ajuste do ciclo de correcao: outra semente, inimigos mais lentos ou menos numerosos */
#define LC(L, x, y) ((L)->c[(y) * (L)->w + (x)])
static int lv_free(const StLevel *L, int x, int y) { return x >= 0 && y >= 0 && x < L->w && y < L->h && LC(L, x, y) == '.'; }
static int lv_used(const StLevel *L, int x, int y) { if (x == L->sx && y == L->sy) return 1; for (int i = 0; i < L->nt; i++) if (L->t[i].x == x && L->t[i].y == y) return 1; return 0; }
static void lv_put(StLevel *L, int th, int x, int y) { L->t[L->nt].th = th; L->t[L->nt].x = x; L->t[L->nt++].y = y; }
static const int LD[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
/* distancia em casas a partir de (x,y); shut: mascara de casas fechadas (portas), pode ser NULL */
static int lv_dist(const StLevel *L, int x, int y, const char *shut, int *d) {
    const int N = L->w * L->h; int *q = malloc((size_t)N * sizeof *q), a = 0, b = 0; if (!q) abort();
    for (int i = 0; i < N; i++) d[i] = -1;
    if (lv_free(L, x, y)) { d[y * L->w + x] = 0; q[b++] = y * L->w + x; }
    while (a < b) { const int i = q[a++]; for (int k = 0; k < 4; k++) { const int X = i % L->w + LD[k][0], Y = i / L->w + LD[k][1], j = Y * L->w + X; if (!lv_free(L, X, Y) || d[j] >= 0 || (shut && shut[j])) continue; d[j] = d[i] + 1; q[b++] = j; } }
    free(q); return b;
}
static void lv_maze(StLevel *L, uint64_t *r) {
    const int W = L->w, H = L->h; int *st = malloc((size_t)(W * H) * sizeof *st), n = 0; if (!st) abort();
    memset(L->c, '#', (size_t)(W * H)); LC(L, 1, 1) = '.'; st[n++] = W + 1;
    while (n) {
        const int i = st[n - 1], x = i % W, y = i / W; int op[4], k = 0;
        for (int d = 0; d < 4; d++) { const int X = x + 2 * LD[d][0], Y = y + 2 * LD[d][1]; if (X > 0 && Y > 0 && X < W - 1 && Y < H - 1 && LC(L, X, Y) == '#') op[k++] = d; }
        if (!k) { n--; continue; }
        const int d = op[stu_ri(r, k)]; LC(L, x + LD[d][0], y + LD[d][1]) = '.'; LC(L, x + 2 * LD[d][0], y + 2 * LD[d][1]) = '.'; st[n++] = (y + 2 * LD[d][1]) * W + x + 2 * LD[d][0];
    }
    /* mais voltas: num labirinto sem voltas um inimigo no corredor nao tem como ser contornado */
    for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) if (LC(L, x, y) == '#' && ((x ^ y) & 1) && stu_ri(r, 100) < 28) LC(L, x, y) = '.';
    free(st);
}
static void lv_rooms(StLevel *L, uint64_t *r) {
    const int W = L->w, H = L->h, nx = (W - 1) / 8 > 0 ? (W - 1) / 8 : 1, ny = (H - 1) / 7 > 0 ? (H - 1) / 7 : 1;
    memset(L->c, '#', (size_t)(W * H)); int X[20], Y[20];
    for (int i = 0; i <= nx; i++) X[i] = i * (W - 1) / nx;
    for (int i = 0; i <= ny; i++) Y[i] = i * (H - 1) / ny;
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) for (int y = Y[j] + 1; y < Y[j + 1]; y++) for (int x = X[i] + 1; x < X[i + 1]; x++) LC(L, x, y) = '.';
    char seen[400] = {0}; int st[400], n = 0; seen[0] = 1; st[n++] = 0;
    #define LV_OPEN(a, d) do { const int i_ = (a) % nx, j_ = (a) / nx; \
        if (LD[d][0]) { const int wx = X[i_ + (LD[d][0] > 0)], p = Y[j_] + 1 + stu_ri(r, Y[j_ + 1] - Y[j_] - 2); LC(L, wx, p) = LC(L, wx, p + 1) = '.'; } \
        else { const int wy = Y[j_ + (LD[d][1] > 0)], p = X[i_] + 1 + stu_ri(r, X[i_ + 1] - X[i_] - 2); LC(L, p, wy) = LC(L, p + 1, wy) = '.'; } } while (0)
    while (n) {
        const int a = st[n - 1]; int op[4], k = 0;
        for (int d = 0; d < 4; d++) { const int i = a % nx + LD[d][0], j = a / nx + LD[d][1]; if (i >= 0 && j >= 0 && i < nx && j < ny && !seen[j * nx + i]) op[k++] = d; }
        if (!k) { n--; continue; }
        const int d = op[stu_ri(r, k)], b = a + LD[d][0] + LD[d][1] * nx; LV_OPEN(a, d); seen[b] = 1; st[n++] = b;
    }
    for (int a = 0; a < nx * ny; a++) for (int d = 0; d < 2; d++) if (a % nx + LD[d][0] < nx && a / nx + LD[d][1] < ny && stu_ri(r, 100) < 35) LV_OPEN(a, d);
    #undef LV_OPEN
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) if (X[i + 1] - X[i] > 6 && Y[j + 1] - Y[j] > 6 && stu_ri(r, 2)) LC(L, (X[i] + X[i + 1]) / 2, (Y[j] + Y[j + 1]) / 2) = '#';
}
static void lv_arena(StLevel *L, uint64_t *r) {
    for (int y = 0; y < L->h; y++) for (int x = 0; x < L->w; x++) LC(L, x, y) = x && y && x < L->w - 1 && y < L->h - 1 ? '.' : '#';
    for (int k = L->w * L->h / 28; k--;) { const int x = 2 + stu_ri(r, L->w - 4), y = 2 + stu_ri(r, L->h - 4), v = stu_ri(r, 2), n = 1 + stu_ri(r, 3);
        int ok = 1; for (int b = -1; b <= n * v + 1; b++) for (int a = -1; a <= n * !v + 1; a++) if (!lv_free(L, x + a, y + b)) ok = 0;
        if (ok) for (int i = 0; i < n; i++) { const int X = x + i * !v, Y = y + i * v; if (X < L->w - 2 && Y < L->h - 2) LC(L, X, Y) = '#'; } }
}
/* chao com degraus, vaos e plataformas; tudo dentro do que o pulo alcanca. top[x]: linha do primeiro bloco do chao, H = vao */
static void lv_plat(StLevel *L, const StGame *g, uint64_t *r, int *top) {
    const int W = L->w, H = L->h; memset(L->c, '.', (size_t)(W * H));
    const double G = 25, vy = sqrt(2 * G * g->jump), air = 2 * vy / G; int gap = (int)(0.55 * g->speed * air), step = (int)(g->jump * 0.8); if (gap > 5) gap = 5; if (gap < 1) gap = 1; if (step < 1) step = 1;
    int y = H - 3, x = 0;
    while (x < W) {
        int n = x < 5 ? 6 : 3 + stu_ri(r, 5); if (W - x < 9) n = W - x;
        for (int i = 0; i < n && x < W; i++, x++) top[x] = y;
        if (x >= W) break;
        if (stu_ri(r, 100) < 40) { int v = 1 + stu_ri(r, gap); if (v > W - x - 8) v = 0; while (v-- > 0) top[x++] = H; }
        const int lo = H - 2, hi = H / 2 + 1; y += stu_ri(r, 2 * step + 1) - step; if (y > lo) y = lo; if (y < hi) y = hi;
    }
    for (x = 0; x < W; x++) for (int q = top[x]; q < H; q++) LC(L, x, q) = '#';
    for (int k = W / 7; k--;) {      /* plataformas soltas, ao alcance de um pulo do chao */
        const int a = 5 + stu_ri(r, W - 12), n = 2 + stu_ri(r, 3), base = top[a] < H ? top[a] : H - 3, q = base - 1 - step - (step > 1 ? stu_ri(r, 2) : 0); int ok = q > 2;
        for (int i = -1; i <= n && ok; i++) for (int b = -2; b <= 2; b++) if (a + i >= W || !lv_free(L, a + i, q + b)) ok = 0;
        for (int i = 0; i < n && ok; i++) LC(L, a + i, q) = '#';
    }
}
static int lv_stand(const StLevel *L, int x, int y) { return lv_free(L, x, y) && y + 1 < L->h && LC(L, x, y + 1) == '#' && lv_free(L, x, y - 1); }
/* casa livre sorteada: ok[] marca as permitidas; longe o bastante do comeco e das outras coisas */
static int lv_spot(const StLevel *L, const char *ok, const int *d, int far, int apart, uint64_t *r, int *x, int *y) {
    for (; apart >= 0; apart--) for (int t = 0, N = L->w * L->h; t < 4 * N; t++) {
        const int i = stu_ri(r, N), X = i % L->w, Y = i / L->w; if (!ok[i] || d[i] < far || lv_used(L, X, Y)) continue;
        int close_ = 0; for (int k = 0; k < L->nt && !close_; k++) close_ = abs(L->t[k].x - X) + abs(L->t[k].y - Y) < apart;
        if (!close_) { *x = X; *y = Y; return 1; }
    }
    return 0;
}
static int lv_generate(const StGame *g, int idx, const StTune *tu, StLevel *L) {
    const int side = g->kind == SK_PLAT, N = g->w * g->h; L->w = g->w; L->h = g->h; L->c = malloc((size_t)N + 1); L->t = calloc((size_t)N + 1, sizeof *L->t);
    int *d = malloc((size_t)N * sizeof *d), *e = malloc((size_t)N * sizeof *e), *top = calloc((size_t)g->w, sizeof *top); char *shut = calloc((size_t)N, 1), *ok = calloc((size_t)N, 1); int res = 0;
    if (!L->c || !L->t || !d || !e || !top || !shut || !ok) abort();
    uint64_t r = g->seed * 1000003u + (uint64_t)idx * 7919u + (uint64_t)tu->seed_add * 104729u;
    if (g->kind == SK_MAZE) lv_maze(L, &r); else if (g->kind == SK_ROOMS) lv_rooms(L, &r); else if (g->kind == SK_ARENA) lv_arena(L, &r); else lv_plat(L, g, &r, top);
    L->sx = 1; L->sy = 1; if (side) { L->sx = 2; L->sy = top[2] - 1; } else if (g->kind == SK_ARENA) { L->sx = g->w / 2; L->sy = g->h / 2; while (!lv_free(L, L->sx, L->sy)) L->sx--; }
    lv_dist(L, L->sx, L->sy, NULL, d);
    if (side) for (int i = 0; i < N; i++) d[i] = lv_stand(L, i % g->w, i / g->w) ? abs(i % g->w - L->sx) : -1;
    /* chegada: a casa mais longe do comeco */
    int gx = -1, gy = -1, best = -1; for (int i = 0; i < N; i++) if (d[i] > best && (!side || i % g->w < g->w - 2)) { best = d[i]; gx = i % g->w; gy = i / g->w; }
    if (side) for (int q = 0; q < g->h; q++) if (lv_stand(L, gx, q)) gy = q;      /* no chao, nao numa plataforma solta */
    for (int i = 0; i < g->n; i++) if (g->th[i].role == SR_GOAL && g->th[i].count) { if (lv_used(L, gx, gy)) { int x, y; memset(ok, 0, (size_t)N); for (int k = 0; k < N; k++) ok[k] = d[k] > 0; if (!lv_spot(L, ok, d, best / 2, 3, &r, &x, &y)) goto full; lv_put(L, i, x, y); } else lv_put(L, i, gx, gy); }
    /* portas: cada uma corta o caminho ate a chegada; as chaves ficam do lado do comeco */
    int doors = 0, nd = 0; for (int i = 0; i < g->n; i++) doors += g->th[i].role == SR_DOOR && g->th[i].count;
    for (int i = 0; i < g->n; i++) if (g->th[i].role == SR_DOOR && g->th[i].count) {
        nd++; int px = -1, py = -1;
        if (side) {
            const int want = g->w - 4 - (g->w - 12) * (nd - 1) / (2 * doors); for (int x = want; x > 8 && px < 0; x--) if (top[x] < g->h && top[x - 1] == top[x] && top[x + 1] == top[x] && x != gx && !shut[(top[x] - 1) * g->w + x]) px = x;
            if (px < 0) goto nodoor;
            py = top[px] - 1; for (int q = 0; q < py; q++) LC(L, px, q) = '#';
            for (int q = 1; q < g->h; q++) for (int x = px - 1; x <= px + 1; x += 2) if (q < py && LC(L, x, q) == '#') LC(L, x, q) = '.';      /* plataforma encostada na parede da porta */
            shut[py * g->w + px] = 1; lv_put(L, i, px, py); continue;
        }
        int bl = 1 << 30;      /* casa cujo fechamento separa a chegada, perto da chegada para a primeira porta e no meio para as outras */
        for (int c = 0; c < N; c++) { const int x = c % g->w, y = c / g->w; if (d[c] < 4 || shut[c] || lv_used(L, x, y)) continue;
            const int hor = !lv_free(L, x - 1, y) && !lv_free(L, x + 1, y), ver = !lv_free(L, x, y - 1) && !lv_free(L, x, y + 1); if (!hor && !ver) continue;
            const int cost = abs(best * (doors - nd + 1) / (doors + 1) + (nd == 1 ? best / (doors + 1) : 0) - d[c]); if (cost >= bl) continue;
            shut[c] = 1; lv_dist(L, L->sx, L->sy, shut, e); shut[c] = 0; if (e[gy * g->w + gx] < 0) { bl = cost; px = x; py = y; } }
        if (px < 0) {      /* nenhum ponto de passagem unico: paredes em volta da chegada, com a porta no lado do caminho */
            int k = -1; for (int q = 0; q < 4; q++) { const int x = gx + LD[q][0], y = gy + LD[q][1]; if (lv_free(L, x, y) && !lv_used(L, x, y) && (k < 0 || d[y * g->w + x] < d[(gy + LD[k][1]) * g->w + gx + LD[k][0]])) k = q; }
            if (k < 0) goto nodoor;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { const int x = gx + a, y = gy + b; if ((a || b) && !(a == LD[k][0] && b == LD[k][1]) && lv_free(L, x, y) && !lv_used(L, x, y)) LC(L, x, y) = '#'; }
            px = gx + LD[k][0]; py = gy + LD[k][1]; lv_dist(L, L->sx, L->sy, NULL, d); if (d[py * g->w + px] < 0) goto nodoor;
        }
        shut[py * g->w + px] = 1; lv_put(L, i, px, py);
    }
    lv_dist(L, L->sx, L->sy, shut, e);
    if (side) { int wall = g->w; for (int c = 0; c < N; c++) if (shut[c] && c % g->w < wall) wall = c % g->w; for (int c = 0; c < N; c++) e[c] = d[c] >= 0 && c % g->w < wall ? d[c] : -1; }
    if (!side) lv_dist(L, L->sx, L->sy, NULL, d);
    /* depois das portas a parede nova pode ter fechado casas: d vale so onde ainda e livre */
    if (side) for (int c = 0; c < N; c++) if (!lv_stand(L, c % g->w, c / g->w) || shut[c]) d[c] = e[c] = -1;
    static const int ORDER[] = {SR_KEY, SR_COLLECT, SR_HEAL, SR_BOOST, SR_HAZARD, SR_ENEMY};
    for (int o = 0; o < 6; o++) for (int i = 0; i < g->n; i++) if (g->th[i].role == ORDER[o]) {
        const int role = ORDER[o]; int n = g->th[i].count;
        if (role == SR_ENEMY && n) { n = (int)floor(n * (g->levels > 1 ? 0.6 + 0.4 * idx / (g->levels - 1) : 1) + 0.5) + tu->enemies; if (n < 1) n = 1; }      /* as primeiras fases tem menos inimigos */
        for (int k = 0; k < n; k++) {
            int x = 0, y = 0; for (int c = 0; c < N; c++) { const int X = c % g->w, Y = c / g->w; ok[c] = (role == SR_KEY ? e[c] : d[c]) > 0 && !shut[c];
                if (ok[c] && role == SR_HAZARD) { if (side) ok[c] = LC(L, X, Y + 1) == '#' && lv_stand(L, X - 1, Y) && lv_stand(L, X + 1, Y); else { int f = 0; for (int q = 0; q < 4; q++) f += lv_free(L, X + LD[q][0], Y + LD[q][1]); ok[c] = f >= 3; } }
                if (ok[c] && role == SR_ENEMY && side && g->th[i].move != SM_FLY) ok[c] = lv_stand(L, X - 1, Y) && lv_stand(L, X + 1, Y); }
            const int far = role == SR_ENEMY ? 6 : role == SR_HAZARD ? 3 : 2;
            if (lv_spot(L, ok, d, far, role == SR_COLLECT || role == SR_KEY ? 5 : 3, &r, &x, &y)) { if (role == SR_ENEMY && side && g->th[i].move == SM_FLY && lv_free(L, x, y - 1)) y--; lv_put(L, i, x, y); continue; }
            if (role == SR_HAZARD || role == SR_ENEMY || role == SR_BOOST || role == SR_HEAL) break;      /* nao coube: a fase segue com menos */
            goto full;
        }
    }
    res = 1; goto end;
full: snprintf(L->err, sizeof L->err, "level %d has no room for every thing", idx + 1); snprintf(L->next, sizeof L->next, "make size larger, for example [%d, %d], or lower the counts", g->w + 10 > 120 ? 120 : g->w + 10, g->h + 6 > 48 ? 48 : g->h + 6); goto end;
nodoor: snprintf(L->err, sizeof L->err, "level %d has no place for a door", idx + 1); snprintf(L->next, sizeof L->next, "use fewer doors, or make size larger, for example [%d, %d]", g->w + 10 > 120 ? 120 : g->w + 10, g->h);
end:
    free(d); free(e); free(top); free(shut); free(ok);
    return res;
}
/* fase desenhada pelo modelo */
static int lv_map(const StGame *g, int idx, const StJ *m, StLevel *L) {
    int w = 0, h = 0, y = 0, np = 0; for (const StJ *c = m->t == SJ_ARR ? m->kid : NULL; c; c = c->next) { if (c->t != SJ_STR) { w = 0; break; } const int l = (int)strlen(c->s); if (l > w) w = l; h++; }
    if (w < 3 || w > 120 || h < 3 || h > 48) { snprintf(L->err, sizeof L->err, "maps.%d must be a list of 3 to 48 rows of 3 to 120 characters", idx + 1); snprintf(L->next, sizeof L->next, "use \"maps\":{\"%d\":[\"#######\",\"#P...G#\",\"#######\"]}", idx + 1); return 0; }
    L->w = w; L->h = h; L->c = malloc((size_t)(w * h) + 1); L->t = calloc((size_t)(w * h) + 1, sizeof *L->t); if (!L->c || !L->t) abort();
    memset(L->c, '.', (size_t)(w * h)); L->sx = L->sy = -1;
    for (const StJ *c = m->kid; c; c = c->next, y++) for (int x = 0; c->s[x]; x++) {
        const char q = c->s[x]; if (q == '#') { LC(L, x, y) = '#'; continue; }
        if (q == '.' || q == ' ') continue;
        if (q == 'P') { L->sx = x; L->sy = y; np++; continue; }
        int k = -1; for (int i = 0; i < g->n; i++) if (g->th[i].sym == q) k = i;
        if (k < 0) { StB s = {0}; for (int i = 0; i < g->n; i++) sb_f(&s, " %c=%s", g->th[i].sym, g->th[i].id); snprintf(L->err, sizeof L->err, "maps.%d row %d column %d has `%c`, which is not a symbol", idx + 1, y + 1, x + 1, q); snprintf(L->next, sizeof L->next, "use only #=wall .=empty P=player%.140s", s.n ? s.p : ""); free(s.p); return 0; }
        lv_put(L, k, x, y);
    }
    if (np != 1) { snprintf(L->err, sizeof L->err, "maps.%d has %d players", idx + 1, np); snprintf(L->next, sizeof L->next, "put exactly one P in the map"); return 0; }
    for (int i = 0; i < g->n; i++) {
        int n = 0; for (int k = 0; k < L->nt; k++) n += L->t[k].th == i;
        if (!n && (g->reach == i || (g->collect | g->defeat) >> i & 1)) { snprintf(L->err, sizeof L->err, "maps.%d has no %s (symbol %c), which the player needs to win", idx + 1, g->th[i].id, g->th[i].sym); snprintf(L->next, sizeof L->next, "put %c in the map", g->th[i].sym); return 0; }
    }
    return 1;
}
static void lv_free_level(StLevel *L) { free(L->c); free(L->t); memset(L, 0, sizeof *L); }
