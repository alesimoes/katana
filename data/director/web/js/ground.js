// O chao de um lugar, do arquivo .ground (docs/studio/director.md): colisao com triangulos, raio, e os caminhos por onde da para andar ou dirigir.
import { clamp } from "./math.js";

const CELL = 2;      // lado da quadra que guarda os triangulos, em metros
const CAR = 2, WIDE = 4;

export class Ground {
	constructor(buffer) {
		const v = new DataView(buffer), i32 = o => v.getInt32(o, true), f32 = o => v.getFloat32(o, true);
		if (buffer.byteLength < 64 || String.fromCharCode(v.getUint8(0), v.getUint8(1), v.getUint8(2), v.getUint8(3)) !== "KGR1") throw new Error("the ground file is damaged: build the project again");
		const tiles = i32(8), floats = i32(12), n = i32(16);
		this.cell = f32(20); this.x0 = f32(24); this.z0 = f32(28); this.w = i32(32); this.h = i32(36);
		const json = i32(40);
		this.spawn = [f32(44), f32(48), f32(52)];
		this.x1 = this.x0 + this.w * this.cell; this.z1 = this.z0 + this.h * this.cell;
		let at = 64 + tiles * 4;
		this._triangles(new Float32Array(buffer.slice(at, at + floats * 4)));
		at += floats * 4;
		this.n = n;
		this.at = new Int32Array(buffer.slice(at, at + n * 4)); at += n * 4;
		this.y = new Float32Array(buffer.slice(at, at + n * 4)); at += n * 4;
		this.link = new Int32Array(buffer.slice(at, at + n * 16)); at += n * 16;
		this.spots = {}; try { if (json) this.spots = JSON.parse(new TextDecoder().decode(new Uint8Array(buffer, at, json)).replace(/\0+$/, "")) || {}; } catch (e) { this.spots = {}; }      // nome -> ponto, os que vieram no arquivo do lugar
		at += json;
		this.mark = new Uint8Array(buffer.slice(at, at + n));
		this.low = this.spawn[1];
		this.first = new Map();      // celula -> pontos dela (andares)
		for (let i = 0; i < n; i++) { if (this.y[i] < this.low) this.low = this.y[i]; const c = this.at[i], l = this.first.get(c); if (l) l.push(i); else this.first.set(c, [i]); }
		this.cost = new Float64Array(n); this.from = new Int32Array(n); this.seen = new Int32Array(n); this.shut = new Int32Array(n); this.turn = 0;
		this.cars = [];      // os veiculos deste lugar: quem anda a pe da a volta neles
	}

