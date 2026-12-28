/* ---------- compute/chain_net.c: nivel 2, rede entre pares em simulacao (nenhum soquete e aberto) ----------
 * DHT Kademlia, difusao por boato, fila de transacoes, relogios (Lamport, vetorial, hibrido) e CRDTs. */

/* ---- Kademlia ---- */
typedef struct { uint8_t id[20]; int up, evil, val; } BcKn;
typedef struct { BcKn *x; int n, k, alpha; short *bk; uint8_t *cnt; long msgs; } BcKad;
static int bc_xcmp(const uint8_t *t, const uint8_t *a, const uint8_t *c) { for (int i = 0; i < 20; i++) { const int p = a[i] ^ t[i], q = c[i] ^ t[i]; if (p != q) return p - q; } return 0; }
static int bc_bucket(const uint8_t *a, const uint8_t *c) { for (int i = 0; i < 20; i++) { const unsigned x = a[i] ^ c[i]; if (x) return 159 - (i * 8 + __builtin_clz(x) - 24); } return -1; }
static void bc_kad_see(BcKad *K, int a, int c) {      /* balde cheio: o contato mais antigo so sai se nao responde */
    const int q = bc_bucket(K->x[a].id, K->x[c].id); if (q < 0) return;
    short *s = K->bk + ((size_t)a * 160 + (size_t)q) * (size_t)K->k; uint8_t *n = &K->cnt[a * 160 + q]; int i = 0; while (i < *n && s[i] != c) i++;
    if (i == *n) { if (*n < K->k) { s[(*n)++] = (short)c; return; } K->msgs++; i = 0; if (K->x[s[0]].up) c = s[0]; }
    memmove(s + i, s + i + 1, sizeof(short) * (size_t)(*n - 1 - i)); s[*n - 1] = (short)c;
}
static void bc_kad_ins(const BcKad *K, const uint8_t *t, short *l, int *n, int c) { for (int i = 0; i < *n; i++) if (l[i] == c) return; int j; if (*n < K->k) j = (*n)++; else { j = K->k - 1; if (bc_xcmp(t, K->x[c].id, K->x[l[j]].id) >= 0) return; } while (j > 0 && bc_xcmp(t, K->x[c].id, K->x[l[j - 1]].id) < 0) { l[j] = l[j - 1]; j--; } l[j] = (short)c; }
static int bc_kad_near(const BcKad *K, int a, const uint8_t *t, short *l) { int n = 0; for (int q = 0; q < 160; q++) for (int i = 0; i < K->cnt[a * 160 + q]; i++) bc_kad_ins(K, t, l, &n, K->bk[((size_t)a * 160 + (size_t)q) * (size_t)K->k + (size_t)i]); return n; }
/* busca iterativa: a cada volta pergunta aos alpha mais proximos ainda nao consultados; devolve quantos ficaram em l; *val = achou o valor */
static int bc_kad_find(BcKad *K, int a, const uint8_t *t, short *l, int *rounds, int *val, uint8_t *asked) {
    memset(asked, 0, (size_t)K->n); asked[a] = 1; int n = bc_kad_near(K, a, t, l); *rounds = 0; if (val) *val = 0;
    for (;;) {
        int q[32], m = 0; for (int i = 0; i < n && m < K->alpha; i++) if (!asked[l[i]]) q[m++] = l[i];
        if (!m) return n;
        (*rounds)++;
        for (int i = 0; i < m; i++) {
            const int c = q[i]; asked[c] = 1; K->msgs += 2;
            if (!K->x[c].up) { int j = 0; while (j < n && l[j] != c) j++; if (j < n) { memmove(l + j, l + j + 1, sizeof(short) * (size_t)(n - 1 - j)); n--; } continue; }
            if (val && K->x[c].val && !K->x[c].evil) { *val = 1; return n; }
            short r[64]; int rn = 0; if (K->x[c].evil) { for (int j = 0; j < K->n; j++) if (K->x[j].evil) bc_kad_ins(K, t, r, &rn, j); } else rn = bc_kad_near(K, c, t, r);      /* o atacante so indica outros atacantes */
            for (int j = 0; j < rn; j++) if (r[j] != a && (K->x[r[j]].up || !asked[r[j]])) bc_kad_ins(K, t, l, &n, r[j]);
            bc_kad_see(K, a, c); if (!K->x[c].evil) bc_kad_see(K, c, a);
        }
    }
}
static int bc_op_kademlia(Bc *b, BcSpan in) {
    const int n = (int)bc_int(b, in, "nodes", 200, 2, 1000), k = (int)bc_int(b, in, "k", 20, 1, 32), al = (int)bc_int(b, in, "alpha", 3, 1, 16), L = (int)bc_int(b, in, "lookups", 50, 1, 1000), ev = (int)bc_int(b, in, "eclipse", 0, 0, 200); const double down = bc_num(b, in, "down", 0); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); const char *key = bc_str(b, in, "key", "block-0"); if (b->err[0]) return 0;
    if (down < 0 || down >= 1) return bc_fail(b, "down is a share from 0 to 1");
    BcKad K = {.n = n + ev, .k = k, .alpha = al}; const size_t N = (size_t)K.n; K.x = bc_alloc(b, sizeof *K.x * N); K.bk = bc_alloc(b, sizeof(short) * N * 160 * (size_t)k); K.cnt = bc_alloc(b, N * 160); uint8_t *asked = bc_alloc(b, N), kid[32]; bc_sha256(key, strlen(key), kid);
    for (int i = 0; i < K.n; i++) { uint8_t h[32]; char t[60]; const int l = snprintf(t, sizeof t, "node %llu %d", (unsigned long long)s, i); bc_sha256(t, (size_t)l, h); memcpy(K.x[i].id, h, 20); K.x[i].up = 1; if (i >= n) { K.x[i].evil = 1; memcpy(K.x[i].id, kid, 20); K.x[i].id[19] ^= (uint8_t)(i - n + 1); } }
    short l[64]; int r; for (int i = 1; i < n; i++) { bc_kad_see(&K, i, bc_rndn(&s, i)); bc_kad_find(&K, i, K.x[i].id, l, &r, NULL, asked); }
    const long join = K.msgs; int stored = bc_kad_find(&K, 0, kid, l, &r, NULL, asked); for (int i = 0; i < stored; i++) K.x[l[i]].val = 1;      /* guarda antes do ataque e das quedas */
    for (int i = n; i < K.n; i++) { const int c = bc_rndn(&s, n); bc_kad_see(&K, i, c); for (int j = 0; j < n; j++) bc_kad_see(&K, j, i); }
    int dead = 0; for (int i = 1; i < n; i++) if (bc_rnd01(&s) < down) { K.x[i].up = 0; dead++; }
    int hit = 0, tot = 0, mr = 0, got = 0; K.msgs = 0; long sum = 0;
    for (int q = 0; q < L; q++) { uint8_t t[32]; for (int i = 0; i < 20; i++) t[i] = (uint8_t)bc_rand(&s); int a; do a = bc_rndn(&s, n); while (!K.x[a].up); const int m = bc_kad_find(&K, a, t, l, &r, NULL, asked); sum += r; if (r > mr) mr = r; short w[64]; int wn = 0; for (int i = 0; i < K.n; i++) if (K.x[i].up && i != a) bc_kad_ins(&K, t, w, &wn, i); for (int i = 0; i < wn; i++) { tot++; for (int j = 0; j < m; j++) hit += l[j] == w[i]; } }
    const long lm = K.msgs; for (int q = 0; q < L; q++) { int a, v; do a = bc_rndn(&s, n); while (!K.x[a].up); if (K.x[a].val) { got++; continue; } bc_kad_find(&K, a, kid, l, &r, &v, asked); got += v; }
    bc_p(b, "%d nodes (%d down), k=%d, alpha=%d; joining used %ld messages\nlookups: %.2f rounds on average, %d at most, %.1f messages each (log2 of the network: %.1f)\nclosest live nodes found: %.1f%%\nvalue \"%.60s\" stored on %d nodes, read back in %d of %d attempts", n, dead, k, al, join, (double)sum / L, mr, (double)lm / L, log2(n), tot ? 100.0 * hit / tot : 100.0, key, stored, got, L);
    if (ev) bc_p(b, "\neclipse: %d attacker nodes with identifiers chosen next to the key deny it\ndefence: identifiers that cannot be chosen (derived from a key plus a cost), lookups over disjoint paths, limits per address range", ev);
    return 1;
}

