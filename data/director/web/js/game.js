// O jogo: lugares, elenco, veiculos, missoes e a passagem do tempo, em passos de 1/60 s. As mesmas regras de main.gd (Godot).
// Nao desenha nem le teclado: a tela (main.js) e os testes (tests.js, em node) usam este mesmo objeto.
import { add, axisX, clamp, dist, flat, mad, sub, UP } from "./math.js";
import { Dice } from "./math.js";
import { Ground } from "./ground.js";
import { Npc, Player } from "./people.js";
import { Car } from "./car.js";
import { Horse } from "./horse.js";
import { Story, slug } from "./story.js";
import { say, speak } from "./words.js";
import extra from "./extra.js";

export const STEP = 1 / 60;

export class Game {
	// files: {json(path), bytes(path)}, promessas. ui: o que a tela mostra (hud.js); sem ela, tudo segue igual
	static async load(files, ui = null, input = null, seed = 7) {
		const data = await files.json("data/game.json"), rules = await files.json("data/rules.json"), motion = {};
		for (const id in data.characters) if (data.characters[id].life) motion[id] = await files.json(`data/motion/${id}.json`);
		const grounds = {}, g = new Game(data, rules, motion, ui, input, seed);
		g.fetchGround = async id => grounds[id] || (grounds[id] = new Ground(await files.bytes(`data/${id}.ground`)));
		return g;
	}
	constructor(data, rules, motion, ui, input, seed) {
		speak(data.language);
		this.data = data; this.rules = rules; this.motion = motion; this.ui = ui; this.input = input; this.dice = new Dice(seed);
		this.story = new Story(data); this.told = () => { }; this.struck = (by, who, damage) => { if (this.ui) this.ui.struck(by, who, damage); }; this.heard = (life, what) => { if (this.ui) this.ui.did(life.body, what); };
		this.people = []; this.shots = []; this.later = []; this.time = 0;      // o que life.js espera de uma arena
		this.cast = {}; this.npcs = []; this.cars = new Map(); this.carAt = {}; this.foes = []; this.loot = []; this.doors = []; this.taken = {};
		this.place = ""; this.ground = null; this.lines = []; this.afterLines = null; this.choosing = false; this.state = "menu"; this.left = 0; this.timer = -1; this.held = 0; this.prompt = null;
		this.chapter = ""; this.ended = false; this.testing = false; this.spots = []; this.busy = 0;
		this.fought = new Set(data.missions.flatMap(m => m.steps).filter(s => ["defeat", "escape", "survive"].includes(s.do) && s.who).map(s => s.who));
		for (const id in data.vehicles) { const v = data.vehicles[id]; if (v.place) this.carAt[id] = { place: v.place, at: this.carStart(v) }; }
		this.player = new Player(this, data.player, data.characters[data.player]);
	}
	carStart(v) { return { pos: [v.pos[0], v.pos[1] + 0.05, v.pos[2]], yaw: v.yaw * Math.PI / 180 }; }
	ray(a, b) { return this.ground.ray(a, b); }
	bodies() { return this.player.car ? this.npcs : [this.player, ...this.npcs]; }
	after(sec, f) { this.later.push([this.time + sec, f]); }
	note(text) { if (this.ui && !this.testing) this.ui.note(text); }

