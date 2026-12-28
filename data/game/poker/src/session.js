// Uma sessao: mesa, bots, leituras e revisao. Anda um passo por vez; a tela so mostra o que aconteceu. Sem DOM nem relogio.
var Poker = typeof Poker === "undefined" ? {} : Poker;

// fichas, blinds e ritmo de cada modo; no torneio cada nivel e [small blind, big blind, ante]
Poker.MODES = {
  cash: { stack: 1000, sb: 5, bb: 10 },
  tourney: { stack: 1500, handsPerLevel: 8, levels: [[10, 20, 0], [15, 30, 0], [25, 50, 5], [50, 100, 10], [75, 150, 15], [100, 200, 25], [150, 300, 40], [250, 500, 60], [400, 800, 100], [600, 1200, 150], [1000, 2000, 250]] }
};

// opts: seed, mode, seats (2 a 9), styles (por nome), reads (guardadas de outras sessoes), human (-1 = so bots)
Poker.createSession = function (opts) {
  var mode = Poker.MODES[opts.mode || "cash"], human = opts.human === undefined ? 0 : opts.human, names = Poker.BOT_NAMES.slice(), seats = [], i, j, x;
  var g = { rng: { seed: opts.seed ^ 0x5bd1e995 }, brain: { seed: opts.seed ^ 0x1b873593 }, bots: {}, reads: opts.reads || {}, ranges: [], checks: [], review: [], waiting: null, advice: null, story: [] };
  for (i = names.length - 1; i > 0; i--) { j = Math.floor(Poker.random(g.rng) * (i + 1)); x = names[i]; names[i] = names[j]; names[j] = x; }
  for (i = 0; i < opts.seats; i++) seats.push(i === human ? "Você" : names.pop());
  g.styles = opts.styles || Poker.drawStyles(g.rng);
  seats.forEach(function (n, k) {
    if (k === human) return;
    g.bots[n] = Poker.createBot(n, g.styles[n]);
    if (!g.reads[n]) g.reads[n] = Poker.createRead(n);
  });
  g.known = seats.filter(function (n, k) { return k !== human && g.reads[n].hands > 0; });
  g.table = Poker.createTable({ seed: opts.seed, mode: opts.mode, names: seats, stack: mode.stack, sb: mode.sb, bb: mode.bb, levels: mode.levels, handsPerLevel: mode.handsPerLevel, human: human });
  return g;
};

// cada nome recebe um estilo; a pessoa nao ve qual
Poker.drawStyles = function (r) {
  var k = Object.keys(Poker.STYLES), o = {};
  Poker.BOT_NAMES.forEach(function (n) { o[n] = k.splice(Math.floor(Poker.random(r) * k.length), 1)[0]; });
  return o;
};

Poker.newHand = function (g) {
  var t = g.table;
  if (t.mode === "cash") t.seats.forEach(function (s, j) { if (j !== t.human && s.stack < t.bb * 20) Poker.rebuy(t, j); });
  Poker.startHand(t);
  g.checks = []; g.review = [];
  var known = t.human >= 0 && t.seats[t.human].dealt ? t.seats[t.human].hole : [];
  g.ranges = t.seats.map(function (s, j) { return s.dealt && j !== t.human ? Poker.createRange(known) : null; });
  Poker.afterAct(g);
};

// antes de cada decisao: previsao se e um bot, conselho se e a pessoa
Poker.prepare = function (g) {
  var t = g.table; g.waiting = null; g.advice = null;
  if (t.phase !== "bet") return;
  if (t.toAct === t.human) g.advice = Poker.advise(t, g);
  else g.waiting = Poker.foresee(t, g.reads[t.seats[t.toAct].name]);
};

// um passo que nao depende da pessoa: bot age, carta abre. null = espera a pessoa, ou a mao acabou
Poker.stepSession = function (g) {
  var t = g.table;
  if (t.phase === "deal") {
    Poker.advance(t);
    g.ranges.forEach(function (w) { if (w) Poker.removeCards(w, t.hand.board); });
    Poker.afterAct(g);
    return { type: "board" };
  }
  if (t.phase !== "bet" || t.toAct === t.human) return null;
  var s = t.seats[t.toAct], read = g.reads[s.name], seen = g.waiting, board = t.hand.board, rates = Poker.rates(read, seen.withRead.spot);
  var e = Poker.act(t, Poker.decide(t, g.bots[s.name], g.brain)), check = Poker.settle(read, seen, e);
  g.checks.push(check);
  Poker.updateRange(g.ranges[e.seat], board, e.type, rates);
  Poker.afterAct(g);
  return { type: "act", event: e, check: check };
};

Poker.humanAct = function (g, action) {
  var t = g.table, a = g.advice;
  if (!a || t.toAct !== t.human) return null;
  var j = Poker.judge(a, action);
  var note = { street: t.hand.street, board: t.hand.board, hole: t.seats[t.human].hole, position: a.position, pot: a.pot, toCall: a.legal.toCall, equity: a.equity, odds: a.odds, rivals: a.rivals, best: a.best, reason: a.reason, value: j.value, loss: j.loss };
  note.action = Poker.act(t, action); g.review.push(note);
  Poker.afterAct(g);
  return { type: "act", event: note.action };
};

Poker.afterAct = function (g) { if (g.table.phase === "done") Poker.closeHand(g); Poker.prepare(g); };

Poker.closeHand = function (g) {
  var t = g.table, h = t.hand;
  Poker.learnHand(g.reads, t);
  h.results.forEach(function (r) { var b = g.bots[t.seats[r.seat].name]; if (b) Poker.afterHand(b, r.net, t.bb); });
  g.story.push({ hand: h, checks: g.checks, review: g.review, names: t.seats.map(function (s) { return s.name; }), human: t.human });
  if (g.story.length > 200) g.story.shift();
};
