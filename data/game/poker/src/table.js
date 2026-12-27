// Regras da mesa: Texas Hold'em sem limite, 2 a 9 lugares. So regras: nada de tela, relogio ou decisao de bot.
// Andamento: startHand -> (act enquanto phase = "bet", advance enquanto phase = "deal") -> phase = "done".
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.STREETS = ["pré-flop", "flop", "turn", "river"];

// opts: seed, mode ("cash" ou "tourney"), names, stack, sb, bb, ante, levels, handsPerLevel, human (lugar, -1 = nenhum)
Poker.createTable = function (opts) {
  var n = opts.names.length;
  if (n < 2 || n > 9) throw new Error("a mesa tem de 2 a 9 lugares");
  var t = {
    seed: opts.seed | 0, mode: opts.mode || "cash", human: opts.human === undefined ? 0 : opts.human,
    sb: opts.sb || 5, bb: opts.bb || 10, ante: opts.ante || 0, buyin: opts.stack || 1000,
    level: 0, levels: opts.levels || null, handsPerLevel: opts.handsPerLevel || 8,
    button: -1, handNo: 0, phase: "idle", seats: [], places: [], over: false, hand: null
  };
  for (var i = 0; i < n; i++) t.seats.push({ name: opts.names[i], stack: opts.stacks ? opts.stacks[i] : t.buyin, out: false, bought: opts.stacks ? opts.stacks[i] : t.buyin });
  if (t.levels) Poker.setLevel(t, 0);
  return t;
};

Poker.setLevel = function (t, k) {
  t.level = Math.min(k, t.levels.length - 1);
  t.sb = t.levels[t.level][0]; t.bb = t.levels[t.level][1]; t.ante = t.levels[t.level][2];
};

// proximo lugar depois de i que passa no teste, em sentido horario; -1 se nenhum
Poker.nextSeat = function (t, i, test) {
  for (var k = 1; k <= t.seats.length; k++) { var j = (i + k) % t.seats.length; if (test(t.seats[j], j)) return j; }
  return -1;
};
Poker.inGame = function (s) { return !s.out && s.stack > 0; };
Poker.live = function (s) { return s.dealt && !s.folded; };
Poker.canAct = function (s) { return s.dealt && !s.folded && !s.allin; };

Poker.potTotal = function (t) { return t.seats.reduce(function (a, s) { return a + (s.dealt ? s.total : 0); }, 0); };

// poe fichas do lugar no pote; bet conta para igualar, ante nao
Poker.pay = function (s, amount, isAnte) {
  var x = Math.min(amount, s.stack);
  s.stack -= x; s.total += x;
  if (!isAnte) s.bet += x;
  if (s.stack === 0) s.allin = true;
  return x;
};

Poker.log = function (t, e) { e.street = t.hand.street; t.hand.log.push(e); return e; };

