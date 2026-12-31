// O corpo que se move e luta: anda, corre, pula, agacha, rola, golpeia, defende, esquiva, apanha, cai, levanta, mira e atira.
// As mesmas regras de life.gd (Godot) e life.js (navegador). Os numeros vem de rules.json (iguais para todos) e motion/<id>.json (tempo do golpe,
// por onde ele passa, combos, armas desta pessoa). Espaco dos dados: metros, frente +Z, esquerda +X. Frente do corpo no jogo: -Z.
#pragma once
#include "KGround.h"

namespace kg {
class Life;

template <class T, class M> T sampleOf(const std::vector<T>& a, double x, M mixer) { if (a.empty()) return T(); if (a.size() == 1) return a[0]; const double f = clampd(x, 0, 1) * (double)(a.size() - 1); const size_t i = std::min((size_t)f, a.size() - 2); return mixer(a[i], a[i + 1], f - (double)i); }
struct Six { V3 a, b; };      // quadril e cabeca
inline V3 sample(const std::vector<V3>& a, double x) { return sampleOf(a, x, [](const V3& p, const V3& q, double t) { return p + (q - p) * t; }); }
inline double sample(const std::vector<double>& a, double x) { return sampleOf(a, x, [](double p, double q, double t) { return mixd(p, q, t); }); }
inline Six sample(const std::vector<Six>& a, double x) { return sampleOf(a, x, [](const Six& p, const Six& q, double t) { return Six{p.a + (q.a - p.a) * t, p.b + (q.b - p.b) * t}; }); }

struct Blow { double from = 0, to = 0, cancel = 0, damage = 0, push = 1, stun = 0.3, cost = 0, reach = 0; std::string level, part, effect; std::vector<std::string> next; std::vector<V3> a, b; };
struct Clip {
	std::string name, group, gear; double time = 0, speed = 0, event = -1, ammo0 = 0, ammo1 = -1; bool loop = false, strikes = false; std::vector<V3> travel; std::vector<Six> body; std::vector<double> draw; Blow hit;
	void read(const std::string& id, const Json& j) {
		name = id; group = j["group"].str(); gear = j["gear"].str(); time = j["time"].num(); speed = j["speed"].num(); event = j["event"].num(-1); loop = j["loop"].yes(); if (j["ammo"].size() > 1) { ammo0 = j["ammo"].at(0).num(); ammo1 = j["ammo"].at(1).num(); }
		for (const Json& p : j["travel"].a) travel.push_back(V3(p.at(0).num(), 0, p.at(1).num()));
		for (const Json& p : j["body"].a) body.push_back({p.vec(), V3(p.at(3).num(), p.at(4).num(), p.at(5).num())});
		for (const Json& p : j["draw"].a) draw.push_back(p.num());
		const Json& h = j["hit"]; strikes = j.has("hit"); if (!strikes) return;
		hit.from = h["at"].at(0).num(); hit.to = h["at"].at(1).num(); hit.cancel = h["cancel"].num(); hit.damage = h["damage"].num(); hit.push = h["push"].num(1); hit.stun = h["stun"].num(0.3); hit.cost = h["cost"].num(); hit.reach = h["reach"].num(); hit.level = h["level"].str(); hit.part = h["part"].str(); hit.effect = h["effect"].str(); hit.next = h["next"].words();
		for (const Json& p : h["a"].a) hit.a.push_back(p.vec());
		for (const Json& p : h["b"].a) hit.b.push_back(p.vec());
	}
};
struct ShotData { double speed = 20, gravity = 9.8, drag = 0, spin = 0, damage = 20; bool on = false; };
struct Weapon {
	std::string name, pt, kind, with, bone, holsterBone, ready, walk, draw, sheathe, block, nock, aim, hold, shoot, cancel, hurl, ammo; double damage = 1, guard = 0; std::vector<std::string> attacks; ShotData shot; std::vector<double> hand, holster, nock0, nock1;
	void read(const Json& j) {
		name = j["name"].str(); pt = j["pt"].str(); kind = j["kind"].str(); with = j["with"].str(); bone = j["bone"].str(); holsterBone = j["holster_bone"].str(); ready = j["ready"].str(); walk = j["walk"].str(); draw = j["draw"].str(); sheathe = j["sheathe"].str(); block = j["block"].str(); nock = j["nock"].str(); aim = j["aim"].str(); hold = j["hold"].str(); shoot = j["shoot"].str(); cancel = j["cancel"].str(); hurl = j["throw"].str(); ammo = j["ammo"].str();
		damage = j["damage"].num(1); guard = j["guard"].num(0); attacks = j["attacks"].words(); const Json& s = j["shot"]; if (s.kind == Json::Obj) { shot.on = true; shot.speed = s["speed"].num(20); shot.gravity = s["gravity"].num(9.8); shot.drag = s["drag"].num(); shot.spin = s["spin"].num(); shot.damage = s["damage"].num(20); }
		const auto list = [](const Json& l) { std::vector<double> o; for (const Json& v : l.a) o.push_back(v.num()); return o; }; hand = list(j["hand"]); holster = list(j["holster"]); nock0 = list(j["nock_at"].at(0)); nock1 = list(j["nock_at"].at(1));
	}
};
struct Style { std::string name, stance, air, block; std::vector<std::string> light, heavy, dodge; };
struct Motion {      // tudo o que motion/<id>.json diz de uma pessoa
	std::map<std::string, Clip> clips; std::map<std::string, Weapon> arms; std::vector<std::string> order, own, gear; std::map<std::string, std::string> carry, bones; Style style; double tall = 1.75, power = 1;
	bool read(const std::string& text) {
		bool good = false; const Json j = Json::parse(text, &good); const Json &m = j["motion"], &l = j["life"]; if (!good || m.kind != Json::Obj || l.kind != Json::Obj) return false;
		*this = Motion();
		for (size_t i = 0; i < m.size(); i++) clips[m.keys[i]].read(m.keys[i], m.a[i]);
		tall = l["who"]["tall"].num(1.75); power = l["who"]["power"].num(1); own = l["own"].words(); gear = l["gear"].words();
		for (size_t i = 0; i < l["carry"].size(); i++) carry[l["carry"].keys[i]] = l["carry"].a[i].str();
		for (size_t i = 0; i < l["bones"].size(); i++) bones[l["bones"].keys[i]] = l["bones"].a[i].str();
		for (const Json& w : l["weapons"].a) { Weapon x; x.read(w); order.push_back(x.name); arms[x.name] = x; }
		const Json& s = l["style"]; style.name = s["name"].str(); style.stance = s["stance"].str(); style.air = s["air"].str(); style.block = s["block"].str(); style.light = s["light"].words(); style.heavy = s["heavy"].words(); style.dodge = s["dodge"].words(); return true;
	}
};
struct Rules {      // rules.json
	struct State { bool busy = false, turns = false, travels = false, slows = false; double speed = 0; std::set<std::string> accepts; };
	std::map<std::string, State> states; std::map<std::string, double> v;
	bool read(const std::string& text) {
		bool good = false; const Json j = Json::parse(text, &good); if (!good || j["states"].size() < 7) return false;
		for (size_t i = 0; i < j["states"].size(); i++) { const Json& s = j["states"].a[i]; State& o = states[j["states"].keys[i]]; o.busy = s["busy"].yes(); o.turns = s["turns"].yes(); o.travels = s["travels"].yes(); o.slows = s.has("speed"); o.speed = s["speed"].num(); for (const std::string& w : s["accepts"].words()) o.accepts.insert(w); }
		for (size_t i = 0; i < j.size(); i++) if (j.keys[i] != "states") { if (j.a[i].kind == Json::Num) v[j.keys[i]] = j.a[i].n; for (size_t k = 0; k < j.a[i].size() && j.a[i].kind == Json::Obj; k++) v[j.keys[i] + "." + j.a[i].keys[k]] = j.a[i].a[k].num(); }
		return true;
	}
	double operator()(const char* k) const { const auto i = v.find(k); return i == v.end() ? 0 : i->second; }
};
struct Impact { std::string level, effect; double push = 1, stun = 0.3; };

struct Body {      // o que a luta precisa saber de quem se move (Mover, em KGame.h)
	V3 pos, vel, pushed; double yaw = 0, radius = 0.28, tall = 1.75; bool onFloor = true, solid = true, down = false, gone = false; Life* life = nullptr;
	virtual ~Body() = default;
	virtual void wound(double amount) = 0;
	void face(const V3& p, double dt) { const V3 d = p - pos; if (std::hypot(d.x, d.z) > 0.1) yaw = mixAngle(yaw, yawOf(d), 1 - std::exp(-6 * dt)); }
};
struct Shot;
struct Arena {      // onde todos lutam (Game, em KGame.h)
	Rules rules; Dice dice; std::vector<Life*> fighters; std::vector<std::shared_ptr<Shot>> shots; double time = 0; std::vector<std::pair<double, std::function<void()>>> later;
	virtual ~Arena() = default;
	virtual Hit ray(const V3& a, const V3& b) const = 0;
	virtual void struck(Life*, Life*, double) {}
	void after(double sec, std::function<void()> f) { later.emplace_back(time + sec, std::move(f)); }
	void runLater() { for (size_t i = 0; i < later.size();) if (time >= later[i].first) { const std::function<void()> f = later[i].second; later.erase(later.begin() + (long)i); f(); } else i++; }
};
// a velocidade de saida que acerta `to`: a mais rasa das duas parabolas; longe demais, 45 graus
inline V3 lob(const V3& from, const V3& to, double v, double g) {
	const V3 d = to - from; const double x = std::max(std::hypot(d.x, d.z), 0.01), k = v * v * v * v - g * (g * x * x + 2 * d.y * v * v), a = k > 0 && g > 0.01 ? std::atan2(v * v - std::sqrt(k), g * x) : g > 0.01 ? KPi / 4 : std::atan2(d.y, x);
	return V3(d.x / x * std::cos(a) * v, std::sin(a) * v, d.z / x * std::cos(a) * v);
}
struct Shot {      // flecha, virote, faca ou lanca no ar: gravidade, resistencia do ar, e fica presa onde bate
	Life* owner; ShotData data; double power; V3 pos, speed; std::string model; double first, age = 0, turn = 0; bool flying = true; Life* on = nullptr; V3 dir, at, way;
	Shot(Life* o, const ShotData& d, double p, const V3& from, const V3& v, const std::string& m) : owner(o), data(d), power(p), pos(from), speed(v), model(m), first(std::max(len(v), 0.1)), dir(norm(v)) {}
	bool step(double dt, Arena& arena);      // false = ja pode sumir
};
struct Pose { std::string clip, lower; double at = -1, speed = 1; int serial = 0; };      // at < 0: corre sozinha; lower: passo das pernas

class Life {
public:
	Body* body; Arena* arena; const Motion* data; std::vector<std::string> order; std::map<std::string, const Weapon*> arms;
	const Weapon* held = nullptr; std::string state = "free", act, queued, then, side, plan; double t = 0, span = 1, stamina = 100, rest = 0, slow = 0, scale = 1, air = 0, clock = 0, brain = 0, lastHit = 0; V3 gone, goal; bool aimed = false, crouched = false, loaded = false, shownAmmo = false;
	std::vector<Life*> already; Body* foe = nullptr; std::vector<std::string> spent; std::map<std::string, double> strength; int serial = 0; std::function<void(const char*)> said;

