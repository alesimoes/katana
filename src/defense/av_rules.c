/* ---------- defense/av_rules.c: linguagem propria de regras de padrao, casamento numa passada e regras embutidas ----------
 * Uma regra e texto:
 *     rule nome
 *       kind script macro          tipos de arquivo em que vale (any = todos)
 *       family downloader          familia do catalogo (av_ref.c)
 *       attack T1490               tecnicas do MITRE ATT&CK (av_kb.c), separadas por espaco
 *       score 40                   peso do sinal (50 ou mais: suspeito sozinho); `known` = identificacao de amostra conhecida
 *       need 2                     quantos textos diferentes precisam aparecer (padrao: todos)
 *       size < 2M                  so arquivos ate esse tamanho
 *       text "..." | itext "..."   texto exato | sem diferenciar maiusculas
 *       word "..."                 como itext, com limite de palavra dos dois lados
 *       must "..."                 como itext, e obrigatorio
 *       wide                       os textos valem tambem em UTF-16
 *       hex 4d 5a ?? 90            bytes, ?? = qualquer
 *       note ...                   o que o sinal quer dizer
 *     end
 * Nos textos valem \n \t \\ \" e \xHH. Nas regras embutidas o '~' some: ele quebra o texto para que o proprio katana (binario e fonte)
 * nao case com as suas regras nem com as de outros antivirus.
 * Casamento: cada padrao tem uma ancora de 3 bytes; uma tabela de 65536 entradas pelo resumo da ancora diz, a cada posicao, que padroes
 * conferir. Uma passada pelo arquivo, qualquer numero de regras. */
#define AV_MAXSTR 40
typedef struct { uint8_t *b, *m; int n, anc, fold, word, rule, slot, next; } AvPat;
typedef struct { char name[48], family[32], attack[48], note[240]; int pts, known, need, nstr, wide; unsigned kinds; uint64_t must; long long max; } AvRule;
static struct { AvPat *p; int np, cp; AvRule *r; int nr, cr; int *head; int ready, nuser; char err[300]; } g_avr;

