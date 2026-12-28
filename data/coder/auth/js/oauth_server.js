// Authorization codes and rotating refresh tokens (OAuth 2.1). The Map stands for a table: take() must be one atomic UPDATE ... RETURNING.
const crypto = require("node:crypto");

const sha = (s) => crypto.createHash("sha256").update(String(s)).digest("base64url"), rnd = () => crypto.randomBytes(32).toString("base64url");
const eq = (a, b) => a.length === b.length && crypto.timingSafeEqual(Buffer.from(a), Buffer.from(b));

class Grants {
  constructor() { this.rows = new Map(); }
  #put(row) { const s = rnd(); this.rows.set(sha(s), { ...row, spent: false }); return s; }
  #killFamily(f) { for (const r of this.rows.values()) if (r.family === f) r.spent = true; }
  #take(kind, secret, now) {
    const r = this.rows.get(sha(secret));
    if (!r || r.kind !== kind || r.exp <= now) throw new Error("invalid_grant");
    if (r.spent) { this.#killFamily(r.family); throw new Error("invalid_grant"); }     // reuse: someone has a copy
    r.spent = true;
    return r;
  }
  /** After client, exact redirect_uri, response_type=code and S256 were checked and the user consented. */
  issueCode({ client, redirectUri, challenge, sub, scope }, now) {
    if (!/^[A-Za-z0-9_-]{43}$/.test(challenge ?? "")) throw new Error("invalid_request");
    return this.#put({ kind: "code", client, redirectUri, challenge, sub, scope, family: rnd(), exp: now + 60 });
  }
  exchange({ code, client, redirectUri, verifier }, now) {
    const r = this.#take("code", code, now);
    r.exp = now + 600;                                                                  // stays to detect reuse
    if (r.client !== client || r.redirectUri !== redirectUri || !/^[A-Za-z0-9._~-]{43,128}$/.test(verifier ?? "") || !eq(sha(verifier), r.challenge)) throw new Error("invalid_grant");
    return this.#next(r, r.scope, now);
  }
  refresh({ token, client, scope }, now) {
    const known = this.rows.get(sha(token));
    if (known && known.client !== client) throw new Error("invalid_grant");
    if (known && scope && !scope.split(" ").every((s) => known.scope.split(" ").includes(s))) throw new Error("invalid_scope");
    const r = this.#take("refresh", token, now);
    return this.#next(r, scope || r.scope, now);
  }
  #next(r, scope, now) { return { sub: r.sub, scope, refresh: this.#put({ kind: "refresh", client: r.client, sub: r.sub, scope: r.scope, family: r.family, exp: now + 30 * 86400 }) }; }
}
module.exports = { Grants };
// --- tests ---
const assert = require("node:assert");
const g = new Grants(), verifier = rnd(), q = { client: "app", redirectUri: "https://a/cb", challenge: sha(verifier), sub: "ann", scope: "read write" }, x = { client: "app", redirectUri: "https://a/cb", verifier };
let code = g.issueCode(q, 0); const a = g.exchange({ ...x, code }, 10), b = g.refresh({ token: a.refresh, client: "app", scope: "read" }, 20);
assert.equal(b.scope, "read"); assert.throws(() => g.refresh({ token: b.refresh, client: "app", scope: "admin" }, 21)); assert.throws(() => g.refresh({ token: b.refresh, client: "other" }, 21));
assert.throws(() => g.refresh({ token: a.refresh, client: "app" }, 22)); assert.throws(() => g.refresh({ token: b.refresh, client: "app" }, 23));
code = g.issueCode(q, 0); assert.throws(() => g.exchange({ ...x, code, verifier: rnd() }, 1)); assert.throws(() => g.exchange({ ...x, code }, 2));
code = g.issueCode(q, 0); assert.throws(() => g.exchange({ ...x, code }, 60)); assert.throws(() => g.issueCode({ ...q, challenge: undefined }, 0));
code = g.issueCode(q, 0); const c = g.exchange({ ...x, code }, 1); assert.throws(() => g.exchange({ ...x, code }, 2)); assert.throws(() => g.refresh({ token: c.refresh, client: "app" }, 3));
