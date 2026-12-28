#!/bin/sh
# katana game, sem modelo: esqueleto, verificacao no navegador (se houver um na maquina), sprites, fluxo, skill e os plugins com motores de mentira
# uso: sh tools/tooltest/game.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
R=$(cd "$(dirname "$0")/../.." && pwd)
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME/.katana/plugins"
ln -s "$R/plugins/godot" "$HOME/.katana/plugins/godot"; ln -s "$R/plugins/unreal" "$HOME/.katana/plugins/unreal"
unset KATANA_GODOT KATANA_UNREAL KATANA_GAME_ENGINES KATANA_CHROME
BR=0; if "$K" game engines 2>/dev/null | grep -q '^web: ready'; then BR=1; fi      # ha navegador nesta maquina
N=0; F=0
has() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok   $1"; else echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /'; F=$((F+1)); fi; }
hasnt() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "FAIL $1: unexpected [$3]"; F=$((F+1)); else echo "ok   $1"; fi; }
g() { "$K" game "$@" 2>&1; echo "rc=$?"; }

# esqueleto
o=$(g new lantern --title 'A <b> "Lantern"'); has "new writes the page" "$o" "wrote lantern/index.html"; has "new ends with its line" "$o" "game new: created lantern"
has "title without markup" "$(grep '<title>' lantern/index.html)" "<title>A b Lantern</title>"
has "no placeholder left" "$(grep -r '@@' lantern | wc -l)" "0"
has "brief is clean" "$("$K" brief check lantern/KATANA.md 2>&1)" "0 error(s)"
o=$(g new lantern); has "new never overwrites" "$o" "already exists"; has "new refuses with 1" "$o" "rc=1"
o=$(g new x --engine nope); has "unknown engine lists the known" "$o" "godot"; has "unknown engine is a wrong call" "$o" "rc=2"
mkdir empty; o=$(g check empty); has "folder that is no game" "$o" "has no index.html"

# mesa de poker: gravada, regras testadas e a pagina aberta
o=$(g poker cards --no-open); has "poker is written" "$o" "cards/index.html"; has "poker: 0" "$o" "rc=0"
o=$(g poker cards --no-open); has "poker never overwrites a given folder" "$o" "already exists"
has "poker brief is clean" "$("$K" brief check cards/KATANA.md 2>&1)" "0 error(s)"
if command -v node >/dev/null; then has "poker rules" "$(node cards/tests.js)" ", 0 failed"; fi
if [ $BR = 1 ]; then o=$(g check cards); has "poker passes the check" "$o" "game check: ok"; fi

o=$(KATANA_MODULES=-pokertable g poker off --no-open); has "pokertable off: not offered" "$o" "rc=2"

