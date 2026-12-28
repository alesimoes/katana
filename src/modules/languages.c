/* ---------- modulo languages: guias por linguagem e a verificacao do arquivo gravado (docs/languages.md) ---------- */
#include "tools/langguide.c"             /* LanguageGuide: guias por linguagem, cartao no pedido e no primeiro Write/Edit */
#include "tools/langcheck.c"             /* compila ou analisa o arquivo depois de Write e Edit */

/* teste: as notas de linguagem que cada pedido receberia, na mesma conversa */
static int langcard_cmd(int argc, char **argv) {
    static char lc[1400];
    for (int i = 0; i < argc; i++) printf("%s\n", lg_request(argv[i], lc, sizeof lc) ? lc : "(none)");
    return 0;
}
/* o cartao volta a poder sair quando o contexto e compactado; o que foi visto por arquivo so se perde na conversa nova */
static void mod_languages_reset(int why) { lg_reset(); if (why == MODR_NEW) lc_reset(); }
static void mod_languages_close(void) { lg_reset(); lc_reset(); }
static const CtTool MOD_LANGUAGES_TOOLS[] = {
    {"LanguageGuide", ct_languageguide, 1, CT_LANGGUIDE_DESC, CT_LANGGUIDE_PROPS, CT_LANGGUIDE_REQ},
};
static const ModCmd MOD_LANGUAGES_CMDS[] = {
    {"langcard", langcard_cmd, NULL},
};
static const Module MOD_languages = {
    .name = "languages",
    .desc = "guides for 14 programming languages, and a compile or lint check after each Write and Edit",
    MOD_LIST(tools, MOD_LANGUAGES_TOOLS),
    MOD_LIST(cmds, MOD_LANGUAGES_CMDS),
    .data = "data/coder/lang",
    .request = lg_request,
    .before_write = lc_before,
    .after_write = lg_after_write,
    .reset = mod_languages_reset,
    .close = mod_languages_close,
};
