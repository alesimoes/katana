/* programa de teste isolado do modulo de ver do estudio: sh tools/viewtest/build.sh */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "json.inc"
#include "studio/view/all.c"
static int one(const char *spec, const char *out, int quiet) {
    StAsk a = {0}; StGot g; a.id = "t"; a.spec = spec; a.out = out; struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
    const int ok = view_make(&a, &g); clock_gettime(CLOCK_MONOTONIC, &t1);
    if (!quiet) { if (ok) printf("ok: %s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next); fprintf(stderr, "%.2f s\n", (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9); }
    return ok;
}
int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "fuzz")) {      /* estraga bytes de um GLB: nao pode cair nem travar */
        size_t n; uint8_t *b = vw_slurp(argv[2], &n), *c; if (!b) return 1;
        c = malloc(n); uint64_t s = 1; int ok = 0; const int N = atoi(argv[3]); const char *P = "tools/viewtest/fuzz.glb"; const size_t jn = 20 + im_le32(b + 12);
        for (int i = 0; i < N; i++) {
            memcpy(c, b, n); size_t m = n;
            for (int k = 0; k < 1 + i % 8; k++) { s = s * 6364136223846793005ull + 1442695040888963407ull; size_t at = (s >> 20) % (i % 3 ? jn : n); if (i % 2) { while (at < jn && !isdigit(b[at])) at++; if (at >= jn) continue; }      /* impar: so troca um algarismo do JSON por outro */
                c[at] = i % 2 ? (uint8_t)('0' + (s >> 58) % 10) : (uint8_t)(s >> 50); }
            if (i % 11 == 0) m = (s >> 13) % n;
            vw_save(P, c, m); ok += one("{\"kind\":\"animation\",\"glb\":\"tools/viewtest/fuzz.glb\",\"frames\":2,\"tile\":96}", "tools/viewtest/fuzz.png", 1);
            ok += one("{\"kind\":\"sheet\",\"glb\":\"tools/viewtest/fuzz.glb\",\"views\":[\"front\",[30,20]],\"tile\":96,\"bones\":true}", "tools/viewtest/fuzz.png", 1);
        }
        printf("fuzz: %d files, %d of %d pictures made, no crash\n", N, ok, 2 * N); remove(P); remove("tools/viewtest/fuzz.png"); return 0;
    }
    if (argc != 3) { fprintf(stderr, "viewtest <spec JSON> <out> | viewtest fuzz <glb> <n>\n"); return 2; }
    return !one(argv[1], argv[2], 0);
}
