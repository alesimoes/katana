/* ---------- studio/gen/profile.c: a qualidade que sai sem ninguem pedir (docs/studio/generate.md) ----------
 * O modelo escolhe no maximo o papel da peca na cena; os numeros moram aqui. */
typedef struct {
    const char *kind, *role; long lo, hi;      /* triangulos do nivel 0: subdivide ate passar de lo, sem passar de hi */
    int tex, relief;                            /* lado maximo das texturas e do mapa de microrrelevo (pele; as outras partes usam metade); 0 = sem relevo */
    int lods, strands;                          /* copias de distancia; fios de cabelo */
} SnProfile;
static const SnProfile SN_PROFILES[] = {
    {"person", "main", 100000, 200000, 4096, 4096, 3, 120000}, {"person", "medium", 40000, 80000, 2048, 2048, 3, 60000}, {"person", "distant", 5000, 20000, 1024, 0, 2, 12000},
    {"object", "main", 50000, 150000, 4096, 4096, 3, 0},       {"object", "medium", 15000, 50000, 2048, 2048, 3, 0},      {"object", "distant", 1000, 8000, 1024, 0, 2, 0},
    {"vehicle", "main", 100000, 300000, 4096, 0, 3, 0},        {"vehicle", "medium", 40000, 100000, 2048, 0, 3, 0},       {"vehicle", "distant", 5000, 20000, 1024, 0, 2, 0},
    {"scene", "main", 500000, 3000000, 4096, 4096, 4, 0},      {"scene", "medium", 150000, 500000, 2048, 2048, 3, 0},     {"scene", "distant", 20000, 100000, 1024, 0, 2, 0} };
static const SnProfile *sn_profile(const char *kind, const char *role) { for (size_t i = 0; i < sizeof SN_PROFILES / sizeof *SN_PROFILES; i++) if (!strcmp(SN_PROFILES[i].kind, kind) && !strcmp(SN_PROFILES[i].role, role)) return &SN_PROFILES[i]; return NULL; }
static double sn_lodtris(int l) { static const double K[5] = {.5, .2, .08, .032, .0128}; return K[l - 1]; }

/* ---- a descricao em palavras (ingles ou portugues) vira os campos da pessoa: a tabela e a mesma do corpo ---- */
#include "body/human_words.c"
#include "body/hold_words.c"
static const char *sn_role(const char *text) { char t[4000]; hw_plain(text, t, sizeof t); return hw_says(t, "background|crowd|distant|far away|figurante*|multidao|ao fundo") ? "distant" : hw_says(t, "secondary|supporting|secundari*|coadjuvante") ? "medium" : ""; }
