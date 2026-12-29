#!/bin/sh
# Testes de katana pull, setup e update com substitutos: curl de mentira ou file://, arquivos esparsos no lugar dos
# modelos e uma pasta de fontes de mentira para o update. Nada e baixado da internet e nenhum modelo e carregado.
# (install, uninstall e adopt: tools/tooltest/launch.sh)
# Uso: sh tools/tooltest/distrib.sh /caminho/do/katana   (a partir da raiz do repositorio; temporarios em $TMPDIR)
# KATANA_TEST_MODELS=/pasta/models com o embedder de verdade: confere tambem um download completo, retomado e com sha256.
K=$1
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
K=$(cd "$(dirname "$K")" && pwd)/$(basename "$K")
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT INT TERM
N=0; F=0
ok()   { N=$((N+1)); echo "ok   $1"; }
bad()  { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; echo "---- saida:"; printf '%s\n' "$2" | tail -25; echo "----"; }
has()  { case $2 in *"$3"*) ok "$1";; *) bad "$1 (faltou: $3)" "$2";; esac; }
hasnt(){ case $2 in *"$3"*) bad "$1 (nao devia ter: $3)" "$2";; *) ok "$1";; esac; }
eq()   { [ "$2" = "$3" ] && ok "$1" || bad "$1 (esperado: $3)" "$2"; }
gone() { [ -e "$2" ] && bad "$1" "$(ls -l "$2")" || ok "$1"; }
export HOME="$T/home"; mkdir -p "$HOME"
unset KATANA_MODELS KATANA_PULL_URL HF_TOKEN
M="$T/models"; mkdir -p "$M"

EMB=embeddinggemma-2/embeddinggemma-2-q8_0.gguf
EMB_BYTES=302907044

########## 1. pull ##########
OUT=$("$K" pull nao-existe "$M" 2>&1); RC=$?
eq "pull de item desconhecido: erro" "$RC" "1"; has "pull desconhecido: diz onde ver" "$OUT" "katana catalog"
head -c 1000 /dev/zero > "$T/errado.bin"
OUT=$(KATANA_PULL_URL="file://$T/errado.bin" "$K" pull embeddinggemma-2 "$M" 2>&1); RC=$?
eq "conteudo errado: erro" "$RC" "1"; has "conteudo errado: nao confere" "$OUT" "nao confere"
gone "conteudo errado: apaga o parcial" "$M/$EMB.part"; gone "conteudo errado: nao instala" "$M/$EMB"
head -c 2000 /dev/zero > "$M/$EMB.part"
OUT=$(KATANA_PULL_URL="file://$T/nao-ha.bin" "$K" pull embeddinggemma-2 "$M" 2>&1); RC=$?
eq "origem fora do ar: erro" "$RC" "1"; has "origem fora do ar: pede para chamar de novo" "$OUT" "chame de novo"
eq "origem fora do ar: o parcial fica" "$(wc -c < "$M/$EMB.part" | tr -d ' ')" "2000"
rm -f "$M/$EMB.part"

