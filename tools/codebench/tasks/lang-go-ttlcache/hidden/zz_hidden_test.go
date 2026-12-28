package ttlcache_test

import (
	"context"
	"errors"
	"runtime"
	"sync"
	"sync/atomic"
	"testing"
	"time"

	"example.com/ttlcache"
)

type clock struct{ ns atomic.Int64 }

func (c *clock) now() time.Time          { return time.Unix(1000, c.ns.Load()) }
func (c *clock) advance(d time.Duration) { c.ns.Add(int64(d)) }

func TestHiddenBasics(t *testing.T) {
	var ck clock
	c := ttlcache.New[string, int](time.Second, ttlcache.WithClock(ck.now))
	defer c.Close()
	c.Set("a", 1)
	ck.advance(999 * time.Millisecond)
	c.Set("b", 2)
	if v, ok := c.Get("a"); !ok || v != 1 || c.Len() != 2 {
		t.Fatalf("a = %v %v, len %d", v, ok, c.Len())
	}
	ck.advance(time.Millisecond)
	if v, ok := c.Get("a"); ok || v != 0 || c.Len() != 1 {
		t.Fatalf("a should have expired: %v %v len %d", v, ok, c.Len())
	}
	c.Set("b", 3)
	ck.advance(999 * time.Millisecond)
	if v, ok := c.Get("b"); !ok || v != 3 {
		t.Fatal("Set did not renew b")
	}
	c.Delete("b")
	c.Delete("b")
	if c.Len() != 0 {
		t.Fatal("Delete")
	}
	func() {
		defer func() {
			if recover() == nil {
				t.Error("New(0) did not panic")
			}
		}()
		ttlcache.New[int, int](0)
	}()
}

func TestHiddenSingleLoad(t *testing.T) {
	c := ttlcache.New[string, int](time.Hour)
	defer c.Close()
	var loads atomic.Int32
	gate := make(chan struct{})
	var wg sync.WaitGroup
	for i := 0; i < 50; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			v, err := c.GetOrLoad(context.Background(), "k", func(context.Context) (int, error) {
				loads.Add(1)
				<-gate
				return 7, nil
			})
			if v != 7 || err != nil {
				t.Errorf("got %v %v", v, err)
			}
		}()
	}
	v, err := c.GetOrLoad(context.Background(), "other", func(context.Context) (int, error) { return 1, nil })
	if v != 1 || err != nil {
		t.Fatal("another key waited or failed")
	}
	time.Sleep(20 * time.Millisecond)
	close(gate)
	wg.Wait()
	if loads.Load() != 1 {
		t.Fatalf("%d loads", loads.Load())
	}
}

func TestHiddenErrorAndPanic(t *testing.T) {
	c := ttlcache.New[string, int](time.Hour)
	defer c.Close()
	boom := errors.New("boom")
	if _, err := c.GetOrLoad(context.Background(), "k", func(context.Context) (int, error) { return 5, boom }); !errors.Is(err, boom) {
		t.Fatalf("err = %v", err)
	}
	if c.Len() != 0 {
		t.Fatal("an error was cached")
	}
	done := make(chan error, 1)
	go func() {
		_, err := c.GetOrLoad(context.Background(), "k", func(context.Context) (int, error) { panic("bad") })
		done <- err
	}()
	select {
	case err := <-done:
		if err == nil {
			t.Fatal("panic gave no error")
		}
	case <-time.After(5 * time.Second):
		t.Fatal("stuck after a panic")
	}
	if v, err := c.GetOrLoad(context.Background(), "k", func(context.Context) (int, error) { return 9, nil }); v != 9 || err != nil {
		t.Fatalf("no retry: %v %v", v, err)
	}
}

type ctxKey struct{}

func TestHiddenCancel(t *testing.T) {
	c := ttlcache.New[string, int](time.Hour)
	defer c.Close()
	ctx, cancel := context.WithCancel(context.WithValue(context.Background(), ctxKey{}, "v"))
	started, gate := make(chan struct{}), make(chan struct{})
	first := make(chan error, 1)
	go func() {
		_, err := c.GetOrLoad(ctx, "k", func(ctx context.Context) (int, error) {
			close(started)
			<-gate
			if ctx.Err() != nil || ctx.Value(ctxKey{}) != "v" {
				return 0, errors.New("wrong context in load")
			}
			return 3, nil
		})
		first <- err
	}()
	<-started
	second := make(chan int, 1)
	go func() {
		v, _ := c.GetOrLoad(context.Background(), "k", func(context.Context) (int, error) { return -1, nil })
		second <- v
	}()
	time.Sleep(20 * time.Millisecond)
	cancel()
	select {
	case err := <-first:
		if !errors.Is(err, context.Canceled) {
			t.Fatalf("first: %v", err)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("a cancelled caller kept waiting")
	}
	close(gate)
	if v := <-second; v != 3 {
		t.Fatalf("second got %d", v)
	}
	if v, ok := c.Get("k"); !ok || v != 3 {
		t.Fatal("the load was thrown away")
	}
}

func TestHiddenNoLeak(t *testing.T) {
	before := runtime.NumGoroutine()
	for i := 0; i < 20; i++ {
		c := ttlcache.New[int, int](time.Millisecond)
		c.Set(1, 1)
		c.Close()
		c.Close()
	}
	for i := 0; i < 100 && runtime.NumGoroutine() > before; i++ {
		time.Sleep(20 * time.Millisecond)
	}
	if n := runtime.NumGoroutine(); n > before {
		t.Fatalf("%d goroutines, %d before", n, before)
	}
}
