#!/bin/sh
# NetDefense (src/defense/net/, docs/network-defense.md) sem modelo: capturas, logs, sistema e codigo gerados por tools/nettest/gen.py; HTTPS so em 127.0.0.1.
# Uso: sh tools/tooltest/netdefense.sh [/caminho/do/katana]   (sem o binario: so o teste isolado, sob ASan e UBSan)
R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d "${KATANA_TESTTMP:-$R}/nettest.XXXXXX"); PIDS=; trap 'kill $PIDS 2>/dev/null; rm -rf "$T"' EXIT INT TERM
export KATANA_NETDEF_DIR="$R/data/defense/net"; N=0; F=0
python3 - "$R" "$T" <<'PY' || exit 1
import sys
s = open(sys.argv[1] + '/src/tools/common.c').read(); a = s.index('/* pula um valor JSON'); b = s.index('/* a pasta de trabalho e a home'); open(sys.argv[2] + '/json.inc', 'w').write(s[a:b])
PY
${CC:-gcc} -O1 -g -Wall -Wno-unused-function -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=all -I "$R/src" -I "$T" "$R/tools/nettest/main.c" -o "$T/nt" -lm || exit 1
D="$T/d"; mkdir "$D"; python3 "$R/tools/nettest/gen.py" "$D" || exit 1
ck() { N=$((N + 1)); case "$3" in *"$2"*) ;; *) F=$((F + 1)); echo "FAIL $1: falta \"$2\""; printf '%s\n' "$3" | head -c 600; echo;; esac; }
no() { N=$((N + 1)); case "$3" in *"$2"*) F=$((F + 1)); echo "FAIL $1: apareceu \"$2\"";; esac; }
nt() { "$T/nt" "$@" 2>&1; }

for f in attack.pcap attack-be.pcap attack.pcapng; do
    o=$(nt pcap "$D/$f")
    for w in "192.168.0.66: 60 destination ports" "SYN flood" "claimed by 02:00:00:00:00:aa 02:00:00:00:00:bb" "rogue DHCP" "answered for 4 different names" "under tunnel-test.com" "from source port 53" 'account "maria"' 'account "joao"' "192.168.0.33 -> 198.51.100.77:8443" "answered with TLS 1.0" "rule web-sqli" "rule web-scanner" "rule tcp-scan-flags" "rule net-reverse-shell" "large ping" "generated domains" "192.168.0.10:22, 25 connections"; do ck "$f" "$w" "$o"; done
    no "$f senha nao aparece" "Segredo" "$o"
done
o=$(nt pcap "$D/normal.pcap"); ck "captura normal" "0 high, 0 medium, 0 low" "$o"
o=$(nt log "$D/auth.log"); for w in '203.0.113.9 entered as "ana"' "after 30 failures" "uid 0" "NOT in sudoers" "198.51.100.70: 20 different ports" "31 failures in all"; do ck auth.log "$w" "$o"; done; no "endereco forjado no nome" "1.1.1.1:" "$o"
o=$(nt log "$D/quiet.log"); ck "log calmo" "0 high, 0 medium, 0 low" "$o"; o=$(nt log "$D/web-normal.log"); ck "web normal" "0 high, 0 medium, 0 low" "$o"
o=$(nt log "$D/web.log"); for w in web-sqli web-traversal web-xss web-command web-template-jndi web-ssrf web-secrets-served web-scanner "40 POST to login" "50 different missing pages"; do ck web.log "$w" "$o"; done; no "token coberto" "abc123SEGREDO" "$o"
ck "log em json" "rule web-sqli" "$(nt log "$D/web.json")"; ck "log inexistente" "error: cannot open" "$(nt log "$D/nada")"; gzip -k "$D/quiet.log"; ck "log comprimido" "is compressed" "$(nt log "$D/quiet.log.gz")"

