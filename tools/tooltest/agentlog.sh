#!/bin/sh
# Testa, sem modelo, o registro de acoes limpo (N10): os comandos de teste (katana tool, toolrun, toolparse) nao gravam no registro
# padrao (~/.katana/agente.log) sem KATANA_LOG; com KATANA_LOG gravam com "origin=test"; o katana agentlog conta so o uso real
# (--real, padrao), diz quantas linhas ficaram fora e poe os nomes antigos de ferramenta numa linha so, fora da tabela.
# Uso: sh tools/tooltest/agentlog.sh /caminho/do/katana
K=${1:?usage: agentlog.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
unset KATANA_LOG KATANA_LOG_JSON
export HOME="$T/home"; mkdir -p "$HOME/.katana"
cd "$T" || exit 2
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
no() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
L="$HOME/.katana/agente.log"
sz() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }

# 1. sem KATANA_LOG: nada no registro padrao
"$K" tool Glob '{"pattern":"*","path":"nope"}' >/dev/null 2>&1
has "katana tool sem KATANA_LOG: registro padrao vazio" "size=0" "size=$(sz "$L")"
printf 'Glob {"pattern":"*","path":"nope"}\nToolSearch {"query":"zzzqqq"}\n' | "$K" toolrun >/dev/null 2>&1
has "katana toolrun sem KATANA_LOG: registro padrao vazio" "size=0" "size=$(sz "$L")"
"$K" toolparse xml '<tool_call><function=Glob><parameter=pattern>*</parameter><parameter=path>nope</parameter></function></tool_call>' >/dev/null 2>&1
has "katana toolparse sem KATANA_LOG: registro padrao vazio" "size=0" "size=$(sz "$L")"
KATANA_LOG_JSON=1 "$K" tool Glob '{"pattern":"*","path":"nope"}' >/dev/null 2>&1
has "KATANA_LOG_JSON=1 sem KATANA_LOG: agente.jsonl vazio" "size=0" "size=$(sz "$HOME/.katana/agente.jsonl")"

# 2. com KATANA_LOG: grava, com origin=test
TL="$T/t.log"
KATANA_LOG="$TL" KATANA_LOG_JSON=1 "$K" tool Read '{"file_path":"nope"}' >/dev/null 2>&1
o=$(cat "$TL" 2>/dev/null)
has "com KATANA_LOG: a chamada esta no arquivo" "nope does not exist" "$o"
has "com KATANA_LOG: quinto campo origin=test" "$(printf '\torigin=test')" "$o"
has "jsonl ao lado: origin test" '"origin":"test"' "$(cat "$T/agente.jsonl" 2>/dev/null)"
has "registro padrao continua vazio" "size=0" "size=$(sz "$L")"

# 3. katana agentlog: so uso real por padrao
R="$T/r.log"
{
  printf '2026-12-03 10:00:00\tRead\t{"file_path":"a.txt"}\t     1 a\torigin=console/20261203-100000-000.ksess\n'
  printf '2026-12-03 10:00:01\tRead\t{"file_path":"b.txt"}\terror: no such file\torigin=ui\n'
  printf '2026-12-03 10:00:02\tGrep\t{"pattern":"x"}\tok\torigin=headless\n'
  printf '2026-12-03 10:00:03\t[turn]\tnew=10 reused=90 prefill_s=1.000 gen_s=1.000 gen_tok=5\tok\torigin=console\n'
  printf '2026-12-03 10:00:04\tGlob\t{"pattern":"*","path":"nope"}\terror: path does not exist: nope\torigin=test\n'
  printf '2026-12-03 10:00:05\tToolSearch\t{"query":"zzzqqq"}\tNo matching tools\torigin=test\n'
  printf '2026-12-03 10:00:06\tWrite\t{"file_path":"t"}\tok\torigin=teacher\n'
  printf '2026-11-20 10:00:00\trun_command\t{"command":"ls"}\t[exit code 0]\n'
  printf '2026-11-20 10:00:01\tread_file\t{"path":"x"}\terror: nope\n'
  printf '2026-11-20 10:00:02\tRead\t{"file_path":"old.txt"}\tok\n'
  printf '2026-12-03 10:00:07\tedit_file\t{"path":"x"}\terror: unknown tool edit_file\torigin=console\n'
  printf '2026-12-03 10:00:08\tteste__soma\t{"a":2}\t42\torigin=console\n'
} > "$R"
o=$("$K" agentlog "$R" 2>&1)
has "real: 4 chamadas (Read, Read, Grep, teste__soma)" "4 calls" "$o"
has "real: 1 falha" "1 failed" "$o"
has "real: linha das exclusoes" "excluded 2 test line(s), 3 without origin (written before 2026-12-03), 1 from other origins (teacher)" "$o"
has "real: nome antigo numa linha" "old tool names (before the rename, not in the table): 1 call(s): edit_file 1" "$o"
has "real: turno do modelo contado" "model turns: 1" "$o"
no "real: Glob de teste fora da tabela" "Glob" "$o"
no "real: erro de teste fora" "nope" "$o"
no "real: o resultado nao leva o campo origin" "origin=" "$o"
has "MCP continua na tabela" "teste__soma" "$o"
o2=$("$K" agentlog "$R" --real 2>&1)
has "--real e o padrao" "4 calls" "$o2"
o=$("$K" agentlog "$R" --all 2>&1)
has "--all: todas menos os nomes antigos (8)" "8 calls" "$o"
has "--all: nomes antigos numa linha" "3 call(s): run_command 1, read_file 1, edit_file 1" "$o"
no "--all: sem a linha das exclusoes" "excluded" "$o"
has "--all: erro de teste aparece" "path does not exist: nope" "$o"
no "--all: run_command fora da tabela" "$(printf '\nrun_command ')" "$o"

echo "$N testes, $F falhas"
exit $F
