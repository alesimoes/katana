#!/bin/sh
# teste do Krea 2 sem peso de verdade, em modelos minusculos de pesos aleatorios contra referencias em numpy (tools/krea/):
#  1. tiny_ref.py: a ida do transformador, estado por estado;
#  2. tiny_pipe_ref.py: os conversores do texto e do VAE, o tokenizador, o codificador de texto, o VAE sozinho e a geracao inteira.
# uso: sh tools/tooltest/krea.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
R=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export KATANA_CPU=1 PYTHONDONTWRITEBYTECODE=1
F=0
run() { # <texto esperado> <comando...>
    want=$1; shift; O=$("$@" 2>&1); echo "$O"
    if echo "$O" | grep -q FALHOU || ! echo "$O" | grep -q "$want"; then echo "FAIL: $*"; F=1; fi
}
python3 "$R/tools/krea/tiny_ref.py" "$T/dit" && python3 "$R/tools/krea/tiny_pipe_ref.py" "$T/pipe" || { echo "FAIL: a referencia em numpy nao rodou"; exit 1; }
run "todos passaram" "$K" render krea-dit selftest "$T/dit"
run "tem tudo" "$K" render krea-dit check "$T/dit/tiny.gguf"
P=$T/pipe
run "nada gravado" "$K" render krea-convert-text "$P/model" -
run "tensores" "$K" render krea-convert-text "$P/model" "$P/text.gguf"
run "tensores" "$K" render krea-vae convert "$P/model/vae" "$P/vae.gguf"
run "todos passaram" "$K" render krea-text selftest "$P/text.gguf" "$P"
run "todos passaram" "$K" render krea-vae selftest "$P/vae.gguf" "$P"
run "todos passaram" "$K" render krea-gen selftest "$P"
# o comando: sem os arquivos convertidos sai com 3; com eles (os minusculos, com os nomes de verdade) grava o PNG; --init ainda nao ha
code() { # <codigo esperado> <argumentos de render generate --engine krea...>
    want=$1; shift; "$K" render generate --engine krea --prompt "the snow owls" --out "$T/a.png" "$@" >"$T/log" 2>&1; c=$?
    [ $c = $want ] && echo "  generate $*: codigo $c OK" || { cat "$T/log"; echo "FAIL: generate $*: codigo $c, esperado $want"; F=1; }
}
export KATANA_MODELS=$T/models; G=$KATANA_MODELS/krea2/gguf; mkdir -p "$G"
code 3 --size 64x48
cp "$P/text.gguf" "$G/krea2-text.gguf"; cp "$P/vae.gguf" "$G/krea2-vae.gguf"; cp "$P/tiny.gguf" "$G/Krea-2-Turbo-Q4_K_S-4.27bpw.gguf"
code 3 --init "$T/a.png"
code 2 --size 65x48
[ -e "$T/a.png" ] && { echo "FAIL: gravou imagem sem gerar"; F=1; }
code 0 --size 64x48 --steps 2 --seed 7
python3 - "$T/a.png" <<'E' || { echo "FAIL: PNG"; F=1; }
import struct, sys, zlib
b = open(sys.argv[1], "rb").read(); w, h = struct.unpack(">II", b[16:24]); i = 8; z = b""
while i < len(b):
    n, t = struct.unpack(">I4s", b[i:i + 8]); z += b[i + 8:i + 8 + n] if t == b"IDAT" else b""; i += 12 + n
raw = zlib.decompress(z)
assert (w, h, len(raw)) == (64, 48, 48 * (64 * 3 + 1)) and len(set(raw)) > 20 and b"engine: krea" in b
print("  PNG 64x48 com a receita: OK")
E
[ $F = 0 ] && echo "krea: OK"
exit $F
