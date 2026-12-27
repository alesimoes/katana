/* ---------- ferramenta Render ----------
 * Chama `katana render generate` (src/render/): da imagem de uma vista do modelo 3D (SketchUp) e de um pedido, gera uma imagem realista.
 * Enxuta de proposito: imagem, pedido, motor, saida, briefing. O logo e a composicao ficam no comando (--logo) e no desktop.
 * KATANA_RENDER_BIN troca o executavel chamado (teste sem modelo: tools/tooltest/render.sh). */

static const char CT_RENDER_DESC[] =
    "Generate an image on this machine with a local image model. Any picture: illustration, character, scene, architecture; a reference image is optional. "
    "`brief` is the FINAL prompt, written by you in the engine's language and style; the engine does not rewrite, translate or add anything. "
    "stable (default, fast preview): short English tags or phrases separated by commas, subject and style first, up to ~290 tokens (~200 words). "
    "flux (high definition): English prose, subject and style first, up to ~500 tokens (~350 words). "
    "A brief over the limit is REFUSED, never cut: you get `error: the brief has N tokens, the limit for <engine> is L ...`; rewrite it shorter and call again. "
    "Colours: use plain colour names (burgundy, slate blue-grey, cream), never hex or RGB numbers: the image model does not read them; keep the user's own words for materials and objects, do not rename or reinterpret them, and do not invent a room type. "
    "`image` (PNG or JPEG) is optional: a view, sketch or photo the picture should follow; leave it out to draw from the text alone. `brief` may also be the path of an existing text file with the prompt. "
    "Follow-up about a picture already made (darker, another style, the same character from the side, the final version): pass `from`=\"last\" or its number and write in `brief` the WHOLE new prompt, "
    "the scene of the previous one with the change in it; engine, size and pictures carry over. Every image keeps its number, prompt, seed, size and file, and no earlier file is overwritten. "
    "To change only one part of a picture (remove or replace an object, redo an area) pass the picture (`from` or `image`) with `region` or `mask`; to widen the picture pass `expand`: "
    "only that area is drawn again, following `brief` (describe what should be there), and the rest stays pixel for pixel. "
    "Flow: preview with stable first, show the result and ASK the user whether it is approved; call flux only after the user approves (`from`=\"last\", more steps and a larger size for the final), "
    "never stable then flux in the same answer. If the user asks directly for the final or high definition, go straight to flux. "
    "It takes minutes (stable about 25 s to a few minutes, flux longer): tell the user before calling. Returns the path of the image written and which backend ran; tell the user the path.";
static const char CT_RENDER_PROPS[] =
    "\"request\": {\"type\": \"string\", \"description\": \"Optional short text in the user's words; with brief it is appended to the prompt as written, alone it is the whole request.\"}, "
    "\"image\": {\"type\": \"string\", \"description\": \"Optional path of a reference image (PNG or JPEG) the picture follows.\"}, "
    "\"from\": {\"type\": \"string\", \"description\": \"Start from an earlier image: \\\"last\\\", its number, or the path of an image file. Its prompt, size and engine are used for whatever you leave out.\"}, "
    "\"strength\": {\"type\": \"number\", \"description\": \"Only stable with from or image: how much may change, 0.1 (almost the same picture) to 1 (only the prompt and seed of the earlier image, not its pixels: use it for another pose or angle). Default with from: 0.6.\"}, "
    "\"seed\": {\"type\": \"integer\", \"description\": \"Optional. The same seed, prompt and size give the same picture. Default: a new one each time, so repeating a call gives another variation.\"}, "
    "\"region\": {\"type\": \"string\", \"description\": \"Redraw only this rectangle of the picture: x,y,width,height in percent of the picture (0 to 100), for example 50,0,50,100 for the right half. Needs from or image.\"}, "
    "\"mask\": {\"type\": \"string\", \"description\": \"Path of a mask image for the picture: white is redrawn, black is kept. Use it instead of region when the user gives a mask file.\"}, "
    "\"expand\": {\"type\": \"string\", \"description\": \"Widen the picture and draw the new area: left,top,right,bottom in percent of the picture side (0 to 200), for example 25,0,25,0 for a wider picture. Needs from or image.\"}, "
    "\"engine\": {\"type\": \"string\", \"description\": \"stable (fast preview, default) or flux (final quality).\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Path of the PNG to write (default: next to the image, with -render-<engine> in the name; numbered if it exists).\"}, "
    "\"brief\": {\"type\": \"string\", \"description\": \"The final prompt you wrote, in the engine's style and within its limit (see the tool description), or the path of a file with it.\"}, "
    "\"size\": {\"type\": \"string\", \"description\": \"Optional WIDTHxHEIGHT, multiples of 64, for example 1024x576. Default: the proportion of the image, 576 on the long side.\"}, "
    "\"steps\": {\"type\": \"integer\", \"description\": \"Optional number of steps (flux 1 to 8, default 4; stable with LCM default 4).\"}";