	Life(Body* b, Arena* a, const Motion* m) : body(b), arena(a), data(m) {
		for (const std::string& n : m->order) { arms[n] = &m->arms.at(n); if (holds(m->own, n) && !partner(n)) order.push_back(n); }
		stamina = R("stamina.full"); a->fighters.push_back(this);
	}
	~Life() { auto& l = arena->fighters; l.erase(std::remove(l.begin(), l.end(), this), l.end()); }
	Life(const Life&) = delete; Life& operator=(const Life&) = delete;

	double R(const char* k) const { return arena->rules(k); }
	const Rules::State& now() const { return arena->rules.states.at(state); }
	bool can(const char* what) const { return now().accepts.count(what) > 0; }
	const Clip* clip(const std::string& n) const { const auto i = data->clips.find(n); return i == data->clips.end() ? nullptr : &i->second; }
	std::string heldName() const { return held ? held->name : ""; }
	bool partner(const std::string& n) const { for (const auto& w : data->arms) if (w.second.with == n) return true; return false; }      // a espada que so acompanha o escudo

	// ---- medidas ----
	V3 world(const V3& p) const { return body->pos - axisX(body->yaw) * p.x - axisZ(body->yaw) * p.z + V3(0, p.y, 0); }
	V3 local(const V3& d) const { return V3(dot(d, axisX(body->yaw)), d.y, dot(d, axisZ(body->yaw))); }
	V3 ahead() const { return axisZ(body->yaw) * -1; }
	void shape(V3 out[3]) const {      // pes, quadril e cabeca agora: e isto que um golpe acerta
		const double h = data->tall; const Clip* c = clip(act); Six at{V3(0, h * 0.53, 0), V3(0, h * 0.92, 0.02)};
		if (state != "free" && c && !c->body.empty()) at = sample(c->body, t / span);
		else if (crouched) { const Clip* q = clip("crouch"); at = q && !q->body.empty() ? q->body[0] : Six{V3(0, h * 0.33, -0.05), V3(0, h * 0.66, 0.2)}; }
		out[0] = body->pos + V3(0, std::min(0.15, at.a.y), 0); out[1] = world(at.a); out[2] = world(at.b);
	}
	double reach() const { double far = 9; for (const std::string& n : held && !held->attacks.empty() ? held->attacks : data->style.light) { const Clip* c = clip(n); if (c && c->strikes) far = std::min(far, c->hit.reach); } return far < 9 ? far : 0.8; }      // ate onde o proximo golpe chega, do centro do corpo
	bool ranged() const { return held && (held->kind == "bow" || held->kind == "crossbow" || held->kind == "gun"); }
	bool busy() const { return now().busy; }
	bool alive() const { return state != "dead"; }
	bool against(const Life* o) const { return !side.empty() && !o->side.empty() && side != o->side; }      // so quem luta, e nunca os do mesmo lado
	double drawn() const { const Clip* c = clip(act); if ((state == "act" || state == "aim") && c && !c->draw.empty()) return sample(c->draw, t / span); return held && held->kind == "crossbow" && loaded ? 1 : 0; }      // quanto a corda esta puxada
	bool reaching() const { return held && state == "act" && act == held->draw && t < std::max(0.0, clip(act)->event); }      // a mao ainda nao chegou na arma
	bool put() const { const Clip* c = clip(act); return state == "act" && !then.compare(0, 6, "equip:") && c && c->group == "equip" && t >= std::max(0.0, c->event); }      // a arma ja voltou para o corpo

