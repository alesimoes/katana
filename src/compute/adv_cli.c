/* compute/adv_cli.c: katana advcrypto - o laboratorio de criptografia avancada no binario.
 *   katana advcrypto test [-v] [grupo]   roda os testes (vetores publicos onde existem); semente fixa
 *   katana advcrypto list [--md]         a matriz nivel x item x estado (a mesma de docs/compute/crypto-advanced.md)
 *   katana advcrypto shamir-split <hex> <n> <k>     divide um segredo em n partes, k recompoem
 *   katana advcrypto shamir-join <x:hex> ...        recompoe
 *   katana advcrypto merkle-root <arquivo> ...      raiz de Merkle (RFC 6962) dos arquivos, na ordem dada
 * AVISO: codigo de estudo e desenvolvimento, nao auditado. Nao use para proteger dado real. */

typedef struct { int level; const char *item, *status, *where, *note; } AdvCatalog;
/* estado: "tested" = implementado e testado aqui; "catalog" = so descrito; "out" = fora */
static const AdvCatalog adv_catalog[] = {
    { 1, "Fixed-size multi-precision integers (up to 2176 bits), Montgomery multiplication, modular exponentiation", "tested", "adv_bn.c", "cross-checked against schoolbook division" },
    { 1, "Modular inverse (Fermat and extended Euclid), gcd", "tested", "adv_bn.c", "" },
    { 1, "Miller-Rabin primality test, random prime generation", "tested", "adv_bn.c", "Mersenne primes 2^127-1, 2^521-1" },
    { 1, "Integer k-th root", "tested", "adv_attack.c", "used by the RSA attacks" },
    { 1, "Binary fields GF(2^8), GF(2^7); polynomials over GF(2^m)", "tested", "adv_share.c, adv_pq.c", "FIPS 197 product example" },
    { 1, "Short Weierstrass curves over prime fields (Jacobian): P-256, BLS12-381 G1", "tested", "adv_ec.c", "generators on curve, order check" },
    { 1, "Extension tower Fp2/Fp6/Fp12 and Frobenius for BLS12-381", "tested", "adv_pairing.c", "Frobenius checked against x^p" },
    { 1, "Polynomial ring Z_q[x]/(x^n+1), schoolbook negacyclic product", "tested", "adv_he.c", "" },
    { 1, "Lagrange interpolation over a prime field", "tested", "adv_share.c", "" },
    { 1, "Supersingular curves over Fp2, Velu isogenies, j-invariant (p = 431)", "tested", "adv_pq.c", "toy size" },
    { 1, "Number-theoretic transform for ring products", "catalog", "", "belongs with the FIPS 203/204 module" },
    { 1, "Lattice reduction (LLL, BKZ)", "out", "", "" },
    { 1, "Schoof point counting on elliptic curves over F_p (p < 2^62)", "tested", "adv_schoof.c", "against direct Legendre counts; no SEA" },
    { 1, "Quadratic sieve with multiple polynomials (MPQS), up to ~37 digits", "tested", "adv_qsieve.c", "F6, M101, M103 published factorizations" },
    { 1, "Index calculus, number field sieve", "out", "", "" },

    { 2, "SHA-256, HMAC-SHA256, HKDF", "tested", "hash.c, kdf.c", "FIPS 180-4, RFC 4231, RFC 5869 vectors" },
    { 2, "Keccak: SHA3-256, SHAKE128, SHAKE256", "tested", "hash.c", "FIPS 202 vectors" },
    { 2, "ChaCha20 stream cipher", "tested", "aead.c", "RFC 8439 vector" },
    { 2, "expand_message_xmd, hash_to_field, simplified SWU hash-to-curve for P-256", "tested", "adv_ec.c", "RFC 9380 J.1.1 vector" },
    { 2, "Hash to BLS12-381 G1 by try-and-increment", "tested", "adv_pairing.c", "didactic; not the RFC 9380 suite" },
    { 2, "RFC 9380 hash-to-curve for BLS12-381 G1 (SSWU + 11-isogeny)", "tested", "adv_h2c_bls.c", "RFC 9380 J.9.1 vectors" },
    { 2, "RFC 9380 hash-to-curve for BLS12-381 G2 (3-isogeny over Fp2)", "catalog", "", "needed for min-pubkey BLS (Ethereum)" },
    { 2, "Fiat-Shamir transcript", "tested", "adv_ec.c", "used by every proof" },
    { 2, "Pedersen commitment", "tested", "adv_zk.c", "" },
    { 2, "Merkle tree with domain-separated leaves and nodes, inclusion proofs", "tested", "adv_proto.c", "RFC 6962 test-tree roots" },
    { 2, "Merkle consistency proofs, sparse Merkle trees, Verkle trees", "catalog", "", "" },
    { 2, "Ate pairing on BLS12-381 (affine Miller loop, plain final exponentiation)", "tested", "adv_pairing.c", "bilinearity and order; no public vector" },
    { 2, "KZG polynomial commitment", "tested", "adv_pairing.c", "single-party setup" },
    { 2, "Deterministic test generator and system random source", "tested", "adv_base.c", "system source only (cybase.c), never a substitute" },
    { 2, "Toy Feistel block cipher with CBC (attack target only)", "tested", "adv_attack.c", "not a real cipher" },

    { 3, "Shamir secret sharing over GF(2^8) and over a prime field", "tested", "adv_share.c", "" },
    { 3, "Feldman verifiable secret sharing", "tested", "adv_share.c", "" },
    { 3, "Proactive share refresh (every participant deals a sharing of zero)", "tested", "adv_dkg.c", "" },
    { 3, "Pedersen verifiable secret sharing (hiding commitments)", "catalog", "", "" },
    { 3, "ECDSA with deterministic nonce (RFC 6979)", "tested", "adv_ec.c", "RFC 6979 A.2.5 vector" },
    { 3, "Schnorr signature", "tested", "adv_sig.c", "own challenge format" },
    { 3, "n-of-n multisignature with key aggregation (three rounds)", "tested", "adv_sig.c", "" },
    { 3, "BIP-340 Schnorr signatures on secp256k1", "tested", "adv_musig2.c", "all 19 official vectors" },
    { 3, "Two-round multisignature MuSig2 (BIP-327): KeyAgg, tweaks, NonceAgg, Sign, PartialSigVerify, SigAgg", "tested", "adv_musig2.c", "BIP-327 vectors; NonceGen not implemented" },
    { 3, "FROST threshold Schnorr signature (P-256, SHA-256)", "tested", "adv_sig.c", "RFC 9591 E.4 vector; dealer key generation" },
    { 3, "Distributed key generation (Pedersen DKG) for FROST", "tested", "adv_dkg.c", "property tests; no public vector" },
    { 3, "Threshold ECDSA", "out", "", "" },
    { 3, "BLS signatures: single, same-message multisignature, proof of possession, distinct-message aggregate, threshold", "tested", "adv_pairing.c", "not interoperable with the standard suites" },
    { 3, "Blind Schnorr signature", "tested", "adv_sig.c", "insecure under parallel sessions (ROS)" },
    { 3, "Blind RSA signature (Chaum, full-domain hash)", "tested", "adv_sig.c", "512-bit test key; not RFC 9474" },
    { 3, "Verifiable random function ECVRF-P256-SHA256-TAI", "tested", "adv_sig.c", "RFC 9381 example 10" },
    { 3, "Paillier additively homomorphic encryption", "tested", "adv_he.c", "512-bit test key" },
    { 3, "BGV-style lattice homomorphic encryption: sum and one product", "tested", "adv_he.c", "n = 256, not secure" },
    { 3, "Relinearization, modulus switching, bootstrapping; CKKS, TFHE", "catalog", "", "" },
    { 3, "Unstructured-LWE KEM in the shape of FrodoKEM-640-SHAKE", "tested", "adv_pq.c", "self-consistency only; no official vectors" },
    { 3, "Niederreiter KEM over a binary Goppa code (n = 127, t = 8)", "tested", "adv_pq.c", "toy parameters" },
    { 3, "Code-based schemes at real parameters, quasi-cyclic codes", "catalog", "", "" },
    { 3, "SIDH key exchange (p = 431)", "tested", "adv_pq.c", "scheme broken in 2022; study only" },
    { 3, "Other isogeny schemes (commutative group action, isogeny signatures)", "catalog", "", "" },
    { 3, "Ring and group signatures", "catalog", "", "" },

    { 4, "Schnorr proof of knowledge, Chaum-Pedersen equality proof, opening proof", "tested", "adv_zk.c", "" },
    { 4, "Bit proof (OR composition) and bit-decomposition range proof", "tested", "adv_zk.c", "linear size" },
    { 4, "Bulletproofs inner-product argument", "tested", "adv_zk.c", "n = 8; vectors not hidden" },
    { 4, "Bulletproofs range proof (full, aggregated)", "tested", "adv_bulletproofs.c", "properties and the paper's proof size; no public vector" },
    { 4, "Groth16 SNARK over BLS12-381 with R1CS and QAP (didactic)", "tested", "adv_snark.c", "QAP equals the published example; single-party setup" },
    { 4, "STARK with FRI and Merkle commitments (didactic, STARK 101)", "tested", "adv_stark.c", "published a(1022); 32-bit field, 8 queries" },
    { 4, "Production proof systems (PLONK, circuit compilers, recursion)", "out", "", "" },
    { 4, "Union-find decoder for the toric code (quantum error correction)", "tested", "adv_ufdecoder.c", "(d-1)/2 guarantee exhaustive; threshold crossing" },
    { 4, "Additive sharing with Beaver-triple multiplication, three parties", "tested", "adv_mpc.c", "semi-honest; dealer triples" },
    { 4, "Authenticated shares (MACs), malicious security, triple generation", "catalog", "", "" },
    { 4, "1-of-2 oblivious transfer (Chou-Orlandi)", "tested", "adv_mpc.c", "semi-honest" },
    { 4, "Yao garbled AND gate delivered with oblivious transfer", "tested", "adv_mpc.c", "one gate" },
    { 4, "Full garbled circuits, OT extension, secret-sharing circuit protocols, private set intersection", "catalog", "", "" },
    { 4, "OPRF, base mode (P-256, SHA-256)", "tested", "adv_mpc.c", "RFC 9497 A.3.1.1 vector" },
    { 4, "Verifiable and partially-oblivious OPRF modes", "catalog", "", "the equality proof they need is present" },
    { 4, "Triple-DH authenticated key agreement with signed prekey", "tested", "adv_proto.c", "structure only; own primitives" },
    { 4, "Double ratchet with skipped message keys", "tested", "adv_proto.c", "structure only; own primitives" },
    { 4, "Password-authenticated key exchange, handshake frameworks, group messaging key trees", "catalog", "", "" },

    { 5, "Frequency analysis of Caesar and Vigenere ciphers", "tested", "adv_attack.c", "own example" },
    { 5, "Stream cipher nonce reuse", "tested", "adv_attack.c", "own example" },
    { 5, "ECDSA nonce reuse: private key recovery", "tested", "adv_attack.c", "own example" },
    { 5, "RSA with e = 3 and no padding: integer cube root", "tested", "adv_attack.c", "own example" },
    { 5, "RSA with close primes: Fermat factorization", "tested", "adv_attack.c", "own example" },
    { 5, "CBC padding oracle", "tested", "adv_attack.c", "against the toy block cipher" },
    { 5, "Length extension on hash(key || message)", "tested", "adv_attack.c", "own example" },
    { 5, "Early-exit comparison leak", "tested", "adv_attack.c", "operation count stands in for time" },
    { 5, "Discrete log in a small group: baby-step giant-step", "tested", "adv_attack.c", "32-bit prime" },
    { 5, "Small private exponent, broadcast and common-modulus RSA attacks, PKCS#1 v1.5 oracle", "catalog", "", "" },
    { 5, "Pollard rho, Pohlig-Hellman, invalid-curve and small-subgroup attacks", "catalog", "", "" },
    { 5, "Biased-nonce lattice attack, structural attack on SIDH", "out", "", "need lattice reduction / heavy machinery" },

    { 6, "Constant-time compare, branch-free select, masked swap, full-scan table lookup", "tested", "adv_ct.c", "functional tests only" },
    { 6, "Montgomery ladder scalar multiplication", "tested", "adv_ct.c", "constant structure; field arithmetic below is not" },
    { 6, "Implicit rejection without branching in KEM decapsulation", "tested", "adv_pq.c", "" },
    { 6, "Authentication tags compared in constant time; state committed only after authentication", "tested", "adv_proto.c", "double ratchet" },
    { 6, "Constant-time big-integer and field arithmetic across the lab", "out", "", "the lab is variable-time by design" },
    { 6, "Statistical timing verification, cache/power/fault side channels", "out", "", "" },
};
static const char *adv_level_name(int l) {
    static const char *n[] = { "", "1 Base mathematics", "2 Primitives", "3 Schemes", "4 Protocols and proofs", "5 Study attacks", "6 Constant-time implementation" };
    return n[l];
}
static int adv_list(int md) {
    int n = (int)(sizeof adv_catalog / sizeof *adv_catalog), cnt[3] = { 0 }, last = 0;
    for (int i = 0; i < n; i++) {
        const AdvCatalog *c = &adv_catalog[i];
        const char *st = !strcmp(c->status, "tested") ? "implemented and tested" : !strcmp(c->status, "catalog") ? "catalog only" : "out";
        cnt[!strcmp(c->status, "tested") ? 0 : !strcmp(c->status, "catalog") ? 1 : 2]++;
        if (md) {
            if (c->level != last) printf("\n### Level %s\n\n| Item | Status | File | Notes |\n|---|---|---|---|\n", adv_level_name(c->level));
            printf("| %s | %s | %s | %s |\n", c->item, st, *c->where ? c->where : "-", *c->note ? c->note : "-");
        } else {
            if (c->level != last) printf("\n%s\n", adv_level_name(c->level));
            printf("  [%-7s] %s%s%s%s\n", c->status, c->item, *c->note ? " (" : "", c->note, *c->note ? ")" : "");
        }
        last = c->level;
    }
    printf("\n%d implemented and tested, %d catalog only, %d out. Study code: not audited, not constant-time.\n", cnt[0], cnt[1], cnt[2]);
    return 0;
}

