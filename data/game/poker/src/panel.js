// O painel ao lado da mesa: texto montado a partir da sessao. Todo texto vem deste jogo; nada de fora entra aqui.
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.signed = function (x) { x = Math.round(x); return (x > 0 ? "+" : x < 0 ? "−" : "") + Math.abs(x); };
Poker.tile = function (label, value) { return "<div><b>" + value + "</b><span>" + label + "</span></div>"; };
Poker.playName = function (o, first) { return o.type === "raise" ? (first ? "Apostar " : "Aumentar para ") + o.to : { fold: "Desistir", check: "Passar", call: "Pagar" }[o.type]; };

Poker.bars = function (chances) {
  return '<div class="odds">' + ["fold", "check", "call", "raise"].filter(function (k) { return chances[k] > 0.004; }).map(function (k) {
    return "<span>" + Poker.VERBS[k] + '</span><i><em style="width:' + Math.round(chances[k] * 100) + '%"></em></i><span>' + Poker.percent(chances[k]) + "</span>";
  }).join("") + "</div>";
};

Poker.adviceHtml = function (g, hidden) {
  var a = g.advice, t = g.table, l = a.legal, first = t.currentBet === 0;
  var top = '<div class="tiles">' + Poker.tile("posição", a.position) + Poker.tile("pote", a.pot) + Poker.tile("para pagar", l.toCall || "nada") + Poker.tile("sua pilha", t.seats[t.human].stack) + Poker.tile("pilha / pote", a.spr.toFixed(1)) + Poker.tile("adversários", a.rivals) + "</div>";
  if (hidden) return "<h2>Sua vez</h2>" + top + '<p class="soft">O conselho aparece depois da sua jogada.</p>';
  return '<h2>Sugestão</h2><p class="play">' + Poker.playName(a.best, first) + "</p><p>" + a.reason + '</p><div class="tiles">' + Poker.tile("equidade, ± " + (a.error * 196).toFixed(1), (a.equity * 100).toFixed(1) + "%") + Poker.tile("preço do pote", l.toCall ? (a.odds * 100).toFixed(1) + "%" : "grátis") + Poker.tile("chance de empate", (a.tie * 100).toFixed(1) + "%") + "</div>" + top +
    "<table><tr><th>jogada</th><th>todos largam</th><th>equidade se pagam</th><th>valor</th></tr>" + a.options.map(function (o) {
      var up = o.type === "raise";
      return "<tr" + (o === a.best ? ' class="best"' : "") + "><td>" + Poker.playName(o, first) + "</td><td>" + (up ? Poker.percent(o.folds) : "") + "</td><td>" + (up ? Poker.percent(o.called) : "") + "</td><td>" + Poker.signed(o.value) + "</td></tr>";
    }).join("") + '</table><p class="soft">Valor: fichas esperadas a partir daqui, em conta aproximada de uma rodada.</p>';
};

Poker.lastNote = function (n) {
  return "<h2>Sua última jogada</h2><p>" + Poker.actionText(n.action) + ": <b>" + Poker.grade(n) + "</b>" + (n.loss >= 1 ? ", " + Math.round(n.loss) + " fichas abaixo de " + Poker.playName(n.best, n.action.bet === 0).toLowerCase() : "") + '</p><p class="soft">' + n.reason + "</p>";
};

Poker.nowHtml = function (g, opts) {
  var t = g.table, out = "", w = g.waiting, p;
  if (g.advice) out += Poker.adviceHtml(g, opts.hide);
  else if (w) {
    p = w.withRead;
    out += "<h2>Previsão: " + t.seats[w.seat].name + "</h2>" + Poker.bars(p.chances) + '<p class="soft">' + Poker.SPOTS[p.spot].label + "; " + (p.seen ? p.seen + " vez(es) vista(s) nesta situação" : "ainda não visto nesta situação, vale o jogador médio") + (p.chances.raise > 0.15 ? "; se aumentar, perto de " + p.to : "") + "</p>";
  }
  if (g.review.length) out += Poker.lastNote(g.review[g.review.length - 1]);
  if (g.checks.length) out += "<h2>Previsto e feito nesta mão</h2><table><tr><th>quem</th><th>previsto</th><th>fez</th><th>chance dada</th></tr>" + g.checks.slice(-9).reverse().map(function (c) {
    return "<tr><td>" + t.seats[c.seat].name + "</td><td>" + Poker.VERBS[c.predicted] + (c.predicted === "raise" ? " " + c.expectedTo : "") + '</td><td class="' + (c.hit ? "hit" : "miss") + '">' + Poker.actionText({ type: c.action, to: c.to, amount: c.amount, first: c.first }) + "</td><td>" + Poker.percent(c.gave) + "</td></tr>";
  }).join("") + "</table>";
  return out || '<p class="soft">As cartas estão sendo dadas.</p>';
};

