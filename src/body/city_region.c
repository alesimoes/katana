/* ---------- body/city_region.c: o que muda de um pais para outro, so em tabela ----------
 * O que o mapa diz vale sempre mais. Pais sem linha propria usa a linha neutra; para tratar melhor um pais, acrescente ou mude uma linha. */
static const char *const g_rg_left = " gb ie mt cy au nz jp in pk bd lk np bt th my sg id tl bn mu za na bw zw zm mz mw tz ke ug sz ls jm tt bb gy sr bs fj pg hk mo ";      /* mao inglesa */
static const char *const g_rg_yellow = " us ca mx br ar cl uy py bo pe ec co ve pa cr ni hn sv gt do no ";      /* eixo amarelo */
/* cores de parede (sRGB). A cor certa vem do mapa ou das fotos; estas sao o ponto de partida */
static const uint32_t g_rg_wall[][16] = {
    {0xf4f1e8, 0xf7f3ea, 0xf2ead6, 0xf4f1e8, 0xf0dca8, 0xf6f2e6, 0xeec79a, 0xf4f1e8, 0xdfe7e6, 0xf5efe0, 0xf0d9c4, 0xf4f1e8, 0xf3e6b8, 0xf6f2e6, 0xf4f1e8, 0xe9d3a4},      /* 0 caiada */
    {0xf0dba6, 0xe3b271, 0xcf8a60, 0xc5d3aa, 0xa6c2d1, 0xe2b0a0, 0xf2eee2, 0xcbc6bb, 0xb3cbbd, 0xe2cc76, 0xcf9a96, 0xf3f1ea, 0x9db39f, 0xdcc9a4, 0xb8b2a6, 0xd9a35a},      /* 1 viva */
    {0xf1f0ec, 0xdad7d0, 0xe9e4d8, 0xc9c4ba, 0xf5f4f0, 0x9c9a95, 0xe4d9c4, 0xb8b4ac, 0xf0eee8, 0x8c7b6b, 0xd6cfc2, 0xe8e6e0, 0xb7a591, 0xf3f1ea, 0xa5a7a6, 0xded6c6},      /* 2 atual */
    {0xf6f4ee, 0xf0e2b8, 0xe6c27a, 0xe8b7a4, 0xf4f1e6, 0xc9dbe2, 0xd99a7c, 0xf2ecd9, 0xb7cbbd, 0xf6f4ee, 0xa9c3d3, 0xecd59c, 0xd88f86, 0xf4f1ea, 0xdfe3da, 0xe9cfa8},      /* 3 clara e pastel */
    {0xe9cf9e, 0xe0b27a, 0xd59a6a, 0xf0e2c4, 0xc98a5e, 0xe8c9a0, 0xf2e9d6, 0xd9a582, 0xe5d3ac, 0xcf9f70, 0xeedcb6, 0xc7a98a, 0xf0e6d2, 0xdcb48c, 0xd4ab7c, 0xe6c394},      /* 4 ocre */
    {0xf2efe6, 0xe8e0cf, 0xdfd4bd, 0xf4f2ec, 0xe4d8c6, 0xd8cfc0, 0xf0e6cf, 0xe6d2b4, 0xd6d8d4, 0xf3efe4, 0xcfc6b6, 0xe9ddc8, 0xdcd6ca, 0xf1ece0, 0xe0c9a6, 0xc8c8c2},      /* 5 pedra e creme */
    {0xf3f2ee, 0xd9dcd8, 0xb9c4c0, 0xa9b7bf, 0xe6e0d0, 0xc9c3b2, 0x8f9f94, 0xf0ece2, 0x9aa5ac, 0xd8cdb8, 0xefeeea, 0xb4a894, 0x7f8c94, 0xe2ddd2, 0xc3cbc4, 0xf4f3ef},      /* 6 madeira pintada */
    {0xe9e6e0, 0xd2cec6, 0xc2beb6, 0xf0eee9, 0xb0aca4, 0xdcd4c6, 0xc8b9a4, 0xe4e2de, 0xa39e96, 0xd9d8d4, 0xeae4d8, 0xbdb7ac, 0xf2f1ee, 0xcac4b8, 0x958e84, 0xdedad2}};      /* 7 cinza e bege */
