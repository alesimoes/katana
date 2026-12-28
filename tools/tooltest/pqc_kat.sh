#!/bin/sh
# Confere ML-KEM (FIPS 203), ML-DSA (FIPS 204) e SLH-DSA (FIPS 205) de src/compute/pq_*.c com os vetores oficiais do NIST
# (arquivos internalProjection.json do repositorio publico usnistgov/ACVP-Server). Baixa cerca de 86 MB para a pasta dada
# (padrao: tmp-pqc/ dentro do repositorio, que nao vai para o git), converte com pqc_vectors.py e roda pqc_kat.c.
# Nao precisa do binario do katana. As assinaturas das variantes "s" do SLH-DSA sao lentas: o conjunto completo leva
# dezenas de minutos em um nucleo; o terceiro argumento limita quantos casos lentos rodam por conjunto.
# Uso: sh tools/tooltest/pqc_kat.sh [pasta] [filtro: kem- | dsa- | slh-] [maximo de casos lentos por conjunto]
cd "$(dirname "$0")/../.." || exit 2
D=${1:-tmp-pqc}; FILTER=${2:-}; SLOW=${3:-1}
mkdir -p "$D/vec" || exit 2
B=https://raw.githubusercontent.com/usnistgov/ACVP-Server/master/gen-val/json-files
for n in ML-KEM-keyGen-FIPS203 ML-KEM-encapDecap-FIPS203 ML-DSA-keyGen-FIPS204 ML-DSA-sigGen-FIPS204 ML-DSA-sigVer-FIPS204 SLH-DSA-keyGen-FIPS205 SLH-DSA-sigGen-FIPS205 SLH-DSA-sigVer-FIPS205; do
  [ -s "$D/vec/$n.json" ] || curl -fsS -m 600 -o "$D/vec/$n.json" "$B/$n/internalProjection.json" || { echo "nao consegui baixar $n (sem rede?)"; exit 2; }
done
# os .json vem de fora: o conversor roda isolado (-I) e so le a pasta dada
[ -s "$D/vectors.txt" ] || python3 -I tools/tooltest/pqc_vectors.py "$D/vec" > "$D/vectors.txt" || exit 2
${CC:-gcc} -O2 -I src -o "$D/pqc_kat" tools/tooltest/pqc_kat.c || exit 2
exec "$D/pqc_kat" "$D/vectors.txt" "$FILTER" "$SLOW"