Poker.rivalsHtml = function (g, opts) {
  var t = g.table;
  return t.seats.map(function (s, i) {
    if (i === t.human) return "";
    var r = g.reads[s.name], p = Poker.profile(r), n = r.tested, w = g.ranges[i], style = Poker.STYLES[g.styles[s.name]];
    return '<section class="rival"><header><b>' + s.name + "</b><span>" + p.label + '</span></header><p class="soft">' + r.hands + " mãos vistas, confiança " + p.sure + (g.known.indexOf(s.name) >= 0 ? ", conhecido de outra sessão" : "") + "</p>" +
      '<div class="tiles">' + Poker.tile("entra no pote", Poker.percent(p.vpip)) + Poker.tile("sobe pré-flop", Poker.percent(p.pfr)) + Poker.tile("reaumenta", Poker.percent(p.three)) +
      Poker.tile("agressão pós-flop", Poker.percent(p.aggression)) + Poker.tile("larga a apostas", Poker.percent(p.foldToBet)) + Poker.tile("aposta / pote", p.size === null ? "?" : Poker.percent(p.size)) + "</div>" +
      (n ? "<p>Previsões certas: " + r.hits + " de " + n + " (" + Poker.percent(r.hits / n) + "); sem o perfil seriam " + Poker.percent(r.plainHits / n) + ".</p>" : "") +
      (w && Poker.live(s) && t.phase !== "done" ? '<p class="soft">Mãos ainda prováveis: cerca de ' + Poker.percent(Poker.rangeWidth(w)) + " de todas.</p>" : "") +
      (opts.reveal ? "<p>Estilo de verdade: <b>" + style.label + "</b>, " + style.about + ".</p>" : "") + "</section>";
  }).join("") + '<button data-do="reveal">' + (opts.reveal ? "Esconder" : "Revelar") + " o estilo de verdade</button>";
};

Poker.placesText = function (t) {
  var n = t.seats.length, prizes = Poker.prizes(n), off = n - t.places.length;
  return t.places.map(function (j, k) { var p = prizes[off + k]; return (off + k + 1) + "º " + t.seats[j].name + (p ? " (prêmio " + Math.round(t.buyin * n * p) + ")" : ""); }).join(", ") + ".";
};

Poker.reviewHtml = function (g, opts) {
  var story = g.story, n = story.length, t = g.table;
  if (!n) return "<p>As mãos aparecem aqui quando terminam.</p>";
  var s = Poker.summary(story), k = opts.pick < 0 ? n - 1 : Math.min(n - 1, opts.pick), it = story[k], h = it.hand;
  var out = '<h2>Sessão</h2><div class="tiles">' + Poker.tile("mãos", s.hands) + Poker.tile("saldo em fichas", Poker.signed(s.net)) + Poker.tile("mãos ganhas", s.won) + "</div>";
  if (s.decisions) out += "<p>" + s.decisions + " decisões: " + Object.keys(s.grades).map(function (x) { return s.grades[x] + " " + x; }).join(", ") + ". Pela conta do conselho, ficaram na mesa cerca de " + Math.round(s.loss) + " fichas.</p>";
  if (t.places.length) out += "<p><b>" + (t.over ? "Torneio encerrado. " : "Já saíram. ") + "</b>" + Poker.placesText(t) + "</p>";
  out += '<div class="pick"><button data-do="prev"' + (k ? "" : " disabled") + ">Anterior</button><b>Mão " + h.no + '</b><button data-do="next"' + (k < n - 1 ? "" : " disabled") + ">Seguinte</button></div>";
  it.review.forEach(function (d) {
    out += '<section class="rival"><header><b>' + Poker.STREETS[d.street] + ": " + Poker.actionText(d.action) + "</b><span>" + Poker.grade(d) + '</span></header><p class="soft">' + d.position + ", pote " + d.pot + ", equidade " + Poker.percent(d.equity) + (d.toCall ? ", preço " + Poker.percent(d.odds) : "") + "</p>" +
      (d.loss >= 1 ? "<p>" + Poker.playName(d.best, d.action.bet === 0) + " valia " + Math.round(d.loss) + " fichas a mais. " + d.reason + "</p>" : "") + "</section>";
  });
  out += '<h2>Lance a lance</h2><div class="log">' + Poker.handLines(it).map(function (l) { return '<p class="' + l.kind + '">' + l.text + (l.note ? " <small>" + l.note + "</small>" : "") + "</p>"; }).join("") + "</div>";
  return out + "<h2>Cartas de cada um</h2>" + h.players.map(function (p) { var r = h.results.filter(function (x) { return x.seat === p.seat; })[0]; return "<p>" + p.name + ": " + Poker.pretty(p.hole) + ' <span class="soft">' + Poker.signed(r.net) + "</span></p>"; }).join("");
};
