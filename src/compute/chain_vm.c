/* ---------- compute/chain_vm.c: nivel 4, maquina virtual de contrato didatica ----------
 * Mesmos codigos de operacao, pilha de 256 bits e memoria das redes de conta, com montador, rastro e custos de gas proximos dos reais
 * depois do EIP-2929 (acesso frio e quente, SSTORE com reembolso, expansao de memoria, regra dos 63/64, credito de 2300).
 * Fora: contratos pre-compilados, custo inicial da transacao, blobs. Limites da simulacao: 16 contas, 512 posicoes, 64 niveis de chamada. */
typedef struct { uint8_t a[20]; char name[24]; BcU bal; uint64_t nonce; const uint8_t *code; size_t nc; int warm; } BcVa;
typedef struct { int a, tr, warm; BcU k, v, orig; } BcVs;                    /* tr = armazenamento transitorio (some no fim da transacao) */
typedef struct { int na, ns; long long refund; BcVa a[16]; BcVs s[512]; } BcVw;
typedef struct { Bc *b; BcVw *w; long steps; int trace, limit, nlog; Buf log; uint8_t origin[20]; BcU price; const char *why; } BcVm;
typedef struct { uint8_t op; const char *name; int8_t in, out; short gas; } BcOp;
static const BcOp BC_OPS[] = {
    {0x00,"STOP",0,0,0},{0x01,"ADD",2,1,3},{0x02,"MUL",2,1,5},{0x03,"SUB",2,1,3},{0x04,"DIV",2,1,5},{0x05,"SDIV",2,1,5},{0x06,"MOD",2,1,5},{0x07,"SMOD",2,1,5},{0x08,"ADDMOD",3,1,8},{0x09,"MULMOD",3,1,8},{0x0a,"EXP",2,1,10},{0x0b,"SIGNEXTEND",2,1,5},
    {0x10,"LT",2,1,3},{0x11,"GT",2,1,3},{0x12,"SLT",2,1,3},{0x13,"SGT",2,1,3},{0x14,"EQ",2,1,3},{0x15,"ISZERO",1,1,3},{0x16,"AND",2,1,3},{0x17,"OR",2,1,3},{0x18,"XOR",2,1,3},{0x19,"NOT",1,1,3},{0x1a,"BYTE",2,1,3},{0x1b,"SHL",2,1,3},{0x1c,"SHR",2,1,3},{0x1d,"SAR",2,1,3},
    {0x20,"KECCAK256",2,1,30},{0x30,"ADDRESS",0,1,2},{0x31,"BALANCE",1,1,0},{0x32,"ORIGIN",0,1,2},{0x33,"CALLER",0,1,2},{0x34,"CALLVALUE",0,1,2},{0x35,"CALLDATALOAD",1,1,3},{0x36,"CALLDATASIZE",0,1,2},{0x37,"CALLDATACOPY",3,0,3},{0x38,"CODESIZE",0,1,2},{0x39,"CODECOPY",3,0,3},{0x3a,"GASPRICE",0,1,2},
    {0x3b,"EXTCODESIZE",1,1,0},{0x3d,"RETURNDATASIZE",0,1,2},{0x3e,"RETURNDATACOPY",3,0,3},{0x3f,"EXTCODEHASH",1,1,0},{0x41,"COINBASE",0,1,2},{0x42,"TIMESTAMP",0,1,2},{0x43,"NUMBER",0,1,2},{0x45,"GASLIMIT",0,1,2},{0x46,"CHAINID",0,1,2},{0x47,"SELFBALANCE",0,1,5},
    {0x50,"POP",1,0,2},{0x51,"MLOAD",1,1,3},{0x52,"MSTORE",2,0,3},{0x53,"MSTORE8",2,0,3},{0x54,"SLOAD",1,1,0},{0x55,"SSTORE",2,0,0},{0x56,"JUMP",1,0,8},{0x57,"JUMPI",2,0,10},{0x58,"PC",0,1,2},{0x59,"MSIZE",0,1,2},{0x5a,"GAS",0,1,2},{0x5b,"JUMPDEST",0,0,1},{0x5c,"TLOAD",1,1,100},{0x5d,"TSTORE",2,0,100},{0x5e,"MCOPY",3,0,3},{0x5f,"PUSH0",0,1,2},
    {0xa0,"LOG0",2,0,375},{0xa1,"LOG1",3,0,750},{0xa2,"LOG2",4,0,1125},{0xa3,"LOG3",5,0,1500},{0xa4,"LOG4",6,0,1875},
    {0xf0,"CREATE",3,1,32000},{0xf1,"CALL",7,1,0},{0xf3,"RETURN",2,0,0},{0xf4,"DELEGATECALL",6,1,0},{0xf5,"CREATE2",4,1,32000},{0xfa,"STATICCALL",6,1,0},{0xfd,"REVERT",2,0,0},{0xfe,"INVALID",0,0,0} };
static int bc_opinfo(int op, BcOp *o, char nm[16]) {
    if (op >= 0x60 && op <= 0x9f) { const int p = op < 0x80, d = op < 0x90, k = p ? op - 0x5f : d ? op - 0x7f : op - 0x8f; snprintf(nm, 16, "%s%d", p ? "PUSH" : d ? "DUP" : "SWAP", k); *o = (BcOp){(uint8_t)op, nm, (int8_t)(p ? 0 : d ? k : k + 1), (int8_t)(p ? 1 : k + 1), 3}; return 1; }
    for (size_t i = 0; i < sizeof BC_OPS / sizeof BC_OPS[0]; i++) if (BC_OPS[i].op == op) { *o = BC_OPS[i]; snprintf(nm, 16, "%s", o->name); return 1; }
    return 0;
}

