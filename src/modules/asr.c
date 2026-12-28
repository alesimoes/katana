/* ---------- modulo asr: fala para texto (Whisper na CPU; docs/asr.md) ---------- */
#include "audio/asr.h"                 /* interface da transcricao (um modulo que a use declara needs = "asr") */
#include "audio/asr_wav.c"             /* leitura de WAV e reamostragem para 16 kHz */
#include "audio/asr_mel.c"             /* espectrograma mel */
#include "audio/asr_net.c"             /* codificador e decodificador do Whisper na CPU */
#include "audio/asr_text.c"            /* janelas, regras dos tempos, trechos */
#include "audio/asr_convert.c"         /* katana asr convert: checkpoint -> GGUF */
#include "audio/asr_main.c"            /* katana asr: run, stages, selftest */
#include "audio/asr_tool.c"            /* ferramenta Transcribe */

static const CtTool MOD_ASR_TOOLS[] = {
    {"Transcribe", ct_transcribe, 1, CT_TRANSCRIBE_DESC, CT_TRANSCRIBE_PROPS, CT_TRANSCRIBE_REQ},
};
static const ModCmd MOD_ASR_CMDS[] = {
    {"asr", asr_main, "  katana asr run <audio.wav | -> [--lang pt] [--format text|times|srt|vtt|json] [--out ARQ]   transcreve fala (docs/asr.md); asr convert, asr selftest\n"},
};
static const Module MOD_asr = {
    .name = "asr",
    .desc = "speech to text with time stamps (Whisper on the CPU, weights supplied by the user)",
    MOD_LIST(tools, MOD_ASR_TOOLS),
    MOD_LIST(cmds, MOD_ASR_CMDS),
    .data = "models/asr/ (or KATANA_ASR_MODEL)",
};
