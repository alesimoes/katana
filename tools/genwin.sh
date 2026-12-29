#!/bin/sh
# Os arquivos gerados antes de compilar no Windows, os mesmos passos do build.sh. Chamado por build.bat pelo sh do Git, que no PATH de uma
# instalacao comum nao traz as ferramentas (sed, awk, base64): a pasta usr/bin entra aqui.
PATH="/usr/bin:/bin:/mingw64/bin:$PATH"; export PATH
cd "$(dirname "$0")/.." || exit 1
for g in genweb genhw gengame genstudio genview gengameplay gendirector genmotion genguide genmodules; do sh tools/$g.sh || { echo "genwin: falhou tools/$g.sh" >&2; exit 1; }; done
{ git log -6 --format=%s 2>/dev/null | cut -c1-120 | sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"- /; s/$/\\n"/'; echo '""'; } > src/app/changes.inc
V=$(git log -1 --format=%h 2>/dev/null); [ -n "$(git status --porcelain -uno 2>/dev/null)" ] && V="$V+"
printf '"-DKATANA_BUILD=\\"%s %s\\""\n' "${V:-?}" "$(date +%Y-%m-%d)" > src/app/build_win.rsp
