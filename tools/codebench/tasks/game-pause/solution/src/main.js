// Joins the parts: a fixed-step loop, so the rules run at the same speed on every machine.
(function () {
  var ctx = document.getElementById("game").getContext("2d");
  var state = Game.create(Date.now());
  var last = 0, pending = 0, started = false;

  Game.onPress.push(function (action) {
    if (!started) { started = true; Game.play("start"); }
    if (action === "pause") Game.togglePause(state);
    if (action === "restart" && state.over) state = Game.create(Date.now());
  });

  function frame(now) {
    pending = Math.min(0.25, pending + (now - last) / 1000);     // a hidden tab does not cause a burst of steps
    last = now;
    while (pending >= Game.STEP) {
      Game.step(state, Game.input);
      if (started) state.events.forEach(Game.play);
      if (state.over) Game.best = Math.max(Game.best || 0, state.score);
      pending -= Game.STEP;
    }
    Game.draw(ctx, state);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(function (now) { last = now; frame(now); });
})();
