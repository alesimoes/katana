// Joga o jogo de verdade, com inimigos, por jogadores de mentira: node playtest.js [--runs N] [--steps milhares] [--cpu segundos] [--tune] [--json]
// Tres jogadores: cuidadoso, medio e afobado; mudam o tempo de reacao, o quanto erram e se recuam entre um golpe e outro.
// De cima, andam pelo caminho ate o proximo objetivo. De lado, repetem as teclas da prova atacando, sem o empurrao dos golpes: e um piso de habilidade.
// --tune procura o fator de vida e forca dos inimigos que poe o medio na faixa da dificuldade. Nao preve uma pessoa: compara jogos e acha extremos.
if (process.env.KATANA_GAME) globalThis.Mech = require(process.env.KATANA_GAME); else require("./load.js");
const Mech = globalThis.Mech, D = Mech.RULES, W = Mech.world.load(D, Mech.LEVELS), C = Mech.control, N = Mech.nav, S = Mech.CELL;
const arg = (n, d) => { const i = process.argv.indexOf("--" + n); return i < 0 ? d : parseInt(process.argv[i + 1], 10) || d; }, has = n => process.argv.includes("--" + n);
const WHO = { careful: { slow: 6, err: 3, back: 80 }, average: { slow: 12, err: 8, back: 45 }, careless: { slow: 20, err: 18, back: 10 } };
const BAND = { 75: [85, 100], 100: [65, 90], 130: [40, 70] }[D.hard], stop = 1e6 * arg("cpu", 600), MAX = 60 * 90 * Mech.LEVELS.length;
if (D.view === "side") for (const k in D.attacks) D.attacks[k].knock = 0;

let left = 1000 * arg("steps", 4000);                              // o limite e em passos, nao em segundos: o mesmo jogo da sempre o mesmo ajuste
const keys = (dx, dy, t) => (dx > t ? 2 : dx < -t ? 1 : 0) | (dy > t ? 8 : dy < -t ? 4 : 0);
function way(w, p, lv, open, here) {                                // o que falta pegar, o mais perto primeiro; depois a saida; sem nada, os inimigos
  let best = [], goal = [];
  w.props.forEach(t => {
    const role = D.things[t.id].role, to = t.y * lv.w + t.x;
    if (!t.on || !(role === "key" || role === "goal" || t.id === D.win.all || t.id === D.win.got || (role === "heal" && p.hp * 2 < p.stats.hp))) return;
    const q = to === here ? [here] : N.path(lv, open, here, to, 4000);
    if (q.length === 0) return;
    if (role === "goal") goal = q; else if (best.length === 0 || q.length < best.length) best = q;
  });
  if (best.length === 0 && (goal.length === 0 || D.win.clear) && w.foes.length > 0) best = N.path(lv, open, here, Mech.cell(C.cy(w.foes[0])) * lv.w + Mech.cell(C.cx(w.foes[0])), 4000);
  return best.length > 0 ? best : goal;
}
function think(w, b, who) {
  const p = w.players[0], lv = W.levels[w.stage], hit = Mech.world.weapon(p, D), cx = C.cx(p), cy = C.cy(p);
  if (p.hp <= 0) { b.way = null; b.run = b.at = 0; b.stage = w.stage; w.spawn = lv.start.slice(); return 0; }
  const heal = p.hp * 2 < p.stats.hp && p.bag.findIndex(s => D.items[s.id].heal > 0);      // abre a mochila e usa a cura
  if (p.ui !== null) return w.tick % 2 ? 0 : p.ui.is !== "bag" || typeof heal !== "number" || heal < 0 ? 256 : p.ui.at === heal ? 64 : 8;
  if (lv.side) {
    if (b.stage !== w.stage) { b.stage = w.stage; b.run = b.at = 0; }
    const q = Mech.LEVELS[w.stage].proof;
    if (b.run >= q.length) return 32;
    const m = q[b.run][0];
    if (++b.at >= q[b.run][1]) { b.run++; b.at = 0; }
    return m | 32;
  }
  if (typeof heal === "number" && heal >= 0 && !b.last256) { b.last256 = 1; return 256; }
  b.last256 = 0;
  if (w.tick % who.slow !== 0 && b.stage === w.stage) return b.keep;      // entre uma decisao e outra, segue como estava
  b.stage = w.stage;
  if (Mech.int(b, 100) < who.err) return b.keep = 1 << Mech.int(b, 4);
  let foe = null, near = 1 << 30;
  w.foes.forEach(e => { const d = Mech.len(C.cx(e) - cx, C.cy(e) - cy); if (d < near && N.sight(lv, w.open, cx, cy, C.cx(e), C.cy(e))) { near = d; foe = e; } });
  if (foe && near < hit.reach + foe.w) {
    const dx = C.cx(foe) - cx, dy = C.cy(foe) - cy, close = Math.min(3 * S, hit.reach) * 3 / 4, t = Math.max(Math.abs(dx), Math.abs(dy)) / 2;
    if (near < close && (p.wait > who.slow || hit.kind === "shot" || foe.wind > 0) && Mech.int(b, 100) < who.back) {      // recua; encurralado, escapa de lado
      let m = keys(-dx, -dy, t); const x = (m & 2 ? 1 : 0) - (m & 1), y = (m & 8 ? 1 : 0) - (m & 4 ? 1 : 0);
      if (C.hits(lv, w.open, p.x + x * 4096, p.y + y * 4096, p.w, p.h)) m = Math.abs(dx) > Math.abs(dy) ? 4 << Mech.int(b, 2) : 1 << Mech.int(b, 2);
      return b.keep = m | 32;
    }
    return b.keep = 32 | (hit.kind === "shot" ? 0 : near > foe.w ? keys(dx, dy, t) : 0);
  }
  const here = Mech.cell(cy) * lv.w + Mech.cell(cx), open = Object.assign({}, w.open);
  w.props.forEach(t => { const d = D.things[t.id]; if (d.role === "door" && w.keys[d.needs]) open[t.y * lv.w + t.x] = 1; });
  if (!b.way || w.tick % 60 < who.slow) b.way = way(w, p, lv, open, here);
  while (b.way.length > 1 && b.way[0] === here) b.way.shift();
  return b.keep = null, b.walk = 1, -1;
}
function game(seed, who, ms) {
  const w = Mech.world.create(W, seed, 1, 0), b = { rng: seed * 77, stage: -1, run: 0, at: 0, way: null, keep: 0, walk: 0, last256: 0 };
  while (!w.over && !w.won && w.tick < MAX) {
    if (w.z) { const s = w.stage; Mech.LEVELS[s].proof.forEach(k => { for (let i = 0; i < k[1]; i++) Mech.world.step(w, [k[0]], W); }); if (w.stage === s && !w.won) break; continue; }
    const stage = w.stage;
    let m = b.keep === null && w.tick % who.slow !== 0 && w.players[0].hp > 0 && w.players[0].ui === null ? -1 : think(w, b, who);
    if (m === -1) {                                                 // andando: corrige o rumo a cada passo, senao raspa nas quinas
      const p = w.players[0], lv = W.levels[stage];
      m = 0;
      if (b.way && b.way.length > 0) {
        const x = (b.way[0] % lv.w) * S + 4096 - C.cx(p), y = Mech.div(b.way[0], lv.w) * S + 4096 - C.cy(p);
        if (Math.abs(x) < 900 && Math.abs(y) < 900) b.way.shift(); else m = keys(x, y, 500);
      }
    }
    Mech.world.step(w, [m], W);
    if (w.stage !== stage) { b.way = null; b.keep = 0; }
    if (--left < 0) return null;
    if (w.tick % 600 === 0 && process.cpuUsage().user > stop) { console.log("playtest: stopped by --cpu"); process.exit(3); }
  }
  return w;
}
function rate(who, runs) {
  const r = { win: 0, over: 0, late: 0, seconds: 0, stages: {}, n: 0, kills: 0 };
  for (let i = 1; i <= runs; i++) {
    const w = game(i, WHO[who], 0);
    if (w === null) break;
    r.n++; r.seconds += w.tick / 60;
    for (const k in w.kills) r.kills += w.kills[k];
    if (w.won) r.win++; else { if (w.over) r.over++; else r.late++; r.stages[w.stage + 1] = (r.stages[w.stage + 1] || 0) + 1; }
  }
  r.pct = r.n ? Math.round(100 * r.win / r.n) : -1;
  return r;
}
const FOES = Object.keys(D.things).filter(k => D.things[k].role === "enemy"), BASE = JSON.parse(JSON.stringify(FOES.map(k => [D.things[k].stats, D.things[k].touch])));
const scale = f => FOES.forEach((k, i) => {                         // f em por cento
  const s = D.things[k].stats, up = v => v > 0 ? Math.max(1, Mech.div(v * f, 100)) : 0;
  s.hp = up(BASE[i][0].hp); s.atk = up(BASE[i][0].atk);
  if (BASE[i][1] === BASE[i][0].atk) D.things[k].touch = s.atk;
});

