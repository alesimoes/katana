# Authentication and authorization

Two things live here: a catalog the agent consults when it writes or reviews login, tokens, permissions and key custody
(`data/coder/auth/`), and an implementation in C with no libraries (`src/auth/`) used by the agent's checks and covered by the test
vectors of the standards.

> **Not audited.** `src/auth/` was written from the specifications. It passes their vectors, which proves agreement, not resistance to
> attack. Secret-dependent code avoids branches and table lookups, but nobody measured its timing. For a product, use a maintained
> library and this code as a reference to compare with.

## Use

| Where | What |
|---|---|
| tool `AuthRef` | `query`: when to use a mechanism, steps, review checklist, tested code in Python or JavaScript. `path`: the lines of a project each checklist says to read |
| tool `AuthCheck` | exact checks: `jwt`, `dpop`, `pkce`, `oauth_request`, `totp`, `cert`, `did`, `sd_jwt`, `macaroon`, `policy` |
| `katana auth ref [words]` | the catalog in the terminal |
| `katana auth review <path> [topic]` | the review scan |
| `katana auth check '<json>'` | the `AuthCheck` tool; exit code 1 when refused, denied or failed |
| `katana auth password hash`, `verify <file>` | password from standard input |
| `katana auth catalog` | validates the catalog (patterns compile, code files exist) |

Secrets are passed by file path, never as an argument, and are not printed; the review scan covers long literals in the lines it shows.
`KATANA_MODULES=-auth` turns both tools off. `KATANA_AUTH_DIR` points to another catalog. Linux only (the tools answer that on Windows).

A place found by the scan is a place to read, not a bug, and no places does not mean safe.

## What `src/auth/` has

| File | Content | Checked with |
|---|---|---|
| `prim.c` | hashes, HMAC, HKDF, PBKDF2, scrypt (names for `src/compute/hash.c` and `kdf.c`), P-256, P-384, ECDSA, RSA verification, hash to curve | RFC 4231, 5869, 6979, 7914, 9380 |
| `text.c` | strict base64url, base32, base58, JSON (duplicate keys refused) | negative cases |
| `otp.c` | HOTP, TOTP | RFC 4226, 6238 |
| `password.c` | scrypt records, rehash, policy of NIST SP 800-63B rev. 4 | own cases |
| `jwt.c` | JWS/JWT with HS, RS, PS (256/384/512), ES256, ES384; JWK, JWKS, thumbprint | RFC 7515, 7638, tokens signed by openssl |
| `session.c` | sessions, CSRF token, revocation list with an epoch, signing key ring | own cases |
| `oauth.c` | OAuth 2.1 server and client rules, PKCE, OpenID Connect ID token, DPoP, key-bound tokens | RFC 7636, 9449 |
| `x509.c` | strict DER, chain, names, client identity for mutual TLS | chains made by openssl |
| `webauthn.c` | passkey registration and login | WebAuthn level 3, section 16 |
| `token.c` | macaroons, did:key, did:jwk, did:web address, VC 2.0 as JWT, SD-JWT with key binding | published macaroon values, RFC 9901 |
| `threshold.c` | SLIP-0010 and per-service keys, Shamir/Feldman, DKG, share refresh, FROST, OPRF and t-of-n OPRF | SLIP-0010, RFC 9591, 9497 |
| `opaque.c` | OPAQUE (password login the server never sees) | RFC 9807 |
| `policy.c` | roles, attributes, relations, versions, decision receipts, zero trust decision | own cases |

`none` is not an algorithm here, and a key only verifies the algorithms of its own type, so a public key can never act as an HMAC secret.

### Deterministic factors split between parties

No single place holds the secret, and the same input always gives the same result:

1. **A login factor from t servers.** Each server evaluates the OPRF with its share; `au_oprf_join` combines t answers. Any t servers give
   the same factor, fewer give nothing useful, and none sees the password. `au_op_ke2` accepts that joined value, so OPAQUE runs on top.
2. **A signature from t devices.** `au_dkg1/2/3` creates the key without any machine ever holding it; `au_frost_*` signs. A wrong share names
   its sender. `au_dkg*` with `refresh` changes all shares and keeps the public key; old shares stop working.
3. **An authorization decision from t nodes.** Each node evaluates the policy itself and signs `au_pol_receipt` only with its own result. A
   node with other relations produces other bytes, and the signature does not close.
4. **A key per service.** `au_hd_service` derives it from the address of the service, always the same, from one seed.

## Policy file

```
role viewer = doc.read doc.list            # permissions; "doc.*" covers all of doc
role editor : viewer = doc.write           # inherits
exclusive payer approver                   # nobody may hold both
grant user:ann editor

deny doc.write if resource.locked == true  # a deny whose attribute is missing denies
allow doc.approve if user.dept == resource.dept and user.level >= 3

relation doc viewer = self | owner | parent.viewer   # own tuples, the owners, the viewers of the parent
permit doc.read by viewer
tuple doc:1 parent folder:a
tuple folder:a viewer group:eng#member
untuple folder:a viewer group:eng#member

expect deny user:bob doc.read doc:1
expect allow user:ann doc.write doc:1 with resource.locked=false
```

