/* ---------- studio/gpu/mat.c: classe de material de cada parte e a tecnica que a desenha (docs/studio/representation.md) ----------
 * Toda parte de um asset tem uma classe; a classe diz o caminho padrao e o asset pode trocar (material "klass:skin" no nome do GLB). */
enum { SG_T_TRI = 1, SG_T_DISP = 2, SG_T_CURVE = 4, SG_T_SPLAT = 8, SG_T_VOLUME = 16, SG_T_PART = 32, SG_T_LAYER = 64 };      /* tecnicas; uma parte pode somar varias */
enum { SG_C_SOLID, SG_C_SKIN, SG_C_EYE, SG_C_HAIR, SG_C_BROW, SG_C_LASH, SG_C_FUR, SG_C_CLOTH, SG_C_LEATHER, SG_C_METAL, SG_C_FOLIAGE, SG_C_GLASS, SG_C_WATER, SG_C_SMOKE, SG_C_FIRE, SG_C_BACKDROP, SG_NCLASS };
typedef struct { const char *name; int tech; const char *word[10]; } SgClass;
static const SgClass SG_CLASS[SG_NCLASS] = {
    {"solid", SG_T_TRI | SG_T_DISP, {0}}, {"skin", SG_T_TRI | SG_T_DISP | SG_T_LAYER, {"corpo", "body", "skin", "pele", 0}}, {"eye", SG_T_TRI | SG_T_LAYER, {"olho", "eye", 0}},
    {"hair", SG_T_CURVE | SG_T_TRI, {"crespo", "fios", "cabelo", "barba", "tranca", "hair", "beard", "bigode", 0}}, {"brow", SG_T_CURVE, {"eyebrow", "sobrancelha", 0}}, {"lash", SG_T_CURVE, {"eyelash", "cilio", 0}},
    {"fur", SG_T_CURVE | SG_T_TRI, {"fur", "pelo", 0}}, {"cloth", SG_T_TRI | SG_T_DISP | SG_T_CURVE | SG_T_LAYER, {"suit", "roupa", "cloth", "shirt", "camisa", "calca", "tecido", 0}}, {"leather", SG_T_TRI | SG_T_DISP, {"couro", "leather", 0}},
    {"metal", SG_T_TRI | SG_T_DISP | SG_T_LAYER, {"metal", "armor", "armadura", "steel", "aco", 0}}, {"foliage", SG_T_TRI | SG_T_CURVE | SG_T_SPLAT, {"leaf", "folha", "grass", "grama", 0}}, {"glass", SG_T_TRI | SG_T_LAYER, {"glass", "vidro", 0}},
    {"water", SG_T_TRI | SG_T_DISP | SG_T_PART, {"water", "agua", 0}}, {"smoke", SG_T_VOLUME | SG_T_PART, {"smoke", "fumaca", "cloud", "nuvem", 0}}, {"fire", SG_T_VOLUME | SG_T_PART, {"fire", "fogo", 0}}, {"backdrop", SG_T_SPLAT, {"backdrop", "splat", 0}},
};
static int sg_class_of(const char *nm) {      /* nm: nome do no, da malha e do material juntos */
    char b[240]; size_t i = 0; for (; nm[i] && i < sizeof b - 1; i++) b[i] = (char)tolower((unsigned char)nm[i]); b[i] = 0;
    const char *k = strstr(b, "klass:"); if (k) for (int c = 0; c < SG_NCLASS; c++) if (!strncmp(k + 6, SG_CLASS[c].name, strlen(SG_CLASS[c].name))) return c;
    static const int order[] = {SG_C_BROW, SG_C_LASH, SG_C_HAIR, SG_C_EYE, SG_C_SKIN, SG_C_FUR, SG_C_LEATHER, SG_C_CLOTH, SG_C_METAL, SG_C_FOLIAGE, SG_C_GLASS, SG_C_WATER, SG_C_SMOKE, SG_C_FIRE, SG_C_BACKDROP};      /* o nome mais especifico primeiro: "eyebrow" antes de "eye" */
    for (size_t q = 0; q < sizeof order / sizeof *order; q++) for (const char *const *w = SG_CLASS[order[q]].word; *w; w++) if (strstr(b, *w)) return order[q];
    return SG_C_SOLID;
}
