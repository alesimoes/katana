#!/bin/sh
# Testa, sem modelo de linguagem, a busca em documentos do UIOE (src/uioe/conn_docs.c, plano N4): uma pasta pequena de documentos
# (markdown, texto, reStructuredText, HTML), perguntas com resposta conhecida e a conferencia de que o bloco `[katana: context ...]`
# traz o trecho certo, a fonte certa (arquivo:linha) e a secao, e de que a linha citada existe literalmente no arquivo.
# Parte 1, so palavras (KATANA_EMBED=0). Parte 2, palavras e vetores, com sinonimos e parafrase: so roda se houver o modelo de
# embeddings (embeddinggemma-2, na CPU; KATANA_MODELS aponta a pasta dos modelos); sem ele a parte 2 e pulada e o teste diz isso.
# Uso: sh tools/tooltest/docs.sh ./katana
HERE=$(cd "$(dirname "$0")" && pwd)
K=${1:?usage: docs.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
MODELS=${KATANA_MODELS:-$(dirname "$K")/models}
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
T=$(cd "$T" && pwd -P)
export HOME="$T/home"; mkdir -p "$HOME"
export KATANA_UIOE_DET=1 KATANA_UIOE_LOG=0
unset KATANA_UIOE KATANA_UIOE_LIMITS KATANA_DOCS_COS KATANA_DOCS_EMBED_MS
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
no() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
# a linha citada (arquivo:linha do primeiro achado) contem o texto esperado no arquivo de verdade
cites() { N=$((N+1)); loc=$(printf '%s\n' "$3" | sed -n 's/^1\. \[[0-9]*\] \([^ ]*\) .*/\1/p' | head -1); f=${loc%:*}; l=${loc##*:}
    if [ -n "$loc" ] && [ -f "$D/$f" ] && sed -n "${l}p" "$D/$f" | grep -qF "$2"; then echo "ok   $1 ($loc)"; else F=$((F+1)); echo "FAIL $1"; echo "  a linha $loc nao tem: $2"; echo "  obtido: $3"; fi; }
ask() { ( cd "$D" && "$K" uioe ask --pack "$1" --no-trace 2>/dev/null ); }

D=$T/docs; mkdir -p "$D/policies" "$D/guides" "$D/notes"
cat > "$D/policies/refunds.md" <<'EOF'
# Billing policy

## Refunds

Customers on the annual plan can ask for their money back within 30 days of the purchase date.
After that window, the remaining months are converted into account credit.

## Invoices

Invoices are emailed on the first business day of each month.
Late payments get a reminder after seven days.
EOF
cat > "$D/guides/backup.txt" <<'EOF'
Backup guide

The nightly backup job copies the database to the cold storage bucket at 02:00 UTC.
Each copy is kept for 90 days and then deleted automatically.

To restore, open a ticket with the operations team and give the date of the copy.
EOF
cat > "$D/guides/onboarding.html" <<'EOF'
<html><head><title>Onboarding</title><style>p { color: red; }</style></head>
<body>
<h1>First week</h1>
<p>New employees receive their laptop from the IT desk on the first Monday.</p>
<p>The security training must be completed before the end of the second week.</p>
</body></html>
EOF
cat > "$D/notes/travel.rst" <<'EOF'
Travel expenses
===============

Hotel nights are reimbursed up to 180 euros per night in capital cities.
Train tickets in second class are always allowed; flights need approval from the manager.
EOF
cat > "$D/notes/garden.md" <<'EOF'
# Garden

The tomatoes are watered every morning in summer.
EOF
printf 'backup password: hunter2hunter2\nthe backup copy key is kept here\n' > "$D/notes/secrets.md"

# ---------------- parte 1: so palavras ----------------
export KATANA_EMBED=0
o=$( (cd "$D" && "$K" uioe plan "how long is a backup copy kept?" --no-trace 2>/dev/null) )
has "palavras: pasta de documentos vira o tipo docs" "kind docs (R92" "$o"
o=$(ask "how long is a backup copy kept?")
has "palavras: bloco injetado" "[katana: context for this request," "$o"
has "palavras: o trecho e a fonte" "guides/backup.txt:4 passage under \"Backup guide\" (lines 3-4)" "$o"
has "palavras: o texto do trecho" "Each copy is kept for 90 days and then deleted automatically." "$o"
cites "palavras: a linha citada existe no arquivo" "kept for 90 days" "$o"
no "palavras: arquivo de segredo nunca e lido" "hunter2" "$o"
no "palavras: arquivo de segredo nunca e citado" "secrets.md" "$o"
o=$(ask "how many days does a customer on the annual plan have to ask for the money back?")
has "palavras: secao aninhada de markdown" "policies/refunds.md:5 passage under \"Billing policy > Refunds\"" "$o"
cites "palavras: linha do reembolso" "within 30 days" "$o"
o=$(ask "who gives the laptop to new employees?")
has "palavras: HTML, titulo e cabecalho" "guides/onboarding.html:4 passage under \"Onboarding > First week\"" "$o"
has "palavras: HTML sem marcas no texto" "passage under \"Onboarding > First week\" (lines 4-5): New employees receive their laptop" "$o"
cites "palavras: a linha do HTML tem o trecho literal" "New employees receive their laptop from the IT desk" "$o"
o=$(ask "what is the hotel limit per night?")
has "palavras: titulo sublinhado de rst" "notes/travel.rst:4 passage under \"Travel expenses\"" "$o"
o=$(ask "who approves flights for travel?")
has "palavras: o pedaco inteiro (vizinhos) no texto" "flights need approval from the manager" "$o"
o=$(ask "when are the lodging costs paid back?")
no "palavras: parafrase sem palavra em comum nao acha (sem vetores)" "travel.rst" "$o"
mkdir -p "$T/proj"; printf 'all:\n\tcc main.c\n' > "$T/proj/Makefile"; printf 'int main(void) { return 0; }\n' > "$T/proj/main.c"; printf '# Notes\n\nThe backup copy is kept for 90 days.\n' > "$T/proj/README.md"
o=$( (cd "$T/proj" && "$K" uioe plan "how long is a backup copy kept?" --no-trace 2>/dev/null) )
no "palavras: projeto de codigo nao vira o tipo docs" "kind docs" "$o"

# ---------------- PDF e arquivos de escritorio: busca, Read e a fachada no Find ----------------
export KATANA_EMBED=0
if command -v python3 >/dev/null 2>&1; then
    D=$T/office; mkdir -p "$D"
    python3 -I "$HERE/mkdocs.py" "$D"
    o=$(ask "how long may visitors park in the north garage?")
    has "docx: trecho e secao" "parking.docx:3 passage under \"Parking policy\"" "$o"
    has "docx: texto com entidade" "three hours & must register" "$o"
    o=$(ask "where is the assembly point of the fire safety manual?")
    has "pdf: trecho e pagina" "safety.pdf:" "$o"
    has "pdf: palavras separadas por ajuste do TJ" "assembly point is the fountain" "$o"
    o=$(ask "who approved the forklift purchase?")
    has "pptx: trecho e slide" "passage under \"Slide 2\"" "$o"
    o=$(ask "which value is listed for the parking badge and the cafeteria voucher?")
    has "xlsx: linha da planilha" "Parking badge | 45" "$o"
    o=$(ask "is photography forbidden inside the laboratory?")
    has "odt: trecho e titulo" "visitors.odt:" "$o"
    r=$( (cd "$D" && "$K" tool Read '{"file_path":"parking.docx"}' 2>/dev/null) )
    has "Read: docx numerado" "# Parking policy" "$r"
    has "Read: tabela do docx" "B12 | Finance team" "$r"
    r=$( (cd "$D" && "$K" tool Read '{"file_path":"safety.pdf","pages":"2"}' 2>/dev/null) )
    has "Read: pagina 2 do PDF" "Extinguishers are inspected" "$r"
    no "Read: so a pagina pedida" "assembly point" "$r"
    r=$( (cd "$D" && "$K" tool Find '{"query":"forklift purchase"}' 2>/dev/null) )
    has "fachada: o Find em pasta de documentos traz o trecho e a fonte" "plan.pptx:" "$r"
    has "fachada: o texto do trecho" "approved by the board" "$r"
else
    echo "skip PDF e escritorio (python3 ausente)"
fi

# ---------------- parte 2: palavras e vetores ----------------
if [ -f "$MODELS/embeddinggemma-2/embeddinggemma-2-q8_0.gguf" ] || [ -f "$MODELS/embeddinggemma-2/embeddinggemma-2-f32.gguf" ]; then
    export KATANA_EMBED=1 KATANA_MODELS="$MODELS"
    D=$T/docs
    o=$(ask "What is the cap on lodging costs per evening?")
    has "vetores: parafrase (lodging = hotel)" "notes/travel.rst:4 passage under \"Travel expenses\"" "$o"
    cites "vetores: linha do hotel" "180 euros per night" "$o"
    o=$(ask "when are the lodging costs paid back?")
    has "vetores: parafrase sem palavra em comum" "notes/travel.rst:4" "$o"
    o=$(ask "when do new hires get their computer?")
    has "vetores: sinonimos (new hires, computer)" "guides/onboarding.html:4" "$o"
    o=$(ask "can I get a refund on the yearly subscription?")
    has "vetores: reembolso anual" "policies/refunds.md:5 passage under \"Billing policy > Refunds\"" "$o"
    o=$(ask "quanto tempo dura uma copia de seguranca?")
    has "vetores: pergunta em portugues" "guides/backup.txt:3 passage under \"Backup guide\" (lines 3-4)" "$o"
    has "vetores: o trecho traz a resposta" "Each copy is kept for 90 days" "$o"
    no "vetores: segredo continua fora" "hunter2" "$o"
else
    echo "skip parte 2 (vetores): sem o modelo de embeddings em $MODELS/embeddinggemma-2"
fi
echo "$((N-F))/$N ok"
[ "$F" = 0 ]
