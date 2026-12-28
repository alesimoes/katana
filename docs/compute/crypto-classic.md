# Encodings and conventional cryptography (`src/compute/`, tool `Crypto`)

Added 2026-12-27. Encodings, compression, checksums, hashes, key derivation, ciphers, signatures, RSA and elliptic curves
written from scratch in C, inside the binary, with no library. The agent reaches all of it through one tool, `Crypto`, and so does the
command line: `katana tool Crypto '{"action":"list"}'`. Post-quantum schemes and quantum computing are a separate piece of work and are not here.

## Read this first

- **Not audited.** Nobody outside the project reviewed this code. It passes the official test vectors, which shows that the results are right,
  not that the implementation resists an attacker. For high-value secrets use an audited library.
- **Constant time is not guaranteed.** The table below says what was designed for it. Nothing was measured, and the compiler is free to undo it.
- **Insecure algorithms are marked in the output**: MD5, SHA-1, RC4, the classical ciphers and ECB as insecure; CBC, CTR and XTS as not
  detecting changes. They exist to study and to read old data.
- Random bytes come only from the system (`getrandom`, `getentropy`, `RtlGenRandom`). If the system gives none, the action fails.

| Part | Branches or table indexes that depend on a secret |
|---|---|
| ChaCha20, Poly1305, SHA-2, SHA-3, BLAKE2 | none by design |
| AES with the processor's instructions (AES-NI), GHASH, POLYVAL | none by design |
| AES without those instructions | **yes**: tables indexed by secret data (cache timing) |
| X25519, Ed25519 signing | none by design |
| P-256, P-384, P-521, secp256k1: ECDH, signing, key generation | none by design in the scalar multiplication (complete formulas, fixed window, the whole table is read); converting and encoding were not reviewed for it |
| RSA private operation | fixed window with a full table read; **no blinding**; reductions around it and the prime search of key generation were not reviewed; the padding check of OAEP gives one single error |
| scrypt, Argon2d, second half of Argon2id | **yes**, by the definition of the algorithms |
| `field`, `point`, `failure`, classical ciphers | **yes**: study code; never give it a private key |

## Secrets

- `key` is always a reference: `file:`, `text-file:`, `hex-file:`, `base64-file:`, `env:`, `hex-env:`, `base64-env:`. A key written in the call is
  refused, and its text is replaced by asterisks in the model's reply before it reaches the history, the session file and the log.
- Secret results (random bytes, derived keys, private keys, shared secrets, decrypted data) go only to the file in `out`: new, mode 0600,
  never overwriting. The answer gives the path, not the content. On Windows the mode is not applied.
