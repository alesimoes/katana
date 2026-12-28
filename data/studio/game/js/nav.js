// nav: caminhos. A* na grade, malha de navegacao (retangulos convexos com portais e funil) e campo de fluxo para muitos seguirem um alvo.
// Celula = r * lv.w + c. lv.avoid marca celulas perigosas, que o caminho so usa se nao houver outro.
Mech.nav = {
  free: function (lv, open, c, r) { return c >= 0 && r >= 0 && c < lv.w && r < lv.h && Mech.control.tile(lv, open, c, r) !== "#"; },
  // passos possiveis a partir de (c, r): [celula, custo]; na diagonal, sem cortar canto de parede
  steps: function (lv, open, c, r) {
    var N = Mech.nav, out = [], ok = [], D = [[1, 0], [0, 1], [-1, 0], [0, -1]], i;
    for (i = 0; i < 4; i++) {
      ok[i] = N.free(lv, open, c + D[i][0], r + D[i][1]);
      if (ok[i]) out.push([(r + D[i][1]) * lv.w + c + D[i][0], 10]);
    }
    for (i = 0; i < 4; i++) {
      var j = (i + 1) % 4, x = c + D[i][0] + D[j][0], y = r + D[i][1] + D[j][1];
      if (ok[i] && ok[j] && N.free(lv, open, x, y)) out.push([y * lv.w + x, 14]);
    }
    for (i = 0; i < out.length; i++) if (lv.avoid[out[i][0]]) out[i][1] += 200;
    return out;
  },

  // monte binario de [chave, valor]; empate pelo valor, para o resultado ser sempre o mesmo
  less: function (a, b) { return a[0] < b[0] || (a[0] === b[0] && a[1] < b[1]); },
  push: function (h, e) {
    var i = h.length;
    h.push(e);
    while (i > 0) { var p = (i - 1) >> 1; if (!Mech.nav.less(e, h[p])) break; h[i] = h[p]; i = p; }
    h[i] = e;
  },
  pop: function (h) {
    var top = h[0], e = h.pop(), i = 0, n = h.length;
    if (n === 0) return top;
    for (;;) {
      var k = 2 * i + 1;
      if (k >= n) break;
      if (k + 1 < n && Mech.nav.less(h[k + 1], h[k])) k++;
      if (!Mech.nav.less(h[k], e)) break;
      h[i] = h[k]; i = k;
    }
    h[i] = e;
    return top;
  },

  // caminho de celulas de from (fora) ate to (dentro); [] se nao ha ou se passou do limite de celulas abertas
  path: function (lv, open, from, to, limit) {
    var N = Mech.nav, w = lv.w, tc = to % w, tr = Mech.div(to, w), cost = {}, back = {}, done = {}, heap = [], seen = 0;
    if (from === to || !N.free(lv, open, tc, tr)) return [];
    var guess = function (i) { var x = Math.abs(i % w - tc), y = Math.abs(Mech.div(i, w) - tr); return 10 * Math.max(x, y) + 4 * Math.min(x, y); };
    cost[from] = 0;
    N.push(heap, [guess(from), from]);
    while (heap.length > 0) {
      var i = N.pop(heap)[1];
      if (done[i]) continue;
      done[i] = 1;
      if (i === to) { var out = []; while (i !== from) { out.push(i); i = back[i]; } return out.reverse(); }
      if (++seen > limit) return [];
      var next = N.steps(lv, open, i % w, Mech.div(i, w));
      for (var k = 0; k < next.length; k++) {
        var j = next[k][0], g = cost[i] + next[k][1];
        if (done[j] || (cost[j] !== undefined && cost[j] <= g)) continue;
        cost[j] = g; back[j] = i;
        N.push(heap, [g + guess(j), j]);
      }
    }
    return [];
  },

  // a linha de (x0, y0) a (x1, y1) passa sem parede? Amostras a cada quarto de celula
  sight: function (lv, open, x0, y0, x1, y1) {
    var dx = x1 - x0, dy = y1 - y0, n = Mech.div(Math.max(Math.abs(dx), Math.abs(dy)), 2048) + 1;
    for (var i = 1; i < n; i++)
      if (Mech.control.tile(lv, open, Mech.cell(x0 + Mech.div(dx * i, n)), Mech.cell(y0 + Mech.div(dy * i, n))) === "#") return false;
    return true;
  },
  // da para ir em linha reta com um corpo de meia largura r?
  wide: function (lv, open, x0, y0, x1, y1, r) {
    return Mech.nav.sight(lv, open, x0 - r, y0 - r, x1 - r, y1 - r) && Mech.nav.sight(lv, open, x0 + r, y0 - r, x1 + r, y1 - r) &&
      Mech.nav.sight(lv, open, x0 - r, y0 + r, x1 - r, y1 + r) && Mech.nav.sight(lv, open, x0 + r, y0 + r, x1 + r, y1 + r);
  },

  // campo de fluxo: distancia de cada celula ao alvo; um so calculo serve para todos os que perseguem o mesmo alvo
  flow: function (lv, open, to) {
    var N = Mech.nav, dist = new Array(lv.w * lv.h).fill(-1), heap = [[0, to]];
    while (heap.length > 0) {
      var e = N.pop(heap);
      if (dist[e[1]] >= 0) continue;
      dist[e[1]] = e[0];
      N.steps(lv, open, e[1] % lv.w, Mech.div(e[1], lv.w)).forEach(function (n) { if (dist[n[0]] < 0) N.push(heap, [e[0] + n[1], n[0]]); });
    }
    return dist;
  },
  downhill: function (lv, open, dist, i) {                          // a celula vizinha mais perto do alvo, ou i
    var best = i, d = dist[i];
    Mech.nav.steps(lv, open, i % lv.w, Mech.div(i, lv.w)).forEach(function (n) { if (dist[n[0]] >= 0 && (d < 0 || dist[n[0]] < d)) { d = dist[n[0]]; best = n[0]; } });
    return best;
  },

  // o campo de um alvo, guardado na fase: e so uma conta repetida, nao faz parte do estado
  shared: function (lv, open, to) {
    var key = to + "|" + Object.keys(open).sort().join(".");
    if (!lv.flows || lv.flowCount > 16) { lv.flows = {}; lv.flowCount = 0; }
    if (!lv.flows[key]) { lv.flows[key] = Mech.nav.flow(lv, open, to); lv.flowCount++; }
    return lv.flows[key];
  },

  // malha: junta celulas livres em retangulos maximos e liga os que se tocam. { rects: [[c, r, w, h]], of: celula -> retangulo, links: [[outro, x0, y0, x1, y1]] }
  mesh: function (lv, open) {
    var N = Mech.nav, of = new Array(lv.w * lv.h).fill(-1), rects = [], links = [], r, c, x, y;
    var can = function (c, r) { return N.free(lv, open, c, r) && of[r * lv.w + c] < 0 && !lv.avoid[r * lv.w + c]; };
    for (r = 0; r < lv.h; r++) for (c = 0; c < lv.w; c++) {
      if (!can(c, r)) continue;
      var w = 1, h = 1, ok = true;
      while (can(c + w, r)) w++;
      while (ok) { for (x = 0; x < w && ok; x++) ok = can(c + x, r + h); if (ok) h++; }
      for (y = 0; y < h; y++) for (x = 0; x < w; x++) of[(r + y) * lv.w + c + x] = rects.length;
      rects.push([c, r, w, h]);
    }
    for (var a = 0; a < rects.length; a++) {
      links.push([]);
      for (var b = 0; b < rects.length; b++) {
        var A = rects[a], B = rects[b], x0 = Math.max(A[0], B[0]), x1 = Math.min(A[0] + A[2], B[0] + B[2]), y0 = Math.max(A[1], B[1]), y1 = Math.min(A[1] + A[3], B[1] + B[3]);
        if (a !== b && ((x0 === x1 && y0 < y1) || (y0 === y1 && x0 < x1))) links[a].push([b, x0 * Mech.CELL, y0 * Mech.CELL, x1 * Mech.CELL, y1 * Mech.CELL]);
      }
    }
    return { rects: rects, of: of, links: links };
  },
  cross: function (a, b, c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); },
  // pontos do caminho em linha reta pela malha, com folga r nos portais; [] se nao ha caminho
  route: function (lv, open, m, x0, y0, x1, y1, r) {
    var N = Mech.nav, a = m.of[Mech.cell(y0) * lv.w + Mech.cell(x0)], b = m.of[Mech.cell(y1) * lv.w + Mech.cell(x1)], S = Mech.CELL;
    if (a === undefined || b === undefined || a < 0 || b < 0) return [];
    var cost = {}, back = {}, via = {}, at = {}, done = {}, heap = [[0, a]], i, k;
    cost[a] = 0; at[a] = [x0, y0];
    while (heap.length > 0) {
      i = N.pop(heap)[1];
      if (done[i]) continue;
      done[i] = 1;
      if (i === b) break;
      for (k = 0; k < m.links[i].length; k++) {
        var l = m.links[i][k], mid = [Mech.clamp(at[i][0], l[1], l[3]), Mech.clamp(at[i][1], l[2], l[4])];
        var g = cost[i] + Mech.len(mid[0] - at[i][0], mid[1] - at[i][1]) + 1;
        if (done[l[0]] || (cost[l[0]] !== undefined && cost[l[0]] <= g)) continue;
        cost[l[0]] = g; back[l[0]] = i; via[l[0]] = l; at[l[0]] = mid;
        N.push(heap, [g + Mech.len(x1 - mid[0], y1 - mid[1]), l[0]]);
      }
    }
    if (!done[b]) return [];
    var doors = [];                                                 // portais como [esquerda, direita] de quem passa
    for (i = b; i !== a; i = back[i]) {
      var p = via[i], from = m.rects[back[i]], c = [from[0] * S + Mech.div(from[2] * S, 2), from[1] * S + Mech.div(from[3] * S, 2)];
      var u = p[1] === p[3] ? [p[1], p[2] + r] : [p[1] + r, p[2]], v = p[1] === p[3] ? [p[3], p[4] - r] : [p[3] - r, p[4]];
      doors.push(N.cross(c, u, v) > 0 ? [u, v] : [v, u]);
    }
    doors.reverse();
    doors.push([[x1, y1], [x1, y1]]);
    var out = [], apex = [x0, y0], L = doors[0][0], R = doors[0][1], li = 0, ri = 0;      // funil: o fio esticado entre os portais
    for (i = 1; i < doors.length; i++) {
      var nl = doors[i][0], nr = doors[i][1];
      if (N.cross(apex, R, nr) <= 0) {
        if ((apex[0] === R[0] && apex[1] === R[1]) || N.cross(apex, L, nr) > 0) { R = nr; ri = i; }
        else { out.push(L); apex = L; i = li; R = apex; ri = li; continue; }
      }
      if (N.cross(apex, L, nl) >= 0) {
        if ((apex[0] === L[0] && apex[1] === L[1]) || N.cross(apex, R, nl) < 0) { L = nl; li = i; }
        else { out.push(R); apex = R; i = ri; L = apex; li = ri; continue; }
      }
    }
    out = out.map(function (q) {                                    // na quina de uma parede so, afasta tambem na outra direcao
      var kc = Mech.cell(q[0] + 4096), kr = Mech.cell(q[1] + 4096), wall = [];
      [[-1, -1], [0, -1], [-1, 0], [0, 0]].forEach(function (d) { var i = (kr + d[1]) * lv.w + kc + d[0]; if (m.of[i] === undefined || m.of[i] < 0) wall.push(d); });
      return wall.length === 1 && (q[0] !== x1 || q[1] !== y1) ? [kc * S + (wall[0][0] < 0 ? r : -r), kr * S + (wall[0][1] < 0 ? r : -r)] : q;
    });
    out.push([x1, y1]);
    out = out.filter(function (q, n) { var o = n === 0 ? [x0, y0] : out[n - 1]; return q[0] !== o[0] || q[1] !== o[1]; });
    // um corpo de meia largura r passa mesmo? Quando duas quinas seguidas nao deixam, vale o caminho da grade esticado
    for (i = 0; i < out.length; i++) {
      var o = i === 0 ? [x0, y0] : out[i - 1];
      if (!N.wide(lv, open, o[0], o[1], out[i][0], out[i][1], r)) return N.pull(lv, open, N.path(lv, open, Mech.cell(y0) * lv.w + Mech.cell(x0), Mech.cell(y1) * lv.w + Mech.cell(x1), lv.w * lv.h), x0, y0, x1, y1, r);
    }
    return out;
  },
  // estica um caminho de celulas: vai sempre ao ponto mais longe que se alcanca em linha reta com folga r
  pull: function (lv, open, cells, x0, y0, x1, y1, r) {
    var out = [], at = [x0, y0], i = 0, p = cells.map(function (c) { return [(c % lv.w) * Mech.CELL + 4096, Mech.div(c, lv.w) * Mech.CELL + 4096]; });
    p.push([x1, y1]);
    while (i < p.length) {
      var k = p.length - 1;
      while (k > i && !Mech.nav.wide(lv, open, at[0], at[1], p[k][0], p[k][1], r)) k--;
      at = p[k]; out.push(at); i = k + 1;
    }
    return out;
  }
};
