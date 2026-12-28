#!/bin/sh
# Compila e roda os kernels de exemplo de src/hw/kernels/ onde esta maquina permite, e diz o que nao pode ser conferido.
# Nada aqui usa a placa de video: os shaders rodam so no Vulkan de CPU (lavapipe) e o CUDA so passa pelo front-end do clang.
# Compilacoes com nice -n 19. Temporarios numa pasta propria, apagada no fim. Uso: sh tools/hwtest/run.sh
cd "$(dirname "$0")/.." && cd .. || exit 1
K=src/hw/kernels; H=tools/hwtest
T=$(mktemp -d "${TMPDIR:-/tmp}/katana-hwtest.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
N=0; F=0; S=0
ok() { N=$((N+1)); echo "ok   $1"; }
fail() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; }
skip() { S=$((S+1)); echo "skip $1"; }
have() { command -v "$1" >/dev/null 2>&1; }
# roda um binario de teste: 0 = ok, 77 = a CPU nao tem a extensao (skip), outro = falha
run() { name=$1; shift; out=$("$@" 2>&1); rc=$?; if [ $rc = 0 ]; then ok "$name: $out"; elif [ $rc = 77 ]; then skip "$name: $out"; else fail "$name: $out"; fi; }
cc_x86() { name=$1; shift; if nice -n 19 gcc -O2 -Wall -Werror -DHW_TEST "$@" "$K/$name.c" -o "$T/$name" -lm 2>"$T/err"; then ok "$name compiles (gcc $*)"; return 0; else fail "$name compile: $(head -3 "$T/err")"; return 1; fi; }

case $(uname -m) in
x86_64)
  cc_x86 x86_avx2_dot -mavx2 -mfma && run "x86_avx2_dot runs" "$T/x86_avx2_dot"
  cc_x86 x86_avx512_dot -mavx512f && run "x86_avx512_dot runs" "$T/x86_avx512_dot"
  cc_x86 x86_avx512_vnni_dot -mavx512f -mavx512bw -mavx512vnni && run "x86_avx512_vnni_dot runs" "$T/x86_avx512_vnni_dot"
  cc_x86 x86_amx_int8 -mamx-tile -mamx-int8 && run "x86_amx_int8 runs" "$T/x86_amx_int8"
  ;;
*) skip "x86 kernels (host is $(uname -m))" ;;
esac

# aarch64: compilador cruzado + emulacao de usuario (ou nativo, se o host for aarch64)
A64CC=; A64RUN=
if [ "$(uname -m)" = aarch64 ]; then A64CC=gcc
elif have aarch64-linux-gnu-gcc && have qemu-aarch64; then A64CC=aarch64-linux-gnu-gcc; A64RUN="qemu-aarch64 -cpu max"; fi
if [ -n "$A64CC" ]; then
  a64() { name=$1; shift; if nice -n 19 $A64CC -O2 -Wall -Werror -static -DHW_TEST "$@" "$K/$name.c" -o "$T/$name" -lm 2>"$T/err"; then ok "$name compiles ($A64CC $*)"; return 0; else fail "$name compile: $(head -3 "$T/err")"; return 1; fi; }
  a64 arm_neon_dot && run "arm_neon_dot runs (emulated)" $A64RUN "$T/arm_neon_dot"
  a64 arm_neon_dotprod_i8 -march=armv8.2-a+dotprod && run "arm_neon_dotprod_i8 runs (emulated)" $A64RUN "$T/arm_neon_dotprod_i8"
  if a64 arm_sve_dot -march=armv8-a+sve; then
    if [ -n "$A64RUN" ]; then for vl in 16 32 64 256; do run "arm_sve_dot runs (emulated, $((vl*8))-bit vectors)" qemu-aarch64 -cpu max,sve-default-vector-length=$vl "$T/arm_sve_dot"; done
    else run "arm_sve_dot runs" "$T/arm_sve_dot"; fi
  fi
else skip "aarch64 kernels (no aarch64-linux-gnu-gcc + qemu-aarch64)"; fi

# riscv64: clang + lld, arnes sem libc, emulacao de usuario com VLEN diferentes
if have clang && have ld.lld && have qemu-riscv64; then
  if nice -n 19 clang --target=riscv64-unknown-linux-gnu -march=rv64gcv -mno-relax -O2 -Wall -Werror -ffreestanding -fno-builtin -nostdlib -static -fuse-ld=lld \
       "$K/riscv_rvv_dot.c" "$H/rv_harness.c" -o "$T/rvv" 2>"$T/err"; then
    ok "riscv_rvv_dot compiles (clang rv64gcv)"
    for vlen in 128 256 1024; do run "riscv_rvv_dot runs (emulated, VLEN=$vlen)" qemu-riscv64 -cpu rv64,v=true,vlen=$vlen,rvv_ta_all_1s=true "$T/rvv"; done
  else fail "riscv_rvv_dot compile: $(head -3 "$T/err")"; fi