	// ---- lugares ----
	async open(id, at = null) {
		if (this.player.car) this.leaveCar();
		this.busy++;
		const ground = await this.fetchGround(id);
		if (this.ui) await this.ui.place(id, this.data.places[id], ground);
		this.busy--;
		this.keepCars();
		for (const n of [...this.npcs]) this.drop(n);
		this.cast = {}; this.cars = new Map(); this.foes = []; this.loot = []; this.doors = []; this.shots = []; this.later = [];
		this.place = id; this.ground = ground;
		const D = this.data, info = D.places[id];
		for (const p in D.places) if (D.places[p].in === id) this.doors.push({ pos: D.places[p].at, to: p, leave: false });
		if (info.in) this.doors.push({ pos: info.spawn, to: info.in, leave: true });
		for (const c in D.characters) {
			const ch = D.characters[c];
			if (c === D.player || this.story.beaten[c] || ch.place !== id || ch.role === "enemy" && this.fought.has(c) && !this.wanted(c)) continue;
			const many = ch.role === "civil" || ch.role === "enemy" ? ch.count || 1 : 1;
			for (let i = 0; i < many; i++) {
				const n = this.person(c, i ? ground.snap(add(ch.pos, [this.dice.range(-14, 14), 0, this.dice.range(-14, 14)])) : ch.pos, { civil: "stroll", enemy: "hunt" }[ch.role] || "stand");
				if (!i) this.cast[c] = n;
				if (ch.role === "enemy") this.foes.push(n);
			}
		}
		for (const c in this.carAt) if (this.carAt[c].place === id) this.cars.set(c, new (D.vehicles[c].horse ? Horse : Car)(this, c, D.vehicles[c], this.carAt[c].at));
		ground.cars = [...this.cars.values()];
		for (const i in D.items) if (D.items[i].place === id && !this.taken[i]) this.loot.push({ item: i, pos: D.items[i].pos, step: false });
		const p = this.player;
		p.pos = [...(at || ground.spawn)]; p.vel = [0, 0, 0]; p.pushed = [0, 0, 0]; p.onFloor = true;
		if (this.story.mission) this.stepThings();
		this.hour(); extra.placeOpened(this, id); this.told("place", id);
	}
	wanted(c) { return this.data.missions.some(m => m.giver === c || m.steps.some(s => (s.do === "talk" || s.do === "deliver") && s.who === c)); }      // inimigo com quem tambem se fala fica no lugar dele
	person(id, at, mode) { const L = this.data.characters[id].looks, k = this.turn = (this.turn || 0) + 1, n = new Npc(this, id, this.data.characters[id], at, mode, L ? L[k % L.length] : id); this.npcs.push(n); if (this.ui) this.ui.enter(n); return n; }
	drop(n) { const i = this.npcs.indexOf(n); if (i < 0) return; this.npcs.splice(i, 1); n.remove(); if (this.ui) this.ui.leave(n); }
	keepCars() { for (const [id, c] of this.cars) this.carAt[id] = { place: this.place, at: c.at() }; }
	carHome(c) { const s = this.carStart(this.data.vehicles[c.id]); c.pos = s.pos; c.yaw = s.yaw; c.speed = c.vy = c.steer = 0; }
	doorTo(target) {      // a proxima porta no caminho ate o lugar `target`
		for (let hop = target; hop && hop !== this.place;) { const up = this.data.places[hop].in || ""; if (up === this.place) { const d = this.doors.find(d => d.to === hop && !d.leave); if (d) return d; } hop = up; }
		return this.doors.find(d => d.leave) || null;
	}
	hour() {      // a da missao vale mais que a do capitulo dela
		const m = this.story.current() || {}, c = this.data.chapters.find(c => c.id === (m.chapter || this.chapter)) || {}, pick = (k, d) => m[k] !== undefined ? m[k] : c[k] !== undefined ? c[k] : d;
		if (this.ui) this.ui.sky(pick("hour", 15), pick("weather", "clear"));
	}

