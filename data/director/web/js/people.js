// Quem anda: corpo com degraus e paredes (Mover), uma pessoa do jogo (Npc) e o jogador (Player). Nada aqui desenha.
import { add, angle, axisX, axisZ, clamp, dist, flat, len, lerp, lerpAngle, mad, mul, norm, spin, sub, toward, UP, yawOf } from "./math.js";
import { Life } from "./life.js";
import { say } from "./words.js";

export class Mover {
	constructor(game, id, info, at, look = id) {      // look: qual dos corpos do grupo (bandido, bandido_2); quem ele e na historia continua sendo id
		this.game = game; this.id = id; this.bodyOf = look; this.info = info; this.R = game.rules.move;
		this.tall = clamp(((game.data && game.data.characters[look]) || info).tall || 1.75, 0.6, 2.6); this.radius = this.R.radius;
		this.pos = [...at]; this.yaw = 0; this.vel = [0, 0, 0]; this.pushed = [0, 0, 0]; this.onFloor = true; this.solid = true; this.down = false;
		const m = game.motion[look];
		this.life = m ? new Life(this, game, m) : null;      // sem os movimentos no projeto, andar e um golpe simples
	}
	remove() { if (this.life) this.life.leave(); this.gone = true; }
	face(p, dt) { const d = sub(p, this.pos); if (Math.hypot(d[0], d[2]) > 0.1) this.yaw = lerpAngle(this.yaw, yawOf(d), 1 - Math.exp(-6 * dt)); }

	walk(dir, speed, dt, hop = 0) {      // dir: para onde, no chao, de tamanho 0 a 1
		const R = this.R;
		let free = true, ease = 1 - Math.exp(-R.ease * dt);
		if (this.life) { [dir, speed, free] = this.life.tick(dir, speed, dt); if (this.life.busy) { ease = 1; hop = 0; } }
		this.vel[0] = lerp(this.vel[0], dir[0] * speed, ease) + this.pushed[0]; this.vel[2] = lerp(this.vel[2], dir[2] * speed, ease) + this.pushed[2];
		const p = len(this.pushed); this.pushed = p > 0 ? mul(this.pushed, Math.max(0, p - R.push_fade * dt) / p) : [0, 0, 0];
		this.vel[1] = hop > 0 && this.onFloor ? hop : this.vel[1] - R.gravity * dt;
		if (free && Math.hypot(dir[0], dir[2]) > 0.1) this.yaw = lerpAngle(this.yaw, yawOf(dir), 1 - Math.exp(-R.turn * dt));
		this.move(dt);
	}
	move(dt) {
		const g = this.game.ground, R = this.R, was = [...this.pos], going = Math.hypot(this.vel[0], this.vel[2]) * dt, many = Math.max(1, Math.ceil(going / 0.14));
		for (let i = 0; i < many; i++) {
			this.pos[0] += this.vel[0] * dt / many; this.pos[2] += this.vel[2] * dt / many;
			this.others();
			g.push(this.pos, this.radius, R.step + this.radius, Math.max(R.step + this.radius, this.tall - this.radius));
			if (this.onFloor && this.vel[1] <= 0) { const y = this.feel(this.pos[1] + R.step, this.pos[1] - 0.45); if (y !== null) this.pos[1] = y; }
		}
		const y = this.pos[1] + this.vel[1] * dt;
		const floor = this.vel[1] <= 0 ? this.feel(this.pos[1] + R.step, this.onFloor ? Math.min(y, this.pos[1] - 0.45) : y) : null;
		if (floor !== null) { this.pos[1] = floor; this.vel[1] = 0; this.onFloor = true; }
		else {
			if (this.vel[1] > 0 && g.ray([this.pos[0], this.pos[1] + this.tall * 0.6, this.pos[2]], [this.pos[0], y + this.tall, this.pos[2]])) this.vel[1] = 0;
			else this.pos[1] = y;
			this.onFloor = false;
		}
		if (dt > 0) { this.vel[0] = (this.pos[0] - was[0]) / dt; this.vel[2] = (this.pos[2] - was[2]) / dt; }      // o que andou de verdade: a animacao segue isto
	}
	feel(high, low) {      // o chao sob os pes: o meio e quatro pontos em volta, para nao cair em frestas
		const g = this.game.ground, r = this.radius * 0.5, min = Math.cos(this.R.slope * Math.PI / 180);
		let y = g.floor(this.pos[0], this.pos[2], high, low, min);
		if (y !== null) return y;
		for (const [x, z] of [[r, 0], [-r, 0], [0, r], [0, -r]]) { const h = g.floor(this.pos[0] + x, this.pos[2] + z, high, low, min); if (h !== null && (y === null || h > y)) y = h; }
		return y;
	}
	others() {      // corpos e veiculos ocupam lugar
		for (const o of this.game.bodies()) {
			if (o === this || !o.solid || !this.solid || Math.abs(o.pos[1] - this.pos[1]) > 1.6) continue;
			let dx = this.pos[0] - o.pos[0], dz = this.pos[2] - o.pos[2], d = Math.hypot(dx, dz);
			const min = this.radius + o.radius;
			if (d < min) { if (d < 1e-4) { dx = 1; dz = 0; d = 1; this.pos[0] += min; } else { this.pos[0] += dx / d * (min - d); this.pos[2] += dz / d * (min - d); } }
		}
		if (this.solid) for (const c of this.game.cars.values()) c.shove(this);
	}
}

