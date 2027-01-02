/* ---------- studio/object/cmd.c: katana studio make-object: de uma frase ao objeto pronto, e ao recurso de FiveM (docs/studio/make-object.md) ----------
 * Etapas, cada uma num processo proprio, uma por vez na memoria: imagem (render), forma e material (trellis), acabamento (studio finish), recurso
 * (studio ship). O que cada uma grava fica em <pasta>/work; o mesmo pedido, chamado de novo, segue da primeira que falta. */
typedef struct { const char *text, *look, *photo, *out, *name, *cls, *axis, *way; double size; long seed; int fivem, plan, rig; } ObOpt;
typedef struct { ObOpt o; ObAsk a; char dir[1200], name[24], cls[40], axis[10], key[1700]; double size, t0; int step, steps, said; double last; } ObJob;

static double ob_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static const char *ob_path(const ObJob *j, const char *f) { static char b[4][1400]; static int k; char *p = b[k = (k + 1) & 3]; snprintf(p, 1400, "%s/work/%s", j->dir, f); return p; }
static int ob_have(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode) && st.st_size > 0; }
__attribute__((format(printf, 2, 3))) static void ob_say(ObJob *j, const char *f, ...) {
    char t[700]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); printf("[%d/%d] %s\n", j->step, j->steps, t); fflush(stdout); j->last = ob_now();
}
static int ob_bad(const char *next, const char *f, ...) { char t[900]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); printf("error: %s\nnext: %s\n", t, next); fflush(stdout); return 0; }
/* roda o proprio binario; a saida inteira vai para work/<log>; see ve cada linha. Devolve o codigo de saida */
typedef void (*ObSee)(ObJob *j, const char *line);
static int ob_run(ObJob *j, const char *log, ObSee see, const char *const *a) {
    char self[1100]; StB c = {0}; int ok = 1; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) return -1; self[n] = 0;
    for (int i = -1; i < 0 || a[i]; i++) { const char *w = i < 0 ? self : a[i]; const size_t l = strlen(w) * 4 + 8; char *q = malloc(l); if (!q || !shq(w, q, l)) ok = 0; else sb_f(&c, "%s%s", c.n ? " " : "", q); free(q); }
    sb_s(&c, " 2>&1 </dev/null"); FILE *lg = ok ? fopen(ob_path(j, log), "w") : NULL; if (!lg) { free(c.p); return -1; } fflush(stdout);
    FILE *p = popen(c.p, "r");
    free(c.p); int rc = -1; char ln[2000]; if (p) { while (fgets(ln, sizeof ln, p)) { fputs(ln, lg); fflush(lg); if (see) see(j, ln); }
        rc = pclose(p); rc = WIFEXITED(rc) ? WEXITSTATUS(rc) : 128 + (WIFSIGNALED(rc) ? WTERMSIG(rc) : 0);
    }
    fclose(lg); return rc;
}
static void ob_tail(const ObJob *j, const char *log, int max) {      /* o fim do registro de quem falhou */
    size_t n; char *t = stu_slurp(ob_path(j, log), &n); if (!t) return; char *p = t + n; int k = 0; while (p > t && k <= max) if (*--p == '\n') k++; printf("%s%s", p + (*p == '\n'), n && t[n - 1] == '\n' ? "" : "\n"); printf("log: %s\n", ob_path(j, log)); free(t);
}
/* linhas do registro que comecam com pre */
static void ob_show(const ObJob *j, const char *log, const char *pre, int max) { size_t n; char *t = stu_slurp(ob_path(j, log), &n), *sv = NULL; if (t) for (char *l = strtok_r(t, "\n", &sv); l && max; l = strtok_r(NULL, "\n", &sv)) if (!strncmp(l, pre, strlen(pre))) { puts(l); max--; } free(t); }

/* ---- imagem de referencia ---- */
/* recorta o objeto do fundo liso e grava com transparencia. 1: serve; 0: why diz por que nao. own: foto do usuario, com menos exigencia */
static int ob_cut(const char *in, const char *out, int own, char *why, size_t cap) {
    RgbaImg im; memset(&im, 0, sizeof im); if (!rgba_load(in, &im)) { snprintf(why, cap, "the image cannot be read"); return 0; } const int w = im.w, h = im.h; const size_t N = (size_t)w * h; int alpha = 0, ok = 0; for (size_t i = 0; i < N && !alpha; i++) alpha = im.rgba[4 * i + 3] < 250;
    int *id = NULL; size_t *st = NULL; if (w < 128 || h < 128) { snprintf(why, cap, "the image is too small (%d x %d)", w, h); goto end; }
    const int mk = alpha ? 1 : ob_mask(im.rgba, w, h); if (!mk) { snprintf(why, cap, "the background is not of one color"); goto end; } if (mk == 2) { snprintf(why, cap, "the object blends with the background"); goto end; }
    /* pedacos: o maior e o objeto; farelo sai */
    id = xalloc(N, sizeof *id); st = xalloc(N, sizeof *st); size_t big = 0, second = 0, all = 0; int bi = 0, ni = 0;
    for (size_t s = 0; s < N; s++) {
        if (id[s] || im.rgba[4 * s + 3] < 128) continue; size_t top = 0, n = 0; id[s] = ++ni; st[top++] = s;
        while (top) { const size_t q = st[--top]; const int x = (int)(q % (size_t)w), y = (int)(q / (size_t)w); n++; const long D[4] = {x ? -1 : 0, x + 1 < w ? 1 : 0, y ? -w : 0, y + 1 < h ? w : 0}; for (int k = 0; k < 4; k++) { const size_t r = (size_t)((long)q + D[k]); if (!id[r] && im.rgba[4 * r + 3] >= 128) { id[r] = ni; st[top++] = r; } } }
        all += n; if (n > big) { second = big; big = n; bi = ni; } else if (n > second) second = n;
    }
    size_t edge = 0; for (int x = 0; x < w; x++) edge += (id[x] == bi) + (id[(size_t)(h - 1) * w + x] == bi); for (int y = 0; y < h; y++) edge += (id[(size_t)y * w] == bi) + (id[(size_t)y * w + w - 1] == bi);
    if (big < N / 100) snprintf(why, cap, "no object was found in the image"); else if (all > N * 88 / 100) snprintf(why, cap, "the object fills the whole image");
    else if (edge > (size_t)(w + h) / (own ? 12 : 100)) snprintf(why, cap, "the object is cut by the edge of the image"); else if (!own && second > big / 4) snprintf(why, cap, "there is more than one object in the image");
    else { for (size_t i = 0; i < N; i++) if (id[i] != bi && !own && im.rgba[4 * i + 3]) { const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w); int by = 0; for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) if (x + a >= 0 && x + a < w && y + b >= 0 && y + b < h) by |= id[(size_t)(y + b) * (size_t)w + (size_t)(x + a)] == bi; if (im.rgba[4 * i + 3] >= 128 || !by) im.rgba[4 * i + 3] = 0; } char tmp[1500]; snprintf(tmp, sizeof tmp, "%s.part", out); ok = rgba_png_write(tmp, im.rgba, w, h) && !rename(tmp, out); if (!ok) snprintf(why, cap, "%s cannot be written", out); }