Everything is denied unless something allows it, and deny wins. Operators: `== != < <= > >= in prefix`; `in` takes `a,b,c`. A right side with
a dot is another attribute, unless quoted. There is no `or`: write another rule. `user.id`, `resource.id` and `action` always exist; the other
attributes come from the caller, which must take them from its own data and not from the request.

Each `tuple` and `untuple` makes a version; `expect ... at 3` asks about an old one. `au_pol_token` gives a consistency token (version and
digest) to store with the protected content; a replica that is behind, or whose history differs, refuses to decide (`au_pol_fresh`).

## Not included

- Argon2id for passwords (it exists in `src/compute/kdf.c`, not wired here), Ed25519, RSA signing, encrypted tokens (JWE).
- The TLS handshake; CRL and OCSP; X.509 name constraints (a certificate with them is refused).
- WebAuthn attestation trust chains (`none` and packed self attestation are read; others register as not attested).
- Third-party macaroon caveats; biscuit tokens (catalog only); credential status lists; fetching did:web documents.
- Proofs that each OPRF server answered correctly: a wrong part makes the login fail but does not name the server.
- SAML and Kerberos: catalog only, on purpose. Both belong to a maintained library.
- Networking: these functions decide and compute; the caller moves the bytes and stores the state.

## Review of `katana serve` and `katana web` (2026-12-27)

Read against the checklists of `local-server`, `session`, `api-key` and `csrf`. Fixed: the plain server page can no longer be framed and
answers carry `nosniff`; 401 says `WWW-Authenticate`; `Origin` must be this same address and port (any localhost page was accepted, and could
send requests to the agent); a missing `Host` is refused; `Content-Length` must be digits and `Transfer-Encoding` is refused; a key over 255
characters stops the start instead of being cut in silence.

Closed later the same day (`src/app/netguard.c`, `src/app/webui.c`), without changing how clients connect:

| Item | Now |
|---|---|
| Wrong keys | 10 free per origin, then 429 with `Retry-After`: 5 s, doubling up to 5 min (always 5 s for this machine and for proxied requests, which share one address). The right key waits too. A request without a key is not an attempt. The count resets after 15 min without errors. Each one is logged on stderr with time and address, never with the key |
| Slow clients | 10 s for all the headers (408), 30 s plus the size at 32 KB/s for the body, 60 s plus the same for each write. With the 64 slots full, a connection that has not finished its headers for over 1 s is dropped for the new one; one already accepted never is |
| Proxy or tunnel on the machine | a loopback request with `X-Forwarded-*`, `Forwarded`, `Via`, `X-Real-IP`, `CF-*` and the like counts as remote: key required, 403 when the server has none, page refused |
| Page cookie | own random value per opening, not the key; expires after 12 h with no page open or 7 days in any case (`KATANA_WEB_IDLE`, `KATANA_WEB_MAX`, in seconds); the name carries the port |
| Network without TLS | a warning at start says the key and the content travel in clear and what to use instead |

Open, by weight:

1. `/v1/agent/...` asks for nothing from the same machine when `KATANA_API_KEY` is not set, also under `katana web`: any local process of any
   user can run commands as the owner. Waiting for the owner's decision. Proposal: at start without `KATANA_API_KEY`, create
   `~/.katana/serve.key` (random, mode 0600) and require it on `/v1` and `/api/chat`; same-user clients read the file, the web page keeps its cookie,
   the plain page gets a `/?token=` address like `katana web`, and 401 names the file. Other clients would have to send the key.
2. A tunnel that only copies bytes (`ssh -L`, `ssh -R`, `socat`, TCP mode of tunnel services) adds no header and still looks local. `Host` stops ordinary
   clients, not someone who forges it. With `KATANA_API_KEY` set `/v1` is covered; `/api/chat` is not. Item 1 closes this too.
3. No TLS in the server itself.
4. The opening key of the page is valid as long as the process, so the terminal scrollback opens it again. Kept on purpose: it is how the owner
   comes back after the cookie expires.
5. A flood of new connections (64 per second) can still get 503 for others; behind a tunnel, wrong keys from one client delay all of them.

## Tests

```
sh tools/tooltest/auth.sh [/path/to/katana]
python3 tools/servertest/test_server.py --security ./katana     # server protections, tiny model
```

Builds `tools/authtest/` with address and undefined behaviour sanitizers, creates certificates with openssl in a temporary folder, runs the
vectors and the attacks each part must refuse (chain checks included, the count varies a little with the random keys), then the reference code of the catalog (python3, node) and, given the binary, the tools.
