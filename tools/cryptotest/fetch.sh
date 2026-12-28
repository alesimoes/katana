#!/bin/sh
# baixa os vetores oficiais (RFC, NIST CAVP, Wycheproof, BIP 340, HPKE) para a pasta dada; nada disto vai para o git
# uso: sh tools/cryptotest/fetch.sh PASTA
D=${1:?pasta}; mkdir -p "$D" && cd "$D" || exit 1
g() { [ -s "$1" ] || curl -fsS -m 60 -o "$1" "$2" || echo "not downloaded: $2" >&2; }
for r in 3492 6979 7914 8032 8439 9106 9380; do g rfc$r.txt https://www.rfc-editor.org/rfc/rfc$r.txt; done
B=https://raw.githubusercontent.com/pyca/cryptography/main/vectors/cryptography_vectors
for k in 128 192 256; do g gcmEnc$k.rsp $B/ciphers/AES/GCM/gcmEncryptExtIV$k.rsp; done
for f in SigVer15 SigVerPSS; do g $f.rsp $B/asymmetric/RSA/FIPS_186-2/${f}_186-3.rsp; done
g ecdsaver.rsp $B/asymmetric/ECDSA/FIPS_186-3/SigVer.rsp
g bip340.csv https://raw.githubusercontent.com/bitcoin/bips/master/bip-0340/test-vectors.csv
g hpke.json https://raw.githubusercontent.com/cfrg/draft-irtf-cfrg-hpke/master/test-vectors.json
W=https://raw.githubusercontent.com/C2SP/wycheproof/main/testvectors_v1
for f in aes_cbc_pkcs5 aes_ccm aes_cmac aes_gcm_siv aes_gcm aes_wrap aes_xts chacha20_poly1305 xchacha20_poly1305 ecdh_secp256k1 ecdh_secp256r1 ecdh_secp384r1 ecdh_secp521r1 \
  ecdsa_secp256k1_sha256 ecdsa_secp256r1_sha256 ecdsa_secp384r1_sha384 ecdsa_secp521r1_sha512 ed25519 x25519 hkdf_sha256 pbkdf2_hmacsha256 rsa_oaep_2048_sha256_mgf1sha256 rsa_pss_2048_sha256_mgf1_32 rsa_signature_2048_sha256; do g ${f}_test.json $W/${f}_test.json; done
