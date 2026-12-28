/* ---------- advcrypto/all.c: laboratorio de criptografia avancada (katana advcrypto; docs/compute/crypto-advanced.md) ----------
 * Modulo do katana: a unica entrada e adv_main (adv_cli.c), e nada fora desta pasta usa os nomes adv_*.
 * De fora usa so as primitivas de compute/: cybase.c, hash.c, kdf.c, cymp.c, aead.c e ecc.c (Schnorr da BIP-340).
 * Codigo de estudo, nao auditado. */
#include "adv_base.c"          /* nomes adv_ dos hashes, HMAC, HKDF e ChaCha20 de compute/; gerador aleatorio, arnes de teste */
#include "adv_bn.c"            /* inteiros grandes, Montgomery, primos */
#include "adv_ec.c"            /* curvas de Weierstrass (P-256, BLS12-381 G1), hash para a curva, ECDSA com RFC 6979 */
#include "adv_ct.c"            /* tecnicas de tempo constante: comparacao, selecao, troca, escada de Montgomery */
#include "adv_share.c"         /* compartilhamento de segredo: Shamir, Feldman */
#include "adv_zk.c"            /* conhecimento zero: Schnorr, Chaum-Pedersen, Pedersen, intervalo, produto interno */
#include "adv_sig.c"           /* Schnorr, multiassinatura, FROST, assinaturas cegas, ECVRF */
#include "adv_pairing.c"       /* emparelhamento BLS12-381, assinaturas BLS, KZG */
#include "adv_he.c"            /* homomorfica: Paillier e um esquema de reticulado */
#include "adv_mpc.c"           /* multipartidaria: triplas de Beaver, transferencia cega, porta embaralhada, OPRF */
#include "adv_proto.c"         /* arvore de Merkle, acordo de chaves de tres DH, catraca dupla */
#include "adv_pq.c"            /* pos-quanticos de estudo: KEM de LWE, Goppa, SIDH de brinquedo */
#include "adv_attack.c"        /* criptoanalise de livro-texto sobre exemplos proprios */
#include "adv_musig2.c"        /* MuSig2 (BIP-327) na secp256k1 e os vetores oficiais da BIP-340 */
#include "adv_h2c_bls.c"       /* hash para a BLS12-381 G1 da RFC 9380 (SSWU + isogenia de grau 11) */
#include "adv_dkg.c"           /* DKG de Pedersen para o FROST e renovacao proativa das partes */
#include "adv_bulletproofs.c"  /* prova de intervalo Bulletproofs completa e agregada */
#include "adv_snark.c"         /* SNARK didatico: R1CS, QAP e Groth16 na BLS12-381 */
#include "adv_stark.c"         /* STARK didatico (STARK 101): traco, extensao, quocientes, FRI e Merkle */
#include "adv_schoof.c"        /* algoritmo de Schoof: contagem de pontos de curva eliptica */
#include "adv_qsieve.c"        /* peneira quadratica com varios polinomios (MPQS) */
#include "adv_ufdecoder.c"     /* decodificador union-find do codigo torico (correcao de erros quanticos) */
#include "adv_cli.c"           /* katana advcrypto: testes, matriz, shamir, merkle */
