#!/bin/sh
# teste da ferramenta Render sem modelo nem imagem de verdade: KATANA_RENDER_BIN aponta para um executavel de mentira que anota os argumentos
# uso: sh tools/tooltest/render.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok   $1"; else echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /'; F=$((F+1)); fi; }
hasnt() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "FAIL $1: unexpected [$3]"; F=$((F+1)); else echo "ok   $1"; fi; }
run() { "$K" tool "$@" 2>/dev/null; }
# executavel de mentira: grava os argumentos (um por linha) em args.txt e escreve a saida pedida em --out; FAKE_RC e o codigo de saida; FAKE_NOOUT nao escreve
cat > fake.sh <<'EOS'
#!/bin/sh
printf '%s\n' "$@" > "$PWD/args.txt"
prev=""; for a in "$@"; do [ "$prev" = "--out" ] && out="$a"; prev="$a"; done
[ -z "$FAKE_NOOUT" ] && [ -n "$out" ] && printf 'PNGDATA' > "$out"
[ -n "$FAKE_USED" ] && echo "$FAKE_USED"
[ -n "$FAKE_BRIEF" ] && printf '%b\n' "$FAKE_BRIEF"
for a in "$@"; do [ -f "$a" ] && case "$a" in /tmp/katana-brief-*) cp "$a" "$PWD/brief-seen.txt";; esac; done
echo "[render] progress line"; echo "[render] done"
exit ${FAKE_RC:-0}
EOS
chmod +x fake.sh
export KATANA_RENDER_BIN="$T/fake.sh"
mkdir -p "$T/mod/render"; : > "$T/mod/render/sd15-realistic-vision-lcm.gguf"; export KATANA_MODELS="$T/mod"
printf 'x' > view.png; printf 'MATERIAIS\n' > brief.md

o=$(run Render '{}'); has "needs request or brief" "$o" "error: give a brief"
o=$(run Render '{"request":"a room","engine":"dalle"}'); has "bad engine" "$o" "error: engine must be stable or flux"
o=$(run Render '{"request":"a room","image":"nope.png"}'); has "missing image" "$o" "error: cannot read the image nope.png"
o=$(run Render '{"request":"a room","image":"view.png","out":"view.png"}'); has "never overwrites the view" "$o" "error: out is the same file as image"

o=$(run Render '{"request":"a bright reception","image":"view.png"}'); a=$(cat args.txt)
has "default engine stable, default output next to the image" "$o" "view-render-stable.png"
has "result says rendered" "$o" "rendered with stable:"
has "output file exists" "$(ls)" "view-render-stable.png"
has "args: render generate" "$a" "generate"
has "args: engine stable" "$(printf '%s' "$a" | tr '\n' ' ')" "--engine stable --init view.png --nl a bright reception --lcm --out"

o=$(run Render '{"request":"it'"'"'s a \"quote\" $(touch pwned) `id`","image":"view.png","engine":"flux","out":"final.png"}'); a=$(cat args.txt)
has "flux with out" "$o" "final.png"
has "request reaches the engine as one argument, quotes intact" "$a" "it's a \"quote\" \$(touch pwned) \`id\`"
hasnt "no shell injection" "$(ls)" "pwned"

o=$(run Render '{"brief":"brief.md","image":"view.png","engine":"flux","request":"extra: warmer light"}'); a=$(cat args.txt | tr '\n' ' ')
has "brief passed" "$a" "--brief brief.md"
has "extra request kept" "$a" "--nl extra: warmer light"
o=$(FAKE_BRIEF='[brief] flux tokens 312/504' run Render '{"brief":"brief.md","image":"view.png","engine":"flux"}')
has "result reports brief tokens/limit" "$o" "brief: 312/504 tokens"
# o motor recusou o briefing (passou do limite): a ferramenta devolve so o erro, claro, para o modelo reescrever mais curto
o=$(FAKE_RC=1 FAKE_BRIEF='error: the brief has 812 tokens, the limit for flux is 504 (about 350 words): shorten it and send it again' run Render '{"brief":"brief.md","image":"view.png","engine":"flux"}')
has "refusal: the engine error comes back as is" "$o" "error: the brief has 812 tokens, the limit for flux is 504 (about 350 words): shorten it and send it again"
hasnt "refusal: not wrapped as a generic render failure" "$o" "render failed"
o=$(FAKE_BRIEF='[brief] stable tokens 90/296' run Render '{"brief":"brief.md","engine":"stable"}'); has "stable: tokens line" "$o" "brief: 90/296 tokens"
o=$(run Render '{"brief":"brief.md","engine":"flux"}'); hasnt "no engine line, no brief line" "$o" "brief:"
d=$(run ToolSearch '{"query":"select:Render"}')
has "description states the limits and the approval flow" "$d" "ASK the user whether it is approved"
has "description: any image, not only architecture" "$d" "Any picture"
has "description: engine does not rewrite" "$d" "does not rewrite"
has "description: over the limit is refused, not cut" "$d" "REFUSED, never cut"
hasnt "description: no relevance cut" "$d" "cut by relevance"

