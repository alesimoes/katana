// items: mochila com pilhas, uso, equipamento, receitas e sorteio do que cai. bag = [{ id, n }]; def.items descreve cada item.
Mech.items = {
  count: function (bag, id) { var n = 0; bag.forEach(function (s) { if (s.id === id) n += s.n; }); return n; },
  // guarda n unidades; devolve quantas nao couberam
  add: function (bag, def, id, n) {
    var max = def.items[id].stack, i, k;
    for (i = 0; i < bag.length && n > 0; i++)
      if (bag[i].id === id && bag[i].n < max) { k = Math.min(n, max - bag[i].n); bag[i].n += k; n -= k; }
    while (n > 0 && bag.length < def.slots) { k = Math.min(n, max); bag.push({ id: id, n: k }); n -= k; }
    return n;
  },
  fits: function (bag, def, id, n) { return Mech.items.add(Mech.clone(bag), def, id, n) === 0; },
  // tira n unidades, ou nenhuma se nao ha tantas
  take: function (bag, id, n) {
    if (Mech.items.count(bag, id) < n) return false;
    for (var i = bag.length - 1; i >= 0 && n > 0; i--)
      if (bag[i].id === id) { var k = Math.min(n, bag[i].n); bag[i].n -= k; n -= k; if (bag[i].n === 0) bag.splice(i, 1); }
    return true;
  },
  // usa, veste ou tira o item; devolve o evento, ou "" se nao serve para nada agora
  use: function (p, def, id) {
    var it = def.items[id];
    if (it.kind === "weapon" || it.kind === "armor") {
      if (p.wear[it.kind] === id) delete p.wear[it.kind];
      else { if (Mech.items.count(p.bag, id) < 1) return ""; p.wear[it.kind] = id; }
      Mech.progress.refresh(p, def);
      return "equip";
    }
    if (it.kind !== "use" || (it.heal > 0 && p.hp >= p.stats.hp && !it.cure)) return "";
    if (!Mech.items.take(p.bag, id, 1)) return "";
    p.hp = Math.min(p.stats.hp, p.hp + it.heal);
    if (it.cure) p.fx_ = {};
    return "use";
  },
  // tudo ou nada: so gasta se tem tudo e se o resultado cabe
  craft: function (p, def, id) {
    var r = def.recipes[id], bag = Mech.clone(p.bag), k;
    for (k in r.from) if (!Mech.items.take(bag, k, r.from[k])) return false;
    if (Mech.items.add(bag, def, r.item, r.n) > 0) return false;
    p.bag = bag;
    Mech.items.dropWorn(p, def);
    return true;
  },
  dropWorn: function (p, def) {                                     // o que saiu da mochila tambem sai do corpo
    var gone = 0;
    for (var k in p.wear) if (Mech.items.count(p.bag, p.wear[k]) < 1) { delete p.wear[k]; gone = 1; }
    if (gone) Mech.progress.refresh(p, def);
  },
  // tabela [[peso, item, minimo, maximo], ...]; item "" = nada
  loot: function (s, table) {
    var i = Mech.weighted(s, table);
    if (i < 0 || table[i][1] === "") return null;
    return { id: table[i][1], n: table[i][2] + Mech.int(s, table[i][3] - table[i][2] + 1) };
  }
};
