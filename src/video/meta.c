/* ---------- video: o que o arquivo diz de si (docs/video.md) ----------
 * Cabecalhos de MP4/MOV, Matroska/WebM e AVI lidos aqui, sem programa externo e sem decodificar nada. Os outros formatos reconhecidos
 * (MPEG-TS, MPEG-PS, FLV, Ogg, ASF) e os campos que faltarem vem do plugin decodificador (verbo probe). O arquivo e de fora: todo
 * tamanho e conferido contra o arquivo; lixo vira campo vazio, nunca leitura fora do bloco. */
typedef struct {
    char kind[24], vcodec[40], acodec[40], title[160], made[32];
    double dur, fps;                     /* segundos (0: desconhecida) */
    int w, h, rot, arate, ach, native;   /* w x h como aparece na tela (ja com a rotacao) */
    long long size, mtime;
} VdMeta;
enum { VDK_NONE, VDK_MP4, VDK_MKV, VDK_AVI, VDK_OTHER };
static const char *const VD_EXT[] = { ".mp4", ".m4v", ".mov", ".mkv", ".webm", ".avi", ".ts", ".m2ts", ".mts", ".mpg", ".mpeg", ".vob", ".flv", ".ogv", ".wmv", ".asf", ".3gp", NULL };

static uint64_t vd_be(const uint8_t *p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }
static uint32_t vd_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* formato pelos primeiros bytes; uma lista de reproducao (texto) nunca passa: ela poderia apontar para outro lugar */
static int vd_magic(const uint8_t *b, size_t n, const char **name) {
    *name = "";
    if (n < 16) return VDK_NONE;
    if (!memcmp(b + 4, "ftyp", 4)) { *name = !memcmp(b + 8, "qt  ", 4) ? "QuickTime" : "MP4"; return VDK_MP4; }
    if (!memcmp(b + 4, "moov", 4) || !memcmp(b + 4, "wide", 4) || !memcmp(b + 4, "mdat", 4)) { *name = "QuickTime"; return VDK_MP4; }
    if (vd_be(b, 4) == 0x1A45DFA3) { *name = "Matroska"; return VDK_MKV; }
    if (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "AVI ", 4)) { *name = "AVI"; return VDK_AVI; }
    if (!memcmp(b, "FLV\1", 4)) { *name = "FLV"; return VDK_OTHER; }
    if (!memcmp(b, "OggS", 4)) { *name = "Ogg"; return VDK_OTHER; }
    if (vd_be(b, 4) == 0x3026B275) { *name = "ASF"; return VDK_OTHER; }
    if (vd_be(b, 4) == 0x1BA) { *name = "MPEG-PS"; return VDK_OTHER; }
    if (n >= 400 && ((b[0] == 0x47 && b[188] == 0x47) || (b[4] == 0x47 && b[196] == 0x47))) { *name = "MPEG-TS"; return VDK_OTHER; }
    return VDK_NONE;
}
static void vd_text(char *o, size_t cap, const uint8_t *s, size_t n) {      /* texto do arquivo: so imprimivel e sem marcas do formato de conversa */
    size_t k = 0;
    for (size_t i = 0; i < n && s[i] && k + 1 < cap; i++) o[k++] = s[i] < 32 || s[i] == 127 || s[i] == '<' || s[i] == '[' || s[i] == ']' ? ' ' : (char)s[i];
    while (k && ((unsigned char)o[k - 1] & 0xC0) == 0x80 && k + 1 == cap) k--;
    o[k] = 0;
}
static void vd_date(char *o, size_t cap, long long unixt) {
    o[0] = 0; if (unixt < 315532800LL || unixt > 4102444800LL) return;
    const time_t t = (time_t)unixt; struct tm tm;
    if (gmtime_r(&t, &tm)) strftime(o, cap, "%Y-%m-%d %H:%M UTC", &tm);
}

