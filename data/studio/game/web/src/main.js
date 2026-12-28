// Laco de passo fixo, camera, gravacao e rede. index.html?room=nome&me=0 e me=1 em duas janelas jogam juntos (rollback);
// para jogar em maquinas diferentes, chame Game.connect(canal), com canal = WebSocket ou RTCDataChannel ja aberto.
(function () {
  var ctx = document.getElementById("game").getContext("2d"), def = Mech.RULES, ask = new URLSearchParams(location.search);
  var store = Mech.save.browser("game-" + def.hash + "-"), cam = Mech.camera.create(), me = 0, net = null, send = null;
  var state = Game.create(Date.now()), last = 0, pending = 0, started = false, stage = -1;

  Game.join = function (index, players, seed, out) {
    me = index; net = Mech.net.create(Game.world, seed, players, me, 2, 10); state = net.w; send = out;
  };
  Game.receive = function (text) { try { Mech.net.receive(net, JSON.parse(text)); } catch (e) { console.warn("message ignored"); } };
  Game.connect = function (channel, index, players, seed) {
    channel.onmessage = function (event) { Game.receive(event.data); };
    Game.join(index, players, seed, function (text) { channel.send(text); });
  };
  if (ask.get("room") && window.BroadcastChannel) {
    var room = new BroadcastChannel("game-" + ask.get("room"));
    room.send = room.postMessage;
    Game.connect(room, Number(ask.get("me")) || 0, 2, Mech.fnv(ask.get("room")));
  }

  Game.onPress.push(function (action) {
    if (!started) { started = true; Game.play("start"); }
    if (net) return;
    if (action === "use" && (state.over || state.won)) { state = Game.create(Date.now()); cam = Mech.camera.create(); }
    if (action === "save" && Mech.save.write(store, "slot1", state, def)) Game.play("coin");
    if (action === "load") { var r = Mech.save.read(store, "slot1", def); if (r.state) { state = r.state; cam = Mech.camera.create(); } else Game.play("no"); }
  });

  function advance() {
    if (net) {
      var r = Mech.net.advance(net, Game.mask(Game.input));
      send(JSON.stringify(r.send)); state = net.w;
      if (!r.ran) return;
    } else Game.step(state, Game.input);
    if (started) state.events.forEach(Game.play);
    if (state.events.indexOf("hit") >= 0) Mech.camera.hit(cam, 0.35);
    if (state.events.indexOf("crit") >= 0 || state.events.indexOf("dead") >= 0) Mech.camera.hit(cam, 0.6);
    if (state.stage !== stage) { cam = Mech.camera.create(); if (stage >= 0 && !net) Mech.save.write(store, "auto", state, def); stage = state.stage; }
    var p = state.players[me], lv = Game.world.levels[state.stage], T = def.camera.tile, k = T / Mech.CELL;
    Mech.camera.step(cam, Mech.control.cx(p) * k, Mech.control.cy(p) * k, p.face, [Game.WIDTH, Game.HEIGHT], [lv.w * T, lv.h * T], def.camera);
  }
  function frame(now) {
    pending = Math.min(0.25, pending + (now - last) / 1000);
    last = now;
    while (pending >= Game.STEP) { advance(); pending -= Game.STEP; }
    Game.draw(ctx, state, me, cam);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(function (now) { last = now; frame(now); });
})();
