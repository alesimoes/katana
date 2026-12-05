#!/bin/sh
# katana flow classify: o fluxo que o pedido escolhe, sem modelo (src/agent/flow.c, fl_classify; docs/flows.md).
# uso: sh tools/tooltest/flow.sh [caminho do katana]
K=${1:-./katana}
HERE=$(dirname "$0")
fail=0
is() { o=$("$K" flow classify "$2"); if [ "$o" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: esperado $3, veio $o"; fail=1; fi; }
# programa novo: "mensagem de erro" e "codigo de saida" descrevem o pedido, nao uma falha (write-todo-cli escolhia debug)
is "programa novo com 'erro' no pedido -> code" "faz pra mim um programa de tarefas pra usar no terminal, em python. numero que nao existe da mensagem de erro no stderr e sai com codigo 1" code
is "servidor novo com 'json quebrado' -> code" "faz um servidorzinho http em python pra guardar notas; json quebrado da 400 com {\"error\": \"...\"}" code
is "write a script, 'no tracebacks' -> code" "Write a Python script that uploads a file. A network failure exits 1. No tracebacks in any of these cases." code
is "stubs com ValueError -> code" "todo.py has stubs. Implement: add(path, text); empty text raises ValueError." code
is "modulo novo 'sem quebrar' -> code" "quero multa por atraso, sem quebrar os testes. modulo novo lending/fines.py com due_date" code
is "frequencia dentro de um pedido de construir -> code" "preciso de um script python que gera pdf a cada .md da pasta; crie o script" code
# falha a remover continua debug
is "falha com conserto pedido -> debug" "flatten(x) in flatten.py crashes with RecursionError. Fix it." debug
is "erro sem pedido de construir -> debug" "o programa da erro quando roda" debug
is "script com pedido de conserto -> debug" "o script falha com traceback, conserte" debug
# agendamento continua
is "agende -> schedule" "agende um backup todo dia" schedule
is "me lembre a cada -> schedule" "me lembre a cada hora de beber agua" schedule
# pedidos do codebench: os que pedem conserto sao debug, os que pedem construir sao code
T="$HERE/../codebench/tasks"
for t in write-todo-cli write-http-notes prereq-datavault prereq-pingd prereq-quillpress todo calc extend-library extend-agenda conv-brief-done conv-brief-layout; do
    [ -f "$T/$t/instruction.md" ] && is "codebench $t -> code" "$(cat "$T/$t/instruction.md")" code
done
for t in bank duration flatten roman sh-backup term-fixbuild; do
    [ -f "$T/$t/instruction.md" ] && is "codebench $t -> debug" "$(cat "$T/$t/instruction.md")" debug
done
exit $fail
