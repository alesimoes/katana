// The page without a browser: loads the scripts of index.html in order, with a canvas that writes down what is drawn.
const fs = require("fs"), vm = require("vm"), path = require("path");

module.exports = function open(now) {
  const calls = [], listeners = {}, frames = [];
  const ctx = new Proxy({}, {
    get: (o, k) => k in o ? o[k] : (...a) => { calls.push({ op: String(k), args: a, color: o.fillStyle }); return { addColorStop() {}, width: 10 }; },
    set: (o, k, v) => { o[k] = v; return true; }
  });
  const listen = (t, f) => { (listeners[t] = listeners[t] || []).push(f); };
  const canvas = { width: 640, height: 400, getContext: () => ctx, addEventListener: listen };
  const box = {
    console, Math, Date: class extends Date { static now() { return now || 1000; } },
    document: { getElementById: () => canvas, querySelector: () => canvas, addEventListener: listen, hidden: false },
    addEventListener: listen, requestAnimationFrame: (f) => frames.push(f), setTimeout() {}, clearTimeout() {}, performance: { now: () => 0 }
  };
  box.window = box;
  vm.createContext(box);
  const html = fs.readFileSync("index.html", "utf8").replace(/<!--[^]*?-->/g, "");
  for (const m of html.matchAll(/<script\s[^>]*src="([^"]+)"/g)) vm.runInContext(fs.readFileSync(path.join(".", m[1]), "utf8"), box, { filename: m[1] });
  let clock = 0;
  const page = {
    box, Game: vm.runInContext("Game", box), calls,
    frames(n) { for (let i = 0; i < n; i++) { clock += 1000 / 60; calls.length = 0; const list = frames.splice(0); if (!list.length) throw new Error("the loop stopped"); list.forEach((f) => f(clock)); } },
    key(type, code) { (listeners[type] || []).forEach((f) => f({ code, key: code, type, repeat: false, preventDefault() {}, stopPropagation() {} })); },
    texts: () => calls.filter((c) => c.op === "fillText").map((c) => String(c.args[0])),
    circles: () => calls.filter((c) => c.op === "arc").map((c) => ({ x: c.args[0], y: c.args[1], r: c.args[2], color: c.color }))
  };
  return page;
};
