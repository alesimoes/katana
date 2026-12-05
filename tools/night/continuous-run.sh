#!/bin/bash
# Treino continuo da noite do katana (versao canonica; a copia de ~/.katana/training/continuous-run.sh vem daqui).
# Confere o curriculo e treina em rodadas seguidas ate existir o arquivo STOP na pasta de treino (touch
# ~/.katana/training/STOP para parar entre rodadas). A primeira rodada comeca do modelo base (--fresh); as seguintes
# continuam da ultima rodada APROVADA pelo portao (um .kspec reprovado ganha o arquivo <spec>.rejected e o katana specialize
# nunca retoma dele; sem nenhuma aprovada, a rodada seguinte volta ao modelo base). Uma rodada que grava .kspec (so grava quando a validacao fica abaixo da base) passa pelo
# portao de tarefas (katana codebench gate): o .kspec novo e o ativo (ou o modelo sem spec, se nao ha ativo) rodam o
# mesmo conjunto de tarefas reais, intercalados; o .kspec so vira o spec do desktop quando o portao da PASS (codigo 0).
# O veredito vai para o registro da noite; o JSON e a saida do portao ficam em gate-<data>-r<rodada>.json/.log.
# Ambiente (todos opcionais):
#   CUR        pasta do curriculo, com train.jsonl ou train.jsonl.gz e validation.jsonl(.gz), o holdout da validacao
#              (padrao: <treino>/cur-<data>-final)
#   STEPS      passos por rodada (300; cada passo sao 4 janelas de ate 2048 tokens)
#   ROUNDS     numero maximo de rodadas (0 = ate o STOP)
#   APPROVED   resultados de `katana codebench run --sessions` (RUNS.jsonl): as sessoes aprovadas entram na fonte code
#   WAIT_IDLE=1  espera a maquina ficar livre antes de cada rodada (katana specialize --wait-idle)
#   MODEL      modelo (models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf, relativo ao repositorio)
#   KATANA     binario (./katana do repositorio)
#   KATANA_REPO  repositorio (padrao: dois niveis acima deste script)
#   KATANA_TRAINING  pasta de treino (~/.katana/training); KATANA_SPECS  pasta dos specs ativos (~/.katana/specs)
#   GATE_BASE  active (padrao: compara com o spec ativo) ou none (compara com o modelo sem spec)
#   GATE_TASKS lista de tarefas do portao (padrao: tools/codebench/gate.txt); GATE_REPEAT rodadas no maximo (2; o portao para antes quando o veredito fica claro);
#   GATE_BUDGET minutos do portao (180)
#   GATE_TIMEOUT segundos por execucao (600); GATE_EXTRA pasta com tasks/ de replays (padrao ~/.katana/gate, se existir)
#   GATE=0     sem portao (ativa como antes, pela validacao); so para diagnostico
#   SMOKE=1    teste: uma rodada, pasta de treino separada em SMOKE_DIR, nao ativa o spec nem para o treino de verdade;
#              SMOKE_GATE=1 roda o portao tambem (sem ativar)
set -u
# sem dormir durante o treino (tampa fechada ou inatividade suspendiam o notebook e paravam a rodada)
if [ -z "${KATANA_INHIBITED:-}" ] && command -v systemd-inhibit >/dev/null; then
  if systemd-inhibit --what=sleep:idle:handle-lid-switch --who=katana-treino --why=teste --mode=block true 2>/dev/null; then
    KATANA_INHIBITED=1 exec systemd-inhibit --what=sleep:idle:handle-lid-switch --who=katana-treino --why="treino continuo do katana" --mode=block bash "$0" "$@"
  fi
  INHIB_FAIL=1
