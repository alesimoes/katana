/* ---------- studio/game/level.c: geracao de fases e a prova de que da para terminar ----------
 * Nenhuma fase sai sem prova: uma lista de teclas [mascara, passos] que, jogada com as regras do jogo (sim.c, iguais as exportadas),
 * pega o que e preciso e chega ao fim. Vista de cima: caminho na grade com chaves e portas, depois as teclas. De lado: busca nos
 * proprios pulos do jogador, com a fisica do jogo. Quebra-cabeca: montado de tras para a frente e resolvido de novo.
 * A prova cobre lugar, chaves, perigos e pulos. Inimigo nao entra: disso cuida balance.c e o jogo de prova em tests.js. */
typedef struct { uint8_t *m; int *n; int len, cap; } GkRuns;
static void gk_run(GkRuns *r, int mask, int n) {
    if (n <= 0) return;
    if (r->len && r->m[r->len - 1] == mask) { r->n[r->len - 1] += n; return; }
    if (r->len == r->cap) { r->cap = r->cap * 2 + 64; r->m = realloc(r->m, (size_t)r->cap); r->n = realloc(r->n, (size_t)r->cap * sizeof(int)); if (!r->m || !r->n) abort(); }
    r->m[r->len] = (uint8_t)mask; r->n[r->len++] = n;
}
static void gk_runs_free(GkRuns *r) { free(r->m); free(r->n); memset(r, 0, sizeof *r); }

typedef struct { char why[300], next[200]; int cells, dead, dx, dy, steps, pushes; } GkProof;      /* dead = lugares sem volta; (dx,dy) o primeiro */

static int gk_level_init(GkLevel *l, int w, int h, int side) {
    memset(l, 0, sizeof *l); l->w = w; l->h = h; l->side = side; l->g = malloc((size_t)(w * h)); l->at = malloc((size_t)(w * h) * sizeof(int16_t));
    if (!l->g || !l->at) abort();
    memset(l->g, '#', (size_t)(w * h)); for (int i = 0; i < w * h; i++) l->at[i] = -1;
    return 1;
}
static void gk_level_free(GkLevel *l) { free(l->g); free(l->at); l->g = NULL; l->at = NULL; }
static int gk_put(GkLevel *l, int kind, int cell) {
    if (l->n >= 600) return 0;
    l->t[l->n] = (GkT){kind, cell % l->w, cell / l->w, -1}; l->at[cell] = (int16_t)l->n++; return 1;
}
/* numera as chaves, as portas e o que e preciso pegar; 0 = mais de 64 */
static int gk_bits(GkLevel *l, const GkKind *k, uint64_t *must) {
    int n = 0; *must = 0;
    for (int i = 0; i < l->n; i++) { const GkKind *q = &k[l->t[i].kind]; l->t[i].bit = -1; if (q->role != GR_KEY && q->role != GR_DOOR && !q->must) continue; if (n == 64) return 0; if (q->must) *must |= 1ull << n; l->t[i].bit = n++; }
    return 1;
}
static int gk_replay(const GkLevel *l, const GkKind *k, const GkCtl *c, const int *size, uint64_t must, const GkRuns *r) {
    GkPlay p = {0}; p.b = gk_spawn(l, size);
    for (int i = 0; i < r->len; i++) for (int j = 0; j < r->n[i]; j++) { gk_tick(&p, r->m[i], c, l, k, must); if (p.fell || p.hurt) return 0; if (p.won) return i == r->len - 1 && j == r->n[i] - 1; }
    return 0;
}

/* ======== vista de cima ======== */
static const int GK_DX[4] = {1, 0, -1, 0}, GK_DY[4] = {0, 1, 0, -1};
/* distancia em passos a partir de from; block = celula tratada como parede (-1 nenhuma). Porta fechada e perigo barram, a menos que through */
static void gk_flood(const GkLevel *l, const GkKind *k, uint64_t have, int from, int block, int through, int *dist, int *back) {
    const int n = l->w * l->h; int *q = malloc((size_t)n * sizeof(int)), a = 0, b = 0; if (!q) abort();
    for (int i = 0; i < n; i++) dist[i] = -1;
    dist[from] = 0; q[b++] = from; if (back) back[from] = -1;
    while (a < b) {
        const int i = q[a++], x = i % l->w, y = i / l->w;
        for (int d = 0; d < 4; d++) {
            const int c = x + GK_DX[d], r = y + GK_DY[d], j = r * l->w + c;
            if (c < 0 || r < 0 || c >= l->w || r >= l->h || dist[j] >= 0 || j == block || l->g[j] == '#') continue;
            const int t = l->at[j];
            if (t >= 0 && !through) { const int role = k[l->t[t].kind].role; if (role == GR_HAZARD || (role == GR_DOOR && !(have >> l->t[t].bit & 1))) continue; }
            dist[j] = dist[i] + 1; if (back) back[j] = i; q[b++] = j;
        }
    }
    free(q);
}
/* teclas que levam o corpo ate o centro da celula; 0 = nao chegou */
static int gk_steer(GkPlay *p, int cell, const GkCtl *c, const GkLevel *l, const GkKind *k, uint64_t must, GkRuns *out, int stop_at_goal) {
    const int tx = cell % l->w * GK_CELL + 4096, ty = cell / l->w * GK_CELL + 4096;
    for (int i = 0; i < 1200; i++) {
        const int dx = tx - (p->b.x + p->b.w / 2), dy = ty - (p->b.y + p->b.h / 2), f = c->friction > 0 ? c->friction : 1; int m = 0;
        const int sx = (int)((int64_t)p->b.vx * abs(p->b.vx) / (2 * f)), sy = (int)((int64_t)p->b.vy * abs(p->b.vy) / (2 * f)), tol = 700;
        if (abs(dx) <= tol && abs(dy) <= tol && abs(p->b.vx) < 400 && abs(p->b.vy) < 400) return 1;
        if (dx - sx > tol / 2) m |= 2; else if (dx - sx < -tol / 2) m |= 1;
        if (dy - sy > tol / 2) m |= 8; else if (dy - sy < -tol / 2) m |= 4;
        gk_tick(p, m, c, l, k, must); gk_run(out, m, 1);
        if (p->hurt) return 0;
        if (p->won && stop_at_goal) return 1;
    }
    return 0;
}
static int gk_solve_top(const GkLevel *l, const GkKind *k, const GkCtl *c, const int *size, uint64_t must, GkRuns *out, GkProof *pf) {
    const int n = l->w * l->h; int *dist = malloc((size_t)n * sizeof(int)), *back = malloc((size_t)n * sizeof(int)), *path = malloc((size_t)n * sizeof(int)), ok = 0; if (!dist || !back || !path) abort();
    GkPlay p = {0}; p.b = gk_spawn(l, size); int at = l->sy * l->w + l->sx;
    for (int guard = 0; guard < 200 && !ok; guard++) {
        gk_flood(l, k, p.have, at, -1, 0, dist, back); int best = -1, goal = -1; pf->cells = 0;
        for (int i = 0; i < n; i++) pf->cells += dist[i] >= 0;
        for (int i = 0; i < l->n; i++) {      /* o mais perto primeiro; abrir porta nunca fecha nada, entao a ordem nao impede de terminar */
            const GkT *t = &l->t[i]; const int j = t->y * l->w + t->x, role = k[t->kind].role;
            if (role == GR_DOOR && !(p.have >> t->bit & 1)) {      /* porta: conta a celula vizinha, se a chave ja esta na mao */
                uint64_t key = 0; for (int z = 0; z < l->n; z++) if (l->t[z].kind == k[t->kind].needs) key |= 1ull << l->t[z].bit;
                if (p.have & key) for (int d = 0; d < 4; d++) { const int x = t->x + GK_DX[d], y = t->y + GK_DY[d], a = y * l->w + x; if (x >= 0 && y >= 0 && x < l->w && y < l->h && dist[a] >= 0 && (best < 0 || dist[a] < dist[best])) best = a; }
                continue;
            }
            if (dist[j] < 0) continue;
            if (role == GR_GOAL && goal < 0) goal = j;
            if (role != GR_DOOR && t->bit >= 0 && !(p.have >> t->bit & 1) && (best < 0 || dist[j] < dist[best])) best = j;
        }
        const int want = (p.have & must) == must && goal >= 0 ? goal : best;
        if (want < 0) {
            const char *id = "the goal"; int x = -1, y = -1;
            for (int i = 0; i < l->n; i++) { const GkT *t = &l->t[i]; const int r = k[t->kind].role; if ((r == GR_GOAL && x < 0) || (t->bit >= 0 && (must >> t->bit & 1) && !(p.have >> t->bit & 1))) { id = k[t->kind].id; x = t->x; y = t->y; } }
            if (x < 0) snprintf(pf->why, sizeof pf->why, "there is no goal in the level"); else snprintf(pf->why, sizeof pf->why, "\"%s\" at [%d, %d] cannot be reached from the start [%d, %d] (%d cells can be reached)", id, x, y, l->sx, l->sy, pf->cells);
            snprintf(pf->next, sizeof pf->next, "open a way to it, or put its key on the near side of the door"); break;
        }
        int len = 0; for (int i = want; i != at; i = back[i]) path[len++] = i;
        int moved = 1; while (len > 0 && moved && !p.won) moved = gk_steer(&p, path[--len], c, l, k, must, out, 1);
        if (!moved) { snprintf(pf->why, sizeof pf->why, "the player gets stuck near [%d, %d]", p.b.x / GK_CELL, p.b.y / GK_CELL); snprintf(pf->next, sizeof pf->next, "raise control.friction or lower player.speed"); break; }
        if (p.won) ok = 1;
        at = want;
        /* encostado na porta com a chave: um empurrao para abrir */
        for (int i = 0; i < l->n && !ok; i++) if (k[l->t[i].kind].role == GR_DOOR && !(p.have >> l->t[i].bit & 1) && abs(l->t[i].x - at % l->w) + abs(l->t[i].y - at / l->w) == 1) {
            const int dx = l->t[i].x - at % l->w, dy = l->t[i].y - at / l->w, m = dx > 0 ? 2 : dx < 0 ? 1 : dy > 0 ? 8 : 4;
            for (int q = 0; q < 40 && !(p.have >> l->t[i].bit & 1); q++) { gk_tick(&p, m, c, l, k, must); gk_run(out, m, 1); }
            if (p.have >> l->t[i].bit & 1) { gk_steer(&p, at, c, l, k, must, out, 1); break; }
        }
    }
    free(dist); free(back); free(path); return ok;
}

