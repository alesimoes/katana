// Flecha, virote, faca ou lanca no ar: gravidade, resistencia do ar, e fica presa onde bate.
import { add, dist, len, mad, norm, segments, spin, sub } from "./math.js";

// a velocidade de saida que acerta `to`: a mais rasa das duas parabolas; longe demais, 45 graus
export function lob(from, to, v, g) {
	const d = sub(to, from), x = Math.max(Math.hypot(d[0], d[2]), 0.01), k = v * v * v * v - g * (g * x * x + 2 * d[1] * v * v);
	const a = k > 0 && g > 0.01 ? Math.atan2(v * v - Math.sqrt(k), g * x) : g > 0.01 ? Math.PI / 4 : Math.atan2(d[1], x);
	return [d[0] / x * Math.cos(a) * v, Math.sin(a) * v, d[2] / x * Math.cos(a) * v];
}

export class Shot {
	constructor(owner, data, power, from, speed, model) {
		this.owner = owner; this.data = data; this.power = power; this.pos = from; this.speed = speed; this.model = model;
		this.first = Math.max(len(speed), 0.1); this.flying = true; this.age = 0; this.turn = 0; this.on = null; this.dir = norm(speed);
	}
	step(dt, arena) {      // false = ja pode sumir
		const S = arena.rules.shot;
		this.age += dt;
		if (this.age > S.life) return false;
		if (!this.flying) { if (this.on) { const b = this.on.body; this.pos = add(b.pos, spin(this.at, b.yaw)); this.dir = spin(this.way, b.yaw); } return true; }
		const from = this.pos, v = len(this.speed);
		this.speed = mad(this.speed, this.speed, -v * (this.data.drag || 0) * dt); this.speed[1] -= (this.data.gravity === undefined ? 9.8 : this.data.gravity) * dt;
		const to = mad(from, this.speed, dt), wall = arena.ray(from, to), end = wall ? wall.p : to;
		this.dir = norm(this.speed); this.turn += (this.data.spin || 0) * dt;
		for (const n of [...arena.people]) {
			if (n === this.owner || !n.alive || !this.owner.against(n)) continue;
			const s = n.shape();
			for (let k = 0; k < 2; k++) {
				const [m, q] = segments(from, end, s[k], s[k + 1]);
				if (dist(m, q) >= arena.rules.hit.body + S.width) continue;
				const head = dist(q, s[2]) < S.head_near;
				this.owner.hurt(n, (this.data.damage || 20) * this.power * len(this.speed) / this.first * (head ? S.head : 1), norm([this.speed[0], 0, this.speed[2]]), { level: head ? "high" : "mid", push: S.push, stun: S.stun });
				this.flying = false; this.pos = m; this.on = n; this.at = spin(sub(m, n.body.pos), -n.body.yaw); this.way = spin(this.dir, -n.body.yaw);
				return true;
			}
		}
		this.pos = end;
		if (wall) this.flying = false;
		return true;
	}
}
