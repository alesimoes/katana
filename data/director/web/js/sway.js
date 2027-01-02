// Pano e cabelo que balancam: as correntes de ossos cape_c_e, skirt_c_e e hair_c_e (coluna, elo) viram pontos com peso, ar, vento e inercia, que nao
// entram no corpo. As mesmas contas estao em scripts/sway.gd (Godot) e Rules/KSway.h (Unreal); tools/movetest/sway.mjs, .gd e .cpp as comparam.
// Os numeros vem de data/rules.json ("sway"). Longe da camera nada disto corre: fica o balanco gravado na animacao.
import { add, clamp, cross, dot, len, mad, mix, mul, norm, qarc, qinv, qmul, qnorm, qrot, sub } from "./math.js";

export const SWAY = { gravity: 9.8, rate: 120, steps: 4, turns: 3, air: 1.8, fold: 0.7, far: 30, people: 4, jump: 1.5, wind: { clear: 0.8, cloudy: 1.5, fog: 0.3, rain: 3.5 }, cape: { shape: 25, top: 3, wide: 1.08, calm: 30 }, skirt: { shape: 34, top: 3, wide: 1.3, calm: 20 }, hair: { shape: 70, top: 1.3, wide: 1.25, calm: 30 }, braid: { shape: 600, tail: 250, calm: 5, top: 2, turns: 6, slide: 4.5 } };
const KINDS = ["cape", "skirt", "hair"];
// capsulas do corpo: de osso a osso, com o raio que se quer. Cada ponto do pano para nele, ou onde ja estava na pose de descanso, se era mais perto
const BODY = {
	cape: [["pelvis", "chest", 0.15], ["chest", "neck_1", 0.13], ["thigh_L", "shin_L", 0.11], ["thigh_R", "shin_R", 0.11], ["shin_L", "foot_L", 0.08], ["shin_R", "foot_R", 0.08], ["upper_arm_L", "forearm_L", 0.06], ["upper_arm_R", "forearm_R", 0.06]],
	skirt: [["thigh_L", "shin_L", 0.125], ["thigh_R", "shin_R", 0.125], ["shin_L", "foot_L", 0.085], ["shin_R", "foot_R", 0.085], ["foot_L", "toes_L", 0.07], ["foot_R", "toes_R", 0.07]],
	hair: [["neck_1", "head", 0.08], ["head", "head", 0.12], ["spine_2", "chest", 0.17], ["chest", "neck_1", 0.14], ["upper_arm_L", "forearm_L", 0.055], ["upper_arm_R", "forearm_R", 0.055]],
};

export function segment(p, a, b) {      // do ponto do segmento a-b mais perto ate p
	const d = sub(b, a), t = clamp(dot(sub(p, a), d) / Math.max(dot(d, d), 1e-9), 0, 1);
	return sub(p, mad(a, d, t));
}

