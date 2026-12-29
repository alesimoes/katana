// O chao de um lugar, do arquivo .ground: colisao com triangulos, raio, e os caminhos por onde da para andar ou dirigir.
#pragma once
#include "KCore.h"

namespace kg {
struct Hit { bool on = false; double t = 1; V3 p; };
struct Obstacle { V3 pos; double yaw = 0; V3 low, high; };      // um veiculo parado: quem anda a pe da a volta

class Ground {
public:
	double cell = 0.5, x0 = 0, z0 = 0, x1 = 0, z1 = 0, minX = 0, minZ = 0, low = 0;
	int w = 0, h = 0, n = 0;
	V3 spawn;
	std::vector<Obstacle> cars;

	bool load(const std::string& b) {      // false = arquivo estragado
		if (b.size() < 64 || b.compare(0, 4, "KGR1")) return false;
		const int64_t tiles = i32(b, 8), floats = i32(b, 12), json = i32(b, 40); n = i32(b, 16); w = i32(b, 32); h = i32(b, 36);
		cell = f32(b, 20); x0 = f32(b, 24); z0 = f32(b, 28); spawn = V3(f32(b, 44), f32(b, 48), f32(b, 52));
		if (tiles < 0 || floats < 0 || json < 0 || n < 0 || w < 1 || h < 1 || cell <= 0) return false;
		size_t at_ = 64 + (size_t)tiles * 4;
		if (at_ + (size_t)floats * 4 + (size_t)n * 25 + (size_t)json > b.size()) return false;
		x1 = x0 + w * cell; z1 = z0 + h * cell;
		take(b, at_, tri, (size_t)floats); take(b, at_, at, (size_t)n); take(b, at_, y, (size_t)n); take(b, at_, link, (size_t)n * 4); at_ += (size_t)json;
		mark.assign(b.begin() + (long)at_, b.begin() + (long)at_ + n);
		index(); low = spawn.y;
		for (int i = 0; i < n; i++) { low = std::min(low, (double)y[(size_t)i]); first[at[(size_t)i]].push_back(i); }
		cost.assign((size_t)n, 0); from.assign((size_t)n, -1); seen.assign((size_t)n, 0); shut.assign((size_t)n, 0);
		return true;
	}
	void plain(double side) {      // um chao liso, para os testes da luta
		const float s = (float)side; tri = {-s, 0, -s, -s, 0, s, s, 0, s, -s, 0, -s, s, 0, s, s, 0, -s}; x0 = z0 = -side; x1 = z1 = side; index();
	}
	void add(const V3& a, const V3& b, const V3& c) { for (const V3& p : {a, b, c}) { tri.push_back((float)p.x); tri.push_back((float)p.y); tri.push_back((float)p.z); } index(); }