/* ---- MP4/MOV: caixas ---- */
typedef struct { int handler, w, h, rot, rate, ch; double dur, fps; char codec[8]; } VdTrak;
static void vd_mp4_walk(const uint8_t *p, const uint8_t *e, VdMeta *m, VdTrak *t, int depth) {
    while (e - p >= 8) {
        uint64_t n = vd_be(p, 4); size_t hd = 8;
        if (n == 1) { if (e - p < 16) return; n = vd_be(p + 8, 8); hd = 16; } else if (n == 0) n = (uint64_t)(e - p);
        if (n < hd || n > (uint64_t)(e - p)) return;
        const uint8_t *b = p + hd, *z = p + n; const size_t l = (size_t)(z - b); const uint32_t ty = (uint32_t)vd_be(p + 4, 4);
#define VD4(a, b_, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b_) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
        const int v1 = l > 0 && b[0] == 1;
        if (ty == VD4('t','r','a','k') && depth < 8) {
            VdTrak k; memset(&k, 0, sizeof k); vd_mp4_walk(b, z, m, &k, depth + 1);
            if (k.handler == 1 && !m->vcodec[0]) {
                snprintf(m->vcodec, sizeof m->vcodec, "%s", k.codec); m->fps = k.fps <= 1000 ? k.fps : 0; m->rot = k.rot;
                m->w = k.rot % 180 ? k.h : k.w; m->h = k.rot % 180 ? k.w : k.h;
                if (m->dur <= 0) m->dur = k.dur;
            } else if (k.handler == 2 && !m->acodec[0]) { snprintf(m->acodec, sizeof m->acodec, "%s", k.codec); m->arate = k.rate; m->ach = k.ch; }
        } else if ((ty == VD4('m','d','i','a') || ty == VD4('m','i','n','f') || ty == VD4('s','t','b','l')) && depth < 8) vd_mp4_walk(b, z, m, t, depth + 1);
        else if (ty == VD4('m','v','h','d') && l >= (v1 ? 32u : 20u)) {
            const double ts = (double)vd_be(b + (v1 ? 20 : 12), 4); const uint64_t du = vd_be(b + (v1 ? 24 : 16), v1 ? 8 : 4);
            if (ts > 0 && du != 0xFFFFFFFFu) m->dur = (double)du / ts;
            vd_date(m->made, sizeof m->made, (long long)vd_be(b + 4, v1 ? 8 : 4) - 2082844800LL);
        } else if (t && ty == VD4('t','k','h','d') && l >= (v1 ? 96u : 84u)) {
            const uint8_t *q = b + (v1 ? 52 : 40); const int32_t a = (int32_t)vd_be(q, 4), bb = (int32_t)vd_be(q + 4, 4);
            t->rot = a > 0 ? 0 : a < 0 ? 180 : bb > 0 ? 90 : bb < 0 ? 270 : 0;
            t->w = (int)(vd_be(q + 36, 4) >> 16); t->h = (int)(vd_be(q + 40, 4) >> 16);
        } else if (t && ty == VD4('m','d','h','d') && l >= (v1 ? 32u : 20u)) {
            const double ts = (double)vd_be(b + (v1 ? 20 : 12), 4); t->fps = ts;      /* a escala fica em fps ate o stts */
            if (ts > 0) t->dur = (double)vd_be(b + (v1 ? 24 : 16), v1 ? 8 : 4) / ts;
        } else if (t && ty == VD4('h','d','l','r') && l >= 12) { const uint32_t h = (uint32_t)vd_be(b + 8, 4); if (!t->handler) t->handler = h == VD4('v','i','d','e') ? 1 : h == VD4('s','o','u','n') ? 2 : 3; }
        else if (t && ty == VD4('s','t','s','d') && l >= 16) {
            vd_text(t->codec, 5, b + 12, 4);
            if (t->handler == 2 && l >= 44) { t->ch = (int)vd_be(b + 32, 2); t->rate = (int)(vd_be(b + 40, 4) >> 16); }
        } else if (t && ty == VD4('s','t','t','s') && l >= 8) {
            const double ts = t->fps; uint64_t cnt = 0, tot = 0; const uint64_t ne = vd_be(b + 4, 4);
            for (uint64_t i = 0; i < ne && 8 + 8 * (i + 1) <= l; i++) { const uint64_t c = vd_be(b + 8 + 8 * i, 4); cnt += c; tot += c * vd_be(b + 12 + 8 * i, 4); }
            t->fps = tot ? (double)cnt * ts / (double)tot : 0;
        }
        p = z;
    }
}
static void vd_mp4(FILE *f, long long size, VdMeta *m) {      /* caixas de cima: so a moov vai para a memoria */
    long long at = 0; uint8_t h[16];
    for (int i = 0; i < 100000 && at + 8 <= size; i++) {
        if (fseeko(f, (off_t)at, SEEK_SET) != 0 || fread(h, 1, 16, f) < 8) return;
        uint64_t n = vd_be(h, 4); if (n == 1) n = vd_be(h + 8, 8); else if (n == 0) n = (uint64_t)(size - at);
        if (n < 8 || n > (uint64_t)(size - at)) return;
        if (!memcmp(h + 4, "moov", 4)) {
            if (n > 256u << 20) return;
            uint8_t *b = malloc((size_t)n); if (!b) return;
            if (fseeko(f, (off_t)at, SEEK_SET) == 0 && fread(b, 1, (size_t)n, f) == n) vd_mp4_walk(b + 8, b + n, m, NULL, 0);
            free(b); return;
        }
        at += (long long)n;
    }
}