o=$(run Render '{"request":"no image","engine":"flux"}'); a=$(cat args.txt | tr '\n' ' ')
hasnt "no image: no --init" "$a" "--init"
has "no image: default output in the working folder, numbered because the first exists" "$o" "$T/render-flux-2.png"

o=$(FAKE_RC=3 run Render '{"request":"x","image":"view.png"}'); has "failed render reports the exit code and the last lines" "$o" "error: render failed (exit code 3): [render] progress line"
rm -f view-render-stable.png
o=$(FAKE_NOOUT=1 run Render '{"request":"x","image":"view.png"}'); has "no file written is an error" "$o" "was not written"
o=$(run ToolSearch '{"query":"select:Render"}'); has "the tool is in the registry (ToolSearch finds it)" "$o" "Render"

# brief como texto (varias linhas): vira arquivo temporario com o texto exato, apagado depois; size e steps passam
o=$(FAKE_USED="[flux] usado: dit=vulkan vae=vulkan" run Render '{"brief":"MATERIAIS:\n- \"Concreto\": concreto/cimento (~10% do quadro)\n","image":"view.png","engine":"flux","size":"1024x576","steps":2}'); a=$(cat args.txt | tr '\n' ' ')
has "brief text goes to a temp file" "$a" "--brief /tmp/katana-brief-"
has "temp brief has the exact text" "$(cat brief-seen.txt)" "- \"Concreto\": concreto/cimento (~10% do quadro)"
has "temp brief is removed" "$(ls /tmp | grep -c '^katana-brief-' )" "0"
has "size passes" "$a" "--size 1024x576"
has "steps pass" "$a" "--steps 2"
has "flux result carries the backend line" "$o" "[flux] usado: dit=vulkan vae=vulkan"
o=$(FAKE_USED="[stable] usado: unet=cuda vae=cuda" run Render '{"request":"x","image":"view.png"}'); has "stable result carries the engine's backend line" "$o" "[stable] usado: unet=cuda vae=cuda"
o=$(FAKE_USED="[stable] usado: unet=cuda vae=cpu" run Render '{"request":"x","image":"view.png"}'); has "stable result: mixed backends" "$o" "[stable] usado: unet=cuda vae=cpu"
o=$(run Render '{"request":"x","image":"view.png"}'); has "stable result without the line says unknown" "$o" "[stable] usado: unknown"
o=$(run Render '{"request":"x","size":"1000x500"}'); has "size must be a multiple of 64" "$o" "error: size must be WIDTHxHEIGHT"
o=$(run Render '{"request":"x","engine":"flux","steps":20}'); has "flux steps limit" "$o" "error: steps must be 1 to 8"
o=$(unset KATANA_RENDER_BIN; KATANA_MODELS="$T/empty" run Render '{"request":"x","engine":"flux"}'); has "no models: clear error" "$o" "models are not installed"

BS=$("$K" render brief selftest 2>&1); has "brief selftest: count, limit, refusal, short text intact" "$BS" "todos passaram"
MS=$("$K" render mask selftest "$T" 2>&1); has "mask selftest: cells, soft edge, composite, pin, outpaint canvas (no model)" "$MS" "todos passaram"
hasnt "mask selftest: no failed line" "$MS" "FALHOU"

# ---- so uma regiao e refeita (render/sdmask.c): region, mask, expand
o=$(run Render '{"brief":"a red sofa","region":"50,0,50,100"}'); has "region needs a picture" "$o" "error: region, mask and expand change a picture that exists"
o=$(run Render '{"brief":"a red sofa","image":"view.png","region":"50,0,50,100","expand":"10,0,10,0"}'); has "only one of region, mask, expand" "$o" "error: give only one of region, mask and expand"
o=$(run Render '{"brief":"a red sofa","image":"view.png","region":"right half"}'); has "region must be four numbers" "$o" "error: region must be four numbers"
o=$(run Render '{"brief":"a red sofa","image":"view.png","mask":"nomask.png"}'); has "mask file must exist" "$o" "error: cannot read the mask nomask.png"
o=$(run Render '{"brief":"a red sofa","image":"view.png","region":"50,0,50,100"}'); a=$(cat args.txt | tr '\n' ' ')
has "region reaches the engine as --mask-box" "$a" "--init view.png --mask-box 50,0,50,100"
hasnt "region: no strength forced (inside the mask the engine default is to redraw)" "$a" "--strength"
has "region: the result says the rest is kept" "$o" "only the marked area drawn again; the rest is kept as it was"
printf 'm' > m.png
o=$(run Render '{"brief":"a red sofa","image":"view.png","mask":"m.png","engine":"flux","strength":0.8}'); a=$(cat args.txt | tr '\n' ' ')
has "mask file reaches the engine (flux)" "$a" "--engine flux --init view.png --mask m.png"
o=$(run Render '{"brief":"a wide beach","image":"view.png","expand":"25,0,25,0"}'); a=$(cat args.txt | tr '\n' ' ')
has "expand reaches the engine as --outpaint" "$a" "--outpaint 25,0,25,0"
has "expand: the result says the canvas was widened" "$o" "the canvas widened; the original part is kept as it was"

