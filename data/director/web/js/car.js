// Um veiculo dirigivel: modelo de bicicleta com aderencia, quatro rodas que sentem o chao, e a carroceria que nao atravessa parede.
// Rodas, medidas e massa vem do modelo (data/game.json); frente em -Z.
import { axisX, axisZ, clamp, lerp, sub, toward } from "./math.js";

export class Car {
	constructor(game, id, info, at) {
		this.game = game; this.id = id; this.info = info; this.pos = [...at.pos]; this.yaw = at.yaw; this.speed = 0; this.vy = 0; this.steer = 0; this.pitch = 0; this.roll = 0; this.spin = 0;
		this.gas = 0; this.turn = 0; this.brakes = 0; this.top = 38; this.rider = null; this.solid = true;
		const w = info.wheels; this.base = Math.max(1, (Math.abs(w.wheel_lr[2] - w.wheel_lf[2]) + Math.abs(w.wheel_rr[2] - w.wheel_rf[2])) / 2);
	}
	get vel() { const z = axisZ(this.yaw); return [-z[0] * this.speed, this.vy, -z[2] * this.speed]; }
	local(p) { const d = sub(p, this.pos), x = axisX(this.yaw), z = axisZ(this.yaw); return [d[0] * x[0] + d[2] * x[2], d[1], d[0] * z[0] + d[2] * z[2]]; }
	world(p) { const x = axisX(this.yaw), z = axisZ(this.yaw); return [this.pos[0] + x[0] * p[0] + z[0] * p[2], this.pos[1] + p[1], this.pos[2] + x[2] * p[0] + z[2] * p[2]]; }
	at() { return { pos: [...this.pos], yaw: this.yaw }; }

	step(dt) {
		const g = this.game, k = g.input;
		if (!this.rider) { this.gas = this.turn = 0; this.brakes = 0.3; }
		else if (!this.rider.driven) { const mine = g.canAct() && k; this.gas = mine ? k.axis("back", "forward") : 0; this.turn = mine ? k.axis("right", "left") : 0; this.brakes = !mine || k.held("jump") ? 1 : 0; }
		const v = this.speed, against = this.gas * v < -1;
		let a = against || (v > this.top && this.gas > 0) || (v < -9 && this.gas < 0) ? 0 : this.gas * 5;
		const stop = (against ? 9 : 8 * this.brakes) + (Math.abs(this.gas) < 0.05 ? 0.4 : 0) + 0.0012 * v * v;
		this.speed = toward(v + a * dt, 0, stop * dt * (a && !this.brakes ? 0.15 : 1));
		this.steer = toward(this.steer, this.turn * lerp(0.62, 0.12, clamp(Math.abs(v) / 30, 0, 1)), 1.8 * dt);
		const grip = Math.min(Math.abs(this.speed * this.speed / this.base * Math.tan(this.steer)), 8.5);      // acima disto o pneu escorrega
		if (Math.abs(this.speed) > 0.05) this.yaw += Math.sign(this.steer) * Math.sign(this.speed) * grip / Math.abs(this.speed) * dt;
		const z = axisZ(this.yaw), many = Math.max(1, Math.ceil(Math.abs(this.speed) * dt / 0.2));
		for (let i = 0; i < many; i++) { this.pos[0] -= z[0] * this.speed * dt / many; this.pos[2] -= z[2] * this.speed * dt / many; if (this.walls()) this.speed *= 0.86; }
		this.spin += this.speed * dt / this.info.radius;
		this.wheels(dt);
		if (this.pos[1] < g.ground.low - 60) g.carHome(this);
	}
	walls() {      // esferas nos cantos e no meio dos lados
		const L = this.info.low, H = this.info.high, r = 0.4, g = this.game.ground, was = [...this.pos];
		for (const x of [L[0] + r, H[0] - r]) for (const z of [L[2] + r, (L[2] + H[2]) / 2, H[2] - r]) {
			const p = this.world([x, 0, z]), q = [...p];
			if (g.push(q, r, this.info.radius + 0.35, Math.max(this.info.radius + 0.4, H[1] - r))) { this.pos[0] += q[0] - p[0]; this.pos[2] += q[2] - p[2]; }
		}
		return Math.hypot(this.pos[0] - was[0], this.pos[2] - was[2]) > 0.01;
	}
	wheels(dt) {      // altura e inclinacao pelo chao sob cada roda
		const W = this.info.wheels, y = {};
		let sum = 0, n = 0;
		for (const k in W) { const p = this.world(W[k]), f = this.game.ground.floor(p[0], p[2], this.pos[1] + 0.7, this.pos[1] - 0.9, 0.5); y[k] = f; if (f !== null) { sum += f; n++; } }
		if (n < 2) { this.vy -= 18 * dt; this.pos[1] += this.vy * dt; return; }
		const mid = sum / n - this.info.low[1], h = k => y[k] === null ? sum / n : y[k], soft = 1 - Math.exp(-14 * dt), wide = Math.abs(W.wheel_rf[0] - W.wheel_lf[0]) || 1.4;
		if (this.pos[1] > mid + 0.35) { this.vy -= 18 * dt; this.pos[1] = Math.max(mid, this.pos[1] + this.vy * dt); return; }
		this.vy = 0; this.pos[1] = lerp(this.pos[1], mid, soft);
		this.pitch = lerp(this.pitch, Math.atan2((h("wheel_lf") + h("wheel_rf") - h("wheel_lr") - h("wheel_rr")) / 2, this.base), soft);
		this.roll = lerp(this.roll, Math.atan2((h("wheel_rf") + h("wheel_rr") - h("wheel_lf") - h("wheel_lr")) / 2, wide), soft);
	}
	shove(b) {      // quem esta a pe nao entra na lataria
		const L = this.info.low, H = this.info.high, q = this.local(b.pos), r = b.radius;
		if (q[1] > H[1] - 0.2 || q[1] < -1.6 || q[0] < L[0] - r || q[0] > H[0] + r || q[2] < L[2] - r || q[2] > H[2] + r) return;
		const out = [q[0] - (L[0] - r), H[0] + r - q[0], q[2] - (L[2] - r), H[2] + r - q[2]], k = out.indexOf(Math.min(...out));
		q[k >> 1 ? 2 : 0] += k & 1 ? out[k] : -out[k];
		const p = this.world(q); b.pos[0] = p[0]; b.pos[2] = p[2];
	}
}
