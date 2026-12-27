import { Emitter } from "./emitter.js";

type Events = { data: number; text: { s: string }; close: undefined };
const e = new Emitter<Events>();
function check(ok: boolean, what: string): void {
  if (!ok) throw new Error(what);
}
// @ts-expect-error unknown event
void (() => e.emit("nope", 1));
// @ts-expect-error wrong payload
void (() => e.emit("data", "x"));
// @ts-expect-error payload required
void (() => e.emit("data"));
// @ts-expect-error no payload expected
void (() => e.emit("close", 1));
// @ts-expect-error wrong handler parameter
void (() => e.on("data", (s: string) => s));

const got: unknown[] = [];
const h = (n: number): void => { got.push(n); };
const stop = e.on("data", h);
e.on("data", h);
e.once("data", (n) => { got.push(n.toFixed(1)); });
check(e.emit("data", 1) === 3 && JSON.stringify(got) === '[1,1,"1.0"]', "order");
stop();
stop();
check(e.emit("data", 2) === 1, "stop");
check(e.off("data", h) && !e.off("data", h) && e.emit("data", 3) === 0, "off");
check(e.emit("close") === 0, "no payload");

let late = 0;
const s1 = e.on("text", () => { e.on("text", () => { late++; }); s2(); });
const s2 = e.on("text", () => { late += 10; });
check(e.emit("text", { s: "a" }) === 2 && late === 10, "changes during emit");
s1();
check(e.emit("text", { s: "a" }) === 1 && late === 11, "after emit");

let ran = false;
e.on("close", () => { throw new Error("one"); });
e.on("close", () => { ran = true; });
e.on("close", () => { throw new Error("two"); });
let errors: unknown[] = [];
try { e.emit("close"); } catch (x: unknown) { if (x instanceof AggregateError) errors = x.errors; }
check(ran && errors.length === 2, "aggregate");

const p = e.next("data");
e.emit("data", 42);
e.emit("data", 43);
check((await p) === 42, "next");
