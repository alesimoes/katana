// Desenha a mesa no canvas. Le o estado e a vista (tempos das animacoes) e nunca muda as regras.
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.W = 960; Poker.H = 620;
Poker.INK = { room: "#1b1420", rail: "#5b3420", railEdge: "#8a5530", felt: "#17575a", feltDark: "#0f4043", line: "rgba(240,169,59,.35)", plate: "#2a2030", text: "#f2ebe2", soft: "#b9aabb", amber: "#f0a93b", good: "#6cc79a", bad: "#ee8064", back: "#8c3a4a", backLine: "#e2a08f" };
Poker.SUIT_INK = ["#23794a", "#2a63b8", "#c42f3c", "#22202a"];
Poker.ease = function (x) { x = Math.max(0, Math.min(1, x)); return 1 - (1 - x) * (1 - x) * (1 - x); };

// lugar i na tela; a pessoa fica embaixo e a ordem corre no sentido horario
Poker.seatXY = function (t, i) {
  var a = Math.PI / 2 + (i - Math.max(0, t.human)) * 2 * Math.PI / t.seats.length;
  return { x: 480 + Math.cos(a) * 376, y: 318 + Math.sin(a) * 216 };
};
Poker.betXY = function (t, i) { var p = Poker.seatXY(t, i); return { x: 480 + (p.x - 480) * 0.6, y: 300 + (p.y - 318) * (p.y > 318 ? 0.42 : 0.52) }; };

Poker.box = function (c, x, y, w, h, r) { c.beginPath(); c.roundRect(x, y, w, h, r); };
Poker.write = function (c, text, x, y, size, color, align, weight) {
  c.font = (weight || 400) + " " + size + "px system-ui, sans-serif"; c.fillStyle = color; c.textAlign = align || "center"; c.textBaseline = "middle"; c.fillText(text, x, y);
};

Poker.drawCard = function (c, card, x, y, w) {
  var h = w * 1.4;
  c.save();
  c.shadowColor = "rgba(0,0,0,.45)"; c.shadowBlur = 6; c.shadowOffsetY = 2;
  Poker.box(c, x, y, w, h, w * 0.12); c.fillStyle = card < 0 ? Poker.INK.back : "#fbf7ef"; c.fill();
  c.shadowColor = "transparent";
  if (card < 0) {                              // verso: losangos
    c.strokeStyle = Poker.INK.backLine; c.lineWidth = 1; Poker.box(c, x + 3, y + 3, w - 6, h - 6, w * 0.08); c.stroke(); c.clip();
    c.globalAlpha *= 0.55; c.beginPath();
    for (var k = -h; k < w + h; k += w / 4) { c.moveTo(x + k, y); c.lineTo(x + k + h, y + h); c.moveTo(x + k, y); c.lineTo(x + k - h, y + h); }
    c.stroke();
  } else {
    var ink = Poker.SUIT_INK[card & 3], r = card >> 2 === 8 ? "10" : Poker.RANKS[card >> 2];
    Poker.write(c, r, x + w * 0.3, y + h * 0.21, w * 0.44, ink, "center", 700);
    Poker.write(c, Poker.SUIT_SIGNS[card & 3], x + w * 0.58, y + h * 0.67, w * 0.68, ink);
  }
  c.restore();
};

Poker.CHIPS = [[500, "#7a4fa3"], [100, "#2b2b33"], [25, "#2f8a5b"], [5, "#c4473d"], [1, "#d9d2c4"]];
Poker.drawChips = function (c, amount, x, y, label) {
  var pile = [], left = amount;
  Poker.CHIPS.forEach(function (k) { while (left >= k[0] && pile.length < 8) { pile.push(k[1]); left -= k[0]; } });
  pile.forEach(function (color, i) {
    var py = y - i * 4;
    c.beginPath(); c.ellipse(x, py + 3, 12, 6, 0, 0, 7); c.fillStyle = "rgba(0,0,0,.4)"; c.fill();
    c.beginPath(); c.ellipse(x, py, 12, 6, 0, 0, 7); c.fillStyle = color; c.fill();
    c.setLineDash([4, 4]); c.strokeStyle = "#fff"; c.lineWidth = 1.5; c.stroke(); c.setLineDash([]);
  });
  if (label !== false) Poker.write(c, String(amount), x + 18, y - 3, 15, Poker.INK.text, "left", 600);
};

Poker.drawFelt = function (c) {
  var I = Poker.INK, g = c.createRadialGradient(480, 280, 60, 480, 300, 360);
  c.fillStyle = I.room; c.fillRect(0, 0, Poker.W, Poker.H);
  g.addColorStop(0, I.felt); g.addColorStop(1, I.feltDark);
  c.beginPath(); c.ellipse(480, 312, 366, 200, 0, 0, 7); c.fillStyle = I.rail; c.fill(); c.strokeStyle = I.railEdge; c.lineWidth = 3; c.stroke();
  c.beginPath(); c.ellipse(480, 310, 338, 174, 0, 0, 7); c.fillStyle = g; c.fill();
  c.beginPath(); c.ellipse(480, 310, 304, 144, 0, 0, 7); c.strokeStyle = I.line; c.lineWidth = 1.5; c.stroke();
};

