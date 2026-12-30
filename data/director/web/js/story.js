// O estado da historia e as regras dela, sem nada de cena. A historia vem de data/game.json, que o projeto gera (design/): mude la, nao aqui.
export class Story {
	constructor(data) { this.game = data; this.byId = {}; for (const m of data.missions) this.byId[m.id] = m; this.done = {}; this.flags = {}; this.items = {}; this.beaten = {}; this.money = 0; this.mission = ""; this.step = 0; }
	isOpen(m) {
		if (this.done[m.id] || m.id === this.mission) return false;
		const got = m.after.filter(a => this.done[a]).length;
		if (m.after.length && (m.any ? got === 0 : got < m.after.length)) return false;
		return (m.if || []).every(f => this.flags[slug(f)]) && m.needs.every(i => (this.items[i] || 0) >= 1);
	}
	open() { return this.game.missions.filter(m => this.isOpen(m)); }
	current() { return this.byId[this.mission] || null; }
	goal() { const m = this.current(); return m && m.steps[this.step] || null; }
	begin(id) { this.mission = id; this.step = 0; }
	advance() {      // true: era o ultimo objetivo e a missao acabou
		const m = this.current();
		if (++this.step < m.steps.length) return false;
		this.done[this.mission] = true; this.money += m.money || 0;
		for (const i of m.gives) this.items[i] = (this.items[i] || 0) + 1;
		this.mission = ""; this.step = 0;
		return true;
	}
	save() { return { done: this.done, flags: this.flags, items: this.items, beaten: this.beaten, money: this.money, mission: this.mission, step: this.step }; }
	load(d) { for (const k of ["done", "flags", "items", "beaten"]) this[k] = d[k] || {}; this.money = d.money || 0; this.mission = this.byId[d.mission] ? d.mission : ""; this.step = 0; }
}
// as vias so usam a-z 0-9 _: a mesma forma que o projeto grava
export function slug(text) { return text.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[^a-z0-9]+/g, "_").replace(/^_|_$/g, ""); }
