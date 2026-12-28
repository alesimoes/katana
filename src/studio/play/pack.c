/* ---------- studio/play/pack.c: abrir, conferir e gravar o recipiente .kpak (docs/studio/pack.md) ----------
 * So o recipiente: cabecalho, secoes, hashes e a conferencia dos indices. Quem transforma GLB em secoes e a tarefa T1 (src/studio/pack/).
 * O pacote e dado de fora: depois de pl_pack_open nenhum indice dele aponta para fora. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>

static const struct { uint32_t tag, stride; size_t ptr, num; } PL_SEC_INFO[] = {
#define PL_X(a, b, c, d, T, f) { PL_TAG(a, b, c, d), sizeof(T), offsetof(PlPack, f), offsetof(PlPack, n_##f) },
    PL_SECTIONS(PL_X)
#undef PL_X
};
#define PL_NINFO (sizeof PL_SEC_INFO / sizeof *PL_SEC_INFO)
/* o tipo de cada secao, para quem grava: pl_sec(&o, PL_TAG(...), p, n) confere o tamanho do item por aqui */
static uint32_t pl_stride(uint32_t tag) { for (size_t i = 0; i < PL_NINFO; i++) if (PL_SEC_INFO[i].tag == tag) return PL_SEC_INFO[i].stride; return 0; }

