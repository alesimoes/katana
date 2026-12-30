// O mapa: pequeno no canto, com o jogador no centro e a frente da camera para cima, ou o lugar inteiro (M), norte para cima. O mesmo de chart.gd (Godot).
import { say, spotName } from "./words.js";

export class Chart {
	constructor(canvas, whole) { this.c = canvas; this.x = canvas.getContext("2d"); this.whole = whole; this.span = 90; this.ground = null; this.picture = null; }
	paint(g) {      // um ponto por celula: caminho, chao, interior e o resto escuro
		this.ground = g;
		const p = this.picture = document.createElement("canvas"); p.width = Math.max(1, g.w); p.height = Math.max(1, g.h);
		const x = p.getContext("2d"), im = x.createImageData(p.width, p.height), d = im.data;
		for (let i = 0; i < d.length; i += 4) { d[i] = 38; d[i + 1] = 44; d[i + 2] = 52; d[i + 3] = 255; }
		for (let i = 0; i < g.n; i++) {
			const at = g.at[i] * 4, m = g.mark[i], c = m & 1 ? [186, 160, 116] : m & 8 ? [128, 98, 74] : [96, 118, 72], k = m & 9 ? 1 : Math.min(1.3, Math.max(0.62, 0.86 + (g.y[i] - g.spawn[1]) * 0.03));
			for (let e = 0; e < 3; e++) d[at + e] = c[e] * k;
		}
		x.putImageData(im, 0, 0);
	}
	draw(g) {
		const c = this.c, G = g.ground, w = c.clientWidth, h = c.clientHeight, r = window.devicePixelRatio || 1;
		if (!G || !w) return;
		if (G !== this.ground) this.paint(G);
		if (c.width !== Math.round(w * r)) { c.width = Math.round(w * r); c.height = Math.round(h * r); }
		const x = this.x; x.setTransform(r, 0, 0, r, 0, 0); x.clearRect(0, 0, w, h); x.imageSmoothingEnabled = true;
		if (this.whole) this.drawWhole(g, G, x, w, h); else this.drawRound(g, G, x, w, h);
	}
	dot(p, s, color) { const x = this.x; x.fillStyle = "#000b"; x.beginPath(); x.arc(p[0], p[1], s + 1.5, 0, 7); x.fill(); x.fillStyle = color; x.beginPath(); x.arc(p[0], p[1], s, 0, 7); x.fill(); }
	shape(points, color) { const x = this.x; x.fillStyle = color; x.beginPath(); for (const p of points) x.lineTo(p[0], p[1]); x.fill(); }
	arrow(g, p, turn) {      // o jogador; turn: quanto o mapa esta girado
		const a = turn - (g.player.car ? g.player.car.yaw : g.player.yaw), f = [Math.sin(a), -Math.cos(a)], s = [-f[1], f[0]], at = (u, v) => [p[0] + f[0] * u + s[0] * v, p[1] + f[1] * u + s[1] * v];
		for (const [t, b, e, color] of [[13, 8, 8.5, "#000c"], [10, 6, 6, "#fff"]]) this.shape([at(t, 0), at(-b, e), at(-b * 0.45, 0), at(-b, -e)], color);
	}
	north(p) { const x = this.x; x.fillStyle = "#0d0f14f2"; x.strokeStyle = "#fffc"; x.lineWidth = 1.5; x.beginPath(); x.arc(p[0], p[1], 11, 0, 7); x.fill(); x.stroke(); x.font = "600 14px system-ui, sans-serif"; x.textAlign = "center"; x.fillStyle = "#fff"; x.fillText(say("north"), p[0], p[1] + 5); }
	drawRound(g, G, x, w, h) {
		const car = g.player.car, me = car ? car.pos : g.player.pos, turn = g.player.cam.yaw, C = Math.cos(turn), S = Math.sin(turn), R = Math.min(w, h) / 2 - 12, mx = w / 2, my = h / 2;
		const k = 2 * R / (this.span * (car ? 1 + Math.min(1, Math.abs(car.speed) / 25) : 1)), spin = (a, b) => [a * C - b * S, a * S + b * C];      // a camera olha para (-sen, -cos): girado disto, fica para cima
		const put = p => { const q = spin((p[0] - me[0]) * k, (p[2] - me[2]) * k); return [q[0] + mx, q[1] + my]; }, near = p => Math.hypot(p[0] - mx, p[1] - my) < R - 5;
		x.save(); x.beginPath(); x.arc(mx, my, R, 0, 7); x.fillStyle = "#262c34"; x.fill(); x.clip(); x.translate(mx, my); x.rotate(turn); x.drawImage(this.picture, (G.x0 - me[0]) * k, (G.z0 - me[2]) * k, G.w * G.cell * k, G.h * G.cell * k); x.restore();
		for (const d of g.doors) { const p = put(d.pos); if (near(p)) { x.fillStyle = "#d9e6ff"; x.fillRect(p[0] - 3, p[1] - 3, 6, 6); } }
		for (const id in g.cast) { const p = put(g.cast[id].pos); if (!g.foes.includes(g.cast[id]) && near(p)) this.dot(p, 4, "#8cccff"); }
		for (const f of g.foes) { const p = put(f.pos); if (!f.down && near(p)) this.dot(p, 4.5, "#ff4d38"); }
		x.strokeStyle = "#fffc"; x.lineWidth = 2.5; x.beginPath(); x.arc(mx, my, R, 0, 7); x.stroke();
		const n = spin(0, -R); this.north([mx + n[0], my + n[1]]);
		const t = g.target();
		if (t) {
			const p = put(t.pos), a = p[0] - mx, b = p[1] - my, d = Math.hypot(a, b);
			if (d <= R - 9) this.dot(p, 6, "#ffd64d");
			else { const u = [a / d, b / d], at = (o, e) => [mx + u[0] * o - u[1] * e, my + u[1] * o + u[0] * e]; this.shape([at(R + 8, 0), at(R - 6, 7.5), at(R - 6, -7.5)], "#000b"); this.shape([at(R + 5.5, 0), at(R - 6, 5.5), at(R - 6, -5.5)], "#ffd64d"); this.dot(at(R - 6, 0), 6, "#ffd64d"); }      // longe: na borda, com um bico para fora
		}
		this.arrow(g, [mx, my], turn);
	}
	drawWhole(g, G, x, w, h) {
		const me = g.player.car ? g.player.car.pos : g.player.pos, W = G.w * G.cell, H = G.h * G.cell, k = Math.min(w / W, h / H), mx = G.x0 + W / 2, mz = G.z0 + H / 2, put = p => [(p[0] - mx) * k + w / 2, (p[2] - mz) * k + h / 2];
		x.fillStyle = "#1c2126"; x.fillRect(0, 0, w, h); const o = put([G.x0, 0, G.z0]); x.drawImage(this.picture, o[0], o[1], W * k, H * k);
		x.font = "17px system-ui, sans-serif"; x.textAlign = "center"; x.lineWidth = 4; x.strokeStyle = "#000c";
		for (const id in G.spots) { const t = spotName(id), q = G.spots[id]; if (!t || !q.length) continue; const p = put([q[0], 0, q[q.length - 1]]); this.dot(p, 3, "#fff"); x.strokeText(t, p[0], p[1] - 9); x.fillStyle = "#fff"; x.fillText(t, p[0], p[1] - 9); }
		for (const d of g.doors) { const p = put(d.pos); x.fillStyle = "#d9e6ff"; x.fillRect(p[0] - 3, p[1] - 3, 6, 6); }
		for (const id in g.cast) if (!g.foes.includes(g.cast[id])) this.dot(put(g.cast[id].pos), 4, "#8cccff");
		for (const f of g.foes) if (!f.down) this.dot(put(f.pos), 4.5, "#ff4d38");
		const t = g.target(); if (t) { const p = put(t.pos); this.dot([Math.min(w - 8, Math.max(8, p[0])), Math.min(h - 8, Math.max(8, p[1]))], 6, "#ffd64d"); }
		this.arrow(g, put(me), 0); this.north([w - 24, 24]);
	}
}
