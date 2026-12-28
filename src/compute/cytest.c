/* ---------- compute: conferencia com os vetores oficiais (Crypto action=selftest) ----------
 * Um ou dois vetores por algoritmo, dos RFC, do NIST e da BIP 340. As baterias completas (Wycheproof, NIST CAVP, comparacao com outras
 * bibliotecas) ficam em tools/cryptotest e precisam de rede. */
typedef struct { CyBuf *o; int n, bad; } CyT;
static void cy_t(CyT *t, const char *name, int ok) { t->n++; if (!ok) { t->bad++; cy_sayf(t->o, "FAILED: %s\n", name); } }
static int cy_ishex(const uint8_t *p, size_t n, const char *hex) { CyBuf b = {0}; const int ok = cy_hex_dec(&b, (const uint8_t *)hex, strlen(hex)) && b.n == n && !memcmp(b.p, p, n); cy_free(&b); return ok; }
static CyBuf cy_hx(const char *hex) { CyBuf b = {0}; cy_room(&b, 0)[0] = 0; cy_hex_dec(&b, (const uint8_t *)hex, strlen(hex)); return b; }
static const char *const CY_TH[CYH_N] = {      /* "abc" */
    "900150983cd24fb0d6963f7d28e17f72",
    "a9993e364706816aba3e25717850c26c9cd0d89d",
    "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7",
    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
    "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7",
    "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f",
    "4634270f707b6a54daae7530460842e20e37ed265ceee9a43e8924aa",
    "53048e2681941ef99b2e29b76b4c7dabe4c2d0c634fc6d46e0e2f13107e7af23",
    "e642824c3f8cf24ad09234ee7d3c766fc9a3a5168d0c94ad73b46fdf",
    "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532",
    "ec01498288516fc926459f58e2c6ad8df9b473cb0fc08c2596da7cf0e49be4b298d88cea927ac7f539f1edf228376d25",
    "b751850b1a57168a5693cd924b6b096e08f621827444f70d884f5d0240d2712e10e116e9192af3c91a7ec57647e3934057340b4cf408d5a56592f8274eec53f0",
    "5881092dd818bf5cf8a3ddb793fbcba74097d5c526a6d35f97b83351940f2cc8",
    "483366601360a8771c6863080cc4114d8db44530f8f1e1ee4f94ea37e78b5739d5a15bef186a5386c75744c0527e1faa9f8726e462a12a4feb06bd8801e751e4",
    "ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d17d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923",
    "508c5e8c327c14e2e1a72ba34eeb452f37458b209ed63a294d999b4c86675982",
};
static const struct { const char *key, *sig; } CY_TE[3] = {      /* RFC 6979, A.2.5 a A.2.7, "sample" */
    {"c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721",
        "efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8"},
    {"6b9d3dad2e1b8c1c05b19875b6659f4de23c3b667bf297ba9aa47740787137d896d5724e4c70a825f872c9ea60d2edf5",
        "94edbb92a5ecb8aad4736e56c691916b3f88140666ce9fa73d64c4ea95ad133c81a648152e44acf96e36dd1e80fabe4699ef4aeb15f178cea1fe40db2603138f130e740a19624526203b63"
        "51d0a3a94fa329c145786e679e7b82c71a38628ac8"},
    {"00fad06daa62ba3b25d2fb40133da757205de67f5bb0018fee8c86e1b68c7e75caa896eb32f1f47c70855836a6d16fcc1466f6d8fbec67db89ec0c08b0e996b83538",
        "00c328fafcbd79dd77850370c46325d987cb525569fb63c5d3bc53950e6d4c5f174e25a1ee9017b5d450606add152b534931d7d4e8455cc91f9b15bf05ec36e377fa00617cce7cf5064806"
        "c467f678d3b4080d6f1cc50af26ca209417308281b68af282623eaa63e5b5c0723d8b8c37ff0777b1a20f8ccb1dccc43997f1ee0e44da4a67a"},
};
static const struct { const char *suite, *p; } CY_TC[5] = {      /* RFC 9380, apendice J, "abc" */
    {"P256_XMD:SHA-256_SSWU_RO_", "0bb8b87485551aa43ed54f009230450b492fead5f1cc91658775dac4a3388a0f5c41b3d0731a27a7b14bc0bf0ccded2d8751f83493404c84a88e71ffd424212e"},
    {"P384_XMD:SHA-384_SSWU_RO_", "e02fc1a5f44a7519419dd314e29863f30df55a514da2d655775a81d413003c4d4e7fd59af0826dfaad4200ac6f60abe101f638d04d98677d65bef99aef1a12a70a4cbb9270ec55248c0453"
        "0d8bc1f8f90f8a6a859a7c1f1ddccedf8f96d675f6"},
    {"P521_XMD:SHA-512_SSWU_RO_", "002f89a1677b28054b50d15e1f81ed6669b5a2158211118ebdef8a6efc77f8ccaa528f698214e4340155abc1fa08f8f613ef14a043717503d57e267d57155cf784a4010e0be5dc8e753da8"
        "ce51091908b72396d3deed14ae166f66d8ebf0a4e7059ead169ea4bead0232e9b700dd380b316e9361cfdba55a08c73545563a80966ecbb86d"},
    {"secp256k1_XMD:SHA-256_SSWU_RO_", "3377e01eab42db296b512293120c6cee72b6ecf9f9205760bd9ff11fb3cb2c4b7f95890f33efebd1044d382a01b1bee0900fb6116f94688d487c6c7b9c8371f6"},
    {"edwards25519_XMD:SHA-512_ELL2_RO_", "31558a26887f23fb8218f143e69d5f0af2e7831130bd5b432ef23883b895839a"},
};
static const char CY_TP15_N[] = "a911245a2cfb33d8ee375df9439f74e669c03a8d9acad25bd27acf3cd8bea7eb9dbe470155c7c72782c94861f7b573cd325639fb070e9ba6e621991aefa45106182e4d264be7068035595d"
    "7549052989b3e7fd04cabc94012c1278a0ef8672b1a51dd1a9e276816ba497dea24b4febe3dd8e977707bcd230ca6fb6f8a8bff9e6ba24fbadcd93f00126b19b396a38e6ef86d18fef945b"
    "9154c1963fb488c7025953511f86d05638bfe056493730bc6778446e59cd3c5c3acf07a0a3a64943793652f10e3292aa7a6d25a03181cc6f6ba0658d909e59ce2a02bacc9766fd8c4fbd4e"
    "d9c23a866844b8a794d49e505f9f944870a71aadbe5338039825c2dff81af3";      /* NIST CAVP FIPS 186-3 */