typedef struct { const char *name; void (*fn)(void); } AdvTestGroup;
static const AdvTestGroup adv_tests[] = {
    { "base", adv_base_test }, { "bignum", adv_bn_test }, { "curves", adv_ec_test }, { "ct", adv_ct_test }, { "sharing", adv_share_test },
    { "zk", adv_zk_test }, { "signatures", adv_sig_test }, { "pairings", adv_pairing_test }, { "homomorphic", adv_he_test },
    { "mpc", adv_mpc_test }, { "protocols", adv_proto_test }, { "postquantum", adv_pq_test }, { "attacks", adv_attack_test },
    { "musig2", adv_musig2_test }, { "h2c-bls", adv_h2c_bls_test }, { "dkg", adv_dkg_test },
    { "bulletproofs", adv_bulletproofs_test }, { "snark", adv_snark_test },
    { "stark", adv_stark_test }, { "schoof", adv_schoof_test }, { "qsieve", adv_qsieve_test }, { "uf-decoder", adv_ufdecoder_test },
};
static int adv_run_tests(const char *only, int verbose) {
    int ran = 0;
    adv_t_n = adv_t_fail = 0; adv_t_verbose = verbose;
    adv_rng_seed("katana-advcrypto-selftest");
    for (size_t i = 0; i < sizeof adv_tests / sizeof *adv_tests; i++) {
        if (only && strcmp(only, adv_tests[i].name)) continue;
        int before = adv_t_n, fb = adv_t_fail;
        adv_tests[i].fn(); ran++;
        printf("%-12s %3d checks, %d failures\n", adv_tests[i].name, adv_t_n - before, adv_t_fail - fb);
    }
    adv_rng_system();
    if (!ran) { printf("advcrypto: no test group named '%s'\n", only); return 2; }
    printf("advcrypto: %d checks, %d failures (study code: not audited, not constant-time)\n", adv_t_n, adv_t_fail);
    return adv_t_fail ? 1 : 0;
}