fi
REPO=${KATANA_REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
cd "$REPO" || exit 1
T=${KATANA_TRAINING:-$HOME/.katana/training}
SPECS=${KATANA_SPECS:-$HOME/.katana/specs}
D=$(date +%Y-%m-%d)
CUR=${CUR:-$T/cur-$D-final}
STEPS=${STEPS:-300}
ROUNDS=${ROUNDS:-0}
SMOKE=${SMOKE:-0}
KATANA=${KATANA:-./katana}
GATE=${GATE:-1}
GATE_BASE=${GATE_BASE:-active}
GATE_REPEAT=${GATE_REPEAT:-2}
GATE_BUDGET=${GATE_BUDGET:-180}
GATE_TIMEOUT=${GATE_TIMEOUT:-600}
GATE_EXTRA=${GATE_EXTRA:-$HOME/.katana/gate}
LOG=$T/continuous-$D.log; [ "$SMOKE" = 1 ] && LOG=${SMOKE_DIR:?}/smoke.log
M=${MODEL:-models/Qwen3.6-35B-A3B-UD-Q4_K_M.gguf}
export KATANA_VOCAB_MODEL=$PWD/$M
say() { echo "$(date '+%F %T') $*" >> "$LOG"; }
[ "$SMOKE" = 1 ] || rm -f "$T/STOP"
say "inicio: binario $($KATANA version 2>&1 | head -1); curriculo $CUR; $STEPS passos por rodada; portao $([ "$GATE" = 1 ] && echo "ligado (base: $GATE_BASE)" || echo desligado)"
[ "${INHIB_FAIL:-0}" = 1 ] && say "AVISO: sem bloqueio de suspensao (systemd-inhibit recusou); se o notebook dormir a rodada congela"
[ "${KATANA_INHIBITED:-}" = 1 ] && say "bloqueio de suspensao ativo"

# 1. curriculo pronto
[ -s "$CUR/train.jsonl" ] || { [ -s "$CUR/train.jsonl.gz" ] && gunzip -kc "$CUR/train.jsonl.gz" > "$CUR/train.jsonl"; }
[ -s "$CUR/train.jsonl" ] || { say "PAROU: sem train.jsonl nem train.jsonl.gz em $CUR"; exit 1; }
# o holdout fica ao lado do treino: o katana specialize valida nele (sem ele, valida numa parte das conversas de treino)
[ -s "$CUR/validation.jsonl" ] || { [ -s "$CUR/validation.jsonl.gz" ] && gunzip -kc "$CUR/validation.jsonl.gz" > "$CUR/validation.jsonl"; }
[ -s "$CUR/validation.jsonl" ] && say "validacao: holdout $CUR/validation.jsonl" || say "AVISO: sem validation.jsonl em $CUR: a validacao sai das conversas de treino"

# 2. conferencia: nenhuma contradicao e poucos problemas
last=$(grep '^check:' "$CUR/check-train.txt" | tail -1)
say "conferencia: $last"
prob=$(echo "$last" | sed -n 's/.* \([0-9]*\) com problema.*/\1/p')
contr=$(echo "$last" | sed -n 's/.* \([0-9]*\) contradicoes.*/\1/p')
if [ -z "$prob" ] || [ "${prob:-99}" -gt 20 ] || [ "${contr:-1}" -ne 0 ]; then say "PAROU: conferencia reprovada"; exit 1; fi

# portao de tarefas: 0 quando o .kspec novo resolve pelo menos o que a base resolve (katana codebench gate)
gate() {   # $1 .kspec novo, $2 rodada
  local sp=$1 r=$2 out gl args rc
  out=$T/gate-$D-r$r.json; gl=$T/gate-$D-r$r.log
  [ "$SMOKE" = 1 ] && { out=$SMOKE_DIR/gate-smoke.json; gl=$SMOKE_DIR/gate-smoke.log; }
  args=(codebench gate --model "$M" --spec "$sp" --repeat "$GATE_REPEAT" --budget "$GATE_BUDGET" --timeout "$GATE_TIMEOUT" --out "$out")
  if [ "$GATE_BASE" = active ] && [ -s "$SPECS/katana.kspec" ]; then args+=(--base-spec "$SPECS/katana.kspec"); fi
  [ -n "${GATE_TASKS:-}" ] && args+=(--tasks "$GATE_TASKS")
  [ -d "$GATE_EXTRA/tasks" ] && args+=(--extra "$GATE_EXTRA")
  say "  portao: $KATANA ${args[*]} -> $gl"
  "$KATANA" "${args[@]}" > "$gl" 2>&1
  rc=$?
  say "  $(grep '^gate: [A-Z]' "$gl" | tail -1 || true) (codigo $rc)"
  # qualquer veredito que nao seja PASS deixa a marca: o treino nao continua deste .kspec (o portao ja grava no FAIL; aqui tambem no ERROR)
  [ "$rc" = 0 ] || [ -e "$sp.rejected" ] || echo "gate exit code $rc" > "$sp.rejected"
  return $rc
}

# 3. treino em rodadas ate o STOP
r=1; fresh=1; fails=0
extra_dir=""; [ "$SMOKE" = 1 ] && extra_dir="--training-dir $SMOKE_DIR"
while [ ! -e "$T/STOP" ]; do
  extra=""; [ "$fresh" = 1 ] && extra="--fresh"
  [ -n "${APPROVED:-}" ] && extra="$extra --approved $APPROVED"
  [ "${WAIT_IDLE:-0}" = 1 ] && extra="$extra --wait-idle"
  L=$T/specialize-$D-cont$r.log; [ "$SMOKE" = 1 ] && L=$SMOKE_DIR/specialize-smoke.log
  say "rodada $r ($extra) -> $L"
  "$KATANA" specialize "$M" all --curriculum "$CUR/train.jsonl" --steps "$STEPS" $extra $extra_dir > "$L" 2>&1
  rc=$?
  grep -E "VALIDACAO|perda nos passos|treino terminou" "$L" | while read -r x; do say "  $x"; done
  sp=$(grep -o '"out": "[^"]*"' "$L" | tail -1 | sed 's/"out": "//; s/"$//')
  if [ "$rc" = 0 ]; then
    fresh=0; fails=0; say "rodada $r terminou (codigo 0)"
    if [ -n "$sp" ] && [ -s "$sp" ]; then
      if [ "$SMOKE" = 1 ]; then
        [ "${SMOKE_GATE:-0}" = 1 ] && gate "$sp" "$r"
        say "teste: .kspec gravado em $sp (nao ativado)"
      elif [ "$GATE" != 1 ] || gate "$sp" "$r"; then
        mkdir -p "$SPECS"
        cp "$sp" "$SPECS/katana.kspec.tmp" && mv "$SPECS/katana.kspec.tmp" "$SPECS/katana.kspec" && say "spec ativo no desktop: $sp"
      else say "rodada $r: o portao nao aprovou $sp: o spec ativo fica e a proxima rodada nao continua deste (marca $sp.rejected)"; fi
    else say "rodada $r sem .kspec novo (validacao nao ficou abaixo da base): o spec ativo fica"; fi
  else
    fails=$((fails + 1)); say "rodada $r FALHOU (codigo $rc): $(tail -2 "$L" | tr '\n' ' ')"
    [ "$fails" -ge 3 ] && { say "PAROU: 3 falhas seguidas"; exit 1; }
    sleep 120
  fi
  [ "$SMOKE" = 1 ] && break
  [ "$ROUNDS" -gt 0 ] && [ "$r" -ge "$ROUNDS" ] && break
  r=$((r + 1))
done
say "fim"
