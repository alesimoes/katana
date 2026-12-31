/* ---------- studio/motion/keys.c: movimentos como dados (data/motion/moves.json) e a curva de cada controle ----------
 * Um movimento e uma pose de partida e chaves no tempo; cada chave muda so o que precisa. Entre as chaves a curva nao passa do valor escrito (PCHIP), e
 * uma chave "hit" chega com velocidade, como um golpe que bate. Um golpe novo, ou um estilo novo, e so mais uma linha: a do dono fica em
 * ~/.katana/motion/moves.json ou no pedido ("moves"), e a mesma conta serve. */
#define MV_MAXK 40
#define MV_MAXM 460
#define MV_MAXP 160
typedef struct { double t, v; int hit; } MvK;
typedef struct { char name[32]; double c[MV_NC]; } MvStance;
typedef struct {      /* o que o jogo precisa saber de um golpe */
    double t0, t1, damage, push, stun, cancel, cost; char part[12], level[8], effect[16], next[8][24]; int nnext, heavy; } MvHit;
typedef struct {
    char name[24], words[260], group[16], style[40], base[24], end[24], from[32], hold[24], mirror[24], say[140]; char set[12]; double dur, side, fly[2], event, spin, speed, lib0, lib1; int rest, firm /* a mao segura ou toca uma coisa: sem embalo (mv_trail) */, loop, code, upper, nk[MV_NC], own, hasgait, keep; MvK *k[MV_NC]; MvHit h; int hit;
    struct { double T, v, dir, duty, lift, crouch, arms, bounce, lean, sway, width, even; } g; double nock[4]; int nnock; } MvMove;
typedef struct { MvStance P[MV_MAXP]; MvMove M[MV_MAXM]; int np, nm; } MvBook;

