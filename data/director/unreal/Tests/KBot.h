// Joga o jogo de verdade, com a fisica, os caminhos e as regras dele: anda, dirige, fala, luta e escolhe. Serve aos testes.
#pragma once
#include "../Source/Katana/Rules/KGame.h"

namespace kg {
class Bot {
public:
	Game& g; size_t choice; std::vector<V3> way; size_t leg = 0; bool going = false; V3 goal, last; double think = 0, still = 0, back = 0, spent = 0, walked = 0;
	Bot(Game& game, size_t pick) : g(game), choice(pick) {}
	void step(double dt) {
		Player& p = *g.player; if (g.busy) return;
		p.driven = true; p.push = V3(); spent += dt; think -= dt; const double went = dist(p.pos, last); walked += went < 3 ? went : 0; if (!g.lines.empty()) { g.nextLine(); return; }
		if (g.choosing) { g.pick(std::min(choice, g.story.goal()["options"].size() - 1)); return; }
		if (p.car) drive(p, dt);
		else { Npc* f = nullptr; for (Npc* n : g.foes) if (!f || dist(n->pos, p.pos) < dist(f->pos, p.pos)) f = n; p.rival = nullptr; if (g.story.goal()["do"].s == "escape") away(p, f); else if (f && dist(p.pos, f->pos) < 6) fight(p, f); else travel(p, dt); }
		last = p.pos;
	}
private:
	void fight(Player& p, Npc* f) { V3 d = f->pos - p.pos; d.y = 0; going = false; if (p.life && f->life) { p.rival = f; p.push = norm(d); return; } if (p.life) p.life->foe = f; p.attack(); p.fast = true; p.push = len(d) > 1.5 && p.clock >= p.nextHit - 0.15 ? norm(d) : norm(d) * -0.8; }      // bate e recua
	void away(Player& p, Npc* f) {
		if (!f) return;
		if (think <= 0 || leg >= way.size()) { think = 6; double best = -1e9; for (int k = 0; k < 24; k++) { const V3 q = g.ground->point((int)(g.dice.next() * g.ground->n)); const double gain = dist(q, f->pos) - 0.3 * dist(q, p.pos); if (gain > best) { best = gain; goal = q; } } way = g.ground->way(p.pos, goal); leg = 0; }
		p.fast = true; p.push = along(p.pos, 0.6);
	}
	V3 along(const V3& at, double reach) { while (leg < way.size() && flat(way[leg], at) < reach) leg++; if (leg >= way.size()) return V3(); V3 d = way[leg] - at; d.y = 0; return norm(d); }
	void travel(Player& p, double dt) {
		const Target t = g.target(); const Prompt& q = g.prompt; if (!t.on) return;
		const bool mine = (t.what == "door" && q.what == "door") || (t.what == "person" && (q.what == "talk" || q.what == "mission")) || (t.what == "loot" && q.what == "take") || (t.what == "car" && q.what == "car" && q.car->info.id == g.story.goal()["vehicle"].s); if (mine) { g.use(); going = false; return; }
		if (!going || dist(goal, t.pos) > 1 || think <= 0 || leg >= way.size()) { going = true; goal = t.pos; think = 4; way = g.ground->way(p.pos, goal); leg = 0; }
		p.fast = true; p.push = along(p.pos, 0.3); if (len(p.push) == 0) { V3 d = goal - p.pos; d.y = 0; p.push = len(d) > 0.4 ? norm(d) : V3(); }      // no fim da malha: vai reto
		still = dist(p.pos, last) < 0.01 ? still + dt : 0; if (still > 0.8) { p.push = spin(p.push, g.dice.next() < 0.5 ? 1.3 : -1.3); if (still > 1.2) { still = 0; think = 0; } }      // preso numa quina: passo de lado
	}
	void drive(Player& p, double dt) {
		Car& c = *p.car; const Json& s = g.story.goal(); c.gas = c.turn = c.brakes = 0; if (s["do"].s != "drive" || c.info.id != s["vehicle"].s) { c.brakes = 1; if (std::abs(c.speed) < 2) { g.leaveCar(); going = false; } return; }      // nao precisa mais do carro
		const V3 to = s["pos"].vec(); if (!going || dist(goal, to) > 0.01 || think <= 0) { going = true; goal = to; think = 5; way = g.ground->way(c.pos, to, true); leg = 0; }
		const double v = c.speed, far = clampd(std::abs(v) * 0.7, 3, 9); while (leg + 1 < way.size() && flat(way[leg], c.pos) < far) leg++;
		if (way.empty()) return;
		const V3 l = c.local(way[leg]); const double a = std::atan2(-l.x, -l.z); if (back > 0) { back -= dt; c.gas = -0.7; c.turn = -sign(a); return; }
		const double want = clampd(11 - std::abs(a) * 12, 2.5, 11); c.gas = clampd((want - v) * 0.5, 0, 1); c.brakes = clampd((v - want - 1) * 0.4, 0, 1); c.turn = clampd(a * 2.2, -1, 1); still = std::abs(v) < 0.4 ? still + dt : 0; if (still > 1.5 || std::abs(a) > 2) { still = 0; back = 1.3; }
	}
};
}      // namespace kg
