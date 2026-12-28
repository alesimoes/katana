// ai: quatro jeitos de decidir, todos por dados. Nenhum conhece o jogo: perguntam por test(frase) e agem por act(frase).
// frase = "nome" ou "nome:valor"; "not " na frente nega. act devolve 0 falhou, 1 terminou, 2 em andamento.
Mech.ai = {
  ask: function (test, phrase) {
    if (phrase.slice(0, 4) === "not ") return !Mech.ai.ask(test, phrase.slice(4));
    var p = phrase.split(":");
    return test(p[0], p.length > 1 ? parseInt(p[1], 10) : 0);
  },
  all: function (test, list) { return list.every(function (c) { return Mech.ai.ask(test, c); }); },

  // maquina de estados: { start, states: { nome: { do: acao, to: [[condicao, estado], ...] } } }; m.at guarda o estado
  fsm: function (d, m, test, act) {
    if (!m.at) m.at = d.start;
    var to = d.states[m.at].to;
    for (var i = 0; i < to.length; i++)
      if (Mech.ai.ask(test, to[i][0])) { m.at = to[i][1]; break; }
    act(d.states[m.at].do);
    return m.at;
  },

  // arvore: ["sel", ...] ate um dar certo | ["seq", ...] todos em ordem | ["par", n, ...] n certos | ["not", x] | ["cool", passos, x] | ["wait", passos]
  // folha "frase?" pergunta, "frase" age. "sel" reavalia do comeco (o mais importante interrompe); "seq" continua de onde parou.
  tree: function (d, m, now, test, act) {
    if (!m.run) { m.run = {}; m.cool = {}; }
    var next = {}, visit = function (n, id) {
      var i, r;
      if (typeof n === "string") return n[n.length - 1] === "?" ? (Mech.ai.ask(test, n.slice(0, -1)) ? 1 : 0) : act(n);
      if (n[0] === "sel") {
        for (i = 1; i < n.length; i++) { r = visit(n[i], id + "." + i); if (r !== 0) return r; }
        return 0;
      }
      if (n[0] === "seq") {
        for (i = m.run[id] || 1; i < n.length; i++) {
          r = visit(n[i], id + "." + i);
          if (r === 2) next[id] = i;
          if (r !== 1) return r;
        }
        return 1;
      }
      if (n[0] === "par") {
        var good = 0, bad = 0;
        for (i = 2; i < n.length; i++) { r = visit(n[i], id + "." + i); if (r === 1) good++; else if (r === 0) bad++; }
        return good >= n[1] ? 1 : bad > n.length - 2 - n[1] ? 0 : 2;
      }
      if (n[0] === "not") { r = visit(n[1], id + ".1"); return r === 2 ? 2 : 1 - r; }
      if (n[0] === "cool") {
        if ((m.cool[id] || 0) > now) return 0;
        r = visit(n[2], id + ".2");
        if (r === 1) m.cool[id] = now + n[1];
        return r;
      }
      if (n[0] === "wait") {
        var end = m.run[id] || now + n[1];
        if (now >= end) return 1;
        next[id] = end;
        return 2;
      }
      return 0;
    };
    var out = visit(d, "r");
    m.run = next;                                                   // ramo que nao rodou neste passo esquece onde estava
    return out;
  },

  // utilidade: [{ do, base, of: [[medida, curva], ...] }]; medida de 0 a 100. curva: up, down, square, "over:50", "under:50"
  curve: function (v, kind) {
    var p = kind.split(":"), at = p.length > 1 ? parseInt(p[1], 10) : 0;
    v = Mech.clamp(v, 0, 100);
    return p[0] === "down" ? 100 - v : p[0] === "square" ? Mech.div(v * v, 100) : p[0] === "over" ? (v >= at ? 100 : 0) : p[0] === "under" ? (v <= at ? 100 : 0) : v;
  },
  scores: function (d, m, measure) {
    return d.map(function (o, i) {
      var s = o.base;
      o.of.forEach(function (f) { s = Mech.div(s * Mech.ai.curve(measure(f[0]), f[1]), 100); });
      return m.pick === i ? s + Mech.div(s, 8) : s;                 // o que ja faz ganha um pouco, para nao oscilar
    });
  },
  utility: function (d, m, measure, act) {
    var s = Mech.ai.scores(d, m, measure), best = -1;
    for (var i = 0; i < s.length; i++) if (s[i] > 0 && (best < 0 || s[i] > s[best])) best = i;
    m.pick = best;
    if (best >= 0) act(d[best].do);
    return best;
  },

  // GOAP: menor custo de acoes que leva dos fatos ao objetivo. actions: { nome: { cost, needs: { fato: valor }, makes: { fato: valor } } }
  holds: function (facts, want) { for (var k in want) if ((facts[k] || 0) !== want[k]) return false; return true; },
  plan: function (actions, facts, goal, limit) {
    var all = [{ f: facts, back: -1, by: "", cost: 0 }], heap = [[0, 0]], best = {}, seen = 0;
    while (heap.length > 0 && seen++ < limit) {
      var i = Mech.nav.pop(heap)[1], n = all[i], key = Mech.text(n.f);
      if (best[key] !== undefined && best[key] < n.cost) continue;
      if (Mech.ai.holds(n.f, goal)) { var out = []; while (all[i].back >= 0) { out.push(all[i].by); i = all[i].back; } return out.reverse(); }
      for (var a in actions) {
        if (!Mech.ai.holds(n.f, actions[a].needs)) continue;
        var f = Mech.clone(n.f), cost = n.cost + actions[a].cost;
        for (var k in actions[a].makes) f[k] = actions[a].makes[k];
        key = Mech.text(f);
        if (best[key] !== undefined && best[key] <= cost) continue;
        best[key] = cost;
        all.push({ f: f, back: i, by: a, cost: cost });
        Mech.nav.push(heap, [cost, all.length - 1]);
      }
    }
    return null;
  },
  // d = { facts: { fato: frase }, goals: [{ if: [frases], want }], actions }; refaz o plano a cada decisao, entao aceita surpresa
  goap: function (d, m, test, act) {
    var facts = {}, k;
    for (k in d.facts) facts[k] = Mech.ai.ask(test, d.facts[k]) ? 1 : 0;
    for (var i = 0; i < d.goals.length; i++) {
      if (!Mech.ai.all(test, d.goals[i].if) || Mech.ai.holds(facts, d.goals[i].want)) continue;
      var plan = Mech.ai.plan(d.actions, facts, d.goals[i].want, 400);
      if (plan === null || plan.length === 0) continue;
      m.plan = plan;
      act(plan[0]);
      return plan[0];
    }
    m.plan = [];
    return "";
  }
};