end: free(id); free(st); free(im.rgba); return ok;
}
/* objeto claro pede fundo escuro: senao o recorte come o objeto */
static int ob_light(const char *en) { static const char *const L[] = {"white", "silver", "chrome", "beige", "toilet", "refrigerator", "washing", "sink", "ceramic mug", "bone", "bathtub", "milk", "plate", "skull", "aluminum"}; for (size_t i = 0; i < sizeof L / sizeof *L; i++) if (strstr(en, L[i])) return 1; return 0; }
/* o que o modelo de imagem erra quando so ouve o nome: a forma dita com palavras, e as duas cores nos seus lugares */
static const char *ob_form(const ObJob *j) {
    static char b[500]; const int shoe = !strcmp(j->cls, "shoe"), two = strstr(j->a.en, " and ") != NULL && strstr(j->a.en, " and ") < strstr(j->a.en, j->a.n ? j->a.n->en : " and "); if (j->o.look || j->o.photo) return "";
    snprintf(b, sizeof b, "%s%s", shoe ? " One shoe for one foot, seen from its outer side: a rounded toe at the front end, laces on top, one ankle opening and one heel at the back end." : "", two ? " Both colors are clearly visible: the first one on the main body, the second one on large parts, panels and trim." : ""); return b;
}
static int ob_picture(ObJob *j) {
    char ref[1400], cut[1400], why[200] = ""; snprintf(ref, sizeof ref, "%s", ob_path(j, "ref.png")); snprintf(cut, sizeof cut, "%s", ob_path(j, "cut.png")); if (ob_have(cut)) { ob_say(j, "picture: kept from the last time"); return 1; }
    if (j->o.photo && ob_cut(j->o.photo, cut, 1, why, sizeof why)) { ob_say(j, "picture: your photo, cut from its background"); return 1; }
    if (!render_have(1)) return j->o.photo ? ob_bad("give a photo on a plain background, or a PNG with a transparent background", "the photo cannot be used: %s", why) : ob_bad("give a photo of the object: photo=\"file.png\" (--photo file.png)", "the image model (FLUX.2 klein, models/flux2klein/gguf) is not on this machine, so there is no picture to start from");
    if (j->o.photo) ob_say(j, "picture: %s; the image model takes the object out of it (about a minute or more)", why); else ob_say(j, "picture: drawing \"%s\" (about a minute or more)", j->a.en);
    int dark = ob_light(j->a.en); char pr[1600];
    for (int t = 0; t < 4; t++) {
        snprintf(pr, sizeof pr, "%s %s.%s The whole object is visible and centered, with wide empty margin on every side, seen from a three-quarter view slightly above. It floats in front of a perfectly plain, uniform, solid %s background, with no floor, no shadow, no reflection, no text, no logo, no people and no other object. Flat shadowless even lighting, matte surfaces, no glare, no highlights, no reflections, sharp focus, realistic materials, high detail.",
            j->o.photo ? "Studio product photograph of only the object of the reference image, the same shape, colors and materials:" : "Studio product photograph of a single", j->a.en, ob_form(j), dark ? "dark neutral gray" : "light gray");
        if (j->o.rig) snprintf(pr, sizeof pr, "Full body character reference of %s. One single figure standing upright, seen exactly from the front, in a wide A-pose: both arms straight and stretched out to the sides and down at 45 degrees, with a wide band of background between each arm and the torso up to the armpit, hands open and empty with separated fingers, legs apart, the whole figure from head to feet visible with wide empty margin. Perfectly plain, uniform, solid %s background, no floor, no shadow, no text, no other object. Flat shadowless even lighting, matte surfaces, no glare, no highlights, no reflections, sharp focus, realistic materials, high detail.", j->a.en, dark ? "dark neutral gray" : "pure white");
        char sd[24], nw[1400]; snprintf(sd, sizeof sd, "%ld", j->o.seed + t * 101); snprintf(nw, sizeof nw, "%s", ob_path(j, "new.png")); remove(nw); const char *a[24] = {"render", "generate", "--engine", "flux", "--prompt", pr, "--size", "1024x1024", "--steps", "4", "--seed", sd, "--out", nw}; int n = 14; if (j->o.photo) { a[n++] = "--init"; a[n++] = j->o.photo; } a[n] = NULL;
        const int rc = ob_run(j, "picture.log", NULL, a); if (rc || !ob_have(nw)) { printf("error: the picture was not made (exit code %d)\n", rc); ob_tail(j, "picture.log", 4); return 0; }
        if (ob_cut(nw, cut, 0, why, sizeof why)) { rename(nw, ref); ob_say(j, "picture: ready, %s", ref); return 1; } if (strstr(why, "blends")) dark = !dark; if (t < 3) ob_say(j, "picture: %s; drawing another", why); rename(nw, ref);
    }
    return ob_bad("say the object in other words, or give a photo of it", "4 pictures were drawn and none can be used: %s (the last one is %s)", why, ref);
}
/* ---- trellis: as linhas "rede N" viram uma linha por minuto ---- */
static void ob_see3d(ObJob *j, const char *l) {
    static const char *const P[] = {"finding the volume", "shaping the surface", "coloring the material"}; int k; double s; const char *r = strstr(l, "rede ");
    if (r && sscanf(r, "rede %d:", &k) == 1) { if (k == 1) j->said++; (void)s; if (ob_now() - j->last >= 60 || k == 1) ob_say(j, "3D: %s, pass %d, %.0f min so far", P[j->said < 1 ? 0 : j->said > 3 ? 2 : j->said - 1], k, (ob_now() - j->t0) / 60); }
    else if (strstr(l, "aproveitado") && strstr(l, ".bin")) { j->said++; ob_say(j, "3D: a part already made was kept"); }
}
static int ob_solid(ObJob *j) {
    char pre[1400], glb[1400], cut[1400], sd[24]; snprintf(pre, sizeof pre, "%s", ob_path(j, "heavy")); snprintf(glb, sizeof glb, "%s.glb", pre); snprintf(cut, sizeof cut, "%s", ob_path(j, "cut.png")); if (ob_have(glb)) { ob_say(j, "3D: kept from the last time"); return 1; }
    ob_say(j, "3D: this is the long part, 20 to 30 minutes on a small card; if it stops, the same request goes on from here"); j->t0 = ob_now(); j->said = 0; snprintf(sd, sizeof sd, "%ld", j->o.seed);
    const int thin = ob_in("sword|knife|axe", j->cls);      /* a lamina e mais fina que um ponto da grade de 512: o fio sai em dentes */
    const char *a[] = {"trellis", "generate", cut, pre, "--mode", thin ? "1024" : "512", "--seed", sd, "--resume", "--no-obj", NULL}; int rc = ob_run(j, "3d.log", ob_see3d, a);
    if (thin && (rc || !ob_have(glb))) { ob_say(j, "3D: the fine grid did not finish; the coarse one is used"); remove(ob_path(j, "heavy.shape.bin")); remove(ob_path(j, "heavy.material.bin")); a[5] = "512"; rc = ob_run(j, "3d.log", ob_see3d, a); }
    if (rc || !ob_have(glb)) { printf("error: the 3D shape was not made (exit code %d)\n", rc); ob_tail(j, "3d.log", 5); printf("next: the same request again: it goes on from the last finished part\n"); return 0; } ob_say(j, "3D: ready in %.0f min", (ob_now() - j->t0) / 60); return 1;
}
/* ---- acabamento ---- */
static int ob_rig(ObJob *j, const GrKind *g, const char *done) {      /* <nome>_rig.glb: um osso por parte que se mexe, e os encaixes de maos, pes e assento */
    static SiModel m; char to[1400], h[1400]; snprintf(to, sizeof to, "%s/%s_rig.glb", j->dir, j->name); snprintf(h, sizeof h, "%s", ob_path(j, "heavy.glb")); if (!gr_rig(h, done, g, done ? j->size : 0, &m)) { printf("error: %s\n", g_si_err); return 0; }
    StJ *e = sj_new(SJ_OBJ); sj_set(e, "gear", gr_facts(g, gr_k)); StB b = {0}; sj_write(&b, e, -1); sj_free(e); const int ok = si_glb_write(&m, j->name, b.p, to); free(b.p); si_free(&m); if (!ok) printf("error: %s\n", g_si_err); return ok;
}
static int ob_finish(ObJob *j, int code) {
    char glb[1400], sz[32], in[1400], key[200]; snprintf(glb, sizeof glb, "%s/%s.glb", j->dir, j->name); snprintf(in, sizeof in, "%s", ob_path(j, "heavy.glb")); snprintf(key, sizeof key, "3 %s %s %.4f %s\n", j->name, j->cls, j->size, j->axis); size_t n; char *was = stu_slurp(ob_path(j, "finish.txt"), &n); const int same = was && !strcmp(was, key) && ob_have(glb); free(was);
    if (same) { ob_say(j, "finish: kept from the last time"); return 1; } remove(ob_path(j, "finish.txt")); ob_say(j, "finish: size, clean mesh, textures, copies for distance, collision (about 1 to 4 minutes)");
    const char *a[24] = {"studio", "finish", in, "-o", j->dir, "--name", j->name, "--class", j->cls}; int k = 9; if (j->size > 0) { snprintf(sz, sizeof sz, "%.4f", j->size); a[k++] = "--size"; a[k++] = sz; if (j->axis[0]) { a[k++] = "--axis"; a[k++] = j->axis; } } char cut[1400]; snprintf(cut, sizeof cut, "%s", ob_path(j, "cut.png")); if (code) { a[k++] = "--texture"; a[k++] = "4096"; } else if (ob_have(cut)) { a[k++] = "--photo"; a[k++] = cut; } const GrKind *g = code ? gr_letter(j->a.way) : NULL; char tr[24]; if (g && g->tris) { snprintf(tr, sizeof tr, "%ld", g->tris); a[k++] = "--tris"; a[k++] = tr; } if (j->o.rig) { a[k++] = "--opaque"; a[k++] = "1"; a[k++] = "--carry"; a[k++] = "1"; } a[k] = NULL;
    if (g && g->low) { char *t = stu_slurp(in, &n); const int ok = t && stu_save(glb, t, n); free(t); if (!ok) { printf("error: %s cannot be written\n", glb); return 0; } if (!ob_rig(j, g, NULL)) return 0; stu_save(ob_path(j, "finish.txt"), key, strlen(key)); return 1; }      /* fios finos: a malha ja sai pronta */
    const int rc = ob_run(j, "finish.log", NULL, a); if (rc || !ob_have(glb)) { printf("error: the finish failed (exit code %d)\n", rc); ob_tail(j, "finish.log", 5); return 0; }
    if (g && !ob_rig(j, g, glb)) return 0;
    { char ph[1400]; snprintf(ph, sizeof ph, "%s/%s_photo.png", j->dir, j->name); remove(ph); const char *const p[] = {"studio-tech", "photo", "--glb", glb, "--out", ph, "--size", "960x720", "--spp", "128", NULL}; ob_say(j, "photo of the finished object (1 to 2 minutes)"); ob_run(j, "photo.log", NULL, p); }      /* sem ela o objeto continua pronto */
    stu_save(ob_path(j, "finish.txt"), key, strlen(key)); return 1;
}
static int ob_ship(ObJob *j) {
    char glb[1400], car[1400]; snprintf(glb, sizeof glb, "%s/%s.glb", j->dir, j->name); snprintf(car, sizeof car, "%s/fivem/%s.glb", j->dir, j->name); int wheels = j->a.way == 'V' && ob_have(car);
    for (;; wheels = 0) {
        const char *const a[] = {"studio", "ship", wheels ? car : glb, "--kind", wheels ? "vehicle" : "prop", "--name", j->name, "-o", j->dir, NULL}; ob_say(j, "FiveM: writing the resource"); const int rc = ob_run(j, "fivem.log", NULL, a); if (rc && wheels) { ob_say(j, "FiveM: it did not pass as a vehicle that drives; trying as an object"); continue; }
        size_t n; char *t = stu_slurp(ob_path(j, "fivem.log"), &n); if (t) fputs(t, stdout); free(t); if (rc) return 0; break;
    }
    if (j->a.way == 'V' && !wheels) printf("note: it is an object to look at, it does not drive\n"); if (ob_in("bat|axe|knife|sword|pistol|smg|rifle|shotgun|sniper", j->cls)) printf("note: in the game it is an object, not a weapon that hits: a weapon needs its own data and animations, which katana does not write\n"); return 1;
}
/* ---- figura em pe: gerada de frente, ganha o nosso esqueleto e os movimentos (body rig, studio life) ---- */
static int ob_figure(const char *s) {
    static const char W[] = "|person|man|woman|human|character|knight|warrior|soldier|armor|armour|orc|demon|robot|cyborg|monster|wizard|mage|zombie|ogre|troll|ninja|pirate|alien|dwarf|gnome|viking|girl|female|guerreira|cavaleira|arqueira|menina|moca|maga|bruxa|witch|archer|pessoa|homem|mulher|humano|personagem|cavaleiro|guerreiro|soldado|armadura|orco|demonio|robo|ciborgue|monstro|mago|zumbi|ogro|pirata|anao|gnomo|";
    static const char NOT[] = "|statue|bust|figurine|toy|estatua|busto|boneco|stand|suporte|"; int yes = 0; char w[40];
    while (s && *s) { int n = 0; while (*s && (isalpha((unsigned char)*s) || (unsigned char)*s >= 128)) { if (n < 36) w[n++] = (char)tolower((unsigned char)*s); s++; } if (n) { char k[44]; snprintf(k, sizeof k, "|%.*s|", n, w); if (strstr(NOT, k)) return 0; yes |= strstr(W, k) != NULL; } if (*s) s++; }
    return yes;
}
/* o rosto gerado a parte: no corpo inteiro a rede da poucos pontos a cabeca. Recorte do desenho -> retrato -> 3D so da cabeca -> body head.
 * Devolve 0 quando nao se aplica ou nao deu (fica a cabeca do corpo) */
