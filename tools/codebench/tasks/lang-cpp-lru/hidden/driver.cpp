#include "lru.hpp"
#include "lru.hpp"

#include <cstdio>
#include <memory>
#include <string>
#include <type_traits>

int other();

#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)

struct NoDefault {
    explicit NoDefault(int a) : v(a) {}
    int v;
};

// a template, so that a cache that cannot be copied still compiles
template <class C> bool copy_works() {
    if constexpr (std::is_copy_constructible_v<C>) {
        auto p = std::make_unique<C>(2);
        p->put(1, 1);
        p->put(2, 2);
        C q(*p);
        p.reset();
        if (!q.get(1) || *q.get(1) != 1) return false;
        q.put(3, 3);
        return !q.get(2) && q.size() == 2;
    }
    return true;
}

int main() {
    bool threw = false;
    try { LruCache<int, int> z(0); } catch (const std::invalid_argument &) { threw = true; }
    CHECK(threw);
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    CHECK(c.get("a") && *c.get("a") == 1);
    c.put("c", 3);
    CHECK(!c.peek("b") && c.peek("a") && c.size() == 2 && c.capacity() == 2);
    CHECK(*c.peek("a") == 1);
    c.put("d", 4);      // peek did not refresh a
    CHECK(!c.get("a") && c.get("c") && c.get("d"));
    c.put("c", 30);
    c.put("e", 5);
    CHECK(c.get("c") && *c.get("c") == 30 && !c.get("d"));
    CHECK(c.erase("c") && !c.erase("c") && c.size() == 1);
    *c.get("e") = 50;
    CHECK(*c.peek("e") == 50);

    LruCache<int, std::unique_ptr<int>> m(2);
    m.put(1, std::make_unique<int>(10));
    m.put(2, std::make_unique<int>(20));
    auto n = std::move(m);
    CHECK(**n.get(1) == 10);
    n.put(3, std::make_unique<int>(30));
    CHECK(!n.get(2) && **n.get(3) == 30 && n.size() == 2);
    LruCache<int, NoDefault> d(1);
    d.put(1, NoDefault(7));
    d.put(2, NoDefault(8));
    CHECK(!d.get(1) && d.get(2)->v == 8);
    CHECK((copy_works<LruCache<int, int>>()));
    LruCache<int, int> big(1000);
    for (int i = 0; i < 300000; i++) big.put(i, i);
    CHECK(big.size() == 1000 && !big.get(0) && *big.get(299999) == 299999);
    return other();
}