# ---- a imagem seguinte parte da anterior (agent/images.c). Cada chamada abaixo e um processo novo que le o estado da sessao do arquivo:
# o mesmo caminho da sessao reaberta e do agente que se recarrega
mkdir im && cd im
S="$T/s.kstate"; rs() { KATANA_RESUME_FILE="$S" "$K" tool Render "$1" 2>/dev/null; }
al() { tr '\n' ' ' < args.txt; }
A="anime style, a young hero with a short sword and a round shield, standing in a forest clearing, clean lines"
o=$(rs '{"from":"last","brief":"darker"}'); has "from with no image yet: clear error" "$o" "error: no image was made in this conversation yet"
o=$(rs "{\"brief\":\"$A\",\"size\":\"768x448\",\"seed\":77}"); a=$(al)
has "first image: number, size, seed" "$o" "image #1: 768x448, seed 77, 4 steps"
has "first image: prompt in the result" "$o" "prompt used: $A"
has "seed reaches the engine" "$a" "--seed 77"
o=$(rs '{"from":"last","brief":"darker, at night"}'); a=$(al)
has "a brief with only the change keeps the scene" "$(cat brief-seen.txt)" "darker, at night, $A"
has "the last image is the reference" "$a" "--init $T/im/render-stable.png"
has "size carries over; strength and steps for an edit" "$a" "--size 768x448 --strength 0.60 --steps 8 --lcm"
has "result says where it came from" "$o" "image #2, changed from image #1"
has "the earlier file is kept" "$(ls)" "render-stable-2.png"
o=$(rs "{\"from\":1,\"strength\":1,\"brief\":\"$A, seen from the side\"}"); a=$(al)
has "strength 1: same seed" "$a" "--seed 77"; hasnt "strength 1: no pixels" "$a" "--init"
has "strength 1: said so" "$o" "another version of image #1"
P="pixel art, a young hero with a short sword and a round shield, standing in a forest clearing, 16-bit"
o=$(rs "{\"brief\":\"$P\"}"); a=$(al)
has "no from, same scene: the seed of the last one" "$a" "--seed 77"; has "no from, same scene: the size too" "$a" "--size 768x448"
o=$(rs "{\"brief\":\"$P\"}"); hasnt "the same call again: another seed, not the same picture" "$(al)" "--seed 77"
o=$(rs '{"brief":"a red apple on a table"}'); hasnt "another subject: nothing carried" "$(al)" "--size"; hasnt "another subject: no lineage" "$o" "of image #"
o=$(rs '{"from":"#1","engine":"flux"}'); a=$(al)
has "final with flux: starts from the approved picture" "$a" "--engine flux --init $T/im/render-stable.png"; has "final without brief: the same prompt" "$(cat brief-seen.txt)" "$A"
o=$(rs '{"from":"9","brief":"x"}'); has "unknown number: lists the images" "$o" "#3 $T/im/render-stable-3.png (stable, 768x448, seed 77, 4 steps, from #1): anime style"
o=$(rs '{"from":"1","brief":"x","strength":3}'); has "strength out of range" "$o" "error: strength must be"
rm render-stable.png; o=$(rs "{\"from\":\"1\",\"brief\":\"$A, in the rain\"}"); a=$(al)
has "file deleted: drawn again from the recipe" "$a" "--seed 77"; hasnt "file deleted: no reference" "$a" "--init"; hasnt "file deleted: its name is not reused" "$(ls)" "render-stable.png"
o=$(rs "{\"from\":\"2\",\"brief\":\"$A, night\",\"out\":\"render-stable-2.png\"}"); has "out on an image of the conversation: numbered, not overwritten" "$o" "render-stable-2-2.png"
o=$("$K" flow state "$S"); has "capsule (summary, cold resume) lists the images" "$o" "images made in this conversation, newest first"
has "capsule has the prompt and the seed" "$o" "seed 77, 4 steps, from #3): pixel art, a young hero"
for i in 1 2 3 4 5 6 7 8; do rs '{"brief":"a red apple on a table"}' >/dev/null; done
o=$(rs '{"from":"last"}'); has "the list is bounded and still works" "$o" "changed from image #"
NI=$(grep -c "$(printf '\tI\t')" "$S"); N=$((N+1)); if [ "$NI" -le 13 ]; then echo "ok   the state keeps only the newest images"; else echo "FAIL state has $NI images"; F=$((F+1)); fi
# so uma regiao de uma imagem da conversa: os pixels dela entram, mesmo no stable, e sem a forca padrao de 0.6
o=$(rs '{"from":"last","brief":"a blue door","region":"10,10,30,60"}'); a=$(al)
has "region with from: the picture is the start image" "$a" "--init $T/im/"
has "region with from: mask box passed" "$a" "--mask-box 10,10,30,60"
hasnt "region with from: no default strength 0.6" "$a" "--strength 0.60"
has "region with from: the result names the image and what was kept" "$o" "with only the marked area drawn again"
cd ..
echo "$N checks, $F failed"
[ "$F" = 0 ]