	// ---- missoes ----
	async start(saved = null) {
		this.state = "play";
		if (saved) {
			this.story.load(saved.story || {}); this.taken = saved.taken || {}; this.chapter = saved.chapter || "";
			const had = this.story.mission, m = this.story.byId[had], goal = (saved.story || {}).step || 0, here = !!this.data.places[saved.place]; this.story.mission = "";      // a missao em curso volta no objetivo em que estava; a que corre contra o tempo, do comeco
			await this.open(here ? saved.place : this.data.place, here && saved.at || null);
			if (had && goal > 0 && goal < m.steps.length && !m.seconds) { this.story.mission = had; this.story.step = goal; this.stepBegin(); }
			else if (had) this.missionBegin(had);
		}
		this.hour(); extra.started(this);
	}
	keep() { if (this.ui && !this.testing) this.ui.save({ story: this.story.save(), taken: this.taken, place: this.place, chapter: this.chapter, at: [...this.player.pos] }); }      // grava a partida
	canAct() { return this.state === "play" && !this.lines.length && !this.choosing && !this.busy; }
	missionBegin(id) {
		this.story.begin(id);
		const m = this.story.current();
		this.player.health = this.player.full; this.told("mission_started", id);
		if (this.chapter !== m.chapter) { this.chapter = m.chapter; const c = this.data.chapters.find(c => c.id === m.chapter); if (c && this.ui && !this.testing) this.ui.card(c.title, `${c.when || ""}\n${c.text || ""}`); }
		this.note(m.title); this.hour(); this.timer = m.seconds || -1; extra.missionStarted(this, id);
		this.say(m.say || [], () => this.stepBegin());
	}
	stepBegin() {
		const s = this.story.goal();
		if (!s) return;
		this.left = s.count || 1; this.began = { place: this.place, at: [...this.player.pos] };
		if (s.seconds) this.timer = s.seconds; else if (!this.story.current().seconds) this.timer = -1;
		this.held = 0; this.told("step", `${this.story.step + 1} ${s.do}`);
		this.spots = [...(s.spots || [])]; this.stepThings(); this.keep();
		if (s.do === "choose") { this.choosing = true; if (this.ui) this.ui.options(s.ask, s.options); }
		else if (["defeat", "escape", "survive"].includes(s.do)) this.say(s.say || [], () => { });
	}
	stepThings() {      // o que o objetivo poe no lugar atual
		const s = this.story.goal();
		if (!s || s.place && s.place !== this.place) return;
		if (s.do === "get") for (const p of this.spots) this.loot.push({ item: s.item, pos: p, step: true });
		else if (s.do === "defeat") { this.dropCast(s.who); for (const p of this.spots) this.foe(s.who, p); }
		else if (s.do === "escape") { this.dropCast(s.who); this.foe(s.who, s.pos); }
		else if (s.do === "survive" && s.who) { const n = s.count || 3; for (let i = 0; i < n; i++) { const a = 2 * Math.PI * i / n; this.foe(s.who, this.ground.snap(add(this.player.pos, [Math.cos(a) * 14, 0, Math.sin(a) * 14]))); } }
	}
	dropCast(id) { const n = this.cast[id]; if (n) { this.foes = this.foes.filter(f => f !== n); this.drop(n); delete this.cast[id]; } }
	foe(id, at) { const n = this.person(id, at, "hunt"); n.step_ = true; this.foes.push(n); if (this.story.goal().do === "escape") { n.speed = 3.4; n.health = 1e9; } }
	foeDown(n) {
		this.foes = this.foes.filter(f => f !== n);
		if (this.cast[n.id] === n) delete this.cast[n.id];
		const s = this.story.goal();
		if (!n.step_ || !s || s.do !== "defeat" || s.who !== n.id) return;
		this.spots.pop();
		if (--this.left <= 0) { if ((this.data.characters[n.id].count || 1) === 1 && (s.count || 1) === 1) this.story.beaten[n.id] = true; this.stepDone(); }
	}
	clearStep() { for (const n of this.foes.filter(f => f.step_)) this.drop(n); this.foes = this.foes.filter(f => !f.step_); this.loot = this.loot.filter(l => !l.step); }
	stepDone() {
		const s = this.story.goal(), m = this.story.current();
		this.clearStep();
		if (s.seconds) this.timer = -1;
		if (!this.story.advance()) { this.stepBegin(); return; }
		this.timer = -1;
		this.note(say("done", m.title) + (m.gives.length ? "\n" + say("gained", m.gives.map(i => this.data.items[i].name).join(", ")) : ""));
		this.keep();
		this.told("mission_done", m.id); extra.missionDone(this, m.id);
	}
	fail(why) {
		if (this.state !== "play" || this.busy) return;
		const had = this.story.mission;
		this.told("mission_failed", `${had}: ${why}`); this.note(say("failed", say(why)));
		if (this.player.car) this.leaveCar();
		return this.restart(had, this.story.step);
	}
	async restart(id, step = 0) {      // no comeco do objetivo em que caiu; pedido no menu, ou contra o tempo, do comeco da missao
		const p = this.player, m = this.story.byId[id] || { steps: [] }, from = this.began && step > 0 && step < m.steps.length && !m.seconds ? step : 0;
		this.clearStep(); this.lines = []; this.choosing = false; if (this.ui) this.ui.closeTalk();
		p.health = p.full; if (p.life) p.life.stand();
		for (const s of m.steps.slice(from)) { if (s.do === "get") delete this.story.items[s.item]; if (s.do === "drive" && this.cars.has(s.vehicle)) this.carHome(this.cars.get(s.vehicle)); }      // o que foi pego nesta tentativa volta para o mundo
		this.story.mission = ""; this.story.step = 0; this.timer = -1;
		if (from) { await this.open(this.began.place, this.began.at); this.story.mission = id; this.story.step = from; this.stepBegin(); return; }
		const who = m.giver && this.data.characters[m.giver];
		await this.open(who ? who.place || this.place : m.place || this.place, who ? add(who.pos, [0.8, 0, 0.8]) : null);
		if (id) this.missionBegin(id);
	}
	say(list, then) { this.lines = [...list]; this.afterLines = then; if (this.lines.length) this.line(); else then(); }
	line() { this.told("line", this.lines[0].who); const l = this.lines[0], c = this.data.characters[l.who === "player" ? this.data.player : l.who]; if (this.ui) this.ui.line(c ? c.name : "", l.text); }
	nextLine() { this.lines.shift(); if (this.lines.length) this.line(); else { if (this.ui) this.ui.closeTalk(); this.afterLines(); } }
	pick(i) {
		const s = this.story.goal();
		if (!this.choosing || i >= s.options.length) return;
		this.choosing = false; if (this.ui) this.ui.closeTalk();
		const o = s.options[i]; this.story.flags[slug(o.flag)] = true; this.told("choice", o.text); this.say(o.say || [], () => this.stepDone());
	}

