/* ---------- studio/compare.c: duas tecnicas, a mesma camera e a mesma luz, contra uma imagem de referencia (docs/studio/representation.md) ----------
 * Cada lado e o nome de uma tecnica (desenhada agora) ou uma imagem ja feita. Duas medidas: SSIM da luminancia em blocos de 8x8 e RMSE da cor.
 * Mais perto da referencia = SSIM maior; se o RMSE discorda, o texto diz. A palavra final sobre aparencia e do dono: a folha lado a lado fica gravada. */
static int cmp_open(const char *p, Img *im) {
    size_t n; char *f = stu_slurp(p, &n), er[200] = ""; if (!f) { fprintf(stderr, "error: cannot read the picture %s\n", p); return 0; }
    const int ok = img_decode((const uint8_t *)f, n, im, 0, er, sizeof er); free(f); if (!ok) fprintf(stderr, "error: %s is not a picture that can be read: %s\n", p, er); return ok;
}
static double cmp_y(const uint8_t *p) { return .2126 * p[0] + .7152 * p[1] + .0722 * p[2]; }
static void cmp_score(const Img *r, const Img *x, double *ssim, double *rmse) {
    double e = 0, S = 0; long nb = 0; const size_t N = (size_t)r->w * r->h * 3; for (size_t i = 0; i < N; i++) { const double d = (double)r->rgb[i] - x->rgb[i]; e += d * d; }
    for (int y = 0; y + 8 <= r->h; y += 4) for (int u = 0; u + 8 <= r->w; u += 4) {
        double a = 0, b = 0, aa = 0, bb = 0, ab = 0; for (int q = 0; q < 64; q++) { const size_t o = ((size_t)(y + q / 8) * r->w + u + q % 8) * 3; const double p = cmp_y(r->rgb + o), k = cmp_y(x->rgb + o); a += p; b += k; aa += p * p; bb += k * k; ab += p * k; }
        a /= 64; b /= 64; aa = aa / 64 - a * a; bb = bb / 64 - b * b; ab = ab / 64 - a * b; S += (2 * a * b + 6.5025) * (2 * ab + 58.5225) / ((a * a + b * b + 6.5025) * (aa + bb + 58.5225)); nb++;
    }
    *ssim = nb ? S / nb : 0; *rmse = sqrt(e / (double)N);
}
static int stu_compare_cmd(int argc, char **argv) {      /* um argumento: o pedido em JSON ou @arquivo */
    char *own = NULL, er[200] = ""; const char *t = argc ? argv[0] : ""; size_t n = strlen(t); if (*t == '@') t = own = stu_slurp(t + 1, &n);
    StJ *j = t ? sj_parse(t, n, er, sizeof er) : NULL; Img im[3]; memset(im, 0, sizeof im); int rc = 1; double ss[2], rm[2]; char pic[2][4400]; const char *nm[2] = {NULL, NULL}, *side[2];
    if (!j || j->t != SJ_OBJ) { fprintf(stderr, "usage: katana studio compare '{\"reference\":\"ref.png\",\"a\":\"clusters\",\"b\":\"curves\",\"file\":\"hero.glb\",\"part\":\"hair\",\"camera\":[30,10],\"out\":\"compare\"}'\n%s%s\n", er[0] ? "error: " : "", er); rc = 2; goto end; }
    const char *ref = sj_s(j, "reference", ""), *file = sj_s(j, "file", ""), *part = sj_s(j, "part", ""), *out = sj_s(j, "out", ""), *light = sj_s(j, "light", ""); side[0] = sj_s(j, "a", ""); side[1] = sj_s(j, "b", "");
    if (!ref[0] || !side[0][0] || !side[1][0] || !out[0]) { fprintf(stderr, "error: reference, a, b and out are needed\nnext: reference is a picture; a and b are techniques or pictures; out is a folder\n"); goto end; }
    if (!cmp_open(ref, &im[0])) goto end;
    const StJ *cam = sj_get(j, "camera"); if (cam && !(cam->t == SJ_ARR && sj_len(cam) == 2 && sj_at(cam, 0)->t == SJ_NUM && sj_at(cam, 1)->t == SJ_NUM)) { fprintf(stderr, "error: camera is [yaw, pitch] in degrees\nnext: \"camera\": [30, 10]\n"); goto end; }
    { char d[4400]; snprintf(d, sizeof d, "%.4200s/x", out); mkdir_parents(d); }
    for (int k = 0; k < 2; k++) {
        nm[k] = stu_techname(side[k]); snprintf(pic[k], sizeof pic[k], "%.4000s", side[k]);
        if (nm[k]) {
            if (!file[0]) { fprintf(stderr, "error: file (the .glb) is needed to draw %s\n", nm[k]); goto end; }
            const StTech *x = stu_tech(nm[k]); StMake draw = x ? x->draw : NULL; const char *kind = nm[k]; StB sp = {0}; int plain = 0;
            if (!draw && !strcmp(nm[k], "clusters")) { const StMaker *v = stu_maker("sheet"); draw = v ? v->fn : NULL; kind = "sheet"; plain = 1; }      /* sem o renderizador, a previa da CPU desenha os triangulos */
            if (!draw) { fprintf(stderr, "not available: nothing in this katana draws %s yet. Nothing was compared.\nnext: make that picture elsewhere, with the camera and light of the reference, and give its path in \"%s\"\n", nm[k], k ? "b" : "a"); goto end; }
            if (plain && light[0]) { fprintf(stderr, "not available: the preview that draws clusters has one fixed light\nnext: leave light out\n"); goto end; }
            if (plain && (im[0].w != im[0].h || im[0].w < 96 || im[0].w > 1024)) { fprintf(stderr, "error: the preview draws square pictures of 96 to 1024 pixels and the reference has %dx%d\nnext: crop the reference to a square\n", im[0].w, im[0].h); goto end; }
            snprintf(pic[k], sizeof pic[k], "%.4000s/%c_%s.png", out, "ab"[k], nm[k]);
            sb_s(&sp, "{\"file\":"); sj_quote(&sp, file); sb_s(&sp, ",\"glb\":"); sj_quote(&sp, file); if (part[0]) { sb_s(&sp, ",\"part\":"); sj_quote(&sp, part); } if (light[0]) { sb_s(&sp, ",\"light\":"); sj_quote(&sp, light); }
            const double yaw = cam ? sj_at(cam, 0)->n : 0, pit = cam ? sj_at(cam, 1)->n : 0; sb_f(&sp, ",\"technique\":\"%s\",\"camera\":[%.10g,%.10g],\"width\":%d,\"height\":%d", nm[k], yaw, pit, im[0].w, im[0].h); if (plain) sb_f(&sp, ",\"views\":[[%.10g,%.10g]],\"plain\":true,\"tile\":%d", yaw, pit, im[0].w); sb_s(&sp, "}");
            const StAsk a = {"compare", kind, sp.p, pic[k], {0, 0, 0}, 1, 0}; StGot g = {"", "", ""}; const int ok = draw(&a, &g); free(sp.p); if (!ok) { fprintf(stderr, "error: %s: %s\n", nm[k], g.error); if (g.next[0]) fprintf(stderr, "next: %s\n", g.next); goto end; }
        } else if (!strchr(side[k], '.')) { fprintf(stderr, "error: \"%.60s\" is not a technique or a picture\nnext: use one of:", side[k]); for (int q = 0; q < ST_NTECH; q++) fprintf(stderr, " %s", ST_TECHS[q].name); fprintf(stderr, ", or the path of a .png or .jpg\n"); goto end; }
        if (!cmp_open(pic[k], &im[k + 1])) goto end;
        if (im[k + 1].w != im[0].w || im[k + 1].h != im[0].h) { fprintf(stderr, "error: %s has %dx%d pixels and the reference %dx%d\nnext: use pictures of the same size and framing\n", pic[k], im[k + 1].w, im[k + 1].h, im[0].w, im[0].h); goto end; }
        cmp_score(&im[0], &im[k + 1], &ss[k], &rm[k]);
    }
    {
        const int W = im[0].w, H = im[0].h; uint8_t *px = malloc((size_t)W * 3 * H * 4); char p[4400]; if (!px) goto end;
        for (int k = 0; k < 3; k++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint8_t *o = px + ((size_t)y * W * 3 + k * W + x) * 4; memcpy(o, im[k].rgb + ((size_t)y * W + x) * 3, 3); o[3] = 255; }
        snprintf(p, sizeof p, "%.4000s/compare.png", out); const int ok = rgba_png_write(p, px, W * 3, H); free(px); if (!ok) { fprintf(stderr, "error: cannot write %s\n", p); goto end; }
        for (int k = 0; k < 2; k++) printf("%c = %s: similarity %.4f (1 is equal), color error %.2f of 255\n", "ab"[k], side[k], ss[k], rm[k]);
        const double d = ss[0] - ss[1]; if (!nm[0] || !nm[1]) printf("note: a picture that was not drawn here may have another camera or light; that is not checked\n");
        if (fabs(d) < .002) printf("result: no visible difference by these measures\n");
        else { const int w = d < 0; printf("result: %c (%s) is closer to the reference%s\n", "ab"[w], side[w], (rm[w] > rm[!w]) ? " in structure, but the other is closer in color" : ""); }
        printf("picture: %s (reference, a, b)\nstudio compare: ok\nnext: look at the picture; the user decides. Keep the choice with StudioParts(op=\"set\", technique=...)\n", p); rc = 0;
    }
end:
    for (int k = 0; k < 3; k++) { free(im[k].rgb); free(im[k].alpha); }
    free(own); sj_free(j); return rc;
}