	void carried(const std::map<std::string, int>& items, const Json& about) {      // a arma que ele pegou no jogo entra na mao; a que ele nao tem mais, sai
		for (const auto& c : data->carry) {
			const auto have = items.find(c.first); const bool has = have != items.end() && have->second > 0, listed = holds(order, c.second);
			if (has && !listed && !holds(spent, c.second)) { order.push_back(c.second); strength[c.second] = about[c.first]["damage"].num(25) / 25; if (state == "free") equip(c.second); }
			else if (!has && listed && !holds(data->own, c.second)) { order.erase(std::find(order.begin(), order.end(), c.second)); if (heldName() == c.second) held = nullptr; }
		}
	}
	void stand() { state = "free"; then.clear(); stamina = R("stamina.full"); crouched = false; }

	// ---- pedidos ----
	bool start(const std::string& name, const char* what, const std::string& next = "") { const Clip* c = clip(name); if (!c) return false; state = what; act = c->name; t = 0; span = std::max(c->time, 0.05); gone = V3(); then = next; already.clear(); queued.clear(); serial++; return true; }
	bool attack(bool heavy = false, Body* at = nullptr) {
		if (at) foe = at;
		const Clip* c = clip(act);
		if (can("combo") && c && c->strikes) { if (t > c->hit.from * R("hit.combo")) queued = heavy ? "heavy" : "light"; return false; }      // combo: guarda o pedido ate o golpe poder virar o proximo
		if (!can("attack") || ranged()) return false;
		return swing(!body->onFloor && air > 0.05 && !held && clip(data->style.air) ? data->style.air : choice(heavy, nullptr));
	}
	std::string choice(bool heavy, const Clip* from) {
		std::vector<std::string> list = heavy ? data->style.heavy : data->style.light; if (held && !held->attacks.empty()) { list = held->attacks; if (heavy || list.size() < 2) list = {list.back()}; else list.pop_back(); }
		if (list.empty()) return "";
		if (!from) return heavy || arena->dice.next() < 0.7 ? list[0] : arena->dice.pick(list);
		std::vector<std::string> next, both; for (const std::string& n : from->hit.next) if (clip(n)) { next.push_back(n); if (holds(list, n)) both.push_back(n); }
		if (!both.empty()) return arena->dice.pick(both);
		return !heavy && !next.empty() ? arena->dice.pick(next) : heavy ? list[0] : "";
	}
	bool swing(const std::string& name) { const Clip* c = clip(name); if (!c || !c->strikes || stamina < c->hit.cost * R("stamina.attack_least")) return false; stamina = std::max(0.0, stamina - c->hit.cost); rest = R("stamina.attack_rest"); crouched = false; tell("attack"); return start(name, "act"); }
	void block(bool on) { if (on && can("block") && !ranged()) { if (start(held && !held->block.empty() ? held->block : data->style.block, "block")) tell("block"); } else if (!on && state == "block") state = "free"; }
	bool dodge(const V3& dir) {      // dir no mundo; parado, esquiva para tras. Correndo, rola
		const bool moving = len(dir) > 0.1, capoeira = !held && data->style.name == "capoeira" && !data->style.dodge.empty(); const V3 l = local(dir); if (!can("dodge") || stamina < R("stamina.dodge_least") || !body->onFloor) return false;
		std::string name = "dodge_back";
		if (moving && (std::hypot(body->vel.x, body->vel.z) > R("dodge.roll_speed") || l.z < -0.6 || (held && l.z < 0))) { body->yaw = yawOf(dir); name = "roll"; }
		else if (moving && std::abs(l.x) > 0.5) name = capoeira ? arena->dice.pick(data->style.dodge) : l.x < 0 ? "dodge_left" : "dodge_right";
		else if (capoeira) name = arena->dice.pick(data->style.dodge);
		if (!clip(name)) return false;
		stamina -= R(name == "roll" ? "stamina.roll" : "stamina.dodge"); rest = R("stamina.dodge_rest"); crouched = false; tell("dodge"); return start(name, "act");
	}
	void crouch(bool on) { crouched = on && clip("crouch") && can("crouch"); }
	bool equip(const std::string& what) {      // "" = guardar
		if (!can("equip") || what == heldName() || (!what.empty() && !arms.count(what))) return false;
		tell("equip");
		if (held) { if (start(held->sheathe, "act", "equip:" + what)) return true; held = nullptr; return what.empty() ? true : equip(what); }
		held = arms.at(what); loaded = held->kind == "crossbow"; start(held->draw, "act"); return true;
	}
	void nextWeapon() { if (order.empty()) return; const auto i = std::find(order.begin(), order.end(), heldName()); const size_t k = i == order.end() ? 0 : (size_t)(i - order.begin()) + 1; equip(k < order.size() ? order[k] : ""); }
	void aim(bool on, const V3& at) {      // segurar para mirar; a corda ou o virote vem antes, se faltar
		goal = at; aimed = true; if (!ranged()) return;
		if (on && can("aim")) { if (held->kind == "crossbow") start(loaded ? held->aim : held->nock, "aim"); else if (!start(held->nock, "aim")) start(held->aim, "aim"); }
		else if (!on && state == "aim" && act != held->nock) start(held->cancel, "act");
		else if (!on && state == "aim" && held->kind == "bow") state = "free";
	}
	bool ready() const { return state == "aim" && held && act == held->hold; }
	bool shoot() { if (!ready()) return false; tell("shoot"); loaded = false; return start(held->shoot, "act"); }
	bool hurl() { if (!can("throw") || !held || held->hurl.empty()) return false; tell("shoot"); return start(held->hurl, "act"); }      // arremessa a faca ou a lanca que esta na mao