// deck (opcional, para testes): ordem das cartas; as duas do primeiro lugar a esquerda do botao vem antes, e assim por diante
Poker.startHand = function (t, deck) {
  if (t.over) return t;
  if (t.levels && t.handNo > 0 && t.handNo % t.handsPerLevel === 0) Poker.setLevel(t, t.level + 1);
  var players = t.seats.filter(Poker.inGame).length;
  if (players < 2) throw new Error("faltam jogadores com fichas");
  t.button = t.button < 0 ? Math.floor(Poker.random(t) * t.seats.length) : t.button;
  t.button = Poker.nextSeat(t, t.button, Poker.inGame);
  t.handNo++;
  t.seats.forEach(function (s) {
    s.dealt = Poker.inGame(s); s.folded = false; s.allin = false; s.acted = false; s.bet = 0; s.total = 0; s.start = s.stack; s.hole = null; s.shown = false; s.last = "";
  });
  deck = deck ? deck.slice() : Poker.shuffle(t);
  var i = t.button, k;
  for (k = 0; k < players; k++) { i = Poker.nextSeat(t, i, function (s) { return s.dealt; }); t.seats[i].hole = [deck.shift(), deck.shift()]; }
  t.deck = deck;
  t.hand = {
    no: t.handNo, button: t.button, sb: t.sb, bb: t.bb, ante: t.ante, street: 0, board: [], log: [], pots: [], results: [], showdown: false,
    players: t.seats.map(function (s, j) { return s.dealt ? { seat: j, name: s.name, start: s.start, hole: s.hole } : null; }).filter(Boolean)
  };
  var isIn = function (s) { return s.dealt; };
  var sb = players === 2 ? t.button : Poker.nextSeat(t, t.button, isIn), bb = Poker.nextSeat(t, sb, isIn);
  if (t.ante) t.seats.forEach(function (s, j) { if (s.dealt) Poker.log(t, { type: "ante", seat: j, amount: Poker.pay(s, t.ante, true) }); });
  t.hand.sbSeat = sb; t.hand.bbSeat = bb;
  Poker.log(t, { type: "blind", seat: sb, amount: Poker.pay(t.seats[sb], t.sb) });
  Poker.log(t, { type: "blind", seat: bb, amount: Poker.pay(t.seats[bb], t.bb) });
  t.currentBet = t.bb; t.minRaise = t.bb; t.aggressor = -1;
  t.toAct = bb; t.phase = "bet";
  Poker.passTurn(t);
  return t;
};

// o lugar ainda deve uma decisao nesta rodada?
Poker.owes = function (t, i) {
  var s = t.seats[i];
  if (!Poker.canAct(s)) return false;
  var others = 0, top = 0;
  t.seats.forEach(function (o, j) { if (j !== i && Poker.live(o)) { if (!o.allin) others++; top = Math.max(top, o.bet); } });
  if (!others) return s.bet < top;            // todos os outros estao all-in: so decide se ainda falta igualar
  return !s.acted || s.bet < t.currentBet;
};

Poker.passTurn = function (t) {
  if (t.seats.filter(Poker.live).length === 1) return Poker.finish(t);
  var next = Poker.nextSeat(t, t.toAct, function (s, j) { return Poker.owes(t, j); });
  t.toAct = next;
  if (next < 0) t.phase = "deal";
};

// o que o lugar da vez pode fazer. minTo e maxTo sao o total da aposta na rodada, nao o acrescimo
Poker.legal = function (t) {
  if (t.phase !== "bet") return null;
  var s = t.seats[t.toAct], top = 0, rivals = 0;
  t.seats.forEach(function (o, j) { if (j !== t.toAct && Poker.live(o)) { top = Math.max(top, o.bet); if (!o.allin) rivals++; } });
  var target = rivals ? t.currentBet : Math.min(t.currentBet, top);
  var owed = Math.max(0, target - s.bet), all = s.bet + s.stack;
  // um all-in menor que o aumento minimo nao reabre a rodada para quem ja agiu
  var open = !s.acted || t.currentBet - s.bet >= t.minRaise;
  return {
    seat: t.toAct, toCall: Math.min(owed, s.stack), canCheck: owed === 0, pot: Poker.potTotal(t),
    canRaise: open && rivals > 0 && all > t.currentBet, minTo: Math.min(t.currentBet + t.minRaise, all), maxTo: all
  };
};

// a: { type: "fold" | "check" | "call" | "raise", to }. Aposta e aumento sao "raise"; devolve o registro da acao
Poker.act = function (t, a) {
  var l = Poker.legal(t);
  if (!l) throw new Error("ninguem age agora");
  var s = t.seats[l.seat], e = { type: a.type, seat: l.seat, pot: l.pot, toCall: l.toCall, stack: s.stack, bet: t.currentBet, amount: 0 };
  if (a.type === "fold") s.folded = true;
  else if (a.type === "check") { if (!l.canCheck) throw new Error("nao pode passar: ha aposta"); }
  else if (a.type === "call") {
    if (l.canCheck) throw new Error("nada a pagar");
    e.amount = Poker.pay(s, l.toCall);
  } else if (a.type === "raise") {
    if (!l.canRaise) throw new Error("aumento nao permitido");
    var to = Math.floor(a.to);
    if (!(to >= l.minTo && to <= l.maxTo)) throw new Error("aumento fora do limite: " + a.to);
    var by = to - t.currentBet;
    e.first = t.currentBet === 0;
    e.amount = Poker.pay(s, to - s.bet); e.to = to;
    if (by >= t.minRaise) t.minRaise = by;
    t.currentBet = to; t.aggressor = l.seat;
  } else throw new Error("acao desconhecida: " + a.type);
  s.acted = true;
  e.allin = s.allin;
  s.last = a.type === "raise" && e.first ? "bet" : a.type;
  Poker.log(t, e);
  Poker.passTurn(t);
  return e;
};