/* ======== vista de lado: busca nos movimentos ======== */
#define GK_MOVES 17
/* um movimento inteiro, ate parar no chao; devolve os passos, 0 = caiu, se machucou ou nao saiu do lugar. rec grava as teclas */
static int gk_leap(GkPlay *p, int mv, const GkCtl *c, const GkLevel *l, const GkKind *k, uint64_t must, GkRuns *rec) {
    const int dir = mv & 1 ? 1 : 2; int t = 0; const GkBody b0 = p->b; const uint64_t h0 = p->have;
    #define GK_T(m) do { const int m_ = (m); gk_tick(p, m_, c, l, k, must); t++; if (rec) gk_run(rec, m_, 1); if (p->fell || p->hurt) return 0; if (p->won) return t; } while (0)
    if (mv == 16) { for (int i = 0; i < 12; i++) GK_T(8); while (!p->b.ground && t < 240) GK_T(0); }      /* desce da plataforma */
    else if (mv < 4) { const int n = mv < 2 ? 5 : 14; for (int i = 0; i < n; i++) GK_T(dir); while (!p->b.ground && t < 240) GK_T(mv < 2 ? 0 : dir); }
    else {      /* pulo: quanto segura o botao, quando solta a direcao, com ou sem segundo pulo */
        const int q = mv - 4, hold = q & 2 ? 40 : 7, early = q & 4, twice = q & 8; int second = 0;
        if (twice && !c->airJumps) return 0;
        GK_T(early ? 0 : dir);
        GK_T((early ? 0 : dir) | 16);
        while (!p->b.ground && t < 300) {
            int m = t < hold ? 16 : 0;
            if (twice && p->b.vy > 0 && !second) second = t;
            if (second) m = t == second ? 0 : t < second + hold ? 16 : 0;
            if (early ? p->b.vy > -c->jump / 2 : 1) m |= dir;      /* early: sobe reto e so depois vai para o lado */
            GK_T(m);
        }
    }
    if (t >= 240) return 0;
    for (int i = 0; i < 30 && p->b.ground && p->b.vx; i++) GK_T(0);      /* para, para o proximo movimento comecar sempre igual */
    while (!p->b.ground && t < 400) GK_T(0);
    if (p->b.held) GK_T(0);
    #undef GK_T
    return p->b.ground && (p->b.x != b0.x || p->b.y != b0.y || p->have != h0) ? t : 0;
}
typedef struct { GkPlay p; int back, mv, cost; } GkNode;
typedef struct { int from, to; } GkEdge;
static uint64_t gk_place_key(const GkPlay *p) { return (uint64_t)(uint32_t)(p->b.x / 1536) << 20 | (uint32_t)(p->b.y / 1024); }
static int gk_solve_side(const GkLevel *l, const GkKind *k, const GkCtl *c, const int *size, uint64_t must, GkRuns *out, GkProof *pf) {
    enum { CAP = 60000, HASH = 1 << 17 };
    GkNode *v = malloc(CAP * sizeof *v); int *tab = malloc(HASH * sizeof(int)), *heap = malloc(CAP * 20 * sizeof(int)), *chain = malloc(CAP * sizeof(int)); GkEdge *ed = malloc(CAP * 17 * sizeof *ed); char *good = malloc(CAP); int ok = 0;
    if (!v || !tab || !heap || !chain || !ed || !good) abort();
    GkPlay p = {0}; p.b = gk_spawn(l, size);
    for (int i = 0; i < 20 && !p.b.ground; i++) { gk_tick(&p, 0, c, l, k, must); gk_run(out, 0, 1); }
    if (!p.b.ground) { snprintf(pf->why, sizeof pf->why, "the start [%d, %d] is not above the ground", l->sx, l->sy); snprintf(pf->next, sizeof pf->next, "put P on the cell right above a #"); goto end; }
    for (int phase = 0; phase < 64 && !ok; phase++) {      /* cada fase da busca acaba ao pegar algo novo, e examina tudo que se alcanca antes disso */
        int n = 0, hn = 0, ne = 0, found = -1; for (int i = 0; i < HASH; i++) tab[i] = -1;
        #define GK_HUSH(i) do { int z = hn++; const int e_ = (i); while (z > 0) { const int q = (z - 1) / 2; if (v[heap[q]].cost <= v[e_].cost) break; heap[z] = heap[q]; z = q; } heap[z] = e_; } while (0)
        v[n++] = (GkNode){p, -1, 0, 0}; tab[(gk_place_key(&p) * 0x9E3779B97F4A7C15ull) >> 47] = 0; GK_HUSH(0);
        while (hn > 0) {
            const int i = heap[0], e = heap[--hn]; int z = 0;
            for (;;) { int q = 2 * z + 1; if (q >= hn) break; if (q + 1 < hn && v[heap[q + 1]].cost < v[heap[q]].cost) q++; if (v[heap[q]].cost >= v[e].cost) break; heap[z] = heap[q]; z = q; }
            if (hn) heap[z] = e;
            if (v[i].p.have != p.have || v[i].p.won) { if (found < 0 || (v[i].p.won && !v[found].p.won && v[i].cost < v[found].cost + 600)) found = i; continue; }
            for (int mv = 0; mv < GK_MOVES; mv++) {
                GkPlay q = v[i].p; const int t = gk_leap(&q, mv, c, l, k, must, NULL); if (!t || n >= CAP) continue;
                const uint64_t key = gk_place_key(&q); uint32_t h = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 47); const int fresh = q.have != p.have || q.won; int hit = -1;
                if (!fresh) { while (tab[h] >= 0) { if (gk_place_key(&v[tab[h]].p) == key) { hit = tab[h]; break; } h = (h + 1) & (HASH - 1); } }
                if (hit < 0) { hit = n; v[n++] = (GkNode){q, i, mv, v[i].cost + t}; if (!fresh) tab[h] = hit; GK_HUSH(hit); }
                ed[ne++] = (GkEdge){i, hit};
            }
        }
        #undef GK_HUSH
        /* becos: lugares de onde nao se volta ao comeco da fase da busca nem se pega nada novo */
        for (int i = 0; i < n; i++) good[i] = i == 0 || v[i].p.have != p.have || v[i].p.won;
        for (int again = 1; again;) { again = 0; for (int i = ne - 1; i >= 0; i--) if (good[ed[i].to] && !good[ed[i].from]) { good[ed[i].from] = 1; again = 1; } }
        for (int i = 0; i < n; i++) if (!good[i] && v[i].p.b.y < l->h * GK_CELL) { if (!pf->dead++) { pf->dx = gk_cell(v[i].p.b.x + v[i].p.b.w / 2); pf->dy = gk_cell(v[i].p.b.y + v[i].p.b.h / 2); } }
        pf->cells = n;
        if (found < 0) {
            int far = 0; for (int i = 0; i < n; i++) if (v[i].p.b.x > v[far].p.b.x) far = i;
            const char *id = "the goal"; int x = 0, y = 0; for (int i = 0; i < l->n; i++) { const GkT *t = &l->t[i]; if (k[t->kind].role == GR_GOAL || (t->bit >= 0 && (must >> t->bit & 1) && !(p.have >> t->bit & 1))) { id = k[t->kind].id; x = t->x; y = t->y; } }
            snprintf(pf->why, sizeof pf->why, "\"%s\" at [%d, %d] cannot be reached: the farthest place the player gets to the right is [%d, %d]", id, x, y, gk_cell(v[far].p.b.x + v[far].p.b.w / 2), gk_cell(v[far].p.b.y + v[far].p.b.h / 2));
            snprintf(pf->next, sizeof pf->next, "add ground there, or raise player.jump"); break;
        }
        int len = 0; for (int i = found; i > 0; i = v[i].back) chain[len++] = i;
        for (int i = len - 1; i >= 0; i--) { GkPlay q = v[v[chain[i]].back].p; gk_leap(&q, v[chain[i]].mv, c, l, k, must, out); }
        ok = v[found].p.won; p = v[found].p;
        if (!ok && pf->dead) pf->dead = pf->dead;      /* segue: beco e aviso, nao impede a prova */
    }
