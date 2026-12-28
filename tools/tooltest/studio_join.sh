#!/bin/sh
# As partes do estudio encaixadas na espinha, com o katana inteiro e sem modelo: um jogo com pecas de cada modulo, fase provada das mecanicas,
# sons, e um arquivo de fora importado como pessoa. Uso: sh tools/tooltest/studio_join.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
cd "$T" || exit 1
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
no() { N=$((N+1)); case $2 in *"$3"*) F=$((F+1)); echo "FAIL $1: [$3] should not be there" ;; *) echo "ok   $1" ;; esac; }

c=$("$K" studio catalog 2>&1)
for k in material shatter level sound_step sheet import_person; do has "catalog has $k" "$c" "$k"; done
no "the shapes of geo are not offered" "$c" "crystal"
for p in materials:material physics:shatter mechanics:mechanics audio:sound_step view:turntable import:import_person; do no "${p%%:*} unplugs" "$(KATANA_MODULES=-studio_${p%%:*} "$K" studio catalog 2>&1)" "${p##*:}"; done
has "import: off with the studio" "$(KATANA_MODULES=-studio "$K" studio import selftest 2>&1)" "katana module on studio"
has "import off alone: says how to turn it on" "$(KATANA_MODULES=-studio_import "$K" studio import selftest 2>&1)" "katana module on studio_import"
has "mechanics off: game new says so" "$(KATANA_MODULES=-studio_mechanics "$K" game new m0 --mechanics rooms 2>&1)" "katana module on studio_mechanics"
has "import alone" "$("$K" studio import selftest 2>&1)" "studio import selftest: ok"

# um boneco de caixas em OBJ, em T: tronco, cabeca, bracos e pernas
mkdir -p j/art; python3 - > j/art/toy.obj <<'P'
open("j/art/toy.mtl", "w").write("newmtl red\nKd 0.7 0.2 0.15\n"); print("mtllib toy.mtl\nusemtl red")
n = 0
def box(x0, y0, z0, x1, y1, z1, k=6):
    """caixa com as faces divididas em k x k, para a pele ter vertices onde dobrar"""
    global n
    c = [(x0, x1), (y0, y1), (z0, z1)]
    for a in range(3):
        u, v = (a + 1) % 3, (a + 2) % 3
        for s in range(2):
            for i in range(k + 1):
                for j in range(k + 1):
                    p = [0, 0, 0]; p[a] = c[a][s]; p[u] = c[u][0] + (c[u][1] - c[u][0]) * i / k; p[v] = c[v][0] + (c[v][1] - c[v][0]) * j / k
                    print("v %.4f %.4f %.4f" % tuple(p))
            for i in range(k):
                for j in range(k):
                    q = [n + 1 + i * (k + 1) + j, n + 1 + (i + 1) * (k + 1) + j, n + 2 + (i + 1) * (k + 1) + j, n + 2 + i * (k + 1) + j]
                    print("f", *(q if s else q[::-1]))
            n += (k + 1) ** 2
box(-.2, .85, -.11, .2, 1.45, .11); box(-.1, 1.48, -.1, .1, 1.75, .12)
for s in (-1, 1):
    box(min(s * .2, s * .8), 1.33, -.05, max(s * .2, s * .8), 1.43, .05); box(min(s * .03, s * .17), 0, -.07, max(s * .03, s * .17), .85, .08)
P
o=$("$K" studio make j --game '{"title":"Join","kind":"maze","levels":2,"seed":3,"player":{"look":{"kind":"import_person","path":"art/toy.obj","size":[0.8,1.7,0.5]}},"things":{
 "gem":{"role":"collect","count":3,"look":{"kind":"crystal","sides":6}},"box":{"role":"enemy","count":1,"look":{"kind":"material","material":"wood","shape":"box"}},
 "car":{"role":"hazard","count":1,"look":{"kind":"car"}},"way":{"role":"goal"}},"win":{"collect":"gem","reach":"way"},"sounds":{"collect":{"kind":"sound_step","type":"gravel"}},
 "maps":{"2":{"kind":"level","game":{"kind":"rooms","size":[25,17],"seed":7,"things":{"gem":{"role":"collect","count":3},"way":{"role":"goal"}},"win":{"collect":"gem","reach":"way"}}}}}' 2>&1)
has "every part is valid" "$o" "parts: 5 valid (5 made now)"; has "sound" "$o" "sounds: 1 valid"
has "level 1 can be won" "$o" "level 1: can be won"; has "the proved level can be won" "$o" "level 2: can be won"
if command -v google-chrome >/dev/null || command -v chromium >/dev/null; then has "page" "$o" "studio make: ok"; fi
for p in player gem box car; do has "glb $p" "$("$K" studio glb j/parts/$p.glb 2>&1)" "studio glb: ok"; done
has "the imported person walks" "$("$K" studio import check j/parts/player.glb person 2>&1)" "studio import check: ok"
has "nothing to redo" "$("$K" studio make j 2>&1)" "(0 made now)"
echo "v 0 0 0" >> j/art/toy.obj; has "a changed file is imported again" "$("$K" studio make j 2>&1)" "(1 made now)"
echo "studio join: $N checks, $F failures"
[ "$F" -eq 0 ]
