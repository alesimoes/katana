// camera: segue com zona morta, olha adiante, nao sai da fase, treme com pancadas. Fica fora das regras: aqui pode haver fracao.
Mech.camera = {
  create: function () { return { x: 0, y: 0, ahead: 0, shake: 0, sx: 0, sy: 0, set: 0, rng: 1 }; },
  // alvo e tamanhos em pixels; c = { deadX, deadY, ahead, smooth (por cento por passo), shake }
  step: function (cam, x, y, face, view, world, c) {
    cam.ahead += (face * c.ahead - cam.ahead) * c.smooth / 200;
    var tx = x + cam.ahead - view[0] / 2, ty = y - view[1] / 2, dx = tx - cam.x, dy = ty - cam.y;
    if (!cam.set) { cam.x = tx; cam.y = ty; cam.set = 1; dx = dy = 0; }
    if (Math.abs(dx) > c.deadX) cam.x += (dx - Mech.sign(dx) * c.deadX) * c.smooth / 100;
    if (Math.abs(dy) > c.deadY) cam.y += (dy - Mech.sign(dy) * c.deadY) * c.smooth / 100;
    cam.x = world[0] <= view[0] ? (world[0] - view[0]) / 2 : Mech.clamp(cam.x, 0, world[0] - view[0]);
    cam.y = world[1] <= view[1] ? (world[1] - view[1]) / 2 : Mech.clamp(cam.y, 0, world[1] - view[1]);
    cam.shake = Math.max(0, cam.shake - 0.03);
    var k = cam.shake * cam.shake * c.shake;                        // o quadrado deixa a pancada fraca quase sem tremor
    cam.sx = k * (Mech.int(cam, 201) - 100) / 100;
    cam.sy = k * (Mech.int(cam, 201) - 100) / 100;
  },
  hit: function (cam, force) { cam.shake = Math.min(1, cam.shake + force); }
};