static const char CY_TP15_M[] = "6918d6328ca0a8b64bbe81d91cdea519911b59fc2dbd53af76006fec4b18a320787135ce883b2b2edb26041bf86aa52c230b9620335b6e7f9ec08c7ed6b70823d819e9ab019e9929249f96"
    "6fdb2069311a0ddc680ac468f514d4ed873b04a6beb0985b91a0cfd8ed51b09f9e6d06da739eaa939d5a00275901c4f8cf25076339";
static const char CY_TP15_S[] = "794d0a45bc9fc6febb586e319dfa6924c888594802b9deb9668963fdb309bf02817960a7457106fc474f91601436e8954cbb6815350b2c51b53c968d2c48cc1799550d5d03b41f6e5a8c3c"
    "264d2e2fe0b5b8ff53fdcb9dd111c985cb488d7086e6548b4077ec00721c9cb500fe07a031c2030e8ad1dd0112c34ffd9091d77a187aac8661b298eee39eb615f9715c4c48a6762ede55a4"
    "66ec7f3cdb6a937cfc80188a85d8f8d3a2a80b199ce5e6375af8f02f06d706a34d9cf38318903965db54aaa7d3fa7a7ee58034cd58c8435739c8906366e2ddba293f2fb2c15f07fa495101"
    "4471e7f677d3bdacffc4c68a906e08d68b39f9010746cbacd22980cee73e8d";
