// core: numeros inteiros, sorteio com semente, copia e resumo do estado. Nada aqui usa relogio, DOM ou Math.random.
// Toda regra usa so inteiros: o mesmo jogo da o mesmo resultado em qualquer navegador e no Godot (medida: 1 celula = 1 m = 8192).
var Mech = globalThis.Mech || (globalThis.Mech = {});
Mech.CELL = 8192;
Mech.KEY = { left: 1, right: 2, up: 4, down: 8, jump: 16, attack: 32, use: 64, dash: 128, bag: 256 };

Mech.div = function (a, b) { return (a / b) | 0; };                 // divisao inteira, corta para o zero
Mech.cell = function (v) { return Math.floor(v / Mech.CELL); };
Mech.sign = function (v) { return v > 0 ? 1 : v < 0 ? -1 : 0; };
Mech.clamp = function (v, a, b) { return v < a ? a : v > b ? b : v; };
Mech.near = function (v, to, by) { return v < to ? Math.min(to, v + by) : Math.max(to, v - by); };
Mech.len = function (x, y) { return Math.floor(Math.sqrt(x * x + y * y)); };
Mech.toward = function (x, y, n) {                                  // vetor (x, y) com comprimento n
  var l = Mech.len(x, y);
  return l === 0 ? [0, 0] : [Mech.div(x * n, l), Mech.div(y * n, l)];
};

Mech.random = function (s) {                                        // 32 bits; a semente mora em s.rng
  s.rng = (s.rng + 0x6d2b79f5) >>> 0;
  var t = Math.imul(s.rng ^ (s.rng >>> 15), 1 | s.rng) >>> 0;
  t = (t ^ (t + Math.imul(t ^ (t >>> 7), 61 | t))) >>> 0;
  return (t ^ (t >>> 14)) >>> 0;
};
Mech.int = function (s, n) { return Math.floor(Mech.random(s) * n / 4294967296); };      // 0 a n-1
Mech.weighted = function (s, list) {                                // [[peso, ...], ...] -> indice sorteado, -1 se vazio
  var sum = 0, i;
  for (i = 0; i < list.length; i++) sum += list[i][0];
  if (sum <= 0) return -1;
  var r = Mech.int(s, sum);
  for (i = 0; i < list.length; i++) { r -= list[i][0]; if (r < 0) return i; }
  return -1;
};

Mech.clone = function (v) {
  if (v === null || typeof v !== "object") return v;
  var o, k;
  if (Array.isArray(v)) { o = new Array(v.length); for (k = 0; k < v.length; k++) o[k] = Mech.clone(v[k]); return o; }
  o = {};
  for (k in v) o[k] = Mech.clone(v[k]);
  return o;
};
Mech.text = function (v) {                                          // forma unica do valor: chaves em ordem
  if (v === null || v === undefined) return "null";
  if (typeof v === "string") return "'" + v + "'";
  if (typeof v === "boolean") return v ? "1" : "0";
  if (typeof v !== "object") return String(v);
  if (Array.isArray(v)) return "[" + v.map(Mech.text).join(",") + "]";
  return "{" + Object.keys(v).sort().map(function (k) { return k + ":" + Mech.text(v[k]); }).join(",") + "}";
};
Mech.fnv = function (t) {
  var h = 2166136261;
  for (var i = 0; i < t.length; i++) h = Math.imul(h ^ (t.charCodeAt(i) & 255), 16777619) >>> 0;
  return h;
};
Mech.hash = function (v) { return Mech.fnv(Mech.text(v)); };
