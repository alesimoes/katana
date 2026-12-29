// As regras da luta em C++ (o jogo em Unreal), as mesmas provas de fight.gd (Godot) e fight.mjs (navegador), num chao vazio e sem motor.
//   g++ -std=c++17 -I data/director/unreal/Source/Katana/Rules fight.cpp -o fight && ./fight <pasta data> <quem bate> <quem apanha> [<com arco> <com besta>]
#include "KLife.h"
#include "KWords.h"
#include <cstdio>
#include <fstream>
#include <sstream>
using namespace kg;

static int ok = 0, bad = 0;
static void test(const std::string& what, bool good, double a = 0, double b = 0) { good ? ok++ : bad++; if (good) std::printf("ok   %s\n", what.c_str()); else std::printf("FAIL %s  seen: %g %g\n", what.c_str(), a, b); }
static std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

struct World : Arena { bool walled = false; double wall = 0; Hit ray(const V3& a, const V3& b) const override {      // um chao plano, com uma parede opcional
	Hit h; if (a.y > 0 && b.y <= 0) { h.on = true; h.t = a.y / (a.y - b.y); } else if (walled && (a.z - wall) * (b.z - wall) < 0) { h.on = true; h.t = (wall - a.z) / (b.z - a.z); } h.p = a + (b - a) * h.t; return h; } };
struct Fighter : Body {
	Life mind; double health = 100, pace = 0; V3 want; Arena& arena;
	Fighter(Arena& w, const Motion& m, const V3& at, double y, const char* side) : mind(this, &w, &m), arena(w) { pos = at; yaw = y; tall = m.tall; life = &mind; mind.side = side; }
	void wound(double x) override { health -= x; if (health <= 0 && !down) { down = true; mind.die(); } }
	void walk(double dt) {
		const Rules& R = arena.rules; V3 dir = want; double v = pace, ease = 1 - std::exp(-R("move.ease") * dt); const bool turns = mind.tick(dir, v, dt); if (mind.busy()) ease = 1;
		vel.x = mixd(vel.x, dir.x * v, ease) + pushed.x; vel.z = mixd(vel.z, dir.z * v, ease) + pushed.z; const double p = len(pushed); pushed = p > 0 ? pushed * (std::max(0.0, p - R("move.push_fade") * dt) / p) : V3();
		vel.y -= R("move.gravity") * dt; if (turns && std::hypot(dir.x, dir.z) > 0.1) yaw = mixAngle(yaw, yawOf(dir), 1 - std::exp(-R("move.turn") * dt)); pos = pos + vel * dt; onFloor = pos.y <= 0; if (onFloor) { pos.y = 0; vel.y = 0; }
	}
};
static std::string rulesText; static std::map<std::string, Motion> people;
struct Pair {
	World w; std::unique_ptr<Fighter> a, b;
	Pair(const std::string& x, const std::string& y, double gap) { w.rules.read(rulesText); w.dice = Dice(3); a = std::make_unique<Fighter>(w, people[x], V3(), 0, "player"); b = std::make_unique<Fighter>(w, people[y], V3(0, 0, -gap), KPi, "foe"); wait(0.2); }
	~Pair() { w.shots.clear(); }
	void step() {
		const double dt = 1.0 / 60; w.time += dt; w.runLater();
		for (Fighter* f : {a.get(), b.get()}) f->walk(dt);
		const V3 d = b->pos - a->pos; const double g = std::hypot(d.x, d.z), least = 0.56; if (g > 1e-6 && g < least && !a->down && !b->down) { const V3 u(d.x / g * (least - g) / 2, 0, d.z / g * (least - g) / 2); a->pos = a->pos - u; b->pos = b->pos + u; }
		for (size_t i = 0; i < w.shots.size();) if (w.shots[i]->step(dt, w)) i++; else w.shots.erase(w.shots.begin() + (long)i);
	}
	void wait(double t) { for (int i = 0; i < (int)std::ceil(t * 60); i++) step(); }
	void swing(const std::string& c, Body* foe = nullptr) { Life& l = a->mind; l.foe = foe; l.state = "free"; l.stamina = 100; l.swing(c); wait(l.clip(c)->time + 0.1); }
};