static const char CT_RENDER_REQ[] = "";

/* texto de um arquivo de briefing (ate 60000 bytes), em memoria nova; NULL se nao abre */
static char *render_read(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    char *t = xalloc(60001, 1); const size_t n = fread(t, 1, 60000, f); fclose(f); t[n] = 0;
    return t;
}
/* `from` aponta para a imagem de que esta parte: uma da lista da conversa, ou um arquivo de imagem qualquer. 0 = erro em out */
static int render_from(const char *spec, ImgRec *b, char *out, size_t cap) {
    const ImgRec *r = img_find(spec);
    if (r) { *b = *r; return 1; }
    memset(b, 0, sizeof *b); b->seed = -1;
    struct stat st;
    if (stat(spec, &st) == 0 && S_ISREG(st.st_mode) && strlen(spec) < 300) { img_recipe(spec, b); img_abs(spec, b->path, sizeof b->path); return 1; }
    Buf l = {0};
    if (img_list(&l, 0, 6)) snprintf(out, cap, "error: no image \"%.200s\" in this conversation. The images are:\n%s", spec, l.p);
    else snprintf(out, cap, "error: no image was made in this conversation yet, so there is nothing to start from: leave `from` out, or give the path of an image file");
    free(l.p);
    return 0;
}
static int render_r64(int v) { v = (v + 32) / 64 * 64; return v < 64 ? 64 : v > 2048 ? 2048 : v; }

/* 1 = os modelos do motor estao na maquina (stable: Stable Diffusion; flux: FLUX.2 klein); usado pela nota do prompt do agente */
static int render_have(int flux) {
    char p[4200]; struct stat st;
    snprintf(p, sizeof p, flux ? "%s/flux2klein/gguf/flux-2-klein-4b-Q4_K_M.gguf" : "%s/render/sd15-realistic-vision.gguf", models_dir());
    return stat(p, &st) == 0;
}

/* A VRAM do agente para o subprocesso de imagem: o agente grava o contexto (KV + estado do DeltaNet, pfx_save como o delegate),
 * solta a placa (gpu_suspend), e depois do subprocesso a recompoe e le o contexto de volta. Qualquer falha antes de soltar: segue
 * como antes (a imagem na CPU, com aviso). Se o contexto nao voltar, g_ctx_lost manda o laco recalcular a conversa.
 * Modelo cujo contexto tem casa na RAM (gpu_ctx_in_ram: qwen4exp): nada vai ao disco, o gpu_suspend traz o estado da placa
 * para a RAM e o contexto vale na volta, com a placa recomposta ou nao. */
