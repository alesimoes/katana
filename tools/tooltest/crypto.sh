#!/bin/sh
# teste da ferramenta Crypto sem modelo: resultados contra openssl e python3 (quando existem), segredos fora da saida e do registro, arquivos 0600
# uso: sh tools/tooltest/crypto.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
T=$(mktemp -d "${TMPDIR:-/tmp}/kcrypto.XXXXXX"); trap 'rm -rf "$T"' EXIT
export KATANA_LOG="$T/log/agente.log" KATANA_LOG_JSON=1 HOME="$T/home"; mkdir -p "$HOME" "$T/log" "$T/w"
cd "$T/w" || exit 1
N=0; F=0
ok() { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1: $2"; }
has() { if printf '%s' "$2" | grep -qF -- "$3"; then ok "$1"; else bad "$1" "wanted [$3] in: $2"; fi; }
hasnt() { if printf '%s' "$2" | grep -qF -- "$3"; then bad "$1" "unexpected [$3]"; else ok "$1"; fi; }
eq() { if [ "$2" = "$3" ]; then ok "$1"; else bad "$1" "[$2] is not [$3]"; fi; }
c() { "$K" tool Crypto "$1" 2>/dev/null; }
last() { printf '%s' "$1" | tail -n 1 | sed 's/^[^:]*: //'; }

has "selftest" "$(c '{"action":"selftest"}')" " 0 failed"
has "list" "$(c '{"action":"list"}')" "not audited"
has "unknown action" "$(c '{"action":"zzz"}')" "error: "
# codificacoes: ida e volta, e valores conhecidos
for a in hex base32 base32hex base58 base58check base64 base64url base85 ascii85 url url-form punycode idna; do
  e=$(c "{\"action\":\"encode\",\"algorithm\":\"$a\",\"input\":\"café\"}"); eq "$a round trip" "$(c "{\"action\":\"decode\",\"algorithm\":\"$a\",\"input\":\"$(printf %s "$e" | sed 's/[\\"]/\\&/g')\"}")" "café"
done
eq "base32 rfc4648" "$(c '{"action":"encode","algorithm":"base32","input":"foob"}')" "MZXW6YQ="
eq "base64url" "$(c '{"action":"encode","algorithm":"base64url","input":"fbff","input_encoding":"hex"}')" "-_8"
eq "url" "$(c '{"action":"encode","algorithm":"url","input":"a b&c/é"}')" "a%20b%26c%2F%C3%A9"
eq "url-form" "$(c '{"action":"encode","algorithm":"url-form","input":"a b"}')" "a+b"
eq "idna" "$(c '{"action":"encode","algorithm":"idna","input":"bücher.example"}')" "xn--bcher-kva.example"
eq "utf-16le" "$(c '{"action":"encode","algorithm":"utf-16le","input":"a€😀"}')" "6100ac203dd800de"
eq "utf-16be back" "$(c '{"action":"decode","algorithm":"utf-16be","input":"006120ac"}')" "a€"
has "base58check typing error" "$(c '{"action":"decode","algorithm":"base58check","input":"1BvBMSEYstWetqTFn5Au4m4GFg7xJaNVN3"}')" "error: "
has "base58check real address" "$(c '{"action":"decode","algorithm":"base58check","input":"1BvBMSEYstWetqTFn5Au4m4GFg7xJaNVN2","output_encoding":"hex"}')" "0077bff20c60e522dfaa3350c39b030a5d004e839a"
has "bad hex" "$(c '{"action":"decode","algorithm":"hex","input":"zz"}')" "error: "
# somas, resumos, MAC
eq "crc32" "$(last "$(c '{"action":"checksum","algorithm":"crc32","input":"123456789"}')")" cbf43926
eq "crc32c" "$(last "$(c '{"action":"checksum","algorithm":"crc32c","input":"123456789"}')")" e3069283
eq "crc16" "$(last "$(c '{"action":"checksum","algorithm":"crc16","input":"123456789"}')")" 29b1
eq "adler32" "$(last "$(c '{"action":"checksum","algorithm":"adler32","input":"Wikipedia"}')")" 11e60398
head -c 700001 /dev/urandom > big.bin
eq "sha256 of a file" "$(last "$(c '{"action":"hash","algorithm":"SHA-256","input_file":"big.bin"}')")" "$(sha256sum big.bin | cut -d' ' -f1)"
has "md5 marked" "$(c '{"action":"hash","algorithm":"md5","input":"x"}')" "[insecure"
has "sha1 marked" "$(c '{"action":"hash","algorithm":"sha1","input":"x"}')" "[insecure"
hasnt "sha256 not marked" "$(c '{"action":"hash","algorithm":"sha256","input":"x"}')" "[insecure"
printf 'S3cretPassw0rd\n' > pw.txt; printf 'S3cretPassw0rd' > pw.raw
M=$(last "$(c '{"action":"mac","algorithm":"hmac-sha256","key":"text-file:pw.txt","input_file":"big.bin"}')")
has "mac verify" "$(c "{\"action\":\"verify\",\"algorithm\":\"hmac-sha256\",\"key\":\"text-file:pw.txt\",\"input_file\":\"big.bin\",\"signature\":\"$M\"}")" "VALID: "
has "mac refused" "$(c "{\"action\":\"verify\",\"algorithm\":\"hmac-sha256\",\"key\":\"text-file:pw.txt\",\"input\":\"x\",\"signature\":\"$M\"}")" "INVALID: "
c '{"action":"derive","algorithm":"scrypt","password":"INLINE-SECRET-2","out":"no"}' > /dev/null
mode() { case "$(uname -s)" in MINGW*|MSYS*) echo 600;; *) stat -c %a "$1";; esac; }      # no Windows nao ha modo de arquivo
# segredos: referencia obrigatoria, saida so em arquivo 0600, sem sobrescrever
O=$(c '{"action":"mac","algorithm":"hmac-sha256","key":"INLINE-SECRET-1","input":"PRIVATE-TEXT-1"}'); has "inline key refused" "$O" "must be a reference"; hasnt "inline key not echoed" "$O" "INLINE-SECRET-1"
has "random needs out" "$(c '{"action":"random","length":32}')" "error: this result is secret"
O=$(c '{"action":"random","length":32,"out":"k.bin"}'); has "random to file" "$O" "written to"; eq "mode 0600" "$(mode k.bin)" 600; eq "32 bytes" "$(wc -c < k.bin | tr -d ' ')" 32
hasnt "random not shown" "$O" "$(od -An -tx1 k.bin | tr -d ' \n' | cut -c1-16)"
S=$(sha256sum < k.bin); has "no overwrite" "$(c '{"action":"random","length":32,"out":"k.bin"}')" "already exists"; eq "file kept" "$(sha256sum < k.bin)" "$S"
for a in aes-gcm aes-gcm-siv aes-ccm chacha20-poly1305 xchacha20-poly1305 aes-cbc aes-ctr aes-xts; do
  O=$(c "{\"action\":\"encrypt\",\"algorithm\":\"$a\",\"key\":\"file:k.bin\",\"input_file\":\"big.bin\",\"out\":\"$a.ct\"}"); has "$a encrypt" "$O" "written to"
  case $a in aes-cbc|aes-ctr|aes-xts) has "$a marked" "$O" "[insecure";; *) hasnt "$a not marked" "$O" "[insecure";; esac
  c "{\"action\":\"decrypt\",\"algorithm\":\"$a\",\"key\":\"file:k.bin\",\"input_file\":\"$a.ct\",\"input_encoding\":\"utf8\",\"out\":\"$a.pt\"}" > /dev/null
  if cmp -s big.bin $a.pt; then ok "$a round trip"; else bad "$a round trip" "different"; fi
