#!/usr/bin/env python3
# Replay offline do rascunhador da geracao por verificacao em K posicoes (etapa 0 de docs/qwen4-generation-speedup-plan.md).
# Sem modelo: le os ids do prompt e os ids gerados num run simples (temperatura 0, rascunho desligado) e simula
#  - o rascunhador de 4.1 (trigrama, casamento mais longo para tras ate 64, empate no mais recente, cursor de copia);
#  - a politica de 4.2 (taxa movel por faixa de casamento, K que maximiza servidos / custo, so acima de 1,05);
#  - o custo C(K) em tokens simples, dado na linha de comando (medido na etapa 0).
# Uso: replay.py --cost 2:1.2,3:1.5,4:1.8,6:2.6,8:3.4 [--miss 0.1] nome:prompt.ids:gen.ids ...
# Saida: por texto, aceite por faixa e por posicao no rascunho (K fixo), tokens servidos por rascunho, ganho previsto.
import sys, argparse
from collections import defaultdict

BUCKETS = [(3, 3), (4, 7), (8, 15), (16, 10**9)]
def bucket(n):
    for i, (a, b) in enumerate(BUCKETS):
        if a <= n <= b: return i
    return 0
BNAME = ['3', '4-7', '8-15', '16+']

def rd(p):
    return [int(x) for x in open(p).read().split()]

class Index:
    """trigrama -> posicoes onde termina (indice do ultimo token do trigrama)"""
    def __init__(self):
        self.h = []; self.tri = defaultdict(list)
    def push(self, t):
        self.h.append(t); n = len(self.h)
        if n >= 3: self.tri[(self.h[-3], self.h[-2], self.h[-1])].append(n - 1)
    def find(self):
        """fonte do rascunho: (posicao do proximo token na historia, comprimento do casamento) ou None"""
        h = self.h; n = len(h)
        if n < 4: return None
        best = None
        for e in self.tri.get((h[-3], h[-2], h[-1]), ()):
            if e >= n - 1: continue
            m = 3
            while m < 64 and e - m >= 0 and h[e - m] == h[n - 1 - m]: m += 1
            if best is None or m >= best[1]: best = (e + 1, m)      # empate: o mais recente (lista em ordem crescente)
        return best

def lookahead(h, src, k):
    return h[src:src + k]

def sim_fixed(prompt, gen, K):
    """K fixo: sempre rascunha K-1 tokens quando ha fonte; aceite por posicao do rascunho e por faixa"""
    ix = Index()
    for t in prompt: ix.push(t)
    i = 0; passes = 0; served = 0
    pos_try = [0] * K; pos_ok = [0] * K
    b_try = [0] * 4; b_ok = [0] * 4      # por token rascunhado
    cursor = None; dpass = [0, 0]      # passadas com rascunho, com erro
    # o primeiro gerado sai do prompt; a partir dai cada passo conhece gen[i] e quer gen[i+1]
    ix.push(gen[0]); i = 1
    while i < len(gen):
        src = None; ml = 0
        if cursor is not None: src, ml = cursor
        else:
            f = ix.find()
            if f: src, ml = f
        d = lookahead(ix.h, src, K - 1) if src is not None else []
        a = 0
        while a < len(d) and i + a < len(gen) and d[a] == gen[i + a]: a += 1
        for j in range(len(d)):
            if j > a: break
            pos_try[j + 1] += 1; pos_ok[j + 1] += j < a
            b_try[bucket(ml)] += 1; b_ok[bucket(ml)] += j < a
        n = min(a + 1, len(gen) - i)
        for t in gen[i:i + n]: ix.push(t)
        passes += 1; served += n
        if d: dpass[0] += 1; dpass[1] += a < len(d)
        cursor = (src + a + 1, ml + a + 1) if (d and a == len(d) and src + a + 1 < len(ix.h) - 1) else None
        i += n
    return pos_try, pos_ok, b_try, b_ok, passes, served, dpass