# curl de mentira: grava os argumentos e "baixa" um arquivo do tamanho certo (so zeros)
mkdir -p "$T/fake"
cat > "$T/fake/curl" <<'EOC'
#!/bin/sh
echo "$@" >> "$FAKE_LOG"
[ -n "$FAKE_FAIL" ] && exit 22
out=; while [ $# -gt 1 ]; do [ "$1" = -o ] && out=$2; shift; done
truncate -s "$FAKE_BYTES" "$out"
EOC
chmod +x "$T/fake/curl"
export FAKE_LOG="$T/curl.log"
OUT=$(PATH="$T/fake:$PATH" FAKE_BYTES=$EMB_BYTES "$K" pull embeddinggemma-2 "$M" 2>&1); RC=$?
eq "tamanho certo e sha errado: erro" "$RC" "1"; has "sha errado: nao confere" "$OUT" "nao confere"
gone "sha errado: nao instala" "$M/$EMB"
has "a origem e o repositorio com a revisao fixa" "$(cat "$T/curl.log")" "https://huggingface.co/alesimoes/katana-embeddinggemma/resolve/"
hasnt "sem HF_TOKEN nao ha cabecalho de autorizacao" "$(cat "$T/curl.log")" "Authorization"
: > "$T/curl.log"
PATH="$T/fake:$PATH" FAKE_FAIL=1 HF_TOKEN=ficha-de-teste "$K" pull embeddinggemma-2 "$M" >/dev/null 2>&1
has "HF_TOKEN vira cabecalho" "$(cat "$T/curl.log")" "Authorization: Bearer ficha-de-teste"
: > "$T/curl.log"
mkdir -p "$M/embeddinggemma-2"; truncate -s $EMB_BYTES "$M/$EMB"
OUT=$(PATH="$T/fake:$PATH" FAKE_FAIL=1 "$K" pull embeddinggemma-2 "$M" 2>&1); RC=$?
eq "ja instalado (mesmo tamanho): ok" "$RC" "0"; has "ja instalado: DONE" "$OUT" "DONE"
eq "ja instalado: nao chama o curl" "$(wc -c < "$T/curl.log" | tr -d ' ')" "0"
rm -f "$M/$EMB"
mkdir -p "$T/nocurl"
OUT=$(PATH="$T/nocurl" "$K" pull embeddinggemma-2 "$M" 2>&1); has "sem curl: avisa" "$OUT" "curl nao esta instalado"
rm -rf "$M"; mkdir -p "$M"

if [ -n "$KATANA_TEST_MODELS" ] && [ -f "$KATANA_TEST_MODELS/$EMB" ]; then
    mkdir -p "$M/embeddinggemma-2"; head -c 100000000 "$KATANA_TEST_MODELS/$EMB" > "$M/$EMB.part"
    OUT=$(KATANA_PULL_URL="file://$KATANA_TEST_MODELS/$EMB" "$K" pull embeddinggemma-2 "$M" 2>&1); RC=$?
    eq "arquivo de verdade: retomado e conferido" "$RC" "0"
    cmp -s "$M/$EMB" "$KATANA_TEST_MODELS/$EMB" && ok "arquivo de verdade: identico" || bad "arquivo de verdade: identico" "$OUT"
    gone "arquivo de verdade: sem parcial" "$M/$EMB.part"
    rm -rf "$M"; mkdir -p "$M"
else echo "skip download completo (defina KATANA_TEST_MODELS com o embedder)"; fi

########## 2. setup ##########
: > "$T/curl.log"
OUT=$(PATH="$T/fake:$PATH" "$K" setup "$M" </dev/null 2>&1); RC=$?
if printf '%s' "$OUT" | grep -q "fits this machine"; then echo "skip setup: a maquina tem menos que o minimo de memoria"
else
    eq "setup sem terminal e sem --yes: codigo 0" "$RC" "0"; has "setup: so o plano" "$OUT" "Plan: download"
    eq "setup sem --yes nao baixa" "$(wc -c < "$T/curl.log" | tr -d ' ')" "0"
    has "setup: a imagem fica de fora do padrao" "$OUT" "[ ] flux2-klein"
    OUT=$("$K" setup "$M" --all </dev/null 2>&1); has "setup --all marca a imagem" "$OUT" "[x] flux2-klein"
    OUT=$("$K" setup "$M" --with image </dev/null 2>&1); has "setup --with image marca a imagem" "$OUT" "[x] flux2-klein"
    has "setup: o gerador 3D fica de fora do padrao" "$OUT" "[ ] trellis2"
    OUT=$("$K" setup "$M" --with 3d </dev/null 2>&1); has "setup --with 3d marca o gerador" "$OUT" "[x] trellis2"; has "setup --with 3d marca o codificador" "$OUT" "[x] dinov3"
    OUT=$(PATH="$T/fake:$PATH" FAKE_FAIL=1 "$K" setup "$M" --yes </dev/null 2>&1); RC=$?
    if printf '%s' "$OUT" | grep -q "Not enough disk"; then echo "skip download do setup: sem disco"
    else eq "setup com download que falha: codigo 1" "$RC" "1"; has "setup parado: diz para rodar de novo" "$OUT" "run \`katana setup\` again"; fi
    rm -rf "$M"; mkdir -p "$M/embeddinggemma-2" "$M/flux2klein/gguf" "$M/trellis2/gguf" "$M/dinov3"
    # todos os itens "instalados": arquivos esparsos com o tamanho do catalogo (nao ocupam disco)
    truncate -s 16947541728 "$M/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf"; truncate -s 22134528992 "$M/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf"
    truncate -s 899283680 "$M/mmproj-Qwen3.6-35B-A3B-F16.gguf"; truncate -s 899283200 "$M/mmproj-Qwen4-35B-A3B-F16.gguf"; truncate -s $EMB_BYTES "$M/$EMB"
    truncate -s 2604311104 "$M/flux2klein/gguf/flux-2-klein-4b-Q4_K_M.gguf"; truncate -s 336206784 "$M/flux2klein/gguf/flux2-vae.gguf"
    truncate -s 6234412640 "$M/flux2klein/gguf/qwen3-4b-text.gguf"
    truncate -s 948841856 "$M/trellis2/gguf/shape_dec_next_dc_f16c32_fp16.gguf"
    truncate -s 2587200864 "$M/trellis2/gguf/slat_flow_img2shape_dit_1_3B_512_bf16.gguf"
    truncate -s 2587200864 "$M/trellis2/gguf/slat_flow_imgshape2tex_dit_1_3B_512_bf16.gguf"
    truncate -s 147823072 "$M/trellis2/gguf/ss_dec_conv3d_16l8_fp16.gguf"
    truncate -s 2586905856 "$M/trellis2/gguf/ss_flow_img_dit_1_3B_64_bf16.gguf"
    truncate -s 948779488 "$M/trellis2/gguf/tex_dec_next_dc_f16c32_fp16.gguf"
    truncate -s 606992192 "$M/dinov3/dino_f16.gguf"
    : > "$T/curl.log"
    OUT=$(PATH="$T/fake:$PATH" FAKE_FAIL=1 "$K" setup "$M" --yes --all </dev/null 2>&1); RC=$?
    eq "setup com tudo instalado: codigo 0" "$RC" "0"; has "nada a baixar" "$OUT" "Nothing to download"
    eq "nada a baixar: nao chama o curl" "$(wc -c < "$T/curl.log" | tr -d ' ')" "0"
fi
OUT=$("$K" setup --nada 2>&1); eq "setup com opcao desconhecida: codigo 2" "$?" "2"

########## 3. update ##########
I="$T/inst"; S="$T/src"; mkdir -p "$I" "$S/src"; cp "$K" "$I/katana"; : > "$S/src/katana.c"
good_build() { printf 'cp "%s" katana && printf marca-nova >> katana\n' "$K" > "$S/build.sh"; }
V="$HOME/.katana/versions"
up() { ( cd "$T" && "$I/katana" update "$@" 2>&1 ); }
OUT=$(up); eq "sem fonte: erro" "$?" "1"; has "sem fonte: diz como" "$OUT" "--from"
OUT=$(up --rollback); has "rollback sem versao guardada" "$OUT" "nao ha versao guardada"
echo 'echo quebrou >&2; exit 1' > "$S/build.sh"
OUT=$(up --from "$S"); eq "compilacao falha: erro" "$?" "1"; has "compilacao falha: mostra a saida" "$OUT" "quebrou"
cmp -s "$I/katana" "$K" && ok "compilacao falha: nada trocado" || bad "compilacao falha: nada trocado" "$OUT"
printf 'printf "#!/bin/sh\\nexit 1\\n" > katana && chmod +x katana\n' > "$S/build.sh"
OUT=$(up --from "$S"); eq "conferencia falha: erro" "$?" "1"; has "conferencia falha: nada foi trocado" "$OUT" "nada foi trocado"
cmp -s "$I/katana" "$K" && ok "conferencia falha: o instalado fica" || bad "conferencia falha: o instalado fica" "$OUT"
good_build; mkdir -p "$S/tools/tooltest"; echo 'echo suite-ruim; exit 1' > "$S/tools/tooltest/files.sh"
OUT=$(up --from "$S"); eq "suite falha: erro" "$?" "1"
cmp -s "$I/katana" "$K" && ok "suite falha: o instalado fica" || bad "suite falha: o instalado fica" "$OUT"
rm -rf "$S/tools"
mkdir -p "$V"; for n in 1 2 3 4 5 6; do echo velho > "$V/katana-20000101-00000$n"; done
printf 'update=%s\n' "$S" > "$HOME/.katana/katana.cfg"
OUT=$(up); RC=$?; eq "update= do katana.cfg: codigo 0" "$RC" "0"; has "update: diz o que instalou" "$OUT" "instalado:"
has "o instalado e o novo" "$(tail -c 10 "$I/katana")" "marca-nova"
eq "guarda no maximo 5 versoes" "$(ls "$V" | wc -l | tr -d ' ')" "5"
OUT=$(up --list); has "--list mostra o instalado" "$OUT" "instalado:"; has "--list mostra as guardadas" "$OUT" "$V/katana-"
OUT=$(up --rollback); eq "--rollback: codigo 0" "$?" "0"
cmp -s "$I/katana" "$K" && ok "--rollback volta o programa anterior" || bad "--rollback volta o programa anterior" "$OUT"
cp "$K" "$S/katana"
OUT=$( "$S/katana" update --from "$S" 2>&1 ); has "o proprio programa da pasta: recusa" "$OUT" "este ja e o programa desta pasta"

echo "distrib: $((N-F))/$N ok"
[ $F -eq 0 ]
