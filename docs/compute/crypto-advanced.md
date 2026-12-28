# Advanced cryptography lab (`katana advcrypto`)

Protocols and advanced primitives written from scratch in C, inside the katana binary, for study and development:
secret sharing, threshold and multi-signatures, pairings and BLS, zero-knowledge proofs, homomorphic encryption,
multi-party computation, OPRF, blind signatures, VRF, Merkle trees, authenticated key agreement and the double ratchet,
other post-quantum families, textbook cryptanalysis, and the constant-time techniques.

It does not cover the classic layer (hashes, AES, RSA, curves, signatures as products) nor the standardized
post-quantum schemes (FIPS 203/204/205); those live in their own modules. The lab is a
katana module: it lives in `src/advcrypto/` (`all.c` includes the parts), its only entry point is `adv_main`, and
nothing outside the folder uses it. Hashes, HMAC, HKDF, ChaCha20, the 64-bit word loops and BIP-340 Schnorr come from
`src/compute/`. The module is `advcrypto` (`src/modules/advcrypto.c`, `katana module off advcrypto`); it needs `crypto`.

## Read this first

- **Not audited.** Nobody outside has reviewed this code. Do not protect real data with it.
- **Not constant-time.** The big-integer and curve arithmetic branches on secret data. Level 6 shows the techniques
  (compare, select, swap, table scan, ladder, implicit rejection) and applies them at a few call sites; it does not
  make the lab constant-time, and nothing was checked with a timing-analysis tool.
- **Toy parameters where noted.** Paillier and blind RSA are tested with 512-bit moduli; the lattice scheme uses
  n = 256; the Goppa code has n = 127; SIDH uses p = 431. They show the structure, not a security level.
- **Didactic only** (do not treat as an implementation of the named standard):
  - The BLS signatures of `adv_pairing.c` hash to the curve by try-and-increment (kept as an example). The RFC 9380
    G1 suite is in `adv_h2c_bls.c` and checked against the RFC vectors; the G2 suite (used by Ethereum) is not done.
  - KZG and the Groth16 SNARK use a one-party setup: whoever ran it knows the trapdoor (the SNARK test shows the
    forgery).
  - The STARK uses a 32-bit field and 8 queries: the structure of a real STARK, a few bits of soundness per query.
  - Bulletproofs run over P-256 with generators derived by hash; there is no public vector for that choice and the
    proofs do not interoperate with any library.
  - The DKG runs every participant in one process; a wrong share is detected and blamed, without the complaint round.
  - MuSig2 has no NonceGen: the tests use the nonces of the vectors. Reusing a secret nonce gives away the key.
  - The LWE KEM follows the parameters and structure of FrodoKEM-640-SHAKE but was not checked against the official
    vectors and does not pack bytes as the specification does.
  - The key agreement and the double ratchet follow the structure of the published protocols with other primitives
    (P-256, HKDF-SHA256, ChaCha20 with truncated HMAC); they do not talk to any real implementation.
  - Blind Schnorr is breakable under parallel sessions; blind RSA is plain full-domain hash, not RFC 9474.
  - SIDH was broken in 2022 and is here only to study isogenies.
  - MPC, oblivious transfer and the garbled gate assume parties that follow the protocol (semi-honest).
- **Attacks are teaching material.** Each one runs against an example built in the same file with the flaw planted
  on purpose (a classical cipher, a repeated nonce, unpadded RSA, close primes, a padding oracle on a toy block
  cipher, a badly built MAC, an early-exit compare, a small group). None targets a real system or format.
- The system random source is `/dev/urandom`; where it is missing (Windows) commands that need randomness stop
  with an error instead of producing predictable keys. Tests use a fixed-seed generator and are reproducible.

## Commands

```
katana advcrypto test [-v] [group]            self-tests; groups: base bignum curves ct sharing zk signatures
                                              pairings homomorphic mpc protocols postquantum attacks musig2
                                              h2c-bls dkg bulletproofs snark stark schoof qsieve uf-decoder
katana advcrypto list [--md]                  the matrix below, from the table compiled into the binary
katana advcrypto shamir-split <hex> <n> <k>   split a secret (1..256 bytes) into n shares over GF(2^8)
katana advcrypto shamir-join <x:hex> ...      recover it from k shares
katana advcrypto merkle-root <file> ...       Merkle root (RFC 6962 hashing) of the files, in order
```