static int ob_covered(const ObJob *j) { static const char *const W[] = {"helmet", "mask", "robot", "cyborg", "skull", "capacete", "elmo", "mascara", "robo ", "ciborgue"}; for (size_t i = 0; i < sizeof W / sizeof *W; i++) if (strstr(j->a.en, W[i]) || (j->o.look && strstr(j->o.look, W[i])) || (j->o.text && strstr(j->o.text, W[i]))) return 1; return 0; }
/* caixa quadrada [x0,y0,lado] da imagem, ampliada para n x n, sobre branco */
static int ob_zoom(const char *in, const char *out, double x0, double y0, double side, int n) {
    RgbaImg im; memset(&im, 0, sizeof im); if (!rgba_load(in, &im)) return 0; uint8_t *o = xalloc((size_t)n * n, 4);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const double sx = x0 + (x + .5) * side / n - .5, sy = y0 + (y + .5) * side / n - .5; const int X = (int)floor(sx), Y = (int)floor(sy); double v[3] = {0, 0, 0};
        for (int k = 0; k < 4; k++) { const int px = X + (k & 1), py = Y + (k >> 1); const double w = (k & 1 ? sx - X : 1 - sx + X) * (k >> 1 ? sy - Y : 1 - sy + Y); double c[3] = {255, 255, 255}; if (px >= 0 && py >= 0 && px < im.w && py < im.h) { const uint8_t *q = im.rgba + 4 * ((size_t)py * im.w + px); const double a = q[3] / 255.0; for (int e = 0; e < 3; e++) c[e] = q[e] * a + 255 * (1 - a); } for (int e = 0; e < 3; e++) v[e] += w * c[e]; }
        uint8_t *d = o + 4 * ((size_t)y * n + x); for (int e = 0; e < 3; e++) d[e] = (uint8_t)(v[e] + .5); d[3] = 255; }
    const int ok = rgba_png_write(out, o, n, n); free(o); free(im.rgba); return ok;
}
/* um personagem e feito em pecas: o desenho completo vira dois. A cabeca com todo o cabelo (e barba) sozinha, e o corpo com os bracos abertos,
 * sem cabelo solto, aljava nem armas (o que fica colado no corpo estica quando ele se mexe). Devolve 0 quando fica o desenho inteiro */
