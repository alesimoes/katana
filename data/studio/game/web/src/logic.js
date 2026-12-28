// Liga o esqueleto do jogo (Game.create, Game.step) as mecanicas de src/mech. As regras e as fases vem de src/rules.js e src/levels.js.
var Game = globalThis.Game || (globalThis.Game = {});
Game.STEP = 1 / 60;
Game.WIDTH = 640;
Game.HEIGHT = 400;
Game.world = Mech.world.load(Mech.RULES, Mech.LEVELS);

Game.create = function (seed, players) { return Mech.world.create(Game.world, seed, players || 1, 0); };
Game.mask = function (input) {                                      // { left: true, ... } -> um numero, que cabe numa mensagem de rede
  var m = 0;
  for (var k in Mech.KEY) if (input[k]) m |= Mech.KEY[k];
  return m;
};
Game.step = function (state, input) { return Mech.world.step(state, [Game.mask(input)], Game.world); };
// as teclas da prova de uma fase: [[mascara, passos], ...]
Game.replay = function (state, proof) {
  proof.forEach(function (run) { for (var i = 0; i < run[1]; i++) Mech.world.step(state, [run[0]], Game.world); });
  return state;
};
