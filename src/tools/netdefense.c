/* ---------- tools/netdefense.c: NetDefense, a defesa de rede de src/defense/net_*.c como ferramenta do agente (docs/network-defense.md) ----------
 * Uma ferramenta chamada pelo nome, com op: o prompt so leva a assinatura, e a lista de operacoes vem numa chamada sem op. Le arquivos e o proprio
 * sistema; a unica operacao que abre conexao e op=site (localhost, ou um site que o usuario declara e confirma como seu). KATANA_NETDEF=0 desliga. */
static int nd_off(const char *tool) { const char *e = getenv("KATANA_NETDEF"); return e && !strcmp(e, "0") && !strcmp(tool, "NetDefense"); }
static const char CT_NETDEFENSE_DESC[] =
    "Defensive security of networks and web applications. `op`: "
    "host = audit of THIS machine, read only (listening ports and the program behind each, firewall, SSH, pending updates, permissions, kernel; `check` picks some); "
    "log = `file` with a login, web access or firewall log: password guessing, a login that worked after failures, injection attempts, scans; "
    "pcap = `file` with a network capture (pcap, pcapng): scans, floods, ARP and DHCP fraud, data inside DNS, beacons, passwords in clear text; "
    "rules = check a `file` of your own intrusion rules, or without file show how to write them (`rules` = that file in log and pcap); "
    "code = review `path` for injection, SSRF, unsafe files, secrets, containers and pipelines; "
    "site = certificate, TLS versions and security headers of `target`, only localhost or a site the user says is theirs (own=true, and they confirm); "
    "headers = the same header review over a saved `file`; model = threat model of the parts and flows in `input`; attack = `query`, signs and defence of an attack. "
    "It does not attack, scan others or guess passwords. No op: the list.";
static const char CT_NETDEFENSE_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"host, log, pcap, rules, code, site, headers, model or attack\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"log, pcap, rules, headers: the file to read\"}, "
    "\"path\": {\"type\": \"string\", \"description\": \"code: folder or file to review\"}, "
    "\"query\": {\"type\": \"string\", \"description\": \"attack: the attack in a few words; code: only the checks with this name or CWE\"}, "
    "\"check\": {\"type\": \"string\", \"description\": \"host: ports, firewall, ssh, updates, permissions, kernel (comma separated; default all)\"}, "
    "\"ruleset\": {\"type\": \"string\", \"description\": \"host: file with the output of nft list ruleset or iptables-save\"}, "
    "\"root\": {\"type\": \"string\", \"description\": \"host: folder of a mounted system image to audit in place of this machine\"}, "
    "\"rules\": {\"type\": \"string\", \"description\": \"log, pcap: file with your own rules, added to the built-in ones\"}, "
    "\"only_rules\": {\"type\": \"boolean\", \"description\": \"log, pcap: leave the built-in rules out\"}, "
    "\"target\": {\"type\": \"string\", \"description\": \"site: https address\"}, "
    "\"own\": {\"type\": \"boolean\", \"description\": \"site: the user said the site is theirs\"}, "
    "\"input\": {\"type\": \"object\", \"description\": \"model: parts and flows (call without it for an example)\"}";