/* ---- montador: OPCODE, PUSH valor (tamanho minimo), PUSHn valor, rotulo:, @rotulo, $conta, ; comentario ---- */
static int bc_asm(Bc *b, const char *s, const BcVw *w, BcBytes *o) {
    struct { char n[40]; size_t at; } lab[128], use[256]; int nl = 0, nu = 0, bare = 0, width = -1;
    while (*s) {
        if (isspace((unsigned char)*s)) { s++; continue; }
        if (*s == ';') { while (*s && *s != '\n') s++; continue; }
        char t[90]; size_t n = strcspn(s, " \t\r\n;"); if (n > 88) return bc_fail(b, "assembly: token too long"); memcpy(t, s, n); t[n] = 0; s += n;
        if (t[n - 1] == ':') { t[n - 1] = 0; if (nl == 128 || n > 39) return bc_fail(b, "assembly: too many or too long labels"); strcpy(lab[nl].n, t); lab[nl++].at = o->n; bc_put(o, 0x5b); continue; }
        if (*t == '@') { if (nu == 256 || n > 39) return bc_fail(b, "assembly: too many label uses"); bc_put(o, 0x61); strcpy(use[nu].n, t + 1); use[nu++].at = o->n; bc_put(o, 0); bc_put(o, 0); bare = 0; continue; }
        if (*t == '$') { int f = -1; for (int i = 0; w && i < w->na; i++) if (!strcmp(w->a[i].name, t + 1)) f = i; if (f < 0) return bc_fail(b, "assembly: unknown account %.40s", t); bc_put(o, 0x73); bc_add(o, w->a[f].a, 20); bare = 0; continue; }
        BcU v; if (isdigit((unsigned char)*t)) {
            if (!bc_uparse(t, &v)) return bc_fail(b, "assembly: bad number %.60s", t);
            uint8_t x[32]; bc_ube32(v, x); int k = 32; while (k > 0 && !x[32 - k]) k--;
            if (width > 0) { if (k > width) return bc_fail(b, "assembly: %.60s does not fit in PUSH%d", t, width); k = width; }
            if (!k) bc_put(o, 0x5f); else { bc_put(o, 0x5fu + (unsigned)k); bc_add(o, x + 32 - k, (size_t)k); }
            bare = 0; width = -1; continue;
        }
        if (bare || width > 0) return bc_fail(b, "assembly: PUSH without a value before %.40s", t);
        for (char *p = t; *p; p++) *p = (char)toupper((unsigned char)*p);
        if (!strcmp(t, "PUSH")) { bare = 1; continue; }
        if (!strcmp(t, "SHA3")) strcpy(t, "KECCAK256");
        int op = -1; BcOp q; char nm[16]; for (int i = 0; i < 256 && op < 0; i++) if (bc_opinfo(i, &q, nm) && !strcmp(nm, t)) op = i;
        if (op < 0) return bc_fail(b, "assembly: unknown instruction %.40s", t);
        if (op >= 0x60 && op <= 0x7f) { width = op - 0x5f; continue; }
        bc_put(o, (unsigned)op);
    }
    if (bare || width > 0) return bc_fail(b, "assembly: PUSH without a value at the end");
    for (int i = 0; i < nu; i++) { int f = -1; for (int j = 0; j < nl; j++) if (!strcmp(lab[j].n, use[i].n)) f = j; if (f < 0) return bc_fail(b, "assembly: label %.40s not defined", use[i].n); o->p[use[i].at] = (uint8_t)(lab[f].at >> 8); o->p[use[i].at + 1] = (uint8_t)lab[f].at; }
    return o->n <= 24576 ? 1 : bc_fail(b, "code over 24576 bytes");
}

/* ---- estado ---- */
static BcVw *bc_vw_copy(const BcVw *w) { const size_t n = offsetof(BcVw, s) + sizeof(BcVs) * (size_t)w->ns; BcVw *c = malloc(n); if (!c) die("sem memoria"); memcpy(c, w, n); return c; }
static void bc_vw_back(BcVw *w, const BcVw *c) { memcpy(w, c, offsetof(BcVw, s) + sizeof(BcVs) * (size_t)c->ns); }
static int bc_va(BcVm *m, const uint8_t a[20], int make) { BcVw *w = m->w; for (int i = 0; i < w->na; i++) if (!memcmp(w->a[i].a, a, 20)) return i; if (!make) return -1; if (w->na == 16) { m->limit = 1; return -1; } BcVa *x = &w->a[w->na]; memset(x, 0, sizeof *x); memcpy(x->a, a, 20); return w->na++; }
static BcVs *bc_slot(BcVm *m, int a, int tr, BcU k) { BcVw *w = m->w; for (int i = 0; i < w->ns; i++) if (w->s[i].a == a && w->s[i].tr == tr && !bc_ucmp(w->s[i].k, k)) return &w->s[i]; if (w->ns == 512) { m->limit = 1; return NULL; } BcVs *s = &w->s[w->ns++]; memset(s, 0, sizeof *s); s->a = a; s->tr = tr; s->k = k; return s; }
static int bc_neg(BcU a) { return (int)(a.w[3] >> 63); }
static BcU bc_uneg(BcU a) { return bc_usub(bc_u(0), a); }
static BcU bc_abs(BcU a) { return bc_neg(a) ? bc_uneg(a) : a; }
static int bc_scmp(BcU a, BcU c) { return bc_neg(a) != bc_neg(c) ? (bc_neg(a) ? -1 : 1) : bc_ucmp(a, c); }
static int bc_big(BcU a) { return a.w[1] || a.w[2] || a.w[3] || a.w[0] > (1u << 20); }
static void bc_uaddr(BcU a, uint8_t o[20]) { uint8_t t[32]; bc_ube32(a, t); memcpy(o, t + 12, 20); }

