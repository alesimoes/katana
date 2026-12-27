// Testes das regras, da matematica e da sessao: node tests.js
const assert = require("assert"), fs = require("fs"), path = require("path"), vm = require("vm");
// os arquivos sao scripts comuns de pagina: aqui rodam no mesmo contexto, na mesma ordem
for (const f of ["cards", "mathwasm", "math", "table", "bots", "reads", "ranges", "advisor", "review", "session"]) vm.runInThisContext(fs.readFileSync(path.join(__dirname, "src", f + ".js"), "utf8"), f + ".js");
Poker.loadMath();
const C = Poker.cards, score = (h) => Poker.score(C(h));
const BOARD = "2c 7d 9h Js 3c";

// mesa com cartas marcadas: lugar do botao, maos por lugar e bordo
function table(stacks, button, hands, opts) {
  const n = stacks.length, t = Poker.createTable(Object.assign({ seed: 1, names: stacks.map((x, i) => "P" + i), stacks, sb: 5, bb: 10, human: -1 }, opts));
  t.button = (button + n - 1) % n;
  const deck = [], b = C(BOARD);
  for (let k = 1; k <= n; k++) deck.push(...C(hands[(button + k) % n]));
  const rest = Array.from({ length: 52 }, (x, c) => c).filter((c) => !deck.includes(c) && !b.includes(c));
  deck.push(rest[0], b[0], b[1], b[2], rest[1], b[3], rest[2], b[4]);
  return Poker.startHand(t, deck);
}
const runOut = (t) => { while (t.phase === "deal") Poker.advance(t); return t; };
// f = desiste, x = passa, c = paga, numero = aumenta para; abre as cartas quando a rodada fecha
const play = (t, ...acts) => acts.forEach((a) => { runOut(t); Poker.act(t, typeof a === "number" ? { type: "raise", to: a } : { type: { f: "fold", x: "check", c: "call" }[a] }); });
const stacksOf = (t) => t.seats.map((s) => s.stack);
const pots = (t) => t.hand.pots.map((p) => [p.amount, p.winners]);

