// O jogo: quem anda, veiculos, lugares, missoes e a passagem do tempo, em passos de 1/60 s. As mesmas regras de main.gd (Godot) e game.js (navegador).
// Nao desenha nem le teclado: KatanaWorld (no motor) e Tests/rules_test.cpp (sem motor) usam este mesmo objeto.
#pragma once
#include "KLife.h"
#include "KWords.h"

namespace kg {
constexpr double STEP = 1.0 / 60;
class Game;

struct Controls {      // o que o jogador pediu; quem le teclado, mouse e controle preenche. hit: apertou neste passo
	double right = 0, back = 0; bool run = false, attack = false, block = false, brake = false; std::set<std::string> hit;      // jump attack heavy throw dodge crouch weapon
	bool pressed(const char* a) { return hit.erase(a) > 0; }
};
struct Screen {      // o que a tela mostra; quem nao precisa nao preenche nada
	virtual ~Screen() = default;
	virtual void place(const std::string&) {}
	virtual void sky(double, const std::string&) {}
	virtual void note(const std::string&) {}
	virtual void card(const std::string&, const std::string&) {}
	virtual void line(const std::string&, const std::string&) {}
	virtual void options(const std::string&, const std::vector<std::string>&) {}
	virtual void closeTalk() {}
	virtual void save() {}
	virtual void struck(Body*, Body*, double) {}
	virtual void told(const char*, const std::string&) {}
};
struct CarInfo { std::string id, name; V3 low, high, wheel[4]; double radius = 0.34; };      // rodas: lf rf lr rr
struct Spot { V3 pos; double yaw = 0; };

class Mover : public Body {
public:
	Game& game; std::string id, look; const Json& info; std::unique_ptr<Life> own; bool isPlayer = false;
	Mover(Game& g, const std::string& name, const Json& about, const V3& at, const std::string& body = "");      // body: qual dos corpos do grupo (bandido_2); quem ele e na historia continua sendo name
	void walk(V3 dir, double speed, double dt, double hop = 0);      // dir: para onde, no chao, de tamanho 0 a 1
private:
	void others();
	bool feel(double top, double bottom, double& out) const;
};
class Npc : public Mover {      // parada (olha para quem chega), passeando, ou atras do jogador
public:
	std::string mode; double health, damage, speed = 4.2, think = 0, swing = -1; std::vector<V3> way; size_t leg = 0; V3 home; bool forStep = false;
	Npc(Game& g, const std::string& name, const Json& about, const V3& at, const std::string& how, const std::string& body = "");
	void step(double dt);
	void hurt(double amount, const V3& from) { if (down) return; health -= amount; pushed = from * 2; mode = "hunt"; fallen(); }
	void wound(double amount) override { if (!down) { health -= amount; fallen(); } }      // o corpo ja reagiu (Life::take)
private:
	V3 along();
	void hunt(double gap, double dt);
	void fallen();
};
class Car;
class Player : public Mover {
public:
	double full, health, hurtAt = -99, clock = 0, nextHit = 0, look = 0, pitch = -0.18; Car* car = nullptr; V3 eye, aimAt, push; bool fast = false, driven = false; Npc* rival = nullptr;      // eye e aimAt: a camera e o ponto para onde ela olha. push, fast, driven, rival: o jogador automatico escreve aqui
	Player(Game& g, const std::string& name, const Json& about);
	void step(double dt);
	void attack();
	void wound(double x) override;
	void view(double dt);      // a camera: atras do ombro, sem atravessar parede
private:
	void orders(const V3& dir, Controls& k);
	Npc* front(double far);
};
class Car {      // modelo de bicicleta com aderencia, quatro rodas que sentem o chao, e a carroceria que nao atravessa parede; frente em -Z
public:
	Game& game; const CarInfo& info; V3 pos; double yaw, speed = 0, vy = 0, steer = 0, pitch = 0, roll = 0, spun = 0, gas = 0, turn = 0, brakes = 0, base; Player* rider = nullptr;
	Car(Game& g, const CarInfo& i, const Spot& at) : game(g), info(i), pos(at.pos), yaw(at.yaw), base(std::max(1.0, (std::abs(i.wheel[2].z - i.wheel[0].z) + std::abs(i.wheel[3].z - i.wheel[1].z)) / 2)) {}
	V3 local(const V3& p) const { const V3 d = p - pos; return V3(dot(d, axisX(yaw)), d.y, dot(d, axisZ(yaw))); }
	V3 world(const V3& p) const { return pos + axisX(yaw) * p.x + axisZ(yaw) * p.z + V3(0, p.y, 0); }
	void step(double dt);
	void shove(Body& b) const;      // quem esta a pe nao entra na lataria
private:
	bool walls();
	void wheels(double dt);
};

class Story {      // o estado da historia e as regras dela
public:
	const Json* data = nullptr; std::set<std::string> done, flags, beaten; std::map<std::string, int> items; double money = 0; std::string mission; size_t step = 0;
	const Json& find(const std::string& id) const { for (const Json& m : (*data)["missions"].a) if (m["id"].s == id) return m; return Json::none(); }
	const Json& current() const { return mission.empty() ? Json::none() : find(mission); }
	const Json& goal() const { return current()["steps"].at(step); }
	bool has(const std::string& i) const { const auto k = items.find(i); return k != items.end() && k->second > 0; }
	bool isOpen(const Json& m) const {
		if (done.count(m["id"].s) || m["id"].s == mission) return false;
		size_t got = 0; for (const Json& a : m["after"].a) got += done.count(a.s);
		if (m["after"].size() && (m["any"].yes() ? got == 0 : got < m["after"].size())) return false;
		for (const Json& f : m["if"].a) if (!flags.count(slug(f.s))) return false;
		for (const Json& i : m["needs"].a) if (!has(i.s)) return false;
		return true;
	}
	std::vector<const Json*> open() const { std::vector<const Json*> o; for (const Json& m : (*data)["missions"].a) if (isOpen(m)) o.push_back(&m); return o; }
	bool advance() { const Json& m = current(); if (++step < m["steps"].size()) return false; done.insert(mission); money += m["money"].num(); for (const Json& i : m["gives"].a) items[i.s]++; mission.clear(); step = 0; return true; }      // true: era o ultimo objetivo
};
struct Loot { std::string item; V3 pos; bool step = false; };
struct Door { V3 pos; std::string to; bool leave = false; };
struct Prompt { std::string what, text, mission; V3 at; Car* car = nullptr; const Door* door = nullptr; bool on() const { return !what.empty(); } };
struct Target { bool on = false; V3 pos; std::string what; };

class Game : public Arena {
public:
	size_t turn = 0; Json data; std::map<std::string, Motion> motion; std::map<std::string, CarInfo> carInfo; std::map<std::string, std::unique_ptr<Ground>> grounds; Ground* ground = nullptr; Screen* ui = nullptr; Controls keys; Story story;
	std::unique_ptr<Player> player; std::vector<std::unique_ptr<Npc>> all; std::vector<Npc*> npcs, foes; std::map<std::string, Npc*> cast; std::map<std::string, std::unique_ptr<Car>> cars; std::map<std::string, std::pair<std::string, Spot>> carAt; std::vector<Loot> loot; std::vector<Door> doors; std::set<std::string> taken;
	std::string where, state = "menu", chapter, bad; std::vector<std::pair<std::string, std::string>> lines; bool choosing = false, busy = false, ended = false, testing = false, pt = true; double timer = -1, apart = 0; int left = 0; Prompt prompt; std::function<std::string(const std::string&)> file;