	// ---- o que o E faz agora ----
	near(p, r) { return flat(p, this.player.pos) < r && Math.abs(p[1] - this.player.pos[1]) < 2.2; }
	findPrompt() {
		const M = this.rules.mission, D = this.data, s = this.story.goal(), p = this.player;
		if (p.car && p.car.horse) return p.car.ridden && Math.abs(p.car.speed) < 2 ? { do: "out", text: say("e_dismount") } : null;
		if (p.car) return Math.abs(p.car.speed) < 4 ? { do: "out", text: say("e_out") } : null;
		if (s && (s.do === "talk" || s.do === "deliver") && this.cast[s.who] && this.near(this.cast[s.who].pos, M.talk)) return { do: "talk", text: say("e_talk", D.characters[s.who].name) };
		for (const l of this.loot) if (this.near(l.pos, M.take)) return { do: "take", loot: l, text: say("e_take", D.items[l.item].name) };
		if (!this.story.mission) for (const m of this.story.open()) if (m.giver && this.cast[m.giver] && this.near(this.cast[m.giver].pos, M.talk)) return { do: "mission", id: m.id, text: say("e_mission", m.title) };
		for (const c of this.cars.values()) if (this.near(c.pos, M.car)) return { do: "car", car: c, text: say(c.horse ? "e_mount" : "e_car", c.info.name) };
		for (const d of this.doors) if (this.near(d.pos, M.door)) return { do: "door", door: d, text: say(d.leave ? "e_leave" : "e_enter", D.places[d.to].name) };
		return null;
	}
	use() {
		if (this.state !== "play" || this.choosing || this.busy) return;
		if (this.lines.length) { this.nextLine(); return; }
		const p = this.prompt, s = this.story.goal();
		this.prompt = null;
		if (!p) return;
		if (p.do === "talk") { if (s.do === "deliver") delete this.story.items[s.item]; this.say(s.say || [], () => this.stepDone()); }
		else if (p.do === "mission") this.missionBegin(p.id);
		else if (p.do === "take") this.take(p.loot);
		else if (p.do === "car") this.enterCar(p.car);
		else if (p.do === "out") this.getOut();
		else if (p.do === "door") this.open(p.door.to, p.door.leave ? this.data.places[this.place].at : null);
	}
	take(l) {
		const it = this.data.items[l.item], p = this.player;
		this.loot = this.loot.filter(x => x !== l); this.told("taken", l.item);
		if (it.kind === "heal") p.health = Math.min(p.full, p.health + (it.amount || 50)); else this.story.items[l.item] = (this.story.items[l.item] || 0) + 1;
		if (!l.step) { this.taken[l.item] = true; return; }
		this.spots = this.spots.filter(q => dist(q, l.pos) > 0.1);
		if (--this.left <= 0) this.say(this.story.goal().say || [], () => this.stepDone());
	}
	getOut() { const c = this.player.car; if (c && c.horse) c.dismount(); else this.leaveCar(); }      // do cavalo desce-se com calma
	letDown() { const p = this.player, c = p.car, at = c.spot(); this.leaveCar(); if (!this.ground.blocked(at, p.radius, p.tall)) { const y = this.ground.floor(at[0], at[2], at[1] + 1, at[1] - 1.5); if (y !== null) { at[1] = y; p.pos = at; } } p.yaw = c.yaw - Math.PI / 2; }
	enterCar(c) { if (c.horse) { this.player.look(c.yaw); c.mount(this.player); return; } const p = this.player; p.car = c; c.rider = p; p.solid = false; p.look(c.yaw); }
	leaveCar() {
		const p = this.player, c = p.car, side = c.info.high[0] + 0.6;
		if (c.horse) { c.disarm(); c.phase = ""; }
		p.car = null; c.rider = null; c.speed = 0; p.solid = true; p.vel = [0, 0, 0];
		let out = mad(c.pos, axisX(c.yaw), -side);
		for (const k of [-1, 1]) { const q = mad(c.pos, axisX(c.yaw), side * k); if (!this.ground.blocked(q, p.radius, p.tall)) { out = q; break; } }      // o lado que estiver livre
		const y = this.ground.floor(out[0], out[2], c.pos[1] + 1, c.pos[1] - 1.5); if (y !== null) out[1] = y;
		p.pos = out; p.onFloor = y !== null;
	}

