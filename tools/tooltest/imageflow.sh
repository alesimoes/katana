#!/bin/sh
# A imagem seguinte parte da anterior, pelo laco inteiro do agente e sem modelo de verdade: modelo minusculo gerado na hora, professor de
# mentira no lugar das respostas e motor de imagem de mentira. Confere o que chega ao modelo depois de /compact, depois de reabrir a
# sessao e com uma imagem feita fora do agente (/image), e que `from` funciona nos tres casos.
# uso: sh tools/tooltest/imageflow.sh ./katana
D=$(cd "$(dirname "$0")/../.." && pwd); K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$K" ] || { echo "uso: $0 <katana>"; exit 2; }
T=$(mktemp -d) || exit 2; trap 'rm -rf "$T"' EXIT
export HOME="$T/home" KATANA_CACHE_DIR="$T/cache" KATANA_CPU=1 KATANA_CTX=65536 KATANA_LOG="$T/log" KATANA_WEB=0 KATANA_MAXTOK=24 KATANA_AUTOINDEX=0 KATANA_NO_REGROW=1
export KATANA_MODELS="$T/mod" KATANA_RENDER_BIN="$T/fake.sh" KATANA_TEACHER=1 KATANA_TEACHER_CMD="python3 $T/mock.py" MOCK_LOG="$T/mock.jsonl"
mkdir -p "$HOME" "$T/w" "$T/mod"; cd "$T/w" || exit 2
python3 "$D/tools/tinymodel/make_tiny_gguf.py" "$T/m.gguf" --arch qwen35moe --template chatml-xml >/dev/null || exit 2
# o motor de imagem de mentira: um PNG de cabecalho valido, com a receita de quem chamou de fora
cat > "$T/fake.sh" <<'EOS'
#!/bin/sh
printf '%s ' "$@" >> "$HOME/calls.txt"; echo >> "$HOME/calls.txt"
prev=""; for a in "$@"; do [ "$prev" = "--out" ] && printf 'PNGDATA' > "$a"; prev="$a"; done
echo "[stable] usado: unet=cpu vae=cpu"
EOS
chmod +x "$T/fake.sh"; : > "$HOME/calls.txt"
# o professor de mentira: um pedido "CALL {json}" vira uma chamada de Render; depois do resultado, responde. Guarda a conversa que recebeu
cat > "$T/mock.py" <<'EOS'
import json, os, re, sys
ms = json.loads(sys.stdin.readline())["messages"]
def text(m): return "\n".join(str(x.get("text") or x.get("content") or "") for x in m["content"]) if isinstance(m["content"], list) else m["content"]
open(os.environ["MOCK_LOG"], "a").write(json.dumps([{"role": m["role"], "text": json.dumps(m["content"])} for m in ms]) + "\n")
last = text(ms[-1]); c = re.search(r"CALL (\{.*?\})", last)
fresh = c and "tool_result" not in json.dumps(ms[-1])
print(json.dumps({"event": "done", "text": "" if fresh else "pronto", "tool_calls": [{"id": "c1", "name": "Render", "arguments": json.loads(c.group(1))}] if fresh else [],
                  "stop": "tool_use" if fresh else "end_turn", "usage": {"input": 1, "output": 1, "cached": 0}}))