/* ---- boato ---- */
static int bc_op_gossip(Bc *b, BcSpan in) {
    const int n = (int)bc_int(b, in, "nodes", 1000, 2, 20000), fan = (int)bc_int(b, in, "fanout", 4, 1, 32); const char *mode = bc_str(b, in, "mode", "push"); const double loss = bc_num(b, in, "loss", 0), down = bc_num(b, in, "down", 0); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    const int push = !strcmp(mode, "push") || !strcmp(mode, "pushpull"), pull = !strcmp(mode, "pull") || !strcmp(mode, "pushpull"), mesh = !strcmp(mode, "mesh"); if (!push && !pull && !mesh) return bc_fail(b, "mode must be push, pull, pushpull or mesh"); if (loss < 0 || loss >= 1 || down < 0 || down >= 1) return bc_fail(b, "loss and down are shares from 0 to 1");
    uint8_t *has = bc_alloc(b, (size_t)n), *nw = bc_alloc(b, (size_t)n), *up = bc_alloc(b, (size_t)n); int *nb = bc_alloc(b, sizeof(int) * (size_t)(n * fan)), alive = 1, have = 1; long msgs = 0, dup = 0; for (int i = 0; i < n; i++) { up[i] = !i || bc_rnd01(&s) >= down; alive += i && up[i]; } for (int i = 0; i < n * fan; i++) nb[i] = bc_rndn(&s, n); has[0] = 1; nw[0] = 1;
    bc_p(b, "round: nodes reached\n0: 1"); int r = 1, idle = 0;
    for (; r <= 200 && have < alive && idle < 20; r++) {
        uint8_t *nx = calloc(1, (size_t)n); if (!nx) die("sem memoria"); const int before = have;
        for (int i = 0; i < n; i++) { if (!up[i]) continue;
            if ((push && has[i]) || (mesh && nw[i])) for (int k = 0; k < fan; k++) { const int j = mesh ? nb[i * fan + k] : bc_rndn(&s, n); if (j == i) continue; msgs++; if (!up[j] || bc_rnd01(&s) < loss) continue; if (has[j] || nx[j]) dup++; else nx[j] = 1; }      /* malha: vizinhos fixos, repassa uma unica vez */
            if (pull && !has[i]) for (int k = 0; k < fan; k++) { const int j = bc_rndn(&s, n); msgs++; if (up[j] && has[j] && bc_rnd01(&s) >= loss) { msgs++; if (nx[i]) dup++; nx[i] = 1; } } }
        for (int i = 0; i < n; i++) { nw[i] = nx[i]; if (nx[i]) { has[i] = 1; have++; } }
        free(nx); idle = have == before ? idle + 1 : 0; if (mesh && idle) break;
        bc_p(b, "\n%d: %d", r, have);
    }
    bc_p(b, "\nreached %d of %d live nodes (%.2f%%), %.1f messages per node, %ld duplicates", have, alive, 100.0 * have / alive, (double)msgs / n, dup); if (have < alive) bc_p(b, "\nnot everyone got it: %s", mesh ? "a mesh that forwards once needs a periodic exchange of what each node has (pull) to close the gaps" : "raise the fanout or combine push with pull"); return 1;
}

