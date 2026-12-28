// One table maps keys to actions; the rest of the game only knows the actions.
Game.KEYS = {
  ArrowLeft: "left", KeyA: "left",
  ArrowRight: "right", KeyD: "right",
  ArrowUp: "up", KeyW: "up",
  ArrowDown: "down", KeyS: "down",
  KeyP: "pause",
  Enter: "restart", Space: "restart"
};

Game.input = {};
Game.onPress = [];           // functions called with the action when a key goes down

window.addEventListener("keydown", function (event) {
  var action = Game.KEYS[event.code];
  if (!action) return;
  event.preventDefault();
  if (!event.repeat) Game.onPress.forEach(function (f) { f(action); });
  Game.input[action] = true;
});
window.addEventListener("keyup", function (event) {
  var action = Game.KEYS[event.code];
  if (action) Game.input[action] = false;
});
window.addEventListener("blur", function () { Game.input = {}; });