export class Npc extends Mover {      // parada (olha para quem chega), passeando, ou atras do jogador
	constructor(game, id, info, at, mode, look) {
		super(game, id, info, at, look);
		this.mode = mode; this.health = info.health || 60; this.damage = info.damage || 8; this.speed = 4.2; this.way = []; this.leg = 0; this.think = 0; this.swing = -1; this.home = [...at];
		this.yaw = (info.yaw || 0) * Math.PI / 180;
		if (this.life) { this.life.side = mode === "hunt" ? "foe" : ""; this.life.scale = this.damage / 12; }
	}
	step(dt) {
		const still = [0, 0, 0];
		if (this.down) { if (this.life) this.walk(still, 0, dt); return; }      // cai ate o fim
		const who = this.game.player, gap = dist(this.pos, who.pos), d = this.game.dice;
		if (gap > 90) return;      // longe: nada para calcular
		this.think -= dt;
		if (!this.game.canAct()) { this.walk(still, 0, dt); if (gap < 4) this.face(who.pos, dt); return; }
		if (this.mode === "hunt") this.hunt(who, gap, dt);
		else if (this.mode === "stroll") {
			if (this.think <= 0 && this.leg >= this.way.length) { this.think = d.range(2, 9); this.way = this.game.ground.way(this.pos, add(this.home, [d.range(-18, 18), 0, d.range(-18, 18)])); this.leg = 0; }
			this.walk(this.along(), 1.3, dt);
		} else { this.walk(still, 0, dt); if (gap < 5) this.face(who.pos, dt); }
	}
	along() {
		while (this.leg < this.way.length && flat(this.way[this.leg], this.pos) < 0.35) this.leg++;
		if (this.leg >= this.way.length) return [0, 0, 0];
		const d = sub(this.way[this.leg], this.pos); d[1] = 0;
		return norm(d);
	}
	hunt(who, gap, dt) {
		const to = sub(who.pos, this.pos); to[1] = 0;
		const straight = norm(to), plan = () => { if (this.think <= 0 || this.leg >= this.way.length) { this.way = this.game.ground.way(this.pos, who.pos); this.leg = Math.min(1, this.way.length); this.think = 0.4; } };
		if (this.life && who.life) { plan(); const [dir, speed] = this.life.fight(who, gap, this.speed, dt, gap > 2.5 ? this.along() : straight); this.walk(dir, speed, dt); return; }
		if (this.swing >= 0) {      // o golpe demora: da tempo de sair de perto
			this.swing -= dt; this.walk([0, 0, 0], 0, dt);
			if (this.swing < 0 && gap < 2 && (!who.car || who.car.horse)) { who.hurt(this.damage); this.swing = -1; this.think = 0.9; }
			return;
		}
		if (gap < 1.5 && this.think <= 0) { this.swing = 0.4; return; }
		plan();
		this.walk(gap > 1.2 ? gap > 2.5 ? this.along() : straight : [0, 0, 0], this.speed, dt);
	}
	hurt(amount, from) { if (this.down) return; this.health -= amount; this.pushed = mul(from, 2); this.mode = "hunt"; this.check(); }
	wound(amount) { if (!this.down) { this.health -= amount; this.check(); } }      // o corpo ja reagiu (life.take)
	check() {
		if (this.health > 0) return;
		this.down = true; this.solid = false; this.game.foeDown(this);
		if (this.life) this.life.die();
		this.game.after(this.life ? 6 : 1, () => this.game.drop(this));
	}
}