/* ---- fila de transacoes (mempool) ---- */
typedef struct { char id[40], from[40]; long long nonce; double fee, size; int st; int par[8], np; } BcMt;      /* st: 0 fora, 1 na fila, 2 no bloco */
static int bc_op_mempool(Bc *b, BcSpan in) {
    BcSpan T, v, P, x; if (!bc_get(in, "txs", &T)) return bc_fail(b, "missing txs"); const int m = bc_len(T), utxo = !strcmp(bc_str(b, in, "model", "account"), "utxo"), cap = (int)bc_int(b, in, "capacity", 5000, 1, 5000); const double bump = bc_num(b, in, "bump_percent", 10), room = bc_num(b, in, "block_size", 10), base = bc_num(b, in, "base_fee", 0); if (b->err[0]) return 0; if (m > 2000) return bc_fail(b, "at most 2000 transactions");
    BcMt *t = bc_alloc(b, sizeof *t * (size_t)(m + 1)); int n = 0, inq = 0; BcSpan A = {0}; const int hasn = bc_get(in, "nonces", &A);
    for (const char *it = T.a; bc_next(T, &it, &v); n++) {
        BcMt *q = &t[n]; snprintf(q->id, 40, "%.39s", bc_str(b, v, "id", "?")); snprintf(q->from, 40, "%.39s", bc_str(b, v, "from", "")); q->nonce = bc_int(b, v, "nonce", 0, 0, 1ll << 60); q->fee = bc_num(b, v, "fee", 0); q->size = bc_num(b, v, "size", 1); if (b->err[0]) return 0; if (!(q->size > 0) || q->fee < 0) return bc_fail(b, "%s: fee and size must be positive", q->id);
        const double rate = q->fee / q->size; int old = -1, bad = 0; const long long cur = hasn && !utxo ? bc_int(b, A, q->from, 0, 0, 1ll << 60) : 0;
        if (utxo) { if (bc_get(v, "parents", &P)) for (const char *u = P.a; bc_next(P, &u, &x);) { const char *id = bc_txt(b, x); int f = -1; for (int i = 0; i < n; i++) if (t[i].st && !strcmp(t[i].id, id)) f = i; if (f < 0) bad = 1; else if (q->np < 8) q->par[q->np++] = f; } if (bad) { bc_p(b, "%s: orphan, a parent is unknown\n", q->id); continue; } }
        else { if (q->nonce < cur) { bc_p(b, "%s: rejected, nonce already used\n", q->id); continue; } for (int i = 0; i < n; i++) if (t[i].st && t[i].nonce == q->nonce && !strcmp(t[i].from, q->from)) old = i; }
        if (old >= 0) { if (rate < t[old].fee / t[old].size * (1 + bump / 100)) { bc_p(b, "%s: rejected, replacing %s needs a fee at least %.0f%% higher\n", q->id, t[old].id, bump); continue; } t[old].st = 0; inq--; bc_p(b, "%s: replaces %s\n", q->id, t[old].id); }
        q->st = 1; inq++;
        if (inq > cap) { int w = -1; for (int i = 0; i <= n; i++) { if (!t[i].st) continue; int kids = 0; for (int j = 0; j <= n; j++) if (t[j].st) { if (utxo) for (int z = 0; z < t[j].np; z++) kids |= t[j].par[z] == i; else kids |= !strcmp(t[j].from, t[i].from) && t[j].nonce > t[i].nonce; } if (!kids && (w < 0 || t[i].fee / t[i].size < t[w].fee / t[w].size)) w = i; } t[w].st = 0; inq--; bc_p(b, "%s: %s (pool full, lowest fee without dependants)\n", t[w].id, w == n ? "rejected" : "evicted"); }
    }
    double left = room, fees = 0; bc_p(b, "block:"); long long *nx = bc_alloc(b, sizeof *nx * (size_t)(n + 1));
    for (int i = 0; i < n; i++) nx[i] = hasn && !utxo ? bc_int(b, A, t[i].from, 0, 0, 1ll << 60) : 0;
    for (;;) {      /* conta: so a proxima da vez de cada remetente. UTXO: a transacao com seus antepassados ainda fora, pela taxa do pacote */
        int best = -1; double br = -1; uint8_t *bs = NULL;
        for (int i = 0; i < n; i++) {
            if (t[i].st != 1) continue;
            uint8_t *set = calloc(1, (size_t)n); if (!set) die("sem memoria"); double f = 0, z = 0; set[i] = 1;
            if (utxo) for (int j = i; j >= 0; j--) if (set[j]) for (int q = 0; q < t[j].np; q++) if (t[t[j].par[q]].st == 1) set[t[j].par[q]] = 1;
            int dead = 0; for (int j = 0; j <= i; j++) if (set[j]) { f += t[j].fee; z += t[j].size; for (int q = 0; q < t[j].np; q++) dead |= !t[t[j].par[q]].st; }
            if (!dead && (utxo || (t[i].nonce == nx[i] && t[i].fee / t[i].size >= base)) && z <= left + 1e-9 && f / z > br) { br = f / z; best = i; free(bs); bs = set; } else free(set);
        }
        if (best < 0) break;
        for (int j = 0; j < n; j++) if (bs[j]) { t[j].st = 2; left -= t[j].size; fees += t[j].fee; bc_p(b, " %s", t[j].id); }
        free(bs); if (!utxo) for (int i = 0; i < n; i++) if (!strcmp(t[i].from, t[best].from)) nx[i]++;
    }
    bc_p(b, "\nblock uses %.6g of %.6g, fees %.6g\nleft in the pool:", room - left, room, fees); int k = 0; for (int i = 0; i < n; i++) if (t[i].st == 1) { int gap = !utxo && t[i].nonce > nx[i]; for (int j = 0; gap && j < n; j++) if (t[j].st == 1 && !strcmp(t[j].from, t[i].from) && t[j].nonce == nx[i]) gap = 0; bc_p(b, " %s%s", t[i].id, gap ? "(nonce gap)" : ""); k++; } if (!k) bc_p(b, " none"); return 1;
}

