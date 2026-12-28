/* ---------- studio/gpu/tech.c: o cabelo no encaixe studio.tech (ferramenta StudioHair) ----------
 * {"file": personagem .glb, "style": em palavras, "color": em palavras} -> ask->out (.kgroom) e o retrato <out>.png */
static int sg_tech_hair(const StAsk *ask, StGot *got) {
    static const char *const COL[][3] = {{"blond", ".25", ".35"}, {"loir", ".25", ".35"}, {"red", ".6", "2.2"}, {"ruiv", ".6", "2.2"}, {"gray", ".12", ".05"}, {"grey", ".12", ".05"}, {"white", ".12", ".05"}, {"grisalh", ".12", ".05"}, {"brown", "1.1", ".5"}, {"castanh", "1.1", ".5"}, {"black", "6", ".2"}, {"pret", "6", ".2"}};
    memset(got, 0, sizeof *got); char er[120]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); char w[400] = "", png[1600]; const char *file = sj_s(j, "file", ""), *st = NULL; const char *a[24]; int n = 0, ok = 0; const size_t L = strlen(ask->out);
    snprintf(w, sizeof w, "%.180s %.180s", sj_s(j, "style", ""), sj_s(j, "color", "")); for (char *c = w; *c; c++) *c = (char)tolower((unsigned char)*c);
    if (L < 8 || strcmp(ask->out + L - 7, ".kgroom") || L > 1500) { snprintf(got->error, sizeof got->error, "out must be a file ending in .kgroom"); snprintf(got->next, sizeof got->next, "out=\"parts/hero.kgroom\""); goto end; }
    if (!file[0]) { snprintf(got->error, sizeof got->error, "file is missing"); snprintf(got->next, sizeof got->next, "file=\"parts/hero/hero.glb\", a person with a skeleton"); goto end; }
    for (int i = 0; i < SG_NSTYLE && !st; i++) if (strstr(w, SG_STYLE[i].name)) st = SG_STYLE[i].name;
    if (!st) st = strstr(w, "short") || strstr(w, "curto") ? "crop" : strstr(w, "cach") ? "curly" : strstr(w, "liso") ? "straight" : strstr(w, "crespo") || strstr(w, "afro") ? "coily" : "wavy";
    snprintf(png, sizeof png, "%.*s.png", (int)(L - 7), ask->out); a[n++] = "--glb"; a[n++] = file; a[n++] = "--style"; a[n++] = st; a[n++] = "--save-groom"; a[n++] = ask->out; a[n++] = "--out"; a[n++] = png; a[n++] = "--az"; a[n++] = "24"; a[n++] = "--card"; a[n++] = "2";
    for (size_t i = 0; i < sizeof COL / sizeof *COL; i++) if (strstr(w, COL[i][0])) { a[n++] = "--eu"; a[n++] = COL[i][1]; a[n++] = "--ph"; a[n++] = COL[i][2]; break; }
    ok = sg_main(n, (char **)a) == 0; if (ok) snprintf(got->note, sizeof got->note, "%s hair in curves; styles: straight wavy curly coily back crop fade buzz. Portrait: %.100s", st, png); else { snprintf(got->error, sizeof got->error, "the hair was not made (the line above says why)"); snprintf(got->next, sizeof got->next, "give a person .glb with a skeleton that has a head joint"); }
end:
    sj_free(j); return ok;
}
