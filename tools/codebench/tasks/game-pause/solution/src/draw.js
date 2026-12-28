// Draws a state on the canvas. It reads the state and never changes it.
Game.circle = function (ctx, item, color) {
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.arc(item.x, item.y, item.r, 0, Math.PI * 2);
  ctx.fill();
};

Game.draw = function (ctx, state) {
  ctx.fillStyle = "#141827";
  ctx.fillRect(0, 0, Game.WIDTH, Game.HEIGHT);

  var p = state.player, reach = 60 + 260 * state.light;
  var glow = ctx.createRadialGradient(p.x, p.y, 0, p.x, p.y, reach);
  glow.addColorStop(0, "rgba(255, 214, 120, 0.45)");
  glow.addColorStop(1, "rgba(255, 214, 120, 0)");
  ctx.fillStyle = glow;
  ctx.fillRect(0, 0, Game.WIDTH, Game.HEIGHT);

  Game.circle(ctx, state.spark, "#7de3ff");
  Game.circle(ctx, p, "#ffd678");

  ctx.fillStyle = "#e8ecf8";
  ctx.font = "16px sans-serif";
  ctx.textAlign = "left";
  ctx.fillText("Sparks: " + state.score, 14, 24);
  ctx.fillText("Best: " + (Game.best || 0), 120, 24);
  ctx.fillRect(14, 34, 120 * state.light, 6);
  if (state.paused) {
    ctx.textAlign = "center";
    ctx.font = "24px sans-serif";
    ctx.fillText("Paused", Game.WIDTH / 2, Game.HEIGHT / 2);
  }
  if (state.over) {
    ctx.textAlign = "center";
    ctx.font = "24px sans-serif";
    ctx.fillText("The light went out. Press Enter.", Game.WIDTH / 2, Game.HEIGHT / 2);
  }
};
