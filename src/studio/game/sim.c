/* ---------- studio/game/sim.c: as regras de movimento e de dano em C, iguais as de data/studio/game/js (core, control, combat) ----------
 * So inteiros: o gerador de fases e o balanceamento usam a MESMA conta que o jogo exportado. Os testes comparam as versoes passo a passo. */
#define GK_CELL 8192
static uint32_t gk_rand(uint32_t *s) {
    *s += 0x6d2b79f5u; uint32_t t = (*s ^ *s >> 15) * (1u | *s);
    t ^= t + (t ^ t >> 7) * (61u | t);
    return t ^ t >> 14;
}
static int gk_int(uint32_t *s, int n) { return (int)((uint64_t)gk_rand(s) * (uint64_t)n >> 32); }
static int gk_sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }
static int gk_cell(int v) { return v >= 0 ? v / GK_CELL : -((-v + GK_CELL - 1) / GK_CELL); }
static int gk_near(int v, int to, int by) { return v < to ? (v + by < to ? v + by : to) : (v - by > to ? v - by : to); }

typedef struct { int speed, accel, friction, turn, gravity, fall, jump, cut, coyote, buffer, airJumps, wallJump, dash, dashFor, dashWait; } GkCtl;
typedef struct { int x, y, w, h, vx, vy, ground, coyote, buffer, air, wall, rise, held; } GkBody;      /* a arrancada nao entra na prova: so ajuda o jogador */
typedef struct { int power, vary, crit, critBy; } GkHit;
static int gk_damage(uint32_t *s, int atk, int def, const GkHit *h, int resist) {
    long d = (long)atk * h->power / (100 + def); int crit = 0;
    if (h->vary > 0) d = d * (100 - h->vary + gk_int(s, 2 * h->vary + 1)) / 100;
    if (h->crit > 0 && gk_int(s, 100) < h->crit) { crit = 1; d = d * h->critBy / 100; }
    (void)crit; if (resist >= 100) return 0;
    d = d * (100 - resist) / 100; return d < 1 ? 1 : (int)d;
}

enum { GR_COLLECT, GR_KEY, GR_DOOR, GR_ENEMY, GR_HAZARD, GR_HEAL, GR_BOOST, GR_GOAL, GR_NPC, GR_SHOP, GR_CHEST, GR_CHECK, GR_SPAWN, GR_BLOCK, GR_TARGET, GR_N };
static const char *const GK_ROLE[GR_N] = {"collect", "key", "door", "enemy", "hazard", "heal", "boost", "goal", "npc", "shop", "chest", "checkpoint", "spawn", "block", "target"};
typedef struct { int kind, x, y, bit; } GkT;      /* kind = indice em GkKinds; bit = posicao em GkPlay.have, -1 = nao conta para terminar */
typedef struct { const char *id; int role, needs, count, must; char symbol; } GkKind;      /* needs = kind da chave; must = precisa pegar todos */
typedef struct { int w, h, side, n, sx, sy; char *g; int16_t *at; GkT t[600]; } GkLevel;    /* g: '#', '-' ou '.'; at: coisa que ocupa a celula (porta, perigo...) ou -1 */
typedef struct { GkBody b; uint64_t have; int hurt, won, fell; } GkPlay;