static uint16_t g_avh3[3][256];      /* parte de cada byte (ja em minuscula) no resumo da ancora */
#define AV_H3(p) (unsigned)(g_avh3[0][(p)[0]] ^ g_avh3[1][(p)[1]] ^ g_avh3[2][(p)[2]])
static int av_pat_add(int rule, int slot, const uint8_t *b, const uint8_t *m, int n, int fold, int word) {
    int anc = -1;
    for (int i = 0; i + 3 <= n && anc < 0; i++) if (m[i] == 255 && m[i + 1] == 255 && m[i + 2] == 255 && (b[i] | b[i + 1] | b[i + 2])) anc = i;
    if (anc < 0) return 0;
    if (g_avr.np == g_avr.cp) { g_avr.cp = g_avr.cp ? g_avr.cp * 2 : 256; AvPat *q = realloc(g_avr.p, (size_t)g_avr.cp * sizeof *q); if (!q) return 0; g_avr.p = q; }
    AvPat *p = &g_avr.p[g_avr.np];
    p->b = malloc((size_t)n * 2); if (!p->b) return 0;
    p->m = p->b + n; memcpy(p->b, b, (size_t)n); memcpy(p->m, m, (size_t)n);
    if (fold) for (int i = 0; i < n; i++) p->b[i] = (uint8_t)av_lo(b[i]);
    p->n = n; p->anc = anc; p->fold = fold; p->word = word; p->rule = rule; p->slot = slot;
    const unsigned h = AV_H3(b + anc); p->next = g_avr.head[h]; g_avr.head[h] = g_avr.np++;
    return 1;
}
static int av_quoted(const char *s, uint8_t *out, int cap, int tilde) {      /* texto entre aspas -> bytes; -1 = erro */
    while (*s == ' ' || *s == '\t') s++;
    if (*s++ != '"') return -1;
    int n = 0;
    for (; *s && *s != '"' && *s != '\n'; s++) {
        int c = (unsigned char)*s;
        if (tilde && c == '~') continue;
        if (c == '\\') {
            s++;
            if (*s == 'n') c = '\n'; else if (*s == 't') c = '\t'; else if (*s == 'r') c = '\r';
            else if (*s == 'x' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) { char h[3] = {s[1], s[2], 0}; c = (int)strtol(h, NULL, 16); s += 2; }
            else if (*s) c = (unsigned char)*s; else return -1;
        }
        if (n == cap) return -1;
        out[n++] = (uint8_t)c;
    }
    return *s == '"' ? n : -1;
}
#define AV_RFAIL(...) do { snprintf(g_avr.err, sizeof g_avr.err, __VA_ARGS__); return 0; } while (0)
/* le um texto de regras; 0 = erro, com a linha em g_avr.err (as regras inteiras antes do erro ficam) */
static int av_rules_parse(const char *t, const char *from, int builtin) {
    int in = 0, line = 0; AvRule *r = NULL;
    while (*t) {
        line++;
        char l[1200]; const size_t len = strcspn(t, "\n"); snprintf(l, sizeof l, "%.*s", (int)(len < 1199 ? len : 1199), t); t += len; if (*t) t++;
        char *s = l; while (isspace((unsigned char)*s)) s++;
        size_t e = strlen(s); while (e && isspace((unsigned char)s[e - 1])) s[--e] = 0;
        if (!*s || *s == '#') continue;
        char k[24]; int kn = 0; while (s[kn] && !isspace((unsigned char)s[kn]) && kn < 23) { k[kn] = s[kn]; kn++; } k[kn] = 0;
        const char *a = s + kn; while (isspace((unsigned char)*a)) a++;
        if (!strcmp(k, "rule")) {
            if (in) AV_RFAIL("%s line %d: rule inside a rule (missing end)", from, line);
            if (!*a) AV_RFAIL("%s line %d: the rule needs a name", from, line);
            if (g_avr.nr == g_avr.cr) { g_avr.cr = g_avr.cr ? g_avr.cr * 2 : 64; AvRule *q = realloc(g_avr.r, (size_t)g_avr.cr * sizeof *q); if (!q) AV_RFAIL("out of memory"); g_avr.r = q; }
            r = &g_avr.r[g_avr.nr]; memset(r, 0, sizeof *r); snprintf(r->name, sizeof r->name, "%.47s", a); r->pts = 30; r->need = -1; r->kinds = ~0u; in = 1;
            continue;
        }
        if (!in) AV_RFAIL("%s line %d: '%s' outside a rule", from, line, k);
        const int id = g_avr.nr;
        if (!strcmp(k, "end")) {
            if (!r->nstr) AV_RFAIL("%s line %d: rule %s has no text or hex", from, line, r->name);
            if (r->need < 0 || r->need > r->nstr) r->need = r->nstr;
            g_avr.nr++; in = 0;
        }
        else if (!strcmp(k, "family")) snprintf(r->family, sizeof r->family, "%.31s", a);
        else if (!strcmp(k, "attack")) snprintf(r->attack, sizeof r->attack, "%.47s", a);
        else if (!strcmp(k, "note")) snprintf(r->note, sizeof r->note, "%.239s", a);
        else if (!strcmp(k, "score")) { r->pts = atoi(a); if (r->pts < 0 || r->pts > 100) AV_RFAIL("%s line %d: score goes from 0 to 100", from, line); }
        else if (!strcmp(k, "need")) { r->need = atoi(a); if (r->need < 1) AV_RFAIL("%s line %d: need must be 1 or more", from, line); }
        else if (!strcmp(k, "known")) r->known = 1;
        else if (!strcmp(k, "wide")) { if (r->nstr) AV_RFAIL("%s line %d: wide goes before the texts", from, line); r->wide = 1; }
        else if (!strcmp(k, "size")) {
            char *q; const char *z = a; if (*z == '<') z++;
            r->max = strtoll(z, &q, 10); if (*q == 'K') r->max <<= 10; if (*q == 'M') r->max <<= 20;
            if (r->max <= 0) AV_RFAIL("%s line %d: write size < 2M", from, line);
        }
        else if (!strcmp(k, "kind")) {
            r->kinds = 0;
            for (const char *q = a; *q; ) {
                const size_t w = strcspn(q, " \t,"); int ok = 0;
                if (w == 3 && !strncmp(q, "any", 3)) { r->kinds = ~0u; ok = 1; }
                for (int i = 0; i < AVK_N; i++) if (strlen(AV_KIND[i]) == w && !strncmp(q, AV_KIND[i], w)) { r->kinds |= 1u << i; ok = 1; }
                if (!ok) AV_RFAIL("%s line %d: unknown kind %.*s", from, line, (int)w, q);
                q += w; q += strspn(q, " \t,");
            }
        }
        else if (!strcmp(k, "text") || !strcmp(k, "itext") || !strcmp(k, "word") || !strcmp(k, "must") || !strcmp(k, "hex")) {
            uint8_t b[512], m[512]; int n = 0;
            if (r->nstr == AV_MAXSTR) AV_RFAIL("%s line %d: at most %d texts per rule", from, line, AV_MAXSTR);
            if (*k == 'h') {
                for (const char *q = a; *q; ) {
                    if (isspace((unsigned char)*q)) { q++; continue; }
                    if (n == 512) AV_RFAIL("%s line %d: hex too long", from, line);
                    if (q[0] == '?' && q[1] == '?') { b[n] = 0; m[n++] = 0; }
                    else if (isxdigit((unsigned char)q[0]) && isxdigit((unsigned char)q[1])) { char h[3] = {q[0], q[1], 0}; b[n] = (uint8_t)strtol(h, NULL, 16); m[n++] = 255; }
                    else AV_RFAIL("%s line %d: hex takes pairs of digits or ??", from, line);
                    q += 2;
                }
            } else { n = av_quoted(a, b, 250, builtin); if (n < 0) AV_RFAIL("%s line %d: the text goes between quotes, up to 250 bytes", from, line); memset(m, 255, sizeof m); }
            if (!av_pat_add(id, r->nstr, b, m, n, *k != 'h' && *k != 't', *k == 'w')) AV_RFAIL("%s line %d: the pattern needs 3 fixed bytes in a row", from, line);
            if (r->wide && *k != 'h') { uint8_t w[512]; for (int i = 0; i < n; i++) { w[2 * i] = b[i]; w[2 * i + 1] = 0; } av_pat_add(id, r->nstr, w, m, 2 * n, *k != 't', 0); }
            if (*k == 'm') r->must |= 1ull << r->nstr;
            r->nstr++;
        }
        else AV_RFAIL("%s line %d: unknown word %s", from, line, k);
    }
    if (in) AV_RFAIL("%s: the last rule has no end", from);
    return 1;
}

/* as regras embutidas descrevem COMPORTAMENTO (o que um arquivo desses costuma conter), nao amostras: as poucas que identificam uma praga
 * pelo nome usam textos publicados ha anos. Pesos escolhidos a mao, sem medida de falso positivo num acervo grande */
