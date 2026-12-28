#!/bin/sh
# Compila src/studio/gpu/shaders/*.{comp,vert,frag} para src/studio/gpu/spv.inc (SPIR-V dentro do binario). O spv.inc fica no git: quem so
# compila o katana nao precisa do glslang. Rode depois de mexer num shader: sh tools/genshaders.sh
cd "$(dirname "$0")/../src/studio/gpu/shaders" || exit 1
G=${GLSLANG:-$(command -v glslang || command -v glslangValidator || echo ../../../../ref/vk/glslang/bin/glslang)}
P="-P#extension GL_GOOGLE_include_directive : require"
T=../spv.inc.$$; trap 'rm -f "$T" "$T.spv"' EXIT
echo "/* gerado por tools/genshaders.sh (nao editar): os shaders do renderizador */" > "$T"
for f in *.comp *.vert *.frag; do
  [ -f "$f" ] || continue
  n=$(echo "$f" | sed 's/\.comp$//; s/\./_/')
  "$G" -V --target-env vulkan1.3 "$P" -Os -g0 -o "$T.spv" "$f" > "$T.log" 2>&1 || "$G" -V --target-env vulkan1.3 "$P" -o "$T.spv" "$f" > "$T.log" 2>&1 || { cat "$T.log"; rm -f "$T.log"; exit 1; }
  rm -f "$T.log"
  { echo "static const uint32_t sgs_$n[] = {"; od -An -v -tx4 "$T.spv" | sed 's/  */,0x/g; s/^,//; s/$/,/'; echo "};"; } >> "$T"
done
cmp -s "$T" ../spv.inc || cp "$T" ../spv.inc