static int ob_edit(ObJob *j, const char *from, const char *to, const char *prompt) {
    char sd[24]; snprintf(sd, sizeof sd, "%ld", j->o.seed); if (ob_have(to)) return 1;
    const char *const a[] = {"render", "generate", "--engine", "flux", "--init", from, "--size", "1024x1024", "--steps", "4", "--seed", sd, "--out", to, "--prompt", prompt, NULL}; return !ob_run(j, "parts.log", NULL, a) && ob_have(to);
}
/* a cabeca vem num busto curto: pescoco, trapezio, alto dos ombros e clavicula, que entram por dentro da roupa (body/rig_bust.c). O pedido fala so
 * da cabeca e do pescoco: o modelo ja deixa o alto dos ombros e a clavicula, e pedir ombros, busto ou colo faz ele desenhar o tronco */
static const char OB_BUST[] = "Keep the head, the face and the hair exactly as they are in the reference image, every braid and strand unchanged, same framing. Remove the clothes, the armor, the straps, the weapons and the shoulders: replace them with plain pure white background, leaving only the head, the bare neck ending in a straight cut, and the hair. Flat shadowless even lighting, matte, no glare.";
/* 1 se o busto acaba na clavicula. No recorte da cabeca (ob_parts) ela fica a uns 58% da altura; um tronco encheria a faixa logo abaixo de
 * ponta a ponta; barba comprida e trancas nao enchem */
