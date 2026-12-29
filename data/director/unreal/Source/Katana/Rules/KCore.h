// Contas, sorteio e leitura de JSON para as regras do jogo. C++17 puro, sem o motor: Tests/rules_test.cpp joga a historia inteira so com isto.
// As mesmas regras do jogo em Godot e no navegador. Metros, segundos; Y para cima, frente do corpo em -Z (quem troca de eixo e KatanaWorld.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace kg {
constexpr double KPi = 3.14159265358979323846;

struct V3 {
	double x = 0, y = 0, z = 0;
	V3() = default;
	V3(double a, double b, double c) : x(a), y(b), z(c) {}
	V3 operator+(const V3& o) const { return V3(x + o.x, y + o.y, z + o.z); }
	V3 operator-(const V3& o) const { return V3(x - o.x, y - o.y, z - o.z); }
	V3 operator*(double k) const { return V3(x * k, y * k, z * k); }
};
inline double dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline double len(const V3& a) { return std::sqrt(dot(a, a)); }
inline double dist(const V3& a, const V3& b) { return len(a - b); }
inline double flat(const V3& a, const V3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
inline V3 norm(const V3& a) { const double l = len(a); return l > 1e-9 ? a * (1 / l) : V3(); }
inline double clampd(double x, double a, double b) { return std::min(b, std::max(a, x)); }
inline double mixd(double a, double b, double t) { return a + (b - a) * t; }
inline double toward(double a, double b, double d) { return std::abs(b - a) <= d ? b : a + (b > a ? d : -d); }
inline double sign(double a) { return a > 0 ? 1 : a < 0 ? -1 : 0; }
inline double turnTo(double a, double b) { double d = std::fmod(b - a, 2 * KPi); if (d > KPi) d -= 2 * KPi; if (d < -KPi) d += 2 * KPi; return d; }
inline double mixAngle(double a, double b, double t) { return a + turnTo(a, b) * t; }
inline V3 axisX(double yaw) { return V3(std::cos(yaw), 0, -std::sin(yaw)); }
inline V3 axisZ(double yaw) { return V3(std::sin(yaw), 0, std::cos(yaw)); }
inline V3 spin(const V3& v, double yaw) { const double c = std::cos(yaw), s = std::sin(yaw); return V3(v.x * c + v.z * s, v.y, v.z * c - v.x * s); }
inline double yawOf(const V3& d) { return std::atan2(-d.x, -d.z); }      // o giro que poe a frente (-Z) para d

// os dois pontos mais perto entre os segmentos p-q e a-b
inline std::pair<V3, V3> segments(const V3& p, const V3& q, const V3& a, const V3& b) {
	const V3 d = q - p, e = b - a, r = p - a;
	const double dd = dot(d, d), ee = dot(e, e), f = dot(e, r);
	double s = 0, t = 0;
	if (dd < 1e-10) t = ee < 1e-10 ? 0 : clampd(f / ee, 0, 1);
	else {
		const double c = dot(d, r);
		if (ee < 1e-10) s = clampd(-c / dd, 0, 1);
		else {
			const double g = dot(d, e), k = dd * ee - g * g;
			s = k > 1e-10 ? clampd((g * f - c * ee) / k, 0, 1) : 0; t = (g * s + f) / ee;
			if (t < 0) { t = 0; s = clampd(-c / dd, 0, 1); } else if (t > 1) { t = 1; s = clampd((g - c) / dd, 0, 1); }
		}
	}
	return {p + d * s, a + e * t};
}

struct Dice {      // sorteio com semente: a mesma partida se repete nos testes
	uint32_t s = 1;
	explicit Dice(uint32_t seed = 1) : s(seed ? seed : 1) {}
	double next() { uint32_t t = s += 0x6D2B79F5u; t = (t ^ t >> 15) * (t | 1); t ^= t + (t ^ t >> 7) * (t | 61); return (t ^ t >> 14) / 4294967296.0; }
	double range(double a, double b) { return a + (b - a) * next(); }
	template <class T> const T& pick(const std::vector<T>& l) { return l[std::min(l.size() - 1, (size_t)(next() * (double)l.size()))]; }
};

// ---- JSON: so leitura; o que falta vale vazio, nunca derruba ----
struct Json {
	enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
	double n = 0; std::string s; std::vector<Json> a; std::vector<std::string> keys;      // Obj: keys[i] -> a[i], na ordem do arquivo
	static const Json& none() { static const Json j; return j; }
	bool has(const char* k) const { return kind == Obj && std::find(keys.begin(), keys.end(), k) != keys.end(); }
	const Json& operator[](const char* k) const { if (kind == Obj) for (size_t i = 0; i < keys.size(); i++) if (keys[i] == k) return a[i]; return none(); }
	const Json& operator[](const std::string& k) const { return (*this)[k.c_str()]; }
	const Json& at(size_t i) const { return i < a.size() ? a[i] : none(); }
	size_t size() const { return a.size(); }
	double num(double d = 0) const { return kind == Num || kind == Bool ? n : d; }
	bool yes() const { return kind != Null && (kind == Str ? !s.empty() : kind == Num || kind == Bool ? n != 0 : true); }
	const std::string& str() const { return s; }
	V3 vec() const { return V3(at(0).num(), at(1).num(), at(2).num()); }
	std::vector<std::string> words() const { std::vector<std::string> o; for (const Json& j : a) o.push_back(j.s); return o; }
	static Json parse(const std::string& t, bool* good = nullptr) { Json j; const char* p = t.c_str(); const char* e = p + t.size(); bool g = j.read(p, e, 0); blank(p, e); if (p != e) g = false; if (good) *good = g; return j; }
private:
	static void blank(const char*& p, const char* e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r')) p++; }
	static void utf8(std::string& o, unsigned c) { if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } }
	static bool text(const char*& p, const char* e, std::string& o) {
		for (p++; p < e && *p != '"'; p++) {
			if (*p != '\\') { o += *p; continue; }
			if (++p >= e) return false;
			if (*p == 'u') {
				if (e - p < 5) return false;
				unsigned c = (unsigned)std::strtoul(std::string(p + 1, p + 5).c_str(), nullptr, 16); p += 4;
				if (c >= 0xD800 && c < 0xDC00 && e - p > 6 && p[1] == '\\' && p[2] == 'u') { c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned)std::strtoul(std::string(p + 3, p + 7).c_str(), nullptr, 16) - 0xDC00); p += 6; }
				utf8(o, c);
			} else o += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'r' ? '\r' : *p == 'b' ? '\b' : *p == 'f' ? '\f' : *p;
		}
		if (p >= e) return false;
		p++;
		return true;
	}
	bool read(const char*& p, const char* e, int deep) {
		blank(p, e);
		if (p >= e || deep > 60) return false;
		if (*p == '{' || *p == '[') {
			const bool obj = *p == '{'; const char end = obj ? '}' : ']'; kind = obj ? Obj : Arr; p++; blank(p, e);
			if (p < e && *p == end) { p++; return true; }
			for (;;) {
				if (obj) { blank(p, e); if (p >= e || *p != '"') return false; std::string k; if (!text(p, e, k)) return false; keys.push_back(k); blank(p, e); if (p >= e || *p++ != ':') return false; }
				a.emplace_back(); if (!a.back().read(p, e, deep + 1)) return false;
				blank(p, e); if (p >= e) return false;
				if (*p == ',') { p++; continue; }
				if (*p == end) { p++; return true; }
				return false;
			}
		}
		if (*p == '"') { kind = Str; return text(p, e, s); }
		if (e - p >= 4 && !std::strncmp(p, "true", 4)) { kind = Bool; n = 1; p += 4; return true; }
		if (e - p >= 5 && !std::strncmp(p, "false", 5)) { kind = Bool; p += 5; return true; }
		if (e - p >= 4 && !std::strncmp(p, "null", 4)) { p += 4; return true; }
		char* q = nullptr; n = std::strtod(p, &q); if (q == p) return false;
		kind = Num; p = q; return true;
	}
};

inline bool holds(const std::vector<std::string>& l, const std::string& w) { return std::find(l.begin(), l.end(), w) != l.end(); }
// as vias so usam a-z 0-9 _: a mesma forma que o projeto grava
inline std::string slug(const std::string& t) {
	static const char L[] = "aaaaaaaceeeeiiiidnooooo_ouuuuy__aaaaaaaceeeeiiiidnooooo_ouuuuy_y"; std::string o;
	for (size_t i = 0; i < t.size(); i++) { const unsigned char c = (unsigned char)t[i]; char r = '_'; if (c == 0xC3 && i + 1 < t.size()) r = L[(unsigned char)t[++i] & 63]; else if (c >= 0x80) { while (i + 1 < t.size() && ((unsigned char)t[i + 1] & 0xC0) == 0x80) i++; } else if (c >= 'A' && c <= 'Z') r = (char)(c + 32); else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r = (char)c; if (r != '_' || (!o.empty() && o.back() != '_')) o += r; }
	while (!o.empty() && o.back() == '_') o.pop_back();
	return o;
}
}      // namespace kg