`test` runs 224 checks in about 16 s of CPU (most of it in the Bulletproofs group) and needs no model.

## Public test vectors used

| What | Source |
|---|---|
| SHA-256, HMAC-SHA256, HKDF | FIPS 180-4, RFC 4231 case 2, RFC 5869 case 1 |
| SHA3-256, SHAKE128, SHAKE256 | FIPS 202 (empty input) |
| ChaCha20 block | RFC 8439 section 2.3.2 |
| ECDSA P-256 with deterministic nonce | RFC 6979 A.2.5 ("sample", SHA-256): k, r, s |
| Hash to curve P-256 (SSWU) | RFC 9380 J.1.1 (empty message) |
| FROST(P-256, SHA-256) | RFC 9591 E.4: nonce, commitment, binding factor, signature share, signature |
| ECVRF-P256-SHA256-TAI | RFC 9381 B.1 example 10: proof and output |
| OPRF(P-256, SHA-256), base mode | RFC 9497 A.3.1.1: blinded element, evaluation, output |
| Merkle tree | RFC 6962 hashing; roots of the public 8-leaf test tree |
| GF(2^8) product | FIPS 197 example |
| BLS12-381 constants | derived from the curve parameter and checked (r, p, cofactor, subgroup orders) |
| Hash to curve BLS12-381 G1 (SSWU + 11-isogeny) | RFC 9380 J.9.1: u, Q0 and P for all 5 messages |
| BIP-340 Schnorr (secp256k1) | all 19 rows of the official `test-vectors.csv` (sign and verify) |
| MuSig2 | BIP-327 vectors: KeyAgg, NonceAgg, Sign, PartialSigVerify (accept and reject), tweaks, SigAgg |
| Groth16 QAP | the published example x^3 + x + 5 = 35 ("Quadratic Arithmetic Programs: from Zero to Hero"): A polynomials and h(x) |
| STARK | STARK 101 published value a(1022) = 2338775057 |
| Quadratic sieve | published factorizations of 2^64 + 1, 2^101 - 1, 2^103 - 1 |
| Schoof | direct Legendre counts on 54 random curves; N P = O on 40- and 61-bit primes |
| Union-find decoder | the (d-1)/2 guarantee, exhaustive for L = 5 and L = 7; failure curves crossing between 8% and 12% (published threshold about 9.9%) |

Everything else (pairing, BLS, KZG, Bulletproofs, DKG, the Groth16 prover and verifier, homomorphic schemes, MPC, key agreement, ratchet, the post-quantum
studies, attacks) is tested by properties: round trips, algebraic identities, rejection of tampered inputs. That is
weaker evidence than a public vector and is marked in the notes column.

## Matrix: level x item x status

Status is one of **implemented and tested** (code in `src/advcrypto/`, checks in `katana advcrypto test`),
**catalog only** (described here as the next step; no code) and **out** (not planned in this lab).

### Level 1 Base mathematics

| Item | Status | File | Notes |
|---|---|---|---|
| Fixed-size multi-precision integers (up to 2176 bits), Montgomery multiplication, modular exponentiation | implemented and tested | adv_bn.c | cross-checked against schoolbook division |
| Modular inverse (Fermat and extended Euclid), gcd | implemented and tested | adv_bn.c | - |
| Miller-Rabin primality test, random prime generation | implemented and tested | adv_bn.c | Mersenne primes 2^127-1, 2^521-1 |
| Integer k-th root | implemented and tested | adv_attack.c | used by the RSA attacks |
| Binary fields GF(2^8), GF(2^7); polynomials over GF(2^m) | implemented and tested | adv_share.c, adv_pq.c | FIPS 197 product example |
| Short Weierstrass curves over prime fields (Jacobian): P-256, BLS12-381 G1 | implemented and tested | adv_ec.c | generators on curve, order check |
| Extension tower Fp2/Fp6/Fp12 and Frobenius for BLS12-381 | implemented and tested | adv_pairing.c | Frobenius checked against x^p |
| Polynomial ring Z_q[x]/(x^n+1), schoolbook negacyclic product | implemented and tested | adv_he.c | - |
| Lagrange interpolation over a prime field | implemented and tested | adv_share.c | - |
| Supersingular curves over Fp2, Velu isogenies, j-invariant (p = 431) | implemented and tested | adv_pq.c | toy size |
| Number-theoretic transform for ring products | catalog only | - | belongs with the FIPS 203/204 module |
| Lattice reduction (LLL, BKZ) | out | - | - |
| Schoof point counting on elliptic curves over F_p (p < 2^62) | implemented and tested | adv_schoof.c | against direct Legendre counts; no SEA |
| Quadratic sieve with multiple polynomials (MPQS), up to ~37 digits | implemented and tested | adv_qsieve.c | F6, M101, M103 published factorizations |
| Index calculus, number field sieve | out | - | - |

