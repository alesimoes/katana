#!/bin/sh
# Testa src/auth/ (docs/auth.md) com os vetores das RFC e uma cadeia de certificados feita na hora com openssl, sob ASan e UBSan.
# Uso: sh tools/tooltest/auth.sh [/caminho/do/katana]   (com o binario, testa tambem o comando e as ferramentas)
R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d "${KATANA_TESTTMP:-$R}/authtest.XXXXXX"); trap 'rm -rf "$T"' EXIT
${CC:-gcc} -O1 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -fno-sanitize-recover=all -I "$R/src" -I "$R/tools/authtest" "$R/tools/authtest/authtest.c" -o "$T/authtest" || exit 1
( cd "$T" || exit 1
key() { openssl ecparam -name "$1" -genkey -noout -out "$2.key"; }
req() { openssl req -new -key "$1.key" -subj "/O=corp/CN=$2" -out "$1.csr"; }
sign() { printf '%b' "$4" > "$1.ext"; openssl x509 -req -in "$1.csr" -CA "$2.pem" -CAkey "$2.key" -CAcreateserial -days "$3" -extfile "$1.ext" -"${5:-sha256}" -out "$1.pem"; }
key secp384r1 root; openssl req -x509 -new -key root.key -sha384 -days 3650 -subj "/O=corp/CN=root" -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign" -out root.pem
CA='basicConstraints=critical,CA:TRUE,pathlen:0\nkeyUsage=critical,keyCertSign\n'
key prime256v1 mid; req mid mid; sign mid root 1000 "$CA" sha384
cp mid.key old.key; cp mid.csr old.csr; printf '%b' "$CA" > old.ext
openssl x509 -req -in old.csr -CA root.pem -CAkey root.key -CAcreateserial -not_before 20200101000000Z -not_after 20210101000000Z -extfile old.ext -sha384 -out old.pem
key prime256v1 fake; req fake mid; sign fake root 1000 "$CA" sha384
SRV='basicConstraints=CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\nsubjectAltName='
key prime256v1 server; req server cn-only.example.com; sign server mid 300 "${SRV}DNS:www.example.com,DNS:*.api.example.com,IP:10.0.0.7\n"
openssl genrsa -out rsa.key 2048; req rsa rsa; sign rsa mid 300 "${SRV}DNS:rsa.example.com\n"
key prime256v1 client; req client client; sign client mid 300 'keyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth\nsubjectAltName=URI:spiffe://corp/billing\n'
key prime256v1 crit; req crit crit; sign crit mid 300 "${SRV}DNS:x.example.com\n1.2.3.4=critical,ASN1:UTF8String:x\n"
key prime256v1 midleaf; req midleaf midleaf; sign midleaf client 300 "${SRV}DNS:y.example.com\n"
b64() { openssl base64 -A | tr '+/' '-_' | tr -d '='; }
P=$(printf '{"exp":9999999999}' | b64)
H=$(printf '{"alg":"PS256"}' | b64); printf '%s.%s' "$H" "$P" > in; printf '%s.%s.%s\n' "$H" "$P" "$(openssl dgst -sha256 -sigopt rsa_padding_mode:pss -sigopt rsa_pss_saltlen:32 -sign rsa.key in | b64)" > pss.jwt
H=$(printf '{"alg":"ES384"}' | b64); printf '%s.%s' "$H" "$P" > in; openssl dgst -sha384 -sign root.key in > der
hexint() { openssl asn1parse -inform DER -in der | sed -n "$1s/.*INTEGER *://p" | awk '{ while (length($0) < 96) $0 = "0" $0; print }'; }
printf '%s.%s.%s\n' "$H" "$P" "$(printf '%s%s' "$(hexint 2)" "$(hexint 3)" | xxd -r -p | b64)" > es384.jwt
) > "$T/openssl.log" 2>&1
"$T/authtest" "$T" || { tail -5 "$T/openssl.log"; exit 1; }
# codigo de referencia do catalogo: cada arquivo traz os proprios testes
N=0; F=0
ck() { N=$((N+1)); if [ "$2" = 0 ]; then echo "ok   $1"; else F=$((F+1)); echo "FAIL $1"; fi; }
for f in "$R"/data/coder/auth/py/*.py; do PYTHONDONTWRITEBYTECODE=1 python3 "$f"; ck "$(basename "$f")" $?; done
if command -v node >/dev/null; then for f in "$R"/data/coder/auth/js/*.js; do node "$f"; ck "$(basename "$f")" $?; done; else echo "skip js (sem node)"; fi
if [ -n "$1" ]; then
    case $1 in /*) K=$1 ;; *) K=$(pwd)/$1 ;; esac
    export KATANA_LOG="$T/agente.log" KATANA_AUTH_DIR="$R/data/coder/auth"; cd "$T" || exit 1
    has() { case $3 in *"$2"*) ck "$1" 0 ;; *) ck "$1" 1; echo "  faltou: $2"; echo "  obtido: $3" | head -5 ;; esac; }
    hasnt() { case $3 in *"$2"*) ck "$1" 1 ;; *) ck "$1" 0 ;; esac; }
    c() { "$K" tool AuthCheck "$1" 2>/dev/null </dev/null; }
    r() { "$K" tool AuthRef "$1" 2>/dev/null </dev/null; }
    "$K" auth catalog; ck "catalogo inteiro" $?
    has "lista de assuntos" "- webauthn: " "$(r '{}')"
    has "assunto por palavras em portugues" "[webauthn]" "$(r '{"query":"login com chave de acesso (passkeys)"}')"
    has "assunto com acento" "[policy]" "$(r '{"query":"autorização por papéis e permissão"}')"
    has "limiar" "[threshold]" "$(r '{"query":"FROST threshold signature"}')"
    has "codigo na linguagem" "def check(" "$(r '{"query":"totp","language":"python"}')"
    hasnt "sem os testes no codigo" "--- tests ---" "$(r '{"query":"jwt","language":"javascript"}')"
    has "assunto que nao existe" "NOT FOUND" "$(r '{"query":"zzz qqq"}')"
    mkdir p; printf 'def login(u, password):\n    if password == u.password:\n        return jwt.decode(t, verify=False)\napi_key = "sk9f8a7b6c5d4e3f2a1b0c9d8e7f"\n' > p/app.py
    o=$("$K" auth review p); has "revisao acha a comparacao de senha" "app.py:2:" "$o"; has "revisao acha o token sem conferir" "app.py:3:" "$o"; hasnt "revisao cobre o segredo" "5d4e3f2a" "$o"
    P=$(cat pss.jwt)
    has "jwt so lido" "NOT VERIFIED" "$(c "{\"action\":\"jwt\",\"input\":\"$P\"}")"
    has "jwt conferido com certificado" "RESULT: VALID" "$(c "{\"action\":\"jwt\",\"input\":\"$P\",\"key_file\":\"rsa.pem\"}")"
    has "jwt com a chave errada" "RESULT: REFUSED" "$(c "{\"action\":\"jwt\",\"input\":\"$P\",\"key_file\":\"server.pem\"}")"
    has "jwt sem a audiencia pedida" "RESULT: REFUSED" "$(c "{\"action\":\"jwt\",\"input\":\"$P\",\"key_file\":\"rsa.pem\",\"audience\":\"api\"}")"
    has "alg none" "RESULT: REFUSED" "$(c '{"action":"jwt","input":"eyJhbGciOiJub25lIn0.eyJzdWIiOiJhIn0."}')"
    has "pkce" "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM" "$(c '{"action":"pkce","input":"dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"}')"
    has "pedido oauth ruim" "no PKCE" "$(c '{"action":"oauth_request","input":"https://as/a?response_type=token&client_id=x&redirect_uri=http://evil.com"}')"
    has "pedido oauth bom" "RESULT: 0 problems" "$(c '{"action":"oauth_request","input":"https://as/a?response_type=code&client_id=x&redirect_uri=https%3A%2F%2Fa.com%2Fcb&state=0123456789012345678901234567&code_challenge=E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM&code_challenge_method=S256"}')"
    cat server.pem mid.pem > chain.pem
    has "certificado" "RESULT: VALID chain for server use and name" "$(c '{"action":"cert","input":"chain.pem","roots":"root.pem","host":"www.example.com"}')"
    has "certificado de outro nome" "RESULT: REFUSED" "$(c '{"action":"cert","input":"chain.pem","roots":"root.pem","host":"evil.com"}')"
    has "certificado de servidor como cliente" "RESULT: REFUSED" "$(c '{"action":"cert","input":"chain.pem","roots":"root.pem","usage":"client"}')"
    has "did" '"crv":"P-256"' "$(c '{"action":"did","input":"did:key:zDnaerDaTF5BXEavCrfRZEk316dpbLsfPDZ3WJ5hRTPFU2169"}')"
    printf 'role viewer = doc.read\ngrant user:ann viewer\ndeny doc.read if resource.secret == true\nexpect allow user:ann doc.read doc:1 with resource.secret=false\n' > pol.txt
    has "politica: expect" "RESULT: PASSED" "$(c '{"action":"policy","input":"pol.txt"}')"
    has "politica: permite" "RESULT: ALLOW" "$(c '{"action":"policy","input":"pol.txt","user":"user:ann","do":"doc.read","object":"doc:1","with":"resource.secret=false"}')"
    has "politica: atributo ausente nega" "RESULT: DENY" "$(c '{"action":"policy","input":"pol.txt","user":"user:ann","do":"doc.read","object":"doc:1"}')"
    has "desligado" "turned off the module" "$(KATANA_MODULES=-auth "$K" tool AuthRef '{}')"
    echo 'correct horse battery' | "$K" auth password hash > rec; ck "senha: grava" $?
    echo 'correct horse battery' | "$K" auth password verify rec >/dev/null; ck "senha: confere" $?
    echo 'wrong horse battery' | "$K" auth password verify rec >/dev/null; [ $? = 1 ]; ck "senha: recusa" $?
fi
echo "$N testes, $F falhas"
exit $F
