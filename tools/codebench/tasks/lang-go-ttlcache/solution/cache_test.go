package ttlcache

import (
	"testing"
	"time"
)

func TestExpires(t *testing.T) {
	now := time.Unix(0, 0)
	c := New[string, int](time.Minute, WithClock(func() time.Time { return now }))
	defer c.Close()
	c.Set("a", 1)
	if v, ok := c.Get("a"); !ok || v != 1 {
		t.Fatalf("Get = %v, %v", v, ok)
	}
	now = now.Add(time.Minute)
	if _, ok := c.Get("a"); ok {
		t.Fatal("expired entry returned")
	}
}
