// Os adversarios: cada estilo e uma linha da tabela, e a decisao so usa o que o bot pode ver (as cartas dele e a mesa).
var Poker = typeof Poker === "undefined" ? {} : Poker;

// vpip: fracao de maos que joga; pfr: que abre com aumento; three: que reaumenta; aggr: vontade de aumentar com mao boa;
// bluff: aposta sem mao; sticky: quanto paga alem do preco (negativo = desiste facil); size: aposta em fracao do pote; slow: esconde mao forte; tilt: muda depois de perder
Poker.STYLES = {
  rock:    { label: "Rocha",        about: "joga poucas mãos e só aposta com jogo", vpip: 0.13, pfr: 0.09, three: 0.03, aggr: 0.5,  bluff: 0.02, sticky: -0.04, size: 0.6,  slow: 0.05, tilt: 0 },
  tag:     { label: "Sólido",       about: "seletivo e agressivo",                  vpip: 0.22, pfr: 0.18, three: 0.07, aggr: 0.75, bluff: 0.14, sticky: 0,     size: 0.65, slow: 0.08, tilt: 0 },
  lag:     { label: "Solto agressivo", about: "abre muitas mãos e pressiona",       vpip: 0.34, pfr: 0.28, three: 0.12, aggr: 0.85, bluff: 0.3,  sticky: 0.03,  size: 0.75, slow: 0.05, tilt: 0.1 },
  station: { label: "Pagador",      about: "paga quase tudo e quase nunca aumenta", vpip: 0.52, pfr: 0.06, three: 0.02, aggr: 0.2,  bluff: 0.02, sticky: 0.17,  size: 0.45, slow: 0.2,  tilt: 0 },
  maniac:  { label: "Maníaco",      about: "aposta e aumenta com qualquer coisa",   vpip: 0.62, pfr: 0.46, three: 0.22, aggr: 0.95, bluff: 0.5,  sticky: 0.08,  size: 1,    slow: 0,    tilt: 0.1 },
  scared:  { label: "Medroso",      about: "entra em muitas mãos e larga na primeira aposta", vpip: 0.42, pfr: 0.08, three: 0.02, aggr: 0.35, bluff: 0.05, sticky: -0.16, size: 0.4, slow: 0.05, tilt: 0 },
  trapper: { label: "Armadilheiro", about: "passa e paga com mão forte, aumenta tarde", vpip: 0.26, pfr: 0.1, three: 0.04, aggr: 0.7, bluff: 0.08, sticky: 0.04, size: 0.8, slow: 0.65, tilt: 0 },
  tilter:  { label: "Emotivo",      about: "sólido até perder um pote grande",      vpip: 0.24, pfr: 0.17, three: 0.06, aggr: 0.65, bluff: 0.12, sticky: 0.01,  size: 0.7,  slow: 0.05, tilt: 1 }
};
Poker.BOT_NAMES = ["Iara", "Tomé", "Ludmila", "Breno", "Zuleica", "Otávio", "Mirela", "Caetano"];

Poker.createBot = function (name, style) { return { name: name, style: style, heat: 0 }; };

// estilo do momento: a derrota grande esquenta quem tem tilt, e cada mao esfria
Poker.mood = function (bot) {
  var s = Poker.STYLES[bot.style], k = bot.heat * s.tilt;
  if (!k) return s;
  var up = function (x, to) { return x + (to - x) * k; };
  return { vpip: up(s.vpip, 0.6), pfr: up(s.pfr, 0.42), three: up(s.three, 0.2), aggr: up(s.aggr, 0.95), bluff: up(s.bluff, 0.45), sticky: up(s.sticky, 0.12), size: up(s.size, 1), slow: s.slow, tilt: s.tilt };
};
Poker.afterHand = function (bot, net, bb) { bot.heat = net < -25 * bb ? 1 : Math.max(0, bot.heat - 0.12); };

// quanto falta agir depois do lugar pesa na escolha: 0.6 no comeco da mesa, 1.35 no botao
Poker.seatFactor = function (t, i) {
  var o = Poker.fromButton(t).filter(function (j) { return t.seats[j].dealt; }), k = o.indexOf(i), n = o.length;
  if (n === 2) return 1.8;
  if (k < 2) return 1;
  return 0.65 + 0.7 * (k - 2) / Math.max(1, n - 3);
};

