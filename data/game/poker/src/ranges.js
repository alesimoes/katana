// Maos provaveis de cada adversario: um peso por combinacao, corrigido a cada acao pelo que se sabe do jogador (reads.js).
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.createRange = function (known) { var w = new Float32Array(Poker.COMBOS).fill(1); return Poker.removeCards(w, known); };
Poker.removeCards = function (w, cards) {
  Poker.comboCards.forEach(function (c, i) { if (cards.indexOf(c[0]) >= 0 || cards.indexOf(c[1]) >= 0) w[i] = 0; });
  return w;
};

Poker.soft = function (x, width) { return 1 / (1 + Math.exp(-x / width)); };
// chance da acao para uma mao na posicao q (0 = a melhor) quando o jogador aumenta a fracao r das maos e paga a fracao c
Poker.likelihood = function (action, q, r, c, width) {
  var up = Poker.soft(r - q, width), stay = Poker.soft(r + c - q, width);
  return action === "raise" ? 0.06 + 0.9 * up : action === "call" ? 0.03 + stay * (1 - 0.75 * up) : action === "check" ? 1 - 0.7 * up : 1 - 0.95 * stay;
};

// posicao de cada combinacao no bordo, pesada pela faixa atual; projetos contam como mao razoavel
Poker.boardOrder = function (w, board) {
  var s = Poker.allScores(board), id = [], q = new Float32Array(Poker.COMBOS).fill(1), sum = 0, acc = 0, i;
  for (i = 0; i < Poker.COMBOS; i++) if (w[i] > 0 && s[i]) { id.push(i); sum += w[i]; }
  var key = new Float64Array(s);
  id.sort(function (a, b) { return key[b] - key[a]; });
  for (var k = 0; k < id.length;) {            // maos iguais dividem a mesma posicao
    var e = k, tied = 0;
    while (e < id.length && key[id[e]] === key[id[k]]) tied += w[id[e++]];
    for (; k < e; k++) q[id[k]] = (acc + tied / 2) / sum;
    acc += tied;
  }
  if (board.length < 5) id.forEach(function (j) { if (q[j] > 0.3 && Poker.isDraw(Poker.comboCards[j], board)) q[j] = 0.3; });
  return q;
};
Poker.isDraw = function (hole, board) {
  var suits = [0, 0, 0, 0], ranks = 0, own = 0, all = hole.concat(board), i, k;
  all.forEach(function (c) { suits[c & 3]++; ranks |= 2 << (c >> 2); if (c >> 2 === 12) ranks |= 1; });
  if (suits[hole[0] & 3] === 4 || suits[hole[1] & 3] === 4) return true;
  hole.forEach(function (c) { own |= 2 << (c >> 2); });
  for (i = 1; i < 10; i++) { k = ranks >> i & 15; if (k === 15 && own >> i & 15) return true; }      // quatro seguidas
  return false;
};

// corrige a faixa depois de uma acao; spot e rates sao os de antes dela
Poker.updateRange = function (w, board, action, rates) {
  if (action === "fold") return w;
  var q = board.length ? Poker.boardOrder(w, board) : Poker.comboPct, width = board.length ? 0.07 : 0.035, top = 0, i;
  for (i = 0; i < Poker.COMBOS; i++) if (w[i] > 0) { w[i] *= Poker.likelihood(action, q[i], rates.raise, rates.call, width); if (w[i] > top) top = w[i]; }
  if (top > 0) for (i = 0; i < Poker.COMBOS; i++) w[i] /= top;
  return w;
};

// quanto da faixa resta, de 0 a 1 (numero efetivo de combinacoes)
Poker.rangeWidth = function (w) {
  var s = 0, q = 0;
  for (var i = 0; i < Poker.COMBOS; i++) { s += w[i]; q += w[i] * w[i]; }
  return q ? s * s / q / Poker.COMBOS : 0;
};