static const uint32_t g_rg_trim[][8] = {
    {0x1f4e8c, 0x7a2420, 0x2f6b3c, 0xb9801f, 0x5a3a22, 0x24688f, 0x8a4a24, 0x3d5c4a}, {0xe8e4da, 0x2f5a44, 0x8c3b2c, 0xded8c8, 0x3c5f78, 0x5a4632, 0xcfc8b8, 0x274a3a}, {0xf0eee8, 0x3a3f44, 0xf2f0ea, 0x5b4a3c, 0xe6e2d8, 0x2f3b36, 0xf4f3ef, 0x6a2f2a}};
typedef struct {
    const char *cc;
    int wall[3], trim;              /* paletas: antiga, comum, atual; molduras */
    double old, modern, brick;      /* o maximo de casas antigas, onde os dados do lugar mostram bairro antigo (city_style.c; 0: a feicao antiga daqui nao serve); parte de atuais sem outro sinal; parte com tijolo a vista */
    double flat, zinc;              /* parte com laje; parte dos telhados inclinados de chapa */
    float clay[3];                  /* telha, linear */
    double grate, garage, balcony, awning;      /* chance de grade na janela, portao de garagem, sacada, toldo */
    int wires, tank, stone;         /* fiacao aerea; caixa dagua na laje; calcada de pedra em vez de cimento */
    double levels, w0, w1, d0, d1;  /* casa suposta: andares, frente e fundo do lote, m */
} CiRegion;
static const CiRegion g_rg[] = {
    /* cc                                         paletas    m   antiga atual tijolo laje chapa  telha                  grade gar. sac. toldo fio cx pd and. frente     fundo */
    {" br ",                                      {0, 1, 2}, 0, 0.90, 0.14, 0.00, 0.45, 0.20, {0.47f, 0.175f, 0.085f}, 0.72, 0.8, 0.75, 0.50, 1, 1, 0, 1.5, 6.0, 10.5, 9, 14},
    {" pt ",                                      {3, 3, 2}, 1, 0.95, 0.10, 0.00, 0.10, 0.00, {0.50f, 0.180f, 0.085f}, 0.10, 0.2, 0.60, 0.30, 0, 0, 1, 3.6, 6.0, 11.0, 10, 15},
    {" es it gr hr mt cy al me sm va mc ad il lb tr tn ma dz ", {4, 4, 2}, 1, 0.90, 0.15, 0.00, 0.30, 0.00, {0.46f, 0.190f, 0.100f}, 0.20, 0.25, 0.75, 0.35, 0, 0, 0, 3.6, 7.0, 13.0, 10, 15},
    {" fr be lu ch at li cz sk si hu pl ro bg rs ba mk ", {5, 5, 2}, 1, 0.80, 0.15, 0.08, 0.10, 0.05, {0.26f, 0.110f, 0.075f}, 0.03, 0.2, 0.35, 0.30, 0, 0, 0, 3.4, 8.0, 14.0, 10, 14},
    {" gb ie ",                                   {5, 5, 2}, 2, 0.00, 0.15, 0.70, 0.06, 0.00, {0.085f, 0.085f, 0.095f}, 0.00, 0.05, 0.05, 0.20, 0, 0, 0, 2.2, 4.8, 7.0, 9, 12},
    {" nl de dk se no fi ee lv lt is ",           {5, 5, 2}, 2, 0.00, 0.20, 0.45, 0.12, 0.05, {0.24f, 0.090f, 0.065f}, 0.00, 0.1, 0.25, 0.20, 0, 0, 0, 3.0, 6.0, 10.0, 9, 13},
    {" us ca ",                                   {6, 6, 2}, 2, 0.00, 0.20, 0.30, 0.20, 0.05, {0.075f, 0.072f, 0.070f}, 0.02, 0.5, 0.10, 0.35, 1, 0, 0, 1.8, 8.0, 13.0, 10, 15},
    {" au nz ",                                   {6, 5, 2}, 2, 0.00, 0.25, 0.35, 0.08, 0.45, {0.20f, 0.090f, 0.070f}, 0.02, 0.7, 0.10, 0.40, 1, 0, 0, 1.4, 9.0, 14.0, 11, 16},
    {" ar uy cl py bo pe ec co ve gt hn sv ni cr pa mx cu do pr ", {0, 1, 2}, 0, 0.90, 0.18, 0.08, 0.60, 0.15, {0.45f, 0.170f, 0.085f}, 0.65, 0.6, 0.50, 0.40, 1, 1, 0, 1.6, 6.0, 10.5, 10, 15},
    {" jp kr tw ",                                {7, 7, 2}, 2, 0.00, 0.35, 0.05, 0.35, 0.20, {0.060f, 0.065f, 0.075f}, 0.02, 0.4, 0.50, 0.30, 1, 0, 0, 2.3, 6.0, 9.5, 8, 11},
    {" in pk bd lk np id ph th my vn kh la mm ",  {1, 1, 2}, 0, 0.00, 0.25, 0.05, 0.75, 0.40, {0.40f, 0.160f, 0.090f}, 0.60, 0.3, 0.65, 0.50, 1, 1, 0, 2.2, 5.0, 9.0, 9, 14},
    {"",                                          {5, 5, 2}, 2, 0.00, 0.25, 0.10, 0.35, 0.10, {0.30f, 0.120f, 0.080f}, 0.05, 0.3, 0.25, 0.30, 0, 0, 0, 2.0, 7.0, 12.0, 9, 14}};      /* neutra: a ultima */