// total da aposta para uma fracao do pote, dentro dos limites
Poker.sizeTo = function (t, l, fraction) {
  var pot = l.pot + l.toCall, to = t.currentBet + Math.round(pot * fraction), unit = Math.max(1, t.bb >= 20 ? 5 : 1);
  to = Math.round(to / unit) * unit;
  if (to > l.maxTo * 0.8) to = l.maxTo;         // sobraria pouco: vai tudo
  return Math.max(l.minTo, Math.min(l.maxTo, to));
};

// r: objeto com seed, so para as decisoes (nao mexe no sorteio das cartas)
Poker.decide = function (t, bot, r) {
  var l = Poker.legal(t), s = t.seats[l.seat], m = Poker.mood(bot), rnd = function () { return Poker.random(r); };
  var raise = function (to) { return l.canRaise ? { type: "raise", to: Math.max(l.minTo, Math.min(l.maxTo, Math.round(to))) } : l.canCheck ? { type: "check" } : { type: "call" }; };
  var rest = function () { return l.canCheck ? { type: "check" } : { type: "fold" }; };
  var pay = function () { return l.canCheck ? { type: "check" } : { type: "call" }; };

  if (t.hand.street === 0) {
    var raises = t.hand.log.filter(function (e) { return e.type === "raise"; }).length;
    var p = Poker.percentile(s.hole[0], s.hole[1]) + (rnd() - 0.5) * 0.05, f = Poker.seatFactor(t, l.seat), depth = (s.stack + s.bet) / t.bb;
    if (depth < 12) {                          // pilha curta: tudo ou nada
      if (p < (raises ? m.pfr * 0.8 : m.pfr * 1.5) * f) return raise(l.maxTo);
      if (l.toCall && p < m.vpip * 0.6 && l.toCall < s.stack * 0.25) return pay();
      return rest();
    }
    if (!raises) {
      var limpers = t.hand.log.filter(function (e) { return e.type === "call"; }).length;
      if (p < m.pfr * f && rnd() > m.slow * 0.3) return raise(t.bb * (2.2 + m.size + limpers));
      return p < m.vpip * f ? pay() : rest();
    }
    var price = l.toCall / (l.pot + l.toCall), hard = Math.pow(0.45, raises - 1);
    if (p < m.three * hard || (raises === 1 && rnd() < m.bluff * 0.08)) return p < 0.03 && rnd() < m.slow ? pay() : raise(t.currentBet * (2.6 + m.size * 0.6));
    var wide = m.vpip * (0.55 + m.sticky * 1.6) * Math.pow(0.55, raises - 1) * (price < 0.25 ? 1.35 : 1);
    if (l.toCall > s.stack * 0.35) wide = Math.min(wide, m.three * 1.1 + Math.max(0, m.sticky) * 0.4);
    return p < wide ? pay() : rest();
  }

  // depois do flop: equidade contra maos que os outros jogariam, mais fechadas se alguem apostou
  var live = 0, k;
  t.seats.forEach(function (o, j) { if (j !== l.seat && Poker.live(o)) live++; });
  var ranges = [];
  for (k = 0; k < live; k++) ranges.push(l.toCall > l.pot * 0.3 ? 0.3 : 0.5);
  var eq = Poker.equity(s.hole, t.hand.board, ranges, 260, r).equity + (rnd() - 0.5) * 0.05;
  var good = 0.36 + 0.28 / live, size = m.size * (0.8 + rnd() * 0.4), last = t.hand.street === 3;
  if (l.canCheck) {
    if (eq > good + 0.18 && rnd() < m.slow && !last) return { type: "check" };
    if (eq > good && rnd() < 0.35 + 0.65 * m.aggr) return raise(Poker.sizeTo(t, l, size));
    if (eq < good && rnd() < m.bluff / live) return raise(Poker.sizeTo(t, l, size));
    return { type: "check" };
  }
  var odds = l.toCall / (l.pot + l.toCall);
  if (eq > good + 0.2 && rnd() < m.aggr && !(rnd() < m.slow && !last)) return raise(Poker.sizeTo(t, l, size));
  if (eq + m.sticky + (last ? 0 : 0.03) > odds + 0.03) return pay();
  if (rnd() < m.bluff * 0.12 / live) return raise(Poker.sizeTo(t, l, size));
  return { type: "fold" };
};