	// ---- apanhar: devolve o dano que passou. from: direcao do golpe, no mundo ----
	double take(double amount, const V3& from, const Impact& hit, Life* who) {
		const Clip* c = clip(act); if (state == "dead" || state == "down") return 0;
		if (state == "act" && c && (c->group == "dodge" || c->group == "floor") && t > R("dodge.from") && t < span * R("dodge.to")) return 0;      // no meio da esquiva
		lastHit = clock; const bool facing = -dot(ahead(), from) > R("hit.front");
		if (state == "block" && facing) {
			const double keep = (held && held->guard > 0 ? held->guard : R("block.guard")) * (hit.level == "low" ? R("block.low") : 1);
			if (t < R("block.parry") && who) { who->stun("guard_break", R("block.parried")); return 0; }      // aparou na hora certa
			stamina -= amount * R("stamina.block"); rest = R("stamina.block_rest"); body->pushed = body->pushed + from * (hit.push * R("block.push"));
			if (hit.effect == "break" || stamina <= 0) { stamina = std::max(stamina, 0.0); stun("guard_break", R("block.broken")); }
			return amount * (1 - keep);
		}
		body->pushed = body->pushed + from * hit.push;
		if ((hit.effect == "knockdown" || hit.effect == "trip") && clip("knockdown")) { tell("down"); if (facing) body->yaw = std::atan2(from.x, from.z); start("knockdown", "down", "get_up"); return amount; }
		if (hit.effect == "slow") slow = R("slow.time");
		if (hit.effect == "launch") body->vel.y = R("launch");
		if (!(state == "act" && c && c->strikes && amount < R("hit.light") && t < c->hit.from)) stun(hit.level == "low" ? "hit_leg" : hit.level == "mid" ? "hit_body" : "hit_head", hit.stun);      // golpe leve nao corta um golpe que ja vem
		return amount;
	}
	void stun(const std::string& name, double time) { tell("stunned"); if (start(clip(name) ? name : "hit_head", "stun")) span = std::max(span, time); }
	void die() { if (state == "dead") return; if (state == "down") state = "dead"; else start("die", "dead"); }