const tests = {
  "ordem das categorias"() {
    const up = ["As Kd 9h 7c 5s 3d 2h", "2s 2d 9h 7c 5s Kd Qh", "2s 2d 3h 3c 5s Kd Qh", "2s 2d 2h 7c 5s Kd Qh", "As 2d 3h 4c 5s Kd Qh", "2s 4s 6s 8s Ts Kd Qh", "2s 2d 2h 3c 3s Kd Qh", "2s 2d 2h 2c 3s Kd Qh", "As 2s 3s 4s 5s Kd Qh"];
    up.forEach((h, i) => { assert.strictEqual(Poker.category(C(h)), i); if (i) assert.ok(score(h) > score(up[i - 1])); });
    assert.strictEqual(Poker.handName(C("As Ks Qs Js Ts 2d 3c")), "royal flush");
    assert.strictEqual(Poker.category(C("Qh Kd Ac 2s 3h 7d 9c")), 0);
  },
  "desempate por carta de apoio e empate exato"() {
    assert.ok(score("Ah Ad Kc 8s 7h 3d 2c") > score("As Ac Qc 8d 7s 3h 2d"));
    assert.strictEqual(score("Ah 2d Kc Ks Qh Qd Jc"), score("Ad 3c Kc Ks Qh Qd Jc"));
    assert.strictEqual(score("2h 3d Ac Kd Qs Jh Tc"), score("4h 4d Ac Kd Qs Jh Tc"));      // o bordo joga
    assert.strictEqual(score("Ah Ad Kc Kd Qc Qs 2h"), score("As Ac Kh Ks Qh Jd 2c"));      // so dois pares contam
    assert.ok(score("Kh Kd Kc 2s 2h 3d 4c") > score("Qh Qd Qc As Ah 3s 4d"));
    assert.ok(score("2h 3d 4c 5s 6h Kd 9c") > score("Ah 2d 3c 4s 5h Kd 9c"));
    assert.ok(score("As 9s 7s 5s 3s Kd Kh") > score("Ks Qs Js 9s 7s Ad Ah"));
  },
  "equidade conhecida de um par de ases"() {
    assert.ok(Math.abs(Poker.equity(C("As Ah"), [], [1], 40000, { seed: 3 }).equity - 0.852) < 0.012);
    assert.strictEqual(Poker.equity(C("As Ah"), C("Ad Ac 2h 7s 9d"), [1], 500, { seed: 3 }).equity, 1);
  },
  "um contra um: o botao e o small blind, age antes no pre-flop e depois nas outras ruas"() {
    const t = table([1000, 1000], 0, ["As Ah", "Kd Kc"]);
    assert.strictEqual(t.hand.sbSeat, 0); assert.strictEqual(t.toAct, 0);
    play(t, "c"); assert.strictEqual(t.toAct, 1);
    play(t, "x"); runOut(t); assert.strictEqual(t.hand.board.length, 3); assert.strictEqual(t.toAct, 1);
  },
  "o big blind tem a opcao"() {
    const t = table([1000, 1000, 1000, 1000], 0, ["As Ah", "Kd Kc", "4d 5c", "8d 8c"]);
    assert.strictEqual(t.toAct, 3);
    play(t, "c", "c", "c");
    assert.strictEqual(t.toAct, 2); assert.ok(Poker.legal(t).canCheck && Poker.legal(t).canRaise);
    play(t, "x"); assert.strictEqual(t.phase, "deal");
  },
  "se todos desistem o big blind leva sem mostrar"() {
    const t = table([1000, 1000, 1000], 0, ["As Ah", "Kd Kc", "4d 5c"]);
    play(t, "f", "f");
    assert.strictEqual(t.phase, "done"); assert.strictEqual(t.hand.showdown, false);
    assert.deepStrictEqual(stacksOf(t), [1000, 995, 1005]);
  },
  "o aumento minimo e o tamanho do ultimo aumento"() {
    const t = table([1000, 1000, 1000], 0, ["As Ah", "Kd Kc", "4d 5c"]);
    assert.strictEqual(Poker.legal(t).minTo, 20);
    play(t, 50); assert.strictEqual(Poker.legal(t).minTo, 90);
    assert.throws(() => Poker.act(t, { type: "raise", to: 89 }));
    play(t, 200); assert.strictEqual(Poker.legal(t).minTo, 350);
  },
  "all-in menor que o aumento minimo nao reabre para quem ja agiu"() {
    const t = table([1000, 1000, 130], 0, ["As Ah", "Kd Kc", "4d 5c"]);
    play(t, 100, "c", 130);
    assert.strictEqual(t.toAct, 0); assert.strictEqual(Poker.legal(t).canRaise, false); assert.strictEqual(Poker.legal(t).toCall, 30);
    assert.throws(() => Poker.act(t, { type: "raise", to: 400 }));
  },
  "dois all-ins curtos que somam um aumento inteiro reabrem"() {
    const t = table([150, 200, 1000, 1000], 0, ["As Ah", "Kd Kc", "4d 5c", "8d 8c"]);
    play(t, 100, 150, 200, "c");
    assert.strictEqual(t.toAct, 3); assert.strictEqual(Poker.legal(t).canRaise, true); assert.strictEqual(Poker.legal(t).minTo, 290);
  },
  "a parte que ninguem igualou volta"() {
    const t = table([1000, 300], 0, ["4h 5d", "As Ah"]);
    play(t, 1000, "c"); runOut(t);
    assert.deepStrictEqual(stacksOf(t), [700, 600]);
    assert.strictEqual(t.hand.log.find((e) => e.type === "refund").amount, 700);
  },
  "potes paralelos: cada um so ganha do que igualou"() {
    const t = table([100, 300, 1000, 1000], 3, ["As Ah", "Ks Kh", "Qs Qh", "8s 8h"]);
    play(t, 1000, "c", "c", "c"); runOut(t);
    assert.deepStrictEqual(pots(t), [[400, [0]], [600, [1]], [1400, [2]]]);
    assert.deepStrictEqual(stacksOf(t), [400, 600, 1400, 0]);
  },
  "quem desiste deixa fichas mas nao disputa"() {
    const t = table([100, 1000, 1000, 1000], 3, ["As Ah", "Ks Kh", "Qs Qh", "8s 8h"]);
    play(t, 100, "c", "c", "c", 200, "c", "f", "x", "x", "x", "x"); runOut(t);
    assert.deepStrictEqual(t.hand.pots.map((p) => [p.amount, p.seats]), [[400, [0, 1, 2]], [400, [1, 2]]]);
    assert.deepStrictEqual(stacksOf(t), [400, 1100, 700, 900]);
  },
  "empate no pote principal com outro vencedor no paralelo"() {
    const t = table([100, 100, 500, 500], 3, ["As Kh", "Ad Kc", "Qs Th", "5s 4h"]);
    play(t, 500, "c", "c", "c"); runOut(t);
    assert.deepStrictEqual(pots(t), [[400, [0, 1]], [800, [2]]]);
    assert.deepStrictEqual(stacksOf(t), [200, 200, 800, 0]);
  },
  "ficha impar vai ao primeiro a esquerda do botao"() {
    const t = table([1000, 1000, 1000], 1, ["As Kh", "4h 5d", "Ad Kc"]);
    play(t, 25, "c", "c", "x", "x", "x", "x", "x", "x", "x", "x", "x"); runOut(t);
    assert.deepStrictEqual(pots(t), [[75, [2, 0]]]);
    assert.deepStrictEqual(stacksOf(t), [1012, 975, 1013]);
  },
  "blind maior que a pilha: ninguem paga mais do que o all-in vale"() {
    const t = table([1000, 3], 0, ["As Ah", "Kd Kc"]);
    assert.strictEqual(t.phase, "deal"); runOut(t);
    assert.deepStrictEqual(stacksOf(t), [1003, 0]);
  },
  "no fim, quem apostou mostra primeiro e quem perde esconde"() {
    const t = table([1000, 1000], 0, ["As Ah", "4d 5h"]);
    play(t, "c", "x", "x", "x", "x", "x", "x", 50, "c"); runOut(t);
    assert.deepStrictEqual(t.hand.log.filter((e) => e.type === "show").map((e) => e.seat), [0]);
  },
  "torneio: dois eliminados na mesma mao, a pilha maior fica na frente"() {
    const t = table([1000, 200, 100], 0, ["As Ah", "Kd Kc", "4d 5h"], { mode: "tourney" });
    play(t, 200, "c", "c"); runOut(t);
    assert.strictEqual(t.over, true); assert.deepStrictEqual(t.places, [0, 1, 2]);
  },
  "nomes das posicoes"() {
    const t = Poker.createTable({ seed: 1, names: "abcdefghi".split(""), human: -1 }); t.button = 8; Poker.startHand(t);
    assert.deepStrictEqual(t.seats.map((s, i) => Poker.position(t, i)), ["BTN", "SB", "BB", "UTG", "UTG+1", "UTG+2", "LJ", "HJ", "CO"]);
  },
  "a previsao soma um e nao olha cartas nem estilo"() {
    const g = Poker.createSession({ seed: 5, seats: 6, human: -1 }); Poker.newHand(g);
    const s = g.table.seats[g.table.toAct], a = Poker.foresee(g.table, g.reads[s.name]);
    s.hole = null; g.bots[s.name].style = "maniac";
    assert.deepStrictEqual(Poker.foresee(g.table, g.reads[s.name]), a);
    assert.ok(Math.abs(Object.values(a.withRead.chances).reduce((x, y) => x + y) - 1) < 1e-9);
  },
  "o conselho nao olha as cartas dos bots"() {
    const g = Poker.createSession({ seed: 11, seats: 3 }); Poker.newHand(g);
    while (Poker.stepSession(g));
    assert.ok(g.advice);
    g.rng.seed = 9; const a = JSON.stringify(Poker.advise(g.table, g));
    g.table.seats.forEach((s, i) => { if (i) s.hole = null; }); g.bots = null;
    g.rng.seed = 9; assert.strictEqual(JSON.stringify(Poker.advise(g.table, g)), a);
  },
  "conselho: ases aumentam; carta alta fraca contra all-in no river desiste"() {
    const info = (t) => ({ rng: { seed: 1 }, reads: { P0: Poker.createRead("P0"), P1: Poker.createRead("P1") }, ranges: t.seats.map(() => Poker.createRange(t.seats[t.toAct].hole)) });
    let t = table([1000, 1000], 0, ["As Ah", "Kd Kc"]);
    assert.strictEqual(Poker.advise(t, info(t)).best.type, "raise");
    t = table([1000, 1000], 0, ["As Ah", "4d 5h"]);
    play(t, "c", "x", "x", "x", "x", "x", "x", 990); assert.strictEqual(t.toAct, 1);
    assert.strictEqual(Poker.advise(t, info(t)).best.type, "fold");
  },
  "so bots: fichas conservadas, potes certos, mesma semente igual, torneio termina"() {
    const run = (seed, seats, mode, hands) => {
      const g = Poker.createSession({ seed, seats, mode, human: -1 }), t = g.table, sum = (f) => t.seats.reduce((a, s) => a + f(s), 0);
      for (let h = 0; h < hands && !t.over; h++) {
        Poker.newHand(g); let guard = 0;
        while (Poker.stepSession(g)) assert.ok(++guard < 400, "mao sem fim");
        assert.strictEqual(t.phase, "done");
        assert.strictEqual(sum((s) => s.stack), sum((s) => s.bought));
        assert.ok(t.seats.every((s) => s.stack >= 0 && Number.isInteger(s.stack)));
        assert.strictEqual(t.hand.pots.reduce((a, p) => a + p.amount, 0), sum((s) => s.dealt ? s.total : 0));
      }
      return g;
    };
    for (let n = 2; n <= 8; n++) run(100 + n, n, "cash", 40);
    assert.deepStrictEqual(run(7, 6, "cash", 15).table, run(7, 6, "cash", 15).table);
    for (let n = 2; n <= 8; n += 3) { const g = run(40 + n, n, "tourney", 600); assert.ok(g.table.over, "torneio sem fim"); assert.strictEqual(new Set(g.table.places).size, n); }
  },
  "mesa de 9 com a pessoa: a revisao guarda cada decisao"() {
    const g = Poker.createSession({ seed: 21, seats: 9 }); let mine = 0, noted = 0;
    for (let h = 0; h < 25; h++) {
      if (g.table.seats[0].stack < 200) Poker.rebuy(g.table, 0);
      Poker.newHand(g);
      while (g.table.phase !== "done") if (!Poker.stepSession(g)) {
        assert.ok(g.advice.options.every((o) => Number.isFinite(o.value)));
        Poker.humanAct(g, g.advice.best); mine++;
      }
      noted += g.review.length;
      assert.ok(g.review.every((n) => n.loss < 1e-6)); assert.ok(Poker.handLines(g.story[h]).length > 2);
    }
    assert.ok(mine > 10); assert.strictEqual(mine, noted); assert.strictEqual(Poker.summary(g.story).hands, 25);
  }
};

let failed = 0;
for (const name of Object.keys(tests)) {
  try { tests[name](); } catch (e) { failed++; console.log("FAIL " + name + ": " + (process.env.TRACE ? e.stack : e.message)); }
}
console.log(Object.keys(tests).length - failed + " passed, " + failed + " failed");
process.exit(failed ? 1 : 0);
