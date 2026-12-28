// progress: experiencia, nivel, pontos e arvore de habilidades. def.xp[n] = experiencia total para o nivel n + 2.
Mech.progress = {
  // atributos = base + crescimento por nivel + equipamento + habilidades; chaves com "%" somam por cento no fim
  stats: function (p, def) {
    var s = Mech.clone(def.base), pct = {}, k, add = function (mod) {
      for (var m in mod) {
        if (m[m.length - 1] === "%") pct[m.slice(0, -1)] = (pct[m.slice(0, -1)] || 0) + mod[m];
        else s[m] = (s[m] || 0) + mod[m];
      }
    };
    for (k in def.grow) s[k] = (s[k] || 0) + def.grow[k] * (p.level - 1);
    for (k in p.wear) add(def.items[p.wear[k]].mod);
    for (k in p.skills) add(def.skills[k].mod);
    for (k in pct) s[k] = Mech.div((s[k] || 0) * (100 + pct[k]), 100);
    return s;
  },
  refresh: function (p, def) { p.stats = Mech.progress.stats(p, def); p.hp = Math.min(p.hp, p.stats.hp); },
  // soma experiencia; devolve quantos niveis subiu
  gain: function (p, def, n) {
    var up = 0;
    p.xp += n;
    while (p.level - 1 < def.xp.length && p.xp >= def.xp[p.level - 1]) { p.level++; p.points++; up++; }
    if (up > 0) { Mech.progress.refresh(p, def); p.hp = p.stats.hp; }
    return up;
  },
  canLearn: function (p, def, id) {
    var k = def.skills[id];
    return !p.skills[id] && p.points >= k.cost && p.level >= k.level && k.needs.every(function (n) { return p.skills[n]; });
  },
  learn: function (p, def, id) {
    if (!Mech.progress.canLearn(p, def, id)) return false;
    p.points -= def.skills[id].cost; p.skills[id] = 1;
    Mech.progress.refresh(p, def);
    return true;
  }
};
