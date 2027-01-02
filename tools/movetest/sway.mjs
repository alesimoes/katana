// O pano e o cabelo em tempo real, em numeros: node tools/movetest/sway.mjs pessoa.glb [rastro.json]
// node tools/movetest/sway.mjs pessoa.glb clips [movimentos]: cada movimento dela, com a tranca gravada, com as capsulas so do corpo e com a roupa; quanto
// ela entra na roupa e no pescoco. O pano de life.sway (a superficie) vem dos extras da raiz.
// Uma pessoa com movimentos (run, idle) fica parada, corre, para, vira de uma vez, cai e pega vento. Mede quanto os ossos de pano saem da pose
// presa ao corpo e quanto entram nas capsulas. O rastro (poses do corpo e resposta daqui) serve as versoes de Godot (sway.gd) e C++ (sway.cpp).
import { readFileSync, writeFileSync } from "node:fs";
import { add, clamp, dist, len, mad, mix, mul, qaxis, qinv, qmul, qnorm, qrot, qslerp, sub, UP } from "../../data/director/web/js/math.js";
import { Sway, segment } from "../../data/director/web/js/sway.js";

const f = readFileSync(process.argv[2]), n = f.readUInt32LE(12), j = JSON.parse(f.subarray(20, 20 + n)), bin = f.subarray(28 + n);
const floats = i => { const a = j.accessors[i], v = j.bufferViews[a.bufferView], at = (v.byteOffset || 0) + (a.byteOffset || 0), c = { SCALAR: 1, VEC3: 3, VEC4: 4 }[a.type]; return new Float32Array(bin.buffer.slice(bin.byteOffset + at, bin.byteOffset + at + a.count * c * 4)); };
const N = j.nodes.map(x => ({ name: x.name || "", t: x.translation || [0, 0, 0], q: x.rotation || [0, 0, 0, 1], up: -1, kids: x.children || [] })), order = [], walk = i => { order.push(i); N[i].kids.forEach(k => { N[k].up = i; walk(k); }); };
j.scenes[j.scene || 0].nodes.forEach(walk);
const clip = name => { const a = (j.animations || []).find(x => x.name === name); if (!a) throw new Error(`no clip ${name}: ${(j.animations || []).map(x => x.name).join(" ")}`); const t = a.channels.filter(c => c.target.path !== "scale").map(c => ({ i: c.target.node, r: c.target.path === "rotation", t: floats(a.samplers[c.sampler].input), v: floats(a.samplers[c.sampler].output) })); return { t, time: Math.max(...t.map(x => x.t[x.t.length - 1])) }; };
const globals = l => { const P = [], Q = []; for (const i of order) { const u = N[i].up; if (u < 0) { P[i] = l[i].t; Q[i] = l[i].q; } else { P[i] = add(P[u], qrot(Q[u], l[i].t)); Q[i] = qnorm(qmul(Q[u], l[i].q)); } } return { P, Q }; };
const sample = (c, t) => { const l = N.map(x => ({ t: x.t, q: x.q })); for (const k of c.t) { let a = 0; while (a + 2 < k.t.length && k.t[a + 1] <= t) a++; const b = Math.min(a + 1, k.t.length - 1), x = clamp((t - k.t[a]) / (k.t[b] - k.t[a] || 1), 0, 1), w = k.r ? 4 : 3, A = [...k.v.subarray(a * w, a * w + w)], B = [...k.v.subarray(b * w, b * w + w)]; if (k.r) l[k.i].q = qslerp(A, B, x); else l[k.i].t = mix(A, B, x); } return l; };