export class Sway {
	// names, up: nome e pai de cada osso; P, Q: lugar e giro de cada um na pose de descanso, no espaco do modelo; coat: life.sway, a superficie da roupa
	constructor(names, up, P, Q, rules = {}, coat = null) {
		this.R = { ...SWAY, ...rules }; this.nets = []; this.last = null; this.restq = [...Q];
		const at = n => names.indexOf(n);
		for (const kind of KINDS) {
			const cols = [];
			for (let c = 0; ; c++) { const l = []; for (let e = 0, i; (i = at(`${kind}_${c}_${e}`)) >= 0; e++) l.push(i); if (!l.length) break; cols.push(l); }
			if (cols.length < 2 || cols.some(l => l.length !== cols[0].length)) continue;
			const nc = cols.length, nl = cols[0].length, u = up[cols[0][0]], ring = kind === "skirt", W = nl + 1;
			if (u < 0) continue;
			const rest = [];
			for (const l of cols) {
				for (const i of l) rest.push(P[i]);
				const z = l[nl - 1];
				rest.push(mad(P[z], qrot(Q[z], [0, 1, 0]), nl > 1 ? len(sub(P[z], P[l[nl - 2]])) : 0.2));
			}
			const iq = qinv(Q[u]), n = { kind, ring, nc, nl, W, u, cols, rest, own: this.R[kind], home: rest.map(p => qrot(iq, sub(p, P[u]))), long: [], wide: [], turn: cols.map(l => l.map(i => qmul(iq, Q[i]))), p: [], v: rest.map(() => [0, 0, 0]), g0: [], caps: [], a0: [], b0: [], out: [] };
			for (let i = 0; i < rest.length; i++) { n.long.push(i % W < nl ? len(sub(rest[i + 1], rest[i])) : 0); n.wide.push(len(sub(rest[(i + W) % rest.length], rest[i]))); }
			if (ring) { const m = [0, 0, 0]; for (let c = 0; c < nc; c++) for (let k = 0; k < 3; k++) m[k] += rest[c * W][k] / nc; n.mid = qrot(iq, sub(m, P[u])); n.away = cols.map((l, c) => { const d = sub(rest[c * W + nl], m); return qrot(iq, norm([d[0], 0, d[2]])); }); }
			for (const [a, b, r] of BODY[kind]) {
				const i = at(a), j = at(b);
				if (i < 0 || j < 0) continue;
				const fit = p => Math.min(r, 0.97 * len(segment(p, P[i], P[j]))), all = rest.map(fit);      // de cada ponto, do meio do elo acima dele e do meio ate a coluna do lado
				n.caps.push({ i, j, r: Math.min(...all.filter((_, q) => q % W)), all, above: rest.map((p, q) => q % W ? fit(mix(p, rest[q - 1], 0.5)) : 0), side: rest.map((p, q) => fit(mix(p, rest[(q + W) % rest.length], 0.5))) });
			}
			if (kind === "hair" && coat) this.dress(n, coat, at, P, Q);
			this.nets.push(n);
		}
	}
	// a tranca bate na roupa de verdade: amostras da superficie, que andam com a pele (motion/swing.c, swg_facts). Cada uma fica no espaco dos ossos dela
	dress(n, k, at, P, Q) {
		const { rest, W, nc, nl } = n, N = rest.length, bone = k.bones.map(at), chest = at(k.chest), nk = at("neck_1"), hd = at("head"); if (k.rad.length !== N || bone.includes(-1) || chest < 0) return;
		const own = (b, p) => qrot(qinv(Q[b]), sub(p, P[b])), s = [];
		for (let i = 0; i < k.at.length; i += 12) { const p = mul(k.at.slice(i, i + 3), 1e-4), d = mul(k.at.slice(i + 3, i + 6), 1e-3), sum = k.at[i + 7] + k.at[i + 9] + k.at[i + 11], j = []; for (let e = 6; e < 12; e += 2) if (k.at[i + e + 1] > 0) { const b = bone[k.at[i + e]]; j.push({ b, w: k.at[i + e + 1] / sum, p: own(b, p), n: qrot(qinv(Q[b]), d) }); } s.push(j); }
		const c = n.coat = { s, chest, rad: k.rad, mix: [], up: [], head: [], body: [], list: [], p: [], n: [], p0: [], n0: [], neck: [], load: null, last: null };
		for (let i = 0; i < N; i++) { const u = k.up.slice(3 * i, 3 * i + 3), e = i % W; c.up.push(qrot(qinv(Q[chest]), u)); let z = clamp((e + 0.5) / (0.67 * nl), 0, 1); z *= z * (3 - 2 * z); const d = e < nl ? sub(rest[i + 1], rest[i]) : [0, 0, 0]; c.mix.push(e < nl ? z * k.on[i + 1] : 0); c.head.push(qrot(qinv(Q[n.u]), d)); c.body.push(qrot(qinv(Q[chest]), d)); }
		if (nk >= 0 && hd >= 0) {      // pescoco e cabeca: cada no, e o meio de cada elo, para na capsula, ou onde ja estava no descanso
			const H = P[hd], h = len(sub(H, P[nk])) / 0.14, T = add(H, [0, 0.1 * h, 0.02 * h]);
			for (const [i, A, B, r, e] of [[nk, P[nk], H, 0.1 * h, [0, 0, 0]], [hd, H, T, 0.115 * h, own(hd, T)]]) { const fit = p => Math.min(r, 0.97 * len(segment(p, A, B))); c.neck.push({ i, j: hd, e, all: rest.map(fit), mid: rest.map((p, q) => q % W ? fit(mix(p, rest[q - 1], 0.5)) : 0) }); }
		}
		if (k.load) { const b = at(k.load_bone); if (b >= 0) c.load = { b, p: own(b, k.load.slice(0, 3)), q: own(b, k.load.slice(3, 6)), r: k.load[6] }; }
	}