	// ---- para onde ir agora ----
	target() {      // {pos, what}; null = nada a fazer
		const s = this.story.goal(), D = this.data, at = (pos, what) => ({ pos, what });
		if (!s) {
			for (const m of this.story.open()) {
				const where = m.giver ? D.characters[m.giver].place || this.place : m.place || this.place;
				if (where !== this.place) { const d = this.doorTo(where); return d ? at(d.pos, "door") : null; }
				if (m.giver && this.cast[m.giver]) return at(this.cast[m.giver].pos, "person");
				if (m.pos) return at(m.pos, "spot");
			}
			return null;
		}
		const door = p => { const d = this.doorTo(p); return at(d ? d.pos : this.ground.spawn, "door"); };
		if (s.do === "drive" && (!this.player.car || this.player.car.id !== s.vehicle)) return this.cars.has(s.vehicle) ? at(this.cars.get(s.vehicle).pos, "car") : door(this.carAt[s.vehicle].place);
		if (s.place && s.place !== this.place) return door(s.place);
		if (s.do === "get") { const l = this.loot.find(l => l.step); if (l) return at(l.pos, "loot"); }
		if (s.do === "defeat") { const f = this.foes.find(f => f.step_); if (f) return at(f.pos, "foe"); }
		if ((s.do === "talk" || s.do === "deliver") && this.cast[s.who]) return at(this.cast[s.who].pos, "person");
		if (["escape", "survive", "choose"].includes(s.do) || !s.pos) return null;
		return at(s.pos, s.do === "drive" ? "road" : "spot");
	}
	goalText() {
		const s = this.story.goal(), D = this.data;
		if (!s) return "";
		if (s.text) return s.text;
		const who = s.who ? D.characters[s.who].name : "", item = s.item ? D.items[s.item].name : "", n = s.count || 1;
		switch (s.do) {
			case "go": return who ? say("go_who", who) : say("go", s.name || say("spot"));
			case "talk": return say("talk", who);
			case "get": return n === 1 ? say("get", item) : say("get_many", item, n - this.left, n);
			case "deliver": return say("deliver", item, who);
			case "drive": { const car = D.vehicles[s.vehicle].name; return this.player.car && this.player.car.id === s.vehicle ? say("drive", car, s.name || say("spot")) : say(this.data.vehicles[s.vehicle].horse ? "mount_on" : "drive_in", car); }
			case "defeat": return say("defeat", who, n - this.left, n);
			case "escape": return say("escape", who);
			case "survive": return say("survive", Math.ceil(Math.max(this.timer, 0)));
		}
		return say("choose");
	}