	// ---- cada passo da fisica ---- dir, speed: o que quem manda pediu, trocado pelo que o corpo deve fazer; devolve se pode virar sozinho
	bool tick(V3& dir, double& speed, double dt) {
		clock += dt; rest -= dt; slow -= dt; if (rest <= 0) stamina = std::min(R("stamina.full"), stamina + R("stamina.back") * dt);
		air = body->onFloor ? 0 : air + dt;
		if (state != "free") {
			double before = t; const Clip* c = clip(act); t += dt;
			if (c->loop && t >= span) { t = std::fmod(t, span); before = std::min(before, t); }
			if (c->strikes && state == "act") { blade(before, std::min(t, span), c->hit); if (!queued.empty() && t >= c->hit.cancel) { const std::string next = choice(queued == "heavy", c); queued.clear(); if (!next.empty() && swing(next)) before = 0; } }
			if (c->event >= 0 && act == c->name && before < c->event && t >= c->event) event(*c);
			if (state == "act" && foe && c->strikes && t < c->hit.from) body->face(body->pos + spin(foe->pos - body->pos, -slant(c->hit)), dt * 2.5);      // vira para quem vai acertar
			if (t >= span && !clip(act)->loop) done();
		}
		shownAmmo = hasAmmo(); const Rules::State& s = now();
		if (s.travels) { dir = root(dt); speed = 1; } else if (s.slows) speed = std::min(speed, s.speed);
		if (state == "aim" && aimed) body->face(goal, dt * 3);
		if (crouched && state == "free") speed = std::min(speed, clip("crouch_walk") ? clip("crouch_walk")->speed : R("move.crouch"));
		if (slow > 0 && state == "free") speed *= R("slow.speed");
		return s.turns;
	}
	V3 muzzle() const { return body->pos + spin(V3(-0.05, data->tall * (ranged() ? 0.86 : 0.95), -0.45), body->yaw); }
	void hurt(Life* o, double power, const V3& way, const Impact& hit) { const double passed = o->take(power, way, hit, this); if (passed > 0) { arena->struck(this, o, passed); o->body->wound(passed); } }