done
O=$(c '{"action":"encrypt","algorithm":"aes-gcm","key":"file:k.bin","input":"PRIVATE-TEXT-2"}'); has "inline text encrypts" "$O" "encrypted (nonce 12"; B=$(last "$O")
has "decrypt needs out" "$(c "{\"action\":\"decrypt\",\"algorithm\":\"aes-gcm\",\"key\":\"file:k.bin\",\"input\":\"$B\"}")" "give in out"
O=$(c "{\"action\":\"decrypt\",\"algorithm\":\"aes-gcm\",\"key\":\"file:k.bin\",\"input\":\"$B\",\"out\":\"p.txt\"}"); hasnt "decrypted text not shown" "$O" "PRIVATE-TEXT-2"; eq "decrypted text" "$(cat p.txt)" "PRIVATE-TEXT-2"
O=$(c "{\"action\":\"decrypt\",\"algorithm\":\"aes-gcm\",\"key\":\"file:k.bin\",\"aad\":\"x\",\"input\":\"$B\",\"out\":\"p2.txt\"}"); has "wrong aad refused" "$O" "error: "; [ -e p2.txt ] && bad "no file on failure" "p2.txt" || ok "no file on failure"
has "derive" "$(c '{"action":"derive","algorithm":"argon2id","key":"text-file:pw.txt","memory_kib":1024,"iterations":1,"out":"dk"}')" "salt="
c '{"action":"derive","algorithm":"pbkdf2-sha256","key":"text-file:pw.txt","salt":"73616c74","iterations":1000,"out":"dk2","output_encoding":"hex"}' > /dev/null
SECRET_X=S3cretPassw0rd; export SECRET_X; c '{"action":"derive","algorithm":"pbkdf2-sha256","key":"env:SECRET_X","salt":"73616c74","iterations":1000,"out":"dk3","output_encoding":"hex"}' > /dev/null; eq "env is the same key" "$(cat dk2)" "$(cat dk3)"
# classicas, corpo, pontos, falhas
O=$(c '{"action":"encrypt","algorithm":"vigenere","study_key":"LEMON","input":"ATTACKATDAWN"}'); has "vigenere" "$O" "LXFOPVEFRNHR"; has "vigenere marked" "$O" "[insecure"
has "sqrt" "$(c '{"action":"field","algorithm":"101","operation":"sqrt","input":"5"}')" "Tonelli"
has "point methods" "$(c '{"action":"point","algorithm":"secp256k1","operation":"methods","scalar":"123456789"}')" "same result"
hasnt "methods agree" "$(c '{"action":"point","algorithm":"p521","operation":"methods","scalar":"123456789"}')" "DIFFERENT"
has "failure" "$(c '{"action":"failure","algorithm":"ecdsa-nonce-reuse"}')" "recovered: yes"
has "hash-to-curve" "$(c '{"action":"hash-to-curve","algorithm":"P-256","info":"QUUX-V01-CS02-with-P256_XMD:SHA-256_SSWU_RO_","input":"abc"}')" "0bb8b87485551aa43ed54f009230450b492fead5f1cc91658775dac4a3388a0f"
# chaves, assinatura, acordo, HPKE
for a in ed25519 p256 p384 p521 secp256k1 rsa-3072 x25519; do O=$(c "{\"action\":\"keygen\",\"algorithm\":\"$a\",\"out\":\"$a.key\"}"); has "$a keygen" "$O" "BEGIN PUBLIC KEY"; hasnt "$a private key not shown" "$O" "PRIVATE KEY"; eq "$a key mode" "$(mode $a.key)" 600; done
for a in ed25519 p256 p384 p521 secp256k1 rsa-3072; do
  G=$(last "$(c "{\"action\":\"sign\",\"key\":\"file:$a.key\",\"input_file\":\"big.bin\"}")"); has "$a verify" "$(c "{\"action\":\"verify\",\"public_key\":\"$a.key.pub\",\"input_file\":\"big.bin\",\"signature\":\"$G\"}")" "VALID: "
  O=$(c "{\"action\":\"verify\",\"public_key\":\"$a.key.pub\",\"input\":\"other\",\"signature\":\"$G\"}"); case $O in INVALID:*) ok "$a other data";; *) bad "$a other data" "$O";; esac
  printf %s "$G" | base64 -d > $a.sig
