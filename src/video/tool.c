/* ---------- video/tool.c: ferramenta Video e katana video (docs/video.md) ----------
 * Sem pergunta: metadados, linha do tempo e, com visao, uns poucos quadros pequenos. Com pergunta: os quadros sao vistos fora do contexto
 * da conversa (src/video/ask.c) e so a resposta entra. O Read de um arquivo de video cai no primeiro caso (vd_read). */
static const char CT_VIDEO_DESC[] =
    "Looks at a recorded video file on this machine. With only file_path: length, size, codecs and a timeline of its scenes, with a few small frames if you can see images. "
    "With question: the frames where the picture changes are looked at in groups, outside this conversation, and only the answer comes back, with times. "
    "from and to limit it to a part (seconds or mm:ss): use them for a long video or to look closer. The sound is not heard. "
    "Only finished recordings: no live stream, screen or camera, and no file that is still being recorded.";
static const char CT_VIDEO_PROPS[] =
    "\"file_path\": {\"type\": \"string\", \"description\": \"The video file (mp4, mov, mkv, webm, avi, ts, ...)\"}, "
    "\"question\": {\"type\": \"string\", \"description\": \"What you want to know about the video\"}, "
    "\"from\": {\"type\": \"string\", \"description\": \"Start of the part, for example 90 or 1:30\"}, "
    "\"to\": {\"type\": \"string\", \"description\": \"End of the part\"}, "
    "\"frames\": {\"type\": \"integer\", \"description\": \"At most this many frames (default 36, limit 96)\"}, "
    "\"detail\": {\"type\": \"string\", \"description\": \"low, normal (default) or high: high to read small text, with fewer frames\"}";
static const char CT_VIDEO_REQ[] = "\"file_path\"";