- The log also hides `input` of `encrypt` and `mac`. **The session keeps it**, because it is part of the conversation: for private text use `input_file`.
- What the user types in the chat, or what the model reads from a file with `Read`, is in the session like any other text. The tool cannot take it back.
- Private keys are written without a password (PKCS#8 PEM).
- `encrypt` draws the nonce itself and puts it before the ciphertext; it does not accept one from the call.

## Matrix

"Tested" means checked against the official vectors or another implementation (see Tests). "Catalogue" means that it is described here and not implemented.

| Level | Item | State |
|---|---|---|
| 1 Encodings | hex, base32, base32hex, base58, base58check, base64, base64url, base85, ascii85, URL, punycode, IDNA labels, UTF-8, UTF-16 | implemented and tested |
| 1 | full IDNA mapping (case and Unicode normalization tables) | out |
| 1 Compression | deflate, zlib, gzip | implemented and tested |
| 1 | LZ4, zstd, brotli | out |
| 1 Checksums | CRC-32, CRC-32C, CRC-16 (CCITT-FALSE), Adler-32 | implemented and tested |
| 2 Integers | fixed-size integers up to 4096 bits, Montgomery multiplication, windowed exponentiation, inverse by Fermat, Miller-Rabin | implemented and tested |
| 2 | Karatsuba, Barrett, constant-time binary gcd inverse | catalogue |
| 3 Field | any odd modulus up to 4096 bits: add, subtract, multiply, power, inverse, Legendre, square root (Tonelli-Shanks) | implemented and tested |
| 3 | 2^255 - 19 in five 51-bit limbs | implemented and tested |
| 3 | special reduction for each NIST prime | catalogue (Montgomery serves all) |
| 3 | binary fields for curves (sect*) | out |
| 4 Curve forms | short Weierstrass: P-256, P-384, P-521, secp256k1 | implemented and tested |
| 4 | Montgomery curve25519 and twisted Edwards ed25519, with the map between them | implemented and tested |
| 4 | Curve448, Ed448, Brainpool, P-224 | catalogue |
| 4 | pairing curves (BN254, BLS12-381) | out |
| 5 Coordinates | affine, Jacobian, homogeneous projective with complete formulas (Renes, Costello, Batina), extended Edwards, X:Z of the ladder | implemented and tested |
| 5 | co-Z, López-Dahab | catalogue |
| 6 Scalar multiplication | double-and-add, wNAF (5), affine, Montgomery ladder, fixed window with full table read; `point` with `operation=methods` compares them | implemented and tested |
| 6 | fixed-base comb, GLV endomorphism, Pippenger for many points | catalogue |
| 6 | scalar or point blinding | catalogue |
| 7 Hash-to-curve | RFC 9380: SSWU for P-256, P-384, P-521, SSWU with isogeny for secp256k1, Elligator 2 for edwards25519 (all `_RO_`) | implemented and tested |
| 7 | the `_NU_` variants, ristretto255 | catalogue |
| 8 Hashes | MD5, SHA-1, SHA-2, SHA-3, SHAKE, BLAKE2b, BLAKE2s | implemented and tested |
| 8 | BLAKE3, RIPEMD-160, KMAC, cSHAKE | out |
| 8 MAC | HMAC, keyed BLAKE2, AES-CMAC | implemented and tested |
| 8 Derivation | HKDF, PBKDF2, scrypt, Argon2d, Argon2i, Argon2id | implemented and tested |
| 8 | bcrypt | out |
| 9 Block cipher | AES-128, AES-192, AES-256, with processor instructions or tables | implemented and tested |
| 9 | DES, 3DES, Camellia | out |
| 9 Modes with authentication | GCM, GCM-SIV, CCM, key wrap (KW), ChaCha20-Poly1305, XChaCha20-Poly1305 | implemented and tested |
| 9 | OCB, EAX, SIV (RFC 5297) | catalogue |
| 9 Modes without authentication | CBC, CTR, XTS (with ciphertext stealing), ECB | implemented and tested |
| 9 | CFB, OFB | catalogue |
| 10 RSA | key generation (2048, 3072, 4096), CRT with result check, OAEP, PSS, PKCS#1 v1.5 signatures | implemented and tested |
| 10 | PKCS#1 v1.5 encryption | out (padding oracle) |
| 10 | multi-prime, blinding | catalogue |
| 10 Curve schemes | ECDH, ECDSA (deterministic, RFC 6979), Schnorr (BIP 340), X25519, Ed25519 | implemented and tested |
| 10 | Ed25519ph, Ed25519ctx, batch verification, MuSig2, FROST | catalogue (MuSig2 with the BIP-327 vectors and FROST with RFC 9591 live in the advanced lab, `katana advcrypto`) |
| 10 Hybrid | HPKE base mode, X25519 + HKDF-SHA256 + ChaCha20-Poly1305 | implemented and tested |
| 10 | HPKE with PSK or Auth, finite-field Diffie-Hellman, TLS, X.509 certificates | out |
| 10 Key files | PKCS#8 and SPKI in PEM and DER; reads the older RSA and EC private formats | implemented and tested |
| 10 | keys with a password, JWK, OpenSSH format | out |
| 11 Classic failures | ECDSA nonce reuse, AEAD nonce reuse, CBC padding oracle, ECB patterns, hash length extension, RSA CRT fault, close primes (Fermat), small exponent without padding, invalid curve, MD5 collision | implemented and tested (`action=failure`, on data made by the demonstration itself) |
| 11 | biased nonces by lattices, Bleichenbacher on PKCS#1 v1.5, Wiener, timing attacks | catalogue |
| 12 Classical ciphers | Caesar, ROT13, ROT47, Atbash, affine, Vigenère, Beaufort, Playfair, rail fence, columnar, XOR, RC4 | implemented and tested |
| 12 | Hill, ADFGVX, Enigma | out |
| 13 | post-quantum and quantum algorithms | out (separate work) |

## Behaviour worth knowing

- `verify` for RSA-PSS accepts any salt length, as system tools do. Signing uses a salt as long as the hash.
- Ed25519 `verify` refuses public keys with a small-order part, which is stricter than RFC 8032 requires.
- ECDSA signatures are written in DER; `verify` takes DER or the raw `r | s`.
- RSA keys below 2048 bits can verify (marked as weak) but not sign, encrypt or decrypt.
- AES-XTS takes 32 or 64-byte keys and data of 16 bytes or more; CBC uses PKCS#7 padding.
- Defaults: Argon2id 3 passes, 64 MiB, 4 lanes; scrypt N = 2^17, r = 8, p = 1; PBKDF2 600000 rounds; 32 bytes.
- Limits: 1 GiB in memory (hash, checksum, HMAC and keyed BLAKE2 stream files of any size), 1 GiB for the memory of Argon2.
- `KATANA_MODULES=-crypto` removes the tool.

## Tests

| What | How |
|---|---|
| `Crypto` `action=selftest` | official vectors compiled into the binary (`src/compute/cytest.c`), plus a round trip for each cipher and key type |
| `sh tools/tooltest/crypto.sh ./katana` | the tool from outside: `openssl` and `python3` on the other side, secrets absent from output and log, file modes, no overwriting |
| `sh tools/cryptotest/run.sh DIR` | the full batteries: downloads the NIST CAVP, Wycheproof, RFC, BIP 340 and HPKE vectors into `DIR`, builds `src/compute/` as a library and compares; needs Python with `cryptography` |

## Files

`cybase.c` (buffers, wiping, randomness), `codec.c`, `deflate.c`, `hash.c`, `kdf.c`, `aead.c`, `modes.c` (other AES modes, HPKE), `cymp.c` (64-bit word
loops and Montgomery, also used by `src/auth/`, `Calc`, `ChainLab` and the advanced lab), `ecc.c`, `ed25519.c`, `rsa.c`, `keyfile.c`, `h2c.c`, `classic.c`, `ecstudy.c`, `failures.c`, `cytest.c`, `cytables.inc`; the tool is `src/tools/crypto.c`.
The decompressor is the one in `src/vision/png.c`, which can now also grow its output.