enum { VC_CALL, VC_DELEGATE, VC_STATIC, VC_CREATE };
typedef struct { int kind, depth, self, code, ro; uint8_t caller[20]; BcU value; const uint8_t *data; size_t nd; const uint8_t *init; size_t ni; long long gas; BcBytes ret; } BcVf;
static int bc_vm_exec(BcVm *m, BcVf *f);      /* 1 certo, 0 REVERT, -1 falha (gasta todo o gas) */

/* transfere o valor, roda e desfaz tudo se nao deu certo */
static int bc_vm_call(BcVm *m, BcVf *f, int from) {
    BcVw *snap = bc_vw_copy(m->w), *w = m->w; int r = 1;
    if (f->kind != VC_DELEGATE && f->kind != VC_STATIC && !bc_uz(f->value)) { if (from < 0 || bc_ucmp(w->a[from].bal, f->value) < 0) { free(snap); m->why = "balance too low for the value sent"; return 0; } w->a[from].bal = bc_usub(w->a[from].bal, f->value); w->a[f->self].bal = bc_uadd(w->a[f->self].bal, f->value, NULL); }
    const size_t lg = m->log.n; const int nlog = m->nlog; if (f->kind == VC_CREATE || w->a[f->code].nc) r = bc_vm_exec(m, f);
    if (r == 1 && f->kind == VC_CREATE) { const long long c = 200 * (long long)f->ret.n; if (f->ret.n > 24576 || c > f->gas) { r = -1; m->why = "deployed code too large or not enough gas for it"; } else { f->gas -= c; w->a[f->self].code = bc_own(m->b, &f->ret); w->a[f->self].nc = (size_t)(c / 200); } }
    if (r != 1) { bc_vw_back(w, snap); m->log.n = lg; m->nlog = nlog; if (m->log.p) m->log.p[lg] = 0; }
    if (r < 0) { f->gas = 0; bc_bfree(&f->ret); }
    free(snap); return r;
}
static int bc_vm_exec(BcVm *m, BcVf *f) {
    BcVw *w = m->w; const uint8_t *code = f->kind == VC_CREATE ? f->init : w->a[f->code].code; const size_t nc = f->kind == VC_CREATE ? f->ni : w->a[f->code].nc;
    BcU *st = malloc(sizeof(BcU) * 1024); uint8_t *jd = calloc(1, nc + 1), *mem = NULL; if (!st || !jd) die("sem memoria"); size_t msz = 0, pc = 0; int sp = 0, r = -1; BcBytes rd = {0}; uint8_t t[32];
    for (size_t i = 0; i < nc; i++) { if (code[i] == 0x5b) jd[i] = 1; if (code[i] >= 0x60 && code[i] <= 0x7f) i += (size_t)(code[i] - 0x5f); }
#define BAD(x) do { m->why = x; goto done; } while (0)
#define USE(g) do { const long long g_ = (g); if (f->gas < g_) BAD("out of gas"); f->gas -= g_; } while (0)
#define WORDS(n) (((long long)(n) + 31) / 32)
/* expande a memoria para [o, o+l) e cobra */
#define MEM(o, l) do { const BcU o_ = (o), l_ = (l); if (!bc_uz(l_)) { if (bc_big(o_) || bc_big(l_)) BAD("out of gas (memory over 1 MB in this simulation)"); const long long n_ = WORDS(o_.w[0] + l_.w[0]), c_ = (long long)(msz / 32); if (n_ > c_) { USE(3 * (n_ - c_) + n_ * n_ / 512 - c_ * c_ / 512); mem = realloc(mem, (size_t)n_ * 32); if (!mem) die("sem memoria"); memset(mem + msz, 0, (size_t)n_ * 32 - msz); msz = (size_t)n_ * 32; } } } while (0)
#define POP() st[--sp]
#define PUSH(x) st[sp++] = (x)
    for (;;) {
        const int op = pc < nc ? code[pc] : 0; BcOp q; char nm[16]; if (!bc_opinfo(op, &q, nm)) BAD("invalid opcode");
        if (sp < q.in) BAD("stack underflow");
        if (sp - q.in + q.out > 1024) BAD("stack overflow");
        if (++m->steps > 2000000) { m->limit = 1; BAD("step limit of the simulation"); }
        if (m->trace && m->steps <= 200) { char d[80]; bc_p(m->b, "%*s%04zx %-14s gas %lld%s%s\n", 2 * f->depth, "", pc, nm, f->gas, sp ? " top " : "", sp ? bc_udec(st[sp - 1], d) : ""); }
        USE(q.gas); pc++; BcU a, c, d; int ai;
        if (op >= 0x60 && op <= 0x7f) { const size_t k = (size_t)(op - 0x5f); uint8_t x[32] = {0}; for (size_t i = 0; i < k; i++) x[32 - k + i] = pc + i < nc ? code[pc + i] : 0; PUSH(bc_ube(x, 32)); pc += k; continue; }
        if (op >= 0x80 && op <= 0x8f) { a = st[sp - 1 - (op - 0x80)]; PUSH(a); continue; }
        if (op >= 0x90 && op <= 0x9f) { const int k = sp - 2 - (op - 0x90); a = st[k]; st[k] = st[sp - 1]; st[sp - 1] = a; continue; }
        if (f->ro && (op == 0x55 || op == 0x5d || (op >= 0xa0 && op <= 0xa4) || op == 0xf0 || op == 0xf5)) BAD("state change inside a static call");
        switch (op) {
            case 0x00: r = 1; goto done;
            case 0x01: a = POP(); c = POP(); PUSH(bc_uadd(a, c, NULL)); break;
            case 0x02: a = POP(); c = POP(); PUSH(bc_umul(a, c, NULL)); break;
            case 0x03: a = POP(); c = POP(); PUSH(bc_usub(a, c)); break;
            case 0x04: a = POP(); c = POP(); PUSH(bc_udiv(a, c, NULL)); break;
            case 0x05: a = POP(); c = POP(); d = bc_udiv(bc_abs(a), bc_abs(c), NULL); PUSH(bc_neg(a) != bc_neg(c) ? bc_uneg(d) : d); break;
            case 0x06: a = POP(); c = POP(); bc_udiv(a, c, &d); PUSH(d); break;
            case 0x07: a = POP(); c = POP(); bc_udiv(bc_abs(a), bc_abs(c), &d); PUSH(bc_neg(a) ? bc_uneg(d) : d); break;
            case 0x08: a = POP(); c = POP(); d = POP(); PUSH(bc_uaddmod(a, c, d)); break;
            case 0x09: a = POP(); c = POP(); d = POP(); PUSH(bc_umulmod(a, c, d)); break;
            case 0x0a: { a = POP(); c = POP(); int n = 0; for (int i = 0; i < 32; i++) if (c.w[i / 8] >> (8 * (i % 8)) & 255) n = i + 1; USE(50 * n); d = bc_u(1); for (int i = 8 * n - 1; i >= 0; i--) { d = bc_umul(d, d, NULL); if (c.w[i / 64] >> (i % 64) & 1) d = bc_umul(d, a, NULL); } PUSH(d); break; }
            case 0x0b: { a = POP(); c = POP(); if (!bc_big(a) && a.w[0] < 31) { const unsigned s = 248 - 8 * (unsigned)a.w[0]; c = bc_ushl(c, s); const int ng = bc_neg(c); c = bc_ushr(c, s); if (ng) c = bc_uadd(c, bc_ushl(bc_uneg(bc_u(1)), 256 - s), NULL); } PUSH(c); break; }
            case 0x10: a = POP(); c = POP(); PUSH(bc_u(bc_ucmp(a, c) < 0)); break;
            case 0x11: a = POP(); c = POP(); PUSH(bc_u(bc_ucmp(a, c) > 0)); break;
            case 0x12: a = POP(); c = POP(); PUSH(bc_u(bc_scmp(a, c) < 0)); break;
            case 0x13: a = POP(); c = POP(); PUSH(bc_u(bc_scmp(a, c) > 0)); break;
            case 0x14: a = POP(); c = POP(); PUSH(bc_u(!bc_ucmp(a, c))); break;
            case 0x15: a = POP(); PUSH(bc_u((uint64_t)bc_uz(a))); break;
            case 0x16: case 0x17: case 0x18: a = POP(); c = POP(); for (int i = 0; i < 4; i++) a.w[i] = op == 0x16 ? a.w[i] & c.w[i] : op == 0x17 ? a.w[i] | c.w[i] : a.w[i] ^ c.w[i]; PUSH(a); break;
            case 0x19: a = POP(); for (int i = 0; i < 4; i++) a.w[i] = ~a.w[i]; PUSH(a); break;
            case 0x1a: a = POP(); c = POP(); bc_ube32(c, t); PUSH(bc_u(!bc_big(a) && a.w[0] < 32 ? t[a.w[0]] : 0)); break;
            case 0x1b: a = POP(); c = POP(); PUSH(bc_big(a) ? bc_u(0) : bc_ushl(c, (unsigned)a.w[0])); break;
            case 0x1c: a = POP(); c = POP(); PUSH(bc_big(a) ? bc_u(0) : bc_ushr(c, (unsigned)a.w[0])); break;
            case 0x1d: { a = POP(); c = POP(); const int ng = bc_neg(c); const unsigned s = bc_big(a) || a.w[0] > 255 ? 256 : (unsigned)a.w[0]; d = bc_ushr(c, s); if (ng && s) d = bc_uadd(d, bc_ushl(bc_uneg(bc_u(1)), 256 - s), NULL); PUSH(d); break; }
            case 0x20: a = POP(); c = POP(); MEM(a, c); USE(6 * WORDS(c.w[0])); bc_keccak256(bc_uz(c) ? mem : mem + a.w[0], c.w[0], t); PUSH(bc_ube(t, 32)); break;
            case 0x30: PUSH(bc_ube(w->a[f->self].a, 20)); break;
            case 0x31: case 0x3b: case 0x3f: { a = POP(); uint8_t ad[20]; bc_uaddr(a, ad); if ((ai = bc_va(m, ad, 1)) < 0) BAD("account limit of the simulation"); USE(w->a[ai].warm ? 100 : 2600); w->a[ai].warm = 1; if (op == 0x31) PUSH(w->a[ai].bal); else if (op == 0x3b) PUSH(bc_u(w->a[ai].nc)); else { bc_keccak256(w->a[ai].code, w->a[ai].nc, t); PUSH(bc_uz(w->a[ai].bal) && !w->a[ai].nc && !w->a[ai].nonce ? bc_u(0) : bc_ube(t, 32)); } break; }
            case 0x32: PUSH(bc_ube(m->origin, 20)); break;
            case 0x33: PUSH(bc_ube(f->caller, 20)); break;
            case 0x34: PUSH(f->value); break;
            case 0x35: a = POP(); memset(t, 0, 32); if (!bc_big(a)) for (size_t i = 0; i < 32; i++) if (a.w[0] + i < f->nd) t[i] = f->data[a.w[0] + i]; PUSH(bc_ube(t, 32)); break;
            case 0x36: PUSH(bc_u(f->nd)); break;
            case 0x37: case 0x39: case 0x3e: { a = POP(); c = POP(); d = POP(); const uint8_t *s = op == 0x37 ? f->data : op == 0x39 ? code : rd.p; const size_t ns = op == 0x37 ? f->nd : op == 0x39 ? nc : rd.n; if (op == 0x3e && (bc_big(c) || bc_big(d) || c.w[0] + d.w[0] > ns)) BAD("read past the return data"); MEM(a, d); USE(3 * WORDS(d.w[0])); for (size_t i = 0; i < d.w[0]; i++) mem[a.w[0] + i] = !bc_big(c) && c.w[0] + i < ns ? s[c.w[0] + i] : 0; break; }
            case 0x38: PUSH(bc_u(nc)); break;
            case 0x3a: PUSH(m->price); break;
            case 0x3d: PUSH(bc_u(rd.n)); break;
            case 0x41: PUSH(bc_u(0)); break;
            case 0x42: PUSH(bc_u(1700000000)); break;
            case 0x43: PUSH(bc_u(1)); break;
            case 0x45: PUSH(bc_u(30000000)); break;
            case 0x46: PUSH(bc_u(31337)); break;
            case 0x47: PUSH(w->a[f->self].bal); break;
            case 0x50: sp--; break;
            case 0x51: a = POP(); MEM(a, bc_u(32)); PUSH(bc_ube(mem + a.w[0], 32)); break;
            case 0x52: a = POP(); c = POP(); MEM(a, bc_u(32)); bc_ube32(c, mem + a.w[0]); break;
            case 0x53: a = POP(); c = POP(); MEM(a, bc_u(1)); mem[a.w[0]] = (uint8_t)c.w[0]; break;
            case 0x54: case 0x5c: { a = POP(); BcVs *s = bc_slot(m, f->self, op == 0x5c, a); if (!s) BAD("storage limit of the simulation"); if (op == 0x54) { USE(s->warm ? 100 : 2100); s->warm = 1; } PUSH(s->v); break; }
            case 0x5d: { a = POP(); c = POP(); BcVs *s = bc_slot(m, f->self, 1, a); if (!s) BAD("storage limit of the simulation"); s->v = c; break; }
            case 0x55: {
                if (f->gas <= 2300) BAD("out of gas (SSTORE needs more than the 2300 stipend)");
                a = POP(); c = POP(); BcVs *s = bc_slot(m, f->self, 0, a); if (!s) BAD("storage limit of the simulation");
                const int same = !bc_ucmp(s->v, c), clean = !bc_ucmp(s->v, s->orig), oz = bc_uz(s->orig); USE((s->warm ? 0 : 2100) + (same ? 100 : clean ? (oz ? 20000 : 2900) : 100)); s->warm = 1;
                if (!same) { if (clean) { if (!oz && bc_uz(c)) w->refund += 4800; } else { if (!oz) { if (bc_uz(s->v)) w->refund -= 4800; else if (bc_uz(c)) w->refund += 4800; } if (!bc_ucmp(c, s->orig)) w->refund += oz ? 19900 : 2800; } }
                s->v = c; break; }
            case 0x56: case 0x57: a = POP(); if (op == 0x57) { c = POP(); if (bc_uz(c)) break; } if (bc_big(a) || a.w[0] >= nc || !jd[a.w[0]]) BAD("jump to an invalid destination"); pc = a.w[0]; break;
            case 0x58: PUSH(bc_u(pc - 1)); break;
            case 0x59: PUSH(bc_u(msz)); break;
            case 0x5a: PUSH(bc_u((uint64_t)f->gas)); break;
            case 0x5b: break;
            case 0x5e: a = POP(); c = POP(); d = POP(); MEM(a, d); MEM(c, d); USE(3 * WORDS(d.w[0])); if (!bc_uz(d)) memmove(mem + a.w[0], mem + c.w[0], d.w[0]); break;
            case 0x5f: PUSH(bc_u(0)); break;
            case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: {
                a = POP(); c = POP(); MEM(a, c); USE(8 * (long long)c.w[0]); char x[70]; if (m->nlog++ < 50) { buf_str(&m->log, "\nlog "); bc_hexs(w->a[f->self].a, 20, x); buf_str(&m->log, x); buf_str(&m->log, " topics"); }
                for (int i = 0; i < op - 0xa0; i++) { d = POP(); if (m->nlog <= 50) { bc_ube32(d, t); buf_str(&m->log, " 0x"); buf_str(&m->log, bc_hexs(t, 32, x)); } }
                if (m->nlog <= 50) { buf_str(&m->log, " data 0x"); for (size_t i = 0; i < c.w[0] && i < 256; i++) buf_str(&m->log, bc_hexs(mem + a.w[0] + i, 1, x)); }
                break; }
            case 0xf0: case 0xf5: {
                BcU salt = bc_u(0); a = POP(); c = POP(); d = POP(); if (op == 0xf5) salt = POP();
                MEM(c, d); if (d.w[0] > 49152) BAD("init code over 49152 bytes"); USE((op == 0xf5 ? 8 : 2) * WORDS(d.w[0])); bc_bfree(&rd);
                BcVf g = {.kind = VC_CREATE, .depth = f->depth + 1, .value = a, .init = bc_uz(d) ? NULL : mem + c.w[0], .ni = d.w[0]}; memcpy(g.caller, w->a[f->self].a, 20); uint8_t na[20], h[32];
                if (op == 0xf5) { uint8_t sl[32]; bc_ube32(salt, sl); bc_keccak256(g.init, g.ni, h); bc_create2(g.caller, sl, h, na); } else bc_create(g.caller, bc_u(w->a[f->self].nonce), na);
                if (g.depth > 63 || bc_ucmp(w->a[f->self].bal, a) < 0) { PUSH(bc_u(0)); break; }
                w->a[f->self].nonce++; if ((ai = bc_va(m, na, 1)) < 0) BAD("account limit of the simulation");
                g.gas = f->gas - f->gas / 64; f->gas -= g.gas; if (w->a[ai].nc || w->a[ai].nonce) { PUSH(bc_u(0)); break; }      /* endereco ja ocupado */
                w->a[ai].nonce = 1; w->a[ai].warm = 1; g.self = g.code = ai; const int ok = bc_vm_call(m, &g, f->self); f->gas += g.gas; if (ok == 0) rd = g.ret; else bc_bfree(&g.ret); PUSH(ok == 1 ? bc_ube(na, 20) : bc_u(0)); break; }
            case 0xf1: case 0xf4: case 0xfa: {
                const BcU g0 = POP(), to = POP(), val = op == 0xf1 ? POP() : bc_u(0), io = POP(), il = POP(), oo = POP(), ol = POP(); uint8_t ad[20]; bc_uaddr(to, ad);
                if (f->ro && !bc_uz(val)) BAD("state change inside a static call");
                MEM(io, il); MEM(oo, ol); if ((ai = bc_va(m, ad, 1)) < 0) BAD("account limit of the simulation");
                const BcVa *A = &w->a[ai]; const int blank = !A->nc && !A->nonce && bc_uz(A->bal); USE((A->warm ? 100 : 2600) + (bc_uz(val) ? 0 : 9000 + (blank ? 25000 : 0))); w->a[ai].warm = 1;
                const long long cap = f->gas - f->gas / 64; long long g1 = g0.w[1] || g0.w[2] || g0.w[3] || g0.w[0] > (uint64_t)cap ? cap : (long long)g0.w[0]; f->gas -= g1; if (!bc_uz(val)) g1 += 2300;
                BcVf g = {.kind = op == 0xf1 ? VC_CALL : op == 0xf4 ? VC_DELEGATE : VC_STATIC, .depth = f->depth + 1, .code = ai, .self = op == 0xf4 ? f->self : ai, .ro = f->ro || op == 0xfa, .value = op == 0xf4 ? f->value : val, .data = bc_uz(il) ? NULL : mem + io.w[0], .nd = il.w[0], .gas = g1};
                memcpy(g.caller, op == 0xf4 ? f->caller : w->a[f->self].a, 20); bc_bfree(&rd); int ok = 0; if (g.depth <= 63) ok = bc_vm_call(m, &g, f->self);
                f->gas += g.gas; rd = g.ret; for (size_t i = 0; i < ol.w[0] && i < rd.n; i++) mem[oo.w[0] + i] = rd.p[i];
                PUSH(bc_u(ok == 1)); break; }
            case 0xf3: case 0xfd: a = POP(); c = POP(); MEM(a, c); if (!bc_uz(c)) bc_add(&f->ret, mem + a.w[0], c.w[0]); r = op == 0xf3; if (!r) m->why = "REVERT"; goto done;
            default: BAD("INVALID instruction");
        }
    }
done:
#undef BAD
#undef USE
#undef WORDS
#undef MEM
#undef POP
#undef PUSH
    free(st); free(jd); free(mem); bc_bfree(&rd); return r;
}

