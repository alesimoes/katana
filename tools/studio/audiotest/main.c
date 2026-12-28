/* teste isolado do som do estudio: tools/studio/audiotest/build.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../../../src/studio/audio/all.c"

static int g_n, g_bad;
static void ok(int c, const char *f, ...) { char m[400]; va_list a; va_start(a, f); vsnprintf(m, sizeof m, f, a); va_end(a); g_n++; if (!c) { g_bad++; printf("FAIL %s\n", m); } else if (getenv("V")) printf("ok   %s\n", m); }
static int make(const char *out, const char *js, uint64_t seed, StGot *g) {
    char kind[40] = ""; const char *k = strstr(js, "\"kind\":\""); if (k) sscanf(k + 8, "%39[^\"]", kind);
    StAsk a = {"t", kind, js, out, {0}, seed, 0}; return snd_make(&a, g);
}
static uint64_t sum(const char *p) { FILE *f = fopen(p, "rb"); uint64_t h = 1469598103934665603ull; int c; if (!f) return 0; while ((c = fgetc(f)) != EOF) h = (h ^ (uint64_t)c) * 1099511628211ull; fclose(f); return h; }
static char T[300];
/* faz, confere e devolve o som lido do arquivo (memoria do modulo: soltar com snd_drop_all) */
static SndBuf get(const char *js, double lo, double hi, int loop) {
    StGot g; char why[200]; SndBuf b = {0}; if (!make(T, js, 7, &g)) { ok(0, "%s: %s | %s", js, g.error, g.next); return b; }
    b = snd_wav_read(T); const SndStat s = snd_stat(&b); const int j = snd_judge(&b, &s, why, sizeof why);
    ok(j, "%s: %s (%s)", js, why, g.note); ok(s.sec >= lo && s.sec <= hi, "%s: %.2f s, wanted %g to %g", js, s.sec, lo, hi); ok(b.loop == loop, "%s: loop %d", js, b.loop); return b;
}
static double band_peak(const SndBuf *b, double lo, double hi) {      /* frequencia mais forte da faixa */
    const int m = 32768; double *p = snd_spectrum(b, m), best = 0; int bi = 0; for (int i = 1; i < m / 2; i++) { const double f = (double)i * b->rate / m; if (f >= lo && f <= hi && p[i] > best) { best = p[i]; bi = i; } } snd_drop(p); return (double)bi * b->rate / m;
}
static double centroid(const SndBuf *b) { const int m = 4096; double *p = snd_spectrum(b, m), s = 0, w = 0; for (int i = 1; i < m / 2; i++) { s += p[i]; w += p[i] * i; } snd_drop(p); return w / s * b->rate / m; }
static double rms(const SndBuf *b, int c, int a, int z) { double s = 0; for (int i = a; i < z; i++) s += pow(b->d[(size_t)i * b->ch + c], 2); return sqrt(s / (z - a)); }
static double cent(const char *js) { StGot g; if (!make(T, js, 3, &g)) return -1; SndBuf b = snd_wav_read(T); const double c = centroid(&b); snd_drop_all(); return c; }

static const struct { const char *kind, *list; double lo, hi; int loop; } K[] = {
    {"sound_step", SND_STEP_TYPES, .05, 1.2, 0}, {"sound_hit", SND_HIT_TYPES, .02, 3, 0}, {"sound_fx", SND_FX_TYPES, .1, 8, 0}, {"sound_ui", SND_UI_TYPES, .01, 2, 0}, {"sound_animal", SND_ANIMAL_TYPES, .1, 6, 0},
    {"sound_engine", SND_ENGINE_TYPES, 2.9, 3.5, 1}, {"sound_ambience", SND_AMB_TYPES, 14, 14.01, 1}, {"music", SND_MOODS, 8, 40, 1}};
