// sense: o que um personagem percebe. Visao em cone com parede no meio, audicao por barulho, memoria do ultimo lugar.
Mech.sense = {
  COS: [256, 247, 222, 181, 128, 66, 0, -66, -128, -181, -222, -247, -256],      // cosseno de 0 a 180 graus, de 15 em 15
  // s = { sight, fov (graus, multiplo de 30), near }; perto demais percebe ate pelas costas
  sees: function (lv, open, e, t, s) {
    var x = Mech.control.cx(e), y = Mech.control.cy(e), dx = Mech.control.cx(t) - x, dy = Mech.control.cy(t) - y, d = Mech.len(dx, dy);
    if (t.hp <= 0 || d > s.sight) return false;
    if (d > s.near && Mech.div(dx * e.fx + dy * e.fy, Math.max(1, d)) < Mech.sense.COS[Mech.div(s.fov, 30)]) return false;
    return Mech.nav.sight(lv, open, x, y, x + dx, y + dy);
  },
  // barulhos do passo: [[x, y, alcance], ...]; devolve o indice do mais perto que chega em e, -1 se nenhum
  hears: function (noise, e, s) {
    var best = -1, near = 0;
    for (var i = 0; i < noise.length; i++) {
      var d = Mech.len(noise[i][0] - Mech.control.cx(e), noise[i][1] - Mech.control.cy(e));
      if (d <= noise[i][2] + s.hearing && s.hearing > 0 && (best < 0 || d < near)) { best = i; near = d; }
    }
    return best;
  },
  // atualiza a memoria de e: alvo visto (e.seen = indice), ultimo lugar (e.lx, e.ly) e quantos passos ainda lembra (e.mem)
  update: function (w, lv, e, s) {
    var best = -1, near = 0;
    for (var i = 0; i < w.players.length; i++) {
      var p = w.players[i], d = Mech.len(p.x - e.x, p.y - e.y);
      if (Mech.sense.sees(lv, w.open, e, p, s) && (best < 0 || d < near)) { best = i; near = d; }
    }
    e.seen = best;
    if (s.all && best < 0) {                                        // enxame: sabe sempre onde esta o jogador mais perto
      for (i = 0; i < w.players.length; i++) {
        p = w.players[i]; d = Mech.len(p.x - e.x, p.y - e.y);
        if (p.hp > 0 && (best < 0 || d < near)) { best = i; near = d; }
      }
    }
    if (best >= 0) { e.lx = Mech.control.cx(w.players[best]); e.ly = Mech.control.cy(w.players[best]); e.mem = s.memory; e.who = best; return; }
    if (e.mem > 0) e.mem--;
    var n = Mech.sense.hears(w.noise, e, s);
    if (n >= 0) { e.lx = w.noise[n][0]; e.ly = w.noise[n][1]; e.mem = s.memory; }
  }
};