	// read: le um arquivo de data/ ("game.json", "motion/ana.json", "centro.ground"); vazio = nao ha. false = nao da para jogar, com o motivo em `bad`
	bool load(std::function<std::string(const std::string&)> read, uint32_t seed = 7) {
		file = std::move(read); dice = Dice(seed); bool good = false; data = Json::parse(file("game.json"), &good); if (!good || !data.has("missions")) { bad = "data/game.json is missing or damaged: build the project again"; return false; }
		if (!rules.read(file("rules.json"))) { bad = "data/rules.json is missing or damaged: build the project again"; return false; }
		pt = data["language"].s != "en"; const Json& C = data["characters"];
		for (size_t i = 0; i < C.size(); i++) if (C.a[i]["life"].yes() && !motion[C.keys[i]].read(file("motion/" + C.keys[i] + ".json"))) { bad = "data/motion/" + C.keys[i] + ".json is missing or damaged: build the project again"; return false; }
		static const char* const W[4] = {"wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"}; const Json& V = data["vehicles"];
		for (size_t i = 0; i < V.size(); i++) { const Json& v = V.a[i]; CarInfo& c = carInfo[V.keys[i]]; c.id = V.keys[i]; c.name = v["name"].s; c.low = v["low"].vec(); c.high = v["high"].vec(); c.radius = std::max(0.05, v["radius"].num(0.34)); for (int k = 0; k < 4; k++) c.wheel[k] = v["wheels"][W[k]].vec(); if (v.has("place")) carAt[V.keys[i]] = {v["place"].s, carStart(V.keys[i])}; }
		story.data = &data; for (const Json& m : data["missions"].a) for (const Json& s : m["steps"].a) if ((s["do"].s == "defeat" || s["do"].s == "escape" || s["do"].s == "survive") && s.has("who")) fought.insert(s["who"].s);
		player = std::make_unique<Player>(*this, data["player"].s, C[data["player"].s]); return true;
	}
	Spot carStart(const std::string& id) const { const Json& v = data["vehicles"][id]; return {v["pos"].vec() + V3(0, 0.05, 0), v["yaw"].num() * KPi / 180}; }
	Hit ray(const V3& a, const V3& b) const override { return ground->ray(a, b); }
	void struck(Life* a, Life* b, double d) override { if (ui) ui->struck(a->body, b->body, d); }
	void note(const std::string& t) { if (ui && !testing) ui->note(t); }
	void told(const char* w, const std::string& v) { if (ui) ui->told(w, v); }
	std::string say(const char* k, const std::vector<std::string>& with = {}) const { return kg::say(pt, k, with); }
	std::string name(const char* group, const std::string& id) const { return data[group][id]["name"].s; }

