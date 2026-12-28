// crowd: muitos andando juntos. Separacao por vizinhanca em baldes, para nao comparar todos com todos, e desvio de quem vem de frente.
Mech.crowd = {
  buckets: function (list) {
    var b = {};
    for (var i = 0; i < list.length; i++) {
      var k = Mech.cell(list[i].x) + "," + Mech.cell(list[i].y);
      if (!b[k]) b[k] = [];
      b[k].push(i);
    }
    return b;
  },
  // direcao desejada (dx, dy, tamanho 256) corrigida pelos vizinhos de list[i]; devolve outra direcao de tamanho ate 256
  steer: function (list, b, i, dx, dy) {
    var e = list[i], c = Mech.cell(e.x), r = Mech.cell(e.y), px = 0, py = 0;
    for (var y = r - 1; y <= r + 1; y++) for (var x = c - 1; x <= c + 1; x++) {
      var near = b[x + "," + y] || [];
      for (var k = 0; k < near.length; k++) {
        if (near[k] === i) continue;
        var o = list[near[k]], ox = e.x - o.x, oy = e.y - o.y, d = Mech.len(ox, oy), room = e.w + 1024;
        if (d >= room) continue;
        if (d === 0) { ox = near[k] < i ? 1 : -1; oy = 0; d = 1; }  // no mesmo ponto: o indice desempata
        var push = Mech.div(512 * (room - d), room);
        px += Mech.div(ox * push, d); py += Mech.div(oy * push, d);
        if (dx * ox + dy * oy < 0) {                                // o outro esta na frente: escorrega para um lado so
          var turn = dx * oy - dy * ox >= 0 ? 1 : -1;
          px += Mech.div(-dy * turn * push, 512); py += Mech.div(dx * turn * push, 512);
        }
      }
    }
    var v = [dx + px, dy + py], l = Mech.len(v[0], v[1]);
    return l > 256 ? Mech.toward(v[0], v[1], 256) : v;
  }
};