	Pose pose() const {      // que animacao mostrar
		Pose p; const double v = std::hypot(body->vel.x, body->vel.z); const V3 l = local(V3(body->vel.x, 0, body->vel.z));
		if (busy()) { p.clip = act; p.at = t; p.serial = serial; return p; }
		if (state == "block" || state == "aim") { p.clip = act; p.at = std::min(t, span); p.serial = serial; if (v >= 0.25) p.lower = std::abs(l.z) > std::abs(l.x) ? l.z < 0 ? "walk" : "walk_back" : l.x < 0 ? "walk_left" : "walk_right"; return p; }
		const bool war = fighting(); std::string want;
		if (air > 0.22 && clip("fall")) want = body->vel.y < 1.5 ? "fall" : "jump";
		else if (crouched) want = v < 0.2 ? "crouch" : "crouch_walk";
		else if (v < 0.2) want = held ? held->ready : war ? data->style.stance : "idle";
		else if (v < 2.6) want = war && l.z > 0.3 ? "walk_back" : war && std::abs(l.x) > std::abs(l.z) * 1.4 ? (l.x < 0 ? "walk_left" : "walk_right") : held ? (held->walk.empty() ? "walk" : held->walk) : war && clip("guard_walk") && v < 1.6 ? "guard_walk" : "walk";
		else want = v > 4.6 && clip("sprint") ? "sprint" : "run";
		const Clip* c = clip(want); p.clip = c ? want : "idle"; if (c && c->speed > 0) p.speed = clampd(v / c->speed, 0.5, 1.7);      // o passo acompanha o chao: o pe nao patina
		return p;
	}
	bool fighting() const { return (lastHit > 0 && clock - lastHit < 5) || (foe && dist(foe->pos, body->pos) < 5); }