	_triangles(t) {
		this.t = t;
		const m = this.nt = Math.floor(t.length / 9), o = this;
		let lx = 1e9, lz = 1e9, hx = -1e9, hz = -1e9;
		for (let i = 0; i < m * 9; i += 3) { lx = Math.min(lx, t[i]); hx = Math.max(hx, t[i]); lz = Math.min(lz, t[i + 2]); hz = Math.max(hz, t[i + 2]); }
		if (!m) lx = lz = hx = hz = 0;
		if (m) { this.minX = Math.max(this.x0, lx); this.x1 = Math.min(this.x1, hx); this.minZ = Math.max(this.z0, lz); this.z1 = Math.min(this.z1, hz); } else { this.minX = this.x0; this.minZ = this.z0; }      // a borda e onde ainda ha chao
		this.gx = lx; this.gz = lz; this.gw = Math.max(1, Math.floor((hx - lx) / CELL) + 1); this.gh = Math.max(1, Math.floor((hz - lz) / CELL) + 1);
		this.nrm = new Float32Array(m);      // |y| da normal: quanto e chao
		const start = this.start = new Uint32Array(this.gw * this.gh + 1);
		const each = f => {
			for (let i = 0; i < m; i++) {
				const k = i * 9, ax = t[k], az = t[k + 2], bx = t[k + 3], bz = t[k + 5], cx = t[k + 6], cz = t[k + 8];
				const x0 = o._gx(Math.min(ax, bx, cx) - 0.01), x1 = o._gx(Math.max(ax, bx, cx) + 0.01), z0 = o._gz(Math.min(az, bz, cz) - 0.01), z1 = o._gz(Math.max(az, bz, cz) + 0.01);
				for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) f(z * o.gw + x, i);
			}
		};
		each(c => start[c + 1]++);
		for (let i = 0; i < start.length - 1; i++) start[i + 1] += start[i];
		const fill = start.slice(), list = this.list = new Uint32Array(start[start.length - 1]);
		each((c, i) => { list[fill[c]++] = i; });
		for (let i = 0; i < m; i++) {
			const k = i * 9, ux = t[k + 3] - t[k], uy = t[k + 4] - t[k + 1], uz = t[k + 5] - t[k + 2], vx = t[k + 6] - t[k], vy = t[k + 7] - t[k + 1], vz = t[k + 8] - t[k + 2];
			const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
			this.nrm[i] = Math.abs(ny) / (Math.hypot(nx, ny, nz) || 1);
		}
	}
	_gx(x) { return clamp(Math.floor((x - this.gx) / CELL), 0, this.gw - 1); }
	_gz(z) { return clamp(Math.floor((z - this.gz) / CELL), 0, this.gh - 1); }

	// o chao mais alto na vertical de (x, z) entre low e high; flat: |y| minimo da normal. null = nao ha
	floor(x, z, high, low, flat = 0.6) {
		if (x < this.gx || z < this.gz || x > this.gx + this.gw * CELL || z > this.gz + this.gh * CELL) return null;
		const c = this._gz(z) * this.gw + this._gx(x), t = this.t;
		let best = null;
		for (let e = this.start[c]; e < this.start[c + 1]; e++) {
			const i = this.list[e];
			if (this.nrm[i] < flat) continue;
			const k = i * 9, ax = t[k], az = t[k + 2], bx = t[k + 3] - ax, bz = t[k + 5] - az, cx = t[k + 6] - ax, cz = t[k + 8] - az, d = bx * cz - bz * cx;
			if (Math.abs(d) < 1e-12) continue;
			const px = x - ax, pz = z - az, u = (px * cz - pz * cx) / d, v = (bx * pz - bz * px) / d;
			if (u < -1e-4 || v < -1e-4 || u + v > 1.0002) continue;
			const y = t[k + 1] + u * (t[k + 4] - t[k + 1]) + v * (t[k + 7] - t[k + 1]);
			if (y <= high && y >= low && (best === null || y > best)) best = y;
		}
		return best;
	}

	// raio de a ate b: {t, p} do primeiro ponto solido, ou null
	ray(a, b) {
		const dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], T = this.t;
		let x = Math.floor((a[0] - this.gx) / CELL), z = Math.floor((a[2] - this.gz) / CELL);
		const ex = Math.floor((b[0] - this.gx) / CELL), ez = Math.floor((b[2] - this.gz) / CELL), sx = Math.sign(dx), sz = Math.sign(dz);
		const tx = dx ? CELL / Math.abs(dx) : Infinity, tz = dz ? CELL / Math.abs(dz) : Infinity;
		let nx = dx ? ((x + (sx > 0 ? 1 : 0)) * CELL + this.gx - a[0]) / dx : Infinity, nz = dz ? ((z + (sz > 0 ? 1 : 0)) * CELL + this.gz - a[2]) / dz : Infinity;
		let best = 1.0000001, steps = Math.abs(ex - x) + Math.abs(ez - z);
		for (; ;) {
			if (x >= 0 && z >= 0 && x < this.gw && z < this.gh) {
				const c = z * this.gw + x;
				for (let e = this.start[c]; e < this.start[c + 1]; e++) {
					const k = this.list[e] * 9, ax = T[k], ay = T[k + 1], az = T[k + 2], ux = T[k + 3] - ax, uy = T[k + 4] - ay, uz = T[k + 5] - az, vx = T[k + 6] - ax, vy = T[k + 7] - ay, vz = T[k + 8] - az;
					const px = dy * vz - dz * vy, py = dz * vx - dx * vz, pz = dx * vy - dy * vx, d = ux * px + uy * py + uz * pz;
					if (Math.abs(d) < 1e-12) continue;
					const ox = a[0] - ax, oy = a[1] - ay, oz = a[2] - az, u = (ox * px + oy * py + oz * pz) / d;
					if (u < -1e-5 || u > 1.00001) continue;
					const qx = oy * uz - oz * uy, qy = oz * ux - ox * uz, qz = ox * uy - oy * ux, v = (dx * qx + dy * qy + dz * qz) / d;
					if (v < -1e-5 || u + v > 1.00001) continue;
					const t = (vx * qx + vy * qy + vz * qz) / d;
					if (t >= 0 && t < best) best = t;
				}
			}
			const next = Math.min(nx, nz);
			if (steps-- <= 0 || best <= next) break;
			if (nx < nz) { x += sx; nx += tx; } else { z += sz; nz += tz; }
		}
		return best <= 1 ? { t: best, p: [a[0] + dx * best, a[1] + dy * best, a[2] + dz * best] } : null;
	}

	// empurra um corpo (esferas de raio r, de altura from a to acima de p) para fora das paredes, so na horizontal; devolve se tocou
	push(p, r, from, to) {
		const T = this.t, many = Math.max(1, Math.ceil((to - from) / 0.4));
		let hit = false;
		for (let turn = 0; turn < 3; turn++) {
			let moved = false;
			const x0 = this._gx(p[0] - r), x1 = this._gx(p[0] + r), z0 = this._gz(p[2] - r), z1 = this._gz(p[2] + r);
			for (let gz = z0; gz <= z1; gz++) for (let gx = x0; gx <= x1; gx++) {
				const c = gz * this.gw + gx;
				for (let e = this.start[c]; e < this.start[c + 1]; e++) {
					const i = this.list[e];
					if (this.nrm[i] > 0.62) continue;      // chao e teto: quem cuida e floor()
					const k = i * 9, top = Math.max(T[k + 1], T[k + 4], T[k + 7]), low = Math.min(T[k + 1], T[k + 4], T[k + 7]);
					if (top < p[1] + from - r || low > p[1] + to + r) continue;
					for (let s = 0; s <= many; s++) {
						const cy = p[1] + from + (to - from) * s / many, q = near(T, k, p[0], cy, p[2]), dx = p[0] - q[0], dy = cy - q[1], dz = p[2] - q[2], d2 = dx * dx + dy * dy + dz * dz;
						if (d2 >= r * r) continue;
						const h = Math.hypot(dx, dz);
						if (h < 1e-6) continue;
						const want = Math.sqrt(Math.max(0, r * r - dy * dy)) - h;
						if (want <= 1e-5) continue;
						p[0] += dx / h * want; p[2] += dz / h * want; moved = hit = true;
					}
				}
			}
			if (!moved) break;
		}
		const x = clamp(p[0], this.minX + r, this.x1 - r), z = clamp(p[2], this.minZ + r, this.z1 - r);      // ninguem cai da borda do lugar
		if (x !== p[0] || z !== p[2]) { p[0] = x; p[2] = z; hit = true; }
		return hit;
	}
	blocked(p, r, tall) { const q = [...p]; return this.push(q, r, 0.5, tall - r) && Math.hypot(q[0] - p[0], q[2] - p[2]) > 0.02; }

	// ---- caminhos ----
	point(i) { const c = this.at[i]; return [this.x0 + (c % this.w + 0.5) * this.cell, this.y[i], this.z0 + (Math.floor(c / this.w) + 0.5) * this.cell]; }
	closest(p, car = false) {
		const cx = Math.floor((p[0] - this.x0) / this.cell), cz = Math.floor((p[2] - this.z0) / this.cell);
		let best = -1, cost = Infinity;
		for (let r = 0; r <= Math.max(this.w, this.h); r++) {
			for (let z = cz - r; z <= cz + r; z++) {
				if (z < 0 || z >= this.h) continue;
				const edge = z === cz - r || z === cz + r;
				for (let x = cx - r; x <= cx + r; x += edge ? 1 : 2 * r || 1) {
					if (x < 0 || x >= this.w) continue;
					const l = this.first.get(z * this.w + x);
					if (l) for (const i of l) {
						if (car && !(this.mark[i] & CAR)) continue;
						const q = this.point(i), d = Math.hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]);
						if (d < cost) { cost = d; best = i; }
					}
				}
			}
			if (best >= 0 && cost <= r * this.cell) break;
		}
		return best;
	}
	snap(p) { const i = this.closest(p); return i < 0 ? [...p] : this.point(i); }

	way(a, b, car = false) {      // pontos de a ate b; se nao da para chegar, ate o ponto alcancado mais perto de b
		const from = this.closest(a, car), to = this.closest(b, car);
		if (from < 0 || to < 0) return [];
		const turn = ++this.turn, goal = this.point(to), heap = [], { cost, seen, link, mark } = this;
		if (!car) this._underCars(turn);
		const guess = i => { const c = this.at[i]; return Math.hypot(this.x0 + (c % this.w + 0.5) * this.cell - goal[0], this.z0 + (Math.floor(c / this.w) + 0.5) * this.cell - goal[2]); };
		let best = from, near_ = guess(from);
		const open = (i, c, f) => { if ((seen[i] === turn && cost[i] <= c) || (this.shut[i] === turn && i !== to) || (car && !(mark[i] & CAR))) return; seen[i] = turn; cost[i] = c; this.from[i] = f; put(heap, [c + guess(i), i, c]); };
		open(from, 0, -1);
		if (!heap.length) { seen[from] = turn; cost[from] = 0; this.from[from] = -1; put(heap, [0, from, 0]); }
		while (heap.length) {
			const [, i, c] = take(heap);
			if (c > cost[i]) continue;
			if (i === to) { best = i; break; }
			const g = guess(i);
			if (g < near_) { near_ = g; best = i; }
			const k = this.cell * (car ? mark[i] & WIDE ? 1 : 5 : mark[i] & CAR ? 1 : 1.6);      // longe das paredes quando da
			for (let e = 0; e < 4; e++) {
				const j = link[4 * i + e];
				if (j < 0) continue;
				open(j, c + k, i);
				const f = (e + 1) & 3, l = link[4 * i + f];      // diagonal: so se os dois lados fecham no mesmo ponto
				if (l < 0) continue;
				for (let q = 0; q < 4; q++) { const d = link[4 * j + q]; if (d >= 0 && d !== i && (d === link[4 * l] || d === link[4 * l + 1] || d === link[4 * l + 2] || d === link[4 * l + 3])) open(d, c + k * 1.414, i); }
			}
		}
		const out = [];
		for (let i = best; i >= 0; i = this.from[i]) out.push(this.point(i));
		return out.reverse();
	}
	_underCars(turn) {
		for (const c of this.cars) {
			const x = Math.max(Math.abs(c.info.low[0]), Math.abs(c.info.high[0])) + 0.45, far = 4.5, s = Math.ceil(far / this.cell);
			const cx = Math.floor((c.pos[0] - this.x0) / this.cell), cz = Math.floor((c.pos[2] - this.z0) / this.cell);
			for (let b = cz - s; b <= cz + s; b++) for (let a = cx - s; a <= cx + s; a++) {
				if (a < 0 || b < 0 || a >= this.w || b >= this.h) continue;
				for (const i of this.first.get(b * this.w + a) || []) { const q = c.local(this.point(i)); if (Math.abs(q[0]) < x && q[2] > c.info.low[2] - 0.45 && q[2] < c.info.high[2] + 0.45 && Math.abs(q[1]) < 2.5) this.shut[i] = turn; }
			}
		}
	}
}

