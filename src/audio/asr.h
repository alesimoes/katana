/* ============================ audio: fala para texto (interface) ===============================
 * O que o resto do katana usa (video, servidor, ferramentas): abrir o modelo, transcrever PCM mono, soltar. Descricao em docs/asr.md.
 *
 *   Asr *a = asr_open(caminho, err, sizeof err);               caminho NULL = o modelo padrao (asr_model_path)
 *   AsrOpts o = { .lang = "pt" }; AsrResult r;
 *   if (asr_run(a, pcm, n, taxa, &o, &r, err, sizeof err)) ...  r.seg[i]: t0, t1 (segundos) e texto UTF-8
 *   asr_result_free(&r); asr_close(a);
 *
 * O PCM e float em [-1, 1], um canal, qualquer taxa de 1 a 768 kHz (a reamostragem para 16 kHz e feita aqui). Quem extrai o som de um
 * video usa asr_mono para juntar os canais e AsrOpts.t_off para somar o inicio do trecho aos tempos. Um Asr atende uma chamada por
 * vez (o estado do decodificador fica nele). Os erros voltam em err; so a falta de memoria nas
 * alocacoes de trabalho encerra o programa, como no resto do katana. */
typedef struct Asr Asr;
typedef struct {
    double t0, t1;              /* segundos, ja com t_off */
    char *text;                 /* UTF-8 valido, sem espacos nas pontas */
    float logprob, nospeech;    /* media do log da probabilidade por token; probabilidade de nao haver fala */
    float temp;                 /* 0 = guloso; maior que 0 = o trecho so saiu por sorteio (menos confiavel) */
} AsrSeg;
typedef struct {
    const char *lang;           /* "pt", "pt-BR", "en"...; NULL ou "auto" = detecta nos primeiros 30 s */
    int translate;              /* 1 = traduz para o ingles (o modelo turbo nao foi treinado para isso) */
    int context;                /* 1 = o texto anterior entra como contexto de cada janela (mais coerente, mais sujeito a repetir) */
    int no_fallback;            /* 1 = so a passada gulosa, sem repetir com temperatura e sem pular janela sem fala */
    double t_off;               /* somado a todos os tempos */
    int (*on_seg)(void *ud, const AsrSeg *s);      /* chamado a cada trecho pronto; devolver 0 interrompe */
    void *ud;
} AsrOpts;
typedef struct { char lang[12]; float lang_p; double dur; AsrSeg *seg; int n, cap; int stopped; } AsrResult;

static Asr *asr_open(const char *path, char *err, size_t cap);
static void asr_close(Asr *a);
static int asr_run(Asr *a, const float *pcm, int64_t n, int rate, const AsrOpts *o, AsrResult *r, char *err, size_t cap);
static void asr_result_free(AsrResult *r);
static int asr_model_path(char *out, size_t cap);      /* KATANA_ASR_MODEL, ou o primeiro .gguf de models/asr; 0 = nao ha */
/* WAV (PCM 8/16/24/32, float 32/64, A-law, mu-law, extensivel) para float mono na taxa do arquivo; o chamador libera com free */
static float *asr_wav_mem(const uint8_t *b, size_t size, int64_t *n, int *rate, char *err, size_t cap);
static float *asr_wav_read(const char *path, int64_t *n, int *rate, char *err, size_t cap);
static void asr_mono(float *dst, const float *inter, int64_t frames, int channels);
static float *asr_resample(const float *x, int64_t n, int rate, int64_t *n_out);      /* para 16 kHz */
