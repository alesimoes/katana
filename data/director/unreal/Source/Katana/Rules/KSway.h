// Pano e cabelo que balancam: as correntes de ossos cape_c_e, skirt_c_e e hair_c_e (coluna, elo) viram pontos com peso, ar, vento e inercia, que nao
// entram no corpo. As mesmas contas estao em scripts/sway.gd (Godot) e js/sway.js (navegador); tools/movetest/sway.mjs, .gd e .cpp as comparam.
// C++ puro, nos eixos do jogo (metros, Y para cima). Os numeros vem de data/rules.json ("sway").
#pragma once
#include "KCore.h"

namespace kg {
struct Q4 { double x = 0, y = 0, z = 0, w = 1; };
inline Q4 operator*(const Q4& a, const Q4& b) { return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; }
inline Q4 inv(const Q4& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Q4 unit(const Q4& q) { const double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return l > 0 ? Q4{q.x / l, q.y / l, q.z / l, q.w / l} : Q4(); }
inline V3 turned(const Q4& q, const V3& v) { const V3 u(q.x, q.y, q.z), t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
inline Q4 arc(const V3& a, const V3& b) {      // o menor giro que leva a direcao a para b
	const double d = dot(a, b);
	if (d < -0.9999) { const V3 n = norm(cross(a, std::abs(a.x) < 0.9 ? V3(1, 0, 0) : V3(0, 1, 0))); return {n.x, n.y, n.z, 0}; }
	const V3 c = cross(a, b);
	return unit(Q4{c.x, c.y, c.z, 1 + d});
}
struct Bone { std::string name; int up = -1; V3 p; Q4 q; };      // lugar e giro no espaco do modelo

class Sway {
public:
	struct Cap { int from, to; double r; std::vector<double> all, above, side; };      // r: o menor; por ponto: ele, o meio do elo acima dele e o meio ate a coluna do lado
	// a roupa de verdade (life.sway): amostras da superficie, cada uma no espaco dos ossos dela, e o que a tranca guarda de um quadro para o outro
	struct Skin { int b; double w; V3 p, n; };
	struct Stop { int from, to; V3 end; std::vector<double> all, mid; };
	struct Then { V3 u; Q4 hq, cq; std::vector<V3> A, B, root, head, body; };
	struct Coat { bool on = false; std::vector<std::vector<Skin>> s; int chest = -1, load = -1; double wide = 0; V3 l0, l1; Q4 twist; std::vector<double> rad, mix; std::vector<V3> rest, up, head, body, p, n, p0; std::vector<Stop> neck; std::vector<std::vector<int>> list; bool known = false; Then last; };
	struct Net {
		Coat coat;
		std::string kind; bool ring = false; int nc = 0, nl = 0, w = 0, up = -1;
		double shape = 0, top = 0, give = 0, calm = 0; V3 mid;
		std::vector<int> bones; std::vector<Q4> turn; std::vector<double> longs, wide; std::vector<Cap> caps;
		std::vector<V3> home, away, p, v, g0, a0, b0;
	};
	std::vector<Net> nets;
	double far = 30; int people = 4;

	bool setup(const std::vector<Bone>& rest, const Json& r, const Json& cloth = Json::none()) {      // rest: a pose de descanso; cloth: life.sway de data/motion/<id>.json
		nets.clear();
		if (!r.has("gravity") || (r.has("on") && !r["on"].yes())) return false;
		gravity = r["gravity"].num(); rate = r["rate"].num(); steps = int(r["steps"].num()); turns = int(r["turns"].num()); air = r["air"].num(); fold = r["fold"].num(); jump = r["jump"].num(); far = r["far"].num(); people = int(r["people"].num());
		const auto at = [&](const std::string& n) { for (size_t i = 0; i < rest.size(); i++) if (rest[i].name == n) return int(i); return -1; };
		for (const char* kind : {"cape", "skirt", "hair"}) {
			Net n; n.kind = kind; n.ring = n.kind == "skirt";
			for (;; n.nc++) { int e = 0; for (int i; (i = at(n.kind + "_" + std::to_string(n.nc) + "_" + std::to_string(e))) >= 0; e++) n.bones.push_back(i); if (!e) break; n.nl = e; }
			if (n.nc < 2 || int(n.bones.size()) != n.nc * n.nl) continue;
			n.up = rest[size_t(n.bones[0])].up;
			if (n.up < 0) continue;
			const Json& own = r[kind]; n.shape = own["shape"].num(); n.top = own["top"].num(); n.give = own["wide"].num(); n.calm = own["calm"].num(); n.w = n.nl + 1;
			const Bone& U = rest[size_t(n.up)]; const Q4 iq = inv(U.q); std::vector<V3> m;
			for (int c = 0; c < n.nc; c++) {
				for (int e = 0; e < n.nl; e++) { const Bone& b = rest[size_t(n.bones[size_t(c * n.nl + e)])]; m.push_back(b.p); n.turn.push_back(iq * b.q); }
				const Bone& z = rest[size_t(n.bones[size_t(c * n.nl + n.nl - 1)])];
				m.push_back(z.p + turned(z.q, V3(0, 1, 0)) * (n.nl > 1 ? dist(m[m.size() - 1], m[m.size() - 2]) : 0.2));
			}
			const int N = int(m.size());
			for (int i = 0; i < N; i++) { n.home.push_back(turned(iq, m[size_t(i)] - U.p)); n.longs.push_back(i % n.w < n.nl ? dist(m[size_t(i)], m[size_t(i + 1)]) : 0); n.wide.push_back(dist(m[size_t(i)], m[size_t((i + n.w) % N)])); }
			n.v.assign(size_t(N), V3());
			if (n.ring) {
				V3 c0; for (int c = 0; c < n.nc; c++) c0 = c0 + m[size_t(c * n.w)] * (1.0 / n.nc);
				n.mid = turned(iq, c0 - U.p);
				for (int c = 0; c < n.nc; c++) { const V3 d = m[size_t(c * n.w + n.nl)] - c0; n.away.push_back(turned(iq, norm(V3(d.x, 0, d.z)))); }
			}
			for (const Want& b : body(n.kind)) {
				const int i = at(b.from), j = at(b.to);
				if (i < 0 || j < 0) continue;
				Cap k{i, j, b.r, {}, {}, {}}; const auto fit = [&](const V3& p) { return std::min(b.r, 0.97 * len(off(p, rest[size_t(i)].p, rest[size_t(j)].p))); };
				for (int q = 0; q < N; q++) {
					const V3& p = m[size_t(q)]; k.all.push_back(fit(p)); k.above.push_back(q % n.w ? fit((p + m[size_t(q - 1)]) * 0.5) : 0); k.side.push_back(fit((p + m[size_t((q + n.w) % N)]) * 0.5));
					if (q % n.w) k.r = std::min(k.r, k.all.back());
				}
				n.caps.push_back(std::move(k));
			}
			if (n.kind == "hair" && cloth.yes() && r.has("braid")) dress(n, cloth, r["braid"], rest, m);
			nets.push_back(std::move(n));
		}
		return !nets.empty();
	}
	void forget() { known = false; }      // longe ou escondido: na volta comeca da animacao

	// pose: a de agora, no espaco do modelo, e por onde o resultado sai; at, turn: onde o modelo esta no mundo; wind em metros por segundo; floor: altura do chao
	void step(double dt, std::vector<Bone>& pose, const V3& at, const Q4& turn, const V3& wind, double floor) {
		if (!(dt > 0)) return;
		const int S = std::max(1, std::min(steps, int(std::ceil(dt * rate - 1e-6))));
		const double h = std::min(dt, 0.05) / S, k = 1 / (1 + h * air);
		const auto world = [&](const V3& p) { return at + turned(turn, p); };
		const bool first = !known, skip = known && dist(at, last) > jump;      // trocou de lugar: o pano vai junto
		const V3 moved = at - last, push(wind.x * air, wind.y * air - gravity, wind.z * air);
		last = at; known = true;
		for (Net& n : nets) {
			if (n.coat.on) { braid(n, dt, pose, at, turn, wind, floor, first, skip, moved); continue; }
			const size_t N = n.home.size(), W = size_t(n.w), C = n.caps.size();
			const Q4 uq = turn * pose[size_t(n.up)].q; const V3 ua = world(pose[size_t(n.up)].p);
			std::vector<V3> g1, a1, b1, was(N), A(C), B(C);
			for (const V3& p : n.home) g1.push_back(ua + turned(uq, p));
			for (const Cap& c : n.caps) { a1.push_back(world(pose[size_t(c.from)].p)); b1.push_back(world(pose[size_t(c.to)].p)); }
			if (first) {      // comeca de onde a animacao o deixou
				n.p.clear(); n.v.assign(N, V3());
				for (int c = 0; c < n.nc; c++) for (int e = 0; e < n.nl; e++) { const Bone& b = pose[size_t(n.bones[size_t(c * n.nl + e)])]; n.p.push_back(world(b.p)); if (e == n.nl - 1) n.p.push_back(world(b.p) + turned(turn * b.q, V3(0, 1, 0)) * n.longs[size_t(c * n.w + e)]); }
			}
			if (skip) for (V3& p : n.p) p = p + moved;
			if (first || skip) { n.g0 = g1; n.a0 = a1; n.b0 = b1; }
			const V3 mid = ua + turned(uq, n.mid); std::vector<V3> away;
			for (const V3& d : n.away) { const V3 w = turned(uq, d); away.push_back(norm(V3(w.x, 0, w.z))); }
			for (int s = 1; s <= S; s++) {
				const double t = double(s) / S;
				for (size_t i = 0; i < C; i++) { A[i] = n.a0[i] + (a1[i] - n.a0[i]) * t; B[i] = n.b0[i] + (b1[i] - n.b0[i]) * t; }
				for (size_t i = 0; i < N; i++) {
					const V3 goal = n.g0[i] + (g1[i] - n.g0[i]) * t, q = n.p[i];
					if (i % W == 0) { n.p[i] = was[i] = goal; continue; }
					const V3 whole = (g1[i] - n.g0[i]) * (1 / (h * S)), f = (n.v[i] + (push + (goal - q) * n.shape) * h) * k - whole; const double l = len(f);
					n.v[i] = whole + (l > n.top ? f * (n.top / l) : f);      // a batida da perna nao vira estilingue
					was[i] = q; n.p[i] = q + n.v[i] * h;
				}
				for (int it = 0; it < turns; it++) {
					width(n);
					for (size_t i = 0; i < N; i++) if (i % W > 1) {      // nem dobra ao meio: presa pela roda da barra, a saia ficaria de pe
						const V3 d = n.p[i] - n.p[i - 2]; const double l = std::max(len(d), 1e-6), lo = fold * (n.longs[i - 2] + n.longs[i - 1]); if (l < lo) n.p[i] = n.p[i] + d * ((lo - l) / l);
					}
					if (n.ring) legs(n, A, B, mid, away); else out(n, A, B);
					for (size_t i = 0; i < N; i++) if (i % W) { const V3 d = n.p[i] - n.p[i - 1]; n.p[i] = n.p[i - 1] + d * (n.longs[i - 1] / std::max(len(d), 1e-6)); n.p[i].y = std::max(n.p[i].y, floor + 0.012); }
				}
				for (size_t i = 0; i < N; i++) if (i % W) n.v[i] = (n.p[i] - was[i]) * (1 / h);
				for (int c = 0; c + (n.ring ? 0 : 1) < n.nc; c++) for (int e = 1; e <= n.nl; e++) {      // o pano se freia por dentro: vizinhos andam juntos
					const size_t i = size_t(c) * W + size_t(e), j = (i + W) % N; const V3 d = (n.v[j] - n.v[i]) * std::min(0.5, n.calm * h); n.v[i] = n.v[i] + d; n.v[j] = n.v[j] - d;
				}
			}
			n.g0 = g1; n.a0 = a1; n.b0 = b1;
			write(n, pose, at, turn);
		}
	}
	static V3 wind(double time, double force) {      // rajadas que vao e voltam
		const double g = force * (0.55 + 0.3 * std::sin(time * 0.9) + 0.25 * std::sin(time * 2.3 + 1.1) + 0.12 * std::sin(time * 5.7)), a = 0.7 + 0.35 * std::sin(time * 0.21);
		return V3(g * std::sin(a), 0, g * std::cos(a));
	}

private:
	struct Want { const char *from, *to; double r; };
	double gravity = 9.8, rate = 120, air = 1.8, jump = 1.5, fold = 0.7; int steps = 4, turns = 3;
	bool known = false; V3 last; double stiff = 600, tail = 250, slow = 5, most = 2, slide = 4.5; int rounds = 6;
	void dress(Net& n, const Json& k, const Json& own, const std::vector<Bone>& rest, const std::vector<V3>& m) {
		Coat& c = n.coat; const size_t N = m.size(), W = size_t(n.w), nl = size_t(n.nl);
		const auto at = [&](const std::string& s) { for (size_t i = 0; i < rest.size(); i++) if (rest[i].name == s) return int(i); return -1; };
		const auto in = [&](int b, const V3& p) { return turned(inv(rest[size_t(b)].q), p - rest[size_t(b)].p); };
		std::vector<int> bone; for (const Json& b : k["bones"].a) { bone.push_back(at(b.s)); if (bone.back() < 0) return; }
		c.chest = at(k["chest"].s); if (c.chest < 0 || k["rad"].size() != N) return;
		stiff = own["shape"].num(); tail = own["tail"].num(); slow = own["calm"].num(); most = own["top"].num(); slide = own["slide"].num(); rounds = int(own["turns"].num());
		const std::vector<Json>& a = k["at"].a; const Q4 cq = inv(rest[size_t(c.chest)].q), hq = inv(rest[size_t(n.up)].q);
		for (size_t i = 0; i + 12 <= a.size(); i += 12) {
			const V3 p = V3(a[i].n, a[i + 1].n, a[i + 2].n) * 1e-4, d = V3(a[i + 3].n, a[i + 4].n, a[i + 5].n) * 1e-3; const double sum = a[i + 7].n + a[i + 9].n + a[i + 11].n; std::vector<Skin> j;
			for (size_t e = 6; e < 12; e += 2) if (a[i + e + 1].n > 0) { const size_t z = size_t(a[i + e].n); if (z >= bone.size()) return; const int b = bone[z]; j.push_back({b, a[i + e + 1].n / sum, in(b, p), turned(inv(rest[size_t(b)].q), d)}); }
			c.s.push_back(j);
		}
		c.rest = m; c.twist = inv(hq * rest[size_t(c.chest)].q); c.list.resize(N);
		for (size_t i = 0; i < N; i++) {
			const size_t e = i % W; c.rad.push_back(k["rad"].at(i).num()); c.up.push_back(turned(cq, V3(k["up"].at(3 * i).num(), k["up"].at(3 * i + 1).num(), k["up"].at(3 * i + 2).num())));
			double z = clampd((double(e) + 0.5) / (0.67 * double(nl)), 0, 1); z *= z * (3 - 2 * z); const V3 d = e < nl ? m[i + 1] - m[i] : V3(); c.mix.push_back(e < nl ? z * k["on"].at(i + 1).num() : 0); c.head.push_back(turned(hq, d)); c.body.push_back(turned(cq, d));
		}
		const int nk = at("neck_1"), hd = at("head");
		if (nk >= 0 && hd >= 0) {      // pescoco e cabeca: cada no, e o meio de cada elo, para na capsula, ou onde ja estava no descanso
			const V3 K = rest[size_t(nk)].p, H = rest[size_t(hd)].p; const double h = dist(H, K) / 0.14; const V3 T = H + V3(0, 0.1 * h, 0.02 * h);
			for (int z = 0; z < 2; z++) {
				const V3 A = z ? H : K, B = z ? T : H; const double r = (z ? 0.115 : 0.1) * h; Stop s{z ? hd : nk, hd, z ? in(hd, T) : V3(), {}, {}};
				for (size_t q = 0; q < N; q++) { s.all.push_back(std::min(r, 0.97 * len(off(m[q], A, B)))); s.mid.push_back(q % W ? std::min(r, 0.97 * len(off((m[q] + m[q - 1]) * 0.5, A, B))) : 0); }
				c.neck.push_back(std::move(s));
			}
		}
		if (k["load"].size() == 7 && (c.load = at(k["load_bone"].s)) >= 0) { c.l0 = in(c.load, k["load"].vec()); c.l1 = in(c.load, V3(k["load"].at(3).num(), k["load"].at(4).num(), k["load"].at(5).num())); c.wide = k["load"].at(6).num(); }
		c.on = true;
	}
	// a tranca com a roupa: cada coluna e uma corda grossa, sem ligacao com a outra. As mesmas regras do balanco gravado (motion/swing.c), com menos passos
	void braid(Net& n, double dt, std::vector<Bone>& pose, const V3& at, const Q4& turn, const V3& wind, double floor, bool first, bool skip, const V3& moved) {
		Coat& c = n.coat; const size_t N = n.home.size(), W = size_t(n.w), nl = size_t(n.nl); const int S = std::max(1, std::min(steps, int(std::ceil(dt * rate - 1e-6)))); const double h = std::min(dt, 0.05) / S;
		const auto world = [&](const V3& p) { return at + turned(turn, p); };
		const auto put = [&](int b, const V3& p) { return world(pose[size_t(b)].p + turned(pose[size_t(b)].q, p)); };
		const auto blend = [](const V3& a, const V3& b, double t) { return a + (b - a) * t; };
		const Bone U = pose[size_t(n.up)]; Then now; now.u = world(U.p); now.hq = turn * U.q; now.cq = turn * pose[size_t(c.chest)].q;
		for (const Stop& k : c.neck) { now.A.push_back(put(k.from, V3())); now.B.push_back(put(k.to, k.end)); }
		if (c.load >= 0) { now.A.push_back(put(c.load, c.l0)); now.B.push_back(put(c.load, c.l1)); }
		for (int q = 0; q < n.nc; q++) now.root.push_back(now.u + turned(now.hq, n.home[size_t(q) * W]));
		std::vector<V3> side; for (size_t i = 0; i < N; i++) { now.head.push_back(turned(now.hq, c.head[i])); now.body.push_back(turned(now.cq, c.body[i])); side.push_back(turned(now.cq, c.up[i])); }
		c.p.resize(c.s.size()); c.n.resize(c.s.size());
		for (size_t i = 0; i < c.s.size(); i++) { V3 p, d; for (const Skin& x : c.s[i]) { const Bone& b = pose[size_t(x.b)]; p = p + (b.p + turned(b.q, x.p)) * x.w; d = d + turned(b.q, x.n) * x.w; } c.p[i] = world(p); c.n[i] = turned(turn, norm(d)); }
		if (first) {
			n.p.clear(); n.v.assign(N, V3());
			for (int q = 0; q < n.nc; q++) for (int e = 0; e < n.nl; e++) { const Bone& b = pose[size_t(n.bones[size_t(q * n.nl + e)])]; n.p.push_back(world(b.p)); if (e == n.nl - 1) n.p.push_back(world(b.p) + turned(turn * b.q, V3(0, 1, 0)) * n.longs[size_t(q * n.w + e)]); }
		} else if (skip) for (V3& p : n.p) p = p + moved;
		if (first || skip || !c.known) { c.last = now; c.p0 = c.p; c.known = true; }
		const Then& was0 = c.last; std::vector<V3>& p = n.p; const V3 ride = now.u - was0.u, bv = ride * (1 / (h * S));
		// quanto a cabeca esta virada em relacao ao peito, desde o descanso: a raiz da tranca dobra mais
		const Q4 tw = inv(U.q) * pose[size_t(c.chest)].q * c.twist; const double yaw = 2 * std::acos(clampd(std::abs(tw.w), 0, 1)) * 180 / KPi; std::vector<double> co, si;
		for (size_t e = 0; e < nl; e++) { const double a = std::min(e == 0 ? 40 + 1.3 * yaw : e == 1 ? 50 + 1.2 * yaw : 70.0, 105.0) * KPi / 180; co.push_back(std::cos(a)); si.push_back(std::sin(a)); }
		for (size_t i = 0; i < N; i++) if (i % W < nl) { const V3 m = (p[i] + p[i + 1]) * 0.5 + ride; const double r = 0.1 + n.longs[i] / 2; c.list[i].clear(); for (size_t k = 0; k < c.p.size(); k++) { const V3 d = c.p[k] - m; if (dot(d, d) < r * r) c.list[i].push_back(int(k)); } }      // a roupa perto de cada elo, uma vez por quadro
		struct Hit { size_t i; double x, d, r; V3 q, u; };
		std::vector<V3> goal(N), was(N), sp(c.p.size()), A(now.A.size()), B(now.B.size());
		for (int s = 1; s <= S; s++) {
			const double t = double(s) / S; std::vector<Hit> hits; std::vector<V3> hit(N);
			for (size_t i = 0; i < A.size(); i++) { A[i] = blend(was0.A[i], now.A[i], t); B[i] = blend(was0.B[i], now.B[i], t); }
			for (size_t i = 0; i < sp.size(); i++) sp[i] = blend(c.p0[i], c.p[i], t);
			for (size_t i = 0; i < N; i++) {
				const size_t e = i % W; if (!e) { goal[i] = was[i] = p[i] = blend(was0.root[i / W], now.root[i / W], t); continue; }
				const size_t k = i - 1; goal[i] = goal[k] + norm(blend(blend(was0.head[k], now.head[k], t), blend(was0.body[k], now.body[k], t), c.mix[k])) * n.longs[k];
				const double pull = stiff - (stiff - tail) * double(e - 1) / double(nl); was[i] = p[i];
				p[i] = blend(p[i] + (n.v[i] + ((bv - n.v[i]) * slow + (wind - n.v[i]) * air - V3(0, gravity, 0)) * h) * h, goal[i], pull * h * h);
			}
			for (size_t i = 0; i < N; i++) if (i % W < nl) for (const double x : {0.5, 1.0}) { const V3 q = blend(p[i], p[i + 1], x); V3 u; double d; if (face(c, sp, c.list[i], q, blend(side[i], side[i + 1], x), u, d)) hits.push_back({i, x, d, c.rad[i] * (1 - x) + c.rad[i + 1] * x, q, u}); }      // o plano da roupa em cada ponto testado, uma vez por passo
			for (int it = 0; it < rounds; it++) {
				for (size_t i = 0; i < N; i++) if (i % W < nl) { const V3 d = p[i + 1] - p[i]; const double l = std::max(len(d), 1e-6), x = (l - n.longs[i]) / l; if (i % W) { p[i] = p[i] + d * (0.35 * x); p[i + 1] = p[i + 1] - d * (0.65 * x); } else p[i + 1] = p[i + 1] - d * x; }
				for (size_t i = 0; i < N; i++) if (i % W) { if (c.load >= 0) { const V3 d = off(p[i], A.back(), B.back()); const double l = len(d); if (l < c.wide && l > 1e-6) p[i] = p[i] + d * ((c.wide - l) / l); } p[i].y = std::max(p[i].y, floor + 0.012); }
				for (size_t i = 0; i < N; i++) if (i % W + 2 <= nl) { const double lo = std::min(0.93 * (n.longs[i] + n.longs[i + 1]), 0.97 * dist(c.rest[i + 2], c.rest[i])); const V3 d = p[i + 2] - p[i]; const double l = std::max(len(d), 1e-6), x = (lo - l) / l; if (x > 0) { if (i % W) p[i] = p[i] - d * (0.25 * x); p[i + 2] = p[i + 2] + d * ((i % W ? 0.45 : 0.7) * x); } }      // e grossa: nao dobra ao meio
				for (size_t i = 0; i < N; i++) if (i % W < nl) { const size_t e = i % W; const V3 g = norm(goal[i + 1] - goal[i]), d = p[i + 1] - p[i]; const double l = len(d), x = dot(d, g); if (x >= co[e] * l) continue; const V3 a = d - g * x; const double z = len(a); p[i + 1] = p[i] + (z < 1e-6 ? g : g * co[e] + a * (si[e] / z)) * l; }      // nenhum elo vira mais que o cone em volta do descanso dele
				for (const Hit& o : hits) { const double d = o.d + dot(o.u, blend(p[o.i], p[o.i + 1], o.x) - o.q); if (d >= o.r) continue; const double a = o.i % W ? 1 - o.x : 0, g = std::min(o.r - d, 0.02) / (a * a + o.x * o.x); if (a > 0) { p[o.i] = p[o.i] + o.u * (g * a); hit[o.i] = hit[o.i] + o.u * a; } p[o.i + 1] = p[o.i + 1] + o.u * (g * o.x); hit[o.i + 1] = hit[o.i + 1] + o.u * o.x; }
				for (size_t z = 0; z < c.neck.size(); z++) for (size_t i = 0; i < N; i++) if (i % W) {
					V3 d = off(p[i], A[z], B[z]); double l = len(d), r = c.neck[z].all[i]; if (l < r && l > 1e-6) p[i] = p[i] + d * ((r - l) / l);
					d = off((p[i - 1] + p[i]) * 0.5, A[z], B[z]); l = len(d); r = c.neck[z].mid[i]; if (l < r && l > 1e-6) { d = d * ((r - l) / l); p[i] = p[i] + (i % W > 1 ? d : d * 2); if (i % W > 1) p[i - 1] = p[i - 1] + d; }
				}
			}
			for (size_t i = 0; i < N; i++) if (i % W) { V3 w = (p[i] - was[i]) * (1 / h) - bv; if (len(hit[i]) > 1e-6) { const V3 d = norm(hit[i]); w = (w - d * dot(w, d)) * std::max(0.0, 1 - slide * h); } const double l = len(w); n.v[i] = bv + w * (l > most ? most / l : 1); }      // encosta e escorrega: o empurrao da roupa nao joga a tranca para o alto
		}
		c.last = now; c.p0 = c.p; write(n, pose, at, turn);
	}
	// distancia de q ate a superficie feita pelas amostras perto dele (negativa: dentro) e o lado de fora ali. So conta a roupa virada para `side`, senao a face de dentro da gola joga a tranca na garganta
	static bool face(const Coat& c, const std::vector<V3>& sp, const std::vector<int>& list, const V3& q, const V3& side, V3& u, double& d) {
		const bool any = len(side) > 0.1; double best = 1e9; int at = -1;
		for (const int k : list) { if (any && dot(c.n[size_t(k)], side) < 0.25) continue; const V3 v = q - sp[size_t(k)]; const double l = dot(v, v); if (l < best) { best = l; at = k; } }
		if (at < 0 || best > 0.01) return false;
		const double R = std::max(0.04, 2 * std::sqrt(best)); V3 m; double all = 0; d = 0;
		for (const int k : list) { const V3 v = q - sp[size_t(k)], &o = c.n[size_t(k)]; const double l = dot(v, v) / (R * R); if (l >= 1 || dot(o, c.n[size_t(at)]) < 0.2) continue; const double w = (1 - l) * (1 - l); d += w * dot(v, o); m = m + o * w; all += w; }
		if (!(all > 0) || len(m) <= 1e-6) return false;
		u = norm(m); d /= all; return true;
	}
	static const std::vector<Want>& body(const std::string& kind) {      // capsulas do corpo, com o raio que se quer. Cada ponto do pano para nele, ou onde ja estava na pose de descanso, se era mais perto
		static const std::vector<Want> cape{{"pelvis", "chest", 0.15}, {"chest", "neck_1", 0.13}, {"thigh_L", "shin_L", 0.11}, {"thigh_R", "shin_R", 0.11}, {"shin_L", "foot_L", 0.08}, {"shin_R", "foot_R", 0.08}, {"upper_arm_L", "forearm_L", 0.06}, {"upper_arm_R", "forearm_R", 0.06}};
		static const std::vector<Want> skirt{{"thigh_L", "shin_L", 0.125}, {"thigh_R", "shin_R", 0.125}, {"shin_L", "foot_L", 0.085}, {"shin_R", "foot_R", 0.085}, {"foot_L", "toes_L", 0.07}, {"foot_R", "toes_R", 0.07}};
		static const std::vector<Want> hair{{"neck_1", "head", 0.08}, {"head", "head", 0.12}, {"spine_2", "chest", 0.17}, {"chest", "neck_1", 0.14}, {"upper_arm_L", "forearm_L", 0.055}, {"upper_arm_R", "forearm_R", 0.055}};
		return kind == "cape" ? cape : kind == "skirt" ? skirt : hair;
	}
	static V3 off(const V3& p, const V3& a, const V3& b) { const V3 d = b - a; return p - (a + d * clampd(dot(p - a, d) / std::max(dot(d, d), 1e-9), 0, 1)); }
	static void width(Net& n) {      // o pano dobra, mas nao estica
		const size_t N = n.p.size(), W = size_t(n.w);
		for (int c = 0; c + (n.ring ? 0 : 1) < n.nc; c++) for (int e = 1; e <= n.nl; e++) {
			const size_t i = size_t(c) * W + size_t(e), j = (i + W) % N; const V3 d = n.p[j] - n.p[i];
			const double l = std::max(len(d), 1e-6), hi = n.give * n.wide[i], lo = 0.55 * n.wide[i], x = l > hi ? (l - hi) / l : l < lo ? (l - lo) / l : 0;
			if (x != 0) { n.p[i] = n.p[i] + d * (x * 0.5); n.p[j] = n.p[j] - d * (x * 0.5); }
		}
	}
	// capa e cabelo: cada ponto, e o meio de cada pedaco de pano entre dois, sai pelo lado mais perto
	static void out(Net& n, const std::vector<V3>& A, const std::vector<V3>& B) {
		const size_t W = size_t(n.w); std::vector<V3>& p = n.p;
		for (size_t k = 0; k < A.size(); k++) for (int c = 0; c < n.nc; c++) for (int e = 1; e <= n.nl; e++) {
			const size_t i = size_t(c) * W + size_t(e); double r = n.caps[k].all[i];
			V3 d = off(p[i], A[k], B[k]); double l = len(d);
			if (l < r && l > 1e-6) p[i] = p[i] + d * ((r - l) / l);
			d = off((p[i] + p[i - 1]) * 0.5, A[k], B[k]); l = len(d); r = n.caps[k].above[i];
			if (l < r && l > 1e-6) { d = d * ((r - l) / l); p[i] = p[i] + (e > 1 ? d : d * 2); if (e > 1) p[i - 1] = p[i - 1] + d; }
			if (c + 1 >= n.nc) continue;
			d = off((p[i] + p[i + W]) * 0.5, A[k], B[k]); l = len(d); r = n.caps[k].side[i];
			if (l < r && l > 1e-6) { d = d * ((r - l) / l); p[i] = p[i] + d; p[i + W] = p[i + W] + d; }
		}
	}
	// saia: vista do meio da bacia, cada coluna fica por fora do que ha das pernas no lado dela, na altura do ponto ou acima: passado o joelho, o pano cai reto
	static void legs(Net& n, const std::vector<V3>& A, const std::vector<V3>& B, const V3& mid, const std::vector<V3>& away) {
		const double half = KPi / n.nc, open = 1 / std::cos(half);
		for (size_t k = 0; k < A.size(); k++) for (int s = 0; s < 5; s++) {
			const V3 q = A[k] + (B[k] - A[k]) * (s / 4.0); const double r = n.caps[k].r, x = q.x - mid.x, z = q.z - mid.z, far = std::hypot(x, z);
			for (int c = 0; c < n.nc; c++) {
				const V3 u = away[size_t(c)]; const double f = std::abs(std::atan2(u.x * z - u.z * x, u.x * x + u.z * z)); double need;
				if (far < r) need = u.x * x + u.z * z + r;      // a perna esta sob a bacia
				else if (f < half) need = (far + r) * (1 + (open - 1) * f / half);
				else if (f < 2 * half) need = (far + r) * (open + (0.75 - open) * (f - half) / half);
				else continue;
				for (int e = 1; e <= n.nl; e++) {
					V3& p = n.p[size_t(c * n.w + e)];
					if (q.y + r < p.y - 0.5 * n.longs[size_t(c * n.w + e - 1)]) continue;
					const double on = u.x * (p.x - mid.x) + u.z * (p.z - mid.z);
					if (on >= need) continue;
					if (need - on < 0.35) p = p + u * (need - on);
					else if (f < 2 * half) p = V3(p.x + u.x * 0.35, std::max(p.y, q.y + r), p.z + u.z * 0.35);      // chute: sobe para cima da perna
				}
			}
		}
	}
	// dos pontos para os ossos: cada um gira para o proximo ponto, sem torcer
	static void write(const Net& n, std::vector<Bone>& pose, const V3& at, const Q4& turn) {
		const Q4 back = inv(turn);
		for (int c = 0; c < n.nc; c++) {
			V3 here = turned(back, n.p[size_t(c * n.w)] - at); Q4 hold = pose[size_t(n.up)].q;
			for (int e = 0; e < n.nl; e++) {
				const size_t i = size_t(c * n.w + e), j = size_t(c * n.nl + e); const Q4 base = hold * n.turn[j];
				const V3 way = norm(turned(back, n.p[i + 1] - at) - here); const Q4 q = unit(arc(turned(base, V3(0, 1, 0)), way) * base);
				hold = unit(q * inv(n.turn[j])); pose[size_t(n.bones[j])].p = here; pose[size_t(n.bones[j])].q = q; here = here + way * n.longs[i];
			}
		}
	}
};
}      // namespace kg