static const CiRegion *g_region = &g_rg[sizeof g_rg / sizeof *g_rg - 1]; static char g_rg_cc[4];
static const char *ci_json_str(const char *v, char *o, size_t cap) {      /* texto JSON -> o; devolve o que vem depois das aspas, ou NULL */
    if (*v != '"') return NULL;
    size_t n = 0; for (v++; *v && *v != '"'; v++) { char c = *v; if (c == '\\' && v[1]) { c = *++v; if (c == 'n') c = '\n'; else if (c == 't') c = '\t'; else if (c == 'u') return NULL; } if (n + 1 >= cap) return NULL; o[n++] = c; }
    o[n] = 0; return *v == '"' && n ? v + 1 : NULL;
}
static int ci_has_cc(const char *list, const char *cc) { char k[6]; snprintf(k, sizeof k, " %.2s ", cc); return strlen(cc) == 2 && strstr(list, k) != NULL; }
static void ci_region(const char *js) {      /* "country" do pedido; senao o addr:country que mais aparece no mapa */
    g_rg_cc[0] = 0; const char *v = wo_key(js, "country"); int best = 0;
    if (v && strncmp(v, "null", 4)) { char c[8]; if (!ci_json_str(v, c, sizeof c) || strlen(c) != 2 || !isalpha((unsigned char)c[0]) || !isalpha((unsigned char)c[1])) { wo_next_step("use the two letters of the country, as \"country\":\"pt\""); wo_fail("country: two letters"); } g_rg_cc[0] = (char)tolower(c[0]); g_rg_cc[1] = (char)tolower(c[1]); g_rg_cc[2] = 0; }
    else { int n[676] = {0}; for (int i = 0; i < g_cm.nnd + g_cm.nwy; i++) { const int w = i - g_cm.nnd, t0 = w < 0 ? g_cm.nd[i].t0 : g_cm.wy[w].t0, nt = w < 0 ? g_cm.nd[i].nt : g_cm.wy[w].nt; const char *c = nt ? ci_tag(t0, nt, "addr:country") : NULL; if (!c || strlen(c) != 2 || !isalpha((unsigned char)c[0]) || !isalpha((unsigned char)c[1])) continue; const int k = (tolower(c[0]) - 'a') * 26 + tolower(c[1]) - 'a'; if (++n[k] > best) { best = n[k]; g_rg_cc[0] = (char)('a' + k / 26); g_rg_cc[1] = (char)('a' + k % 26); g_rg_cc[2] = 0; } } }
    const int last = (int)(sizeof g_rg / sizeof *g_rg) - 1; g_region = &g_rg[last]; for (int i = 0; i < last && g_rg_cc[0]; i++) if (ci_has_cc(g_rg[i].cc, g_rg_cc)) g_region = &g_rg[i];
}
