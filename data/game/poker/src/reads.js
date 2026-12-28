// O que se aprende de um jogador so olhando a mesa: contagens por situacao, perfil, previsao da proxima acao e conferencia.
// Nada aqui le as cartas fechadas nem a tabela de estilos dos bots.
var Poker = typeof Poker === "undefined" ? {} : Poker;

// situacao -> o que um jogador medio faz nela (peso inicial das contagens)
Poker.SPOTS = {
  open:    { label: "abrir o pote",             prior: { fold: 0.62, check: 0, call: 0.13, raise: 0.25 } },
  option:  { label: "big blind sem aumento",    prior: { fold: 0, check: 0.8, call: 0, raise: 0.2 } },
  vsraise: { label: "contra um aumento",        prior: { fold: 0.68, check: 0, call: 0.24, raise: 0.08 } },
  vsthree: { label: "contra um reaumento",      prior: { fold: 0.6, check: 0, call: 0.3, raise: 0.1 } },
  free:    { label: "sem aposta na frente",     prior: { fold: 0, check: 0.62, call: 0, raise: 0.38 } },
  vsbet:   { label: "contra uma aposta",        prior: { fold: 0.45, check: 0, call: 0.43, raise: 0.12 } }
};
Poker.PRIOR_WEIGHT = 5;        // quantas observacoes vale o jogador medio

Poker.createRead = function (name) {
  var r = { name: name, hands: 0, vpip: 0, pfr: 0, three: 0, threeChances: 0, bets: 0, calls: 0, folds: 0, showdowns: 0, sawFlop: 0, wonShow: 0, sizeSum: 0, sizeN: 0, tested: 0, hits: 0, brier: 0, plainHits: 0, plainBrier: 0, spots: {} };
  for (var k in Poker.SPOTS) r.spots[k] = { fold: 0, check: 0, call: 0, raise: 0 };
  return r;
};

Poker.spotOf = function (t, l) {
  if (t.hand.street > 0) return l.canCheck ? "free" : "vsbet";
  var raises = t.hand.log.filter(function (e) { return e.type === "raise"; }).length;
  return raises > 1 ? "vsthree" : raises === 1 ? "vsraise" : l.canCheck ? "option" : "open";
};

// soma as contagens de um jogador com o jogador medio; read nulo = so o medio
Poker.rates = function (read, spot) {
  var prior = Poker.SPOTS[spot].prior, c = read ? read.spots[spot] : null, w = Poker.PRIOR_WEIGHT, n = w, o = {}, k;
  if (c) for (k in c) n += c[k];
  for (k in prior) o[k] = ((c ? c[k] : 0) + prior[k] * w) / n;
  return o;
};

// taxa de desistencia corrigida pelo preco: aposta maior que a comum faz desistir mais
Poker.foldChance = function (rate, spot, price) {
  var odds = rate / (1 - rate) * Math.exp(3.5 * (price - (spot === "vsbet" ? 0.28 : 0.32)));
  return odds / (1 + odds);
};

// previsao para o lugar da vez: chances que somam 1, a acao mais provavel e o tamanho esperado
Poker.predict = function (t, read, l) {
  l = l || Poker.legal(t);
  var spot = Poker.spotOf(t, l), o = Poker.rates(read, spot), k, sum = 0;
  if (spot === "vsbet" || spot === "vsraise" || spot === "vsthree") {      // preco pior que o comum: desiste mais
    var f0 = o.fold; o.fold = Poker.foldChance(f0, spot, l.toCall / (l.pot + l.toCall));
    var keep = (1 - o.fold) / (1 - f0); o.call *= keep; o.raise *= keep;
  }
  if (spot === "open") { var f = Poker.seatFactor(t, l.seat); o.raise *= f; o.call *= f; }
  if (!l.canRaise) { o[l.canCheck ? "check" : "call"] += o.raise; o.raise = 0; }
  if (l.canCheck) { o.check += o.fold + o.call; o.fold = 0; o.call = 0; } else { o.call += o.check; o.check = 0; }
  for (k in o) sum += o[k];
  var best = "fold";
  for (k in o) { o[k] /= sum; if (o[k] > o[best]) best = k; }
  var frac = read && read.sizeN ? (read.sizeSum + 0.65 * 3) / (read.sizeN + 3) : 0.65;
  return { spot: spot, chances: o, action: best, chance: o[best], to: l.canRaise ? Poker.sizeTo(t, l, frac) : 0, seen: read ? Poker.count(read.spots[spot]) : 0 };
};
Poker.count = function (c) { return c.fold + c.check + c.call + c.raise; };

