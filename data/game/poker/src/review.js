// Revisao: transforma uma mao terminada em texto, comentario de cada decisao da pessoa e resumo da sessao.
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.VERBS = { fold: "desiste", check: "passa", call: "paga", raise: "aumenta" };
Poker.actionText = function (a) {
  if (a.type === "raise") return (a.first ? "aposta " : "aumenta para ") + a.to;
  if (a.type === "call" && a.amount) return "paga " + a.amount;
  return Poker.VERBS[a.type];
};
Poker.pretty = function (cards) { return cards.map(Poker.cardPretty).join(" "); };

// linhas da mao: { street, kind, text, note }; kind "hit" ou "miss" = acao de bot com a previsao conferida
Poker.handLines = function (item) {
  var checks = item.checks.slice(), out = [];
  item.hand.log.forEach(function (e) {
    var who = e.seat === undefined ? "" : item.names[e.seat], kind = e.type, note = "", text, c;
    if (e.type === "ante") text = who + " põe ante " + e.amount;
    else if (e.type === "blind") text = who + " põe blind " + e.amount;
    else if (e.type === "board") text = Poker.STREETS[e.street] + ": " + Poker.pretty(e.cards);
    else if (e.type === "refund") text = who + " recebe de volta " + e.amount;
    else if (e.type === "show") text = who + " mostra " + Poker.pretty(e.cards) + " (" + e.text + ")";
    else if (e.type === "win") text = e.seats.map(function (j) { return item.names[j]; }).join(" e ") + (e.seats.length > 1 ? " dividem " : " leva ") + e.amount + (e.pot ? " do pote paralelo " + e.pot : "");
    else {
      text = who + " " + Poker.actionText(e) + (e.allin ? " (all-in)" : "");
      c = e.seat === item.human ? null : checks.shift();
      if (c) { kind = c.hit ? "hit" : "miss"; note = c.hit ? "previsto, " + Poker.percent(c.chance) : "previsto: " + Poker.VERBS[c.predicted] + "; isto tinha " + Poker.percent(c.gave); }
    }
    out.push({ street: e.street, kind: kind, text: text, note: note });
  });
  return out;
};

// nota de uma decisao: o que ela deixou na mesa em relacao ao pote daquele momento
Poker.grade = function (note) {
  var r = note.loss / Math.max(1, note.pot);
  return r < 0.04 ? "boa" : r < 0.15 ? "aceitável" : r < 0.4 ? "imprecisa" : "erro";
};

Poker.summary = function (story) {
  var s = { hands: story.length, net: 0, won: 0, decisions: 0, loss: 0, grades: { "boa": 0, "aceitável": 0, "imprecisa": 0, "erro": 0 } };
  story.forEach(function (item) {
    item.hand.results.forEach(function (r) { if (r.seat === item.human) { s.net += r.net; if (r.net > 0) s.won++; } });
    item.review.forEach(function (n) { s.decisions++; s.loss += n.loss; s.grades[Poker.grade(n)]++; });
  });
  return s;
};