end:
    free(v); free(tab); free(heap); free(chain); free(ed); free(good); return ok;
}

/* ======== quebra-cabeca de empurrar ======== */
typedef struct { uint8_t box[8]; uint8_t at; } GkZ;      /* celulas em ordem; ate 8 blocos e 255 celulas */
typedef struct { GkZ z; int back, cost, push, from; } GkZN;
static uint32_t gk_zhash(const GkZ *z) { uint32_t h = 2166136261u; for (size_t i = 0; i < sizeof *z; i++) h = (h ^ ((const uint8_t *)z)[i]) * 16777619u; return h ^ h >> 15; }
static void gk_zsort(GkZ *z, int n) { for (int i = 1; i < n; i++) for (int j = i; j > 0 && z->box[j] < z->box[j - 1]; j--) { const uint8_t t = z->box[j]; z->box[j] = z->box[j - 1]; z->box[j - 1] = t; } }
static int gk_zwalk(const GkLevel *l, const GkZ *z, int nb, int from, int *dist, int *back) {      /* onde o jogador chega sem empurrar; devolve a menor celula */
    int q[256], a = 0, b = 0, least = from; for (int i = 0; i < l->w * l->h; i++) dist[i] = l->g[i] == '#' ? -2 : -1;
    for (int i = 0; i < nb; i++) dist[z->box[i]] = -2;
    dist[from] = 0; q[b++] = from;
    while (a < b) { const int i = q[a++]; if (i < least) least = i; for (int d = 0; d < 4; d++) { const int j = i + GK_DX[d] + GK_DY[d] * l->w; if (dist[j] == -1) { dist[j] = dist[i] + 1; back[j] = i; q[b++] = j; } } }
    return least;
}
/* menor numero de empurroes (busca em largura com blocos presos cortados); teclas em out. -1 = passou do limite */
static int gk_solve_puzzle(const GkLevel *l, const GkKind *k, GkRuns *out, GkProof *pf, int limit) {
    GkZ s = {{0}, 0}; int nb = 0, ng = 0, goal[8], ok = 0; const int n = l->w * l->h;
    if (n > 255) { snprintf(pf->why, sizeof pf->why, "a puzzle has at most 255 cells, this one has %d", n); snprintf(pf->next, sizeof pf->next, "use \"size\": [12, 10]"); return 0; }
    for (int i = 0; i < n; i++) if ((i % l->w == 0 || i % l->w == l->w - 1 || i < l->w || i >= n - l->w) && l->g[i] != '#') { snprintf(pf->why, sizeof pf->why, "the puzzle is open at [%d, %d]", i % l->w, i / l->w); snprintf(pf->next, sizeof pf->next, "close the border with #"); return 0; }
    for (int i = 0; i < l->n; i++) { const int r = k[l->t[i].kind].role, j = l->t[i].y * l->w + l->t[i].x; if (r == GR_BLOCK && nb < 8) s.box[nb++] = (uint8_t)j; else if (r == GR_TARGET && ng < 8) goal[ng++] = j; }
    if (!ng || nb < ng) { snprintf(pf->why, sizeof pf->why, "%d blocks for %d targets", nb, ng); snprintf(pf->next, sizeof pf->next, "use as many blocks as targets, from 1 to 8"); return 0; }
    gk_zsort(&s, nb); int *dist = malloc((size_t)n * sizeof(int)), *back = malloc((size_t)n * sizeof(int)); char live[256] = {0};
    /* celulas de onde um bloco sozinho ainda chega a alguma marca: puxando a partir das marcas */
    { int q[256], a = 0, b = 0; for (int i = 0; i < ng; i++) if (!live[goal[i]]) { live[goal[i]] = 1; q[b++] = goal[i]; } while (a < b) { const int i = q[a++]; for (int d = 0; d < 4; d++) { const int st = GK_DX[d] + GK_DY[d] * l->w, j = i - st, m = i - 2 * st; if (m < 0 || m >= n || l->g[j] == '#' || l->g[m] == '#' || live[j]) continue; live[j] = 1; q[b++] = j; } } }
    int hs = 1; while (hs < limit * 3) hs *= 2;
    GkZN *v = malloc((size_t)(limit + 8) * sizeof *v); int *tab = malloc((size_t)hs * sizeof(int)); if (!v || !tab || !dist || !back) abort();
    for (int i = 0; i < hs; i++) tab[i] = -1;
    const int start = l->sy * l->w + l->sx; int m = 0, a = 0, end = -1; s.at = (uint8_t)gk_zwalk(l, &s, nb, start, dist, back); v[m++] = (GkZN){s, -1, 0, -1, start}; tab[gk_zhash(&s) & (uint32_t)(hs - 1)] = 0;
    for (; a < m && end < 0 && m < limit; a++) {
        const GkZN u = v[a]; int full = 1; for (int g = 0; g < ng; g++) { int on = 0; for (int i = 0; i < nb; i++) on |= u.z.box[i] == goal[g]; full &= on; }
        if (full) { end = a; break; }
        gk_zwalk(l, &u.z, nb, u.from, dist, back);
        for (int i = 0; i < nb; i++) for (int d = 0; d < 4; d++) {
            const int st = GK_DX[d] + GK_DY[d] * l->w, b = u.z.box[i], to = b + st; if (dist[b - st] < 0 || l->g[to] == '#' || !live[to]) continue;
            int busy = 0; for (int j = 0; j < nb; j++) busy |= u.z.box[j] == to; if (busy) continue;
            GkZ z = u.z; int d2[256], b2[256]; z.box[i] = (uint8_t)to; gk_zsort(&z, nb); z.at = (uint8_t)gk_zwalk(l, &z, nb, b, d2, b2);
            uint32_t h = gk_zhash(&z) & (uint32_t)(hs - 1); while (tab[h] >= 0 && memcmp(&v[tab[h]].z, &z, sizeof z)) h = (h + 1) & (uint32_t)(hs - 1);
            if (tab[h] >= 0 || m >= limit) continue;
            tab[h] = m; v[m++] = (GkZN){z, a, u.cost + 1, b << 2 | d, b};
        }
    }
    pf->cells = m;
    if (end >= 0) {
        int *ch = malloc((size_t)(v[end].cost + 1) * sizeof(int)), len = 0; if (!ch) abort();
        for (int i = end; v[i].back >= 0; i = v[i].back) ch[len++] = i;
        static const uint8_t KEY[4] = {2, 8, 1, 4}; pf->pushes = len;
        for (int i = len - 1; i >= 0; i--) {
            const GkZN *u = &v[v[ch[i]].back]; const int b = v[ch[i]].push >> 2, d = v[ch[i]].push & 3, to = b - GK_DX[d] - GK_DY[d] * l->w; int st[256], ns = 0;
            gk_zwalk(l, &u->z, nb, u->from, dist, back);
            for (int j = to; j != u->from; j = back[j]) { const int df = j - back[j]; st[ns++] = df == 1 ? 0 : df == l->w ? 1 : df == -1 ? 2 : 3; }
            while (ns) { gk_run(out, KEY[st[--ns]], 1); gk_run(out, 0, 1); }
            gk_run(out, KEY[d], 1); gk_run(out, 0, 1);
        }
        if (out->len) out->len--;      /* o ultimo empurrao ja vence */
        free(ch); ok = 1;
    } else { snprintf(pf->why, sizeof pf->why, m >= limit ? "no solution among the first %d positions" : "it has no solution (all %d positions were tried)", m); snprintf(pf->next, sizeof pf->next, m >= limit ? "use fewer blocks or a smaller size" : "move a block away from the wall"); if (m >= limit) ok = -1; }
    free(v); free(tab); free(dist); free(back); return ok;
}