const runs = arg("runs", 20), out = { runs, band: BAND };
for (const who in WHO) {
  const r = rate(who, runs);
  out[who] = r.pct;
  if (!has("json")) console.log("playtest: " + who + " player won " + r.win + " of " + r.n + " (" + r.over + " lost, " + r.late + " out of time); " + (r.n ? Math.round(r.seconds / r.n) + " s and " + (r.kills / r.n).toFixed(1) + " kills per game" : "no time to play") +
    (Object.keys(r.stages).length ? "; ended in level " + JSON.stringify(r.stages) : ""));
}
if (has("tune") && FOES.length > 0 && out.average >= 0 && (out.average < BAND[0] || out.average > BAND[1])) {
  const mid = (BAND[0] + BAND[1]) / 2;
  let lo = 10, hi = 600, best = 100, got = out.average;
  for (let i = 0; i < 9; i++) {
    const f = i === 0 ? (got > mid ? 200 : 50) : Math.floor(Math.sqrt(lo * hi));
    scale(f);
    const v = rate("average", runs);
    if (v.n < runs) break;                                          // acabou o tempo: fica com o melhor ate aqui
    if (Math.abs(v.pct - mid) < Math.abs(got - mid)) { got = v.pct; best = f; }
    if (v.pct >= BAND[0] && v.pct <= BAND[1]) break;
    if (v.pct > mid) lo = f; else hi = f;
  }
  scale(best);
  out.factor = best; out.reached = got; out.patch = { things: {} };
  FOES.forEach(k => { const s = D.things[k].stats, h = v => Math.max(1, Math.round(1000 * v / D.hard) / 10); out.patch.things[k] = s.atk > 0 ? { health: h(s.hp), power: h(s.atk) } : { health: h(s.hp) }; });
}
if (has("json")) console.log(JSON.stringify(out));
else if (out.patch) console.log("playtest: with enemies at " + out.factor + "% the average player wins " + out.reached + "% (wanted " + BAND.join(" to ") + "%). Change for game.json: " + JSON.stringify(out.patch));