static int mv_chan(const char *key, int *at, int *n, int *add) {      /* "+hip.y", "footL", "chest.yaw" -> primeiro numero e quantos */
    *add = *key == '+'; if (*add) key++; char b[24]; snprintf(b, sizeof b, "%s", key); char *dot = strchr(b, '.'); int c = -1; if (dot) { *dot++ = 0; static const char *const S[] = {"x", "y", "z", "yaw", "pitch", "roll", "el", "ext"}; static const int V[] = {0, 1, 2, 0, 1, 2, 1, 2}; for (int i = 0; i < 8; i++) if (!strcmp(dot, S[i])) c = V[i]; if (c < 0) return 0; }
    size_t l = strlen(b); for (int i = 0; i < MV_NCH; i++) { const MvChan *h = &MV_CH[i]; int s = 0; const size_t w = strlen(h->name); if (strncmp(b, h->name, w)) continue; if (h->side) { if (l != w + 1 || (b[w] != 'L' && b[w] != 'R')) continue; s = b[w] == 'R'; } else if (l != w) continue; if (c >= h->n) { if (h->n == 2 && c == 2) c = 1; else return 0; } *at = h->at + s * h->n + (c > 0 ? c : 0); *n = c >= 0 ? 1 : h->n; return 1; } return 0;
}
static MvStance *mv_stance(MvBook *b, const char *n) { for (int i = b->np - 1; i >= 0; i--) if (!strcmp(b->P[i].name, n)) return &b->P[i]; return NULL; }
static MvMove *mv_move(MvBook *b, const char *n) { for (int i = b->nm - 1; i >= 0; i--) if (!strcmp(b->M[i].name, n)) return &b->M[i]; return NULL; }
static void mv_put(MvMove *m, int c, double t, double v, int hit) {
    if (!m->k[c]) m->k[c] = xalloc(MV_MAXK, sizeof(MvK)); MvK *k = m->k[c]; int n = m->nk[c]; for (int i = 0; i < n; i++) if (fabs(k[i].t - t) < 1e-6) { k[i].v = v; k[i].hit = hit; return; } if (n == MV_MAXK) return; int i = n++; while (i && k[i - 1].t > t) { k[i] = k[i - 1]; i--; } k[i] = (MvK){t, v, hit}; m->nk[c] = n;
}
static int mv_fields(const SiJ *j, int o, const double *base, double *c, MvMove *m, double t, int hit, const char *who) {      /* escreve em c, ou como chave de m */
    for (int q = j->v[o].kid; q >= 0; q = j->v[q].next) {
        int at, n, add; if (!strcmp(j->v[q].k, "from") || !strcmp(j->v[q].k, "mirror")) continue; if (!mv_chan(j->v[q].k, &at, &n, &add)) return si_fail("the names are in docs/studio/motion.md, section Controls", "%s: there is no control named \"%s\"", who, j->v[q].k); double v[3] = {0}; int z = 0;
        if (j->v[q].t == 'n') v[z++] = j->v[q].n; else if (j->v[q].t == 'a') for (int e = j->v[q].kid; e >= 0 && z < 3; e = j->v[e].next) v[z++] = j->v[e].n; if (z != n) return si_fail("one number for each part of the control", "%s: \"%s\" takes %d number(s)", who, j->v[q].k, n);
        for (int i = 0; i < n; i++) { const double x = v[i] + (add ? base[at + i] : 0); if (m) mv_put(m, at + i, t, x, hit); else c[at + i] = x; }
    }
    /* a chave que escreve reach obedece ao mundo ali, a que escreve hand obedece ao ombro: sem isso a mao ficava no meio do caminho entre os dois, e o braco que devia esticar dobrava */
    if (m) for (int i = 0; i < 2; i++) { int r = 0, h = 0, f = 0; for (int q = j->v[o].kid; q >= 0; q = j->v[q].next) { const char *k = j->v[q].k; k += *k == '+'; char a[8]; snprintf(a, sizeof a, "reach%c", "LR"[i]); r |= !strncmp(k, a, 6); snprintf(a, sizeof a, "hand%c", "LR"[i]); h |= !strncmp(k, a, 5); snprintf(a, sizeof a, "free%c", "LR"[i]); f |= !strcmp(k, a); } if (!f && r != h) mv_put(m, MV_FREE + i, t, r, 0); }
    return 1;
}
static void mv_cp(char *o, size_t cap, const SiJ *j, int m, const char *k, const char *d) { snprintf(o, cap, "%s", si_jtxt(j, m, k, d)); }
static void mv_flip(const double *a, double *b) { memcpy(b, a, MV_NC * sizeof *b); for (int i = 0; i < MV_NCH; i++) { const MvChan *h = &MV_CH[i]; for (int s = 0; s <= h->side; s++) for (int k = 0; k < h->n; k++) b[h->at + s * h->n + k] = h->mir[k] * a[h->at + (h->side ? !s : 0) * h->n + k]; } }
static void mv_mirror(MvMove *o, const MvMove *a) {
    for (int i = 0; i < MV_NCH; i++) { const MvChan *h = &MV_CH[i]; for (int s = 0; s <= h->side; s++) for (int k = 0; k < h->n; k++) { const int d = h->at + s * h->n + k, f = h->at + (h->side ? !s : 0) * h->n + k; o->nk[d] = a->nk[f]; if (a->nk[f]) { if (!o->k[d]) o->k[d] = xalloc(MV_MAXK, sizeof(MvK)); for (int e = 0; e < a->nk[f]; e++) { o->k[d][e] = a->k[f][e]; o->k[d][e].v *= h->mir[k]; } } } }
}
static void mv_side(char *p) { const size_t l = strlen(p); if (l > 1 && (p[l - 1] == 'L' || p[l - 1] == 'R')) p[l - 1] = p[l - 1] == 'L' ? 'R' : 'L'; }
/* o valor da pose no fim: soma o que a pessoa andou, e a volta que o corpo deu (360 graus e o mesmo lugar) */
static int mv_goes(int c) { return c == MV_HIP ? 1 : c == MV_HIP + 2 ? 2 : c == MV_FOOT || c == MV_FOOT + 3 ? 1 : c == MV_FOOT + 2 || c == MV_FOOT + 5 ? 2 : c == MV_GROUND || c == MV_GROUND + 2 ? 1 : c == MV_GROUND + 1 || c == MV_GROUND + 3 ? 2 : c == MV_HIP + 1 || c == MV_FOOT + 1 || c == MV_FOOT + 4 ? 3 : 0; }
static double mv_endv(const MvMove *m, int c, double v) {
    if (c >= MV_GO) return m->nk[c] ? m->k[c][m->nk[c] - 1].v : v; const int g = mv_goes(c); if (g && m->nk[MV_GO + g - 1]) v += m->k[MV_GO + g - 1][m->nk[MV_GO + g - 1] - 1].v;
    if (((c >= MV_PELVIS && c < MV_CHEST) || c == MV_HEAD || c == MV_TURN || c == MV_TURN + 3 || c == MV_KICK + 1 || c == MV_KICK + 4) && m->nk[c]) v += 360 * floor((m->k[c][m->nk[c] - 1].v - v) / 360 + 0.5); return v;
}
static int mv_read(MvBook *b, const MvRig *r, const char *txt, size_t len, int own) {      /* soma um arquivo ao livro; nome repetido vale o ultimo */
    SiJ j; int ok = si_jopen(&j, txt, len); if (!ok) { const int line = 1 + (int)({ int n = 0; for (const char *p = j.txt; p < j.p; p++) n += *p == '\n'; n; }); si_jclose(&j); return si_fail("the format is in docs/studio/motion.md", "the moves are not valid JSON (near line %d)", line); }
    double st[MV_NC]; mv_stand(r, st); if (!b->np) { snprintf(b->P[0].name, sizeof b->P[0].name, "stand"); memcpy(b->P[0].c, st, sizeof st); b->np = 1; } const int po = si_jget(&j, 0, "poses"), mo = si_jget(&j, 0, "moves");
    if (po >= 0) for (int q = j.v[po].kid; ok && q >= 0; q = j.v[q].next) { if (b->np == MV_MAXP) break; MvStance p, *f; memset(&p, 0, sizeof p); snprintf(p.name, sizeof p.name, "%s", j.v[q].k); const char *fr = si_jtxt(&j, q, "from", ""); f = *fr ? mv_stance(b, fr) : NULL; if (*fr && !f) { ok = si_fail("a pose comes after the one it starts from", "pose %s: there is no pose \"%s\"", p.name, fr); break; } memcpy(p.c, f ? f->c : st, sizeof p.c); double base[MV_NC]; memcpy(base, p.c, sizeof base); if (si_jnum(&j, q, "mirror", 0) > 0) mv_flip(base, p.c); ok = mv_fields(&j, q, base, p.c, NULL, 0, 0, p.name); if (ok) b->P[b->np++] = p; }
    if (mo >= 0) for (int q = j.v[mo].kid; ok && q >= 0; q = j.v[q].next) {
        MvMove *m = mv_move(b, si_jtxt(&j, q, "name", "")); if (!m) { if (b->nm == MV_MAXM) { ok = si_fail("remove some moves", "more than %d moves", MV_MAXM); break; } m = &b->M[b->nm++]; } else for (int c = 0; c < MV_NC; c++) free(m->k[c]); memset(m, 0, sizeof *m); m->own = own;
        mv_cp(m->name, sizeof m->name, &j, q, "name", ""); if (!m->name[0]) { ok = si_fail("give \"name\"", "a move has no name"); break; } mv_cp(m->words, sizeof m->words, &j, q, "words", ""); mv_cp(m->say, sizeof m->say, &j, q, "say", ""); mv_cp(m->group, sizeof m->group, &j, q, "group", "move"); mv_cp(m->style, sizeof m->style, &j, q, "style", ""); mv_cp(m->base, sizeof m->base, &j, q, "base", "stand"); mv_cp(m->from, sizeof m->from, &j, q, "library", ""); mv_cp(m->hold, sizeof m->hold, &j, q, "weapon", ""); mv_cp(m->mirror, sizeof m->mirror, &j, q, "mirror", "");
        const int mr = m->mirror[0]; if (mr) { const MvMove *s = mv_move(b, m->mirror); if (!s || s == m) { ok = si_fail("the mirrored move comes first in the file", "%s: there is no move \"%s\" to mirror", m->name, m->mirror); break; } MvMove k = *s; snprintf(k.name, sizeof k.name, "%s", m->name); snprintf(k.words, sizeof k.words, "%s", m->words); snprintf(k.say, sizeof k.say, "%s", m->say); snprintf(k.mirror, sizeof k.mirror, "%s", m->mirror); memset(k.k, 0, sizeof k.k); memset(k.nk, 0, sizeof k.nk); mv_mirror(&k, s); mv_side(k.h.part); mv_cp(k.base, sizeof k.base, &j, q, "base", s->base); snprintf(k.end, sizeof k.end, "%s", s->end); k.from[0] = 0; k.own = own; *m = k; }
        { char e0[24]; snprintf(e0, sizeof e0, "%s", mr ? m->end : m->base); mv_cp(m->end, sizeof m->end, &j, q, "end", e0); } m->loop = si_jnum(&j, q, "loop", m->loop) > 0; m->rest = si_jnum(&j, q, "rest", m->rest) > 0; m->firm = si_jnum(&j, q, "firm", m->firm) > 0; { char t_[12]; snprintf(t_, sizeof t_, "%s", m->set); mv_cp(m->set, sizeof m->set, &j, q, "set", t_); } m->upper = si_jnum(&j, q, "upper", m->upper) > 0; m->dur = si_jnum(&j, q, "time", mr ? m->dur : 0); m->speed = si_jnum(&j, q, "speed", 0); m->keep = si_jnum(&j, q, "keep", m->keep || m->rest) > 0; m->side = si_jnum(&j, q, "side", 0); float f2[4]; if (si_jarr(&j, q, "fly", f2, 2)) { m->fly[0] = f2[0]; m->fly[1] = f2[1]; } if (si_jarr(&j, q, "cut", f2, 2)) { m->lib0 = f2[0]; m->lib1 = f2[1]; } m->spin = si_jnum(&j, q, "spin", m->spin); m->event = si_jnum(&j, q, "event", m->event);
        const int g = si_jget(&j, q, "gait"), ks = si_jget(&j, q, "keys"), hi = si_jget(&j, q, "hit"); const MvStance *p = mv_stance(b, m->base), *e = mv_stance(b, m->end); if (!p || !e) { ok = si_fail("write the pose under \"poses\"", "%s: there is no pose \"%s\"", m->name, p ? m->end : m->base); break; }
        if (g >= 0) { m->hasgait = 1; m->loop = 1; m->g.T = si_jnum(&j, g, "period", 1); m->g.v = si_jnum(&j, g, "speed", 1.3); m->g.dir = si_jnum(&j, g, "dir", 0); m->g.duty = si_jnum(&j, g, "duty", 0.58); m->g.lift = si_jnum(&j, g, "lift", 0.06); m->g.arms = si_jnum(&j, g, "arms", 24); m->g.crouch = si_jnum(&j, g, "crouch", 0); m->g.bounce = si_jnum(&j, g, "bounce", 0.018); m->g.lean = si_jnum(&j, g, "lean", 2); m->g.sway = si_jnum(&j, g, "sway", 0.02); m->g.width = si_jnum(&j, g, "width", 0.8); m->g.even = si_jnum(&j, g, "even", fabs(cos(m->g.dir * MV_DG)) > 0.5); m->dur = m->g.T; }
        if (ks >= 0) for (int k = j.v[ks].kid; ok && k >= 0; k = j.v[k].next) {      /* [t, {controles} ou "pose", "hit"] */
            const int a = j.v[k].kid, v = a >= 0 ? j.v[a].next : -1, fl = v >= 0 ? j.v[v].next : -1; if (a < 0 || v < 0 || j.v[a].t != 'n') { ok = si_fail("a key is [seconds, {controls}]", "%s: a key is not written right", m->name); break; } const double t = j.v[a].n; if (t > m->dur + 1e-6) { ok = si_fail("raise \"time\"", "%s: a key at %.2f s is after the end, %.2f s", m->name, t, m->dur); break; }
            if (j.v[v].t == 's') { const MvStance *z = mv_stance(b, j.v[v].s); if (!z) { ok = si_fail("write the pose under \"poses\"", "%s: there is no pose \"%s\"", m->name, j.v[v].s); break; } for (int c = 0; c < MV_NC; c++) if (c < MV_GO && (m->nk[c] || z->c[c] != p->c[c] || (mv_goes(c) && (mv_goes(c) < 3 || m->nk[MV_RISE])))) mv_put(m, c, t, mv_endv(m, c, z->c[c]), 0); }
            else { char who[60]; snprintf(who, sizeof who, "%s at %.2f s", m->name, t); ok = mv_fields(&j, v, p->c, NULL, m, t, fl >= 0 && j.v[fl].t == 's' ? !strcmp(j.v[fl].s, "hit") ? 1 : 2 : 0, who); } }
        if (hi >= 0) { MvHit *h = &m->h; m->hit = 1; float w[2] = {0, 0}; if (si_jarr(&j, hi, "at", w, 2)) { h->t0 = w[0]; h->t1 = w[1]; } h->damage = si_jnum(&j, hi, "damage", h->damage); h->push = si_jnum(&j, hi, "push", h->push > 0 ? h->push : 1); h->stun = si_jnum(&j, hi, "stun", h->stun > 0 ? h->stun : 0.3); h->cancel = si_jnum(&j, hi, "cancel", h->cancel > 0 ? h->cancel : h->t1 + 0.06); h->cost = si_jnum(&j, hi, "cost", h->cost > 0 ? h->cost : 8); mv_cp(h->part, sizeof h->part, &j, hi, "part", h->part[0] ? h->part : "handR"); mv_cp(h->level, sizeof h->level, &j, hi, "level", h->level[0] ? h->level : "high"); mv_cp(h->effect, sizeof h->effect, &j, hi, "effect", h->effect);
            const int nx = si_jget(&j, hi, "next"); if (nx >= 0) { h->nnext = 0; for (int e2 = j.v[nx].kid; e2 >= 0 && h->nnext < 8; e2 = j.v[e2].next) snprintf(h->next[h->nnext++], 24, "%s", j.v[e2].s); } }
        /* a perna que chuta fica no ar ate a ultima chave de kick antes do pouso */
        if (ok && !mr) for (int s2 = 0; s2 < 2; s2++) { const int c = MV_AIR + s2, k0 = MV_KICK + 3 * s2; for (int i = 0; i + 1 < m->nk[c]; i++) if (m->k[c][i].v > 0.95 && m->k[c][i + 1].v < 0.95) { double t = -1; for (int e2 = 0; e2 < m->nk[k0]; e2++) if (m->k[k0][e2].t > m->k[c][i].t && m->k[k0][e2].t < m->k[c][i + 1].t - 1e-6) t = m->k[k0][e2].t; if (t > 0) { mv_put(m, c, t, m->k[c][i].v, 0); i++; } } }
        /* os controles que mudam comecam e acabam na pose */
        if (ok && !m->hasgait) for (int c = 0; c < MV_NC; c++) { const double z = mv_endv(m, c, e->c[c]); if (!m->nk[c] && z == p->c[c]) continue; if (!m->nk[c] || m->k[c][0].t > 1e-6) mv_put(m, c, 0, p->c[c], 0); if (m->k[c][m->nk[c] - 1].t < m->dur - 1e-6) mv_put(m, c, m->dur, z, 0); }
        /* mao apoiada fica onde pousou ate a chave que a solta: sem isso o apoio escorregava devagar para a pose do fim, e a mao afundava no muro */
        if (ok && !m->hasgait && !mr) for (int s2 = 0; s2 < 2; s2++) { const int w = MV_FLOOR + s2, at[3] = {MV_GROUND + 2 * s2, MV_GROUND + 2 * s2 + 1, MV_HIGH + s2}; for (int q = 0; q < 3; q++) { const int c = at[q]; for (int i = 0; i + 1 < m->nk[c]; i++) { const MvK k0 = m->k[c][i], k1 = m->k[c][i + 1]; double off = -1; int on = 0; for (int e2 = 0; e2 < m->nk[w]; e2++) { const MvK *z = &m->k[w][e2]; if (z->t <= k0.t + 1e-6) on = z->v > 0.95; else if (on && off < 0 && z->v < 0.95 && z->t < k1.t - 1e-6) off = z->t; } if (on && off > k0.t + 0.02) { mv_put(m, c, off, k0.v, 0); i++; } } } }
    }
    si_jclose(&j); return ok;
}
static void mv_bookfree(MvBook *b) { for (int i = 0; i < b->nm; i++) for (int c = 0; c < MV_NC; c++) free(b->M[i].k[c]); memset(b, 0, sizeof *b); }