/* ======== resolver qualquer fase ======== */
static int gk_solve(GkLevel *l, const GkKind *k, const GkCtl *c, const int *size, int grid, GkRuns *out, GkProof *pf) {
    uint64_t must; memset(pf, 0, sizeof *pf);
    if (grid) return gk_solve_puzzle(l, k, out, pf, 600000) == 1;
    if (!gk_bits(l, k, &must)) { snprintf(pf->why, sizeof pf->why, "more than 64 keys, doors and things to collect in one level"); snprintf(pf->next, sizeof pf->next, "lower their \"count\""); return 0; }
    if (!(l->side ? gk_solve_side : gk_solve_top)(l, k, c, size, must, out, pf)) return 0;
    if (!gk_replay(l, k, c, size, must, out)) { snprintf(pf->why, sizeof pf->why, "internal: the recorded way does not repeat"); snprintf(pf->next, sizeof pf->next, "report this game.json"); return 0; }
    for (int i = 0; i < out->len; i++) pf->steps += out->n[i];
    return 1;
}

/* ======== geradores ======== */
static int gk_kind_of(const GkKind *k, int nk, int role) { for (int i = 0; i < nk; i++) if (k[i].role == role) return i; return -1; }
static int gk_open_n(const GkLevel *l, int i) { int n = 0; for (int d = 0; d < 4; d++) n += l->g[i + GK_DX[d] + GK_DY[d] * l->w] != '#'; return n; }
static void gk_carve_maze(GkLevel *l, uint32_t *s) {
    int st[4096], n = 0; const int w = l->w; l->g[w + 1] = '.'; st[n++] = w + 1;
    while (n) {
        const int i = st[n - 1], x = i % w, y = i / w; int opt[4], m = 0;
        for (int d = 0; d < 4; d++) { const int c = x + 2 * GK_DX[d], r = y + 2 * GK_DY[d]; if (c > 0 && r > 0 && c < w - 1 && r < l->h - 1 && l->g[r * w + c] == '#') opt[m++] = d; }
        if (!m) { n--; continue; }
        const int d = opt[gk_int(s, m)]; l->g[(y + GK_DY[d]) * w + x + GK_DX[d]] = '.'; const int j = (y + 2 * GK_DY[d]) * w + x + 2 * GK_DX[d]; l->g[j] = '.'; if (n < 4096) st[n++] = j;
    }
}
static void gk_carve_rooms(GkLevel *l, uint32_t *s) {
    int rc[40][4], n = 0; const int w = l->w, h = l->h, want = w * h / 45 < 3 ? 3 : w * h / 45 > 40 ? 40 : w * h / 45;
    for (int t = 0; t < 400 && n < want; t++) {
        const int rw = 3 + gk_int(s, w > 30 ? 6 : 4), rh = 3 + gk_int(s, h > 20 ? 5 : 3); if (rw > w - 2 || rh > h - 2) continue;
        const int x = 1 + gk_int(s, w - rw - 1), y = 1 + gk_int(s, h - rh - 1); int hit = 0;
        for (int i = 0; i < n; i++) hit |= x <= rc[i][0] + rc[i][2] + 1 && rc[i][0] <= x + rw + 1 && y <= rc[i][1] + rc[i][3] + 1 && rc[i][1] <= y + rh + 1;
        if (hit) continue;
        rc[n][0] = x; rc[n][1] = y; rc[n][2] = rw; rc[n][3] = rh; n++; for (int r = y; r < y + rh; r++) memset(l->g + r * w + x, '.', (size_t)rw);
    }
    char in[40] = {1};      /* arvore minima entre os centros: cada corredor a mais seria um atalho em volta da porta */
    for (int e = 1; e < n; e++) {
        int a = 0, b = -1, best = 1 << 30;
        for (int i = 0; i < n; i++) if (in[i]) for (int j = 0; j < n; j++) if (!in[j]) { const int d = abs(rc[i][0] + rc[i][2] / 2 - rc[j][0] - rc[j][2] / 2) + abs(rc[i][1] + rc[i][3] / 2 - rc[j][1] - rc[j][3] / 2); if (d < best) { best = d; a = i; b = j; } }
        in[b] = 1; int x = rc[a][0] + rc[a][2] / 2, y = rc[a][1] + rc[a][3] / 2; const int X = rc[b][0] + rc[b][2] / 2, Y = rc[b][1] + rc[b][3] / 2, first = gk_int(s, 2);
        for (int leg = 0; leg < 2; leg++) if (leg == first) while (x != X) { x += gk_sign(X - x); l->g[y * w + x] = '.'; } else while (y != Y) { y += gk_sign(Y - y); l->g[y * w + x] = '.'; }
    }
}
static void gk_carve_caves(GkLevel *l, uint32_t *s) {
    const int w = l->w, h = l->h; char *t = malloc((size_t)(w * h)); if (!t) abort();
    for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) l->g[y * w + x] = gk_int(s, 100) < 43 ? '#' : '.';
    for (int k = 0; k < 4; k++) { memcpy(t, l->g, (size_t)(w * h)); for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) { int n = 0; for (int r = -1; r < 2; r++) for (int c = -1; c < 2; c++) n += t[(y + r) * w + x + c] == '#'; l->g[y * w + x] = n >= 5 ? '#' : '.'; } }
    /* fica so a maior regiao */
    int *seen = calloc((size_t)(w * h), sizeof(int)), *q = malloc((size_t)(w * h) * sizeof(int)), id = 0, big = 0, bn = 0; if (!seen || !q) abort();
    for (int i = 0; i < w * h; i++) if (l->g[i] == '.' && !seen[i]) { int a = 0, b = 0; id++; seen[i] = id; q[b++] = i; while (a < b) { const int j = q[a++]; for (int d = 0; d < 4; d++) { const int z = j + GK_DX[d] + GK_DY[d] * w; if (l->g[z] == '.' && !seen[z]) { seen[z] = id; q[b++] = z; } } } if (b > bn) { bn = b; big = id; } }
    for (int i = 0; i < w * h; i++) if (l->g[i] == '.' && seen[i] != big) l->g[i] = '#';
    free(t); free(seen); free(q);
}
static void gk_carve_arena(GkLevel *l, uint32_t *s) {
    const int w = l->w, h = l->h; for (int y = 1; y < h - 1; y++) memset(l->g + y * w + 1, '.', (size_t)(w - 2));
    for (int k = 0; k < w * h / 40; k++) { const int x = 3 + gk_int(s, w > 8 ? w / 2 - 3 : 1), y = 3 + gk_int(s, h > 8 ? h / 2 - 3 : 1); if (x == w / 2 || y == h / 2 || x >= w - 1 || y >= h - 1) continue; l->g[y * w + x] = l->g[y * w + w - 1 - x] = l->g[(h - 1 - y) * w + x] = l->g[(h - 1 - y) * w + w - 1 - x] = '#'; }
}
/* poe o fim longe, as portas em passagens unicas do caminho e cada chave antes da porta dela; 0 = este desenho nao serve */
static int gk_fill_top(GkLevel *l, const GkKind *k, int nk, uint32_t *s, GkProof *pf) {
    const int n = l->w * l->h; int *dist = malloc((size_t)n * sizeof(int)), *back = malloc((size_t)n * sizeof(int)), *d2 = malloc((size_t)n * sizeof(int)), *pool = malloc((size_t)n * sizeof(int)), ok = 0; if (!dist || !back || !d2 || !pool) abort();
    int np = 0; for (int i = 0; i < n; i++) if (l->g[i] == '.') pool[np++] = i;
    if (np < 12) goto end;
    int start = pool[gk_int(s, np)]; const int gk = gk_kind_of(k, nk, GR_GOAL);
    if (gk >= 0) { gk_flood(l, k, 0, start, -1, 1, dist, back); for (int i = 0; i < n; i++) if (dist[i] > dist[start]) start = i; }      /* duas varreduras: as pontas mais afastadas */
    else { start = l->h / 2 * l->w + l->w / 2; if (l->g[start] == '#') start = pool[np / 2]; }
    l->sx = start % l->w; l->sy = start / l->w; gk_flood(l, k, 0, start, -1, 1, dist, back);
    int goal = start; for (int i = 0; i < n; i++) if (dist[i] > dist[goal]) goal = i;
    if (gk >= 0) { if (dist[goal] < 6) goto end; gk_put(l, gk, goal); }
    int doors = 0; for (int i = 0; i < nk; i++) if (k[i].role == GR_DOOR) doors += k[i].count;
    int len = dist[goal], put = 0, region = 0; int *way = d2; (void)region;
    if (doors && gk < 0) { snprintf(pf->why, sizeof pf->why, "doors need a goal to protect"); snprintf(pf->next, sizeof pf->next, "add \"exit\": {\"role\": \"goal\"}"); pf->dead = -1; goto end; }
    if (doors) {
        int *path = malloc((size_t)(len + 1) * sizeof(int)), prev = start; if (!path) abort();
        for (int i = goal, z = len; i >= 0; i = back[i]) path[z--] = i;
        char *owner = calloc((size_t)n, 1); if (!owner) abort();
        for (int i = 0; i < nk; i++) if (k[i].role == GR_DOOR) for (int c = 0; c < k[i].count; c++) {
            /* escolhe uma passagem unica na fatia do caminho que cabe a esta porta */
            const int lo = 2 + (len - 3) * put / doors, hi = 2 + (len - 3) * (put + 1) / doors; int door = -1, opts = 0;
            for (int z = lo + 1; z < hi; z++) {
                const int q = path[z], x = q % l->w, y = q / l->w; if (l->at[q] >= 0 || gk_open_n(l, q) != 2) continue;
                const int across = l->g[y * l->w + x - 1] == '#' && l->g[y * l->w + x + 1] == '#', along = l->g[(y - 1) * l->w + x] == '#' && l->g[(y + 1) * l->w + x] == '#'; if (!across && !along) continue;
                gk_flood(l, k, 0, start, q, 1, way, NULL); if (way[goal] >= 0) continue;
                if (gk_int(s, ++opts) == 0) door = q;
            }
            if (door < 0) { free(path); free(owner); goto end; }
            gk_put(l, i, door); put++;
            /* a chave fica depois da porta anterior e antes desta, longe da porta; se a chave ja existe (duas portas iguais), basta estar antes */
            int have = 0; for (int z = 0; z < l->n; z++) have |= l->t[z].kind == k[i].needs;
            if (!have) {
                gk_flood(l, k, 0, prev, door, 0, way, NULL); int best = -1, m = 0;
                for (int z = 0; z < n; z++) if (way[z] > 2 && l->at[z] < 0 && z != start && way[z] * 2 >= dist[door] - dist[prev] && gk_int(s, ++m) == 0) best = z;
                if (best < 0) for (int z = 0; z < n; z++) if (way[z] > 0 && l->at[z] < 0 && z != start) best = z;
                if (best < 0) { free(path); free(owner); goto end; }
                gk_put(l, k[i].needs, best);
            }
            int after = door; for (int z = 0; z < len; z++) if (path[z] == door) after = path[z + 1];
            prev = after;
        }
        free(path); free(owner);
    }
    gk_flood(l, k, 0, start, -1, 1, dist, back);
    /* o resto, ao acaso: perigo so onde nao fecha caminho; inimigo longe do comeco; quem fala e vende, perto */
    np = 0; for (int i = 0; i < n; i++) if (dist[i] > 1 && l->at[i] < 0) pool[np++] = i;
    for (int i = 0; i < nk; i++) {
        const int r = k[i].role; if (r == GR_GOAL || r == GR_DOOR || r == GR_BLOCK || r == GR_TARGET) continue;
        int c = k[i].count; if (r == GR_KEY) { for (int z = 0; z < l->n; z++) if (l->t[z].kind == i) c = 0; }
        for (int tries = 0; c > 0 && tries < 400 && np > 0; tries++) {
            const int z = gk_int(s, np), q = pool[z]; if (l->at[q] >= 0) continue;
            const int far = dist[q] * 100 / (dist[goal] > 0 ? dist[goal] : 1);
            if (r == GR_ENEMY && dist[q] < 6 && tries < 300) continue;
            if ((r == GR_NPC || r == GR_SHOP) && far > 40 && tries < 300) continue;
            if (r == GR_HAZARD) { if (dist[q] < 3 || gk_open_n(l, q) < 3) continue; gk_flood(l, k, 0, start, q, 1, d2, NULL); int cut = 0; for (int y = 0; y < n; y++) cut += d2[y] < 0 && dist[y] >= 0 && !(l->at[y] >= 0 && k[l->t[l->at[y]].kind].role == GR_HAZARD); if (cut > 1) continue; }
            if (r != GR_ENEMY && r != GR_HAZARD && gk_open_n(l, q) == 2 && tries < 200 && (r == GR_NPC || r == GR_SHOP || r == GR_CHEST)) continue;
            if (!gk_put(l, i, q)) break;
            pool[z] = pool[--np]; c--;
        }
        if (c > 0 && (k[i].must || r == GR_KEY)) goto end;
    }
    ok = 1;
end:
    free(dist); free(back); free(d2); free(pool); return ok;
}

