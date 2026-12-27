"""Raft: eleicao, replicacao e confirmacao, como maquina de estados pura. Quem chama entrega as mensagens e os estouros de tempo
(sorteados). Um servidor real grava term, vote e log com fsync antes de responder. Sem snapshot nem mudanca de membros."""


class Raft:
    def __init__(self, me, n, send):
        """send(destino, mensagem): mensagem e um dict"""
        self.me, self.n, self.send = me, n, send
        self.term, self.vote, self.role = 0, None, "follower"
        self.log = [(0, None)]                             # (termo, comando); posicao 0 = sentinela
        self.commit, self.votes, self.next, self.match = 0, set(), [], []

    def _all(self, **m):
        for p in range(self.n):
            if p != self.me:
                self.send(p, dict(m, src=self.me, term=self.term))

    def election_timeout(self):
        if self.role == "leader":
            return
        self.role, self.term, self.vote, self.votes = "candidate", self.term + 1, self.me, {self.me}
        self._all(kind="vote_req", idx=len(self.log) - 1, idx_term=self.log[-1][0])

    def heartbeat(self):
        if self.role != "leader":
            return
        for p in range(self.n):
            if p != self.me:
                prev = self.next[p] - 1
                self.send(p, dict(kind="app_req", src=self.me, term=self.term, idx=prev, idx_term=self.log[prev][0],
                                  entries=self.log[prev + 1:], commit=self.commit))

    def propose(self, cmd):
        """indice do comando, ou None se nao e o lider; vale so quando commit alcanca o indice"""
        if self.role != "leader":
            return None
        self.log.append((self.term, cmd)); self.match[self.me] = len(self.log) - 1
        return len(self.log) - 1

    def receive(self, m):
        if m["term"] > self.term:
            self.term, self.vote, self.role = m["term"], None, "follower"
        now, src, last = m["term"] == self.term, m["src"], len(self.log) - 1
        if m["kind"] == "vote_req":
            fresh = (m["idx_term"], m["idx"]) >= (self.log[-1][0], last)     # registro ao menos tao atual
            ok = now and fresh and self.vote in (None, src)
            if ok:
                self.vote = src
            self.send(src, dict(kind="vote_rep", src=self.me, term=self.term, ok=ok))
        elif m["kind"] == "vote_rep":
            if self.role == "candidate" and now and m["ok"]:
                self.votes.add(src)
                if len(self.votes) > self.n // 2:
                    self.role, self.next, self.match = "leader", [last + 1] * self.n, [0] * self.n
                    self.match[self.me] = last; self.heartbeat()
        elif m["kind"] == "app_req":
            ok, idx = False, 0
            if now:
                self.role, prev = "follower", m["idx"]
                if prev <= last and self.log[prev][0] == m["idx_term"]:
                    for i, e in enumerate(m["entries"], prev + 1):           # corta so onde ha conflito
                        if i >= len(self.log) or self.log[i][0] != e[0]:
                            del self.log[i:]; self.log.append(e)
                    ok, idx = True, prev + len(m["entries"])
                    self.commit = max(self.commit, min(m["commit"], idx))
                else:
                    idx = min(last, prev - 1)                                # sugestao de recuo
            self.send(src, dict(kind="app_rep", src=self.me, term=self.term, ok=ok, idx=idx))
        elif self.role == "leader" and now:
            if not m["ok"]:
                self.next[src] = max(self.match[src] + 1, min(self.next[src], m["idx"] + 1)); return
            self.match[src] = max(self.match[src], m["idx"]); self.next[src] = self.match[src] + 1
            best = sorted(self.match)[(self.n - 1) // 2]                     # maior indice presente numa maioria
            if best > self.commit and self.log[best][0] == self.term:        # so conta entradas do termo atual
                self.commit = best


# --- tests ---
if __name__ == "__main__":
    import random
    for seed in range(12):
        r, box, cut, loss, chosen, leaders = random.Random(seed), [], None, .1, {}, {}

        def sender(me):
            def send(to, m):
                if cut in (me, to):
                    return
                for _ in range((r.random() >= loss) + (r.random() < loss)):  # perde ou repete
                    box.append((to, m))
            return send
        s = [Raft(i, 5, sender(i)) for i in range(5)]

        def check():
            for x in s:
                if x.role == "leader":
                    assert leaders.setdefault(x.term, x.me) == x.me          # um lider por termo
                for i in range(1, x.commit + 1):
                    assert chosen.setdefault(i, x.log[i][1]) == x.log[i][1]  # confirmado nunca muda

        def deliver():
            to, m = box.pop(r.randrange(len(box))); s[to].receive(m)
        for step in range(3000):
            a, x = r.random(), r.choice(s)
            if a < .01: x.election_timeout()
            elif a < .12: x.heartbeat()
            elif a < .15: x.propose(step)
            elif box: deliver()
            if step % 500 == 499: cut = r.choice([None, 0, 1, 2, 3, 4])
            check()
        cut, loss, lead = None, 0, None; box.clear()
        for k in range(20):
            s[k % 5].election_timeout()
            while box: deliver()
            top = max(x.term for x in s); lead = next((x for x in s if x.role == "leader" and x.term == top), None)
            if lead: break
        at = lead.propose("fim")
        for _ in range(60):
            lead.heartbeat()
            while box: deliver()
        check(); assert all(x.commit == at and x.log == lead.log for x in s)
