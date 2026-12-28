// Opaque server sessions and CSRF protection. The Map stands for a table; only the hash of the id is stored.
const crypto = require("node:crypto");

const IDLE = 30 * 60, ABSOLUTE = 12 * 3600, h = (s) => crypto.createHash("sha256").update(String(s)).digest("hex"), rnd = () => crypto.randomBytes(32).toString("base64url");
class Sessions {
  constructor() { this.rows = new Map(); this.key = crypto.randomBytes(32); }
  create(user, now) { const id = rnd(); this.rows.set(h(id), { user, created: now, seen: now }); return id; }
  get(id, now) {
    const r = this.rows.get(h(id));
    if (!r) return null;
    if (now - r.seen >= IDLE || now - r.created >= ABSOLUTE) { this.rows.delete(h(id)); return null; }
    r.seen = now;
    return r;
  }
  rotate(id, now) { const r = this.get(id, now); if (!r) return null; const n = rnd(); this.rows.delete(h(id)); this.rows.set(h(n), r); return n; }   // at login and privilege change
  drop(id) { this.rows.delete(h(id)); }
  dropUser(user) { for (const [k, r] of this.rows) if (r.user === user) this.rows.delete(k); }
  csrf(id) { return crypto.createHmac("sha256", this.key).update(id).digest("hex"); }
  /** For every method that changes state. origin: this site's own origin, from configuration. */
  requestOk(id, headers, origin) {
    if (headers["sec-fetch-site"] && headers["sec-fetch-site"] !== "same-origin") return false;
    if (headers.origin && headers.origin !== origin) return false;
    const got = Buffer.from(String(headers["x-csrf-token"] ?? "")), want = Buffer.from(this.csrf(id));
    return got.length === want.length && crypto.timingSafeEqual(got, want);
  }
}
const cookie = (id) => `__Host-sid=${id}; Path=/; Secure; HttpOnly; SameSite=Lax; Max-Age=${ABSOLUTE}`;
module.exports = { Sessions, cookie };
// --- tests ---
const assert = require("node:assert");
const s = new Sessions(), a = s.create("ann", 0), b = s.rotate(a, 1); assert.equal(s.get(a, 2), null); assert.equal(s.get(b, 2).user, "ann"); assert.equal(s.get(undefined, 2), null);
const o = "https://x.org", t = s.csrf(b); assert(s.requestOk(b, { origin: o, "x-csrf-token": t }, o)); assert(!s.requestOk(b, { origin: "https://evil.org", "x-csrf-token": t }, o)); assert(!s.requestOk(b, { origin: o }, o)); assert(!s.requestOk(b, { "sec-fetch-site": "cross-site", "x-csrf-token": t }, o)); assert(!s.requestOk(a, { "x-csrf-token": t }, o));
assert.equal(s.get(b, 2 + IDLE), null); const c = s.create("ann", 0); s.dropUser("ann"); assert.equal(s.get(c, 1), null);
