Write `emitter.ts`, a typed event emitter with no dependencies, exporting `class Emitter<Events extends Record<string, unknown>>` where `Events` maps each event name to its payload type.

- `on(name, handler)` registers and returns a function that removes this registration (calling it twice is harmless; the same handler registered twice is two registrations). `once(name, handler)` is the same for one event only. `off(name, handler)` removes the first registration of the handler and returns whether there was one.
- `emit(name, payload)` calls the handlers in order of registration and returns how many were called. Handlers added or removed during an emit only count from the next one. If handlers throw, all of them still run and then an `AggregateError` with every error is thrown.
- For events with payload type `undefined`, `emit(name)` takes no second argument; for the others the payload is required.
- `next(name)` returns a promise of the next payload.
- Wrong event names, wrong payloads and wrong handler parameters must be compile errors.

It must compile under `tsc --strict --noUncheckedIndexedAccess --target es2022`, and must not use `any`, `@ts-ignore`, `@ts-expect-error` or a cast through `unknown`.
