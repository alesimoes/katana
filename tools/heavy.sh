#!/bin/bash
# Roda um processo pesado (modelo de verdade, treino, bundle, bench, curriculo) isolado:
#  - um por vez na maquina (flock /tmp/katana-gpu.lock);
#  - so quando o katana nao esta em uso (console, desktop ou servidor aberto fora daqui): o teste espera fechar, para nao
#    disputar RAM, placa e CPU nem sair com medida contaminada. KATANA_HEAVY_SHARE=1 roda junto assim mesmo;
#  - num cgroup proprio (systemd-run --user --scope) com teto de memoria = RAM total menos uma reserva.
# Se o processo passar do teto, o kernel mata so ele, nunca o terminal nem quem o chamou.
# KATANA_HEAVY_RESERVE_MB: RAM deixada para o resto do sistema (padrao 10240).
# Dentro de outro heavy.sh (KATANA_HEAVY=1) so executa o comando: a trava e o teto ja valem.
set -u
[ $# -ge 1 ] || { echo "uso: tools/heavy.sh <comando> [args...]" >&2; exit 2; }
[ "${KATANA_HEAVY:-}" = 1 ] && exec "$@"
total=$(awk '/^MemTotal:/{print int($2/1024)}' /proc/meminfo)
max=$(( total - ${KATANA_HEAVY_RESERVE_MB:-10240} ))
[ "$max" -gt 1024 ] || { echo "heavy: RAM insuficiente (total ${total} MB)" >&2; exit 1; }

# a trava fica no descritor 9, herdado pelo comando: vale ate ele terminar
exec 9>/tmp/katana-gpu.lock
flock 9
# com a trava na mao, um modelo aberto so pode ser o do usuario
if [ "${KATANA_HEAVY_SHARE:-}" != 1 ]; then
    told=0
    while pgrep -u "$(id -u)" -f '^[^ ]*katana (agent|serve|chat)( |$)' >/dev/null; do
        [ $told = 1 ] || echo "heavy: o katana esta em uso; esperando fechar" >&2
        told=1; sleep 30
    done
fi

export KATANA_HEAVY=1
if command -v systemd-run >/dev/null && systemd-run --user --scope --quiet --collect true 2>/dev/null; then
    exec systemd-run --user --scope --quiet --collect -p MemoryMax=${max}M -p MemorySwapMax=2G -- "$@"
fi
# sem systemd: so a trava (um teto de memoria virtual nao serve, o mmap do modelo passa dele); avisa e segue
echo "heavy: systemd-run indisponivel, rodando so com a trava" >&2
exec "$@"
