// JWT verification with node:crypto. keys: [{ kid, alg, key: KeyObject }], from YOUR configuration for this issuer.
const crypto = require("node:crypto");

const ALGS = {
  HS256: (k, m, s) => k.type === "secret" && k.symmetricKeySize >= 32 && s.length === 32 && crypto.timingSafeEqual(crypto.createHmac("sha256", k).update(m).digest(), s),
  ES256: (k, m, s) => k.asymmetricKeyType === "ec" && k.asymmetricKeyDetails.namedCurve === "prime256v1" && s.length === 64 && crypto.verify("sha256", m, { key: k, dsaEncoding: "ieee-p1363" }, s),
  PS256: (k, m, s) => k.asymmetricKeyType === "rsa" && crypto.verify("sha256", m, { key: k, padding: crypto.constants.RSA_PKCS1_PSS_PADDING, saltLength: 32 }, s),
  RS256: (k, m, s) => k.asymmetricKeyType === "rsa" && crypto.verify("sha256", m, k, s),
  EdDSA: (k, m, s) => k.asymmetricKeyType === "ed25519" && crypto.verify(null, m, k, s),
};
function part(s) {
  if (!/^[A-Za-z0-9_-]+$/.test(s)) throw new Error("bad token");
  const v = JSON.parse(Buffer.from(s, "base64url").toString("utf8"));
  if (v === null || typeof v !== "object" || Array.isArray(v)) throw new Error("bad token");
  return v;
}
/** Returns the claims or throws. The algorithm is the one bound to the key, not the one the token asks for. */
function verifyJwt(token, keys, { issuer, audience, typ, now = Math.floor(Date.now() / 1000), leeway = 30 }) {
  const p = String(token).split(".");
  if (p.length !== 3 || token.length > 16384 || !/^[A-Za-z0-9_-]+$/.test(p[2])) throw new Error("bad token");
  const h = part(p[0]), sig = Buffer.from(p[2], "base64url"), msg = Buffer.from(p[0] + "." + p[1]);
  if (h.crit !== undefined) throw new Error("unknown critical header");
  const key = keys.find((k) => k.alg === h.alg && (h.kid === undefined || k.kid === h.kid));   // jwk, jku and x5u are ignored
  if (!key || !Object.hasOwn(ALGS, key.alg) || !ALGS[key.alg](key.key, msg, sig)) throw new Error("bad signature");
  if (typ && String(h.typ).toLowerCase().replace(/^application\//, "") !== typ) throw new Error("wrong token type");
  const c = part(p[1]), time = (v) => Number.isFinite(v);
  if (!time(c.exp) || now >= c.exp + leeway) throw new Error("expired");
  if (c.nbf !== undefined && !(time(c.nbf) && now + leeway >= c.nbf)) throw new Error("not valid yet");
  if (!issuer || c.iss !== issuer) throw new Error("wrong issuer");
  if (!audience || ![].concat(c.aud).includes(audience)) throw new Error("wrong audience");
  return c;
}
module.exports = { verifyJwt };
// --- tests ---
const assert = require("node:assert");
const b = (o) => Buffer.from(typeof o === "string" ? o : JSON.stringify(o)).toString("base64url");
const ec = crypto.generateKeyPairSync("ec", { namedCurve: "P-256" }), hk = crypto.createSecretKey(crypto.randomBytes(32));
const claims = { iss: "https://as", aud: ["api"], exp: 2000, sub: "ann" }, opt = { issuer: "https://as", audience: "api", now: 1000 };
const sign = (h, c) => { const m = b(h) + "." + b(c); return m + "." + crypto.sign("sha256", Buffer.from(m), { key: ec.privateKey, dsaEncoding: "ieee-p1363" }).toString("base64url"); };
const keys = [{ kid: "1", alg: "ES256", key: ec.publicKey }, { kid: "2", alg: "HS256", key: hk }], good = sign({ alg: "ES256", kid: "1", typ: "at+jwt" }, claims);
assert.equal(verifyJwt(good, keys, { ...opt, typ: "at+jwt" }).sub, "ann");
const bad = (t, o = opt) => assert.throws(() => verifyJwt(t, keys, o));
bad(good, { ...opt, now: 3000 }); bad(good, { ...opt, audience: "x" }); bad(good, { ...opt, issuer: "x" }); bad(good, { ...opt, typ: "jwt" }); bad(good, { now: 1000 });
for (const alg of ["none", "None", "", "constructor", undefined]) bad(b({ alg }) + "." + b(claims) + ".AA");
const m = b({ alg: "HS256", kid: "1" }) + "." + b(claims), pem = ec.publicKey.export({ type: "spki", format: "pem" });
bad(m + "." + crypto.createHmac("sha256", pem).update(m).digest("base64url"));
bad(sign({ alg: "ES256", crit: ["x"] }, claims)); bad(sign({ alg: "ES256" }, { ...claims, exp: undefined })); bad(good + "=");
