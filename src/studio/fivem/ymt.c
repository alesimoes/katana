/* ---------- studio/fivem/ymt.c: o .ymt de uma pessoa: quais pecas, texturas e objetos presos ela tem (CPedVariationInfo) ----------
 * O arquivo traz a propria descricao: cada estrutura com seus campos, por resumo do nome. Varios nomes nao sao publicos, entao a tabela
 * guarda os resumos: {campo, lugar, tipo, indice, referencia}; 0x100 = o tipo dos itens da lista seguinte. */
typedef struct { uint32_t name, key, unk, size; struct { uint32_t name; int at, type, ix; uint32_t ref; } f[16]; } PvStruct;
#define PV_ITEM 0x100
enum { PV_ROOT = 0x16760659, PV_COMP = 0xD2E926F4u, PV_DRAW = 0x5B7EF462, PV_TEX = 0x3DCECA65, PV_CLOTH = 0x85559CF3u, PV_INFO = 0x6F419FC9, PV_PROPS = 0xAA681042u, PV_PROP = 0x05A2B494, PV_PTEX = 0x0F2BA572, PV_ANCHOR = 0x815D6E03u };
static const PvStruct PV_S[] = {
    {PV_ROOT, 0xF0423679u, 0x300, 112, {{0x49A0E46C, 0, 1, 0, 0}, {0xF3928A70u, 1, 1, 0, 0}, {0x364F037B, 2, 1, 0, 0}, {0x12CAF91F, 3, 1, 0, 0}, {PV_ITEM, 0, 0x11, 0, 0}, {0xB29BE228u, 4, 0x50, 4, 12}, {PV_ITEM, 0, 5, 0, PV_COMP}, {0xE2489C4Fu, 16, 0x52, 6, 0}, {PV_ITEM, 0, 5, 0, 0x0F1763DF}, {0x7F049899, 32, 0x52, 8, 0}, {PV_ITEM, 0, 5, 0, PV_INFO}, {0x23532A3B, 48, 0x52, 10, 0}, {0x8590ADD8u, 64, 5, 0, PV_PROPS}, {0x8B566EA2u, 104, 0x4A, 0, 0}}},
    {PV_COMP, 0x78A5141F, 0x300, 24, {{0xC8F5438Bu, 0, 0x11, 0, 0}, {PV_ITEM, 0, 5, 0, PV_DRAW}, {0x68AC8351, 8, 0x52, 1, 0}}},
    {PV_DRAW, 0x076536BE, 0x300, 48, {{0xAECFE243u, 0, 0x11, 0, 0}, {0xA7431FBAu, 1, 0x11, 0, 0}, {PV_ITEM, 0, 5, 0, PV_TEX}, {0x4A92222A, 8, 0x52, 2, 0}, {0x92E68DB3u, 24, 5, 0, PV_CLOTH}}},
    {PV_TEX, 0xFEAC7FE2u, 0, 3, {{0x6A6B87C3, 0, 0x11, 0, 0}, {0x36896D17, 1, 0x11, 0, 0}}},
    {PV_CLOTH, 0x1E55BE07, 0, 24, {{0xA893A361u, 0, 1, 0, 0}}},
    {PV_INFO, 0xDC2BA2D2u, 0x200, 48, {{0x2FD08CEF, 0, 0x4A, 0, 0}, {0xFC507D28u, 4, 0x4A, 0, 0}, {PV_ITEM, 0, 0x21, 0, 0}, {0x07AE529D, 8, 0x50, 2, 5}, {0x67D26872, 28, 0x15, 0, 0}, {0x817AF4D5u, 32, 0x65, 32, 0}, {0x72039CC8, 36, 0x65, 32, 0}, {0x6032815C, 40, 0x64, 16, 0x34B4A664}, {0x7E103C8B, 42, 0x13, 0, 0}, {0xD12F579Du, 44, 0x11, 0, 0}, {0xFA1F27BFu, 45, 0x11, 0, 0}}},
    {PV_PROPS, 0x6AD7318B, 0x300, 40, {{0x9AE1215Fu, 0, 0x11, 0, 0}, {PV_ITEM, 0, 5, 0, PV_PROP}, {0xE8A00D49u, 8, 0x52, 1, 0}, {PV_ITEM, 0, 5, 0, PV_ANCHOR}, {0x09AD30FA, 24, 0x52, 3, 0}}},
    {PV_PROP, 0x78FB596E, 0x300, 56, {{0xBFD63D3Bu, 0, 0x4A, 0, 0}, {PV_ITEM, 0, 0x21, 0, 0}, {0x38316765, 4, 0x50, 1, 5}, {PV_ITEM, 0, 5, 0, PV_PTEX}, {0xF3B8348Au, 24, 0x52, 3, 0}, {0xFCB2E6C0u, 40, 0x63, 3, 0xFB1CEDD7u}, {0x3F96B72D, 44, 0x15, 0, 0}, {0x67D26872, 48, 0x13, 0, 0}, {0xA2CB2BDCu, 50, 0x11, 0, 0}, {0xE384F7ECu, 51, 0x11, 0, 0}, {0xAC887A91u, 52, 0x11, 0, 0}}},
    {PV_PTEX, 0xA4F19689u, 0x200, 12, {{0x817AF4D5u, 0, 0x65, 32, 0}, {0x72039CC8, 4, 0x65, 32, 0}, {0x6A6B87C3, 8, 0x11, 0, 0}, {0x7388DDF9, 9, 0x11, 0, 0}, {0xE3A9488Au, 10, 0x11, 0, 0}, {0x36896D17, 11, 0x11, 0, 0}}},
    {PV_ANCHOR, 0x180E0DA4, 0x300, 24, {{PV_ITEM, 0, 0x11, 0, 0}, {0x8856F65Au, 0, 0x52, 0, 0}, {0x7019CA89, 16, 0x62, 0, 0xA8F3C93Du}}}};
