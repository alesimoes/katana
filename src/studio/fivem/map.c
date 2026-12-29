/* ---------- studio/fivem/map.c: os arquivos de mapa (.ytyp, .ymap, .ymf) ----------
 * .ytyp e .ymap: o recipiente RSC7 com uma lista de blocos por tipo; o proprio arquivo leva a descricao de cada estrutura (nome, posicao e tipo
 * dos campos) e os ponteiros sao (bloco, contado de 1) | posicao << 12. O .ymf que o jogo le e outro formato, solto, em big-endian (PSIN).
 * Os nomes de estruturas e campos entram pelo mesmo resumo de 32 bits, mas com maiusculas valendo; os de modelos, sem. */
static uint32_t fvm_hash(const char *s) { uint32_t h = 0; for (; *s; s++) { h += (uint8_t)*s; h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; return h + (h << 15); }
/* campos: nome posicao tipo [estrutura]; `*tipo` = o que ha na lista do campo seguinte. u i f numeros, v q vetores, h nome, e escolha, a A lista, c texto, p ponteiro, s estrutura */
typedef struct { const char *name; uint32_t key; int unk, size; const char *f; } FvmStruct;
#define FVM_ARCH "lodDist 8 f|flags 12 u|specialAttribute 16 u|bbMin 32 v|bbMax 48 v|bsCentre 64 v|bsRadius 80 f|hdTextureDist 84 f|name 88 h|textureDictionary 92 h|clipDictionary 96 h|drawableDictionary 100 h|physicsDictionary 104 h|assetType 108 e rage__fwArchetypeDef__eAssetType|assetName 112 h|*p|extensions 120 a"
#define FVM_ENT "archetypeName 8 h|flags 12 u|guid 16 u|position 32 v|rotation 48 q|scaleXY 64 f|scaleZ 68 f|parentIndex 72 i|lodDist 76 f|childLodDist 80 f|lodLevel 84 e rage__eLodType|numChildren 88 u|priorityLevel 92 e rage__ePriorityLevel|*p|extensions 96 a|ambientOcclusionMultiplier 112 i|artificialAmbientOcclusion 116 i|tintValue 120 u"
static const FvmStruct FVM_S[] = {
    {"CMapTypes", 2608875220u, 768, 80, "*p|extensions 8 a|*p|archetypes 24 a|name 40 h|*h|dependencies 48 a|*s CCompositeEntityType|compositeEntityTypes 64 a"},
    {"CBaseArchetypeDef", 2411387556u, 1024, 144, FVM_ARCH},
    {"CMloArchetypeDef", 937664754u, 1024, 240, FVM_ARCH "|mloFlags 144 u|*p|entities 152 a|*s CMloRoomDef|rooms 168 a|*s CMloPortalDef|portals 184 a|*s CMloEntitySet|entitySets 200 a|*s CMloTimeCycleModifier|timeCycleModifiers 216 a"},
    {"CMloRoomDef", 3885428245u, 1024, 112, "name 8 c|bbMin 32 v|bbMax 48 v|blend 64 f|timecycleName 68 h|secondaryTimecycleName 72 h|flags 76 u|portalCount 80 u|floorId 84 i|exteriorVisibiltyDepth 88 i|*u|attachedObjects 96 a"},
    {"CMloPortalDef", 1110221513u, 768, 64, "roomFrom 8 u|roomTo 12 u|flags 16 u|mirrorPriority 20 u|opacity 24 u|audioOcclusion 28 u|*v|corners 32 a|*u|attachedObjects 48 a"},
    {"CMloEntitySet", 4180211587u, 768, 48, "name 8 h|*u|locations 16 a|*p|entities 32 a"},
    {"CMloTimeCycleModifier", 838874674u, 1024, 48, "name 8 h|sphere 16 q|percentage 32 f|range 36 f|startHour 40 u|endHour 44 u"},
    {"CEntityDef", 1825799514u, 1024, 128, FVM_ENT},
    {"CMloInstanceDef", 2151576752u, 1024, 160, FVM_ENT "|groupId 128 u|floorId 132 u|*h|defaultEntitySets 136 a|numExitPortals 152 u|MLOInstflags 156 u"},
    {"CMapData", 3448101671u, 1024, 512, "name 8 h|parent 12 h|flags 16 u|contentFlags 20 u|streamingExtentsMin 32 v|streamingExtentsMax 48 v|entitiesExtentsMin 64 v|entitiesExtentsMax 80 v|*p|entities 96 a|*s rage__fwContainerLodDef|containerLods 112 a|*s BoxOccluder|boxOccluders 128 A|*s OccludeModel|occludeModels 144 A"
        "|*h|physicsDictionaries 160 a|instancedData 176 s rage__fwInstancedMapData|*s CTimeCycleModifier|timeCycleModifiers 224 a|*s CCarGen|carGenerators 240 a|LODLightsSOA 256 s CLODLight|DistantLODLightsSOA 392 s CDistantLODLight|block 440 s CBlockDesc"},
    {"rage__fwInstancedMapData", 1836780118u, 768, 48, "ImapLink 8 h|*s rage__fwPropInstanceListDef|PropInstanceList 16 a|*s rage__fwGrassInstanceListDef|GrassInstanceList 32 a"},
    {"CLODLight", 2325189228u, 768, 136, "*s FloatXYZ|direction 8 a|*f|falloff 24 a|*f|falloffExponent 40 a|*u|timeAndStateFlags 56 a|*u|hash 72 a|*b|coneInnerAngle 88 a|*b|coneOuterAngleOrCapExt 104 a|*b|coronaIntensity 120 a"},
    {"CDistantLODLight", 2820908419u, 768, 48, "*s FloatXYZ|position 8 a|*u|RGBI 24 a|numStreetLights 40 w|category 42 w"},
    {"CBlockDesc", 2015795449u, 768, 72, "version 0 u|flags 4 u|name 8 c|exportedBy 24 c|owner 40 c|time 56 c"},
};
static const struct { const char *name; uint32_t key; const char *v; } FVM_E[] = {      /* os valores vao de 0 em diante */
    {"rage__fwArchetypeDef__eAssetType", 1866031916u, "ASSET_TYPE_UNINITIALIZED|ASSET_TYPE_FRAGMENT|ASSET_TYPE_DRAWABLE|ASSET_TYPE_DRAWABLEDICTIONARY|ASSET_TYPE_ASSETLESS"},
    {"rage__eLodType", 1856311430u, "LODTYPES_DEPTH_HD|LODTYPES_DEPTH_LOD|LODTYPES_DEPTH_SLOD1|LODTYPES_DEPTH_SLOD2|LODTYPES_DEPTH_SLOD3|LODTYPES_DEPTH_ORPHANHD|LODTYPES_DEPTH_SLOD4"},
    {"rage__ePriorityLevel", 2200357711u, "PRI_REQUIRED|PRI_OPTIONAL_HIGH|PRI_OPTIONAL_MEDIUM|PRI_OPTIONAL_LOW"},
};
static const FvmStruct *fvm_struct(const char *n) { for (size_t i = 0; i < sizeof FVM_S / sizeof *FVM_S; i++) if (!strcmp(FVM_S[i].name, n)) return &FVM_S[i]; return NULL; }
static int fvm_type(char c) { switch (c) { case 'u': return 0x15; case 'i': return 0x14; case 'f': return 0x21; case 'v': return 0x33; case 'q': return 0x34; case 'e': return 0x62; case 'h': return 0x4A; case 'a': case 'A': return 0x52; case 'c': return 0x44; case 'p': return 7; case 's': return 5; case 'w': return 0x13; default: return 0x11; } }
static const char *fvm_word(const char *c, char *o, size_t cap) { size_t n = 0; while (*c == ' ') c++; while (*c && *c != ' ' && *c != '|') { if (n + 1 < cap) o[n++] = *c; c++; } o[n] = 0; return c; }
/* onde fica um campo; o nome tem de existir na tabela */
static size_t fvm_off(const FvmStruct *s, const char *field) {
    char w[64], at[16]; for (const char *c = s->f; *c;) { c = fvm_word(c, w, sizeof w); c = fvm_word(c, at, sizeof at); if (w[0] != '*' && !strcmp(w, field)) return (size_t)atoi(at); while (*c && *c != '|') c++; if (*c) c++; } abort();
}
/* ---- gravacao: blocos por tipo ---- */
enum { FVM_PTR = 7, FVM_CHARS = 0x10, FVM_UINT = 0x15, FVM_VEC = 0x33 };
typedef struct { uint32_t name; StB d; } FvmBlk;
typedef struct { FvmBlk b[256]; int n; } FvmOut;
typedef struct { const FvmStruct *s; uint8_t b[512]; } FvmRec;
static void fvm_le(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i); }
static FvmRec fvm_rec(const char *name) { FvmRec r; memset(&r, 0, sizeof r); r.s = fvm_struct(name); if (!r.s) abort(); return r; }
static void fvm_u(FvmRec *r, const char *f, uint32_t v) { fvm_le(r->b + fvm_off(r->s, f), v); }
static void fvm_f(FvmRec *r, const char *f, double v) { const float x = (float)v; uint32_t u; memcpy(&u, &x, 4); fvm_u(r, f, u); }
static void fvm_v(FvmRec *r, const char *f, const float *v, int n) { const size_t o = fvm_off(r->s, f); for (int i = 0; i < n; i++) { uint32_t u; memcpy(&u, v + i, 4); fvm_le(r->b + o + 4 * (size_t)i, u); } }
static uint32_t fvm_add(FvmOut *o, uint32_t name, const void *p, size_t n, int pad) {      /* devolve o ponteiro; passou de 16 KB, comeca outro bloco do mesmo tipo */
    int i = 0; while (i < o->n && (o->b[i].name != name || o->b[i].d.n >= 0x4000)) i++; if (i == o->n) { if (o->n == 256) abort(); memset(&o->b[o->n], 0, sizeof *o->b); o->b[o->n++].name = name; }
    const size_t at = o->b[i].d.n; sb_add(&o->b[i].d, p, n); while (pad && o->b[i].d.n & 15) sb_add(&o->b[i].d, "", 1); return (uint32_t)(i + 1) | (uint32_t)at << 12;
}
static void fvm_list(FvmRec *r, const char *f, uint32_t ptr, int n) { if (!n) return; uint8_t *p = r->b + fvm_off(r->s, f); fvm_le(p, ptr); fvm_le(p + 8, (uint32_t)n | (uint32_t)n << 16); }
static uint32_t fvm_put(FvmOut *o, const FvmRec *r) { return fvm_add(o, fvm_hash(r->s->name), r->b, (size_t)r->s->size, 1); }
static void fvm_ptrs(FvmOut *o, FvmRec *r, const char *f, const uint32_t *p, int n) { uint8_t *b = calloc((size_t)n + 1, 8); if (!b) abort(); for (int i = 0; i < n; i++) fvm_le(b + 8 * i, p[i]); if (n) fvm_list(r, f, fvm_add(o, FVM_PTR, b, 8 * (size_t)n, 1), n); free(b); }
static void fvm_uints(FvmOut *o, FvmRec *r, const char *f, const uint32_t *p, int n) { uint8_t *b = calloc((size_t)n + 1, 4); if (!b) abort(); for (int i = 0; i < n; i++) fvm_le(b + 4 * i, p[i]); if (n) fvm_list(r, f, fvm_add(o, FVM_UINT, b, 4 * (size_t)n, 1), n); free(b); }
/* o arquivo: cabecalho, descricoes das estruturas em `structs` (nomes separados por espaco), todas as escolhas, blocos. O primeiro bloco e a raiz */
static size_t fvm_save(FvmOut *o, const char *structs, const char *path, char *err, size_t cap) {
    FrOut r = {0}; const int h = fr_new(&r, 0x70, 0), db = fr_new(&r, 16 * (size_t)o->n, 0), ne = (int)(sizeof FVM_E / sizeof *FVM_E), eb = fr_new(&r, 0x18 * (size_t)ne, 0), sb = fr_new(&r, 0x20 * 16, 0); int ns = 0; char w[64];
    fr_head(&r, h, 0x405bc808); fr_u32(&r, h, 0x10, 0x50524430); fr_u16(&r, h, 0x14, 0x79); fr_u32(&r, h, 0x1C, 1);
    for (const char *c = structs; *(c = fvm_word(c, w, sizeof w)) || w[0]; ns++) {
        const FvmStruct *s = fvm_struct(w); if (!s) abort(); const int f = fr_new(&r, 16, 0); int n = 0; char q[64], at[16], ty[8], ref[64];
        for (const char *p = s->f; *p; n++) { p = fvm_word(p, q, sizeof q); const int item = q[0] == '*'; if (item) { ty[0] = q[1]; strcpy(at, "0"); } else { p = fvm_word(p, at, sizeof at); p = fvm_word(p, ty, sizeof ty); } p = fvm_word(p, ref, sizeof ref); if (*p) p++;
            const size_t e = 16 * (size_t)n; const int list = fvm_type(ty[0]) == 0x52; fr_u32(&r, f, e, item ? 0x100 : fvm_hash(q)); fr_u32(&r, f, e + 4, (uint32_t)atoi(at)); fr_u8(&r, f, e + 8, (unsigned)fvm_type(ty[0])); fr_u8(&r, f, e + 9, ty[0] == 'A' ? 4 : 0); fr_u16(&r, f, e + 10, list ? (unsigned)n - 1 : 0); fr_u32(&r, f, e + 12, ref[0] ? fvm_hash(ref) : 0); }
        const size_t e = 0x20 * (size_t)ns; fr_u32(&r, sb, e, fvm_hash(s->name)); fr_u32(&r, sb, e + 4, s->key); fr_u32(&r, sb, e + 8, (uint32_t)s->unk); fr_ptr(&r, sb, e + 0x10, f, 0); fr_u32(&r, sb, e + 0x18, (uint32_t)s->size); fr_u16(&r, sb, e + 0x1E, (unsigned)n);
    }
    for (int i = 0; i < ne; i++) { const int f = fr_new(&r, 8, 0); int n = 0; for (const char *p = FVM_E[i].v; *p; n++) { p = fvm_word(p, w, sizeof w); if (*p) p++; fr_u32(&r, f, 8 * (size_t)n, fvm_hash(w)); fr_u32(&r, f, 8 * (size_t)n + 4, (uint32_t)n); } const size_t e = 0x18 * (size_t)i; fr_u32(&r, eb, e, fvm_hash(FVM_E[i].name)); fr_u32(&r, eb, e + 4, FVM_E[i].key); fr_ptr(&r, eb, e + 8, f, 0); fr_u32(&r, eb, e + 0x10, (uint32_t)n); }
    for (int i = 0; i < o->n; i++) { const int b = fr_new(&r, o->b[i].d.n, 0); fr_put(&r, b, 0, o->b[i].d.p, o->b[i].d.n); fr_u32(&r, db, 16 * (size_t)i, o->b[i].name); fr_u32(&r, db, 16 * (size_t)i + 4, (uint32_t)o->b[i].d.n); fr_ptr(&r, db, 16 * (size_t)i + 8, b, 0); free(o->b[i].d.p); }
    fr_ptr(&r, h, 0x20, sb, 0); fr_ptr(&r, h, 0x28, eb, 0); fr_ptr(&r, h, 0x30, db, 0); fr_u16(&r, h, 0x48, (unsigned)ns); fr_u16(&r, h, 0x4A, (unsigned)ne); fr_u16(&r, h, 0x4C, (unsigned)o->n); memset(o, 0, sizeof *o);
    const size_t n = fr_save(&r, 2, path, err, cap); fr_free(&r); return n;
}

