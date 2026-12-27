#pragma once

#include <cstddef>
#include <list>
#include <stdexcept>
#include <unordered_map>
#include <utility>

/// Least recently used cache. Move-only: a copy would need new list iterators in the index.
template <class K, class V> class LruCache {
public:
    explicit LruCache(std::size_t capacity) : capacity_(capacity) {
        if (capacity == 0) throw std::invalid_argument("LruCache: capacity must be positive");
    }
    LruCache(const LruCache &) = delete;
    LruCache &operator=(const LruCache &) = delete;
    // moving a std::list keeps its iterators valid, so the index stays right
    LruCache(LruCache &&) = default;
    LruCache &operator=(LruCache &&) = default;
    ~LruCache() = default;

    V *get(const K &key) {
        const auto it = index_.find(key);
        if (it == index_.end()) return nullptr;
        items_.splice(items_.begin(), items_, it->second);
        return &it->second->second;
    }
    const V *peek(const K &key) const {
        const auto it = index_.find(key);
        return it == index_.end() ? nullptr : &it->second->second;
    }
    void put(K key, V value) {
        const auto it = index_.find(key);
        if (it != index_.end()) {
            it->second->second = std::move(value);
            items_.splice(items_.begin(), items_, it->second);
            return;
        }
        items_.emplace_front(std::move(key), std::move(value));
        try {
            index_.emplace(items_.front().first, items_.begin());
        } catch (...) {
            items_.pop_front();
            throw;
        }
        if (items_.size() > capacity_) {
            index_.erase(items_.back().first);
            items_.pop_back();
        }
    }
    bool erase(const K &key) {
        const auto it = index_.find(key);
        if (it == index_.end()) return false;
        const auto item = it->second;      // key may live inside the item: drop the index entry first
        index_.erase(it);
        items_.erase(item);
        return true;
    }
    std::size_t size() const { return items_.size(); }
    std::size_t capacity() const { return capacity_; }

private:
    using Items = std::list<std::pair<K, V>>;
    std::size_t capacity_;
    Items items_;
    std::unordered_map<K, typename Items::iterator> index_;
};