	// ---- o inimigo que luta sozinho ---- chega na distancia da arma, cerca, bate em combo, defende o que ve vindo, recua sem folego e atira de longe
	V3 fight(Body* who, double gap, double& speed, double dt, const V3& along) {
		Life* o = who->life; const V3 still; foe = who; brain -= dt; V3 to = who->pos - body->pos; to.y = 0; const V3 front = norm(to); const double full = speed; speed = 0; Dice& d = arena->dice;
		if (state == "block" && brain <= 0) block(false);
		if (state != "free" && state != "aim") return still;
		if (!held && !order.empty() && gap < 25) { equip(order[0]); return still; }
		if (ranged()) return snipe(who, gap, full, speed, along, front);
		const double far = std::max(reach() * 0.8 + 0.12, 0.7);      // dois corpos encostados ficam a 0,56: menos que isto nunca chega
		if (held && !held->hurl.empty() && held->shot.on && gap > 4 && gap < 11 && brain <= 0) { brain = 2.5; if (d.next() < 0.25) { goal = who->pos + V3(0, 1.1, 0); aimed = true; hurl(); return still; } }
		if (gap > far + 1.6) { speed = full; return along; }
		body->face(who->pos, dt * 1.6); const Clip* c = o ? o->clip(o->act) : nullptr;
		if (o && o->state == "act" && c && c->strikes && o->t < c->hit.from && plan != o->act) {      // ve o golpe vindo, uma vez por golpe
			plan = o->act; const double r = d.next(); const V3 x = axisX(body->yaw);
			if (r < 0.3) { brain = 0.55; block(true); return still; }
			if (r < 0.45 && dodge(d.pick(std::vector<V3>{x, x * -1, axisZ(body->yaw)}))) return still;
		} else if (o && o->state != "act") plan.clear();
		if (stamina < 25) { speed = 1.2; return front * -1; }
		if (gap > far) { speed = std::min(full, 1.9); return front; }
		if (brain <= 0 && crowd()) brain = 0.3;      // um de cada vez: os outros cercam
		if (brain <= 0) { brain = d.range(0.7, 1.5); if (attack(d.next() < 0.25, who) && d.next() < 0.55) again(); return still; }
		speed = 0.8; return cross(front, V3(0, 1, 0)) * ((long)std::floor(clock * 0.4) % 2 == 0 ? 1 : -1);
	}

private:
	void tell(const char* w) { if (said) said(w); }
	double slant(const Blow& h) const { V3 far = h.b.empty() ? V3(0, 0, 1) : h.b[0]; for (const V3& p : h.b) if (p.z > far.z) far = p; return clampd(std::atan2(far.x, far.z), -0.45, 0.45); }      // um corte passa de lado: para onde ele alcanca mais longe e que tem de apontar para o alvo
	V3 root(double dt) {      // o deslocamento do proprio movimento, e um passo a mais para alcancar o alvo
		const Clip* c = clip(act); V3 v; if (!c) return v;
		if (!c->travel.empty()) { const V3 to = sample(c->travel, t / span) * -1; v = spin(to - gone, body->yaw) * (1 / std::max(dt, 0.001)); gone = to; }
		if (c->strikes && state == "act" && t < c->hit.to && foe) {
			V3 d = foe->pos - body->pos; d.y = 0; double ends = 0; if (!c->travel.empty()) ends = len(sample(c->travel, c->hit.to / span)) - len(gone);
			const double gap = len(d) - c->hit.reach * 0.85 - ends; if (gap > 0 && gap < 1) v = v + norm(d) * std::min(gap / std::max(c->hit.to - t, 0.05), R("hit.lunge"));
		}
		return v;
	}
	void done() {
		const std::string next = then; then.clear();
		if (state == "dead") { t = span; return; }
		if (state == "aim") { if (!held) { state = "free"; return; } if (act == held->nock) { if (held->kind != "bow") loaded = true; start(held->aim, "aim"); } else if (act == held->aim) start(held->hold, "aim"); return; }
		if (next == "get_up") { if (start("get_up", "act")) tell("up"); else state = "free"; return; }
		state = "free"; if (!next.compare(0, 6, "equip:")) { held = nullptr; if (next.size() > 6) equip(next.substr(6)); }
	}
	void event(const Clip& c) { if (c.group == "shoot" || c.group == "throw") fire(c.group == "throw"); else if (c.group == "reload") loaded = true; }
	bool hasAmmo() const { const Clip* c = clip(act); if (!held || held->ammo.empty()) return false; if (held->kind == "crossbow") return loaded && !(state == "aim" && act == held->nock && t < std::max(0.0, c->event)); return (state == "act" || state == "aim") && c && c->ammo1 >= 0 && t >= c->ammo0 && t <= c->ammo1; }
	void blade(double t0, double t1, const Blow& h) {      // o caminho da mao, do pe ou da lamina entre dois passos
		const double a = std::max(t0, h.from), b = std::min(t1, h.to), wide = h.to - h.from; if (b <= a) return;
		for (int i = 0; i < 4; i++) {
			const double x = (mixd(a, b, i / 3.0) - h.from) / wide; const V3 p = world(sample(h.a, x)), q = world(sample(h.b, x)); const std::vector<Life*> all = arena->fighters;
			for (Life* o : all) {
				if (o == this || std::find(already.begin(), already.end(), o) != already.end() || !o->alive() || !against(o) || dist(o->body->pos, body->pos) > R("hit.far")) continue;
				V3 s[3]; o->shape(s); double d = 1e9; for (int k = 0; k < 2; k++) { const auto m = segments(p, q, s[k], s[k + 1]); d = std::min(d, dist(m.first, m.second) + (k == 1 && dist(m.second, s[2]) < R("hit.head_near") ? R("hit.head_thin") : 0)); }      // a cabeca e mais fina que o tronco
				if (d >= R("hit.body") + R("hit.edge")) continue;
				already.push_back(o); V3 way = o->body->pos - body->pos; way.y = 0; double power = h.damage * scale * data->power; if (h.part == "weapon" && held) power *= held->damage * strong(held->name);
				Impact hit; hit.level = h.level; hit.effect = h.effect; hit.push = h.push; hit.stun = h.stun; hurt(o, power, norm(way), hit);
			}
		}
	}
	double strong(const std::string& n) const { const auto i = strength.find(n); return i == strength.end() || i->second == 0 ? 1 : i->second; }
	void fire(bool thrown) {
		if (!held || !held->shot.on) return;
		const V3 from = muzzle(); if (foe && !aimed) { goal = foe->pos + V3(0, 1.1, 0); aimed = true; } const V3 to = aimed ? goal : from + ahead() * 20; const std::string n = held->name;
		arena->shots.push_back(std::make_shared<Shot>(this, held->shot, scale * strong(n), from, lob(from, to, held->shot.speed, held->shot.gravity), thrown ? n : held->ammo));
		if (thrown) { spent.push_back(n); arms.erase(n); order.erase(std::remove(order.begin(), order.end(), n), order.end()); held = nullptr; }      // a arma foi embora
	}
	bool crowd() const { for (const Life* n : arena->fighters) if (n != this && n->side == side && n->state == "act") { const Clip* c = n->clip(n->act); if (c && c->strikes) return true; } return false; }
	void again() { const Clip* c = clip(act); if (state == "act" && c && c->strikes) arena->after(c->hit.from * 0.7, [this] { if (state == "act") attack(false); }); }      // o inimigo tambem emenda
	V3 snipe(Body* who, double gap, double full, double& speed, const V3& along, const V3& front) {
		const V3 at = who->pos + V3(0, 1.05, 0); Dice& d = arena->dice; if (gap > 26 || arena->ray(muzzle(), at).on) { aim(false, at); speed = full; return along; }
		goal = at + V3(who->vel.x, 0, who->vel.z) * (gap / std::max(held->shot.speed, 1.0) * 0.7); if (gap < 3 && state == "free") { speed = full * 0.7; return front * -1; }
		aim(true, goal); if (ready() && brain <= 0 && t > 0.35) { const double k = gap * 0.022, x = d.range(-1, 1), y = d.range(-0.4, 0.5), z = d.range(-1, 1); goal = goal + V3(x, y, z) * k; shoot(); brain = d.range(0.8, 1.8); }
		return V3();
	}
};

inline bool Shot::step(double dt, Arena& arena) {
	const Rules& R = arena.rules; age += dt; if (age > R("shot.life")) return false;
	if (!flying) { if (on) { if (std::find(arena.fighters.begin(), arena.fighters.end(), on) == arena.fighters.end()) return false; pos = on->body->pos + spin(at, on->body->yaw); dir = spin(way, on->body->yaw); } return true; }
	if (std::find(arena.fighters.begin(), arena.fighters.end(), owner) == arena.fighters.end()) return false;      // quem atirou ja saiu do lugar
	const V3 from = pos; speed = speed + speed * (-len(speed) * data.drag * dt); speed.y -= data.gravity * dt; const V3 to = from + speed * dt; const Hit wall = arena.ray(from, to); const V3 end = wall.on ? wall.p : to; dir = norm(speed); turn += data.spin * dt;
	const std::vector<Life*> all = arena.fighters;
	for (Life* n : all) {
		if (n == owner || !n->alive() || !owner->against(n)) continue;
		V3 s[3]; n->shape(s);
		for (int k = 0; k < 2; k++) {
			const auto m = segments(from, end, s[k], s[k + 1]); if (dist(m.first, m.second) >= R("hit.body") + R("shot.width")) continue;
			const bool head = dist(m.second, s[2]) < R("shot.head_near"); Impact hit; hit.level = head ? "high" : "mid"; hit.push = R("shot.push"); hit.stun = R("shot.stun");
			flying = false; pos = m.first; on = n; at = spin(m.first - n->body->pos, -n->body->yaw); way = spin(dir, -n->body->yaw); owner->hurt(n, data.damage * power * len(speed) / first * (head ? R("shot.head") : 1), norm(V3(speed.x, 0, speed.z)), hit); return true;
		}
	}
	pos = end; if (wall.on) flying = false;
	return true;
}
}      // namespace kg
