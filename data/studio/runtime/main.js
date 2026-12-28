// Joins the parts: a fixed-step loop, the texts over the picture, and the passage between levels.
(function () {
  var $ = function (i) { return document.getElementById(i); }, view = new Studio.View($("game")), g = Studio.game, s = Studio.create(0), last = 0, pending = 0, begun = false, told = "";
  if (!view.gl) { $("note").textContent = "This game needs WebGL 2."; return; }
  function controls() { return "Arrows or WASD move" + (g.side ? ", Space jumps" : "") + (g.player.attack !== "none" ? ", " + (g.side ? "X" : "Space") + " attacks" : "") + "."; }
  function goal() {
    var w = g.win, r = [], n = function (i) { return g.things[i].id.replace(/_/g, " "); };
    if (w.collect.length) r.push("collect every " + w.collect.map(n).join(" and ")); if (w.defeat.length) r.push("defeat every " + w.defeat.map(n).join(" and "));
    if (w.survive) r.push("last " + w.survive + " seconds"); if (w.reach >= 0) r.push("reach the " + n(w.reach));
    return r.join(", then ").replace(/^./, function (c) { return c.toUpperCase(); }) + ".";
  }
  Studio.onPress.push(function (a) {
    if (!begun) Studio.play("music");
    begun = true;
    if (a === "again" || (a === "next" && s.over < 0)) s = Studio.create(s.level);
    else if (a === "next" && s.over > 0) s = Studio.create((s.level + 1) % Studio.levels.length);
  });
  function text() {
    var n = {}, line = "Level " + (s.level + 1) + " of " + Studio.levels.length + "   Health " + s.p.hp + "/" + g.player.health;
    Studio.left(s).forEach(function (i) { n[i] = (n[i] || 0) + 1; });
    Object.keys(n).forEach(function (i) { line += "   " + i.replace(/_/g, " ") + (i === "time" ? " " + Math.ceil(g.win.survive - s.t) : " " + n[i]); });
    if (Object.keys(s.have).length) line += "   have " + Object.keys(s.have).join(", ").replace(/_/g, " ");
    if (g.time) line += "   " + Math.ceil(g.time - s.t) + " s";
    if (line !== told) $("bar").textContent = told = line;
    var note = s.over > 0 ? (s.level + 1 < Studio.levels.length ? "Level complete. Press Enter." : "You finished " + g.title + ". Press Enter to play again.") : s.over < 0 ? "Try again: press Enter." : !begun || s.t < 4 ? goal() + " " + controls() : "";
    if ($("note").textContent !== note) $("note").textContent = note;
  }
  function frame(now) {
    pending = Math.min(0.25, pending + (now - last) / 1000); last = now;
    while (pending >= Studio.STEP) { Studio.step(s, Studio.input); if (begun) s.events.forEach(Studio.play); pending -= Studio.STEP; }
    view.draw(s); text();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(function (now) { last = now; frame(now); });
})();
