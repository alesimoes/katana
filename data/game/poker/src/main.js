// Junta as partes: ritmo da mesa, botoes, teclas, painel e o que fica guardado entre sessoes (perfis e estilos dos bots).
(function () {
  var $ = function (id) { return document.getElementById(id); }, KEY = "mesa-ambar", ctx = $("game").getContext("2d");
  var g = null, nextAt = Infinity, view = null, opts = { tab: "now", hide: false, reveal: false, pick: -1 }, saved = load();

  function fresh() { return { styles: Poker.drawStyles({ seed: Date.now() | 0 }), reads: {} }; }
  function load() {
    try {
      var o = JSON.parse(localStorage.getItem(KEY));
      if (o && Poker.BOT_NAMES.every(function (n) { return Poker.STYLES[o.styles[n]] && (!o.reads[n] || o.reads[n].spots.vsbet); })) return o;
    } catch (e) { /* sem armazenamento, ou dado estragado: comeca do zero */ }
    return fresh();
  }
  function save() { try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (e) { /* vale so esta sessao */ } }
  function known() {
    var n = Object.keys(saved.reads).filter(function (k) { return saved.reads[k].hands; });
    $("known").textContent = n.length ? "Já conhecidos: " + n.join(", ") + "." : "São oito adversários, cada um com um estilo que você vai descobrir.";
    $("forget").style.display = n.length ? "" : "none";
  }

  function hand() {
    var t = g.table;
    if (t.mode === "cash" && t.seats[0].stack === 0) Poker.rebuy(t, 0);
    if (opts.tab === "review") opts.tab = "now";
    opts.pick = -1;
    view = { dealtAt: performance.now(), boardAt: {}, betAt: {}, doneAt: 0, result: "" };
    Poker.newHand(g); Poker.play("card"); after(800);
  }
  // depois de cada passo: marca os tempos, agenda o proximo e refaz os controles
  function after(wait) {
    var t = g.table, me = t.seats[0], now = performance.now(), pace = +$("speed").value;
    nextAt = Infinity;
    if (t.phase === "done") {
      view.doneAt = now; view.result = result(t); save();
      if (t.hand.results.some(function (r) { return r.seat === 0 && r.won > 0; })) Poker.play("win");
    } else if (g.advice) { Poker.play("turn"); if (g.advice.legal.canRaise) setAmount(g.advice.best.type === "raise" && !opts.hide ? g.advice.best.to : g.advice.legal.minTo); }
    else nextAt = now + Math.max(wait || 0, me.folded || !me.dealt ? pace / 2 : pace);
    controls(); panel();
  }
  function result(t) {
    var h = t.hand, p = h.pots[0], w = p.winners.map(function (j) { return t.seats[j].name; });
    return w.join(" e ") + (w.length > 1 ? " dividem " : " leva ") + p.amount + (h.showdown ? " com " + Poker.handName(t.seats[p.winners[0]].hole.concat(h.board)) : "") + (h.pots.length > 1 ? ", mais " + (h.pots.length - 1) + " pote(s) paralelo(s)" : "");
  }
  function mark(r) {
    var now = performance.now();
    if (r.type === "act") { if (r.event.amount) view.betAt[r.event.seat] = now; Poker.play(r.event.type); }
    else if (g.table.hand.board.length) { var k = g.table.hand.street - 1; if (!view.boardAt[k]) { view.boardAt[k] = now; Poker.play("card"); } }
  }
  function act(a) { var r = g && g.advice ? Poker.humanAct(g, a) : null; if (r) { mark(r); after(); } }

  function setAmount(v) { var l = g.advice.legal, s = $("amount"); s.min = l.minTo; s.max = l.maxTo; s.value = v; label(); }
  function label() {
    if (!g || !g.advice) return;
    var v = +$("amount").value;
    $("raise").innerHTML = (v === g.advice.legal.maxTo ? "All-in " : g.table.currentBet ? "Aumentar para " : "Apostar ") + v + " <kbd>R</kbd>";
  }
  function show(ids, on) { ids.forEach(function (id) { $(id).style.display = on ? "" : "none"; }); }
  function controls() {
    var a = g && g.advice, t = g && g.table, done = !!g && t.phase === "done";
    show(["setup"], !g); show(["fold", "call", "raise", "amount", "sizes"], g && !done); show(["next"], done);
    $("leave").disabled = !g;
    $("fold").disabled = !a || a.legal.canCheck; $("call").disabled = !a; $("raise").disabled = $("amount").disabled = !a || !a.legal.canRaise;
    $("sizes").innerHTML = [["⅓", 1 / 3], ["½", 0.5], ["¾", 0.75], ["pote", 1], ["tudo", 0]].map(function (x) {
      var on = a && a.legal.canRaise;
      return "<button" + (on ? ' data-to="' + (x[1] ? Poker.sizeTo(t, a.legal, x[1]) : a.legal.maxTo) + '"' : " disabled") + ">" + x[0] + "</button>";
    }).join("");
    if (a) $("call").innerHTML = (a.legal.canCheck ? "Passar" : "Pagar " + a.legal.toCall) + " <kbd>C</kbd>";
    if (done) $("next").innerHTML = (t.over ? "Nova sessão" : t.seats[0].out ? "Assistir à próxima mão" : t.seats[0].stack ? "Próxima mão" : "Recomprar e continuar") + " <kbd>Enter</kbd>";
  }
  function panel() {
    document.querySelectorAll("nav button").forEach(function (b) { b.className = b.dataset.tab === opts.tab ? "on" : ""; });
    $("panel").innerHTML = !g ? "<h2>Como funciona</h2><p>Na sua vez, o painel mostra a equidade, o preço do pote e o valor de cada jogada. Antes de cada bot agir, mostra o que ele deve fazer; depois, confere.</p><p>O perfil de cada bot nasce só do que ele faz na mesa e fica guardado para a próxima sessão.</p>" :
      opts.tab === "now" ? Poker.nowHtml(g, opts) : opts.tab === "rivals" ? Poker.rivalsHtml(g, opts) : Poker.reviewHtml(g, opts);
  }
  function leave() { save(); g = null; nextAt = Infinity; known(); controls(); panel(); }
  function next() { if (g && g.table.phase === "done") { if (g.table.over) leave(); else hand(); } }

  $("setup").addEventListener("submit", function (e) {
    e.preventDefault();
    if (!Poker.x) return;                      // a matematica ainda esta carregando
    Poker.wakeAudio();
    g = Poker.createSession({ seed: (Date.now() ^ Math.floor(Math.random() * 1e9)) | 0, mode: $("mode").value, seats: +$("seats").value, styles: saved.styles, reads: saved.reads });
    opts.tab = "now"; opts.reveal = false; document.activeElement.blur(); hand();
  });
  $("seats").addEventListener("input", function () { $("seatsOut").textContent = this.value; });
  $("forget").addEventListener("click", function () { saved = fresh(); save(); known(); });
  $("fold").addEventListener("click", function () { act({ type: "fold" }); });
  $("call").addEventListener("click", function () { if (g && g.advice) act({ type: g.advice.legal.canCheck ? "check" : "call" }); });
  $("raise").addEventListener("click", function () { act({ type: "raise", to: +$("amount").value }); });
  $("next").addEventListener("click", next);
  $("leave").addEventListener("click", leave);
  $("amount").addEventListener("input", label);
  $("sizes").addEventListener("click", function (e) { if (e.target.dataset.to) setAmount(+e.target.dataset.to); });
  $("hide").addEventListener("change", function () { opts.hide = this.checked; panel(); });
  document.querySelector("nav").addEventListener("click", function (e) { if (e.target.dataset.tab) { opts.tab = e.target.dataset.tab; panel(); $("panel").scrollTop = 0; } });
  $("panel").addEventListener("click", function (e) {
    var d = e.target.dataset.do, last = g ? g.story.length - 1 : 0, k = opts.pick < 0 ? last : opts.pick;
    if (d === "reveal") opts.reveal = !opts.reveal; else if (d === "prev") opts.pick = Math.max(0, k - 1); else if (d === "next") opts.pick = Math.min(last, k + 1); else return;
    panel();
  });
  window.addEventListener("keydown", function (e) {
    if (e.ctrlKey || e.altKey || e.metaKey || e.repeat || !g) return;
    var id = { KeyF: "fold", KeyC: "call", KeyR: "raise" }[e.code];
    if (id) { if (!$(id).disabled) $(id).click(); }
    else if (e.code === "Enter" && e.target.tagName !== "BUTTON") next();
  });

  function frame(now) {
    var c = $("game"), k = Math.min(3, Math.max(1, c.clientWidth / Poker.W * (window.devicePixelRatio || 1))), w = Math.round(Poker.W * k);
    if (c.width !== w) { c.width = w; c.height = Math.round(Poker.H * k); }
    if (g && now >= nextAt) { nextAt = Infinity; var r = Poker.stepSession(g); if (r) mark(r); after(); }
    ctx.setTransform(k, 0, 0, k, 0, 0);
    Poker.draw(ctx, g && g.table, view, now);
    requestAnimationFrame(frame);
  }
  known(); controls(); panel();
  Poker.loadMath(function () { requestAnimationFrame(frame); });
})();
