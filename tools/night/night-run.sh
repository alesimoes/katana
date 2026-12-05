#!/bin/bash
# Uma noite do treino do katana, para o cron (versao canonica; a copia de ~/.katana/training/night-run.sh vem daqui).
# Espera a maquina ficar livre, treina UMA rodada pelo script continuo (mesmo curriculo, mesmo portao de tarefas, mesma regra de
# nunca continuar de um .kspec reprovado) e tira a si mesmo do crontab.
# Ambiente: o do continuous-run.sh (CUR, STEPS, APPROVED, GATE_*); KATANA_REPO = repositorio (padrao: dois niveis acima).
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=${KATANA_REPO:-$(cd "$HERE/../.." && pwd)}
RUN=$HERE/continuous-run.sh; [ -f "$RUN" ] || RUN=$REPO/tools/night/continuous-run.sh
KATANA_REPO=$REPO ROUNDS=1 WAIT_IDLE=1 bash "$RUN"
rc=$?
crontab -l 2>/dev/null | grep -v 'night-run.sh' | crontab -
exit $rc
