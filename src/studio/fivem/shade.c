/* ---------- studio/fivem/shade.c: os materiais do jogo e o que cada um le ----------
 * fmt: P posicao, N normal, C cor, 0 1 2 coordenadas de textura, T tangente. par: na ordem do arquivo; texturas sem `=`, numeros com `=`,
 * [n] = n vetores zerados. reg: registrador do ultimo numero que nao tem lugar fixo (fh_reg); os outros sobem dele, de tras para a frente.
 * c: segunda cor (so nos de pessoa). FH_*: grupos que se repetem. */
typedef struct { const char *name, *file; int bucket, reg; const char *fmt, *par; } FvShade;
#define FH_E "envEffTexTileUV=8 envEffScale=1,.001 envEffThickness=25 "
#define FH_I "specMapIntMask=1,0,0 "
#define FH_D "dirtColor=.231372,.223529,.203921 dirtLevelMod=1,1,1,1 "
#define FH_X "DamagedWheelOffsets[2] DamageTextureOffset=0,0,0 DamageMultiplier=0 BoundRadius=0"
#define FH_S(a, b, c) "specularIntensityMult=" a " specularFalloffMult=" b " specularFresnel=" c " "
#define FH_L "specular2Color_DirLerp=0,.5,0,0 "
#define FH_T4 "DiffuseSampler DamageSampler DirtSampler SpecSampler "
#define FH_T3 "DiffuseSampler DamageSampler SpecSampler "
#define FH_B4 "DiffuseSampler DamageSampler BumpSampler SpecSampler "
#define FH_A "globalAnimUV1=0,1,0 globalAnimUV0=1,0,0"
#define FH_NS "DiffuseSampler BumpSampler SpecSampler HardAlphaBlend=1 useTessellation=0 wetnessMultiplier=1 bumpiness=1 " FH_I FH_S("1", "100", ".75")
#define FH_GEN(f, m) FH_B4 FH_E "reflectivePower=.45 bumpiness=1 " FH_I FH_S(".15", "180", f) "dirtLevelMod=1,1,1,1 matDiffuseColor=" m " " FH_X
#define FH_P(v) "DiffuseSampler TextureSamplerDiffPal " v "BumpSampler SpecSampler "
#define FH_PE "bumpiness=1 detailSettings=.1,.75,40 StubbleControl=2,.6"
static const FvShade FV_SHADES[] = {
    {"vehicle_paint4", 0, 0, 169, "PNC01", "DiffuseSampler DamageSampler DiffuseSampler2 DirtSampler SpecSampler " FH_E "diffuse2SpecMod=.8 reflectivePower=.45 " FH_L "specular2ColorIntensity=1.7 specular2Factor=40 specTexTileUV=1 " FH_I FH_S(".15", "180", ".97") FH_D "matDiffuseColor2=1,1,1,1 matDiffuseColor=2,1,1 DiffuseTexTileUV=8 " FH_X},
    {"vehicle_paint3", 0, 0, 169, "PNC01", "DiffuseSampler DamageSampler DiffuseSampler2 DirtSampler SpecSampler " FH_E "diffuse2SpecMod=.8 reflectivePower=.45 " FH_L FH_I FH_S(".15", "180", ".97") FH_D "matDiffuseColor2=1,1,1,1 matDiffuseColor=2,1,1 " FH_X},
    {"vehicle_paint1", 0, 0, 169, "PNC01", FH_T4 FH_E "reflectivePower=.45 " FH_L FH_I FH_S(".15", "180", ".97") FH_D "matDiffuseColor=2,1,1 " FH_X},
    {"vehicle_paint2", 0, 0, 169, "PNC0", FH_T4 FH_E "reflectivePower=.45 " FH_L FH_I FH_S(".15", "180", ".97") FH_D "matDiffuseColor=2,2,2 " FH_X},
    {"vehicle_mesh", 0, 0, 169, "PNC01T", "DiffuseSampler DamageSampler DirtSampler BumpSampler SpecSampler " FH_E "reflectivePower=.45 " FH_L FH_D "matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_tire", 0, 0, 162, "PNC01T", "DiffuseSampler DirtSampler BumpSampler SpecSampler " FH_E "reflectivePower=.45 " FH_L FH_D "matDiffuseColor=2,5,5 matWheelWorldViewProj[4] matWheelWorld[4] tyreDeformParams2=.262,1495.05,0,0 tyreDeformParams=0,0,0,1"},
    {"vehicle_generic", 0, 0, 169, "PNC0T", FH_GEN(".75", "2,1,1")}, {"vehicle_basic", 0, 0, 169, "PNC0T", FH_GEN(".97", "2,5,5")}, {"vehicle_cutout", 0, 3, 169, "PNC0T", FH_GEN(".97", "2,5,5")},
    {"vehicle_shuts", 0, 0, 169, "PNC0T", FH_B4 FH_E "reflectivePower=.45 " FH_I "dirtLevelMod=1,1,1,1 matDiffuseColor=2,1,1 " FH_X},
    {"vehicle_interior", 0, 0, 170, "PNC0T", FH_B4 FH_E "reflectivePower=.45 bumpiness=1 " FH_I "specularFresnel=.97 matDiffuseColor=2,2,2 " FH_X},
    {"vehicle_interior2", 0, 0, 170, "PNC0", FH_T3 FH_E "reflectivePower=.45 " FH_I "specularFresnel=.75 matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_lightsemissive", 0, 1, 169, "PNC01", FH_T4 FH_E "reflectivePower=.5 " FH_I FH_D "dimmerSetPacked[5] emissiveMultiplier=3.5 matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_emissive_opaque", 0, 0, 169, "PNC01", FH_T4 FH_E "reflectivePower=.5 " FH_I FH_D "emissiveMultiplier=16 matDiffuseColor=2,7,7 " FH_X},
    {"vehicle_vehglass", 0, 1, 170, "PNC012", FH_T4 FH_E "reflectivePower=.5 " FH_I FH_D "matDiffuseColor=1,1,1 " FH_X},
    {"vehicle_vehglass_inner", 0, 1, 170, "PNC01", FH_T4 FH_E "reflectivePower=1 " FH_I FH_D "matDiffuseColor=1,1,1 " FH_X},
    {"vehicle_licenseplate", 0, 0, 169, "PNC01T", "DamageSampler DirtSampler PlateBgSampler PlateBgBumpSampler FontSampler FontNormalSampler DistEpsilonScaleMin=10,10,0,0 DistMapCenterVal=.5 FontNormalScale=5 LicensePlateFontTint=1,1,1,0 LicensePlateFontExtents=.043,.38,.944627,.840627 NumLetters=16,4 LetterSize=.0625,.25 LetterIndex2=63,63,62,0 LetterIndex1=10,21,10,23 " FH_E "reflectivePower=.45 bumpiness=5 " FH_D "matDiffuseColor=1,1,1 " FH_X},
    {"vehicle_dash_emissive", 0, 1, 169, "PNC0", FH_T3 FH_E "reflectivePower=.45 " FH_I "dimmerSetPacked[5] matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_dash_emissive_opaque", 0, 0, 170, "PNC0", FH_T3 FH_E "reflectivePower=.45 " FH_I "matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_badges", 0, 1, 170, "PNC01T", FH_B4 FH_E "reflectivePower=1 bumpiness=1 " FH_I FH_S("1", "200", ".75") "matDiffuseColor=2,5,5 " FH_X},
    {"vehicle_decal", 0, 1, 170, "PNC0T", FH_T3 FH_E "reflectivePower=.45 " FH_I "matDiffuseColor=2,1,1 " FH_X},
    {"default", 0, 0, 160, "PNC0", "DiffuseSampler matMaterialColorScale=1,0,0,1 HardAlphaBlend=1 useTessellation=0 wetnessMultiplier=1 " FH_A},
    {"normal", 0, 0, 160, "PNC0T", "DiffuseSampler BumpSampler HardAlphaBlend=1 useTessellation=0 wetnessMultiplier=1 bumpiness=1 " FH_S(".125", "100", ".75") FH_A},
    {"spec", 0, 0, 160, "PNC0", "DiffuseSampler SpecSampler HardAlphaBlend=1 useTessellation=0 wetnessMultiplier=1 " FH_I FH_S("1", "100", ".97") FH_A},
    {"normal_spec", 0, 0, 160, "PNC0T", FH_NS}, {"normal_spec", "normal_spec_cutout", 3, 160, "PNC0T", FH_NS}, {"normal_spec", "normal_spec_alpha", 1, 160, "PNC0T", FH_NS},
    {"emissive", 0, 0, 160, "PNC0", "DiffuseSampler matMaterialColorScale=1,0,0,1 HardAlphaBlend=1 useTessellation=0 emissiveMultiplier=1 " FH_A},
    {"emissive", "emissive_alpha", 1, 160, "PNC0", "DiffuseSampler matMaterialColorScale=1,0,0,1 HardAlphaBlend=1 useTessellation=0 emissiveMultiplier=1 " FH_A},
    {"ped", 0, 0, 160, "PNCc01T", FH_P("VolumeSampler ") "umGlobalParams=0,0,7,7 envEffFatThickness=25,25 " FH_S("1", "250", ".96") FH_PE}, {"ped_alpha", 0, 1, 160, "PNCc01T", FH_P("") "umGlobalParams=0,0,7,7 envEffFatThickness=25,25 " FH_S("1", "400", ".8") FH_PE},
    {"ped_default", "ped_default_cutout", 3, 160, "PNCc0", FH_P("VolumeSampler ") "envEffFatThickness=25,25 " FH_I FH_S(".125", "100", ".97") FH_PE},
    {"glass_env", 0, 1, 160, "PNC0T", "DiffuseSampler BumpSampler SpecSampler useTessellation=0 bumpiness=.1 " FH_I FH_S("1", "400", ".96") FH_A},
};
static const FvShade *fh_find(const char *n) { for (size_t i = 0; i < sizeof FV_SHADES / sizeof *FV_SHADES; i++) if (!strcmp(n, FV_SHADES[i].file ? FV_SHADES[i].file : FV_SHADES[i].name)) return &FV_SHADES[i]; return NULL; }
/* um material pronto para gravar: o do jogo e os nomes das texturas */
typedef struct { const FvShade *s; char diff[64], diff2[64], bump[64], spec[64]; float mdc[3]; } FvUse;
static const char *fh_tex(const FvUse *u, const char *k) {
    static const struct { const char *k, *v; } G[] = {{"DirtSampler", "vehicle_genericmud_car"}, {"PlateBgSampler", "plate01"}, {"PlateBgBumpSampler", "plate01_n"}, {"FontSampler", "vehicle_generic_plate_font"}, {"FontNormalSampler", "vehicle_generic_plate_font_n"}, {"VolumeSampler", "givemechecker"}};      /* do dicionario vehshare do proprio jogo; se um nome nao existir la, so aquela camada some */
    if (!strcmp(k, "DirtSampler") && u->s->bucket == 1) return "vehicle_generic_glassdirt"; if (!strcmp(k, "DiffuseSampler")) return u->diff; if (!strcmp(k, "DiffuseSampler2")) return u->diff2; if (!strcmp(k, "BumpSampler")) return u->bump; if (!strcmp(k, "SpecSampler")) return u->spec;
    for (size_t i = 0; i < sizeof G / sizeof *G; i++) if (!strcmp(G[i].k, k)) return G[i].v; return "";
}
/* registradores fixos dos materiais de veiculo, medidos em arquivo real; -1 = segue a ordem. matDiffuseColor2 so aparece em materiais nao vistos */
static int fh_reg(const char *sh, const char *k) {
    static const struct { const char *k; int r; } F[] = {{"BoundRadius", 162}, {"DamageMultiplier", 163}, {"DamageTextureOffset", 164}, {"DamagedWheelOffsets", 165}, {"matDiffuseColor", 167}, {"matDiffuseColor2", 168}, {"matWheelWorld", 64}, {"matWheelWorldViewProj", 68}, {"tyreDeformParams", 72}, {"tyreDeformParams2", 73},
        {"LetterIndex1", 130}, {"LetterIndex2", 131}, {"LetterSize", 132}, {"NumLetters", 133}, {"LicensePlateFontExtents", 134}, {"LicensePlateFontTint", 135}, {"FontNormalScale", 136}, {"DistMapCenterVal", 137}, {"DistEpsilonScaleMin", 138}};
    if (strncmp(sh, "vehicle_", 8)) return -1; if (!strcmp(sh, "vehicle_tire") && !strcmp(k, "matDiffuseColor")) return 160;
    for (size_t i = 0; i < sizeof F / sizeof *F; i++) if (!strcmp(F[i].k, k)) return F[i].r; return -1;
}
static uint32_t fh_file(const FvShade *s) { char f[60]; snprintf(f, sizeof f, "%s.sps", s->file ? s->file : s->name); return fr_hash(f); }
static int fh_write(FrOut *r, const FvUse *u, int at_b, size_t at) {      /* um material: 0x30 bytes em at_b + at, mais o bloco dos parametros */
    struct { uint32_t h; int n, reg; char tex[64]; float v[4]; } P[48]; int n = 0, vecs = 0, nt = 0, slot = 1; const char *c = u->s->par;
    while (*c) {
        char k[64]; size_t l = strcspn(c, "=[ "); if (l > 63) l = 63; memcpy(k, c, l); k[l] = 0; c += l; memset(&P[n], 0, sizeof P[n]); P[n].h = fr_hash(k); P[n].reg = fh_reg(u->s->name, k);
        if (*c == '[') { P[n].n = atoi(c + 1); c += strcspn(c, " "); } else if (*c == '=') { char *e = (char *)c; int i = 0; do { P[n].v[i++] = strtof(e + 1, &e); } while (*e == ',' && i < 4); P[n].n = 1; c = e; if (!strcmp(k, "matDiffuseColor")) memcpy(P[n].v, u->mdc, 12); } else { snprintf(P[n].tex, sizeof P[n].tex, "%s", fh_tex(u, k)); nt++; if (!strcmp(k, "DiffuseSampler")) P[n].reg = 0; else P[n].reg = slot += !strcmp(k, "PlateBgSampler") ? 2 : 1; }
        vecs += P[n].n; n++; while (*c == ' ') c++;
    }
    const size_t sz = 16 * (size_t)n + 16 * (size_t)vecs, ds = (sz + 4 * (size_t)n + 32 + 15) & ~(size_t)15; const int b = fr_new(r, ds + 4 * ds, 0); size_t v = 16 * (size_t)n; int reg = u->s->reg;
    for (int i = n - 1; i >= 0; i--) { if (P[i].reg < 0) { P[i].reg = reg; reg += P[i].n; } fr_u8(r, b, 16 * (size_t)i + 1, (unsigned)P[i].reg); }
    for (int i = 0; i < n; i++) {
        const size_t e = 16 * (size_t)i; fr_u8(r, b, e, (unsigned)P[i].n); fr_u32(r, b, sz + 4 * (size_t)i, P[i].h);
        if (P[i].n) { fr_ptr(r, b, e + 8, b, v); if (P[i].n == 1) for (int k = 0; k < 4; k++) fr_f(r, b, v + 4 * (size_t)k, P[i].v[k]); v += 16 * (size_t)P[i].n; continue; }
        if (!P[i].tex[0]) continue;
        const int t = fr_new(r, 0x50, 0); fr_head(r, t, 0); fr_ptr(r, t, 0x28, fr_str(r, P[i].tex), 0); fr_u16(r, t, 0x30, 1); fr_u16(r, t, 0x32, 2); fr_ptr(r, b, e + 8, t, 0);
    }
    fr_ptr(r, at_b, at, b, 0); fr_u32(r, at_b, at + 8, fr_hash(u->s->name)); fr_u8(r, at_b, at + 0x10, (unsigned)n); fr_u8(r, at_b, at + 0x11, (unsigned)u->s->bucket); fr_u16(r, at_b, at + 0x12, 32768); fr_u16(r, at_b, at + 0x14, (unsigned)sz); fr_u16(r, at_b, at + 0x16, (unsigned)ds);
    fr_u32(r, at_b, at + 0x18, fh_file(u->s)); fr_u32(r, at_b, at + 0x20, 1u << u->s->bucket | 0xFF00); fr_u8(r, at_b, at + 0x27, (unsigned)nt); return n;
}
static void fh_low(char *s) { for (; *s; s++) { *s = (char)tolower((unsigned char)*s); if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-') *s = '_'; } }
static int fh_srgb(float c) { c = c < 0 ? 0 : c > 1 ? 1 : c; return (int)((c <= .0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - .055f) * 255 + .5f); }
static void fh_tint(FvTex *t, const float *c) {      /* a cor do material multiplica a imagem (em luz): estes materiais do jogo nao tem onde guardar a cor */
    uint8_t to[3][256]; for (int k = 0; k < 3; k++) for (int i = 0; i < 256; i++) { const float x = (float)i / 255; to[k][i] = (uint8_t)fh_srgb((x <= .04045f ? x / 12.92f : powf((x + .055f) / 1.055f, 2.4f)) * c[k]); }
    for (size_t i = 0; i < (size_t)t->w * (size_t)t->h; i++) for (int k = 0; k < 3; k++) t->px[4 * i + k] = to[k][t->px[4 * i + k]];
}
/* ---- metal ----
 * O material de pessoa do jogo nao tem metal: a cor do aco entrava como a de um tecido claro, e a placa parecia louca. Metal quase nao tem cor
 * propria, so reflete; entao o que ele refletiria de pe, ao ar livre, vai pintado na textura: ceu claro em cima, linha escura no horizonte, chao
 * embaixo, faixas de luz em volta, e sombra onde uma placa cobre a outra. O brilho que se move com a luz continua sendo o do jogo. */
#define FH_VOX .012f
typedef struct { float lo[3]; int n[3]; uint8_t *v; } FhVox;      /* onde ha superficie, para a sombra entre as pecas */
static void fh_vox(const FvSrc *g, FhVox *x) {
    float hi[3] = {-1e9f, -1e9f, -1e9f}; for (int k = 0; k < 3; k++) x->lo[k] = 1e9f; for (int i = 0; i < g->np; i++) for (uint32_t j = 0; j < g->p[i].nv; j++) for (int k = 0; k < 3; k++) { x->lo[k] = fminf(x->lo[k], g->p[i].v[j].p[k]); hi[k] = fmaxf(hi[k], g->p[i].v[j].p[k]); }
    size_t N = 1; for (int k = 0; k < 3; k++) { x->n[k] = (int)((hi[k] - x->lo[k]) / FH_VOX) + 2; if (x->n[k] < 2 || x->n[k] > 1000) { x->v = NULL; return; } N *= (size_t)x->n[k]; } if (N > 60000000) { x->v = NULL; return; } x->v = calloc(N, 1); if (!x->v) abort();
    for (int i = 0; i < g->np; i++) for (uint32_t t = 0; t + 2 < g->p[i].ni; t += 3) {
        const float *a = g->p[i].v[g->p[i].ix[t]].p, *b = g->p[i].v[g->p[i].ix[t + 1]].p, *c = g->p[i].v[g->p[i].ix[t + 2]].p; float e = 0; for (int k = 0; k < 3; k++) e = fmaxf(e, fmaxf(fabsf(b[k] - a[k]), fmaxf(fabsf(c[k] - a[k]), fabsf(c[k] - b[k])))); int m = 1 + (int)(e / (FH_VOX * .7f)); if (m > 200) m = 200;
        for (int u = 0; u <= m; u++) for (int w = 0; u + w <= m; w++) { int q[3]; for (int k = 0; k < 3; k++) q[k] = (int)((a[k] + ((b[k] - a[k]) * (float)u + (c[k] - a[k]) * (float)w) / (float)m - x->lo[k]) / FH_VOX); x->v[((size_t)q[2] * x->n[1] + q[1]) * x->n[0] + q[0]] = 1; }
    }
}
static float fh_open(const FhVox *x, const float *p, const float *n) {      /* quanto do lado de fora se ve deste ponto */
    if (!x->v) return 1; float free_ = 0, all = 0;
    for (int i = 0; i < 24; i++) {
        const float z = 1 - (2 * (float)i + 1) / 24, r = sqrtf(1 - z * z), f = 2.39996f * (float)i; const float d[3] = {n[0] + .92f * r * cosf(f), n[1] + .92f * r * sinf(f), n[2] + .92f * z}; const float l = sqrtf(f3_dot(d, d)); if (l < .1f) continue; float open = 1;
        for (float s = 2.2f; s < 11 && open > 0; s += .8f) { int q[3], in = 1; for (int k = 0; k < 3; k++) { q[k] = (int)floorf((p[k] + d[k] / l * s * FH_VOX - x->lo[k]) / FH_VOX); in &= q[k] >= 0 && q[k] < x->n[k]; } if (!in) break; if (x->v[((size_t)q[2] * x->n[1] + q[1]) * x->n[0] + q[0]]) open = fminf(1, (s - 2.2f) / 12); }
        free_ += open; all += 1;
    }
    return all > 0 ? free_ / all : 1;
}
static float fh_step(float a, float b, float x) { x = fminf(1, fmaxf(0, (x - a) / (b - a))); return x * x * (3 - 2 * x); }
static float fh_sky(const float *n, float ro) {      /* claridade do reflexo para quem olha de frente e na altura dos olhos; n: z para cima */
    const float z = fminf(1, fmaxf(-1, n[2])), e = z > .7071f ? 1 : z < -.7071f ? -1 : 2 * z * sqrtf(1 - z * z), k = .05f + .55f * ro, up = fh_step(-k, k, e + .04f), az = atan2f(fabsf(n[0]), n[1]), side = fh_step(1, .55f, fabsf(z));
    const float sky = 1.f - .25f * fh_step(.10f, 1, e), gnd = .13f + .18f * fh_step(-.15f, -1, e); float s = gnd + (sky - gnd) * up; const float a = (az - .75f) / (.16f + .35f * ro), b = (az - 2.3f) / (.20f + .35f * ro), c = (az - 1.45f) / (.22f + .3f * ro);
    return s + side * (.42f * expf(-a * a) + .30f * expf(-b * b) - .22f * expf(-c * c) * up);
}
static void fh_metal(const FvSrc *g, int mat, const FhVox *x, FvTex *t, const FvTex *mr, const FvTex *nm) {
    const FvMat *m = &g->m[mat]; const int W = t->w, H = t->h; const size_t N = (size_t)W * (size_t)H; float *a = calloc(N, 8); if (!a) abort();      /* soma e peso da claridade por ponto */
    for (int i = 0; i < g->np; i++) {
        const FvPrim *p = &g->p[i]; if (p->mat != mat) continue; float *op = malloc(((size_t)p->nv + 1) * 4); if (!op) abort(); for (uint32_t v = 0; v < p->nv; v++) op[v] = fh_open(x, p->v[v].p, p->v[v].n);
        for (uint32_t q = 0; q + 2 < p->ni; q += 3) {
            const uint32_t *ix = p->ix + q; const FvVx *v[3] = {&p->v[ix[0]], &p->v[ix[1]], &p->v[ix[2]]}; float X[3], Y[3]; for (int k = 0; k < 3; k++) { X[k] = v[k]->uv[0] * (float)W - .5f; Y[k] = v[k]->uv[1] * (float)H - .5f; } const float D = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (fabsf(D) < 1e-6f) continue;
            const int x0 = (int)floorf(fminf(X[0], fminf(X[1], X[2]))), x1 = (int)ceilf(fmaxf(X[0], fmaxf(X[1], X[2]))), y0 = (int)floorf(fminf(Y[0], fminf(Y[1], Y[2]))), y1 = (int)ceilf(fmaxf(Y[0], fmaxf(Y[1], Y[2]))); if (x1 - x0 > 2 * W || y1 - y0 > 2 * H) continue;
            for (int yy = y0; yy <= y1; yy++) for (int xx = x0; xx <= x1; xx++) {
                float b1 = (((float)xx - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * ((float)yy - Y[0])) / D, b2 = ((X[1] - X[0]) * ((float)yy - Y[0]) - ((float)xx - X[0]) * (Y[1] - Y[0])) / D, b0 = 1 - b1 - b2; const float out = fminf(b0, fminf(b1, b2)); if (out < -.35f) continue; const float wt = out >= 0 ? 1 : .001f;
                b0 = fmaxf(0, b0); b1 = fmaxf(0, b1); b2 = fmaxf(0, b2); const float sb = b0 + b1 + b2; b0 /= sb; b1 /= sb; b2 /= sb; const size_t o = (size_t)((yy % H + H) % H) * (size_t)W + (size_t)((xx % W + W) % W);
                float n[3], T[3], B[3]; for (int k = 0; k < 3; k++) { n[k] = b0 * v[0]->n[k] + b1 * v[1]->n[k] + b2 * v[2]->n[k]; T[k] = b0 * v[0]->t[k] + b1 * v[1]->t[k] + b2 * v[2]->t[k]; } f3_norm(n);
                if (nm) { f3_cross(n, T, B); const float l = sqrtf(f3_dot(B, B)); if (l > 1e-4f) { const uint8_t *c = nm->px + 4 * ((o / (size_t)W * (size_t)nm->h / (size_t)H) * (size_t)nm->w + o % (size_t)W * (size_t)nm->w / (size_t)W); const float u = (float)c[0] / 127.5f - 1, w = ((float)c[1] / 127.5f - 1) * v[0]->t[3], z = (float)c[2] / 127.5f - 1; for (int k = 0; k < 3; k++) n[k] = T[k] * u + B[k] / l * w + n[k] * z; f3_norm(n); } }
                float ro = m->rough; if (mr) ro *= (float)mr->px[4 * ((o / (size_t)W * (size_t)mr->h / (size_t)H) * (size_t)mr->w + o % (size_t)W * (size_t)mr->w / (size_t)W) + 1] / 255.f; const float ao = b0 * op[ix[0]] + b1 * op[ix[1]] + b2 * op[ix[2]];
                a[2 * o] += wt * fh_sky(n, ro) * (.50f + .50f * fh_step(.05f, .75f, ao)); a[2 * o + 1] += wt;
            }
        }
        free(op);
    }
    for (int k = 0; k < 6; k++) for (int y = 0; y < H; y++) for (int z = 0; z < W; z++) { float *c = a + 2 * ((size_t)y * (size_t)W + (size_t)z); if (c[1] > 0) continue; float s = 0, w = 0; if (z && a[2 * ((size_t)y * (size_t)W + (size_t)z - 1) + 1] > 0) { s += c[-2] / c[-1]; w++; } if (y) { const float *u = c - 2 * W; if (u[1] > 0) { s += u[0] / u[1]; w++; } } if (z + 1 < W && c[3] > 0) { s += c[2] / c[3]; w++; } if (y + 1 < H && c[2 * W + 1] > 0) { s += c[2 * W] / c[2 * W + 1]; w++; } if (w > 0) { c[0] = s / w * 1e-6f; c[1] = 1e-6f; } }      /* a beira dos pedacos cresce, para a copia menor nao trazer cor de fora */
    for (size_t i = 0; i < N; i++) {
        float me = m->metal; if (mr) me *= (float)mr->px[4 * ((i / (size_t)W * (size_t)mr->h / (size_t)H) * (size_t)mr->w + i % (size_t)W * (size_t)mr->w / (size_t)W) + 2] / 255.f; if (me < .02f) continue; const float k = .28f + .62f * (a[2 * i + 1] > 0 ? a[2 * i] / a[2 * i + 1] : .5f), z = 1 + me * (k - 1);
        for (int c = 0; c < 3; c++) { const float q = (float)t->px[4 * i + c] / 255; t->px[4 * i + c] = (uint8_t)fh_srgb((q <= .04045f ? q / 12.92f : powf((q + .055f) / 1.055f, 2.4f)) * z); }
    }
    free(a);
}
/* as texturas de cada material: a imagem dele ou uma cor lisa. O brilho do jogo (r = forca, g = concentracao) sai da rugosidade e do metal */
static void fh_uses(const FvSrc *g, const char *part, int vehicle, const char *sign, FvUse *u, FvTexs *tx, FvSay *s) {
    char er[200]; int alpha_paint = 0, metal = 0; FhVox vox = {{0}, {0}, NULL};
    for (int i = 0; i < g->nm; i++) {
        const FvMat *m = &g->m[i]; FvUse *o = &u[i]; memset(o, 0, sizeof *o); const char *name = !strncmp(m->name, "far", 3) && isdigit((unsigned char)m->name[3]) && m->name[4] == '_' ? "far" : part;      /* as copias para longe de uma pessoa tem uma imagem para varias pecas: um nome so, e ela vai uma vez */
        int used = 0; for (int p = 0; p < g->np; p++) used |= g->p[p].mat == i;
        o->s = fh_find(m->sh); if (!o->s) { const char *alt = vehicle ? "vehicle_generic" : "normal_spec"; if (used) fv_say(s, 1, "material %s asks for the shader %s, which is not in the table: %s was used", m->name, m->sh, alt); o->s = fh_find(alt); }
        static const struct { const char *l; int v; } L[] = {{"PRIMARY", 1}, {"SECONDARY", 2}, {"PEARLESCENT", 3}, {"WHEEL", 4}, {"INTERIOR", 6}, {"DASHBOARD", 7}}; o->mdc[0] = o->mdc[1] = o->mdc[2] = 1; const char *md = strstr(o->s->par, "matDiffuseColor="); if (md && md[16] == '2') { o->mdc[0] = 2; o->mdc[1] = o->mdc[2] = 5; }      /* 2,n,n = cor n do carro; 5 = nenhuma */
        for (size_t k = 0; k < sizeof L / sizeof *L; k++) if (!strcmp(L[k].l, m->layer)) { o->mdc[0] = 2; o->mdc[1] = o->mdc[2] = (float)L[k].v; }
        if (!used) continue;
        char mn[40]; snprintf(mn, sizeof mn, "%s", m->name); fh_low(mn);
        const int prim = !strcmp(m->layer, "PRIMARY"), two = strstr(o->s->par, "DiffuseSampler2") != NULL; char own[64] = "";
        if (m->img[0] >= 0 && m->img[0] < g->nim && g->im[m->img[0]].f && !(prim && two && sign)) { const int tint = !vehicle && fminf(m->base[0], fminf(m->base[1], m->base[2])) < .995f; if (tint) snprintf(own, sizeof own, "%.20s_img%d_%02x%02x%02x", name, m->img[0], fh_srgb(m->base[0]), fh_srgb(m->base[1]), fh_srgb(m->base[2])); else snprintf(own, sizeof own, "%.20s_img%d", name, m->img[0]); const int had = ft_find(tx, own) >= 0; if (!ft_image(tx, own, g->im[m->img[0]].f, g->im[m->img[0]].n, 0, er, sizeof er)) { fv_say(s, 1, "the image of the material %s was left out: %s", m->name, er); own[0] = 0; } else if (tint && !had) fh_tint(&tx->t[tx->n - 1], m->base); if (own[0] && m->cut) tx->t[ft_find(tx, own)].cut = 1; }
        if (prim && two) {      /* pintura: branco, que a cor do jogo tinge, e por cima a segunda imagem, onde ela nao e transparente */
            snprintf(o->diff, sizeof o->diff, "%.20s_white", name); ft_flat(tx, o->diff, 255, 255, 255, 255, 0);
            if (sign) { snprintf(o->diff2, sizeof o->diff2, "%.20s_sign_1", name); size_t n; char *f = stu_slurp(sign, &n); if (f && !ft_image(tx, o->diff2, (const uint8_t *)f, n, 0, er, sizeof er)) { fv_say(s, 1, "%s was left out: %s", sign, er); o->diff2[0] = 0; } free(f); } else if (own[0]) snprintf(o->diff2, sizeof o->diff2, "%s", own);
            if (!o->diff2[0]) { snprintf(o->diff2, sizeof o->diff2, "%.20s_clear", name); ft_flat(tx, o->diff2, 255, 255, 255, 0, 0); }
            const int t = ft_find(tx, o->diff2); if (t >= 0 && !tx->t[t].alpha && !alpha_paint++) fv_say(s, 1, "the image over the paint has no transparent part: it hides the paint, so changing the color of the car in the game changes nothing");
        } else if (own[0]) snprintf(o->diff, sizeof o->diff, "%s", own);
        else {
            snprintf(o->diff, sizeof o->diff, "%.20s_%.40s", name, mn); const int lamp = strstr(o->s->name, "emissive") && m->em[0] + m->em[1] + m->em[2] > .02f; const float *c = lamp ? m->em : m->base; const float top = fmaxf(1, fmaxf(c[0], fmaxf(c[1], c[2])));
            ft_flat(tx, o->diff, fh_srgb(c[0] / top), fh_srgb(c[1] / top), fh_srgb(c[2] / top), m->blend ? (int)(m->base[3] * 255 + .5f) : 255, 0);
        }
        if (!vehicle && !strncmp(o->s->name, "ped", 3) && m->metal > .3f && !m->bare) {      /* metal numa pessoa: a cor vira uma textura so deste material, com o reflexo pintado */
            FvTexs q = {0}; const FvTex *mr = NULL, *nm = NULL; if (m->img[2] >= 0 && m->img[2] < g->nim && g->im[m->img[2]].f && ft_image(&q, "mr", g->im[m->img[2]].f, g->im[m->img[2]].n, 1, er, sizeof er)) mr = &q.t[q.n - 1]; double me = 0; if (mr) { const size_t N = (size_t)mr->w * (size_t)mr->h; for (size_t k = 0; k < N; k += 7) me += mr->px[4 * k + 2]; me /= 255. * (double)(N / 7 + 1); } else me = 1;
            if (me * m->metal > .15) {
                if (m->img[1] >= 0 && m->img[1] < g->nim && g->im[m->img[1]].f && ft_image(&q, "nm", g->im[m->img[1]].f, g->im[m->img[1]].n, 1, er, sizeof er)) { nm = &q.t[q.n - 1]; mr = mr ? &q.t[0] : NULL; } if (!metal++) fh_vox(g, &vox);
                char mk[64]; snprintf(mk, sizeof mk, "%.20s_%.36s_m", name, mn); const int from = ft_find(tx, o->diff); const int big = from >= 0 && tx->t[from].w > 16; int S = big ? tx->t[from].w : 1024, T = big ? tx->t[from].h : 1024; while (S > 2048 || T > 2048) { S /= 2; T /= 2; }
                if (from >= 0 && ft_find(tx, mk) < 0) { FvTex *n = ft_add(tx, mk, S, T, 0); const FvTex *f = &tx->t[from]; n->alpha = f->alpha; n->cut = f->cut; ft_scale(f->px, f->w, f->h, n->px, S, T, 0); fh_metal(g, i, &vox, n, mr, nm); int more = 0; for (int k = 0; k < i; k++) more |= !strcmp(u[k].diff, o->diff); for (int k = i + 1; k < g->nm; k++) more |= g->m[k].img[0] == m->img[0]; if (!more) { free(tx->t[from].px); memmove(&tx->t[from], &tx->t[from + 1], (size_t)(tx->n - from - 1) * sizeof *tx->t); tx->n--; } snprintf(o->diff, sizeof o->diff, "%s", mk); }
            }
            ft_free(&q);
        }
        if (strstr(o->s->par, " BumpSampler ")) { snprintf(o->bump, sizeof o->bump, "%.20s_flat_n", name); if (m->img[1] >= 0 && m->img[1] < g->nim && g->im[m->img[1]].f) { char q[64]; snprintf(q, sizeof q, "%.20s_img%d_n", name, m->img[1]); if (ft_image(tx, q, g->im[m->img[1]].f, g->im[m->img[1]].n, 1, er, sizeof er)) memcpy(o->bump, q, sizeof q); } if (ft_find(tx, o->bump) < 0) ft_flat(tx, o->bump, 128, 128, 255, 255, 1); }
        if (strstr(o->s->par, "SpecSampler")) {
            int done = 0; if (m->img[2] >= 0 && m->img[2] < g->nim && g->im[m->img[2]].f) {
                snprintf(o->spec, sizeof o->spec, "%.20s_%.36s_s", name, mn); done = ft_find(tx, o->spec) >= 0;
                if (!done && ft_image(tx, o->spec, g->im[m->img[2]].f, g->im[m->img[2]].n, 1, er, sizeof er)) { FvTex *t = &tx->t[tx->n - 1]; for (size_t k = 0; k < (size_t)t->w * (size_t)t->h; k++) { uint8_t *c = t->px + 4 * k; const float ro = c[1] / 255.f * m->rough, me = c[2] / 255.f * m->metal; c[0] = (uint8_t)(255 * fminf(1, (1 - ro) * (.6f + .4f * me) + .05f)); c[1] = (uint8_t)(255 * (1 - ro)); c[2] = 0; c[3] = 255; } t->alpha = 0; done = 1; }
            }
            if (!done) { const int a = (int)(255 * fminf(1, (1 - m->rough) * (.6f + .4f * m->metal) + .05f)), b = (int)(255 * fmaxf(0, 1 - m->rough)); snprintf(o->spec, sizeof o->spec, "%.20s_spec_%02x%02x", name, a, b); ft_flat(tx, o->spec, a, b, 0, 255, 1); }
        }
    }
    if (metal) fv_say(s, 0, "metal: %d materials of %s with what steel reflects painted in, because the game draws a person without metal", metal, part); free(vox.v);
}