/* ---- Matroska/WebM: elementos EBML ate o primeiro bloco de dados ---- */
static int vd_eb(const uint8_t *p, const uint8_t *e, int id, uint64_t *v) {      /* id = 1: mantem o marcador; devolve os bytes lidos */
    if (p >= e || !*p) return 0;
    int n = 1; while (!(*p & (0x80 >> (n - 1)))) n++;
    if (n > (id ? 4 : 8) || e - p < n) return 0;
    uint64_t x = id ? *p : (uint64_t)(*p & (0xFF >> n)); int ones = x == (uint64_t)(0xFF >> n);
    for (int i = 1; i < n; i++) { x = x << 8 | p[i]; ones &= p[i] == 0xFF; }
    *v = !id && ones ? UINT64_MAX : x; return n;
}
static double vd_ebf(const uint8_t *p, size_t n) { if (n == 4) { union { uint32_t u; float f; } x; x.u = (uint32_t)vd_be(p, 4); return x.f; } if (n == 8) { union { uint64_t u; double d; } x; x.u = vd_be(p, 8); return x.d; } return 0; }
typedef struct { double scale, dur; int type, w, h, ch; double rate, fps; char codec[40]; } VdMk;
static int vd_mkv_walk(const uint8_t *p, const uint8_t *e, VdMeta *m, VdMk *k, int depth) {
    while (p < e) {
        uint64_t id, n; int a = vd_eb(p, e, 1, &id), b; if (!a) return 0;
        b = vd_eb(p + a, e, 0, &n); if (!b) return 0;
        const uint8_t *q = p + a + b; const size_t room = (size_t)(e - q);
        if (id == 0x1F43B675) return 0;                                       /* Cluster: acabou o cabecalho */
        const int open = id == 0x18538067 || id == 0x1549A966 || id == 0x1654AE6B || id == 0xAE || id == 0xE0 || id == 0xE1;
        if (n > room) { if (!open) return 0; n = room; }
        const uint8_t *z = q + n; const size_t l = (size_t)n;
        if (open && depth < 6) {
            if (id == 0xAE) {
                k->type = k->w = k->h = k->ch = 0; k->rate = k->fps = 0; k->codec[0] = 0;
                vd_mkv_walk(q, z, m, k, depth + 1);
                if (k->type == 1 && !m->vcodec[0]) { snprintf(m->vcodec, sizeof m->vcodec, "%s", k->codec); m->w = k->w; m->h = k->h; m->fps = k->fps; }
                if (k->type == 2 && !m->acodec[0]) { snprintf(m->acodec, sizeof m->acodec, "%s", k->codec); m->arate = (int)(k->rate > 0 ? k->rate : 8000); m->ach = k->ch ? k->ch : 1; }
            } else vd_mkv_walk(q, z, m, k, depth + 1);
        } else if (l <= 8 && id == 0x2AD7B1) k->scale = (double)vd_be(q, (int)l);
        else if (id == 0x4489) k->dur = vd_ebf(q, l);
        else if (id == 0x4461 && l == 8) vd_date(m->made, sizeof m->made, (long long)vd_be(q, 8) / 1000000000LL + 978307200LL);
        else if (id == 0x7BA9) vd_text(m->title, sizeof m->title, q, l);
        else if (id == 0x83 && l <= 8) k->type = (int)vd_be(q, (int)l);
        else if (id == 0x86) vd_text(k->codec, sizeof k->codec, q, l);
        else if (id == 0x23E383 && l <= 8) { const double ns = (double)vd_be(q, (int)l); if (ns > 0) k->fps = 1e9 / ns; }
        else if (id == 0xB0 && l <= 4) k->w = (int)vd_be(q, (int)l);
        else if (id == 0xBA && l <= 4) k->h = (int)vd_be(q, (int)l);
        else if (id == 0xB5) k->rate = vd_ebf(q, l);
        else if (id == 0x9F && l <= 4) k->ch = (int)vd_be(q, (int)l);
        p = z;
    }
    return 1;
}
static void vd_mkv(FILE *f, long long size, VdMeta *m) {
    const size_t n = size < (4 << 20) ? (size_t)size : 4u << 20; uint8_t *b = malloc(n); VdMk k; memset(&k, 0, sizeof k); k.scale = 1e6;
    if (!b) return;
    rewind(f); const size_t r = fread(b, 1, n, f);
    vd_mkv_walk(b, b + r, m, &k, 0);
    if (k.dur > 0) m->dur = k.dur * k.scale / 1e9;
    free(b);
}
/* ---- AVI ---- */
static void vd_avi(FILE *f, VdMeta *m) {
    uint8_t b[65536]; rewind(f); const size_t n = fread(b, 1, sizeof b, f); int vid = 0;
    for (size_t i = 12; i + 8 <= n; ) {
        const uint32_t l = vd_le32(b + i + 4); const uint8_t *q = b + i + 8;
        if (!memcmp(b + i, "LIST", 4)) { if (i + 12 <= n && !memcmp(q, "movi", 4)) break; i += 12; continue; }
        if (l > n - i - 8) break;
        if (!memcmp(b + i, "avih", 4) && l >= 40) { const double us = vd_le32(q); if (us > 0) { m->fps = 1e6 / us; m->dur = vd_le32(q + 16) * us / 1e6; } m->w = (int)(vd_le32(q + 32) & 0xFFFF); m->h = (int)(vd_le32(q + 36) & 0xFFFF); }
        else if (!memcmp(b + i, "strh", 4) && l >= 8) { vid = !memcmp(q, "vids", 4) ? 1 : !memcmp(q, "auds", 4) ? 2 : 0; }
        else if (!memcmp(b + i, "strf", 4) && vid == 1 && l >= 20 && !m->vcodec[0]) vd_text(m->vcodec, 5, q + 16, 4);
        else if (!memcmp(b + i, "strf", 4) && vid == 2 && l >= 8 && !m->acodec[0]) { snprintf(m->acodec, sizeof m->acodec, "wave 0x%x", q[0] | q[1] << 8); m->ach = q[2] | q[3] << 8; m->arate = (int)vd_le32(q + 4); }
        i += 8 + (size_t)l + (l & 1);
    }
}
static const char *vd_codec_name(const char *c) {
    static const char *const T[][2] = { {"avc1", "H.264"}, {"avc3", "H.264"}, {"H264", "H.264"}, {"V_MPEG4/ISO/AVC", "H.264"}, {"h264", "H.264"}, {"hvc1", "H.265"}, {"hev1", "H.265"}, {"V_MPEGH/ISO/HEVC", "H.265"}, {"hevc", "H.265"},
        {"av01", "AV1"}, {"V_AV1", "AV1"}, {"vp09", "VP9"}, {"V_VP9", "VP9"}, {"V_VP8", "VP8"}, {"mp4v", "MPEG-4"}, {"FMP4", "MPEG-4"}, {"XVID", "MPEG-4"}, {"MJPG", "Motion JPEG"}, {"jpeg", "Motion JPEG"},
        {"mp4a", "AAC"}, {"A_AAC", "AAC"}, {"A_OPUS", "Opus"}, {"Opus", "Opus"}, {"A_VORBIS", "Vorbis"}, {"wave 0x55", "MP3"}, {"wave 0x1", "PCM"}, {"ac-3", "AC-3"}, {"A_AC3", "AC-3"}, {NULL, NULL} };
    for (int i = 0; T[i][0]; i++) if (!strcmp(T[i][0], c)) return T[i][1];
    return c;
}
