/* ---------- estudio, ver: o pedido, a folha e a pagina (docs/studio/view.md) ----------
 * view_make segue o contrato de studio/api.h. O pedido (spec) e um objeto pequeno:
 *   {"kind":"sheet","glb":"parts/hero.glb"}   seis vistas; "views":["front",[30,15]], "mode", "focus":"head", "bones":true, "animation":"walk", "time":0.4, "tile":448
 *   {"kind":"turntable", "frames":8}          a volta inteira; "moving":true grava um PNG animado
 *   {"kind":"animation","animation":"walk"}   a animacao em quadros (de uma vista); "moving":true idem
 *   {"kind":"page"}                           pagina .html com o modelo dentro, para o dono girar no navegador
 * got->note traz em texto o que foi medido na imagem: quem nao ve imagens tambem fica sabendo se algo esta errado. */
#if defined(__has_include)
#if __has_include("studio/view/page.inc")
#include "studio/view/page.inc"
#define VIEW_HAVE_PAGE 1
#endif
#endif
#ifndef VIEW_HAVE_PAGE
static const char VIEW_PAGE_B64[] = "";
#endif
#define VW_MAXF 36
typedef struct { char name[32]; float yaw, pitch; int ortho, free_; float eye[3], at[3], fov; } VwView;
static const VwView VW_VIEWS[] = {      /* a esquerda e a do personagem, que olha para +Z: camera em +X */
    { "front", 0, 0, 1 }, { "left", 90, 0, 1 }, { "back", 180, 0, 1 }, { "right", 270, 0, 1 }, { "top", 0, 90, 1 }, { "bottom", 0, -90, 1 }, { "three_quarter", 35, 18, 0 }, { "back_three_quarter", 215, 18, 0 } };

static int vw_no(StGot *g, const char *next, const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(g->error, sizeof g->error, fmt, a); va_end(a); snprintf(g->next, sizeof g->next, "%s", next); return 0; }
static int vw_has_ci(const char *s, const char *q) { const size_t n = strlen(q); for (; *s; s++) { size_t i = 0; while (i < n && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)q[i])) i++; if (i == n) return 1; } return 0; }
static int vw_eq_ci(const char *a, const char *b) { return strlen(a) == strlen(b) && vw_has_ci(a, b); }
static int vw_ext(const char *p, const char *e) { const size_t a = strlen(p), b = strlen(e); return a > b && vw_eq_ci(p + a - b, e); }

