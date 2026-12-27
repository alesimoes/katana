#!/bin/sh
# Testes do UIOE sem modelo e sem rede: conectores externos com cartao (docs/uioe.md 3.8.5, U10), caderno da sessao, notas de sessoes anteriores, skills e
# memoria de resultados. O servidor MCP falso (uioefake.c) e compilado aqui. Uso: sh tools/tooltest/uioe_ext.sh /caminho/do/katana
K=$1
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
K=$(cd "$(dirname "$K")" && pwd)/$(basename "$K")
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT INT TERM
export HOME="$T/home" KATANA_LOG="$T/agente.log" KATANA_MCP_LOG="$T/mcp.log" KATANA_UIOE_LOG="$T/uioe.log"; C="$HOME/.katana/connectors"; mkdir -p "$C" "$T/work"
unset KATANA_MCP_CONFIG KATANA_MCP_TRUST KATANA_MCP_TIMEOUT KATANA_CONFIRM KATANA_MCP_CONFIRM KATANA_UIOE KATANA_UIOE_WEB KATANA_KNOWLEDGE KATANA_MEM KATANA_MCP_STRICT
N=0; F=0
ok()   { N=$((N+1)); echo "ok   $1"; }
bad()  { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; echo "---- saida:"; printf '%s\n' "$2" | head -40; echo "----"; }
has()  { case $2 in *"$3"*) ok "$1";; *) bad "$1 (faltou: $3)" "$2";; esac; }
hasnt(){ case $2 in *"$3"*) bad "$1 (nao devia ter: $3)" "$2";; *) ok "$1";; esac; }
${CC:-cc} -O1 -w -o "$T/fake" "$HERE/uioefake.c" || { echo "nao compilou uioefake.c"; exit 2; }
cd "$T/work" || exit 2
pack() { "$K" uioe ask --pack "$1" 2>/dev/null; }
plan() { "$K" uioe plan "$1" --no-trace 2>&1; }
Y=$(date +%Y)
for m in 01 02 03 04 05 06 07 08 09 10 11 12; do echo "Acme|$Y-$m|100.50|BRL|$Y-$m-28"; echo "Beta Ltda|$Y-$m|10|BRL|$Y-$m-20"; done > "$T/sales.txt"
printf '{"mcpServers":{"sales-db":{"command":"%s","args":["%s","%s"]}}}\n' "$T/fake" "$T/sales.txt" "$T/calls.log" > "$HOME/.katana/mcp.json"
Q="qual foi o faturamento da Acme em $Y?"

########## a: sem cartao nada muda ##########
hasnt "a: sem cartao a pergunta nao vai a conector" "$(plan "$Q")" "findings"
has "a: connectors diz que nao ha cartao" "$("$K" uioe connectors 2>&1)" "no connector card installed"

########## b: cartao ##########
card() { cat > "$C/sales-db.conn" <<EOF
# vendas: leitura do banco de vendas
server: sales-db                      # o servidor MCP
domain: data
answers: fact, aggregate, schema
sensitive: $2
auto: $1
sends: ${3:-terms}
rate: ${4:-30/min, 500/day}
timeout: 2s
cache: 10min
date: updated_at
entities: customers.name
query revenue_by_customer(customer, period):
  tool: run_named        args: {"name": "revenue_by_customer", "customer": \$customer, "from": \$period.start, "to": \$period.end}
  returns: rows(customer, total, currency, updated_at)
  about: faturamento, receita, revenue
query orders_by_period(period):
  tool: ${5:-run_named}  args: {"name": "orders_by_period", "from": \$period.start, "to": \$period.end}
  about: pedidos, orders
query schema(words):
  tool: describe         args: {"match": \$words}
query entities(column):
  tool: run_named        args: {"name": "customers"}
EOF
}
card "schema, named" no
O=$("$K" uioe connector check 2>&1); has "b: check aceita o cartao" "$O" "ok: 4 queries"; has "b: check mostra a politica" "$O" "auto schema,named"
O=$("$K" uioe connector show sales-db 2>&1); has "b: show lista a consulta" "$O" "query revenue_by_customer(customer, period)"
printf 'server: x\ndomain: nope\nquery q(a):\n  args: {"z": $b}\n' > "$C/bad.conn"
O=$("$K" uioe connector check bad 2>&1); R=$?; has "b: check acusa dominio" "$O" 'unknown "domain:"'; has "b: check acusa ferramenta ausente" "$O" 'missing "tool:"'; has "b: check acusa variavel" "$O" '$b is not one'; [ $R = 1 ] && ok "b: check sai com 1" || bad "b: check sai com 1" "$R"
rm "$C/bad.conn"

