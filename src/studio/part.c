/* ---------- studio/part.c: uma peca, som ou imagem avulsa, fora de um jogo ---------- */
/* os campos do pedido que nenhum leitor achou; so os de fora: dentro deles ha nomes dados pelo usuario */
static void stu_unread(const StJ *o, StB *out) { for (const StJ *c = o->kid; c; c = c->next) if (!asked_was(c->k)) sb_f(out, "%s%.60s", out->n ? ", " : "", c->k); }
/* katana studio part <kind> <arquivo> [json | @arquivo]: uma peca so, pela parte que faz o tipo, conferida */
static int stu_part_cmd(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: katana studio part <kind> <file> [JSON | @file]\n"); return 2; }
    const char *kind = argv[0], *dst = argv[1], *js = argc > 2 ? argv[2] : "{}"; char *own = NULL, er[200] = ""; size_t n = strlen(js);
    if (*js == '@' && !(js = own = stu_slurp(js + 1, &n))) { fprintf(stderr, "error: cannot read %s\n", argv[2] + 1); return 2; }
    const StMaker *m = stu_maker(kind); const StTech *te = m ? NULL : stu_tech(kind); const StMake fn = m ? m->fn : te ? te->make : NULL; StJ *j = sj_parse(js, n, er, sizeof er); int rc = 1; char *b = NULL; StB sp = {0};
    if (!fn) {
        fprintf(stderr, "error: no part that is on makes \"%s\"\nkinds now:", kind); for (int i = 0; stu_part_at(i); i++) if (!stu_part_at(i)->test) fprintf(stderr, " %s", stu_part_at(i)->kinds);
        fprintf(stderr, "\nnext: use one of these kinds, or see `katana module list` for a part that is off\n"); goto end;
    }
    if (!j || j->t != SJ_OBJ) { fprintf(stderr, "error: the description is not a JSON object: %s\n", er); goto end; }
    sj_set(j, "kind", sj_str(kind)); sj_write(&sp, j, -1); mkdir_parents(dst);
    {
        const char *s = strrchr(dst, '/'); s = s ? s + 1 : dst; char id[60]; size_t k = 0; for (; *s && *s != '.' && k < 40; s++) id[k++] = isalnum((unsigned char)*s) ? (char)tolower((unsigned char)*s) : '_'; id[k] = 0;
        const double seed = sj_d(j, "seed", 1), mt = sj_d(j, "max_tris", 0); StAsk a = {id[0] ? id : "part", kind, sp.p, dst, {0, 0, 0}, seed >= 0 && seed < 1e15 ? (uint64_t)seed : 1, mt >= 1 && mt < 1e9 ? (long)mt : 0}; StGot g = {"", "", ""}; StGlb q; const char *bad = NULL;
        if (sj_get(j, "size") && !stu_vec3(sj_get(j, "size"), a.size)) { fprintf(stderr, "error: size must be 3 numbers in metres\nnext: set size to [1, 1, 1]\n"); goto end; }
        memset(g_asked, 0, sizeof g_asked); g_asked_on = 1; asked_got("kind"); asked_got("size"); asked_got("seed"); asked_got("max_tris"); asked_got("out"); asked_got("id"); asked_got("name"); const int made = fn(&a, &g); g_asked_on = 0;
        if (!made) { fprintf(stderr, "error: %s\n", g.error[0] ? g.error : "it could not be made"); if (g.next[0]) fprintf(stderr, "next: %s\n", g.next); goto end; }
        const size_t l = strlen(dst); b = stu_slurp(dst, &n); if (!b || !n) bad = "the maker wrote no file";
        else if (l > 4 && !strcmp(dst + l - 4, ".glb") && !stu_glb_check((const uint8_t *)b, n, 0, &q)) bad = q.err[0];
        else if (l > 4 && !strcmp(dst + l - 4, ".wav") && sj_d(j, "channels", 1) == 1) bad = stu_wav_check((const uint8_t *)b, n);
        if (bad) { fprintf(stderr, "error: %s was written but is not valid: %s\n", dst, bad); goto end; }
        printf("%s%s%s (%.1f KB)\n", g.note, g.note[0] ? "\n" : "", dst, (double)n / 1024); rc = 0; StB un = {0}; stu_unread(j, &un); if (un.n) printf("NOT DONE (tell the user): the kind %s has no field %s, so nothing was made of it\n", kind, un.p); free(un.p); printf("studio part: ok\n");
    }
end:
    free(own); free(b); free(sp.p); sj_free(j); return rc;
}
