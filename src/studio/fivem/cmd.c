/* ---------- studio/fivem/cmd.c: katana studio fivem ---------- */
static const char FV_HELP[] =
"katana studio fivem: a model becomes a FiveM resource (docs/studio/fivem.md)\n"
"  make <model.glb> -o <folder> --name N [--kind vehicle|prop|interior|map|ped|clothes]   the whole resource: game files, manifest, metas, checks\n"
"      --label \"Name in the game\"\n"
"      vehicle: --mass kg  --class VC_OFF_ROAD  --audio raiden  --petrol  --color N  --paint #rrggbb [--matte]  --rim #rrggbb  --liveries N\n"
"      interior: a building of StudioWorld (house, shop, apartments, barn) with rooms, portals and doors; --at x,y,z,heading  where it stands\n"
"      map: a large open-world .glb (streets, farm) split in blocks with far levels; --at x,y,z[,heading] where its origin goes\n"
"          --block m (128)  --tris per block (150000)  --objects per block (200)  --tex largest texture side (1024)  --far m (1500)\n"
"      beside the model: <model>_lod1.glb to _lod4.glb (distance), <model>_col.glb (collision), <model>_sign_1.png (livery over the paint)\n"
"  check <model.glb | resource folder | .yft .ydr .ydd .ytd .ymt .ybn>   limits, bones, direction; the game files are opened and followed to the end\n"
"  open <.yft | .ydr | .ydd | folder of an interior, map, ped or clothes> -o <file.glb>   game files back to a model, to look at it; --level 1|2|3: a far copy\n"
"      ped: a person with skin and bones becomes a new model; --sex m|f\n"
"      clothes: pieces for the freemode person, from a dressed person or a garment with skin; --slot auto|jbib|lowr|feet|task|p_head...  --sex m|f|both\n"
"               --only names  --bone SKEL_Spine3 (hard piece without skin)  --fit joints.json|body.glb  --two-sided; colors: <model>_b.png, <model>_jbib_b.png\n"
"      prop: --hold  a command puts it in the right hand (weapon to look at: it does not shoot)\n";
static int fv_isname(const char *s) { if (!s || !(*s >= 'a' && *s <= 'z') || strlen(s) > 20) return 0; for (; *s; s++) if (!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '_') return 0; return 1; }
static int fv_word(const char *s) { for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '_') return 0; return 1; }
static int fv_end(FvSay *s, const char *next) { printf("%s", s->out.p ? s->out.p : ""); free(s->out.p); if (next && next[0]) printf("next: %s\n", next); printf("studio fivem: %s\n", s->bad ? "FAILED (defects above)" : s->warn ? "ok, with warnings" : "ok"); return s->bad != 0; }
static int fv_beside(const char *glb, const char *tail, char *o, size_t cap) { const size_t n = strlen(glb); if (n < 5 || strcmp(glb + n - 4, ".glb") || n > 4000) return 0; snprintf(o, cap, "%.*s%s", (int)(n - 4), glb, tail); return !access(o, R_OK); }
/* modelo principal, copias de distancia e colisao que estao ao lado dele */
static int fv_models(const char *glb, int vehicle, FvModel *top, FvSay *s) {
    if (!fv_load(glb, top, s)) return 0;
    if (vehicle) fv_vehicle(top, "near model (_hi)", 1, s); else fv_say(s, 0, "model: %ld triangles, %ld vertices, %d materials, %d textures, %.2f x %.2f x %.2f m (width, height, length)", top->tris, top->verts, top->nmat, top->nimg, top->hi[0] - top->lo[0], top->hi[1] - top->lo[1], top->hi[2] - top->lo[2]);
    char p[4200], t[20]; long prev = top->tris; int k = 1; FvModel m;
    for (; k <= 4; k++) { snprintf(t, sizeof t, "_lod%d.glb", k); if (!fv_beside(glb, t, p, sizeof p)) break; char w[40]; snprintf(w, sizeof w, "distance level %d", k); if (!fv_load(p, &m, s)) continue; if (k == 1 && vehicle) fv_vehicle(&m, "main model (_lod1)", 0, s); else fv_say(s, 0, "%s: %ld triangles, %ld vertices", w, m.tris, m.verts); if (m.tris >= prev) fv_say(s, 1, "%s is not lighter than the one before", w); prev = m.tris; fv_free(&m); }
    if (k == 1 && (vehicle || top->tris > 5000)) fv_say(s, 1, "no copies for distance (<model>_lod1.glb to _lod4.glb): the full model is drawn from far away");
    if (!fv_beside(glb, "_col.glb", p, sizeof p)) { if (vehicle) fv_say(s, 2, "no collision model (%s): a vehicle without collision crashes the game or falls through the ground", p); else fv_say(s, 1, "no collision model (<model>_col.glb): the solids written in the file, or else its lightest copy, are the collision"); }
    else if (fv_load(p, &m, s)) { fv_say(s, 0, "collision: %ld triangles", m.tris); if (m.tris > 4000) fv_say(s, 1, "collision with %ld triangles: use a few simple solids", m.tris); for (size_t i = 0; vehicle && i < sizeof FV_NEED / sizeof *FV_NEED; i++) { int has = 0; const FvNode *b = fv_node(&m, FV_NEED[i]); for (int j = 0; b && j < m.nn; j++) has |= m.n[j].mesh >= 0 && m.n[j].parent == (int)(b - m.n); if (!has) fv_say(s, 2, "collision: nothing hangs on %s", FV_NEED[i]); } fv_free(&m); }
    return 1;
}
static int fv_inside(const char *dir, char *types, size_t cap) {      /* o .ytyp que o manifesto registra: a pasta e um interior */
    size_t n; char *m = stu_slurp(stu_path(dir, "fxmanifest.lua"), &n), f[200] = ""; const char *a = m ? strstr(m, "'DLC_ITYP_REQUEST'") : NULL; if (a) sscanf(a + 18, " '%199[^']", f); free(m); snprintf(types, cap, "%s", f); return f[0] != 0 && !strstr(f, "..") && !strchr(f, '*');
}
/* le de volta os arquivos do jogo de um recurso. want: triangulos gravados em cada um (0 = nao se sabe); devolve quantos dos obrigatorios ha */
static int fv_stream(const char *dir, const char *name, int prop, int parts, const long *want, const FvTexs *src, FvSay *s) {
    char q[90], (*nm)[64] = calloc(512, 64); if (!nm) abort(); snprintf(q, sizeof q, "stream/%s.ytd", name); FvTexs back = {0}; const int nt = fi_ytd(stu_path(dir, q), q, src ? &back : NULL, nm, 512, s); int have = nt > 0;
    if (src && nt >= 0) {      /* a perda da compressao, medida contra o que entrou */
        double worst = 1e9; const char *who = ""; int miss = 0; for (int i = 0; i < src->n; i++) { const FvTex *a = &src->t[i]; const int j = ft_find(&back, a->name); if (j < 0 || back.t[j].w != a->w || back.t[j].h != a->h) { miss++; continue; } double e = 0, w = 0; for (size_t k = 0; k < (size_t)a->w * (size_t)a->h; k++) { const double al = a->px[4 * k + 3] / 255.; w += al; for (int c = 0; c < 3; c++) { const double d = a->px[4 * k + (size_t)c] - back.t[j].px[4 * k + (size_t)c]; e += al * d * d; } } if (w > 0) { e /= 3 * w; const double db = e > 1e-9 ? 10 * log10(65025 / e) : 99; if (db < worst) { worst = db; who = a->name; } } }
        if (miss) fv_say(s, 2, "%s: %d textures did not come back", q, miss); else fv_say(s, worst < 28, "%s: compressed textures compared with the originals: %.1f dB or better (lowest: %s)", q, worst, who);
    }
    ft_free(&back);
    for (int i = 0; i < (prop ? parts : 2); i++) {
        FiGot g; char pn[80]; memset(&g, 0, sizeof g); g.inside = prop && i; if (prop) snprintf(q, sizeof q, "stream/%.60s.ydr", fz_part(name, i, pn, sizeof pn)); else snprintf(q, sizeof q, i ? "stream/%s_hi.yft" : "stream/%s.yft", name); const int ok = fi_check(stu_path(dir, q), q, 0, &g, s); if (!i) have += ok; else if (!ok && prop) { fv_say(s, 2, "%s, one of the %d parts of the model, is missing or broken", q, parts); have = 0; } else if (!ok) fv_say(s, 1, "%s is missing: the near detail level is not used", q);
        if (ok && nt >= 0) fi_needs(&g, nm, nt, q, s); const long t = g.tris[0] + g.tris[1] + g.tris[2] + g.tris[3]; if (ok && want && want[i] && t != want[i]) fv_say(s, 2, "%s: %ld triangles written and %ld read back", q, want[i], t);
        fi_drop(&g);
    }
    free(nm); return have;
}
static int fv_folder(const char *dir, const char *out) {      /* check de um recurso pronto: o nome do modelo sai do vehicles.meta, ou do manifesto quando e objeto. out: o interior ou o mapa remontado num .glb */
    char ty[200]; { size_t n; char *m = stu_slurp(stu_path(dir, "fxmanifest.lua"), &n); const int map = m && strstr(m, "\nkatana_map 'yes'"); free(m); if (map) {
        FvSay z = {{0}, 0, 0}; FiGot all; FvTexs t = {0}; memset(&all, 0, sizeof all); fvc_check(dir, out ? &all : NULL, out ? &t : NULL, NULL, NULL, NULL, &z); if (out) { if (all.nm && fi_glb(out, &all, &t)) fv_say(&z, 0, "written: %s", out); else fv_say(&z, 2, "%s cannot be written", out); }
        ft_free(&t); fi_drop(&all); return fv_end(&z, out ? NULL : z.bad ? "make the resource again with katana studio fivem make --kind map" : "copy the folder to the server's resources and add `ensure <folder>` to server.cfg"); } }
    if (fv_inside(dir, ty, sizeof ty)) {
        FvSay z = {{0}, 0, 0}; FiGot all; FvTexs t = {0}; memset(&all, 0, sizeof all); fvi_check(dir, ty, NULL, out ? &all : NULL, out ? &t : NULL, &z); if (out) { if (all.nm && fi_glb(out, &all, &t)) fv_say(&z, 0, "written: %s", out); else fv_say(&z, 2, "%s cannot be written", out); }
        ft_free(&t); fi_drop(&all); return fv_end(&z, out ? NULL : z.bad ? "make the resource again with katana studio fivem make" : "copy the folder to the server's resources and add `ensure <folder>` to server.cfg");
    }
    { FvSay z = {{0}, 0, 0}; FiGot all; FvTexs t = {0}; memset(&all, 0, sizeof all); const int k = pd_folder(dir, out ? &all : NULL, out ? &t : NULL, &z); if (k >= 0) { if (out) { if (all.nm && fi_glb(out, &all, &t)) fv_say(&z, 0, "written: %s", out); else fv_say(&z, 2, "%s cannot be written", out); } ft_free(&t); fi_drop(&all); return fv_end(&z, out ? NULL : z.bad ? "make the resource again with katana studio fivem make" : "copy the folder to the server's resources and add `ensure <folder>` to server.cfg"); } }
    if (out) { fprintf(stderr, "error: open takes a .yft, .ydr or .ydd, or the folder of an interior, a map, a person or clothes\n"); return 2; }
    FvSay s = {{0}, 0, 0}; size_t n; char name[64] = "", *m = stu_slurp(stu_path(dir, "fxmanifest.lua"), &n); if (!m) fv_say(&s, 2, "no fxmanifest.lua: the server does not see this folder as a resource"); const int prop = m && strstr(m, "props.lua") != NULL; if (prop) { const char *a = strstr(m, "\nname '"); if (a) sscanf(a + 7, "%63[^']", name); } free(m);
    static const char *const F[] = {"data/vehicles.meta", "data/handling.meta", "data/carvariations.meta"}; char id[3][64] = {"", "", ""}; static const char *const K[] = {"<modelName>", "<handlingName>", "<modelName>"};
    if (!prop) { for (int i = 0; i < 3; i++) { char *t = stu_slurp(stu_path(dir, F[i]), &n); if (!t) { fv_say(&s, 2, "%s is missing", F[i]); continue; } const char *a = strstr(t, K[i]); if (a) sscanf(a + strlen(K[i]), "%63[^< \n]", id[i]); else fv_say(&s, 2, "%s has no %s", F[i], K[i]); free(t); }
        snprintf(name, sizeof name, "%s", id[0]); for (int i = 1; i < 3; i++) if (id[i][0] && name[0] && strcasecmp(id[i], name)) fv_say(&s, 2, "%s is about \"%s\" and vehicles.meta about \"%s\"", F[i], id[i], name); }
    int parts = 0; if (prop) { char *l = stu_slurp(stu_path(dir, "props.lua"), &n); for (const char *a = l; a && (a = strstr(a, "assetName = '")); a++) parts++; free(l); if (parts < 1 || parts > FZ_PARTS) { fv_say(&s, 2, "props.lua describes no model"); parts = 1; } }
    const int have = fv_isname(name) ? fv_stream(dir, name, prop, parts, NULL, NULL, &s) : 0; if (have < 2) fv_say(&s, 2, "stream/%s.%s and stream/%s.ytd are not both there: the game has no model to show", name, prop ? "ydr" : "yft", name);
    return fv_end(&s, have < 2 ? "make the resource again with katana studio fivem make" : "copy the folder to the server's resources and add `ensure <folder>` to server.cfg");
}
static int fv_file(const char *path, const char *out) {      /* check ou open de um arquivo do jogo solto */
    FvSay s = {{0}, 0, 0}; const char *b = strrchr(path, '/'), *e = strrchr(path, '.'); b = b ? b + 1 : path; char (*nm)[64] = calloc(512, 64); if (!nm) abort(); FvTexs t = {0}; FiGot g; memset(&g, 0, sizeof g);
    if (access(path, R_OK)) fv_say(&s, 2, "%s cannot be read", path);
    else if (!strcmp(e, ".ytd")) fi_ytd(path, b, NULL, nm, 512, &s);
    else if (!strcmp(e, ".ymt")) { PvSet v; pv_read(path, b, &v, &s); }
    else {
        fi_check(path, b, out != NULL, &g, &s); char y[4200]; const int hi = e - path > 3 && !strncmp(e - 3, "_hi", 3); snprintf(y, sizeof y, "%.*s.ytd", (int)(e - path - (hi ? 3 : 0)), path); if (strcmp(e, ".ybn")) { const int k = access(y, R_OK) ? 0 : fi_ytd(y, "the .ytd beside it", out ? &t : NULL, nm, 512, &s); fi_needs(&g, nm, k > 0 ? k : 0, b, &s); }
        if (out && g.nm) { if (fi_glb(out, &g, &t)) fv_say(&s, 0, "written: %s", out); else fv_say(&s, 2, "%s cannot be written", out); } else if (out) fv_say(&s, 2, "%s has no triangles to show", b);
    }
    ft_free(&t); fi_drop(&g); free(nm); return fv_end(&s, NULL);
}
/* a malha mais leve do proprio objeto como colisao */
static void fv_selfcol(const FvSrc *g, int level, FvSols *c, FvSay *s) {
    FvSrc one = *g; one.p = malloc(((size_t)g->np + 1) * sizeof *one.p); if (!one.p) abort(); one.np = 0; for (int i = 0; i < g->np; i++) if (g->p[i].level == level) one.p[one.np++] = g->p[i];
    fb_solids(&one, NULL, 0, 1, c, s); free(one.p); if (c->n > 250) fvi_merge(c);
}
/* os arquivos do jogo: malhas, texturas, colisao. want recebe os triangulos gravados; tx, as texturas como entraram */
static int fv_build(const char *glb, const char *dir, const char *name, int prop, const FvModel *m, double mass, FzParts *P, FvTexs *tx, FvSay *s) {
    FvSrc g, x; FvSkel k = {0}; FvSols c = {0}; char p[4200], t[20], sign[4200], er[200] = "", q[90]; int lods = 0, ok = 0, own = 0; P->n = 1; if (!prop) fk_vehicle(m, &k); const FvSkel *kp = prop ? NULL : &k;
    if (!fs_load(glb, kp, !prop, 1, &g, s)) { free(k.b); fs_free(&g); return 0; } if (!prop) fk_boot(&k, &g);
    for (; lods < 4; lods++) { snprintf(t, sizeof t, "_lod%d.glb", lods + 1); if (!fv_beside(glb, t, p, sizeof p)) break; if (!fs_load(p, kp, !prop, 1, &x, s)) { fs_free(&x); break; } fs_join(&g, &x, lods + 1); }
    if (fv_beside(glb, "_col.glb", p, sizeof p)) { if (fs_load(p, kp, !prop, 0, &x, s)) fb_solids(&x, kp, !prop, prop, &c, s); fs_free(&x); }
    else if (prop && !fvi_exact(glb, &g, &c)) { own = 1; fv_selfcol(&g, lods, &c, s); }
    if (prop && c.n > 250) fvi_merge(&c);
    FvUse *u = calloc((size_t)g.nm + 1, sizeof *u); if (!u) abort(); fh_uses(&g, name, !prop, fv_beside(glb, "_sign_1.png", sign, sizeof sign) ? sign : NULL, u, tx, s); if (prop) fz_tex(&g, u, tx, 0, s);
    snprintf(q, sizeof q, "stream/%s.ytd", name); if (!ft_dict(tx, stu_path(dir, q), er, sizeof er)) fv_say(s, 2, "%s: %s", q, er);
    if (!prop && !c.n) fv_say(s, 2, "the collision has no solids"); if (c.n > 250) fv_say(s, 2, "%d solids in the collision: at most 250", c.n);
    if (!s->bad && !prop) {
        uint8_t *skip = calloc((size_t)k.n + 1, 1); if (!skip) abort(); for (int i = 0; i < k.n; i++) skip[i] = !strncmp(k.b[i].name, "wheel_", 6); const int wb = fk_find(&k, "wheel_lf"); int *none = calloc((size_t)g.nm + 1, sizeof *none); if (!none) abort(); fg_mass(&c, &k, mass); ok = 1;
        for (int hi_ = 0; hi_ < (lods ? 2 : 1) && ok; hi_++) {
            FvLod body[4], wheel[4]; memset(body, 0, sizeof body); memset(wheel, 0, sizeof wheel); FgDone d; float dist[4] = {35, 80, 160, 500}; const int nl = hi_ || !lods ? 1 : lods; for (int L = nl - 1; L < 4; L++) dist[L] = 500;
            for (int L = 0; L < nl; L++) { const int lv = hi_ || !lods ? 0 : L + 1; fdl_make(&g, &k, lv, -1, skip, none, &body[L]); fdl_make(&g, &k, lv, wb, NULL, none, &wheel[L]); }
            if (!wheel[0].n) fv_say(s, 2, "no mesh hangs on wheel_lf: the game copies that wheel to the four corners"); if (!body[0].n) fv_say(s, 2, "no mesh besides the wheels");
            snprintf(q, sizeof q, "stream/%s%s.yft", name, hi_ ? "_hi" : ""); if (s->bad || !fg_yft(stu_path(dir, q), name, &g, u, &k, body, wheel, &c, !hi_, dist, &d, er, sizeof er)) { ok = 0; if (er[0]) fv_say(s, 2, "%s: %s", q, er); } else { P->tris[hi_] = d.tris; fv_say(s, 0, "%s: %.1f MB, %d geometries, %d physical groups with %d solids, %d windows that break", q, d.bytes / 1048576.0, d.geos, d.groups, d.childs, d.wins); }
            for (int L = 0; L < 4; L++) { fdl_free(&body[L]); fdl_free(&wheel[L]); }
        }
        free(skip); free(none);
    } else if (!s->bad) {
        const int nl = lods > 3 ? 4 : lods + 1; long tris[4] = {0}, all = 0, left = 0; for (int i = 0; i < g.np; i++) if (g.p[i].level < 4) tris[g.p[i].level] += g.p[i].ni / 3; for (int L = 0; L < nl; L++) all += tris[L];
        int *none = calloc((size_t)g.nm + 1, sizeof *none); if (!none) abort(); double cut = 1, off = 0; snprintf(q, sizeof q, "stream/%s.ydr", name);
        const FvSols no = {0}; int *part = NULL; double cap = .9 * (double)FZ_FILE; float a[3] = {1e9f, 1e9f, 1e9f}, b[3] = {-1e9f, -1e9f, -1e9f}, r2 = 0; for (int i = 0; i < g.np; i++) for (uint32_t v = 0; v < g.p[i].nv; v++) for (int j = 0; j < 3; j++) { a[j] = fminf(a[j], g.p[i].v[v].p[j]); b[j] = fmaxf(b[j], g.p[i].v[v].p[j]); }
        for (int i = 0; i < 3; i++) r2 += (b[i] - a[i]) * (b[i] - a[i]) / 4;
        const float R = sqrtf(r2); const double most = fmin(.002, .0002 * R);      /* o desvio aceito: 2 mm numa casa, menos num objeto pequeno; o que ainda sobra vai em partes */
        P->far = fmaxf(60, fminf(500, 40 * R)); float dist[4]; for (int L = 0; L < 4; L++) dist[L] = L >= nl - 1 ? (float)P->far : fminf((float)P->far, (10 + 6 * R) * (float)(1 << L));
        for (int go = 0;; go++) {      /* grava, e enquanto um arquivo passa do limite tira triangulos que quase nao mudam a forma, e depois divide */
            long mem = 0, tri = 0; double size = 0; int geos = 0; ok = 1;
            for (int k = 0; k < P->n && ok; k++) {
                FvSrc one = g; one.p = malloc(((size_t)g.np + 1) * sizeof *one.p); if (!one.p) abort(); one.np = 0; for (int i = 0; i < g.np; i++) if (!part || part[i] == k) one.p[one.np++] = g.p[i];
                FvLod l[4]; memset(l, 0, sizeof l); for (int L = 0; L < nl; L++) fdl_make(&one, NULL, L, -1, NULL, none, &l[L]); free(one.p);
                FgDone d; FvSols bare = no; char pn[80]; fz_part(name, k, pn, sizeof pn); snprintf(q, sizeof q, "stream/%.60s.ydr", pn); ok = fg_ydr(stu_path(dir, q), pn, &g, u, l, k ? &bare : &c, dist, NULL, P->lo[k], P->hi[k], &d, er, sizeof er) > 0; for (int L = 0; L < 4; L++) fdl_free(&l[L]);
                if (!ok) { fv_say(s, 2, "%s: %s", q, er); break; } const long now = fz_mem(stu_path(dir, q), 0); if (now > mem) mem = now; P->tris[k] = d.tris; tri += d.tris; size += (double)d.bytes; geos += d.geos;
            }
            if (!ok) break;
            if (mem > FZ_FILE && go < 8) {
                const long had = left ? left : all; if (!part && go < 3 && off < most) {
                    double step = 0; cut *= .95 * (double)FZ_FILE / (double)mem; left = 0; for (int L = 0; L < nl; L++) { double e = 0; left += fz_mesh(&g, L, (long)((double)tris[L] * cut), most - off, &e); step = fmax(step, e); }
                    off += step; if (own) { fb_free(&c); fv_selfcol(&g, lods, &c, s); } if (left < had) continue;
                }
                free(part); part = NULL; const int n = fz_deal(&g, cap, &part); cap *= .85; if (n) { P->n = n; continue; } free(part); part = NULL;
            }
            if (left && left < all) fv_say(s, 0, "model: %ld triangles reduced to %ld; the surface moved %.1f mm at most", all, left, off * 1000);
            if (P->n > 1) fv_say(s, 0, "too large for one file: %d models, %s to %s_p%d, which /%s puts together; the collision is in the first", P->n, name, name, P->n, name);
            fv_say(s, 0, "stream/%s.ydr: %.1f MB, %ld triangles, %d geometries, %d levels, collision of %d solids", name, size / 1048576, tri, geos, nl, c.n);
            if (R > 75) fv_say(s, 1, "%.0f m across: a place this large belongs in --kind map, which cuts it in blocks, each with its far version and its collision", 2 * R);
            if (P->n > 1) { memcpy(P->lo[0], a, sizeof a); memcpy(P->hi[0], b, sizeof b); }      /* a primeira responde pelo todo: e ela que pousa no chao */
            break;
        }
        free(part);
        free(none);
    }
    free(u); fb_free(&c); fs_free(&g); free(k.b); return ok;
}
static int fv_interior(const char *glb, const char *out, const char *name, const char *where) {
    FviAt at = {0, 0, 0, 0}; double deg = 0; int used = 0; if (sscanf(where, "%lf , %lf , %lf , %lf%n", &at.x, &at.y, &at.z, &deg, &used) != 4 || where[used] || !(fabs(at.x) <= 16000 && fabs(at.y) <= 16000 && fabs(at.z) <= 3000 && fabs(deg) <= 360)) { fprintf(stderr, "error: --at takes the place in the map as x,y,z,heading, in metres and degrees: --at 1520.5,3100.0,40.2,90\n"); return 2; } at.yaw = deg * .017453292519943;
    FvSay s = {{0}, 0, 0}; FviPlan *p = calloc(1, sizeof *p); FvTexs tx = {0}; if (!p) abort();
    if (!fvi_load(glb, p, &s)) fv_say(&s, 0, "nothing was written");
    else if (fvi_write(p, out, name, &at, &tx, &s)) { char ty[60]; fvi_scripts(p, out, name, &at, &s); snprintf(ty, sizeof ty, "stream/%s.ytyp", name); fvi_check(out, ty, p, NULL, NULL, &s); fv_say(&s, 0, "written: %s (fxmanifest.lua, interior.lua, stream/)", out); }
    fvi_free(p); free(p); ft_free(&tx); return fv_end(&s, s.bad ? "fix the defects above" : "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and type /<name> in the chat; /<name>_room says the room the game sees");
}
static int fv_main(int argc, char **argv) {
    if (argc < 1 || !strcmp(argv[0], "help") || !strcmp(argv[0], "--help")) { fputs(FV_HELP, stdout); return argc < 1 ? 2 : 0; }
    const char *verb = argv[0], *glb = NULL, *out = NULL, *kind = "vehicle", *label = NULL, *where = NULL; FvcOpt wo = {.block = 128, .far = 1500, .tex = 1024, .tris = 150000, .objects = 200}; FvCar c = {.cls = "VC_OFF_ROAD", .audio = NULL, .mass = 2200, .electric = 1, .livery = -1, .color = 0, .rim = 156, .paint = -1}; int matte = 0, rim = -1; PdOpt w; memset(&w, 0, sizeof w); int hold = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i]; if (!strcmp(a, "--petrol")) { c.electric = 0; continue; } if (!strcmp(a, "--matte")) { matte = 1; continue; } if (!strcmp(a, "--hold")) { hold = 1; continue; } if (!strcmp(a, "--two-sided")) { w.two = 1; continue; } if (!strcmp(a, "--level") && i + 1 < argc) { fi_level = atoi(argv[++i]) & 3; continue; } if (a[0] != '-') { if (glb) { fprintf(stderr, "error: too many arguments: %s\n", a); return 2; } glb = a; continue; }
        if (i + 1 >= argc) { fprintf(stderr, "error: %s needs a value, or is not an option\n", a); return 2; } const char *v = argv[++i];
        if (!strcmp(a, "-o")) out = v; else if (!strcmp(a, "--name")) c.name = v; else if (!strcmp(a, "--kind")) kind = v; else if (!strcmp(a, "--label")) label = v; else if (!strcmp(a, "--at")) where = v; else if (!strcmp(a, "--block")) wo.block = (float)atof(v); else if (!strcmp(a, "--far")) wo.far = (float)atof(v); else if (!strcmp(a, "--tex")) wo.tex = atoi(v); else if (!strcmp(a, "--tris")) wo.tris = atoi(v); else if (!strcmp(a, "--objects")) wo.objects = atoi(v); else if (!strcmp(a, "--slot")) w.slot = v; else if (!strcmp(a, "--sex")) w.sex = v; else if (!strcmp(a, "--only")) w.only = v; else if (!strcmp(a, "--bone")) w.bone = v; else if (!strcmp(a, "--fit")) w.fit = v; else if (!strcmp(a, "--class")) c.cls = v; else if (!strcmp(a, "--audio")) c.audio = v; else if (!strcmp(a, "--mass")) c.mass = atof(v); else if (!strcmp(a, "--color")) c.color = atoi(v); else if (!strcmp(a, "--paint") || !strcmp(a, "--rim")) { char *e; const long x = strtol(v + (*v == '#'), &e, 16); if (*e || x < 0 || x > 0xffffff) { fprintf(stderr, "error: %s takes a color as #rrggbb\n", a); return 2; } if (a[2] == 'p') c.paint = (int)x; else rim = (int)x; } else if (!strcmp(a, "--liveries")) c.livery = atoi(v); else { fprintf(stderr, "error: %s is not an option\n", a); return 2; }
    }
    if (!glb) { fputs(FV_HELP, stderr); return 2; }
    const char *ext = strrchr(glb, '.'); const int game = ext && (!strcmp(ext, ".yft") || !strcmp(ext, ".ydr") || !strcmp(ext, ".ytd") || !strcmp(ext, ".ybn") || !strcmp(ext, ".ydd") || !strcmp(ext, ".ymt")), prop = !strcmp(kind, "prop"), inside = !strcmp(kind, "interior"), world = !strcmp(kind, "map"); struct stat st; const int dir = !stat(glb, &st) && S_ISDIR(st.st_mode);
    if (!strcmp(verb, "open")) { if (dir && out) return fv_folder(glb, out); if (!game || !out || !strcmp(ext, ".ytd") || !strcmp(ext, ".ybn") || !strcmp(ext, ".ymt")) { fprintf(stderr, "error: open takes a .yft, .ydr or .ydd, or the folder of an interior, a map, a person or clothes, and -o <file.glb>\n"); return 2; } return fv_file(glb, out); }
    if (!strcmp(verb, "check") && world && !dir) { fprintf(stderr, "error: check of a map takes the resource folder\n"); return 2; }
    const int person = !strcmp(kind, "ped"), wear = !strcmp(kind, "clothes");
    if (!strcmp(verb, "check")) { if (dir) return fv_folder(glb, NULL); if (game) return fv_file(glb, NULL); FvSay s = {{0}, 0, 0}; if (person || wear) { SkSrc S; if (sk_load(glb, &S, &s)) { const int nj = sk_roles(&S); if (!S.skinned) fv_say(&s, 1, "no skin: it can only be a hard piece on one bone (--bone) or a prop"); else if (sk_stand(&S, glb, &s)) fv_say(&s, 0, "person: %d joints with a bone of the game, hip %.2f m above the ground", nj, -S.ground); } sk_free(&S); return fv_end(&s, NULL); } FvModel m; if (inside) { FviPlan *p = calloc(1, sizeof *p); if (!p) abort(); fvi_load(glb, p, &s); fvi_free(p); free(p); return fv_end(&s, NULL); } if (fv_models(glb, !prop, &m, &s)) fv_free(&m); return fv_end(&s, NULL); }
    if (strcmp(verb, "make")) { fprintf(stderr, "error: %s is not a command\n%s", verb, FV_HELP); return 2; }
    if (strcmp(kind, "vehicle") && !prop && !inside && !world && !person && !wear) {
        if (!strcmp(kind, "weapon")) { printf("not available: fivem kind weapon (one that shoots). Missing: the metas of a weapon and a way to confirm them. Nothing was written.\nnext: --kind prop --hold puts the model in the hand; docs/studio/fivem-ped.md, section \"Weapons\"\n"); return 3; }
        fprintf(stderr, "error: --kind takes vehicle, prop, interior, map, ped or clothes\n"); return 2;
    }
    if (!out) { fprintf(stderr, "error: say where to write: -o <folder>\n"); return 2; }
    if (!fv_isname(c.name)) { fprintf(stderr, "error: --name takes small letters, digits and _, at most 20, starting with a letter: it is the spawn name\n"); return 2; }
    if (person || wear) return pd_make(glb, out, c.name, person, &w);
    if (world) {
        double deg = 0; int used = 0, got = where ? sscanf(where, "%lf , %lf , %lf%n , %lf%n", &wo.x, &wo.y, &wo.z, &used, &deg, &used) : 0;
        if (got < 3 || where[used] || !(fabs(wo.x) <= 16000 && fabs(wo.y) <= 16000 && fabs(wo.z) <= 3000 && fabs(deg) <= 360)) { fprintf(stderr, "error: a map needs the place of its origin: --at x,y,z[,heading], in metres and degrees, away from the city of the game: --at -3000,6000,30\n"); return 2; } wo.yaw = deg * .017453292519943;
        if (!(wo.block >= 64 && wo.block <= 512 && wo.tex >= 64 && wo.tex <= 2048 && wo.tris >= 10000 && wo.objects >= 20 && wo.objects <= 5000 && wo.far >= 500 && wo.far <= 5000)) { fprintf(stderr, "error: --block 64 to 512, --tex 64 to 2048, --tris from 10000, --objects 20 to 5000, --far 500 to 5000\n"); return 2; }
        FvSay s = {{0}, 0, 0}; if (fvc_make(glb, out, c.name, &wo, &s)) fv_say(&s, 0, "written: %s (fxmanifest.lua, map.lua, stream/)", out);
        return fv_end(&s, s.bad ? "fix the defects above" : "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and type /<name> in the chat");
    }
    if (inside) { if (!where) { fprintf(stderr, "error: an interior needs its place in the map: --at x,y,z,heading, like --at 1520.5,3100.0,40.2,90 (stand there in the game and read the coordinates)\n"); return 2; } return fv_interior(glb, out, c.name, where); }
    if (!c.audio) c.audio = c.electric ? "raiden" : "sandking";
    if (!fv_word(c.cls) || !fv_word(c.audio)) { fprintf(stderr, "error: --class and --audio take a name of the game, like VC_OFF_ROAD and raiden\n"); return 2; }
    if (!(c.mass >= 100 && c.mass <= 60000)) { fprintf(stderr, "error: --mass is in kg, 100 to 60000\n"); return 2; }
    if (c.paint >= 0) c.color = fv_color(c.paint, matte); if (rim >= 0) c.rim = fv_color(rim, 0);
    if (c.color < 0 || c.color > 160) { fprintf(stderr, "error: --color is a paint number of the game, 0 (black) to 160\n"); return 2; }
    FvSay s = {{0}, 0, 0}; FvModel m; if (!fv_models(glb, !prop, &m, &s)) return fv_end(&s, NULL);
    if (s.bad) { fv_free(&m); fv_say(&s, 0, "nothing was written"); return fv_end(&s, "fix the model first"); }
    FzParts P; memset(&P, 0, sizeof P); FvTexs tx = {0}; StB b = {0};
    if (fv_build(glb, out, c.name, prop, &m, c.mass, &P, &tx, &s)) {
        if (prop) { fv_prop_manifest(&b, c.name); fv_put(out, "fxmanifest.lua", &b, &s); fv_prop_script(&b, c.name, &P); if (hold) fv_hold_script(&b, c.name); fv_put(out, "props.lua", &b, &s); }
        else {
            char p[4200]; if (c.livery < 0) c.livery = fv_beside(glb, "_sign_1.png", p, sizeof p); if (c.livery > 8) c.livery = 8;
            const FvNode *w = fv_node(&m, "wheel_lf"); c.wheel = w ? .68 * w->at[1] : .27; c.label = label && label[0] ? label : c.name; c.m = &m;
            fv_manifest(&b, &c); fv_put(out, "fxmanifest.lua", &b, &s); fv_names(&b, &c); fv_put(out, "names.lua", &b, &s); fv_vehicles(&b, &c); fv_put(out, "data/vehicles.meta", &b, &s); fv_handling(&b, &c); fv_put(out, "data/handling.meta", &b, &s); fv_variations(&b, &c); fv_put(out, "data/carvariations.meta", &b, &s);
        }
        fv_stream(out, c.name, prop, P.n, P.tris, &tx, &s); fv_say(&s, 0, "written: %s (fxmanifest.lua, %s, stream/)", out, prop ? "props.lua" : "names.lua, data/*.meta");
    }
    ft_free(&tx); fv_free(&m);
    return fv_end(&s, s.bad ? "fix the defects above" : prop ? "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and type /<name> in the chat" : "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and spawn it by its name, or type /<name> in the chat");
}
