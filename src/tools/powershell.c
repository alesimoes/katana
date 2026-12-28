/* ---------- ferramenta PowerShell (docs/tools.md) ----------
 * Roda o comando com pwsh (ou powershell) se estiver no PATH, pelo mesmo ajudante do Bash (tool_run_command). */
static const char CT_POWERSHELL_DESC[] =
    "Runs a PowerShell command with pwsh (or powershell) and returns its output and exit code. 'timeout' is in "
    "milliseconds (default 120000, maximum 600000). Each call starts a fresh process. Background mode is not "
    "supported here. Fails with an error when PowerShell is not installed; use Bash then.";
static const char CT_POWERSHELL_PROPS[] =
    "\"command\": {\"type\": \"string\", \"description\": \"The PowerShell command to run.\"}, "
    "\"timeout\": {\"type\": \"integer\", \"description\": \"Timeout in milliseconds (default 120000, maximum 600000).\"}, "
    "\"run_in_background\": {\"type\": \"boolean\", \"description\": \"Not supported here; use Bash.\"}, "
    "\"description\": {\"type\": \"string\", \"description\": \"Short description of what the command does.\"}";
static const char CT_POWERSHELL_REQ[] = "\"command\"";

#ifdef _WIN32
static int ct_ps_which(const char *prog) { return win_which(prog, NULL, 0); }
/* direto, sem o sh: o comando vai em -EncodedCommand (UTF-16 em base64), que nao passa por regra de aspas nenhuma */
static void ct_ps_run(const char *exe, const char *cmd, int secs, char *out, size_t cap) {
    static const char pre[] = "$ProgressPreference='SilentlyContinue'; try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}\n";
    static const char post[] = "\nif (-not $?) { if ($LASTEXITCODE) { exit $LASTEXITCODE } exit 1 }\n";
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; static const char *const env[] = { "NO_COLOR", "1", NULL };
    const size_t n = strlen(cmd) + sizeof pre + sizeof post;
    char *s = (char *)malloc(n), *cl = NULL; wchar_t *w = (wchar_t *)malloc(n * sizeof *w); WinProc p; HT h; int rc = -1, to = 0, ir = 0;
    if (s && w) { snprintf(s, n, "%s%s%s", pre, cmd, post); const int k = MultiByteToWideChar(CP_UTF8, 0, s, -1, w, (int)n);
        const size_t nb = k > 0 ? (size_t)(k - 1) * 2 : 0; const unsigned char *u = (const unsigned char *)w;
        if (nb / 3 * 4 > 32000) snprintf(out, cap, "error: the command is too long for one PowerShell call (about 11000 characters); write it to a .ps1 file and run the file");
        else if ((cl = (char *)malloc(nb / 3 * 4 + 200)) != NULL) {
            size_t o = (size_t)sprintf(cl, "%s -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -OutputFormat Text -EncodedCommand ", exe);
            for (size_t i = 0; i < nb; i += 3) { const unsigned v = (unsigned)u[i] << 16 | (i + 1 < nb ? (unsigned)u[i + 1] << 8 : 0) | (i + 2 < nb ? u[i + 2] : 0);
                cl[o++] = B[v >> 18]; cl[o++] = B[v >> 12 & 63]; cl[o++] = i + 1 < nb ? B[v >> 6 & 63] : '='; cl[o++] = i + 2 < nb ? B[v & 63] : '='; }
            cl[o] = 0;
            if (!win_spawn(&p, cl, NULL, env, WP_OUT | WP_ERR_OUT)) snprintf(out, cap, "error: cannot start %s", exe);
            else {
                size_t L = g_budget < 6000 ? g_budget : 6000; if (L < 1500) L = 1500; if (L + 700 > cap) L = cap > 1500 ? cap - 700 : 800;
                ht_init(&h, L / 3, L - L / 3); g_ui_live = 1; g_live_total = 0;
                win_follow(&p, secs, &h, &rc, &to, &ir);
                g_ui_live = 0; run_report(cmd, &h, L, rc, to, ir, secs, out, cap);
            }
        } else snprintf(out, cap, "error: out of memory");
    } else snprintf(out, cap, "error: out of memory");
    free(s); free(w); free(cl);
}
#else
/* procura um programa executavel no PATH */
static int ct_ps_which(const char *prog) {
    const char *path = getenv("PATH");
    if (!path) return 0;
    char buf[4400];
    for (const char *p = path; *p; ) {
        size_t l = strcspn(p, ":");
        if (l && l + strlen(prog) + 2 < sizeof buf) {
            struct stat st;
            snprintf(buf, sizeof buf, "%.*s/%s", (int)l, p, prog);
            if (access(buf, X_OK) == 0 && stat(buf, &st) == 0 && S_ISREG(st.st_mode)) return 1;
        }
        p += l; if (*p == ':') p++;
    }
    return 0;
}
#endif
static void ct_powershell(const char *js, const char *end, char *out, size_t cap) {
    char *cmd = ct_str(js, end, "command");
    out[0] = 0;
    if (!cmd || !cmd[0]) { snprintf(out, cap, "error: missing command"); free(cmd); return; }
    if (ct_bool(js, end, "run_in_background")) { snprintf(out, cap, "error: run_in_background is not supported for PowerShell here; use Bash with run_in_background instead"); free(cmd); return; }
    const char *exe = ct_ps_which("pwsh") ? "pwsh" : ct_ps_which("powershell") ? "powershell" : NULL;
    if (!exe) { snprintf(out, cap, "error: PowerShell is not installed on this machine (neither pwsh nor powershell is on PATH); use the Bash tool instead"); free(cmd); return; }
    long long ms = ct_int(js, end, "timeout", 120000);
    if (ms <= 0) ms = 120000;
    if (ms > 600000) ms = 600000;
    const int secs = (int)((ms + 999) / 1000);
    if (!agent_act("executar o comando PowerShell", cmd)) { snprintf(out, cap, "error: the user denied this action"); free(cmd); return; }
#ifdef _WIN32
    ct_ps_run(exe, cmd, secs, out, cap);
    free(cmd);
#else
    const size_t cl = strlen(cmd);
    char *full = (char *)malloc(cl * 4 + 128);
    if (!full) { snprintf(out, cap, "error: out of memory"); free(cmd); return; }
    char *w = full + sprintf(full, "%s -NoProfile -NonInteractive -Command '", exe);
    for (const char *q = cmd; *q; q++) { if (*q == '\'') { memcpy(w, "'\\''", 4); w += 4; } else *w++ = *q; }
    *w++ = '\''; *w = 0;
    char args[64];
    snprintf(args, sizeof args, "{\"timeout_s\": %d}", secs);
    tool_run_command(full, args, args + strlen(args), out, cap);
    free(full); free(cmd);
#endif
}
