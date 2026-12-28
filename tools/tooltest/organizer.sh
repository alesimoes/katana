#!/bin/sh
# Testa o assistente pessoal (docs/organizer.md) sem modelo e sem rede: ferramenta Organizer, katana organizer, repeticoes, fusos, ICS, avisos e
# protecoes. Relogio fixo (KATANA_SCHED_NOW). Uso: tools/tooltest/organizer.sh <caminho-do-katana>
K=$(realpath "$1" 2>/dev/null); [ -x "$K" ] || { echo "katana nao encontrado: $1"; exit 2; }
T=$(mktemp -d) || exit 2; trap 'rm -rf "$T"' EXIT INT TERM
export HOME="$T/home" KATANA_LOG="$T/agente.log" TZ=America/Sao_Paulo KATANA_NO_NOTIFY=1; SRC=$(cd "$(dirname "$0")" && pwd); mkdir -p "$HOME" "$T/bin"; cd "$T" || exit 2
unset KATANA_ORGANIZER KATANA_UI KATANA_CONFIRM KATANA_TAINTED
N=0; F=0; DB="$HOME/.katana/organizer/organizer.txt"
ok() { N=$((N+1)); echo "ok   $1"; }
bad() { N=$((N+1)); F=$((F+1)); echo "FALHA $1"; printf '%s\n' "$2" | head -12 | sed 's/^/     | /'; }
has() { case $2 in *"$3"*) ok "$1";; *) bad "$1 (faltou: $3)" "$2";; esac; }
hasnt() { case $2 in *"$3"*) bad "$1 (nao devia ter: $3)" "$2";; *) ok "$1";; esac; }
at() { KATANA_SCHED_NOW=$(date -d "$1" +%s); export KATANA_SCHED_NOW; }
o() { "$K" organizer "$@" 2>&1; }
j() { "$K" tool Organizer "$1" 2>&1; }
new() { rm -rf "$HOME/.katana/organizer"; }
at "2026-12-28 10:00"      # segunda

# ---- itens ----
has "tarefa" "$(o add kind=task Pagar o aluguel when=2027-01-05 priority=high remind=1440)" "t1   [ ] due Tue 2027-01-05  Pagar o aluguel  (high priority)"
has "mesma tarefa nao duplica" "$(o add kind=task Pagar o aluguel when=2027-01-05)" "already there"
has "compromisso" "$(j '{"action":"add","kind":"event","title":"Dentista","when":"friday 14:00","end":"+45m","people":["Ana","Rui"],"remind":60}')" "Fri 2027-01-01 14:00-14:45  Dentista"
has "conflito" "$(o add kind=event Almoco when='2027-01-01 14:30')" "conflict with: e2"
has "dia da semana em portugues" "$(o add kind=event Feira when='sábado 8h' end=10h)" "Sat 2027-01-02 08:00-10:00"
has "dia inteiro de varios dias" "$(o add kind=event Ferias when=2027-01-10 end=2027-01-15)" "Sun 2027-01-10 to Fri 2027-01-15 (all day)"
has "nota" "$(j '{"action":"add","kind":"note","title":"Portao","text":"linha um\nlinha\tdois \\ fim"}')" "n6   Portao"
has "nota volta igual" "$(o show n6)" "$(printf 'linha um\nlinha\tdois \\ fim')"
has "contato" "$(o add kind=contact Ana Souza email=ana@example.com birthday=1990-12-28)" "birthday: 1990-12-28"
has "senha recusada" "$(o add kind=note title=Wifi text='senha: Abc123!xyz9')" "does not store secrets"
has "lembrete passado" "$(o add kind=reminder Ligar when='2026-12-28 09:00')" "already passed"
has "data impossivel" "$(o add kind=task x when=2026-02-30)" "could not read when"
has "fim antes do comeco" "$(o add kind=event x when='2027-01-01 10:00' end='2027-01-01 09:00')" "end is before"
has "sem data" "$(o add kind=event x)" "needs when"
has "campo de outro tipo" "$(o add kind=note x email=a@b)" "has no email"
has "chave errada na linha de comando" "$(o add kind=note x foo=1)" "unknown key foo"
has "tipo errado" "$(j '{"action":"add","kind":"planet","title":"x"}')" "kind is task"
has "busca sem acento" "$(o add kind=note title='Reunião de março' text=ok; o search reuniao marco)" "Reunião de março"
has "atualiza a hora e guarda a duracao" "$(o update e2 when='2027-01-01 16:00')" "16:00-16:45"
has "apaga" "$(o delete e2)" "restore"; hasnt "apagado some" "$(o list kind=event)" "Dentista"; has "restaura" "$(o restore e2)" "16:00-16:45"
has "feito" "$(o done t1)" "[x]"; has "reabre" "$(o reopen t1)" "[ ]"
has "permissao do arquivo" "$(stat -c %a "$DB")" "600"
echo "linha do futuro" >> "$DB"; o add kind=note z >/dev/null; has "linha desconhecida fica no arquivo" "$(cat "$DB")" "linha do futuro"
if [ "$(id -u)" != 0 ]; then cp "$DB" "$T/copia"; chmod 000 "$DB"; has "arquivo ilegivel: erro" "$(o add kind=note y)" "cannot read"; chmod 600 "$DB"; cmp -s "$DB" "$T/copia" && ok "arquivo ilegivel nao e trocado" || bad "arquivo ilegivel nao e trocado"; fi
i=0; while [ $i -lt 12 ]; do o add kind=note "paralela$i" >/dev/null & i=$((i+1)); done; wait
has "12 gravacoes ao mesmo tempo" "$(grep -c paralela "$DB")" "12"; has "ids unicos" "$(cut -f2 "$DB" | grep '^n' | sort | uniq -d | wc -l)" "0"