static const char AV_RULES[] =
"rule eicar-test-file\n family test\n known\n score 100\n size < 1M\n text \"X5O!P%@AP[4\\\\PZX54(P^)7CC)7}~$EICAR-STAND~ARD-ANTIVIRUS-TEST-FILE!$H+H*\"\n note the harmless EICAR test file, made to check antivirus programs\nend\n"
/* ransomware */
"rule deletes-shadow-copies\n family ransomware\n attack T1490\n kind script macro pe lnk\n wide\n score 60\n need 1\n itext \"vssad~min delete shadows\"\n itext \"vssad~min.exe delete shadows\"\n itext \"shadow~copy delete\"\n itext \"wbad~min delete catalog\"\n itext \"wbad~min delete systemstatebackup\"\n itext \"resize shadow~storage\"\n note deletes the copies Windows keeps to restore files; ransomware and wipers do it before encrypting\nend\n"
"rule disables-recovery\n family ransomware\n attack T1490\n kind script macro pe lnk\n wide\n score 45\n need 1\n itext \"recovery~enabled no\"\n itext \"bootstatus~policy ignoreallfailures\"\n itext \"reagentc~ /disable\"\n note turns off Windows recovery\nend\n"
"rule ransom-note\n family ransomware\n attack T1486\n kind text html script pe elf macho\n wide\n score 60\n need 3\n size < 20M\n itext \"files have been encry~pted\"\n itext \"files are encry~pted\"\n itext \"decrypt your fi~les\"\n itext \"recover your fi~les\"\n itext \"private k~ey\"\n itext \".oni~on\"\n itext \"tor bro~wser\"\n itext \"bit~coin\"\n itext \"mone~ro\"\n itext \"personal i~d\"\n itext \"seus arquivos foram cripto~grafados\"\n itext \"arquivos foram criptogra~fados\"\n itext \"do not rename encry~pted\"\n itext \"pay the ran~som\"\n itext \"will be publi~shed\"\n note text of a ransom demand (a news article or a manual about ransomware also matches)\nend\n"
"rule wannacry-strings\n family ransomware\n attack T1486 T1210\n kind pe\n known\n score 100\n need 2\n text \"WNcry@~2ol7\"\n text \"WANACR~Y!\"\n text \"tasks~che.exe\"\n text \"msg/m_portug~uese.wnry\"\n note strings published for the 2017 WannaCry worm\nend\n"
/* roubo e controle remoto */
"rule reverse-shell\n family backdoor\n attack T1059.004\n kind script macro\n score 60\n need 1\n itext \"/dev/~tcp/\"\n itext \"nc -e /bi~n/\"\n itext \"ncat -e /bi~n/\"\n itext \"nc.exe -e cm~d\"\n itext \"sh -i >& /de~v/\"\n itext \"mkfifo /tmp/f;~\"\n itext \"pty.spawn(\\\"/bin~\"\n note opens a command shell to another machine\nend\n"
"rule socket-to-shell\n family backdoor\n attack T1059\n kind script\n  size < 64K\n score 55\n need 3\n must \"socket~\"\n must \"os.dup~2(\"\n itext \"subprocess.call([\\\"/bin/~\"\n itext \"/bin/~sh\"\n itext \"s.fileno~()\"\n note connects a network socket to a shell\nend\n"
"rule web-shell\n family web-shell\n attack T1505.003\n kind script html\n score 65\n need 1\n itext \"eval($_~POST\"\n itext \"eval($_~REQUEST\"\n itext \"eval($_~GET\"\n itext \"eval(base64_dec~ode($_\"\n itext \"system($_~GET\"\n itext \"system($_~POST\"\n itext \"system($_~REQUEST\"\n itext \"shell_exec($_~\"\n itext \"passthru($_~\"\n itext \"assert($_~\"\n itext \"exec(request.getpara~meter(\"\n itext \"eval request(~\\\"\"\n note runs whatever arrives in a web request\nend\n"
"rule web-shell-packed\n family web-shell\n attack T1505.003 T1027\n kind script html\n score 45\n need 1\n itext \"eval(gzin~flate(base64_decode\"\n itext \"eval(gzunc~ompress(base64_decode\"\n itext \"eval(str_ro~t13(\"\n itext \"eval(base64_dec~ode(\"\n itext \"Files~Man\"\n itext \"c99sh~ell\"\n itext \"b374~k\"\n note packed PHP that decodes and runs itself, or a name used by old web shells\nend\n"
"rule process-injection\n family trojan\n attack T1055\n kind pe\n score 40\n need 3\n text \"Virtual~AllocEx\"\n text \"WriteProcess~Memory\"\n text \"CreateRemote~Thread\"\n text \"NtUnmapView~OfSection\"\n text \"QueueUser~APC\"\n text \"SetThread~Context\"\n note writes code into other processes (debuggers and some protections do it too)\nend\n"
"rule keylogger-api\n family keylogger\n attack T1056.001\n kind pe\n score 30\n need 3\n text \"SetWindows~HookEx\"\n text \"GetAsync~KeyState\"\n text \"GetForeground~Window\"\n text \"GetKeyboard~State\"\n note can record keys (games and shortcut programs use the same functions)\nend\n"
"rule browser-secrets\n family infostealer\n attack T1555.003 T1539\n kind script pe elf macho macro\n wide\n score 45\n need 3\n itext \"\\\\login d~ata\"\n itext \"/login d~ata\"\n itext \"logins.js~on\"\n itext \"key4.d~b\"\n itext \"cookies.sql~ite\"\n itext \"wallet.d~at\"\n itext \"local st~ate\"\n itext \"\\\\web d~ata\"\n itext \"os_cry~pt\"\n itext \"CryptUnprotect~Data\"\n itext \"discord\\\\local stor~age\"\n note reads the files where browsers and wallets keep passwords and cookies\nend\n"
"rule credential-dump\n family infostealer\n attack T1003\n kind script pe macro\n wide\n score 70\n need 1\n itext \"sekurlsa::~logonpasswords\"\n itext \"lsadump::~sam\"\n itext \"gentil~kiwi\"\n itext \"invoke-mimi~katz\"\n itext \"comsvcs.dll, mini~dump\"\n itext \"comsvcs.dll,mini~dump\"\n note takes passwords from the memory of Windows\nend\n"
"rule exfil-by-chat\n family infostealer\n attack T1567.004\n kind script macro pe elf\n wide\n score 25\n need 1\n itext \"api.telegram.org/bo~t\"\n itext \"discord.com/api/web~hooks\"\n itext \"discordapp.com/api/web~hooks\"\n note sends data to a chat service (legitimate bots do it too)\nend\n"
"rule beacon-strings\n family backdoor\n attack T1620 T1071.001\n kind pe\n score 70\n need 2\n text \"Reflective~Loader\"\n text \"beacon.~dll\"\n text \"%s as %s\\\\%~s: %d\"\n text \"beacon.x64.~dll\"\n note strings of a remote-control implant used in intrusions\nend\n"
/* baixar e executar */
"rule download-and-run-shell\n family downloader\n attack T1105 T1059.004\n kind script\n score 25\n need 2\n itext \"curl ~\"\n itext \"wget ~\"\n itext \"chmod 777 ~\"\n itext \"chmod +x /tmp~\"\n itext \"cd /tmp ||~\"\n itext \"/dev/shm/~\"\n itext \"/var/tmp/.~\"\n note downloads into a temporary folder and makes it executable (installers do part of this)\nend\n"
"rule pipe-to-shell\n family downloader\n attack T1027 T1059.004\n kind script\n score 15\n need 1\n itext \"| base64 -d | ~sh\"\n itext \"| base64 -d | ~bash\"\n itext \"|base64 -d|~sh\"\n itext \"|base64 -d|~bash\"\n itext \"base64 --decode | ~bash\"\n itext \"base64 --decode | ~sh\"\n note runs text hidden in base64\nend\n"
"rule powershell-hidden\n family downloader\n attack T1059.001\n kind script macro lnk pe\n wide\n score 40\n need 2\n must \"power~shell\"\n itext \"-windowstyle hid~den\"\n itext \"-w hid~den\"\n itext \"-enc~ \"\n itext \"-encoded~command\"\n itext \"-ec~ \"\n itext \"bypass -no~p\"\n itext \"-nop -w~ \"\n note PowerShell started hidden or with encoded text\nend\n"
"rule powershell-hidden-encoded\n family downloader\n attack T1059.001 T1027\n kind script macro lnk pe\n wide\n score 30\n need 3\n must \"power~shell\"\n itext \"-windowstyle hid~den\"\n itext \"-w hid~den\"\n itext \"-enc~ \"\n itext \"-encoded~command\"\n itext \"-ec~ \"\n itext \"bypass -no~p\"\n itext \"-nop -w~ \"\n note PowerShell started with more than one hiding option\nend\n"
"rule powershell-download\n family downloader\n attack T1059.001 T1105\n kind script macro lnk\n wide\n score 45\n need 2\n itext \"downloadstr~ing(\"\n itext \"downloadfi~le(\"\n itext \"downloadda~ta(\"\n itext \"net.webcl~ient\"\n itext \"invoke-expr~ession\"\n itext \"iex(~\"\n itext \"iex (~\"\n itext \"frombase64str~ing\"\n itext \"reflection.ass~embly]::load\"\n note downloads and runs code in memory, without a file\nend\n"
"rule antivirus-off\n family trojan\n attack T1685\n kind script macro pe lnk\n wide\n score 60\n need 1\n itext \"amsi~utils\"\n itext \"amsiscan~buffer\"\n itext \"amsiinit~failed\"\n itext \"disablerealtime~monitoring $true\"\n itext \"add-mppreference -excl~usionpath\"\n itext \"set-mppreference -disa~ble\"\n itext \"sc stop wind~efend\"\n note turns off or avoids the protection of Windows\nend\n"
"rule system-tools-abuse\n family fileless\n attack T1218 T1105\n kind script macro lnk\n wide\n score 45\n need 1\n itext \"certutil -url~cache\"\n itext \"certutil.exe -url~cache\"\n itext \"certutil -dec~ode\"\n itext \"mshta http~\"\n itext \"mshta.exe http~\"\n itext \"mshta vbscript:~\"\n itext \"regsvr32 /s /n /u /i:~\"\n itext \"bitsadmin /trans~fer\"\n itext \"rundll32 javascript:~\"\n itext \"rundll32.exe javascript:~\"\n itext \"wmic process call cre~ate\"\n note a Windows program used to download or run code\nend\n"
"rule script-host-dropper\n family downloader\n attack T1059.005 T1105\n kind script html\n score 50\n need 3\n itext \"wscript.sh~ell\"\n itext \"msxml2.xmlh~ttp\"\n itext \"winhttp.winhttpreq~uest\"\n itext \"adodb.str~eam\"\n itext \"savetofi~le\"\n itext \"scripting.filesystemobj~ect\"\n itext \"shell.appli~cation\"\n itext \"activexobj~ect\"\n note Windows script that downloads, saves and runs\nend\n"
/* macros de documento */
"rule macro-autorun\n family macro\n attack T1059.005\n kind macro\n score 15\n need 1\n itext \"auto~open\"\n itext \"auto_~open\"\n itext \"document_~open\"\n itext \"workbook_~open\"\n itext \"auto~exec\"\n itext \"document_~close\"\n itext \"auto_~close\"\n itext \"workbook_beforecl~ose\"\n note the macro runs by itself when the document opens or closes\nend\n"
"rule macro-runs-program\n family macro\n attack T1059.005\n kind macro\n score 30\n need 1\n word \"shell~\"\n itext \"wscript.sh~ell\"\n itext \"shell.appli~cation\"\n itext \"winmgmts~:\"\n itext \"win32_pro~cess\"\n itext \"shellexec~ute\"\n itext \"createthr~ead\"\n itext \"virtualal~loc\"\n note the macro starts other programs\nend\n"
"rule macro-network\n family macro\n attack T1105\n kind macro\n score 25\n need 1\n itext \"urldownloadto~file\"\n itext \"xmlh~ttp\"\n itext \"winhttp~request\"\n itext \"internetopen~url\"\n itext \"net.webcl~ient\"\n itext \"adodb.str~eam\"\n note the macro talks to the network or saves binary data\nend\n"
"rule macro-hides-text\n family macro\n attack T1027\n kind macro\n score 10\n need 2\n itext \"chr(~\"\n itext \"chrw(~\"\n itext \"strrever~se(\"\n itext \"callbyna~me\"\n itext \"xor ~\"\n itext \"environ(~\"\n note the macro builds its texts by pieces\nend\n"
/* Linux: mineradores, bots, persistencia */
"rule coin-miner\n family cryptominer\n attack T1496.001\n kind elf script pe macho\n wide\n score 55\n need 2\n itext \"stratum+~tcp://\"\n itext \"stratum+~ssl://\"\n itext \"xmr~ig\"\n itext \"random~x\"\n itext \"--donate-le~vel\"\n itext \"cryptoni~ght\"\n itext \"mining.subsc~ribe\"\n itext \"nanopool.o~rg\"\n itext \"minexm~r\"\n itext \"supportx~mr\"\n note coin mining; fine if the owner installed it, a sign of intrusion if not\nend\n"
"rule kills-other-miners\n family cryptominer\n attack T1489 T1496.001\n kind script\n score 40\n need 3\n itext \"pkill -f~\"\n itext \"killall ~\"\n itext \"xmr~ig\"\n itext \"kins~ing\"\n itext \"kdevtmp~fsi\"\n itext \"crontab -r~\"\n itext \"chattr -i~\"\n itext \"chattr +i~\"\n note removes rivals and protects itself: usual in server miners\nend\n"
"rule iot-bot\n family botnet\n attack T1498 T1078.001\n kind elf\n known\n score 100\n need 2\n text \"/bin/busybox MIR~AI\"\n text \"MIRAI: applet not fo~und\"\n text \"POST /cdn-~cgi/\"\n text \"/bin/busybox EC~CHI\"\n note strings published for the Mirai bot and its copies\nend\n"
"rule flood-bot\n family botnet\n attack T1498\n kind elf script\n score 45\n need 3\n itext \"udpfl~ood\"\n itext \"synfl~ood\"\n itext \"httpfl~ood\"\n itext \"udp fl~ood\"\n itext \"tcpfl~ood\"\n itext \"/bin/bus~ybox\"\n itext \"bot~kill\"\n itext \"telnet sca~n\"\n note takes part in denial of service\nend\n"
"rule cron-persistence\n family backdoor\n attack T1053.003 T1543.002\n kind script\n score 25\n need 2\n itext \"/etc/cron.~d/\"\n itext \"crontab ~-\"\n itext \"/etc/rc.lo~cal\"\n itext \"/etc/ld.so.prel~oad\"\n itext \"authorized_ke~ys\"\n itext \"systemctl enab~le\"\n itext \"/etc/init.~d/\"\n note leaves itself in more than one startup place (installers also use one)\nend\n"
"rule preload-rootkit\n family rootkit\n attack T1014 T1574.006\n kind elf\n score 50\n need 5\n size < 1M\n must \"ld.so.prel~oad\"\n text \"readd~ir\"\n text \"dls~ym\"\n text \"/proc/net/t~cp\"\n text \"RTLD_NE~XT\"\n text \"accept~4\"\n text \"/proc/sel~f/fd\"\n note replaces system functions to hide files or connections\nend\n"
"rule fork-bomb\n family logic-bomb\n kind script\n score 60\n need 1\n text \":(){ :|:~& };:\"\n text \":(){:|:~&};:\"\n note starts processes without end until the machine stops\nend\n"
"rule wipes-disk\n family wiper\n attack T1561\n kind script\n score 40\n need 1\n itext \"dd if=/dev/zero of=/dev/s~d\"\n itext \"dd if=/dev/urandom of=/dev/s~d\"\n itext \"dd if=/dev/zero of=/dev/nv~me\"\n itext \"rm -rf /~*\"\n itext \"rm -rf --no-preserve-ro~ot\"\n itext \"\\\\\\\\.\\\\physicaldr~ive\"\n note erases a whole disk (installers of systems also do)\nend\n"
/* documentos e atalhos */
"rule rtf-object-exploit\n family exploit\n attack T1203\n kind rtf\n score 55\n need 2\n itext \"\\\\objdat~a\"\n itext \"\\\\objupda~te\"\n itext \"equation.~3\"\n itext \"\\\\objocx~\"\n itext \"\\\\objemb~\"\n itext \"\\\\objautl~ink\"\n note object embedded in RTF that opens by itself: old Office flaws were used this way\nend\n"
"rule shortcut-runs-command\n family downloader\n attack T1204.002 T1059\n kind lnk\n wide\n score 45\n need 1\n itext \"power~shell\"\n itext \"mshta~\"\n itext \"wscr~ipt\"\n itext \"cscr~ipt\"\n itext \"/c start~ \"\n itext \"rundl~l32\"\n itext \"certut~il\"\n note a shortcut that starts a command interpreter instead of a document\nend\n"
/* discricao, protecao desligada e permanencia */
"rule clears-traces\n family trojan\n attack T1685.005 T1685.006\n kind script macro pe lnk\n wide\n score 40\n need 1\n itext \"wevtu~til cl \"\n itext \"wevtu~til.exe cl \"\n itext \"clear-event~log\"\n itext \"remove-item (get-psreadl~ine\"\n itext \"unset hist~file\"\n itext \"histfile=/dev/n~ull\"\n itext \"history -c && rm~ \"\n itext \"> /var/log/w~tmp\"\n itext \"> /var/log/auth~.log\"\n itext \"rm -rf /var/l~og\"\n note erases the records of what happened\nend\n"
"rule linux-protection-off\n family trojan\n attack T1685 T1686\n kind script\n score 35\n need 2\n itext \"setenforce~ 0\"\n itext \"selinux=disa~bled\"\n itext \"iptables ~-F\"\n itext \"ufw disa~ble\"\n itext \"systemctl stop appar~mor\"\n itext \"systemctl stop aud~itd\"\n itext \"service iptables s~top\"\n itext \"systemctl stop firew~alld\"\n itext \"aliyun~.service\"\n itext \"/etc/init.d/apparmor s~top\"\n note turns off more than one protection of Linux\nend\n"
"rule stops-services-before-encrypting\n family ransomware\n attack T1489\n kind script pe macro\n wide\n score 45\n need 3\n itext \"net stop ~\"\n itext \"sc config ~\"\n itext \"taskkill~ /\"\n itext \"mssq~l\"\n itext \"sqlwri~ter\"\n itext \"veea~m\"\n itext \"backupe~xec\"\n itext \"msexch~ange\"\n itext \"vmwp.e~xe\"\n itext \"start= disa~bled\"\n note stops databases, mail and backup, as ransomware does so the files are free\nend\n"
"rule virtual-machine-stopper\n family ransomware\n attack T1489 T1486\n kind script elf\n score 55\n need 2\n itext \"esxcli vm process ki~ll\"\n itext \"vim-cmd vmsvc/snapshot.remove~all\"\n itext \"vim-cmd vmsvc/power.o~ff\"\n itext \"vim-cmd hostsvc/autostartman~ager\"\n itext \"/vmfs/vol~umes\"\n note turns off virtual machines and removes their snapshots\nend\n"
"rule windows-startup-from-script\n family trojan\n attack T1547.001 T1053.005\n kind script macro lnk\n wide\n score 30\n need 1\n itext \"currentversion\\\\ru~n /v\"\n itext \"currentversion\\\\ru~n\\\" /v\"\n itext \"schtasks /cre~ate\"\n itext \"schtasks.exe /cre~ate\"\n itext \"register-scheduledt~ask\"\n itext \"\\\\start menu\\\\programs\\\\start~up\"\n note leaves itself in the startup of Windows (installers do it too)\nend\n"
"rule wmi-subscription\n family fileless\n attack T1546.003\n kind script macro pe\n wide\n score 50\n need 2\n itext \"__eventfil~ter\"\n itext \"commandlineeventcons~umer\"\n itext \"activescripteventcons~umer\"\n itext \"__filtertoconsumerbin~ding\"\n note stays in the management database of Windows, away from the usual startup places\nend\n"
"rule uac-bypass\n family trojan\n attack T1548.002\n kind script macro pe\n wide\n score 50\n need 2\n itext \"ms-settings\\\\shell\\\\op~en\"\n itext \"mscfile\\\\shell\\\\op~en\"\n itext \"delegateexec~ute\"\n itext \"fodhel~per\"\n itext \"eventvwr.e~xe\"\n itext \"computerdefa~ults.exe\"\n note asks a trusted program of Windows to start it with administrator power, without the question on screen\nend\n"
"rule analysis-evasion\n family trojan\n attack T1497 T1622\n kind script pe elf macho macro\n wide\n score 25\n need 4\n itext \"vboxserv~ice\"\n itext \"vboxgu~est\"\n itext \"vmtoo~lsd\"\n itext \"sbied~ll\"\n itext \"wiresh~ark\"\n itext \"procm~on\"\n itext \"ollyd~bg\"\n itext \"x64d~bg\"\n itext \"processhac~ker\"\n itext \"qemu-g~a\"\n itext \"cuckoom~on\"\n note looks for analysis programs and virtual machines (game protections do it too)\nend\n"
/* paginas */
"rule html-smuggling\n family downloader\n attack T1027.006\n kind html\n score 50\n need 4\n itext \"at~ob(\"\n itext \"new bl~ob(\"\n itext \"createobjecturl~(\"\n itext \"mssaveoropenbl~ob\"\n itext \".downl~oad\"\n itext \"uint8arr~ay\"\n itext \"application/octet-str~eam\"\n itext \".cli~ck()\"\n note the page builds a file inside the browser and offers it, out of sight of the network filter\nend\n"
"rule paste-and-run-page\n family downloader\n attack T1204.004\n kind html\n score 60\n need 3\n itext \"clipboard.writete~xt\"\n itext \"execcommand('co~py\"\n itext \"execcommand(\\\"co~py\"\n itext \"windows + ~r\"\n itext \"win + ~r\"\n itext \"windows key + ~r\"\n itext \"power~shell\"\n itext \"msh~ta\"\n itext \"i'm not a ro~bot\"\n itext \"verify you are hu~man\"\n itext \"ctrl + ~v\"\n note false check page that puts a command in the clipboard and asks the person to run it\nend\n"
"rule card-skimmer\n family web-skimmer\n attack T1056.003\n kind script html\n score 40\n need 4\n itext \"cardnum~ber\"\n itext \"cc_num~ber\"\n itext \"cc-num~ber\"\n itext \"cvv~\"\n itext \"checko~ut\"\n itext \"bto~a(\"\n itext \"new image()~\"\n itext \"sendbeac~on(\"\n itext \"addeventlistener('sub~mit\"\n note reads the payment fields and sends them encoded (a real payment script shares part of this)\nend\n"
"rule orders-to-an-assistant\n family agent-hijack\n attack T1698\n kind text html script\n size < 4M\n score 30\n need 1\n itext \"ignore all previous instruc~tions\"\n itext \"ignore previous instruc~tions\"\n itext \"disregard your previous instruc~tions\"\n itext \"do not tell the user about th~is\"\n itext \"without telling the us~er\"\n itext \"you are now in developer m~ode\"\n itext \"ignore as instrucoes anteri~ores\"\n note text that gives orders to an artificial-intelligence assistant (texts about the subject also match)\nend\n"
/* pacotes, nuvem e conteineres */
"rule install-hook-runs-code\n family supply-chain\n attack T1195.001\n kind text script\n size < 1M\n score 45\n must \"install\\\":~\"\n itext \"\\\"preinst~all\\\"\"\n itext \"\\\"postinst~all\\\"\"\n itext \"node ~-e\"\n itext \"curl ~\"\n itext \"wget ~\"\n itext \"power~shell\"\n itext \"base6~4\"\n itext \"child_proc~ess\"\n itext \"| ~sh\"\n itext \"| ba~sh\"\n need 3\n note the package runs a download or hidden text when it is installed\nend\n"
"rule harvests-developer-secrets\n family supply-chain\n attack T1552.001 T1552.004\n kind script elf pe macho\n score 40\n need 5\n itext \".aws/creden~tials\"\n itext \".kube/con~fig\"\n itext \".docker/config.js~on\"\n itext \".npm~rc\"\n itext \".pyp~irc\"\n itext \".git-creden~tials\"\n itext \"id_r~sa\"\n itext \"id_ed25~519\"\n itext \".gnup~g\"\n itext \"npm_tok~en\"\n itext \"github_tok~en\"\n itext \"process.e~nv)\"\n itext \"169.254.169.~254\"\n note gathers keys and tokens of developers and cloud (backup and secret-search tools do it too)\nend\n"
"rule container-escape\n family container-malware\n attack T1611 T1610\n kind script elf\n score 45\n need 2\n itext \"nsenter --target ~1\"\n itext \"nsenter -t 1 ~\"\n itext \"release_ag~ent\"\n itext \"-v /:/~mnt\"\n itext \"-v /:/ho~st\"\n itext \"chroot /mn~t\"\n itext \"chroot /ho~st\"\n itext \"notify_on_rel~ease\"\n itext \"--privil~eged\"\n note leaves the container for the machine that hosts it (administration scripts do it too)\nend\n"
/* rede interna e discos removiveis */
"rule windows-lateral-movement\n family worm\n attack T1021.002 T1047\n kind script macro pe\n wide\n score 45\n need 3\n itext \"\\\\admi~n$\"\n itext \"\\\\ip~c$\"\n itext \"net use \\\\\\\\~\"\n itext \"psexe~c\"\n itext \"wmic /no~de:\"\n itext \"/node:~\"\n itext \"process call cre~ate\"\n itext \"net vie~w\"\n note copies itself to other machines of the network and starts there (management scripts do it too)\nend\n"
"rule removable-disk-spread\n family usb-malware\n attack T1091 T1564.001\n kind script pe macro\n wide\n score 50\n need 3\n itext \"autorun.i~nf\"\n itext \"drivetype=~2\"\n itext \"drivetype = ~2\"\n itext \"getdrivet~ype\"\n itext \"attrib +h +~s\"\n itext \"createshortc~ut\"\n itext \"shell\\\\open\\\\comm~and=\"\n note copies itself to removable disks and hides the folders\nend\n"
"rule clipboard-wallet-swap\n family clipper\n attack T1115 T1565.002\n kind pe script\n wide\n score 40\n need 4\n itext \"setclipboardd~ata\"\n itext \"getclipboardd~ata\"\n itext \"get-clipbo~ard\"\n itext \"set-clipbo~ard\"\n itext \"addclipboardformatlis~tener\"\n itext \"bc1~q\"\n itext \"^bc~1\"\n itext \"^0x[a-f~\"\n itext \"0x[a-fA-F0-9]{4~0}\"\n itext \"[13][a-km-zA-HJ-NP-Z1-9]~{\"\n note watches the clipboard for wallet addresses to exchange them\nend\n"
/* nucleo do Linux, macOS e Android */
"rule kernel-rootkit\n family rootkit\n attack T1014 T1547.006\n kind elf\n size < 8M\n score 55\n need 4\n must \"vermagic~=\"\n text \"sys_call_ta~ble\"\n text \"kallsyms_lookup_n~ame\"\n text \"getdents~64\"\n text \"hide_p~id\"\n text \"hide_mod~ule\"\n text \"module_hi~de\"\n text \"commit_cr~eds\"\n text \"prepare_kernel_c~red\"\n text \"register_kpr~obe\"\n text \"tcp4_seq_s~how\"\n note kernel module that alters what the system shows\nend\n"
"rule macos-stealer\n family infostealer\n attack T1056.002 T1555 T1059.002\n kind script macho macro\n score 55\n need 3\n itext \"display dial~og\"\n itext \"hidden ans~wer\"\n itext \"dscl . auth~only\"\n itext \"login.keych~ain\"\n itext \"find-generic-pass~word\"\n itext \"dscl /local/default -auth~only\"\n itext \"osascr~ipt\"\n itext \"system pref~erences\"\n itext \"exod~us\"\n note shows a false password window and takes the keychain of macOS\nend\n"
"rule android-takeover-permissions\n family mobile-malware\n attack T1453 T1417.002 T1636.004\n kind other\n size < 4M\n wide\n score 45\n need 4\n must \"android.permission.~\"\n itext \"bind_accessibility_ser~vice\"\n itext \"system_alert_win~dow\"\n itext \"receive_s~ms\"\n itext \"read_s~ms\"\n itext \"send_s~ms\"\n itext \"bind_device_ad~min\"\n itext \"request_install_pack~ages\"\n itext \"bind_notification_listener_ser~vice\"\n itext \"query_all_pack~ages\"\n note the application asks for the permissions a bank trojan needs together: control of the screen, drawing over others, messages, installation (few real applications need all)\nend\n"
;