/* ---- preparo e chamada de fora ---- */
static void bc_short_addr(const char *s, uint8_t a[20]) { memset(a, 0, 20); BcU v; if (bc_uparse(s, &v)) bc_uaddr(v, a); }
static int bc_vm_acct(Bc *b, BcVw *w, const char *name, const char *addr, BcU bal) { if (w->na == 14) return bc_fail(b, "at most 14 accounts") - 1; BcVa *x = &w->a[w->na]; memset(x, 0, sizeof *x); snprintf(x->name, sizeof x->name, "%.23s", name); bc_short_addr(addr, x->a); for (int i = 0; i < w->na; i++) if (!memcmp(w->a[i].a, x->a, 20)) return bc_fail(b, "two accounts with address %.44s", addr) - 1; x->bal = bal; return w->na++; }
static int bc_vm_tx(BcVm *m, int from, int to, BcU val, const uint8_t *d, size_t nd, long long gas, BcBytes *ret, long long *used) {
    BcVw *w = m->w; w->refund = 0; m->why = ""; memcpy(m->origin, w->a[from].a, 20); int k = 0; for (int i = 0; i < w->ns; i++) if (!w->s[i].tr) { w->s[k] = w->s[i]; w->s[k].orig = w->s[k].v; w->s[k++].warm = 0; } w->ns = k; for (int i = 0; i < w->na; i++) w->a[i].warm = i == from || i == to;
    w->a[from].nonce++; BcVf f = {.kind = VC_CALL, .self = to, .code = to, .value = val, .data = d, .nd = nd, .gas = gas}; memcpy(f.caller, w->a[from].a, 20); const int r = bc_vm_call(m, &f, from); long long u = gas - f.gas; if (r == 1 && w->refund > 0) u -= w->refund < u / 5 ? w->refund : u / 5; *used = u; *ret = f.ret; return r;
}
static void bc_vm_state(BcVm *m) {
    Bc *b = m->b; const BcVw *w = m->w; char d[80]; for (int i = 0; i < w->na; i++) { bc_p(b, "\n%s 0x", w->a[i].name[0] ? w->a[i].name : "account"); bc_phex(b, w->a[i].a, 20); bc_p(b, " balance %s", bc_udec(w->a[i].bal, d)); for (int j = 0; j < w->ns; j++) if (w->s[j].a == i && !w->s[j].tr && !bc_uz(w->s[j].v)) { uint8_t t[32]; bc_ube32(w->s[j].k, t); int z = 0; while (z < 31 && !t[z]) z++; bc_p(b, "\n  [0x"); bc_phex(b, t + z, (size_t)(32 - z)); bc_p(b, "] = %s", bc_udec(w->s[j].v, d)); } }
}
static int bc_vm_code(Bc *b, BcSpan o, BcVw *w, int i) { BcSpan v; BcBytes c = {0}; if (bc_get(o, "asm", &v)) { if (!bc_asm(b, bc_txt(b, v), w, &c)) { bc_bfree(&c); return 0; } w->a[i].nc = c.n; w->a[i].code = bc_own(b, &c); } else if (bc_get(o, "code", &v)) { if (!bc_hexarg(b, v, "code", 0, &c)) return 0; w->a[i].code = c.p; w->a[i].nc = c.n; } return 1; }
static int bc_op_vm(Bc *b, BcSpan in) {
    BcVm m = {.b = b}; BcVw *w = m.w = bc_alloc(b, sizeof *w); BcSpan A, v, S; BcBytes d = {0}, ret = {0}; m.trace = bc_flag(b, in, "trace", 0); m.price = bc_u(1);
    if (bc_get(in, "disassemble", &v)) { if (!bc_hexarg(b, v, "disassemble", 0, &d)) return 0; for (size_t i = 0; i < d.n; i++) { BcOp q; char nm[16]; const int op = d.p[i], ok = bc_opinfo(op, &q, nm); bc_p(b, "%s%04zx %s", i ? "\n" : "", i, ok ? nm : "(unknown)"); if (op >= 0x60 && op <= 0x7f) { size_t k = (size_t)(op - 0x5f); if (k > d.n - i - 1) k = d.n - i - 1; bc_p(b, " 0x"); bc_phex(b, d.p + i + 1, k); i += k; } } return 1; }
    const int user = bc_vm_acct(b, w, "user", bc_str(b, in, "caller", "0x1001"), bc_uarg(b, in, "caller_balance", 1000000)); int to = -1; if (user < 0) return 0;
    if (bc_get(in, "accounts", &A)) {      /* duas voltas: os nomes existem antes de montar, para $nome valer em qualquer ordem */
        for (const char *it = A.a; bc_next(A, &it, &v);) if (bc_vm_acct(b, w, bc_str(b, v, "name", ""), bc_str(b, v, "address", "0"), bc_uarg(b, v, "balance", 0)) < 0) return 0;
        int i = user + 1; const char *tn = bc_str(b, in, "to", NULL); for (const char *it = A.a; bc_next(A, &it, &v); i++) { if (!bc_vm_code(b, v, w, i)) return 0; if (tn && !strcmp(tn, w->a[i].name)) to = i; if (bc_get(v, "storage", &S)) for (const char *p = S.a + 1; p < S.z;) { while (p < S.z && (isspace((unsigned char)*p) || *p == ',')) p++; if (p >= S.z || *p != '"') break; const char *ke = ct_skip(p, S.z); if (!ke) break; const char *q = ke; while (q < S.z && (isspace((unsigned char)*q) || *q == ':')) q++; const char *e = ct_skip(q, S.z); BcU sk, sv; if (!e || !bc_uparse(bc_txt(b, (BcSpan){p, ke}), &sk) || !bc_uparse(bc_txt(b, (BcSpan){q, e}), &sv)) return bc_fail(b, "storage is {\"slot\": value} with integers"); BcVs *s = bc_slot(&m, i, 0, sk); if (!s) return bc_fail(b, "at most 512 storage slots"); s->v = sv; p = e; } }
        if (to < 0) return bc_fail(b, "to must be the name of one of the accounts");
    } else { to = bc_vm_acct(b, w, "contract", bc_str(b, in, "address", "0xc0de"), bc_uarg(b, in, "balance", 0)); if (to < 0 || !bc_vm_code(b, in, w, to)) return 0; if (!w->a[to].nc) return bc_fail(b, "missing asm or code"); }
    if (bc_get(in, "calldata", &v) && !bc_hexarg(b, v, "calldata", 0, &d)) return 0;
    const long long gas = bc_int(b, in, "gas", 1000000, 1, 30000000); const BcU val = bc_uarg(b, in, "value", 0); if (b->err[0]) return 0;
    long long used; const int r = bc_vm_tx(&m, user, to, val, d.p, d.n, gas, &ret, &used); if (m.trace && m.steps > 200) bc_p(b, "... (%ld steps, the first 200 shown)\n", m.steps);
    bc_p(b, "result: %s%s%s\ngas used: %lld (execution only, without the 21000 of the transaction)\nreturned: 0x", r == 1 ? "success" : "failed, state restored: ", r == 1 ? "" : m.why, m.limit ? " (a limit of this simulation was reached)" : "", used); bc_phex(b, ret.p, ret.n < 4096 ? ret.n : 4096);
    if (r == 1 && ret.n == 32) { char t[80]; bc_p(b, " (%s)", bc_udec(bc_ube(ret.p, 32), t)); } bc_bfree(&ret);
    if (m.log.p) buf_str(&b->out, m.log.p);
    free(m.log.p); bc_vm_state(&m); return 1;
}

