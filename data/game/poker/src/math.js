// Ponte para a matematica em C (mathwasm.js): avaliador, percentil, equidade, contas de pote e rotulo de perfil.
// Nenhuma conta de poker e refeita aqui.
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.COMBOS = 1326;
Poker.CATEGORIES = ["carta alta", "par", "dois pares", "trinca", "sequência", "flush", "full house", "quadra", "straight flush"];
Poker.PROFILES = ["ainda sem leitura", "muito fechado", "fechado e agressivo", "solto e agressivo", "solto e pagador", "maníaco", "equilibrado"];

Poker.wasmBytes = function () {
  if (typeof Buffer !== "undefined") return Buffer.from(Poker.WASM, "base64");
  var s = atob(Poker.WASM), b = new Uint8Array(s.length);
  for (var i = 0; i < s.length; i++) b[i] = s.charCodeAt(i);
  return b;
};

Poker.useMath = function (instance) {
  var x = instance.exports, m = x.memory.buffer, i, a, b;
  x.pkw_init();
  Poker.x = x;
  Poker.mem = {
    cards: new Uint8Array(m, x.pkw_cards(), 8), ranges: new Float32Array(m, x.pkw_ranges(), 8 * Poker.COMBOS),
    out: new Float64Array(m, x.pkw_out(), 8), scores: new Uint32Array(m, x.pkw_scoreptr(), Poker.COMBOS)
  };
  Poker.comboCards = []; Poker.comboPct = new Float32Array(Poker.COMBOS);
  for (b = 1; b < 52; b++) for (a = 0; a < b; a++) { i = x.pkw_index(a, b); Poker.comboCards[i] = [a, b]; Poker.comboPct[i] = x.pkw_percentile(a, b); }
};
// no navegador a carga e assincrona (paginas nao podem compilar modulos grandes de uma vez); no node, os testes usam a direta
Poker.loadMath = function (done) {
  if (!done) return Poker.useMath(new WebAssembly.Instance(new WebAssembly.Module(Poker.wasmBytes()), {}));
  WebAssembly.instantiate(Poker.wasmBytes(), {}).then(function (r) { Poker.useMath(r.instance); done(); });
};

Poker.score = function (cards) { Poker.mem.cards.set(cards); return Poker.x.pkw_eval(cards.length) >>> 0; };
Poker.category = function (cards) { return Poker.x.pkw_category(Poker.score(cards)); };
Poker.handName = function (cards) {
  if (cards.length < 5) return cards[0] >> 2 === cards[1] >> 2 ? "par" : "carta alta";
  var v = Poker.score(cards), c = Poker.x.pkw_category(v);
  return c === 8 && (v & 8191) === 12 ? "royal flush" : Poker.CATEGORIES[c];
};
Poker.percentile = function (a, b) { return Poker.x.pkw_percentile(a, b); };
Poker.comboIndex = function (a, b) { return Poker.x.pkw_index(a, b); };
Poker.potOdds = function (pot, call) { return Poker.x.pkw_pot_odds(pot, call); };
Poker.evCall = function (pot, call, equity) { return Poker.x.pkw_ev_call(pot, call, equity); };

// ranges: por adversario, um numero (as melhores X) ou um vetor de 1326 pesos. r guarda a semente
Poker.equity = function (hole, board, ranges, iters, r) {
  var m = Poker.mem;
  for (var k = 0; k < ranges.length; k++) { if (typeof ranges[k] === "number") Poker.x.pkw_top(k, ranges[k]); else m.ranges.set(ranges[k], k * Poker.COMBOS); }
  m.cards.set(hole); m.cards.set(board, 2);
  var n = Poker.x.pkw_equity(board.length, ranges.length, iters, Math.floor(Poker.random(r) * 4294967295));
  if (!n) {                                    // faixas que nao cabem nas cartas que restam: maos quaisquer
    for (k = 0; k < ranges.length; k++) Poker.x.pkw_top(k, 1);
    m.cards.set(hole); m.cards.set(board, 2);
    n = Poker.x.pkw_equity(board.length, ranges.length, iters, 1);
  }
  return { win: m.out[0], tie: m.out[1], equity: m.out[2], error: m.out[3], samples: n };
};
// nota de todas as combinacoes com o bordo; 0 = combinacao impossivel
Poker.allScores = function (board) { Poker.mem.cards.set(board); Poker.x.pkw_scores(board.length); return Poker.mem.scores; };