	// P, Q: a pose de agora, no espaco do modelo, e por onde o resultado sai; at, turn: onde o modelo esta no mundo; wind: metros por segundo; floor: altura do chao
	step(dt, P, Q, at, turn, wind, floor) {
		const R = this.R, S = clamp(Math.ceil(dt * R.rate - 1e-6), 1, R.steps), h = Math.min(dt, 0.05) / S, world = p => add(at, qrot(turn, p));
		if (!(dt > 0)) return;
		const moved = this.last ? sub(at, this.last) : [0, 0, 0], skip = this.last && len(moved) > R.jump;      // trocou de lugar: o pano vai junto
		this.last = [...at];
		for (const n of this.nets) {
			if (n.coat) { this.braid(n, dt, P, Q, at, turn, wind, floor, skip ? moved : null); continue; }
			const { nc, nl, W, u, own } = n, N = nc * W, first = !n.p.length, uq = qmul(turn, Q[u]), ua = world(P[u]);
			const g1 = n.home.map(p => add(ua, qrot(uq, p))), a1 = n.caps.map(c => world(P[c.i])), b1 = n.caps.map(c => world(P[c.j]));
			if (first) n.p = n.cols.flatMap(l => { const w = l.map(i => world(P[i])), z = l[nl - 1]; return [...w, mad(w[nl - 1], qrot(qmul(turn, Q[z]), [0, 1, 0]), n.long[nl - 1])]; });      // comeca de onde a animacao o deixou
			if (first || skip) { if (!first) for (let i = 0; i < N; i++) n.p[i] = add(n.p[i], moved); n.g0 = g1; n.a0 = a1; n.b0 = b1; }
			const mid = n.ring ? add(ua, qrot(uq, n.mid)) : null, away = n.ring ? n.away.map(d => { const w = qrot(uq, d); return norm([w[0], 0, w[2]]); }) : null;
			const p = n.p, v = n.v, was = new Array(N);
			for (let s = 1; s <= S; s++) {
				const t = s / S, A = n.a0.map((q, i) => mix(q, a1[i], t)), B = n.b0.map((q, i) => mix(q, b1[i], t));
				for (let i = 0; i < N; i++) {
					const goal = mix(n.g0[i], g1[i], t);
					if (i % W === 0) { p[i] = goal; was[i] = goal; continue; }
					const body = mul(sub(g1[i], n.g0[i]), 1 / (h * S)), k = 1 / (1 + h * R.air), q = p[i]; let w = v[i];
					w = [(w[0] + h * (R.air * wind[0] + own.shape * (goal[0] - q[0]))) * k, (w[1] + h * (R.air * wind[1] - R.gravity + own.shape * (goal[1] - q[1]))) * k, (w[2] + h * (R.air * wind[2] + own.shape * (goal[2] - q[2]))) * k];
					const f = sub(w, body), l = len(f);
					if (l > own.top) w = mad(body, f, own.top / l);      // a batida da perna nao vira estilingue
					was[i] = q; p[i] = mad(q, w, h);
				}
				for (let it = 0; it < R.turns; it++) {
					for (let c = 0; c + (n.ring ? 0 : 1) < nc; c++) for (let e = 1; e <= nl; e++) {      // o pano dobra, mas nao estica
						const i = c * W + e, j = (i + W) % N, d = sub(p[j], p[i]), l = Math.max(len(d), 1e-6), hi = own.wide * n.wide[i], lo = 0.55 * n.wide[i], x = l > hi ? (l - hi) / l : l < lo ? (l - lo) / l : 0;
						if (x) { p[i] = mad(p[i], d, x * 0.5); p[j] = mad(p[j], d, -x * 0.5); }
					}
					for (let i = 0; i < N; i++) if (i % W > 1) {      // nem dobra ao meio: presa pela roda da barra, a saia ficaria de pe
						const d = sub(p[i], p[i - 2]), l = Math.max(len(d), 1e-6), lo = R.fold * (n.long[i - 2] + n.long[i - 1]); if (l < lo) p[i] = mad(p[i], d, (lo - l) / l);
					}
					if (n.ring) this.legs(n, A, B, mid, away); else this.push(n, A, B);
					for (let i = 0; i < N; i++) if (i % W) {
						const d = sub(p[i], p[i - 1]), l = Math.max(len(d), 1e-6); p[i] = mad(p[i - 1], d, n.long[i - 1] / l);
						if (p[i][1] < floor + 0.012) p[i][1] = floor + 0.012;
					}
				}
				for (let i = 0; i < N; i++) if (i % W) v[i] = mul(sub(p[i], was[i]), 1 / h);
				for (let c = 0; c + (n.ring ? 0 : 1) < nc; c++) for (let e = 1; e <= nl; e++) {      // o pano se freia por dentro: vizinhos andam juntos
					const i = c * W + e, j = (i + W) % N, d = mul(sub(v[j], v[i]), Math.min(0.5, own.calm * h)); v[i] = add(v[i], d); v[j] = sub(v[j], d);
				}
			}
			n.g0 = g1; n.a0 = a1; n.b0 = b1;
			this.write(n, P, Q, at, turn, uq);
		}
	}
	forget() { this.last = null; for (const n of this.nets) { n.p = []; n.v = n.v.map(() => [0, 0, 0]); if (n.coat) n.coat.last = null; } }
	// a tranca com a roupa: cada coluna e uma corda grossa, sem ligacao com a outra. As mesmas regras do balanco gravado (motion/swing.c), com menos passos
	braid(n, dt, P, Q, at, turn, wind, floor, moved) {
		const R = this.R, { nc, nl, W, u, coat: c, long, rest } = n, K = R.braid, N = nc * W, S = clamp(Math.ceil(dt * R.rate - 1e-6), 1, R.steps), h = Math.min(dt, 0.05) / S, world = p => add(at, qrot(turn, p)), put = (b, p) => world(add(P[b], qrot(Q[b], p)));
		const now = { u: world(P[u]), hq: qmul(turn, Q[u]), cq: qmul(turn, Q[c.chest]), A: c.neck.map(x => world(P[x.i])), B: c.neck.map(x => put(x.j, x.e)) }; now.root = n.cols.map((l, i) => add(now.u, qrot(now.hq, n.home[i * W]))); if (c.load) { now.A.push(put(c.load.b, c.load.p)); now.B.push(put(c.load.b, c.load.q)); }
		now.head = c.head.map(d => qrot(now.hq, d)); now.body = c.body.map(d => qrot(now.cq, d)); const side = c.up.map(d => qrot(now.cq, d));
		c.s.forEach((j, i) => { let p = [0, 0, 0], d = [0, 0, 0]; for (const x of j) { p = mad(p, add(P[x.b], qrot(Q[x.b], x.p)), x.w); d = mad(d, qrot(Q[x.b], x.n), x.w); } c.p[i] = world(p); c.n[i] = qrot(turn, norm(d)); });
		const first = !n.p.length; if (first) { n.p = n.cols.flatMap(l => { const w = l.map(i => world(P[i])), z = l[nl - 1]; return [...w, mad(w[nl - 1], qrot(qmul(turn, Q[z]), [0, 1, 0]), long[nl - 1])]; }); n.v = n.p.map(() => [0, 0, 0]); }
		else if (moved) n.p = n.p.map(p => add(p, moved)); if (first || moved || !c.last) { c.last = now; c.p0 = c.p; c.n0 = c.n; }
		const was0 = c.last, p = n.p, v = n.v, ride = sub(now.u, was0.u), bv = mul(ride, 1 / (h * S));
		// quanto a cabeca esta virada em relacao ao peito, desde o descanso: a raiz da tranca dobra mais
		const q0 = c.twist || (c.twist = qmul(qinv(this.restq[u]), this.restq[c.chest])), tw = qmul(qmul(qinv(Q[u]), Q[c.chest]), qinv(q0)), yaw = 2 * Math.acos(clamp(Math.abs(tw[3]), 0, 1)) * 180 / Math.PI, cone = []; for (let e = 0; e < nl; e++) { const a = Math.min(e === 0 ? 40 + 1.3 * yaw : e === 1 ? 50 + 1.2 * yaw : 70, 105) * Math.PI / 180; cone.push([Math.cos(a), Math.sin(a)]); }
		for (let i = 0; i < N; i++) if (i % W < nl) { const m = add(mix(p[i], p[i + 1], 0.5), ride), r = (0.1 + long[i] / 2) ** 2, l = []; c.p.forEach((q, k) => { const x = q[0] - m[0], y = q[1] - m[1], z = q[2] - m[2]; if (x * x + y * y + z * z < r) l.push(k); }); c.list[i] = l; }      // a roupa perto de cada elo, uma vez por quadro
		for (let s = 1; s <= S; s++) {
			const t = s / S, goal = [], was = [], hits = [], A = now.A.map((x, i) => mix(was0.A[i], x, t)), B = now.B.map((x, i) => mix(was0.B[i], x, t)), sp = c.p.map((x, i) => mix(c.p0[i], x, t));
			for (let i = 0; i < N; i++) { const e = i % W; if (!e) { goal[i] = mix(was0.root[i / W], now.root[i / W], t); was[i] = p[i] = goal[i]; continue; } const k = i - 1; goal[i] = mad(goal[k], norm(mix(mix(was0.head[k], now.head[k], t), mix(was0.body[k], now.body[k], t), c.mix[k])), long[k]);
				const pull = (K.shape - (K.shape - K.tail) * (e - 1) / nl), q = p[i], w = v[i]; was[i] = q; const x = [0, 1, 2].map(z => q[z] + (w[z] + ((bv[z] - w[z]) * K.calm + (wind[z] - w[z]) * R.air - (z === 1 ? R.gravity : 0)) * h) * h); p[i] = mix(x, goal[i], pull * h * h); }
			for (let i = 0; i < N; i++) if (i % W < nl) for (const x of [0.5, 1]) {      // o plano da roupa em cada ponto testado, uma vez por passo
				const q = mix(p[i], p[i + 1], x), f = this.face(c, sp, c.list[i], q, mix(side[i], side[i + 1], x)); if (f) hits.push({ i, x, q, u: f.u, d: f.d, r: c.rad[i] * (1 - x) + c.rad[i + 1] * x });
			}
			const hit = [];
			for (let it = 0; it < K.turns; it++) {
				for (let i = 0; i < N; i++) if (i % W < nl) { const d = sub(p[i + 1], p[i]), l = Math.max(len(d), 1e-6), x = (l - long[i]) / l; if (i % W) { p[i] = mad(p[i], d, 0.35 * x); p[i + 1] = mad(p[i + 1], d, -0.65 * x); } else p[i + 1] = mad(p[i + 1], d, -x); }
				for (let i = 0; i < N; i++) if (i % W) { if (c.load) { const z = A.length - 1, d = segment(p[i], A[z], B[z]), l = len(d); if (l < c.load.r && l > 1e-6) p[i] = mad(p[i], d, (c.load.r - l) / l); } if (p[i][1] < floor + 0.012) p[i][1] = floor + 0.012; }
				for (let i = 0; i < N; i++) if (i % W + 2 <= nl) { const e = i % W, lo = Math.min(0.93 * (long[i] + long[i + 1]), 0.97 * len(sub(rest[i + 2], rest[i]))), d = sub(p[i + 2], p[i]), l = Math.max(len(d), 1e-6), x = (lo - l) / l; if (x > 0) { if (e) p[i] = mad(p[i], d, -0.25 * x); p[i + 2] = mad(p[i + 2], d, (e ? 0.45 : 0.7) * x); } }      // e grossa: nao dobra ao meio
				for (let i = 0; i < N; i++) if (i % W < nl) { const [co, si] = cone[i % W], g = norm(sub(goal[i + 1], goal[i])), d = sub(p[i + 1], p[i]), l = len(d), x = dot(d, g); if (x >= co * l) continue; const a = mad(d, g, -x), z = len(a); p[i + 1] = mad(p[i], z < 1e-6 ? g : mad(mul(g, co), a, si / z), l); }      // nenhum elo vira mais que o cone em volta do descanso dele
				for (const o of hits) { const d = o.d + dot(o.u, sub(mix(p[o.i], p[o.i + 1], o.x), o.q)); if (d >= o.r) continue; const a = o.i % W ? 1 - o.x : 0, g = Math.min(o.r - d, 0.02) / (a * a + o.x * o.x); if (a) { p[o.i] = mad(p[o.i], o.u, g * a); hit[o.i] = mad(hit[o.i] || [0, 0, 0], o.u, a); } p[o.i + 1] = mad(p[o.i + 1], o.u, g * o.x); hit[o.i + 1] = mad(hit[o.i + 1] || [0, 0, 0], o.u, o.x); }
				c.neck.forEach((k, z) => { for (let i = 0; i < N; i++) if (i % W) { let d = segment(p[i], A[z], B[z]), l = len(d), r = k.all[i]; if (l < r && l > 1e-6) p[i] = mad(p[i], d, (r - l) / l); d = segment(mix(p[i - 1], p[i], 0.5), A[z], B[z]); l = len(d); r = k.mid[i]; if (l < r && l > 1e-6) { const x = (r - l) / l, e = i % W; p[i] = mad(p[i], d, e > 1 ? x : 2 * x); if (e > 1) p[i - 1] = mad(p[i - 1], d, x); } } });
			}
			for (let i = 0; i < N; i++) if (i % W) { let w = sub(mul(sub(p[i], was[i]), 1 / h), bv); if (hit[i] && len(hit[i]) > 1e-6) { const d = norm(hit[i]); w = mul(mad(w, d, -dot(w, d)), Math.max(0, 1 - K.slide * h)); } const l = len(w); v[i] = mad(bv, w, l > K.top ? K.top / l : 1); }      // encosta e escorrega: o empurrao da roupa nao joga a tranca para o alto
		}
		c.last = now; c.p0 = [...c.p]; c.n0 = c.n; this.write(n, P, Q, at, turn, now.hq);
	}
	// distancia de q ate a superficie feita pelas amostras perto dele (negativa: dentro) e o lado de fora ali. So conta a roupa virada para `side`, senao a face de dentro da gola joga a tranca na garganta
	face(c, sp, list, q, side) {
		const any = len(side) > 0.1; let best = 1e9, at = -1; for (const k of list) { if (any && dot(c.n[k], side) < 0.25) continue; const d = sub(q, sp[k]), l = dot(d, d); if (l < best) { best = l; at = k; } } if (at < 0 || best > 0.01) return null;
		const R = Math.max(0.04, 2 * Math.sqrt(best)), R2 = R * R; let m = [0, 0, 0], d = 0, all = 0; for (const k of list) { const v = sub(q, sp[k]), l = dot(v, v) / R2; if (l >= 1 || dot(c.n[k], c.n[at]) < 0.2) continue; const w = (1 - l) * (1 - l); d += w * dot(v, c.n[k]); m = mad(m, c.n[k], w); all += w; }
		return all > 0 && len(m) > 1e-6 ? { u: norm(m), d: d / all } : null;
	}
	// capa e cabelo: cada ponto, e o meio de cada pedaco de pano entre dois, sai pelo lado mais perto
	push(n, A, B) {
		const { p, W, nc, nl, caps } = n;
		for (let k = 0; k < caps.length; k++) {
			const a = A[k], b = B[k], { all, above, side } = caps[k];
			for (let c = 0; c < nc; c++) for (let e = 1; e <= nl; e++) {
				const i = c * W + e; let d = segment(p[i], a, b), l = len(d), r = all[i];
				if (l < r && l > 1e-6) p[i] = mad(p[i], d, (r - l) / l);
				d = segment(mix(p[i], p[i - 1], 0.5), a, b); l = len(d); r = above[i];
				if (l < r && l > 1e-6) { const x = (r - l) / l; p[i] = mad(p[i], d, e > 1 ? x : 2 * x); if (e > 1) p[i - 1] = mad(p[i - 1], d, x); }
				if (c + 1 < nc) { d = segment(mix(p[i], p[i + W], 0.5), a, b); l = len(d); r = side[i]; if (l < r && l > 1e-6) { const x = (r - l) / l; p[i] = mad(p[i], d, x); p[i + W] = mad(p[i + W], d, x); } }
			}
		}
	}
	// saia: vista do meio da bacia, cada coluna fica por fora do que ha das pernas no lado dela, na altura do ponto ou acima: passado o joelho, o pano cai reto
	legs(n, A, B, mid, away) {
		const { p, W, nc, nl, caps } = n, half = Math.PI / nc, open = 1 / Math.cos(half);
		for (let k = 0; k < caps.length; k++) for (let s = 0; s < 5; s++) {
			const q = mix(A[k], B[k], s / 4), r = caps[k].r, x = q[0] - mid[0], z = q[2] - mid[2], far = Math.hypot(x, z);
			for (let c = 0; c < nc; c++) {
				const u = away[c], f = Math.abs(Math.atan2(u[0] * z - u[2] * x, u[0] * x + u[2] * z));
				let need;
				if (far < r) need = u[0] * x + u[2] * z + r;      // a perna esta sob a bacia
				else if (f < half) need = (far + r) * (1 + (open - 1) * f / half);
				else if (f < 2 * half) need = (far + r) * (open + (0.75 - open) * (f - half) / half);
				else continue;
				for (let e = 1; e <= nl; e++) {
					const i = c * W + e, y = p[i][1];
					if (q[1] + r < y - 0.5 * n.long[i - 1]) continue;
					const on = u[0] * (p[i][0] - mid[0]) + u[2] * (p[i][2] - mid[2]);
					if (on >= need) continue;
					if (need - on < 0.35) p[i] = [p[i][0] + u[0] * (need - on), y, p[i][2] + u[2] * (need - on)];
					else if (f < 2 * half) p[i] = [p[i][0] + u[0] * 0.35, Math.max(y, q[1] + r), p[i][2] + u[2] * 0.35];      // chute: sobe para cima da perna
				}
			}
		}
	}
	// dos pontos para os ossos: cada um gira para o proximo ponto, sem torcer
	write(n, P, Q, at, turn, uq) {
		const { p, W, nl, cols, u } = n, back = qinv(turn);
		for (let c = 0; c < cols.length; c++) {
			let pos = qrot(back, sub(p[c * W], at)), D = Q[u];
			for (let e = 0; e < nl; e++) {
				const i = c * W + e, b = cols[c][e], to = qrot(back, sub(p[i + 1], at)), base = qmul(D, n.turn[c][e]), d = norm(sub(to, pos)), q = qnorm(qmul(qarc(qrot(base, [0, 1, 0]), d), base));
				D = qnorm(qmul(q, qinv(n.turn[c][e])));
				P[b] = pos; Q[b] = q; pos = mad(pos, d, n.long[i]);
			}
		}
	}
	// os pontos como ficaram, com o tamanho certo de cada elo: os testes medem nisto
	points(n, P, Q) { return n.cols.map(l => [...l.map(i => P[i]), mad(P[l[n.nl - 1]], qrot(Q[l[n.nl - 1]], [0, 1, 0]), n.long[n.nl - 1])]); }
}

// o vento de agora: rajadas que vao e voltam; force em metros por segundo
export function wind(time, force) { const g = force * (0.55 + 0.3 * Math.sin(time * 0.9) + 0.25 * Math.sin(time * 2.3 + 1.1) + 0.12 * Math.sin(time * 5.7)), a = 0.7 + 0.35 * Math.sin(time * 0.21); return [g * Math.sin(a), 0, g * Math.cos(a)]; }
