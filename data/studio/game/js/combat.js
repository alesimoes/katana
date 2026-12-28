// combat: dano inteiro com defesa, variacao, critico e elemento; empurrao, efeitos com duracao, golpes e tiros.
Mech.combat = {
  // hit: { power, vary, crit, critBy, element, knock, effect, chance }. Devolve [dano, critico]
  damage: function (s, atk, def, hit, resist) {
    var d = Mech.div(atk * hit.power, 100 + def), crit = 0;
    if (hit.vary > 0) d = Mech.div(d * (100 - hit.vary + Mech.int(s, 2 * hit.vary + 1)), 100);
    if (hit.crit > 0 && Mech.int(s, 100) < hit.crit) { crit = 1; d = Mech.div(d * hit.critBy, 100); }
    if (resist >= 100) return [0, crit];
    return [Math.max(1, Mech.div(d * (100 - resist), 100)), crit];
  },

  // acerta o alvo t; (px, py) diz de onde veio o golpe. Devolve o dano feito (0 = nada aconteceu)
  strike: function (w, atk, t, hit, px, py, def) {
    if (t.hp <= 0 || t.hurt > 0 || t.dash > 0) return 0;
    var res = t.stats.resist && t.stats.resist[hit.element] || 0;
    var r = Mech.combat.damage(w, atk, t.stats.def, hit, res);
    if (r[0] === 0) { w.events.push("block"); return 0; }
    t.hp = Math.max(0, t.hp - r[0]);
    t.hurt = t.safe;
    t.angry = 1;
    if (hit.knock > 0) {
      var v = Mech.toward(Mech.control.cx(t) - px, Mech.control.cy(t) - py, hit.knock);
      t.vx = v[0]; t.vy = v[1];
    }
    if (hit.effect && t.hp > 0 && Mech.int(w, 100) < hit.chance) t.fx_[hit.effect] = def.effects[hit.effect].time;
    w.events.push(r[1] ? "crit" : "hit");
    return r[0];
  },

  // veneno, queimadura, lentidao, atordoamento: t.fx_ guarda quantos passos faltam para cada um
  effects: function (w, t, def) {
    var stun = 0, speed = 100;
    for (var name in t.fx_) {
      var e = def.effects[name], left = t.fx_[name] - 1;
      if (e.damage > 0 && left % e.every === 0 && t.hp > 0) t.hp = Math.max(0, t.hp - e.damage);
      if (e.stun) stun = 1;
      speed = Mech.div(speed * e.speed, 100);
      t.fx_[name] = left;
      if (left <= 0) delete t.fx_[name];
    }
    t.stun = stun; t.pace = speed;
  },

  // golpe em duas fases: o aviso (windup) e o acerto. Chamado a cada passo; go = pediu ataque
  attack: function (w, a, atk, hit, go, targets, def, team) {
    if (a.wait > 0) a.wait--;
    if (a.wind > 0) {
      a.wind--;
      if (a.wind > 0) return 0;
    } else {
      if (!go || a.wait > 0) return 0;
      a.wait = hit.wait;
      a.wind = hit.windup;
      if (a.wind > 0) { w.events.push("windup"); return 0; }
    }
    var cx = Mech.control.cx(a), cy = Mech.control.cy(a), i, done = 0;
    if (hit.kind === "shot") {
      for (i = 0; i < hit.count; i++) {
        var side = 2 * i - (hit.count - 1), vx = Mech.div(a.fx * hit.speed, 256), vy = Mech.div(a.fy * hit.speed, 256);
        w.shots.push({ x: cx - 1024, y: cy - 1024, w: 2048, h: 2048, vx: vx - Mech.div(vy * side * hit.spread, 200),
          vy: vy + Mech.div(vx * side * hit.spread, 200), left: hit.life, team: team, atk: atk, hit: hit.id });
      }
      w.events.push("shoot");
      return hit.count;
    }
    var size = Math.max(hit.reach, a.w), bx = cx + Mech.div(a.fx * hit.reach, 256) - Mech.div(size, 2), by = cy + Mech.div(a.fy * hit.reach, 256) - Mech.div(size, 2);
    w.events.push("swing");
    for (i = 0; i < targets.length; i++)
      if (Mech.control.overlap(targets[i], bx, by, size, size) && Mech.combat.strike(w, atk, targets[i], hit, cx, cy, def) > 0) done++;
    return done;
  },

  shots: function (w, players, foes, lv, def) {
    var keep = [];
    for (var i = 0; i < w.shots.length; i++) {
      var s = w.shots[i], list = s.team === 0 ? foes : players, gone = 0;
      s.x += s.vx; s.y += s.vy; s.left--;
      if (s.left <= 0 || Mech.control.hits(lv, w.open, s.x, s.y, s.w, s.h)) gone = 1;
      for (var k = 0; k < list.length && !gone; k++)
        if (list[k].hp > 0 && Mech.control.overlap(list[k], s.x, s.y, s.w, s.h)) { Mech.combat.strike(w, s.atk, list[k], def.attacks[s.hit], s.x - s.vx, s.y - s.vy, def); gone = 1; }
      if (!gone) keep.push(s);
    }
    w.shots = keep;
  }
};