	// ---- cada passo ----
	step(dt = STEP) {
		if (this.state !== "play" || this.busy) return;
		this.time += dt;
		for (const l of [...this.later]) if (this.time >= l[0]) { this.later = this.later.filter(x => x !== l); l[1](); if (this.busy) return; }
		this.player.step(dt);
		for (const n of [...this.npcs]) if (!n.gone) n.step(dt);
		for (const c of this.cars.values()) c.step(dt);
		this.shots = this.shots.filter(s => s.step(dt, this));
		if (this.busy) return;
		extra.eachFrame(this, dt);
		this.prompt = this.canAct() ? this.findPrompt() : null;
		if (!this.canAct()) return;
		if (!this.story.mission) { this.offer(); return; }
		const s = this.story.goal(), M = this.rules.mission, p = this.player;
		if (!s) return;
		if (this.timer > 0 && (this.timer -= dt) <= 0) { if (s.do === "survive") this.stepDone(); else this.fail("late"); return; }
		if (s.place && s.place !== this.place) return;
		const over = () => this.say(s.say || [], () => this.stepDone());
		if (s.do === "go") { if (this.near(s.who && this.cast[s.who] ? this.cast[s.who].pos : s.pos, p.car ? M.go_car : M.go)) over(); }
		else if (s.do === "drive") { if (p.car && p.car.id === s.vehicle && flat(p.car.pos, s.pos) < M.drive) over(); }
		else if (s.do === "escape") { let gap = 1e9; for (const f of this.foes) if (f.step_) gap = Math.min(gap, dist(f.pos, p.pos)); this.held = gap > s.distance ? this.held + dt : 0; if (this.held > M.escape) this.stepDone(); }
	}
	offer() {      // missoes que comecam sozinhas ou ao chegar num ponto
		const list = this.story.open();
		for (const m of list) if (!m.giver && (!m.pos || m.place === this.place && this.near(m.pos, this.rules.mission.start))) { this.missionBegin(m.id); return; }
		if (!list.length && !this.ended) { this.ended = true; this.told("ended", ""); if (this.ui && !this.testing) this.ui.card(say("the_end"), say("ended")); }
	}
}
