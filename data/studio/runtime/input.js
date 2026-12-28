// One table maps keys to actions; the rules only know the actions.
Studio.KEYS = {
  ArrowLeft: "left", KeyA: "left", ArrowRight: "right", KeyD: "right", ArrowUp: "up", KeyW: "up", ArrowDown: "down", KeyS: "down",
  Space: "main", KeyX: "attack", KeyJ: "attack", Enter: "next", KeyR: "again"
};
Studio.input = {};
Studio.onPress = [];
Studio.press = function (action, on) {
  if (action === "main") action = Studio.game.side ? "jump" : "attack";
  Studio.input[action] = on;
  if (action === "up" && Studio.game.side) Studio.input.jump = on;
};
window.addEventListener("keydown", function (e) {
  var a = Studio.KEYS[e.code]; if (!a) return;
  e.preventDefault();
  if (!e.repeat) Studio.onPress.forEach(function (f) { f(a); });
  Studio.press(a, true);
});
window.addEventListener("keyup", function (e) { var a = Studio.KEYS[e.code]; if (a) Studio.press(a, false); });
window.addEventListener("blur", function () { Studio.input = {}; });
// Touch: drag to move, tap to jump or attack.
(function () {
  var from = null;
  window.addEventListener("pointerdown", function (e) { if (e.pointerType !== "touch") { Studio.onPress.forEach(function (f) { f("next"); }); return; } from = [e.clientX, e.clientY, Date.now()]; Studio.onPress.forEach(function (f) { f("next"); }); });
  window.addEventListener("pointermove", function (e) {
    if (!from) return; var dx = e.clientX - from[0], dy = e.clientY - from[1], k = 24;
    Studio.press("left", dx < -k); Studio.press("right", dx > k); Studio.press("up", dy < -k); Studio.press("down", dy > k);
  });
  window.addEventListener("pointerup", function () { if (from && Date.now() - from[2] < 200) { Studio.press("main", true); setTimeout(function () { Studio.press("main", false); }, 120); } from = null; ["left", "right", "up", "down"].forEach(function (a) { Studio.press(a, false); }); });
})();
