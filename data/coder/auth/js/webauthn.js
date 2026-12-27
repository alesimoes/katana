// Passkey login check (WebAuthn, section 7.2) with node:crypto. Registration needs a CBOR reader: use a maintained library for it.
const crypto = require("node:crypto");

const sha = (d) => crypto.createHash("sha256").update(d).digest();
const same = (a, b) => a.length === b.length && crypto.timingSafeEqual(a, b);

/** stored: { publicKey: KeyObject (EC P-256), count, userId }, found by the credential id. expected: { challenge: Buffer from the
 *  server session (delete it before calling), origins, rpId, userId?, requireUV }. Returns the new counter to store. */
function verifyPasskey({ clientDataJSON, authenticatorData, signature }, stored, expected) {
  const c = JSON.parse(clientDataJSON.toString("utf8")), a = authenticatorData;
  if (expected.userId !== undefined && stored.userId !== expected.userId) throw new Error("credential of another user");
  if (c.type !== "webauthn.get") throw new Error("wrong ceremony");
  if (expected.challenge.length < 16 || !same(Buffer.from(String(c.challenge), "base64url"), expected.challenge)) throw new Error("wrong challenge");
  if (!expected.origins.includes(c.origin) || c.crossOrigin === true) throw new Error("wrong origin");   // exact strings
  if (a.length < 37 || !same(a.subarray(0, 32), sha(expected.rpId))) throw new Error("wrong site");
  const flags = a[32], count = a.readUInt32BE(33);
  if (!(flags & 1)) throw new Error("no user presence");
  if (expected.requireUV && !(flags & 4)) throw new Error("user not verified");
  if (!crypto.verify("sha256", Buffer.concat([a, sha(clientDataJSON)]), stored.publicKey, signature)) throw new Error("bad signature");
  if ((count || stored.count) && count <= stored.count) throw new Error("counter went back: cloned credential?");
  return count;
}
module.exports = { verifyPasskey };
// --- tests ---
const assert = require("node:assert");
const k = crypto.generateKeyPairSync("ec", { namedCurve: "P-256" }), ch = crypto.randomBytes(32), st = { publicKey: k.publicKey, count: 0, userId: "u1" };
const ex = { challenge: ch, origins: ["https://x.org"], rpId: "x.org", requireUV: true };
const run = (cd = {}, fl = 5, n = 1, e = ex, s = st) => {
  const clientDataJSON = Buffer.from(JSON.stringify({ type: "webauthn.get", challenge: ch.toString("base64url"), origin: "https://x.org", ...cd })), authenticatorData = Buffer.concat([sha("x.org"), Buffer.from([fl, 0, 0, 0, n])]);
  return verifyPasskey({ clientDataJSON, authenticatorData, signature: crypto.sign("sha256", Buffer.concat([authenticatorData, sha(clientDataJSON)]), k.privateKey) }, s, e);
};
assert.equal(run(), 1); assert.equal(run({}, 5, 0), 0);
const bad = (...a) => assert.throws(() => run(...a));
bad({ type: "webauthn.create" }); bad({ challenge: "AAAA" }); bad({ origin: "https://evil.org" }); bad({ crossOrigin: true }); bad({}, 1); bad({}, 4); bad({}, 5, 1, { ...ex, rpId: "y.org" }); bad({}, 5, 1, ex, { ...st, count: 9 }); bad({}, 5, 1, { ...ex, userId: "u2" });
bad({}, 5, 1, ex, { ...st, publicKey: crypto.generateKeyPairSync("ec", { namedCurve: "P-256" }).publicKey });
