#!/bin/bash
# Roda um processo pesado (modelo de verdade, treino, bundle, bench, curriculo) isolado:
#  - um por vez na maquina (flock /tmp/katana-gpu.lock);
#  - so quando o katana nao esta em uso (console, desktop ou servidor aberto fora daqui): o teste espera fechar, para nao
#    disputar RAM, placa e CPU nem sair com medida contaminada. KATANA_HEAVY_SHARE=1 roda junto assim mesmo;
#  - num cgroup proprio (systemd-run --user --scope) com teto de memoria = RAM total menos uma reserva.
# Se o processo passar do teto, o kernel mata so ele, nunca o terminal nem quem o chamou.
# O teto nao cobre o systemd-oomd, que mata por pressao de memoria (50% por 20 s no user@) e pode escolher o terminal.
# Por isso uma vigia mata o teste antes, quando a pressao passa de KATANA_HEAVY_PSI (padrao 30, "full avg10" em %);
# sai com 137 e avisa. Se a pressao subir muito rapido, o oomd ainda pode agir primeiro.
# A vigia so mata com 3 leituras seguidas acima do limite (~6 s), e um teste so comeca com a pressao abaixo da metade
# dele: sem isso, um pico derrubava em cadeia todos os testes seguintes.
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

# a CPU quente reduz a frequencia sozinha (medido em 14/12: -33% em geracao com o pacote a 96 C), o que so importa para
# MEDIR. So um comando de medicao (com "bench" no nome ou nos argumentos) espera o pacote baixar de 85 C, no maximo
# KATANA_HEAVY_TEMP_WAIT s (padrao 600), e avisa se passar do prazo. O resto (estudio, treino) comeca na hora: a espera
# deixava a fila parada ate 10 min por processo. KATANA_HEAVY_TEMP=<C> liga a espera em qualquer comando (medicao feita
# por um script de outro nome); KATANA_HEAVY_TEMP=0 desliga.
case "$*" in *bench*) tdef=85 ;; *) tdef=0 ;; esac
tlimit=${KATANA_HEAVY_TEMP:-$tdef}
if [ "$tlimit" -gt 0 ] 2>/dev/null; then
    pkgtemp() { local z t; for z in /sys/class/thermal/thermal_zone*; do
        [ "$(cat $z/type 2>/dev/null)" = x86_pkg_temp ] && { t=$(cat $z/temp 2>/dev/null); echo $(( ${t:-0} / 1000 )); return; }; done; echo 0; }
    waited=0; wmax=${KATANA_HEAVY_TEMP_WAIT:-600}
    while [ "$(pkgtemp)" -gt "$tlimit" ] && [ $waited -lt "$wmax" ]; do
        [ $waited = 0 ] && echo "heavy: CPU a $(pkgtemp) C (limite $tlimit); esperando esfriar ate ${wmax} s" >&2
        sleep 10; waited=$(( waited + 10 ))
    done
    [ "$(pkgtemp)" -gt "$tlimit" ] && echo "heavy: AVISO: CPU a $(pkgtemp) C apos ${waited} s; a medida deste teste sofre reducao de frequencia" >&2
fi

export KATANA_HEAVY=1
if command -v systemd-run >/dev/null && systemd-run --user --scope --quiet --collect true 2>/dev/null; then
    unit=katana-heavy-$$
    # o mesmo arquivo que o oomd olha; sem ele, a pressao da maquina toda
    psi=/sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/memory.pressure
    [ -r "$psi" ] || psi=/proc/pressure/memory
    if [ -r "$psi" ]; then
        limit=${KATANA_HEAVY_PSI:-30}
        pressure() { awk '/^full /{split($2, a, "="); print a[2]}' "$psi"; }
        above() { awk -v n="${1:-0}" -v l="$2" 'BEGIN{exit !(n+0 > l+0)}'; }
        told=0
        while above "$(pressure)" $(( limit / 2 )); do
            [ $told = 1 ] || echo "heavy: pressao de memoria alta; esperando baixar" >&2
            told=1; sleep 5
        done
        # vigia fora do cgroup do teste, sem a trava (9>&-); acaba quando o teste (mesmo PID, pelo exec) acaba
        (
            high=0
            while state=$(awk '{print $3}' /proc/$$/stat 2>/dev/null) && [ -n "$state" ] && [ "$state" != Z ]; do
                now=$(pressure)
                if above "$now" "$limit"; then high=$(( high + 1 )); else high=0; fi
                if [ $high -ge 3 ] &&
                    systemctl --user kill --signal=SIGKILL $unit.scope 2>/dev/null; then
                    echo "heavy: pressao de memoria em ${now}% (limite ${limit}%); teste encerrado para o oomd nao matar o terminal" >&2
                    break
                fi
                sleep 2
            done
        ) 9>&- </dev/null >/dev/null &
    fi
    exec systemd-run --user --scope --quiet --collect --unit=$unit -p MemoryMax=${max}M -p MemorySwapMax=2G -- "$@"
fi
# sem systemd: so a trava (um teto de memoria virtual nao serve, o mmap do modelo passa dele); avisa e segue
echo "heavy: systemd-run indisponivel, rodando so com a trava" >&2
exec "$@"
