// economy: lojas com estoque, preco que sobe com a falta e cai com a sobra, reposicao. w.stock[loja][item] = quanto ha.
Mech.economy = {
  open: function (def) {
    var all = {};
    for (var s in def.shops) all[s] = Mech.clone(def.shops[s].stock);
    return all;
  },
  // preco de compra para o jogador; a procura muda no maximo shop.swing por cento
  price: function (w, def, shop, id) {
    var sh = def.shops[shop], full = sh.stock[id] || 0, now = w.stock[shop][id] || 0, swing = 0;
    if (full > 0) swing = Mech.clamp(Mech.div((full - now) * sh.swing, full), -sh.swing, sh.swing);
    return Math.max(1, Mech.div(def.items[id].price * sh.markup * (100 + swing), 10000));
  },
  // preco de venda: nunca passa do preco de compra depois da venda, entao comprar e vender em circulo nao da lucro
  offer: function (w, def, shop, id) {
    var sh = def.shops[shop], full = sh.stock[id] || 0, now = (w.stock[shop][id] || 0) + 1, swing = 0;
    if (full > 0) swing = Mech.clamp(Mech.div((full - now) * sh.swing, full), -sh.swing, sh.swing);
    var buy = Math.max(1, Mech.div(def.items[id].price * sh.markup * (100 + swing), 10000));
    return Math.min(buy, Mech.div(def.items[id].price * sh.payout * (100 + swing), 10000));
  },
  buy: function (w, p, def, shop, id) {
    var cost = Mech.economy.price(w, def, shop, id);
    if ((w.stock[shop][id] || 0) < 1 || p.money < cost || !Mech.items.fits(p.bag, def, id, 1)) return false;
    p.money -= cost; w.stock[shop][id]--;
    Mech.items.add(p.bag, def, id, 1);
    return true;
  },
  sell: function (w, p, def, shop, id) {
    var gain = Mech.economy.offer(w, def, shop, id);
    if (def.items[id].kind === "key" || gain < 1 || !Mech.items.take(p.bag, id, 1)) return false;
    p.money += gain;
    w.stock[shop][id] = (w.stock[shop][id] || 0) + 1;
    Mech.items.dropWorn(p, def);
    return true;
  },
  restock: function (w, def) {                                      // um item por vez em direcao ao estoque normal
    for (var s in def.shops) {
      var sh = def.shops[s];
      if (sh.restock < 1 || w.tick % sh.restock !== 0) continue;
      for (var id in w.stock[s]) w.stock[s][id] = Mech.near(w.stock[s][id], sh.stock[id] || 0, 1);
    }
  }
};