/* fase de lado: trechos de chao, degraus e buracos dentro do que o pulo alcanca, medido com o proprio movimento */
static void gk_envelope(const GkCtl *c, const int *size, int *up, int *gap) {
    GkLevel f; gk_level_init(&f, 60, 40, 1); memset(f.g, '.', 60 * 40); memset(f.g + 30 * 60, '#', 60); f.sx = 5; f.sy = 29; GkPlay p = {0}; p.b = gk_spawn(&f, size); int top = 1 << 30, y0; GkKind k = {0};
    for (int i = 0; i < 40; i++) gk_tick(&p, 2, c, &f, &k, 0);
    y0 = p.b.y; const int x0 = p.b.x; gk_tick(&p, 18, c, &f, &k, 0); while (!p.b.ground) { gk_tick(&p, 18, c, &f, &k, 0); if (p.b.y < top) top = p.b.y; }
    *up = (y0 - top) / GK_CELL; *gap = (p.b.x - x0) / GK_CELL - 1; gk_level_free(&f);
}
static int gk_gen_side(GkLevel *l, const GkKind *k, int nk, const GkCtl *c, const int *size, uint32_t *s, int level) {
    int up, gap; gk_envelope(c, size, &up, &gap); const int w = l->w, h = l->h; if (up > 4) up = 4; if (gap > 6) gap = 6;
    memset(l->g, '.', (size_t)(w * h)); int y = h - 3, x = 0, seg[200][3], ns = 0; const int hardest = 1 + level / 2;
    while (x < w && ns < 200) {
        int len = 4 + gk_int(s, 6); if (x + len > w - 5) len = w - x;
        for (int i = x; i < x + len; i++) for (int r = y; r < h; r++) l->g[r * w + i] = '#';
        seg[ns][0] = x; seg[ns][1] = len; seg[ns++][2] = y; x += len; if (x >= w) break;
        const int kind = gk_int(s, 10); int ny = y;
        if (up > 0) ny = y - up + gk_int(s, 2 * up + 1); if (ny < 4 + up) ny = 4 + up < h - 3 ? 4 + up : h - 3; if (ny > h - 3) ny = h - 3;
        if (kind < 6 && gap > 1) { int g = 2 + gk_int(s, gap - 1 < 1 + hardest ? gap - 1 : 1 + hardest); if (ny < y && g > gap - 1) g = gap - 1 > 1 ? gap - 1 : 1; if (x + g > w - 5) g = 0; x += g; }
        y = ny;
    }
    for (int i = 1; i < ns; i++) if (up > 1 && gk_int(s, 3) == 0 && seg[i][1] >= 5) { const int a = seg[i][0] + 1, r = seg[i][2] - up; if (r > 2) for (int z = a; z < a + 3; z++) l->g[r * w + z] = '-'; }      /* plataformas altas de atravessar */
    l->sx = 1; l->sy = seg[0][2] - 1; const int gk = gk_kind_of(k, nk, GR_GOAL); if (gk < 0) return 0;
    const int gcell = (seg[ns - 1][2] - 1) * w + w - 2; gk_put(l, gk, gcell);
    /* portas: um muro ate em cima, com a porta no chao; a chave antes dela */
    int doors = 0, put = 0; for (int i = 0; i < nk; i++) if (k[i].role == GR_DOOR) doors += k[i].count;
    int from = 1; char used[200] = {0};
    for (int i = 0; i < nk; i++) if (k[i].role == GR_DOOR) for (int q = 0; q < k[i].count; q++) {
        const int at = (put + 1) * ns / (doors + 1); int z = at; while (z < ns && (used[z] || seg[z][1] < 5)) z++; if (z >= ns || z < 1) return 0;
        const int dx = seg[z][0] + 2 + gk_int(s, 1), dy = seg[z][2] - 1; for (int r = 0; r < dy; r++) l->g[r * w + dx] = '#';
        if (l->at[dy * w + dx] >= 0) return 0;
        gk_put(l, i, dy * w + dx); used[z] = 1; put++; int have = 0; for (int t = 0; t < l->n; t++) have |= l->t[t].kind == k[i].needs;
        if (!have) { int best = -1, m = 0; for (int x2 = from; x2 < dx - 1; x2++) for (int r = 2; r < h; r++) { const int j = r * w + x2; if (l->g[j] == '.' && (l->g[j + w] == '#' || l->g[j + w] == '-') && l->at[j] < 0 && j != l->sy * w + l->sx && gk_int(s, m += l->g[j + w] == '-' ? 1 : 1) == 0) best = j; if (r + 1 >= h) break; } if (best < 0) return 0; gk_put(l, k[i].needs, best); }
        from = dx + 1;
    }
    for (int i = 0; i < nk; i++) {
        const int r = k[i].role; int c2 = k[i].count; if (r == GR_GOAL || r == GR_DOOR || r == GR_BLOCK || r == GR_TARGET) continue;
        if (r == GR_KEY) for (int t = 0; t < l->n; t++) if (l->t[t].kind == i) c2 = 0;
        for (int t = 0; c2 > 0 && t < 600; t++) {
            const int x2 = 3 + gk_int(s, w - 6), y2 = 1 + gk_int(s, h - 2), j = y2 * w + x2; if (l->g[j] != '.' || l->at[j] >= 0) continue;
            const char below = l->g[j + w]; const int stands = below == '#' || below == '-';
            if (r == GR_COLLECT && !k[i].must && !stands) { int near = 0; for (int q = 1; q <= up; q++) near |= y2 + q < h && l->g[j + q * w] != '.'; if (!near) continue; } else if (!stands) continue;
            if (r == GR_ENEMY && (x2 < 8 || l->g[j + w - 1] == '.' || l->g[j + w + 1] == '.') && t < 500) continue;
            if (r == GR_HAZARD && (below != '#' || x2 < 5 || l->g[j + 1] != '.' || l->g[j - 1] != '.' || l->g[j + w - 1] != '#' || l->g[j + w + 1] != '#' || (l->at[j - 1] >= 0) || l->at[j + 1] >= 0)) continue;
            gk_put(l, i, j); c2--;
        }
        if (c2 > 0 && (k[i].must || r == GR_KEY)) return 0;
    }
    return 1;
}
static int gk_gen_puzzle(GkLevel *l, const GkKind *k, int nk, uint32_t *s) {
    const int w = l->w, h = l->h, n = w * h, bk = gk_kind_of(k, nk, GR_BLOCK), tk = gk_kind_of(k, nk, GR_TARGET); if (bk < 0 || tk < 0) return 0;
    for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) l->g[y * w + x] = '.';
    for (int q = 0; q < n / 9; q++) { const int x = 1 + gk_int(s, w - 2), y = 1 + gk_int(s, h - 2); l->g[y * w + x] = '#'; }
    int nb = k[bk].count < 1 ? 1 : k[bk].count > 6 ? 6 : k[bk].count, box[8], goal[8], m = 0;
    for (int t = 0; t < 500 && m < nb; t++) { const int j = (1 + gk_int(s, h - 2)) * w + 1 + gk_int(s, w - 2); int bad = l->g[j] != '.'; for (int i = 0; i < m; i++) bad |= box[i] == j; if (!bad) { box[m] = goal[m] = j; m++; } }
    if (m < nb) return 0;
    int at = -1; for (int t = 0; t < 200 && at < 0; t++) { const int j = (1 + gk_int(s, h - 2)) * w + 1 + gk_int(s, w - 2); int bad = l->g[j] != '.'; for (int i = 0; i < nb; i++) bad |= box[i] == j; if (!bad) at = j; }
    if (at < 0) return 0;
    /* do fim para o comeco: o jogador puxa os blocos para longe das marcas */
    GkZ z = {{0}, 0}; int dist[256], back[256];
    for (int step = 0; step < 60 * nb; step++) {
        for (int i = 0; i < nb; i++) z.box[i] = (uint8_t)box[i];
        gk_zwalk(l, &z, nb, at, dist, back); int best = -1, bs = -1, bd = 0;
        for (int i = 0; i < nb; i++) for (int d = 0; d < 4; d++) { const int st = GK_DX[d] + GK_DY[d] * w, a = box[i] + st, b = a + st; if (dist[a] < 0 || dist[b] < 0) continue; int near = 1 << 20; for (int g = 0; g < nb; g++) { const int q = abs(a % w - goal[g] % w) + abs(a / w - goal[g] / w); if (q < near) near = q; } const int sc = near * 4 + gk_int(s, 14); if (sc > bs) { bs = sc; best = i; bd = st; } }
        if (best < 0) break;
        box[best] += bd; at = box[best] + bd;
    }
    int moved = 0; for (int i = 0; i < nb; i++) { int on = 0; for (int g = 0; g < nb; g++) on |= box[i] == goal[g]; moved += !on; }
    if (moved < nb) return 0;
    l->sx = at % w; l->sy = at / w; for (int i = 0; i < nb; i++) { gk_put(l, tk, goal[i]); } for (int i = 0; i < nb; i++) gk_put(l, bk, box[i]);
    return 1;
}