printf 'rule muitos\n on: auth\n when: result = fail\n when: src in 203.0.113.0/24 or src = 9.9.9.9\n count: 10 in 1h by src distinct user\n severity: high\n text: Muitas contas\nrule porta\n on: firewall\n when: dst_port = 100-103\n unless: dst_port = 102\n' > "$D/my.rules"
ck "regras boas" "2 rules ok" "$(nt rules "$D/my.rules")"; o=$(nt log "$D/auth.log" "$D/my.rules" only); ck "regra propria" "Muitas contas (rule muitos)" "$o"; ck "faixa e unless" "3 event(s)" "$o"; ck "regras de fabrica" "19 rules ok" "$(nt rules "$KATANA_NETDEF_DIR/default.rules")"
printf 'rule x\n on: http\n when: cor = 3\n when: uri ~ /(/\nrule y\n on: tcp\nzz\n' > "$D/bad.rules"; o=$(nt rules "$D/bad.rules"); for w in 'bad.rules:3: unknown field "cor"' "bad.rules:4: regular expression" "rule y matches every event" "bad.rules:7: expected"; do ck "regra com erro" "$w" "$o"; done

o=$(nt host "$D/sys"); for w in "redis-server (pid 77, user redis" "running from a temporary folder" "uid 0" "nopw in /etc/passwd" "Ciphers has cbc" "SSH accepts passwords" "/etc/cron.d/job" "/usr/bin/find" "support ended" "tcp_syncookies = 0" "www.bank.test" "ENABLED=no" "Match block"; do ck host "$w" "$o"; done
ck "firewall aberto" "input policy accept" "$(nt host "$D/sys" "$D/open.rules" firewall)"; ck "firewall fechado" "closed by default" "$(nt host "$D/sys" "$D/nft.rules" firewall)"; ck "check errado" "error: check takes" "$(nt host "$D/sys" "" cores)"
o=$(nt host); ck "esta maquina" "Read only: nothing was changed" "$o"

printf 'api_key = "abcd1234efgh5678"\nk = "AKIAABCDEFGHIJKLMNOP"\n' > "$D/app/sec.py"
o=$(nt code "$D/app"); for w in "bad.py:6 [input reaches it through uid]" "bad.py:7 [input" "bad.py:8 [input" "bad.py:9 [input" "bad.js:3 [input reaches it through n]" "bad.js:4 [input" "bad.js:5 [input" "ci.yml:5" "Dockerfile:2" "bad.c:3" "bad.c:4" "api_key (value hidden)"; do ck codigo "$w" "$o"; done; for w in good.py "bad.py:11" "bad.py:13" "bad.c:5" "bad.js:7" abcd1234 ABCDEFGHIJ; do no "codigo bom" "$w" "$o"; done
ck "ameacas" "Spoofing" "$(nt model '{"parts":[{"name":"a","type":"browser","zone":"internet"},{"name":"b","type":"api","zone":"dmz","data":["personal"]}],"flows":[{"from":"a","to":"b","protocol":"http","auth":"none"}]}')"; ck "ameacas: fluxo errado" "error: the flow a -> zz" "$(nt model '{"parts":[{"name":"a"}],"flows":[{"from":"a","to":"zz"}]}')"; ck "ameacas: exemplo" "Example" "$(nt model)"
for q in "envenenamento arp:# ARP" "syn flood:# SYN" "senha vazada:# Use of leaked" "ssrf:# Server used" "nada disso xyz:NOT FOUND"; do ck "catalogo" "${q#*:}" "$(nt attack "${q%%:*}")"; done