static int ob_short(const char *path) {
    RgbaImg im; memset(&im, 0, sizeof im); if (!rgba_load(path, &im)) return 0; long in = 0, all = 0;
    for (int y = im.h * 67 / 100; y < im.h * 76 / 100; y++) for (int x = im.w * 33 / 100; x < im.w * 67 / 100; x++) { const uint8_t *c = im.rgba + 4 * ((size_t)y * im.w + x); all++; in += c[3] > 127 && (c[0] < 232 || c[1] < 232 || c[2] < 232); }
    free(im.rgba); return all && in < all * 7 / 10;
}
/* o busto, com ate 3 sementes; desenho que desce do colo e apagado na hora e nunca vira peca */
static int ob_bust(ObJob *j, const char *crop, const char *por) {
    const long seed = j->o.seed; int ok = 0;
    for (int k = 0; k < 3 && !ok; k++) { j->o.seed = seed + 100L * k; if (!ob_edit(j, crop, por, OB_BUST)) break; if (!(ok = ob_short(por))) remove(por); }
    j->o.seed = seed; return ok;
}
static int ob_parts(ObJob *j) {
    char full[1400], cut[1400], crop[1400], por[1400], hcut[1400], body[1400], bcut[1400], why[200] = ""; snprintf(full, sizeof full, "%s", ob_path(j, "full.png")); snprintf(cut, sizeof cut, "%s", ob_path(j, "cut.png")); snprintf(crop, sizeof crop, "%s", ob_path(j, "head_crop.png")); snprintf(por, sizeof por, "%s", ob_path(j, "head_portrait.png")); snprintf(hcut, sizeof hcut, "%s", ob_path(j, "head_cut.png")); snprintf(body, sizeof body, "%s", ob_path(j, "body.png")); snprintf(bcut, sizeof bcut, "%s", ob_path(j, "body_cut.png"));
    if (ob_covered(j) || !render_have(1)) return 0;
    if (!ob_have(bcut) || !ob_have(hcut)) {
        if (!ob_have(crop)) {      /* o alto da figura, no meio dela, largo o bastante para o cabelo comprido */
            RgbaImg im; memset(&im, 0, sizeof im); if (!rgba_load(cut, &im)) return 0; int y0 = im.h, y1 = 0, x0 = im.w, x1 = 0; long sx = 0, sn = 0; for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) if (im.rgba[4 * ((size_t)y * im.w + x) + 3] > 127) { if (y < y0) y0 = y; if (y > y1) y1 = y; if (x < x0) x0 = x; if (x > x1) x1 = x; sx += x; sn++; } if (!sn) { free(im.rgba); return 0; }
            const int H = y1 - y0, cx = (int)(sx / sn); int top = -1; for (int y = y0; y < y1 && top < 0; y++) { int c = 0; for (int x = cx - H / 40; x <= cx + H / 40; x++) c += x >= 0 && x < im.w && im.rgba[4 * ((size_t)y * im.w + x) + 3] > 127; if (c > H / 60) top = y; } free(im.rgba); if (top < 0) return 0;
            const double side = .42 * H; if (!ob_zoom(cut, crop, cx - side / 2, top - .04 * H, side, 1024)) return 0;
            const double all = 1.15 * (x1 - x0 > H ? x1 - x0 : H); if (!ob_zoom(cut, full, (x0 + x1) / 2.0 - all / 2, (y0 + y1) / 2.0 - all / 2, all, 1024)) return 0;      /* a figura inteira, desenhada ou da foto */
        }
        ob_say(j, "parts: the head with all its hair, and the body without it, drawn apart (a few minutes)");
        if (!ob_bust(j, crop, por)) return 0;
        if (!ob_edit(j, full, body, "The same character, same face, same hair color, same clothes and armor, standing upright, seen exactly from the front, the whole figure from head to feet, in a wide A-pose: both arms straight and stretched out to the sides and down at 45 degrees, with a wide band of background between each arm and the torso. The hair is cropped very short like a buzz cut: no braids, no ponytail, no hair on the neck, shoulders, chest or back. Remove the quiver, the arrows, all weapons and the diagonal strap across the chest. Empty open hands. Flat shadowless even lighting, matte surfaces, no glare, no highlights, no reflections. Perfectly plain pure white background.")) return 0;
        if (!ob_cut(por, hcut, 1, why, sizeof why) || !ob_cut(body, bcut, 1, why, sizeof why)) { remove(hcut); remove(bcut); return 0; }
    }
    { FILE *f = fopen(bcut, "rb"), *g = f ? fopen(cut, "wb") : NULL; if (!g) { if (f) fclose(f); return 0; } char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f))) fwrite(b, 1, n, g); fclose(f); fclose(g); }      /* a figura em 3D e o corpo sem as outras pecas */
    return 1;
}
static int ob_head(ObJob *j, const char *body, const char *out) {
    char hcut[1400], pre[1400], hglb[1400], fin[1400], sd[24]; snprintf(hcut, sizeof hcut, "%s", ob_path(j, "head_cut.png")); snprintf(pre, sizeof pre, "%s", ob_path(j, "head_heavy")); snprintf(hglb, sizeof hglb, "%s.glb", pre); snprintf(fin, sizeof fin, "%s", ob_path(j, "head.glb"));
    if (!ob_have(hcut)) return 0; snprintf(sd, sizeof sd, "%ld", j->o.seed);
    if (!ob_have(fin)) {
        if (!ob_have(hglb)) { const char *const a[] = {"trellis", "generate", hcut, pre, "--mode", "512", "--seed", sd, "--resume", "--no-obj", NULL}; ob_say(j, "face: the head in 3D"); if (ob_run(j, "head3d.log", NULL, a) || !ob_have(hglb)) return 0; }
        char dir[1400], made[1500]; snprintf(dir, sizeof dir, "%s/work/headfin", j->dir); snprintf(made, sizeof made, "%s/head.glb", dir); const char *const b[] = {"studio", "finish", hglb, "-o", dir, "--name", "head", "--class", "statue", "--size", "0.66", "--axis", "height", "--opaque", "1", "--photo", hcut, "--lods", "0", NULL}; ob_say(j, "face: finishing the head"); if (ob_run(j, "head.log", NULL, b) || rename(made, fin)) return 0;
    }
    const char *const a[] = {"body", "head", body, fin, out, NULL}; return !ob_run(j, "head.log", NULL, a) && ob_have(out);
}
/* as armas que o pedido cita: com elas (ou com um guerreiro) vem o combate inteiro, e nao so os movimentos de uma pessoa */
static void ob_arms(const ObJob *j, char *o, size_t cap) {
    static const char *const W[][2] = {{"sword", "espada"}, {"espada", "espada"}, {"bow", "arco"}, {"arrows", "arco"}, {"arco", "arco"}, {"dagger", "adaga"}, {"adaga", "adaga"}, {"axe", "machado"}, {"machado", "machado"}, {"spear", "lanca"}, {"lanca", "lanca"}, {"shield", "escudo"}, {"escudo", "escudo"}, {"warrior", "espada"}, {"guerreir", "espada"}, {"knight", "espada"}, {"cavaleiro", "espada"}};
    char f[2600], g[2600]; snprintf(f, sizeof f, " %s %s ", j->o.text ? j->o.text : "", j->a.en); sh_fold(f, g, ""); o[0] = 0;
    for (size_t i = 0; i < sizeof W / sizeof *W; i++) { const char *at = strstr(g, W[i][0]); if (!at || (at > g && isalpha((unsigned char)at[-1])) || strstr(o, W[i][1])) continue; snprintf(o + strlen(o), cap - strlen(o), "%s%s", o[0] ? ", " : "", W[i][1]); }
}
/* as armas solidas da biblioteca sao feitas pela rede, como os personagens: uma vez, ajustadas como as feitas por codigo (pegada, ponta, tamanho),
 * e ficam em ~/.katana/motion/weapons para todos os personagens e para o jogo. Corda e haste fina (arco, flecha) continuam por codigo */
