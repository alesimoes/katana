/* ---------- studio/audio/wav.c: escrita e leitura de WAV, sem biblioteca ----------
 * Escreve PCM de 16 bits; um loop leva o bloco `smpl`, que os motores de jogo leem ao importar. */
static void snd_le(unsigned char *p, uint32_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static uint32_t snd_rd(const unsigned char *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i); return v; }

static void snd_wav_write(const char *path, const SndBuf *b) {
    const uint32_t data = (uint32_t)b->n * 2 * (uint32_t)b->ch, smpl = b->loop ? 68 : 0;
    const size_t all = 44 + data + smpl; unsigned char *o = snd_alloc(all, 1), *s = o + 44 + data;
    memcpy(o, "RIFF", 4); snd_le(o + 4, (uint32_t)all - 8, 4); memcpy(o + 8, "WAVEfmt ", 8); snd_le(o + 16, 16, 4); snd_le(o + 20, 1, 2);
    snd_le(o + 22, (uint32_t)b->ch, 2); snd_le(o + 24, (uint32_t)b->rate, 4); snd_le(o + 28, (uint32_t)(b->rate * 2 * b->ch), 4);
    snd_le(o + 32, 2 * (uint32_t)b->ch, 2); snd_le(o + 34, 16, 2); memcpy(o + 36, "data", 4); snd_le(o + 40, data, 4);
    SndRng r = {0x5EED};
    for (size_t i = 0; i < (size_t)b->n * b->ch; i++) {      /* ruido triangular de 1 passo; silencio exato fica zero */
        const double x = b->d[i] * 32767.0 + (b->d[i] != 0 ? snd_u(&r) - snd_u(&r) : 0);
        snd_le(o + 44 + 2 * i, (uint32_t)(int32_t)lrint(snd_clamp(x, -32767, 32767)), 2);
    }
    if (smpl) {      /* um loop, do quadro 0 ao ultimo (inclusive), sem fim */
        memcpy(s, "smpl", 4); snd_le(s + 4, 60, 4); snd_le(s + 16, 1000000000u / (uint32_t)b->rate, 4); snd_le(s + 20, 60, 4);
        snd_le(s + 36, 1, 4); snd_le(s + 56, (uint32_t)b->n - 1, 4);
    }
    FILE *f = fopen(path, "wb"); if (!f) snd_die("choose a folder that exists and can be written", "cannot write %s: %s", path, strerror(errno));
    const int ok = fwrite(o, 1, all, f) == all;
    if (fclose(f) != 0 || !ok) { remove(path); snd_die("free some disk space and ask again", "writing %s failed", path); }
    snd_drop(o);
}
static SndBuf snd_wav_read(const char *path) {
    SndBuf b = {0}; const char *nx = "use a WAV file made by this module"; unsigned char *w;
    FILE *f = fopen(path, "rb"); if (!f) snd_die(nx, "cannot open %s", path);
    fseek(f, 0, SEEK_END); const long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 44 || len > 200L << 20) { fclose(f); snd_die(nx, "%s: %ld bytes is not a usable WAV", path, len); }
    w = malloc((size_t)len); const int ok = w && fread(w, 1, (size_t)len, f) == (size_t)len; fclose(f);
    if (!ok || memcmp(w, "RIFF", 4) || memcmp(w + 8, "WAVE", 4)) { free(w); snd_die(nx, "%s is not a WAV file", path); }
    int fmt = 0, bits = 0; long dat = 0, dn = 0;
    for (long p = 12; p + 8 <= len;) {
        const long sz = (long)snd_rd(w + p + 4, 4), left = len - p - 8; const unsigned char *h = w + p + 8;
        if (!memcmp(w + p, "fmt ", 4) && sz >= 16 && left >= 16) { fmt = (int)snd_rd(h, 2); b.ch = (int)snd_rd(h + 2, 2); b.rate = (int)snd_rd(h + 4, 4); bits = (int)snd_rd(h + 14, 2); }
        else if (!memcmp(w + p, "data", 4)) { dat = p + 8; dn = sz < left ? sz : left; }
        else if (!memcmp(w + p, "smpl", 4) && left >= 36) b.loop = snd_rd(h + 28, 4) > 0;
        p += 8 + sz + (sz & 1);
    }
    if (fmt != 1 || bits != 16 || b.ch < 1 || b.ch > 2 || b.rate < 8000 || b.rate > 192000 || dn < 2 * b.ch || dn / 2 / b.ch > (long)SND_MAXSEC * b.rate) {
        free(w); snd_die(nx, "%s: only 16-bit PCM, mono or stereo, up to %d s is read", path, SND_MAXSEC);
    }
    b.n = (int)(dn / 2 / b.ch);
    if (g_snd.used + (size_t)dn * 2 > SND_MAXMEM) { free(w); snd_die(nx, "%s does not fit in memory", path); }
    b.d = snd_alloc((size_t)b.n * b.ch, sizeof(float));
    for (size_t i = 0; i < (size_t)b.n * b.ch; i++) b.d[i] = (float)((int16_t)snd_rd(w + dat + 2 * i, 2) / 32767.0);
    free(w); return b;
}
