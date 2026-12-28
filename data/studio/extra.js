// Rules that game.json cannot describe. The studio never overwrites this file, and its automatic player runs it too.
// Keep everything that changes in state.x (plain data), use Studio.random(state), never Math.random or the clock.
// state: t (seconds), p (player: x, y, vx, vy, hp), things ([{t, x, y, on}], Studio.game.things[t].id is the name), over (1 won, -1 lost)
// Example: the player loses one health every 20 seconds.
// Studio.extra.start = function (state) { state.x.next = 20; };
// Studio.extra.step = function (state, input) { if (state.t > state.x.next) { state.x.next += 20; Studio.hurt(state, 1); } };
