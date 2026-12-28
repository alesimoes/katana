extends RefCounted
# camera: segue com zona morta, olha adiante, nao sai da fase, treme com pancadas. Igual a camera.js, em pixels.

const Core := preload("core.gd")


static func create() -> Dictionary:
	return { "x": 0.0, "y": 0.0, "ahead": 0.0, "shake": 0.0, "sx": 0.0, "sy": 0.0, "set": 0, "rng": 1 }


static func step(cam: Dictionary, x: float, y: float, face: int, view: Vector2, world: Vector2, c: Dictionary) -> void:
	cam.ahead += (face * c.ahead - cam.ahead) * c.smooth / 200.0
	var tx: float = x + cam.ahead - view.x / 2
	var ty: float = y - view.y / 2
	var dx: float = tx - cam.x
	var dy: float = ty - cam.y
	if not cam.set:
		cam.x = tx
		cam.y = ty
		cam.set = 1
		dx = 0
		dy = 0
	if absf(dx) > c.deadX:
		cam.x += (dx - signf(dx) * c.deadX) * c.smooth / 100.0
	if absf(dy) > c.deadY:
		cam.y += (dy - signf(dy) * c.deadY) * c.smooth / 100.0
	cam.x = (world.x - view.x) / 2 if world.x <= view.x else clampf(cam.x, 0, world.x - view.x)
	cam.y = (world.y - view.y) / 2 if world.y <= view.y else clampf(cam.y, 0, world.y - view.y)
	cam.shake = maxf(0, cam.shake - 0.03)
	var k: float = cam.shake * cam.shake * c.shake
	cam.sx = k * (Core.pick(cam, 201) - 100) / 100.0
	cam.sy = k * (Core.pick(cam, 201) - 100) / 100.0


static func hit(cam: Dictionary, force: float) -> void:
	cam.shake = minf(1, cam.shake + force)