	// o chao mais alto na vertical de (x, z) entre bottom e top; least: |y| minimo da normal
	bool floor(double x, double z, double top, double bottom, double& out, double least = 0.6) const {
		if (tri.empty() || x < gx || z < gz || x > gx + gw * Cell || z > gz + gh * Cell) return false;
		const size_t c = (size_t)(cz(z) * gw + cx(x)); bool got = false;
		for (uint32_t e = start[c]; e < start[c + 1]; e++) {
			const uint32_t i = list[e]; if (nrm[i] < least) continue;
			const float* t = &tri[i * 9]; const double ax = t[0], az = t[2], bx = t[3] - ax, bz = t[5] - az, ex = t[6] - ax, ez = t[8] - az, d = bx * ez - bz * ex; if (std::abs(d) < 1e-12) continue;
			const double px = x - ax, pz = z - az, u = (px * ez - pz * ex) / d, v = (bx * pz - bz * px) / d; if (u < -1e-4 || v < -1e-4 || u + v > 1.0002) continue;
			const double yy = t[1] + u * (t[4] - t[1]) + v * (t[7] - t[1]); if (yy <= top && yy >= bottom && (!got || yy > out)) { out = yy; got = true; }
		}
		return got;
	}
	Hit ray(const V3& a, const V3& b) const {      // o primeiro ponto solido de a ate b
		Hit o; if (tri.empty()) return o;
		const V3 d = b - a; const double inf = std::numeric_limits<double>::infinity();
		long x = (long)std::floor((a.x - gx) / Cell), z = (long)std::floor((a.z - gz) / Cell); const long ex = (long)std::floor((b.x - gx) / Cell), ez = (long)std::floor((b.z - gz) / Cell);
		const int sx = (int)sign(d.x), sz = (int)sign(d.z); const double tx = d.x != 0 ? Cell / std::abs(d.x) : inf, tz = d.z != 0 ? Cell / std::abs(d.z) : inf;
		double nx = d.x != 0 ? ((double)(x + (sx > 0 ? 1 : 0)) * Cell + gx - a.x) / d.x : inf, nz = d.z != 0 ? ((double)(z + (sz > 0 ? 1 : 0)) * Cell + gz - a.z) / d.z : inf, best = 1.0000001;
		long steps = std::labs(ex - x) + std::labs(ez - z);
		for (;;) {
			if (x >= 0 && z >= 0 && x < gw && z < gh) {
				const size_t c = (size_t)(z * gw + x);
				for (uint32_t e = start[c]; e < start[c + 1]; e++) {
					const float* t = &tri[list[e] * 9]; const V3 p0(t[0], t[1], t[2]), u = V3(t[3], t[4], t[5]) - p0, v = V3(t[6], t[7], t[8]) - p0, p = cross(d, v); const double k = dot(u, p); if (std::abs(k) < 1e-12) continue;
					const V3 r = a - p0; const double m = dot(r, p) / k; if (m < -1e-5 || m > 1.00001) continue;
					const V3 q = cross(r, u); const double f = dot(d, q) / k; if (f < -1e-5 || m + f > 1.00001) continue;
					const double s = dot(v, q) / k; if (s >= 0 && s < best) best = s;
				}
			}
			if (steps-- <= 0 || best <= std::min(nx, nz)) break;
			if (nx < nz) { x += sx; nx += tx; } else { z += sz; nz += tz; }
		}
		if (best <= 1) { o.on = true; o.t = best; o.p = a + d * best; }
		return o;
	}
	// empurra um corpo (esferas de raio r, de low_ a high_ acima de p) para fora das paredes, so na horizontal; true = tocou
	bool push(V3& p, double r, double low_, double high_) const {
		const int many = std::max(1, (int)std::ceil((high_ - low_) / 0.4)); bool hit = false;
		for (int turn_ = 0; turn_ < 3 && !tri.empty(); turn_++) {
			bool moved = false; const int ax = cx(p.x - r), bx = cx(p.x + r), az = cz(p.z - r), bz = cz(p.z + r);
			for (int zz = az; zz <= bz; zz++) for (int xx = ax; xx <= bx; xx++) {
				const size_t c = (size_t)(zz * gw + xx);
				for (uint32_t e = start[c]; e < start[c + 1]; e++) {
					const uint32_t i = list[e]; if (nrm[i] > 0.62) continue;      // chao e teto: quem cuida e floor()
					const float* t = &tri[i * 9]; const double top = std::max({t[1], t[4], t[7]}), bottom = std::min({t[1], t[4], t[7]}); if (top < p.y + low_ - r || bottom > p.y + high_ + r) continue;
					for (int s = 0; s <= many; s++) {
						const double cy = p.y + low_ + (high_ - low_) * s / many; const V3 q = nearest(t, V3(p.x, cy, p.z)); const double dx = p.x - q.x, dy = cy - q.y, dz = p.z - q.z; if (dx * dx + dy * dy + dz * dz >= r * r) continue;
						const double f = std::hypot(dx, dz); if (f < 1e-6) continue;
						const double want = std::sqrt(std::max(0.0, r * r - dy * dy)) - f; if (want <= 1e-5) continue;
						p.x += dx / f * want; p.z += dz / f * want; moved = hit = true;
					}
				}
			}
			if (!moved) break;
		}
		const double x = clampd(p.x, minX + r, x1 - r), z = clampd(p.z, minZ + r, z1 - r); if (x != p.x || z != p.z) { p.x = x; p.z = z; hit = true; }      // ninguem cai da borda do lugar
		return hit;
	}
	bool blocked(const V3& p, double r, double tall) const { V3 q = p; return push(q, r, 0.5, tall - r) && std::hypot(q.x - p.x, q.z - p.z) > 0.02; }