static const uint64_t CY_TP15_E = 0x10001;
static const char CY_TPSS_N[] = "c6e0ed537a2d85cf1c4effad6419884d824ceabf5200e755691cb7328acd6a755fe85798502ccaec9e55d47afd0cf3258ebe920b50c5fd9d72897462bd0e459bbdf902b63d17195b2ef549"
    "08980be12aa7489f8af274b92c0cbc16aed2fa46f782d5517b666edfb2e5e5efeaff7e24965e26472e51980b0cfe457d297e6aa5dacb8e728dc6f58130f925a13275c3cace62f820db1e13"
    "cc5274c58ff4d7837671a1bf5f80d6ad8699c568df8d24dd0f152ded36ef4861f59b354bba96a076913a25facf4722737e6deed95b69a00fb2bced0feeedea4ff01a92605cfe26a6b39553"
    "d0c74e5650eb3779705e135c4b2fa518a8d4339c53efab4bb0058238def555";      /* NIST CAVP FIPS 186-3 */
static const char CY_TPSS_M[] = "81eaf473d40896dbf4deac0f35c63bd1e129147c76e7aa8d0ef921631f55a7436411079f1bcc7b98714ac2c13b5e7326e60d918db1f05ffb19da767a95bb141a84c4b73664ccebf844f360"
    "1f7c853f009b21becba11af3106f1de5827b14e9fac84b2cbf16d18c045622acb260024768e8acc4c0ae2c0bd5f60a98023828cdec";
static const char CY_TPSS_S[] = "40d59ebc6cb7b960cbda0db353f9b85d77e7c03f84447fb8e91b96a5a7377abc329d1f55c85e0dbedbc2886ce191d9e2cf3be05b33d6bbd2ba92b85eee2ff89cd6ee29cd531e42016e6aba"
    "1d620fe55e44480c033e8a59c0852dd1caffbc2ce82969e3a9f44ceff79f89993b9ebf3741b2ccab0b9516f2e128656a5b2ad5251e20c6ce0c26a14eef7ee86458942ddbe95ccc1f67b253"
    "e43e72117f49595dab5ba423496ece12825435661112666dbae71aaffd5a8f1d58db9dc02e0d70fe3ac36a87b8eeed4f20c00fd4303f9f767d03bca1a619bbe4b08e4e53b5cb69d2ba0235"
    "063e04ca392334d9979a41c42a66ca8b9721edcf76989ba89f3a170bb2e485";