// abre a rua seguinte, ou compara as maos depois do river
Poker.advance = function (t) {
  if (t.phase !== "deal") return t;
  var h = t.hand;
  Poker.refund(t);
  if (h.street === 3) return Poker.finish(t);
  h.street++;
  var n = h.street === 1 ? 3 : 1, fresh = [];
  t.deck.shift();                              // carta queimada
  while (n--) fresh.push(t.deck.shift());
  h.board = h.board.concat(fresh);
  Poker.log(t, { type: "board", cards: fresh });
  t.seats.forEach(function (s) { s.bet = 0; s.acted = false; if (s.dealt && !s.folded && !s.allin) s.last = ""; });
  t.currentBet = 0; t.minRaise = t.bb; t.aggressor = -1; t.toAct = t.button; t.phase = "bet";
  if (t.seats.filter(Poker.canAct).length < 2) { t.toAct = -1; t.phase = "deal"; } else Poker.passTurn(t);
  return t;
};

// devolve a parte da maior aposta que ninguem igualou
Poker.refund = function (t) {
  var top = -1, second = 0;
  t.seats.forEach(function (s, j) { if (s.dealt && (top < 0 || s.total > t.seats[top].total)) top = j; });
  t.seats.forEach(function (s, j) { if (s.dealt && j !== top) second = Math.max(second, s.total); });
  var s = t.seats[top], extra = s.total - second;
  if (extra <= 0 || s.folded) return 0;
  s.total -= extra; s.stack += extra; s.bet = Math.max(0, s.bet - extra); s.allin = s.stack === 0;
  Poker.log(t, { type: "refund", seat: top, amount: extra });
  return extra;
};

// potes por nivel de all-in: [{ amount, seats }]. Fichas de quem desistiu entram no nivel em que foram postas
Poker.buildPots = function (seats) {
  var levels = [], pots = [], low = 0, sum = 0;
  seats.forEach(function (s) { if (Poker.live(s) && s.total > 0 && levels.indexOf(s.total) < 0) levels.push(s.total); });
  levels.sort(function (a, b) { return a - b; });
  levels.forEach(function (top) {
    var amount = 0, who = [];
    seats.forEach(function (s, j) {
      if (!s.dealt) return;
      amount += Math.max(0, Math.min(s.total, top) - low);
      if (!s.folded && s.total >= top) who.push(j);
    });
    var last = pots[pots.length - 1];
    if (last && last.seats.length === who.length) last.amount += amount; else pots.push({ amount: amount, seats: who });
    sum += amount; low = top;
  });
  var all = seats.reduce(function (a, s) { return a + (s.dealt ? s.total : 0); }, 0);
  if (pots.length) pots[pots.length - 1].amount += all - sum;      // sobra de quem pos mais que todos e desistiu
  return pots;
};

// lugares na ordem a partir da esquerda do botao
Poker.fromButton = function (t) {
  var o = [], n = t.seats.length;
  for (var k = 1; k <= n; k++) o.push((t.button + k) % n);
  return o;
};