// erro quadratico de uma previsao: 0 = certeza certa, 2 = certeza errada
Poker.brier = function (chances, action) {
  var e = 0;
  for (var k in chances) { var d = chances[k] - (k === action ? 1 : 0); e += d * d; }
  return e;
};

// antes de agir: guarda a previsao com o perfil e a previsao do jogador medio, para comparar as duas
Poker.foresee = function (t, read) {
  var l = Poker.legal(t);
  return { seat: l.seat, street: t.hand.street, withRead: Poker.predict(t, read, l), plain: Poker.predict(t, null, l) };
};
// depois de agir: confere, soma no placar da leitura e aprende com a acao
Poker.settle = function (read, seen, e) {
  var a = e.type, p = seen.withRead, hit = p.action === a;
  read.tested++; if (hit) read.hits++; if (seen.plain.action === a) read.plainHits++;
  read.brier += Poker.brier(p.chances, a); read.plainBrier += Poker.brier(seen.plain.chances, a);
  read.spots[p.spot][a]++;
  if (p.spot === "vsraise") { read.threeChances++; if (a === "raise") read.three++; }
  if (seen.street > 0) {                       // agressao se conta depois do flop
    if (a === "fold") read.folds++;
    if (a === "call") read.calls++;
    if (a === "raise") { read.bets++; read.sizeSum += Math.min(3, (e.to - e.bet) / Math.max(1, e.pot + e.toCall)); read.sizeN++; }
  }
  return { seat: seen.seat, street: seen.street, predicted: p.action, chance: p.chance, gave: p.chances[a], action: a, first: !!e.first, amount: e.amount, to: e.to || 0, expectedTo: p.to, hit: hit };
};

// fim da mao: contagens que so se fecham com a mao inteira
Poker.learnHand = function (reads, t) {
  var h = t.hand;
  h.players.forEach(function (p) {
    var r = reads[p.name]; if (!r) return;
    var mine = h.log.filter(function (e) { return e.seat === p.seat; }), pre = mine.filter(function (e) { return e.street === 0; });
    r.hands++;
    if (pre.some(function (e) { return e.type === "call" || e.type === "raise"; })) r.vpip++;
    if (pre.some(function (e) { return e.type === "raise"; })) r.pfr++;
    if (h.board.length >= 3 && !pre.some(function (e) { return e.type === "fold"; })) {
      r.sawFlop++;
      if (h.showdown && !t.seats[p.seat].folded) { r.showdowns++; if (h.results.some(function (x) { return x.seat === p.seat && x.won > 0; })) r.wonShow++; }
    }
  });
};

// perfil: taxas e rotulo vem da matematica em C (pk_profile), ja encolhidos para o jogador medio
Poker.profile = function (r) {
  var k = Poker.x.pkw_profile(r.hands, r.vpip, r.pfr, r.three, r.threeChances, r.bets, r.calls, r.folds), o = Poker.mem.out;
  return {
    hands: r.hands, kind: k, label: Poker.PROFILES[k], vpip: o[0], pfr: o[1], three: o[2], aggression: o[3],
    foldToBet: Poker.rates(r, "vsbet").fold, betFree: Poker.rates(r, "free").raise,
    showdown: (r.showdowns + 0.3 * 6) / (r.sawFlop + 6), size: r.sizeN ? r.sizeSum / r.sizeN : null,
    sure: r.hands < 15 ? "nenhuma" : r.hands < 40 ? "baixa" : r.hands < 120 ? "média" : "alta"
  };
};
