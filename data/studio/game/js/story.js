// story: condicoes, efeitos, missoes e conversas, tudo por dados. As mesmas condicoes servem para conversa, porta, missao e vitoria.
Mech.story = {
  // c = { chave: valor, ... }: todas precisam valer
  test: function (w, p, c, def) {
    for (var k in c) {
      var v = c[k], n = c.n || 1, ok = true;
      if (k === "item") ok = Mech.items.count(p.bag, v) >= n;
      else if (k === "flag") ok = !!w.flags[v];
      else if (k === "quest") ok = w.quests[v].is === (c.is || "done");
      else if (k === "level") ok = p.level >= v;
      else if (k === "money") ok = p.money >= v;
      else if (k === "kill") ok = (w.kills[v] || 0) >= n;
      else if (k === "got") ok = (w.got[v] || 0) >= n;
      else if (k === "all") ok = w.props.every(function (t) { return t.id !== v || !t.on; });
      else if (k === "clear") ok = w.foes.length === 0 && w.waves === 0;
      else if (k === "reach") ok = w.reached === v;
      else if (k === "solved") ok = w.z !== null && Mech.puzzle.done(w.z);
      else if (k === "not") ok = !Mech.story.test(w, p, v, def);
      else if (k === "any") ok = v.some(function (x) { return Mech.story.test(w, p, x, def); });
      if (!ok) return false;
    }
    return true;
  },
  // lista de efeitos: give, take, flag, clear, money, xp, heal, quest
  apply: function (w, p, list, def) {
    list.forEach(function (e) {
      var n = e.n || 1;
      if (e.give && Mech.items.add(p.bag, def, e.give, n) > 0) w.events.push("full");
      if (e.take) { Mech.items.take(p.bag, e.take, n); Mech.items.dropWorn(p, def); }
      if (e.flag) w.flags[e.flag] = 1;
      if (e.clear) delete w.flags[e.clear];
      if (e.money) p.money = Math.max(0, p.money + e.money);
      if (e.xp && Mech.progress.gain(p, def, e.xp) > 0) w.events.push("level");
      if (e.heal) p.hp = Math.min(p.stats.hp, p.hp + e.heal);
      if (e.quest) Mech.story.start(w, e.quest, def);
    });
  },

  quests: function (def) {
    var q = {};
    for (var id in def.quests) q[id] = { is: "open", at: def.quests[id].goals.map(function () { return 0; }) };
    return q;
  },
  start: function (w, id, def) {
    var q = w.quests[id];
    if (q.is !== "open" || !def.quests[id].needs.every(function (n) { return w.quests[n].is === "done"; })) return false;
    q.is = "active";
    w.events.push("quest");
    return true;
  },
  auto: function (w, def) { for (var id in def.quests) if (def.quests[id].auto) Mech.story.start(w, id, def); },
  // algo aconteceu (kill, collect, talk, reach): soma nas missoes ativas e paga as que terminaram
  tell: function (w, kind, what, n, def) {
    for (var id in w.quests) {
      var q = w.quests[id], d = def.quests[id], full = true;
      if (q.is !== "active") continue;
      for (var i = 0; i < d.goals.length; i++) {
        if (d.goals[i].do === kind && d.goals[i].what === what) q.at[i] = Math.min(d.goals[i].n, q.at[i] + n);
        if (q.at[i] < d.goals[i].n) full = false;
      }
      if (!full) continue;
      q.is = "done";
      w.events.push("questdone");
      for (i = 0; i < w.players.length; i++) Mech.story.apply(w, w.players[i], d.give, def);
      Mech.story.auto(w, def);
    }
  },

  talk: function (w, p, id, def) {
    p.ui = { is: "talk", id: id, node: def.talks[id].start, at: 0 };
    Mech.story.tell(w, "talk", id, 1, def);
    Mech.story.enter(w, p, def);
  },
  enter: function (w, p, def) { Mech.story.apply(w, p, def.talks[p.ui.id].nodes[p.ui.node].do, def); },
  options: function (w, p, def) {                                   // so as respostas cuja condicao vale agora
    return def.talks[p.ui.id].nodes[p.ui.node].say.filter(function (o) { return Mech.story.test(w, p, o.if, def); });
  },
  choose: function (w, p, i, def) {
    var o = Mech.story.options(w, p, def)[i];
    if (!o) { p.ui = null; return; }
    Mech.story.apply(w, p, o.do, def);
    if (o.shop) p.ui = { is: "shop", id: o.shop, node: "", at: 0 };
    else if (o.to === "") p.ui = null;
    else { p.ui.node = o.to; p.ui.at = 0; Mech.story.enter(w, p, def); }
  }
};
