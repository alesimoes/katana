#!/bin/sh
# Testes da interpretacao e classificacao do UIOE (docs/uioe.md 3.4.1): um caso por tipo de pedido em portugues que ia para o lugar errado, mais os que nao podem
# mudar. So `katana uioe plan`: sem modelo e sem rede. As frases sao parafrases neutras. Uso: sh tools/tooltest/uioe_class.sh /caminho/do/katana
K=$1
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
K=$(cd "$(dirname "$K")" && pwd)/$(basename "$K")
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT INT TERM
export HOME="$T/home" KATANA_UIOE_LOG=0; unset KATANA_UIOE_WEB KATANA_UIOE_FRESH KATANA_WEB
mkdir -p "$HOME" "$T/proj/.git" "$T/vazio"; printf 'int soma_total(int a) { return a; }\n' > "$T/proj/soma.c"
N=0; F=0
ok()  { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FAIL $1"; printf '%s\n' "$2" | head -14; echo "----"; }
# t PASTA "pedido" regra-esperada [texto que nao pode aparecer]
t() {
  o=$("$K" uioe plan "$2" --cwd "$1" --no-trace 2>&1); q=$(printf '%s' "$2" | tr '\n' ' ' | cut -c1-70)
  if printf '%s' "$o" | grep -Eq "$3"; then if [ -n "$4" ] && printf '%s' "$o" | grep -Eq "$4"; then bad "$q (nao devia ter: $4)" "$o"; else ok "$q"; fi; else bad "$q (faltou: $3)" "$o"; fi
}
W='web\.(search|fetch)'
NADA='retrieve[ =]+0'

echo "# imagem, desenho e musica a criar: nada a procurar"
t "$T/proj" "Crie a imagem de um barco antigo em estilo realista" "$NADA" "$W"
t "$HOME" "gere uma foto realista dessa sala mantendo as cores" "$NADA" "$W"
t "$HOME" "desenhe um personagem de jogo com esse chapeu" "$NADA" "$W"
t "$HOME" "crie uma musica calma de piano" "$NADA" "$W"
t "$HOME" "@image(/tmp/x/foto.png) ponha um chapeu de palha no gato da foto" "$NADA" "foto\.png"
t "$HOME" '@image("/tmp/x/foto (2).png") ponha um chapeu de palha no gato da foto' "$NADA" "foto \(2|\.png"
t "$HOME" "[image foto.png] ponha um chapeu de palha no gato da foto" "$NADA" "foto\.png"
t "$HOME" "essa imagem saiu igual a anterior, faca em aquarela" "$NADA" "$W"
echo "# mas a funcao que gera imagem e codigo"
t "$T/proj" "crie uma funcao que gera a imagem de capa em soma.c" "domain[ =]+code"

echo "# fala sobre a propria conversa: nunca web, nunca busca"
t "$HOME" "voce travou ai?" "$NADA" "$W"
t "$HOME" "voce entrou em loop outra vez" "$NADA" "$W"
t "$HOME" "voce fica relendo o mesmo arquivo" "$NADA" "$W"
t "$HOME" "tente de novo" "$NADA" "$W"
t "$HOME" "qual ferramenta voce usou nessa tarefa?" "$NADA" "$W"
t "$HOME" "voce disse que estava pronto e nao fez a segunda parte" "$NADA" "$W"
echo "# andamento e retomada: o caderno da sessao e as notas"
t "$HOME" "faca um resumo do que ja foi feito e do que falta" "session\.facts" "$W"
t "$HOME" "mostre o comando que voce esta tentando executar" "session\.facts" "$W"
t "$HOME" "o que ficou faltando?" "session\.facts" "$W"
t "$HOME" "onde paramos?" "history\.search" "$W"

echo "# palavras parecidas com pista"
t "$HOME" "essa combinacao de cores fica boa na parede?" "kind[ =]+none" "history"
t "$HOME" "o programa ja esta instalado, a conta tambem" "kind[ =]+none" "howto"
t "$HOME" "manda isso para o meu iPhone pelo WhatsApp" "kind[ =]+" "symbol"
t "$HOME" "publiquei no GitHub e no YouTube" "kind[ =]+" "symbol"
t "$HOME" "4b3rt0 aB3r 9 t3xt0" "kind[ =]+" "symbol"
t "$HOME" "lembre-se disso: o portao abre as 8" "$NADA" "history\.search"

echo "# acao a executar, nao pergunta de codigo"
t "$HOME" "preciso baixar o jogo de corrida para rodar no meu notebook" "$NADA" "code\."
t "$HOME" "qual comando eu preciso executar?" "$NADA" "code\."
t "$HOME" "compile e envie ao meu tablet" "kind[ =]+" "kind[ =]+flow"
t "$HOME" "como faco para renovar o passaporte?" "$NADA" "code\."
echo "# baixar ou converter midia: a pagina do endereco nao responde"
t "$HOME" "extraia o som deste video em mp3 https://www.youtube.com/watch?v=abc123" "$NADA" "$W"
t "$HOME" "baixe 3 musicas de jazz para a pasta sons" "$NADA" "$W"

echo "# pasta pessoal: nao e projeto, nada de varrer antes do modelo"
t "$HOME" "onde fica a funcao soma_total?" "$NADA"
echo "# o pedido dentro do envelope de uma conversa retomada"
t "$HOME" "Contexto da conversa anterior:
Voce: onde fica a funcao soma_total?
Katana: em soma.c

Nova mensagem: voce travou ai?" "$NADA" "soma_total"
LONGO=$(i=0; while [ $i -lt 60 ]; do printf 'Voce: linha antiga de conversa numero %s sobre outro assunto\n' $i; i=$((i+1)); done)
t "$T/proj" "Contexto da conversa anterior:
$LONGO

Nova mensagem: quem chama soma_total?" "soma_total" "antiga"
echo "# link markdown e URL"
t "$HOME" "veja [a loja](https://www.example.com/a) e resuma" "url" "folder"

echo "# nao podem mudar"
t "$T/proj" "quem chama soma_total?" "kind[ =]+usage"
t "$T/proj" "onde fica a funcao soma_total?" "retrieve[ =]+1"
t "$T/proj" "como o cliente envia a mensagem para o servidor?" "kind[ =]+flow"
t "$T/proj" "como instalo o projeto?" "kind[ =]+howto"
t "$HOME" "qual o preco do dolar hoje?" "kind[ =]+web"
t "$HOME" "vai chover amanha em Recife?" "kind[ =]+web"
t "$HOME" "resuma https://example.com/noticia.html" "web\.fetch"
t "$HOME" "pesquise na internet quem ganhou a corrida" "kind[ =]+web"
t "$HOME" "o que combinamos sobre o prazo da entrega?" "kind[ =]+history"
t "$HOME" "bom dia" "$NADA"

echo "$N testes, $F falhas"
[ "$F" = 0 ]
