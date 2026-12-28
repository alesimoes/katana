#!/bin/sh
# Catalogo, pull, convert, quantize e prepare com arquivos minusculos: sem rede e sem modelo de verdade.
# Uso, da raiz do repositorio e com ./katana compilado: sh tools/tooltest/modelfiles.sh
S=$(cd "$(dirname "$0")/../.." && pwd)
K=$S/katana
D=$(mktemp -d) || exit 2
trap 'rm -rf "$D"' EXIT
export KATANA_CPU=1 HOME="$D" TMPDIR="$D"
unset KATANA_EXPERT_RAM KATANA_CTX KATANA_BACKEND KATANA_KV16
N=0; F=0
ok() { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; echo "  $2"; }
# has nome trecho texto
has() { case $3 in *"$2"*) ok "$1" ;; *) bad "$1" "$(printf %s "$3" | tail -c 500)" ;; esac; }
gen() { python3 -I "$S/tools/tinymodel/make_tiny_gguf.py" "$@" >/dev/null || exit 2; }

has "catalogtest" "0 failures" "$("$K" catalogtest 2>&1)"
mkdir -p "$D/empty"
r=$("$K" catalog "$D/empty")
[ -n "$r" ] && ! printf %s "$r" | grep -q "	installed	\|	partial	" && ok "catalog: an empty folder has nothing" || bad "catalog: an empty folder has nothing" "$r"
r=$("$K" pull no-such-model "$D/empty" 2>&1) && bad "pull: unknown id fails" "$r" || has "pull: unknown id fails" "ERROR" "$r"

# CONVERT=0 pula a conversao (tem script proprio)
if [ "${CONVERT:-1}" != 0 ]; then
  (cd "$S" && sh tools/convert/convert_test.sh) >"$D/convert" 2>&1 && ok "convert_test" || bad "convert_test" "$(cat "$D/convert")"
fi

# quantize: 256 de largura para os tipos K valerem
gen "$D/q.gguf" --dim 256
size() { wc -c < "$1"; }
for t in q8_0 q6_k q5_k_m q4_k_m; do
  r=$("$K" quantize "$D/q.gguf" "$D/q.$t.gguf" $t 2>&1)
  if [ -f "$D/q.$t.gguf" ] && [ "$(size "$D/q.$t.gguf")" -lt "$(size "$D/q.gguf")" ]; then ok "quantize $t: smaller file"; else bad "quantize $t: smaller file" "$r"; fi
  has "quantize $t: the result generates" "geracao: 8 tokens" "$("$K" run "$D/q.$t.gguf" "hello" 8 0 2>&1)"
done
r=$("$K" quantize "$D/q.gguf" "$D/bad.gguf" q3_zz 2>&1); [ ! -f "$D/bad.gguf" ] && ok "quantize: unknown type writes nothing" || bad "quantize: unknown type writes nothing" "$r"
cp "$D/q.gguf" "$D/keep.gguf"
r=$("$K" quantize "$D/q.gguf" "$D/q.gguf" q8_0 2>&1) && bad "quantize: refuses an existing output" "$r" || { cmp -s "$D/q.gguf" "$D/keep.gguf" && ok "quantize: refuses an existing output" || bad "quantize: input changed" "$r"; }
echo "not a gguf" > "$D/junk.gguf"
r=$("$K" quantize "$D/junk.gguf" "$D/junk.out" q8_0 2>&1) && bad "quantize: refuses a file that is not GGUF" "$r" || ok "quantize: refuses a file that is not GGUF"

# prepare: grava o perfil; run le; perfil de outra versao do arquivo e ignorado
gen "$D/p.gguf"
r=$("$K" prepare "$D/p.gguf" 2>&1)
prof=$(cat "$D/p.gguf.ktn.prof" 2>/dev/null)
has "prepare: writes the profile" "origem $(size "$D/p.gguf" | tr -d ' ')" "$prof"
has "prepare: CPU backend without a GPU" "backend cpu" "$prof"
has "run: reads the profile" "Perfil:" "$("$K" run "$D/p.gguf" "hello" 4 0 2>&1)"
sed -i 's/^origem .*/origem 1/' "$D/p.gguf.ktn.prof"
has "run: ignores the profile of another file" "outra versao" "$("$K" run "$D/p.gguf" "hello" 4 0 2>&1)"
# MoE com a arena pedida pelo usuario: fica no perfil
gen "$D/moe.gguf" --arch qwen35moe
r=$(KATANA_EXPERT_RAM=0.05 "$K" prepare "$D/moe.gguf" 2>&1)
has "prepare: MoE keeps the arena the user asked for" "expram 0.050" "$(cat "$D/moe.gguf.ktn.prof" 2>/dev/null; printf '\n%s' "$r")"
has "prepare: MoE model still generates with its profile" "geracao: 4 tokens" "$("$K" run "$D/moe.gguf" "hello" 4 0 2>&1)"

if [ $F -eq 0 ]; then echo "OK $N checks"; else echo "FAILED $F of $N"; fi
exit $((F != 0))