/* valor da curva no tempo t: Hermite com inclinacao que nao passa dos extremos */
static double mv_curve(const MvK *k, int n, double t, double dur, int loop) {
    if (n == 1) return k[0].v; if (t <= k[0].t) return k[0].v; if (t >= k[n - 1].t) return k[n - 1].v; int i = 0; while (i + 2 < n && k[i + 1].t <= t) i++; const double h = k[i + 1].t - k[i].t, s = (k[i + 1].v - k[i].v) / h; double m[2]; (void)dur;
    for (int e = 0; e < 2; e++) {
        const int p = i + e; double a, ha, z, hz; if (p > 0) { a = (k[p].v - k[p - 1].v) / (k[p].t - k[p - 1].t); ha = k[p].t - k[p - 1].t; } else if (loop) { a = (k[n - 1].v - k[n - 2].v) / (k[n - 1].t - k[n - 2].t); ha = k[n - 1].t - k[n - 2].t; } else { m[e] = 0; continue; }
        if (p < n - 1) { z = (k[p + 1].v - k[p].v) / (k[p + 1].t - k[p].t); hz = k[p + 1].t - k[p].t; } else if (loop) { z = (k[1].v - k[0].v) / (k[1].t - k[0].t); hz = k[1].t - k[0].t; } else { m[e] = 0; continue; }
        if (k[p].hit == 1 && e == 1) { m[e] = 0.75 * a; continue; } if (k[p].hit == 1) { m[e] = 0; continue; } if (k[p].hit == 2) { m[e] = s; continue; }      /* chega batendo; "line": reto */
        if (a * z <= 0) m[e] = 0; else { const double w1 = 2 * hz + ha, w2 = hz + 2 * ha; m[e] = (w1 + w2) / (w1 / a + w2 / z); }
    }
    const double x = (t - k[i].t) / h, x2 = x * x, x3 = x2 * x; return (2 * x3 - 3 * x2 + 1) * k[i].v + (x3 - 2 * x2 + x) * h * m[0] + (3 * x2 - 2 * x3) * k[i + 1].v + (x3 - x2) * h * m[1];
}
/* a perna no ar: angulo da coxa (graus, a frente) e do joelho em 9 pontos do balanco, de quando a ponta sai do chao ate o calcanhar chegar: medidas publicadas de
 * marcha humana, arredondadas. E isto que faz o joelho dobrar cedo e esticar no fim; um pe levado por uma curva qualquer anda como boneco */
