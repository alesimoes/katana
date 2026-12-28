/* ---------- body/check_main.c: katana body check <arquivo> (docs/body/check.md) ---------- */
static int bck_order(const void *a, const void *b) { const BckFind *x = a, *y = b; return x->sev != y->sev ? x->sev - y->sev : x->has != y->has ? y->has - x->has : strcmp(x->code, y->code); }
static void bck_done(Bck *C) { if (C->topo) for (int i = 0; i < C->S.nm; i++) bck_untopo(&C->topo[i]); free(C->topo); free(C->f); free(C->body); free(C->cloth); free(C->solid); bck_untree(&C->T); bck_free(&C->S); }
/* roda todas as regras num GLB em memoria; 0 = nao deu para ler (C->S.err) */
static int bck_run(Bck *C, const uint8_t *b, size_t n, int species) {
    if (!bck_load_mem(b, n, &C->S)) return 0;
    bck_rig(&C->S, &C->R, species, C->path); bck_kinds(C); bck_size(C); bck_tree(&C->T, &C->S);
    bck_place(C); bck_ground(C); bck_skeleton(C); bck_proportions(C); bck_skin(C); bck_meshes(C); bck_loose(C); bck_legs(C);
    BckPt *pt; const int np = bck_samples(&C->S, C->body, 60000, &pt); bck_symmetry(C, pt, np); bck_crossing(C, pt, np); bck_clothes(C, pt, np); free(pt);
    if (C->S.skipped) bck_add(C, BF_NOTE, "file.skipped", NULL, "export only triangles, without compression", "%d part(s) could not be read (lines, points or an unsupported format)", C->S.skipped);
    if (C->S.lods) bck_add(C, BF_NOTE, "file.lods", NULL, "to check one of them, export it alone", "%d simplified version(s) (names with _lod1, _lod2...) were left out", C->S.lods);
    qsort(C->f, (size_t)C->nf, sizeof *C->f, bck_order);
    return 1;
}
static void bck_js(FILE *o, const char *s) { fputc('"', o); for (; *s; s++) { if (*s == '"' || *s == '\\') fprintf(o, "\\%c", *s); else if ((unsigned char)*s < 32) fprintf(o, "\\u%04x", *s); else fputc(*s, o); } fputc('"', o); }

/* roda um script do plugin do Blender (plugins/blender) com as opcoes em JSON e devolve o que ele escreveu (free); err preenchido = nao rodou ou falhou.
 * factory 0: com as extensoes do usuario */
