#!/bin/sh
# Testa as ferramentas Bash, TaskStop e Monitor sem modelo: sh tools/tooltest/bash.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}     # o log das chamadas destes testes nao vai para o ~/.katana/agente.log do dono
[ -x "$K" ] || { echo "uso: $0 <katana>"; exit 2; }
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
export HOME="$T/home"; mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
W=$(pwd -W 2>/dev/null || pwd -P); WP=$(pwd -P)      # como o katana escreve a pasta, e como o pwd do comando a escreve (no Windows, D:/x e /d/x)
WIN=; case "$(uname -s)" in MINGW*|MSYS*) WIN=1;; esac
unset KATANA_CONFIRM KATANA_CMD_TIMEOUT KATANA_UI
N=0; F=0
ok() { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; printf '%s\n' "$OUT" | head -20 | sed 's/^/     | /'; }
has() { case "$OUT" in *"$2"*) ok "$1";; *) bad "$1 (esperava: $2)";; esac; }
hasnt() { case "$OUT" in *"$2"*) bad "$1 (nao esperava: $2)";; *) ok "$1";; esac; }
run() { OUT=$("$K" tool "$@" 2>/dev/null); }
J="$HOME/.katana/jobs"

run Bash '{"command":"echo hello"}'; [ "$OUT" = "hello" ] && ok "saida simples" || bad "saida simples"
run Bash '{"command":"echo out; echo err >&2"}'; has "stderr junto" "err"
run Bash '{"command":"exit 3"}'; has "codigo de saida" "Exit code 3"
run Bash '{"command":"true"}'; [ "$OUT" = "(no output)" ] && ok "sem saida" || bad "sem saida"
run Bash '{"command":"cat; echo done"}'; has "stdin e o terminal: cat espera entrada" "[waiting for input"
run Bash '{}'; has "sem command" "error: missing command"
run Bash '{"command":"   "}'; has "command vazio" "error: missing command"
run Bash '{"command":"echo x","description":"prints x"}'; [ "$OUT" = "x" ] && ok "description aceita" || bad "description aceita"
run Bash '{"command":"[[ 1 == 1 ]] && echo bashsyntax"}'; has "shell e bash" "bashsyntax"
# codigo 1 que nao e falha
run Bash '{"command":"grep nada /dev/null"}'; has "grep 1: codigo informado" "Exit code 1"; hasnt "grep 1: sem dica" "hint"
run Bash '{"command":"cd . && git diff --no-index /dev/null /dev/null; exit 1"}'; has "exit 1 comum" "Exit code 1"
run Bash '{"command":"python3 -c \"import nao_existe_mod\""}'; has "falha com dica (diagnose)" "[hint: the Python module nao_existe_mod is missing"
# pasta persiste, ambiente nao
run Bash '{"command":"mkdir -p a/b; cd a/b"}' Bash '{"command":"pwd"}'; has "cd persiste" "$WP/a/b"
run Bash '{"command":"cd a"}' Bash '{"command":"cd /"}' Bash '{"command":"pwd"}'
has "cd fora volta" "Shell cwd was reset to $W"
case "$OUT" in *"=== Bash
$WP")  ok "pasta depois do reset";; *) bad "pasta depois do reset";; esac
run Bash '{"command":"export ZZ=1"}' Bash '{"command":"echo \"[${ZZ:-vazio}]\""}'; has "ambiente nao persiste" "[vazio]"
run Bash '{"command":"cd a; exit 0"}' Bash '{"command":"pwd"}'; has "cd com exit persiste" "$WP/a"
# saida grande
run Bash '{"command":"seq 1 20000"}'; has "grande: arquivo" "Full output saved to: $J/"; has "grande: previa" "Preview (first"
P=$(printf '%s\n' "$OUT" | sed -n 's/.*saved to: \(.*\)$/\1/p' | head -1)
[ -f "$P" ] && [ "$(wc -l < "$P")" -eq 20000 ] && ok "grande: arquivo completo" || bad "grande: arquivo completo"
[ ${#OUT} -le 2400 ] && ok "grande: previa curta" || bad "grande: previa curta (${#OUT})"
run Bash '{"command":"seq 1 20000; exit 2"}'; has "falha grande: inicio" "1
2
3
"; has "falha grande: fim" "20000"; has "falha grande: omitido" "bytes omitted"; has "falha grande: codigo" "Exit code 2"
[ ${#OUT} -le 11500 ] && ok "falha grande: limite" || bad "falha grande: limite (${#OUT})"
run Bash '{"command":"seq 1 1200"}'; has "media inline" "1200"; hasnt "media sem arquivo" "saved to"
# timeout
run Bash '{"command":"echo start; sleep 4; echo fim","timeout":800}' TaskStop '{"task_id":"1"}' TaskStop '{"task_id":"1"}'
has "timeout: segundo plano" "Command did not complete within its 0.8s timeout and was moved to the background with ID: 1"
has "timeout: saida ate agora" "start"; has "TaskStop" "Successfully stopped task: 1"; has "TaskStop de novo" "error: task 1 is not running"
rm -rf "$J"; run Bash '{"command":"echo a; sleep 2; echo fim","timeout":500}' Bash '{"command":"sleep 2.5; cat '"$J"'/*-1.log"}'
has "segundo plano continua" "fim"
run Bash '{"command":"sleep 5","timeout":300}'; has "sleep morre" "timed out after 0.3s and was killed"; has "sleep codigo" "Exit code 124"
# run_in_background
rm -rf "$J"; run Bash '{"command":"echo bg; sleep 1; echo bgfim","run_in_background":true}' Bash '{"command":"sleep 2; cat '"$J"'/*-1.log"}'
has "fundo: id" "Command running in background with ID: 1"; has "fundo: saida no arquivo" "bgfim"
[ -n "$WIN" ] || run Bash '{"command":"sudo ls","run_in_background":true}'; [ -n "$WIN" ] || has "fundo sem sudo" "error: a background command cannot use sudo"
run Bash '{"command":"sleep 30","run_in_background":"true"}' TaskStop '{"task_id":1}'; has "TaskStop numero" "Successfully stopped task: 1"
run TaskStop '{"task_id":"9"}'; has "TaskStop inexistente" "error: there is no task 9"
run TaskStop '{}'; has "TaskStop sem id" "error: missing task_id"
run Bash '{"command":"cd a"}' Bash '{"command":"pwd > where.txt","run_in_background":true}' Bash '{"command":"sleep 0.5; cat where.txt"}'; has "fundo usa a pasta do shell" "$WP/a"
# Monitor
rm -rf "$J"; run Monitor '{"command":"echo m1; sleep 10; echo m2","description":"watch","timeout_ms":1000}' Bash '{"command":"sleep 2.5; cat '"$J"'/*-1.log"}' TaskStop '{"task_id":"1"}'
has "Monitor: id" "Monitor started with ID: 1 (stops after 1 s)"; has "Monitor: linha" "m1"; hasnt "Monitor: prazo" "m2"; has "Monitor: parou no prazo" "is not running"
run Monitor '{"description":"x"}'; has "Monitor sem command" "error: missing command"
if [ -z "$WIN" ]; then      # os programas falsos sao roteiros sem extensao: a procura do Windows so ve .exe, .cmd e .bat
# N9: o Bash conhece a maquina. PATH falso (so os programas abaixo); python3 falso responde a sonda com KT_FAKE_PY
# ("managed venv pipmod") e imprime o que rodou; pip falso imprime a recusa do PEP 668
FB="$T/fakebin"; mkdir -p "$FB" "$T/w/n9"
cat > "$FB/python3" <<'EOF'
#!/bin/sh
case "$1" in
  -I) echo "kt-py ${KT_FAKE_PY:-1 1 1}";;
  needyaml) echo "ModuleNotFoundError: No module named 'yaml'"; exit 1;;
  *) echo "py3 ran: $*";;
esac
EOF
cat > "$FB/pip" <<'EOF'
#!/bin/sh
echo "error: externally-managed-environment"; echo "x This environment is externally managed"; exit 1
EOF
printf '#!/bin/sh\necho "pip3 ran: $*"\n' > "$FB/pip3"
printf '#!/bin/sh\necho "node:internal/modules/cjs/loader:1210"; echo "Error: Cannot find module '"'"'$1'"'"'"; exit 1\n' > "$FB/node"
printf '#!/bin/sh\n[ "$1" = devices ] && { echo "error: no devices/emulators found"; echo "List of devices attached"; exit 0; }\necho "adb: no devices/emulators found"; exit 1\n' > "$FB/adb"
chmod +x "$FB"/*
runp() { OUT=$(cd "$T/w/n9" && PATH="$FB" KT_FAKE_PY="${KP:-1 1 1}" "$K" tool "$@" 2>/dev/null); }
runp Bash '{"command":"python hello.py"}'; has "python vira python3" "py3 ran: hello.py"
case "$OUT" in "[rewritten: \`python\` is not installed here, so it ran as python3]"*) ok "troca na primeira linha";; *) bad "troca na primeira linha";; esac
runp Bash '{"command":"command -v python || echo nopython"}'; has "command -v sem troca" "nopython"; hasnt "command -v sem aviso" "[rewritten:"
runp Bash '{"command":"echo python; python x.py"}'; has "uso misto: sem troca" "python: command not found"; has "uso misto: dica python3" "only python3: run the same command with python3"
runp Bash '{"command":"echo \"use python\" && python x.py"}'; has "aspas nao contam" "py3 ran: x.py"
runp Bash '{"command":"pip install pandas requests"}'; has "pep668: venv" "python3 -m venv .venv && .venv/bin/pip install pandas requests"; has "pep668: sem break" "Do not add --break-system-packages"
KP="1 0 1"; runp Bash '{"command":"pip install pandas"}'; has "pep668 sem venv" "python3 -m venv does not work here"; KP=
mkdir -p "$T/w/n9/.venv/bin"; : > "$T/w/n9/.venv/bin/pip"; : > "$T/w/n9/.venv/bin/python"
runp Bash '{"command":"pip install -q pandas"}'; has "pep668 com .venv" "This folder already has .venv: .venv/bin/pip install pandas"
runp Bash '{"command":"python3 needyaml"}'; has "modulo: .venv existente" "this folder has .venv: run with .venv/bin/python"
rm -rf "$T/w/n9/.venv"
runp Bash '{"command":"python3 needyaml"}'; has "modulo: nome do pacote e venv" ".venv/bin/pip install pyyaml"
runp Bash '{"command":"source .venv/bin/activate"}'; has "activate sem venv" "activate does not carry over"
rm "$FB/pip"
runp Bash '{"command":"pip install x"}'; has "pip vira pip3" "pip3 ran: install x"; has "pip: aviso" "[rewritten: \`pip\` is not installed here, so it ran as pip3]"
runp Bash '{"command":"node /tmp/nao/adb.sh --help"}'; has "node: caminho de script" "It is a shell script: run it with bash"
printf '#!/bin/sh\necho "Error: Cannot find module '"'"'leftpad'"'"'"; exit 1\n' > "$FB/node"
runp Bash '{"command":"node x.js"}'; has "node: pacote sem package.json" "npm init -y && npm install leftpad"
runp Bash '{"command":"adb shell getprop"}'; has "adb sem aparelho" "no Android device is usable"
runp Bash '{"command":"adb devices"}'; has "adb devices codigo 0" "no Android device is usable"
fi
# o padrao inteiro (KT + A + SELFN9) so aparece no roteiro: no argv deste katana de teste o A vem escrito como escape do JSON
BS=$(printf '\134'); run Bash '{"command":"pkill -f KT'"$BS"'u0041SELFN9; echo alive"}'; has "pkill -f nao mata o shell" "alive"; hasnt "pkill -f sem 143" "Exit code 143"
run Bash '{"command":"kill -TERM $$"}'; has "143 com kill" "matched the process that ran it"
run Bash '{"command":"exit 143"}'; has "143 de fora" "stopped by SIGTERM from outside"
run Bash '{"command":"exit 124"}'; has "124 do timeout" "the \`timeout\` inside this command"
echo
if [ $F -gt 0 ]; then echo "FAILED $F"; exit 1; fi
echo "OK $N checks"
