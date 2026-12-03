#!/bin/sh
# Chamada direta pelo nome, sem ToolSearch (N7): conferencia dos argumentos contra o esquema completo, uso compacto no erro,
# a lista "chame direto" do prompt nos quatro formatos, o aviso do ToolSearch select: e a gramatica com todas as ferramentas.
# Uso: sh tools/tooltest/directcall.sh /caminho/do/katana
K=${1:?usage: directcall.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
export KATANA_MEM=$(mktemp -u)/memoria.txt
mkdir -p "$(dirname "$KATANA_MEM")"
trap 'rm -rf "$(dirname "$KATANA_MEM")"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  sobrou: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool "$@" 2>/dev/null </dev/null; }

# argumentos chutados: obrigatorio faltando e nome que o esquema nao tem -> a ferramenta falha; o erro dela vem com o diagnostico e o uso
R=$(t Remember '{"text":"the build uses cmake"}')
has "nome chutado: erro da ferramenta primeiro" "error: missing fact" "$R"
has "nome chutado: diagnostico" "wrong arguments for Remember: missing fact." "$R"
has "nome chutado: diz qual nao existe" "text is not an argument of Remember" "$R"
has "nome chutado: traz o uso" "Usage of Remember:" "$R"
has "nome chutado: uso com o argumento e o tipo" "fact (string, required)" "$R"
hasnt "nome chutado: sem aviso duplicado" "was ignored" "$R"
hasnt "nome chutado: nada gravado" "cmake" "$("$K" memory list 2>/dev/null)"
# forma alternativa que a ferramenta aceita (argumentos fora do esquema, mas ela entende): roda, so avisa
R=$(t Remember '{"fact":"the build of this project uses cmake","why":"user said"}')
has "argumento a mais com o obrigatorio: grava" "ok: saved to memory" "$R"
# tipo errado: numero e verdadeiro/falso
R=$(t Read '{"file_path":"README.md","limit":"abc"}')
has "tipo errado: numero" "limit must be a number" "$R"
has "tipo errado: uso sem aspas escapadas" 'for example "1-5"' "$R"
R=$(t Bash '{"command":"echo hi","run_in_background":"maybe"}')
has "tipo errado: booleano" "run_in_background must be true or false" "$R"
# os formatos XML mandam tudo como texto: numero e booleano entre aspas passam
has "numero como texto passa" "1" "$(t Read '{"file_path":"README.md","limit":"1"}')"
has "booleano como texto passa" "hi" "$(t Bash '{"command":"echo hi","run_in_background":"false"}')"
# argumento a mais sozinho: roda e avisa
R=$(t Bash '{"command":"echo direct","colour":"red"}')
has "argumento a mais: roda" "direct" "$R"
has "argumento a mais: avisa com a assinatura" "colour is not an argument of Bash and was ignored; its arguments: Bash(command" "$R"
# erro da propria ferramenta (nao declarada): o uso vem junto, uma vez por processo/conversa
R=$("$K" tool TaskStop '{"task_id":"zz"}' TaskStop '{"task_id":"zz"}' 2>/dev/null)
has "erro da ferramenta nao declarada: uso" "Usage of TaskStop" "$R"
C=$(printf '%s' "$R" | grep -c "Usage of TaskStop")
has "uso so na primeira falha" "1" "$C"
# ferramenta da lista enxuta: o erro proprio nao repete o uso (o modelo ja conhece)
hasnt "lista enxuta: sem uso no erro" "Usage of Read" "$(t Read '{"file_path":"/nao/existe"}')"

# prompt: lista com assinaturas, sem ToolSearch declarado, sem select:
for f in qwen json glm gemma4; do
  S=$("$K" agentsys $f 2>/dev/null)
  has "prompt $f: chamada direta" "called directly by name" "$S"
  has "prompt $f: assinatura" "Remember(fact)" "$S"
  hasnt "prompt $f: sem select:Name" "select:Name" "$S"
  hasnt "prompt $f: ToolSearch nao declarado" '"name": "ToolSearch"' "$S"
done

# ToolSearch select: ainda responde, com o aviso; busca por palavras sem aviso
R=$(t ToolSearch '{"query":"select:Remember"}')
has "select: devolve a definicao" '"name": "Remember"' "$R"
has "select: avisa que nao precisava" "no ToolSearch is needed before a call. Call it directly by name" "$R"
hasnt "busca por palavras: sem aviso" "no ToolSearch is needed" "$(t ToolSearch '{"query":"+notebook"}')"

# gramatica: todas as ferramentas da tabela com o esquema inteiro, mesmo com o prompt real
has "calltest" "0 failures" "$("$K" calltest 2>&1 | tail -1)"

echo "$N testes, $F falhas"
exit $F