########## c: consulta nomeada ##########
O=$(pack "$Q")
has "c: bloco Findings" "$O" "Findings:"
has "c: linha com fonte, consulta e data" "$O" "1. [90] sales-db revenue_by_customer(Acme, $Y): total 1206.00; currency BRL (database row, updated $Y-12-28)"
has "c: Next manda responder com a fonte" "$O" "Answer from the findings above, naming the source and its date"
hasnt "c: coluna nao declarada fica fora" "$O" "tok-000111222333"
O=$(pack "quantos pedidos tivemos em $Y?"); has "c: segunda consulta" "$O" "orders_by_period($Y): orders 24"; has "c: sem o campo de data, baixa confianca" "$O" "(guess) sales-db"
has "c: sem data diz undated" "$O" "undated"
O=$(pack "faturamento da beta ltda no ultimo trimestre"); has "c: nome vem da lista do servidor e periodo vira trimestre" "$O" "revenue_by_customer(Beta Ltda, "; has "c: rotulo de trimestre" "$O" "-Q"
O=$("$K" uioe connectors 2>&1); has "c: contador de uso" "$O" "/500 today"; hasnt "c: contador andou" "$O" "0/500 today"
has "c: sent no ask" "$("$K" uioe ask "$Q" 2>&1)" 'sent: run_named {"name": "revenue_by_customer", "customer": "Acme"'

########## d: argumento que falta, esquema e politica ##########
O=$(pack "qual o faturamento da Acme?"); has "d: sem periodo a consulta nao roda" "$O" "the request gives no period"; has "d: linhas do esquema" "$O" "table orders("; has "d: Next nomeia a ferramenta" "$O" "sales-db__run_named using the schema lines above"
: > "$T/calls.log"; card none no; O=$(pack "$Q")
has "d: auto none so sugere a ferramenta" "$O" "sales-db__run_named, then answer"; [ -s "$T/calls.log" ] && bad "d: auto none nao chama o servidor" "$(cat "$T/calls.log")" || ok "d: auto none nao chama o servidor"
card "schema, named" no none; : > "$T/calls.log"; O=$(pack "$Q"); has "d: sends none nao manda o nome" "$O" "sends: none"; hasnt "d: sends none: nada do pedido saiu" "$(cat "$T/calls.log")" "Acme"
card "schema, named" no terms "30/min, 500/day" write_row; : > "$T/calls.log"; O=$(pack "quantos pedidos tivemos em $Y?"); has "d: ferramenta que grava nunca e chamada" "$O" "not declared read-only"; hasnt "d: write_row nao chegou" "$(cat "$T/calls.log")" "write_row"
card "schema, named" no terms "30/min, 1/day"; rm -f "$C/sales-db.count"; echo "day $(date +%Y-%m-%d) 1
min 1 0" > "$C/sales-db.count"; O=$(pack "$Q"); has "d: limite diario vira linha de limites" "$O" "daily limit reached"
rm -f "$C/sales-db.count"

########## e: fonte sensivel: o traco nao leva as linhas ##########
card "schema, named" yes; rm -f "$T/uioe.log"; O=$(pack "$Q"); has "e: o bloco traz a linha" "$O" "1206.00"; hasnt "e: o traco nao" "$(cat "$T/uioe.log")" "1206.00"; has "e: o traco diz por que" "$(cat "$T/uioe.log")" "withheld"

########## f: memoria de resultados ##########
card "schema, named" no; : > "$T/calls.log"; printf '%s\n%s\n' "$Q" "$Q" | "$K" uioe session --no-trace > "$T/o" 2>&1
has "f: a segunda vez vem da memoria" "$(cat "$T/o")" "from the memory of this session"
n=$(grep -c '"arguments":{"name": "revenue_by_customer"' "$T/calls.log"); [ "$n" = 1 ] && ok "f: uma chamada so ao servidor" || bad "f: uma chamada so ao servidor" "$n
$(cat "$T/calls.log")"
mkdir -p "$T/src/.git"; printf 'int alpha_beta(void) { return 1; }\nint main(void) { return alpha_beta(); }\n' > "$T/src/a.c"
printf 'int main(void) { return 0; }\n' > "$T/src/b.c"; "$K" uioe ask "quem chama alpha_beta" --index --cwd "$T/src" --no-trace >/dev/null 2>&1
{ echo "quem chama alpha_beta"; echo "quem chama alpha_beta"; sleep 2; echo 'int later_caller(void) { return alpha_beta(); }' >> "$T/src/b.c"; echo ":edit $T/src/b.c"; echo "quem chama alpha_beta"; } | "$K" uioe session --cwd "$T/src" --no-trace > "$T/o" 2>&1
O=$(sed -n '/^--- request 2/,/^--- request 3/p' "$T/o"); has "f: consulta de codigo repetida vem da memoria" "$O" "from the memory of this session"; hasnt "f: antes da mudanca, sem o chamador novo" "$O" "later_caller"
has "f: arquivo mudado: a memoria nao responde pelo indice antigo" "$(sed -n '/^--- request 3/,$p' "$T/o")" "later_caller"

