// puzzle: empurrar blocos ate as marcas, celula a celula. O estado e pequeno, entao desfazer e guardar as jogadas.
Mech.puzzle = {
  create: function (lv) {
    var z = { at: 0, boxes: [], goals: [], undo: [], moves: 0, rest: 0 };
    z.at = lv.start[1] * lv.w + lv.start[0];
    lv.things.forEach(function (t) { if (t.role === "block") z.boxes.push(t.y * lv.w + t.x); if (t.role === "target") z.goals.push(t.y * lv.w + t.x); });
    z.boxes.sort(function (a, b) { return a - b; });
    return z;
  },
  done: function (z) { return z.goals.every(function (g) { return z.boxes.indexOf(g) >= 0; }); },
  // dir: 0 direita, 1 baixo, 2 esquerda, 3 cima; devolve "" (nada), "step" ou "push"
  move: function (z, lv, dir) {
    var d = [1, lv.w, -1, -lv.w][dir], to = z.at + d, k = z.boxes.indexOf(to);
    var free = function (i) { return lv.rows[Mech.div(i, lv.w)][i % lv.w] !== "#"; };
    if (!free(to) || (k >= 0 && (!free(to + d) || z.boxes.indexOf(to + d) >= 0))) return "";
    z.undo.push([z.at, k >= 0 ? to : -1, k >= 0 ? to + d : -1]);
    if (z.undo.length > 200) z.undo.shift();
    if (k >= 0) { z.boxes[k] = to + d; z.boxes.sort(function (a, b) { return a - b; }); }
    z.at = to; z.moves++;
    return k >= 0 ? "push" : "step";
  },
  back: function (z) {
    if (z.undo.length === 0) return false;
    var u = z.undo.pop();
    if (u[1] >= 0) { z.boxes[z.boxes.indexOf(u[2])] = u[1]; z.boxes.sort(function (a, b) { return a - b; }); }
    z.at = u[0]; z.moves--;
    return true;
  }
};