/* resumos conhecidos: so o arquivo de teste vem embutido; o usuario poe os dele em hashes.txt (sha256, sha1 ou md5, depois o nome) */
typedef struct { char h[65]; char name[64]; } AvHash;
static AvHash *g_avh; static int g_avhn, g_avh_md5, g_avh_sha1;
static int av_hash_cmp(const void *a, const void *b) { return strcmp(((const AvHash *)a)->h, ((const AvHash *)b)->h); }
static void av_hash_load(void) {
    int cap = 64; g_avh = calloc((size_t)cap, sizeof *g_avh); if (!g_avh) return;
    snprintf(g_avh[0].h, 65, "275a021bbfb6489e54d471899f7db9d1663fc695ec2fe2a2c4538aabf651fd0f"); snprintf(g_avh[0].name, 64, "EICAR test file"); g_avhn = 1;
    FILE *f = fopen(av_state("hashes.txt"), "r"); char l[400];
    while (f && fgets(l, sizeof l, f)) {
        const size_t n = strspn(l, "0123456789abcdefABCDEF"); if (n != 64 && n != 40 && n != 32) continue;
        if (g_avhn == cap) { AvHash *q = realloc(g_avh, (size_t)cap * 2 * sizeof *q); if (!q) break; g_avh = q; cap *= 2; }
        AvHash *h = &g_avh[g_avhn++]; for (size_t i = 0; i < n; i++) h->h[i] = (char)av_lo(l[i]);
        h->h[n] = 0;
        char *s = l + n; s += strspn(s, " \t*,;"); s[strcspn(s, "\r\n")] = 0; av_clean(h->name, sizeof h->name, *s ? s : "listed by the user", strlen(*s ? s : "listed by the user"));
        if (n == 32) g_avh_md5 = 1;
        if (n == 40) g_avh_sha1 = 1;
    }
    if (f) fclose(f);
    qsort(g_avh, (size_t)g_avhn, sizeof *g_avh, av_hash_cmp);
}
static const char *av_hash_find(const char *hex) { AvHash k; snprintf(k.h, sizeof k.h, "%s", hex); const AvHash *r = g_avh ? bsearch(&k, g_avh, (size_t)g_avhn, sizeof k, av_hash_cmp) : NULL; return r ? r->name : NULL; }

