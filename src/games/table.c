/* ---------- games/table.c: katana game poker, a mesa de poker contra bots (embutida, data/game/poker): grava e abre no navegador ----------
 * Incluido por src/modules/pokertable.c, depois de app/game.c (usa gm_b64, gm_url e GameFile). Fora do Linux o katana game nao existe. */
#ifndef _WIN32
#if __has_include("games/table_files.inc")
#include "games/table_files.inc"
#define GAME_HAVE_TABLE
#endif
#ifndef GAME_HAVE_TABLE
static const GameFile GAME_POKER[] = { {0, 0} };
#endif

/* a mesa de poker: jogo pronto, so contra os bots dela. Na pasta padrao os arquivos sao regravados a cada vez; numa pasta dada, nunca */
static int gm_poker(int argc, char **argv) {
    const char *dir = NULL; int show = 1; char h[1000], base[4200], p[4500], abs[4200], url[6100];
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--no-open")) show = 0;
        else if (argv[i][0] == '-' || dir) { fprintf(stderr, "usage: katana game poker [<folder>] [--no-open]\n"); return 2; }
        else dir = argv[i];
    }
    if (!GAME_POKER[0].path) { fprintf(stderr, "error: this build has no game files (build with build.sh)\n"); return 3; }
    if (dir) snprintf(base, sizeof base, "%s", dir); else { agent_home(h, sizeof h); snprintf(base, sizeof base, "%s/.katana/games/poker", h); }
    if (dir) for (int i = 0; GAME_POKER[i].path; i++) { snprintf(p, sizeof p, "%s/%s", base, GAME_POKER[i].path); if (access(p, F_OK) == 0) { fprintf(stderr, "error: %s already exists; give an empty folder\n", p); return 1; } }
    for (int i = 0; GAME_POKER[i].path; i++) {
        char *t = (char *)gm_b64(GAME_POKER[i].b64, NULL); snprintf(p, sizeof p, "%s/%s", base, GAME_POKER[i].path);
        const int ok = ex_write(p, t, 0); free(t);
        if (!ok) { fprintf(stderr, "error: cannot write %s\n", p); return 1; }
    }
    if (!realpath(base, abs)) { fprintf(stderr, "error: cannot open %s\n", base); return 1; }
    snprintf(p, sizeof p, "%s/index.html", abs); gm_url(p, url, sizeof url);
    printf("game poker: %s\n", url); fflush(stdout);
    if (show) {
        if (!mcp_which("xdg-open")) { printf("open this address in a browser (no xdg-open here)\n"); return 0; }
        const pid_t c = fork();
        if (c == 0) { const int n = open("/dev/null", O_RDWR); setsid(); if (n >= 0) { dup2(n, 0); dup2(n, 1); dup2(n, 2); } execlp("xdg-open", "xdg-open", url, (char *)NULL); _exit(127); }
        if (c < 0) printf("open this address in a browser\n");
    }
    return 0;
}
#else
static int gm_poker(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana game poker: only on Linux\n"); return 2; }
#endif