/* ---- demonstracoes: a falha e a correcao lado a lado, em contas de mentira ---- */
#define BC_VAULT(before, after) "PUSH0 CALLDATALOAD DUP1 PUSH 1 EQ @dep JUMPI PUSH 2 EQ @wd JUMPI PUSH0 PUSH0 REVERT dep: CALLER SLOAD CALLVALUE ADD CALLER SSTORE STOP " \
    "wd: CALLER SLOAD DUP1 ISZERO @fail JUMPI " before " PUSH0 PUSH0 PUSH0 PUSH0 DUP5 CALLER GAS CALL ISZERO @fail JUMPI " after " STOP fail: PUSH0 PUSH0 REVERT"
static const char BC_ATT[] = "CALLDATASIZE @start JUMPI CALLVALUE $target BALANCE LT @end JUMPI @take JUMP start: PUSH 1 PUSH0 MSTORE PUSH0 PUSH0 PUSH 32 PUSH0 CALLVALUE $target GAS CALL POP "
    "take: PUSH 2 PUSH0 MSTORE PUSH0 PUSH0 PUSH 32 PUSH0 PUSH0 $target GAS CALL POP end: STOP";
typedef struct { const char *name, *target, *second, *what, *lesson; int fixed; } BcDemo;
static const BcDemo BC_DEMO[] = {
    {"reentrancy", BC_VAULT("", "PUSH0 CALLER SSTORE"), BC_ATT, "vault sends the money and only then clears the balance", "the receiver runs code before the balance is cleared and withdraws again", 0},
    {"reentrancy", BC_VAULT("PUSH0 CALLER SSTORE", ""), BC_ATT, "vault clears the balance before sending (checks, effects, interactions)", "the second withdrawal finds a zero balance and reverts", 1},
    {"storage_collision", "PUSH0 CALLDATALOAD PUSH0 MSTORE PUSH0 PUSH0 PUSH 32 PUSH0 PUSH0 SLOAD GAS DELEGATECALL STOP", "PUSH0 CALLDATALOAD PUSH0 SSTORE STOP", "proxy keeps the logic address in slot 0, the same slot the logic writes", "DELEGATECALL runs over the storage of the proxy: any user replaces the logic address", 0},
    {"storage_collision", "PUSH0 CALLDATALOAD PUSH0 MSTORE PUSH0 PUSH0 PUSH 32 PUSH0 PUSH32 0x360894a13ba1a3210667c828492db98dca3e2076cc3735a920a3ca505d382bbc SLOAD GAS DELEGATECALL STOP", "PUSH0 CALLDATALOAD PUSH0 SSTORE STOP", "proxy keeps the logic address in the reserved EIP-1967 slot", "the write to slot 0 no longer touches the logic address", 1},
    {"underflow", "CALLER SLOAD PUSH0 CALLDATALOAD SWAP1 SUB CALLER SSTORE STOP", "", "token subtracts without checking the balance", "0 - 1 wraps to 2^256 - 1", 0},
    {"underflow", "CALLER SLOAD PUSH0 CALLDATALOAD DUP2 DUP2 GT @no JUMPI SWAP1 SUB CALLER SSTORE STOP no: PUSH0 PUSH0 REVERT", "", "token checks amount <= balance first (what Solidity 0.8 does by default)", "the call reverts", 1} };
