# Go
checked: go 1.26.8 (examples pass go vet and run with -race where cgo is available), 2026-12-27

## card
- Check every err at once and wrap it: fmt.Errorf("read %s: %w", p, err); compare with errors.Is / errors.As, never by text.
- Unused variables and imports are compile errors. Accept interfaces, return structs; small interfaces declared where they are used.
- context.Context is the first parameter of anything that waits; every goroutine has a known end.
- Check: gofmt -w . && go vet ./... && go test -race ./...

## idioms
- Early return on error, normal path without indentation. No panic for expected errors.
- defer f.Close() right after the error check; for files written, check the error of Close.
- Table-driven tests with t.Run; helpers call t.Helper(); t.TempDir() for files.
- make([]T, 0, n) when the size is known. The slices, maps and cmp packages (1.21) instead of hand-written sort and search.
- The zero value should be useful (sync.Mutex, bytes.Buffer). Exported names have a comment that starts with the name.
- Layout: go.mod at the root, one package per folder, main packages in cmd/NAME, private code in internal/.
- http.Client with a Timeout; read and close resp.Body; http.Server with ReadHeaderTimeout.

## mistakes
- append may or may not share memory with the original: use the result, and slices.Clone before changing a piece of another slice.
- Writing to a nil map panics: make it first. Map order is random: sort the keys.
- x, err := inside an if creates a new err that hides the outer one.
- An interface holding a nil pointer is not nil: return nil, not a typed nil variable, as error.
- defer inside a loop runs only at the end of the function: move the body to a function.
- for i := range s gives the index; the value is a copy: change s[i]. Since go 1.22 in go.mod each iteration has its own variable.
- len(s) counts bytes; range over a string gives runes.
- JSON only sees exported fields: Name string `json:"name"`; omitempty does not omit a zero struct (omitzero, 1.24, does).
- Copying a struct that has a sync.Mutex: pointer receivers (go vet reports it).

## memory
- A small slice of a big array keeps the array alive: slices.Clone the part.
- strings.Builder in loops. sync.Pool only after a benchmark (go test -bench . -benchmem).
- A leaked goroutine leaks all it references. Pointers are for sharing or changing, not for speed.

## concurrency
- The sender closes the channel, only once; receivers use range. Sending on a closed channel panics.
- wg.Add(1) before go, defer wg.Done() inside; or wg.Go(f) (1.25).
- select with <-ctx.Done() on every send or receive that may block; always call cancel (defer cancel()).
- Protect a map with a mutex; concurrent writes crash the program. sync/atomic types (atomic.Int64) for counters.
- golang.org/x/sync/errgroup for tasks that may fail, when the project already has the module.

## check
- go build ./... ; go vet ./... ; go test ./... ; one test: go test -run 'TestName' ./pkg -v ; go test -race needs cgo and a C compiler
- gofmt -l . lists files to format; go mod tidy after changing imports; go run .
- new project: go mod init example.com/name
- install: https://go.dev/doc/install (or sudo apt install golang)

## errors
- "declared and not used", "imported and not used": remove it, or use it; _ = x only temporarily.
- "undefined: X": wrong package name, lower-case (private) name, or a file left out: go run . instead of go run main.go.
- "no required module provides package": go get PATH (or go mod tidy). "cannot find main module": go mod init.
- "missing method" / "method has pointer receiver": use &x, or change the receiver.
- "assignment mismatch: 1 variable but f returns 2 values": take the err.
- "fatal error: all goroutines are asleep - deadlock!": a channel without a reader, or never closed.
- WARNING: DATA RACE: the two stacks are the two accesses; protect both.

## example
Worker pool with context, first error and ordered results.
```go run
package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"sync"
)

// MapLimit runs fn over in with at most limit goroutines. Results keep the
// input order; the first error cancels the rest.
func MapLimit[T, R any](ctx context.Context, in []T, limit int, fn func(context.Context, T) (R, error)) ([]R, error) {
	if limit < 1 {
		return nil, fmt.Errorf("limit must be >= 1, got %d", limit)
	}
	ctx, cancel := context.WithCancelCause(ctx)
	defer cancel(nil)
	out := make([]R, len(in))
	jobs := make(chan int)
	var wg sync.WaitGroup
	for range min(limit, len(in)) {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for i := range jobs {
				r, err := fn(ctx, in[i])
				if err != nil {
					cancel(fmt.Errorf("item %d: %w", i, err))
					return
				}
				out[i] = r
			}
		}()
	}
feed:
	for i := range in {
		select {
		case jobs <- i:
		case <-ctx.Done():
			break feed
		}
	}
	close(jobs)
	wg.Wait()
	if ctx.Err() != nil {
		return nil, context.Cause(ctx)
	}
	return out, nil
}

var errOdd = errors.New("odd number")

func run() error {
	double := func(_ context.Context, x int) (int, error) { return 2 * x, nil }
	r, err := MapLimit(context.Background(), []int{1, 2, 3}, 2, double)
	if err != nil {
		return err
	}
	if fmt.Sprint(r) != "[2 4 6]" {
		return fmt.Errorf("unexpected result %v", r)
	}
	_, err = MapLimit(context.Background(), []int{2, 3}, 2, func(_ context.Context, x int) (int, error) {
		if x%2 == 1 {
			return 0, errOdd
		}
		return x, nil
	})
	if !errors.Is(err, errOdd) {
		return fmt.Errorf("expected errOdd, got %w", err)
	}
	return nil
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}
```

## sources
https://go.dev/doc/effective_go https://go.dev/wiki/CodeReviewComments https://go.dev/ref/spec https://pkg.go.dev/std https://go.dev/doc/modules/layout