typedef struct { int on, saved, ram, pos, ngl, esz, backend; uint64_t key; double t_susp; } RenderGpu;
static void render_gpu_release(RenderGpu *r) {
    memset(r, 0, sizeof *r);
    Model *m = g_agent_m;
    const char *k = getenv("KATANA_RENDER_KEEP_GPU");
    if (!m || g_in_sub || (k && atoi(k))) return;
    if (!gpu_suspendable(m)) { if (gpu.vk) fprintf(stderr, "[render: a GPU do agente nao pode ser solta neste modo; a imagem pode cair na CPU]\n"); return; }
    const double t0 = now_sec();
    r->pos = g_agent_pos;
    r->ram = gpu_ctx_in_ram(m);
    if (!r->ram && r->pos > 0 && pfx_geom(m, &r->ngl, &r->esz, &r->backend)) {
        r->key = 0x5245444552000000ULL ^ ((uint64_t)getpid() << 20) ^ (uint64_t)r->pos;
        r->saved = pfx_save(m, r->key, r->pos, r->ngl, r->esz, r->backend);
    }
    if (!r->ram) snap_hold();
    if (!gpu_suspend(m)) { if (!r->ram) snap_release(1, r->pos); if (r->saved) { char p[1000]; pfx_path(p, sizeof p, r->key, 0); remove(p); } r->saved = 0; fprintf(stderr, "[render: nao consegui soltar a GPU do agente; a imagem pode cair na CPU]\n"); return; }
    r->on = 1; r->t_susp = now_sec() - t0;
    fprintf(stderr, "[render: GPU do agente liberada em %.1f s (contexto de %d tokens %s)]\n", r->t_susp, r->pos, r->ram ? "mantido na RAM" : r->saved ? "guardado" : "sera recalculado");
}
static void render_gpu_restore(RenderGpu *r) {
    if (!r->on) return;
    Model *m = g_agent_m;
    const double t0 = now_sec();
    const int gok = gpu_resume(m);
    if (r->ram) {       /* o contexto nunca saiu da RAM: nada a ler de volta, nada a recalcular */
        fprintf(stderr, "[render: GPU do agente %s em %.1f s; contexto mantido na RAM]\n", gok ? "recomposta" : "NAO voltou (geracao na CPU ate a placa liberar)", now_sec() - t0);
        return;
    }
    int back = 0;
    if (r->saved) {
        int ngl, esz, backend;
        if (pfx_geom(m, &ngl, &esz, &backend) && ngl == r->ngl && esz == r->esz && backend == r->backend) back = pfx_load(m, r->key, r->pos, ngl, esz, backend);
        char p[1000]; pfx_path(p, sizeof p, r->key, 0); remove(p);
    }
    snap_release(back, r->pos);
    if (!back) g_ctx_lost = 1;
    fprintf(stderr, "[render: GPU do agente %s em %.1f s; contexto %s]\n", gok ? "recomposta" : "NAO voltou ao grafo completo (modo hibrido)", now_sec() - t0, back ? "carregado de volta" : "sera recalculado");
}

