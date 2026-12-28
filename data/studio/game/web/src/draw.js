// Desenha o estado com formas simples. Le o estado e nunca o muda; troque as formas por imagens quando as regras estiverem prontas.
Game.COLORS = { collect: "#ffd678", key: "#ff9de2", door: "#a86f3c", hazard: "#ff5d5d", heal: "#7dffa1", boost: "#7de3ff", goal: "#ffffff", npc: "#9fb4ff", shop: "#ffc46b", chest: "#c98f4a",
  checkpoint: "#5f7fbf", enemy: "#ff7a59", target: "#54607f", block: "#c9a06b", wall: "#39435f", ledge: "#5b6a91", ground: "#141827", player: "#ffe9b0", shot: "#ffffff" };

Game.color = function (id) { var d = Mech.RULES.things[id]; return d ? d.color || Game.COLORS[d.role] : "#dddddd"; };
Game.box = function (ctx, b, color, k) { ctx.fillStyle = color; ctx.fillRect(b.x * k, b.y * k, b.w * k, b.h * k); };

Game.draw = function (ctx, w, me, cam) {
  var def = Mech.RULES, lv = Game.world.levels[w.stage], T = def.camera.tile, k = T / Mech.CELL, p = w.players[me];
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.fillStyle = Game.COLORS.ground;
  ctx.fillRect(0, 0, Game.WIDTH, Game.HEIGHT);
  ctx.setTransform(1, 0, 0, 1, Math.round(-cam.x - cam.sx), Math.round(-cam.y - cam.sy));
  var c0 = Math.max(0, Math.floor(cam.x / T) - 1), c1 = Math.min(lv.w, c0 + Math.ceil(Game.WIDTH / T) + 3), r0 = Math.max(0, Math.floor(cam.y / T) - 1), r1 = Math.min(lv.h, r0 + Math.ceil(Game.HEIGHT / T) + 3);
  for (var r = r0; r < r1; r++) for (var c = c0; c < c1; c++) {
    var t = lv.rows[r][c];
    if (t === "#") { ctx.fillStyle = Game.COLORS.wall; ctx.fillRect(c * T, r * T, T, T); }
    else if (t === "-") { ctx.fillStyle = Game.COLORS.ledge; ctx.fillRect(c * T, r * T, T, T / 4); }
  }
  w.props.forEach(function (o) {
    if (!o.on) return;
    var role = def.things[o.id].role, x = o.x * T, y = o.y * T, s = T;
    ctx.fillStyle = Game.color(o.id);
    if (role === "spawn") return;
    if (role === "door") ctx.fillRect(x + 1, y + 1, s - 2, s - 2);
    else if (role === "hazard") { ctx.beginPath(); ctx.moveTo(x + 2, y + s); ctx.lineTo(x + s / 2, y + s * 0.3); ctx.lineTo(x + s - 2, y + s); ctx.fill(); }
    else if (role === "goal") { ctx.globalAlpha = 0.6 + 0.3 * Math.sin(w.tick / 12); ctx.fillRect(x + s * 0.2, y + s * 0.1, s * 0.6, s * 0.9); ctx.globalAlpha = 1; }
    else if (role === "npc" || role === "shop" || role === "chest") ctx.fillRect(x + s * 0.18, y + s * 0.25, s * 0.64, s * 0.75);
    else { ctx.beginPath(); ctx.arc(x + s / 2, y + s / 2, s * 0.24, 0, 7); ctx.fill(); }
  });
  if (w.z) {
    w.z.goals.forEach(function (i) { ctx.strokeStyle = Game.COLORS.target; ctx.lineWidth = 3; ctx.strokeRect((i % lv.w) * T + 5, Math.floor(i / lv.w) * T + 5, T - 10, T - 10); });
    w.z.boxes.forEach(function (i) { ctx.fillStyle = w.z.goals.indexOf(i) >= 0 ? "#7dffa1" : Game.COLORS.block; ctx.fillRect((i % lv.w) * T + 3, Math.floor(i / lv.w) * T + 3, T - 6, T - 6); });
  }
  w.drops.forEach(function (d) { Game.box(ctx, d, "#ffd678", k); });
  w.foes.forEach(function (e) {
    Game.box(ctx, e, e.hurt > 0 ? "#ffffff" : e.wind > 0 ? "#ffe14d" : Game.color(e.id), k);
    ctx.fillStyle = "#000000"; ctx.fillRect((Mech.control.cx(e) + e.fx * 8) * k - 2, (Mech.control.cy(e) + e.fy * 8) * k - 2, 4, 4);
    if (e.hp < e.stats.hp) { ctx.fillStyle = "#ff5d5d"; ctx.fillRect(e.x * k, e.y * k - 6, e.w * k * e.hp / e.stats.hp, 3); }
  });
  w.players.forEach(function (q, i) {
    if (q.hp <= 0 || (q.hurt > 0 && w.tick % 8 < 4)) return;
    Game.box(ctx, q, i === me ? Game.COLORS.player : "#9fe0b0", k);
    ctx.fillStyle = "#222222"; ctx.fillRect((Mech.control.cx(q) + q.fx * 8) * k - 2, (Mech.control.cy(q) + q.fy * 8) * k - 2, 5, 5);
    if (q.wait > Mech.world.weapon(q, def).wait - 6) { ctx.strokeStyle = "#ffffff"; ctx.beginPath(); ctx.arc((Mech.control.cx(q) + q.fx * 24) * k, (Mech.control.cy(q) + q.fy * 24) * k, T * 0.5, 0, 7); ctx.stroke(); }
  });
  w.shots.forEach(function (s) { Game.box(ctx, s, Game.COLORS.shot, k); });
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  Game.hud(ctx, w, p);
};