static int pl_in(uint64_t a, uint64_t n, uint64_t tot) { return a <= tot && n <= tot - a; }
static int pl_ref(uint32_t i, uint32_t n) { return i == PL_NONE || i < n; }
/* todo indice de uma secao para outra; devolve o que esta errado, ou NULL */
static const char *pl_check(const PlPack *k, uint32_t *at) {
#define PL_EACH(f) for (uint32_t i = *at = 0; i < k->n_##f; *at = ++i)
#define PL_NAME(x) if ((x) >= k->n_strs) return "a name outside STRS"
    if (!k->n_strs || k->strs[0] || k->strs[k->n_strs - 1]) return "STRS must begin and end with a zero";
    if (k->n_world != 1) return "WRLD must have exactly one item";
    PL_EACH(mesh) {
        const PlMesh *m = &k->mesh[i]; uint32_t l = 0; PL_NAME(m->name);
        if (!m->npart || !pl_in(m->part0, m->npart, k->n_part) || !pl_ref(m->skel, k->n_skel)) return "MESH: part or skeleton out of range";
        for (uint32_t j = 0; j < m->npart; j++) { const uint32_t d = k->part[m->part0 + j].lod; if (j ? d != l && d != l + 1 : d != 0) return "MESH: levels of detail out of order"; l = d; }
        if (m->nlod != l + 1) return "MESH: wrong number of levels";
        for (uint32_t j = 0; j < m->npart; j++) {      /* pele: a junta tem de existir no esqueleto desta malha */
            const PlPart *p = &k->part[m->part0 + j]; if (!pl_in(p->clus0, p->nclus, k->n_clus)) return "MESH: cluster out of range";
            for (uint32_t c = 0; c < p->nclus; c++) {
                const PlCluster *q = &k->clus[p->clus0 + c]; if ((q->skin0 != PL_NONE) != (m->skel != PL_NONE)) return "MESH: skin without skeleton, or skeleton without skin";
                if (q->skin0 == PL_NONE) continue;
                if (!pl_in(q->skin0, q->nvert, k->n_skin)) return "MESH: skin out of range";
                for (uint32_t v = 0; v < q->nvert; v++) for (int w = 0; w < 4; w++) if (k->skin[q->skin0 + v].joint[w] >= k->skel[m->skel].njoint) return "MESH: joint out of range";
            }
        }
    }
    PL_EACH(part) if (k->part[i].mat >= k->n_mat || !pl_in(k->part[i].clus0, k->part[i].nclus, k->n_clus)) return "PART: material or cluster out of range";
    PL_EACH(clus) {
        const PlCluster *c = &k->clus[i]; if (!c->ntri || c->ntri > PL_CLUS_TRI || c->nvert > PL_CLUS_VERT || !pl_in(c->vert0, c->nvert, k->n_vert) || !pl_in(c->tri0, c->ntri, k->n_tris) || (c->skin0 != PL_NONE && !pl_in(c->skin0, c->nvert, k->n_skin))) return "CLUS: vertices or triangles out of range";
        for (uint32_t t = 0; t < c->ntri; t++) for (int v = 0; v < 3; v++) if (k->tris[c->tri0 + t].v[v] >= c->nvert) return "CLUS: triangle points past its vertices";
    }
    PL_EACH(mat) { const PlMat *m = &k->mat[i]; PL_NAME(m->name); if (m->alpha > PL_BLEND || !pl_ref(m->tex_base, k->n_tex) || !pl_ref(m->tex_normal, k->n_tex) || !pl_ref(m->tex_orm, k->n_tex) || !pl_ref(m->tex_emissive, k->n_tex)) return "MATL: texture out of range"; }
    PL_EACH(tex) {
        const PlTex *t = &k->tex[i]; uint64_t need = 0; PL_NAME(t->name);
        if (t->format < PL_RGBA8 || t->format > PL_BC5 || !t->w || !t->h || !t->nmip || t->nmip > 16 || t->wrap_u > PL_MIRROR || t->wrap_v > PL_MIRROR) return "TEXT: unknown format or empty image";
        for (int l = 0; l < t->nmip; l++) need += pl_mip_bytes(t, l);
        if (t->off % 16 || t->bytes != need || !pl_in(t->off, t->bytes, k->n_tdat)) return "TEXT: data out of range";
    }
    PL_EACH(skel) {
        const PlSkel *s = &k->skel[i]; PL_NAME(s->name); if (!s->njoint || s->njoint > 65535 || !pl_in(s->joint0, s->njoint, k->n_joint)) return "SKEL: joint out of range";
        for (uint32_t j = 0; j < s->njoint; j++) { const uint32_t p = k->joint[s->joint0 + j].parent; if (p != PL_NONE && p >= j) return "SKEL: a parent must come before its child"; }
    }
    PL_EACH(joint) PL_NAME(k->joint[i].name);
    PL_EACH(clip) { const PlClip *c = &k->clip[i]; PL_NAME(c->name); if (c->skel >= k->n_skel || !c->nframe || !(c->rate > 0) || !pl_in(c->key0, (uint64_t)c->nframe * k->skel[c->skel].njoint, k->n_ckey)) return "CLIP: skeleton or keys out of range"; }
    PL_EACH(coll) { const PlColl *c = &k->coll[i]; if (c->shape > PL_TRIMESH || c->inst >= k->n_inst || (i && c->inst < c[-1].inst) || (c->shape == PL_TRIMESH && !pl_in(c->tri0, c->ntri, k->n_ctri))) return "COLL: out of range or out of order"; }
    PL_EACH(inst) {
        const PlInst *t = &k->inst[i]; PL_NAME(t->name); PL_NAME(t->rule);
        if (t->mesh >= k->n_mesh || t->kind > PL_ACTOR || !pl_in(t->coll0, t->ncoll, k->n_coll) || !pl_ref(t->clip, k->n_clip)) return "INST: mesh, clip or collider out of range";
        if (t->clip != PL_NONE && k->clip[t->clip].skel != k->mesh[t->mesh].skel) return "INST: the clip is of another skeleton";
        for (uint32_t c = 0; c < t->ncoll; c++) if (k->coll[t->coll0 + c].inst != i) return "INST: a collider of another instance";
    }
    PL_EACH(mark) { PL_NAME(k->mark[i].name); if (k->mark[i].kind > PL_MARK_PLACE) return "MARK: unknown kind"; }
    PL_EACH(light) if (k->light[i].kind > 1 || !pl_ref(k->light[i].inst, k->n_inst)) return "LGHT: unknown kind or instance";
#undef PL_EACH
#undef PL_NAME
    return NULL;
}
PL_API PlPack *pl_pack_open(const char *path, char *err, size_t n) {
    static char none[1]; if (!err) { err = none; n = 1; }
    struct stat st; const int fd = open(path, O_RDONLY | O_CLOEXEC); PlPack *k = NULL; void *m = MAP_FAILED; size_t len = 0;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode)) { snprintf(err, n, "cannot read %.200s", path); goto bad; }
    len = (size_t)st.st_size; if (len < sizeof(PlHead)) { snprintf(err, n, "not a pack: the file is too short"); goto bad; }
    m = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0); if (m == MAP_FAILED) { snprintf(err, n, "cannot map %.200s", path); goto bad; }
    PlHead h; memcpy(&h, m, sizeof h);
    if (h.magic != PL_MAGIC) { snprintf(err, n, "not a pack"); goto bad; }
    if (h.format != PL_FORMAT) { snprintf(err, n, "pack format %u, this program reads %u: build it again", h.format, PL_FORMAT); goto bad; }
    if (h.bytes != len || h.nsec > PL_MAX_SEC || sizeof h + h.nsec * sizeof(PlSec) > len) { snprintf(err, n, "the pack is cut or has extra bytes"); goto bad; }
    const PlSec *s = (const PlSec *)((const uint8_t *)m + sizeof h);
    if (pl_hash64(s, h.nsec * sizeof *s) != h.hash) { snprintf(err, n, "the section table is damaged"); goto bad; }
    if (!(k = calloc(1, sizeof *k))) { snprintf(err, n, "out of memory"); goto bad; }
    k->base = m; k->bytes = len; k->hash = h.hash;
    for (uint32_t i = 0; i < h.nsec; i++) {
        const int name = (int)(s[i].tag & 0xFF) >= 32; char t[5]; memcpy(t, &s[i].tag, 4); t[4] = 0;
        if (!name || !s[i].stride || s[i].off % PL_ALIGN || s[i].count > PL_NONE - 1 || s[i].off > len || s[i].count > (len - s[i].off) / s[i].stride) { snprintf(err, n, "section %u is outside the file", i); goto bad; }
        for (uint32_t j = 0; j < i; j++) if (s[j].tag == s[i].tag) { snprintf(err, n, "section %s appears twice", t); goto bad; }
        for (size_t j = 0; j < PL_NINFO; j++) if (PL_SEC_INFO[j].tag == s[i].tag) {
            if (PL_SEC_INFO[j].stride != s[i].stride) { snprintf(err, n, "section %s has items of %u bytes, expected %u", t, s[i].stride, PL_SEC_INFO[j].stride); goto bad; }
            const void *p = (const uint8_t *)m + s[i].off; const uint32_t c = (uint32_t)s[i].count; memcpy((char *)k + PL_SEC_INFO[j].ptr, &p, sizeof p); memcpy((char *)k + PL_SEC_INFO[j].num, &c, sizeof c);
        }
    }
    uint32_t at = 0; const char *why = pl_check(k, &at); if (why) { snprintf(err, n, "%s (item %u)", why, at); goto bad; }
    close(fd); return k;