/* roda uma demonstracao; devolve 1 se o invariante foi quebrado */
static int bc_demo_run(Bc *b, const BcDemo *D, int show) {
    BcVm m = {.b = b}; BcVw *w = m.w = bc_alloc(b, sizeof *w); m.price = bc_u(1); BcBytes ret, c = {0}; long long used; uint8_t d[32] = {0}; int broken; char s1[80], s2[80];
    const int u = bc_vm_acct(b, w, "attacker_wallet", "0x1001", bc_u(100)), t = bc_vm_acct(b, w, "target", "0xc0de", bc_u(0)), x = bc_vm_acct(b, w, "second", "0xa77", bc_u(0)); if (!bc_asm(b, D->target, w, &c)) return -1; w->a[t].nc = c.n; w->a[t].code = bc_own(b, &c); if (D->second[0]) { if (!bc_asm(b, D->second, w, &c)) return -1; w->a[x].nc = c.n; w->a[x].code = bc_own(b, &c); }
    int r;
    if (!strcmp(D->name, "reentrancy")) { w->a[t].bal = bc_u(10); d[31] = 1; r = bc_vm_tx(&m, u, x, bc_u(1), d, 32, 5000000, &ret, &used); broken = w->a[x].bal.w[0] > 1; if (show) bc_p(b, "attacker put in 1 and holds %s; the vault had 10 of other users and holds %s", bc_udec(w->a[x].bal, s1), bc_udec(w->a[t].bal, s2)); }
    else if (!strcmp(D->name, "storage_collision")) { const BcU slot = D->fixed ? bc_ube((const uint8_t *)"\x36\x08\x94\xa1\x3b\xa1\xa3\x21\x06\x67\xc8\x28\x49\x2d\xb9\x8d\xca\x3e\x20\x76\xcc\x37\x35\xa9\x20\xa3\xca\x50\x5d\x38\x2b\xbc", 32) : bc_u(0); const BcU logic = bc_ube(w->a[x].a, 20); bc_slot(&m, t, 0, slot)->v = logic; d[31] = 0x66; r = bc_vm_tx(&m, u, t, bc_u(0), d, 32, 1000000, &ret, &used); broken = bc_ucmp(bc_slot(&m, t, 0, slot)->v, logic) != 0; if (show) bc_p(b, "logic address after a call by any user: %s", broken ? "replaced by 0x66" : "unchanged"); }
    else { d[31] = 1; r = bc_vm_tx(&m, u, t, bc_u(0), d, 32, 1000000, &ret, &used); const BcU v = bc_slot(&m, t, 0, bc_ube(w->a[u].a, 20))->v; broken = !bc_uz(v); if (show) bc_p(b, "balance of a user who had 0 after sending 1: %s", bc_udec(v, s1)); }
    if (show) bc_p(b, " (call %s, gas %lld)", r == 1 ? "succeeded" : "reverted", used);
    bc_bfree(&ret); free(m.log.p); return broken;
}
static int bc_op_vm_demo(Bc *b, BcSpan in) {
    const char *n = bc_str(b, in, "name", "reentrancy"); int k = 0; for (size_t i = 0; i < sizeof BC_DEMO / sizeof BC_DEMO[0]; i++) { const BcDemo *D = &BC_DEMO[i]; if (strcmp(D->name, n)) continue; bc_p(b, "%s%s: %s\n", k++ ? "\n\n" : "", D->fixed ? "FIXED" : "VULNERABLE", D->what); const int r = bc_demo_run(b, D, 1); if (r < 0) return 0; bc_p(b, "\ninvariant: %s. %s", r ? "BROKEN" : "kept", D->lesson); }
    return k ? 1 : bc_fail(b, "name must be reentrancy, storage_collision or underflow");
}