static void ob_weapons(ObJob *j, const char *arms) {
    static const char *const W[][4] = {
        {"espada", "sword", "0.93", "a viking sword, long and slender: a long straight double edged blade of clean bright light gray steel, four times as long as the grip, smooth straight edges and one shallow fuller, a simple straight iron crossguard, short brown leather wrapped grip, round iron pommel, the whole sword exactly vertical with the point up, seen flat from the front, only the sword"},
        {"adaga", "knife", "0.29", "one hunting dagger with a single blade: short straight blade of clean bright light gray steel with smooth edges pointing up, small straight iron crossguard, brown leather wrapped grip below the guard ending in a small round iron pommel knob, nothing sharp below the grip, the whole dagger vertical, seen flat from the front, only the dagger"},
        {"machado", "axe", "0.75", "a viking bearded axe with a single blade: one forged iron head with the cutting edge on the right side only and a flat square back on the left, long straight ash wood handle with leather wrap, the whole axe vertical with the head up, seen flat from the side, only the axe"}};
    const char *home = getenv("HOME"); if (!home || !render_have(1)) return;
    for (size_t i = 0; i < sizeof W / sizeof *W; i++) {
        if (!strstr(arms, W[i][0])) continue; char lib[1400], mark[1400], tpl[1400], dir[1400], made[1500]; snprintf(lib, sizeof lib, "%s/.katana/motion/weapons/%s.glb", home, W[i][1]); snprintf(mark, sizeof mark, "%s/.katana/motion/weapons/%s.neural", home, W[i][1]); if (ob_have(mark)) continue;
        snprintf(tpl, sizeof tpl, "%s/work/%s_tpl.glb", j->dir, W[i][1]); snprintf(dir, sizeof dir, "%s/work/arm_%s", j->dir, W[i][1]); snprintf(made, sizeof made, "%s/%s.glb", dir, W[i][1]);
        ob_say(j, "weapon: the %s of the library is made once by the 3D network (about 8 minutes)", W[i][1]);
        const char *const a[] = {"studio", "life", "weapon", W[i][0], "-o", tpl, NULL}; const char *const b[] = {"studio", "make-object", W[i][0], "--way", "image", "--size", W[i][2], "--look", W[i][3], "--name", W[i][1], "-o", dir, NULL}; const char *const c[] = {"body", "weapon", made, tpl, lib, NULL};
        if ((!ob_have(tpl) && (ob_run(j, "arms.log", NULL, a) || !ob_have(tpl))) || (!ob_have(made) && (ob_run(j, "arms.log", NULL, b) || !ob_have(made))) || ob_run(j, "arms.log", NULL, c)) { printf("NOT DONE (tell the user): the %s could not be made by the network, the one modelled by code is used\n", W[i][1]); continue; }
        FILE *f = fopen(mark, "w"); if (f) { fputs("made by the 3D network\n", f); fclose(f); }
    }
}
static const char OB_QUIVER[] = "a leather quiver for arrows: one stiff straight narrow round tube of thick dark brown leather, slightly wider at the open top, stitched seam, two darker leather bands with iron rivets, closed rounded bottom, full of a dozen wooden arrows whose feathered ends stick out a hand's width above the rim, no strap, no belt, the whole quiver vertical with the feathers up, seen flat from the front, only the quiver";
/* a alca dela: uma tira reta com fivela, tambem da rede; studio life a dobra em volta do tronco (motion/strap.c) */
static const char OB_STRAP[] = "one short straight flat strip of thick dark brown leather strap, perfectly straight and vertical like a ruler, the same width from top to bottom, both ends cut square, stitched along both edges, with one simple rectangular iron buckle exactly in the middle, lying flat and seen exactly from the front, five times taller than wide, no loop, no curve, no holes, only the strap";
/* palavra inteira da lista a|b|c (aceita o plural) no pedido ou na descricao, sem "sem", "no" ou "without" logo antes */
static int ob_asks(const ObJob *j, const char *list) {
    char f[2600], g[2600], w[2][24] = {"", ""}; snprintf(f, sizeof f, " %s %s ", j->o.text ? j->o.text : "", j->a.en); sh_fold(f, g, ""); for (const char *p = g; *p;) { while (*p && !isalpha((unsigned char)*p)) p++; size_t n = 0; while (isalpha((unsigned char)p[n])) n++; if (!n) break; char x[24]; snprintf(x, sizeof x, "%.*s", (int)(n < 23 ? n : 23), p); p += n;
        if (ob_in("a|an|any|the|uma|um|nenhuma|leather", x)) continue; snprintf(w[0], sizeof w[0], "%s", w[1]); snprintf(w[1], sizeof w[1], "%s", x); const size_t l = strlen(x); int hit = ob_in(list, x); if (!hit && l > 1 && x[l - 1] == 's') { x[l - 1] = 0; hit = ob_in(list, x); } if (hit && !ob_in("sem|no|without", w[0])) return 1; } return 0;
}
static void ob_strap(ObJob *j, const char *home) {
    char lib[1400], dir[1400], made[1500]; snprintf(lib, sizeof lib, "%s/.katana/motion/gear/quiver_strap.glb", home); if (ob_have(lib) || !render_have(1)) return; snprintf(dir, sizeof dir, "%s/work/gear_strap", j->dir); snprintf(made, sizeof made, "%s/strap.glb", dir); ob_say(j, "strap of the quiver: made once by the 3D network, for every character (about 8 minutes)");
    const char *const a[] = {"studio", "make-object", "alca", "--way", "image", "--size", "0.25", "--axis", "height", "--class", "strap", "--name", "strap", "-o", dir, "--look", OB_STRAP, NULL}; size_t n; char *t = !ob_run(j, "strap.log", NULL, a) ? stu_slurp(made, &n) : NULL;
    if (t) mkdir_parents(lib); if (!t || !stu_save(lib, t, n)) printf("NOT DONE (tell the user): the strap of the quiver could not be made (log: %s)\n", ob_path(j, "strap.log")); free(t);
}
/* a aljava com flechas: uma peca a parte, feita pela rede uma vez e guardada em ~/.katana/motion/gear; studio life a prende nas costas */
static int ob_quiver(ObJob *j, char *lib, size_t cap) {
    const char *home = getenv("HOME"); if (!home || !ob_asks(j, "aljava|quiver|arco|bow|longbow|arrow|flecha|archer|arqueiro|arqueira")) return 0; snprintf(lib, cap, "%s/.katana/motion/gear/quiver.glb", home); ob_strap(j, home); if (ob_have(lib)) return 1;
    char dir[1400], made[1500]; snprintf(dir, sizeof dir, "%s/work/gear_quiver", j->dir); snprintf(made, sizeof made, "%s/quiver_lod1.glb", dir);      /* 2048 px em 74 cm ja e mais fino que os 4096 px do corpo inteiro, com um terco do peso */ ob_say(j, "quiver: made once by the 3D network, for every character (about 8 minutes)");
    const char *const a[] = {"studio", "make-object", "aljava", "--way", "image", "--size", "0.74", "--axis", "height", "--class", "bag", "--name", "quiver", "-o", dir, "--look", OB_QUIVER, NULL}; size_t n; char *t = render_have(1) && !ob_run(j, "quiver.log", NULL, a) ? stu_slurp(made, &n) : NULL;
    if (t) mkdir_parents(lib); const int ok = t && stu_save(lib, t, n); free(t); if (!ok) printf("NOT DONE (tell the user): the quiver could not be made, the figure is without it (log: %s)\n", ob_path(j, "quiver.log")); return ok;
}
/* as copias para distancia saem da figura pronta (cabeca nova, maos, esqueleto), por cima das que o acabamento fez da malha inteira sem nada disso */
static void ob_copies(ObJob *j, const char *from) {
    char base[1400]; snprintf(base, sizeof base, "%s/%s", j->dir, j->name); const char *const a[] = {"studio", "finish", "lods", from, base, NULL}; ob_say(j, "copies for distance, from the finished figure");
    if (!ob_run(j, "lods.log", NULL, a)) { ob_show(j, "lods.log", "level of detail", 3); return; }
    for (int l = 1; l < 6; l++) { char p[1500]; snprintf(p, sizeof p, "%s_lod%d.glb", base, l); remove(p); } printf("NOT DONE (tell the user): the copies for distance could not be made from the finished figure\n"); ob_tail(j, "lods.log", 3);      /* copia com a cabeca antiga e pior que nenhuma */
}
static void ob_alive(ObJob *j) {
    char glb[1400], rig[1400], live[1400]; snprintf(glb, sizeof glb, "%s/%s.glb", j->dir, j->name); snprintf(rig, sizeof rig, "%s/%s_rig.glb", j->dir, j->name); snprintf(live, sizeof live, "%s/%s_live.glb", j->dir, j->name);
    char hd[1400]; snprintf(hd, sizeof hd, "%s/%s_head.glb", j->dir, j->name); const int face = ob_head(j, glb, hd); if (face) snprintf(glb, sizeof glb, "%s", hd); else if (!ob_covered(j)) printf("NOT DONE (tell the user): the head was not made on its own, it keeps the coarse face of the whole figure\n"); ob_say(j, "skeleton: fitting ours to the figure, then the movements"); const int woman = strstr(j->a.en, "woman") || strstr(j->a.en, "female") || strstr(j->a.en, "girl") || (j->o.text && (strstr(j->o.text, "guerreira") || strstr(j->o.text, "mulher") || strstr(j->o.text, "arqueira"))); const char *const a[] = {"body", "rig", glb, rig, woman ? "woman" : NULL, NULL}; if (ob_run(j, "rig.log", NULL, a) || !ob_have(rig)) { printf("NOT DONE (tell the user): the skeleton could not be fitted, the figure does not move\n"); ob_tail(j, "rig.log", 3); if (face) ob_copies(j, glb); return; }
    const int fly = strstr(j->a.en, "fly") || strstr(j->a.en, "wing") || strstr(j->a.en, "jet") || (j->o.text && (strstr(j->o.text, "voa") || strstr(j->o.text, "voo"))); char qv[1400]; const char *const qk = ob_quiver(j, qv, sizeof qv) ? "--quiver" : NULL; const char *const b[] = {"studio", "life", rig, "-o", live, "--moves", fly ? "parado, andar, correr, pular, soco, chute, open_close_hands, take_off, hover, fly, fly_fist, fly_land" : "parado, andar, correr, pular, soco, chute, open_close_hands", qk, qv, NULL}; char arms[200]; ob_arms(j, arms, sizeof arms); if (arms[0] && !fly) ob_weapons(j, arms); const char *const c[] = {"studio", "life", rig, "-o", live, "--weapon", arms, "--request", j->o.text ? j->o.text : j->a.en, qk, qv, NULL}; if (ob_run(j, "life.log", NULL, arms[0] && !fly ? c : b) || !ob_have(live)) { printf("with skeleton, no movements: %s\n", rig); ob_tail(j, "life.log", 3); ob_copies(j, rig); return; } printf("with movements: %s\n", live); ob_copies(j, live);
}
/* ---- o pedido ---- */
static const char OB_HELP[] =
    "katana studio make-object \"<words>\" [--fivem]     any object from one sentence, in English or Portuguese:\n"
    "  katana studio make-object \"faca um taco de beisebol e exporte para o FiveM\"\n"
    "  --fivem          the finished FiveM resource, checked, and installed when the server folder is configured\n"
    "  --photo F        start from this photo (plain background or transparent PNG is best) instead of a drawn picture\n"
    "  --size M         real size in metres of the longest side, or 80cm; needed when the object is not a known one\n"
    "  --look \"...\"     how it looks, in English, for the drawn picture\n"
    "  --rig            the figure stands up with our skeleton and movements (on by itself for a person, armor, orc, robot...)\n"
    "  --name N, -o F   file name and folder (default objects/<name>)\n"
    "  --class C        katana studio finish classes; --axis height|width|length|longest\n"
    "  --way code|image bat, crate, barrel, drum, weapons, motorcycle, bicycle, skateboard, balls, punching bag, weight bench, pull up bar, treadmill, net, goal and skipping rope are made by code in seconds; image forces the picture and the 3D model\n"
    "  --seed N         another picture and another shape;  --plan: only says what would be done\n"
    "The same request again goes on from where it stopped.\n";