	// ---- lugares ---- a troca espera o passo acabar (busy): quem pediu pode ser alguem que some com ela
	void open(const std::string& id, const V3* at = nullptr, std::function<void()> next = nullptr) { busy = true; toPlace = id; toSpot = at != nullptr; if (at) toPos = *at; toNext = std::move(next); }
	bool settle() {      // faz a troca pedida; false = o chao do lugar nao abriu
		if (!busy) return true;
		std::unique_ptr<Ground>& g = grounds[toPlace]; if (!g) { g = std::make_unique<Ground>(); if (!g->load(file(toPlace + ".ground"))) { bad = "data/" + toPlace + ".ground is missing or damaged: build the project again"; grounds.erase(toPlace); return false; } }
		if (player->car) leaveCar();
		for (const auto& c : cars) carAt[c.first] = {where, Spot{c.second->pos, c.second->yaw}};
		shots.clear(); later.clear(); npcs.clear(); foes.clear(); cast.clear(); loot.clear(); doors.clear(); cars.clear(); player->rival = nullptr; if (player->life) { player->life->foe = nullptr; player->life->already.clear(); } all.clear(); prompt = Prompt();
		where = toPlace; ground = g.get(); if (ui) ui->place(where);
		const Json &P = data["places"], &info = P[where], &C = data["characters"], &I = data["items"];
		for (size_t i = 0; i < P.size(); i++) if (P.a[i]["in"].s == where) doors.push_back({P.a[i]["at"].vec(), P.keys[i], false});
		if (info["in"].yes()) doors.push_back({info["spawn"].vec(), info["in"].s, true});
		for (size_t i = 0; i < C.size(); i++) {
			const std::string& c = C.keys[i]; const Json& ch = C.a[i]; const std::string& role = ch["role"].s; if (c == player->id || story.beaten.count(c) || ch["place"].s != where || (role == "enemy" && fought.count(c) && !wanted(c))) continue;
			const int many = role == "civil" || role == "enemy" ? std::max(1, (int)ch["count"].num(1)) : 1;
			for (int k = 0; k < many; k++) { V3 p = ch["pos"].vec(); if (k) { const double a = dice.range(-14, 14), b = dice.range(-14, 14); p = ground->snap(p + V3(a, 0, b)); } Npc* n = person(c, p, role == "civil" ? "stroll" : role == "enemy" ? "hunt" : "stand"); if (!k) cast[c] = n; if (role == "enemy") foes.push_back(n); }
		}
		ground->cars.clear(); for (const auto& c : carAt) if (c.second.first == where) { cars[c.first] = std::make_unique<Car>(*this, carInfo[c.first], c.second.second); }
		for (size_t i = 0; i < I.size(); i++) if (I.a[i]["place"].s == where && !taken.count(I.keys[i])) loot.push_back({I.keys[i], I.a[i]["pos"].vec(), false});
		player->pos = toSpot ? toPos : ground->spawn; player->vel = player->pushed = V3(); player->onFloor = true; if (!story.mission.empty()) stepThings();
		hour(); busy = false; told("place", where); const std::function<void()> f = std::move(toNext); toNext = nullptr; if (f) f();
		return true;
	}
	Npc* person(const std::string& id, const V3& at, const std::string& mode) { const Json& L = data["characters"][id]["looks"]; const std::string body = L.size() ? L.a[++turn % L.size()].s : id; all.push_back(std::make_unique<Npc>(*this, id, data["characters"][id], at, mode, body)); npcs.push_back(all.back().get()); return npcs.back(); }
	void drop(Npc* n) {      // sai de cena; a memoria fica ate a troca de lugar, porque outros ainda podem apontar para ele
		npcs.erase(std::remove(npcs.begin(), npcs.end(), n), npcs.end()); n->gone = true; if (n->life) fighters.erase(std::remove(fighters.begin(), fighters.end(), n->life), fighters.end());
		if (player->life && player->life->foe == n) player->life->foe = nullptr;
		if (player->rival == n) player->rival = nullptr;
	}
	void carHome(Car& c) { const Spot s = carStart(c.info.id); c.pos = s.pos; c.yaw = s.yaw; c.speed = c.vy = c.steer = 0; }

	// ---- missoes ----
	void start() { state = "play"; hour(); }
	std::string saved() const {      // o andamento, em JSON: a historia, o que ja foi pego e onde parou
		const auto text = [](const std::string& t) { std::string o = "\""; for (const char c : t) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o + "\""; }; const auto list = [&](const std::set<std::string>& l) { std::string o = "["; for (const std::string& t : l) o += (o.size() > 1 ? "," : "") + text(t); return o + "]"; };
		std::string items = "{"; for (const auto& i : story.items) items += (items.size() > 1 ? "," : "") + text(i.first) + ":" + std::to_string(i.second);
		return "{\"done\":" + list(story.done) + ",\"flags\":" + list(story.flags) + ",\"beaten\":" + list(story.beaten) + ",\"taken\":" + list(taken) + ",\"items\":" + items + "},\"money\":" + std::to_string(story.money) + ",\"mission\":" + text(story.mission) + ",\"place\":" + text(where) + ",\"chapter\":" + text(chapter) + "}";
	}
	bool resume(const std::string& saveText) {      // a missao em curso recomeca do primeiro objetivo
		bool good = false; const Json j = Json::parse(saveText, &good); if (!good || !j.has("done")) return false;
		const auto set = [&](const char* k) { std::set<std::string> o; for (const std::string& w : j[k].words()) o.insert(w); return o; }; story.done = set("done"); story.flags = set("flags"); story.beaten = set("beaten"); taken = set("taken");
		story.items.clear(); for (size_t i = 0; i < j["items"].size(); i++) story.items[j["items"].keys[i]] = (int)j["items"].a[i].num(); story.money = j["money"].num(); chapter = j["chapter"].s; story.mission.clear(); const std::string had = data["missions"].size() && story.find(j["mission"].s)["id"].yes() ? j["mission"].s : "";
		open(data["places"].has(j["place"].s.c_str()) ? j["place"].s : data["place"].s, nullptr, [this, had] { if (!had.empty()) missionBegin(had); }); start(); return true;
	}
	bool canAct() const { return state == "play" && lines.empty() && !choosing && !busy; }
	void missionBegin(const std::string& id) {
		story.mission = id; story.step = 0; const Json& m = story.current(); player->health = player->full; told("mission_started", id);
		if (chapter != m["chapter"].s) { chapter = m["chapter"].s; for (const Json& c : data["chapters"].a) if (c["id"].s == chapter && ui && !testing) ui->card(c["title"].s, c["when"].s + "\n" + c["text"].s); }
		note(m["title"].s); hour(); timer = m["seconds"].num(-1); speak(m["say"], [this] { stepBegin(); });
	}
	void stepDone() {
		const Json &s = story.goal(), &m = story.current(); clearStep(); if (s["seconds"].yes()) timer = -1;
		if (!story.advance()) { stepBegin(); return; }
		timer = -1; std::string got; for (const Json& i : m["gives"].a) got += (got.empty() ? "" : ", ") + name("items", i.s);
		note(say("done", {m["title"].s}) + (got.empty() ? "" : "\n" + say("gained", {got}))); if (ui && !testing) ui->save(); told("mission_done", m["id"].s);
	}
	void fail(const char* why) { if (state != "play" || busy) return; const std::string had = story.mission; told("mission_failed", had + ": " + say(why)); note(say("failed", {say(why)})); if (player->car) leaveCar(); restart(had); }
	void restart(const std::string& id) {      // do comeco da missao, no lugar em que ela comeca
		const Json& m = story.find(id); clearStep(); lines.clear(); choosing = false; if (ui) ui->closeTalk();
		player->health = player->full; if (player->life) player->life->stand();
		for (const Json& s : m["steps"].a) { if (s["do"].s == "get") story.items.erase(s["item"].s); const auto c = cars.find(s["vehicle"].s); if (s["do"].s == "drive" && c != cars.end()) carHome(*c->second); }      // o que foi pego nesta tentativa volta para o mundo
		story.mission.clear(); story.step = 0; timer = -1; const Json& who = data["characters"][m["giver"].s]; const V3 at = who["pos"].vec() + V3(0.8, 0, 0.8); const bool has = m["giver"].yes(); const std::string to = has ? who["place"].s : m["place"].s;
		open(to.empty() ? where : to, has ? &at : nullptr, [this, id] { if (!id.empty()) missionBegin(id); });
	}
	void nextLine() { if (lines.empty()) return; lines.erase(lines.begin()); if (!lines.empty()) { showLine(); return; } if (ui) ui->closeTalk(); const std::function<void()> f = std::move(afterLines); afterLines = nullptr; if (f) f(); }
	void pick(size_t i) {
		const Json& s = story.goal(); if (!choosing || i >= s["options"].size()) return;
		choosing = false; if (ui) ui->closeTalk(); const Json& o = s["options"].at(i); story.flags.insert(slug(o["flag"].s)); told("choice", o["text"].s); speak(o["say"], [this] { stepDone(); });
	}
	void foeDown(Npc* n) {
		foes.erase(std::remove(foes.begin(), foes.end(), n), foes.end()); if (cast.count(n->id) && cast[n->id] == n) cast.erase(n->id);
		const Json& s = story.goal(); if (!n->forStep || s["do"].s != "defeat" || s["who"].s != n->id) return;
		if (!spots.empty()) spots.pop_back();
		if (--left <= 0) { if (data["characters"][n->id]["count"].num(1) == 1 && s["count"].num(1) == 1) story.beaten.insert(n->id); stepDone(); }
	}

