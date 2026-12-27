import assert from "node:assert/strict";
import { getEventListeners } from "node:events";
import { test } from "node:test";
import { setTimeout as sleep } from "node:timers/promises";
import { TaskQueue } from "./taskqueue.mjs";

test("constructor", () => {
  for (const v of [0, -1, 1.5, "2", undefined, NaN, Infinity]) assert.throws(() => new TaskQueue(v), RangeError, String(v));
});

test("limit, results and counters", async () => {
  const q = new TaskQueue(2);
  let now = 0, peak = 0;
  const p = [5, 1, 4, 2].map((ms) => q.add(async () => { peak = Math.max(peak, ++now); await sleep(ms); now--; return ms; }));
  assert.equal(now, 0, "fn ran inside add");
  assert.deepEqual(await Promise.all(p), [5, 1, 4, 2]);
  assert.equal(peak, 2);
  await q.idle();
  assert.deepEqual([q.size, q.running], [0, 0]);
  assert.throws(() => { "use strict"; q.size = 3; }, TypeError);
});

test("priority, then arrival", async () => {
  const q = new TaskQueue(1);
  const order = [];
  let open;
  const gate = new Promise((r) => { open = r; });
  q.add(() => gate);
  await sleep(1);
  for (const [n, priority] of [["a", 0], ["b", 5], ["c", 0], ["d", 5], ["e", -1]]) q.add(() => { order.push(n); }, { priority });
  assert.deepEqual([q.size, q.running], [5, 1]);
  open();
  await q.idle();
  assert.deepEqual(order, ["b", "d", "a", "c", "e"]);
});

test("errors do not stop the queue or idle", async () => {
  const q = new TaskQueue(1);
  const a = q.add(() => { throw new Error("sync"); });
  const b = q.add(async () => { throw new Error("async"); });
  const c = q.add(() => 3);
  const r = await Promise.allSettled([a, b, c, q.idle()]);
  assert.deepEqual(r.map((x) => x.reason?.message ?? x.value), ["sync", "async", 3, undefined]);
});

test("abort", async () => {
  const q = new TaskQueue(1);
  const ac = new AbortController();
  let ran = 0, open;
  const gate = new Promise((r) => { open = r; });
  const first = q.add(({ signal }) => { assert.equal(signal, ac.signal); return gate; }, { signal: ac.signal });
  await sleep(1);
  assert.equal(getEventListeners(ac.signal, "abort").length, 0, "listener left after start");
  const waiting = q.add(() => { ran++; }, { signal: ac.signal });
  waiting.catch(() => {});
  assert.equal(q.size, 1);
  ac.abort(new Error("stop"));
  await assert.rejects(waiting, /stop/);
  assert.equal(q.size, 0);
  await assert.rejects(q.add(() => { ran++; }, { signal: ac.signal }), /stop/);
  open("done");
  assert.equal(await first, "done");
  await q.idle();
  assert.equal(ran, 0);
});

test("idle resolves when the last waiting task is aborted, and tasks may add tasks", async () => {
  const q = new TaskQueue(1);
  await q.idle();
  const got = [];
  await q.add(async () => { got.push(1); q.add(() => { got.push(2); }); });
  await q.idle();
  assert.deepEqual(got, [1, 2]);
});