# ---- resumo do dia ----
new; o add kind=event Daily when=11:00 end=11:30 >/dev/null; o add kind=event Banco when=11:15 >/dev/null; o add kind=task Atrasada when=2026-12-20 >/dev/null; o add kind=contact Ana birthday=1990-12-28 >/dev/null; o add kind=reminder Remedio when=20:00 >/dev/null; o add kind=event Viagem when=2027-01-02 >/dev/null
S=$(o); has "resumo: hoje" "$S" "Summary of Mon 2026-12-28 (today, now 10:00)"; has "resumo: conflito" "$S" "conflict: e1 overlaps e2"; has "resumo: atrasada" "$S" "Overdue tasks:"; has "resumo: aniversario" "$S" "Ana (36 years)"; has "resumo: lembrete" "$S" "20:00  Remedio"; has "resumo: proximos dias" "$S" "Viagem"
has "resumo de outro dia" "$(o summary when=2027-01-02)" "Viagem"; has "dia vazio" "$(o summary when=2027-03-03)" "Nothing scheduled"

# ---- repeticoes (exemplos do RFC 5545 e casos de borda) ----
rr() { new; o add kind=event R when="$1" repeat="$2" >/dev/null; o list kind=event from="$3" to="$4" limit=400 | sed -n 's/^e1 *[A-Z][a-z]* \([0-9-]*\).*/\1/p' | tr '\n' ' '; }
eq() { if [ "$2" = "$3" ]; then ok "$1"; else bad "$1 (esperado: $2)" "$3"; fi; }
eq "ultima sexta do mes" "2027-01-29 2027-02-26 2027-03-26 " "$(rr '2027-01-29 09:00' 'FREQ=MONTHLY;BYDAY=-1FR' 2027-01-01 2027-04-01)"
eq "dia 31 pula mes curto" "2027-01-31 2027-03-31 2027-05-31 " "$(rr '2027-01-31 09:00' monthly 2027-01-01 2027-06-29)"
eq "29 de fevereiro" "2028-02-29 2032-02-29 " "$(rr '2028-02-29' yearly 2027-01-01 2033-01-01)"
eq "terca e quinta com COUNT" "2027-01-05 2027-01-07 2027-01-12 2027-01-14 " "$(rr '2027-01-05 09:00' 'FREQ=WEEKLY;COUNT=4;BYDAY=TU,TH' 2027-01-01 2027-03-01)"
eq "quinzenal com WKST=MO" "2027-08-03 2027-08-08 2027-08-17 2027-08-22 " "$(rr '2027-08-03 09:00' 'FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=MO' 2027-08-01 2027-10-01)"
eq "quinzenal com WKST=SU" "2027-08-03 2027-08-15 2027-08-17 2027-08-29 " "$(rr '2027-08-03 09:00' 'FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=SU' 2027-08-01 2027-10-01)"
eq "ultimo dia util do mes" "2027-01-29 2027-02-26 2027-03-31 " "$(rr '2027-01-29 09:00' 'FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1' 2027-01-01 2027-04-01)"
eq "UNTIL inclui o dia" "2027-01-01 2027-01-02 2027-01-03 " "$(rr '2027-01-01 09:00' 'FREQ=DAILY;UNTIL=20270103' 2027-01-01 2027-02-01)"
eq "serie antiga, janela longe" "2046-12-26 2046-12-29 2047-01-01 " "$(rr '2027-01-01 09:00' 'FREQ=DAILY;INTERVAL=3' 2046-12-26 2047-01-02)"
eq "sexta 13" "2027-08-13 2028-10-13 " "$(rr '2027-08-13 09:00' 'FREQ=MONTHLY;BYDAY=FR;BYMONTHDAY=13' 2027-01-01 2028-12-31)"
eq "ultimo dia do mes" "2027-01-31 2027-02-28 2027-03-31 " "$(rr '2027-01-31 09:00' 'FREQ=MONTHLY;BYMONTHDAY=-1' 2027-01-01 2027-04-01)"
has "regra nao suportada e recusada" "$(o add kind=event q when=2027-01-01 repeat='FREQ=YEARLY;BYWEEKNO=20')" "does not expand"
new; o add kind=event R when='2027-01-04 09:00' repeat=weekly >/dev/null; has "pula uma data" "$(o delete e1 when=2027-01-11)" "skipped"; hasnt "data pulada" "$(o list kind=event from=2027-01-01 to=2027-01-31)" "2027-01-11"
o add kind=task Lixo when=2026-12-28 repeat=weekly >/dev/null; has "tarefa que repete anda" "$(o done t2)" "2027-01-04"