static void hands(const std::string& A, const std::string& B) {
	const std::string punch = "overhand"; const Motion& m = people[A]; const auto near = [&](const std::string& c) { const Clip& k = m.clips.at(c); const double go = k.travel.empty() ? 0 : k.travel.back().z; return std::make_pair(std::max(0.62, k.hit.reach * 0.9 + std::max(0.0, go) * 0.5), k.hit.reach + std::abs(go) + 1.2); };
	for (const auto& c : m.clips) {      // cada golpe acerta quem esta ao alcance e nao acerta quem esta longe
		if (!c.second.strikes || c.first == "attack" || c.second.hit.part == "weapon") continue;
		{ Pair p(A, B, near(c.first).first); p.swing(c.first); test(c.first + " hits at its reach", p.b->health < 100, p.b->health); }
		{ Pair p(A, B, near(c.first).second); p.swing(c.first); test(c.first + " misses from far", p.b->health == 100, p.b->health); }
	}
	const double at = m.clips.at(punch).hit.from; double open = 0, shut = 0;
	{ Pair p(A, B, 0.7); p.swing(punch); open = 100 - p.b->health; }
	{ Pair p(A, B, 0.7); p.b->mind.block(true); p.wait(0.4); p.swing(punch); shut = 100 - p.b->health; test("a block takes most of a punch", shut < open * 0.5 && open > 0, open, shut); }
	{ Pair p(A, B, 0.7); p.b->yaw = 0; p.b->mind.block(true); p.wait(0.4); p.swing(punch); test("a block does not cover the back", 100 - p.b->health > shut + 1, 100 - p.b->health); }
	{ Pair p(A, B, 0.7); p.a->mind.swing(punch); p.wait(at - 0.08); p.b->mind.block(true); p.wait(0.2); test("a block at the last moment turns the blow", p.b->health == 100 && p.a->mind.state == "stun", p.b->health); }
	{ Pair p(A, B, 1); if (p.b->mind.start("cocorinha", "stun")) { p.b->mind.span = 99; p.b->mind.t = 50; p.swing("cross"); test("a punch at the head passes over who is down on his heels", p.b->health == 100, p.b->health); } }
	if (m.clips.count("sweep")) { Pair p(A, B, 0.75); p.swing("sweep"); test("a sweep takes him down", p.b->mind.state == "down" || p.b->mind.act == "get_up"); p.wait(4); test("he gets up", p.b->mind.state == "free"); }
	{ Pair p(A, B, 0.8); p.a->mind.swing(punch); p.wait(at - 0.12); p.b->mind.dodge(V3(0, 0, -1)); p.wait(0.5); test("a dodge in time", p.b->health == 100, p.b->health); }
	{ Pair p(A, B, 0.8); int n = 0; p.a->mind.said = [&](const char* w) { n += !std::strcmp(w, "attack"); }; for (int i = 0; i < 90; i++) { if (i % 8 == 0) p.a->mind.attack(false, p.b.get()); p.step(); } test("a combo: more than one blow without waiting", n >= 2, n); test("blows tire", p.a->mind.stamina < 100, p.a->mind.stamina); }
	{ Pair p(A, B, 0.8); p.b->mind.side = "player"; p.swing(punch); test("the same side is not hurt", p.b->health == 100, p.b->health); }
	for (const std::string& n : m.order) for (const std::string& c : m.arms.at(n).attacks) {      // cada golpe de cada arma, com ela na mao
		Pair p(A, B, 0.62); p.a->mind.equip(n); p.wait(2); p.b->pos = V3(0, 0, -near(c).first); p.wait(0.1); p.swing(c, p.b.get()); test(n + ", " + c, p.a->mind.heldName() == n && p.b->health < 100, p.b->health);
	}
	if (m.arms.count("knife")) { Pair p(A, B, 6); p.a->mind.equip("knife"); p.wait(2); p.a->mind.foe = p.b.get(); p.a->mind.hurl(); p.wait(2); test("a thrown knife hits and leaves the hand", p.b->health < 100 && !p.a->mind.held, p.b->health); }
	{ Pair p(A, B, 3); p.a->mind.order.clear(); p.b->mind.order.clear();
		for (int i = 0; i < 60 * 40; i++) { if (!p.a->down && !p.b->down) for (int k = 0; k < 2; k++) { Fighter &x = k ? *p.b : *p.a, &y = k ? *p.a : *p.b; x.pace = 4; x.want = x.mind.fight(&y, dist(x.pos, y.pos), x.pace, 1.0 / 60, norm(y.pos - x.pos)); } p.step(); }      // os dois lutam sozinhos, de maos vazias, ate um cair
		test("left alone, two people fight until one falls", p.a->down || p.b->down, p.a->health, p.b->health); }
	{ Pair p(A, B, 0.8); p.b->wound(500); p.wait(3); V3 s[3]; p.b->mind.shape(s); test("he falls and stays", p.b->mind.state == "dead" && s[2].y < 0.6, s[2].y); }
}
static void shots(const std::string& A, const std::string& B, const std::string& n) {
	const auto load = [](Pair& p, const V3& at, double most) { double t = 0; while (!p.a->mind.ready() && t < most) { p.a->mind.aim(true, at); t += 1.0 / 60; p.step(); } return t; };
	for (const double far : {6.0, 18.0, 35.0}) {
		Pair p(A, B, far); const V3 at(0, 1.1, -far); p.a->mind.equip(n); p.wait(2); load(p, at, 10); p.a->mind.shoot(); p.wait(0.2 + far / 20); test(n + " hits at " + number(far) + " m", p.b->health < 100, p.b->health); if (far > 7) continue;
		test(n + " is empty after the shot", !p.a->mind.loaded && !p.a->mind.ready()); const double t = load(p, at, 12); test(n + " is ready again after the time of the hands", t < 12 && t > (n == "crossbow" ? 2 : 0.5), t);
	}
	Pair p(A, B, 18); p.a->mind.equip(n); p.wait(2); p.w.walled = true; p.w.wall = -9; load(p, V3(0, 1.1, -18), 10); p.a->mind.shoot(); p.wait(1.5); test("a wall stops the shot of the " + n, p.b->health == 100 && p.w.shots.size() == 1 && !p.w.shots[0]->flying, p.b->health);
}
int main(int argc, char** argv) {
	if (argc < 4) return 2;
	const std::string dir = std::string(argv[1]) + "/"; rulesText = readFile(dir + "rules.json"); for (int i = 2; i < argc; i++) if (!people[argv[i]].read(readFile(dir + "motion/" + argv[i] + ".json"))) { std::printf("cannot read the movements of %s\n", argv[i]); return 1; }
	hands(argv[2], argv[3]); if (argc > 5) { shots(argv[4], argv[3], "bow"); shots(argv[5], argv[3], "crossbow"); }
	std::printf("fight: %d of %d\n", ok, ok + bad); return bad ? 1 : 0;
}
