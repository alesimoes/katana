#include "lru.hpp"
int other();
int other() {
    LruCache<int, int> c(1);
    c.put(1, 2);
    return *c.get(1) == 2 ? 0 : 1;
}
