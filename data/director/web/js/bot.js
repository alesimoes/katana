// Joga o jogo de verdade, com a fisica, os caminhos e as regras dele: anda, dirige, fala, luta e escolhe. Serve aos testes.
import { add, clamp, dist, flat, len, mul, norm, spin, sub } from "./math.js";

export class Bot {
	constructor(game, choice = 0) { this.g = game; this.choice = choice; this.way = []; this.leg = 0; this.goal = null; this.think = 0; this.still = 0; this.last = [0, 0, 0]; this.back = 0; this.spent = 0; this.walked = 0; }
	step(dt) {
		const g = this.g, p = g.player;
		if (g.busy) return;
		p.driven = true; p.push = [0, 0, 0]; this.spent += dt; this.think -= dt;
		const went = dist(p.pos, this.last); this.walked += went < 3 ? went : 0;
		if (g.lines.length) return g.nextLine();
		if (g.choosing) return g.pick(Math.min(this.choice, g.story.goal().options.length - 1));
		if (p.car) this.drive(p, dt);
		else {
			const f = g.foes.reduce((a, b) => !a || dist(b.pos, p.pos) < dist(a.pos, p.pos) ? b : a, null), s = g.story.goal() || {};
			p.rival = null;
			if (s.do === "escape") this.away(p, f);
			else if (f && dist(p.pos, f.pos) < 6) this.fight(p, f);
			else this.travel(p, dt);
		}
		this.last = [...p.pos];
	}
	fight(p, f) {
		const d = sub(f.pos, p.pos); d[1] = 0; this.goal = null;
		if (p.life && f.life) { p.rival = f; p.push = norm(d); return; }      // luta com os mesmos golpes e a mesma cabeca dos inimigos
		if (p.life) p.life.foe = f;      // inimigo ainda sem modelo: o golpe simples precisa do alvo
		p.attack(); p.fast = true; p.push = len(d) > 1.5 && p.clock >= p.nextHit - 0.15 ? norm(d) : mul(norm(d), -0.8);      // bate e recua
	}
	away(p, f) {
		if (!f) return;
		const G = this.g.ground, D = this.g.dice;
		if (this.think <= 0 || this.leg >= this.way.length) {
			this.think = 6;
			let best = -1;
			for (let k = 0; k < 24; k++) { const q = G.point(Math.floor(D.next() * G.n)), gain = dist(q, f.pos) - 0.3 * dist(q, p.pos); if (gain > best) { best = gain; this.goal = q; } }
			this.way = G.way(p.pos, this.goal); this.leg = 0;
		}
		p.fast = true; p.push = this.along(p.pos, 0.6);
	}
	along(at, reach) {
		while (this.leg < this.way.length && flat(this.way[this.leg], at) < reach) this.leg++;
		if (this.leg >= this.way.length) return [0, 0, 0];
		const d = sub(this.way[this.leg], at); d[1] = 0;
		return norm(d);
	}
	travel(p, dt) {
		const g = this.g, t = g.target(), pr = g.prompt;
		if (!t) return;
		if (pr && ({ door: ["door"], person: ["talk", "mission"], car: ["car"], loot: ["take"] }[t.what] || []).includes(pr.do) && (pr.do !== "car" || pr.car.id === (g.story.goal() || {}).vehicle)) { g.use(); this.goal = null; return; }
		if (!this.goal || dist(this.goal, t.pos) > 1 || this.think <= 0 || this.leg >= this.way.length) { this.goal = [...t.pos]; this.think = 4; this.way = g.ground.way(p.pos, this.goal); this.leg = 0; }
		p.fast = true; p.push = this.along(p.pos, 0.3);
		if (!len(p.push)) { const d = sub(this.goal, p.pos); d[1] = 0; p.push = len(d) > 0.4 ? norm(d) : [0, 0, 0]; }      // no fim da malha: vai reto
		this.still = dist(p.pos, this.last) < 0.01 ? this.still + dt : 0;
		if (this.still > 0.8) { p.push = spin(p.push, g.dice.next() < 0.5 ? 1.3 : -1.3); if (this.still > 1.2) { this.still = 0; this.think = 0; } }      // preso numa quina: passo de lado
	}
	drive(p, dt) {
		const g = this.g, c = p.car, s = g.story.goal() || {};
		c.gas = c.turn = c.brakes = 0;
		if (s.do !== "drive" || c.id !== s.vehicle) { c.brakes = 1; if (Math.abs(c.speed) < 2) { g.leaveCar(); this.goal = null; } return; }      // nao precisa mais do carro
		if (!this.goal || dist(this.goal, s.pos) > 0.01 || this.think <= 0) { this.goal = s.pos; this.think = 5; this.way = g.ground.way(c.pos, s.pos, true); this.leg = 0; }
		const v = c.speed, far = clamp(Math.abs(v) * 0.7, 3, 9);
		while (this.leg < this.way.length - 1 && flat(this.way[this.leg], c.pos) < far) this.leg++;
		if (!this.way.length) return;
		const l = c.local(this.way[this.leg]), a = Math.atan2(-l[0], -l[2]);
		if (this.back > 0) { this.back -= dt; c.gas = -0.7; c.turn = -Math.sign(a); return; }
		const want = clamp(11 - Math.abs(a) * 12, 2.5, 11);
		c.gas = clamp((want - v) * 0.5, 0, 1); c.brakes = clamp((v - want - 1) * 0.4, 0, 1); c.turn = clamp(a * 2.2, -1, 1);
		this.still = Math.abs(v) < 0.4 ? this.still + dt : 0;
		if (this.still > 1.5 || Math.abs(a) > 2) { this.still = 0; this.back = 1.3; }
	}
}
