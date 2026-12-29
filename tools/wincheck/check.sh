#!/bin/sh
# Confere o ramo _WIN32 sem Windows: o clang gera codigo para x86_64-pc-windows-msvc (long de 32 bits, como la) contra os
# cabecalhos proprios de tools/wincheck/include. Nao liga nem roda nada: a prova de verdade e o workflow windows.yml.
#   sh tools/wincheck/check.sh            tipos e nomes do binario inteiro
#   sh tools/wincheck/check.sh -Wshorten-64-to-32 ...   avisos a mais
cd "$(dirname "$0")/../.." || exit 1
CLANG=${CLANG:-clang}
command -v "$CLANG" >/dev/null 2>&1 || { echo "wincheck: clang nao encontrado (CLANG=caminho)" >&2; exit 2; }
for g in genweb genhw gengame genstudio genview gengameplay gendirector genmodules; do sh tools/$g.sh || exit 1; done
# mesmas opcoes do build.bat que mudam a analise
exec "$CLANG" --target=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -nostdlibinc \
  -isystem tools/wincheck/include -mavx2 -mfma -mf16c -ffast-math -D_CRT_NONSTDC_NO_WARNINGS \
  -Wall -ferror-limit=0 -I . -I src -I vk/include -I src/engine/win "$@" -fsyntax-only src/katana.c