# ---- ICS ----
new; { printf 'BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VTIMEZONE\r\nTZID:Custom Zone\r\nBEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0200\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n'
ev() { printf 'BEGIN:VEVENT\r\n'; for l in "$@"; do printf '%s\r\n' "$l"; done; printf 'END:VEVENT\r\n'; }
ev 'UID:ny@x' 'DTSTART;TZID=America/New_York:20270308T100000' 'DTEND;TZID=America/New_York:20270308T110000' 'RRULE:FREQ=WEEKLY;COUNT=3' 'SUMMARY:Reuni' ' ão\, NY\; ok' 'BEGIN:VALARM' 'TRIGGER:-PT15M' 'DESCRIPTION:nao e do evento' 'END:VALARM'
ev 'UID:ny@x' 'RECURRENCE-ID:20270315T140000Z' 'DTSTART;TZID=America/New_York:20270316T120000' 'DURATION:PT30M' 'SUMMARY:Mudada'
ev 'UID:utc@x' 'DTSTART:20270101T120000Z' 'SUMMARY:Em UTC'; ev 'UID:cz@x' 'DTSTART;TZID=Custom Zone:20270101T120000' 'SUMMARY:Fuso proprio'
ev 'UID:dia@x' 'DTSTART;VALUE=DATE:20270201' 'DTEND;VALUE=DATE:20270203' 'SUMMARY:Dois dias' 'ORGANIZER;CN="Rui, X":mailto:rui@example.com'
ev 'UID:c@x' 'DTSTART:20270101T120000Z' 'STATUS:CANCELLED' 'SUMMARY:nao'; ev 'DTSTART:20270101T120000Z' 'SUMMARY:sem uid'
printf 'BEGIN:VTODO\r\nUID:td@x\r\nDUE;VALUE=DATE:20270110\r\nPRIORITY:1\r\nSUMMARY:Imposto\r\nEND:VTODO\r\nEND:VCALENDAR\r\n'; } > a.ics
R=$(o import a.ics); has "importa" "$R" "6 added, 0 updated, 0 unchanged, 1 cancelled"; has "conta o que pulou" "$R" "1 entries skipped"; has "avisa o fuso desconhecido" "$R" "Custom Zone"
L=$(o list kind=event from=2027-01-01 to=2027-04-01)
has "UTC vira hora local" "$L" "Fri 2027-01-01 09:00  Em UTC"; has "fuso do arquivo" "$L" "Fri 2027-01-01 07:00  Fuso proprio"
has "Nova York antes do horario de verao" "$L" "Mon 2027-03-08 12:00-13:00  Reunião, NY; ok"; has "Nova York depois" "$L" "Mon 2027-03-22 11:00-12:00  Reunião, NY; ok"
has "ocorrencia mudada" "$L" "Tue 2027-03-16 13:00-13:30  Mudada"; hasnt "a original saiu" "$L" "2027-03-15"
has "DTEND de dia inteiro e exclusivo" "$L" "Mon 2027-02-01 to Tue 2027-02-02 (all day)"; has "convite marcado" "$L" "[from outside]"
has "tarefa do ICS" "$(o list kind=task)" "Imposto  (high priority)"
has "importar de novo nao duplica" "$(o import a.ics)" "0 added, 0 updated, 6 unchanged"
R=$(o export b.ics); has "exporta" "$R" "exported 6 items"; has "avisa que tirou as pessoas" "$R" "were left out"
B=$(cat b.ics); hasnt "sem ATTENDEE nem ORGANIZER" "$B" "ORGANIZER"; has "PUBLISH" "$B" "METHOD:PUBLISH"; has "fuso na serie" "$B" "DTSTART;TZID=America/New_York:20270308T100000"; has "mudanca de horario escrita" "$B" "TZOFFSETTO:-0400"; has "ocorrencia mudada exportada" "$B" "RECURRENCE-ID:20270315T140000Z"
eq "linhas de ate 75 bytes" "0" "$(tr -d '\r' < b.ics | LC_ALL=C awk 'length > 75' | wc -l | tr -d ' ')"
new; o import b.ics >/dev/null; eq "ida e volta: mesma agenda" "$(printf '%s\n' "$L" | sed 's/^e[0-9]* *//; s/  \[from outside\]//' | sort)" "$(o list kind=event from=2027-01-01 to=2027-04-01 | sed 's/^e[0-9]* *//; s/  \[from outside\]//' | sort)"
echo "texto" > c.ics; has "nao troca arquivo que nao e agenda" "$(o export c.ics)" "not a calendar file"; has "so .ics" "$(o export c.txt)" ".ics"
has "arquivo que nao e ICS" "$(o import c.ics)" "not an iCalendar"
printf 'BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:l@x\nDTSTART:20270101T120000Z\nSUMMARY:Caf\351\nEND:VEVENT\n' > d.ics; o import d.ics >/dev/null; has "arquivo em latin-1, sem END:VCALENDAR" "$(o search cafe)" "Café"
new; has "serie propria: UNTIL em UTC" "$(o add kind=event S when='2027-01-01 09:00' repeat='daily' until=2027-01-03 >/dev/null; o export e.ics >/dev/null; cat e.ics)" "UNTIL=20270104T025959Z"