### Level 2 Primitives

| Item | Status | File | Notes |
|---|---|---|---|
| SHA-256, HMAC-SHA256, HKDF | implemented and tested | hash.c, kdf.c | FIPS 180-4, RFC 4231, RFC 5869 vectors |
| Keccak: SHA3-256, SHAKE128, SHAKE256 | implemented and tested | hash.c | FIPS 202 vectors |
| ChaCha20 stream cipher | implemented and tested | aead.c | RFC 8439 vector |
| expand_message_xmd, hash_to_field, simplified SWU hash-to-curve for P-256 | implemented and tested | adv_ec.c | RFC 9380 J.1.1 vector |
| Hash to BLS12-381 G1 by try-and-increment | implemented and tested | adv_pairing.c | didactic; not the RFC 9380 suite |
| RFC 9380 hash-to-curve for BLS12-381 G1 (SSWU + 11-isogeny) | implemented and tested | adv_h2c_bls.c | RFC 9380 J.9.1 vectors |
| RFC 9380 hash-to-curve for BLS12-381 G2 (3-isogeny over Fp2) | catalog only | - | needed for min-pubkey BLS (Ethereum) |
| Fiat-Shamir transcript | implemented and tested | adv_ec.c | used by every proof |
| Pedersen commitment | implemented and tested | adv_zk.c | - |
| Merkle tree with domain-separated leaves and nodes, inclusion proofs | implemented and tested | adv_proto.c | RFC 6962 test-tree roots |
| Merkle consistency proofs, sparse Merkle trees, Verkle trees | catalog only | - | - |
| Ate pairing on BLS12-381 (affine Miller loop, plain final exponentiation) | implemented and tested | adv_pairing.c | bilinearity and order; no public vector |
| KZG polynomial commitment | implemented and tested | adv_pairing.c | single-party setup |
| Deterministic test generator and system random source | implemented and tested | adv_base.c | system source only (cybase.c), never a substitute |
| Toy Feistel block cipher with CBC (attack target only) | implemented and tested | adv_attack.c | not a real cipher |

### Level 3 Schemes

| Item | Status | File | Notes |
|---|---|---|---|
| Shamir secret sharing over GF(2^8) and over a prime field | implemented and tested | adv_share.c | - |
| Feldman verifiable secret sharing | implemented and tested | adv_share.c | - |
| Proactive share refresh (every participant deals a sharing of zero) | implemented and tested | adv_dkg.c | - |
| Pedersen verifiable secret sharing (hiding commitments) | catalog only | - | - |
| ECDSA with deterministic nonce (RFC 6979) | implemented and tested | adv_ec.c | RFC 6979 A.2.5 vector |
| Schnorr signature | implemented and tested | adv_sig.c | own challenge format |
| n-of-n multisignature with key aggregation (three rounds) | implemented and tested | adv_sig.c | - |
| BIP-340 Schnorr signatures on secp256k1 | implemented and tested | ecc.c | all 19 official vectors |
| Two-round multisignature MuSig2 (BIP-327): KeyAgg, tweaks, NonceAgg, Sign, PartialSigVerify, SigAgg | implemented and tested | adv_musig2.c | BIP-327 vectors; NonceGen not implemented |
| FROST threshold Schnorr signature (P-256, SHA-256) | implemented and tested | adv_sig.c | RFC 9591 E.4 vector; dealer key generation |
| Distributed key generation (Pedersen DKG) for FROST | implemented and tested | adv_dkg.c | property tests; no public vector |
| Threshold ECDSA | out | - | - |
| BLS signatures: single, same-message multisignature, proof of possession, distinct-message aggregate, threshold | implemented and tested | adv_pairing.c | not interoperable with the standard suites |
| Blind Schnorr signature | implemented and tested | adv_sig.c | insecure under parallel sessions (ROS) |
| Blind RSA signature (Chaum, full-domain hash) | implemented and tested | adv_sig.c | 512-bit test key; not RFC 9474 |
| Verifiable random function ECVRF-P256-SHA256-TAI | implemented and tested | adv_sig.c | RFC 9381 example 10 |
| Paillier additively homomorphic encryption | implemented and tested | adv_he.c | 512-bit test key |
| BGV-style lattice homomorphic encryption: sum and one product | implemented and tested | adv_he.c | n = 256, not secure |
| Relinearization, modulus switching, bootstrapping; CKKS, TFHE | catalog only | - | - |
| Unstructured-LWE KEM in the shape of FrodoKEM-640-SHAKE | implemented and tested | adv_pq.c | self-consistency only; no official vectors |
| Niederreiter KEM over a binary Goppa code (n = 127, t = 8) | implemented and tested | adv_pq.c | toy parameters |
| Code-based schemes at real parameters, quasi-cyclic codes | catalog only | - | - |
| SIDH key exchange (p = 431) | implemented and tested | adv_pq.c | scheme broken in 2022; study only |
| Other isogeny schemes (commutative group action, isogeny signatures) | catalog only | - | - |
| Ring and group signatures | catalog only | - | - |