	// ---- caminhos ----
	V3 point(int i) const { const int c = at[(size_t)i]; return V3(x0 + (c % w + 0.5) * cell, y[(size_t)i], z0 + (c / w + 0.5) * cell); }
	int closest(const V3& p, bool car = false) const {
		const int px = (int)std::floor((p.x - x0) / cell), pz = (int)std::floor((p.z - z0) / cell); int best = -1; double most = std::numeric_limits<double>::infinity();
		for (int r = 0; r <= std::max(w, h); r++) {
			for (int z = pz - r; z <= pz + r; z++) {
				if (z < 0 || z >= h) continue;
				const bool edge = z == pz - r || z == pz + r;
				for (int x = px - r; x <= px + r; x += edge || !r ? 1 : 2 * r) {
					if (x < 0 || x >= w) continue;
					const auto l = first.find(z * w + x); if (l == first.end()) continue;
					for (const int i : l->second) { if (car && !(mark[(size_t)i] & Car)) continue; const double d = dist(point(i), p); if (d < most) { most = d; best = i; } }
				}
			}
			if (best >= 0 && most <= r * cell) break;
		}
		return best;
	}
	V3 snap(const V3& p) const { const int i = closest(p); return i < 0 ? p : point(i); }
	std::vector<V3> way(const V3& a, const V3& b, bool car = false) {      // pontos de a ate b; se nao da para chegar, ate o ponto alcancado mais perto de b
		std::vector<V3> out; const int src = closest(a, car), to = closest(b, car); if (src < 0 || to < 0) return out;
		turn++; const V3 goal = point(to); if (!car) underCars();
		const auto guess = [&](int i) { const V3 q = point(i); return std::hypot(q.x - goal.x, q.z - goal.z); };
		struct Open { double f; int i; double c; }; const auto worse = [](const Open& p, const Open& q) { return p.f > q.f; }; std::vector<Open> heap;
		const auto open = [&](int i, double c, int f) { const size_t k = (size_t)i; if ((seen[k] == turn && cost[k] <= c) || (shut[k] == turn && i != to) || (car && !(mark[k] & Car))) return; seen[k] = turn; cost[k] = c; from[k] = f; heap.push_back({c + guess(i), i, c}); std::push_heap(heap.begin(), heap.end(), worse); };
		int best = src; double close = guess(src); open(src, 0, -1);
		if (heap.empty()) { seen[(size_t)src] = turn; cost[(size_t)src] = 0; from[(size_t)src] = -1; heap.push_back({0, src, 0}); }
		while (!heap.empty()) {
			std::pop_heap(heap.begin(), heap.end(), worse); const Open o = heap.back(); heap.pop_back(); const size_t i = (size_t)o.i; if (o.c > cost[i]) continue;
			if (o.i == to) { best = o.i; break; }
			const double g = guess(o.i); if (g < close) { close = g; best = o.i; }
			const double k = cell * (car ? mark[i] & Wide ? 1 : 5 : mark[i] & Car ? 1 : 1.6);      // longe das paredes quando da
			for (size_t e = 0; e < 4; e++) {
				const int j = link[4 * i + e]; if (j < 0) continue;
				open(j, o.c + k, o.i);
				const int l = link[4 * i + ((e + 1) & 3)]; if (l < 0) continue;      // diagonal: so se os dois lados fecham no mesmo ponto
				for (size_t q = 0; q < 4; q++) { const int d = link[4 * (size_t)j + q]; if (d < 0 || d == o.i) continue; for (size_t m = 0; m < 4; m++) if (link[4 * (size_t)l + m] == d) { open(d, o.c + k * 1.414, o.i); break; } }
			}
		}
		for (int i = best; i >= 0; i = from[(size_t)i]) out.push_back(point(i));
		std::reverse(out.begin(), out.end()); return out;
	}

private:
	static constexpr double Cell = 2; enum { Car = 2, Wide = 4 };      // Cell: lado da quadra que guarda os triangulos, em metros
	std::vector<float> tri, y; std::vector<int32_t> at, link, from, seen, shut; std::vector<unsigned char> mark; std::vector<double> cost, nrm; std::vector<uint32_t> start, list; std::map<int, std::vector<int>> first;
	double gx = 0, gz = 0; int gw = 1, gh = 1, turn = 0;
	static int32_t i32(const std::string& b, size_t o) { int32_t v; std::memcpy(&v, b.data() + o, 4); return v; }
	static double f32(const std::string& b, size_t o) { float v; std::memcpy(&v, b.data() + o, 4); return v; }
	template <class T> static void take(const std::string& b, size_t& o, std::vector<T>& v, size_t many) { v.resize(many); if (many) std::memcpy(v.data(), b.data() + o, many * sizeof(T)); o += many * sizeof(T); }
	int cx(double x) const { return (int)clampd(std::floor((x - gx) / Cell), 0, gw - 1); }
	int cz(double z) const { return (int)clampd(std::floor((z - gz) / Cell), 0, gh - 1); }
	void index() {
		const size_t m = tri.size() / 9; double lx = 1e9, lz = 1e9, hx = -1e9, hz = -1e9; if (!m) { lx = lz = hx = hz = 0; }
		for (size_t i = 0; i + 2 < m * 9; i += 3) { lx = std::min(lx, (double)tri[i]); hx = std::max(hx, (double)tri[i]); lz = std::min(lz, (double)tri[i + 2]); hz = std::max(hz, (double)tri[i + 2]); }
		minX = x0; minZ = z0; if (m) { minX = std::max(x0, lx); x1 = std::min(x1, hx); minZ = std::max(z0, lz); z1 = std::min(z1, hz); }      // a borda e onde ainda ha chao
		gx = lx; gz = lz; gw = std::max(1, (int)std::floor((hx - lx) / Cell) + 1); gh = std::max(1, (int)std::floor((hz - lz) / Cell) + 1); start.assign((size_t)gw * (size_t)gh + 1, 0); nrm.assign(m, 0);
		const auto each = [&](const std::function<void(size_t, uint32_t)>& f) { for (size_t i = 0; i < m; i++) { const float* t = &tri[i * 9]; const int ax = cx(std::min({t[0], t[3], t[6]}) - 0.01), bx = cx(std::max({t[0], t[3], t[6]}) + 0.01), az = cz(std::min({t[2], t[5], t[8]}) - 0.01), bz = cz(std::max({t[2], t[5], t[8]}) + 0.01); for (int z = az; z <= bz; z++) for (int x = ax; x <= bx; x++) f((size_t)(z * gw + x), (uint32_t)i); } };
		each([&](size_t c, uint32_t) { start[c + 1]++; }); for (size_t i = 0; i + 1 < start.size(); i++) start[i + 1] += start[i];
		std::vector<uint32_t> fill = start; list.assign(start.back(), 0); each([&](size_t c, uint32_t i) { list[fill[c]++] = i; });
		for (size_t i = 0; i < m; i++) { const float* t = &tri[i * 9]; const V3 a(t[0], t[1], t[2]), q = cross(V3(t[3], t[4], t[5]) - a, V3(t[6], t[7], t[8]) - a); const double l = len(q); nrm[i] = std::abs(q.y) / (l > 0 ? l : 1); }      // |y| da normal: quanto e chao
	}
	void underCars() {
		for (const Obstacle& c : cars) {
			const double wide = std::max(std::abs(c.low.x), std::abs(c.high.x)) + 0.45; const int s = (int)std::ceil(4.5 / cell), px = (int)std::floor((c.pos.x - x0) / cell), pz = (int)std::floor((c.pos.z - z0) / cell);
			for (int b = pz - s; b <= pz + s; b++) for (int a = px - s; a <= px + s; a++) {
				if (a < 0 || b < 0 || a >= w || b >= h) continue;
				const auto l = first.find(b * w + a); if (l == first.end()) continue;
				for (const int i : l->second) { const V3 d = point(i) - c.pos; const double qx = dot(d, axisX(c.yaw)), qz = dot(d, axisZ(c.yaw)); if (std::abs(qx) < wide && qz > c.low.z - 0.45 && qz < c.high.z + 0.45 && std::abs(d.y) < 2.5) shut[(size_t)i] = turn; }
			}
		}
	}
	static V3 nearest(const float* t, const V3& at_) {      // o ponto do triangulo mais perto
		const V3 a(t[0], t[1], t[2]), u = V3(t[3], t[4], t[5]) - a, v = V3(t[6], t[7], t[8]) - a, p = at_ - a; const double d1 = dot(u, p), d2 = dot(v, p); const auto part = [](double m, double k) { return m / (k != 0 ? k : 1); };
		if (d1 <= 0 && d2 <= 0) return a;
		const double uu = dot(u, u), uv = dot(u, v), vv = dot(v, v), d3 = d1 - uu, d4 = d2 - uv; if (d3 >= 0 && d4 <= d3) return a + u;
		const double vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + u * part(d1, d1 - d3);
		const double d5 = d1 - uv, d6 = d2 - vv; if (d6 >= 0 && d5 <= d6) return a + v;
		const double vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + v * part(d2, d2 - d6);
		const double va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return a + u + (v - u) * part(d4 - d3, d4 - d3 + d5 - d6);
		const double s = part(1, va + vb + vc); return a + u * (vb * s) + v * (vc * s);
	}
};
}      // namespace kg