/* mapa desenhado pelo modelo: "#" parede, "-" plataforma, "." vazio, "P" comeco, e o symbol de cada coisa */
static int gk_from_map(GkCtx *x, GkLevel *l, const GkJ *rows, const GkKind *k, int nk, int side, const char *path) {
    const int h = gkj_len(rows), w = h && rows->kid->t == 's' ? (int)strlen(rows->kid->s) : 0; int found = 0;
    if (w < 3 || h < 3 || w > 400 || h > 200) return gk_fail(x, "write rows of the same length: [\"#####\", \"#P.S#\", \"#####\"]", "%s: a map has 3 to 400 columns and 3 to 200 rows", path);
    gk_level_init(l, w, h, side); int y = 0;
    for (const GkJ *r = rows->kid; r; r = r->next, y++) {
        if (r->t != 's' || (int)strlen(r->s) != w) return gk_fail(x, "make every row as long as the first", "%s: row %d has %d characters, the first has %d", path, y, r->t == 's' ? (int)strlen(r->s) : 0, w);
        for (int c = 0; c < w; c++) {
            const char q = r->s[c]; const int i = y * w + c; l->g[i] = q == '#' || q == '-' ? q : '.';
            if (q == 'P') { l->sx = c; l->sy = y; found++; }
            else if (!strchr("#-. ", q)) { int m = -1, dup = 0; for (int z = 0; z < nk; z++) if (k[z].symbol == q) { if (m >= 0) dup = 1; else m = z; } if (m < 0) return gk_fail(x, "give the thing a \"symbol\" with this letter, or use . for empty", "%s: row %d, column %d: \"%c\" is not the symbol of any thing", path, y, c, q); if (dup) return gk_fail(x, "give one of them another \"symbol\"", "%s: \"%c\" is the symbol of two things", path, q); if (!gk_put(l, m, i)) return gk_fail(x, "use fewer things", "%s: more than 600 things", path); }
        }
    }
    if (found != 1) return gk_fail(x, "put exactly one P on the map", "%s: there are %d starts (P)", path, found);
    return 1;
}