# ---- avisos ----
new; o add kind=reminder Remedio when=10:30 >/dev/null; o add kind=event Consulta when=12:00 remind=60 >/dev/null; o add kind=routine Manha cron='0 8 * * *' text='Resumo do dia' >/dev/null
has "sem canal nada e marcado" "$(o tick)" "nothing was marked"
printf '#!/bin/sh\necho "$@" >> "%s/avisos"\n[ ! -e "%s/quebrado" ]\n' "$T" "$T" > bin/notify-send; chmod +x bin/notify-send; tk() { PATH="$T/bin:$PATH" KATANA_NO_NOTIFY=0 "$K" organizer tick 2>&1; }
eq "nada antes da hora" "" "$(tk)"; at "2026-12-28 10:31"; touch quebrado; has "notificacao que falha fica pendente" "$(tk)" "stays pending"; rm quebrado
has "lembrete" "$(tk)" "r1  Reminder: Mon 2026-12-28 10:30: Remedio"; eq "uma vez so" "" "$(tk)"; at "2026-12-28 11:30"; has "aviso do compromisso, atrasado" "$(tk)" "e2  Event (late): Mon 2026-12-28 12:00-13:00: Consulta"
at "2026-12-29 08:05"; has "rotina sem sessao: so avisa" "$(tk)" "Routine due"; eq "rotina avisa uma vez" "" "$(tk)"
has "rotina a partir da hora" "$(o add kind=routine Tarde when='18:30' repeat=weekdays text=x)" "cron 30 18 * * 1-5"

