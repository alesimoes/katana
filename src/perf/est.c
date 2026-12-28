/* ---------- perf/est.c: estimativa de um laco pelos quatro limites: frente, portas, divisor e dependencias ----------
 * Cada limite e um minimo de ciclos por volta; o maior deles e a estimativa. Supoe dados na L1, desvios previstos e nada de fora do laco:
 * o tempo real e igual ou maior. Forma sem dado na tabela e contada e dita; nunca vira um numero inventado. */
enum { PF_UNK = 1, PF_MASKED = 2, PF_SPLIT = 4, PF_ZERO = 8, PF_FUSED = 16 };
typedef struct { const PfVal *v, *ld; int fl, nop, rdmem, wrmem; char mn[32], key[96]; PfOp op[5]; int rd[12], nrd, ad[4], nad, wr[6], nwr, acc; } PfI;
static const char *pf_cc_alias(const char *c) {
    static const char *const m[][2] = {{"e","z"},{"ne","nz"},{"a","nbe"},{"ae","nb"},{"g","nle"},{"ge","nl"},{"c","b"},{"nc","nb"},{"na","be"},{"nae","b"},{"ng","le"},{"nge","l"},{"pe","p"},{"po","np"}};
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) if (!strcmp(c, m[i][0])) return m[i][1];
    return c;
}
static void pf_xmn(const char *m, char *o, size_t cap) {      /* nome do compilador -> nome da tabela */
    if (*m == 'j' && strcmp(m, "jmp")) snprintf(o, cap, "j%s", pf_cc_alias(m + 1));
    else if (!strncmp(m, "cmov", 4)) snprintf(o, cap, "cmov%s", pf_cc_alias(m + 4));
    else if (!strncmp(m, "set", 3)) snprintf(o, cap, "set%s", pf_cc_alias(m + 3));
    else snprintf(o, cap, "%s", !strcmp(m, "movabs") ? "mov" : !strcmp(m, "sal") ? "shl" : m);
}
static int pf_isshift(const char *m) { return pf_inlist("shl,shr,sar,rol,ror,shld,shrd", m); }
static void pf_leakey(const PfOp *mem, const char *dst, char *o, size_t cap) {      /* base, indice, escala e deslocamento de um lea */
    const char *b = strchr(mem->key, '['); int nb = 0, sc = 0, d = b != mem->key, rip = strstr(mem->key, "rip") != NULL;
    for (const char *p = b ? b + 1 : ""; *p && *p != ']'; ) {
        const size_t l = strcspn(p, "+-*] "); char t[24]; snprintf(t, sizeof t, "%.*s", (int)(l < 23 ? l : 23), p); char c[6]; const char *q = p + l; while (*q == ' ') q++;
        if (l) { if (isdigit((unsigned char)*t)) { if (*q == '*' || (p > b + 1 && p[-1] == '*')) sc |= *t != '1'; else d = 1; } else if (pf_xreg(t, c) >= 0) nb++; else d = 1; }
        p += l; while (*p && strchr("+-* ", *p)) p++;
    }
    snprintf(o, cap, "lea%s%s %s", rip ? "_r" : nb >= 2 ? sc ? "_b_is" : "_b_i" : nb && !sc ? "_b" : nb ? "_is" : "", d || rip || (nb == 1 && sc) || !nb ? "_d" : "", dst);
}
/* le e escreve de um x86. Regra: o primeiro operando e o destino; instrucao antiga de dois operandos tambem o le */
static void pf_xrw(PfI *x) {
    const char *m = x->mn; const PfOp *o = x->op; const int n = x->nop, vex = *m == 'v' || (*m == 'k' && isalpha((unsigned char)m[1]));
#define PF_RD(r) do { if (x->nrd < 12) x->rd[x->nrd++] = (r); } while (0)
#define PF_WR(r) do { if (x->nwr < 6) x->wr[x->nwr++] = (r); } while (0)
    const int nowr = pf_inlist("cmp,test,comiss,comisd,ucomiss,ucomisd,vcomiss,vcomisd,vucomiss,vucomisd,ptest,vptest,vtestps,vtestpd,push,bt,nop,call,ret,jmp,kortestw,kortestb,kortestd,kortestq,ktestw", m) || *m == 'j' || !strncmp(m, "prefetch", 8);
    const int copy = !strncmp(m, "mov", 3) || !strncmp(m, "cvt", 3) || !strncmp(m, "pmovzx", 6) || !strncmp(m, "pmovsx", 6) || !strncmp(m, "set", 3) || pf_inlist("lea,popcnt,lzcnt,tzcnt,pshufd,pshuflw,pshufhw,sqrtps,sqrtpd,rcpps,rsqrtps,pabsd,pabsw,pabsb,rorx,shlx,shrx,sarx,andn,bextr,blsr,blsi,blsmsk,bzhi,pdep,pext,pmovmskb,movmskps,movmskpd,pop,bsf,bsr,crc32", m) ;
    const int accv = !strncmp(m, "vfmadd", 6) || !strncmp(m, "vfmsub", 6) || !strncmp(m, "vfnm", 4) || !strncmp(m, "vpdp", 4) || !strncmp(m, "vpternlog", 9) || !strncmp(m, "vpermt2", 7) || !strncmp(m, "vpermi2", 7) || strstr(m, "gather") != NULL;
    for (int i = 0; i < n; i++) {
        const int dst = i == 0 && !nowr;
        if (o[i].kind == PF_MEM) { for (int k = 0; k < o[i].nar; k++) if (x->nad < 4) x->ad[x->nad++] = o[i].ar[k]; if (strcmp(m, "lea") && strncmp(m, "prefetch", 8) && strcmp(m, "nop")) { if (dst) { x->wrmem = 1; if (!copy && !vex) x->rdmem = 1; } else x->rdmem = 1; } }
        if (o[i].kind == PF_REG) {
            if (!dst) PF_RD(o[i].reg);
            else { PF_WR(o[i].reg); if (accv || (!vex && !copy && !(n == 3 && !strcmp(m, "imul")) && !(n == 1 && pf_inlist("mul,imul,div,idiv", m)))) x->acc = o[i].reg; else if (o[i].mask >= 0 && !o[i].zero) x->acc = o[i].reg; }
        }
        if (o[i].mask >= 0) PF_RD(o[i].mask);
    }
    if (n == 1 && pf_inlist("mul,imul,div,idiv", m)) { x->nwr = 0; if (o[0].kind == PF_REG) PF_RD(o[0].reg); PF_RD(0); if (strstr(m, "div")) PF_RD(2); PF_WR(0); PF_WR(2); }
    if (pf_inlist("cdq,cqo,cwd", m)) { PF_RD(0); PF_WR(2); }
    if (pf_inlist("cdqe,cwde", m)) { PF_RD(0); PF_WR(0); }
    if (n == 2 && !strcmp(m, "xchg") && o[1].kind == PF_REG) PF_WR(o[1].reg);
    if (pf_inlist("add,sub,and,or,xor,cmp,test,neg,adc,sbb,imul,mul,shl,shr,sar,shld,shrd,bt,popcnt,lzcnt,tzcnt,bsf,bsr,andn,blsr,blsi,blsmsk,bzhi,bextr,comiss,comisd,ucomiss,ucomisd,vcomiss,vcomisd,vucomiss,vucomisd,ptest,vptest,vtestps,kortestw,kortestb,kortestd,kortestq,ktestw,xadd,cmpxchg,inc,dec", m)) PF_WR(PF_FL);
    if ((*m == 'j' && strcmp(m, "jmp")) || !strncmp(m, "cmov", 4) || !strncmp(m, "set", 3) || !strcmp(m, "adc") || !strcmp(m, "sbb")) PF_RD(PF_FL);
}
static void pf_arw(PfI *x, const char *txt) {
    const char *m = x->mn; const PfOp *o = x->op; const int n = x->nop; const int st = !strncmp(m, "st", 2), ld = !strncmp(m, "ld", 2);
    const int nowr = st || pf_inlist("cmp,cmn,tst,fcmp,fcmpe,ccmp,ccmn,cbz,cbnz,tbz,tbnz,b,ret,nop,prfm,bl,blr", m) || !strncmp(m, "b.", 2);
    for (int i = 0; i < n; i++) {
        if (o[i].kind == PF_MEM) { for (int k = 0; k < o[i].nar; k++) if (x->nad < 4) x->ad[x->nad++] = o[i].ar[k]; if (st) x->wrmem = 1; if (ld) x->rdmem = 1; if (o[i].nar && (strchr(txt, '!') || (i + 1 < n && o[i + 1].kind == PF_IMM))) PF_WR(o[i].ar[0]); break; }
        if (o[i].kind != PF_REG) continue;
        if (!nowr && (i == 0 || (i == 1 && !strcmp(m, "ldp")))) PF_WR(o[i].reg); else PF_RD(o[i].reg);
    }
    if (n && o[0].kind == PF_REG && (pf_inlist("fmla,fmls,fmad,fmsb,fnmla,fnmls,mla,mls,sdot,udot,usdot,smlal,umlal,smlal2,umlal2,smlsl,umlsl,movk,bfi,bfxil,bsl,bit,bif,ins,saba,uaba", m) || !strncmp(m, "inc", 3) || !strncmp(m, "dec", 3))) x->acc = o[0].reg;
    if (pf_inlist("madd,msub,fmadd,fmsub,fnmadd,fnmsub,smaddl,umaddl", m) && n == 4 && o[3].kind == PF_REG) { x->nrd--; x->acc = o[3].reg; }      /* o acumulador e o ultimo operando */
    if (pf_inlist("cmp,cmn,tst,adds,subs,ands,adcs,fcmp,fcmpe,ccmp,ccmn,negs,whilelo,whilelt", m)) PF_WR(PF_FL);
    if (!strncmp(m, "b.", 2) || pf_inlist("csel,cset,csetm,csinc,cinc,csneg,cneg,csinv,fcsel,ccmp,ccmn,adc,adcs,sbc", m)) PF_RD(PF_FL);
#undef PF_RD
#undef PF_WR
}
static void pf_decode(const PfAsm *a, const PfIns *in, const PfCpu *c, PfI *x) {
    memset(x, 0, sizeof *x); x->acc = -1; char raw[32]; const char *p = pf_mn(in->t, raw, sizeof raw); int lock = 0;
    if (!a->isa && (!strcmp(raw, "lock") || !strncmp(raw, "rep", 3))) { lock = *raw == 'l' ? 1 : 2; p = pf_mn(p, raw, sizeof raw); }
    if (a->isa) snprintf(x->mn, sizeof x->mn, "%s", raw); else pf_xmn(raw, x->mn, sizeof x->mn);
    x->nop = pf_ops(a->isa, p, x->op, 5);
    if (a->isa) {
        pf_arw(x, p); x->v = c ? pf_aval(!strncmp(x->mn, "b.", 2) ? "b" : x->mn, x->nop ? x->op[0].cls : "", c->col) : NULL;
        snprintf(x->key, sizeof x->key, "%s %s", x->mn, x->nop ? x->op[0].cls : "");
    } else {
        for (int i = 0; i < x->nop; i++) if (x->op[i].mask >= 0) x->fl |= PF_MASKED;
        if (pf_isshift(x->mn) && x->nop == 1) { x->op[1].kind = PF_IMM; strcpy(x->op[1].cls, "i"); x->op[1].reg = x->op[1].mask = -1; x->nop = 2; }
        if (!strncmp(x->mn, "prefetch", 8) && x->nop) strcpy(x->op[0].cls, "m8");
        if (!strcmp(x->mn, "lea") && x->nop == 2) pf_leakey(&x->op[1], x->op[0].cls, x->key, sizeof x->key);
        else {
            size_t n = (size_t)snprintf(x->key, sizeof x->key, "%s%s", lock == 1 ? "lock " : "", x->mn);
            for (int i = 0; i < x->nop && n < sizeof x->key; i++) n += (size_t)snprintf(x->key + n, sizeof x->key - n, "%s%s", i ? "," : " ", i && pf_isshift(x->mn) && x->op[i].kind == PF_REG && x->op[i].reg == 1 && i == x->nop - 1 ? "cl" : x->op[i].cls);
        }
        pf_xrw(x);
        const PfOp *o = x->op; const int n = x->nop;
        if (((n == 2 && (!strcmp(x->mn, "xor") || !strcmp(x->mn, "sub") || !strcmp(x->mn, "pxor") || !strcmp(x->mn, "xorps") || !strcmp(x->mn, "xorpd")) && o[0].reg >= 0 && o[0].reg == o[1].reg) ||
             (n == 3 && (!strncmp(x->mn, "vpxor", 5) || !strncmp(x->mn, "vxorp", 5)) && o[1].reg >= 0 && o[1].reg == o[2].reg))) { x->fl |= PF_ZERO; x->nrd = 0; x->acc = -1; }
        if (c && lock != 2) {
            x->v = pf_xval(x->key, c->col);
            if (!x->v) {      /* operando de memoria sem linha propria: forma com registrador mais uma leitura */
                char k[96]; snprintf(k, sizeof k, "%s", x->key); char *q = strstr(k, ",m"); const char *sib = o[0].cls;
                if (q && !strchr(q + 1, ',') && *sib && *sib != 'm') { snprintf(q, sizeof k - (size_t)(q - k), ",%s", sib); x->v = pf_xval(k, c->col); x->ld = pf_xval(*sib == 'r' || *sib == 'k' ? "mov r64,m64" : "vmovups y,m256", c->col); if (x->v) x->fl |= PF_SPLIT; else x->ld = NULL; }
            }
        }
    }
    if (!x->v && !(x->fl & PF_ZERO)) x->fl |= PF_UNK;
}