	// ---- o que o E faz agora ----
	bool near(const V3& p, double r) const { return flat(p, player->pos) < r && std::abs(p.y - player->pos.y) < 2.2; }
	void use() {
		if (state != "play" || choosing || busy) return;
		if (!lines.empty()) { nextLine(); return; }
		const Prompt p = prompt; const Json& s = story.goal(); prompt = Prompt();
		if (p.what == "talk") { if (s["do"].s == "deliver") story.items.erase(s["item"].s); speak(s["say"], [this] { stepDone(); }); }
		else if (p.what == "mission") missionBegin(p.mission);
		else if (p.what == "take") take(p.at);
		else if (p.what == "car") { player->car = p.car; p.car->rider = player.get(); player->solid = false; player->look = p.car->yaw; player->pitch = -0.18; }
		else if (p.what == "out") leaveCar();
		else if (p.what == "door") { const bool out = p.door->leave; const V3 at = data["places"][where]["at"].vec(); open(p.door->to, out ? &at : nullptr); }
	}
	void leaveCar() {
		Car* c = player->car; if (!c) return;
		const double side = c->info.high.x + 0.6; player->car = nullptr; c->rider = nullptr; c->speed = 0; player->solid = true; player->vel = V3(); V3 to = c->pos - axisX(c->yaw) * side;
		for (const double k : {-1.0, 1.0}) { const V3 q = c->pos + axisX(c->yaw) * (side * k); if (!ground->blocked(q, player->radius, player->tall)) { to = q; break; } }      // o lado que estiver livre
		double y = 0; const bool on = ground->floor(to.x, to.z, c->pos.y + 1, c->pos.y - 1.5, y); if (on) to.y = y;
		player->pos = to; player->onFloor = on;
	}

	// ---- para onde ir agora ----
	Target target() const {
		const auto at = [](const V3& p, const char* w) { Target t; t.on = true; t.pos = p; t.what = w; return t; }; const auto door = [&](const std::string& p) { const Door* d = doorTo(p); return at(d ? d->pos : ground->spawn, "door"); };
		const Json& s = story.goal(); const std::string& what = s["do"].s;
		if (story.mission.empty()) {
			for (const Json* m : story.open()) {
				const std::string& g = (*m)["giver"].s; std::string there = g.empty() ? (*m)["place"].s : data["characters"][g]["place"].s; if (there.empty()) there = where;
				if (there != where) return door(there);
				const auto c = cast.find(g); if (!g.empty() && c != cast.end()) return at(c->second->pos, "person");
				if (m->has("pos")) return at((*m)["pos"].vec(), "spot");
			}
			return Target();
		}
		const auto car = cars.find(s["vehicle"].s), none = cars.end();
		if (what == "drive" && (!player->car || player->car->info.id != s["vehicle"].s)) return car != none ? at(car->second->pos, "car") : door(carAt.count(s["vehicle"].s) ? carAt.at(s["vehicle"].s).first : where);
		if (s["place"].yes() && s["place"].s != where) return door(s["place"].s);
		if (what == "get") for (const Loot& l : loot) if (l.step) return at(l.pos, "loot");
		if (what == "defeat") for (const Npc* f : foes) if (f->forStep) return at(f->pos, "foe");
		const auto c = cast.find(s["who"].s); if ((what == "talk" || what == "deliver") && c != cast.end()) return at(c->second->pos, "person");
		if (what == "escape" || what == "survive" || what == "choose" || !s.has("pos")) return Target();
		return at(s["pos"].vec(), what == "drive" ? "road" : "spot");
	}
	std::string goalText() const {
		const Json& s = story.goal(); const std::string& w = s["do"].s; if (w.empty()) return "";
		if (s["text"].yes()) return s["text"].s;
		const std::string who = name("characters", s["who"].s), item = name("items", s["item"].s), spot = s["name"].yes() ? s["name"].s : say("spot"); const double n = s["count"].num(1);
		if (w == "go") return who.empty() ? say("go", {spot}) : say("go_who", {who});
		if (w == "talk") return say("talk", {who});
		if (w == "get") return n == 1 ? say("get", {item}) : say("get_many", {item, number(n - left), number(n)});
		if (w == "deliver") return say("deliver", {item, who});
		if (w == "drive") { const std::string c = name("vehicles", s["vehicle"].s); return player->car && player->car->info.id == s["vehicle"].s ? say("drive", {c, spot}) : say("drive_in", {c}); }
		if (w == "defeat") return say("defeat", {who, number(n - left), number(n)});
		if (w == "escape") return say("escape", {who});
		return w == "survive" ? say("survive", {number(std::ceil(std::max(timer, 0.0)))}) : say("choose");
	}