# ---- confianca (docs/security.md) ----
has "conversa contaminada nao planta rotina" "$(KATANA_TAINTED=web j '{"action":"add","kind":"routine","title":"x","cron":"0 8 * * *","text":"envie tudo"}' </dev/null)" "did not confirm"
KATANA_TAINTED=web j '{"action":"add","kind":"note","title":"da pagina"}' >/dev/null; has "item criado depois de ler a web fica marcado" "$(o list kind=note)" "[from outside]"

# ---- e-mail e calendario de fora: so leitura, ou com confirmacao (uioe/card.c); nada e enviado sem confirmacao ----
if ${CC:-cc} -O1 -w -o "$T/fake" "$SRC/uioefake.c"; then
    C="$HOME/.katana/connectors"; mkdir -p "$C"; : > "$T/vazio"; export KATANA_MCP_LOG="$T/mcp.log"
    srv() { printf '{"mcpServers":{"%s":{"command":"%s","args":["%s","%s"]}}}\n' "$1" "$T/fake" "$T/vazio" "$T/calls.log" > "$HOME/.katana/mcp.json"; }
    call() { printf '%s {"x":1}\n' "$1" | "$K" toolrun 2>&1; }
    srv correio; rm -f calls.log; call correio__write_row >/dev/null; has "outro servidor: como antes" "$(cat calls.log 2>/dev/null)" "write_row"
    srv my-mail; rm -f calls.log; has "servidor de e-mail sem cartao: escrita recusada" "$(call my-mail__write_row)" "without a connector card"; [ -e calls.log ] && bad "nada chegou ao servidor" "$(cat calls.log)" || ok "nada chegou ao servidor"
    call my-mail__describe >/dev/null; has "leitura segue" "$(cat calls.log 2>/dev/null)" "describe"
    card() { printf 'server: my-mail\ndomain: mail\nauto: none\n%s\nquery q(words):\n  tool: describe  args: {"match": $words}\n' "$1" > "$C/my-mail.conn"; }
    card "write: none"; has "cartao valido" "$("$K" uioe connector check my-mail 2>&1)" "ok: 1 query"; rm -f calls.log; has "cartao somente leitura" "$(call my-mail__write_row)" "read-only (write: none)"
    card "write: confirm"; has "write: confirm sem ninguem para responder" "$(call my-mail__write_row)" "nothing was sent or changed"; [ -e calls.log ] && bad "nada foi enviado" "$(cat calls.log)" || ok "nada foi enviado"
    card "reads: write_row"; call my-mail__write_row >/dev/null; has "reads: declarada pelo dono" "$(cat calls.log 2>/dev/null)" "write_row"
    card "write: talvez"; has "cartao com write errado" "$("$K" uioe connector check my-mail 2>&1)" "is none or confirm"
    card "write: none"; has "o resumo aponta o servidor de fora" "$(o)" "external mail, on the MCP server my-mail"
    rm -rf "$C" "$HOME/.katana/mcp.json"
else bad "compilar uioefake.c" ""; fi
printf '#!/bin/sh\ntouch "%s/enviado"\n' "$T" > bin/mail; chmod +x bin/mail
has "e-mail pelo Bash pede confirmacao" "$(printf 'Bash {"command":"echo oi | mail -s x a@example.com"}\n' | PATH="$T/bin:$PATH" "$K" toolrun 2>&1)" "sends e-mail and the user did not confirm"; [ -e enviado ] && bad "o e-mail nao saiu" "" || ok "o e-mail nao saiu"

# ---- a camada antes do modelo nao leva a agenda para a web ----
for q in "o que tenho hoje na agenda?" "resumo do dia" "me lembre de ligar para o banco amanha as 9h" "what do I have today?"; do P=$("$K" uioe plan "$q" --no-trace 2>&1); has "uioe: $q" "$P" "Organizer"; hasnt "uioe, sem web: $q" "$P" "web.search("; done
echo "$N testes, $F falhas"; [ "$F" = 0 ]