typedef struct { char nm[24][8]; int n; } PfPorts;
typedef struct { unsigned mask; double c; } PfUse;
static int pf_port(PfPorts *P, const char *pre, char d) { char t[8]; snprintf(t, sizeof t, "%s%c", pre, d); for (int i = 0; i < P->n; i++) if (!strcmp(P->nm[i], t)) return i; if (P->n >= 20) return -1; strcpy(P->nm[P->n], t); return P->n++; }
typedef struct { char k[40]; double c; } PfGrp;      /* recurso sem portas nomeadas: soma das vazoes */
static void pf_grp(PfGrp *g, int *n, const char *k, double c) { for (int i = 0; i < *n; i++) if (!strcmp(g[i].k, k)) { g[i].c += c; return; } if (*n < 64) { snprintf(g[*n].k, sizeof g[0].k, "%s", k); g[(*n)++].c = c; } }
typedef struct { double front, port, dep, div, best; char portset[80], depdesc[24], grp[40]; int slots, unk, masked, split, inl, calls; int chain[24], nchain; double unit; const char *what; int depreg; } PfEst;
static void pf_addports(const char *s, const PfCpu *c, int skip_alu, PfPorts *P, PfUse *u, int *nu, PfGrp *g, int *ng) {
    for (const char *p = s; *p; ) {
        char *e; const long k = strtol(p, &e, 10); if (e == p || *e != '*') return;
        const char *t = e + 1; const size_t l = strcspn(t, "+"); p = t + l; if (*p) p++;
        const char *pre = *t == 'p' ? "p" : !strncmp(t, "FP", 2) ? "FP" : *t == 'V' && isdigit((unsigned char)t[1]) ? "V" : NULL;
        if (!pre) { char nm[40]; snprintf(nm, sizeof nm, "%.*s units", (int)(l < 30 ? l : 30), t); if (!(skip_alu && !strncmp(t, "ALU", 3))) pf_grp(g, ng, nm, (double)k * pf_group_tp(t, l, c->col)); continue; }
        if (skip_alu) continue;      /* a comparacao fundida usa a porta do desvio */
        unsigned m = 0; for (size_t i = strlen(pre); i < l; i++) { const int b = pf_port(P, c->isa ? "" : pre, t[i]); if (b >= 0) m |= 1u << b; }
        int j = 0; for (; j < *nu && u[j].mask != m; j++) ; if (j == *nu) { if (*nu >= 64) continue; u[j].mask = m; u[j].c = 0; (*nu)++; }
        u[j].c += (double)k;
    }
}
#define PF_ITER 64
static int pf_estimate(const PfAsm *a, int ia, int ib, const PfCpu *c, PfI *x, PfEst *r) {      /* x: ib-ia+1 instrucoes ja lidas */
    const int n = ib - ia + 1; memset(r, 0, sizeof *r); PfPorts P = {0}; PfUse u[64]; int nu = 0, ng = 0; PfGrp g[64]; double divs = 0;
    const PfVal *vl = c->isa ? NULL : pf_xval("mov r64,m64", c->col), *vs = c->isa ? NULL : pf_xval("mov m64,r64", c->col), *va = c->isa ? NULL : pf_xval("add r64,r64", c->col);
    const int noport = !c->isa && (*PF_XARCH[c->col] == 'Z' || strstr(PF_XARCH[c->col], "-E"));
    for (int i = 0; i < n; i++) {
        PfI *q = &x[i]; const PfVal *v = q->v; r->calls += pf_iscall(a->isa, q->mn); r->inl += a->v[ia + i].inl;
        if (q->fl & PF_UNK) { r->unk++; r->slots++; continue; }
        if (q->fl & PF_MASKED) r->masked++;
        if (q->fl & PF_SPLIT) r->split++;
        if (q->fl & PF_ZERO) { r->slots++; continue; }
        char nx = i + 1 < n ? x[i + 1].mn[0] : 0; const int jn = !a->isa && nx == 'j' && strcmp(x[i + 1].mn, "jmp");
        const int fus = jn && (v->fus || (!v->ports[0] && (!strcmp(q->mn, "cmp") || !strcmp(q->mn, "test"))));
        r->slots += v->slots - fus; if (fus) q->fl |= PF_FUSED;
        if (!a->isa && (strstr(q->mn, "div") || strstr(q->mn, "sqrt")) && !strstr(q->mn, "rsqrt")) divs += v->tp / 100.0;
        if (v->ports[0]) pf_addports(v->ports, c, fus, &P, u, &nu, g, &ng);
        if (noport) {      /* AMD (so as portas de ponto flutuante) e nucleos E (nenhuma): leituras, escritas e contas simples dividem as unidades de cada tipo */
            if (q->rdmem && vl) pf_grp(g, &ng, "load units", vl->tp / 100.0);
            if (q->wrmem && vs) pf_grp(g, &ng, "store units", vs->tp / 100.0);
            if (!v->ports[0] && !q->rdmem && !q->wrmem && v->tp) { const int simple = va && v->tp <= 100 && q->op[0].cls[0] == 'r' && !fus; pf_grp(g, &ng, simple ? "integer units" : q->mn, simple && v->tp <= va->tp ? va->tp / 100.0 : v->tp / 100.0); }
        }
        if (q->ld) pf_addports(q->ld->ports, c, 0, &P, u, &nu, g, &ng);
    }
    r->front = (double)r->slots / pf_width(c); r->div = divs;
    if (P.n && P.n <= 20) for (unsigned s = 1; s < 1u << P.n; s++) {
        double k = 0; for (int j = 0; j < nu; j++) if ((u[j].mask & ~s) == 0) k += u[j].c;
        const double b = k / __builtin_popcount(s); if (b > r->port + 1e-9) { r->port = b; size_t l = 0; r->portset[0] = 0; for (int j = 0; j < P.n; j++) if (s >> j & 1 && l + 9 < sizeof r->portset) l += (size_t)snprintf(r->portset + l, sizeof r->portset - l, "%s%s", l ? " " : "", P.nm[j]); }
    }
    for (int j = 0; j < ng; j++) if (g[j].c > r->port + 1e-9) { r->port = g[j].c; snprintf(r->portset, sizeof r->portset, "%s", g[j].k); }
    /* dependencias: executa o grafo por PF_ITER voltas com unidades infinitas; o crescimento por volta e o limite */
    double t[PF_MAXREG] = {0}, half[PF_MAXREG] = {0}; int by[PF_MAXREG]; for (int i = 0; i < PF_MAXREG; i++) by[i] = -1;
    int *pre = (int *)malloc((size_t)n * PF_ITER * sizeof *pre); if (!pre) return pf_err("out of memory");
    struct { const char *k; double t; int by; } mm[32]; int nm = 0; unsigned char w[PF_MAXREG] = {0}; for (int i = 0; i < n; i++) for (int k = 0; k < x[i].nwr; k++) w[x[i].wr[k]] = 1;
    for (int it = 0; it < PF_ITER; it++) {
        if (it == PF_ITER / 2) memcpy(half, t, sizeof t);
        for (int i = 0; i < n; i++) {
            PfI *q = &x[i]; const PfVal *v = q->v; double T = 0; int from = -1; pre[it * n + i] = -1;
#define PF_IN(tt, bb) do { const double z_ = (tt); if (z_ > T || (from < 0 && z_ >= T)) { T = z_; from = (bb); } } while (0)
            const int lr = v && v->reg >= 0 ? v->reg : (q->fl & PF_ZERO) || (v && v->mem >= 0) ? 0 : v || (q->fl & PF_UNK) ? (q->nwr ? 1 : 0) : 0, lm = q->ld ? q->ld->mem + lr : v && v->mem >= 0 ? v->mem : lr;
            for (int k = 0; k < q->nrd; k++) if (q->rd[k] != 32 || !a->isa) PF_IN(t[q->rd[k]] + lr, by[q->rd[k]]);
            if (q->acc >= 0) PF_IN(t[q->acc] + (v && v->acc >= 0 ? v->acc : lr), by[q->acc]);
            for (int k = 0; k < q->nad; k++) PF_IN(t[q->ad[k]] + lm, by[q->ad[k]]);
            const PfOp *mo = NULL; for (int k = 0; k < q->nop; k++) if (q->op[k].kind == PF_MEM) mo = &q->op[k];
            int inv = mo != NULL && (q->rdmem || q->wrmem); if (inv) for (int k = 0; k < mo->nar; k++) inv &= !w[mo->ar[k]];
            if (inv && q->rdmem) for (int k = 0; k < nm; k++) if (!strcmp(mm[k].k, mo->key)) PF_IN(mm[k].t + (q->wrmem ? 0 : lr), mm[k].by);      /* mesmo endereco escrito na volta anterior */
            pre[it * n + i] = from; const int me = it * n + i;
            for (int k = 0; k < q->nwr; k++) { const int post = a->isa && q->nad && q->wr[k] == q->ad[0]; if (post) { t[q->wr[k]] = t[q->ad[0]] + 1; by[q->wr[k]] = me; } else { t[q->wr[k]] = T; by[q->wr[k]] = me; } }
            if (inv && q->wrmem) { int k = 0; for (; k < nm && strcmp(mm[k].k, mo->key); k++) ; if (k == nm && nm < 32) mm[nm++].k = mo->key; if (k < 32) { mm[k].t = T + (v && v->st > 0 ? v->st : 0); mm[k].by = me; } }
        }
    }
    int br = -1; for (int i = 0; i < PF_MAXREG; i++) if (w[i]) { const double d = (t[i] - half[i]) / (PF_ITER / 2); if (d > r->dep + 1e-9) { r->dep = d; br = i; } }
    for (int k = 0; k < nm; k++) { const double d = mm[k].t / PF_ITER; if (d > r->dep + .5) { r->dep = d; br = -2 - k; } }
    r->depreg = br;
    if (br != -1) {      /* a cadeia: anda para tras ate repetir a mesma instrucao em outra volta */
        int p = br >= 0 ? by[br] : mm[-2 - br].by; unsigned char *seen = (unsigned char *)calloc((size_t)n, 1); int guard = 0;
        while (seen && p >= 0 && p / n > PF_ITER / 2) p = pre[p];
        while (seen && p >= 0 && !seen[p % n] && guard++ < n) { seen[p % n] = 1; p = pre[p]; }
        if (seen) memset(seen, 0, (size_t)n);
        while (seen && p >= 0 && !seen[p % n]) { seen[p % n] = 1; p = pre[p]; }
        if (seen) for (int i = 0; i < n && r->nchain < 24; i++) if (seen[i]) r->chain[r->nchain++] = i;
        free(seen);
    }
    free(pre);
#undef PF_IN
    r->best = r->front; r->what = "front end";
    if (r->port > r->best + 1e-9) { r->best = r->port; r->what = "execution ports"; }
    if (r->div > r->best + 1e-9) { r->best = r->div; r->what = "divider"; }
    if (r->dep > r->best + 1e-9) { r->best = r->dep; r->what = "dependency chain"; }
    return 1;
}
static const char *pf_aport(int col, char c) {
    static const char *const n1[] = {"Sint0", "Tint1", "Mint-multi", "Lls0", "Kls1", "Dstd0", "Estd1", "Vfp0", "Wfp1", "Bbr", NULL}, *const v2[] = {"Sint0", "Tint1", "Uint2", "Xint3", "Mint-multi0", "Nint-multi1", "Lls0", "Kls1", "Jload2", "Dstd0", "Estd1", "Vfp0", "Wfp1", "Yfp2", "Zfp3", "Bbr0", "Cbr1", NULL};
    for (const char *const *p = col ? v2 : n1; *p; p++) if (**p == c) return *p + 1;
    return "?";
}
static void pf_ports_human(const PfCpu *c, const char *s, char *o, size_t cap) {
    if (!c->isa || strstr(s, " units")) { snprintf(o, cap, "%s", s); return; }
    size_t n = 0; o[0] = 0; for (; *s && n + 16 < cap; s++) if (*s != ' ') n += (size_t)snprintf(o + n, cap - n, "%s%s", n ? " " : "", pf_aport(c->col, *s));
}
static void pf_uops_human(const PfCpu *c, const PfVal *v, char *o, size_t cap) {      /* "1*p01+1*p23"; no ARM com os nomes das unidades */
    if (!v->ports[0]) { snprintf(o, cap, "not published"); return; }
    if (!c->isa) { snprintf(o, cap, "%s", v->ports); return; }
    size_t n = 0; o[0] = 0;
    for (const char *p = v->ports; *p && n + 20 < cap; ) { const int k = atoi(p); p = strchr(p, 'p'); if (!p) break; p++; n += (size_t)snprintf(o + n, cap - n, "%s%d*(", n ? "+" : "", k); int f = 1; for (; *p && *p != '+' && n + 14 < cap; p++) { n += (size_t)snprintf(o + n, cap - n, "%s%s", f ? "" : "|", pf_aport(c->col, *p)); f = 0; } n += (size_t)snprintf(o + n, cap - n, ")"); if (*p) p++; }
}
static int pf_isfpacc(const char *m) { return !strncmp(m, "vadd", 4) || !strncmp(m, "add", 3) || !strncmp(m, "vfm", 3) || !strncmp(m, "vfnm", 4) || !strncmp(m, "fadd", 4) || !strncmp(m, "fmla", 4) || !strncmp(m, "fmadd", 5) || !strncmp(m, "vmul", 4) || !strncmp(m, "mul", 3) || !strncmp(m, "fmul", 4) || !strncmp(m, "vmax", 4) || !strncmp(m, "vmin", 4); }
/* o que baixa a estimativa, a partir do limite que manda */
static void pf_est_advice(const PfCpu *c, const PfI *x, const PfEst *r, PfOut *o) {
    if (!strcmp(r->what, "dependency chain")) {
        int fp = r->nchain > 0, ld = 0, lat = 0; const PfI *one = NULL;
        for (int i = 0; i < r->nchain; i++) { const PfI *q = &x[r->chain[i]]; const char k = q->nop ? q->op[0].cls[0] : 0; fp &= pf_isfpacc(q->mn) && k != 'r' && k != 'w' && !(c->isa && k == 'x'); ld |= q->rdmem && q->acc < 0; one = q; if (q->v) lat = q->v->acc >= 0 ? q->v->acc : q->v->reg; }
        const double other = r->front > r->port ? r->front : r->port;
        if (fp && one) { const int need = (int)ceil(r->dep / (other > 0.01 ? other : 0.25) - 1e-9); pf_p(o, "  To lower it: each result waits for the previous one (%s, %d cycles). Keep several independent accumulators and add them at the end; about %d copies of the chain would reach the next limit (%.2f). This changes the order of the additions, so floating-point results change in the last digits; -ffast-math (or -fassociative-math) lets the compiler do it.\n", one->mn, lat, need < 2 ? 2 : need, other); }
        else if (ld) pf_p(o, "  To lower it: the chain goes through a load, so the next step waits for memory (a linked list, or an index read from the previous element). Only a different data layout removes it: an array instead of a list, or several lists walked at the same time. A miss in the caches costs far more than the number above.\n");
        else pf_p(o, "  To lower it: break the chain in the lines marked \">\": work that does not need the result of the previous iteration should not use it.\n");
    } else if (!strcmp(r->what, "divider")) pf_p(o, "  To lower it: divide once outside the loop and multiply by the reciprocal inside (floating-point results change in the last digits), or use a constant or power-of-two divisor for integers.\n");
    else if (!strcmp(r->what, "execution ports")) { char h[160]; pf_ports_human(c, r->portset, h, sizeof h); pf_p(o, "  To lower it: the busiest units are %s. Fewer operations of that kind per element, or wider vectors, help; more accumulators do not.\n", h); }
    else pf_p(o, "  To lower it: %d slots per iteration at %d per cycle. Fewer instructions per element: wider vectors, unrolling to spread the loop counter, loads folded into the arithmetic instruction.\n", r->slots, pf_width(c));
}
static int pf_loop_show(const PfAsm *a, const PfLoop *l, const PfCpu *c, int detail, PfOut *o) {
    const int n = l->b - l->a + 1; if (n > 1500) { pf_p(o, "loop at line %d of %s: %d instructions, too long to estimate\n", l->l0, a->fn[l->fn].name, n); return 1; }
    PfI *x = (PfI *)malloc((size_t)n * sizeof *x); if (!x) return pf_err("out of memory");
    for (int i = 0; i < n; i++) pf_decode(a, &a->v[l->a + i], c, &x[i]);
    PfEst r; if (!pf_estimate(a, l->a, l->b, c, x, &r)) { free(x); return 0; }
    char where[80] = ""; if (l->l0) snprintf(where, sizeof where, l->l1 > l->l0 ? "lines %d-%d" : "line %d", l->l0, l->l1); else snprintf(where, sizeof where, "no line information");
    pf_p(o, "Loop in %s, %s (%d instructions): ESTIMATE at least %.2f cycles per iteration on %s; limit: %s%s\n", a->fn[l->fn].name, where, n, r.best, c->label, r.what, l->inner ? "" : " (it contains other loops: the number counts each inner instruction once)");
    if (detail) {
        char h[160]; pf_ports_human(c, r.portset, h, sizeof h);
        pf_p(o, "  limits, in cycles: front end %.2f (%d slots, %d per cycle) | ports %.2f%s%s%s | divider %.2f | dependency chain %.2f\n", r.front, r.slots, pf_width(c), r.port, *h ? " (" : "", h, *h ? ")" : "", r.div, r.dep);
        pf_p(o, "   line  lat  1/thr  uops on ports                     instruction   (> = in the dependency chain)\n"); int last = -1;
        for (int i = 0; i < n; i++) {
            const PfIns *q = &a->v[l->a + i]; const PfI *y = &x[i]; char u[64] = "", lt[16] = "", tp[16] = "", ln[12] = ""; int ch = 0; for (int k = 0; k < r.nchain; k++) ch |= r.chain[k] == i;
            if (q->line != last && q->line > 0) snprintf(ln, sizeof ln, "%d%s", q->line, pf_inmain(a, q) ? "" : "*");
            last = q->line;
            if (y->v) { pf_uops_human(c, y->v, u, sizeof u); const int L = y->v->mem > y->v->reg ? y->v->mem : y->v->reg; if (L >= 0) snprintf(lt, sizeof lt, "%d", L); if (y->v->tp) snprintf(tp, sizeof tp, "%.2f", y->v->tp / 100.0); if (y->fl & PF_FUSED) snprintf(u, sizeof u, "fused with the branch"); if (y->fl & PF_SPLIT) snprintf(u + strlen(u), sizeof u - strlen(u), " + load"); }
            else snprintf(u, sizeof u, "%s", y->fl & PF_ZERO ? "none (zeroing)" : "no data");
            pf_p(o, " %c%5s %4s %6s  %-32s  %s%s\n", ch ? '>' : ' ', ln, lt, tp, u, q->t, y->fl & PF_MASKED ? "   [mask: cost of the form without it]" : "");
        }
        if (r.unk) pf_p(o, "  %d instruction%s without data for this processor: counted as one slot and one cycle, so the real cost can be higher.\n", r.unk, r.unk > 1 ? "s" : "");
        if (r.inl) pf_p(o, "  %d instructions come from inline assembly.\n", r.inl);
        if (r.calls) pf_p(o, "  The loop calls %d function%s: what they cost is NOT counted.\n", r.calls, r.calls > 1 ? "s" : "");
        pf_est_advice(c, x, &r, o);
    } else if (r.unk || r.calls) pf_p(o, "  (%d instructions without data, %d calls not counted)\n", r.unk, r.calls);
    free(x); return 1;
}