static int ob_opts(int argc, char **argv, ObOpt *o) {
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i]; if (!strcmp(a, "--fivem")) { o->fivem = 1; continue; } if (!strcmp(a, "--plan")) { o->plan = 1; continue; } if (!strcmp(a, "--rig")) { o->rig = 1; continue; } if (a[0] != '-') { if (o->text) return ob_bad("put the whole request between quotes", "too many arguments: %s", a); o->text = a; continue; }
        if (i + 1 >= argc) return ob_bad("katana studio make-object help", "%s needs a value, or is not an option", a); const char *v = argv[++i]; char *e;
        if (!strcmp(a, "-o")) o->out = v; else if (!strcmp(a, "--photo")) o->photo = v; else if (!strcmp(a, "--look")) o->look = v; else if (!strcmp(a, "--name")) o->name = v; else if (!strcmp(a, "--class")) o->cls = v; else if (!strcmp(a, "--axis")) o->axis = v; else if (!strcmp(a, "--way")) o->way = v; else if (!strcmp(a, "--seed")) o->seed = atol(v);
        else if (!strcmp(a, "--size")) { o->size = strtod(v, &e); while (*e == ' ') e++; const double m = *e ? ob_metre(e) : 1; if (!(o->size * m > .005 && o->size * m < 60)) return ob_bad("--size 0.85 or --size 85cm", "size \"%s\" is not a size in metres", v); o->size *= m; } else return ob_bad("katana studio make-object help", "%s is not an option", a);
    }
    return 1;
}
/* o que vai ser feito; 0: o erro ja foi escrito */
static int ob_plan(ObJob *j) {
    ObOpt *o = &j->o; ObAsk *a = &j->a; char err[600], b[60]; if (!ob_read(o->text ? o->text : o->look ? o->look : "", o->look, a, err, sizeof err)) { printf("error: %s\n", err); return 0; }
    if (!o->rig) o->rig = !(a->n && a->n->way && strchr(OB_CODE, a->n->way)) && (!a->way || a->way == 'p') &&      /* "espada viking" e uma espada */
         (ob_figure(o->text) || ob_figure(o->look)); if (o->rig) a->way = 0;
    if (a->way == 'p') return ob_bad("StudioCharacter(...) (katana studio generate person)", "a person is made by another tool"); if (a->way == 'h') return ob_bad("StudioWorld(kind=\"house\", ...)", "a building or a city is made by another tool");
    o->fivem |= a->fivem; if (o->fivem && a->way && strchr("12", a->way) && !(o->way && !strcmp(o->way, "code"))) a->way = 'V'; if (o->way && strcmp(o->way, "auto")) { const char w = a->n ? a->n->way : 0; if (!strcmp(o->way, "image")) a->way = a->way == 'V' || (a->way && strchr("12", a->way)) ? 'V' : 0; else if (!strcmp(o->way, "code") && strchr(OB_CODE, w) && w) a->way = w; else return ob_bad("leave way out", "way \"%.30s\" is not possible for this object", o->way); }
    if (o->photo) { if (access(o->photo, R_OK)) return ob_bad("give the path of a PNG or JPEG", "cannot read the photo %s", o->photo); if (a->way != 'V') a->way = 0; }
    snprintf(j->cls, sizeof j->cls, "%s", o->cls ? o->cls : o->rig ? "statue" : a->n ? a->n->cls : "object"); const char *car; if (!smf_class(j->cls, &car)) return ob_bad("katana studio finish classes", "class \"%.40s\" does not exist", j->cls);
    j->size = o->size > 0 ? o->size : a->size; const char ax = o->size > 0 ? 'm' : a->axis; snprintf(j->axis, sizeof j->axis, "%s", o->axis ? o->axis : ax == 'h' ? "height" : ax == 'w' ? "width" : ax == 'l' ? "length" : ax == 'm' ? "longest" : "");
    if (o->rig) { if (!(o->size > 0)) j->size = 1.8; snprintf(j->axis, sizeof j->axis, "height"); }
    if (!(j->size > 0) && !strcmp(j->cls, "object")) return ob_bad("the same call with size=<longest side in metres> (--size 0.4)", "the real size of \"%.200s\" is not known here", a->en);
    if (j->size > 60) return ob_bad("give the size in metres", "%.0f m is too big for an object", j->size);
    sh_name(o->name && o->name[0] ? o->name : a->name, j->name, 20); if (a->way == 'v') return 1;
    uint64_t ph = 0; if (o->photo) { size_t n; char *p = stu_slurp(o->photo, &n); if (p) ph = stu_hash(p, n); free(p); }
    snprintf(j->key, sizeof j->key, "1 way=%c seed=%ld photo=%016llx body=%06x%d grip=%06x%d metal=%d worn=%d tape=%d rig=%d\n%s\n", a->way && a->way != 'V' ? a->way : 'i', o->seed, (unsigned long long)ph, a->col, a->has_col, a->grip, a->has_grip, a->metal, a->worn, a->tape, o->rig, a->way && a->way != 'V' ? "" : a->en);
    /* sem pasta pedida, outro pedido com o mesmo nome fica como esta, e este ganha _2 */
    if (o->out && o->out[0]) { snprintf(j->dir, sizeof j->dir, "%s", o->out); return 1; }
    snprintf(b, sizeof b, "%s", j->name); for (int k = 1; k < 100; k++) { if (k > 1) { char t[8]; const int l = snprintf(t, sizeof t, "_%d", k); snprintf(j->name, sizeof j->name, "%.*s%s", 20 - l, b, t); } snprintf(j->dir, sizeof j->dir, "objects/%s", j->name); size_t n; char *was = stu_slurp(ob_path(j, "request.txt"), &n); const int free_ = !was, mine = was && !strcmp(was, j->key); free(was); if (mine || (free_ && access(j->dir, F_OK))) return 1; }
    return ob_bad("give out=\"folder\"", "objects/%s to objects/%s are all taken", b, j->name);
}
static void ob_forget(ObJob *j) { static const char *const F[] = {"request.txt", "finish.txt", "ref.png", "cut.png", "new.png", "heavy.glb", "heavy.coords.bin", "heavy.shape.bin", "heavy.material.bin", "heavy.crop.png", "head_crop.png", "head_portrait.png", "body.png", "body_cut.png", "full.png", "head_cut.png", "head_heavy.glb", "head_heavy.coords.bin", "head_heavy.shape.bin", "head_heavy.material.bin", "head_heavy.crop.png", "head.glb"}; for (size_t i = 0; i < sizeof F / sizeof *F; i++) remove(ob_path(j, F[i])); }
/* o que foi pedido e nao foi feito: dito com todas as letras, para quem chamou repassar */
static void ob_cant(const ObJob *j) { for (size_t c = 0; c < sizeof OB_CANT / sizeof *OB_CANT; c++) if (j->a.cant >> c & 1) printf("NOT DONE (tell the user): %s\n", OB_CANT[c].why); }
static int ob_main(int argc, char **argv) {
    static ObJob J; ObJob *j = &J; memset(j, 0, sizeof *j); j->o.seed = 1; if (argc < 1 || !strcmp(argv[0], "help") || !strcmp(argv[0], "--help")) { fputs(OB_HELP, stdout); return argc < 1 ? 2 : 0; }
    if (!ob_opts(argc, argv, &j->o) || !ob_plan(j)) return 1; const char w = j->a.way; const int code = w && strchr(OB_CODE, w);
    if (j->o.plan) {
        if (w == 'v') { printf("forwarded to: katana studio vehicle\n"); return 0; }
        char sz[40] = "usual of the class"; if (j->size > 0) snprintf(sz, sizeof sz, "%.3g m", j->size);
        printf("object: %s\nclass: %s\nmade: %s\nsize: %s\nfivem: %s\nfolder: %s\n", j->a.en, j->cls, code ? "by code, in about a minute" : j->o.photo ? "from the photo, in about half an hour" : "from a drawn picture, in about half an hour", sz, j->o.fivem ? "yes" : "no", j->dir); if (j->a.odd[0]) printf("only in the picture: %s\n", j->a.odd); ob_cant(j); return 0;
    }
    if (w == 'v') {      /* carros tem gerador proprio */
        const char *a[8] = {"studio", "vehicle", j->o.text}; int n = 3; if (j->o.fivem) a[n++] = "--fivem"; if (j->o.out) { a[n++] = "-o"; a[n++] = j->o.out; } a[n] = NULL; int rc; char *t = sh_run(a, &rc); if (t) fputs(t, stdout); free(t); return rc ? 1 : 0;
    }
    if (j->o.fivem) { int on = 0; for (int i = 0; stu_part_at(i); i++) on |= stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "fivem"); if (!on) return !ob_bad("katana module on studio_fivem", "the FiveM exporter is off, so nothing was made"); }
    mkdir_parents(ob_path(j, "x")); size_t n; char *was = stu_slurp(ob_path(j, "request.txt"), &n); if (!was || strcmp(was, j->key)) { ob_forget(j); if (!stu_save(ob_path(j, "request.txt"), j->key, strlen(j->key))) { free(was); return !ob_bad("choose another folder", "%s cannot be written", j->dir); } } free(was);
    j->steps = (code ? 2 : 3) + j->o.fivem; j->step = 1; const double t0 = ob_now();
    if (code) {
        ObLook k; memset(&k, 0, sizeof k); if (j->a.has_col) { ob_hex(j->a.col, k.body); k.has_body = 1; } if (j->a.has_grip) { ob_hex(j->a.grip, k.grip); k.has_grip = 1; } k.metal = j->a.metal; k.worn = j->a.worn; k.tape = j->a.tape; k.seed = (uint64_t)j->o.seed; char p[1400], tmp[1500]; snprintf(p, sizeof p, "%s", ob_path(j, "heavy.glb")); snprintf(tmp, sizeof tmp, "%s", ob_path(j, "new.glb"));
        if (!ob_have(p)) { ob_say(j, "shape: %s, modelled here", j->a.n->en); if (!ob_shape(w, &k, tmp) || rename(tmp, p)) return !ob_bad("choose another folder", "%s cannot be written", p); } else ob_say(j, "shape: kept from the last time");
    } else { if (!ob_picture(j)) return 1; if (j->o.rig) ob_parts(j); j->step++; if (!ob_solid(j)) return 1; }
    j->step++; if (!ob_finish(j, code)) return 1; if (j->o.fivem) { j->step++; if (!ob_ship(j)) return 1; }
    if (j->o.rig) ob_alive(j);
    ob_show(j, "finish.log", "DEFECT", 4); ob_show(j, "finish.log", "class ", 1); if (!j->o.rig) ob_show(j, "finish.log", "triangles by distance", 1); printf("model: %s/%s.glb\npicture: %s/%s.png\n", j->dir, j->name, j->dir, j->name); if (code && gr_letter(w)) printf("moving parts and places of hands, feet and seat: %s/%s_rig.glb\n", j->dir, j->name); { char ph[1400]; snprintf(ph, sizeof ph, "%s/%s_photo.png", j->dir, j->name); if (ob_have(ph)) printf("photo: %s\n", ph); } ob_cant(j); { size_t n2; char *t = stu_slurp(ob_path(j, "finish.log"), &n2), *q = t ? strstr(t, "openings up to ") : NULL; if (q) printf("NOT DONE (tell the user): %.*s\n", (int)strcspn(q, "\n"), q); q = t ? strstr(t, "the shape differs ") : NULL; if (q) printf("NOT DONE (tell the user): %.*s\n", (int)strcspn(q, "\n"), q); free(t); }
    if (!code && !j->o.photo && (j->a.odd[0] || strchr(j->a.en, ','))) printf("not certain (compare with the picture and tell the user what is missing): %s\n", strchr(j->a.en, ',') ? strchr(j->a.en, ',') + 2 : j->a.odd);
    printf("studio make-object: ok, %.0f s\n", ob_now() - t0); return 0;
}
