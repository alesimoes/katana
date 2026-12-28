/* ============================ audio: ferramenta Transcribe ===============================
 * O modelo so pede: le um WAV e devolve o texto com tempos. Gravar arquivo (srt, vtt) e com `katana asr run --out`. */
static const char CT_TRANSCRIBE_DESC[] =
    "Transcribes speech in a WAV file to text with time stamps, locally, on the CPU. Only WAV is read; convert other formats first. "
    "To save subtitles to a file use: katana asr run <file.wav> --format srt --out <file.srt>.";
static const char CT_TRANSCRIBE_PROPS[] =
    "\"file_path\": {\"type\": \"string\", \"description\": \"The .wav file\"}, "
    "\"lang\": {\"type\": \"string\", \"description\": \"Spoken language, such as pt or en; detected when absent\"}, "
    "\"format\": {\"type\": \"string\", \"enum\": [\"text\", \"times\"], \"description\": \"times (default) puts the time stamps before each stretch\"}";
static const char CT_TRANSCRIBE_REQ[] = "\"file_path\"";
static void ct_transcribe(const char *js, const char *end, char *out, size_t cap) {
    char *path = ct_str(js, end, "file_path"), *lang = ct_str(js, end, "lang"), *fmt = ct_str(js, end, "format"), err[1600] = "";
    float *x = NULL; Asr *a = NULL; int64_t n = 0; int rate = 0;
    if (!path || !*path) { snprintf(out, cap, "error: file_path is required"); goto fim; }
    if (!(x = asr_wav_read(path, &n, &rate, err, sizeof err)) || !(a = asr_open(NULL, err, sizeof err))) { snprintf(out, cap, "error: %s", err); goto fim; }
    {
        AsrOpts o = {0}; AsrResult r; o.lang = lang;
        if (!asr_run(a, x, n, rate, &o, &r, err, sizeof err)) { snprintf(out, cap, "error: %s", err); goto fim; }
        const int times = !fmt || strcmp(fmt, "text");
        size_t k = (size_t)snprintf(out, cap, "%.1f s of audio, language %s, %d stretches\n", r.dur, r.lang[0] ? r.lang : "?", r.n);
        for (int i = 0; i < r.n && k < cap; i++) {
            if (k + strlen(r.seg[i].text) + 120 >= cap) { snprintf(out + k, cap - k, "[cut here: save the whole text with katana asr run --out]"); break; }
            k += (size_t)(times ? snprintf(out + k, cap - k, "[%.2f - %.2f] %s\n", r.seg[i].t0, r.seg[i].t1, r.seg[i].text) : snprintf(out + k, cap - k, "%s\n", r.seg[i].text));
        }
        asr_result_free(&r);
    }
fim:
    if (a) asr_close(a);
    free(x); free(path); free(lang); free(fmt);
}