if command -v openssl >/dev/null && command -v curl >/dev/null; then
    openssl req -x509 -newkey rsa:2048 -nodes -keyout "$D/k" -out "$D/c.pem" -days 300 -subj /CN=localhost -addext subjectAltName=DNS:localhost 2>/dev/null; cat "$D/k" "$D/c.pem" > "$D/s.pem"
    python3 "$R/tools/nettest/site.py" "$D/s.pem" 18443 bom > "$T/1" & PIDS="$PIDS $!"; python3 "$R/tools/nettest/site.py" "$D/s.pem" 18444 ruim > "$T/2" & PIDS="$PIDS $!"
    i=0; while [ $i -lt 50 ] && ! { [ -s "$T/1" ] && [ -s "$T/2" ]; }; do sleep .1; i=$((i + 1)); done
    o=$(nt site https://localhost:18443/); for w in "TLS 1.3 accepted" "TLS 1.0 and 1.1 refused" "the name matches" "Self-signed" "Content-Security-Policy present"; do ck "site bom" "$w" "$o"; done; no "site bom: cookie" "cookie without" "$o"
    o=$(nt site https://127.0.0.1:18444/x); for w in "not for this name" "allows inline scripts" "scripts from any site" "sid: missing Secure HttpOnly SameSite" "PHP/5.6.1" "No Content-Security-Policy|Strict" ; do case $w in *"|"*) ck "site ruim" "HTTPS" "$o";; *) ck "site ruim" "$w" "$o";; esac; done; no "valor do cookie" SEGREDOSID "$o"
fi
ck "terceiro sem own" "error: 192.0.2.1 is not this machine" "$(nt site https://192.0.2.1/)"; o=$(nt site https://192.0.2.1/ own); ck "own pede confirmacao" "ASK check the security" "$o"; ck "sem sim nao roda" "error: not run" "$o"
for u in "https://10.0.0.0/24" "https://a,b/" "ftp://localhost/" "https://u:p@localhost/" "https://-x/" 'https://localhost/$(id)'; do ck "alvo recusado $u" "error:" "$(nt site "$u")"; done

python3 - "$D" "$T/nt" <<'PY' || { F=$((F + 1)); echo "FAIL arquivos estragados"; }
import random, subprocess, sys
D, nt = sys.argv[1:]; random.seed(3)
for f, op in (('attack.pcap', 'pcap'), ('attack.pcapng', 'pcap'), ('web.log', 'log'), ('auth.log', 'log')):
    b = open(D + '/' + f, 'rb').read()
    for k in range(12):
        x = bytearray(b if k % 3 else b[:random.randrange(len(b))])
        for _ in range(1 + len(x) // (50 if k % 2 else 2000)): x[random.randrange(28 if op == 'pcap' else 0, len(x))] = random.randrange(256)
        open(D + '/fz', 'wb').write(x); r = subprocess.run([nt, op, D + '/fz'], capture_output=True, timeout=120)
        if r.returncode not in (0, 1): print(f, k, r.stderr.decode()[-1500:]); sys.exit(1)
PY
N=$((N + 1))

if [ -n "$1" ]; then
    K=$1; case $K in /*) ;; *) K=$PWD/$K;; esac; t() { ( cd "$T" && KATANA_HOME="$T" HOME="$T" "$K" tool NetDefense "$1" 2>/dev/null </dev/null ); }
    ck "lista" "NetDefense operations" "$(t '{}')"; ck "op errada" 'unknown op "x"' "$(t '{"op":"x"}')"; ck "log" "after 30 failures" "$(t "{\"op\":\"log\",\"file\":\"$D/auth.log\"}")"; ck "falta file" "error: pass file" "$(t '{"op":"pcap"}')"
    ck "regras: ajuda" "Operators:" "$(t '{"op":"rules"}')"; ck "ataque" "# SYN flood" "$(t '{"op":"attack","query":"syn-flood"}')"; ck "ameacas pelo objeto" "Threat model: loja" "$(t '{"op":"model","input":{"name":"loja","parts":[{"name":"a","type":"api"}]}}')"; ck "codigo" "bad.py:7" "$(t "{\"op\":\"code\",\"path\":\"$D/app\"}")"
    ck "site de terceiro" "is not this machine" "$(t '{"op":"site","target":"https://192.0.2.1/"}')"; ck "sem teclado nao confirma" "error: not run" "$(t '{"op":"site","target":"https://192.0.2.1/","own":true}')"
    printf 'HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n' > "$D/h.txt"; ck "cabecalhos" "No Content-Security-Policy" "$(t "{\"op\":\"headers\",\"file\":\"$D/h.txt\"}")"
    ck "desligada" "turned off the module" "$(KATANA_MODULES=-netdefense t '{"op":"attack"}')"; o=$(cd "$T" && HOME="$T" "$K" tool ToolSearch '{"query":"network security audit ports firewall"}' 2>/dev/null </dev/null); ck "ToolSearch" '"name": "NetDefense"' "$o"
fi
echo "netdefense: $N verificacoes, $F falhas"; [ $F = 0 ]