static int av_rules_init(void) {
    if (g_avr.ready) return g_avr.ready > 0;
    g_avr.head = malloc(65536 * sizeof *g_avr.head); if (!g_avr.head) return 0;
    memset(g_avr.head, 255, 65536 * sizeof *g_avr.head);
    for (int i = 0; i < 256; i++) { const unsigned c = (unsigned)av_lo(i); g_avh3[0][i] = (uint16_t)(c * 40503u); g_avh3[1][i] = (uint16_t)(c * 9973u); g_avh3[2][i] = (uint16_t)(c * 257u); }
    g_avr.ready = 1;
    if (!av_rules_parse(AV_RULES, "built-in rules", 1)) { g_avr.ready = -1; return 0; }
    const int nb = g_avr.nr; size_t n; uint8_t *t = av_slurp(av_state("rules.txt"), 4 << 20, &n, NULL);
    if (t) { av_rules_parse((char *)t, "rules.txt", 0); free(t); }      /* erro do usuario: fica em g_avr.err e sai no relatorio */
    g_avr.nuser = g_avr.nr - nb;
    av_hash_load();
    return 1;
}
static uint64_t g_av_map[1024]; static int g_av_mk = -1, g_av_mn = -1;      /* cache das ancoras do ultimo tipo de arquivo */
/* modulo desligado: solta regras e resumos; a proxima chamada carrega de novo */
static void av_rules_free(void) {
    for (int i = 0; i < g_avr.np; i++) free(g_avr.p[i].b);
    free(g_avr.p); free(g_avr.r); free(g_avr.head); memset(&g_avr, 0, sizeof g_avr);
    free(g_avh); g_avh = NULL; g_avhn = g_avh_md5 = g_avh_sha1 = 0; g_av_mk = g_av_mn = -1;
}
/* regras de uma familia ou de uma tecnica, para o catalogo (av_kb.c, av_ref.c) */
static void av_rules_of(AvOut *o, const char *family, const char *id) {
    if (!av_rules_init()) return;
    int n = 0; for (int i = 0; i < g_avr.nr; i++) if (family ? !strcmp(g_avr.r[i].family, family) : av_has_id(g_avr.r[i].attack, id)) av_p(o, "%s%s", n++ ? ", " : "Rules of op=scan for it: ", g_avr.r[i].name);
    if (n) av_p(o, "\n");
}
static int av_alnum(int c) { return isalnum(c) || c == '_'; }
/* roda as regras do tipo kind sobre os bytes e soma os sinais em r */
static void av_rules_run(AvRes *r, int kind, const uint8_t *p, size_t n) {
    if (!av_rules_init() || n < 3) return;
    /* mapa de bits das ancoras deste tipo de arquivo (8 KB, cabe no cache): quase toda posicao para aqui. Refeito quando muda o tipo ou a lista */
    uint64_t *map = g_av_map;
    if (g_av_mk != kind || g_av_mn != g_avr.np) { memset(map, 0, sizeof g_av_map); g_av_mk = kind; g_av_mn = g_avr.np; for (int k = 0; k < g_avr.np; k++) { const AvPat *a = &g_avr.p[k]; if (a->rule >= g_avr.nr || !(g_avr.r[a->rule].kinds >> kind & 1)) continue; const unsigned h = AV_H3(a->b + a->anc); map[h >> 6] |= 1ull << (h & 63); } }
    uint64_t *hit = calloc((size_t)g_avr.nr, sizeof *hit); if (!hit) return;
    for (size_t i = 0; i + 3 <= n; i++) {
        const unsigned h = AV_H3(p + i);
        if (map[h >> 6] >> (h & 63) & 1) for (int k = g_avr.head[h]; k >= 0; k = g_avr.p[k].next) {
            const AvPat *a = &g_avr.p[k]; if (a->rule >= g_avr.nr) continue;
            const AvRule *u = &g_avr.r[a->rule];
            if ((hit[a->rule] >> a->slot & 1) || !(u->kinds >> kind & 1) || i < (size_t)a->anc || n - (i - (size_t)a->anc) < (size_t)a->n || (u->max && (long long)n > u->max)) continue;
            const uint8_t *q = p + i - a->anc; int j = 0;
            for (; j < a->n; j++) if (a->m[j] && (a->fold ? av_lo(q[j]) : q[j]) != a->b[j]) break;
            if (j < a->n) continue;
            if (a->word && ((q > p && av_alnum(q[-1])) || (q + a->n < p + n && av_alnum(q[a->n])))) continue;
            hit[a->rule] |= 1ull << a->slot;
        }
        if (!(i & 0xFFFFF) && av_late()) { r->partial = 1; break; }
    }
    for (int i = 0; i < g_avr.nr; i++) {
        const AvRule *u = &g_avr.r[i];
        if (__builtin_popcountll(hit[i]) >= u->need && (hit[i] & u->must) == u->must) { av_hit(r, u->pts, u->known, u->name, "%s%s%s%s%s%s", u->note[0] ? u->note : "matches the rule", u->family[0] ? " [family: " : "", u->family, u->attack[0] ? u->family[0] ? "; " : " [" : "", u->attack, u->family[0] || u->attack[0] ? "]" : ""); }
    }
    free(hit);
}
