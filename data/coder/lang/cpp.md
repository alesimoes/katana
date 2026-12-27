# C++
checked: g++ 15.2 (examples compiled as C++20 with warnings as errors and run under AddressSanitizer), 2026-12-27

## card
- Values, std::vector, std::string and std::unique_ptr (make_unique) own things; no new/delete in application code. A raw pointer or reference never owns.
- Write no destructor or copy/move operation (rule of zero); if one is needed, write or delete all five.
- const T& for inputs, std::string_view/std::span for read-only views; never return a view or reference to a local.
- Test: g++ -std=c++20 -Wall -Wextra -g -fsanitize=address,undefined x.cpp -o x && ./x

## idioms
- RAII for every resource: files, locks, handles. No cleanup by hand on each return.
- std::optional for "may be absent", exceptions or std::expected (C++23) for errors: follow what the project already uses.
- Range-for with const auto& to read, auto& to change. Algorithms with ranges (C++20): std::ranges::sort(v, {}, &T::key).
- explicit on one-argument constructors, override on every overriding method, a virtual destructor in a base deleted through its pointer, enum class instead of enum.
- std::move only on the last use of a value; return locals by name without std::move (it blocks elision).
- Mark move operations noexcept, or std::vector copies when it grows.
- Headers: #pragma once or a guard, no "using namespace std", include what is used.

## mistakes
- Iterators, pointers and references into a vector die on push_back/insert/erase. Keep an index, or reserve first.
- Erasing while iterating: use std::erase_if(c, pred) (C++20).
- map[key] inserts a default when the key is missing: use find, contains (C++20) or at.
- std::string_view s = f() where f returns a std::string: dangling at the end of the statement.
- A lambda capturing by reference that outlives the scope (thread, callback): capture by value.
- auto x = v[i] copies; for vector<bool> auto is a proxy, write bool.
- Members initialize in declaration order, not in the order of the initializer list.
- v.size() - 1 with an empty vector wraps around: test empty() or use std::ssize(v).
- std::vector<int> v{10, 0} is two elements; v(10, 0) is ten zeros.
- Slicing: passing a Derived by value as Base. Pass by reference.

## memory
- unique_ptr by default; shared_ptr only with real shared ownership; weak_ptr breaks cycles.
- Functions that only use the object take T& or T*, not a smart pointer.
- For a C handle: std::unique_ptr<FILE, int(*)(FILE*)> f(std::fopen(p, "r"), &std::fclose), then test it.

## concurrency
- std::jthread (C++20) joins by itself; a std::thread destroyed while joinable calls std::terminate.
- std::scoped_lock lk(a, b) locks several mutexes without deadlock. Always name the lock: std::scoped_lock(m); is a declaration, not a lock.
- cv.wait(lk, [&]{ return ready; }) with the predicate. std::atomic<T> for single values.
- The future returned by std::async blocks in its destructor: keep it in a variable.

## check
- one file: g++ -std=c++20 -Wall -Wextra -Wshadow -g -fsanitize=address,undefined x.cpp -o x && ./x
- bounds checks in the standard library: add -D_GLIBCXX_ASSERTIONS (libstdc++).
- project: cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON && cmake --build build && ctest --test-dir build --output-on-failure
- lint: clang-tidy -p build src/x.cpp
- install (Debian/Ubuntu): sudo apt install build-essential cmake clang-tidy

## errors
- In template errors read the first "error:" and the last "required from here" that points to your file; skip the rest.
- "no matching function": read the candidate notes: wrong const, wrong argument type, or a missing include.
- "use of deleted function": something copies a unique_ptr or another move-only type. Pass by reference or std::move it.
- "undefined reference to vtable for X": a declared virtual function (often the destructor) has no definition.
- "undefined reference" to a template: its definition must be in the header.
- "discards qualifiers": call of a non-const method on a const object; mark the method const.

## example
Ownership, a class without manual cleanup, and safe erase.
```cpp run
#include <algorithm>
#include <cassert>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
};
struct Square final : Shape {
    explicit Square(double side) : side_(side) {}
    double area() const override { return side_ * side_; }
private:
    double side_;
};

class Registry {
public:
    void set(std::string name, int id) { ids_.insert_or_assign(std::move(name), id); }
    std::optional<int> find(const std::string &name) const {
        const auto it = ids_.find(name);
        if (it == ids_.end()) return std::nullopt;
        return it->second;
    }
private:
    std::unordered_map<std::string, int> ids_;
};

static std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> out;
    for (;;) {
        const auto p = s.find(sep);
        out.emplace_back(s.substr(0, p));
        if (p == std::string_view::npos) return out;
        s.remove_prefix(p + 1);
    }
}

int main() {
    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Square>(3.0));
    assert(shapes.front()->area() == 9.0);
    Registry r;
    r.set("a", 1);
    assert(r.find("a") == 1 && !r.find("b"));
    std::vector<int> v{5, 2, 8, 1};
    std::erase_if(v, [](int x) { return x % 2 == 0; });
    std::ranges::sort(v);
    assert((v == std::vector<int>{1, 5}));
    assert(split("a,,b", ',').size() == 3);
}
```
A blocking queue that can be closed.
```cpp run
#include <cassert>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>
#include <thread>

template <class T> class Channel {
public:
    void push(T v) {
        { std::scoped_lock lk(m_); q_.push(std::move(v)); }
        cv_.notify_one();
    }
    void close() {
        { std::scoped_lock lk(m_); closed_ = true; }
        cv_.notify_all();
    }
    std::optional<T> pop() {
        std::unique_lock lk(m_);
        cv_.wait(lk, [&] { return closed_ || !q_.empty(); });
        if (q_.empty()) return std::nullopt;
        T v = std::move(q_.front());
        q_.pop();
        return v;
    }
private:
    std::mutex m_;
    std::condition_variable cv_;
    std::queue<T> q_;
    bool closed_ = false;
};

int main() {
    Channel<int> c;
    int sum = 0;
    {
        std::jthread reader([&] { while (auto v = c.pop()) sum += *v; });
        for (int i = 1; i <= 100; i++) c.push(i);
        c.close();
    }
    assert(sum == 5050);
}
```

## sources
https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines https://en.cppreference.com/w/cpp https://gcc.gnu.org/onlinedocs/libstdc++/manual/using_macros.html