### Level 4 Protocols and proofs

| Item | Status | File | Notes |
|---|---|---|---|
| Schnorr proof of knowledge, Chaum-Pedersen equality proof, opening proof | implemented and tested | adv_zk.c | - |
| Bit proof (OR composition) and bit-decomposition range proof | implemented and tested | adv_zk.c | linear size |
| Bulletproofs inner-product argument | implemented and tested | adv_zk.c | n = 8; vectors not hidden |
| Bulletproofs range proof (full, aggregated) | implemented and tested | adv_bulletproofs.c | properties and the paper's proof size; no public vector |
| Groth16 SNARK over BLS12-381 with R1CS and QAP (didactic) | implemented and tested | adv_snark.c | QAP equals the published example; single-party setup |
| STARK with FRI and Merkle commitments (didactic, STARK 101) | implemented and tested | adv_stark.c | published a(1022); 32-bit field, 8 queries |
| Production proof systems (PLONK, circuit compilers, recursion) | out | - | - |
| Union-find decoder for the toric code (quantum error correction) | implemented and tested | adv_ufdecoder.c | (d-1)/2 guarantee exhaustive; threshold crossing |
| Additive sharing with Beaver-triple multiplication, three parties | implemented and tested | adv_mpc.c | semi-honest; dealer triples |
| Authenticated shares (MACs), malicious security, triple generation | catalog only | - | - |
| 1-of-2 oblivious transfer (Chou-Orlandi) | implemented and tested | adv_mpc.c | semi-honest |
| Yao garbled AND gate delivered with oblivious transfer | implemented and tested | adv_mpc.c | one gate |
| Full garbled circuits, OT extension, secret-sharing circuit protocols, private set intersection | catalog only | - | - |
| OPRF, base mode (P-256, SHA-256) | implemented and tested | adv_mpc.c | RFC 9497 A.3.1.1 vector |
| Verifiable and partially-oblivious OPRF modes | catalog only | - | the equality proof they need is present |
| Triple-DH authenticated key agreement with signed prekey | implemented and tested | adv_proto.c | structure only; own primitives |
| Double ratchet with skipped message keys | implemented and tested | adv_proto.c | structure only; own primitives |
| Password-authenticated key exchange, handshake frameworks, group messaging key trees | catalog only | - | - |

### Level 5 Study attacks

