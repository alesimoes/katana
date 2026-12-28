// world: junta as mecanicas num estado so. step(w, teclas, game) avanca 1/60 s; w e dado puro (copia, grava, desfaz e refaz na rede).
// game = Mech.world.load(regras, fases) nao muda durante o jogo.
Mech.world = {
  load: function (def, levels) {
    return { def: def, levels: levels.map(function (l) {
      var lv = { w: l.w, h: l.h, rows: l.rows, start: l.start, things: [], side: def.view === "side", door: {}, avoid: {}, risky: 0 };
      l.things.forEach(function (t) {
        var role = def.things[t.id].role, i = t.y * l.w + t.x;
        lv.things.push({ id: t.id, x: t.x, y: t.y, role: role });
        if (role === "door") lv.door[i] = t.id;
        if (role === "hazard") { lv.avoid[i] = 1; lv.risky = 1; }
      });
      return lv;
    }) };
  },

  create: function (game, seed, players, peace) {                   // peace = 1: sem inimigos, para repetir a prova de que da para terminar
    var def = game.def, w = { tick: 0, rng: seed >>> 0, stage: 0, score: 0, players: [], foes: [], shots: [], drops: [], props: [], open: {}, flags: {}, keys: {},
      quests: Mech.story.quests(def), stock: Mech.economy.open(def), kills: {}, got: {}, wave: 0, waves: 0, rest: 0, reached: "", spawn: [0, 0],
      events: [], noise: [], z: null, peace: peace, over: false, won: false };
    for (var i = 0; i < players; i++) {
      var p = Mech.control.body(0, 0, def.size[0], def.size[1]);
      p.who = i; p.level = 1; p.xp = 0; p.points = 0; p.money = def.money; p.bag = []; p.wear = {}; p.skills = {}; p.lives = def.lives;
      p.hurt = 0; p.safe = def.safe; p.wait = 0; p.wind = 0; p.fx_ = {}; p.stun = 0; p.pace = 100; p.angry = 0; p.ui = null; p.last = 0; p.down = 0;
      def.kit.forEach(function (k) { Mech.items.add(p.bag, def, k[0], k[1]); });
      p.stats = Mech.progress.stats(p, def); p.hp = p.stats.hp;
      w.players.push(p);
    }
    Mech.story.auto(w, def);
    Mech.world.enter(w, game, 0);
    return w;
  },

  place: function (w, p, game) {                                    // poe o jogador no ponto de volta, lado a lado
    var x = w.spawn[0] * Mech.CELL + 4096, y = (w.spawn[1] + 1) * Mech.CELL - p.h;
    p.x = x - Mech.div(p.w, 2); p.y = game.def.view === "side" ? y : w.spawn[1] * Mech.CELL + 4096 - Mech.div(p.h, 2);
    p.vx = 0; p.vy = 0; p.ground = 0; p.wall = 0; p.rise = 0; p.dash = 0; p.wind = 0; p.fx_ = {};
    p.coyote = 0; p.buffer = 0; p.air = 0; p.held = 0; p.dashWait = 0;
  },
  enter: function (w, game, n) {
    var lv = game.levels[n], def = game.def;
    w.stage = n; w.foes = []; w.shots = []; w.drops = []; w.props = []; w.open = {}; w.keys = {}; w.got = {}; w.reached = ""; w.spawn = lv.start.slice();
    w.wave = 0; w.waves = w.peace ? 0 : def.waves.length; w.rest = 60; w.z = null;
    lv.things.forEach(function (t) {
      if (t.role === "enemy") { if (!w.peace) Mech.world.foe(w, def, t.id, t.x, t.y); }
      else if (t.role !== "block" && t.role !== "target") w.props.push({ id: t.id, x: t.x, y: t.y, on: 1 });
    });
    if (def.view === "grid") w.z = Mech.puzzle.create(lv);
    w.players.forEach(function (p) { Mech.world.place(w, p, game); });
  },
  foe: function (w, def, id, c, r) {
    var d = def.things[id], e = Mech.control.body(c * Mech.CELL + 4096, r * Mech.CELL + 4096, d.size[0], d.size[1]);
    if (def.view === "side" && !d.fly) e.y = (r + 1) * Mech.CELL - e.h;
    e.id = id; e.hx = e.x; e.hy = e.y; e.stats = Mech.clone(d.stats); e.hp = d.stats.hp; e.hurt = 0; e.safe = 6; e.wait = 0; e.wind = 0; e.fx_ = {}; e.stun = 0; e.pace = 100;
    e.angry = 0; e.seen = -1; e.who = 0; e.mem = 0; e.lx = 0; e.ly = 0; e.goal = ""; e.fire = 0; e.mind = {}; e.path = []; e.to = -1; e.walk = 0; e.dx = 0; e.dy = 0;
    e.slot = Mech.int(w, Mech.brain.EVERY);
    w.foes.push(e);
  },

  touches: function (b, t) {                                        // caixa de 0,6 celula no meio da celula da coisa
    return Mech.control.overlap(b, t.x * Mech.CELL + 1638, t.y * Mech.CELL + 1638, 4916, 4916);
  },
  touch: function (w, p, game) {
    var def = game.def, lv = game.levels[w.stage];
    for (var i = 0; i < w.props.length; i++) {
      var t = w.props[i], d = def.things[t.id];
      if (!t.on) continue;
      if (d.role === "door") {
        if (w.keys[d.needs] && Mech.control.overlap(p, t.x * Mech.CELL - 512, t.y * Mech.CELL - 512, Mech.CELL + 1024, Mech.CELL + 1024)) {
          t.on = 0; w.open[t.y * lv.w + t.x] = 1; w.events.push("open");
        }
        continue;
      }
      if (!Mech.world.touches(p, t)) continue;
      if (d.role === "goal") { w.reached = t.id; Mech.story.tell(w, "reach", t.id, 1, def); }
      else if (d.role === "checkpoint") { if (w.spawn[0] !== t.x || w.spawn[1] !== t.y) { w.spawn = [t.x, t.y]; w.events.push("checkpoint"); } }
      else if (d.role === "hazard") {
        if (p.hurt === 0 && p.dash === 0) { p.hp = Math.max(0, p.hp - d.damage); p.hurt = p.safe; w.events.push("hit"); }
      } else if (d.role === "key") { w.keys[t.id] = 1; t.on = 0; w.events.push("key"); Mech.story.tell(w, "collect", t.id, 1, def); }
      else if (d.role === "heal") { if (p.hp < p.stats.hp) { p.hp = Math.min(p.stats.hp, p.hp + d.heal); t.on = 0; w.events.push("heal"); } }
      else if (d.role === "boost") { if (w.peace) continue; p.fx_[d.effect] = def.effects[d.effect].time; t.on = 0; w.events.push("boost"); }
      else if (d.role === "collect") {
        if (d.item !== "" && !w.peace && Mech.items.add(p.bag, def, d.item, 1) > 0) { w.events.push("full"); continue; }
        t.on = 0; w.got[t.id] = (w.got[t.id] || 0) + 1; w.score += d.score; p.money += d.money;
        w.events.push("collect"); Mech.story.tell(w, "collect", t.id, 1, def);
      }
    }
  },
  use: function (w, p, game) {                                      // fala, compra ou abre o que esta mais perto
    var def = game.def, best = null, near = 0;
    w.props.forEach(function (t) {
      var role = def.things[t.id].role, d = Mech.len(t.x * Mech.CELL + 4096 - Mech.control.cx(p), t.y * Mech.CELL + 4096 - Mech.control.cy(p));
      if (t.on && (role === "npc" || role === "shop" || role === "chest") && d < 12288 && (best === null || d < near)) { best = t; near = d; }
    });
    if (best === null) return;
    var d = def.things[best.id];
    if (d.role === "npc") Mech.story.talk(w, p, d.talk, def);
    else if (d.role === "shop") p.ui = { is: "shop", id: d.shop, node: "", at: 0 };
    else {
      best.on = 0; w.events.push("chest"); p.money += d.money;
      for (var i = 0; i < d.rolls; i++) Mech.world.drop(w, Mech.items.loot(w, d.loot), best.x * Mech.CELL + 4096, best.y * Mech.CELL + 4096);
    }
  },
  drop: function (w, l, x, y) { if (l !== null) w.drops.push({ id: l.id, n: l.n, x: x - 1536, y: y - 1536, w: 3072, h: 3072, left: 3600 }); },

  // o que o jogador p ve no painel: { title, text, options: [{ text, act, id }] }, ou null
  menu: function (w, p, game) {
    var def = game.def, o = [], u = p.ui, seen = {}, id;
    if (u === null) return null;
    if (u.is === "talk") {
      Mech.story.options(w, p, def).forEach(function (x) { o.push({ text: x.text, act: "say", id: "" }); });
      if (o.length === 0) o.push({ text: "...", act: "close", id: "" });
      return { title: def.talks[u.id].name, text: def.talks[u.id].nodes[u.node].text, options: o };
    }
    if (u.is === "shop") {
      for (id in w.stock[u.id]) if (w.stock[u.id][id] > 0) o.push({ text: "+ " + def.items[id].name + "  " + Mech.economy.price(w, def, u.id, id), act: "buy", id: id });
      p.bag.forEach(function (s) {
        if (!seen[s.id] && def.items[s.id].kind !== "key") o.push({ text: "- " + def.items[s.id].name + "  " + Mech.economy.offer(w, def, u.id, s.id), act: "sell", id: s.id });
        seen[s.id] = 1;
      });
      o.push({ text: "x", act: "close", id: "" });
      return { title: def.shops[u.id].name, text: "$ " + p.money, options: o };
    }
    p.bag.forEach(function (s) { o.push({ text: def.items[s.id].name + " x" + s.n + (p.wear.weapon === s.id || p.wear.armor === s.id ? " *" : ""), act: "use", id: s.id }); });
    for (id in def.recipes) if (Mech.items.craft(Mech.clone(p), def, id)) o.push({ text: "> " + def.items[def.recipes[id].item].name, act: "craft", id: id });
    for (id in def.skills) if (Mech.progress.canLearn(p, def, id)) o.push({ text: "^ " + def.skills[id].name, act: "learn", id: id });
    o.push({ text: "x", act: "close", id: "" });
    return { title: "Lv " + p.level, text: "$ " + p.money, options: o };
  },
  panel: function (w, p, press, game) {
    var def = game.def, m = Mech.world.menu(w, p, game), n = m.options.length;
    p.ui.at = Math.min(p.ui.at, n - 1);
    if (press & 256) { p.ui = null; return; }
    if (press & 4) p.ui.at = (p.ui.at + n - 1) % n;
    if (press & 8) p.ui.at = (p.ui.at + 1) % n;
    if (!(press & (16 | 32 | 64))) return;
    var o = m.options[p.ui.at], ev = "";
    if (o.act === "close") p.ui = null;
    else if (o.act === "say") Mech.story.choose(w, p, p.ui.at, def);
    else if (o.act === "buy") ev = Mech.economy.buy(w, p, def, p.ui.id, o.id) ? "coin" : "no";
    else if (o.act === "sell") ev = Mech.economy.sell(w, p, def, p.ui.id, o.id) ? "coin" : "no";
    else if (o.act === "use") ev = Mech.items.use(p, def, o.id) || "no";
    else if (o.act === "craft") ev = Mech.items.craft(p, def, o.id) ? "craft" : "no";
    else if (o.act === "learn") ev = Mech.progress.learn(p, def, o.id) ? "level" : "no";
    if (ev !== "") w.events.push(ev);
  },

  weapon: function (p, def) { return def.attacks[p.wear.weapon || "player"]; },
  // mira: ao atacar, vira para o inimigo visivel mais perto que a arma alcanca (teclado so da oito direcoes)
  aim: function (w, p, hit, lv) {
    var best = null, near = 0, x = Mech.control.cx(p), y = Mech.control.cy(p);
    w.foes.forEach(function (e) {
      var d = Mech.len(Mech.control.cx(e) - x, Mech.control.cy(e) - y);
      if (d <= hit.reach + e.w && (best === null || d < near) && Mech.nav.sight(lv, w.open, x, y, Mech.control.cx(e), Mech.control.cy(e))) { best = e; near = d; }
    });
    if (best === null || near === 0) return;
    var v = Mech.toward(Mech.control.cx(best) - x, Mech.control.cy(best) - y, 256);
    p.fx = v[0]; p.fy = v[1];
    if (v[0] !== 0) p.face = Mech.sign(v[0]);
  },
  player: function (w, p, m, game) {
    var def = game.def, lv = game.levels[w.stage], press = m & ~p.last, c = def.control;
    p.last = m;
    if (p.hp <= 0) {
      if (p.down === 0) { p.down = 90; p.ui = null; p.lives--; w.events.push("dead"); }
      p.down--;
      if (p.down === 0) {
        if (p.lives <= 0) { p.down = 1; return; }
        p.hp = p.stats.hp; Mech.world.place(w, p, game); p.hurt = 120;
      }
      return;
    }
    if (p.hurt > 0) p.hurt--;
    if (p.ui !== null) { Mech.world.panel(w, p, press, game); m = 0; press = 0; }
    else if (press & 256) { p.ui = { is: "bag", id: "", node: "", at: 0 }; m = 0; press = 0; }
    Mech.combat.effects(w, p, def);
    if (p.stun) { m = 0; press = 0; }
    var pace = Mech.div(p.stats.speed * p.pace, 100);
    if (pace !== 100) { c = Mech.clone(c); c.speed = Mech.div(c.speed * pace, 100); }
    if (def.view === "side") Mech.control.side(p, m, c, lv, w.open); else Mech.control.top(p, m, c, lv, w.open);
    if (lv.side && p.y > lv.h * Mech.CELL) p.hp = 0;
    if (def.aim && (m & 32) && p.wait <= 1 && p.wind === 0) Mech.world.aim(w, p, Mech.world.weapon(p, def), lv);
    Mech.combat.attack(w, p, p.stats.atk, Mech.world.weapon(p, def), m & 32, w.foes, def, 0);
    if (press & 32) w.noise.push([Mech.control.cx(p), Mech.control.cy(p), def.loud]);
    Mech.world.touch(w, p, game);
    if ((press & 64) && p.ui === null) Mech.world.use(w, p, game);
    w.drops = w.drops.filter(function (d) {
      if (!Mech.control.overlap(p, d.x, d.y, d.w, d.h)) return true;
      if (d.id === "money") { p.money += d.n; w.events.push("coin"); return false; }
      var left = Mech.items.add(p.bag, def, d.id, d.n);
      if (left < d.n) { w.events.push("collect"); Mech.story.tell(w, "collect", d.id, d.n - left, def); }
      d.n = left;
      return left > 0;
    });
  },
  foes: function (w, game) {
    var def = game.def, lv = game.levels[w.stage], b = Mech.crowd.buckets(w.foes), i, e, d;
    for (i = 0; i < w.foes.length; i++) {
      e = w.foes[i]; d = def.things[e.id];
      if (e.hurt > 0) e.hurt--;
      Mech.combat.effects(w, e, def);
      if ((w.tick + e.slot) % Mech.brain.EVERY === 0) { Mech.sense.update(w, lv, e, d.sense); Mech.brain.think(w, e, d, lv); }
      Mech.brain.move(w, i, d, lv, b);
      if (!e.stun) Mech.combat.attack(w, e, e.stats.atk, d.attack, e.fire, w.players, def, 1);
      if (d.touch > 0) for (var k = 0; k < w.players.length; k++)
        if (Mech.control.overlap(e, w.players[k].x, w.players[k].y, w.players[k].w, w.players[k].h)) Mech.combat.strike(w, d.touch, w.players[k], def.attacks.touch, Mech.control.cx(e), Mech.control.cy(e), def);
      if (lv.side && e.y > lv.h * Mech.CELL) e.hp = 0;
    }
    w.foes = w.foes.filter(function (e) {
      if (e.hp > 0) return true;
      var d = def.things[e.id], x = Mech.control.cx(e), y = Mech.control.cy(e);
      w.kills[e.id] = (w.kills[e.id] || 0) + 1; w.score += d.score; w.events.push("kill");
      if (d.money > 0) Mech.world.drop(w, { id: "money", n: d.money }, x - 2048, y);
      Mech.world.drop(w, Mech.items.loot(w, d.loot), x + 2048, y);
      w.players.forEach(function (p) { if (p.hp > 0 && Mech.progress.gain(p, def, d.xp) > 0) w.events.push("level"); });
      Mech.story.tell(w, "kill", e.id, 1, def);
      return false;
    });
    w.drops = w.drops.filter(function (d) { d.left--; return d.left > 0; });
  },
  wave: function (w, game) {                                        // onda seguinte quando a anterior acabou
    if (w.waves === 0 || w.foes.length > 0) return;
    if (w.rest > 0) { w.rest--; return; }
    var def = game.def, spots = game.levels[w.stage].things.filter(function (t) { return t.role === "spawn"; });
    def.waves[w.wave].forEach(function (g) {
      for (var i = 0; i < g[1] && spots.length > 0; i++) { var s = spots[Mech.int(w, spots.length)]; Mech.world.foe(w, def, g[0], s.x, s.y); }
    });
    w.wave++; w.waves--; w.rest = 120; w.events.push("wave");
  },
  grid: function (w, m, game) {                                     // quebra-cabeca: um passo por toque, repete se segurar
    var p = w.players[0], z = w.z, lv = game.levels[w.stage], press = m & ~p.last, D = [2, 8, 1, 4], r = "";
    p.last = m;
    if (press & 64) { if (Mech.puzzle.back(z)) w.events.push("undo"); }
    else if (press & 256) { w.z = Mech.puzzle.create(lv); w.events.push("undo"); return; }
    if (z.rest > 0) z.rest--;
    for (var i = 0; i < 4; i++)
      if ((press & D[i]) || ((m & D[i]) && z.rest === 0)) { r = Mech.puzzle.move(z, lv, i); z.rest = 10; p.fx = [256, 0, -256, 0][i]; p.fy = [0, 256, 0, -256][i]; break; }
    if (r !== "") w.events.push(r);
    p.x = (z.at % lv.w) * Mech.CELL + 4096 - Mech.div(p.w, 2); p.y = Mech.div(z.at, lv.w) * Mech.CELL + 4096 - Mech.div(p.h, 2);
  },

  step: function (w, inputs, game) {
    var def = game.def, i;
    w.events = [];
    if (w.over || w.won) return w;
    w.tick++; w.noise = []; w.reached = "";
    if (w.z !== null) Mech.world.grid(w, inputs[0] || 0, game);
    else {
      Mech.economy.restock(w, def);
      for (i = 0; i < w.players.length; i++) Mech.world.player(w, w.players[i], inputs[i] || 0, game);
      Mech.world.foes(w, game);
      Mech.combat.shots(w, w.players, w.foes, game.levels[w.stage], def);
      Mech.world.wave(w, game);
      if (w.players.every(function (p) { return p.hp <= 0 && p.lives <= 0; })) { w.over = true; w.events.push("over"); return w; }
    }
    // na repeticao da prova (peace) valem so as condicoes de lugar e coleta: combate e missao nao entram
    var ok = w.players.some(function (p) { return p.hp > 0 && Mech.story.test(w, p, w.peace ? def.path : def.win, def); });
    if (!ok) return w;
    if (w.stage + 1 < game.levels.length) { Mech.world.enter(w, game, w.stage + 1); w.events.push("stage"); }
    else { w.won = true; w.events.push("won"); }
    return w;
  }
};
