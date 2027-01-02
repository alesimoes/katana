// De longe, as copias leves do modelo (<modelo>_lod1.glb...): quantas ha esta em game.json ("lods"), as distancias em data/rules.json ("far"), contadas
// em tamanhos da coisa. Uma copia so e pedida quando a coisa chega a distancia dela; ate la, e se ela falhar, fica a malha que ja estava na tela.
import { mput, trs } from "./math.js";
import { worlds } from "./gltf.js";

const ONE = trs([0, 0, 0], [0, 0, 0, 1], [1, 1, 1]);

export class Far {
	// g: o modelo inteiro; add(copia, nivel): poe as malhas da copia entre as da coisa, cada uma com o nivel dela em t.level, e devolve se servem
	constructor(view, path, n, g, add) {
		const R = view.game.rules.far || {}, lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], w = worlds(g, ONE);
		for (const x of g.nodes) if (x.mesh >= 0) { const m = g.meshes[x.mesh], M = x.skin >= 0 ? ONE : w[x.i]; if (M) for (let k = 0; k < 8; k++) mput(M, [k & 1 ? m.hi[0] : m.lo[0], k & 2 ? m.hi[1] : m.lo[1], k & 4 ? m.hi[2] : m.lo[2]]).forEach((v, a) => { lo[a] = Math.min(lo[a], v); hi[a] = Math.max(hi[a], v); }); }
		const size = Math.max(...lo.map((a, k) => hi[k] - a)); this.view = view; this.path = path; this.add = add; this.now = 0; this.want = 0; this.back = R.back || 1;
		this.at = R.on ? (R.at || []).slice(0, n || 0).map(k => k * size) : []; this.have = [true]; this.tall = (lo[1] + hi[1]) / 2;
	}
	look(pos) {      // o nivel a mostrar agora, com a coisa em pos
		if (!this.at.length) return 0;
		const c = this.view.game.player.cam.pos, d = Math.hypot(pos[0] - c[0], pos[1] + this.tall - c[1], pos[2] - c[2]);
		while (this.want < this.at.length && d > this.at[this.want]) this.want++;
		while (this.want > 0 && d < this.at[this.want - 1] * this.back) this.want--;      // volta um pouco antes: na beira, nao fica trocando
		const n = this.want;
		if (this.have[n] === undefined) { this.have[n] = false; this.view.model(`${this.path}_lod${n}.glb`).then(g => { if (g && !this.gone) this.have[n] = this.add(g, n) !== false; }); }
		if (this.have[n]) this.now = n;
		return this.now;
	}
}