/* gera a fase `level` (0, 1, ...); 1 = pronta e provada */
static int gk_level(GkCtx *x, const GkJ *in, const GkJ *def, int level, uint32_t seed, GkLevel *l, GkKind *k, int *nkp, GkRuns *out, GkProof *pf, int *tries) {
    const int nk = gk_kinds(x, in, def, k, 80); if (nk < 0) return 0;
    *nkp = nk; const char *kind = gk_str(def, "kind", ""), *view = gk_str(def, "view", ""); const int side = !strcmp(view, "side"), grid = !strcmp(view, "grid"); const GkCtl c = gk_ctl(gkj_get(def, "control"));
    const GkJ *sz = gkj_get(def, "size"); const int size[2] = {(int)sz->kid->d, (int)sz->last->d}; char name[40], P[60]; snprintf(name, sizeof name, "%d", level + 1); snprintf(P, sizeof P, "maps.%s", name); *tries = 0;
    const GkJ *map = gkj_get(gkj_get(in, "maps"), name); memset(l, 0, sizeof *l);
    const int has_goal = gk_kind_of(k, nk, GR_GOAL) >= 0;
    if (map) {
        if (!gk_from_map(x, l, map, k, nk, side, P)) return 0;
        if (!grid && !has_goal) return 1;
        if (!gk_solve(l, k, &c, size, grid, out, pf)) return gk_fail(x, pf->next, "%s: %s", P, pf->why);
        return 1;
    }
    const GkJ *s = gkj_get(in, "size"); int w = side ? 80 : grid ? 9 : !strcmp(kind, "rooms") || !strcmp(kind, "caves") ? 33 : 21, h = side ? 15 : grid ? 8 : !strcmp(kind, "rooms") || !strcmp(kind, "caves") ? 21 : 15;
    if (s) { if (gkj_len(s) != 2 || s->kid->t != 'n' || s->last->t != 'n' || s->kid->d < 7 || s->last->d < 7 || s->kid->d > 200 || s->last->d > 100) return gk_fail(x, "use \"size\": [33, 21]", "size: expected [columns, rows], from [7, 7] to [200, 100]"); w = (int)s->kid->d; h = (int)s->last->d; }
    if (grid && w * h > 255) return gk_fail(x, "use \"size\": [12, 10]", "size: a puzzle has at most 255 cells");
    if (side && (w < 24 || h < 10)) return gk_fail(x, "use \"size\": [80, 15]", "size: a platformer needs at least [24, 10]");
    if (side && !has_goal) return gk_fail(x, "add \"exit\": {\"role\": \"goal\"}", "things: a platformer needs a goal");
    if (grid && (gk_kind_of(k, nk, GR_BLOCK) < 0 || gk_kind_of(k, nk, GR_TARGET) < 0)) return gk_fail(x, "add \"crate\": {\"role\": \"block\", \"count\": 3}, \"mark\": {\"role\": \"target\", \"count\": 3}", "things: a puzzle needs a block and a target");
    if (!strcmp(kind, "maze")) { w |= 1; h |= 1; }
    const char *why = "the layout has no room for everything"; GkRuns best = {0};
    for (int t = 0; t < (side ? 120 : grid ? 200 : 300); t++) {
        uint32_t rng = seed * 2654435761u + (uint32_t)level * 40503u + (uint32_t)t * 7919u; *tries = t + 1; gk_level_free(l); gk_level_init(l, w, h, side); out->len = 0; int ok;
        if (side) ok = gk_gen_side(l, k, nk, &c, size, &rng, level);
        else if (grid) ok = gk_gen_puzzle(l, k, nk, &rng);
        else { if (!strcmp(kind, "maze")) gk_carve_maze(l, &rng); else if (!strcmp(kind, "caves")) gk_carve_caves(l, &rng); else if (!strcmp(kind, "arena")) gk_carve_arena(l, &rng); else gk_carve_rooms(l, &rng); memset(pf, 0, sizeof *pf); ok = gk_fill_top(l, k, nk, &rng, pf); if (pf->dead < 0) return gk_fail(x, pf->next, "things: %s", pf->why); }
        if (!ok) continue;
        if (!grid && !has_goal) { memset(pf, 0, sizeof *pf); return 1; }
        if (!gk_solve(l, k, &c, size, grid, out, pf)) { why = "the generated levels could not be finished"; continue; }
        if (pf->dead) { why = "the generated levels had places without a way back"; continue; }
        if (grid && pf->pushes < 4 + 2 * level && t < 150) { why = "the puzzles were too easy"; continue; }
        gk_runs_free(&best); return 1;
    }
    return gk_fail(x, side ? "use a longer \"size\" such as [100, 16], or fewer things" : !strcmp(kind, "caves") || !strcmp(kind, "arena") ? "use \"kind\": \"rooms\", which has narrow places for doors, or remove the doors" : "use a larger \"size\", or a lower \"count\"", "level %d: no good layout in %d tries: %s", level + 1, *tries, why);
}
static GkJ *gk_level_json(GkA *a, const GkLevel *l, const GkKind *k, const GkRuns *r, const char *kind, uint32_t seed) {
    GkJ *o = gkj_new(a, 'o'), *rows, *th, *pr; gkj_sets(a, o, "kind", kind); gkj_seti(a, o, "seed", seed); gkj_seti(a, o, "w", l->w); gkj_seti(a, o, "h", l->h); rows = gkj_sub(a, o, "rows", 'a');
    for (int y = 0; y < l->h; y++) { GkJ *s = gkj_new(a, 's'); s->s = gk_dup(a, l->g + y * l->w, (size_t)l->w); gkj_put(rows, NULL, s, a); }
    th = gkj_sub(a, o, "things", 'a'); for (int i = 0; i < l->n; i++) { GkJ *t = gkj_new(a, 'o'); gkj_sets(a, t, "id", k[l->t[i].kind].id); gkj_seti(a, t, "x", l->t[i].x); gkj_seti(a, t, "y", l->t[i].y); gkj_put(th, NULL, t, a); }
    pr = gkj_sub(a, o, "start", 'a'); gkj_put(pr, NULL, gkj_num(a, l->sx), a); gkj_put(pr, NULL, gkj_num(a, l->sy), a);
    pr = gkj_sub(a, o, "proof", 'a'); for (int i = 0; i < r->len; i++) { GkJ *q = gkj_new(a, 'a'); gkj_put(q, NULL, gkj_num(a, r->m[i]), a); gkj_put(q, NULL, gkj_num(a, r->n[i]), a); gkj_put(pr, NULL, q, a); }
    return o;
}