Poker.drawSeat = function (c, t, i, view, now) {
  var s = t.seats[i], p = Poker.seatXY(t, i), I = Poker.INK, me = i === t.human, done = t.phase === "done", w = 136, h = 46, x = p.x - w / 2, y = p.y - h / 2, k;
  var r = done && s.dealt ? t.hand.results.filter(function (q) { return q.seat === i; })[0] : null, won = r && r.won > 0;
  c.save(); if (s.out || !s.dealt || s.folded) c.globalAlpha = 0.5;
  if (s.dealt && s.hole && (!s.folded || me)) {
    var cw = me ? 54 : 42, open = me || (done && s.shown), e = Poker.ease((now - view.dealtAt - i * 60) / 260);
    for (k = 0; k < 2; k++) {
      var tx = p.x - cw - 2 + k * (cw + 4), ty = y - cw * 1.4 + 5;
      Poker.drawCard(c, open ? s.hole[k] : -1, 480 + (tx - 480) * e, 280 + (ty - 280) * e, cw);
    }
  }
  Poker.box(c, x, y, w, h, 8); c.fillStyle = I.plate; c.fill();
  c.lineWidth = t.toAct === i || won ? 3 : 1; c.strokeStyle = t.toAct === i ? I.amber : won ? I.good : "#4d3d55"; c.stroke();
  Poker.write(c, s.name, x + 10, y + 15, 15, I.text, "left", 600);
  if (s.dealt) Poker.write(c, Poker.position(t, i), x + w - 9, y + 15, 12, I.soft, "right");
  Poker.write(c, s.out ? "fora" : s.allin && !done ? "all-in" : String(s.stack), x + 10, y + 33, 15, I.amber, "left", 600);
  var said = { fold: "desistiu", check: "passou", call: "pagou", raise: "aumentou", bet: "apostou" }[s.last];
  if (r) { if (r.net) Poker.write(c, (r.net > 0 ? "+" : "") + r.net, x + w - 9, y + 33, 14, r.net > 0 ? I.good : I.bad, "right", 600); }
  else if (s.dealt && said) Poker.write(c, said, x + w - 9, y + 33, 13, I.text, "right");
  c.restore();
  if (t.button === i) {
    var bx = p.x + (p.x > 480 ? -84 : 84), by = p.y + (p.y > 318 ? -14 : 14);
    c.beginPath(); c.arc(bx, by, 11, 0, 7); c.fillStyle = "#fbf7ef"; c.fill(); Poker.write(c, "D", bx, by + 1, 13, "#2a1a05", "center", 700);
  }
};

Poker.draw = function (c, t, view, now) {
  Poker.drawFelt(c);
  if (!t) return;
  var I = Poker.INK, h = t.hand, done = t.phase === "done", bets = 0, ante = t.ante ? "   ante " + t.ante : "";
  h.board.forEach(function (card, k) {
    var at = view.boardAt[k < 3 ? 0 : k - 2] || 0, e = Poker.ease((now - at - (k < 3 ? k * 90 : 0)) / 300);
    if (e > 0) { c.save(); c.globalAlpha = e; Poker.drawCard(c, card, 328 + k * 62, 250 - (1 - e) * 40, 56); c.restore(); }
  });
  if (!done) {
    t.seats.forEach(function (s, i) {
      if (!s.dealt || !s.bet) return;
      bets += s.bet;
      var a = Poker.seatXY(t, i), b = Poker.betXY(t, i), e = Poker.ease((now - (view.betAt[i] || 0)) / 250);
      Poker.drawChips(c, s.bet, a.x + (b.x - a.x) * e, a.y + (b.y - a.y) * e);
    });
    var pot = Poker.potTotal(t);
    Poker.write(c, "Pote " + pot, 480, 226, 18, I.text, "center", 600);
    if (pot > bets) Poker.drawChips(c, pot - bets, 300, 296, false);
    if (!h.board.length) Poker.write(c, "Mão " + h.no + "   blinds " + t.sb + "/" + t.bb + ante, 480, 290, 15, I.soft);
  } else {
    var e2 = Poker.ease((now - view.doneAt) / 600);
    h.results.forEach(function (r) { if (r.won) { var b = Poker.betXY(t, r.seat); Poker.drawChips(c, r.won, 300 + (b.x - 300) * e2, 296 + (b.y - 296) * e2); } });
    Poker.write(c, view.result, 480, 226, 17, I.amber, "center", 600);
  }
  if (t.mode === "tourney") Poker.write(c, "Nível " + (t.level + 1) + "   " + t.sb + "/" + t.bb + ante + "   sobe em " + (t.handsPerLevel - (t.handNo - 1) % t.handsPerLevel) + " mão(s)", 14, 18, 13, I.soft, "left");
  t.seats.forEach(function (s, i) { Poker.drawSeat(c, t, i, view, now); });
};
