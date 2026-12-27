/* Raft: eleicao de lider, replicacao e confirmacao do registro, como maquina de estados pura: quem chama entrega as
 * mensagens e os estouros de tempo (sorteados, para nao empatar eleicoes). Antes de responder, um servidor real grava
 * term, vote e log em disco com fsync. Sem compactacao (snapshot) nem mudanca de membros. */
#include <string.h>

#define RF_N 5
#define RF_LOG 128
typedef enum { RF_FOLLOWER, RF_CANDIDATE, RF_LEADER } RfRole;
typedef struct { int term, cmd; } RfEnt;
typedef struct {
    int id, term, vote, votes; RfRole role;               /* vote = -1: nenhum; votes = mapa de bits */
    RfEnt log[RF_LOG]; int len, commit;                   /* log[1..len]; log[0] e a sentinela de termo 0 */
    int next[RF_N], match[RF_N];                          /* so no lider */
} Raft;
typedef enum { RF_VOTE_REQ, RF_VOTE_REP, RF_APP_REQ, RF_APP_REP } RfKind;
typedef struct { RfKind kind; int from, to, term, idx, idx_term, commit, ok, n; RfEnt e[RF_LOG]; } RfMsg;
typedef void (*RfSend)(void *net, const RfMsg *m);

void rf_init(Raft *r, int id) { memset(r, 0, sizeof *r); r->id = id; r->vote = -1; }
static void rf_step_down(Raft *r, int term) { if (term > r->term) { r->term = term; r->vote = -1; } r->role = RF_FOLLOWER; }
/* estouro do tempo de eleicao em quem nao e lider */
void rf_election(Raft *r, RfSend send, void *net) {
    if (r->role == RF_LEADER) return;
    r->role = RF_CANDIDATE; r->term++; r->vote = r->id; r->votes = 1 << r->id;
    RfMsg m = {.kind = RF_VOTE_REQ, .from = r->id, .term = r->term, .idx = r->len, .idx_term = r->log[r->len].term};
    for (m.to = 0; m.to < RF_N; m.to++) if (m.to != r->id) send(net, &m);
}
/* batimento do lider: leva o que falta a cada seguidor */
void rf_heartbeat(Raft *r, RfSend send, void *net) {
    if (r->role != RF_LEADER) return;
    for (int p = 0; p < RF_N; p++) {
        if (p == r->id) continue;
        int prev = r->next[p] - 1;
        RfMsg m = {.kind = RF_APP_REQ, .from = r->id, .to = p, .term = r->term, .idx = prev, .idx_term = r->log[prev].term, .commit = r->commit, .n = r->len - prev};
        memcpy(m.e, r->log + prev + 1, sizeof(RfEnt) * (size_t)m.n);
        send(net, &m);
    }
}
/* comando do cliente: so o lider aceita; confirmado apenas quando commit alcanca o indice devolvido (0 = recusado) */
int rf_propose(Raft *r, int cmd) {
    if (r->role != RF_LEADER || r->len + 1 >= RF_LOG) return 0;
    r->log[++r->len] = (RfEnt){r->term, cmd}; r->match[r->id] = r->len; return r->len;
}
void rf_receive(Raft *r, const RfMsg *m, RfSend send, void *net) {
    if (m->term > r->term) rf_step_down(r, m->term);
    RfMsg a = {.from = r->id, .to = m->from, .term = r->term};
    switch (m->kind) {
    case RF_VOTE_REQ: {       /* so vota em quem tem registro ao menos tao atual */
        int lt = r->log[r->len].term, fresh = m->idx_term > lt || (m->idx_term == lt && m->idx >= r->len);
        a.kind = RF_VOTE_REP; a.ok = m->term == r->term && fresh && (r->vote < 0 || r->vote == m->from);
        if (a.ok) r->vote = m->from;
        send(net, &a); break; }
    case RF_VOTE_REP:
        if (r->role != RF_CANDIDATE || m->term != r->term || !m->ok) break;
        r->votes |= 1 << m->from;
        if (__builtin_popcount((unsigned)r->votes) > RF_N / 2) {
            r->role = RF_LEADER;
            for (int p = 0; p < RF_N; p++) { r->next[p] = r->len + 1; r->match[p] = 0; }
            r->match[r->id] = r->len; rf_heartbeat(r, send, net);
        }
        break;
    case RF_APP_REQ:
        a.kind = RF_APP_REP;
        if (m->term == r->term) {
            rf_step_down(r, m->term);
            if (m->idx <= r->len && r->log[m->idx].term == m->idx_term) {
                for (int i = 0; i < m->n; i++) {          /* corta so onde ha conflito: mensagem velha nao apaga entradas */
                    int at = m->idx + 1 + i;
                    if (at <= r->len && r->log[at].term == m->e[i].term) continue;
                    r->log[at] = m->e[i]; r->len = at;
                }
                a.ok = 1; a.idx = m->idx + m->n;
                int c = m->commit < a.idx ? m->commit : a.idx; if (c > r->commit) r->commit = c;
            } else a.idx = r->len < m->idx - 1 ? r->len : m->idx - 1;       /* sugestao de recuo */
        }
        send(net, &a); break;
    case RF_APP_REP:
        if (r->role != RF_LEADER || m->term != r->term) break;
        if (!m->ok) { int nx = m->idx + 1; if (nx <= r->match[m->from]) nx = r->match[m->from] + 1; if (nx < r->next[m->from]) r->next[m->from] = nx; break; }
        if (m->idx > r->match[m->from]) r->match[m->from] = m->idx;
        r->next[m->from] = r->match[m->from] + 1;
        for (int i = r->len; i > r->commit && r->log[i].term == r->term; i--) {   /* so entradas do termo atual por contagem */
            int c = 0; for (int p = 0; p < RF_N; p++) c += r->match[p] >= i;
            if (c > RF_N / 2) { r->commit = i; break; }
        }
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
/* rede que perde, repete e reordena mensagens; a cada passo confere a seguranca */
#define CAP 512
static RfMsg box[CAP]; static int nbox; static unsigned seed; static Raft s[RF_N]; static int cut = -1, loss = 10;
static unsigned rnd(unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; }
static void put(void *u, const RfMsg *m) {
    (void)u; if (m->from == cut || m->to == cut || (int)rnd(100) < loss) return;
    if (nbox < CAP) box[nbox++] = *m;
    if ((int)rnd(100) < loss && nbox < CAP) box[nbox++] = *m;
}
static void deliver(void) { int i = (int)rnd((unsigned)nbox); static RfMsg m; m = box[i]; box[i] = box[--nbox]; rf_receive(&s[m.to], &m, put, NULL); }
static int chosen[RF_LOG], leader_of[4000];
static void check(void) {
    for (int i = 0; i < RF_N; i++) {
        if (s[i].role == RF_LEADER) { assert(s[i].term < 4000 && (!leader_of[s[i].term] || leader_of[s[i].term] == i + 1)); leader_of[s[i].term] = i + 1; }
        for (int k = 1; k <= s[i].commit; k++) { if (!chosen[k]) chosen[k] = s[i].log[k].cmd; assert(chosen[k] == s[i].log[k].cmd); }
    }
}
int main(void) {
    int total = 0;
    for (int round = 1; round <= 20; round++) {
        seed = (unsigned)round * 77; nbox = 0; cut = -1; loss = 10; int cmd = 0;
        memset(chosen, 0, sizeof chosen); memset(leader_of, 0, sizeof leader_of);
        for (int i = 0; i < RF_N; i++) rf_init(&s[i], i);
        for (int step = 0; step < 6000; step++) {
            unsigned a = rnd(100); int i = (int)rnd(RF_N);
            if (a < 1) rf_election(&s[i], put, NULL);
            else if (a < 12) rf_heartbeat(&s[i], put, NULL);
            else if (a < 15) rf_propose(&s[i], ++cmd);
            else if (nbox) deliver();
            if (step % 1000 == 999) cut = (int)rnd(RF_N + 1) - 1;
            check();
        }
        cut = -1; loss = 0; nbox = 0;             /* rede curada: todos convergem */
        int lead = -1;
        for (int k = 0; k < 20 && lead < 0; k++) { rf_election(&s[k % RF_N], put, NULL); while (nbox) deliver(); int top = 0; for (int i = 0; i < RF_N; i++) if (s[i].term > top) top = s[i].term; for (int i = 0; i < RF_N; i++) if (s[i].role == RF_LEADER && s[i].term == top) lead = i; }
        assert(lead >= 0); int at = rf_propose(&s[lead], 9999);
        for (int k = 0; k < 200; k++) { rf_heartbeat(&s[lead], put, NULL); while (nbox) deliver(); }
        check();
        if (at) for (int i = 0; i < RF_N; i++) assert(s[i].commit == at && s[i].log[at].cmd == 9999);
        total += s[lead].commit;
    }
    assert(total > 200); puts("ok"); return 0;
}
