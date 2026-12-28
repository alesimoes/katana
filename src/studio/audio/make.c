/* ---------- studio/audio/make.c: o criador de sons do estudio (contrato em studio/api.h) ---------- */
#define SND_KINDS "sound_step|sound_hit|sound_fx|sound_ui|sound_animal|sound_engine|sound_ambience|music|tune|sound_scene"
enum { AK_STEP, AK_HIT, AK_FX, AK_UI, AK_ANIMAL, AK_ENGINE, AK_AMB, AK_MUSIC, AK_TUNE, AK_SCENE };
/* a chave que escolhe a variante: "type" sempre serve; a outra e o nome natural de cada tipo */
static const char *const snd_alias[] = {"surface", "material", "effect", "name", "animal", "engine", "place", "mood"};
static const char *const snd_types[] = {SND_STEP_TYPES, SND_HIT_TYPES, SND_FX_TYPES, SND_UI_TYPES, SND_ANIMAL_TYPES, SND_ENGINE_TYPES, SND_AMB_TYPES, SND_MOODS};
static uint64_t snd_hash(uint64_t h, const char *s) { h ^= 0xCBF29CE484222325ull; while (*s) h = (h ^ (unsigned char)*s++) * 0x100000001B3ull; return h; }

static SndBuf snd_scene(const SndJ *j, uint64_t seed, char *note, size_t cap);
static SndBuf snd_build(int kind, const SndJ *j, uint64_t seed, char *note, size_t cap) {
    SndBuf b; const int room = snd_pick("room", sndj_s(j, "room", "none"), SND_ROOMS); const double wet = sndj_num(j, "wet", snd_rooms[room].wet, 0, 1), dist = sndj_num(j, "distance", 0, 0, 1000), muf = sndj_num(j, "muffled", 0, 0, 1);
    seed ^= (uint64_t)sndj_num(j, "variant", 0, 0, 1e6) * 0xD6E8FEB86659FD93ull; note[0] = 0;
    if (kind == AK_TUNE) { SndRng r = {snd_hash(seed, "tune")}; b = snd_mk_tune(j, &r, note, cap); if (room == 0) { SndBuf w = snd_reverb(&b, 1, .2); snd_free(&b); b = w; } }
    else if (kind == AK_SCENE) return snd_scene(j, seed, note, cap);
    else {
        const char *list = snd_types[kind], *al = snd_alias[kind]; char def[32]; snprintf(def, sizeof def, "%.*s", (int)strcspn(list, "|"), list);
        const char *key = sndj_get(j, "type") ? "type" : al; const int ty = snd_pick(key, sndj_s(j, key, def), list);
        SndRng r = {snd_hash(seed, list) + (uint64_t)ty * 7919}; const char *p = list; for (int i = 0; i < ty; i++) p = strchr(p, '|') + 1;
        switch (kind) {
        case AK_STEP: b = snd_mk_step(ty, j, &r); break;
        case AK_HIT: b = snd_mk_hit(ty, j, &r); break;
        case AK_FX: b = snd_mk_fx(ty, j, &r); break;
        case AK_UI: b = snd_mk_ui(ty, j, &r); break;
        case AK_ANIMAL: b = snd_mk_animal(ty, j, &r); break;
        case AK_ENGINE: b = snd_mk_engine(ty, j, &r); break;
        case AK_AMB: b = snd_mk_amb(ty, j, &r); break;
        default: b = snd_mk_music(ty, j, seed, note, cap); break;
        }
        if (!note[0]) snprintf(note, cap, "%.*s", (int)strcspn(p, "|"), p);
    }
    if (dist > 0 || muf > 0) {      /* longe ou atras de uma parede: o ar e a parede comem os agudos; o volume fica para o jogo */
        const double fc = 20000 / (1 + dist / 45) * pow(.03, muf); if (fc < 18000) snd_filter(&b, SND_LP, fc, .6);
    }
    if (room) { SndBuf w = snd_reverb(&b, room, snd_clamp(wet * (1 + dist / 25), 0, 1)); snd_free(&b); b = w; }
    if (kind != AK_MUSIC) { if (b.loop) snd_mean0(&b); snd_filter(&b, SND_HP, 25, .707); }
    snd_trim(&b, -62); if (!b.loop) snd_fade(&b, .0005, fmin(.03, .2 * b.n / SND_SR));
    if (kind != AK_MUSIC) snd_level(&b, b.loop && kind != AK_TUNE ? -23 : kind == AK_TUNE ? -16 : 0, -3);
    return b;
}
/* cena montada: sons com posicao, percurso, repeticao e volume; a musica abaixa quando os efeitos soam */
static SndBuf snd_scene(const SndJ *j, uint64_t seed, char *note, size_t cap) {
    const char *ex = "add \"sounds\":{\"dog\":{\"kind\":\"sound_animal\",\"type\":\"dog\",\"at\":1,\"pos\":[3,0,2]}}"; const SndJ *ss = sndj_get(j, "sounds"); const double L = sndj_num(j, "seconds", 10, 1, 120), yaw = sndj_num(j, "facing", 0, -360, 360) * SND_PI / 180;
    const int ch = (int)sndj_num(j, "channels", 1, 1, 2), room = snd_pick("room", sndj_s(j, "room", "none"), SND_ROOMS); const double wet = sndj_num(j, "wet", snd_rooms[room].wet, 0, 1), duck = sndj_num(j, "duck_db", 6, 0, 24); double ear[3] = {0, 1.6, 0}; int count = 0, plays = 0;
    if (sndj_get(j, "listener") && sndj_arr(sndj_get(j, "listener"), ear, 3) != 3) snd_die("set \"listener\" to [0,1.6,0]", "\"listener\" must be [x, y, z] in metres");
    if (!ss || ss->t != 'o' || !ss->kid) snd_die(ex, "a scene needs \"sounds\", an object with one entry per sound");
    SndBuf fx = snd_new(L, ch), mu = snd_new(L, ch);
    for (const SndJ *i = ss->kid; i; i = i->next, count++) {
        char nn[120], nx[160]; const int k = snd_pick("kind", sndj_s(i, "kind", "sound_fx"), SND_KINDS); SndPath p; memset(&p, 0, sizeof p); if (count == 32) snd_die("remove some entries of \"sounds\"", "a scene takes at most 32 sounds");
        if (k == AK_SCENE) snd_die(ex, "\"%.30s\": a scene cannot hold another scene", i->key);
        const SndJ *pos = sndj_get(i, "pos"), *to = sndj_get(i, "to"); const int flat = !pos; snprintf(nx, sizeof nx, "set \"pos\" of \"%.30s\" to [2,0,3]", i->key);
        if ((pos && sndj_arr(pos, p.a, 3) != 3) || (to && (!pos || sndj_arr(to, p.z, 3) != 3))) snd_die(nx, "\"%.30s\": \"pos\" and \"to\" must be [x, y, z] in metres", i->key);
        if (!to) memcpy(p.z, p.a, sizeof p.z);
        const double g = snd_db(sndj_num(i, "gain_db", 0, -60, 12)), every = sndj_num(i, "every", 0, 0, 120); double at[64]; int na = sndj_arr(sndj_get(i, "at"), at, 64); if (!na) { at[0] = sndj_num(i, "at", 0, 0, 120); na = 1; }
        if (every > 0) { if (every < .05) snd_die("set \"every\" to 0.5", "\"every\" must be 0.05 s or more"); while (na < 64 && at[na - 1] + every < L) { at[na] = at[na - 1] + every; na++; } }
        SndBuf *bus = k == AK_MUSIC || k == AK_TUNE ? &mu : &fx, m = {0}; const double muf = sndj_num(i, "muffled", 0, 0, 1);
        for (int q = 0; q < na; q++) {
            if (at[q] >= L) continue;
            if (!q || (!m.loop && q < 8 && k != AK_MUSIC && k != AK_TUNE)) { if (m.d) snd_free(&m); SndBuf s = snd_build(k, i, snd_hash(seed + (uint64_t)q, i->key), nn, sizeof nn); m = flat ? s : snd_mono(&s); if (!flat) snd_free(&s); }      /* repeticoes nunca saem iguais */
            if (flat) { for (int z = (int)(at[q] * SND_SR), a = 0; z < fx.n && (m.loop || a < m.n); z++, a++) for (int c = 0; c < ch; c++) bus->d[(size_t)z * ch + c] += (float)(g * m.d[(size_t)(a % m.n) * m.ch + (m.ch > 1 ? c : 0)]); }
            else { SndPath w = p; w.muffled = muf; const int from = (int)(at[q] * SND_SR); double tail = 0; for (int c = 0; c < 3; c++) tail += fmax(pow(p.a[c] - ear[c], 2), pow(p.z[c] - ear[c], 2)); const double z = m.loop ? L : at[q] + (double)m.n / SND_SR + sqrt(tail) / 343 + .1; snd_place(bus, &m, m.loop ? at[q] - 10 : at[q], g, ear, yaw, &w, from, (int)(fmin(z, L) * SND_SR)); }
            plays++; if (m.loop) break;
        }
        snd_free(&m);
    }
    if (room) { SndBuf w = snd_reverb(&fx, room, wet); w.n = fx.n; snd_free(&fx); fx = w; }
    double e = 0, gd = 1; const double at = snd_op_a(12), re = snd_op_a(.6);
    for (int i = 0; i < fx.n; i++) {
        double m = 0; for (int c = 0; c < ch; c++) m = fmax(m, fabs(fx.d[(size_t)i * ch + c]));
        e += (m > e ? .05 : re) * (m - e); const double want = snd_db(-duck * snd_clamp((snd_todb(e) + 36) / 18, 0, 1)); gd += (want < gd ? at : re) * (want - gd);
        for (int c = 0; c < ch; c++) fx.d[(size_t)i * ch + c] += (float)(gd * mu.d[(size_t)i * ch + c]);
    }
    snd_free(&mu); snd_fade(&fx, .01, .3); const double pk = snd_peak(&fx); if (pk < 1e-5) snd_die("bring the sounds nearer or start them before \"seconds\"", "nothing is heard in the scene");
    snd_gain(&fx, snd_db(fmin(24, -18 - snd_lufs(&fx)))); snd_limit(&fx, -2.5); { const double tp = snd_truepeak(&fx); if (tp > snd_db(-1.2)) snd_gain(&fx, snd_db(-1.2) / tp); }
    snprintf(note, cap, "%d sounds, %d plays, room %s", count, plays, sndj_s(j, "room", "none")); return fx;
}
static int snd_make(const StAsk *ask, StGot *got) {
    SndBuf b; char n[120]; memset(got, 0, sizeof *got); g_snd.mem = NULL; g_snd.used = 0;
    if (setjmp(g_snd.jb)) { snprintf(got->error, sizeof got->error, "%s", g_snd.err); snprintf(got->next, sizeof got->next, "%s", g_snd.next); snd_drop_all(); return 0; }
    const char *p = ask->spec && *ask->spec ? ask->spec : "{}"; const SndJ *j = sndj_val(&p, 0); sndj_ws(&p); if (*p || j->t != 'o') sndj_bad();
    const int kind = snd_pick("kind", ask->kind ? ask->kind : sndj_s(j, "kind", "sound_fx"), SND_KINDS); b = snd_build(kind, j, ask->seed, n, sizeof n);
    const double g = sndj_num(j, "gain_db", 0, -40, 12); if (g != 0) { snd_gain(&b, snd_db(g)); const double tp = snd_truepeak(&b); if (tp > snd_db(-1.2)) snd_gain(&b, snd_db(-1.2) / tp); }
    const double pk = snd_peak(&b); if (!isfinite(pk) || pk < 1e-4) snd_die("remove the numbers from the part and add them back one by one", "these values give a silent sound");
    snd_wav_write(ask->out, &b);
    snprintf(got->note, sizeof got->note, "%.*s: %s, %.2f s%s, peak %.1f dBFS%s", 40, ask->kind ? ask->kind : "sound", n, (double)b.n / SND_SR, b.loop ? ", loops" : "", snd_todb(pk), b.ch > 1 ? ", stereo" : "");
    snd_drop_all(); return 1;
}