def sim_policy(prompt, gen, cost, miss, learned=None):
    """politica de 4.2 com o custo medido; devolve (custo em tokens simples, tokens, passadas por K, servidos por rascunho)"""
    ix = Index()
    for t in prompt: ix.push(t)
    p = [0.5, 0.7, 0.8, 0.9]           # taxa movel por faixa (inicio do plano)
    Ks = sorted(cost)
    ix.push(gen[0]); i = 1
    total = 1.0; served_d = 0; byK = defaultdict(int); cursor = None
    bad = 0; hist = []; off_until = -1; off_len = 16
    while i < len(gen):
        src = None; ml = 0
        if cursor is not None: src, ml = cursor
        else:
            f = ix.find()
            if f: src, ml = f
        K = 1; d = []
        if src is not None and i > off_until:
            avail = len(ix.h) - src
            b = bucket(ml); pb = p[b]; best = 1.0 / 1.0; bk = 1
            for k in Ks:
                if k - 1 > avail: continue
                exp = sum(pb ** j for j in range(k))
                r = exp / (cost[k] + miss * (1 - pb ** (k - 1)))
                if r > best * 1.05 and r > best: best = r; bk = k
            K = bk
            if K > 1: d = lookahead(ix.h, src, K - 1)
        elif learned is not None and i > off_until:
            t = learned(ix.h)
            if t is not None and 2 in cost: K = 2; d = [t]; ml = 0
        a = 0
        while a < len(d) and i + a < len(gen) and d[a] == gen[i + a]: a += 1
        if d and src is not None:
            b = bucket(ml)
            for j in range(min(a + 1, len(d))): p[b] = 0.9 * p[b] + 0.1 * (1.0 if j < a else 0.0)
        n = min(a + 1, len(gen) - i)
        c = 1.0 if K == 1 else cost[K] + (miss if a < len(d) else 0.0)
        total += c; byK[K] += 1; served_d += n - 1
        # seguranca de 4.2: pior que o simples nos ultimos 32 tokens -> sem rascunho por 16, dobrando
        hist.append((c, n))
        if len(hist) > 64: hist.pop(0)
        if K > 1:
            sc = sum(x for x, _ in hist[-32:]); sn = sum(y for _, y in hist[-32:])
            if sn >= 32 and sc > sn: off_until = i + off_len; off_len = min(1024, off_len * 2)
        for t in gen[i:i + n]: ix.push(t)
        cursor = (src + a + 1, ml + a + 1) if (d and src is not None and a == len(d)) else None
        i += n
    return total, len(gen), dict(byK), served_d

def make_learned(streams, minc=2, conf=0.6):
    """tabela de 4.4: contexto de 3 tokens -> proximo mais frequente, aprendida de outros textos"""
    cnt = defaultdict(lambda: defaultdict(int))
    for s in streams:
        for j in range(3, len(s)): cnt[(s[j - 3], s[j - 2], s[j - 1])][s[j]] += 1
    def f(h):
        if len(h) < 3: return None
        c = cnt.get((h[-3], h[-2], h[-1]))
        if not c: return None
        t, n = max(c.items(), key=lambda x: x[1]); tot = sum(c.values())
        return t if n >= minc and n / tot >= conf else None
    return f

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--cost', required=True, help='K:C(K),... em tokens simples')
    ap.add_argument('--miss', type=float, default=0.1)
    ap.add_argument('--fixed', default='2,4,8')
    ap.add_argument('texts', nargs='+')
    a = ap.parse_args()
    cost = {int(k): float(v) for k, v in (x.split(':') for x in a.cost.split(','))}
    data = []
    for t in a.texts:
        nm, pp, gp = t.split(':')
        data.append((nm, rd(pp), rd(gp)))
    for nm, pr, gn in data:
        print(f'== {nm}: prompt {len(pr)} tokens, gerados {len(gn)}')
        for K in [int(x) for x in a.fixed.split(',')]:
            pt, po, bt, bo, ps, sv, dp = sim_fixed(pr, gn, K)
            fc = (ps - dp[0]) + dp[0] * cost.get(K, 1.0) + dp[1] * a.miss + 1
            pos = ' '.join(f'd{j}:{po[j]}/{pt[j]}={100*po[j]/max(1,pt[j]):.0f}%' for j in range(1, K))
            bk = ' '.join(f'[{BNAME[b]}] {bo[b]}/{bt[b]}={100*bo[b]/max(1,bt[b]):.0f}%' for b in range(4) if bt[b])
            print(f'  K={K} fixo: {ps} passadas, {sv} servidos ({sv/max(1,ps):.2f}/passada), ganho com K fixo {(sv+1)/fc:.2f}x | por posicao {pos} | por faixa {bk}')
        tot, n, byK, sd = sim_policy(pr, gn, cost, a.miss)
        others = [s for m, p2, g2 in data if m != nm for s in (p2, g2)]
        tot2, _, byK2, sd2 = sim_policy(pr, gn, cost, a.miss, make_learned(others))
        print(f'  politica 4.2: custo {tot:.1f} tokens simples para {n} tokens -> ganho previsto {n/tot:.2f}x; servidos por rascunho {sd} ({100*sd/n:.0f}%); passadas por K {dict(sorted(byK.items()))}')
        print(f'  + tabela aprendida (4.4, de outros {len(data)-1} textos): ganho {n/tot2:.2f}x; servidos por rascunho {sd2}; passadas por K {dict(sorted(byK2.items()))}')

if __name__ == '__main__':
    main()