static const uint64_t CY_TPSS_E = 0x10001;
static void cy_t_rsa(CyT *t, const char *name, const char *N, uint64_t e, const char *M, const char *S, int pss) {
    CyRsa *k = calloc(1, sizeof *k); if (!k) die("sem memoria"); CyBuf m = cy_hx(M), s = cy_hx(S); uint8_t h[32]; cy_hexw(k->N, 64, N); k->bits = cy_mp_bits(k->N, 64); k->n = (k->bits + 63) / 64; k->e = e; cy_hash(CYH_SHA256, m.p, m.n, h);
    int ok = pss ? cy_pss_verify(k, CYH_SHA256, h, s.p, s.n) : cy_p15_verify(k, CYH_SHA256, h, s.p, s.n); h[0] ^= 1; ok = ok && !(pss ? cy_pss_verify(k, CYH_SHA256, h, s.p, s.n) : cy_p15_verify(k, CYH_SHA256, h, s.p, s.n));
    cy_t(t, name, ok); free(k); cy_free(&m); cy_free(&s);
}
static int cy_selftest(CyBuf *o) {      /* devolve quantos falharam */
    CyT T = { o, 0, 0 }, *t = &T; uint8_t b[256], g[16]; CyBuf x = {0};
    for (int i = 0; i < CYH_N; i++) { const int n = cy_hash(i, "abc", 3, b); cy_t(t, CY_HASH[i].name, cy_ishex(b, (size_t)n, CY_TH[i])); }
    { static uint8_t big[1000]; memset(big, 'a', 1000); CyHash c; cy_hash_init(&c, CYH_SHA512); for (int i = 0; i < 1000; i++) cy_hash_add(&c, big, 1000); cy_hash_end(&c, b);
      cy_t(t, "sha512, one million a", cy_ishex(b, 64, "e718483d0ce769644e2e42c7bc15b4638e1f98b13b2044285632a803afa973ebde0ff244877ea60a4cb0432ce577c31beb009c5c2c49aa2e4eadb217ad8cc09b")); }
    cy_t(t, "crc32", cy_crc32(0, (const uint8_t *)"123456789", 9, 0xEDB88320u) == 0xCBF43926u); cy_t(t, "crc32c", cy_crc32(0, (const uint8_t *)"123456789", 9, 0x82F63B78u) == 0xE3069283u);
    cy_t(t, "crc16", cy_crc16(0xFFFF, (const uint8_t *)"123456789", 9) == 0x29B1); cy_t(t, "adler32", cy_adler(1, (const uint8_t *)"Wikipedia", 9) == 0x11E60398u);
    /* RFC 4231 caso 2; RFC 5869 A.1; RFC 7914 11 e 12; RFC 9106 5.3 */
    cy_hmac(CYH_SHA256, (const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, b); cy_t(t, "hmac-sha256", cy_ishex(b, 32, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
    { CyBuf i = cy_hx("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"), s = cy_hx("000102030405060708090a0b0c"), f = cy_hx("f0f1f2f3f4f5f6f7f8f9"); cy_hkdf(CYH_SHA256, i.p, i.n, s.p, s.n, f.p, f.n, b, 42); cy_t(t, "hkdf-sha256", cy_ishex(b, 42, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865")); cy_free(&i); cy_free(&s); cy_free(&f); }
    cy_pbkdf2(CYH_SHA256, (const uint8_t *)"passwd", 6, (const uint8_t *)"salt", 4, 1, b, 64); cy_t(t, "pbkdf2-sha256", cy_ishex(b, 64, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"));
    cy_scrypt((const uint8_t *)"password", 8, (const uint8_t *)"NaCl", 4, 1024, 8, 16, b, 64); cy_t(t, "scrypt", cy_ishex(b, 64, "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640"));
    { uint8_t p[32], s[16], k[8], a[12]; memset(p, 1, 32); memset(s, 2, 16); memset(k, 3, 8); memset(a, 4, 12); static const char *const r[3] = {"512b391b6f1162975371d30919734294f868e3be3984f3c1a13a4db9fabe4acb", "c814d9d1dc7f37aa13f0d77f2494bda1c8de6b016dd388d29952a4c4672b6ce8", "0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659"};
      for (int i = 0; i < 3; i++) { cy_argon2(i, p, 32, s, 16, k, 8, a, 12, 3, 32, 4, b, 32); cy_t(t, i == 0 ? "argon2d" : i == 1 ? "argon2i" : "argon2id", cy_ishex(b, 32, r[i])); } }
    /* GCM: caso 4 da especificacao, com e sem as instrucoes do processador; RFC 8439 2.8.2; RFC 8452 C.1; RFC 4493; RFC 3394 4.1 */
    { CyBuf k = cy_hx("feffe9928665731c6d6a8f9467308308"), iv = cy_hx("cafebabefacedbaddecaf888"), a = cy_hx("feedfacedeadbeeffeedfacedeadbeefabaddad2"), p = cy_hx("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
      for (int hw = 0; hw <= cy_aes_have(); hw++) { cy_gcm(k.p, 16, hw, iv.p, 12, a.p, a.n, p.p, p.n, b, g, 0); cy_t(t, hw ? "aes-gcm, processor instructions" : "aes-gcm, tables", cy_ishex(b, 60, "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091") && cy_ishex(g, 16, "5bc94fbc3221a5db94fae95ae7121a47")); }
      cy_free(&k); cy_free(&iv); cy_free(&a); cy_free(&p); }
    { uint8_t k[32]; for (int i = 0; i < 32; i++) k[i] = (uint8_t)(0x80 + i); CyBuf iv = cy_hx("070000004041424344454647"), a = cy_hx("50515253c0c1c2c3c4c5c6c7"); static const char m[] = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
      cy_ccp(k, iv.p, a.p, a.n, (const uint8_t *)m, 114, b, g, 0); cy_t(t, "chacha20-poly1305", cy_ishex(g, 16, "1ae10b594f09e26a7e902ecbd0600691") && cy_ishex(b, 16, "d31a8d34648e60db7b86afbc53ef7ec2")); cy_free(&iv); cy_free(&a); }
    { CyBuf k = cy_hx("01000000000000000000000000000000"), n = cy_hx("030000000000000000000000"), m = cy_hx("0100000000000000"); cy_ciph_run(CYA_SIV, k.p, 16, n.p, NULL, 0, m.p, 8, &x, 0); cy_t(t, "aes-gcm-siv", cy_ishex(x.p, x.n, "b5d839330ac7b786578782fff6013b815b287c22493a364c")); cy_free(&x); cy_free(&k); cy_free(&n); cy_free(&m); }
    { CyBuf k = cy_hx("2b7e151628aed2a6abf7158809cf4f3c"), m = cy_hx("6bc1bee22e409f96e93d7e117393172a"); cy_cmac(k.p, 16, m.p, 16, g); cy_t(t, "aes-cmac", cy_ishex(g, 16, "070a16b46b4d4144f79bdd9dd04a287c"));
      CyAes a; cy_aes_init(&a, k.p, 16, 0); cy_aes_enc(&a, m.p, b); cy_aes_dec(&a, b, b + 16); cy_t(t, "aes block (SP 800-38A)", cy_ishex(b, 16, "3ad77bb40d7a3660a89ecaf32466ef97") && !memcmp(b + 16, m.p, 16)); cy_free(&k); cy_free(&m); }
    { CyBuf k = cy_hx("000102030405060708090a0b0c0d0e0f"), m = cy_hx("00112233445566778899aabbccddeeff"); cy_ciph_run(CYA_KW, k.p, 16, NULL, NULL, 0, m.p, 16, &x, 0); cy_t(t, "aes-kw", cy_ishex(x.p, x.n, "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5")); cy_free(&x); cy_free(&k); cy_free(&m); }
    for (int i = 0; i < CYA_N; i++) {      /* ida e volta, e alteracao percebida */
        uint8_t k[32], m[48]; cy_random(k, 32); cy_random(m, 48); CyBuf c = {0}, d = {0}; int ok = !cy_seal(i, k, 32, NULL, 0, m, 48, &c) && !cy_open(i, k, 32, NULL, 0, c.p, c.n, &d) && d.n == 48 && !memcmp(d.p, m, 48);
        if (CY_CIPH[i].auth) { c.p[c.n / 2] ^= 1; ok = ok && cy_open(i, k, 32, NULL, 0, c.p, c.n, &d) != NULL; }
        cy_t(t, CY_CIPH[i].name, ok); cy_free(&c); cy_free(&d);
    }
    { CyBuf sk = cy_hx("8057991eef8f1f1af18f4a9491d16a1ce333f695d4db8e38da75975c4478e0fb"), in = cy_hx("4f6465206f6e2061204772656369616e2055726e"), a = cy_hx("436f756e742d30"), c = cy_hx("1afa08d3dec047a643885163f1180476fa7ddb54c6a8029ea33f95796bf2ac4a"
        "1c5250d8034ec2b784ba2cfd69dbdb8af406cfe3ff938e131f0def8c8b60b4db21993c62ce81883d2dd1b51a28");
      cy_t(t, "hpke (RFC 9180)", !cy_hpke_open(sk.p, in.p, in.n, a.p, a.n, c.p, c.n, &x) && cy_ishex(x.p, x.n, "4265617574792069732074727574682c20747275746820626561757479")); cy_free(&x); cy_free(&sk); cy_free(&in); cy_free(&a); cy_free(&c); }
    /* RFC 7748 5.2 e RFC 8032 7.1, teste 2 */
    { CyBuf p = cy_hx("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c"), k = cy_hx("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4"); cy_x25519(b, k.p, p.p); cy_t(t, "x25519", cy_ishex(b, 32, "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552")); cy_free(&p); cy_free(&k); }
    { CyBuf s = cy_hx("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb"); const uint8_t m = 0x72; uint8_t pk[32]; cy_ed_pub(s.p, pk); cy_ed_sign(s.p, &m, 1, b);
      cy_t(t, "ed25519", cy_ishex(pk, 32, "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c") && cy_ishex(b, 64, "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00") && cy_ed_verify(pk, &m, 1, b)); b[40] ^= 1; cy_t(t, "ed25519, changed signature", !cy_ed_verify(pk, &m, 1, b)); cy_free(&s); }
    for (int i = 0; i < 3; i++) { const CyCurve *c = cy_curve(i); CyBuf k = cy_hx(CY_TE[i].key); uint8_t h[64], q[133]; const int hn = cy_hash(c->d->hash, "sample", 6, h); int ok = cy_ecdsa_sign(c, k.p, c->d->hash, h, (size_t)hn, b) && cy_ishex(b, 2 * (size_t)c->fb, CY_TE[i].sig) && cy_ec_pub(c, k.p, q) && cy_ecdsa_verify(c, q, 2 * (size_t)c->fb + 1, h, (size_t)hn, b); h[0] ^= 1; cy_t(t, c->d->name, ok && !cy_ecdsa_verify(c, q, 2 * (size_t)c->fb + 1, h, (size_t)hn, b)); cy_free(&k); }
    { CyBuf k = cy_hx("b7e151628aed2a6abf7158809cf4f3c762e7160f38b4da56a784d9045190cfef"), a = cy_hx("0000000000000000000000000000000000000000000000000000000000000001"), m = cy_hx("243f6a8885a308d313198a2e03707344a4093822299f31d0082efa98ec4e6c89");      /* BIP 340, vetor 1 */
      cy_t(t, "schnorr", cy_schnorr_sign(k.p, m.p, m.n, a.p, b) && cy_ishex(b, 64, "6896bd60eeae296db48a229ff71dfe071bde413e6d43f917dc8dcf8c78de33418906d11ac976abccb20b091292bff4ea897efcb639ea871cfa95f6de339e4b0a")); cy_free(&k); cy_free(&a); cy_free(&m); }
    for (int i = 0; i < 5; i++) { char d[96]; snprintf(d, sizeof d, "QUUX-V01-CS02-with-%s", CY_TC[i].suite); if (i < 4) { CyPt P; cy_h2c(cy_curve(i), (const uint8_t *)"abc", 3, (const uint8_t *)d, strlen(d), &P); const size_t n = cy_pt_enc(cy_curve(i), &P, b, 0); cy_t(t, CY_TC[i].suite, cy_ishex(b + 1, n - 1, CY_TC[i].p)); } else { CyEd P; cy_h2c_ed((const uint8_t *)"abc", 3, (const uint8_t *)d, strlen(d), &P); cy_ed_enc(&P, b); cy_t(t, CY_TC[i].suite, cy_ishex(b, 32, CY_TC[i].p)); } }
    cy_t_rsa(t, "rsa-pkcs1-sha256", CY_TP15_N, CY_TP15_E, CY_TP15_M, CY_TP15_S, 0); cy_t_rsa(t, "rsa-pss-sha256", CY_TPSS_N, CY_TPSS_E, CY_TPSS_M, CY_TPSS_S, 1);
    static const char *const kt[7] = {"rsa-2048", "p256", "p384", "p521", "secp256k1", "ed25519", "x25519"};
    for (int i = 0; i < 7; i++) {      /* chave nova: PEM de ida e volta; no RSA, tambem as contas */
        CyKey k, r, u; CyBuf v = {0}, p = {0}; int ok = cy_key_gen(&k, kt[i]) == 1; cy_key_wr_priv(&v, &k); cy_key_wr_pub(&p, &k); ok = ok && !cy_key_read(&r, v.p, v.n); if (ok) { ok = !cy_key_read(&u, p.p, p.n); if (ok) { ok = i ? !memcmp(r.d, k.d, 66) && !memcmp(u.pub, k.pub, 133) : !memcmp(r.rsa->D, k.rsa->D, 512) && !memcmp(u.rsa->N, k.rsa->N, 512); cy_key_free(&u); } cy_key_free(&r); }
        if (!i && ok) { uint8_t c[256], h[32]; cy_hash(CYH_SHA256, "x", 1, h); ok = cy_oaep_enc(k.rsa, CYH_SHA256, NULL, 0, h, 32, c) && cy_oaep_dec(k.rsa, CYH_SHA256, NULL, 0, c, 256, &x) && x.n == 32 && !memcmp(x.p, h, 32) && cy_pss_sign(k.rsa, CYH_SHA256, h, c) && cy_pss_verify(k.rsa, CYH_SHA256, h, c, 256) && cy_p15_sign(k.rsa, CYH_SHA256, h, c) && cy_p15_verify(k.rsa, CYH_SHA256, h, c, 256); cy_free(&x); }
        cy_t(t, kt[i], ok); cy_key_free(&k); cy_free(&v); cy_free(&p);
    }
    for (int f = 0; f < 3; f++) { static const char m[] = "abracadabra abracadabra abracadabra"; CyBuf c = {0}; cy_compress(&c, (const uint8_t *)m, 35, f); cy_t(t, f == 0 ? "deflate" : f == 1 ? "zlib" : "gzip", c.n < 40 && !cy_decompress(&x, c.p, c.n, f) && x.n == 35 && !memcmp(x.p, m, 35)); cy_free(&c); cy_free(&x); }
    { static const char *const e[6] = {"Zm9vYmE=", "MZXW6YTB", "CPNMUOJ1", "2NEpo7TZRRrLZSi2U", "W^Zp|VR8", "AoDTs"}; const uint8_t *f = (const uint8_t *)"foobar";      /* RFC 4648 e outros */
      cy_b64_enc(&x, f, 5); cy_t(t, "base64", !strcmp((char *)x.p, e[0])); cy_free(&x); cy_bits_enc(&x, f, 5, CY_A32, 5, 8, 1); cy_t(t, "base32", !strcmp((char *)x.p, e[1])); cy_free(&x); cy_bits_enc(&x, f, 5, CY_A32H, 5, 8, 1); cy_t(t, "base32hex", !strcmp((char *)x.p, e[2])); cy_free(&x);
      cy_b58_enc(&x, (const uint8_t *)"Hello World!", 12); cy_t(t, "base58", !strcmp((char *)x.p, e[3])); cy_free(&x); cy_b85_enc(&x, f, 6, 0); cy_t(t, "base85", !strcmp((char *)x.p, e[4])); cy_free(&x); cy_b85_enc(&x, f, 4, 1); cy_t(t, "ascii85", !strcmp((char *)x.p, e[5])); cy_free(&x);
      cy_puny_enc(&x, (const uint8_t *)"b\xc3\xbc" "cher", 7); cy_t(t, "punycode", !strcmp((char *)x.p, "bcher-kva")); cy_free(&x); }
    for (int i = 0; i < CY_NFAIL; i++) { cy_t(t, CY_FAIL[i].name, CY_FAIL[i].fn(&x)); cy_free(&x); }
    { static const struct { int a; const char *p, *k, *c; } C[] = { {CYS_CAESAR, "ATTACK", "3", "DWWDFN"}, {CYS_VIGENERE, "ATTACKATDAWN", "LEMON", "LXFOPVEFRNHR"}, {CYS_AFFINE, "AFFINECIPHER", "5,8", "IHHWVCSWFRCP"}, {CYS_PLAYFAIR, "HIDETHEGOLDINTHETREESTUMP", "PLAYFAIR EXAMPLE", "BMODZBXDNABEKUDMUIXMMOUVIF"}, {CYS_RAIL, "WEAREDISCOVEREDFLEEATONCE", "3", "WECRLTEERDSOEEFEAOCAIVDEN"} };
      for (int i = 0; i < 5; i++) { cy_classic(C[i].a, (const uint8_t *)C[i].p, strlen(C[i].p), (const uint8_t *)C[i].k, strlen(C[i].k), 0, &x); cy_t(t, CY_CLASSIC[C[i].a], !strcmp((char *)x.p, C[i].c)); cy_free(&x); } }
    cy_sayf(o, "%d checks, %d failed", t->n, t->bad); return t->bad;
}
