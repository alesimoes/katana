# JavaScript
checked: Node.js 20.20 (examples run), 2026-12-27

## card
- ES modules (import/export, "type": "module" or .mjs) unless the project uses require; const by default, let when it changes, never var.
- === always; ?? for null/undefined defaults (|| also replaces 0 and ""); ?. for optional access.
- await every promise; Promise.all for parallel work; no async function inside forEach. fetch does not fail on HTTP 404/500: test res.ok.
- Test: node --check x.js, node --test (built in), npm test, npx eslint .

## idioms
- Built-ins first: Map and Set, structuredClone, Object.groupBy (Node 21), array toSorted / with (Node 20), node:fs/promises, node:test, node:util parseArgs.
- Import built-in modules with the prefix: import { readFile } from "node:fs/promises". In ES modules relative imports need the extension ("./x.js"), and there is no __dirname: import.meta.dirname (20.11).
- throw new Error("context", { cause: e }); throw Error objects, never strings.
- Objects with outside keys: Map, or Object.create(null). Destructure options with defaults: function f({ limit = 10 } = {}).
- Private fields with #name in classes.

## mistakes
- [10, 9, 1].sort() sorts as text: sort((a, b) => a - b). sort changes the array; toSorted does not.
- arr.forEach(async ...) does not wait: for (const x of arr) await f(x), or await Promise.all(arr.map(f)).
- A missing return inside .then or in a { } arrow body gives undefined.
- this is lost when a method is passed as a callback: use an arrow function or bind.
- parseInt(s, 10) accepts "12abc": use Number(s) with Number.isInteger. typeof null is "object"; NaN !== NaN: Number.isNaN.
- Integers above 2^53 lose precision: BigInt, or keep identifiers as strings.
- new Array(3).fill([]) shares one array: Array.from({ length: 3 }, () => []).
- for...in walks keys (also inherited ones): use for...of.
- HTML from data: textContent, never innerHTML. Shell from data: execFile with an argument list, never exec.
- JSON.parse of outside data needs try/catch and a check of the shape.

## memory
- Remove event listeners and timers: { signal } from an AbortController removes many at once; clearInterval.
- A Map used as a cache needs a limit; WeakMap for data tied to an object.
- Large files: streams with pipeline from node:stream/promises, not readFile.

## concurrency
- One thread runs the code: CPU work blocks every request. Use node:worker_threads for it.
- Limit parallelism over long lists (example below); Promise.allSettled when some may fail.
- Timeouts: fetch(url, { signal: AbortSignal.timeout(5000) }).
- State read before an await may have changed after it: read it again, or serialize the updates.
- An unhandled rejection ends the Node process: every promise is awaited, returned or has a catch.

## check
- node --check x.js (syntax); node --test (files *.test.js and the test folder); node --watch x.js
- npm install once, npm ci in CI; npm test; npm run lint; npx eslint . ; npx prettier --check .
- type check plain JavaScript: // @ts-check at the top and npx -p typescript tsc --noEmit --allowJs --checkJs x.js
- install Node.js: https://nodejs.org/en/download (or nvm, without root)

## errors
- "Cannot use import statement outside a module": add "type": "module" to package.json or rename to .mjs. "require is not defined": the opposite.
- ERR_MODULE_NOT_FOUND: missing extension in a relative import, or npm install not run.
- "Cannot read properties of undefined (reading 'x')": the value before .x is undefined; find where it should have been set, do not only add ?. .
- "x is not a function": default import mixed with named import, or a method called on a promise that was not awaited.
- "[object Promise]" or Promise { <pending> } in the output: a missing await.

## example
Bounded parallelism that keeps the order, tested with the built-in runner.
```javascript run
import assert from "node:assert/strict";
import { test } from "node:test";
import { setTimeout as sleep } from "node:timers/promises";

/** Runs fn over items with at most `limit` at once; results keep the input order. */
export async function mapLimit(items, limit, fn) {
  if (!Number.isInteger(limit) || limit < 1) throw new RangeError("limit must be >= 1");
  const out = new Array(items.length);
  let next = 0;
  async function worker() {
    while (next < items.length) {
      const i = next++;
      out[i] = await fn(items[i], i);
    }
  }
  await Promise.all(Array.from({ length: Math.min(limit, items.length) }, worker));
  return out;
}

test("keeps order and respects the limit", async () => {
  let running = 0;
  let peak = 0;
  const r = await mapLimit([3, 1, 2, 5], 2, async (x) => {
    peak = Math.max(peak, ++running);
    await sleep(x);
    running--;
    return x * 10;
  });
  assert.deepEqual(r, [30, 10, 20, 50]);
  assert.equal(peak, 2);
});

test("passes errors on", async () => {
  await assert.rejects(mapLimit([1], 1, async () => { throw new Error("boom"); }), /boom/);
  await assert.rejects(mapLimit([1], 0, async (x) => x), RangeError);
});
```
Reading JSON from outside with a useful error.
```javascript run
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";

async function loadConfig(path) {
  let data;
  try {
    data = JSON.parse(await readFile(path, "utf8"));
  } catch (cause) {
    if (cause.code === "ENOENT") return { port: 8080 };
    throw new Error(`cannot load ${path}`, { cause });
  }
  const port = data?.port ?? 8080;
  if (!Number.isInteger(port) || port < 0 || port > 65535) throw new TypeError(`${path}: port must be 0 to 65535`);
  return { port };
}

const dir = await mkdtemp(join(tmpdir(), "guide-"));
try {
  const file = join(dir, "c.json");
  assert.deepEqual(await loadConfig(file), { port: 8080 });
  await writeFile(file, '{"port": 0}');
  assert.deepEqual(await loadConfig(file), { port: 0 });
  await writeFile(file, "{");
  await assert.rejects(loadConfig(file), /cannot load/);
} finally {
  await rm(dir, { recursive: true });
}
```

## sources
https://developer.mozilla.org/en-US/docs/Web/JavaScript https://nodejs.org/api/esm.html https://nodejs.org/api/test.html https://nodejs.org/api/process.html