static const char CT_NETDEFENSE_REQ[] = "\"op\"";
#ifdef _WIN32
static void ct_netdefense(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: NetDefense is not available on Windows yet"); }
#else
static const char ND_RULES_HELP[] =
    "How to write rules (a text file; pass it as rules=file in op=log and op=pcap, and check it with op=rules file=...):\n\n"
    "rule admin-from-outside\n  on: http\n  when: decoded ~ /^\\/admin/\n  when: status = 200\n  unless: src = local, 203.0.113.7\n  severity: high\n  class: T1078\n  text: Administration page opened from outside\n  do: Allow only the VPN\n\n"
    "rule many-logins\n  on: auth\n  when: result = fail\n  count: 20 in 5m by src distinct user\n  severity: medium\n  text: One address tries many accounts\n\n"
    "on: one or more of tcp udp icmp http dns tls auth firewall line. Several when: lines must all hold; \" or \" inside a line gives alternatives; unless: drops the event; not before a field denies it.\n"
    "Operators: = and in (list with commas; numbers take ranges 1-1024; addresses take ranges 10.0.0.0/8 and local), != < > <= >=, contains (quotes, \\x90 for bytes), ~ /regular expression/ (ignores case; write \\/ for a slash).\n"
    "Fields: src dst src_port dst_port size; flags (letters in the order FSRPAU) and payload in tcp; status method host uri decoded agent in http; name type status result in dns; name version in tls; user result (ok, fail, invalid) type program in auth; result (blocked, logged) type in firewall; line in every log line.\n"
    "count: N in T (s, m, h) by field [distinct field] counts in a sliding window. In tcp, payload is the start of each direction of the connection, put back in order (3072 bytes).\n";
static int nd_ask(const char *what, const char *detail) { return agent_confirm(what, detail); }
static const char *nd_path(char *p, int dir, char *res, size_t cap, AuB *o, const char *key) {      /* passa pela regra de leitura do agente */
    char err[1300]; if (!p || !*p) { au_fmt(o, "error: pass %s", key); return NULL; } if (!agent_read_access(p, dir, res, cap, err, sizeof err)) { au_str(o, err); return NULL; } return res;
}
static void ct_netdefense(const char *js, const char *end, char *out, size_t cap) {
    if (nd_off("NetDefense")) { snprintf(out, cap, "error: NetDefense is off (KATANA_NETDEF=0)"); return; }
    enum { OP, FILE_, PATH, QUERY, CHECK, RSET, ROOT, RULES, TARGET, NV }; static const char *const K[NV] = { "op", "file", "path", "query", "check", "ruleset", "root", "rules", "target" }; char *v[NV]; for (int i = 0; i < NV; i++) v[i] = ct_str(js, end, K[i]);
    static char f[4400], g[4400]; AuB o = {0}; const char *op = v[OP] ? v[OP] : "", *p, *q = NULL; const int only = ct_bool(js, end, "only_rules"); if (!v[FILE_] && v[PATH] && strcmp(op, "code")) { v[FILE_] = v[PATH]; v[PATH] = NULL; } if (!v[PATH] && v[FILE_] && !strcmp(op, "code")) { v[PATH] = v[FILE_]; v[FILE_] = NULL; }
    if (!strcmp(op, "host")) { if (v[RSET] && !(q = nd_path(v[RSET], 0, f, sizeof f, &o, "ruleset"))) goto end; if (v[ROOT] && strcmp(v[ROOT], "/")) { if (!(p = nd_path(v[ROOT], 1, g, sizeof g, &o, "root"))) goto end; } else p = NULL; nd_op_host(p, q, v[CHECK], &o); }
    else if (!strcmp(op, "log") || !strcmp(op, "pcap")) { if (!(p = nd_path(v[FILE_], 0, f, sizeof f, &o, "file (the log or the capture to read)"))) goto end; if (v[RULES] && !(q = nd_path(v[RULES], 0, g, sizeof g, &o, "rules"))) goto end; if (only && !q) { au_str(&o, "error: only_rules needs rules = a file"); goto end; } if (*op == 'l') nd_op_log(p, q, only, &o); else nd_op_pcap(p, q, only, &o); }
    else if (!strcmp(op, "rules")) { if (!v[FILE_] && v[RULES]) { v[FILE_] = v[RULES]; v[RULES] = NULL; } if (!v[FILE_]) au_str(&o, ND_RULES_HELP); else { if (!(p = nd_path(v[FILE_], 0, f, sizeof f, &o, "file"))) goto end; NdRules R; if (nd_rules_open(&R, p, 1, &o)) { au_fmt(&o, "%d rule(s), no errors:\n", R.n); for (int i = 0; i < R.n; i++) au_fmt(&o, "- %s (%s)%s\n", R.r[i].name, g_nd_sev[R.r[i].sev], R.r[i].text[0] ? "" : ": no text: line, the report will show only the name"); } nd_rules_free(&R); } }
    else if (!strcmp(op, "code")) { if ((p = nd_path(v[PATH], 1, f, sizeof f, &o, "path (the folder or file to review)"))) nd_op_code(p, v[QUERY], &o); }
    else if (!strcmp(op, "site")) { if (!v[TARGET] || !*v[TARGET]) au_str(&o, "error: pass target, like https://localhost:8443/"); else if (!g_web && !strstr(v[TARGET], "localhost") && !strstr(v[TARGET], "127.0.0.1") && !strstr(v[TARGET], "[::1]")) au_str(&o, "error: the network is off (KATANA_WEB=0); only localhost can be checked"); else nd_op_site(v[TARGET], ct_bool(js, end, "own"), &o); }
    else if (!strcmp(op, "headers")) { AuB b = {0}; NdRep r = {0}; if (!(p = nd_path(v[FILE_], 0, f, sizeof f, &o, "file with the answer headers (curl -sI address > headers.txt)"))) goto end; if (!nd_slurp(p, 1 << 20, &b) || !nd_find((char *)b.p, b.n, "HTTP/")) au_str(&o, "error: the file has no HTTP answer (a line that starts with HTTP/)"); else { nd_headers(&r, (char *)b.p, b.n, 1, 0); nd_na(&r, "the certificate and TLS versions: op=site does it on a site of yours"); nd_print(&r, &o); } au_free(&b); }
    else if (!strcmp(op, "model")) { const char *a, *b; char *in = ct_str(js, end, "input"); if (in) nd_op_model(in, in + strlen(in), &o); else if (ct_find(js, end, "input", &a, &b)) nd_op_model(a, b, &o); else nd_op_model(ct_has(js, end, "parts") ? js : NULL, end, &o); free(in); }
    else if (!strcmp(op, "attack")) nd_op_attack(v[QUERY], &o);
    else { if (*op) au_fmt(&o, "error: unknown op \"%s\".\n", nd_cs(op, 40)); au_str(&o, "NetDefense operations:\n  host(check?, ruleset?, root?): read-only audit of this machine\n  log(file, rules?, only_rules?): attacks in a login, web or firewall log\n  pcap(file, rules?, only_rules?): attacks in a network capture\n  rules(file?): check your own rules; without file, how to write them\n  code(path, query?): review of code and configuration\n  site(target, own): certificate, TLS and headers of localhost or of a site of the user\n  headers(file): the header review over a saved answer\n  model(input): threat model of a system\n  attack(query?): signs, prevention and answer for an attack; without query, the list\n"); }
end:
    au_out(&o, out, cap); for (int i = 0; i < NV; i++) free(v[i]);
}
#endif
