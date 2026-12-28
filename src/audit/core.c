/* ---------- audit/core.c: base do analisador de codigo (docs/audit.md) ----------
 * Texto crescente, arena, nomes unicos, arquivos, funcoes e achados. O modulo e defensivo: so le; nada do codigo analisado e executado, e o valor
 * de um segredo achado nunca sai inteiro. Depende apenas do analisador do indice (coder/parse.c: simbolos e intervalos), entao
 * tools/audittest o compila sozinho. Uma analise por vez: o estado fica em X. */
typedef struct { char *p; size_t n, cap; } SxB;
static void sx_add(SxB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2 + 256; b->p = (char *)realloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
__attribute__((format(printf, 2, 3))) static void sx_fmt(SxB *b, const char *f, ...) {
    char t[1600]; va_list ap; va_start(ap, f); const int n = vsnprintf(t, sizeof t, f, ap); va_end(ap);
    if (n > 0) sx_add(b, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
#define SX_PUSH(v, n, cap) (((n) == (cap) ? ((cap) = (cap) ? (cap) * 2 : 16, (v) = realloc((v), sizeof *(v) * (size_t)(cap))) : (void *)0), memset(&(v)[n], 0, sizeof *(v)), &(v)[(n)++])

/* ---- regras ---- */
enum { SG_INJ = 1, SG_MEM = 2, SG_SECRET = 4, SG_DEP = 8, SG_CONFIG = 16, SG_CONC = 32, SG_CRYPTO = 64, SG_ALL = 127 };
static const char *const g_sx_group[] = {"injection", "memory", "secrets", "dependencies", "config", "concurrency", "crypto"};
enum { SV_LOW, SV_MED, SV_HIGH, SV_CRIT };
static const char *const g_sx_sev[] = {"low", "medium", "high", "critical"};
static const char *const g_sx_conf[] = {"low", "medium", "high"};
/* classes de contaminacao: um bit por tipo de destino perigoso */
enum { TC_SQL = 1, TC_CMD = 2, TC_CODE = 4, TC_XSS = 8, TC_PATH = 16, TC_URL = 32, TC_DESER = 64, TC_REDIR = 128, TC_TMPL = 256, TC_NOSQL = 512, TC_LDAP = 1024, TC_FMT = 2048, TC_MEM = 4096, TC_ALL = 8191 };
/* quem controla uma entrada local (argumento, arquivo, terminal) ja tem a conta do usuario: caminho e URL nao contam */
#define TC_LOCAL (TC_CMD | TC_CODE | TC_SQL | TC_DESER | TC_FMT | TC_MEM)
#define TC_DOM (TC_XSS | TC_CODE | TC_REDIR)
#define SX_RULES(R) \
 R(SQL, "sql-injection", 89, SV_CRIT, SG_INJ, "outside data becomes part of an SQL command", "keep the SQL text constant and pass the values as parameters (?, %s, $1); for a table or column name, choose it from a fixed list") \
 R(CMD, "command-injection", 78, SV_CRIT, SG_INJ, "outside data becomes part of a shell command", "call the program without a shell, with a list of arguments (subprocess.run([...]), execFile, exec.Command(name, args...), execv), and put -- before a value that may start with a dash") \
 R(CODE, "code-injection", 94, SV_CRIT, SG_INJ, "outside data is run as code", "do not evaluate the data: parse it (JSON, ast.literal_eval) or map allowed names to functions") \
 R(XSS, "xss", 79, SV_HIGH, SG_INJ, "outside data reaches HTML without escaping", "use textContent or an auto-escaping template, or escape at the point of output (html.escape, htmlspecialchars); sanitize when HTML is really wanted") \
 R(PATH, "path-traversal", 22, SV_HIGH, SG_INJ, "outside data chooses a file path", "resolve the final path and refuse it when it is not inside the base folder, or keep only the base name; better, map an id to a stored name") \
 R(URL, "ssrf", 918, SV_HIGH, SG_INJ, "outside data chooses the address the server connects to", "accept only hosts from a fixed list, refuse private and link-local addresses after resolving, and do not follow redirects") \
 R(DESER, "unsafe-deserialization", 502, SV_CRIT, SG_INJ, "outside data is deserialized by a format that can run code", "use a data-only format (JSON, yaml.safe_load), or verify an HMAC before loading") \
 R(REDIR, "open-redirect", 601, SV_MED, SG_INJ, "outside data chooses where the user is sent", "redirect only to local paths (one leading slash, not two) or to addresses from a fixed list") \
 R(TMPL, "template-injection", 1336, SV_CRIT, SG_INJ, "outside data is used as the template text", "keep the template constant and pass the data as a variable") \
 R(NOSQL, "nosql-injection", 943, SV_HIGH, SG_INJ, "a request object becomes part of a database filter, so an operator such as $ne can be sent", "convert each field to the expected type (String(x)) or validate the body with a schema before the query") \
 R(LDAP, "ldap-injection", 90, SV_HIGH, SG_INJ, "outside data becomes part of an LDAP or XPath expression", "escape the value with the library's filter escaper, or use variables") \
 R(FMT, "format-string", 134, SV_HIGH, SG_MEM, "the format string is not constant", "pass a constant format and the text as an argument: printf(\"%s\", s)") \
 R(OVF, "buffer-overflow", 787, SV_CRIT, SG_MEM, "a copy can write past the end of the buffer", "bound the copy by the size of the destination (snprintf(dst, sizeof dst, ...)) and refuse input that does not fit") \
 R(OVFN, "unchecked-length", 787, SV_HIGH, SG_MEM, "a length or index from outside is used without a limit check", "compare it with the size of the buffer (and with zero, if signed) before using it") \
 R(OFF1, "off-by-one", 193, SV_HIGH, SG_MEM, "the last index is one past the end of the buffer", "use < size in the loop, or read at most sizeof buf - 1 bytes to leave room for the terminator") \
 R(UAF, "use-after-free", 416, SV_CRIT, SG_MEM, "memory is used after it was freed", "move the use before the free, or save what is needed first; set the pointer to NULL after freeing") \
 R(DFREE, "double-free", 415, SV_CRIT, SG_MEM, "the same memory is freed twice", "free in one place only and set the pointer to NULL after freeing") \
 R(LEAK, "resource-leak", 401, SV_LOW, SG_MEM, "a resource is not released on this path", "release it before this return (a single cleanup label helps)") \
 R(NULLP, "null-dereference", 476, SV_MED, SG_MEM, "a pointer known to be NULL is used", "return or handle the error before this use; check the condition, it may be inverted") \
 R(NOCHK, "unchecked-allocation", 690, SV_LOW, SG_MEM, "the result of an allocation is used without a NULL check", "check the pointer and handle the failure") \
 R(SIZEP, "sizeof-pointer", 467, SV_HIGH, SG_MEM, "sizeof of a pointer is used where the size of the data was meant", "use sizeof *p times the count, or pass the length along") \
 R(RETL, "return-local-address", 562, SV_HIGH, SG_MEM, "the address of a local array is returned", "let the caller pass the buffer, or allocate it") \
 R(INTO, "allocation-overflow", 190, SV_HIGH, SG_MEM, "a size from outside is multiplied inside an allocation, so it can wrap around", "limit the count first, or use calloc or reallocarray, which check the product") \
 R(MISM, "mismatched-release", 762, SV_MED, SG_MEM, "memory is released with the wrong function", "pair malloc with free, new with delete, new[] with delete[]") \
 R(LOCKL, "lock-not-released", 667, SV_HIGH, SG_CONC, "a lock is still held on this path", "unlock before this exit, or use a scoped form (lock_guard, with, defer, try/finally)") \
 R(DLOCK, "double-lock", 667, SV_HIGH, SG_CONC, "a lock already held is taken again, so the thread waits for itself", "split the function in a locked and an unlocked part") \
 R(ORDER, "lock-order", 833, SV_HIGH, SG_CONC, "two locks are taken in opposite orders, which can deadlock", "take the locks in one fixed order everywhere") \
 R(RACE, "data-race", 362, SV_HIGH, SG_CONC, "shared data is changed without the lock", "hold the same lock in every access, or use an atomic") \
 R(CONDIF, "wait-without-loop", 667, SV_MED, SG_CONC, "a condition variable is waited on outside a loop; a spurious wake-up continues with the condition false", "wait inside while (!condition)") \
 R(SIGN, "unsafe-signal-handler", 479, SV_MED, SG_CONC, "a signal handler calls a function that is not safe there", "only set a volatile sig_atomic_t flag (or write to a pipe) in the handler and do the work in the main loop") \
 R(TOCTOU, "check-then-use", 367, SV_MED, SG_CONC, "a file is checked and then opened by name; it can be replaced in between", "open first and check the descriptor (fstat), with O_NOFOLLOW or O_EXCL when needed") \
 R(TMPF, "insecure-temp-file", 377, SV_MED, SG_CONC, "a temporary name is predictable or can be taken by someone else first", "use mkstemp, tempfile.NamedTemporaryFile or os.CreateTemp") \
 R(SECRET, "hardcoded-secret", 798, SV_HIGH, SG_SECRET, "a secret is written in the code", "revoke it, since it stays in the history, and read the new one from the environment or a secret store") \
 R(SECFILE, "secret-file-in-git", 538, SV_HIGH, SG_SECRET, "a file that usually holds secrets is tracked by git", "git rm --cached it, add it to .gitignore and replace the secrets, since they stay in the history") \
 R(DEP, "vulnerable-dependency", 1395, SV_HIGH, SG_DEP, "a dependency version with a known vulnerability", "upgrade to the fixed version and update the lock file") \
 R(DEPSRC, "insecure-dependency-source", 829, SV_MED, SG_DEP, "code is fetched over an insecure channel or run without a check", "use https, pin the version and check a hash") \
 R(TLS, "tls-verification-off", 295, SV_HIGH, SG_CONFIG, "the certificate of the other side is not verified", "leave verification on; for a private authority, pass its certificate") \
 R(DEBUG, "debug-enabled", 489, SV_MED, SG_CONFIG, "debug mode is on in the code", "turn it on by an environment variable, off by default; a debug console runs code") \
 R(CORS, "permissive-cors", 942, SV_MED, SG_CONFIG, "any site can read responses with the user's credentials", "answer only origins from a fixed list") \
 R(XXE, "xml-external-entities", 611, SV_HIGH, SG_CONFIG, "the XML parser resolves external entities", "turn DTDs and external entities off (or use defusedxml)") \
 R(PRIV, "excessive-privilege", 250, SV_HIGH, SG_CONFIG, "a container or workload gets control of the host", "drop privileged and the docker socket; add only the capability needed") \
 R(EXPOSED, "exposed-service", 284, SV_HIGH, SG_CONFIG, "a sensitive service or store is open to everyone", "restrict it to the addresses or accounts that need it") \
 R(PERM, "world-writable", 732, SV_MED, SG_CONFIG, "permissions let every user change the file", "use 0600 or 0644 (0700 or 0755 for folders)") \
 R(CI, "ci-injection", 94, SV_HIGH, SG_CONFIG, "text written by anyone reaches a script of the pipeline", "pass the value through env: and use \"$VAR\" in the script; do not check out untrusted code in pull_request_target") \
 R(SHVAR, "dangerous-shell", 78, SV_HIGH, SG_INJ, "the script runs or deletes something built from an unchecked variable", "do not use eval; quote the variable and refuse the empty value (${VAR:?})") \
 R(HASH, "weak-password-hash", 916, SV_HIGH, SG_CRYPTO, "a fast hash protects a password", "use Argon2id, scrypt or bcrypt (AuthRef password)") \
 R(CIPHER, "weak-cipher", 327, SV_HIGH, SG_CRYPTO, "a broken cipher or mode", "use AES-GCM or ChaCha20-Poly1305 with a new nonce for each message") \
 R(RAND, "predictable-token", 338, SV_HIGH, SG_CRYPTO, "a secret value comes from a predictable generator", "use secrets, crypto.randomBytes, crypto/rand, SecureRandom or getrandom") \
 R(JWT, "token-not-verified", 347, SV_CRIT, SG_CRYPTO, "a token is accepted without checking its signature", "verify the signature with a fixed list of algorithms (AuthRef jwt)") \
 R(EXT, "external-analyzer", 0, SV_MED, SG_MEM, "reported by an installed analyzer", "read the message of the analyzer")
#define R(e, id, cwe, sev, grp, title, fix) SR_##e,
enum { SX_RULES(R) SR_N };
#undef R
typedef struct { const char *id; int cwe, sev, group; const char *title, *fix; } SxRule;
#define R(e, id, cwe, sev, grp, title, fix) {id, cwe, sev, grp, title, fix},
static const SxRule g_sx_rule[] = {SX_RULES(R)};
#undef R

/* ---- dados da analise ---- */
enum { T_ID = 1, T_NUM, T_STR, T_P };
typedef struct { const char *s; uint32_t n, off; int line, mt; uint32_t op; uint8_t t, nl, q; } SxTok;      /* q = aspas do texto; op = pontuacao de ate 4 caracteres */
#define O1(a) ((uint32_t)(unsigned char)(a))
#define O2(a, b) (O1(a) | O1(b) << 8)
#define O3(a, b, c) (O2(a, b) | O1(c) << 16)
#define SX_NP 8
enum { VF_CONST = 1, VF_SQL = 2, VF_HTML = 4, VF_WEAK = 8, VF_LOCAL = 16, VF_STR = 32, VF_OBJ = 64, VF_CREDS = 128 };
typedef struct { uint16_t cls, pc[SX_NP]; uint8_t fl; int tr, ptr; } SxVal;      /* cls: classes em que o valor e perigoso; pc: idem, se o parametro i for */
enum { PS_ALLOC = 1, PS_FREED = 2, PS_NULL = 4, PS_OTHER = 8 };
enum { XF_ARR = 1, XF_PTR = 2, XF_STATIC = 4, XF_ESC = 8, XF_ATOMIC = 16, XF_MAP = 32, XF_REASSIGNED = 64, XF_PARAM = 128, XF_FILE = 256, XF_NEW = 512, XF_CHECKED = 1024, XF_DECL = 2048, XF_NUM = 4096, XF_NEWARR = 8192, XF_VLA = 16384 };
typedef struct { const char *k; SxVal v; int ps, fl, id, aline, fline, depth; long buf, el, ub; const char *lenof; } SxVar;
typedef struct { SxVar *v; int n, cap, dead, nlk, ndefer; const char *lk[8]; int lkl[8]; const char *defer[8]; } SxState;
typedef struct { int k, rule, fn, tok, file, line, ptr; uint16_t bit; uint8_t fl; } SxSink;
typedef struct { const char *name, *cls; int file, sym, t0, t1, p0, p1, expr, b0, b1, np, line, isctor; const char *pn[SX_NP]; int pt[SX_NP]; const char *deco; size_t ndeco;
                 SxSink *sink; int nsink, csink; SxVal ret; uint16_t outc[SX_NP], cleans[SX_NP]; int outtr[SX_NP]; uint8_t frees[SX_NP], esc[SX_NP], deref[SX_NP], retalloc, retfile, noret, exits, reach;
                 const char *acq[6]; int nacq; const char *clk[6]; int nclk, called; int hret; } SxFn;
typedef struct { char *path, *rel, *text; size_t n; int lang, scope, test, big; SxTok *tk; int nt, ct; CoderFile cf; int *fnat; SxState gs; int *sup; const char **supr; int nsup, csup; int hasreq, hascp, hasmongo, hasthread; } SxFile;
typedef struct { int prev, file, line; const char *note; } SxTr;
typedef struct { int file, line; const char *note; } SxStep;
typedef struct { int rule, sev, conf, file, line, nst, more; char *what; SxStep *st; const char *tool, *also; char id[12]; } SxFind;
typedef struct { const char *k; long v; const char *body; size_t nb; int state; } SxMac;
typedef struct { const char *a, *b; int file, line, fn; } SxPair;
typedef struct { const char *k; int fn, file, line, wr, rmw, nlk; const char *lk[6]; } SxAcc;
typedef struct { const char *name; int file, line, many; } SxThr;
typedef struct { const char *k; SxVal v; } SxFld;
typedef struct {
    SxFile *f; int nf, cf; SxFn *fn; int nfn, cfn; SxTr *tr; int ntr, ctr; SxFind *r; int nr, cr;
    SxMac *mac; int nmac, cmac; SxMac *fld; int nfld, cfld; SxFld *cl; int ncl, ccl; SxPair *lp; int nlp, clp; SxAcc *acc; int nacc, cacc; SxThr *thr; int nthr, cthr; SxThr *sig; int nsig, csig;
    char **blk; int nblk, cblk; size_t bused; const char **ih; size_t nih, cih; int *fnh; int nfnh;
    int report, changed, groups, skipped, toobig, unread, truncated, nid; long long lines; char root[4200]; double t0, tmax; SxB note;
} SxX;
static SxX *X;
static double sx_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
#define SX_BLK (1u << 20)
static void *sx_new(size_t n) {
    n = (n + 7) & ~(size_t)7;
    if (!X->nblk || X->bused + n > SX_BLK) { char **s = SX_PUSH(X->blk, X->nblk, X->cblk); *s = (char *)calloc(1, n > SX_BLK ? n : SX_BLK); X->bused = 0; }
    void *p = X->blk[X->nblk - 1] + X->bused; X->bused += n; return p;
}
/* nome unico: a comparacao de nomes vira comparacao de ponteiros */
static const char *sx_in(const char *s, size_t n) {
    if (X->nih * 2 >= X->cih) {
        const size_t oc = X->cih; const char **o = X->ih; X->cih = oc ? oc * 2 : 8192; X->ih = (const char **)calloc(X->cih, sizeof *X->ih);
        for (size_t i = 0; i < oc; i++) if (o[i]) { size_t h = cp_hash(o[i], strlen(o[i]), 2166136261u) & (X->cih - 1); while (X->ih[h]) h = (h + 1) & (X->cih - 1); X->ih[h] = o[i]; }
        free(o);
    }
    size_t h = cp_hash(s, n, 2166136261u) & (X->cih - 1);
    while (X->ih[h]) { if (!strncmp(X->ih[h], s, n) && !X->ih[h][n]) return X->ih[h]; h = (h + 1) & (X->cih - 1); }
    char *d = (char *)sx_new(n + 1); memcpy(d, s, n); d[n] = 0; X->ih[h] = d; X->nih++; return d;
}
static const char *sx_ins(const char *s) { return sx_in(s, strlen(s)); }
__attribute__((format(printf, 1, 2))) static const char *sx_note(const char *f, ...) { char t[300]; va_list ap; va_start(ap, f); vsnprintf(t, sizeof t, f, ap); va_end(ap); return sx_ins(t); }
static int sx_word(const char *list, const char *w, size_t n) {      /* w e uma das palavras de list, separadas por espaco? */
    if (!n) return 0;
    for (const char *p = list; *p;) { while (*p == ' ') p++; const size_t l = strcspn(p, " "); if (l == n && !memcmp(p, w, n)) return 1; p += l; }
    return 0;
}
#define sx_inl(list, w) sx_word(list, w, strlen(w))
static int sx_ends(const char *s, const char *e) { const size_t a = strlen(s), b = strlen(e); return a >= b && !strcmp(s + a - b, e); }
static const char *sx_cistr(const char *h, size_t n, const char *w) { const size_t l = strlen(w); for (size_t i = 0; i + l <= n; i++) if (!strncasecmp(h + i, w, l)) return h + i; return NULL; }
static int sx_c(int L) { return L == CL_C || L == CL_CPP; }
static int sx_js(int L) { return L == CL_JS || L == CL_TS || L == CL_HTML; }

/* ---- linhas e achados ---- */
static const char *sx_line(const SxFile *f, int line, size_t *n) {
    const char *p = f->text, *e = p + f->n;
    while (--line > 0 && p < e) { const char *q = memchr(p, '\n', (size_t)(e - p)); if (!q) { p = e; break; } p = q + 1; }
    const char *q = p < e ? memchr(p, '\n', (size_t)(e - p)) : NULL; if (!q) q = e;
    while (p < q && (*p == ' ' || *p == '\t')) p++;
    while (q > p && isspace((unsigned char)q[-1])) q--;
    *n = (size_t)(q - p); return p;
}
static int sx_suppressed(const SxFile *f, int line, const char *rule) {
    for (int i = 0; i < f->nsup; i++) if ((f->sup[i] == line || f->sup[i] == line - 1) && (!f->supr[i][0] || strstr(f->supr[i], rule))) return 1;
    return 0;
}
/* um achado por regra, arquivo e linha; o repetido fica com a maior confianca e conta em more */
static SxFind *sx_report(int rule, int file, int line, int sev, int conf, const char *what) {
    if (!X->report || !(X->groups & g_sx_rule[rule].group)) return NULL;
    SxFile *f = &X->f[file];
    if (!f->scope || sx_suppressed(f, line, g_sx_rule[rule].id)) return NULL;
    if (sev < 0) sev = g_sx_rule[rule].sev;
    if (f->test && conf > 0 && rule != SR_EXT) conf--;      /* codigo de teste: quase sempre de proposito */
    for (int i = 0; i < X->nr; i++) if (X->r[i].rule == rule && X->r[i].file == file && X->r[i].line == line) {
        SxFind *o = &X->r[i]; o->more++;
        if (conf <= o->conf) return NULL;
        o->conf = conf; o->sev = sev; o->what = (char *)sx_ins(what); o->nst = 0; return o;
    }
    SxFind *r = SX_PUSH(X->r, X->nr, X->cr);
    r->rule = rule; r->file = file; r->line = line; r->sev = sev; r->conf = conf; r->what = (char *)sx_ins(what);
    return r;
}
static int sx_trace(int prev, int file, int line, const char *note) {
    for (int p = prev, k = 0; p && k < 40; p = X->tr[p].prev, k++) if (X->tr[p].file == file && X->tr[p].line == line && X->tr[p].note == note) return prev;      /* laco: nao cresce */
    if (!X->ntr) (void)SX_PUSH(X->tr, X->ntr, X->ctr);
    SxTr *t = SX_PUSH(X->tr, X->ntr, X->ctr); t->prev = prev; t->file = file; t->line = line; t->note = note; return X->ntr - 1;
}
static void sx_steps(SxFind *r, int tr) {      /* acrescenta ao achado o caminho que termina em tr, do comeco para o fim */
    int v[24], n = 0; for (int p = tr; p && n < 24; p = X->tr[p].prev) v[n++] = p;
    SxStep *s = (SxStep *)sx_new(sizeof(SxStep) * (size_t)(r->nst + n + 1)); if (r->nst) memcpy(s, r->st, sizeof *s * (size_t)r->nst);
    while (n--) { const SxTr *t = &X->tr[v[n]]; s[r->nst++] = (SxStep){t->file, t->line, t->note}; }
    r->st = s;
}