done
c '{"action":"keygen","algorithm":"x25519","out":"y.key"}' > /dev/null
c '{"action":"exchange","key":"file:x25519.key","public_key":"y.key.pub","out":"z1"}' > /dev/null; c '{"action":"exchange","key":"file:y.key","public_key":"x25519.key.pub","out":"z2"}' > /dev/null; if cmp -s z1 z2 && [ -s z1 ]; then ok "exchange agrees"; else bad "exchange agrees" "different"; fi
B=$(last "$(c '{"action":"encrypt","algorithm":"hpke","public_key":"x25519.key.pub","input":"PRIVATE-TEXT-3"}')"); c "{\"action\":\"decrypt\",\"algorithm\":\"hpke\",\"key\":\"file:x25519.key\",\"input\":\"$B\",\"out\":\"h.txt\"}" > /dev/null; eq "hpke" "$(cat h.txt)" "PRIVATE-TEXT-3"
c '{"action":"compress","algorithm":"gzip","input_file":"pw.raw","out":"pw.gz"}' > /dev/null; eq "gzip read by gzip" "$(gzip -dc pw.gz)" "S3cretPassw0rd"
if command -v openssl > /dev/null; then      # o outro lado das contas
  ov() { if "$@" > ossl.txt 2>&1; then ok "openssl: $L"; else bad "openssl: $L" "$(head -c 300 ossl.txt)"; fi; }
  L="ed25519"; ov openssl pkeyutl -verify -rawin -pubin -inkey ed25519.key.pub -in big.bin -sigfile ed25519.sig
  for p in "p256 sha256" "p384 sha384" "p521 sha512" "secp256k1 sha256"; do set -- $p; L=$1; ov openssl dgst -$2 -verify $1.key.pub -signature $1.sig big.bin; done
  L="rsa-pss"; ov openssl dgst -sha256 -sigopt rsa_padding_mode:pss -verify rsa-3072.key.pub -signature rsa-3072.sig big.bin
  for a in ed25519 p256 p384 p521 secp256k1 rsa-3072 x25519; do L="$a private key loads"; ov openssl pkey -in $a.key -noout; done
  L="rsa key check"; ov openssl pkey -in rsa-3072.key -check -noout
  openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out o.key 2> /dev/null; openssl pkey -in o.key -pubout -out o.pub; openssl dgst -sha256 -sign o.key -out o.sig big.bin
  has "signature made by openssl" "$(c "{\"action\":\"verify\",\"public_key\":\"o.pub\",\"input_file\":\"big.bin\",\"signature\":\"$(base64 -w0 o.sig)\"}")" "VALID: "
  openssl pkeyutl -encrypt -pubin -inkey rsa-3072.key.pub -pkeyopt rsa_padding_mode:oaep -pkeyopt rsa_oaep_md:sha256 -in pw.raw -out o.ct; c '{"action":"decrypt","algorithm":"rsa-oaep-sha256","key":"file:rsa-3072.key","input_file":"o.ct","input_encoding":"utf8","out":"o.pt"}' > /dev/null; eq "oaep made by openssl" "$(cat o.pt)" "S3cretPassw0rd"
  eq "hmac as openssl" "$M" "$(openssl dgst -sha256 -mac HMAC -macopt key:S3cretPassw0rd big.bin | sed 's/.*= //')"
fi
command -v python3 > /dev/null && eq "pbkdf2 as python" "$(cat dk2)" "$(python3 -c 'import hashlib;print(hashlib.pbkdf2_hmac("sha256",b"S3cretPassw0rd",b"salt",1000).hex())')"
# registro
L=$(cat "$T"/log/* 2>/dev/null); has "the log records the calls" "$L" "Crypto"
for s in INLINE-SECRET-1 INLINE-SECRET-2 PRIVATE-TEXT-1 PRIVATE-TEXT-2 PRIVATE-TEXT-3 S3cretPassw0rd "$(cat dk2)" "$(sed -n 2p rsa-3072.key)"; do hasnt "secret absent from the log" "$L" "$s"; done
echo "$N checks, $F failed"; [ "$F" = 0 ]