# navegador
o=$(KATANA_CHROME=/nope g check lantern); has "no browser: not run" "$o" "game check: NOT RUN"; has "no browser: 3" "$o" "rc=3"
printf '#!/bin/sh\necho "cannot open the thing" >&2\nexit 1\n' > dead.sh; chmod +x dead.sh
DEAD=dead.sh; case $K in *.exe) DEAD=dead.bat; printf '@echo cannot open the thing 1>&2\r\n@exit /b 1\r\n' > dead.bat ;; esac
o=$(KATANA_CHROME="$T/$DEAD" g check lantern); has "browser that dies" "$o" "browser: cannot open the thing"; has "browser that dies fails" "$o" "rc=1"
if [ $BR = 1 ]; then
  o=$(g check lantern); has "skeleton passes untouched" "$o" "game check: ok, 0 warning(s)"; has "skeleton: tests ran" "$o" "tests: ok"; has "skeleton: canvas" "$o" "canvas: 640x400"; has "skeleton: 0" "$o" "rc=0"
  has "picture saved" "$(ls lantern/.katana/game)" "shot.png"; hasnt "profile removed" "$(ls lantern/.katana/game)" "profile-"
  v() { rm -rf v; cp -r lantern v; }
  v; sed -i 's/Game.circle(ctx, state.spark/Game.circel(ctx, state.spark/' v/src/draw.js
  o=$(g check v); has "exception with file and line" "$o" "error: v/src/draw.js:20: Uncaught TypeError"; has "exception: 1" "$o" "rc=1"
  v; echo 'Game.onPress.push(function () { nope(); });' >> v/src/main.js; o=$(g check v); has "error only in the key handler" "$o" "nope is not defined"
  v; echo 'console.error("lost", 3);' >> v/src/main.js; o=$(g check v); has "console.error" "$o" "console.error: lost 3"
  v; sed -i 's#src/draw.js#src/drew.js#' v/index.html; o=$(g check v); has "missing file" "$o" "v/src/drew.js"
  v; echo 'Game.draw = function () {};' >> v/src/draw.js; o=$(g check v); has "blank canvas" "$o" "error: nothing is drawn"
  v; echo 'while (true) {}' >> v/src/main.js; o=$(g check v --timeout 3); has "endless loop" "$o" "did not finish loading"
  v; echo 'Game.onPress.push(function () { while (true) {} });' >> v/src/main.js; o=$(g check v); has "endless loop in a handler" "$o" "stopped answering after key presses"
  v; echo 'alert("hi");' >> v/src/main.js; o=$(g check v); has "alert does not hang" "$o" "warning: 1 alert"
  v; sed -i 's/state.score += 1/state.score += 2/' v/src/logic.js; o=$(g check v); has "failed rule test" "$o" "FAIL a spark gives a point"; has "failed rule test: 1" "$o" "rc=1"
  v; sed -i 's#<script src="src/main.js">#<script type="module" src="src/main.js">#' v/index.html; o=$(g check v); has "module from disk" "$o" "hint: a page opened from disk cannot load modules"
  cp -r lantern 'a b%c'; o=$(g check 'a b%c'); has "folder with space and percent" "$o" "game check: ok"
  has "no browser left running" "$(pgrep -f -- "--user-data-dir=$T" | wc -l)" "0"
else echo "skip browser checks: no google-chrome or chromium"; fi

# sprites: um disco vermelho com um buraco da cor do fundo, sobre fundo claro com borda suave
cat > png.py <<'P'
import struct, sys, zlib
def write(path, w, h, f):
    raw = b"".join(b"\0" + b"".join(bytes(f(x, y)) for x in range(w)) for y in range(h))
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw)) + c(b"IEND", b""))
def disc(x, y):
    d = ((x - 90) ** 2 + (y - 100) ** 2) ** 0.5
    a = max(0, min(1, 60.5 - d)) * max(0, min(1, d - 14.5))
    return [round(a * s + (1 - a) * b) for s, b in zip((200, 30, 30), (240, 238, 235))]
write("disc.png", 200, 200, disc)
write("noise.png", 64, 64, lambda x, y: ((x * 37 + y * 91) % 256, (x * 53) % 256, (y * 71 + x) % 256))
def read(path):
    b = open(path, "rb").read(); w, h, depth, kind = struct.unpack(">IIBB", b[16:26]); i, z = 8, b""
    while i < len(b):
        n = struct.unpack(">I", b[i:i + 4])[0]; z += b[i + 8:i + 8 + n] if b[i + 4:i + 8] == b"IDAT" else b""; i += 12 + n
    r = zlib.decompress(z); assert kind == 6
    return w, h, lambda x, y: tuple(r[y * (4 * w + 1) + 1 + 4 * x:][:4])