/* ---- relogios ---- */
static int bc_op_clocks(Bc *b, BcSpan in) {
    BcSpan E, v; const int P = (int)bc_int(b, in, "processes", 3, 1, 16); if (!bc_get(in, "events", &E)) return bc_fail(b, "missing events: [{p, type:\"local\"|\"send\"|\"recv\", msg?, time?}, ..]"); const int m = bc_len(E); if (m > 200) return bc_fail(b, "at most 200 events"); if (b->err[0]) return 0;
    typedef struct { int p, L, V[16]; long long hl; int hc; char msg[32]; int send; } Ev; Ev *e = bc_alloc(b, sizeof *e * (size_t)(m + 1)); int L[16] = {0}, V[16][16] = {{0}}, hc[16] = {0}, n = 0; long long hl[16] = {0};
    for (const char *it = E.a; bc_next(E, &it, &v); n++) {
        Ev *x = &e[n]; x->p = (int)bc_int(b, v, "p", 0, 0, P - 1); const char *ty = bc_str(b, v, "type", "local"); snprintf(x->msg, 32, "%.31s", bc_str(b, v, "msg", "")); const int p = x->p; const long long pt = bc_int(b, v, "time", 0, 0, 1ll << 60); if (b->err[0]) return 0; const Ev *f = NULL; const int recv = !strcmp(ty, "recv"); x->send = !strcmp(ty, "send");
        if (recv) { for (int i = 0; i < n; i++) if (e[i].send && !strcmp(e[i].msg, x->msg)) f = &e[i]; if (!f) return bc_fail(b, "event %d receives \"%s\", which was not sent before", n, x->msg); if (f->L > L[p]) L[p] = f->L; for (int i = 0; i < P; i++) if (f->V[i] > V[p][i]) V[p][i] = f->V[i]; } else if (!x->send && strcmp(ty, "local")) return bc_fail(b, "type must be local, send or recv");
        L[p]++; V[p][p]++; long long nl = hl[p] > pt ? hl[p] : pt; if (f && f->hl > nl) nl = f->hl;      /* hibrido: maior entre o fisico, o proprio e o recebido */
        int c = 0; if (nl == hl[p]) c = hc[p] + 1; if (f && nl == f->hl && f->hc + 1 > c) c = f->hc + 1; hl[p] = nl; hc[p] = c; x->L = L[p]; memcpy(x->V, V[p], sizeof x->V); x->hl = nl; x->hc = c;
        bc_p(b, "%sevent %d: p%d %s%s%s, lamport %d, vector [", n ? "\n" : "", n, p, ty, x->msg[0] ? " " : "", x->msg, x->L); for (int i = 0; i < P; i++) bc_p(b, "%s%d", i ? "," : "", x->V[i]); bc_p(b, "], hybrid %lld.%d", x->hl, x->hc);
    }
    bc_p(b, "\nconcurrent pairs:"); int c = 0; for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) { int le = 1, ge = 1; for (int k = 0; k < P; k++) { le &= e[i].V[k] <= e[j].V[k]; ge &= e[i].V[k] >= e[j].V[k]; } if (!le && !ge) { if (c++ < 100) bc_p(b, " (%d,%d)", i, j); } }
    bc_p(b, "%s\nLamport order never contradicts causality but cannot reveal concurrency; the vector clock can", c ? "" : " none"); return 1;
}

