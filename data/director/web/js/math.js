// Contas de vetor, quaternio e matriz. Vetor [x, y, z], quaternio [x, y, z, w], matriz por colunas (16). Y para cima, frente do corpo em -Z.
export const UP = [0, 1, 0];
export const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const mul = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
export const mad = (a, b, k) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
export const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const len = a => Math.hypot(a[0], a[1], a[2]);
export const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
export const flat = (a, b) => Math.hypot(a[0] - b[0], a[2] - b[2]);
export const norm = a => { const l = len(a); return l > 1e-9 ? [a[0] / l, a[1] / l, a[2] / l] : [0, 0, 0]; };
export const lerp = (a, b, t) => a + (b - a) * t;
export const mix = (a, b, t) => [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];
export const clamp = (x, a, b) => Math.min(b, Math.max(a, x));
export const toward = (a, b, d) => Math.abs(b - a) <= d ? b : a + Math.sign(b - a) * d;
export const angle = (a, b) => { let d = (b - a) % (2 * Math.PI); if (d > Math.PI) d -= 2 * Math.PI; if (d < -Math.PI) d += 2 * Math.PI; return d; };
export const lerpAngle = (a, b, t) => a + angle(a, b) * t;
export const axisX = yaw => [Math.cos(yaw), 0, -Math.sin(yaw)];
export const axisZ = yaw => [Math.sin(yaw), 0, Math.cos(yaw)];
export const spin = (v, yaw) => { const c = Math.cos(yaw), s = Math.sin(yaw); return [v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c]; };
export const yawOf = d => Math.atan2(-d[0], -d[2]);      // o giro que poe a frente (-Z) para d

