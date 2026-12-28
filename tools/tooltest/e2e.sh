#!/bin/sh
# De ponta a ponta no laco do agente, sem modelo de verdade: modelo minusculo (tools/tinymodel) + professor roteirizado
# (e2e_mock.py). Prompts agendados e correio de sessao entregues pelo laco, SubagentHandback num subagente, LSP com
# servidor falso e EndConversation. Leva uns 2 minutos (o agendamento minimo e de 60 s).
# Uso: tools/heavy.sh sh tools/tooltest/e2e.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "usage: $0 <katana binary>"; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_LOG="$T/agente.log" KATANA_CACHE_DIR="$T/cache" MOCK_LOG="$T/mock.jsonl"
export KATANA_CPU=1 KATANA_MAXTOK=24 KATANA_WEB=0 KATANA_AUTOINDEX=0 KATANA_NO_REGROW=1 KATANA_UI=1
export KATANA_TEACHER=1 KATANA_TEACHER_CMD="python3 $HERE/e2e_mock.py"
export KATANA_LSP_PY="python3 $HERE/fake_lsp.py" KATANA_AGENT_NAME=alvo
# o que o "modelo" do subagente escreve (um modelo aleatorio nao chama ferramenta)
KATANA_TEST_SUB_OUTPUT=$(printf '<tool_call>\n<function=SubagentHandback>\n<parameter=message>\nREPORT-XYZ\n</parameter>\n</function>\n</tool_call>')
export KATANA_TEST_SUB_OUTPUT
unset KATANA_CONFIRM KATANA_AGENT_FAKE
mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 2
printf 'x = BAD_TOKEN\n' > a.py
G="$T/agent.gguf"; python3 "$HERE/../tinymodel/make_tiny_gguf.py" "$G" --template chatml-xml >/dev/null || exit 2
N=0; F=0
ok()  { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; printf '%s\n' "$2" | tail -25 | cut -c1-200 | sed 's/^/     | /'; }
has() { if printf '%s' "$2" | grep -qF -- "$3"; then ok "$1"; else bad "$1 (expected: $3)" "$2"; fi; }
hasnt() { if printf '%s' "$2" | grep -qF -- "$3"; then bad "$1 (unexpected: $3)" "$2"; else ok "$1"; fi; }
# espera ate $2 s o texto $1 aparecer no log do professor
waitlog() { _i=0; while ! grep -qF -- "$1" "$MOCK_LOG" 2>/dev/null; do _i=$((_i+1)); [ $_i -gt $(($2 * 2)) ] && return 1; sleep 0.5; done; }

mkfifo "$T/in"
"$K" agent "$G" < "$T/in" > "$T/out" 2> "$T/err" &
AG=$!
exec 8> "$T/in"

echo "CENARIO subagente" >&8
waitlog '"step": 2' 60
R=$(cat "$MOCK_LOG")
has "Agent: o subagente entregou pelo SubagentHandback" "$R" "[sub-agent answer; 0 tool calls]\nREPORT-XYZ"
has "SendMessage continua o subagente real" "$R" "[agent-1 continued from its previous report"
hasnt "SendMessage: sem erro de tarefa faltando" "$R" "missing task"

echo "CENARIO lsp" >&8
waitlog 'CENARIO lsp", "step": 1' 40
has "LSP no laco: diagnostico do servidor falso" "$(cat "$MOCK_LOG")" "undefined name BAD_TOKEN"

# mensagem de outra sessao, com o agente parado
i=0; while [ -z "$(ls "$HOME/.katana/mail/agents" 2>/dev/null)" ] && [ $i -lt 40 ]; do i=$((i+1)); sleep 0.5; done
R=$("$K" tool SendMessage '{"to":"alvo","message":"MAIL-1 da outra sessao","summary":"teste"}' 2>&1)
has "SendMessage para a sessao pelo nome" "$R" "Message sent to session"
waitlog "MAIL-1" 30 && ok "correio entregue pelo laco com o agente parado" || bad "correio nao entregue" "$(cat "$T/err")"

# assistente pessoal: um lembrete vencido vira notificacao e uma rotina vencida vira um pedido, com o agente parado
mkdir -p "$HOME/.katana/organizer"
printf 'r\tr1\tstart=2026-01-01T09:00\ttitle=AVISO-1\tfired=0\nu\tu2\tcron=* * * * *\ttitle=Manha\ttext=ROTINA-1\tfired=0\n' > "$HOME/.katana/organizer/organizer.txt"
waitlog "ROTINA-1" 30 && ok "rotina entregue pelo laco" || bad "rotina nao entregue" "$(cat "$T/err")"
has "lembrete vencido: marcador NOTIFY para a interface" "$(cat "$T/out")" "NOTIFY katana: Reminder (late)	Thu 2026-01-01 09:00: AVISO-1"
has "lembrete avisado fica como feito" "$(cat "$HOME/.katana/organizer/organizer.txt")" "done="
rm -rf "$HOME/.katana/organizer"

echo "CENARIO agenda" >&8
waitlog "WAKE-PROMPT-1" 100 && ok "ScheduleWakeup entregue pelo laco" || bad "ScheduleWakeup nao entregue" "$(cat "$T/err")"
waitlog "CRON-PROMPT-1" 30 && ok "CronCreate entregue pelo laco" || bad "tarefa do cron nao entregue" "$(cat "$T/err")"
U=$(cat "$T/out")
has "marcador WAKE do correio para a interface" "$U" "WAKE "
has "marcador WAKE do wakeup" "$U" "WAKE wakeup	WAKE-PROMPT-1"

sleep 1
echo "CENARIO encerrar" >&8
i=0; while kill -0 $AG 2>/dev/null && [ $i -lt 60 ]; do i=$((i+1)); sleep 0.5; done
if kill -0 $AG 2>/dev/null; then bad "EndConversation: o agente nao saiu" "$(cat "$T/err")"; echo /exit >&8; else ok "EndConversation: o agente saiu sozinho"; fi
exec 8>&-
wait $AG; RC=$?
[ $RC -eq 0 ] && ok "codigo de saida 0" || bad "codigo de saida $RC" "$(cat "$T/err")"
has "motivo no terminal" "$(cat "$T/err")" "conversa encerrada pelo agente: pedido do usuario"
has "marcador END para a interface" "$(cat "$T/out")" "END pedido do usuario"
hasnt "nao gera mais nada depois do EndConversation" "$(cat "$MOCK_LOG")" 'CENARIO encerrar", "step": 1'
[ -e nao-deve.txt ] && bad "a chamada seguinte do mesmo turno rodou" "" || ok "a chamada depois do EndConversation nao rodou"

[ $F -eq 0 ] && { echo "OK $N checks"; exit 0; }
echo "FAILED $F of $N"; exit 1
