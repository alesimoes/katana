// DPoP proof check (RFC 9449) for a resource server. Call after the access token itself was verified.
const crypto = require("node:crypto");

const b64 = (d) => crypto.createHash("sha256").update(d).digest("base64url");
const thumb = (j) => b64(JSON.stringify({ crv: j.crv, kty: j.kty, x: j.x, y: j.y }));
function htu(u) { const v = new URL(u); return v.protocol + "//" + v.host + v.pathname; }

/** Returns the key thumbprint. seen(id, until) must store id atomically and return false when it was already there.
 *  url: the public address of this endpoint from configuration, not from the Host header. */
function checkDpop({ proof, method, url, accessToken, claims, nonce, seen, now = Math.floor(Date.now() / 1000), maxAge = 60 }) {
  const p = String(proof).split(".");
  if (p.length !== 3 || p.some((x) => !/^[A-Za-z0-9_-]+$/.test(x))) throw new Error("bad proof");
  const h = JSON.parse(Buffer.from(p[0], "base64url")), c = JSON.parse(Buffer.from(p[1], "base64url")), j = h.jwk;
  if (h.typ !== "dpop+jwt" || h.alg !== "ES256" || !j || j.kty !== "EC" || j.crv !== "P-256" || "d" in j) throw new Error("bad proof header");
  const key = crypto.createPublicKey({ key: { kty: j.kty, crv: j.crv, x: j.x, y: j.y }, format: "jwk" }), sig = Buffer.from(p[2], "base64url");
  if (sig.length !== 64 || !crypto.verify("sha256", Buffer.from(p[0] + "." + p[1]), { key, dsaEncoding: "ieee-p1363" }, sig)) throw new Error("bad proof signature");
  if (c.htm !== method || htu(c.htu) !== htu(url)) throw new Error("proof for another request");
  if (!Number.isFinite(c.iat) || c.iat > now + 5 || now - c.iat > maxAge) throw new Error("proof too old");
  if (nonce !== undefined && c.nonce !== nonce) throw new Error("use_dpop_nonce");
  if (c.ath !== b64(accessToken)) throw new Error("proof for another token");
  const jkt = thumb(j);
  if (!claims.cnf || claims.cnf.jkt !== jkt) throw new Error("token bound to another key");
  if (typeof c.jti !== "string" || c.jti.length < 8 || !seen(jkt + "." + c.jti, c.iat + maxAge + 1)) throw new Error("proof replayed");
  return jkt;
}
module.exports = { checkDpop, thumb };
// --- tests ---
const assert = require("node:assert");
const k = crypto.generateKeyPairSync("ec", { namedCurve: "P-256" }), jwk = k.publicKey.export({ format: "jwk" });
const make = (c, h = {}) => { const m = [{ typ: "dpop+jwt", alg: "ES256", jwk, ...h }, { jti: "12345678", htm: "GET", htu: "https://api.x.org/a", iat: 1000, ath: b64("tok"), ...c }].map((o) => Buffer.from(JSON.stringify(o)).toString("base64url")).join("."); return m + "." + crypto.sign("sha256", Buffer.from(m), { key: k.privateKey, dsaEncoding: "ieee-p1363" }).toString("base64url"); };
const store = () => { const s = new Set(); return (id) => !s.has(id) && !!s.add(id); }, seen = store();
const base = { method: "GET", url: "https://api.x.org/a?q=1", accessToken: "tok", claims: { cnf: { jkt: thumb(jwk) } }, now: 1010 };
assert.equal(checkDpop({ ...base, proof: make({}), seen }), thumb(jwk));
const bad = (c, o = {}, h) => assert.throws(() => checkDpop({ ...base, seen: store(), proof: make(c, h), ...o }));
bad({}, { seen }); bad({ htm: "POST" }); bad({ htu: "https://api.x.org/b" }); bad({ iat: 1 }); bad({ ath: b64("x") }); bad({}, { claims: {} }); bad({}, { nonce: "n" }); bad({}, {}, { typ: "jwt" }); bad({}, {}, { alg: "none" });
assert.equal(thumb({ kty: "EC", x: "l8tFrhx-34tV3hRICRDY9zCkDlpBhF42UQUfWVAWBFs", y: "9VE4jf_Ok_o64zbTTlcuNJajHmt6v9TDVrU0CdvGRDA", crv: "P-256" }), "0ZcOCORZNYy-DWpqq30jZyJGHTN0d2HglBV3uiguA4I");
