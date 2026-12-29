// Joga a historia inteira sem o motor: `katana game check <pasta>` compila e roda isto. Uma partida por jeito de escolher. Volta 1 quando um objetivo
// nao se cumpre ou quando uma missao nao foi jogada em partida nenhuma. As regras testadas sao as mesmas que KatanaWorld usa dentro do motor.
#include "KBot.h"
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace kg;

static std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

struct Watch : Screen {
	Game* g = nullptr; Bot* bot = nullptr; std::set<std::string>* played = nullptr; std::string where; int fails = 0;
	void told(const char* w, const std::string& v) override {
		if (!bot) return;
		bot->spent = 0; bot->going = false; const std::string what = w;
		if (what == "mission_started") where = v; else if (what == "step") where = g->story.mission + ", step " + v; else if (what == "choice") std::printf("choice: %s\n", v.c_str());
		else if (what == "mission_done") { fails = 0; played->insert(v); std::printf("mission %s: done, %.0f s, %.0f m on foot so far\n", v.c_str(), g->time, bot->walked); }
		else if (what == "mission_failed") std::printf("mission failed: %s (try %d)\n", v.c_str(), ++fails);
	}
};

// le de volta os modelos que vao para o motor: o esqueleto, cada movimento que os dados citam, os ossos das armas e o arquivo de cada arma
static bool readGlb(const std::string& p, Json& j) { const std::string t = readFile(p); if (t.size() < 20 || t.compare(0, 4, "glTF")) return false; uint32_t n; std::memcpy(&n, t.data() + 12, 4); bool good = false; if (n <= t.size() - 20) j = Json::parse(t.substr(20, n), &good); return good; }
static int models(const Game& g, const std::string& dir) {
	int bad = 0, files = 0, clips = 0; std::set<std::string> arms; const auto miss = [&](const std::string& t) { bad++; std::printf("error: %s\n", t.c_str()); }; const auto named = [](const Json& l, const std::string& n) { for (const Json& x : l.a) if (x["name"].s == n) return true; return false; };
	for (const char* group : {"places", "characters", "vehicles", "items"}) { const Json& G = g.data[group]; for (size_t i = 0; i < G.size(); i++) {
		if (!G.a[i]["model"].yes()) continue;
		const std::string& id = G.keys[i]; Json j; if (!readGlb(dir + id + ".glb", j)) { miss("Import/" + id + ".glb is missing or damaged"); continue; } files++;
		const auto m = g.motion.find(id); if (m == g.motion.end()) continue;
		if (!j["skins"].size()) miss("Import/" + id + ".glb has no skeleton");
		for (const auto& c : m->second.clips) { clips++; if (!named(j["animations"], c.first)) miss("Import/" + id + ".glb has no animation " + c.first); }
		for (const auto& w : m->second.arms) { arms.insert(w.first); if (!w.second.ammo.empty()) arms.insert(w.second.ammo); for (const std::string& b : {w.second.bone, w.second.holsterBone}) if (!b.empty() && !named(j["nodes"], b)) miss("Import/" + id + ".glb has no bone " + b + ", which " + w.first + " needs"); }
	} }
	for (const std::string& a : arms) { Json j; if (readGlb(dir + "weapons/" + a + ".glb", j)) files++; else miss("Import/weapons/" + a + ".glb is missing or damaged"); }
	if (!bad) std::printf("models: %d files read back, %d movements in them\n", files, clips);
	return bad;
}

int main() {
	std::string here = __FILE__; here = here.substr(0, here.find_last_of("/\\") + 1) + "../Content/Katana/data/"; std::set<std::string> played; size_t games = 1, story = 0; std::string bad;
	for (size_t turn = 0; turn < games && bad.empty(); turn++) {
		Game g; if (!g.load([&](const std::string& p) { return readFile(here + p); }, (uint32_t)(7 + turn))) { std::printf("error: %s\n", g.bad.c_str()); return 1; }
		for (const Json& m : g.data["missions"].a) for (const Json& s : m["steps"].a) games = std::max(games, s["options"].size());
		story = g.data["missions"].size(); g.testing = true; Bot bot(g, turn); Watch w; w.g = &g; w.bot = &bot; w.played = &played; g.ui = &w; std::printf("game %zu of %zu\n", turn + 1, games);
		g.open(g.data["place"].s); g.start(); g.step();
		while (!g.ended && bad.empty()) {
			bot.step(STEP); g.step(); if (!g.bad.empty()) { bad = g.bad; break; }
			const Json& s = g.story.goal(); const V3& p = g.player->pos; const double most = 120 + s["seconds"].num() + 40 * s["count"].num() + (bot.going ? dist(bot.goal, p) : 0); char t[400];
			if (w.fails >= 6) bad = "it was failed 6 times by the automatic player; make it easier (fewer or weaker enemies, more seconds)";
			else if (bot.spent > most) { const V3 to = g.target().pos; std::snprintf(t, sizeof t, "the automatic player did not finish it in %.0f seconds; it stopped at [%.1f, %.1f, %.1f] in %s, going to [%.1f, %.1f, %.1f]", bot.spent, p.x, p.y, p.z, g.where.c_str(), to.x, to.y, to.z); bad = t; }
		}
		if (!bad.empty()) std::printf("error: %s: %s\n", w.where.c_str(), bad.c_str());
		w.bot = nullptr;
		if (bad.empty() && !turn && models(g, here + "../../../Import/")) bad = "x";
		if (bad.empty()) { Game h; h.load([&](const std::string& p) { return readFile(here + p); }); if (!h.resume(g.saved()) || h.story.done != g.story.done || h.story.items != g.story.items) { bad = "x"; std::printf("error: a saved game does not come back the same\n"); } }
		if (bad.empty() && turn + 1 == games) for (const Json& m : g.data["missions"].a) if (!played.count(m["id"].s)) { bad = "x"; std::printf("error: not reached in any of the %zu games: %s\n", games, m["id"].s.c_str()); }
	}
	std::printf("story: %zu of %zu missions played\n", played.size(), story);
	return bad.empty() ? 0 : 1;
}