Game.hud = function (ctx, w, p) {
  var def = Mech.RULES, y = 40, id;
  ctx.textAlign = "left"; ctx.font = "13px sans-serif";
  ctx.fillStyle = "#00000088"; ctx.fillRect(8, 8, 124, 12);
  ctx.fillStyle = "#7dffa1"; ctx.fillRect(10, 10, 120 * p.hp / p.stats.hp, 8);
  ctx.fillStyle = "#e8ecf8";
  ctx.fillText((w.z ? "moves " + w.z.moves : "x" + p.lives + "  $" + p.money + "  Lv " + p.level) + "   " + (w.stage + 1) + "/" + Game.world.levels.length + "   " + w.score, 140, 19);
  for (id in w.quests) if (w.quests[id].is === "active") {
    ctx.fillText(def.quests[id].name + "  " + def.quests[id].goals.map(function (g, i) { return w.quests[id].at[i] + "/" + g.n; }).join("  "), 10, y);
    y += 16;
  }
  var m = Mech.world.menu(w, p, Game.world);
  if (m) {
    ctx.fillStyle = "#0b0d14ee"; ctx.fillRect(60, 210, Game.WIDTH - 120, 180);
    ctx.fillStyle = "#ffd678"; ctx.fillText(m.title, 76, 230);
    ctx.fillStyle = "#e8ecf8"; ctx.fillText(m.text, 76, 250, Game.WIDTH - 152);
    var first = Math.max(0, Math.min(p.ui.at - 3, m.options.length - 7));
    m.options.slice(first, first + 7).forEach(function (o, i) { ctx.fillStyle = first + i === p.ui.at ? "#ffffff" : "#8d97b5"; ctx.fillText((first + i === p.ui.at ? "> " : "  ") + o.text, 76, 274 + i * 16, Game.WIDTH - 152); });
  }
  if (w.over || w.won) {
    ctx.textAlign = "center"; ctx.font = "24px sans-serif"; ctx.fillStyle = "#ffffff";
    ctx.fillText(w.won ? "You won! Score " + w.score : "Game over", Game.WIDTH / 2, 170);
    ctx.font = "14px sans-serif"; ctx.fillText("Press Enter", Game.WIDTH / 2, 196);
  }
};