Poker.finish = function (t) {
  var h = t.hand, live = [], order = Poker.fromButton(t);
  Poker.refund(t);
  t.seats.forEach(function (s, j) { if (Poker.live(s)) live.push(j); });
  h.pots = Poker.buildPots(t.seats);
  var won = t.seats.map(function () { return 0; });
  if (live.length === 1) h.pots = [{ amount: Poker.potTotal(t), seats: live.slice(), winners: live.slice() }];
  else {
    h.showdown = true;
    var score = {};
    live.forEach(function (j) { score[j] = Poker.score(t.seats[j].hole.concat(h.board)); });
    h.pots.forEach(function (p) {
      var best = Math.max.apply(null, p.seats.map(function (j) { return score[j]; }));
      p.winners = order.filter(function (j) { return p.seats.indexOf(j) >= 0 && score[j] === best; });
    });
    // mostra primeiro quem apostou por ultimo; os demais so mostram se ganham ou empatam com o melhor ja mostrado
    var start = t.aggressor >= 0 && live.indexOf(t.aggressor) >= 0 ? order.indexOf(t.aggressor) : 0, high = -1;
    var anyAllin = live.some(function (j) { return t.seats[j].allin; });
    for (var k = 0; k < order.length; k++) {
      var j = order[(start + k) % order.length];
      if (live.indexOf(j) < 0) continue;
      var wins = h.pots.some(function (p) { return p.winners.indexOf(j) >= 0; });
      if (anyAllin || wins || score[j] >= high) { t.seats[j].shown = true; high = Math.max(high, score[j]); Poker.log(t, { type: "show", seat: j, cards: t.seats[j].hole, text: Poker.handName(t.seats[j].hole.concat(h.board)) }); }
    }
  }
  h.pots.forEach(function (p, k) {
    var share = Math.floor(p.amount / p.winners.length), odd = p.amount % p.winners.length;
    p.winners.forEach(function (j) { won[j] += share + (odd > 0 ? 1 : 0); odd--; });      // ficha impar: primeiro a esquerda do botao
    Poker.log(t, { type: "win", pot: k, amount: p.amount, seats: p.winners });
  });
  h.results = h.players.map(function (p) { var s = t.seats[p.seat]; s.stack += won[p.seat]; return { seat: p.seat, won: won[p.seat], net: s.stack - p.start, shown: s.shown }; });
  t.phase = "done"; t.toAct = -1;
  if (t.mode === "tourney") Poker.eliminate(t);
  return t;
};

// premio por colocacao, em fracao do total
Poker.prizes = function (n) { return n <= 3 ? [1] : n <= 6 ? [0.65, 0.35] : [0.5, 0.3, 0.2]; };

// torneio: quem ficou sem fichas sai; dois na mesma mao: quem comecou a mao com mais fica na frente
Poker.eliminate = function (t) {
  var gone = t.seats.map(function (s, j) { return j; }).filter(function (j) { var s = t.seats[j]; return s.dealt && s.stack === 0 && !s.out; });
  gone.sort(function (a, b) { return t.seats[a].start - t.seats[b].start; });
  gone.forEach(function (j) { t.seats[j].out = true; t.places.unshift(j); });
  var left = t.seats.map(function (s, j) { return j; }).filter(function (j) { return !t.seats[j].out; });
  if (left.length === 1) { t.places.unshift(left[0]); t.over = true; }
};

Poker.rebuy = function (t, i) {
  var s = t.seats[i];
  if (t.mode !== "cash" || (t.phase !== "done" && t.phase !== "idle") || s.stack >= t.buyin) return 0;
  var x = t.buyin - s.stack; s.stack += x; s.bought += x; return x;
};

// nome da posicao de um lugar na mao atual
Poker.position = function (t, i) {
  var o = Poker.fromButton(t).filter(function (j) { return t.seats[j].dealt; }), n = o.length, k = o.indexOf(i);
  if (k < 0) return "";
  if (n === 2) return i === t.button ? "BTN/SB" : "BB";
  if (k === n - 1) return "BTN";
  if (k === 0) return "SB";
  if (k === 1) return "BB";
  var back = n - 1 - k;                        // 1 = logo antes do botao
  return back === 1 ? "CO" : back === 2 ? "HJ" : back === 3 ? "LJ" : k === 2 ? "UTG" : "UTG+" + (k - 2);
};
