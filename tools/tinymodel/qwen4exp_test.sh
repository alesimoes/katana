#!/bin/sh
# qwen4exp: estados por camada e logits do katana contra a referencia em Python puro (qwen4exp_ref.py), sem modelo de verdade.
# Sementes e tamanhos, caches KV fp32/fp16/Q8_0, e mutacoes da referencia que o teste tem que acusar.
# Uso: sh tools/tinymodel/qwen4exp_test.sh   (da raiz do repositorio, com ./katana compilado)
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export KATANA_CPU=1
# modo exato: o adiamento dos frios (padrao) muda a saida e as comparacoes com a referencia sao bit a bit
export KATANA_MOE_DEFER=0
fail=0
chk() { ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" 2>/dev/null | tail -1 | grep -q "q4check: OK"; }
for c in "1 72" "2 72" "3 72" "4 9" "5 200"; do
  set -- $c
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed "$1" --n "$2" >/dev/null || fail=1
  if chk; then echo "semente $1, $2 tokens: ok"; else echo "semente $1, $2 tokens: FALHOU"; fail=1; fi
done
# pares fundidos num tensor so (como nos arquivos do Qwen4): mesmas contas; na ordem trocada o teste tem que falhar
for c in "1 72" "5 200"; do
  set -- $c
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed "$1" --n "$2" --fused >/dev/null || fail=1
  if chk; then echo "pares fundidos, semente $1, $2 tokens: ok"; else echo "pares fundidos, semente $1, $2 tokens: FALHOU"; fail=1; fi
done
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 1 --fused swap >/dev/null || fail=1
if chk; then echo "pares fundidos na ordem trocada: passou (FALHOU)"; fail=1; else echo "pares fundidos na ordem trocada: acusada, ok"; fi
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 1 >/dev/null
if KATANA_CPU_KV16=1 chk; then echo "cache fp16: ok"; else echo "cache fp16: FALHOU"; fail=1; fi
# ativacoes saturadas (|x| > 88: expf estoura): nada pode virar NaN
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 1 --big 300 >/dev/null
if ! ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" 2>/dev/null | grep -q "nao finitos"; then echo "ativacoes saturadas: ok"; else echo "ativacoes saturadas: FALHOU"; fail=1; fi
# prefixo em disco (gravar, estragar, restaurar: bit a bit), volta no cache e lote x token a token com texto
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 2 >/dev/null
if KATANA_CACHE_DIR="$D/cache" ./katana selftest "$D/q4-00001-of-00002.gguf" --deep --tokens 96 2>&1 | grep -c "bit a bit: OK\|selftest --deep: OK" | grep -q 3; then echo "prefixo em disco e selftest --deep: ok"; else echo "prefixo em disco e selftest --deep: FALHOU"; fail=1; fi
# geracao na placa (se houver): logits token a token e misto contra a mesma referencia. O misto alterna lote e token: a
# janela dos n-gramas vai para a placa e volta pelo q4g_ple_home (o mesmo caminho do prefixo em disco) varias vezes
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 60 --gpu >/dev/null
env -u KATANA_CPU ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste da geracao na placa pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "n-gramas na placa em [1-9][0-9]* tokens (0 com.*janela movida [1-9]" "$D/gpu.out"; then echo "geracao na placa (n-gramas no q4ple, janela entre lote e token): ok"; else echo "geracao na placa: FALHOU"; fail=1; fi
# projecoes dos n-gramas sem VRAM (KATANA_Q4_VRAM_MB pequeno): K e V saem na CPU e sobem prontos; o resto na placa
env -u KATANA_CPU KATANA_Q4_VRAM_MB=6 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste das projecoes dos n-gramas na CPU pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "projecoes dos n-gramas .* na CPU" "$D/gpu.out" && grep -q "n-gramas na placa em [1-9]" "$D/gpu.out"; then echo "projecoes dos n-gramas na CPU, resto na placa: ok"
else echo "projecoes dos n-gramas na CPU: FALHOU"; fail=1; fi
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 20 --gpu --fused >/dev/null
env -u KATANA_CPU ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste da placa com pares fundidos pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out"; then echo "geracao na placa, pares fundidos: ok"; else echo "geracao na placa, pares fundidos: FALHOU"; fail=1; fi
# prompt em lote na placa (se houver): modelo --mm (largura 64, Q8_0), produtos densos e especialistas do lote na placa;
# todos nas vagas, parte fria na CPU e parte fria em vagas temporarias. O lote tem que ter passado pela placa de verdade.
# (o Qwen4 sobe ate VK_TMAX por camada; KATANA_VK_COLDU=2 deixa frios na CPU)
# KATANA_Q4_SLG=1: frios da CPU em fatias de um grupo, com as temporarias subindo entre elas (o gancho do vk_moe_cold_cpu)
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 40 --mm --fused >/dev/null
for e in "X=0" "KATANA_EXPERT_MB=4" "KATANA_EXPERT_MB=4 KATANA_VK_COLDT=4" "KATANA_EXPERT_MB=4 KATANA_VK_COLDT=2 KATANA_VK_COLDU=2 KATANA_Q4_SLG=1" "KATANA_EXPERT_MB=4 KATANA_VK_COLDT=2 KATANA_VK_COLDU=8 KATANA_VK_COLDMIN=1 KATANA_Q4_SLG=1"; do
  env -u KATANA_CPU KATANA_Q4_MVROWS=64 $e ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
  if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do lote na placa ($e) pulado, ok"
  elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "lote na placa: 65 tokens em 4 passadas, 232 produtos densos; especialistas: 1[0-9]* pares na placa" "$D/gpu.out" && grep -q "DeltaNet na placa em [1-9]" "$D/gpu.out" && grep -q "nucleo da atencao na placa em [1-9].* [1-9][0-9]* produtos q4mv em lote; atencao toda na placa em [1-9]" "$D/gpu.out"; then
    echo "lote na placa ($e): ok, $(grep -o 'especialistas: [0-9]* pares na placa ([^)]*), [0-9]* na CPU' "$D/gpu.out")"
  else echo "lote na placa ($e): FALHOU"; fail=1; fi
done
# shards do katana pack (modelo em partes): verify, carga direto dos shards e as mesmas contas com as vagas temporarias
# lidas do shard; e a identidade: trocar a segunda parte (so pesos) invalida os shards
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 40 --mm --fused >/dev/null
rm -rf "$D/q4-00001-of-00002.gguf.ktn"
if ./katana pack "$D/q4-00001-of-00002.gguf" >"$D/pack.out" 2>&1 && ./katana verify "$D/q4-00001-of-00002.gguf" | grep -q ": OK"; then echo "pack e verify do modelo em partes: ok"
else echo "pack e verify do modelo em partes: FALHOU"; fail=1; fi
env -u KATANA_CPU KATANA_Q4_MVROWS=64 KATANA_EXPERT_MB=4 KATANA_VK_COLDT=4 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste das vagas temporarias pelos shards pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "especialistas de [1-9][0-9]* camadas direto dos shards" "$D/gpu.out" && grep -q "([1-9][0-9]* em vagas temporarias)" "$D/gpu.out"; then echo "vagas temporarias pelos shards: ok"
else echo "vagas temporarias pelos shards: FALHOU"; fail=1; fi
# o mesmo com os frios da CPU em fatias de um grupo: o gancho entre as fatias tem que rodar (quantas vagas sobem nele depende
# de quando a thread termina cada leitura; no modelo pequeno a CPU acaba antes, entao o numero so e mostrado)
env -u KATANA_CPU KATANA_Q4_MVROWS=64 KATANA_EXPERT_MB=4 KATANA_VK_COLDT=1 KATANA_VK_COLDU=1 KATANA_VK_COLDMIN=2 KATANA_Q4_SLG=1 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do gancho entre as fatias pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "direto dos shards" "$D/gpu.out" && grep -q "gancho entre as fatias: [1-9][0-9]* chamadas" "$D/gpu.out"; then echo "temporarias dos shards com o gancho entre as fatias dos frios: ok, $(grep -o 'gancho entre as fatias: [0-9]* chamadas, [0-9]* vagas' "$D/gpu.out")"
else echo "temporarias dos shards entre as fatias: FALHOU"; fail=1; fi
# U subidas sobre T vagas: 2 vagas na VRAM e ate 8 subidas por camada (minimo de 1 par), com o gancho entre as fatias; a
# subida j vai para a vaga j % 2, entao alguma tem que reusar uma vaga ja usada na mesma camada
env -u KATANA_CPU KATANA_Q4_MVROWS=64 KATANA_EXPERT_MB=4 KATANA_VK_COLDT=2 KATANA_VK_COLDU=8 KATANA_VK_COLDMIN=1 KATANA_Q4_SLG=1 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste de U subidas sobre T vagas pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "direto dos shards" "$D/gpu.out" && grep -q "subidas, [1-9][0-9]* em vaga reusada).*vagas [0-9]* + 2 temporarias (ate 8 subidas por camada)" "$D/gpu.out"; then echo "U subidas sobre T vagas (T=2, U=8): ok, $(grep -o '[0-9]* subidas, [0-9]* em vaga reusada' "$D/gpu.out")"
else echo "U subidas sobre T vagas (T=2, U=8): FALHOU"; fail=1; fi
mkdir -p "$D/o"; python3 tools/tinymodel/qwen4exp_ref.py "$D/o" --seed 4 --n 40 --mm --fused >/dev/null
: >"$D/gpu.out"
if [ "$(wc -c <"$D/o/q4-00002-of-00002.gguf")" = "$(wc -c <"$D/q4-00002-of-00002.gguf")" ]; then
  mv "$D/q4-00002-of-00002.gguf" "$D/parte2.keep"; cp "$D/o/q4-00002-of-00002.gguf" "$D/q4-00002-of-00002.gguf"
  env -u KATANA_CPU ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1     # falha nas contas (outros pesos): so importa a carga
  mv "$D/parte2.keep" "$D/q4-00002-of-00002.gguf"
fi
if grep -q "shards: .* nao confere com o GGUF" "$D/gpu.out" && ! grep -q "direto dos shards" "$D/gpu.out"
then echo "so a parte 2 trocada (mesmo tamanho): shards recusados, ok"; else echo "so a parte 2 trocada: shards nao recusados (FALHOU)"; fail=1; fi
rm -rf "$D/o"
rm -rf "$D/q4-00001-of-00002.gguf.ktn"

# adiamento dos frios no padrao (ligado; muda a saida, a regua dele e o codebench): na placa, com frios, tem que rodar ate
# o fim com numeros finitos, adiando tambem a camada anterior aos n-gramas (q4ple no q4g_defer_emit)
env -u KATANA_CPU -u KATANA_MOE_DEFER KATANA_EXPERT_MB=4 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do adiamento padrao pulado, ok"
elif grep -q "q4check: " "$D/gpu.out" && ! grep -q "nao finitos\|falha na execucao" "$D/gpu.out" && grep -q "n-gramas na placa em [1-9][0-9]* tokens ([1-9]" "$D/gpu.out" && grep -q "[1-9][0-9]* camadas de atencao com o adiamento" "$D/gpu.out"; then echo "adiamento padrao na placa (tambem na camada dos n-gramas e nas de atencao): ok"
else echo "adiamento padrao na placa: FALHOU"; fail=1; fi
# residual do lote na placa: sem KATANA_Q4_MVROWS os misturadores ficam no q4mv e o residual (X) fica na placa no lote todo
env -u KATANA_CPU ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do residual do lote na placa pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "residual na placa em [1-9]" "$D/gpu.out" && grep -q "atencao esparsa toda na placa em [1-9][0-9]* camadas-token ([1-9]" "$D/gpu.out"; then echo "residual do lote na placa e atencao esparsa de um token toda na placa: ok"
else echo "residual do lote na placa: FALHOU"; fail=1; fi
# indexador do lote na placa (notas e top-k causal): as mesmas posicoes que a CPU escolhe, token a token
env -u KATANA_CPU KATANA_Q4_MVROWS=64 ./katana q4bdiff "$D/q4-00001-of-00002.gguf" LICENSE 200 >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do indexador na placa pulado, ok"
elif grep -q "q4bdiff: OK" "$D/gpu.out" && grep -q "indexador conferido com a CPU em [1-9][0-9]* tokens-camada, 0 com posicoes diferentes" "$D/gpu.out"; then echo "indexador do lote na placa: ok"
else echo "indexador do lote na placa: FALHOU"; fail=1; fi
# a combinacao real: atencao toda na placa (k/v fora do produto em lote sobem transpostos) junto com o residual na placa
env -u KATANA_CPU KATANA_Q4_MVROWS=128 ./katana q4bdiff "$D/q4-00001-of-00002.gguf" LICENSE 200 >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste da atencao com o residual na placa pulado, ok"
elif grep -q "q4bdiff: OK" "$D/gpu.out" && grep -q "atencao toda na placa em [1-9]" "$D/gpu.out" && grep -q "residual na placa em [1-9]" "$D/gpu.out"; then echo "atencao toda e residual na placa juntos: ok"
else echo "atencao toda e residual na placa juntos: FALHOU"; fail=1; fi
# lote com a placa seguido de lote com a placa sem o residual (bits 8191 e 4095): a entrada pronta de um lote nao vale no outro
env -u KATANA_CPU ./katana q4bench "$D/q4-00001-of-00002.gguf" LICENSE 200 4 8191 4095 2 >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste de lotes seguidos pulado, ok"
elif grep -o "argmax igual [0-9]*/[0-9]*" "$D/gpu.out" | awk -F'[ /]' '$3 != $4 { bad = 1 } END { exit bad || NR == 0 }'; then echo "lotes seguidos com e sem o residual na placa: ok"
else echo "lotes seguidos com e sem o residual na placa: FALHOU"; fail=1; fi
# quentes enviados antes do roteamento (KATANA_PREHOT=1|2 e o bit 8192; vk_moe_pre), nos dois portoes: com as vagas
# apertadas (quentes e frios na mesma camada) a geracao tem que passar pelo portao e ir ate o fim com numeros finitos.
# So vale com a thread carregadora; sem ela o motor diz que desligou e o caso e pulado. Os logits das passadas com e
# sem o bit nao sao julgados: entre duas passadas do mesmo processo o calor muda (quem e quente e quem e frio), e isso
# ja muda os ultimos bits; a diferenca e so mostrada. A igualdade bit a bit e conferida no modelo de verdade, entre
# dois processos com o mesmo calor (docs/qwen4-presubmit-hot.md)
for pg in 1 2; do
  env -u KATANA_CPU KATANA_PREHOT=$pg KATANA_EXPERT_MB=4 ./katana q4bench "$D/q4-00001-of-00002.gguf" LICENSE 200 8 8191 16383 2 >"$D/gpu.out" 2>&1
  if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste dos quentes antes do roteamento (portao $pg) pulado, ok"
  elif grep -q "quentes antes do roteamento desligados" "$D/gpu.out"; then echo "quentes antes do roteamento (portao $pg) pulado: $(grep -o 'desligados (.*)' "$D/gpu.out" | head -1), ok"
  elif grep -q "quentes enviados antes do roteamento em [1-9]" "$D/gpu.out" && ! grep -qiw "nan\|inf\|falha na execucao" "$D/gpu.out" && [ "$(grep -c '^B opt=16383' "$D/gpu.out")" = 2 ]; then
    echo "quentes enviados antes do roteamento (portao $pg): ok, $(grep '^B opt=16383' "$D/gpu.out" | tail -1 | grep -o 'logits:.*')"
  else echo "quentes enviados antes do roteamento (portao $pg): FALHOU"; fail=1; fi
done
# KATANA_Q4_MVROWS=128: o up dos misturadores sai do q4mv e vai pelo produto em lote (tr32 -> vk_mm_p -> tr32 no q4g_hcr_n)
env -u KATANA_CPU KATANA_Q4_MVROWS=128 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste do residual com up no produto em lote pulado, ok"
elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "residual na placa em [1-9]" "$D/gpu.out"; then echo "residual do lote na placa (up no produto em lote): ok"
else echo "residual do lote na placa (up no produto em lote): FALHOU"; fail=1; fi
# tipos dos especialistas do Qwen3.8-Flash-Next (--lowexp: largura 256, gate/up IQ3_XXS, down Q2_0): na CPU pelos nucleos
# inteiros e, na placa, nas vagas pelo layout exato de 8 bits (gpu_pack_row), token a token e no lote
python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 10 --lowexp --fused >/dev/null || fail=1
if chk; then echo "especialistas IQ3_XXS/Q2_0 na CPU: ok"; else echo "especialistas IQ3_XXS/Q2_0 na CPU: FALHOU"; fail=1; fi
for e in "X=0" "KATANA_EXPERT_MB=24 KATANA_VK_COLDT=2"; do
  env -u KATANA_CPU KATANA_Q4_MVROWS=64 $e ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
  if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste dos especialistas IQ3_XXS/Q2_0 na placa ($e) pulado, ok"
  elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "especialistas nas vagas" "$D/gpu.out" && grep -q "especialistas: [1-9][0-9]* pares na placa" "$D/gpu.out"; then
    echo "especialistas IQ3_XXS/Q2_0 na placa ($e): ok, $(grep -o 'especialistas: [0-9]* pares na placa ([^)]*), [0-9]* na CPU' "$D/gpu.out")"
  else echo "especialistas IQ3_XXS/Q2_0 na placa ($e): FALHOU"; fail=1; fi
done
# camada de atencao do lote sem leituras no meio (bit 16384, vk_q4att.c): largura 128 com KATANA_Q4_MVROWS=128 e a forma em
# que a saida da atencao vai pelo produto em lote com os misturadores no q4mv (residual na placa), como no Qwen4. A entrada do
# bloco nao desce, o ik sai na placa e as linhas novas do cache KV descem na leitura do feed-forward; logits iguais sem o bit
# --ihd muda por onde sai o indexador: 8 = q e k no q4mv; 64 = q no produto em lote e k no q4mv (a combinacao do Qwen4);
# 128 = os dois no produto em lote (o k escreve por cima de onde o misturador deixou a entrada). O KATANA_CACHE_DIR grava e
# restaura o prefixo a partir do cache KV da CPU: acusa linhas novas que nao desceram (a geracao sozinha usa o espelho). Vai num
# processo a parte so com o bit ligado: uma passada sem ele gravaria as mesmas linhas e esconderia a falta
for ih in 8 64 128; do
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 40 --mm --fused --dim 128 --ihd $ih >/dev/null || fail=1
  env -u KATANA_CPU KATANA_Q4_MVROWS=128 ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
  env -u KATANA_CPU KATANA_Q4_MVROWS=128 ./katana q4bench "$D/q4-00001-of-00002.gguf" LICENSE 200 4 16383 32767 2 >"$D/gpu2.out" 2>&1
  env -u KATANA_CPU KATANA_Q4_MVROWS=128 KATANA_CACHE_DIR="$D/cache" ./katana q4bench "$D/q4-00001-of-00002.gguf" LICENSE 200 4 32767 32767 1 >"$D/gpu3.out" 2>&1
  if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste da cadeia da atencao do lote (indexador de $ih) pulado, ok"
  elif grep -q "q4check: OK" "$D/gpu.out" && grep -q "cadeia da atencao: [1-9][0-9]* camadas-passada sem a entrada descer.*, [1-9][0-9]* com as linhas novas do cache KV na leitura do feed-forward (0 lidas a parte)" "$D/gpu.out" \
       && [ "$(grep -c '^B opt=32767.*maior diferenca 0.000e+00' "$D/gpu2.out")" = 2 ] && grep -q "restaurado sim.*; 4 tokens gerados depois, 4 com logits iguais" "$D/gpu3.out"; then echo "cadeia da atencao do lote (indexador de $ih): ok"
  else echo "cadeia da atencao do lote (indexador de $ih): FALHOU"; fail=1; fi
done
# todas as regras da referencia, uma errada por vez: o teste precisa falhar
for m in nosparse rowpos noeos silu nodilation meaninject notile norelu; do
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 1 --mutate $m >/dev/null || fail=1
  if chk; then echo "mutacao $m: passou (FALHOU)"; fail=1; else echo "mutacao $m: acusada, ok"; fi
done
# imagem no meio do prompt (posicoes de 3 eixos na atencao e no indexador, id da imagem nos n-gramas): CPU e placa; com a
# referencia errada (posicoes de texto, ou ids internos nos n-gramas) o teste tem que falhar
for s in 7 8; do
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed $s --n 60 --image >/dev/null || fail=1
  if chk; then echo "imagem, semente $s: ok"; else echo "imagem, semente $s: FALHOU"; fail=1; fi
done
for m in noimgpos imgid; do
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 7 --n 60 --image --mutate $m >/dev/null || fail=1
  if chk; then echo "imagem, mutacao $m: passou (FALHOU)"; fail=1; else echo "imagem, mutacao $m: acusada, ok"; fi
done
for c in "--gpu|X=0" "--mm --fused|KATANA_Q4_MVROWS=64" "--mm --fused|X=0" "--mm --fused --dim 128 --ihd 64|KATANA_Q4_MVROWS=128"; do
  python3 tools/tinymodel/qwen4exp_ref.py "$D" --seed 3 --n 60 --image ${c%|*} >/dev/null || fail=1
  env -u KATANA_CPU ${c#*|} ./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" >"$D/gpu.out" 2>&1
  if ! grep -q "GPU: Vulkan" "$D/gpu.out"; then echo "sem placa: teste da imagem na placa ($c) pulado, ok"
  elif grep -q "q4check: OK" "$D/gpu.out" && { [ "${c#*--ihd}" = "$c" ] || grep -q "cadeia da atencao: [1-9][0-9]* camadas-passada sem a entrada descer" "$D/gpu.out"; }; then echo "imagem na placa ($c): ok"; else echo "imagem na placa ($c): FALHOU"; fail=1; fi
done
# partes: a segunda sozinha e a primeira sem a segunda tem que dar erro claro
./katana info "$D/q4-00002-of-00002.gguf" 2>&1 | grep -q "abra a primeira" && echo "parte 2 sozinha: erro claro, ok" || { echo "parte 2 sozinha: FALHOU"; fail=1; }
rm "$D/q4-00002-of-00002.gguf"
./katana q4check "$D/q4-00001-of-00002.gguf" "$D/ref.bin" 2>&1 | grep -q "Nao consegui abrir.*00002" && echo "sem a parte 2: erro claro, ok" || { echo "sem a parte 2: FALHOU"; fail=1; }
exit $fail