export class Player extends Mover {      // camera em terceira pessoa, andar, correr, pular, bater ou usar a arma que carrega
	constructor(game, id, info) {
		super(game, id, info, [0, 0, 0]);
		this.full = info.health || 100; this.health = this.full; this.hurtAt = -99; this.clock = 0; this.nextHit = 0; this.car = null;
		this.cam = { yaw: 0, pitch: -0.18, pos: [0, 2, 3], at: [0, 1.6, 0] };
		this.push = [0, 0, 0]; this.fast = false; this.driven = false; this.rival = null;      // o jogador automatico escreve aqui
		if (this.life) this.life.side = "player";
	}
	look(yaw) { this.cam.yaw = yaw; this.cam.pitch = -0.18; }
	noted(what) {      // o que a vida dele fez: a arma na mao mostra os botoes; o primeiro ataque com ela encerra a dica
		if (this.driven || !this.life) return;
		if (what === "equip" && this.life.then === "") this.showKeys = true; else if ((what === "attack" || what === "shoot") && this.life.held) { this.learned = true; this.game.ui.hideTip(); }
	}
	teach() {      // volta diante de um inimigo enquanto ele nao tiver atacado
		const l = this.life, ui = this.game.ui; if (!ui || !ui.tip || !l.held || l.state !== "free") return;
		if (this.showKeys) { this.showKeys = false; ui.note(say("weapon", l.label(this.game.data.language))); } else if (!l.foe) return;
		if (this.learned || this.clock - (this.taught ?? -99) < 20) return;
		this.taught = this.clock; ui.tip(say(l.ranged ? "tip_ranged" : "tip_melee", l.label(this.game.data.language)));
	}
	step(dt) {
		const P = this.game.rules.player, g = this.game, k = g.input;
		this.clock += dt;
		if (this.clock - this.hurtAt > P.heal_after && this.health > 0) this.health = Math.min(this.full, this.health + P.heal * dt);
		if (this.car && this.car.horse) { if (this.life) this.life.carried(g.story.items, g.data.items); return; }      // horse.js leva o corpo
		if (this.car) { this.pos = mad(this.car.pos, UP, 0.2); return; }
		let dir = [0, 0, 0], run = false, hop = 0, pace = 0;
		if (this.life) this.life.carried(g.story.items, g.data.items);
		if (g.canAct()) {
			if (this.driven && this.life && this.rival && this.rival.life && !this.rival.gone) [dir, pace] = this.life.fight(this.rival, dist(this.pos, this.rival.pos), this.R.run, dt, this.push);
			else if (this.driven) { dir = this.push; run = this.fast; }
			else if (k) {
				dir = spin([k.axis("left", "right"), 0, k.axis("forward", "back")], this.cam.yaw);
				if (len(dir) > 1) dir = norm(dir);
				run = k.held("run"); hop = k.hit("jump") ? this.R.jump : 0;
				if (this.life) this.orders(dir, k); else if (k.held("attack")) this.attack();
			}
		}
		this.walk(dir, pace > 0 ? pace : run ? this.R.run : this.R.walk, dt, hop);
		if (this.pos[1] < g.ground.low - 60) g.fail("fell");
	}
	orders(dir, k) {      // os botoes de quem luta de verdade
		const l = this.life, c = this.cam, far = mad(c.pos, norm(sub(c.at, c.pos)), 60), wall = this.game.ray(c.pos, far), at = wall && dist(wall.p, c.pos) > dist(c.pos, this.pos) ? wall.p : far;
		l.foe = this.ahead(6); this.teach();
		if (l.ranged) { l.aim(k.held("block") || k.held("attack"), at); if (k.held("attack")) l.shoot(); }      // segura para mirar, solta para guardar; o clique dispara
		else { l.goal = at; l.block(k.held("block")); if (k.hit("attack")) this.attack(); if (k.hit("heavy")) l.attack(true); if (k.hit("throw")) l.throw(); }
		if (l.state === "block") this.face(l.foe ? l.foe.pos : mad(this.pos, axisZ(c.yaw), -1), 0.05);
		if (k.hit("dodge")) { const side = k.axis("left", "right"); l.dodge(dir, Math.abs(side) > 0.5 && Math.abs(side) > Math.abs(k.axis("forward", "back")) * 1.5 ? Math.sign(side) : 0); }      // so A ou D: rola de lado
		if (k.hit("crouch")) l.crouch(!l.crouched);
		if (k.hit("weapon")) l.nextWeapon();
	}
	ahead(far) {      // o inimigo mais perto, contando mais o que esta para onde a camera olha
		const front = mul(axisZ(this.cam.yaw), -1);
		let best = null, near = far;
		for (const f of this.game.foes) { const d = sub(f.pos, this.pos), n = norm(d), cost = len(d) * (1.4 - 0.4 * (n[0] * front[0] + n[2] * front[2])); if (cost < near && !f.down) { near = cost; best = f; } }
		return best;
	}
	wound(x) { this.hurt(x); }
	weapon() {      // a melhor que ele carrega; sem nenhuma, os punhos
		let best = { damage: this.game.rules.player.fists, reach: 1.9 };
		for (const i in this.game.story.items) { const it = this.game.data.items[i] || {}; if (it.kind === "weapon" && this.game.story.items[i] > 0 && (it.damage || 25) > best.damage) best = { damage: it.damage || 25, reach: 2.4 }; }
		return best;
	}
	attack() {
		if (this.car) return;
		if (this.life && (!this.life.foe || this.life.foe.life)) { this.life.attack(false); return; }
		if (this.clock < this.nextHit) return;
		this.nextHit = this.clock + 0.55;
		const w = this.weapon();
		let best = null, near = w.reach;
		for (const f of this.game.foes) { const d = dist(this.pos, f.pos); if (d < near) { near = d; best = f; } }
		if (best) { this.face(best.pos, 1); best.hurt(w.damage, norm(sub(best.pos, this.pos))); }
	}
	hurt(x) {
		if (this.health <= 0) return;
		this.hurtAt = this.clock; this.health -= x;
		if (this.health > 0) return;
		this.health = 0;
		if (this.life) this.life.die();      // cai antes de a missao recomecar
		this.game.after(this.life ? this.game.rules.player.fallen : 0, () => { if (this.health <= 0) this.game.fail("down"); });
	}
	view(dt) {      // a camera: atras do ombro, sem atravessar parede
		const c = this.cam, car = this.car;
		if (car && Math.abs(car.speed) > 3 && !(this.life && this.life.state === "aim")) c.yaw = lerpAngle(c.yaw, car.yaw, 1 - Math.exp(-2 * dt));
		const from = car ? mad(car.pos, UP, car.horse ? 2.15 * car.k : 1.6) : mad(this.pos, UP, this.tall * 0.9), side = car ? 0 : 0.35, far = car ? car.horse ? 4.6 : 6.5 : 2.7;
		const cp = Math.cos(c.pitch), back = [Math.sin(c.yaw) * cp, -Math.sin(c.pitch), Math.cos(c.yaw) * cp];
		const hub = mad(from, axisX(c.yaw), side), end = mad(hub, back, far + 0.2), wall = this.game.ray(from, hub) ? { t: 0 } : this.game.ray(hub, end), d = wall ? Math.max(0.3, wall.t * (far + 0.2) - 0.2) : far;
		c.pos = mad(hub, back, d); c.at = mad(hub, back, -10);
	}
}