#ifndef _WIN32
static void ct_render(const char *js, const char *end, char *out, size_t cap) {
    char *req = ct_str(js, end, "request"), *img = ct_str(js, end, "image"), *eng = ct_str(js, end, "engine"), *dst = ct_str(js, end, "out"), *brf = ct_str(js, end, "brief"), *siz = ct_str(js, end, "size");
    char *frm = ct_str(js, end, "from"), *str = ct_str(js, end, "strength"), *text = NULL; long long seed = ct_int(js, end, "seed", -1);
    char *msk = ct_str(js, end, "mask"), *reg = ct_str(js, end, "region"), *exp = ct_str(js, end, "expand");      /* edicao localizada: so a regiao e refeita (render/sdmask.c) */
    const int edit = (msk && msk[0]) || (reg && reg[0]) || (exp && exp[0]);
    ImgRec base; memset(&base, 0, sizeof base); int kin = 0, pixels = 0;      /* base: a imagem de que esta parte; pixels: ela entra como referencia; kin: deduzida, sem `from` */
    double strength = str ? atof(str) : 0;
    char *res = NULL, tmpb[64] = ""; long long stp = ct_int(js, end, "steps", 0);
    out[0] = 0;
    if (frm && frm[0] && !render_from(frm, &base, out, cap)) goto done;
    if (!eng || !eng[0]) { free(eng); eng = strdup(!strcmp(base.engine, "flux") ? "flux" : "stable"); }
    if (strcmp(eng, "stable") && strcmp(eng, "flux")) { snprintf(out, cap, "error: engine must be stable or flux, not \"%.30s\"", eng); goto done; }
    if ((!req || !req[0]) && (!brf || !brf[0]) && !base.prompt[0]) { snprintf(out, cap, "error: give a brief (the briefing text you write) or a request (what the image should look like)"); goto done; }
    if (req && strlen(req) > 3000) { snprintf(out, cap, "error: request is too long (3000 characters at most); put the long text in brief"); goto done; }
    if (brf && strlen(brf) > 60000) { snprintf(out, cap, "error: brief is too long (60000 characters at most)"); goto done; }
    if (!getenv("KATANA_RENDER_BIN") && !render_have(!strcmp(eng, "flux"))) { snprintf(out, cap, "error: the %s models are not installed on this machine (%s/%s)", eng, models_dir(), !strcmp(eng, "flux") ? "flux2klein/gguf" : "render"); goto done; }
    if (siz && siz[0]) { int w = 0, h = 0; char x; if (sscanf(siz, "%d%c%d", &w, &x, &h) != 3 || (x != 'x' && x != 'X') || w < 64 || h < 64 || w > 2048 || h > 2048 || w % 64 || h % 64) { snprintf(out, cap, "error: size must be WIDTHxHEIGHT with both multiples of 64 (64 to 2048), for example 1024x576"); goto done; } }
    if (stp && (stp < 1 || stp > (!strcmp(eng, "flux") ? 8 : 200))) { snprintf(out, cap, "error: steps must be 1 to %d for %s", !strcmp(eng, "flux") ? 8 : 200, eng); goto done; }
    if (str && str[0] && (strength <= 0 || strength > 1)) { snprintf(out, cap, "error: strength must be above 0 and at most 1"); goto done; }
    if (img && img[0] && access(img, R_OK) != 0) { snprintf(out, cap, "error: cannot read the image %.300s", img); goto done; }
    if (((msk && msk[0]) != 0) + ((reg && reg[0]) != 0) + ((exp && exp[0]) != 0) > 1) { snprintf(out, cap, "error: give only one of region, mask and expand"); goto done; }
    if (msk && msk[0] && access(msk, R_OK) != 0) { snprintf(out, cap, "error: cannot read the mask %.300s", msk); goto done; }
    if ((reg && reg[0]) || (exp && exp[0])) {      /* quatro numeros separados por virgula; o motor confere os limites */
        const char *v = reg && reg[0] ? reg : exp; double a, b, c, d; char x;
        if (sscanf(v, "%lf , %lf , %lf , %lf %c", &a, &b, &c, &d, &x) != 4) { snprintf(out, cap, "error: %s must be four numbers in percent separated by commas, for example %s", reg && reg[0] ? "region" : "expand", reg && reg[0] ? "50,0,50,100 (x,y,width,height)" : "25,0,25,0 (left,top,right,bottom)"); goto done; }
    }
    /* brief: texto de varias linhas (ou longo) vai para um arquivo temporario; senao e o caminho de um arquivo existente */
    const int is_file = brf && brf[0] && !strchr(brf, '\n') && strlen(brf) <= 240 && access(brf, R_OK) == 0;
    if (brf && brf[0]) text = is_file ? render_read(brf) : strdup(brf);
    if (!base.path[0] && text && !(img && img[0]) && seed < 0) {      /* o modelo nao disse `from`, mas o texto e outra versao da ultima imagem: a semente e o tamanho dela valem */
        const ImgRec *l = img_last();
        if (l && l->prompt[0] && img_is_kin(text, l->prompt)) { base = *l; kin = 1; }
    }
    if (base.path[0]) {
        /* o texto final: sem brief, o da imagem anterior com o pedido na frente; um brief que so diz a mudanca tambem nao pode perder a cena */
        const char *add = text && text[0] ? text : req && req[0] ? req : NULL;
        if (base.prompt[0] && !kin && (!text || !text[0] || img_is_change(text, base.prompt))) {
            const size_t n = strlen(base.prompt) + (add ? strlen(add) : 0) + (text && req ? strlen(req) : 0) + 8;
            char *t = xalloc(n, 1);
            if (text && text[0] && req && req[0]) snprintf(t, n, "%s, %s, %s", text, req, base.prompt);
            else snprintf(t, n, "%s%s%s", add ? add : "", add ? ", " : "", base.prompt);
            free(text); text = t; free(req); req = NULL;
            free(brf); brf = strdup(text);
        }
        const int same = text && !strcmp(text, base.prompt) && !(req && req[0]), have = access(base.path, R_OK) == 0;
        /* deduzida: so o flux depois de uma previa (a versao final) usa os pixels; pedido explicito: usa, menos com strength 1 (outra pose, so a receita) */
        pixels = have && !(img && img[0]) && (edit ? 1 : kin ? !strcmp(eng, "flux") && strcmp(base.engine, "flux") : !strcmp(eng, "flux") || strength < 1);
        if (pixels) { free(img); img = strdup(base.path); if (!strcmp(eng, "stable") && strength <= 0 && !edit) strength = 0.6; }
        else if (seed < 0 && !same && base.seed > 0) seed = base.seed;      /* so o que o texto muda deve mudar; texto igual: outra variacao */
        if ((!siz || !siz[0]) && base.w > 0 && base.h > 0) { free(siz); siz = xalloc(40, 1); snprintf(siz, 40, "%dx%d", render_r64(base.w), render_r64(base.h)); }
    }
    if (edit && !(img && img[0])) { snprintf(out, cap, "error: region, mask and expand change a picture that exists: pass it with from (\"last\" or its number) or image"); goto done; }
    if (seed < 0) seed = img_new_seed();
    if (brf && brf[0]) {
        if (strchr(brf, '\n') || strlen(brf) > 240 || access(brf, R_OK) != 0) {      /* texto (uma linha ou varias) ou caminho de arquivo que existe */
            snprintf(tmpb, sizeof tmpb, "/tmp/katana-brief-XXXXXX");
            const int fd = mkstemp(tmpb);
            if (fd < 0) { tmpb[0] = 0; snprintf(out, cap, "error: cannot write the brief to a temporary file"); goto done; }
            const size_t bl = strlen(brf); const ssize_t wn = write(fd, brf, bl); close(fd);
            if (wn < 0 || (size_t)wn != bl) { snprintf(out, cap, "error: cannot write the brief to a temporary file"); goto done; }
        }
    }
    char target[1200];
    if (dst && dst[0]) { snprintf(target, sizeof target, "%s", dst); if (img_by_path(target)) img_free_name(target, sizeof target); }      /* uma imagem da conversa nunca e apagada pela seguinte */
    else if (pixels) {      /* na pasta da imagem de partida */
        snprintf(target, sizeof target, "%s", img);
        char *sl = strrchr(target, '/'); if (sl) sl[1] = 0; else target[0] = 0;
        snprintf(target + strlen(target), sizeof target - strlen(target), "render-%s.png", eng); img_free_name(target, sizeof target);
    }
    else if (img && img[0]) {
        snprintf(target, sizeof target, "%s", img);
        char *dot = strrchr(target, '.'); if (dot && !strchr(dot, '/')) *dot = 0;
        snprintf(target + strlen(target), sizeof target - strlen(target), "-render-%s.png", eng); img_free_name(target, sizeof target);
    } else { snprintf(target, sizeof target, "render-%s.png", eng); img_free_name(target, sizeof target); }
    if (img && img[0] && !strcmp(img, target)) { snprintf(out, cap, "error: out is the same file as image; the view is never overwritten"); goto done; }
    {
        const char *bin = getenv("KATANA_RENDER_BIN"); char self[1100];
        if (!bin || !bin[0]) { const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) { snprintf(out, cap, "error: cannot find the katana executable"); goto done; } self[n] = 0; bin = self; }
        char qb[1200], qi[1200], qo[1200], qf[1200], qr[6200], qm[1200], cmd[12000];
        if (!shq(bin, qb, sizeof qb) || !shq(target, qo, sizeof qo)) { snprintf(out, cap, "error: path too long"); goto done; }
        int n = snprintf(cmd, sizeof cmd, "%s render generate --seed %lld --engine %s", qb, seed, eng);
        if (img && img[0]) { if (!shq(img, qi, sizeof qi)) { snprintf(out, cap, "error: path too long"); goto done; } n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --init %s", qi); }
        if (edit) {
            const char *v = msk && msk[0] ? msk : reg && reg[0] ? reg : exp;
            if (strlen(v) > 300 || !shq(v, qm, sizeof qm)) { snprintf(out, cap, "error: path too long"); goto done; }
            n += snprintf(cmd + n, sizeof cmd - (size_t)n, " %s %s", msk && msk[0] ? "--mask" : reg && reg[0] ? "--mask-box" : "--outpaint", qm);
        }
        if (brf && brf[0]) { if (!shq(tmpb[0] ? tmpb : brf, qf, sizeof qf)) { snprintf(out, cap, "error: path too long"); goto done; } n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --brief %s", qf); }
        if (req && req[0]) { if (!shq(req, qr, sizeof qr)) { snprintf(out, cap, "error: request too long"); goto done; } n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --nl %s", qr); }
        if (siz && siz[0]) { char sz[40]; snprintf(sz, sizeof sz, "%s", siz); for (char *c = sz; *c; c++) if (*c == 'X') *c = 'x'; n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --size %s", sz); }
        int lcm = 0;
        if (!strcmp(eng, "stable")) {      /* previa rapida: LCM (4 passos) quando o modelo existe */
            char lp[4200]; snprintf(lp, sizeof lp, "%s/render/sd15-realistic-vision-lcm.gguf", models_dir());
            lcm = access(lp, R_OK) == 0;
            if (img && img[0] && strength > 0) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --strength %.2f", strength);
            if (lcm && pixels && !stp) stp = 8;      /* so a parte `strength` dos passos roda: com 4 sobravam 2 */
        }
        if (stp) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --steps %lld", stp);
        if (lcm) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --lcm");
        snprintf(cmd + n, sizeof cmd - (size_t)n, " --out %s 2>&1 </dev/null", qo);
        int rc; size_t rn;
        RenderGpu rg; render_gpu_release(&rg);
        res = run_capture(cmd, 200000, &rc, &rn);
        render_gpu_restore(&rg);
        if (!res) { snprintf(out, cap, "error: could not start the render"); goto done; }
        const char *tail = tail_lines(res, rn, 6, 900);
        struct stat st;
        const char *refusal = rc != 0 ? strstr(res, "error: the brief has ") : NULL;            /* o motor recusou o briefing (passou do limite): devolve so essa linha, o modelo reescreve mais curto */
        if (refusal) { size_t k = 0; while (refusal[k] && refusal[k] != '\n' && k < 600) k++; snprintf(out, cap, "%.*s", (int)k, refusal); }
        else if (rc != 0) snprintf(out, cap, "error: render failed (exit code %d): %.900s", rc, tail);
        else if (stat(target, &st) != 0 || st.st_size <= 0) snprintf(out, cap, "error: the render finished but %.300s was not written: %.600s", target, tail);
        else {
            char ap[1300]; if (target[0] != '/' && getcwd(ap, 900)) snprintf(ap + strlen(ap), sizeof ap - strlen(ap), "/%s", target); else snprintf(ap, sizeof ap, "%s", target);
            char used[240]; const char *tag = !strcmp(eng, "flux") ? "[flux] usado:" : "[stable] usado:";
            used[0] = 0; const char *u = strstr(res, tag);           /* o motor diz quem processou de fato (cpu, cuda ou vulkan) */
            if (u) { size_t k = 0; while (u[k] && u[k] != '\n' && k < sizeof used - 1) { used[k] = u[k]; k++; } used[k] = 0; }
            else snprintf(used, sizeof used, "%s unknown", tag);
            /* o motor diz quantos tokens o prompt usou ("[brief] <motor> tokens N/B") */
            char bl[240] = "";
            { const char *q = strstr(res, "[brief] "); 
              while (q) {
                  const char *eol = strchr(q, '\n'); size_t k = eol ? (size_t)(eol - q) : strlen(q);
                  const char *t = strstr(q, " tokens "); const int isTok = t && t < q + k && !strncmp(q + 8, eng, strlen(eng));
                  if (isTok) { int u2 = 0, b2 = 0; if (sscanf(t + 8, "%d/%d", &u2, &b2) == 2) snprintf(bl, sizeof bl, "\nbrief: %d/%d tokens", u2, b2); }
                  q = eol ? strstr(eol, "[brief] ") : NULL;
              } }
            /* a imagem entra na lista da conversa (images.c): o texto que o motor usou de fato vem da receita gravada no PNG; sem ela, o que foi pedido */
            ImgRec nr; memset(&nr, 0, sizeof nr);
            img_recipe(target, &nr);
            if (!nr.prompt[0]) snprintf(nr.prompt, sizeof nr.prompt, "%s%s%s", text ? text : "", text && text[0] && req && req[0] ? "\n" : "", req ? req : "");
            if (!nr.w && siz && siz[0]) sscanf(siz, "%d%*c%d", &nr.w, &nr.h);
            const ImgRec *l = img_last();
            nr.id = l ? l->id + 1 : 1; nr.from = base.id; nr.seen = 1; nr.seed = seed; nr.t = (long long)time(NULL);
            nr.steps = stp ? (int)stp : lcm || !strcmp(eng, "flux") ? 4 : 20;
            nr.strength = !strcmp(eng, "stable") && img && img[0] ? strength : 0;
            snprintf(nr.engine, sizeof nr.engine, "%s", eng); snprintf(nr.path, sizeof nr.path, "%.399s", ap);
            if (img && img[0] && !pixels) img_abs(img, nr.ref, sizeof nr.ref);
            img_put(&nr);
            char how[200] = "", pt[720], sz[40] = "";
            if (nr.w > 0 && nr.h > 0) snprintf(sz, sizeof sz, "%dx%d, ", nr.w, nr.h);
            if (edit && base.id) snprintf(how, sizeof how, ", image #%d with %s", base.id, exp && exp[0] ? "the canvas widened; the original part is kept as it was" : "only the marked area drawn again; the rest is kept as it was");
            else if (edit) snprintf(how, sizeof how, ", %s", exp && exp[0] ? "the canvas widened; the original part is kept as it was" : "only the marked area drawn again; the rest is kept as it was");
            else if (base.id && pixels) snprintf(how, sizeof how, ", changed from image #%d", base.id);
            else if (base.id) snprintf(how, sizeof how, ", another version of image #%d (its prompt and size; its pixels were not used)", base.id);
            fc_cut(pt, sizeof pt, nr.prompt);
            snprintf(out, cap, "rendered with %s: %s (%lld bytes)%s\n%s\nimage #%d%s: %sseed %lld, %d steps\nprompt used: %s%s\n"
                     "[katana: the image is ready and the interface shows it from this result; do not run anything else to display it. Tell the user the path and ask if it is approved. "
                     "A change to it: Render with from=\"%d\" and the whole new prompt in brief.]",
                     eng, ap, (long long)st.st_size, bl, used, nr.id, how, sz, seed, nr.steps, pt, strlen(nr.prompt) >= sizeof pt ? "..." : "", nr.id);
        }
    }
done:
    if (tmpb[0]) unlink(tmpb);
    free(req); free(img); free(eng); free(dst); free(brf); free(siz); free(res); free(frm); free(str); free(text); free(msk); free(reg); free(exp);
}
#else
/* a chamada do subprocesso usa /proc/self/exe, sh e /tmp: ainda nao portada */
static void ct_render(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: not available on Windows yet"); }
#endif