static int each(int (*fn)(int k, const char *type, const char *js)) {
    int r = 0; for (int k = 0; k < 8; k++) for (const char *p = K[k].list; *p;) { char t[40], js[200]; const size_t n = strcspn(p, "|"); snprintf(t, sizeof t, "%.*s", (int)n, p); snprintf(js, sizeof js, "{\"kind\":\"%s\",\"type\":\"%s\"}", K[k].kind, t); r += fn(k, t, js); p += n + (p[n] == '|'); }
    return r;
}
static int t_one(int k, const char *t, const char *js) { (void)t; get(js, K[k].lo, K[k].hi, K[k].loop); snd_drop_all(); return 1; }
static const char *g_dir;
static int t_set(int k, const char *t, const char *js) { char p[600]; StGot g; snprintf(p, sizeof p, "%s/%s_%s.wav", g_dir, K[k].kind, t); if (make(p, js, 7, &g)) printf("%s: %s\n", p, g.note); else printf("error: %s\n", g.error); return 1; }

static void refuse(const char *js, const char *key) { StGot g; const int r = make(T, js, 1, &g); ok(!r && strstr(g.error, key) && g.next[0], "refuse %s -> %s | %s", js, g.error, g.next); }
static void tests(void) {
    StGot g; char why[200]; if (setjmp(g_snd.jb)) { printf("FAIL aborted: %s\n", g_snd.err); g_bad++; return; }
    /* os medidores contra valores conhecidos */
    SndBuf b = snd_new(5, 1); for (int i = 0; i < b.n; i++) b.d[i] = (float)sin(2 * SND_PI * 997 * i / SND_SR);
    ok(fabs(snd_lufs(&b) + 3.01) < .05, "997 Hz full scale is -3.01 LUFS: %.3f", snd_lufs(&b));
    for (int i = 0; i < b.n; i++) b.d[i] = (float)(.7071 * sin(2 * SND_PI * SND_SR / 4. * i / SND_SR + SND_PI / 4));
    ok(fabs(snd_todb(snd_truepeak(&b)) + 3.01) < .25 && snd_todb(snd_peak(&b)) < -5.9, "true peak between samples: %.2f, samples %.2f", snd_todb(snd_truepeak(&b)), snd_todb(snd_peak(&b)));
    /* os defeitos tem de ser vistos */
    for (int i = 0; i < b.n; i++) b.d[i] = (float)(.5 * sin(2 * SND_PI * 220.13 * i / SND_SR));
    b.loop = 1;
    { SndStat s = snd_stat(&b); ok(!snd_judge(&b, &s, why, sizeof why) && strstr(why, "clicks"), "cut loop is seen: %s", why); }
    for (int i = 0; i < b.n; i++) b.d[i] = (float)(.5 * sin(2 * SND_PI * 220. * i / SND_SR));
    { SndStat s = snd_stat(&b); ok(snd_judge(&b, &s, why, sizeof why), "whole loop passes: %s", why); }
    b.loop = 0; for (int i = 0; i < b.n; i++) b.d[i] = (float)snd_clamp(3 * b.d[i], -1, 1); { SndStat s = snd_stat(&b); ok(!snd_judge(&b, &s, why, sizeof why) && strstr(why, "clipped"), "clipping is seen: %s", why); }
    memset(b.d, 0, (size_t)b.n * 4); { SndStat s = snd_stat(&b); ok(!snd_judge(&b, &s, why, sizeof why) && strstr(why, "silent"), "silence is seen: %s", why); }
    /* limitador */
    { SndRng r = {5}; for (int i = 0; i < b.n; i++) b.d[i] = (float)(snd_w(&r) * (i % 20000 < 300 ? 4 : .3)); snd_limit(&b, -2); ok(snd_todb(snd_peak(&b)) <= -1.999, "limiter ceiling: %.3f", snd_todb(snd_peak(&b))); }
    snd_drop_all();
    /* tempo de reverberacao medido (integral de Schroeder, em volta de 500 Hz) contra o pedido */
    for (int m = 1; m <= 10; m++) {
        SndBuf im = snd_newn(400, 1); im.d[0] = 1; SndBuf w = snd_reverb(&im, m, 1); w.d[0] = 0; SndBq f = {0}; snd_bq_set(&f, SND_BP, SND_SR, 500, 1.4, 0); double *e = snd_alloc((size_t)w.n + 1, sizeof *e); int a = 0, z = 0;
        for (int i = 0; i < w.n; i++) { const double y = snd_bq(&f, w.d[i]); e[i] = y * y; } for (int i = w.n - 1; i >= 0; i--) e[i] += e[i + 1];
        for (int i = 0; i < w.n; i++) { const double d = 10 * log10(e[i] / e[0] + 1e-30); if (d > -5) a = i; if (d > -25) z = i; } const double rt = 3. * (z - a) / SND_SR; ok(fabs(rt / snd_rooms[m].rt - 1) < .3, "room %d: %.2f s, wanted %.2f", m, rt, snd_rooms[m].rt); snd_drop_all();
    }
    /* posicao: a direita de quem olha +Z e -X; o mais longe chega depois e mais fraco; quem se aproxima soa mais agudo */
    for (int side = -1; side <= 1; side += 2) {
        SndBuf s = snd_newn(2000, 1); SndRng r = {9}; for (int i = 0; i < 2000; i++) s.d[i] = (float)snd_w(&r); SndBuf o = snd_newn(6000, 2); const double ear[3] = {0}; SndPath p = {{3. * side, 0, 0}, {3. * side, 0, 0}, 0}; snd_place(&o, &s, 0, 1, ear, 0, &p, 0, o.n);
        const double l = rms(&o, 0, 0, 6000), ri = rms(&o, 1, 0, 6000); int fl = 0, fr = 0; while (fabs(o.d[2 * fl]) < 1e-3) fl++; while (fabs(o.d[2 * fr + 1]) < 1e-3) fr++;
        ok(side < 0 ? ri > 1.4 * l && fr < fl : l > 1.4 * ri && fl < fr, "side %d: left %.3f at %d, right %.3f at %d", side, l, fl, ri, fr); ok(abs(fl - fr) > 15 && abs(fl - fr) < 45, "ear delay %d samples", abs(fl - fr)); snd_drop_all();
    }
    { SndBuf s = snd_new(4, 1); for (int i = 0; i < s.n; i++) s.d[i] = (float)sin(2 * SND_PI * 1000 * i / SND_SR); SndBuf o = snd_new(4, 1); const double ear[3] = {0}; SndPath p = {{0, 0, 140}, {0, 0, 5}, 0}; snd_place(&o, &s, 0, 1, ear, 0, &p, 0, o.n); const double f = band_peak(&o, 500, 2000), v = 135 / 4., want = 1000 * (1 + v / 343); ok(fabs(f - want) < 6, "Doppler at %.1f m/s: %.1f Hz, wanted %.1f", v, f, want); snd_drop_all(); }
    /* todos os sons de todos os tipos */
    printf("%d variants\n", each(t_one));
    /* o que os numeros podem dizer sobre o carater */
    { const double gr = cent("{\"kind\":\"sound_step\",\"type\":\"gravel\"}"), le = cent("{\"kind\":\"sound_step\",\"type\":\"leaves\"}"), mu = cent("{\"kind\":\"sound_step\",\"type\":\"mud\"}"), ca = cent("{\"kind\":\"sound_step\",\"type\":\"carpet\"}"); ok(le > gr && gr > mu && mu > ca, "steps from bright to dull: leaves %.0f gravel %.0f mud %.0f carpet %.0f", le, gr, mu, ca); }
    { const double gl = cent("{\"kind\":\"sound_hit\",\"type\":\"glass\"}"), me = cent("{\"kind\":\"sound_hit\",\"type\":\"metal\"}"), wo = cent("{\"kind\":\"sound_hit\",\"type\":\"wood\"}"), fl = cent("{\"kind\":\"sound_hit\",\"type\":\"flesh\"}"); ok(gl > me && me > wo && wo > fl, "hits: glass %.0f metal %.0f wood %.0f flesh %.0f", gl, me, wo, fl); }
    for (int rpm = 1200; rpm <= 4800; rpm *= 2) { char js[120]; snprintf(js, sizeof js, "{\"kind\":\"sound_engine\",\"type\":\"car\",\"rpm\":%d}", rpm); b = get(js, 2.9, 3.6, 1); const double want = rpm / 60. * 2, f = band_peak(&b, want * .6, want * 1.4); ok(fabs(f - want) < 3, "%d rpm, 4 cylinders: %.1f Hz, wanted %.1f", rpm, f, want); snd_drop_all(); }
    /* musica: camadas alinhadas, soma sem estouro, notas dentro do tom */
    { SndSong s = snd_compose(0, 2, 0, 8, 1, 7); double e[12] = {0}, in = 0, all = 0; SndBuf m = snd_newn(s.n, 1); for (int l = 0; l < SND_NL; l++) { ok(s.l[l].n == s.n && s.n == s.bar * 8, "layer %d size", l); ok(rms(&s.l[l], 0, 0, s.n) > .003, "layer %d is not silent: %.4f", l, rms(&s.l[l], 0, 0, s.n)); for (int i = 0; i < s.n; i++) m.d[i] += s.l[l].d[i]; }
      ok(snd_todb(snd_truepeak(&m)) < -1.9, "sum of the layers: %.2f dBFS", snd_todb(snd_truepeak(&m))); const int M = 32768; double *p = snd_spectrum(&s.l[0], M); for (int i = 1; i < M / 2; i++) { const double f = (double)i * SND_SR / M; if (f < 120 || f > 900) continue; const double n = 69 + 12 * log2(f / 440), c = floor(n + .5); if (fabs(n - c) < .3) e[((int)c - 2) % 12] += p[i]; } for (int i = 0; i < 12; i++) { all += e[i]; if (strchr("\x01\x03\x04\x06\x08\x0a\x0b", i + 1)) in += e[i]; } ok(in / all > .85, "energy in D dorian: %.0f%%", 100 * in / all); snd_drop_all(); }
    /* os mesmos bytes; outra semente, outros bytes */
    { static const char *q[] = {"{\"kind\":\"sound_step\",\"type\":\"snow\"}", "{\"kind\":\"music\",\"mood\":\"combat\",\"bars\":4}", "{\"kind\":\"sound_ambience\",\"type\":\"forest\"}"}; for (int i = 0; i < 3; i++) { make(T, q[i], 1, &g); const uint64_t a = sum(T); make(T, q[i], 1, &g); const uint64_t c = sum(T); make(T, q[i], 2, &g); ok(a == c && a != sum(T), "same seed, same bytes: %s", q[i]); } }
    /* pedidos completos */
    get("{\"kind\":\"sound_hit\",\"material\":\"glass\",\"break\":1,\"room\":\"cathedral\"}", .5, 12, 0); snd_drop_all();
    get("{\"kind\":\"sound_step\",\"surface\":\"wet gravel\",\"distance\":60,\"muffled\":0.6,\"gain_db\":6}", .05, 1.5, 0); snd_drop_all();
    get("{\"kind\":\"sound_ambience\",\"place\":\"rain\",\"room\":\"cave\",\"channels\":2,\"intensity\":1,\"seconds\":6}", 6, 6.01, 1); snd_drop_all();
    get("{\"kind\":\"sound_animal\",\"type\":\"dog\",\"size_factor\":2,\"repeat\":4}", .5, 3, 0); snd_drop_all();
    get("{\"kind\":\"music\",\"mood\":\"boss\",\"layer\":\"intense\",\"bars\":4,\"channels\":2}", 5, 8, 1); snd_drop_all();
    get("{\"kind\":\"music\",\"mood\":\"explore\",\"layer\":\"stinger\"}", 1, 6, 0); snd_drop_all();
    get("{\"kind\":\"music\",\"mood\":\"explore\",\"bars\":4,\"curve\":[[0,0.1],[6,0.6],[12,1,\"combat\"],[20,0.2,\"calm\"]]}", 27.9, 28.1, 0); snd_drop_all();
    get("{\"kind\":\"tune\",\"bpm\":120,\"tracks\":{\"lead\":{\"instrument\":\"chip\",\"notes\":\"C5:.5 E5:.5 G5:1 r:1 [C5 E5]:1\"},\"beat\":{\"instrument\":\"drums\",\"notes\":\"kick:1 snare:1 kick:1 snare:1\"}}}", 1.99, 2.01, 1); snd_drop_all();
    get("{\"kind\":\"tune\",\"notes\":\"A4:1\",\"instrument\":\"piano\",\"loop\":false}", .5, 5, 0); snd_drop_all();
    static const char *const ins[] = {"pad", "strings", "pluck", "piano", "flute", "brass", "bell", "bass", "marimba", "chip", "organ"};
    for (int i = 0; i < 11; i++) { char js[200]; snprintf(js, sizeof js, "{\"kind\":\"tune\",\"loop\":false,\"notes\":\"A3:3\",\"instrument\":\"%s\"}", ins[i]); b = get(js, .3, 6, 0); const double f = band_peak(&b, 185, 262); ok(fabs(1200 * log2(f / 220)) < 14, "%s in tune: %.2f Hz, wanted 220", ins[i], f); snd_drop_all(); }
    get("{\"kind\":\"sound_scene\",\"seconds\":8,\"channels\":2,\"room\":\"cave\",\"sounds\":{\"steps\":{\"kind\":\"sound_step\",\"type\":\"gravel\",\"every\":0.5,\"pos\":[-4,0,2],\"to\":[4,0,2]},\"rain\":{\"kind\":\"sound_ambience\",\"type\":\"rain\",\"gain_db\":-12},\"car\":{\"kind\":\"sound_engine\",\"type\":\"car\",\"pos\":[-60,0,5],\"to\":[60,0,5]},\"m\":{\"kind\":\"music\",\"mood\":\"tension\",\"bars\":4,\"gain_db\":-6}}}", 7.9, 8.1, 0); snd_drop_all();
    /* recusas com a chave e a proxima acao */
    refuse("{\"kind\":\"sound_step\",\"type\":\"lava\"}", "type"); refuse("{\"kind\":\"sound_step\",\"weight\":900}", "weight"); refuse("{\"kind\":\"music\",\"mood\":3}", "mood"); refuse("{\"kind\":\"music\",\"key\":\"H\"}", "key"); refuse("{\"kind\":\"music\",\"bars\":32,\"bpm\":40}", "bars");
    refuse("{\"kind\":\"tune\"}", "tracks"); refuse("{\"kind\":\"tune\",\"notes\":\"C4:1 X9\"}", "X9"); refuse("{\"kind\":\"sound_scene\"}", "sounds"); refuse("{\"kind\":\"sound_fx\",", "JSON"); refuse("{\"kind\":\"music\",\"curve\":[[5,2]]}", "curve");
    { StAsk a = {"t", "sound_ui", "{}", "/nonexistent/x.wav", {0}, 1, 0}; ok(!snd_make(&a, &g) && g.next[0], "unwritable path: %s", g.error); }
    ok(!snd_check_file("/dev/null", why, sizeof why), "check of a file that is not WAV: %s", why); ok(!g_snd.mem && !g_snd.used, "all memory returned");
}
int main(int argc, char **argv) {
    StGot g; char why[200];
    if (argc > 3 && !strcmp(argv[1], "make")) { const int r = make(argv[2], argv[3], argc > 4 ? strtoull(argv[4], NULL, 10) : 1, &g); if (r) printf("%s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next); return !r; }
    if (argc > 2 && !strcmp(argv[1], "set")) { g_dir = argv[2]; mkdir(g_dir, 0755); each(t_set); return 0; }
    if (argc > 2 && !strcmp(argv[1], "check")) { const int r = snd_check_file(argv[2], why, sizeof why); printf("%s\n", r ? "ok" : why); return !r; }
    const char *d = getenv("TMPDIR"); snprintf(T, sizeof T, "%s/audiotest-%d.wav", d ? d : "/tmp", (int)getpid());
    tests(); remove(T); printf("audiotest: %d checks, %d failures\n", g_n, g_bad); return g_bad != 0;
}