static char *bck_blender(const char *script, const char *js, int factory, char *err, size_t ec) {
    err[0] = 0;
#ifdef _WIN32
    (void)script; (void)js; (void)factory; snprintf(err, ec, "on this system use the tools of the Blender plugin (plugins/blender) and give the .glb"); return NULL;
#else
    char dir[4096] = "", sc[4300] = ""; const char *bl = getenv("KATANA_BLENDER"); if (!bl || !*bl) bl = "blender";
    const char *pl = getenv("KATANA_PLUGINS"); exe_dir(dir, sizeof dir); const char *base[3] = { pl && *pl ? pl : "plugins", "plugins", dir };
    for (int i = 0; i < 3; i++) { snprintf(sc, sizeof sc, i == 2 ? "%s/plugins/blender/%s" : "%s/blender/%s", base[i], script); if (!access(sc, R_OK)) break; sc[0] = 0; }
    if (!sc[0]) { snprintf(err, ec, "the Blender plugin was not found (plugins/blender beside katana, or KATANA_PLUGINS=<folder>)"); return NULL; }
    char q1[8300], q2[8700], q3[17000]; if (!shq(bl, q1, sizeof q1) || !shq(sc, q2, sizeof q2) || !shq(js, q3, sizeof q3)) { snprintf(err, ec, "the request has characters that cannot be passed to Blender"); return NULL; }
    char *cmd = xalloc(36000, 1); snprintf(cmd, 36000, "nice -n 19 %s -b%s -t 4 --python-exit-code 1 --python %s -- %s 2>&1 </dev/null", q1, factory ? " --factory-startup" : "", q2, q3);
    int rc = 0; size_t n = 0; char *o = run_capture(cmd, 60000, &rc, &n); free(cmd);
    if (rc) { const char *e = o ? tail_lines(o, n, 6, 900) : ""; snprintf(err, ec, "Blender failed (set KATANA_BLENDER=/path/to/blender if it is not on PATH):\n%s", e); }
    return o;
#endif
}
/* .blend, .fbx e outros: bl_convert.py grava um GLB temporario */
static int bck_export(const char *in, char *out, size_t cap, char *err, size_t ec) {
    char full[4096];
#ifdef _WIN32
    snprintf(full, sizeof full, "%s", in);
#else
    if (!realpath(in, full)) { snprintf(err, ec, "cannot open %s", in); return 0; }
#endif
    const char *t = getenv("TMPDIR"); snprintf(out, cap, "%s/katana-check-%d.glb", t && *t ? t : "/tmp", (int)getpid());
    char *js = xalloc(strlen(full) * 2 + strlen(out) * 2 + 64, 1), *w = js; w += sprintf(w, "{\"file\":\""); for (const char *p = full; *p; p++) { if (*p == '"' || *p == '\\') *w++ = '\\'; *w++ = *p; } w += sprintf(w, "\",\"out\":\""); for (const char *p = out; *p; p++) { if (*p == '"' || *p == '\\') *w++ = '\\'; *w++ = *p; } sprintf(w, "\"}");
    fprintf(stderr, "converting with Blender: %s\n", in); free(bck_blender("bl_convert.py", js, 1, err, ec)); free(js);
    if (!err[0] && access(out, R_OK)) snprintf(err, ec, "Blender did not write the file"); return !err[0];
}
static void bck_usage(void) {
    fprintf(stderr, "usage: katana body check <model.glb|.blend|.fbx> [options]\n"
        "  --as human|dog|cat|horse|bird   what it should be (default: guessed from the names and the skeleton)\n"
        "  --body <object>                 the object that is the skin (default: by name, else the largest)\n"
        "  --stylized                      a cartoon on purpose: proportions become notes\n"
        "  --image <sheet.png>             where to save the picture (default: next to the model, <name>_check.png); --no-image\n"
        "  --json                          one JSON object instead of text\n"
        "exit code: 0 no errors, 1 errors found, 2 the file could not be read. Guide: docs/body/check.md\n");
}
static int bck_cli(int argc, char **argv) {
    const char *in = NULL, *img = NULL, *body = NULL; int sp = -1, st = 0, json = 0, noimg = 0;
    if (argc && !strcmp(argv[0], "--selftest")) return bck_selftest(argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL);
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--as") && v) { for (int k = 0; k < BS_N; k++) if (!strcmp(v, bck_species[k])) sp = k; if (sp < 0) { fprintf(stderr, "error: --as %s: use human, dog, cat, horse or bird\n", v); return 2; } i++; }
        else if (!strcmp(a, "--body") && v) { body = v; i++; } else if (!strcmp(a, "--image") && v) { img = v; i++; }
        else if (!strcmp(a, "--stylized")) st = 1; else if (!strcmp(a, "--json")) json = 1; else if (!strcmp(a, "--no-image")) noimg = 1;
        else if (a[0] != '-' && !in) in = a; else { fprintf(stderr, "error: unexpected argument %s\n", a); bck_usage(); return 2; }
    }
    if (!in) { bck_usage(); return 2; }
    const char *ext = strrchr(in, '.'); char tmp[4200] = "", err[1400] = "", sheet[4300]; const char *file = in;
    if (!ext || strcasecmp(ext, ".glb")) { if (!bck_export(in, tmp, sizeof tmp, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 2; } file = tmp; }
    int64_t n = 0; const uint8_t *b = map_file(file, &n); if (tmp[0]) remove(tmp);
    if (!b) { fprintf(stderr, "error: cannot open %s\n", in); return 2; }
    Bck C; memset(&C, 0, sizeof C); C.path = in; C.stylized = st; C.bodyname = body;
    if (!bck_run(&C, b, (size_t)n, sp)) { if (json) { printf("{\"ok\":false,\"error\":"); bck_js(stdout, C.S.err); printf("}\n"); } else fprintf(stderr, "error: %s: %s\n", in, C.S.err); bck_done(&C); return 2; }
    int cnt[3] = { 0 }; long tris = 0; for (int i = 0; i < C.nf; i++) cnt[C.f[i].sev]++;
    for (int i = 0; i < C.S.nm; i++) tris += C.S.m[i].nt;
    char leg[700] = ""; if (!noimg) { if (img) snprintf(sheet, sizeof sheet, "%s", img); else snprintf(sheet, sizeof sheet, "%.*s_check.png", (int)(ext ? ext - in : (long)strlen(in)), in); if (!bck_sheet(&C, sheet, leg, sizeof leg)) { fprintf(stderr, "error: cannot write the picture %s (use --image <path>)\n", sheet); noimg = 1; } }
    static const char *const sv[3] = { "ERROR", "WARN ", "NOTE " }, *const sj[3] = { "error", "warning", "note" };
    if (json) {
        printf("{\"ok\":%s,\"file\":", cnt[0] ? "false" : "true"); bck_js(stdout, in); printf(",\"species\":\"%s\",\"height\":%.4f,\"triangles\":%ld,\"bones\":%d,\"bones_known\":%d,\"image\":", bck_species[C.R.sp], C.H, tris, C.S.njoint, C.R.known); if (noimg) printf("null"); else bck_js(stdout, sheet);
        printf(",\"findings\":["); for (int i = 0; i < C.nf; i++) { const BckFind *f = &C.f[i]; printf("%s{\"n\":%d,\"level\":\"%s\",\"code\":\"%s\",\"problem\":", i ? "," : "", i + 1, sj[f->sev], f->code); bck_js(stdout, f->msg); printf(",\"fix\":"); bck_js(stdout, f->fix); if (f->has) printf(",\"blender_position\":[%.4f,%.4f,%.4f]", f->p[0], -f->p[2], f->p[1]); printf("}"); } printf("]}\n");
    } else {
        printf("%s: %s%s, %.2f m tall%s, %d object(s), %ld triangles, %d bones (%d recognised), %d animation(s)\n", in, bck_species[C.R.sp], sp < 0 ? " (guessed; --as to change)" : "", C.H, C.stylized ? ", stylized" : "", C.S.nm, tris, C.S.njoint, C.R.known, C.S.nanim);
        for (int i = 0; i < C.nf; i++) { const BckFind *f = &C.f[i]; printf("%2d %s %s: %s", i + 1, sv[f->sev], f->code, f->msg); if (f->has) printf(" [Blender x=%.3f y=%.3f z=%.3f]", f->p[0], -f->p[2] + 0.0, f->p[1]); printf("\n     fix: %s\n", f->fix); }
        if (!noimg) printf("picture: %s\n     %s\n", sheet, leg);
        printf("result: %s, %d error(s), %d warning(s), %d note(s)\n", cnt[0] ? "NOT READY" : cnt[1] ? "usable, look at the warnings" : "OK", cnt[0], cnt[1], cnt[2]);
    }
    bck_done(&C); return cnt[0] ? 1 : 0;
}
static int body_check_main(int argc, char **argv) { return bck_cli(argc, argv); }
/* para o estudio (docs/studio/architecture.md): confere uma peca ja gravada; devolve o numero de erros (-1 = nao leu) e escreve o primeiro problema e o conserto */
static int body_check_file(const char *path, const char *species, int stylized, char *msg, size_t mc, char *fix, size_t fc) {
    int sp = -1, e = 0; for (int k = 0; species && k < BS_N; k++) if (!strcmp(species, bck_species[k])) sp = k;
    int64_t n = 0; const uint8_t *b = map_file(path, &n); Bck C; memset(&C, 0, sizeof C); C.path = path; C.stylized = stylized; if (mc) msg[0] = 0; if (fc) fix[0] = 0;
    if (!b || !bck_run(&C, b, (size_t)n, sp)) { snprintf(msg, mc, "%s", b ? C.S.err : "cannot open the file"); snprintf(fix, fc, "write the file again"); bck_done(&C); return -1; }
    for (int i = 0; i < C.nf; i++) e += C.f[i].sev == BF_ERROR;
    if (C.nf && C.f[0].sev != BF_NOTE) { snprintf(msg, mc, "%s: %s", C.f[0].code, C.f[0].msg); snprintf(fix, fc, "%s", C.f[0].fix); }
    bck_done(&C); return e;
}
#define ST_CHECK_BODY body_check_file