| Item | Status | File | Notes |
|---|---|---|---|
| Frequency analysis of Caesar and Vigenere ciphers | implemented and tested | adv_attack.c | own example |
| Stream cipher nonce reuse | implemented and tested | adv_attack.c | own example |
| ECDSA nonce reuse: private key recovery | implemented and tested | adv_attack.c | own example |
| RSA with e = 3 and no padding: integer cube root | implemented and tested | adv_attack.c | own example |
| RSA with close primes: Fermat factorization | implemented and tested | adv_attack.c | own example |
| CBC padding oracle | implemented and tested | adv_attack.c | against the toy block cipher |
| Length extension on hash(key || message) | implemented and tested | adv_attack.c | own example |
| Early-exit comparison leak | implemented and tested | adv_attack.c | operation count stands in for time |
| Discrete log in a small group: baby-step giant-step | implemented and tested | adv_attack.c | 32-bit prime |
| Small private exponent, broadcast and common-modulus RSA attacks, PKCS#1 v1.5 oracle | catalog only | - | - |
| Pollard rho, Pohlig-Hellman, invalid-curve and small-subgroup attacks | catalog only | - | - |
| Biased-nonce lattice attack, structural attack on SIDH | out | - | need lattice reduction / heavy machinery |

### Level 6 Constant-time implementation

| Item | Status | File | Notes |
|---|---|---|---|
| Constant-time compare, branch-free select, masked swap, full-scan table lookup | implemented and tested | adv_ct.c | functional tests only |
| Montgomery ladder scalar multiplication | implemented and tested | adv_ct.c | constant structure; field arithmetic below is not |
| Implicit rejection without branching in KEM decapsulation | implemented and tested | adv_pq.c | - |
| Authentication tags compared in constant time; state committed only after authentication | implemented and tested | adv_proto.c | double ratchet |
| Constant-time big-integer and field arithmetic across the lab | out | - | the lab is variable-time by design |
| Statistical timing verification, cache/power/fault side channels | out | - | - |

70 implemented and tested, 14 catalog only, 7 out. Study code: not audited, not constant-time.

## Files

| File | Content |
|---|---|
| `src/advcrypto/adv_base.c` | `adv_` names for the hashes, HMAC, HKDF, Keccak and ChaCha20 of `hash.c`, `kdf.c` and `aead.c`; random source, test harness |
| `src/advcrypto/adv_bn.c` | big integers and modular arithmetic over the word loops of `cymp.c`, primes |
| `src/advcrypto/adv_ec.c` | Weierstrass curves, scalars, Fiat-Shamir transcript, hash to curve, ECDSA |
| `src/advcrypto/adv_ct.c` | constant-time techniques |
| `src/advcrypto/adv_share.c` | Shamir, Feldman |
| `src/advcrypto/adv_zk.c` | zero-knowledge proofs, Pedersen, inner-product argument |
| `src/advcrypto/adv_sig.c` | Schnorr, multisignature, FROST, blind signatures, VRF |
| `src/advcrypto/adv_pairing.c` | BLS12-381 pairing, BLS signatures, KZG |
| `src/advcrypto/adv_he.c` | Paillier, lattice scheme |
| `src/advcrypto/adv_mpc.c` | Beaver triples, oblivious transfer, garbled gate, OPRF |
| `src/advcrypto/adv_proto.c` | Merkle tree, key agreement, double ratchet |
| `src/advcrypto/adv_pq.c` | LWE KEM, Goppa code, SIDH toy |
| `src/advcrypto/adv_attack.c` | textbook cryptanalysis |
| `src/advcrypto/adv_musig2.c` | MuSig2 (BIP-327) and the BIP-340 vectors on secp256k1; vectors in `adv_musig2_vectors.inc` |
| `src/advcrypto/adv_h2c_bls.c` | RFC 9380 hash to BLS12-381 G1, BLS with it; constants in `adv_h2c_bls_consts.inc` |
| `src/advcrypto/adv_dkg.c` | Pedersen DKG for FROST, proactive refresh |
| `src/advcrypto/adv_bulletproofs.c` | full aggregated Bulletproofs range proof |
| `src/advcrypto/adv_snark.c` | R1CS, QAP, Groth16 |
| `src/advcrypto/adv_stark.c` | STARK 101: trace, low-degree extension, constraints, FRI, Merkle |
| `src/advcrypto/adv_schoof.c` | Schoof point counting |
| `src/advcrypto/adv_qsieve.c` | multiple-polynomial quadratic sieve |
| `src/advcrypto/adv_ufdecoder.c` | union-find decoder for the toric code |
| `src/advcrypto/adv_cli.c` | the `advcrypto` command and the matrix table |

All names carry the `adv_` / `Adv` prefix so the lab cannot collide with the rest of the compilation unit.