static int adv_cmd_shamir_split(int argc, char **argv) {
    uint8_t secret[256], shares[255 * 256]; char hx[513];
    if (argc != 3) { printf("usage: katana advcrypto shamir-split <hex-secret> <n> <k>\n"); return 2; }
    int len = adv_unhex(argv[0], secret, 256), n = atoi(argv[1]), k = atoi(argv[2]);
    if (len < 1 || n < 2 || n > 255 || k < 2 || k > n) { printf("advcrypto: need a hex secret of 1..256 bytes and 2 <= k <= n <= 255\n"); return 2; }
    adv_shamir256_split(secret, len, n, k, shares);
    for (int i = 0; i < n; i++) { adv_hex(shares + i * len, len, hx); printf("%d:%s\n", i + 1, hx); }
    return 0;
}
static int adv_cmd_shamir_join(int argc, char **argv) {
    uint8_t xs[255], ys[255 * 256], out[256]; char hx[513]; int len = -1;
    if (argc < 2 || argc > 255) { printf("usage: katana advcrypto shamir-join <x:hex> <x:hex> ...\n"); return 2; }
    for (int i = 0; i < argc; i++) {
        const char *c = strchr(argv[i], ':'); int x = atoi(argv[i]);
        int l = c ? adv_unhex(c + 1, ys + i * (len < 0 ? 0 : len), 256) : 0;
        if (!c || x < 1 || x > 255 || l < 1 || (len >= 0 && l != len)) { printf("advcrypto: bad share '%s'\n", argv[i]); return 2; }
        for (int j = 0; j < i; j++) if (xs[j] == x) { printf("advcrypto: share %d given twice\n", x); return 2; }
        len = l; xs[i] = (uint8_t)x;
    }
    adv_shamir256_join(xs, ys, argc, len, out); adv_hex(out, len, hx); printf("%s\n", hx);
    return 0;
}
static int adv_cmd_merkle_root(int argc, char **argv) {
    static AdvLeaf leaves[256]; uint8_t root[32]; char hx[65]; int rc = 0;
    if (argc < 1 || argc > 256) { printf("usage: katana advcrypto merkle-root <file> ... (up to 256)\n"); return 2; }
    for (int i = 0; i < argc && !rc; i++) {
        FILE *f = fopen(argv[i], "rb"); long sz = -1;
        if (f && !fseek(f, 0, SEEK_END)) { sz = ftell(f); rewind(f); }
        uint8_t *buf = sz >= 0 ? (uint8_t *)malloc((size_t)sz + 1) : NULL;
        if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { printf("advcrypto: cannot read %s\n", argv[i]); rc = 1; free(buf); buf = NULL; }
        if (f) fclose(f);
        leaves[i].p = buf; leaves[i].n = buf ? (size_t)sz : 0;
    }
    if (!rc) { adv_merkle_root(leaves, (size_t)argc, root); adv_hex(root, 32, hx); printf("%s\n", hx); }
    for (int i = 0; i < argc; i++) free((void *)leaves[i].p);
    return rc;
}

