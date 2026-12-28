#!/bin/sh
# `katana pull` de verdade: baixa o embedder do catalogo (~300 MB), numa pasta com espaco e acento. Confere o resultado, a retomada de um
# download parcial e a recusa de um arquivo adulterado. Uso: tools/wintest/pull.sh ./katana.exe
K=${1:-./katana.exe}
D="wintest-pull/pasta com espaço"; F="$D/embeddinggemma-2/embeddinggemma-2-q8_0.gguf"
rm -rf wintest-pull; mkdir -p "$D"
"$K" pull embeddinggemma-2 "$D" > wintest-pull/1.log 2>&1; rc=$?; tail -3 wintest-pull/1.log
[ $rc = 0 ] && [ -f "$F" ] || { echo "FALHOU: pull saiu com $rc"; exit 1; }
grep -q '^PROGRESS' wintest-pull/1.log || echo "aviso: sem linhas de progresso (no Windows o pull ainda nao as mostra)"
sha=$("$K" sha256 "$F"); [ "$sha" = "$(sha256sum "$F" | cut -c1-64)" ] || { echo "FALHOU: sha256 $sha"; exit 1; }
"$K" catalog "$D" | grep '^embeddinggemma-2' | grep -q installed || { echo "FALHOU: o catalogo nao ve o arquivo"; exit 1; }
# parcial: so o que falta e baixado
head -c 290000000 "$F" > "$F.part"; rm -f "$F"
"$K" pull embeddinggemma-2 "$D" > wintest-pull/2.log 2>&1 || { tail -3 wintest-pull/2.log; echo "FALHOU: retomada"; exit 1; }
[ "$("$K" sha256 "$F")" = "$sha" ] || { echo "FALHOU: sha256 depois da retomada"; exit 1; }
# parcial adulterado: o sha256 nao bate, nada fica instalado
head -c 290000000 "$F" | tr '\0' '\1' > "$F.part"; rm -f "$F"
"$K" pull embeddinggemma-2 "$D" > wintest-pull/3.log 2>&1 && { echo "FALHOU: aceitou arquivo adulterado"; exit 1; }
tail -1 wintest-pull/3.log
[ ! -f "$F" ] && [ ! -f "$F.part" ] || { echo "FALHOU: o arquivo adulterado ficou"; exit 1; }
rm -rf wintest-pull
echo "pull: ok"
