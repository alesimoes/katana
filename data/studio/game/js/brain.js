// brain: liga as decisoes (ai) ao mundo. Cada inimigo pensa a cada 8 passos, em passos diferentes, e guarda o que decidiu.
Mech.brain = {
  EVERY: 8,
  asks: function (w, e, d, lv) {                                    // as perguntas que uma frase pode fazer
    return function (name, v) {
      var t = w.players[e.who], dist = t ? Mech.len(Mech.control.cx(t) - Mech.control.cx(e), Mech.control.cy(t) - Mech.control.cy(e)) : 1 << 30;
      if (name === "sees") return e.seen >= 0;
      if (name === "knows") return e.mem > 0;
      if (name === "near") return e.mem > 0 && dist <= v * Mech.CELL;
      if (name === "inreach") return e.seen >= 0 && dist <= d.attack.reach + Mech.div(e.w, 2);
      if (name === "hp") return e.hp * 100 <= v * e.stats.hp;
      if (name === "ready") return e.wait === 0;
      if (name === "hurt") return e.angry === 1;
      if (name === "home") return Mech.len(e.x - e.hx, e.y - e.hy) < Mech.CELL;
      if (name === "allies") return w.foes.length - 1 >= v;
      return name === "always";
    };
  },
  measures: function (w, e) {                                       // medidas de 0 a 100 para a utilidade
    return function (name) {
      var t = w.players[e.who];
      if (name === "hp") return Mech.div(e.hp * 100, e.stats.hp);
      if (name === "sees") return e.seen >= 0 ? 100 : 0;
      if (name === "knows") return e.mem > 0 ? 100 : 0;
      if (name === "ready") return e.wait === 0 ? 100 : 0;
      if (name === "closeness") return e.mem > 0 && t ? Math.max(0, 100 - Mech.div(10 * Mech.len(t.x - e.x, t.y - e.y), Mech.CELL)) : 0;
      if (name === "allies") return Math.min(100, 20 * (w.foes.length - 1));
      return name === "always" ? 100 : 0;
    };
  },
  acts: function (w, e, d, lv) {                                    // grava a intencao; o corpo cumpre em move
    return function (phrase) {
      e.goal = phrase;
      e.fire = phrase === "attack" ? 1 : 0;
      if (phrase === "attack") return e.wait > 0 ? 2 : 1;
      if (phrase === "goto") return e.mem === 0 ? 0 : Mech.len(e.lx - Mech.control.cx(e), e.ly - Mech.control.cy(e)) < Mech.CELL ? 1 : 2;
      if (phrase === "return") return Mech.len(e.x - e.hx, e.y - e.hy) < Mech.CELL ? 1 : 2;
      return 2;
    };
  },
  think: function (w, e, d, lv) {
    var test = Mech.brain.asks(w, e, d, lv), act = Mech.brain.acts(w, e, d, lv), b = d.brain;
    if (b.kind === "fsm") Mech.ai.fsm(b.def, e.mind, test, act);
    else if (b.kind === "tree") Mech.ai.tree(b.def, e.mind, w.tick, test, act);
    else if (b.kind === "utility") Mech.ai.utility(b.def, e.mind, Mech.brain.measures(w, e), act);
    else if (b.kind === "goap") Mech.ai.goap(b.def, e.mind, test, act);
    e.angry = 0;
  },

  // para onde ir neste passo, em direcao de tamanho 256; usa o caminho guardado e so o refaz quando o destino muda de celula
  heading: function (w, e, lv, x, y, all) {
    var cx = Mech.control.cx(e), cy = Mech.control.cy(e), half = Mech.div(e.w, 2);
    if (Mech.nav.wide(lv, w.open, cx, cy, x, y, half) && !lv.risky) { e.path = []; return Mech.toward(x - cx, y - cy, 256); }
    var from = Mech.cell(cy) * lv.w + Mech.cell(cx), to = Mech.cell(y) * lv.w + Mech.cell(x);
    if (all) {                                                      // enxame: um campo de fluxo so para todos
      var next = Mech.nav.downhill(lv, w.open, Mech.nav.shared(lv, w.open, to), from);
      return Mech.toward((next % lv.w) * Mech.CELL + 4096 - cx, Mech.div(next, lv.w) * Mech.CELL + 4096 - cy, 256);
    }
    if (e.to !== to || e.path.length === 0) { e.to = to; e.path = Mech.nav.path(lv, w.open, from, to, 1500).slice(0, 24); }
    if (e.path.length === 0) return Mech.len(x - cx, y - cy) < Mech.CELL ? Mech.toward(x - cx, y - cy, 256) : [0, 0];
    var tx = (e.path[0] % lv.w) * Mech.CELL + 4096, ty = Mech.div(e.path[0], lv.w) * Mech.CELL + 4096;
    if (Mech.len(tx - cx, ty - cy) < 1200) e.path.shift();
    return Mech.toward(tx - cx, ty - cy, 256);
  },
  wander: function (w, e, lv, dir) {                                // vira quando bate; de lado, tambem na beirada
    if (e.wall !== 0 || (!lv.side && (e.walk || 0) <= 0)) {
      e.walk = 60 + Mech.int(w, 120);
      if (lv.side) e.face = -e.wall;
      else { var k = Mech.int(w, 4); e.dx = [256, 0, -256, 0][k]; e.dy = [0, 256, 0, -256][k]; }
    }
    e.walk = (e.walk || 0) - 1;
    return lv.side ? [e.face * 256, 0] : [e.dx, e.dy];
  },

  move: function (w, i, d, lv, b) {
    var e = w.foes[i], t = w.players[e.who], v = [0, 0], g = e.goal, cx = Mech.control.cx(e), cy = Mech.control.cy(e), pace = 100;
    if (e.stun || e.wind > 0) v = [0, 0];
    else if (g === "patrol") { v = Mech.brain.wander(w, e, lv); pace = 50; }
    else if (g === "chase" || g === "goto") v = Mech.brain.heading(w, e, lv, e.lx, e.ly, d.sense.all);
    else if (g === "return") v = Mech.brain.heading(w, e, lv, e.hx + Mech.div(e.w, 2), e.hy + Mech.div(e.h, 2), 0);
    else if (g === "flee") v = Mech.toward(cx - e.lx, cy - e.ly, 256);
    else if (g === "strafe") { v = Mech.toward(e.lx - cx, e.ly - cy, 256); v = Mech.div(w.tick, 90) % 2 ? [v[1], -v[0]] : [-v[1], v[0]]; }
    else if (g === "rest" && w.tick % 30 === 0) e.hp = Math.min(e.stats.hp, e.hp + Math.max(1, Mech.div(e.stats.hp, 25)));
    if ((e.fire || g === "strafe" || g === "face") && t && e.mem > 0 && e.wind === 0) {
      var f = Mech.toward(e.lx - cx, e.ly - cy, 256);
      if (f[0] !== 0 || f[1] !== 0) { e.fx = f[0]; e.fy = f[1]; if (f[0] !== 0) e.face = Mech.sign(f[0]); }
    }
    var speed = Mech.div(Mech.div(d.speed * pace, 100) * e.pace, 100);
    if (lv.side && !d.fly) return Mech.brain.moveSide(w, e, d, lv, v, speed);
    if (v[0] !== 0 || v[1] !== 0) {
      v = Mech.crowd.steer(w.foes, b, i, v[0], v[1]);
      if (!e.fire && g !== "strafe") { e.fx = v[0]; e.fy = v[1]; if (v[0] !== 0) e.face = Mech.sign(v[0]); }
    }
    e.vx = Mech.near(e.vx, Mech.div(v[0] * speed, 256), d.accel);
    e.vy = Mech.near(e.vy, Mech.div(v[1] * speed, 256), d.accel);
    Mech.control.move(e, lv, w.open, 1);
  },
  moveSide: function (w, e, d, lv, v, speed) {
    var dir = Mech.sign(v[0]), c = Mech.clone(d.control), foot = Mech.cell(e.y + e.h), ahead = Mech.cell(dir > 0 ? e.x + e.w + 512 : e.x - 512), solid = false;
    for (var r = foot; r < foot + (e.goal === "patrol" ? 1 : 4) && !solid; r++) solid = Mech.control.tile(lv, w.open, ahead, r) !== ".";
    if (lv.avoid[(foot - 1) * lv.w + ahead]) solid = false;
    if (dir !== 0 && e.ground && !solid) {                          // nao se joga no buraco nem no espinho
      if (e.goal === "patrol") { dir = -dir; e.face = dir; } else dir = 0;
    }
    var m = dir > 0 ? 2 : dir < 0 ? 1 : 0;
    if (c.jump > 0 && e.goal !== "patrol" && e.ground && dir !== 0 && Mech.control.hits(lv, w.open, e.x + dir * 1024, e.y, e.w, e.h)) { m |= 16; e.held = 0; }
    c.speed = speed;
    Mech.control.side(e, m, c, lv, w.open);
  }
};
