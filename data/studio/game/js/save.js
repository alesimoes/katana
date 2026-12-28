// save: grava o estado com versao, marca do jogo e soma de conferencia, em dois lugares por vaga. Um arquivo cortado ou mudado nao carrega.
// store = { get(nome) -> texto ou null, set(nome, texto) }; no navegador, Mech.save.browser().
Mech.save = {
  pack: function (state, def) {
    var body = JSON.stringify(state);
    return JSON.stringify({ save: 1, game: def.hash, sum: Mech.fnv(body), state: body });
  },
  // devolve { state } ou { error }
  unpack: function (text, def) {
    var o;
    if (!text) return { error: "empty" };
    try { o = JSON.parse(text); } catch (e) { return { error: "damaged" }; }
    if (!o || o.save !== 1 || typeof o.state !== "string" || Mech.fnv(o.state) !== o.sum) return { error: "damaged" };
    if (o.game !== def.hash) return { error: "other game" };
    return { state: JSON.parse(o.state) };
  },
  // a gravacao anterior so e trocada depois que a nova foi lida de volta
  write: function (store, slot, state, def) {
    var old = store.get(slot), text = Mech.save.pack(state, def);
    if (old && !Mech.save.unpack(old, def).error) store.set(slot + ".old", old);
    store.set(slot, text);
    return store.get(slot) === text;
  },
  read: function (store, slot, def) {
    var r = Mech.save.unpack(store.get(slot), def);
    if (!r.error) return r;
    var back = Mech.save.unpack(store.get(slot + ".old"), def);
    if (back.error) return r;
    back.older = 1;
    return back;
  },
  memory: function () { var m = {}; return { get: function (k) { return k in m ? m[k] : null; }, set: function (k, v) { m[k] = v; } }; },
  browser: function (prefix) {
    return {
      get: function (k) { try { return localStorage.getItem(prefix + k); } catch (e) { return null; } },
      set: function (k, v) { try { localStorage.setItem(prefix + k, v); } catch (e) { } }
    };
  }
};
