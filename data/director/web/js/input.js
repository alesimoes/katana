// Teclado, mouse e controle viram acoes. Os nomes sao os mesmos do jogo em Godot.
const KEYS = { KeyA: "left", ArrowLeft: "left", KeyD: "right", ArrowRight: "right", KeyW: "forward", ArrowUp: "forward", KeyS: "back", ArrowDown: "back", ShiftLeft: "run", ShiftRight: "run", Space: "jump", KeyE: "use", KeyQ: "heavy", AltLeft: "dodge", KeyC: "crouch", Tab: "weapon", KeyG: "throw", KeyM: "map" };
const PAD = { 0: "jump", 1: "dodge", 2: "use", 3: "heavy", 4: "run", 5: "attack", 6: "block", 8: "map", 9: "pause", 11: "crouch", 12: "weapon", 15: "throw" };

export class Input {
	constructor(canvas) {
		this.canvas = canvas; this.down = {}; this.fresh = {}; this.padDown = {}; this.stick = [0, 0]; this.turn = [0, 0]; this.onAction = () => { };
		addEventListener("keydown", e => { const a = KEYS[e.code]; if (a) { e.preventDefault(); if (!e.repeat) this.press(a); } else if (e.code === "Escape" || e.code === "KeyP") { if (!e.repeat) this.onAction("pause"); } else if (/^Digit[1-4]$/.test(e.code)) this.onAction("pick", +e.code[5] - 1); });
		addEventListener("keyup", e => { const a = KEYS[e.code]; if (a) this.down[a] = false; });
		addEventListener("blur", () => { this.down = {}; });
		addEventListener("contextmenu", e => e.preventDefault());
		canvas.addEventListener("mousedown", e => this.press(e.button === 2 ? "block" : "attack"));
		addEventListener("mouseup", e => { this.down[e.button === 2 ? "block" : "attack"] = false; });
		addEventListener("mousemove", e => { if (this.locked) { this.turn[0] += e.movementX * 0.0026; this.turn[1] += e.movementY * 0.0022; } });
		document.addEventListener("pointerlockchange", () => { if (!this.locked && this.wanted) this.onAction("unlock"); });
	}
	get locked() { return document.pointerLockElement === this.canvas; }
	lock(on) { this.wanted = on; if (on && !this.locked) { const p = this.canvas.requestPointerLock && this.canvas.requestPointerLock(); if (p && p.catch) p.catch(() => { }); } else if (!on && this.locked) document.exitPointerLock(); }
	press(a) { this.down[a] = true; this.fresh[a] = true; this.onAction(a); }
	held(a) { return !!this.down[a] || !!this.padDown[a]; }
	hit(a) { const f = !!this.fresh[a]; this.fresh[a] = false; return f; }      // apertou desde a ultima vez que perguntaram
	axis(a, b) { const s = a === "left" ? this.stick[0] : a === "forward" ? this.stick[1] : a === "right" ? -this.stick[0] : -this.stick[1]; return Math.max(-1, Math.min(1, (this.down[b] ? 1 : 0) - (this.down[a] ? 1 : 0) + s)); }
	poll(dt) {
		const p = navigator.getGamepads && [...navigator.getGamepads()].find(x => x && x.connected);
		if (!p) { this.stick = [0, 0]; return; }
		const dead = x => Math.abs(x) < 0.2 ? 0 : x;
		this.stick = [dead(p.axes[0]), dead(p.axes[1])]; this.turn[0] += dead(p.axes[2]) * 2.6 * dt; this.turn[1] += dead(p.axes[3]) * 1.8 * dt;
		for (const b in PAD) { const on = p.buttons[b] && p.buttons[b].pressed, a = PAD[b]; if (on && !this.padDown[a]) { this.fresh[a] = true; this.onAction(a); } this.padDown[a] = on; }
	}
	calm() { this.fresh = {}; }
}
