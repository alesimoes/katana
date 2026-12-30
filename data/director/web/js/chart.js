// O mapa: pequeno no canto, ao redor do jogador, ou o lugar inteiro (M). Norte para cima. Os mesmos desenhos de chart.gd (Godot).
import { spotName } from "./words.js";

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
		const x = this.x, me = g.player.car ? g.player.car.pos : g.player.pos, W = G.w * G.cell, H = G.h * G.cell, k = this.whole ? Math.min(w / W, h / H) : w / this.span;
		const mx = this.whole ? G.x0 + W / 2 : me[0], mz = this.whole ? G.z0 + H / 2 : me[2], put = p => [(p[0] - mx) * k + w / 2, (p[2] - mz) * k + h / 2];
		const dot = (p, s, color) => { x.fillStyle = "#000b"; x.beginPath(); x.arc(p[0], p[1], s + 1.5, 0, 7); x.fill(); x.fillStyle = color; x.beginPath(); x.arc(p[0], p[1], s, 0, 7); x.fill(); };
		x.setTransform(r, 0, 0, r, 0, 0); x.clearRect(0, 0, w, h); x.fillStyle = "#1c2126"; x.fillRect(0, 0, w, h);
		const o = put([G.x0, 0, G.z0]); x.imageSmoothingEnabled = true; x.drawImage(this.picture, o[0], o[1], W * k, H * k);
		if (this.whole) {
			x.font = "17px system-ui, sans-serif"; x.textAlign = "center"; x.lineWidth = 4; x.strokeStyle = "#000c";
			for (const id in G.spots) { const t = spotName(id), q = G.spots[id]; if (!t || !q.length) continue; const p = put([q[0], 0, q[q.length - 1]]); dot(p, 3, "#fff"); x.strokeText(t, p[0], p[1] - 9); x.fillStyle = "#fff"; x.fillText(t, p[0], p[1] - 9); }
		}
		for (const d of g.doors) { const p = put(d.pos); x.fillStyle = "#d9e6ff"; x.fillRect(p[0] - 3, p[1] - 3, 6, 6); }
		for (const id in g.cast) if (!g.foes.includes(g.cast[id])) dot(put(g.cast[id].pos), 4, "#8cccff");
		for (const f of g.foes) if (!f.down) dot(put(f.pos), 4.5, "#ff4d38");
		const t = g.target();
		if (t) { const p = put(t.pos); dot([Math.min(w - 8, Math.max(8, p[0])), Math.min(h - 8, Math.max(8, p[1]))], 6, "#ffd64d"); }
		const yaw = g.player.car ? g.player.car.yaw : g.player.yaw, f = [-Math.sin(yaw), -Math.cos(yaw)], s = [-f[1], f[0]], p = put(me);
		for (const [a, b, e, color] of [[13, 8, 8.5, "#000c"], [10, 6, 6, "#fff"]]) { x.fillStyle = color; x.beginPath(); x.moveTo(p[0] + f[0] * a, p[1] + f[1] * a); x.lineTo(p[0] - f[0] * b + s[0] * e, p[1] - f[1] * b + s[1] * e); x.lineTo(p[0] - f[0] * b - s[0] * e, p[1] - f[1] * b - s[1] * e); x.fill(); }
	}
}