bad:
    free(k); if (m != MAP_FAILED) munmap(m, len);
    if (fd >= 0) close(fd);
    return NULL;
}
PL_API int pl_pack_verify(const PlPack *k, char *err, size_t n) {
    const PlHead *h = (const PlHead *)k->base; const PlSec *s = (const PlSec *)(h + 1);
    for (uint32_t i = 0; i < h->nsec; i++) if (pl_hash64(k->base + s[i].off, (size_t)(s[i].count * s[i].stride)) != s[i].hash) { if (err) snprintf(err, n, "section %.4s is damaged", (const char *)&s[i].tag); return 0; }
    return 1;
}
PL_API void pl_pack_close(PlPack *k) { if (k) { munmap((void *)k->base, k->bytes); free(k); } }

/* gravar: a mesma lista de secoes da sempre os mesmos bytes. Vai para um arquivo ao lado e troca de nome no fim: nunca fica um pacote pela metade */
typedef struct { uint32_t n; struct { uint32_t tag; const void *p; uint64_t count; } sec[PL_MAX_SEC]; } PlOut;
PL_API void pl_sec(PlOut *o, uint32_t tag, const void *p, uint64_t count) { if (count && o->n < PL_MAX_SEC) { o->sec[o->n].tag = tag; o->sec[o->n].p = p; o->sec[o->n++].count = count; } }
PL_API int pl_pack_write(const PlOut *o, const char *path, char *err, size_t n) {
    static const uint8_t zero[PL_ALIGN]; PlSec t[PL_MAX_SEC]; memset(t, 0, sizeof t); uint64_t at = sizeof(PlHead) + o->n * sizeof(PlSec); char tmp[4200];
    for (uint32_t i = 0; i < o->n; i++) {
        const uint32_t st = pl_stride(o->sec[i].tag); if (!st) { snprintf(err, n, "unknown section %.4s", (const char *)&o->sec[i].tag); return 0; }
        at = (at + PL_ALIGN - 1) / PL_ALIGN * PL_ALIGN; t[i].tag = o->sec[i].tag; t[i].stride = st; t[i].off = at; t[i].count = o->sec[i].count; t[i].hash = pl_hash64(o->sec[i].p, (size_t)(st * t[i].count)); at += st * t[i].count;
    }
    const PlHead h = { PL_MAGIC, PL_FORMAT, o->n, 0, at, pl_hash64(t, o->n * sizeof *t) };
    if (snprintf(tmp, sizeof tmp, "%s.%ld.tmp", path, (long)getpid()) >= (int)sizeof tmp) { snprintf(err, n, "the path is too long"); return 0; }
    FILE *f = fopen(tmp, "wb"); if (!f) { snprintf(err, n, "cannot write %.200s", tmp); return 0; }
    uint64_t pos = sizeof h + o->n * sizeof *t; int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(t, sizeof *t, o->n, f) == o->n;
    for (uint32_t i = 0; ok && i < o->n; i++) {
        const size_t gap = (size_t)(t[i].off - pos), len = (size_t)(t[i].stride * t[i].count);
        ok = fwrite(zero, 1, gap, f) == gap && fwrite(o->sec[i].p, 1, len, f) == len; pos = t[i].off + len;
    }
    if (fclose(f)) ok = 0;
    if (ok && rename(tmp, path)) ok = 0;
    if (!ok) { unlink(tmp); snprintf(err, n, "cannot write %.200s", path); }
    return ok;
}