/* ---- CRDTs por estado: contadores com maximo por replica; o resto e conjunto de marcas (inclusoes e remocoes), juntado por uniao ---- */
#define BC_CO 256
enum { CT_GC, CT_PN, CT_GS, CT_2P, CT_OR, CT_LWW, CT_MV, CT_RGA, CT_NT };
static const char *const BC_CT[CT_NT] = {"gcounter", "pncounter", "gset", "2pset", "orset", "lww", "mvreg", "rga"};
typedef struct { long long p[8], n[8]; uint64_t add[BC_CO / 64], rem[BC_CO / 64]; long long ts; } BcCs;
typedef struct { char v[32]; int r, par; long long ts; } BcCo;
static void bc_crdt_join(BcCs *a, const BcCs *c) { for (int i = 0; i < 8; i++) { if (c->p[i] > a->p[i]) a->p[i] = c->p[i]; if (c->n[i] > a->n[i]) a->n[i] = c->n[i]; } for (int i = 0; i < BC_CO / 64; i++) { a->add[i] |= c->add[i]; a->rem[i] |= c->rem[i]; } if (c->ts > a->ts) a->ts = c->ts; }
static int bc_co_newer(const BcCo *o, int a, int c) { return o[a].ts != o[c].ts ? o[a].ts > o[c].ts : o[a].r > o[c].r; }
static void bc_rga_walk(const BcCo *o, int no, const BcCs *s, int par, int *out, int *n) {      /* filhos do mais novo para o mais velho; apagado continua como ancora */
    int k[BC_CO], m = 0; for (int i = 0; i < no; i++) if (bc_has(s->add, i) && o[i].par == par) k[m++] = i;
    for (int i = 1; i < m; i++) for (int j = i; j > 0 && bc_co_newer(o, k[j], k[j - 1]); j--) { const int t = k[j]; k[j] = k[j - 1]; k[j - 1] = t; }
    for (int i = 0; i < m; i++) { if (!bc_has(s->rem, k[i])) out[(*n)++] = k[i]; bc_rga_walk(o, no, s, k[i], out, n); }
}
static int bc_crdt_live(int ty, const BcCo *o, int no, const BcCs *s, int *out) {      /* marcas visiveis, na ordem de mostrar */
    int n = 0; if (ty == CT_RGA) { bc_rga_walk(o, no, s, -1, out, &n); return n; }
    if (ty == CT_LWW) { int w = -1; for (int i = 0; i < no; i++) if (bc_has(s->add, i) && (w < 0 || bc_co_newer(o, i, w))) w = i; if (w >= 0) out[n++] = w; return n; }
    for (int i = 0; i < no; i++) { if (!bc_has(s->add, i) || bc_has(s->rem, i)) continue; int dead = 0; if (ty == CT_2P) for (int j = 0; j < no; j++) dead |= bc_has(s->rem, j) && !strcmp(o[j].v, o[i].v); for (int j = 0; j < n; j++) dead |= !strcmp(o[out[j]].v, o[i].v); if (!dead) out[n++] = i; }
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && strcmp(o[out[j]].v, o[out[j - 1]].v) < 0; j--) { const int t = out[j]; out[j] = out[j - 1]; out[j - 1] = t; }
    return n;
}
static void bc_crdt_val(int ty, const BcCo *o, int no, const BcCs *s, char *t, size_t cap) {
    if (ty <= CT_PN) { long long x = 0; for (int i = 0; i < 8; i++) x += s->p[i] - s->n[i]; snprintf(t, cap, "%lld", x); return; }
    int l[BC_CO]; const int n = bc_crdt_live(ty, o, no, s, l); size_t k = 0; t[0] = 0; const char *sep = ty == CT_RGA ? "" : ", "; if (ty != CT_RGA && ty != CT_LWW) k += (size_t)snprintf(t, cap, "{"); for (int i = 0; i < n && k + 40 < cap; i++) k += (size_t)snprintf(t + k, cap - k, "%s%s", i ? sep : "", o[l[i]].v); if (ty != CT_RGA && ty != CT_LWW) snprintf(t + k, cap - k, "}");
}
static int bc_op_crdt(Bc *b, BcSpan in) {
    const char *tn = bc_str(b, in, "type", "orset"); int ty = -1; for (int i = 0; i < CT_NT; i++) if (!strcmp(BC_CT[i], tn)) ty = i; if (ty < 0) return bc_fail(b, "type must be gcounter, pncounter, gset, 2pset, orset, lww, mvreg or rga");
    const int R = (int)bc_int(b, in, "replicas", 2, 1, 8); BcSpan O, v, M, x; if (b->err[0]) return 0; if (!bc_get(in, "ops", &O)) return bc_fail(b, "missing ops: [{r, op, value}, {merge:[from, to]}, ..]");
    BcCs *s = bc_alloc(b, sizeof *s * 8); BcCo *o = bc_alloc(b, sizeof *o * BC_CO); int no = 0, k = 0; char t[4000];
    for (const char *it = O.a; bc_next(O, &it, &v); k++) {
        if (bc_get(v, "merge", &M)) { BcSpan y; if (!bc_at(M, 0, &x) || !bc_at(M, 1, &y)) return bc_fail(b, "merge is [from, to]"); const int f = atoi(bc_txt(b, x)), g = atoi(bc_txt(b, y)); if (f < 0 || g < 0 || f >= R || g >= R) return bc_fail(b, "merge: replica out of range"); bc_crdt_join(&s[g], &s[f]); continue; }
        const int r = (int)bc_int(b, v, "r", 0, 0, R - 1); const char *op = bc_str(b, v, "op", ""), *val = bc_str(b, v, "value", ""); if (b->err[0]) return 0; BcCs *q = &s[r]; int l[BC_CO];
        const int inc = !strcmp(op, "inc"), dec = !strcmp(op, "dec"), add = !strcmp(op, "add"), rem = !strcmp(op, "remove"), set = !strcmp(op, "set"), ins = !strcmp(op, "insert"), del = !strcmp(op, "delete");
        if (ty <= CT_PN) { const long long by = bc_int(b, v, "value", 1, 0, 1ll << 40); if (!inc && !(dec && ty == CT_PN)) return bc_fail(b, "op %d: %s accepts inc%s", k, tn, ty == CT_PN ? " and dec" : " only (it never goes down)"); if (inc) q->p[r] += by; else q->n[r] += by; continue; }
        const int isset = ty == CT_GS || ty == CT_2P || ty == CT_OR, isreg = ty == CT_LWW || ty == CT_MV;
        if ((isset && !add && !(rem && ty != CT_GS)) || (isreg && !set) || (ty == CT_RGA && !ins && !del)) return bc_fail(b, "op %d: \"%.20s\" is not an operation of %s", k, op, tn);
        const int n = bc_crdt_live(ty, o, no, q, l);
        if (rem) { for (int i = 0; i < no; i++) if (bc_has(q->add, i) && !strcmp(o[i].v, val)) bc_set(q->rem, i); continue; }      /* remove so as marcas que esta replica ja viu */
        if (del) { const int i = (int)bc_int(b, v, "index", 0, 0, n - 1); if (b->err[0] || !n) return bc_fail(b, "nothing to delete"); bc_set(q->rem, l[i]); continue; }
        if (no == BC_CO) return bc_fail(b, "at most %d additions", BC_CO);
        BcCo *c = &o[no]; snprintf(c->v, 32, "%.31s", val); c->r = r; c->par = -1; c->ts = ty == CT_LWW ? bc_int(b, v, "ts", q->ts + 1, 0, 1ll << 60) : q->ts + 1; if (c->ts > q->ts) q->ts = c->ts;
        if (ty == CT_MV) for (int i = 0; i < no; i++) if (bc_has(q->add, i)) bc_set(q->rem, i);
        if (ins) { const int at = (int)bc_int(b, v, "index", n, 0, n); if (b->err[0]) return 0; if (at) c->par = l[at - 1]; }
        bc_set(q->add, no++);
    }
    for (int r = 0; r < R; r++) { bc_crdt_val(ty, o, no, &s[r], t, sizeof t); bc_p(b, "replica %d: %s\n", r, t); }
    /* convergencia: ordens diferentes, com repeticao, tem de dar o mesmo estado */
    BcCs a = {{0}}, c = {{0}}; for (int r = 0; r < R; r++) bc_crdt_join(&a, &s[r]); for (int r = R - 1; r >= 0; r--) { bc_crdt_join(&c, &s[r]); bc_crdt_join(&c, &s[r]); BcCs z = s[r]; bc_crdt_join(&z, &c); c = z; } bc_crdt_val(ty, o, no, &a, t, sizeof t); bc_p(b, "after merging all: %s\nsame result in another order and with repeated merges: %s", t, memcmp(&a, &c, sizeof a) ? "NO" : "yes"); return 1;
}
