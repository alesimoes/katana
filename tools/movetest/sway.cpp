// As contas do pano em C++ (Rules/KSway.h) contra o rastro que sway.mjs gravou:
// g++ -std=c++17 -O2 -Wall -Wextra -Idata/director/unreal/Source/Katana/Rules tools/movetest/sway.cpp -o /tmp/s && /tmp/s rastro.json data/motion/rules.json
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "KSway.h"
static std::string all(const char* p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static kg::Q4 quat(const kg::Json& j) { return {j.at(0).num(), j.at(1).num(), j.at(2).num(), j.at(3).num()}; }
int main(int n, char** v) {
	if (n < 3) return 2;
	const kg::Json t = kg::Json::parse(all(v[1])), r = kg::Json::parse(all(v[2])); std::vector<kg::Bone> rest;
	for (size_t i = 0; i < t["names"].size(); i++) rest.push_back({t["names"].at(i).s, int(t["up"].at(i).num()), t["rest"]["P"].at(i).vec(), quat(t["rest"]["Q"].at(i))});
	kg::Sway s; if (!s.setup(rest, r["sway"], t["coat"])) { std::puts("no cloth bones"); return 1; }
	double far = 0, spent = 0; std::vector<double> each;
	for (const kg::Json& f : t["frames"].a) {
		std::vector<kg::Bone> pose = rest;
		for (size_t k = 0; k < t["used"].size(); k++) { kg::Bone& b = pose[size_t(t["used"].at(k).num())]; b.p = f["P"].at(k).vec(); b.q = quat(f["Q"].at(k)); }
		const auto a = std::chrono::steady_clock::now();
		s.step(1.0 / 60, pose, f["at"].vec(), quat(f["turn"]), f["wind"].vec(), f["floor"].num());
		spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
		double now = 0; for (size_t k = 0; k < t["used"].size(); k++) now = std::max(now, kg::dist(pose[size_t(t["used"].at(k).num())].p, f["outP"].at(k).vec()));
		far = std::max(far, now); each.push_back(now);
	}
	std::nth_element(each.begin(), each.begin() + long(each.size() / 2), each.end()); const double mid = each[each.size() / 2];
	std::printf("C++: %zu frames, half of them within %.4f mm of the JavaScript, at most %.2f mm, %.3f ms a frame\n", t["frames"].size(), 1000 * mid, 1000 * far, spent / double(t["frames"].size()));
	return far < 0.01 ? 0 : 1;
}
