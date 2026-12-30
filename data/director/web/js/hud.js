// Tudo o que aparece sobre a imagem: objetivo, marca, falas, escolhas, avisos, vida, cartao de capitulo e menu.
import { say } from "./words.js";
import { Chart } from "./chart.js";
const $ = id => document.getElementById(id);

export class Hud {
	constructor() { this.tipLeft = 0; this.tipAt = 0; this.onPick = () => { }; this.onMenu = () => { }; this.tags = new Map(); this.small = new Chart($("small"), false); this.large = new Chart($("large"), true); }
	map(on) { $("large").hidden = !on; }
	text(id, t) { const e = $(id); if (e.textContent !== t) e.textContent = t; }
	line(who, text) { $("talk").hidden = false; $("who").hidden = !who; this.text("who", who); this.text("line", text); $("options").replaceChildren(); }
	options(ask, list) { this.line("", ask); $("options").replaceChildren(...list.map((o, i) => { const b = document.createElement("button"); b.textContent = `${i + 1}. ${o.text}`; b.onclick = () => this.onPick(i); return b; })); $("options").firstChild.focus(); }
	closeTalk() { $("talk").hidden = true; $("options").replaceChildren(); }
	fade(id, seconds) { const e = $(id); e.hidden = false; e.style.transition = "none"; e.style.opacity = 1; void e.offsetWidth; e.style.transition = `opacity 1s ${seconds}s`; e.style.opacity = 0; clearTimeout(e.timer); e.timer = setTimeout(() => { e.hidden = true; }, (seconds + 1) * 1000); }
	note(t) { this.text("note", t); this.fade("note", 4); }
	tip(t, seconds = 16) { this.text("tip", t); this.tipLeft = seconds; }      // como usar a arma, na primeira vez
	hideTip() { this.tipLeft = 0; }
	card(title, t) { this.text("cardTitle", title); this.text("cardText", t); this.fade("card", 2.6); }
	menu(title, about, entries, credits = "") {
		this.text("title", title); this.text("about", about); this.text("keysTitle", say("commands")); $("keys").replaceChildren(...say("keys").split("\n").map(r => { const d = document.createElement("div"); d.append(...r.split("|").map((t, i) => { const e = document.createElement(i ? "span" : "b"); e.textContent = t; return e; })); return d; })); this.text("credits", credits); $("credits").hidden = !credits;
		$("entries").replaceChildren(...entries.map(e => { const b = document.createElement("button"); b.textContent = say(e); b.onclick = () => this.onMenu(e); return b; }));
		$("menu").hidden = false; $("entries").firstChild.focus();
	}
	closeMenu() { $("menu").hidden = true; }
	get menuOpen() { return !$("menu").hidden; }
	loading(t) { $("loading").hidden = t === null; if (t !== null) this.text("loading", t); }
	frame(g, place) {
		this.text("goal", g.goalText()); this.text("clock", g.timer > 0 ? `${Math.floor(g.timer / 60)}:${String(Math.floor(g.timer) % 60).padStart(2, "0")}` : ""); this.text("money", say("money", g.story.money)); this.text("hint", g.prompt ? g.prompt.text : "");
		$("life").style.width = `${100 * g.player.health / g.player.full}%`; if (g.player.life) $("breath").style.width = `${g.player.life.stamina}%`;
		const now = performance.now(), shown = this.tipLeft > 0 && g.state === "play" && $("talk").hidden && $("card").hidden && !this.menuOpen; $("tip").hidden = !shown; if (shown) this.tipLeft -= Math.min(0.2, (now - this.tipAt) / 1000); this.tipAt = now;      // o tempo dela so corre a vista
		this.small.draw(g); if (!$("large").hidden) this.large.draw(g);
		const t = g.canAct() ? g.target() : null, m = $("mark"); m.hidden = !t;
		if (t) { const p = place([t.pos[0], t.pos[1] + 2, t.pos[2]], true); m.style.transform = `translate(${p[0]}px, ${p[1]}px) translate(-50%, -100%)`; this.text("mark", `${say("metres", Math.round(p[2]))}\n\u25bc`); }
	}
	tag(n, p) {      // o nome sobre quem ainda nao tem modelo
		let e = this.tags.get(n);
		if (!p) { if (e) { e.remove(); this.tags.delete(n); } return; }
		if (!e) { e = document.createElement("div"); e.className = "tag"; e.textContent = n.info.name; $("hud").append(e); this.tags.set(n, e); }
		e.hidden = p[2] > 25 || p[3]; e.style.transform = `translate(${p[0]}px, ${p[1]}px) translate(-50%, -100%)`;
	}
}
