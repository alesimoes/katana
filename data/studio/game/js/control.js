// control: andar, pular, correr e bater no cenario. Um corpo e { x, y, w, h, vx, vy, ... }, com x e y no canto de cima a esquerda.
Mech.control = {
  body: function (cx, cy, w, h) {                                   // corpo com o centro em cx e os pes no fundo da celula
    return { x: cx - Mech.div(w, 2), y: cy - Mech.div(h, 2), w: w, h: h, vx: 0, vy: 0, face: 1, fx: 256, fy: 0,
      ground: 0, coyote: 0, buffer: 0, air: 0, wall: 0, rise: 0, dash: 0, dashWait: 0, held: 0 };
  },

  // o que ha na celula: "#" parede, "-" plataforma que se atravessa por baixo, "." vazio. open: portas abertas
  tile: function (lv, open, c, r) {
    if (c < 0 || c >= lv.w) return "#";
    if (r < 0) return lv.side ? "." : "#";
    if (r >= lv.h) return lv.side ? "." : "#";
    var i = r * lv.w + c;
    if (lv.door[i] !== undefined) return open[i] ? "." : "#";
    var t = lv.rows[r][c];
    return t === "#" || t === "-" ? t : ".";
  },
  hits: function (lv, open, x, y, w, h) {
    for (var r = Mech.cell(y); r <= Mech.cell(y + h - 1); r++)
      for (var c = Mech.cell(x); c <= Mech.cell(x + w - 1); c++)
        if (Mech.control.tile(lv, open, c, r) === "#") return true;
    return false;
  },
  floorAt: function (lv, open, x, w, y0, y1) {                      // plataforma de atravessar entre os pes y0 (antes) e y1 (depois)
    var r = Mech.cell(y1 - 1), top = r * Mech.CELL;
    if (y0 > top) return -1;
    for (var c = Mech.cell(x); c <= Mech.cell(x + w - 1); c++)
      if (Mech.control.tile(lv, open, c, r) === "-") return top;
    return -1;
  },

  // move um eixo de cada vez; a velocidade fica abaixo de uma celula por passo, entao nada atravessa parede
  move: function (b, lv, open, drop) {
    var C = Mech.control, S = Mech.CELL, max = S - 1, n;
    b.vx = Mech.clamp(b.vx, -max, max); b.vy = Mech.clamp(b.vy, -max, max);
    b.wall = 0; b.ground = 0;
    if (b.vx !== 0) {
      n = b.x + b.vx;
      if (C.hits(lv, open, n, b.y, b.w, b.h)) {
        b.wall = Mech.sign(b.vx);
        b.x = b.vx > 0 ? Mech.cell(n + b.w - 1) * S - b.w : (Mech.cell(n) + 1) * S;
        b.vx = 0;
      } else b.x = n;
    }
    if (b.vy !== 0) {
      n = b.y + b.vy;
      if (C.hits(lv, open, b.x, n, b.w, b.h)) {
        if (b.vy > 0) { b.y = Mech.cell(n + b.h - 1) * S - b.h; b.ground = 1; } else b.y = (Mech.cell(n) + 1) * S;
        b.vy = 0;
      } else {
        var top = lv.side && b.vy > 0 && !drop ? C.floorAt(lv, open, b.x, b.w, b.y + b.h, n + b.h) : -1;
        if (top >= 0) { b.y = top - b.h; b.ground = 1; b.vy = 0; } else b.y = n;
      }
    }
  },

  // visto de lado: aceleracao, pulo de altura variavel, tolerancia na beirada (coyote), pulo guardado (buffer), pulo no ar e na parede, arrancada
  side: function (b, m, c, lv, open) {
    var dir = (m & 2 ? 1 : 0) - (m & 1 ? 1 : 0), jump = m & 16 ? 1 : 0, press = jump && !b.held;
    b.held = jump;
    if (dir !== 0) { b.face = dir; b.fx = dir * 256; b.fy = 0; }
    if (b.dashWait > 0) b.dashWait--;
    if (c.dash > 0 && (m & 128) && b.dash === 0 && b.dashWait === 0) { b.dash = c.dashFor; b.dashWait = c.dashWait; }
    if (b.dash > 0) { b.dash--; b.vx = b.face * c.dash; b.vy = 0; }
    else {
      b.vx = Mech.near(b.vx, dir * c.speed, !b.ground ? c.turn : dir !== 0 ? c.accel : c.friction);
      b.vy = Math.min(c.fall, b.vy + c.gravity);
    }
    if (b.ground) { b.coyote = c.coyote; b.air = c.airJumps; } else if (b.coyote > 0) b.coyote--;
    if (press) b.buffer = c.buffer; else if (b.buffer > 0) b.buffer--;
    if (b.buffer > 0) {
      var go = 0;
      if (b.coyote > 0) go = 1;
      else if (c.wallJump && b.wall !== 0) { go = 1; b.vx = -b.wall * c.speed; }
      else if (press && b.air > 0) { go = 1; b.air--; }
      if (go) { b.vy = -c.jump; b.buffer = 0; b.coyote = 0; b.rise = 1; b.dash = 0; }
    }
    if (b.vy >= 0) b.rise = 0;
    else if (!jump && b.rise) { b.vy = Mech.div(b.vy * c.cut, 100); b.rise = 0; }
    Mech.control.move(b, lv, open, m & 8);
  },

  // visto de cima: oito direcoes com a mesma velocidade, arrancada na direcao do olhar
  top: function (b, m, c, lv, open) {
    var dx = (m & 2 ? 1 : 0) - (m & 1 ? 1 : 0), dy = (m & 8 ? 1 : 0) - (m & 4 ? 1 : 0), k = dx !== 0 && dy !== 0 ? 181 : 256;
    if (dx !== 0 || dy !== 0) { b.fx = dx * k; b.fy = dy * k; if (dx !== 0) b.face = dx; }
    if (b.dashWait > 0) b.dashWait--;
    if (c.dash > 0 && (m & 128) && b.dash === 0 && b.dashWait === 0) { b.dash = c.dashFor; b.dashWait = c.dashWait; }
    if (b.dash > 0) { b.dash--; b.vx = Mech.div(b.fx * c.dash, 256); b.vy = Mech.div(b.fy * c.dash, 256); }
    else {
      b.vx = Mech.near(b.vx, Mech.div(dx * k * c.speed, 256), dx !== 0 ? c.accel : c.friction);
      b.vy = Mech.near(b.vy, Mech.div(dy * k * c.speed, 256), dy !== 0 ? c.accel : c.friction);
    }
    Mech.control.move(b, lv, open, 0);
  },

  cx: function (b) { return b.x + Mech.div(b.w, 2); },
  cy: function (b) { return b.y + Mech.div(b.h, 2); },
  overlap: function (a, x, y, w, h) { return a.x < x + w && x < a.x + a.w && a.y < y + h && y < a.y + a.h; }
};