########## g: cartao de projeto ##########
mkdir -p "$T/pj/.katana/connectors" "$T/pj/.git"; mv "$C/sales-db.conn" "$T/pj/.katana/connectors/"; cd "$T/pj"; : > "$T/calls.log"
O=$(pack "$Q"); has "g: cartao de projeto sem confianca nao chama" "$O" "not trusted yet"; [ -s "$T/calls.log" ] && bad "g: nada saiu" "$(cat "$T/calls.log")" || ok "g: nada saiu"
"$K" uioe connector trust sales-db >/dev/null 2>&1; has "g: depois de trust responde" "$(pack "$Q")" "[90] sales-db"
echo "# mudou" >> .katana/connectors/sales-db.conn; has "g: mudou o arquivo, perde a confianca" "$(pack "$Q")" "not trusted yet"
rm -rf "$T/pj/.katana"; cd "$T/work"

########## h: caderno da sessao ##########
printf ':edit /tmp/x/alpha.c\n:run 2 make all\n:run 0 ls\no que foi feito ate agora?\n' > "$T/in"
O=$("$K" uioe session --pack --no-trace < "$T/in" 2>/dev/null); has "h: arquivos mudados" "$O" "files changed: /tmp/x/alpha.c"; has "h: comando que falhou" "$O" "command that failed (exit 2): make all"; has "h: pergunta entendida" "$O" "say what was done in this session"
O=$(pack "o que foi feito ate agora?"); has "h: sem nada feito nao ha bloco" "$O" "[no block]"; has "h: e diz por que" "$O" "no tool ran in this session yet"

########## i: notas de sessoes anteriores ##########
D="$HOME/.katana/knowledge/work"; mkdir -p "$D"
printf '# parser\n\nProject: %s\nDate: 2026-11-02\nSession: x\nEpisodes: 1\n\n## Episode 1\n**Request**\n> trocar o parser de datas do importador\n\n**Outcome**\n> o parser de datas passou a aceitar o formato ISO\n' "$T/work" > "$D/2026-11-02-parser-aaaa.md"
O=$(pack "o que decidimos sobre o parser de datas do importador?"); has "i: nota de sessao anterior" "$O" "earlier session 2026-11-02 (project work): asked"; has "i: com o desfecho" "$O" "formato ISO"; has "i: marcada como palpite" "$O" "(guess) earlier session"
O=$(pack "o que decidimos sobre a cor da parede?"); hasnt "i: nota sem relacao nao entra" "$O" "parser de datas"
O=$(pack "onde paramos?"); has "i: retomar traz a nota mais nova do projeto" "$O" "earlier session 2026-11-02"

########## j: skill instalada ##########
mkdir -p "$HOME/.katana/skills/passport-renewal"; printf -- '---\nname: passport-renewal\ndescription: renovar passaporte, documentos e agendamento\n---\npassos\n' > "$HOME/.katana/skills/passport-renewal/SKILL.md"
O=$(pack "como faco para renovar o passaporte?"); has "j: skill que casa" "$O" "installed skill passport-renewal"; has "j: Next carrega a skill" "$O" "Call Skill with skill=passport-renewal"
O=$(pack "como faco para trocar o pneu do carro?"); hasnt "j: skill sem relacao nao entra" "$O" "passport-renewal"

########## k: segredo digitado nao vai para o traco ##########
rm -f "$T/uioe.log"; "$K" uioe ask "o login do painel e ana@example.com senha: Xy@12z, veja a funcao abre_painel" >/dev/null 2>&1
has "k: o traco existe" "$(cat "$T/uioe.log")" "abre_painel"; hasnt "k: sem a senha" "$(cat "$T/uioe.log")" "Xy@12z"
rm -f "$T/uioe.log"; "$K" uioe ask "ana@example.com Zq@778x" >/dev/null 2>&1; hasnt "k: senha logo depois do e-mail" "$(cat "$T/uioe.log")" "Zq@778x"

echo "$N testes, $F falhas"
[ "$F" = 0 ]
