#!/bin/sh
# decodificadores do TRELLIS (src/trellis/tlshape_vk.c): regenera os cabecalhos SPIR-V de tlsv_*.comp
cd "$(dirname "$0")"
G=$(command -v glslang || command -v glslangValidator || echo ../../ref/vk/glslang/bin/glslang.exe)
$G -V --target-env vulkan1.2 -DCOOP=0 --vn tlsv_mm_spv -o tlsv_mm.h tlsv_mm.comp || exit 1
$G -V --target-env vulkan1.3 -DCOOP=1 --vn tlsv_mmc_spv -o tlsv_mmc.h tlsv_mm.comp || exit 1
$G -V --target-env vulkan1.2 --vn tlsv_ln_spv -o tlsv_ln.h tlsv_ln.comp || exit 1
echo gen ok
