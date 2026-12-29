#!/bin/sh
# Marcador STUDIO: o que uma ferramenta do estudio gravou chega a interface. O laco do agente e as ferramentas sao os de verdade;
# o modelo e o minusculo de tools/tinymodel, com professor roteirizado (studio_files.py).
# Uso: tools/heavy.sh sh tools/tooltest/studio_files.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "usage: $0 <katana binary>"; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_LOG="$T/agente.log" KATANA_CACHE_DIR="$T/cache" KATANA_TRUST=1
export KATANA_CPU=1 KATANA_MAXTOK=24 KATANA_WEB=0 KATANA_AUTOINDEX=0 KATANA_NO_REGROW=1 KATANA_UI=1
export KATANA_TEACHER=1 KATANA_TEACHER_CMD="python3 $HERE/studio_files.py"
unset KATANA_CONFIRM KATANA_AGENT_FAKE
mkdir -p "$HOME" "$T/w/meu jogo/car"; cd "$T/w" || exit 2
touch -d '1 hour ago' "$T/w/meu jogo/car/velho.png"; echo x > "meu jogo/car/velho.png"; touch -d '1 hour ago' "meu jogo/car/velho.png"
python3 "$HERE/../tinymodel/make_tiny_gguf.py" "$T/agent.gguf" --template chatml-xml >/dev/null || exit 2
printf 'faca um carro\n/exit\n' | timeout 280 "$K" agent "$T/agent.gguf" > "$T/out" 2> "$T/err"
F=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', expected '$3'"; F=1; fi; }
S=$(tr '\001' '@' < "$T/out" | grep -a '^@STUDIO ')
ok "one marker per call that wrote something" "$(printf '%s\n' "$S" | grep -c .)" 2
ok "the car: near model, 4 copies, collision" "$(printf '%s\n' "$S" | sed -n 1p | tr '\t' '\n' | grep -c '\.glb$')" 6
ok "a folder with a space is found" "$(printf '%s\n' "$S" | sed -n 1p | tr '\t' '\n' | grep -c "^$T/w/meu jogo/car/sedan.glb$")" 1
ok "a file from before stays out" "$(printf '%s\n' "$S" | grep -c velho)" 0
ok "the picture, without the model that was only read" "$(printf '%s\n' "$S" | sed -n 2p)" "$(printf '@STUDIO StudioRender\t%s/w/foto.png' "$T")"
ok "the marker comes after the result" "$(tr '\001' '@' < "$T/out" | grep -a '^@' | grep -a -B1 '^@STUDIO' | grep -ac '^@TOOLOUT Studio')" 2
[ $F = 0 ] || { tr '\001' '@' < "$T/out" | cut -c1-400 | tail -40; tail -5 "$T/err"; }
exit $F