for path in sys.argv[1:]:
    w, h, p = read(path); halo = [p(x, y) for y in range(h) for x in range(w) if p(x, y)[3] > 60 and p(x, y)[1] > 90]
    print(path, w, h, "corner", p(0, 0), "center", p(w // 2, h // 2), "body", p(w // 2, h // 6), "halo", len(halo))
P
python3 png.py
o=$(g sprite disc.png --out s/a.png --size 64); has "sprite written" "$o" "wrote s/a.png, 64x64, subject 64x64"
o=$(python3 png.py s/a.png); has "corner is transparent" "$o" "corner (0, 0, 0, 0)"; has "body is opaque red" "$o" "body (200, 30, 30, 255)"; has "hole keeps its color" "$o" "center (240, 238, 235, 255)"
g sprite disc.png --out s/b.png --size 32x48 --holes --pad 2 --bottom >/dev/null; o=$(python3 png.py s/b.png); has "holes: center is transparent" "$o" "corner (0, 0, 0, 0)"; has "holes: no light halo" "$o" "halo 0"; has "size WxH" "$o" "s/b.png 32 48"
o=$(g sprite noise.png --out s/n.png); has "no plain background" "$o" "error: no plain background found"; has "no file on refusal" "$(ls s)" "b.png"; hasnt "no file on refusal, checked" "$(ls s)" "n.png"
o=$(g sheet --out s/hero.png s/a.png s/b.png --js Game.sheet); has "sheet" "$o" "wrote s/hero.png, 128x64, 2 sprites in cells of 64x64, and s/hero.js"
has "sheet index is JavaScript" "$(node -e 'var Game={};eval(require("fs").readFileSync("s/hero.js","utf8"));console.log(Game.sheet.frames.b.x, Game.sheet.image)' 2>&1)" "64 hero.png"
g sheet --out s/h2.png s/a.png s/b.png --cols 1 >/dev/null; has "sheet index is JSON" "$(python3 -c 'import json;print(json.load(open("s/h2.json"))["frames"]["b"])')" "'y': 64"
o=$(g sheet --out s/h3.png s/a.png --cell 16); has "sprite larger than the cell" "$o" "larger than the cell"

# plugins com motores de mentira (o que o motor real escreve: docs/games.md, secao 8)
o=$(env PATH="$PATH" "$K" game engines 2>&1); has "engines lists the plugins" "$o" "unreal: "
export FAKE_LOG="$T/args.txt" KATANA_GODOT="$R/plugins/godot/test/fake_engine.sh"
# no Windows so .exe e .bat sao programas: o motor de mentira ganha um .bat que chama o sh
bat() { printf '@"%s" "%s" %%*\r\n' "$(cygpath -m "$(command -v sh)")" "$(cygpath -m "$1")" > "$2"; }
UP=Linux; case $K in *.exe) UP=Win64; bat "$KATANA_GODOT" "$T/godot.bat"; KATANA_GODOT="$T/godot.bat" ;; esac
g new gd --engine godot --title Lantern >/dev/null
o=$(KATANA_GODOT=/nope g check gd); has "godot missing: not run" "$o" "NOT RUN"; has "godot missing: 3" "$o" "rc=3"
o=$(g check gd --no-shot); has "godot check ok" "$o" "game check: ok"; has "godot import first" "$(head -1 args.txt)" "--headless --path gd --import"; has "godot scene bounded" "$(tail -1 args.txt)" "--quit-after 120"
o=$(FAKE_MODE=parse g check gd --no-shot); has "godot parse error placed" "$o" "error: gd/scripts/x.gd:2: Parse Error"; hasnt "godot consequence hidden" "$o" "Failed to load script"; has "godot parse: 1" "$o" "rc=1"
o=$(FAKE_MODE=runtime g check gd --no-shot); has "godot runtime error, colors removed" "$o" "error: gd/scripts/main.gd:12: Cannot call method"
o=$(FAKE_MODE=noise g check gd --no-shot); has "godot shutdown noise ignored" "$o" "game check: ok"
o=$(FAKE_MODE=exit g check gd --no-shot); has "godot tests fail" "$o" "FAIL a rule"
o=$(FAKE_MODE=hang g run gd --timeout 1); has "godot hang" "$o" "did not end in 1 seconds"
o=$(FAKE_MODE=crash g run gd); has "godot crash" "$o" "the engine crashed"
mkdir -p ue5/Engine/Binaries/Linux ue5/Engine/Build/BatchFiles/Linux; cp "$R/plugins/unreal/test/fake_engine.sh" ue5/Engine/Binaries/Linux/UnrealEditor-Cmd; cp "$R/plugins/unreal/test/fake_engine.sh" ue5/Engine/Build/BatchFiles/Linux/Build.sh
UE="$T/ue5"; if [ $UP = Win64 ]; then mkdir -p ue5/Engine/Binaries/Win64; UE="$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.bat"; bat "$R/plugins/unreal/test/fake_engine.sh" "$UE"; cp "$UE" ue5/Engine/Build/BatchFiles/Build.bat; fi
echo '{"MajorVersion": 5, "MinorVersion": 6, "PatchVersion": 1}' > ue5/Engine/Build/Build.version
g new ue --engine unreal --title Lantern >/dev/null
o=$(g check ue); has "unreal missing: rules still tested" "$o" "tests: "; has "unreal missing: 3" "$o" "rc=3"
export KATANA_UNREAL="$UE"; : > args.txt
has "unreal version" "$("$K" game engines 2>&1)" "version 5.6.1"
o=$(g check ue); has "unreal check ok" "$o" "game check: ok"; has "unreal builds the editor target" "$(cat args.txt)" "LanternEditor $UP Development -Project="; has "unreal without the card" "$(cat args.txt)" "-run=CompileAllBlueprints -ProjectOnly -nullrhi"
o=$(FAKE_MODE=compile g check ue); has "unreal C++ error" "$o" "GameBoard.cpp:12:5: error"; hasnt "unreal stops at the build" "$o" "blueprints: ok"
o=$(FAKE_MODE=blueprint g check ue); has "unreal blueprint error, no time stamp" "$o" "error: LogBlueprint: [Compiler]"
o=$(FAKE_MODE=python g script ue Content/Python/build_map.py --editor); has "unreal python error" "$o" "error: LogPython: NameError"; has "unreal python log" "$o" "map built"; has "unreal full editor" "$(tail -1 args.txt)" "-ExecutePythonScript="
o=$(FAKE_MODE=hang g run ue --seconds 1); has "unreal game stopped at the limit" "$o" "run (1 seconds): ok"
echo '{ "FileVersion": 3, }' > ue/Lantern.uproject; o=$(g check ue); has "unreal bad project file" "$o" "not valid JSON"

# fluxo e skill
cat > sim.txt <<'S'
U	make me a small game about a lantern
C	Skill	{"skill":"game-new","args":"name=lantern"}	Loaded skill: game-new (base directory: built-in)\nsteps:
C	Bash	{"command":"katana game new lantern"}	wrote lantern/index.html\ngame new: created lantern (browser game, no dependencies).
C	Bash	{"command":"katana game check lantern"}	tests: ok\ngame check: ok, 0 warning(s), 3.0 s
C	Write	{"file_path":"lantern/src/logic.js","content":"x"}	wrote
C	Bash	{"command":"katana game check lantern"}	error: lantern/src/logic.js:3: Uncaught\ngame check: FAILED, fix the first error above\nExit code 1
C	Edit	{"file_path":"lantern/src/logic.js"}	edited
C	Bash	{"command":"katana game check lantern"}	game check: ok, 0 warning(s), 3.0 s
U	now with a drawing for the player
C	Render	{"brief":"a lantern"}	rendered with stable: /tmp/a.png (10 bytes)
C	Bash	{"command":"katana game sprite a.png --out art/hero.png"}	game sprite: wrote art/hero.png, 64x64, subject 40x64
C	Edit	{"file_path":"lantern/src/draw.js"}	edited
C	Bash	{"command":"katana game check lantern"}	game check: ok, 0 warning(s), 3.0 s
C	SendUserFile	{"files":["lantern/.katana/game/shot.png"]}	sent
S
o=$("$K" flow sim sim.txt 2>&1 | grep 'state:' | sed 's/ *state: //' | tr '\n' ' ')
has "flow walks design to deliver" "$o" "design skeleton mechanic check fix check mechanic art art polish deliver deliver"
o=$("$K" tool Skill '{"skill":"game-new","args":"name=lantern"}' 2>&1); has "built-in skill loads" "$o" 'Run `katana game check lantern`'; has "built-in skill writes the plan" "$o" "Plan written from the skill"
has "setup installs the skill" "$(g setup)" "skills/game-new/SKILL.md"; has "skill is well formed" "$("$K" skill check game-new 2>&1)" "1 skill(s) checked, 0 error(s)"
echo "$((N-F))/$N ok"; [ $F -eq 0 ]