static int adv_main(int argc, char **argv) {
    if (argc >= 1 && !strcmp(argv[0], "test")) {
        int verbose = 0; const char *only = NULL;
        for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "-v")) verbose = 1; else only = argv[i]; }
        return adv_run_tests(only, verbose);
    }
    if (argc >= 1 && !strcmp(argv[0], "list")) return adv_list(argc >= 2 && !strcmp(argv[1], "--md"));
    if (argc >= 1 && !strcmp(argv[0], "shamir-split")) return adv_cmd_shamir_split(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "shamir-join")) return adv_cmd_shamir_join(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "merkle-root")) return adv_cmd_merkle_root(argc - 1, argv + 1);
    printf("katana advcrypto: advanced cryptography lab (study code: not audited, not constant-time)\n"
           "  katana advcrypto test [-v] [group]            run the self-tests (public vectors where they exist)\n"
           "  katana advcrypto list [--md]                  level x item x status matrix\n"
           "  katana advcrypto shamir-split <hex> <n> <k>   split a secret into n shares, any k recover it\n"
           "  katana advcrypto shamir-join <x:hex> ...      recover the secret\n"
           "  katana advcrypto merkle-root <file> ...       Merkle root (RFC 6962 hashing) of the files, in order\n"
           "docs: docs/compute/crypto-advanced.md\n");
    return argc ? 2 : 0;
}