/* ---- o interior como as duas pontas o conhecem: quem grava preenche, quem le devolve ---- */
#define FVM_ROOMS 32      /* o material da colisao guarda a sala em 5 bits; a 0 e o mundo la fora */
typedef struct { char name[32]; float lo[3], hi[3]; uint32_t flags; int floor, portals; uint32_t *at; int nat; } FvmRoom;
typedef struct { int from, to; uint32_t flags; float c[4][3]; uint32_t at[8]; int nat; } FvmPortal;
typedef struct { uint32_t arch, flags, guid; float pos[3], rot[4], scale[2], lod; int parent; } FvmEnt;      /* rot: como esta no arquivo */
typedef struct { uint32_t name, flags, special, txd, phys, asset; int type; float lo[3], hi[3], c[3], rad, lod; } FvmArch;
typedef struct { FvmArch *a; int na; FvmArch mlo; int has; FvmEnt *e; int ne; FvmRoom r[FVM_ROOMS]; int nr; FvmPortal *p; int np; uint32_t name; } FvmTypes;
typedef struct { uint32_t name, flags, content; float slo[3], shi[3], lo[3], hi[3]; FvmEnt e[8]; int mlo[8], ne; uint32_t exits; } FvmMap;
static void fvm_drop(FvmTypes *t) { for (int i = 0; i < t->nr; i++) free(t->r[i].at); free(t->a); free(t->e); free(t->p); memset(t, 0, sizeof *t); }
static void fvm_arch(FvmRec *r, const FvmArch *a) {
    fvm_f(r, "lodDist", a->lod); fvm_u(r, "flags", a->flags); fvm_u(r, "specialAttribute", a->special); fvm_v(r, "bbMin", a->lo, 3); fvm_v(r, "bbMax", a->hi, 3); fvm_v(r, "bsCentre", a->c, 3); fvm_f(r, "bsRadius", a->rad); fvm_f(r, "hdTextureDist", a->type == 4 ? 0 : fmin(a->lod, 60)); fvm_u(r, "name", a->name); fvm_u(r, "textureDictionary", a->txd); fvm_u(r, "physicsDictionary", a->phys); fvm_u(r, "assetType", (uint32_t)a->type); fvm_u(r, "assetName", a->asset);
}
static void fvm_ent(FvmRec *r, const FvmEnt *e) {      /* 5: sem versao para longe; 255: sem escurecer */
    fvm_u(r, "archetypeName", e->arch); fvm_u(r, "flags", e->flags); fvm_u(r, "guid", e->guid); fvm_v(r, "position", e->pos, 3); fvm_v(r, "rotation", e->rot, 4); fvm_f(r, "scaleXY", 1); fvm_f(r, "scaleZ", 1); fvm_u(r, "parentIndex", 0xFFFFFFFFu); fvm_f(r, "lodDist", e->lod); fvm_u(r, "lodLevel", 5); fvm_u(r, "ambientOcclusionMultiplier", 255); fvm_u(r, "artificialAmbientOcclusion", 255);
}
static size_t fvm_ytyp(const FvmTypes *t, const char *path, char *err, size_t cap) {
    FvmOut *o = calloc(1, sizeof *o); FvmRec root = fvm_rec("CMapTypes"); uint32_t *p = calloc((size_t)(t->na + t->ne) + 2, 4); uint8_t *rm = calloc((size_t)t->nr + 1, 112), *pm = calloc((size_t)t->np + 1, 64); if (!o || !p || !rm || !pm) abort(); fvm_put(o, &root);      /* a raiz tem de ser o primeiro bloco */
    for (int i = 0; i < t->na; i++) { FvmRec a = fvm_rec("CBaseArchetypeDef"); fvm_arch(&a, &t->a[i]); p[i] = fvm_put(o, &a); }
    FvmRec m = fvm_rec("CMloArchetypeDef"); fvm_arch(&m, &t->mlo);      /* sem interior (has = 0) so as descricoes */
    uint32_t *ep = p + t->na + 1; for (int i = 0; i < t->ne; i++) { FvmRec e = fvm_rec("CEntityDef"); fvm_ent(&e, &t->e[i]); ep[i] = fvm_put(o, &e); } fvm_ptrs(o, &m, "entities", ep, t->ne);
    for (int i = 0; i < t->nr; i++) {
        const FvmRoom *q = &t->r[i]; FvmRec r = fvm_rec("CMloRoomDef"); fvm_list(&r, "name", fvm_add(o, FVM_CHARS, q->name, strlen(q->name) + 1, 0), (int)strlen(q->name)); fvm_v(&r, "bbMin", q->lo, 3); fvm_v(&r, "bbMax", q->hi, 3); fvm_f(&r, "blend", 1); fvm_u(&r, "flags", q->flags); fvm_u(&r, "portalCount", (uint32_t)q->portals); fvm_u(&r, "floorId", (uint32_t)q->floor); fvm_u(&r, "exteriorVisibiltyDepth", 0xFFFFFFFFu); fvm_uints(o, &r, "attachedObjects", q->at, q->nat); memcpy(rm + 112 * i, r.b, 112);
    }
    if (t->nr) fvm_list(&m, "rooms", fvm_add(o, fvm_hash("CMloRoomDef"), rm, 112 * (size_t)t->nr, 1), t->nr);
    for (int i = 0; i < t->np; i++) {
        const FvmPortal *q = &t->p[i]; FvmRec r = fvm_rec("CMloPortalDef"); uint8_t c[64] = {0}; for (int k = 0; k < 12; k++) { uint32_t u; memcpy(&u, &q->c[k / 3][k % 3], 4); fvm_le(c + 16 * (k / 3) + 4 * (k % 3), u); }
        fvm_u(&r, "roomFrom", (uint32_t)q->from); fvm_u(&r, "roomTo", (uint32_t)q->to); fvm_u(&r, "flags", q->flags); fvm_list(&r, "corners", fvm_add(o, FVM_VEC, c, 64, 1), 4); fvm_uints(o, &r, "attachedObjects", q->at, q->nat); memcpy(pm + 64 * i, r.b, 64);
    }
    if (t->np) fvm_list(&m, "portals", fvm_add(o, fvm_hash("CMloPortalDef"), pm, 64 * (size_t)t->np, 1), t->np);
    if (t->has) p[t->na] = fvm_put(o, &m); fvm_ptrs(o, &root, "archetypes", p, t->na + (t->has != 0)); fvm_u(&root, "name", t->name); memcpy(o->b[0].d.p, root.b, (size_t)root.s->size);
    const size_t n = fvm_save(o, "CMapTypes CBaseArchetypeDef CMloArchetypeDef CMloRoomDef CMloPortalDef CMloEntitySet CMloTimeCycleModifier CEntityDef", path, err, cap); free(o); free(p); free(rm); free(pm); return n;
}
static size_t fvm_ymap(const FvmMap *m, const char *path, char *err, size_t cap) {
    FvmOut *o = calloc(1, sizeof *o); if (!o) abort(); FvmRec root = fvm_rec("CMapData"); fvm_put(o, &root); uint32_t p[8];
    for (int i = 0; i < m->ne; i++) { FvmRec e = fvm_rec(m->mlo[i] ? "CMloInstanceDef" : "CEntityDef"); fvm_ent(&e, &m->e[i]); if (m->mlo[i]) fvm_u(&e, "numExitPortals", m->exits); p[i] = fvm_put(o, &e); } fvm_ptrs(o, &root, "entities", p, m->ne);
    fvm_u(&root, "name", m->name); fvm_u(&root, "flags", m->flags); fvm_u(&root, "contentFlags", m->content); fvm_v(&root, "streamingExtentsMin", m->slo, 3); fvm_v(&root, "streamingExtentsMax", m->shi, 3); fvm_v(&root, "entitiesExtentsMin", m->lo, 3); fvm_v(&root, "entitiesExtentsMax", m->hi, 3); memcpy(o->b[0].d.p, root.b, (size_t)root.s->size);
    const size_t n = fvm_save(o, "rage__fwInstancedMapData CLODLight CDistantLODLight CBlockDesc CMapData CEntityDef CMloInstanceDef", path, err, cap); free(o); return n;
}
/* ---- .ymf: diz ao jogo de que .ytyp cada .ymap precisa e qual .ybn e a colisao do interior ---- */
static void fvm_pu16(StB *b, unsigned v) { const uint8_t c[2] = {(uint8_t)(v >> 8), (uint8_t)v}; sb_add(b, c, 2); }
static void fvm_pu32(StB *b, uint32_t v) { fvm_pu16(b, v >> 16); fvm_pu16(b, v & 0xFFFF); }
static void fvm_plist(StB *b, uint32_t ptr, int n) { fvm_pu32(b, n ? ptr : 0); fvm_pu32(b, 0); fvm_pu16(b, (unsigned)n); fvm_pu16(b, (unsigned)n); fvm_pu32(b, 0); }
static void fvm_pfield(StB *b, uint32_t name, int type, int sub, int off, uint32_t ref) { const uint8_t t[2] = {(uint8_t)type, (uint8_t)sub}; fvm_pu32(b, name); sb_add(b, t, 2); fvm_pu16(b, (unsigned)off); fvm_pu32(b, ref); }
static int fvm_ymf(const char *const *map, const int *inside, int nm, const char *const *types, int nt, const char *mlo, const char *path) {      /* types: nt por mapa; mlo NULL: nenhum interior */
    enum { STR = 11, STRUCT = 12, LIST = 13, ENUM = 14, FLAGS = 15 }; const uint32_t AI = 0x100; StB hs = {0}, dep = {0}, in = {0}, root = {0}; const uint32_t hb = mlo ? 4 : 3;
    for (int i = 0; i < nm; i++) { fvm_pu32(&dep, fr_hash(map[i])); fvm_pu32(&dep, inside[i] ? 1 : 0); fvm_plist(&dep, hb | (uint32_t)hs.n << 12, nt); for (int k = 0; k < nt; k++) fvm_pu32(&hs, fr_hash(types[i * nt + k])); }
    if (mlo) { fvm_pu32(&in, fr_hash(mlo)); fvm_pu32(&in, 0); fvm_plist(&in, hb | (uint32_t)hs.n << 12, 1); fvm_pu32(&hs, fr_hash(mlo)); }
    for (int i = 0; i < 3; i++) fvm_plist(&root, 0, 0); fvm_plist(&root, 2, nm); fvm_plist(&root, 0, 0); fvm_plist(&root, mlo ? 3 : 0, mlo ? 1 : 0);
    StB o = {0}; const int nb = mlo ? 4 : 3; const StB *B[4] = {&root, &dep, mlo ? &in : &hs, &hs}; const uint32_t N[4] = {fvm_hash("CPackFileMetaData"), fvm_hash("CImapDependencies"), fvm_hash("CInteriorBoundsFiles"), 6}, BN[4] = {N[0], N[1], mlo ? N[2] : N[3], N[3]}; uint32_t at = 16; size_t tot = 16; for (int i = 0; i < nb; i++) tot += B[i]->n;
    sb_s(&o, "PSIN"); fvm_pu32(&o, (uint32_t)tot); fvm_pu32(&o, 0); fvm_pu32(&o, 0); for (int i = 0; i < nb; i++) sb_add(&o, B[i]->p, B[i]->n);
    sb_s(&o, "PMAP"); fvm_pu32(&o, 16 + 16 * (uint32_t)nb); fvm_pu32(&o, 1); fvm_pu16(&o, (unsigned)nb); fvm_pu16(&o, 0x7070); for (int i = 0; i < nb; i++) { fvm_pu32(&o, BN[i]); fvm_pu32(&o, at); fvm_pu32(&o, 0); fvm_pu32(&o, (uint32_t)B[i]->n); at += (uint32_t)B[i]->n; }
    StB s[4] = {{0}}; const uint32_t SN[4] = {N[0], N[1], N[2], fvm_hash("manifestFlags")};
    static const struct { const char *item, *list; } R[6] = {{"CMapDataGroup", "MapDataGroups"}, {"CHDTxdAssetBinding", "HDTxdBindingArray"}, {"CImapDependency", "imapDependencies"}, {"CImapDependencies", "imapDependencies_2"}, {"CItypDependencies", "itypDependencies_2"}, {"CInteriorBoundsFiles", "Interiors"}};
    fvm_pu32(&s[0], 12); fvm_pu32(&s[0], 96); fvm_pu32(&s[0], 0); for (int i = 0; i < 6; i++) { fvm_pfield(&s[0], AI, STRUCT, 0, 0, fvm_hash(R[i].item)); fvm_pfield(&s[0], fvm_hash(R[i].list), LIST, 0, 16 * i, 2 * (uint32_t)i); }
    fvm_pu32(&s[1], 5); fvm_pu32(&s[1], 24); fvm_pu32(&s[1], 0); fvm_pfield(&s[1], fvm_hash("imapName"), STR, 7, 0, 0); fvm_pfield(&s[1], AI, ENUM, 0, 0, fvm_hash("manifestFlags")); fvm_pfield(&s[1], fvm_hash("manifestFlags"), FLAGS, 0, 4, 0x200001); fvm_pfield(&s[1], AI, STR, 7, 0, 0); fvm_pfield(&s[1], fvm_hash("itypDepArray"), LIST, 0, 8, 3);
    fvm_pu32(&s[2], 3); fvm_pu32(&s[2], 24); fvm_pu32(&s[2], 0); fvm_pfield(&s[2], fvm_hash("Name"), STR, 7, 0, 0); fvm_pfield(&s[2], AI, STR, 7, 0, 0); fvm_pfield(&s[2], fvm_hash("Bounds"), LIST, 0, 8, 1); fvm_pu32(&s[3], 1u << 24 | 1); fvm_pu32(&s[3], fvm_hash("INTERIOR_DATA")); fvm_pu32(&s[3], 0);
    tot = 12 + 8 * 4; sb_s(&o, "PSCH"); size_t all = tot; for (int i = 0; i < 4; i++) all += s[i].n; fvm_pu32(&o, (uint32_t)all); fvm_pu32(&o, 4); for (int i = 0; i < 4; i++) { fvm_pu32(&o, SN[i]); fvm_pu32(&o, (uint32_t)tot); tot += s[i].n; } for (int i = 0; i < 4; i++) { sb_add(&o, s[i].p, s[i].n); free(s[i].p); }
    const int ok = stu_save(path, o.p, o.n); free(o.p); free(root.p); free(dep.p); free(in.p); free(hs.p); return ok;
}

