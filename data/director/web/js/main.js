// A pagina: carrega o projeto, junta tela, teclado e regras, e corre em passos fixos. ?play=bot faz o jogador automatico jogar na tela.
import { clamp } from "./math.js";
import { Game, STEP } from "./game.js";
import { Bot } from "./bot.js";
import { Hud } from "./hud.js";
import { Input } from "./input.js";
import { View } from "./view.js";
import { slug } from "./story.js";
import { say } from "./words.js";

const get = async p => { const r = await fetch(p); if (!r.ok) throw new Error(`${p}: ${r.status}`); return r; };
const files = { json: async p => (await get(p)).json(), bytes: async p => (await get(p)).arrayBuffer(), text: async p => { const r = await fetch(p); return r.ok ? r.text() : ""; } };
const ask = new URLSearchParams(location.search), canvas = document.getElementById("view"), hud = new Hud();
window.__katana_ready = false;

async function begin() {
	const input = new Input(canvas), view = new View(canvas, files, hud), g = await Game.load(files, view, input, +ask.get("seed") || Date.now());
	view.game = g; g.told = what => view.sound.told(what); view.key = "katana-" + slug(g.data.title); document.title = g.data.title; document.documentElement.lang = g.data.language; window.game = g; window.view = view;
	const credits = g.data.credits ? await files.text("data/credits.txt") : "";
	if (credits.includes("OpenStreetMap")) document.getElementById("source").textContent = "\u00a9 OpenStreetMap contributors";
	let saved = null, bot = null; try { saved = JSON.parse(localStorage.getItem(view.key)); } catch (e) { saved = null; }
	const menu = () => { g.state = "pause"; hud.menu(g.data.title, "", g.story.mission ? ["resume", "save", "again"] : ["resume", "save"]); input.lock(false); };
	hud.onPick = i => { g.pick(i); input.lock(true); };
	hud.onMenu = async what => {
		hud.closeMenu(); input.lock(true); input.calm(); view.sound.wake();
		if (what === "new") await g.start(); else if (what === "continue") await g.start(saved); else { g.state = "play"; if (what === "save") { g.keep(); g.note(say("saved")); } if (what === "again") { if (g.player.car) g.leaveCar(); await g.restart(g.story.mission); } }
	};
	input.onAction = (a, n) => {
		if (hud.menuOpen) return;
		if (g.state === "map") { if (a === "map" || a === "pause" || a === "unlock") { g.state = "play"; hud.map(false); if (a !== "map") input.lock(true); } return; }
		if (a === "map") { if (g.state === "play") { g.state = "map"; hud.map(true); } }
		else if (a === "pause" || a === "unlock") { if (g.state === "play" && !g.choosing) menu(); }
		else if (a === "use") g.use(); else if (a === "jump" && g.lines.length) g.nextLine(); else if (a === "pick") g.pick(n); else if (a === "attack" && !input.locked && g.state === "play" && !g.choosing) input.lock(true);
	};
	await g.open(g.data.place);
	if (ask.get("play") === "bot") { bot = new Bot(g, +ask.get("choice") || 0); await g.start(); }
	else hud.menu(g.data.title, g.data.about || "", saved ? ["continue", "new"] : ["new"], credits);
	let last = performance.now(), rest = 0;
	const loop = now => {
		const dt = Math.min((now - last) / 1000, 0.1); last = now; input.poll(dt);
		const c = g.player.cam; c.yaw -= input.turn[0]; c.pitch = clamp(c.pitch - input.turn[1], -1.2, 0.5); input.turn = [0, 0];
		for (rest += dt; rest >= STEP; rest -= STEP) { if (bot) { bot.step(STEP); c.yaw = lerpTo(c.yaw, g.player.yaw); } g.step(STEP); }
		if (view.gl.soft) {      // um lugar inteiro leva segundos por quadro no processador: desenha e deixa a pagina responder tres vezes esse tempo
			if (now >= (loop.next || 0)) { const t = performance.now(); view.frame(dt); view.gl.wait(); loop.next = performance.now() + 3 * (performance.now() - t); }
		} else { view.frame(dt); view.gl.pace(now - (loop.was || now)); }
		loop.was = now;
		window.__katana_ready = true; requestAnimationFrame(loop);
	};
	requestAnimationFrame(loop);
}
const lerpTo = (a, b) => { let d = (b - a) % (2 * Math.PI); if (d > Math.PI) d -= 2 * Math.PI; if (d < -Math.PI) d += 2 * Math.PI; return a + d * 0.03; };
begin().catch(e => { console.error(e.message); hud.loading(e.message); window.__katana_ready = true; });
