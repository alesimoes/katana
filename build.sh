#!/bin/sh
# Compila o katana no Linux com gcc (AVX2). Usa ~/.local/tc se nao houver gcc no sistema.
cd "$(dirname "$0")"
CC=${CC:-gcc}; EXTRA=""
if ! command -v "$CC" >/dev/null 2>&1; then
  R="$HOME/.local/tc/root"; CC="$R/usr/bin/gcc-15"; export PATH="$R/usr/bin:$PATH"
  export LD_LIBRARY_PATH="$R/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
  EXTRA="-isystem $R/usr/include -isystem $R/usr/include/x86_64-linux-gnu -B$R/usr/lib/x86_64-linux-gnu -L$R/usr/lib/x86_64-linux-gnu"
fi
V=$(git log -1 --format=%h 2>/dev/null); [ -n "$(git status --porcelain -uno 2>/dev/null)" ] && V="$V+"
# a pagina do katana web (web/ e os .js do desktop) embutida no binario: src/app/web.inc (docs/web.md)
sh tools/genweb.sh || exit 1
# notas por arquitetura e kernels de exemplo da ferramenta Hardware embutidos no binario: src/hw/hwdata.inc (docs/hardware.md)
sh tools/genhw.sh || exit 1
# o esqueleto de jogo e a skill game-new embutidos no binario: src/app/game_files.inc (docs/games.md)
sh tools/gengame.sh || exit 1
# as regras, o jogador automatico e a pagina do estudio embutidos no binario: src/studio/files.inc (docs/studio/architecture.md)
sh tools/genstudio.sh || exit 1
# a pagina de ver modelos 3D do estudio embutida no binario: src/studio/view/page.inc (docs/studio/view.md)
sh tools/genview.sh || exit 1
# as mecanicas de jogo prontas embutidas no binario: src/studio/game/files.inc (docs/studio/gameplay.md)
sh tools/gengameplay.sh || exit 1
# o projeto de jogo (data/director): jogo em Godot, cliente de FiveM e skill, embutidos no binario
sh tools/gendirector.sh || exit 1
# os movimentos das pessoas, as armas e o combate do jogo (data/motion) embutidos no binario: docs/studio/motion.md
sh tools/genmotion.sh || exit 1
# o guia das ferramentas do estudio (data/guide) embutido no binario: docs/studio/guide.md
sh tools/genguide.sh || exit 1
# a lista dos modulos: src/modules/all.inc (docs/modules.md). KATANA_WITHOUT="render game" sh build.sh deixa modulos de fora
sh tools/genmodules.sh || exit 1
[ -n "$KATANA_WITHOUT" ] && EXTRA="$EXTRA -Wno-unused-function"      # o nucleo guarda funcoes que so os modulos usam
# ultimas mudancas (assuntos dos commits) embutidas no binario: katana version --changes; a tela de abertura do desktop mostra
{ git log -6 --format=%s 2>/dev/null | cut -c1-120 | sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"- /; s/$/\\n"/'; echo '""'; } > src/app/changes.inc
exec "$CC" -DKATANA_BUILD="\"${V:-?} $(date +%Y-%m-%d)\"" -O2 -mavx2 -mfma -mf16c -ffast-math -Wall -Werror=implicit-function-declaration -I . -I src -I vk/include $EXTRA src/katana.c -o katana -lm -lpthread -ldl "$@"
