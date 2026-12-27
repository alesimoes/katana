#!/bin/sh
# Teste da ferramenta Hardware (src/tools/hardware.c, src/hw/): deteccao da maquina, lista, notas e kernels, sem modelo.
# Nao usa a placa: a parte do Vulkan roda desligada (KATANA_HW_VULKAN=0) e, se houver o Vulkan de CPU (lavapipe), so com ele.
# Uso: sh tools/tooltest/hardware.sh /caminho/do/katana
K=${1:?usage: hardware.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
D=$(mktemp -d); export KATANA_LOG="$D/agente.log"
trap 'rm -rf "$D"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $(printf %s "$3" | head -c 400)" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2" ;; *) echo "ok   $1" ;; esac; }
t() { KATANA_HW_VULKAN=${VK:-0} "$K" tool "$@" 2>/dev/null </dev/null; }

R=$(t Hardware '{}')
has "sem argumentos: a CPU" "CPU: " "$R"
has "sem argumentos: nucleos fisicos e logicos" " physical, " "$R"
has "sem argumentos: extensoes" "Extensions usable: " "$R"
has "sem argumentos: consequencias para o codigo" "What this means for code:" "$R"
has "sem argumentos: aponta para a lista" "action=list" "$R"
has "Vulkan desligado e dito" "KATANA_HW_VULKAN=0" "$R"
if [ -r /proc/cpuinfo ] && grep -q '^flags' /proc/cpuinfo; then      # x86 no Linux: cada extensao relatada esta nas flags do kernel
  FL=$(grep -m1 '^flags' /proc/cpuinfo); BAD=
  for f in $(printf '%s\n' "$R" | sed -n 's/^Extensions usable: //p'); do [ "$f" = sse3 ] && f=pni; case " $FL " in *" $f "*) ;; *) BAD="$BAD $f" ;; esac; done
  has "extensoes do CPUID batem com /proc/cpuinfo" "none" "none$BAD"
  C=$(grep -c '^processor' /proc/cpuinfo); has "numero de CPUs logicas bate com /proc/cpuinfo" ", $C logical" "$R"
  L1=$(cat /sys/devices/system/cpu/cpu0/cache/index0/size 2>/dev/null | tr -d K); [ -n "$L1" ] && has "L1d bate com o sysfs" "L1d $L1 KiB" "$R"
fi
R=$(t Hardware '{"action":"list"}')
for n in x86-intel x86-amd arm riscv other-cpus gpu-nvidia gpu-amd gpu-intel gpu-apple gpu-mobile vulkan-compute; do has "lista tem a nota $n" "  $n - " "$R"; done
for n in x86_avx2_dot x86_avx512_dot x86_avx512_vnni_dot x86_amx_int8 arm_neon_dot arm_neon_dotprod_i8 arm_sve_dot riscv_rvv_dot cuda_saxpy_dot glsl_saxpy glsl_dot_blocks; do has "lista tem o kernel $n" "  $n (" "$R"; done
for n in x86-intel x86-amd arm riscv gpu-nvidia gpu-amd gpu-intel gpu-apple gpu-mobile vulkan-compute; do
  R=$(t Hardware "{\"name\":\"$n\"}"); has "nota $n tem fontes" "## Sources" "$R"; has "nota $n diz o que nao foi conferido" "## Not verified" "$R"; has "nota $n cita um endereco" "https://" "$R"
done
R=$(t Hardware '{"name":"x86_avx512_vnni_dot"}')
has "kernel: fonte em C" "_mm512_dpbusd_epi32" "$R"
has "kernel: nome do arquivo" "// x86_avx512_vnni_dot.c" "$R"
has "kernel: fonte do fabricante" "Fonte: Intel Intrinsics Guide" "$R"
has "kernel: o que foi conferido" "Conferido:" "$R"
has "kernel CUDA diz que nao foi compilado com nvcc" "NAO compilado com nvcc" "$(t Hardware '{"name":"cuda_saxpy_dot"}')"
has "kernel pelo nome do arquivo" "svwhilelt_b32_u64" "$(t Hardware '{"name":"arm_sve_dot.c"}')"
has "nome em action vale como name" "# arm:" "$(t Hardware '{"action":"arm"}')"
has "pedaco unico do nome" "__riscv_vsetvl_e32m1" "$(t Hardware '{"name":"rvv"}')"
R=$(t Hardware '{"name":"gpu"}'); has "pedaco ambiguo: erro com os candidatos" "matches several: gpu-amd, gpu-apple" "$R"
R=$(t Hardware '{"name":"z80"}'); has "nome desconhecido: erro" "error: no note or kernel named \"z80\"" "$R"; has "nome desconhecido: lista os nomes" "x86-intel" "$R"
has "show sem name" "error: show needs name" "$(t Hardware '{"action":"show"}')"
has "linha de comando: katana hardware list" "vulkan-compute" "$(KATANA_HW_VULKAN=0 "$K" hardware list)"
has "linha de comando: katana hardware <nota>" "## Sources" "$("$K" hardware gpu-nvidia)"
# prompt: a ferramenta entra so pela linha de chamadas diretas, sem declaracao
P=$("$K" agentsys 2>/dev/null)
has "prompt: Hardware na linha de chamadas diretas" "Hardware(...)" "$P"
hasnt "prompt: sem declaracao completa da Hardware" '"name": "Hardware"' "$P"
has "ToolSearch acha a ferramenta" "Hardware" "$(t ToolSearch '{"query":"select:Hardware"}')"
hasnt "a ferramenta tem contrato de fluxo" "MISSING contract: Hardware" "$("$K" flow tools 2>/dev/null)"
# Vulkan so de CPU, se existir: limites lidos sem tocar na placa
LVP=; for j in /usr/share/vulkan/icd.d/lvp_icd*.json; do [ -f "$j" ] && LVP=$j; done
if [ -n "$LVP" ]; then
  R=$(VK=1 VK_DRIVER_FILES="$LVP" VK_ICD_FILENAMES="$LVP" VK_LOADER_LAYERS_DISABLE='*' t Hardware '{}')
  has "Vulkan de CPU: limites lidos" "invocations, shared memory" "$R"
  has "Vulkan de CPU: reconhecido como software" "software Vulkan device on the CPU" "$R"
fi
echo "$N testes, $F falhas"
exit $F
