#!/bin/sh
# Testes do katana que nao precisam de modelo, feitos para o Windows (workflow windows.yml); rodam tambem no Linux.
# Uso: tools/wintest/run.sh ./katana.exe
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); bad=0; n=0
R=$(cd "$(dirname "$0")/../.." && pwd); cd "$R" || exit 2
# no Git Bash: pastas temporarias com o nome que o katana entende (C:/...), nao /tmp
command -v cygpath > /dev/null && { TMPDIR=$(cygpath -m "${RUNNER_TEMP:-$TEMP}"); export TMPDIR; }
SUITES=${SUITES-"files sendinput lsp bash trash find crypto studio studio_tools studio_join game malware poker"}
O=$(mktemp -d) || exit 2
trap 'rm -rf "$O"' EXIT
LIM=300
# t <nome> <comando...>: tem de sair com 0
t() { nm=$1; shift; n=$((n+1)); if timeout $LIM "$@" > "$O/out" 2>&1 < /dev/null; then echo "ok      $nm"; else rc=$?; bad=$((bad+1)); echo "FALHOU  $nm (saiu com $rc)"; grep -A14 '^FAIL\|FALHOU' "$O/out" | head -${LINES_MAX:-120} | sed 's/^/        /'; tail -8 "$O/out" | sed 's/^/        /'; fi; }
t help "$K" --help
t version "$K" version
t hw "$K" hw
t catalog "$K" catalog
t module-list "$K" module list
t lbtest "$K" lbtest
t qtest "$K" qtest
t jsontest "$K" jsontest
t calltest "$K" calltest
t compacttest "$K" compacttest
t samplertest "$K" samplertest
t catalogtest "$K" catalogtest
t setup-selftest "$K" setup-selftest
t tokenizador-sintetico "$K" toktest --spm-synth
# o estudio de jogos, sem modelo: provas de dentro do programa, o que cada parte oferece, uma peca pequena de cada tipo
t studio-import-selftest "$K" studio import selftest
t body-check-selftest "$K" body check --selftest
t studio-catalogo "$K" studio catalog
t studio-motor sh tools/studiotest/run.sh "$K"
t game-engines "$K" game engines
# ferramentas do agente que rodam comandos, e o que o Windows muda nelas. has <nome> <texto esperado> <ferramenta json...>
export KATANA_LOG="$O/agente.log"
has() { nm=$1; want=$2; shift 2; n=$((n+1)); timeout 120 "$K" tool "$@" > "$O/out" 2>&1 < /dev/null; if grep -qF -- "$want" "$O/out"; then echo "ok      $nm"; else bad=$((bad+1)); echo "FALHOU  $nm (esperava: $want)"; tail -15 "$O/out" | sed 's/^/        /'; fi; }
mkdir -p "$O/w/pasta ção"; cd "$O/w" || exit 2
has bash 'ola 3' Bash '{"command":"echo ola $((1+2))"}'
has bash-codigo 'Exit code 7' Bash '{"command":"exit 7"}'
has bash-aspas "a \"b\" 'c' \\d" Bash '{"command":"printf \"%s\\n\" \"a \\\"b\\\" '"'c'"' \\\\d\""}'
has bash-pasta-persiste 'pasta ção' Bash '{"command":"cd \"pasta ção\""}' Bash '{"command":"pwd"}'
has bash-prazo 'moved to the background with ID: 1' Bash '{"command":"echo x; read -t 20 a < <(sleep 20); echo fim","timeout":3000}'
has bash-pergunta 'waiting for input: "Name:", task 1' Bash '{"command":"printf \"Name: \"; read -r n; echo hi:$n","timeout":60000}'
has bash-pergunta-calada 'background task 1' Bash '{"command":"cat","timeout":60000}'
has sendinput 'hi:ana' Bash '{"command":"printf \"Name: \"; read -r n; echo hi:$n","timeout":60000}' SendInput '{"task_id":"1","text":"ana"}'
has sendinput-eof 'got:abc' Bash '{"command":"x=$(cat); echo got:$x","run_in_background":true}' SendInput '{"task_id":"1","text":"abc","eof":true}'
has taskstop 'Successfully stopped task: 1' Bash '{"command":"sleep 100","run_in_background":true}' TaskStop '{"task_id":"1"}'
has monitor 'exited with code' Monitor '{"command":"while true; do echo y; sleep 1; done","description":"y","timeout_ms":2000}' Bash '{"command":"sleep 5"}' TaskStop '{"task_id":"1"}'
has write-read 'ação' Write '{"file_path":"é.txt","content":"ação\n"}' Read '{"file_path":"é.txt"}'
# seguranca, alvos e o servidor MCP: so o que nao pede compilador nem rede
printf 'const q = "SELECT * FROM t WHERE id=" + req.query.id; db.query(q);\napi_key = "AKIAABCDEFGHIJKLMNOP"\n' > app.js
has netdefense-codigo 'app.js:' NetDefense '{"op":"code","path":"app.js"}'
has netdefense-ataque '# SYN flood' NetDefense '{"op":"attack","query":"syn-flood"}'
has netdefense-host 'cannot audit a running Windows' NetDefense '{"op":"host"}'
has authref 'jwt' AuthRef '{}'
has targets 'windows-x86_64' Targets '{}'
n=$((n+1)); if printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{}}}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | timeout 60 "$K" mcp serve 2>/dev/null | grep -q '"id":2,.*"tools"'; then echo "ok      mcp-serve"; else bad=$((bad+1)); echo "FALHOU  mcp-serve"; fi
if command -v powershell > /dev/null; then
  has malware-inicio 'startup items read' MalwareDefense '{"op":"persistence"}'
  has powershell 'total 42' PowerShell '{"command":"$x = 40 + 2; \"total $x\""}'
  has powershell-codigo '[exit code 5]' PowerShell '{"command":"exit 5"}'
  has powershell-acento 'ação' PowerShell '{"command":"Write-Output \"ação\""}'
fi
cd "$O" && cd "$R" || exit 2
# as provas de tools/tooltest que ja passam no Windows
LIM=600
date +%T
for s in $SUITES; do t "tooltest/$s" sh "tools/tooltest/$s.sh" "$K"; date +%T; done
echo "$((n-bad)) de $n passaram"
[ $bad = 0 ]