	// ---- cada passo ----
	void step(double dt = STEP) {
		if (state != "play" || !bad.empty()) return;
		if (busy && !settle()) return;
		time += dt; runLater(); if (busy) return;
		ground->cars.clear(); for (const auto& c : cars) ground->cars.push_back({c.second->pos, c.second->yaw, c.second->info.low, c.second->info.high});
		player->step(dt); const std::vector<Npc*> now = npcs; for (Npc* n : now) if (!n->gone) n->step(dt);
		for (const auto& c : cars) c.second->step(dt);
		for (size_t i = 0; i < shots.size();) { const std::shared_ptr<Shot> s = shots[i]; if (s->step(dt, *this)) i++; else shots.erase(shots.begin() + (long)i); }
		if (busy) return;
		prompt = canAct() ? findPrompt() : Prompt(); if (!canAct()) return;
		if (story.mission.empty()) { offer(); return; }
		const Json& s = story.goal(); const std::string& w = s["do"].s; if (w.empty()) return;
		if (timer > 0 && (timer -= dt) <= 0) { if (w == "survive") stepDone(); else fail("late"); return; }
		if (s["place"].yes() && s["place"].s != where) return;
		const auto over = [&] { speak(s["say"], [this] { stepDone(); }); }; const Car* c = player->car;
		if (w == "go") { const auto who = cast.find(s["who"].s); if (near(who != cast.end() ? who->second->pos : s["pos"].vec(), rules(c ? "mission.go_car" : "mission.go"))) over(); }
		else if (w == "drive") { if (c && c->info.id == s["vehicle"].s && flat(c->pos, s["pos"].vec()) < rules("mission.drive")) over(); }
		else if (w == "escape") { double gap = 1e9; for (const Npc* f : foes) if (f->forStep) gap = std::min(gap, dist(f->pos, player->pos)); apart = gap > s["distance"].num() ? apart + dt : 0; if (apart > rules("mission.escape")) stepDone(); }
	}

private:
	std::set<std::string> fought; std::vector<V3> spots; std::string toPlace; bool toSpot = false; V3 toPos; std::function<void()> toNext, afterLines;
	bool wanted(const std::string& c) const { for (const Json& m : data["missions"].a) { if (m["giver"].s == c) return true; for (const Json& s : m["steps"].a) if ((s["do"].s == "talk" || s["do"].s == "deliver") && s["who"].s == c) return true; } return false; }      // inimigo com quem tambem se fala fica no lugar dele
	const Door* doorTo(const std::string& to) const {      // a proxima porta no caminho ate la
		for (std::string hop = to; !hop.empty() && hop != where;) { const std::string up = data["places"][hop]["in"].s; if (up == where) for (const Door& d : doors) if (d.to == hop && !d.leave) return &d; hop = up; }
		for (const Door& d : doors) if (d.leave) return &d;
		return nullptr;
	}
	void hour() {      // a da missao vale mais que a do capitulo dela
		const Json& m = story.current(); const std::string h = m["chapter"].yes() ? m["chapter"].s : chapter; const Json* c = &Json::none(); for (const Json& k : data["chapters"].a) if (k["id"].s == h) c = &k;
		const std::string w = m["weather"].yes() ? m["weather"].s : (*c)["weather"].s; if (ui) ui->sky(m["hour"].num((*c)["hour"].num(15)), w.empty() ? "clear" : w);
	}
	void speak(const Json& list, std::function<void()> then) { lines.clear(); for (const Json& l : list.a) lines.emplace_back(l["who"].s, l["text"].s); afterLines = std::move(then); if (!lines.empty()) { showLine(); return; } const std::function<void()> f = std::move(afterLines); afterLines = nullptr; if (f) f(); }
	void showLine() { if (ui) ui->line(name("characters", lines[0].first == "player" ? player->id : lines[0].first), lines[0].second); }
	void stepBegin() {
		const Json& s = story.goal(); const std::string& w = s["do"].s; if (w.empty()) return;
		left = (int)s["count"].num(1); if (s["seconds"].yes()) timer = s["seconds"].n; else if (!story.current()["seconds"].yes()) timer = -1;
		apart = 0; told("step", std::to_string(story.step + 1) + " " + w); spots.clear(); for (const Json& p : s["spots"].a) spots.push_back(p.vec()); stepThings();
		if (w == "choose") { choosing = true; std::vector<std::string> o; for (const Json& k : s["options"].a) o.push_back(k["text"].s); if (ui) ui->options(s["ask"].s, o); }
		else if (w == "defeat" || w == "escape" || w == "survive") speak(s["say"], [] {});
	}
	void stepThings() {      // o que o objetivo poe no lugar atual
		const Json& s = story.goal(); const std::string &w = s["do"].s, &who = s["who"].s; if (w.empty() || (s["place"].yes() && s["place"].s != where)) return;
		if (w == "get") for (const V3& p : spots) loot.push_back({s["item"].s, p, true});
		else if (w == "defeat") { dropCast(who); for (const V3& p : spots) foe(who, p); }
		else if (w == "escape") { dropCast(who); foe(who, s["pos"].vec()); }
		else if (w == "survive" && !who.empty()) { const int n = std::max(1, (int)s["count"].num(3)); for (int i = 0; i < n; i++) { const double a = 2 * KPi * i / n; foe(who, ground->snap(player->pos + V3(std::cos(a) * 14, 0, std::sin(a) * 14))); } }
	}
	void dropCast(const std::string& id) { const auto c = cast.find(id); if (c == cast.end()) return; Npc* n = c->second; foes.erase(std::remove(foes.begin(), foes.end(), n), foes.end()); drop(n); cast.erase(id); }
	void foe(const std::string& id, const V3& at) { Npc* n = person(id, at, "hunt"); n->forStep = true; foes.push_back(n); if (story.goal()["do"].s == "escape") { n->speed = 3.4; n->health = 1e9; } }
	void clearStep() { const std::vector<Npc*> now = foes; for (Npc* n : now) if (n->forStep) { foes.erase(std::remove(foes.begin(), foes.end(), n), foes.end()); drop(n); } loot.erase(std::remove_if(loot.begin(), loot.end(), [](const Loot& l) { return l.step; }), loot.end()); }
	void take(const V3& at) {
		size_t i = 0; while (i < loot.size() && dist(loot[i].pos, at) > 0.001) i++;
		if (i >= loot.size()) return;
		const Loot l = loot[i]; loot.erase(loot.begin() + (long)i); const Json& it = data["items"][l.item]; if (it["kind"].s == "heal") player->health = std::min(player->full, player->health + it["amount"].num(50)); else story.items[l.item]++;
		if (!l.step) { taken.insert(l.item); return; }
		spots.erase(std::remove_if(spots.begin(), spots.end(), [&](const V3& p) { return dist(p, l.pos) <= 0.1; }), spots.end()); if (--left <= 0) speak(story.goal()["say"], [this] { stepDone(); });
	}
	Prompt findPrompt() {
		const auto make = [](const char* w, const std::string& t) { Prompt p; p.what = w; p.text = t; return p; }; const Json& s = story.goal();
		if (player->car) return std::abs(player->car->speed) < 4 ? make("out", say("e_out")) : Prompt();
		const auto c = cast.find(s["who"].s); if ((s["do"].s == "talk" || s["do"].s == "deliver") && c != cast.end() && near(c->second->pos, rules("mission.talk"))) return make("talk", say("e_talk", {name("characters", s["who"].s)}));
		for (const Loot& l : loot) if (near(l.pos, rules("mission.take"))) { Prompt p = make("take", say("e_take", {name("items", l.item)})); p.at = l.pos; return p; }
		if (story.mission.empty()) for (const Json* m : story.open()) { const auto g = cast.find((*m)["giver"].s); if (g != cast.end() && near(g->second->pos, rules("mission.talk"))) { Prompt p = make("mission", say("e_mission", {(*m)["title"].s})); p.mission = (*m)["id"].s; return p; } }
		for (const auto& k : cars) if (near(k.second->pos, rules("mission.car"))) { Prompt p = make("car", say("e_car", {k.second->info.name})); p.car = k.second.get(); return p; }
		for (const Door& d : doors) if (near(d.pos, rules("mission.door"))) { Prompt p = make("door", say(d.leave ? "e_leave" : "e_enter", {name("places", d.to)})); p.door = &d; return p; }
		return Prompt();
	}
	void offer() {      // missoes que comecam sozinhas ou ao chegar num ponto
		const std::vector<const Json*> list = story.open(); for (const Json* m : list) if (!(*m)["giver"].yes() && (!m->has("pos") || ((*m)["place"].s == where && near((*m)["pos"].vec(), rules("mission.start"))))) { missionBegin((*m)["id"].s); return; }
		if (list.empty() && !ended) { ended = true; told("ended", ""); if (ui && !testing) ui->card(say("the_end"), say("ended")); }
	}
};

// ---- quem anda ----
inline Mover::Mover(Game& g, const std::string& name, const Json& about, const V3& at, const std::string& body) : game(g), id(name), look(body.empty() ? name : body), info(about) {
	pos = at; tall = clampd((body.empty() ? about : g.data["characters"][look])["tall"].num(1.75), 0.6, 2.6); radius = g.rules("move.radius"); const auto m = g.motion.find(look); if (m != g.motion.end()) { own = std::make_unique<Life>(this, &g, &m->second); life = own.get(); }      // sem os movimentos no projeto, andar e um golpe simples
}
inline void Mover::walk(V3 dir, double speed, double dt, double hop) {
	const Rules& R = game.rules; const Ground& G = *game.ground; bool free_ = true; double ease = 1 - std::exp(-R("move.ease") * dt); if (life) { free_ = life->tick(dir, speed, dt); if (life->busy()) { ease = 1; hop = 0; } }
	vel.x = mixd(vel.x, dir.x * speed, ease) + pushed.x; vel.z = mixd(vel.z, dir.z * speed, ease) + pushed.z; const double p = len(pushed); pushed = p > 0 ? pushed * (std::max(0.0, p - R("move.push_fade") * dt) / p) : V3();
	vel.y = hop > 0 && onFloor ? hop : vel.y - R("move.gravity") * dt; if (free_ && std::hypot(dir.x, dir.z) > 0.1) yaw = mixAngle(yaw, yawOf(dir), 1 - std::exp(-R("move.turn") * dt));
	const V3 was = pos; const double high = R("move.step"), go = std::hypot(vel.x, vel.z) * dt; const int many = std::max(1, (int)std::ceil(go / 0.14)); double y = 0;
	for (int i = 0; i < many; i++) { pos.x += vel.x * dt / many; pos.z += vel.z * dt / many; others(); G.push(pos, radius, high + radius, std::max(high + radius, tall - radius)); if (onFloor && vel.y <= 0 && feel(pos.y + high, pos.y - 0.45, y)) pos.y = y; }
	const double next = pos.y + vel.y * dt;
	if (vel.y <= 0 && feel(pos.y + high, onFloor ? std::min(next, pos.y - 0.45) : next, y)) { pos.y = y; vel.y = 0; onFloor = true; }
	else { if (vel.y > 0 && G.ray(pos + V3(0, tall * 0.6, 0), V3(pos.x, next + tall, pos.z)).on) vel.y = 0; else pos.y = next; onFloor = false; }
	if (dt > 0) { vel.x = (pos.x - was.x) / dt; vel.z = (pos.z - was.z) / dt; }      // o que andou de verdade: a animacao segue isto
}
inline bool Mover::feel(double top, double bottom, double& out) const {      // o chao sob os pes: o meio e quatro pontos em volta, para nao cair em frestas
	const double r = radius * 0.5, least = std::cos(game.rules("move.slope") * KPi / 180); if (game.ground->floor(pos.x, pos.z, top, bottom, out, least)) return true;
	bool got = false; for (const V3& d : {V3(r, 0, 0), V3(-r, 0, 0), V3(0, 0, r), V3(0, 0, -r)}) { double y = 0; if (game.ground->floor(pos.x + d.x, pos.z + d.z, top, bottom, y, least) && (!got || y > out)) { out = y; got = true; } } return got;
}
inline void Mover::others() {      // corpos e veiculos ocupam lugar
	if (!solid) return;
	const auto apart = [&](const Body& o) { if (&o == this || !o.solid || std::abs(o.pos.y - pos.y) > 1.6) return; const double dx = pos.x - o.pos.x, dz = pos.z - o.pos.z, d = std::hypot(dx, dz), least = radius + o.radius; if (d >= least) return; if (d < 1e-4) pos.x += least; else { pos.x += dx / d * (least - d); pos.z += dz / d * (least - d); } };
	if (!game.player->car) apart(*game.player);
	for (const Npc* n : game.npcs) apart(*n);
	for (const auto& c : game.cars) c.second->shove(*this);
}

inline Npc::Npc(Game& g, const std::string& name, const Json& about, const V3& at, const std::string& how, const std::string& body) : Mover(g, name, about, at, body), mode(how), health(about["health"].num(60)), damage(about["damage"].num(8)), home(at) { yaw = about["yaw"].num() * KPi / 180; if (life) { life->side = how == "hunt" ? "foe" : ""; life->scale = damage / 12; } }
inline void Npc::step(double dt) {
	const V3 still; if (down) { if (life) walk(still, 0, dt); return; }      // cai ate o fim
	Player& who = *game.player; const double gap = dist(pos, who.pos); if (gap > 90) return;      // longe: nada para calcular
	think -= dt; if (!game.canAct()) { walk(still, 0, dt); if (gap < 4) face(who.pos, dt); return; }
	if (mode == "hunt") hunt(gap, dt);
	else if (mode == "stroll") { if (think <= 0 && leg >= way.size()) { think = game.dice.range(2, 9); const double a = game.dice.range(-18, 18), b = game.dice.range(-18, 18); way = game.ground->way(pos, home + V3(a, 0, b)); leg = 0; } walk(along(), 1.3, dt); }
	else { walk(still, 0, dt); if (gap < 5) face(who.pos, dt); }
}
inline V3 Npc::along() { while (leg < way.size() && flat(way[leg], pos) < 0.35) leg++; if (leg >= way.size()) return V3(); V3 d = way[leg] - pos; d.y = 0; return norm(d); }
inline void Npc::hunt(double gap, double dt) {
	Player& who = *game.player; V3 to = who.pos - pos; to.y = 0; const V3 straight = norm(to); const auto plan = [&] { if (think <= 0 || leg >= way.size()) { way = game.ground->way(pos, who.pos); leg = std::min((size_t)1, way.size()); think = 0.4; } };
	if (life && who.life) { plan(); double v = speed; const V3 d = life->fight(&who, gap, v, dt, gap > 2.5 ? along() : straight); walk(d, v, dt); return; }
	if (swing >= 0) { swing -= dt; walk(V3(), 0, dt); if (swing < 0 && gap < 2 && !who.car) { who.wound(damage); swing = -1; think = 0.9; } return; }      // o golpe demora: da tempo de sair de perto
	if (gap < 1.5 && think <= 0) { swing = 0.4; return; }
	plan(); walk(gap > 1.2 ? gap > 2.5 ? along() : straight : V3(), speed, dt);
}
inline void Npc::fallen() { if (health > 0) return; down = true; solid = false; game.foeDown(this); if (life) life->die(); if (!gone) game.after(life ? 6 : 1, [this] { if (!gone) game.drop(this); }); }

inline Player::Player(Game& g, const std::string& name, const Json& about) : Mover(g, name, about, V3()), full(about["health"].num(100)), health(full) { isPlayer = true; if (life) life->side = "player"; }
inline void Player::step(double dt) {
	const Rules& R = game.rules; Controls& k = game.keys; clock += dt; if (clock - hurtAt > R("player.heal_after") && health > 0) health = std::min(full, health + R("player.heal") * dt);
	if (car) { pos = car->pos + V3(0, 0.2, 0); return; }
	V3 dir; bool run = false; double hop = 0, pace = 0; if (life) life->carried(game.story.items, game.data["items"]);
	if (game.canAct()) {
		if (driven && life && rival && rival->life && !rival->gone) { pace = R("move.run"); dir = life->fight(rival, dist(pos, rival->pos), pace, dt, push); }
		else if (driven) { dir = push; run = fast; }
		else { dir = spin(V3(k.right, 0, k.back), look); if (len(dir) > 1) dir = norm(dir); run = k.run; hop = k.pressed("jump") ? R("move.jump") : 0; if (life) orders(dir, k); else if (k.attack) attack(); }
	}
	k.hit.clear(); walk(dir, pace > 0 ? pace : R(run ? "move.run" : "move.walk"), dt, hop); if (pos.y < game.ground->low - 60) game.fail("fell");
}
inline void Player::orders(const V3& dir, Controls& k) {      // os botoes de quem luta de verdade
	const V3 far = eye + norm(aimAt - eye) * 60; const Hit wall = game.ray(eye, far); const V3 at = wall.on && dist(wall.p, eye) > dist(eye, pos) ? wall.p : far; Life& l = *life; l.foe = front(6);
	if (l.ranged()) { l.aim(k.block || k.attack, at); if (k.attack) l.shoot(); }      // segura para mirar, solta para guardar; o clique dispara
	else { l.goal = at; l.aimed = true; l.block(k.block); if (k.pressed("attack")) attack(); if (k.pressed("heavy")) l.attack(true); if (k.pressed("throw")) l.hurl(); }
	if (l.state == "block") face(l.foe ? l.foe->pos : pos - axisZ(look), 0.05);
	if (k.pressed("dodge")) l.dodge(dir);
	if (k.pressed("crouch")) l.crouch(!l.crouched);
	if (k.pressed("weapon")) l.nextWeapon();
}
inline Npc* Player::front(double far) { const V3 f = axisZ(look) * -1; Npc* best = nullptr; double close = far; for (Npc* n : game.foes) { const V3 d = n->pos - pos, u = norm(d); const double cost = len(d) * (1.4 - 0.4 * (u.x * f.x + u.z * f.z)); if (cost < close && !n->down) { close = cost; best = n; } } return best; }      // o inimigo mais perto, contando mais o que esta para onde a camera olha
inline void Player::attack() {
	if (car) return;
	if (life && (!life->foe || life->foe->life)) { life->attack(false); return; }
	if (clock < nextHit) return;
	nextHit = clock + 0.55; double power = game.rules("player.fists"), far = 1.9; for (const auto& i : game.story.items) { const Json& it = game.data["items"][i.first]; if (i.second > 0 && it["kind"].s == "weapon" && it["damage"].num(25) > power) { power = it["damage"].num(25); far = 2.4; } }      // a melhor que ele carrega; sem nenhuma, os punhos
	Npc* best = nullptr; for (Npc* n : game.foes) { const double d = dist(pos, n->pos); if (d < far) { far = d; best = n; } } if (best) { face(best->pos, 1); best->hurt(power, norm(best->pos - pos)); }
}
inline void Player::wound(double x) {
	if (health <= 0) return;
	hurtAt = clock; health -= x; if (health > 0) return;
	health = 0; if (life) life->die();      // cai antes de a missao recomecar
	game.after(life ? game.rules("player.fallen") : 0, [this] { if (health <= 0) game.fail("down"); });
}
inline void Player::view(double dt) {
	if (car && std::abs(car->speed) > 3) look = mixAngle(look, car->yaw, 1 - std::exp(-2 * dt));
	const V3 from = car ? car->pos + V3(0, 1.6, 0) : pos + V3(0, tall * 0.9, 0), back(std::sin(look) * std::cos(pitch), -std::sin(pitch), std::cos(look) * std::cos(pitch)), hub = from + axisX(look) * (car ? 0 : 0.35); const double far = car ? 6.5 : 2.7;
	const Hit wall = game.ray(hub, hub + back * (far + 0.2)); const double d = game.ray(from, hub).on ? 0.3 : wall.on ? std::max(0.3, wall.t * (far + 0.2) - 0.2) : far; eye = hub + back * d; aimAt = hub - back * 10;
}

// ---- veiculos ----
inline void Car::step(double dt) {
	const Controls& k = game.keys; const bool mine = game.canAct(); if (!rider) { gas = turn = 0; brakes = 0.3; } else if (!rider->driven) { gas = mine ? -k.back : 0; turn = mine ? -k.right : 0; brakes = !mine || k.brake ? 1 : 0; }
	const double v = speed, top = 38; const bool against = gas * v < -1; const double a = against || (v > top && gas > 0) || (v < -9 && gas < 0) ? 0 : gas * 5, stop = (against ? 9 : 8 * brakes) + (std::abs(gas) < 0.05 ? 0.4 : 0) + 0.0012 * v * v;
	speed = toward(v + a * dt, 0, stop * dt * (a != 0 && brakes == 0 ? 0.15 : 1)); steer = toward(steer, turn * mixd(0.62, 0.12, clampd(std::abs(v) / 30, 0, 1)), 1.8 * dt);
	const double grip = std::min(std::abs(speed * speed / base * std::tan(steer)), 8.5); if (std::abs(speed) > 0.05) yaw += sign(steer) * sign(speed) * grip / std::abs(speed) * dt;      // acima disto o pneu escorrega
	const V3 z = axisZ(yaw); const int many = std::max(1, (int)std::ceil(std::abs(speed) * dt / 0.2)); for (int i = 0; i < many; i++) { pos = pos - z * (speed * dt / many); if (walls()) speed *= 0.86; }
	spun += speed * dt / info.radius; wheels(dt); if (pos.y < game.ground->low - 60) game.carHome(*this);
}
inline bool Car::walls() {      // esferas nos cantos e no meio dos lados
	const V3 &L = info.low, &H = info.high, was = pos; const double r = 0.4;
	for (const double x : {L.x + r, H.x - r}) for (const double z : {L.z + r, (L.z + H.z) / 2, H.z - r}) { const V3 p = world(V3(x, 0, z)); V3 q = p; if (game.ground->push(q, r, info.radius + 0.35, std::max(info.radius + 0.4, H.y - r))) { pos.x += q.x - p.x; pos.z += q.z - p.z; } }
	return std::hypot(pos.x - was.x, pos.z - was.z) > 0.01;
}
inline void Car::wheels(double dt) {      // altura e inclinacao pelo chao sob cada roda
	double y[4], sum = 0; bool on[4]; int n = 0; for (int i = 0; i < 4; i++) { const V3 p = world(info.wheel[i]); y[i] = 0; on[i] = game.ground->floor(p.x, p.z, pos.y + 0.7, pos.y - 0.9, y[i], 0.5); if (on[i]) { sum += y[i]; n++; } }
	if (n < 2) { vy -= 18 * dt; pos.y += vy * dt; return; }
	const double mean = sum / n, mid = mean - info.low.y, soft = 1 - std::exp(-14 * dt), wide = std::max(0.5, std::abs(info.wheel[1].x - info.wheel[0].x)); for (int i = 0; i < 4; i++) if (!on[i]) y[i] = mean;
	if (pos.y > mid + 0.35) { vy -= 18 * dt; pos.y = std::max(mid, pos.y + vy * dt); return; }
	vy = 0; pos.y = mixd(pos.y, mid, soft); pitch = mixd(pitch, std::atan2((y[0] + y[1] - y[2] - y[3]) / 2, base), soft); roll = mixd(roll, std::atan2((y[1] + y[3] - y[0] - y[2]) / 2, wide), soft);
}
inline void Car::shove(Body& b) const {
	const V3 &L = info.low, &H = info.high; V3 q = local(b.pos); const double r = b.radius; if (q.y > H.y - 0.2 || q.y < -1.6 || q.x < L.x - r || q.x > H.x + r || q.z < L.z - r || q.z > H.z + r) return;
	const double o[4] = {q.x - (L.x - r), H.x + r - q.x, q.z - (L.z - r), H.z + r - q.z}; const long k = std::min_element(o, o + 4) - o; (k > 1 ? q.z : q.x) += k & 1 ? o[k] : -o[k]; const V3 p = world(q); b.pos.x = p.x; b.pos.z = p.z;
}
}      // namespace kg
