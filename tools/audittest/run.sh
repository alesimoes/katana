#!/bin/sh
# casos plantados: cada linha marcada "BUG:<regra>" tem de ser acusada com essa regra; achado em linha sem marca conta como falso positivo.
# run.sh [confianca minima 0..2]. Imprime deteccao, falsos positivos e as listas.
cd "$(dirname "$0")" || exit 1
W=$(mktemp -d "${TMPDIR:-/tmp}/audit.XXXXXX") || exit 1
trap 'rm -rf -- "${W:?}"' EXIT
sh build.sh >/dev/null 2>&1 || { echo "FALHOU: compilacao"; exit 1; }
mkdir "$W/c" && cp -r cases/. "$W/c"
# valores inventados, montados aqui para nao haver texto com cara de chave no repositorio
sed -e "s/@@AWS@@/AKI""AQ7XK2M9PLR4TW8ZB/" -e "s/@@PW@@/s3cr3tP""w9x/" "$W/c/settings.py.in" > "$W/c/settings.py"
mv "$W/c/settings.py.in" "$W/settings.py.in"
(cd "$W/c" && grep -rnoE 'BUG:[a-z-]+' . | sed 's/^\.\///' | awk -F: '{print $1":"$2" "$4}' | LC_ALL=C sort -u) > "$W/want"
./audittest "$W/c" "${1:-1}" > "$W/out" || { cat "$W/out"; exit 1; }
sed -nE 's/^[0-9]+\. \[[a-z]+, confidence [a-z]+\] ([a-z-]+) CWE-[0-9]+  (.*:[0-9]+)$/\2 \1/p' "$W/out" | LC_ALL=C sort -u > "$W/got"
LC_ALL=C comm -23 "$W/want" "$W/got" > "$W/miss"; LC_ALL=C comm -13 "$W/want" "$W/got" > "$W/fp"
want=$(wc -l < "$W/want"); got=$(wc -l < "$W/got"); miss=$(wc -l < "$W/miss"); fp=$(wc -l < "$W/fp")
echo "plantadas: $want, achadas: $((want - miss)), perdidas: $miss, achados: $got, falsos positivos: $fp"
[ -s "$W/miss" ] && { echo "-- perdidas"; cat "$W/miss"; }
[ -s "$W/fp" ] && { echo "-- falsos positivos"; cat "$W/fp"; }
# arvore grande com os sanitizadores (a tabela de nomes so cresce com muitos nomes)
sh build.sh asan >/dev/null 2>&1 || { echo "FALHOU: compilacao com sanitizadores"; exit 1; }
ASAN_OPTIONS=detect_leaks=0 ./audittest-asan ../../src > "$W/big" 2> "$W/err" || { head -30 "$W/err"; echo "FALHOU: varredura de src/"; exit 1; }
echo "varredura de src/ com sanitizadores: sem erro"
[ "$miss" = 0 ] && [ "$fp" = 0 ]