/* vertices do no pedido (osso ou malha, com os filhos dele); NULL = nome nao achado */
static uint8_t *vw_focus(const VwScene *s, const VwGeo *g, const char *q) {
    int best = -1; for (int i = 0; i < s->nnode; i++) if (vw_eq_ci(s->node[i].name, q)) { best = i; break; }
    if (best < 0) for (int a = 0; a < s->nord; a++) { const int i = s->order[a]; if (vw_has_ci(s->node[i].name, q)) { best = i; break; } }      /* o mais perto da raiz */
    if (best < 0) return NULL;
    uint8_t *in = xalloc((size_t)s->nnode + 1, 1), *v = xalloc((size_t)g->nv + 1, 1); long n = 0; in[best] = 1;
    for (int a = 0; a < s->nord; a++) { const int i = s->order[a], p = s->node[i].parent; if (p >= 0 && in[p] && strncmp(s->node[i].name, "prop_", 5)) in[i] = 1; }      /* a arma na mao nao conta: o foco na mao mostra a mao de perto */
    for (int k = 0; k < g->ninst; k++) {
        const VwInst *I = &g->inst[k]; const VwPrim *p = &s->prim[I->prim]; const int sk = s->node[I->node].skin;
        for (int i = 0; i < p->nv; i++) {
            int hit = in[I->node];
            if (!hit && sk >= 0 && p->jnt) { int b = 0; for (int q2 = 1; q2 < 4; q2++) if (p->wgt[i * 4L + q2] > p->wgt[i * 4L + b]) b = q2; const int j = p->jnt[i * 4L + b]; hit = j < s->skin[sk].n && s->skin[sk].joint[j] >= 0 && in[s->skin[sk].joint[j]]; }
            if (hit) { v[I->v0 + (uint32_t)i] = 1; n++; }
        }
    }
    free(in); if (!n) { free(v); return NULL; }
    return v;
}
/* camera que enquadra os vertices escolhidos em todos os quadros; devolve a meia altura (ortografica) para a escala comum */
static float vw_fit(const VwGeo *g, int ng, const uint8_t *sel, VwV3 c, float yaw, float pitch, int ortho, float aspect, VwCam *cam) {
    const float y = yaw * 0.0174532925f, p = pitch * 0.0174532925f; memset(cam, 0, sizeof *cam); cam->ortho = ortho;
    cam->fw = fabsf(pitch) > 89.9f ? vw_v3(0, pitch > 0 ? -1.f : 1.f, 0) : vw_v3(-sinf(y) * cosf(p), -sinf(p), -cosf(y) * cosf(p));
    cam->eye = c; cam->tx = cam->ty = 1; cam->w = cam->h = 1; vw_cam_done(cam, 0, 1);      /* so para os eixos */
    const float tn = 0.2126f; float hy = 1e-6f, D = 1e-6f;      /* perspectiva de 24 graus */
    for (int k = 0; k < ng; k++) for (int i = 0; i < g[k].nv; i++) if (!sel || sel[i]) {
        const VwV3 d = vw3_sub(g[k].p[i], c); const float a = fabsf(vw3_dot(d, cam->sx)) / aspect, b = fabsf(vw3_dot(d, cam->sy)), m = a > b ? a : b, e = m * 1.09f / tn - vw3_dot(d, cam->fw);
        if (m > hy) hy = m;
        if (e > D) D = e;
    }
    hy *= 1.09f; if (ortho) { cam->ty = hy; cam->tx = hy * aspect; } else { cam->ty = tn; cam->tx = tn * aspect; cam->eye = vw3_sub(c, vw3_mul(cam->fw, D)); }
    return hy;
}
static void vw_list(char *o, size_t cap, const VwScene *s, int what) {      /* nomes para uma mensagem de erro: 0 animacoes, 1 ossos ou nos */
    size_t k = 0; o[0] = 0; int n = 0;
    for (int a = 0; a < (what ? s->nord : s->nanim) && k + 40 < cap; a++) { const int i = what ? s->order[a] : a; if (what && s->nskin && !s->node[i].is_joint) continue; k += (size_t)snprintf(o + k, cap - k, "%s%.30s", n++ ? ", " : "", what ? s->node[i].name : s->anim[i].name); }
}