EOS
python3 - "$T/fora.png" <<'PY'
import struct, sys, zlib
def ch(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
t = b"katana\0\0\0\0\0" + b"engine: flux\nseed: 4242\nsteps: 4\nprompt: a stone tower at dusk, wide field, soft light"
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0)) + ch(b"iTXt", t) + ch(b"IDAT", zlib.compress(b"\0" * (64 * 193))) + ch(b"IEND", b""))
PY
S="$T/s.ksess"
A='anime style, a young hero with a short sword and a round shield, standing in a forest clearing'
ag() { timeout 300 "$K" agent "$T/m.gguf" "$@" >> "$T/out" 2>&1; }
printf '%s\n' "/session $S" "CALL {\"brief\": \"$A\", \"seed\": 77, \"size\": \"768x448\"}" "CALL {\"from\": \"last\", \"brief\": \"darker\"}" "/exit" | ag
rm -rf "$T/cache"      # sem o cache KV: a sessao volta a frio, e so ai ha contexto para o /compact (com o professor o modelo local nao le a conversa)
printf '%s\n' "/compact" "/exit" | ag --retomar "$S"; cp "$S" "$T/s1.ksess"
printf '%s\n' "a mesma personagem CALL {\"from\": 1, \"strength\": 1, \"brief\": \"$A, seen from the side\"}" "/image $T/fora.png" "e essa torre?" "CALL {\"from\": \"last\", \"brief\": \"in the rain\"}" "/exit" | ag --retomar "$S"
python3 - "$MOCK_LOG" "$HOME/calls.txt" "$T" <<'PY'
import json, sys
# a conversa que esta no cache do modelo local (a primeira lista de mensagens do .ksess); o professor recebe sempre a conversa inteira
def hist(p):
    import struct
    b = open(p, "rb").read(); nl, e = struct.unpack_from("<ii", b, 24); o = 32 + 4 * nl * e; n, = struct.unpack_from("<i", b, o); o += 4; ms = []
    for _ in range(n):
        role = chr(b[o]); l, = struct.unpack_from("<i", b, o + 1); ms.append((role, b[o + 5:o + 5 + l].decode("utf-8", "replace"))); o += 5 + l
    return ms
turns = [json.loads(l) for l in open(sys.argv[1])]; calls = open(sys.argv[2]).read().splitlines(); T = sys.argv[3]
bad = 0
def ck(name, ok, info=""):
    global bad
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else ": " + str(info)[:1500])); bad += not ok
def user(i): return [m["text"] for m in turns[i] if m["role"] == "user"]
ck("quatro chamadas chegaram ao motor de imagem", len(calls) == 4, calls)
ck("nove turnos do modelo: quatro chamadas, quatro respostas e a pergunta", len(turns) == 9, len(turns))
if len(calls) == 4 and len(turns) == 9:
    ck("o resultado diz numero, semente e texto", "image #1: 768x448, seed 77" in user(1)[-1] and "prompt used: anime style" in user(1)[-1], user(1)[-1])
    h = hist(T + "/s1.ksess"); ck("depois do /compact o resumo leva as imagens com o texto e a semente", h[0][0] == "u" and "images made in this conversation" in h[0][1] and "render-stable.png (stable, 768x448, seed 77, 20 steps): anime style, a young hero with a short sword" in h[0][1] and "render-stable-2.png" in h[0][1] and "darker, anime style" in h[0][1], h)
    ck("from=last parte da imagem 1", "--init %s/w/render-stable.png" % T in calls[1] and "--size 768x448" in calls[1], calls[1])
    h = " ".join(x[1] for x in hist(T + "/s.ksess")); ck("sessao reaberta a frio: as imagens 1 e 2 continuam na conversa do modelo", "seed 77" in h and "render-stable-2.png" in h, h)
    ck("sessao reaberta: from=1 com a mesma semente", "--seed 77" in calls[2] and "--init" not in calls[2], calls[2])
    u = user(6)[-1]
    ck("imagem feita fora do agente: o pedido seguinte conta ao modelo", "have not seen yet" in u and "fora.png (flux, 64x64, seed 4242, 4 steps): a stone tower at dusk" in u, u)
    u = user(7)[-1]
    ck("e conta uma vez so", "have not seen yet" not in u, u)
    ck("from=last parte dela, no mesmo motor", "--engine flux --init %s/fora.png" % T in calls[3], calls[3])
print("%d falha(s)" % bad); sys.exit(1 if bad else 0)
PY
R=$?; [ "$R" = 0 ] || tail -40 "$T/out"
exit $R