/* ---- leitura: so do que esta no arquivo; as posicoes dos campos saem da descricao que ele mesmo traz ---- */
typedef struct { FrIn r; const uint8_t *st, *bl; int ns, nb, bad; } FvmIn;
static const uint8_t *fvm_at(FvmIn *m, uint32_t ptr, size_t n) {
    const int b = (int)(ptr & 0xFFF) - 1; const size_t o = ptr >> 12; if (b < 0 || b >= m->nb) { m->bad++; return NULL; } const uint8_t *e = m->bl + 16 * b; if (o > sg_u32(e + 4) || n > sg_u32(e + 4) - o) { m->bad++; return NULL; } const uint8_t *d = fi_at(&m->r, fi_u64(e + 8), sg_u32(e + 4)); return d ? d + o : NULL;
}
static uint32_t fvm_what(const FvmIn *m, uint32_t ptr) { const int b = (int)(ptr & 0xFFF) - 1; return b < 0 || b >= m->nb ? 0 : sg_u32(m->bl + 16 * b); }
static int fvm_field(FvmIn *m, const char *st, const char *f, int size) {      /* -1: o arquivo nao tem esse campo, ou ele nao cabe */
    for (int i = 0; i < m->ns; i++) { const uint8_t *s = m->st + 0x20 * i; if (sg_u32(s) != fvm_hash(st)) continue; const int n = (int)fi_u16(s + 0x1E); const uint8_t *e = fi_at(&m->r, fi_u64(s + 0x10), 16 * (size_t)n); for (int k = 0; e && k < n; k++) if (sg_u32(e + 16 * k) == fvm_hash(f)) { const uint32_t o = sg_u32(e + 16 * k + 4); if (o + (uint32_t)size <= sg_u32(s + 0x18)) return (int)o; } }
    m->bad++; return -1;
}
static uint32_t fvm_gu(FvmIn *m, const uint8_t *p, const char *st, const char *f) { const int o = fvm_field(m, st, f, 4); return o < 0 ? 0 : sg_u32(p + o); }
static void fvm_gv(FvmIn *m, const uint8_t *p, const char *st, const char *f, float *v, int n) { const int o = fvm_field(m, st, f, 4 * n); for (int i = 0; i < n; i++) v[i] = o < 0 ? 0 : fi_f(p + o + 4 * i); }
static const uint8_t *fvm_gl(FvmIn *m, const uint8_t *p, const char *st, const char *f, size_t each, int *n) { const int o = fvm_field(m, st, f, 16); *n = o < 0 ? 0 : (int)fi_u16(p + o + 8); if (!*n) return NULL; const uint8_t *q = fvm_at(m, sg_u32(p + o), each * (size_t)*n); if (!q) *n = 0; return q; }
static int fvm_open(const char *path, const char *what, const char *root, FvmIn *m, const uint8_t **top, FvSay *s) {
    char er[200]; memset(m, 0, sizeof *m); if (!fv_binary(path, what, s)) return 0; if (!fi_open(path, &m->r, er, sizeof er)) { fv_say(s, 2, "%s %s", what, er); return 0; }
    const uint8_t *h = fi_at(&m->r, FR_SYS, 0x70); if (h) { m->ns = (int)fi_u16(h + 0x48); m->nb = (int)fi_u16(h + 0x4C); m->st = fi_at(&m->r, fi_u64(h + 0x20), 0x20 * (size_t)m->ns); m->bl = fi_at(&m->r, fi_u64(h + 0x30), 16 * (size_t)m->nb); }
    if (!h || !m->st || !m->bl || !m->nb) { fv_say(s, 2, "%s: the header is damaged", what); fi_free(&m->r); return 0; }
    for (int i = 0; i < m->ns; i++) for (size_t k = 0; k < sizeof FVM_S / sizeof *FVM_S; k++) if (sg_u32(m->st + 0x20 * i) == fvm_hash(FVM_S[k].name) && (sg_u32(m->st + 0x20 * i + 4) != FVM_S[k].key || sg_u32(m->st + 0x20 * i + 0x18) != (uint32_t)FVM_S[k].size)) fv_say(s, 2, "%s: the structure %s is from another edition of the game", what, FVM_S[k].name);
    const uint32_t rp = sg_u32(h + 0x1C); *top = fvm_what(m, rp) == fvm_hash(root) ? fvm_at(m, rp, (size_t)fvm_struct(root)->size) : NULL; if (!*top) { fv_say(s, 2, "%s does not start with %s", what, root); fi_free(&m->r); return 0; } return 1;
}
static void fvm_close(FvmIn *m, const char *what, FvSay *s) { if (m->bad || m->r.bad || m->r.cross) fv_say(s, 2, "%s: %d fields or pointers lead nowhere, %d blocks split between pages", what, m->bad + m->r.bad, m->r.cross); fi_free(&m->r); }
static void fvm_garch(FvmIn *m, const uint8_t *p, const char *st, FvmArch *a) {
    fvm_gv(m, p, st, "lodDist", &a->lod, 1); a->flags = fvm_gu(m, p, st, "flags"); a->special = fvm_gu(m, p, st, "specialAttribute"); fvm_gv(m, p, st, "bbMin", a->lo, 3); fvm_gv(m, p, st, "bbMax", a->hi, 3); fvm_gv(m, p, st, "bsCentre", a->c, 3); fvm_gv(m, p, st, "bsRadius", &a->rad, 1); a->name = fvm_gu(m, p, st, "name"); a->txd = fvm_gu(m, p, st, "textureDictionary"); a->phys = fvm_gu(m, p, st, "physicsDictionary"); a->asset = fvm_gu(m, p, st, "assetName"); a->type = (int)fvm_gu(m, p, st, "assetType");
}
static void fvm_gent(FvmIn *m, const uint8_t *p, const char *st, FvmEnt *e) { e->arch = fvm_gu(m, p, st, "archetypeName"); e->flags = fvm_gu(m, p, st, "flags"); e->guid = fvm_gu(m, p, st, "guid"); fvm_gv(m, p, st, "position", e->pos, 3); fvm_gv(m, p, st, "rotation", e->rot, 4); fvm_gv(m, p, st, "scaleXY", e->scale, 1); fvm_gv(m, p, st, "scaleZ", e->scale + 1, 1); fvm_gv(m, p, st, "lodDist", &e->lod, 1); e->parent = (int)fvm_gu(m, p, st, "parentIndex"); }
static int fvm_rtyp(const char *path, const char *what, FvmTypes *t, FvSay *s) {
    FvmIn m; const uint8_t *top, *l; int n; memset(t, 0, sizeof *t); if (!fvm_open(path, what, "CMapTypes", &m, &top, s)) return 0; t->name = fvm_gu(&m, top, "CMapTypes", "name"); l = fvm_gl(&m, top, "CMapTypes", "archetypes", 8, &n); t->a = calloc((size_t)n + 1, sizeof *t->a); if (!t->a) abort();
    for (int i = 0; i < n; i++) {
        const uint32_t ptr = sg_u32(l + 8 * i); const int mlo = fvm_what(&m, ptr) == fvm_hash("CMloArchetypeDef"); const char *st = mlo ? "CMloArchetypeDef" : "CBaseArchetypeDef"; const uint8_t *p = fvm_at(&m, ptr, (size_t)fvm_struct(st)->size); if (!p) continue; if (!mlo) { fvm_garch(&m, p, st, &t->a[t->na++]); continue; }
        if (t->has++) { fv_say(s, 1, "%s holds more than one interior: only the first is checked", what); continue; } fvm_garch(&m, p, st, &t->mlo); int k; const uint8_t *q = fvm_gl(&m, p, st, "entities", 8, &k); t->e = calloc((size_t)k + 1, sizeof *t->e); if (!t->e) abort();
        for (int j = 0; j < k; j++) { const uint8_t *e = fvm_what(&m, sg_u32(q + 8 * j)) == fvm_hash("CEntityDef") ? fvm_at(&m, sg_u32(q + 8 * j), 128) : NULL; if (e) fvm_gent(&m, e, "CEntityDef", &t->e[j]); else m.bad++; } t->ne = k;
        q = fvm_gl(&m, p, st, "rooms", 112, &k); if (k > FVM_ROOMS) { fv_say(s, 2, "%s: %d rooms, more than the %d that a floor can name", what, k, FVM_ROOMS); k = FVM_ROOMS; }
        for (int j = 0; j < k; j++, q += 112) { FvmRoom *r = &t->r[t->nr++]; int c; const uint8_t *x = fvm_gl(&m, q, "CMloRoomDef", "name", 1, &c); snprintf(r->name, sizeof r->name, "%.*s", c, x ? (const char *)x : ""); fvm_gv(&m, q, "CMloRoomDef", "bbMin", r->lo, 3); fvm_gv(&m, q, "CMloRoomDef", "bbMax", r->hi, 3); r->flags = fvm_gu(&m, q, "CMloRoomDef", "flags"); r->portals = (int)fvm_gu(&m, q, "CMloRoomDef", "portalCount"); r->floor = (int)fvm_gu(&m, q, "CMloRoomDef", "floorId"); x = fvm_gl(&m, q, "CMloRoomDef", "attachedObjects", 4, &r->nat); r->at = calloc((size_t)r->nat + 1, 4); if (!r->at) abort(); for (int c2 = 0; c2 < r->nat; c2++) r->at[c2] = sg_u32(x + 4 * c2); }
        q = fvm_gl(&m, p, st, "portals", 64, &k); t->p = calloc((size_t)k + 1, sizeof *t->p); if (!t->p) abort();
        for (int j = 0; j < k; j++, q += 64) { FvmPortal *r = &t->p[t->np++]; int c; r->from = (int)fvm_gu(&m, q, "CMloPortalDef", "roomFrom"); r->to = (int)fvm_gu(&m, q, "CMloPortalDef", "roomTo"); r->flags = fvm_gu(&m, q, "CMloPortalDef", "flags"); const uint8_t *x = fvm_gl(&m, q, "CMloPortalDef", "corners", 16, &c); if (c != 4) fv_say(s, 2, "%s: the portal %d has %d corners, not 4", what, j, c); for (int g = 0; g < c && g < 4; g++) for (int a = 0; a < 3; a++) r->c[g][a] = fi_f(x + 16 * g + 4 * a); x = fvm_gl(&m, q, "CMloPortalDef", "attachedObjects", 4, &c); for (int g = 0; g < c && g < 8; g++) r->at[r->nat++] = sg_u32(x + 4 * g); }
    }
    fvm_close(&m, what, s); fv_say(s, 0, "%s read back: %d models, %d objects inside, %d rooms, %d portals", what, t->na, t->ne, t->nr, t->np); return 1;
}
static int fvm_rmap(const char *path, const char *what, FvmMap *t, FvSay *s) {
    FvmIn m; const uint8_t *top, *l; int n; memset(t, 0, sizeof *t); if (!fvm_open(path, what, "CMapData", &m, &top, s)) return 0; const char *D = "CMapData"; t->name = fvm_gu(&m, top, D, "name"); t->flags = fvm_gu(&m, top, D, "flags"); t->content = fvm_gu(&m, top, D, "contentFlags"); fvm_gv(&m, top, D, "streamingExtentsMin", t->slo, 3); fvm_gv(&m, top, D, "streamingExtentsMax", t->shi, 3); fvm_gv(&m, top, D, "entitiesExtentsMin", t->lo, 3); fvm_gv(&m, top, D, "entitiesExtentsMax", t->hi, 3); l = fvm_gl(&m, top, D, "entities", 8, &n);
    if (n > 8) fv_say(s, 1, "%s holds %d objects: only the first 8 are checked", what, n); for (int i = 0; i < n && i < 8; i++) { const uint32_t ptr = sg_u32(l + 8 * i); const int mlo = fvm_what(&m, ptr) == fvm_hash("CMloInstanceDef"); const char *st = mlo ? "CMloInstanceDef" : "CEntityDef"; const uint8_t *p = fvm_at(&m, ptr, (size_t)fvm_struct(st)->size); if (!p) continue; t->mlo[t->ne] = mlo; fvm_gent(&m, p, st, &t->e[t->ne++]); if (mlo) t->exits = fvm_gu(&m, p, st, "numExitPortals"); }
    fvm_close(&m, what, s); fv_say(s, 0, "%s read back: %d objects placed", what, t->ne); return 1;
}
/* do .ymf: os pares (mapa, tipos) e (interior, colisao). Segue os blocos pelo nome, como o jogo */
#define FVM_MAPS 1024
typedef struct { uint32_t map[FVM_MAPS], types[FVM_MAPS][4], in[8], ybn[8]; int flags[FVM_MAPS], nt[FVM_MAPS], nm, ni; } FvmManifest;
static uint32_t fvm_pg(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int fvm_rmf(const char *path, const char *what, FvmManifest *o, FvSay *s) {
    size_t n; memset(o, 0, sizeof *o); uint8_t *f = (uint8_t *)stu_slurp(path, &n); if (!f) return 0; size_t at = 0, map = 0, ml = 0; int bad = n < 32 || memcmp(f, "PSIN", 4); while (!bad && at + 8 <= n) { const size_t l = fvm_pg(f + at + 4); if (l < 8 || l > n - at) { bad = 1; break; } if (!memcmp(f + at, "PMAP", 4)) { map = at; ml = l; } at += l; }
    const int nb = !bad && map && ml >= 16 ? f[map + 12] << 8 | f[map + 13] : 0; bad |= !nb || 16 + 16 * (size_t)nb > ml;
#define FP_LIST(P_, EACH_, N_, Q_) do { const uint32_t v_ = fvm_pg(P_); (N_) = (P_)[8] << 8 | (P_)[9]; (Q_) = NULL; if (N_) { const int b_ = (int)(v_ & 0xFFF) - 1; const uint8_t *e_ = b_ >= 0 && b_ < nb ? f + map + 16 + 16 * b_ : NULL; const size_t o_ = v_ >> 12; if (e_ && (size_t)fvm_pg(e_ + 4) + fvm_pg(e_ + 12) <= n && o_ + (size_t)(EACH_) * (size_t)(N_) <= fvm_pg(e_ + 12)) (Q_) = f + fvm_pg(e_ + 4) + o_; else { bad = 1; (N_) = 0; } } } while (0)
    if (!bad) { const int rb = (int)fvm_pg(f + map + 8) - 1; const uint8_t *e = rb >= 0 && rb < nb ? f + map + 16 + 16 * rb : NULL, *r = e && fvm_pg(e) == fvm_hash("CPackFileMetaData") && fvm_pg(e + 12) >= 96 && (size_t)fvm_pg(e + 4) + 96 <= n ? f + fvm_pg(e + 4) : NULL, *q, *h; int k, c; bad = !r;
        if (r) { FP_LIST(r + 48, 24, k, q); for (int i = 0; i < k && i < FVM_MAPS; i++) { o->map[o->nm] = fvm_pg(q + 24 * i); o->flags[o->nm] = (int)fvm_pg(q + 24 * i + 4); FP_LIST(q + 24 * i + 8, 4, c, h); for (int j = 0; j < c && j < 4; j++) o->types[o->nm][o->nt[o->nm]++] = fvm_pg(h + 4 * j); o->nm++; } FP_LIST(r + 80, 24, k, q); for (int i = 0; i < k && i < 8; i++) { o->in[o->ni] = fvm_pg(q + 24 * i); FP_LIST(q + 24 * i + 8, 4, c, h); o->ybn[o->ni++] = c ? fvm_pg(h) : 0; } } }
#undef FP_LIST
    free(f); if (bad) fv_say(s, 2, "%s is damaged", what); else fv_say(s, 0, "%s read back: %d maps, %d interiors with collision", what, o->nm, o->ni); return !bad;
}