static char gk_tile(const GkLevel *l, const GkKind *k, uint64_t have, int c, int r) {
    if (c < 0 || c >= l->w) return '#';
    if (r < 0 || r >= l->h) return l->side ? '.' : '#';
    const int i = r * l->w + c, t = l->at[i];
    if (t >= 0 && k[l->t[t].kind].role == GR_DOOR) return have >> l->t[t].bit & 1 ? '.' : '#';
    return l->g[i];
}
static int gk_hits(const GkLevel *l, const GkKind *k, uint64_t have, int x, int y, int w, int h) {
    for (int r = gk_cell(y); r <= gk_cell(y + h - 1); r++) for (int c = gk_cell(x); c <= gk_cell(x + w - 1); c++) if (gk_tile(l, k, have, c, r) == '#') return 1;
    return 0;
}
static void gk_move(GkBody *b, const GkLevel *l, const GkKind *k, uint64_t have, int drop) {
    const int max = GK_CELL - 1; int n;
    b->vx = b->vx > max ? max : b->vx < -max ? -max : b->vx; b->vy = b->vy > max ? max : b->vy < -max ? -max : b->vy;
    b->wall = b->ground = 0;
    if (b->vx) {
        n = b->x + b->vx;
        if (gk_hits(l, k, have, n, b->y, b->w, b->h)) { b->wall = gk_sign(b->vx); b->x = b->vx > 0 ? gk_cell(n + b->w - 1) * GK_CELL - b->w : (gk_cell(n) + 1) * GK_CELL; b->vx = 0; }
        else b->x = n;
    }
    if (b->vy) {
        n = b->y + b->vy;
        if (gk_hits(l, k, have, b->x, n, b->w, b->h)) {
            if (b->vy > 0) { b->y = gk_cell(n + b->h - 1) * GK_CELL - b->h; b->ground = 1; } else b->y = (gk_cell(n) + 1) * GK_CELL;
            b->vy = 0;
        } else {
            int top = -1;
            if (l->side && b->vy > 0 && !drop) {
                const int r = gk_cell(n + b->h - 1);
                if (b->y + b->h <= r * GK_CELL) for (int c = gk_cell(b->x); c <= gk_cell(b->x + b->w - 1); c++) if (gk_tile(l, k, have, c, r) == '-') { top = r * GK_CELL; break; }
            }
            if (top >= 0) { b->y = top - b->h; b->ground = 1; b->vy = 0; } else b->y = n;
        }
    }
}
static void gk_side(GkBody *b, int m, const GkCtl *c, const GkLevel *l, const GkKind *k, uint64_t have) {
    const int dir = (m >> 1 & 1) - (m & 1), jump = m >> 4 & 1, press = jump && !b->held;
    b->held = jump;
    b->vx = gk_near(b->vx, dir * c->speed, !b->ground ? c->turn : dir ? c->accel : c->friction);
    b->vy = b->vy + c->gravity < c->fall ? b->vy + c->gravity : c->fall;
    if (b->ground) { b->coyote = c->coyote; b->air = c->airJumps; } else if (b->coyote > 0) b->coyote--;
    if (press) b->buffer = c->buffer; else if (b->buffer > 0) b->buffer--;
    if (b->buffer > 0) {
        int go = 0;
        if (b->coyote > 0) go = 1;
        else if (c->wallJump && b->wall) { go = 1; b->vx = -b->wall * c->speed; }
        else if (press && b->air > 0) { go = 1; b->air--; }
        if (go) { b->vy = -c->jump; b->buffer = b->coyote = 0; b->rise = 1; }
    }
    if (b->vy >= 0) b->rise = 0; else if (!jump && b->rise) { b->vy = b->vy * c->cut / 100; b->rise = 0; }
    gk_move(b, l, k, have, m & 8);
}
static void gk_top(GkBody *b, int m, const GkCtl *c, const GkLevel *l, const GkKind *k, uint64_t have) {
    const int dx = (m >> 1 & 1) - (m & 1), dy = (m >> 3 & 1) - (m >> 2 & 1), q = dx && dy ? 181 : 256;
    b->vx = gk_near(b->vx, dx * q * c->speed / 256, dx ? c->accel : c->friction);
    b->vy = gk_near(b->vy, dy * q * c->speed / 256, dy ? c->accel : c->friction);
    gk_move(b, l, k, have, 0);
}
static int gk_over(const GkBody *b, int x, int y, int w, int h) { return b->x < x + w && x < b->x + b->w && b->y < y + h && y < b->y + b->h; }
/* um passo do jogo sem inimigos: anda, abre portas, pega o que conta, machuca, chega */
static void gk_tick(GkPlay *p, int m, const GkCtl *c, const GkLevel *l, const GkKind *k, uint64_t all) {
    if (l->side) gk_side(&p->b, m, c, l, k, p->have); else gk_top(&p->b, m, c, l, k, p->have);
    if (l->side && p->b.y > l->h * GK_CELL) { p->fell = 1; return; }
    int goal = 0;
    /* na ordem das coisas da fase, como no jogo: a chave pega neste passo ja abre a porta que vem depois na lista */
    for (int i = 0; i < l->n; i++) {
        const GkT *t = &l->t[i]; const int role = k[t->kind].role, X = t->x * GK_CELL, Y = t->y * GK_CELL;
        if (abs(p->b.x - X) > 2 * GK_CELL || abs(p->b.y - Y) > 2 * GK_CELL) continue;
        if (role == GR_DOOR) {
            if (p->have >> t->bit & 1) continue;
            uint64_t key = 0; for (int j = 0; j < l->n; j++) if (l->t[j].kind == k[t->kind].needs) key |= 1ull << l->t[j].bit;
            if ((p->have & key) && gk_over(&p->b, X - 512, Y - 512, GK_CELL + 1024, GK_CELL + 1024)) p->have |= 1ull << t->bit;
        } else if (gk_over(&p->b, X + 1638, Y + 1638, 4916, 4916)) {
            if (role == GR_HAZARD) p->hurt = 1;
            else if (role == GR_GOAL) goal = 1;
            else if (t->bit >= 0) p->have |= 1ull << t->bit;
        }
    }
    if (goal && (p->have & all) == all) p->won = 1;
}
static GkBody gk_spawn(const GkLevel *l, const int *size) {
    GkBody b = {0}; b.w = size[0]; b.h = size[1]; b.x = l->sx * GK_CELL + 4096 - b.w / 2;
    b.y = l->side ? (l->sy + 1) * GK_CELL - b.h : l->sy * GK_CELL + 4096 - b.h / 2;
    return b;
}