else skip "riscv_rvv_dot (needs clang with the riscv64 target, ld.lld and qemu-riscv64)"; fi

# CUDA: sem o SDK so da para conferir a sintaxe do codigo de dispositivo (front-end CUDA do clang + declaracoes substitutas)
if have nvcc; then
  if nice -n 19 nvcc -O2 -c "$K/cuda_saxpy_dot.cu" -o "$T/cuda.o" 2>"$T/err"; then ok "cuda_saxpy_dot compiles (nvcc); not run: the test never uses the card"; else fail "cuda_saxpy_dot nvcc: $(head -3 "$T/err")"; fi
elif have clang; then
  if nice -n 19 clang -x cuda -nocudainc -nocudalib -fsyntax-only -Wall -Werror -include "$H/cuda_shim.h" "$K/cuda_saxpy_dot.cu" 2>"$T/err"; then
    ok "cuda_saxpy_dot device code parses (clang CUDA front end, stub declarations)"; skip "cuda_saxpy_dot: not compiled by nvcc and not run (no NVIDIA SDK here; the test never uses the card)"
  else fail "cuda_saxpy_dot syntax: $(head -3 "$T/err")"; fi
else skip "cuda_saxpy_dot (no nvcc, no clang)"; fi

# GLSL compute: SPIR-V com glslang; execucao so no Vulkan de CPU (lavapipe), nunca na placa
GL=; for g in glslang glslangValidator; do have $g && { GL=$g; break; }; done
LVP=; for j in /usr/share/vulkan/icd.d/lvp_icd*.json; do [ -f "$j" ] && LVP=$j; done
if [ -n "$GL" ]; then
  for s in glsl_saxpy glsl_dot_blocks; do
    if nice -n 19 $GL -V "$K/$s.comp" -o "$T/$s.spv" >"$T/err" 2>&1; then ok "$s compiles to SPIR-V ($GL)"; else fail "$s glslang: $(head -3 "$T/err")"; fi
  done
  if [ -n "$LVP" ] && nice -n 19 gcc -O1 -I vk/include "$H/vkrun.c" -o "$T/vkrun" -lvulkan -lm 2>"$T/err"; then
    run "glsl_saxpy runs (CPU Vulkan)" env VK_DRIVER_FILES="$LVP" VK_ICD_FILENAMES="$LVP" VK_LOADER_LAYERS_DISABLE='*' nice -n 19 "$T/vkrun" saxpy "$T/glsl_saxpy.spv"
    run "glsl_dot_blocks runs (CPU Vulkan)" env VK_DRIVER_FILES="$LVP" VK_ICD_FILENAMES="$LVP" VK_LOADER_LAYERS_DISABLE='*' nice -n 19 "$T/vkrun" dot "$T/glsl_dot_blocks.spv"
  else skip "GLSL shaders not executed (no CPU Vulkan driver or harness did not build: $(head -1 "$T/err" 2>/dev/null))"; fi
  skip "GLSL shaders on a real GPU: never run by this test"
else skip "GLSL shaders (no glslang)"; fi

# a deteccao (src/hw/hwdetect.c) sozinha: nesta maquina com o Vulkan desligado, e a parte de aarch64 em emulacao
if nice -n 19 gcc -O1 -Wall -Werror -I vk/include -DHWD_STANDALONE src/hw/hwdetect.c -o "$T/hwd" -ldl 2>"$T/err"; then
  ok "hwdetect compiles standalone"
  out=$(KATANA_HW_VULKAN=0 "$T/hwd"); case $out in *"What this means for code:"*) ok "hwdetect runs on this machine" ;; *) fail "hwdetect output" ;; esac
else fail "hwdetect compile: $(head -3 "$T/err")"; fi
if [ -n "$A64RUN" ]; then
  if nice -n 19 aarch64-linux-gnu-gcc -O1 -Wall -Werror -static -I vk/include -DHWD_STANDALONE src/hw/hwdetect.c -o "$T/hwa" 2>/dev/null; then
    out=$(KATANA_HW_VULKAN=0 qemu-aarch64 -cpu max,sve-default-vector-length=32 "$T/hwa")
    case $out in *"asimddp"*"SVE vector length: 256 bits"*"arm_sve_dot"*) ok "hwdetect aarch64 (emulated): hwcaps, SVE length" ;; *) fail "hwdetect aarch64: $(printf %s "$out" | head -5)" ;; esac
  else fail "hwdetect aarch64 compile"; fi
fi

echo "$N checks, $F failures, $S skipped"
exit $F
