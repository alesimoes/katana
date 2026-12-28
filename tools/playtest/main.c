/* teste do recipiente .kpak e de play.h (docs/studio/pack.md): sh tools/playtest/run.sh. So usa src/studio/play, como fara o jogador que acompanha um jogo */
#include "studio/play/all.c"
static int n_ok, n_bad;
static void is(const char *what, int ok) { if (ok) n_ok++; else { n_bad++; printf("FAIL %s\n", what); } }
static PlMesh mesh; static PlPart part[2]; static PlCluster clus[2]; static PlVert vert[6]; static PlSkin skin[6]; static PlTri8 tris[2]; static PlMat mat; static PlTex tex; static uint8_t tdat[4 + 16 + 64];
static PlSkel skel; static PlJoint joint[2]; static PlClip clip; static PlKey ckey[4]; static PlColl coll[2]; static PlCTri ctri; static PlInst inst[2]; static PlMark mark; static PlLight light; static PlWorld world;
static const char strs[] = "\0gem\0walk", rule[] = "{}";
static void fill(void) {
    memset(&mesh, 0, sizeof mesh); mesh.name = 1; mesh.npart = 2; mesh.nlod = 2; mesh.skel = 0;
    memset(part, 0, sizeof part); part[0].nclus = part[1].nclus = 1; part[1].clus0 = 1; part[1].lod = 1;
    memset(clus, 0, sizeof clus); for (int i = 0; i < 2; i++) { clus[i].vert0 = clus[i].skin0 = (uint32_t)i * 3; clus[i].tri0 = (uint32_t)i; clus[i].nvert = 3; clus[i].ntri = 1; clus[i].up_err = PL_ERR_TOP; tris[i].v[0] = 0; tris[i].v[1] = 1; tris[i].v[2] = 2; }
    memset(skin, 0, sizeof skin); for (int i = 0; i < 6; i++) { skin[i].joint[0] = (uint16_t)(i & 1); skin[i].weight[0] = 65535; }
    memset(&mat, 0, sizeof mat); mat.tex_normal = mat.tex_orm = mat.tex_emissive = PL_NONE;
    memset(&tex, 0, sizeof tex); tex.format = PL_RGBA8; tex.w = tex.h = 4; tex.nmip = 3; tex.bytes = sizeof tdat;
    memset(&skel, 0, sizeof skel); skel.njoint = 2; memset(joint, 0, sizeof joint); joint[0].parent = PL_NONE;
    memset(&clip, 0, sizeof clip); clip.name = 5; clip.nframe = 2; clip.rate = 30;
    memset(coll, 0, sizeof coll); coll[1].inst = 1; coll[1].shape = PL_TRIMESH; coll[1].ntri = 1;
    memset(inst, 0, sizeof inst); for (uint32_t i = 0; i < 2; i++) { inst[i].coll0 = i; inst[i].ncoll = 1; } inst[1].kind = PL_ACTOR; inst[0].clip = PL_NONE;
    memset(&light, 0, sizeof light); light.inst = PL_NONE; memset(&mark, 0, sizeof mark); memset(&world, 0, sizeof world); vert[1].pos[0] = 1; vert[2].pos[1] = 1;
}
static int put(const char *path) {
    PlOut o = {0}; char e[300] = "";
#define S(a, b, c, d, p) pl_sec(&o, PL_TAG(a, b, c, d), &p, sizeof p / pl_stride(PL_TAG(a, b, c, d)));
    S('M','E','S','H', mesh) S('P','A','R','T', part) S('C','L','U','S', clus) S('V','E','R','T', vert) S('S','K','I','N', skin) S('T','R','I','S', tris) S('M','A','T','L', mat) S('T','E','X','T', tex) S('T','D','A','T', tdat)
    S('S','K','E','L', skel) S('J','O','N','T', joint) S('C','L','I','P', clip) S('C','K','E','Y', ckey) S('C','O','L','L', coll) S('C','T','R','I', ctri) S('I','N','S','T', inst) S('M','A','R','K', mark) S('L','G','H','T', light) S('W','R','L','D', world) S('R','U','L','E', rule) S('S','T','R','S', strs)
    const int ok = pl_pack_write(&o, path, e, sizeof e); if (!ok) puts(e);
    return ok;
}
static int refused(const char *path, const char *want) { char e[300] = ""; PlPack *k = pl_pack_open(path, e, sizeof e); pl_pack_close(k); if (k || !strstr(e, want)) printf("  got: %s\n", k ? "accepted" : e); return !k && strstr(e, want); }
static uint8_t *slurp(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; uint8_t *b = malloc(1 << 20); *n = fread(b, 1, 1 << 20, f); fclose(f); return b; }
static void spit(const char *p, const uint8_t *b, size_t n) { FILE *f = fopen(p, "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } }
int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: playtest <folder>\n"); return 2; }
    char a[1200], b[1200], e[300]; snprintf(a, sizeof a, "%s/a.kpak", argv[1]); snprintf(b, sizeof b, "%s/b.kpak", argv[1]);
    is("hash is the frozen one", pl_hash64("katana", 6) == 0x72a063c16a108d2full && pl_hash64("", 0) != pl_hash64("\0", 1) && pl_hash64("12345678a", 9) != pl_hash64("12345678b", 9));
    fill(); is("write", put(a) && put(b)); size_t n, m; uint8_t *x = slurp(a, &n), *y = slurp(b, &m); is("same content, same bytes", n == m && !memcmp(x, y, n));
    PlPack *k = pl_pack_open(a, e, sizeof e); if (!k) puts(e);
    is("open", k != NULL); if (!k) return 1;
    is("contents", k->n_inst == 2 && k->n_vert == 6 && !strcmp(k->strs + k->clip[0].name, "walk") && !memcmp(k->vert, vert, sizeof vert) && (uintptr_t)k->vert % PL_ALIGN == 0); is("verify", pl_pack_verify(k, e, sizeof e)); pl_pack_close(k);
    /* bytes estragados: nunca cai, e nenhum passa por abrir + conferir */
    uint64_t r = 1; int through = 0; const PlHead h = *(const PlHead *)x; const PlSec *s = (const PlSec *)(x + 32); (void)h;
    for (int i = 0; i < 4000; i++) {
        r = r * 6364136223846793005ull + 1442695040888963407ull; const uint32_t q = (uint32_t)(r >> 33) % (h.nsec + 1); size_t at = q == h.nsec ? (r >> 20) % (32 + 32 * h.nsec) : s[q].off + (r >> 20) % (s[q].count * s[q].stride);
        memcpy(y, x, n); y[at] ^= (uint8_t)(1 + (r >> 40) % 255); if (at >= 12 && at < 16) continue;      /* reserved do cabecalho: nao confere */
        spit(b, y, n); k = pl_pack_open(b, e, sizeof e); if (k && pl_pack_verify(k, e, sizeof e)) { through++; printf("byte %zu passed\n", at); } pl_pack_close(k);
    }
    is("4000 damaged packs refused", !through);
    for (size_t c = 0; c < n; c += 97) { spit(b, x, c); k = pl_pack_open(b, e, sizeof e); if (k) through++; pl_pack_close(k); }
    is("cut packs refused", !through);
    memcpy(y, x, n); y[4] = 2; spit(b, y, n); is("other format", refused(b, "build it again"));
#define BAD(what, set, want) fill(); set; put(b); is(what, refused(b, want));
    BAD("texture", mat.tex_base = 1, "MATL") BAD("mips", tex.nmip = 2, "TEXT") BAD("triangle", tris[1].v[2] = 3, "CLUS") BAD("cluster", clus[1].vert0 = 4, "CLUS") BAD("huge", clus[1].tri0 = 0xFFFFFFFFu, "CLUS")
    BAD("joint", skin[5].joint[3] = 2, "MESH") BAD("levels", mesh.nlod = 1, "MESH") BAD("parent", joint[1].parent = 1, "SKEL") BAD("keys", clip.nframe = 3, "CLIP") BAD("collider", coll[0].inst = 1, "INST: a collider") BAD("order", (coll[0].inst = 1, coll[1].inst = 0), "COLL")
    BAD("mesh", inst[1].mesh = 1, "INST") BAD("name", inst[1].name = 99, "a name outside") BAD("light", light.inst = 2, "LGHT") BAD("mark", mark.kind = 9, "MARK")
    printf("play: %d checks, %d failures\n", n_ok + n_bad, n_bad); free(x); free(y); return n_bad != 0;
}