const names = N.map(x => x.name), up = N.map(x => x.up), rest = globals(N), coat = ((j.nodes[j.scenes[j.scene || 0].nodes[0]].extras || {}).life || {}).sway || null, sway = new Sway(names, up, rest.P, rest.Q, {}, coat), DT = 1 / 60;
// quanto a tranca esta dentro da roupa e do pescoco, alem do que ja estava na pose de descanso (a raiz nasce dentro da nuca), em metros: [o pior da roupa, o pior do pescoco, soma da roupa acima de 5 mm, pontos]
function inside(n, P, Q) {
	if (!n.base) { n.base = {}; n.look = 1; inside(n, [...rest.P], [...rest.Q]); n.look = 0; }
	const c = n.coat, sp = [], sn = [], o = [0, 0, 0, 0]; c.s.forEach((b, i) => { let p = [0, 0, 0], d = [0, 0, 0]; for (const x of b) { p = mad(p, add(P[x.b], qrot(Q[x.b], x.p)), x.w); d = mad(d, qrot(Q[x.b], x.n), x.w); } sp[i] = p; sn[i] = mul(d, 1 / len(d)); });
	const k = { ...c, n: sn }, all = sp.map((_, i) => i), side = c.up.map(d => qrot(Q[c.chest], d));
	sway.points(n, P, Q).forEach((col, q) => { for (let e = 0; e < n.nl; e++) { const i = q * n.W + e;
		for (const x of [0.25, 0.5, 0.75, 1]) { if (!e && x < 0.5) continue; const p = mix(col[e], col[e + 1], x), f = sway.face(k, sp, all, p, mix(side[i], side[i + 1], x)); if (!f) continue; let d = c.rad[i] * (1 - x) + c.rad[i + 1] * x - f.d; if (n.look) n.base[i + x] = Math.max(0, d); else d -= n.base[i + x] || 0; o[0] = Math.max(o[0], d); o[3]++; if (d > 0.005) o[2]++; }
		for (const z of c.neck) { const A = P[z.i], B = add(P[z.j], qrot(Q[z.j], z.e)); o[1] = Math.max(o[1], z.all[i + 1] - len(segment(col[e + 1], A, B)), z.mid[i + 1] - len(segment(mix(col[e], col[e + 1], 0.5), A, B))); } } });
	return o;
}
if (process.argv[3] === "clips") {
	const hair = sway.nets.find(x => x.coat); if (!hair) throw new Error("no life.sway in this file");
	const only = process.argv.slice(4), total = [0, 0, 0].map(() => ({ a: 0, b: 0, n: 0, m: 0, bad: 0 })); let time = 0, count = 0, clips = 0;
	for (const a of j.animations) { if (only.length && !only.includes(a.name)) continue; const c = clip(a.name), line = []; clips++;
		for (let way = 0; way < 3; way++) {
			const w = way ? new Sway(names, up, rest.P, rest.Q, {}, way > 1 ? coat : null) : null, worst = [0, 0]; let n = 0, m = 0, last = null, jerk = 0;
			for (let k = 0, F = Math.ceil(Math.max(c.time, 1) * 60); k <= F; k++) { const g = globals(sample(c, Math.min(k * DT, c.time))); if (w) { const t = performance.now(); w.step(DT, g.P, g.Q, [0, 0, 0], [0, 0, 0, 1], [0, 0, 0], 0); if (way > 1) { time += performance.now() - t; count++; } } const o = inside(hair, g.P, g.Q); worst[0] = Math.max(worst[0], o[0]); worst[1] = Math.max(worst[1], o[1]); n += o[3]; m += o[2];
				const tip = sway.points(hair, g.P, g.Q).map(l => l[hair.nl]); if (last) tip.forEach((p, i) => { jerk = Math.max(jerk, dist(p, last[i]) * 60); }); last = tip; }
			const t = total[way]; t.a = Math.max(t.a, worst[0]); t.b = Math.max(t.b, worst[1]); t.n += n; t.m += m; t.bad += worst[0] > 0.01 || worst[1] > 0.01; line.push(`${(1000 * worst[0]).toFixed(0).padStart(3)} ${(1000 * worst[1]).toFixed(0).padStart(3)} ${(100 * m / Math.max(n, 1)).toFixed(1).padStart(4)}% ${jerk.toFixed(1).padStart(4)}`);
		}
		console.log(`${a.name.padEnd(22)} ${line.join(" | ")}`);
	}
	["baked", "capsules", "clothes"].forEach((s, i) => { const t = total[i]; console.log(`${s.padEnd(9)} deepest in the clothes ${(1000 * t.a).toFixed(0)} mm, in the neck ${(1000 * t.b).toFixed(0)} mm; ${(100 * t.m / t.n).toFixed(2)}% of the points over 5 mm inside; over 10 mm in ${t.bad} of ${clips} movements`); });
	console.log(`columns: mm in the clothes, mm in the neck, points over 5 mm, fastest tip m/s; ${hair.coat.s.length} samples, ${(time / count).toFixed(3)} ms a frame`); process.exit(0);
}
if (!sway.nets.length) throw new Error("no cape_c_e, skirt_c_e or hair_c_e bones");
const idle = clip("idle"), run = clip("run"), SPEED = 5.2, trace = { names, up, rest: globals(N), coat, frames: [] }, used = new Set(); for (const s of sway.nets) { used.add(s.u); s.cols.flat().forEach(b => used.add(b)); s.caps.forEach(c => { used.add(c.i); used.add(c.j); }); if (s.coat) { used.add(s.coat.chest); s.coat.s.flat().forEach(x => used.add(x.b)); if (s.coat.load) used.add(s.coat.load.b); s.coat.neck.forEach(x => { used.add(x.i); used.add(x.j); }); } }
trace.used = [...used].sort((a, b) => a - b);
// o roteiro: ate quando, animacao, velocidade, giro, altura, vento
const PLAN = [["stand", 2, idle, 0], ["run", 4.5, run, SPEED], ["stop", 6.5, idle, 0], ["turn", 8, idle, 0], ["fall", 9, idle, 0], ["land", 10.5, idle, 0], ["wind", 14, idle, 0], ["rest", 18, idle, 0], ["jerk", 20, idle, 0], ["after", 22, idle, 0]];      // jerk: sobe 1,4 m de um quadro para o outro, o pior que o jogo faz sem ser troca de lugar
let pos = [0, 0, 0], yaw = 0, speed = 0, mixk = 0, vy = 0, ct = 0; const stat = {}; let worst = 0, spent = 0, frames = 0;
for (let k = 0, t = 0; t < 22; k++, t = k * DT) {
	const [name, , c, v] = PLAN.find(x => t < x[1]);
	mixk = clamp(mixk + (v ? DT : -DT) / 0.2, 0, 1); ct += DT;
	const A = sample(idle, ct % idle.time), B = sample(run, ct % run.time), l = A.map((x, i) => ({ t: mix(x.t, B[i].t, mixk), q: qslerp(x.q, B[i].q, mixk) }));
	const g = globals(l), body = { P: [...g.P], Q: [...g.Q] };
	if (name === "turn") yaw = Math.min(Math.PI, yaw + DT * 9);
	if (name === "jerk" && pos[1] === 0 && !stat.jerk) { pos = [pos[0], 1.4, pos[2]]; vy = 0; }
	if (name === "jerk") { vy -= 9.8 * DT; pos = [pos[0], Math.max(0, pos[1] + vy * DT), pos[2]]; }
	if (name === "fall") { if (!vy) pos = [pos[0], 5, pos[2]]; vy -= 9.8 * DT; pos = [pos[0], Math.max(0, pos[1] + vy * DT), pos[2]]; if (pos[1] === 0) vy = -1e-9; }
	speed += (v - speed) * (1 - Math.exp(-10 * DT)); pos = add(pos, mul(qrot(qaxis(UP, yaw), [0, 0, 1]), speed * DT));
	const wind = name === "wind" ? [0, 0, 5] : [0, 0, 0], turn = qaxis(UP, yaw), t0 = performance.now();
	sway.step(DT, g.P, g.Q, pos, turn, wind, name === "fall" || name === "jerk" ? 0 : pos[1]); spent += performance.now() - t0; frames++;
	const back = qinv(turn), o = stat[name] || (stat[name] = {});
	for (const s of sway.nets) {
		const p = sway.points(s, g.P, g.Q), x = o[s.kind] || (o[s.kind] = { far: 0, back: 0, up: 0, n: 0, in: 0, tip: [0, 0, 0] });
		p.forEach((col, c) => { const w = col[s.nl], base = add(body.P[s.u], qrot(body.Q[s.u], s.home[c * s.W + s.nl])), d = sub(w, base); x.far = Math.max(x.far, len(d)); x.back -= d[2]; x.up += d[1]; x.n++; });
		if (s.coat) { const z = inside(s, g.P, g.Q); x.in = Math.max(x.in, z[0]); x.neck = Math.max(x.neck || 0, z[1]); } else for (const q of s.caps) for (const [c, col] of p.entries()) for (let e = 1; e < col.length; e++) x.in = Math.max(x.in, (s.ring ? q.r : q.all[c * s.W + e]) - len(segment(col[e], body.P[q.i], body.P[q.j])));
		worst = Math.max(worst, x.in);
		if (p.flat(2).some(z => !Number.isFinite(z))) throw new Error("not a number");
	}
	const pick = (L, w) => trace.used.map(i => L[i]);
	trace.frames.push({ name, at: pos, turn, wind, floor: name === "fall" || name === "jerk" ? 0 : pos[1], P: pick(body.P), Q: pick(body.Q), outP: pick(g.P) });
}
for (const s in stat) for (const k in stat[s]) { const x = stat[s][k]; console.log(`${s.padEnd(6)} ${k.padEnd(6)} hem moves up to ${(100 * x.far).toFixed(1)} cm, mean ${(100 * x.back / x.n).toFixed(1)} cm back and ${(100 * x.up / x.n).toFixed(1)} cm up; deepest inside ${x.neck === undefined ? "a capsule" : "the clothes"} ${(1000 * x.in).toFixed(1)} mm${x.neck === undefined ? "" : `, the neck ${(1000 * x.neck).toFixed(1)} mm`}`); }
console.log(`${(spent / frames).toFixed(3)} ms a frame; ${sway.nets.map(s => `${s.kind} ${s.nc}x${s.nl}, ${s.caps.length} capsules (${s.caps.map(c => `${names[c.i]} ${(100 * c.r).toFixed(1)}`).join(", ")})`).join("; ")}`);
if (process.argv[3]) writeFileSync(process.argv[3], JSON.stringify(trace));