function put(h, v) { let i = h.push(v) - 1; while (i) { const p = (i - 1) >> 1; if (h[p][0] <= v[0]) break; h[i] = h[p]; i = p; } h[i] = v; }
function take(h) {
	const top = h[0], v = h.pop();
	if (h.length) { let i = 0; for (; ;) { let c = 2 * i + 1; if (c >= h.length) break; if (c + 1 < h.length && h[c + 1][0] < h[c][0]) c++; if (h[c][0] >= v[0]) break; h[i] = h[c]; i = c; } h[i] = v; }
	return top;
}
// o ponto do triangulo k mais perto de (x, y, z)
function near(T, k, x, y, z) {
	const ax = T[k], ay = T[k + 1], az = T[k + 2], ux = T[k + 3] - ax, uy = T[k + 4] - ay, uz = T[k + 5] - az, vx = T[k + 6] - ax, vy = T[k + 7] - ay, vz = T[k + 8] - az;
	const px = x - ax, py = y - ay, pz = z - az, d1 = ux * px + uy * py + uz * pz, d2 = vx * px + vy * py + vz * pz;
	if (d1 <= 0 && d2 <= 0) return [ax, ay, az];
	const uu = ux * ux + uy * uy + uz * uz, uv = ux * vx + uy * vy + uz * vz, vv = vx * vx + vy * vy + vz * vz, d3 = d1 - uu, d4 = d2 - uv;
	if (d3 >= 0 && d4 <= d3) return [ax + ux, ay + uy, az + uz];
	const vc = d1 * d4 - d3 * d2;
	if (vc <= 0 && d1 >= 0 && d3 <= 0) { const t = d1 / (d1 - d3 || 1); return [ax + ux * t, ay + uy * t, az + uz * t]; }
	const d5 = d1 - uv, d6 = d2 - vv;
	if (d6 >= 0 && d5 <= d6) return [ax + vx, ay + vy, az + vz];
	const vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0) { const t = d2 / (d2 - d6 || 1); return [ax + vx * t, ay + vy * t, az + vz * t]; }
	const va = d3 * d6 - d5 * d4;
	if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const t = (d4 - d3) / (d4 - d3 + d5 - d6 || 1); return [ax + ux + (vx - ux) * t, ay + uy + (vy - uy) * t, az + uz + (vz - uz) * t]; }
	const s = 1 / (va + vb + vc || 1), v = vb * s, w = vc * s;
	return [ax + ux * v + vx * w, ay + uy * v + vy * w, az + uz * v + vz * w];
}