static int vw_page(const StAsk *ask, StGot *got, const char *glb) {
    if (!VIEW_PAGE_B64[0]) return vw_no(got, "build with build.sh", "this build has no viewer page");
    if (!vw_ext(ask->out, ".html")) return vw_no(got, "write the page to a file ending in .html", "kind page writes HTML, not %.80s", ask->out);
    VwScene *s = xalloc(1, sizeof *s);
    if (!vw_load(s, glb)) { char e[300]; snprintf(e, sizeof e, "%s", s->err); vw_free(s); free(s); return vw_no(got, "give a valid GLB file in \"glb\"", "glb: %s", e); }
    if (s->filen < 4 || memcmp(s->file, "glTF", 4)) { vw_free(s); free(s); return vw_no(got, "give a .glb file (one self-contained file)", "glb: the page takes only a binary GLB"); }
    const char *t = strrchr(glb, '/'); t = t ? t + 1 : glb; char tt[200]; size_t k = 0;
    for (; *t && k < sizeof tt - 1; t++) tt[k++] = strchr("<>&\"'\\", *t) || (unsigned char)*t < 32 ? '_' : *t;
    tt[k] = 0;
    CyBuf pg = {0}, o = {0}; { const char *b = VIEW_PAGE_B64; uint32_t acc = 0; int nb = 0; for (; *b; b++) { const int v = vw_b64c((unsigned char)*b); if (v < 0) continue; acc = acc << 6 | (uint32_t)v; nb += 6; if (nb >= 8) { nb -= 8; cy_put(&pg, acc >> nb & 255); } } }
    static const char A[] = "@@TITLE@@", B[] = "@@GLB@@"; const char *p = (const char *)pg.p, *q;
    while ((q = strstr(p, "@@"))) {
        cy_add(&o, p, (size_t)(q - p));
        if (!strncmp(q, A, 9)) { cy_add(&o, tt, k); p = q + 9; }
        else if (!strncmp(q, B, 7)) {
            static const char H[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; const uint8_t *f = s->file; const size_t n = s->filen;
            char *e = xalloc((n + 2) / 3 * 4 + 1, 1); size_t m = 0;
            for (size_t i = 0; i < n; i += 3) { const uint32_t v = (uint32_t)f[i] << 16 | (i + 1 < n ? (uint32_t)f[i + 1] << 8 : 0) | (i + 2 < n ? f[i + 2] : 0); e[m++] = H[v >> 18]; e[m++] = H[v >> 12 & 63]; e[m++] = i + 1 < n ? H[v >> 6 & 63] : '='; e[m++] = i + 2 < n ? H[v & 63] : '='; }
            cy_add(&o, e, m); free(e); p = q + 7;
        } else { cy_add(&o, q, 2); p = q + 2; }
    }
    cy_add(&o, p, strlen(p)); const int ok = vw_save(ask->out, o.p, o.n); const double mb = (double)o.n / 1048576;
    if (ok) snprintf(got->note, sizeof got->note, "3D page, %.1f MB, model inside; opens in a browser from disk; %d animation(s), %d warning(s)%s%.80s", mb, s->nanim, s->nwarn, s->nwarn ? ": " : "", s->nwarn ? s->warn[0] : "");
    cy_free(&o); cy_free(&pg); vw_free(s); free(s);
    return ok ? 1 : vw_no(got, "check that the folder exists and can be written", "cannot write %.200s", ask->out);
}

static int vw_picture(const StAsk *ask, StGot *got, const JV *sp, const char *glb, int kind) {      /* kind: 0 sheet, 1 turntable, 2 animation */
    if (!vw_ext(ask->out, ".png")) return vw_no(got, "write the picture to a file ending in .png", "this kind writes PNG, not %.80s", ask->out);
    const int moving = vw_bool(sp, "moving"), nfr = vw_int(sp, "frames", moving ? 24 : 8), tile = vw_int(sp, "tile", 448); int mode = 0, rc = 0, ng = 1, nv = 0, anim = -1;
    if (nfr < 2 || nfr > VW_MAXF) return vw_no(got, "\"frames\": 8", "frames must be from 2 to %d", VW_MAXF);
    if (tile < 96 || tile > 1024) return vw_no(got, "\"tile\": 448", "tile (pixels of one view) must be from 96 to 1024");
    if (moving && kind == 0) return vw_no(got, "use \"kind\":\"turntable\" or \"kind\":\"animation\" with \"moving\":true", "a sheet does not move");
    const char *md = jstr(sp, "mode"), *fo = jstr(sp, "focus"); if (jget(sp, "mode")) { mode = -1; for (int i = 0; i < VW_NMODE && md; i++) if (!strcmp(md, VW_MODES[i])) mode = i; }
    if (mode < 0) return vw_no(got, "\"mode\": \"shaded\" (or clay, normals, uv, wire, weights, faces)", "mode \"%.30s\" does not exist", md ? md : "?");
    if (jget(sp, "focus") && (!fo || !*fo)) return vw_no(got, "\"focus\": \"head\"", "focus must be the name of a bone or of a part");
    VwView V[VW_MAXF]; const JV *vs = jget(sp, "views"); const int NV = (int)(sizeof VW_VIEWS / sizeof *VW_VIEWS); const float cut = (float)vw_num(sp, "cut", 0); memset(V, 0, sizeof V);
    if (vs && (vs->t != J_ARR || !vs->n || vs->n > 12)) return vw_no(got, "\"views\": [\"front\",\"left\",\"back\"]", "views must be a list of 1 to 12 views");
    if (kind == 1) for (int i = 0; i < nfr; i++) { V[nv].yaw = 360.f * (float)i / (float)nfr; V[nv].pitch = 12; V[nv].ortho = 0; snprintf(V[nv].name, 32, "%.0f deg", (double)V[nv].yaw); nv++; }
    else if (!vs) { static const int D[6] = {6, 0, 1, 7, 2, 4}; for (int i = 0; i < (kind ? 1 : 6); i++) V[nv++] = VW_VIEWS[D[i]]; }
    else for (size_t i = 0; i < vs->n; i++) {
        const JV *e = &vs->v[i]; int k = 0;
        if (e->t == J_STR) { while (k < NV && strcmp(e->s, VW_VIEWS[k].name)) k++; if (k == NV) return vw_no(got, "names: front, left, back, right, top, bottom, three_quarter, back_three_quarter; or [yaw, pitch] in degrees", "view \"%.40s\" does not exist", e->s); V[nv++] = VW_VIEWS[k]; }
        else if (e->t == J_ARR && e->n == 2 && e->v[0].t == J_NUM && e->v[1].t == J_NUM && fabs(e->v[0].num) <= 720 && fabs(e->v[1].num) <= 90) { V[nv].yaw = (float)e->v[0].num; V[nv].pitch = (float)e->v[1].num; V[nv].ortho = 0; snprintf(V[nv].name, 32, "yaw %.0f pitch %.0f", e->v[0].num, e->v[1].num); nv++; }
        else if (e->t == J_OBJ) {      /* camera livre: {"eye":[x,y,z],"at":[x,y,z],"fov":70} */
            const JV *ey = jget(e, "eye"), *to = jget(e, "at"); if (!ey || !to || ey->t != J_ARR || to->t != J_ARR || ey->n != 3 || to->n != 3) return vw_no(got, "\"views\": [{\"eye\":[0,1.6,4],\"at\":[0,1,0],\"fov\":70}]", "a free camera needs eye and at with three numbers");
            for (int q = 0; q < 3; q++) { V[nv].eye[q] = (float)ey->v[q].num; V[nv].at[q] = (float)to->v[q].num; }
            V[nv].free_ = 1; V[nv].fov = (float)vw_num(e, "fov", 60); if (!(V[nv].fov >= 5 && V[nv].fov <= 120)) V[nv].fov = 60;
            snprintf(V[nv].name, 32, "%.20s", jstr(e, "name") ? jstr(e, "name") : "camera"); nv++; }
        else return vw_no(got, "\"views\": [\"front\", [35, 18]]", "a view is a name, [yaw, pitch] in degrees (pitch from -90 to 90) or {eye, at, fov}");
    }
    if (kind == 2) nv = 1;
    VwScene *s = xalloc(1, sizeof *s); VwGeo *g = xalloc(VW_MAXF, sizeof *g); uint8_t *sel = NULL, *fr[VW_MAXF] = {0}; float at[VW_MAXF] = {0}; char ls[150]; int np = 0;
    if (!vw_load(s, glb)) { vw_no(got, "give a valid GLB file in \"glb\"", "glb: %s", s->err); goto end; }
    {
        const JV *a = jget(sp, "animation"); vw_list(ls, sizeof ls, s, 0);
        if (a && a->t == J_STR) { for (int i = 0; i < s->nanim && anim < 0; i++) if (vw_eq_ci(s->anim[i].name, a->s)) anim = i; for (int i = 0; i < s->nanim && anim < 0; i++) if (*a->s && vw_has_ci(s->anim[i].name, a->s)) anim = i; }
        else if (a && a->t == J_NUM && a->num >= 0 && a->num < s->nanim) anim = (int)a->num;
        if ((a && a->t != J_NULL && anim < 0) || (kind == 2 && !s->nanim)) { char nx[200]; if (s->nanim) snprintf(nx, sizeof nx, "use one of: %s", ls); else snprintf(nx, sizeof nx, "use \"kind\":\"sheet\", or make the part with an animation"); vw_no(got, nx, s->nanim ? "the file has no such animation" : "the file has no animation"); goto end; }
        if (kind == 2 && anim < 0) anim = 0;
    }
    if (kind == 2 || (kind == 1 && moving && anim >= 0)) ng = nfr;
    for (int i = 0; i < ng; i++) {
        const VwAnim *A = anim >= 0 ? &s->anim[anim] : NULL; const float u = (float)i / (float)(moving ? ng : ng > 1 ? ng - 1 : 1);      /* parado: do primeiro ao ultimo instante; em movimento: o laco nao repete o primeiro */
        at[i] = !A ? 0 : ng > 1 ? A->t0 + (A->t1 - A->t0) * u : (float)vw_num(sp, "time", A->t0);
        if (!vw_pose(s, anim, at[i], &g[i])) { vw_no(got, "make the part again; its size or its scene is not usable", "the scene has no triangles to draw, or a size over 1e9 m, or over 30 million vertices"); goto end; }
        if ((double)g[0].nv * ng > 4e7) { vw_no(got, "\"frames\": 4", "too many vertices for %d frames", ng); goto end; }
    }
    if (fo && !(sel = vw_focus(s, &g[0], fo))) { char nx[200]; vw_list(ls, sizeof ls, s, 1); snprintf(nx, sizeof nx, "use one of: %s", ls); vw_no(got, nx, "focus \"%.40s\" is not a bone or part with triangles", fo); goto end; }
    {
        VwV3 lo = vw_v3(1e18f, 1e18f, 1e18f), hi = vw_v3(-1e18f, -1e18f, -1e18f), L = lo, H = hi; float move = 0;      /* lo, hi: o enquadrado; L, H: tudo */
        for (int k = 0; k < ng; k++) {
            L = vw3_min(L, g[k].lo); H = vw3_max(H, g[k].hi);
            for (int i = 0; i < g[k].nv; i++) { if (sel && sel[i]) { lo = vw3_min(lo, g[k].p[i]); hi = vw3_max(hi, g[k].p[i]); } if (k) { const float d = vw3_len(vw3_sub(g[k].p[i], g[0].p[i])); if (d > move) move = d; } }
        }
        if (!sel) { lo = L; hi = H; }
        const VwV3 c = vw3_mul(vw3_add(lo, hi), 0.5f), sz = vw3_sub(g[0].hi, g[0].lo); const float R = vw3_len(vw3_sub(H, L)) + 1e-6f; float common = 0;
        const float ground = fabsf(L.y) < 0.3f * (sz.y + 1e-6f) ? 0 : L.y; const int nshot = kind == 0 ? nv : nfr, one = moving ? 1 : nshot, cols = one <= 3 ? one : one <= 8 ? (one + 1) / 2 : (int)ceil(sqrt(one)), plain = vw_bool(sp, "plain"), head = moving || plain ? 0 : 22, W = cols * tile, Hh = (one + cols - 1) / cols * tile + head;
        np = moving ? nshot : 1; if ((double)W * Hh * np > 6e7 || (!moving && (double)W * Hh > 1.2e7)) { vw_no(got, "\"tile\": 256", "the picture would have %d x %d pixels in %d frame(s), too many", W, Hh, np); goto end; }
        for (int i = 0; i < np; i++) fr[i] = xalloc((size_t)W * Hh * 3, 1);
        VwCam cam; for (int i = 0; i < nv; i++) if (V[i].ortho) { const float h = vw_fit(g, ng, sel, c, V[i].yaw, V[i].pitch, 1, 1, &cam); if (h > common) common = h; }
        long hit = 0, inside = 0, minhit = -1; uint8_t *t = xalloc((size_t)tile * tile * 3, 1);
        for (int i = 0; i < nshot; i++) {
            const VwView *v = &V[kind == 2 ? 0 : i]; const VwGeo *G = &g[ng > 1 ? i : 0]; long h1 = 0;
            vw_fit(g, ng, sel, c, v->yaw, v->pitch, v->ortho, 1, &cam); if (v->ortho) { cam.tx = cam.ty = common; cam.eye = vw3_sub(c, vw3_mul(cam.fw, 2 * R)); }      /* vistas retas: a mesma escala, para comparar proporcoes */
            float dist = vw3_dot(vw3_sub(c, cam.eye), cam.fw), zf = dist + 1.5f * R, zn = dist - 1.5f * R; if (!v->ortho && zn < dist * 0.05f) zn = dist * 0.05f;
            int lamp = 0;
            if (v->free_) { const VwV3 e = vw_v3(v->eye[0], v->eye[1], v->eye[2]); cam.ortho = 0; cam.eye = e; cam.fw = vw3_norm(vw3_sub(vw_v3(v->at[0], v->at[1], v->at[2]), e)); cam.ty = cam.tx = tanf(v->fov * 0.00872664626f);
                zn = 0.05f; zf = vw3_len(vw3_sub(c, e)) + 2 * R; lamp = e.x > L.x && e.x < H.x && e.z > L.z && e.z < H.z && e.y < H.y && (cut == 0 || e.y < cut); vw_cam_done(&cam, zn, zf); }
            cam.cut = cut;
            vw_shot(s, G, cam, mode, tile, tile, zn, zf, ground, !plain && !lamp, t, &h1, kind == 0 && !moving && cut == 0 && !v->free_ ? &inside : NULL, lamp); hit += h1; if (minhit < 0 || h1 < minhit) minhit = h1;
            VwImg im = { fr[moving ? i : 0], W, Hh }; const int ox = moving ? 0 : i % cols * tile, oy = moving ? 0 : i / cols * tile + head;
            for (int y = 0; y < tile; y++) memcpy(im.p + ((size_t)(oy + y) * W + ox) * 3, t + (size_t)y * tile * 3, (size_t)tile * 3);
            cam.w = cam.h = tile; vw_cam_done(&cam, zn, zf); if (vw_bool(sp, "bones")) vw_bones(&im, s, G, &cam, ox, oy);
            char lb[80]; if (kind == 2) snprintf(lb, sizeof lb, "%.2f s", (double)at[i]); else snprintf(lb, sizeof lb, "%s", v->name);
            if (!plain) vw_text(&im, ox + 6, oy + 6, tile >= 300 ? 2 : 1, lb, tile - 12);
            if (!moving) for (int k = 0; k < tile; k++) { if (ox) vw_put(&im, ox, oy + k, 20, 22, 28, 1); if (oy) vw_put(&im, ox + k, oy, 20, 22, 28, 1); }
        }
        free(t);
        if (!moving && !plain) {
            char h[300]; const char *b = strrchr(glb, '/'); VwImg im = { fr[0], W, Hh }; for (int y = 0; y < head; y++) for (int x = 0; x < W; x++) vw_put(&im, x, y, 16, 18, 24, 1);
            snprintf(h, sizeof h, "%.60s  width %.2f height %.2f depth %.2f m  grid %g m  %d triangles  %s%s%.40s", b ? b + 1 : glb, (double)sz.x, (double)sz.y, (double)sz.z, (double)powf(10, floorf(log10f((vw3_len(vw3_sub(g[0].hi, g[0].lo)) + 2e-6f) / 1.5f))), g[0].nt, VW_MODES[mode], anim >= 0 ? "  animation " : "", anim >= 0 ? s->anim[anim].name : "");
            vw_text(&im, 6, 5, (int)strlen(h) * 12 < W - 12 ? 2 : 1, h, W - 12);
        }
        /* em texto: o que a imagem mostraria a quem olha. As medidas de baixo sao da cena inteira, com ou sem foco */
        char w[8][120]; int nw = 0; const double pct = 100.0 * (double)hit / ((double)nshot * tile * tile * 4);
        if (!hit) { vw_no(got, "\"mode\": \"faces\" shows surfaces turned inside out", "nothing of the model is visible in the picture"); goto end; }
        if (inside > hit / 50) snprintf(w[nw++], 120, "surface inside out in %.0f%% of what is seen", 100.0 * (double)inside / (double)(hit + inside));
        if (g[0].badjoint) snprintf(w[nw++], 120, "%ld weights use bones that do not exist", g[0].badjoint);
        if (g[0].noweight) snprintf(w[nw++], 120, "%ld vertices have no bone", g[0].noweight);
        if (g[0].badweight) snprintf(w[nw++], 120, "%ld vertices have weights not adding to 1", g[0].badweight);
        if (ng > 1 && move < 1e-3f * vw3_len(sz)) snprintf(w[nw++], 120, "the animation does not move");
        if (fabsf(g[0].lo.y) > 0.02f * sz.y + 0.005f) snprintf(w[nw++], 120, "lowest point at y=%.2f m", (double)g[0].lo.y);
        if (!minhit) snprintf(w[nw++], 120, "one view is empty");
        const int tot = nw + s->nwarn; int k = snprintf(got->note, sizeof got->note, "%d %s; %.2f x %.2f x %.2f m; %d triangles; fills %.0f%%; %d warning(s)", nshot, kind == 2 || moving ? "frames" : "views", (double)sz.x, (double)sz.y, (double)sz.z, g[0].nt, pct, tot);
        for (int i = 0; i < tot && k < (int)sizeof got->note - 8; i++) k += snprintf(got->note + k, sizeof got->note - (size_t)k, "%s%s", i ? "; " : ": ", i < nw ? w[i] : s->warn[i - nw]);
        const float dur = anim >= 0 && ng > 1 ? s->anim[anim].t1 - s->anim[anim].t0 : 4; const int ms = (int)vw_clampf(dur * 1000 / (float)nshot + 0.5f, 10, 60000);
        rc = vw_png(ask->out, fr, np, W, Hh, ms); if (!rc) vw_no(got, "check that the folder exists and can be written", "cannot write %.200s", ask->out);
    }
end:
    for (int i = 0; i < VW_MAXF; i++) { vw_geo_free(&g[i]); free(fr[i]); }
    free(g); free(sel); vw_free(s); free(s);
    return rc;
}
/* quem chama e a espinha do estudio, por ST_MAKER_VIEW; sem ela no binario, a funcao fica sem uso */
static __attribute__((unused)) int view_make(const StAsk *ask, StGot *got) {
    memset(got, 0, sizeof *got); JV sp; memset(&sp, 0, sizeof sp); const char *js = ask->spec ? ask->spec : ""; JP jp = { js, js + strlen(js), 0 };
    static const char *const K[] = { "sheet", "turntable", "animation", "page" }; int kind = -1, rc = 0; const char *kn = ask->kind; char glb[4096];
    jp_value(&jp, &sp, 0);
    if (jp.err || sp.t != J_OBJ) { vw_no(got, "{\"kind\":\"sheet\",\"glb\":\"parts/hero.glb\"}", "the request is not a JSON object"); goto end; }
    if (!kn || !*kn) kn = jstr(&sp, "kind");
    for (int i = 0; i < 4 && kn; i++) if (!strcmp(kn, K[i])) kind = i;
    if (kind < 0) { vw_no(got, "\"kind\": \"sheet\" (or turntable, animation, page)", "kind \"%.40s\" is not a view", kn ? kn : ""); goto end; }
    if (!ask->out || !*ask->out) { vw_no(got, "give the file to write", "no output file"); goto end; }
    if (!jstr(&sp, "glb") || !*jstr(&sp, "glb")) { vw_no(got, "\"glb\": \"parts/hero.glb\"", "glb is missing: the model file to look at"); goto end; }
    snprintf(glb, sizeof glb, "%s", jstr(&sp, "glb"));
    { struct stat a, b; if (stat(glb, &a) == 0 && stat(ask->out, &b) == 0 && a.st_dev == b.st_dev && a.st_ino == b.st_ino) { vw_no(got, "write the view to another file", "the output would replace the model"); goto end; } }
    if (!pool.n) pool_init();
    rc = kind == 3 ? vw_page(ask, got, glb) : vw_picture(ask, got, &sp, glb, kind);
end:
    jv_free(&sp); return rc;
}