export const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
export const qinv = q => [-q[0], -q[1], -q[2], q[3]];
export const qaxis = (a, t) => { const s = Math.sin(t / 2); return [a[0] * s, a[1] * s, a[2] * s, Math.cos(t / 2)]; };
export const qnorm = q => { const l = Math.hypot(q[0], q[1], q[2], q[3]) || 1; return [q[0] / l, q[1] / l, q[2] / l, q[3] / l]; };
export const qrot = (q, v) => { const x = q[0], y = q[1], z = q[2], w = q[3], a = 2 * (y * v[2] - z * v[1]), b = 2 * (z * v[0] - x * v[2]), c = 2 * (x * v[1] - y * v[0]); return [v[0] + w * a + y * c - z * b, v[1] + w * b + z * a - x * c, v[2] + w * c + x * b - y * a]; };
export const qarc = (a, b) => { const c = cross(a, b), d = dot(a, b); return d < -0.9999 ? qaxis(norm(Math.abs(a[0]) < 0.9 ? cross(a, [1, 0, 0]) : cross(a, UP)), Math.PI) : qnorm([c[0], c[1], c[2], 1 + d]); };
export function qslerp(a, b, t) {
	let d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], s = 1;
	if (d < 0) { d = -d; s = -1; }
	let p = 1 - t, q = t * s;
	if (d < 0.9995) { const o = Math.acos(d), k = Math.sin(o); p = Math.sin(p * o) / k; q = Math.sin(t * o) / k * s; }
	return qnorm([a[0] * p + b[0] * q, a[1] * p + b[1] * q, a[2] * p + b[2] * q, a[3] * p + b[3] * q]);
}
export function trs(t, q, s, o = new Float32Array(16)) {
	const x = q[0], y = q[1], z = q[2], w = q[3];
	o[0] = (1 - 2 * (y * y + z * z)) * s[0]; o[1] = 2 * (x * y + z * w) * s[0]; o[2] = 2 * (x * z - y * w) * s[0]; o[3] = 0;
	o[4] = 2 * (x * y - z * w) * s[1]; o[5] = (1 - 2 * (x * x + z * z)) * s[1]; o[6] = 2 * (y * z + x * w) * s[1]; o[7] = 0;
	o[8] = 2 * (x * z + y * w) * s[2]; o[9] = 2 * (y * z - x * w) * s[2]; o[10] = (1 - 2 * (x * x + y * y)) * s[2]; o[11] = 0;
	o[12] = t[0]; o[13] = t[1]; o[14] = t[2]; o[15] = 1;
	return o;
}
export function mmul(a, b, o = new Float32Array(16)) {
	for (let c = 0; c < 16; c += 4) { const x = b[c], y = b[c + 1], z = b[c + 2], w = b[c + 3]; for (let r = 0; r < 4; r++) o[c + r] = a[r] * x + a[4 + r] * y + a[8 + r] * z + a[12 + r] * w; }
	return o;
}
export const mput = (m, v) => [m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12], m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13], m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14]];
export function untrs(m) {      // matriz sem inclinacao -> translacao, quaternio, escala
	const s = [Math.hypot(m[0], m[1], m[2]), Math.hypot(m[4], m[5], m[6]), Math.hypot(m[8], m[9], m[10])];
	if (m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]) < 0) s[0] = -s[0];
	const a = m[0] / s[0], b = m[5] / s[1], c = m[10] / s[2], t = a + b + c;
	let q;
	if (t > 0) { const k = Math.sqrt(t + 1) * 2; q = [(m[6] / s[1] - m[9] / s[2]) / k, (m[8] / s[2] - m[2] / s[0]) / k, (m[1] / s[0] - m[4] / s[1]) / k, k / 4]; }
	else if (a > b && a > c) { const k = Math.sqrt(1 + a - b - c) * 2; q = [k / 4, (m[4] / s[1] + m[1] / s[0]) / k, (m[8] / s[2] + m[2] / s[0]) / k, (m[6] / s[1] - m[9] / s[2]) / k]; }
	else if (b > c) { const k = Math.sqrt(1 + b - a - c) * 2; q = [(m[4] / s[1] + m[1] / s[0]) / k, k / 4, (m[9] / s[2] + m[6] / s[1]) / k, (m[8] / s[2] - m[2] / s[0]) / k]; }
	else { const k = Math.sqrt(1 + c - a - b) * 2; q = [(m[8] / s[2] + m[2] / s[0]) / k, (m[9] / s[2] + m[6] / s[1]) / k, k / 4, (m[1] / s[0] - m[4] / s[1]) / k]; }
	return { t: [m[12], m[13], m[14]], q: qnorm(q), s };
}
export function persp(fov, aspect, near, far) { const f = 1 / Math.tan(fov / 2), o = new Float32Array(16); o[0] = f / aspect; o[5] = f; o[10] = (far + near) / (near - far); o[11] = -1; o[14] = 2 * far * near / (near - far); return o; }
export function ortho(w, h, near, far) { const o = new Float32Array(16); o[0] = 1 / w; o[5] = 1 / h; o[10] = -2 / (far - near); o[14] = -(far + near) / (far - near); o[15] = 1; return o; }
export function look(eye, at) {      // matriz de camera (do mundo para a camera)
	const z = norm(sub(eye, at)), x = norm(cross(Math.abs(z[1]) > 0.999 ? [0, 0, 1] : UP, z)), y = cross(z, x);
	return new Float32Array([x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, -dot(x, eye), -dot(y, eye), -dot(z, eye), 1]);
}

// os dois pontos mais perto entre os segmentos p-q e a-b
export function segments(p, q, a, b) {
	const d = sub(q, p), e = sub(b, a), r = sub(p, a), dd = dot(d, d), ee = dot(e, e), f = dot(e, r);
	let s = 0, t = 0;
	if (dd < 1e-10) t = ee < 1e-10 ? 0 : clamp(f / ee, 0, 1);
	else {
		const c = dot(d, r);
		if (ee < 1e-10) s = clamp(-c / dd, 0, 1);
		else { const g = dot(d, e), k = dd * ee - g * g; s = k > 1e-10 ? clamp((g * f - c * ee) / k, 0, 1) : 0; t = (g * s + f) / ee; if (t < 0) { t = 0; s = clamp(-c / dd, 0, 1); } else if (t > 1) { t = 1; s = clamp((g - c) / dd, 0, 1); } }
	}
	return [mad(p, d, s), mad(a, e, t)];
}

// sorteio com semente: a mesma partida se repete nos testes
export class Dice {
	constructor(seed = 1) { this.s = seed >>> 0 || 1; }
	next() { let t = this.s += 0x6D2B79F5; t = Math.imul(t ^ t >>> 15, t | 1); t ^= t + Math.imul(t ^ t >>> 7, t | 61); return ((t ^ t >>> 14) >>> 0) / 4294967296; }
	range(a, b) { return a + (b - a) * this.next(); }
	pick(list) { return list[Math.floor(this.next() * list.length)]; }
}