static const struct { uint32_t name, key; int first, n; uint32_t v[14]; } PV_E[] = {
    {0x34B4A664, 0xCEF3CD96u, -1, 14, {0x1C6C1DF7, 0x451AF524, 0x2986AB03, 0xADF45CF6u, 0xDCFD492Au, 0xC20348D4u, 0xA67E51A2u, 0x891EF1D1u, 0x5AA4D585, 0xE01D3A0Eu, 0x3EAF3C2A, 0xD870DE38u, 0x8DA34B66u, 0x36E4E25A}},
    {0xFB1CEDD7u, 0x5C8052A1, 0, 3, {0xDFFAFA64u, 0xDEA3391Au, 0xCA687C03u}},
    {0xA8F3C93Du, 0x4E0B7113, 0, 14, {0x8E6C331Cu, 0x431259DE, 0x07247343, 0x791E381B, 0x05F7023A, 0xDC2874D4u, 0x37BF6700, 0x436D4A61, 0xA5A06FBEu, 0x419CE7A8, 0x69DF2339, 0x240CD11C, 0x8C95CA76u, 0x27ACDE7D}}};
#define PV_MAX 8
typedef struct { int n; struct { int mask, tex; } d[PV_MAX]; } PvComp;      /* mask: 1 = serve em qualquer tom de pele, 17 = segue o tom */
typedef struct { uint32_t dlc; PvComp c[12]; struct { int anchor, tex, flags; } p[PV_MAX]; int np; } PvSet;
static void pv_list(uint8_t *p, uint32_t ptr, int n) { if (n) { fvm_le(p, ptr); fvm_le(p + 8, (uint32_t)n | (uint32_t)n << 16); } }
static size_t pv_save(const PvSet *v, const char *path, char *err, size_t cap) {
    FvmOut *o = calloc(1, sizeof *o); uint8_t R[112] = {0}, *root; if (!o) abort(); fvm_add(o, PV_ROOT, R, sizeof R, 1); StB co = {0}, in = {0}; const uint32_t none = fr_hash("none"); int many = 0, vars = 0;
    for (int c = 0, k = 0; c < 12; c++) {
        R[4 + c] = v->c[c].n ? (uint8_t)k++ : 255; if (!v->c[c].n) continue; StB dr = {0}; uint8_t C[24] = {0}; int all = 0; many |= v->c[c].n > 1;
        for (int d = 0; d < v->c[c].n; d++) { uint8_t D[48] = {0}, T[3 * 26] = {0}, I[48] = {0}; const int nt = v->c[c].d[d].tex; for (int t = 0; t < nt; t++) { T[3 * t] = v->c[c].d[d].mask & 16 ? 1 : 0; T[3 * t + 1] = 255; } D[0] = (uint8_t)v->c[c].d[d].mask; pv_list(D + 8, fvm_add(o, PV_TEX, T, 3 * (size_t)nt, 1), nt); sb_add(&dr, D, 48); all += nt; vars |= nt > 1; fvm_le(I, none); fvm_le(I + 4, none); I[44] = (uint8_t)c; I[45] = (uint8_t)d; sb_add(&in, I, 48); }
        C[0] = (uint8_t)all; pv_list(C + 8, fvm_add(o, PV_DRAW, dr.p, dr.n, 1), v->c[c].n); sb_add(&co, C, 24); free(dr.p);
    }
    R[0] = (uint8_t)vars; R[1] = (uint8_t)many; if (co.n) { pv_list(R + 16, fvm_add(o, PV_COMP, co.p, co.n, 1), (int)(co.n / 24)); pv_list(R + 48, fvm_add(o, PV_INFO, in.p, in.n, 1), (int)(in.n / 48)); } free(co.p); free(in.p);
    if (v->np) {
        StB pr = {0}, an = {0}; for (int a = 0; a < 13; a++) {      /* seguidos por lugar do corpo; propId conta dentro dele */
            uint8_t cnt[PV_MAX], A[24] = {0}; int k = 0; for (int i = 0; i < v->np; i++) if (v->p[i].anchor == a) { uint8_t P[56] = {0}, T[12 * 26] = {0}; const int nt = v->p[i].tex; for (int t = 0; t < nt; t++) { T[12 * t + 8] = (uint8_t)t; T[12 * t + 11] = 255; } fvm_le(P, none); pv_list(P + 24, fvm_add(o, PV_PTEX, T, 12 * (size_t)nt, 1), nt); fvm_le(P + 40, (uint32_t)v->p[i].flags); P[50] = (uint8_t)a; P[51] = (uint8_t)k; sb_add(&pr, P, 56); cnt[k++] = (uint8_t)nt; }
            if (k) { pv_list(A, fvm_add(o, 0x11, cnt, (size_t)k, 1), k); fvm_le(A + 16, (uint32_t)a); sb_add(&an, A, 24); }
        }
        R[64] = (uint8_t)v->np; pv_list(R + 72, fvm_add(o, PV_PROP, pr.p, pr.n, 1), v->np); pv_list(R + 88, fvm_add(o, PV_ANCHOR, an.p, an.n, 1), (int)(an.n / 24)); free(pr.p); free(an.p);
    }
    fvm_le(R + 104, v->dlc); root = (uint8_t *)o->b[0].d.p; memcpy(root, R, sizeof R);
    FrOut r = {0}; const int ns = (int)(sizeof PV_S / sizeof *PV_S), ne = (int)(sizeof PV_E / sizeof *PV_E), h = fr_new(&r, 0x70, 0), db = fr_new(&r, 16 * (size_t)o->n, 0), eb = fr_new(&r, 0x18 * (size_t)ne, 0), sb = fr_new(&r, 0x20 * (size_t)ns, 0); fr_head(&r, h, 0x405bc808); fr_u32(&r, h, 0x10, 0x50524430); fr_u16(&r, h, 0x14, 0x79); fr_u32(&r, h, 0x1C, 1);
    for (int i = 0; i < ns; i++) { const PvStruct *s = &PV_S[i]; int n = 0; while (n < 16 && s->f[n].name) n++; const int f = fr_new(&r, 16 * (size_t)n, 0); for (int k = 0; k < n; k++) { const size_t e = 16 * (size_t)k; fr_u32(&r, f, e, s->f[k].name); fr_u32(&r, f, e + 4, (uint32_t)s->f[k].at); fr_u8(&r, f, e + 8, (unsigned)s->f[k].type); fr_u16(&r, f, e + 10, (unsigned)s->f[k].ix); fr_u32(&r, f, e + 12, s->f[k].ref); } const size_t e = 0x20 * (size_t)i; fr_u32(&r, sb, e, s->name); fr_u32(&r, sb, e + 4, s->key); fr_u32(&r, sb, e + 8, s->unk); fr_ptr(&r, sb, e + 0x10, f, 0); fr_u32(&r, sb, e + 0x18, s->size); fr_u16(&r, sb, e + 0x1E, (unsigned)n); }
    for (int i = 0; i < ne; i++) { const int f = fr_new(&r, 8 * (size_t)PV_E[i].n, 0); for (int k = 0; k < PV_E[i].n; k++) { fr_u32(&r, f, 8 * (size_t)k, PV_E[i].v[k]); fr_u32(&r, f, 8 * (size_t)k + 4, (uint32_t)(PV_E[i].first + k)); } const size_t e = 0x18 * (size_t)i; fr_u32(&r, eb, e, PV_E[i].name); fr_u32(&r, eb, e + 4, PV_E[i].key); fr_ptr(&r, eb, e + 8, f, 0); fr_u32(&r, eb, e + 0x10, (uint32_t)PV_E[i].n); }
    for (int i = 0; i < o->n; i++) { const int b = fr_new(&r, o->b[i].d.n, 0); fr_put(&r, b, 0, o->b[i].d.p, o->b[i].d.n); fr_u32(&r, db, 16 * (size_t)i, o->b[i].name); fr_u32(&r, db, 16 * (size_t)i + 4, (uint32_t)o->b[i].d.n); fr_ptr(&r, db, 16 * (size_t)i + 8, b, 0); free(o->b[i].d.p); }
    fr_ptr(&r, h, 0x20, sb, 0); fr_ptr(&r, h, 0x28, eb, 0); fr_ptr(&r, h, 0x30, db, 0); fr_u16(&r, h, 0x48, (unsigned)ns); fr_u16(&r, h, 0x4A, (unsigned)ne); fr_u16(&r, h, 0x4C, (unsigned)o->n); free(o); const size_t n = fr_save(&r, 2, path, err, cap); fr_free(&r); return n;
}
static const uint8_t *pv_gl(FvmIn *m, const uint8_t *p, uint32_t type, size_t each, int *n) { *n = (int)fi_u16(p + 8); if (!*n) return NULL; if (fvm_what(m, sg_u32(p)) != type) { m->bad++; *n = 0; return NULL; } const uint8_t *q = fvm_at(m, sg_u32(p), each * (size_t)*n); if (!q) *n = 0; return q; }
/* le de volta. A descricao dentro do arquivo tem de ser a que o jogo conhece: os lugares dos campos dependem dela */
static int pv_read(const char *path, const char *what, PvSet *v, FvSay *s) {
    FvmIn m; char er[200]; memset(v, 0, sizeof *v); memset(&m, 0, sizeof m); if (!fv_binary(path, what, s)) return 0; if (!fi_open(path, &m.r, er, sizeof er)) { fv_say(s, 2, "%s %s", what, er); return 0; }
    const uint8_t *h = fi_at(&m.r, FR_SYS, 0x70); if (h) { m.ns = (int)fi_u16(h + 0x48); m.nb = (int)fi_u16(h + 0x4C); m.st = fi_at(&m.r, fi_u64(h + 0x20), 0x20 * (size_t)m.ns); m.bl = fi_at(&m.r, fi_u64(h + 0x30), 16 * (size_t)m.nb); } const uint32_t rp = h ? sg_u32(h + 0x1C) : 0; const uint8_t *t = h && m.st && m.bl && fvm_what(&m, rp) == PV_ROOT ? fvm_at(&m, rp, 112) : NULL; if (!t) { fv_say(s, 2, "%s does not describe the parts of a person", what); fi_free(&m.r); return 0; }
    for (int i = 0; i < m.ns; i++) for (size_t k = 0; k < sizeof PV_S / sizeof *PV_S; k++) if (sg_u32(m.st + 0x20 * i) == PV_S[k].name && (sg_u32(m.st + 0x20 * i + 4) != PV_S[k].key || sg_u32(m.st + 0x20 * i + 0x18) != PV_S[k].size)) fv_say(s, 2, "%s: the structure %08x is from another edition of the game", what, PV_S[k].name);
    int nc, ni, np, tot = 0, all = 0; const uint8_t *c = pv_gl(&m, t + 16, PV_COMP, 24, &nc), *in = pv_gl(&m, t + 48, PV_INFO, 48, &ni), *p = pv_gl(&m, t + 72, PV_PROP, 56, &np); v->dlc = sg_u32(t + 104);
    for (int k = 0; k < 12; k++) { const int a = t[4 + k]; if (a == 255) continue; if (a >= nc) { fv_say(s, 2, "%s: the component %d points at an entry that does not exist", what, k); continue; } int nd, sum = 0; const uint8_t *d = pv_gl(&m, c + 24 * a + 8, PV_DRAW, 48, &nd); if (nd > PV_MAX) fv_say(s, 1, "%s: component %d has %d models: only the first %d are checked", what, k, nd, PV_MAX);
        for (int i = 0; i < nd; i++) { int nt; pv_gl(&m, d + 48 * i + 8, PV_TEX, 3, &nt); if (!nt) fv_say(s, 2, "%s: the model %d of the component %d has no texture", what, i, k); sum += nt; if (i < PV_MAX) { v->c[k].d[i].mask = d[48 * i]; v->c[k].d[i].tex = nt; v->c[k].n = i + 1; } int has = 0; for (int q = 0; q < ni; q++) has |= in[48 * q + 44] == k && in[48 * q + 45] == i; if (!has) fv_say(s, 2, "%s: the model %d of the component %d has no description", what, i, k); } if ((uint8_t)sum != c[24 * a]) fv_say(s, 2, "%s: the component %d says it has %d textures and lists %d", what, k, c[24 * a], sum); tot += sum; all += nd; }
    if (np > PV_MAX) { fv_say(s, 1, "%s: %d props: only the first %d are checked", what, np, PV_MAX); np = PV_MAX; } for (int i = 0; i < np; i++) { int nt; pv_gl(&m, p + 56 * i + 24, PV_PTEX, 12, &nt); v->p[i].anchor = p[56 * i + 50]; v->p[i].tex = nt; v->p[i].flags = (int)sg_u32(p + 56 * i + 40); if (!nt || v->p[i].anchor > 12) fv_say(s, 2, "%s: the prop %d has no texture or no place on the body", what, i); } v->np = np; if (t[64] < np) fv_say(s, 2, "%s: %d props counted and %d listed", what, t[64], np);
    fvm_close(&m, what, s); fv_say(s, 0, "%s read back: %d models in %d components with %d textures, %d props", what, all, nc, tot, np); return 1;
}
