// Joga a historia inteira sem tela: node tests.js. Uma partida por jeito de escolher (a primeira opcao em toda decisao, depois a segunda...).
// Falha quando um objetivo nao se cumpre ou quando uma missao nao foi jogada em partida nenhuma.
import { readFile } from "node:fs/promises";
import { Game, STEP } from "./js/game.js";
import { Bot } from "./js/bot.js";
import { dist } from "./js/math.js";

const files = {
	json: async p => JSON.parse(await readFile(new URL(p, import.meta.url), "utf8")),
	bytes: async p => { const b = await readFile(new URL(p, import.meta.url)); return b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength); },
};
const played = {};
let games = 1, story = 0, bad = "";
for (let turn = 0; turn < games && !bad; turn++) {
	const g = await Game.load(files, null, null, 7 + turn), bot = new Bot(g, turn);
	for (const m of g.data.missions) for (const s of m.steps) if (s.do === "choose") games = Math.max(games, s.options.length);
	story = g.data.missions.length; g.testing = true;
	console.log(`game ${turn + 1} of ${games}`);
	let where = "", fails = 0;
	g.told = (what, value) => {
		bot.spent = 0; bot.goal = null;
		if (what === "mission_started") where = value;
		else if (what === "step") where = `${g.story.mission}, step ${value}`;
		else if (what === "mission_done") { fails = 0; played[value] = true; console.log(`mission ${value}: done, ${g.time.toFixed(0)} s, ${bot.walked.toFixed(0)} m on foot so far`); }
		else if (what === "mission_failed") console.log(`mission failed: ${value} (try ${++fails})`);
		else if (what === "choice") console.log(`choice: ${value}`);
	};
	await g.open(g.data.place); await g.start();
	while (!g.ended && !bad) {
		bot.step(STEP); g.step(STEP);
		while (g.busy) await new Promise(r => setTimeout(r, 0));
		const s = g.story.goal() || {}, p = g.player.pos, most = 120 + (s.seconds || 0) + 40 * (s.count || 0) + (bot.goal ? dist(bot.goal, p) : 0);
		if (fails >= 6) bad = `it was failed ${fails} times by the automatic player; make it easier (fewer or weaker enemies, more seconds)`;
		else if (bot.spent > most) bad = `the automatic player did not finish it in ${bot.spent.toFixed(0)} seconds; it stopped at [${p.map(x => x.toFixed(1))}] in ${g.place}, going to ${JSON.stringify((g.target() || {}).pos)}`;
	}
	if (bad) console.log(`ERROR: ${where}: ${bad}`);
}
if (!bad) {
	const g = await files.json("data/game.json"), miss = g.missions.filter(m => !played[m.id]).map(m => m.id);
	if (miss.length) { bad = "x"; console.log(`ERROR: not reached in any of the ${games} games: ${miss.join(", ")}`); }
	console.log(`story: ${Object.keys(played).length} of ${story} missions played`);
}
process.exit(bad ? 1 : 0);
