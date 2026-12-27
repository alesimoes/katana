// net: dois jeitos de jogar em rede com as mesmas regras. As funcoes nao abrem conexao: devolvem e recebem mensagens (dados puros).
// rollback: cada um simula tudo, adivinha a tecla do outro (repete a ultima) e, se errou, volta e refaz. Bom para 2 a 4 jogadores.
// authority: um servidor decide; o cliente anda na hora e corrige quando a resposta chega. Bom para muitos ou para evitar trapaca.
Mech.net = {
  create: function (game, seed, players, me, delay, window) {
    var s = { game: game, n: players, me: me, delay: delay, window: window, frame: 0, w: Mech.world.create(game, seed, players, 0), inp: [], used: [], last: [], ack: [],
      saves: {}, sums: {}, dirty: -1, desync: -1, back: 0, stalls: 0, lead: 0, gap: 0, sum: [0, 0] };
    for (var i = 0; i < players; i++) {
      s.inp.push({}); s.used.push({}); s.last.push(delay - 1); s.ack.push(delay - 1);
      for (var f = 0; f < delay; f++) s.inp[i][f] = 0;
    }
    return s;
  },
  guess: function (s, p, f) { return f <= s.last[p] ? s.inp[p][f] : s.last[p] >= 0 ? s.inp[p][s.last[p]] : 0; },
  sure: function (s) { return Math.min.apply(null, s.last); },      // ultimo passo com as teclas de todos
  run: function (s) {
    var m = [];
    s.saves[s.frame] = Mech.clone(s.w);
    for (var p = 0; p < s.n; p++) { m[p] = Mech.net.guess(s, p, s.frame); s.used[p][s.frame] = m[p]; }
    Mech.world.step(s.w, m, s.game);
    s.frame++;
  },
  // avanca um passo com a tecla deste jogador. Devolve { ran, send }: ran = 0 quando esperou o outro; send vai para todos
  advance: function (s, mask) {
    var N = Mech.net, sure = N.sure(s), ran = 0, f;
    if (s.dirty >= 0) {                                             // alguem fez outra coisa: volta ate la e refaz
      var to = s.frame;
      s.back = Math.max(s.back, to - s.dirty);
      s.w = Mech.clone(s.saves[s.dirty]); s.frame = s.dirty; s.dirty = -1;
      while (s.frame < to) N.run(s);
    }
    if (s.frame - sure > s.window || s.lead > 2) { s.stalls++; s.lead = Math.max(0, s.lead - 3); }
    else {
      f = s.frame + s.delay;
      if (f > s.last[s.me]) { s.inp[s.me][f] = mask; s.last[s.me] = f; }
      N.run(s);
      ran = 1;
    }
    sure = N.sure(s);
    f = Mech.div(sure + 1, 30) * 30;                                // estado ja certo: soma de conferencia a cada 30 passos
    if (f > s.sum[0] && s.saves[f] && f <= s.frame) { s.sum = [f, Mech.hash(s.saves[f])]; s.sums[f] = s.sum[1]; delete s.sums[f - 300]; }
    for (f in s.saves) if (+f < sure - 1 && +f < s.frame - s.window - 1 && +f < s.sum[0]) delete s.saves[f];
    var from = Math.min.apply(null, s.ack.map(function (a, i) { return i === s.me ? s.last[s.me] : a; })) + 1, list = [];
    for (f = from; f <= s.last[s.me]; f++) list.push(s.inp[s.me][f]);
    return { ran: ran, send: { p: s.me, f: from, i: list, a: s.last.slice(), t: s.frame, g: s.gap, h: s.sum } };      // reenvia tudo que o outro nao confirmou
  },
  receive: function (s, msg) {
    var p = msg.p;
    if (typeof p !== "number" || p < 0 || p >= s.n || p === s.me || !Array.isArray(msg.i)) return false;
    for (var k = 0; k < msg.i.length; k++) {
      var f = msg.f + k, m = msg.i[k] & 511;
      if (f !== s.last[p] + 1) continue;                            // repetido, ou depois de um buraco: espera o reenvio
      s.inp[p][f] = m; s.last[p] = f;
      if (f < s.frame && s.used[p][f] !== m && (s.dirty < 0 || f < s.dirty)) s.dirty = f;
    }
    s.ack[p] = Math.max(s.ack[p], msg.a[s.me]);
    s.gap = s.frame - msg.t;
    s.lead = Mech.div(s.gap - msg.g, 2);                            // os dois lados veem o mesmo atraso; a diferenca e quanto este esta na frente
    if (s.sums[msg.h[0]] !== undefined && s.sums[msg.h[0]] !== msg.h[1] && s.desync < 0) s.desync = msg.h[0];
    return true;
  },

  // servidor: guarda as teclas numeradas de cada um e usa uma por passo
  server: function (game, seed, players) {
    var v = { game: game, w: Mech.world.create(game, seed, players, 0), queue: [], done: [], mask: [] };
    for (var i = 0; i < players; i++) { v.queue.push([]); v.done.push(0); v.mask.push(0); }
    return v;
  },
  command: function (v, p, list) {                                  // list = [[numero, tecla], ...] que o cliente ainda nao viu confirmadas
    list.forEach(function (c) {
      var q = v.queue[p], top = q.length > 0 ? q[q.length - 1][0] : v.done[p];
      if (c[0] === top + 1 && q.length < 30) q.push([c[0], c[1] & 511]);
    });
  },
  tick: function (v) {
    for (var p = 0; p < v.queue.length; p++)
      if (v.queue[p].length > 0) { var c = v.queue[p].shift(); v.done[p] = c[0]; v.mask[p] = c[1]; }
    Mech.world.step(v.w, v.mask, v.game);
    return { w: Mech.clone(v.w), done: v.done.slice(), mask: v.mask.slice() };
  },
  client: function (game, seed, players, me) { return { game: game, me: me, w: Mech.world.create(game, seed, players, 0), n: 0, wait: [], mask: new Array(players).fill(0), fixes: 0 }; },
  press: function (c, mask) {                                       // anda ja; devolve a lista a mandar para o servidor
    c.n++;
    c.wait.push([c.n, mask]);
    if (c.wait.length > 120) c.wait.shift();
    c.mask[c.me] = mask;
    Mech.world.step(c.w, c.mask, c.game);
    return c.wait.slice(-30);
  },
  correct: function (c, snap) {                                     // estado do servidor + as teclas que ele ainda nao usou
    var old = [c.w.players[c.me].x, c.w.players[c.me].y];
    c.wait = c.wait.filter(function (k) { return k[0] > snap.done[c.me]; });
    c.w = Mech.clone(snap.w); c.mask = snap.mask.slice();
    c.wait.forEach(function (k) { c.mask[c.me] = k[1]; Mech.world.step(c.w, c.mask, c.game); });
    if (old[0] !== c.w.players[c.me].x || old[1] !== c.w.players[c.me].y) c.fixes++;
    return [old[0] - c.w.players[c.me].x, old[1] - c.w.players[c.me].y];      // diferenca a esconder aos poucos no desenho
  }
};