static const double MV_SWING[3][2][9] = {      /* andar, correr, disparar */
    {{-3, 6, 14, 20, 24, 25, 25, 24, 23}, {38, 54, 64, 64, 53, 36, 17, 5, 4}}, {{-21, -21, -9, 8, 27, 37.5, 38, 33, 28}, {18, 36, 65, 90, 98, 82, 46, 19, 15}}, {{-27, -25, -6, 20, 45, 57, 56, 43, 34}, {20, 45, 84, 112, 115, 91, 55, 24, 20}}};
static double mv_at9(const double *t, double x) { const int i = (int)si_clamp(floor(x * 8), 0, 7); const double f = x * 8 - i, b = t[i], c = t[i + 1], a = i ? t[i - 1] : 2 * b - c, d = i < 7 ? t[i + 2] : 2 * c - b; return b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a))); }
static SiV mv_swung(int run, double fast, double x, double l1, double l2) {      /* tornozelo a partir da junta do quadril */
    double g[2]; for (int k = 0; k < 2; k++) g[k] = run ? mv_at9(MV_SWING[1][k], x) * (1 - fast) + mv_at9(MV_SWING[2][k], x) * fast : mv_at9(MV_SWING[0][k], x); const double h = g[0] * MV_DG, q = h - g[1] * MV_DG; return si_v(0, -l1 * cos(h) - l2 * cos(q), l1 * sin(h) + l2 * sin(q));
}
/* passada escrita em controles: serve para andar em qualquer direcao, agachado ou armado */
static void mv_step(const MvMove *m, double u, double *c, const MvRig *r) {
    const double L = r->L;
    const double D = m->g.duty, T = m->g.T, tr = m->g.v * T * D / L, dx = sin(m->g.dir * MV_DG), dz = cos(m->g.dir * MV_DG), run = D < 0.5, ph = 2 * SI_PI * u, fw = dz;
    /* a pose de base pode ter um pe adiante (guarda, espada, agachado): somada a passada, uma perna fica sempre atras da outra e a pessoa manca. Ao andar os
     * dois pes voltam a mesma linha, o quadril ao meio, e o giro da bacia passa para o peito, que continua com a arma onde ela estava */
    if (m->g.even > 0) {
        const double e = si_min(1, m->g.even), x = si_clamp(0.5 * (c[MV_FOOT] - c[MV_FOOT + 3]), 0.07, 0.13), z = 0.5 * (c[MV_FOOT + 2] + c[MV_FOOT + 5]), tw = 0.8 * e * c[MV_PELVIS];
        for (int s = 0; s < 2; s++) { const double w[6] = {s ? -x : x, 0, z, s ? -7 : 7, 0, 0}; for (int k = 0; k < 3; k++) { c[MV_FOOT + 3 * s + k] += e * (w[k] - c[MV_FOOT + 3 * s + k]); c[MV_TURN + 3 * s + k] += e * (w[3 + k] - c[MV_TURN + 3 * s + k]); } }
        c[MV_HIP] *= 1 - e; c[MV_HIP + 2] *= 1 - e; c[MV_PELVIS] -= tw; c[MV_CHEST] += tw; c[MV_PELVIS + 2] *= 1 - e; if (c[MV_HIP + 1] > -0.2) c[MV_HIP + 1] *= 1 - 0.9 * e;      /* anda de pe; so quem se agacha anda agachado */
    }
    for (int s = 0; s < 2; s++) {
        double t = u + (s ? 0.5 : 0); t -= floor(t); const double sg = s ? -1 : 1, x0 = c[MV_FOOT + 3 * s] * m->g.width, z0 = c[MV_FOOT + 3 * s + 2]; double a, y = 0, p, zs = 0; const int fwd = fw > 0.5; const double fast = run ? si_clamp((m->g.v - 3.6) / 2, 0, 1) : 0, st = run ? 0.316 + 0.045 * fast : fwd ? 0.39 : 0.5;
        const double hr = run ? 0.446 + 0.2 * fast : fwd ? 0.55 : 0.5, hp = run ? 2.4 - 1.08 * fast : fwd ? 2.4 : 1.7;      /* quando o calcanhar comeca a subir, e com que pressa */
        const double hs = (run ? 6 : 20) * fabs(fw), to = run ? 74 : 63 * fabs(fw) + 14 * (1 - fabs(fw)); const double back = fw < -0.3;
        if (t <= D) { const double f = t / D; a = st - f; p = back ? (f < 0.35 ? 38 * (1 - f / 0.35) * (1 - f / 0.35) : f > 0.8 ? -14 * pow((f - 0.8) / 0.2, 2) : 0) : f < 0.18 ? -hs * pow(1 - f / 0.18, 2) : f > hr ? to * pow((f - hr) / (1 - hr), hp) : 0; }
        else if (fwd) {
            const int *q = r->map; const SiV J = r->J[q[s ? SH_RUL : SH_LUL]], ak = r->J[q[s ? SH_RFOOT : SH_LFOOT]], ab = si_sub(ak, r->J[q[s ? SH_RTOE : SH_LTOE]]), X = {1, 0, 0}; const double l1 = si_len(si_sub(r->J[q[s ? SH_RLL : SH_LLL]], J)), l2 = si_len(si_sub(ak, r->J[q[s ? SH_RLL : SH_LLL]]));
            const double f = (t - D) / (1 - D), w = f * f * (3 - 2 * f), hy = J.y + (c[MV_HIP + 1] - 0.03) * L, hz = J.z - r->J[q[SH_HIPS]].z + c[MV_HIP + 2] * L, fe = run ? 0.826 - 0.3 * fast : 0.56; p = f < fe ? to + (2 - to) * pow(f / fe, 1.15) : 2 - (hs + 2) * pow((f - fe) / (1 - fe), 1.5);
            /* a curva humana, corrigida para sair de onde o pe largou o chao e chegar onde ele vai pisar */
            const SiV a0 = si_add(si_v(0, r->sole[s], (z0 + (st - 1) * tr) * L), si_qrot(si_qaxis(X, to * MV_DG), ab)); SiV a1 = si_add(si_v(0, 0, (z0 + st * tr) * L), si_qrot(si_qaxis(X, -hs * MV_DG), ab)); a1.y = -si_qrot(si_qaxis(X, -hs * MV_DG), r->heel[s]).y;
            const SiV hj = {0, hy, hz}, n0 = si_add(hj, mv_swung(run, fast, 0, l1, l2)), n1 = si_add(hj, mv_swung(run, fast, 1, l1, l2)), an = si_add(si_add(hj, mv_swung(run, fast, f, l1, l2)), si_add(si_mul(si_sub(a0, n0), 1 - w), si_mul(si_sub(a1, n1), w))); SiV bl = si_sub(an, si_qrot(si_qaxis(X, p * MV_DG), ab));
            if (f > 0.65) { const double e = (f - 0.65) / 0.35; bl.z += (e * e - e * e * e) * 0.35 * 0.35 * m->g.v * T * (1 - D); }      /* o pe ja volta quando encosta: chega com a velocidade do chao, sem raspar */
            y = (bl.y - r->sole[s]) / L; zs = bl.z / L - z0; a = 0; }
        else { const double f = (t - D) / (1 - D), f2 = f * f, f3 = f2 * f, v = -(1 - D) / D; a = (2 * f3 - 3 * f2 + 1) * (st - 1) + (f3 - 2 * f2 + f) * v * 0.7 + (3 * f2 - 2 * f3) * st + (f3 - f2) * v * 0.7; y = m->g.lift * pow(sin(SI_PI * pow(f, run ? 0.75 : 0.85)), 1.3) * (run ? 1.6 : 1); p = back ? -14 + (38 + 14) * f2 * (3 - 2 * f) : f < 0.45 ? to + (4 - to) * pow(f / 0.45, 1.2) : 4 + (-hs - 4) * pow((f - 0.45) / 0.55, 1.5); }
        if (t > D) {      /* no balanco a sola passa livre do chao, seja qual for a inclinacao do pe */
            const double f = (t - D) / (1 - D), clr = (fwd ? 0.22 : 0.3) * m->g.lift * L * pow(sin(SI_PI * f), 0.6); const SiQ q = si_qaxis(si_v(1, 0, 0), p * MV_DG); const SiV an = si_qrot(q, si_sub(r->J[r->map[s ? SH_RFOOT : SH_LFOOT]], r->J[r->map[s ? SH_RTOE : SH_LTOE]])); const double b = r->sole[s] + y * L + an.y, low = si_min(b + si_qrot(q, r->heel[s]).y, p > 0 ? r->sole[s] * 0.5 + y * L : b + si_qrot(q, r->tip[s]).y); if (low < clr) y += (clr - low) / L; }
        c[MV_FOOT + 3 * s] = x0 + dx * a * tr; c[MV_FOOT + 3 * s + 1] += y; c[MV_FOOT + 3 * s + 2] = z0 + zs + dz * a * tr; c[MV_TURN + 3 * s + 1] += p;
        /* braco contra a perna do mesmo lado */
        if (m->g.arms > 0) { const double q = -cos(2 * SI_PI * (t - (run ? 0.02 : 0))) * fw * m->g.arms - (run ? 12 : 2), fd = -cos(2 * SI_PI * (t - 0.07)) * fw /* o antebraco chega depois do braco: +1 com a mao na frente */, el = run ? 88 + (18 + 8 * si_clamp((m->g.v - 3.6) / 2.5, 0, 1)) * fd : 13 + 12 * (1 + fd), r = sqrt(si_max(0.05, 0.5 + 0.5 * cos(el * MV_DG))), an = (q + el * 0.5) * MV_DG; c[MV_HAND + 3 * s] = sg * (run ? 0.07 - 0.07 * fd : 0.145 - 0.055 * fd); c[MV_HAND + 3 * s + 1] = -0.985 * r * cos(an); c[MV_HAND + 3 * s + 2] = 0.985 * r * sin(an); if (!run) { c[MV_PALM + s] += 10 * fd; c[MV_GRIP + s] = 0.26 + 0.05 * fd; } if (run) { c[MV_GRIP + s] = 0.7; c[MV_ELBOW + s] = 5; c[MV_PALM + s] = 5; } }
    }
    /* o tronco: a bacia gira com a perna que vai e cai do lado que esta no ar, o peito responde ao contrario um pouco depois, e a cabeca quase nao sai do lugar */
    const double fl = run ? -cos(2 * ph - 2 * SI_PI * D) : -cos(2 * (ph - 0.05)), free_ = m->g.arms > 0 ? 1 : 0.45, yaw = (run ? 9 : 6) * cos(ph) * fw, late = cos(ph - 0.30) * fw; c[MV_HIP] += m->g.sway * 1.35 * sin(ph - 0.35) * (1 - 0.6 * run); c[MV_HIP + 1] += m->g.bounce * fl - m->g.crouch - (run ? 0.045 : 0.012); c[MV_HIP + 2] += (run ? 0.02 : 0);
    c[MV_PELVIS] += -yaw; c[MV_PELVIS + 1] += 0.5 * m->g.lean + (run ? 2 : 1) * sin(2 * ph + 0.6) * fw; c[MV_PELVIS + 2] += (run ? 4 : 4.5) * sin(ph - 0.1); c[MV_CHEST] += free_ * (run ? 20 : 13) * late + (1 - free_) * yaw; c[MV_CHEST + 1] += 0.5 * m->g.lean - (run ? 2.2 : 1.2) * sin(2 * ph + 0.2) * fw; c[MV_CHEST + 2] += -(run ? 5 : 6) * sin(ph - 0.35);
    c[MV_HEAD] += free_ * (run ? 2.5 : 2) * late; c[MV_HEAD + 1] += (run ? 1.5 : 1) * sin(2 * ph - 0.5); c[MV_HEAD + 2] += -1.2 * sin(ph - 0.5);
    if (!(m->g.arms > 0)) for (int s = 0; s < 2; s++) { const double y = m->g.bounce * 0.55 * -cos(2 * ph - 0.9), x = 0.012 * sin(ph - 0.6); c[MV_HAND + 3 * s + 1] += y; c[MV_REACH + 3 * s + 1] += y; c[MV_HAND + 3 * s] += x; c[MV_REACH + 3 * s] += x; }      /* o que as maos carregam sobe e desce um pouco depois do corpo */
}
/* todos os controles no tempo t */
static void mv_eval(const MvBook *b, const MvRig *r, const MvMove *m, double t, double *c) {
    const MvStance *p = mv_stance((MvBook *)b, m->base); memcpy(c, p->c, MV_NC * sizeof *c); if (m->hasgait) mv_step(m, t / m->dur, c, r); for (int i = 0; i < MV_NC; i++) if (m->nk[i]) c[i] = mv_curve(m->k[i], m->nk[i], t, m->dur, m->loop);
}
