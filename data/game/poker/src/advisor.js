// Conselho para o lugar da vez: equidade contra as faixas estimadas, preco do pote, valor esperado de cada jogada e tamanho.
// E uma conta de uma rodada com aproximacoes declaradas (docs/games.md), nao uma solucao de equilibrio.
var Poker = typeof Poker === "undefined" ? {} : Poker;

// info: { reads: por nome, ranges: por lugar, rng }. So usa informacao publica e as cartas do proprio lugar
Poker.advise = function (t, info, iters) {
  var l = Poker.legal(t), me = t.seats[l.seat], board = t.hand.board, rivals = [];
  t.seats.forEach(function (s, j) { if (j !== l.seat && Poker.live(s)) rivals.push(j); });
  var faced = rivals.map(function (j) { return info.ranges[j]; });
  var eq = Poker.equity(me.hole, board, faced, iters || Math.round(6000 / (1 + rivals.length * 0.6)), info.rng);
  var order = Poker.fromButton(t).filter(function (j) { return Poker.canAct(t.seats[j]); }), last = order[order.length - 1] === l.seat;
  // parte da equidade que se realiza: menos fora de posicao e com ruas pela frente
  var real = function (put) { return board.length === 5 || put >= me.stack ? 1 : (board.length ? 0.95 : 0.88) - (last ? 0 : 0.07); };
  var worth = function (e, k) { return Math.min(1, e * k); };

  var a = { seat: l.seat, legal: l, win: eq.win, tie: eq.tie, equity: eq.equity, error: eq.error, odds: Poker.potOdds(l.pot, l.toCall), pot: l.pot, rivals: rivals.length,
    position: Poker.position(t, l.seat), last: last, spr: me.stack / Math.max(1, l.pot), options: [] };

  a.passive = l.canCheck ? worth(eq.equity, real(0)) * l.pot : Poker.evCall(l.pot, l.toCall, worth(eq.equity, real(l.toCall)));

  // faixa e chance de desistir de cada adversario diante de um aumento
  var cap = Math.max.apply(null, rivals.map(function (j) { return t.seats[j].bet + t.seats[j].stack; }));
  var spot = board.length ? "vsbet" : t.hand.log.some(function (e) { return e.type === "raise"; }) ? "vsthree" : "vsraise";
  // equidade contra quem paga: so as melhores maos dele, na fracao que a chance de desistir deixa
  var paid = {};
  var againstCaller = function (j, folds) {
    var k = j + ":" + Math.round(folds * 50);
    if (paid[k] === undefined) paid[k] = Poker.equity(me.hole, board, [Poker.updateRange(new Float32Array(info.ranges[j]), board, "call", { raise: 0, call: 1 - folds })], 2000, info.rng).equity;
    return paid[k];
  };
  a.raiseValue = function (to) {
    var put = Math.min(to, Math.max(cap, t.currentBet)) - me.bet, folds = 1, caller = -1, least = 2;
    rivals.forEach(function (j) {
      var s = t.seats[j], owe = Math.min(to - s.bet, s.stack), f = s.allin ? 0 : Poker.foldChance(Poker.rates(info.reads[s.name], spot).fold, spot, owe / (l.pot + put + owe));
      folds *= f; if (f < least) { least = f; caller = j; }
    });
    var e = againstCaller(caller, least), c = t.seats[caller], add = Math.min(to - c.bet, c.stack);
    return { to: to, folds: folds, called: e, value: folds * l.pot + (1 - folds) * (worth(e, real(put)) * (l.pot + put + add) - put) };
  };

  if (!l.canCheck) a.options.push({ type: "fold", value: 0 });
  a.options.push({ type: l.canCheck ? "check" : "call", value: a.passive });
  if (l.canRaise) {
    var tos = board.length ? [0.33, 0.5, 0.75, 1].map(function (f) { return Poker.sizeTo(t, l, f); }) : [t.currentBet > t.bb ? 2.6 : 2.2, 3, 4].map(function (k) { return Math.max(l.minTo, Math.min(l.maxTo, Math.round(k * t.currentBet))); });
    if (a.spr < 2.5 || me.stack < 14 * t.bb) tos.push(l.maxTo);
    tos.filter(function (x, i) { return tos.indexOf(x) === i; }).forEach(function (to) { var v = a.raiseValue(to); a.options.push({ type: "raise", to: to, value: v.value, folds: v.folds, called: v.called }); });
  }
  a.best = a.options.reduce(function (x, y) { return y.value > x.value ? y : x; });
  a.reason = Poker.reason(a);
  return a;
};

Poker.percent = function (x) { return Math.round(x * 100) + "%"; };
Poker.reason = function (a) {
  var e = Poker.percent(a.equity), o = Poker.percent(a.odds), b = a.best;
  if (b.type === "fold") return "Pagar pede " + o + " de equidade e a estimada é " + e + ", com ruas ainda por jogar.";
  if (b.type === "call") return "A equidade (" + e + ") cobre o preço do pote (" + o + ")" + (a.legal.canRaise ? " e aumentar rende menos." : ".");
  if (b.type === "check") return "Apostar rende menos que ver a próxima carta de graça com " + e + ".";
  return b.called >= 0.5 ? "Por valor: quem paga ainda perde mais vezes (" + Poker.percent(b.called) + " para você quando pagam)." : "Por pressão: todos largam em cerca de " + Poker.percent(b.folds) + " das vezes; quando pagam, você tem " + Poker.percent(b.called) + ".";
};

// valor da jogada feita, na mesma conta do conselho, e o que ela deixou na mesa
Poker.judge = function (a, action) {
  var v = action.type === "raise" ? a.raiseValue(Math.floor(action.to)).value : action.type === "fold" ? 0 : a.passive;
  return { value: v, best: a.best.value, loss: Math.max(0, a.best.value - v) };
};
