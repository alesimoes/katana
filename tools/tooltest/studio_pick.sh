#!/bin/bash
# As ferramentas de que o pedido precisa vao declaradas nele (src/agent/reqtools.c, ModGuide.pick em src/studio/guide/guide.c): cada pedido
# tem de trazer a ferramenta certa, um pedido de codigo ou de texto nenhuma, e a mesma nao vai duas vezes na conversa. Sem modelo.
# Uso: tools/heavy.sh bash tools/tooltest/studio_pick.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT
export HOME=$T/home KATANA_LOG=$T/log; unset KATANA_FIVEM_RESOURCES KATANA_MODULES; mkdir -p "$HOME" "$T/w"; cd "$T/w" || exit 1
python3 -I - "$K" <<'P'
import json, subprocess, sys, wave
K = sys.argv[1]
N = F = 0
def say(*msgs):
    o = subprocess.run([K, "toolrun", "notes"], input="".join(f"SAY {m}\n" for m in msgs), capture_output=True, text=True).stdout
    return o.split("\n----\n")[:len(msgs)]
def decl(t):
    if "<tools>\n" not in t: return []
    return [json.loads(l)["function"] for l in t.split("<tools>\n")[1].split("</tools>")[0].strip().split("\n")]
def check(name, ok, seen=""):
    global N, F
    N += 1
    if not ok: F += 1; print(f"FAIL {name}: {str(seen)[:600]}")
big = 0
for req, want in [
    ("crie um carro preto com chamas nas laterais e gere no FiveM", "StudioVehicle"),
    ("make a red pickup", "StudioVehicle"),
    ("faça um cavalo preto com crina longa", "StudioHorse"),
    ("make a white pony", "StudioHorse"),
    ("faca um taco de beisebol e exporte para o FiveM", "StudioMake"),
    ("quero uma cadeira vermelha de madeira", "StudioMake"),
    ("transforme esta foto em 3D", "StudioMake"),
    ("crie um homem de 40 anos forte de armadura", "StudioCharacter StudioWear"),
    ("faz uma túnica medieval marrom com capuz", "StudioWear"),
    ("modele 200 metros do centro de Santa Luzia MG", "StudioCity"),
    ("quero o mapa real de Ouro Preto", "StudioCity"),
    ("crie uma casa moderna de dois andares", "StudioWorld"),
    ("gere um castelo medieval com vila", "StudioEra"),
    ("crie um jogo medieval para web com uma missao", "GameProject GameMission"),
    ("quero um jogo em Belo Horizonte", "GameProject"),
    ("faz um joguinho de labirinto com fantasmas", "Studio"),
    ("gere um som de passos no cascalho", "StudioSound"),
    ("anima esse cavalo", "StudioMotion"),
    ("exporta o arquivo parts/bat.glb para o FiveM", "StudioFivem"),
    ("coloca esse modelo no meu projeto do Godot", "StudioExport"),
    ("esse glb está pesado, arruma", "StudioFinish"),
    ("troca o cabelo dela para cacheado longo", "StudioHair"),
    ("mostra o bat.glb", "StudioRender"),
    ("crie uma imagem de um carro na chuva", "Render"),
    ("crie uma classe Carro em python com testes", ""),
    ("escreva um script que gera o modelo de um carro", ""),
    ("faça um resumo sobre a cidade de Ouro Preto", ""),
    ("arruma o bug do parser", ""),
    ("qual a capital da França?", ""),
]:
    t = say(req)[0]; d = decl(t); names = [f["name"] for f in d]; big = max(big, len(t))
    check(req, set(want.split()) <= set(names) and (want or not names) and len(names) <= 2, names)
    for f in d:
        check(f"{f['name']}: the required arguments are declared", set(f["parameters"]["required"]) <= set(f["parameters"]["properties"]), f)
check("short: at most two tools in 5000 bytes", big < 5000, big)
a, b = say("crie um carro preto", "agora crie um carro azul")
check("once per conversation", decl(a) and not decl(b), b)
def bash(c): return subprocess.run([K, "tool", "Bash", json.dumps({"command": c})], capture_output=True, text=True).stdout
check("which X: it is a function", "StudioVehicle is not a program" in bash("which StudioVehicle 2>/dev/null; echo ok"))
check("X {..}: it is a function", "StudioMake is not a program" in bash("StudioMake '{}'"))
check("a search in the code says nothing", "is not a program" not in bash("echo StudioVehicle | grep StudioVehicle"))
o = subprocess.run([K, "toolrun", "notes"], input='SAY oi\nGameThing {"type":"character","name":"Rei"}\n', capture_output=True, text=True).stdout
check("an answer that names another tool declares it", "GameProject" in [f["name"] for f in decl(o)], o)
check("outside a conversation nothing is declared", "<tools>" not in subprocess.run([K, "tool", "GameThing", '{"type":"character","name":"Rei"}'], capture_output=True, text=True).stdout)
def sound(sec, out):      # the XML formats send every value as text: a declared number must arrive as a number
    subprocess.run([K, "tool", "StudioSound", json.dumps({"kind": "sound_ambience", "type": "rain", "seconds": sec, "out": out})], capture_output=True)
    try: w = wave.open(out); return round(w.getnframes() / w.getframerate(), 2)
    except (OSError, EOFError, wave.Error) as e: return str(e)
a, b, c = sound(5, "a.wav"), sound("5", "b.wav"), sound(8, "c.wav")
check("a number sent as text is the same number", a == b and a != c and not isinstance(a, str), (a, b, c))
print(f"{N} checks, {F} failures"); sys.exit(F > 0)
P
