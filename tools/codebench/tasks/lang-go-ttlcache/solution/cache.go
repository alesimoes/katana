// Package ttlcache is a cache whose entries expire, safe for concurrent use.
package ttlcache

import (
	"context"
	"fmt"
	"sync"
	"time"
)

// Option changes how New builds a cache.
type Option func(*config)

type config struct{ now func() time.Time }

// WithClock replaces time.Now, for tests.
func WithClock(now func() time.Time) Option { return func(c *config) { c.now = now } }

type entry[V any] struct {
	value V
	until time.Time
}

type call[V any] struct {
	done  chan struct{} // closed after value and err are set
	value V
	err   error
}

// Cache maps keys to values that are valid for a fixed time after Set.
type Cache[K comparable, V any] struct {
	ttl time.Duration
	now func() time.Time

	mu      sync.Mutex
	entries map[K]entry[V]
	calls   map[K]*call[V]
	sweepAt time.Time // the next write at or after it removes expired entries
}

// New returns an empty cache. It panics if ttl is not positive.
func New[K comparable, V any](ttl time.Duration, opts ...Option) *Cache[K, V] {
	if ttl <= 0 {
		panic("ttlcache: ttl must be positive")
	}
	cfg := config{now: time.Now}
	for _, o := range opts {
		o(&cfg)
	}
	return &Cache[K, V]{ttl: ttl, now: cfg.now, entries: make(map[K]entry[V]), calls: make(map[K]*call[V])}
}

// Set stores value and restarts its validity.
func (c *Cache[K, V]) Set(key K, value V) {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.setLocked(key, value)
}

func (c *Cache[K, V]) setLocked(key K, value V) {
	now := c.now()
	if !now.Before(c.sweepAt) {
		for k, e := range c.entries {
			if !now.Before(e.until) {
				delete(c.entries, k)
			}
		}
		c.sweepAt = now.Add(c.ttl)
	}
	c.entries[key] = entry[V]{value, now.Add(c.ttl)}
}

// Get returns the value of key if it is present and still valid.
func (c *Cache[K, V]) Get(key K) (V, bool) {
	c.mu.Lock()
	defer c.mu.Unlock()
	return c.getLocked(key)
}

func (c *Cache[K, V]) getLocked(key K) (V, bool) {
	e, ok := c.entries[key]
	if ok && c.now().Before(e.until) {
		return e.value, true
	}
	delete(c.entries, key)
	var zero V
	return zero, false
}

// Delete removes key.
func (c *Cache[K, V]) Delete(key K) {
	c.mu.Lock()
	defer c.mu.Unlock()
	delete(c.entries, key)
}

// Len counts the entries that are still valid.
func (c *Cache[K, V]) Len() int {
	c.mu.Lock()
	defer c.mu.Unlock()
	n, now := 0, c.now()
	for _, e := range c.entries {
		if now.Before(e.until) {
			n++
		}
	}
	return n
}

// GetOrLoad returns the cached value or calls load once for all the callers
// that ask for key at the same time. Errors are not cached.
func (c *Cache[K, V]) GetOrLoad(ctx context.Context, key K, load func(context.Context) (V, error)) (V, error) {
	c.mu.Lock()
	if v, ok := c.getLocked(key); ok {
		c.mu.Unlock()
		return v, nil
	}
	cl, ok := c.calls[key]
	if !ok {
		cl = &call[V]{done: make(chan struct{})}
		c.calls[key] = cl
		go c.run(context.WithoutCancel(ctx), key, cl, load)
	}
	c.mu.Unlock()
	select {
	case <-cl.done:
		return cl.value, cl.err
	case <-ctx.Done():
		var zero V
		return zero, ctx.Err()
	}
}

func (c *Cache[K, V]) run(ctx context.Context, key K, cl *call[V], load func(context.Context) (V, error)) {
	defer func() {
		if r := recover(); r != nil {
			cl.err = fmt.Errorf("ttlcache: load panicked: %v", r)
		}
		c.mu.Lock()
		delete(c.calls, key)
		if cl.err == nil {
			c.setLocked(key, cl.value)
		}
		c.mu.Unlock()
		close(cl.done)
	}()
	cl.value, cl.err = load(ctx)
}

// Close drops the entries. The cache has no background goroutine: expired
// entries leave on later writes.
func (c *Cache[K, V]) Close() {
	c.mu.Lock()
	defer c.mu.Unlock()
	clear(c.entries)
}