#ifdef _WIN32
static void ct_video(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: not available on Windows yet"); }
static int video_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana video: only on Linux\n"); return 2; }
#else
typedef struct { const char *q, *from, *to; int frames, box, allow_side; } VdReq;
/* prepara a faixa e a analise; 0 = erro em err */
static VdScan *vd_prepare(const char *path, const VdReq *r, VdMeta *m, char *err, size_t ecap) {
    double a = 0, b = m->dur;
    if (r->from && *r->from && (a = vd_time(r->from)) < 0) { snprintf(err, ecap, "from must be a time such as 90 or 1:30"); return NULL; }
    if (r->to && *r->to && (b = vd_time(r->to)) < 0) { snprintf(err, ecap, "to must be a time such as 90 or 1:30"); return NULL; }
    if (m->dur <= 0) { snprintf(err, ecap, "the length of this video is unknown (damaged or unfinished file, or no decoder plugin to probe it)"); return NULL; }
    if (b > m->dur) b = m->dur;
    if (a >= b) { char d[32]; vd_clock(d, sizeof d, m->dur); snprintf(err, ecap, "from must come before to, inside the video (length %s)", d); return NULL; }
    return vd_scan(path, m, a, b, err, ecap);
}
/* poe ate n quadros no resultado, com o instante de cada um; devolve quantos */
static int vd_attach(const char *path, const VdMeta *m, const VdScan *S, int n, int box, char *out, size_t cap) {
    int idx[VD_MAXPICK], k = 0; n = vd_pick(S, n, idx); size_t o = strlen(out);
    for (int i = 0; i < n && !g_stop && o + 300 < cap; i++) {
        VdPic f; char e[600], c[32], mk[80]; if (!vd_frame(path, m, S->s[idx[i]].t, box, &f, e, sizeof e)) continue;
        const int v = vd_register(&f, e, sizeof e); free(f.px); if (v < 0) continue;
        vis_mark(v, mk, sizeof mk); vis_pend(v); vd_clock(c, sizeof c, f.t);
        if (!k) o += (size_t)snprintf(out + o, cap - o, "Frames shown to you:\n");
        o += (size_t)snprintf(out + o, cap - o, "[%s]\n%s\n", c, mk); k++;
    }
    return k;
}
static void vd_run_tool(const char *path, const VdReq *r, char *out, size_t cap) {
    VdMeta m; char err[1400] = "";
    if (!vd_open(path, &m, err, sizeof err)) { snprintf(out, cap, "error: %s", err); return; }
    const char *bn = strrchr(path, '/'); bn = bn ? bn + 1 : path; const int poker = vd_poker(r->q, bn);
    if (poker && time(NULL) - (time_t)m.mtime < VD_POKER_AGE) {
        snprintf(out, cap, "error: poker recordings are only reviewed after the session is over: this file was written less than %d minutes ago. Tell the user to finish the session and ask again later; do not give advice for a hand in progress.", VD_POKER_AGE / 60); return; }
    size_t o = vd_info_text(bn, &m, out, cap);
    VdScan *S = vd_prepare(path, r, &m, err, sizeof err);
    if (!S) { if (r->q && *r->q) { memmove(out + 7, out, o + 1); memcpy(out, "error: ", 7); o += 7; } snprintf(out + o, cap - o, "The pictures were not read: %s", err); return; }
    if (r->q && *r->q) {
        Model *am = g_agent_m; const int side = r->allow_side && vis_ready() && am && !g_in_sub && !g_teacher && am->cfg.chat_fmt == 0;
        if (side) {
            Buf a = {0}; err[0] = 0;
            if (vd_ask(am, g_agent_pos, path, &m, S, r->q, r->frames, r->box, poker, &a, err, sizeof err)) { snprintf(out + o, cap - o, "%.*s", (int)(a.n > 5000 ? 5000 : a.n), a.p); free(a.p); return; }
            free(a.p); snprintf(out, cap, "error: could not look at the video: %s", err); return;
        }
        if (poker) o += (size_t)snprintf(out + o, cap - o, "%s\n", VD_POKER_RULE);
    }
    o += vd_timeline(S, r->q && *r->q ? 16 : 30, out + o, cap - o);
    if (vis_ready() && !g_teacher && (!r->q || !*r->q || !g_in_sub || r->allow_side)) {
        const int want = r->q && *r->q ? 8 : 6, k = vd_attach(path, &m, S, want < r->frames ? want : r->frames, r->q && *r->q ? r->box : 384, out, cap); o = strlen(out);
        if (k && !(r->q && *r->q)) snprintf(out + o, cap - o, "To know more, call Video with file_path and a question (from and to for a part).");
    } else snprintf(out + o, cap - o, "The frames themselves cannot be seen here (no vision model loaded): tell the user what the timeline shows and what it does not.");
}
static void ct_video(const char *js, const char *end, char *out, size_t cap) {
    char *fp = ct_str(js, end, "file_path"), *q = ct_str(js, end, "question"), *a = ct_str(js, end, "from"), *b = ct_str(js, end, "to"), *d = ct_str(js, end, "detail");
    static char abs[4300], res[4300]; char err[1400]; VdReq r = { q, a, b, 0, 512, 1 };
    if (!fp) fp = ct_str(js, end, "path");
    if (d && !strcasecmp(d, "high")) r.box = 1024; else if (d && !strcasecmp(d, "low")) r.box = 384;
    const long long n = ct_int(js, end, "frames", r.box > 512 ? 16 : 36); r.frames = n < 1 ? 1 : n > VD_MAXPICK ? VD_MAXPICK : (int)n;
    if (!fp) snprintf(out, cap, "error: missing file_path");
    else if (strstr(fp, "://")) snprintf(out, cap, "error: Video reads recorded files on this machine, not addresses or live streams");
    else if (!ct_f_abs(fp, abs, sizeof abs, err, sizeof err) || !agent_read_access(abs, 0, res, sizeof res, err, sizeof err)) snprintf(out, cap, "%s", err);
    else vd_run_tool(res, &r, out, cap);
    free(fp); free(q); free(a); free(b); free(d);
}
/* Read de um video (tools/read.c): metadados, linha do tempo e poucos quadros */
static void vd_read(const char *path, char *out, size_t cap) { const VdReq r = { NULL, NULL, NULL, 6, 384, 0 }; vd_run_tool(path, &r, out, cap); }

static int video_usage(void) {
    fprintf(stderr, "usage: katana video info FILE\n       katana video timeline FILE [--from T] [--to T] [--frames N] [--box PIXELS] [--out FOLDER]\n"
                    "       katana video ask MODEL.gguf FILE \"question\" [--from T] [--to T] [--frames N] [--box PIXELS]\n"); return 2;
}
/* teste: uma conversa com imagem continua igual depois de uma pergunta sobre o video (o cache e as posicoes voltam) */
static int vd_holdtest(Model *m, const char *path, const VdMeta *mt, VdReq *r, char *out, size_t cap) {
    VdPic f; char err[600], mk[80], tx[400]; if (!vd_frame(path, mt, 0.5, 256, &f, err, sizeof err)) { printf("holdtest: %s\n", err); return 1; }
    const int k = vd_register(&f, err, sizeof err); free(f.px); if (k < 0) { printf("holdtest: %s\n", err); return 1; }
    vis_mark(k, mk, sizeof mk); snprintf(tx, sizeof tx, "the hello and other %s in the an ou and then more", mk);
    Ids ids = {0}; encode(&m->tk, tx, &ids); const int V = m->cfg.vocab, n = ids.n, nx = ids.ids[0]; float *ref = malloc(sizeof(float) * (size_t)V), *lg; double worst = 0;
    forward_seq(m, ids.ids, n, 0, 1); lg = forward(m, nx, n, 1); memcpy(ref, lg, sizeof(float) * (size_t)V);
    forward_seq(m, ids.ids, n, 0, 1); g_agent_pos = n; vd_run_tool(path, r, out, cap);
    lg = forward(m, nx, n, 1); for (int i = 0; i < V; i++) { const double d = fabs((double)lg[i] - ref[i]); if (d > worst) worst = d; }
    printf("%s\nholdtest: %d tokens set aside, worst difference %.2g, images left %d, lost %d: %s\n", out, n, worst, g_vis.n, g_ctx_lost, worst < 1e-4 && g_vis.n == k + 1 && !g_ctx_lost && strncmp(out, "error:", 6) ? "ok" : "FAILED");
    free(ref); free(ids.ids); return 0;
}
static int video_main(int argc, char **argv) {
    static char out[65536]; char err[1400] = ""; VdReq r = { NULL, NULL, NULL, 0, 512, 1 }; const char *pos[4] = {0}, *dir = NULL; int np = 0; VdMeta m;
    for (int i = 0; i < argc; i++) {
        if (strncmp(argv[i], "--", 2)) { if (np < 4) pos[np++] = argv[i]; continue; }
        if (i + 1 >= argc) return video_usage();
        if (!strcmp(argv[i], "--from")) r.from = argv[++i]; else if (!strcmp(argv[i], "--to")) r.to = argv[++i]; else if (!strcmp(argv[i], "--frames")) r.frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--box")) r.box = atoi(argv[++i]); else if (!strcmp(argv[i], "--out")) dir = argv[++i]; else return video_usage();
    }
    if (r.box < 64 || r.box > 4096 || r.frames < 0 || r.frames > VD_MAXPICK) { fprintf(stderr, "error: --box from 64 to 4096, --frames up to %d\n", VD_MAXPICK); return 2; }
    const int hold = np == 4 && !strcmp(pos[0], "holdtest"), ask = hold || (np == 4 && !strcmp(pos[0], "ask")), tl = np == 2 && !strcmp(pos[0], "timeline");
    if (!ask && !tl && !(np == 2 && !strcmp(pos[0], "info"))) return video_usage();
    const char *path = ask ? pos[2] : pos[1], *bn = strrchr(path, '/'); bn = bn ? bn + 1 : path;
    if (!ask) {
        if (!vd_open(path, &m, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
        vd_info_text(bn, &m, out, sizeof out); fputs(out, stdout); if (!tl) return 0;
        const VdScan *S = vd_prepare(path, &r, &m, err, sizeof err); if (!S) { fprintf(stderr, "error: %s\n", err); return 1; }
        vd_timeline(S, 200, out, sizeof out); fputs(out, stdout);
        int idx[VD_MAXPICK]; const int n = vd_pick(S, r.frames ? r.frames : 12, idx); printf("Key frames:");
        for (int i = 0; i < n; i++) { char c[32]; vd_clock(c, sizeof c, S->s[idx[i]].t); printf(" %s", c); }
        putchar('\n'); if (dir) MKDIR(dir);
        for (int i = 0; dir && i < n; i++) {
            VdPic f; char p[4600]; if (!vd_frame(path, &m, S->s[idx[i]].t, r.box, &f, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
            snprintf(p, sizeof p, "%s/frame-%03d-%.1fs.png", dir, i + 1, f.t); const size_t np2 = (size_t)f.w * f.h; uint8_t *q = xalloc(np2, 4); for (size_t j = 0; j < np2; j++) { memcpy(q + 4 * j, f.px + 3 * j, 3); q[4 * j + 3] = 255; }
            const int ok = rgba_png_write(p, q, f.w, f.h); free(q); free(f.px);
            if (!ok) { fprintf(stderr, "error: cannot write %s\n", p); return 1; }
            printf("%s\n", p);
        }
        return 0;
    }
    static Model md; memset(&md, 0, sizeof md);
    if (!vd_open(path, &m, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }      /* antes de carregar o modelo */
    perfil_apply(pos[1], 0); load_model(&md, pos[1]); print_info(&md); vis_init(&md, pos[1]);
    if (!vis_ready()) { fprintf(stderr, "error: no image input: %s\n", vis_why()); return 1; }
    if (!dl_turn(out, sizeof out, "", "x", 1)) return 1;               /* prepara as pecas do template */
    r.q = pos[3]; if (!r.frames) r.frames = r.box > 512 ? 16 : 36; g_agent_m = &md; g_agent_pos = 0;
    if (hold) return vd_holdtest(&md, path, &m, &r, out, sizeof out);
    vd_run_tool(path, &r, out, sizeof out); puts(out);
    return strncmp(out, "error:", 6) ? 0 : 1;
}
#endif
