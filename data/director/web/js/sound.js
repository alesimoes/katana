// O som: musica calma e de luta, o ar do lugar, passos, golpes e avisos. Os arquivos vem de assets/sounds, feitos por build; o que faltar fica mudo.
import { dist, flat } from "./math.js";
const NAMES = ["music_calm", "music_fight", "ambience", "step_1", "step_2", "step_3", "hit_1", "hit_2", "swing", "clang", "draw", "take", "begin", "done", "failed", "line"], TOLD = { mission_started: "begin", mission_done: "done", mission_failed: "failed", taken: "take", line: "line" };
const gain = db => Math.pow(10, db / 20);

export class Sound {
	constructor(files) { this.files = files; this.kept = {}; this.heat = 0; this.strides = new Map(); this.was = new Map(); }
	async wake() {      // o navegador so deixa tocar depois de um clique
		if (this.a) { this.a.resume(); return; }
		if (!window.AudioContext) return;
		const a = this.a = new AudioContext(); this.out = a.createGain(); this.out.gain.value = 0.8; this.out.connect(a.destination);
		await Promise.all(NAMES.map(async n => { try { this.kept[n] = await a.decodeAudioData(await this.files.bytes(`assets/sounds/${n}.wav`)); } catch (e) { this.kept[n] = null; } }));
		this.calm = this.loop("music_calm", -13); this.war = this.loop("music_fight", -60); this.loop("ambience", -8);
	}
	loop(n, db) { const g = this.a.createGain(); g.gain.value = gain(db); g.connect(this.out); if (this.kept[n]) { const s = this.a.createBufferSource(); s.buffer = this.kept[n]; s.loop = true; s.connect(g); s.start(); } return g; }
	one(n, db = 0, at = null) {
		if (!this.a || !this.kept[n]) return;
		const s = this.a.createBufferSource(), g = this.a.createGain(); let last = g;
		s.buffer = this.kept[n]; g.gain.value = gain(db); s.connect(g);
		if (at) {
			const c = this.cam, d = dist(at, c.pos), p = this.a.createStereoPanner(), r = [Math.cos(c.yaw), -Math.sin(c.yaw)];
			g.gain.value *= Math.min(1, 5 / Math.max(d, 1)); p.pan.value = Math.max(-0.8, Math.min(0.8, ((at[0] - c.pos[0]) * r[0] + (at[2] - c.pos[2]) * r[1]) / Math.max(d, 1))); s.playbackRate.value = 0.94 + Math.random() * 0.12; g.connect(p); last = p;
		}
		last.connect(this.out); s.start();
	}
	told(what) { const n = TOLD[what]; if (n) this.one(n, n === "line" ? -20 : -8); }
	struck(who) { this.one(Math.random() < 0.5 ? "hit_1" : "hit_2", 0, who.pos); }
	did(who, what) { const n = { attack: ["swing", -7], shoot: ["swing", -7], guard: ["clang", -3], equip: ["draw", -5] }[what]; if (n) this.one(n[0], n[1], who.pos); }
	hooves(h) {      // um passo por casco: o ritmo de cada andamento
		const beats = { walk: [0, 0.25, 0.5, 0.75], trot: [0, 0.5], canter: [0, 0.22, 0.44], gallop: [0, 0.16, 0.36, 0.52], back: [0, 0.5] }[h.clip]; if (!beats) return; const u = h.t / (h.times[h.clip] || 1), was = this.beat ?? u; this.beat = u;
		for (const b of beats) if (was <= u ? was < b && b <= u : b > was || b <= u) this.one("step_" + (1 + Math.floor(Math.random() * 3)), h.clip === "walk" ? -10 : -5, h.pos);
	}
	frame(g, dt) {
		this.cam = g.player.cam;
		if (!this.calm) return;
		const near = g.foes.some(f => !f.down && dist(f.pos, g.player.pos) < 16) ? 1 : 0; this.heat += Math.max(-dt * 0.5, Math.min(dt * 0.5, near - this.heat));
		this.calm.gain.value = gain(-13 - 32 * this.heat); this.war.gain.value = gain(-50 + 41 * Math.sqrt(this.heat));
		if (g.state !== "play") return;
		for (const n of [g.player, ...g.npcs]) {
			const was = this.was.get(n) || n.pos; this.was.set(n, [...n.pos]);
			if (n.car && n.car.horse && n.car.phase !== "walk") { this.hooves(n.car); continue; }
			if (!n.onFloor || n.car || dist(n.pos, g.player.pos) > 18) continue;
			const gone = flat(n.pos, was), run = gone / Math.max(dt, 0.001) > 3; let far = (this.strides.get(n) || 0) + (gone < 1 ? gone : 0);
			if (far > (run ? 1.25 : 0.72)) { far = 0; this.one("step_" + (1 + Math.floor(Math.random() * 3)), run ? -9 : -14, n.pos); }
			this.strides.set(n, far);
		}
		for (const m of [this.was, this.strides]) for (const n of m.keys()) if (n.gone) m.delete(n);
	}
}
