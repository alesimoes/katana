/* ---------- modulo video: video ja gravado (ferramenta Video, Read de um video, katana video; docs/video.md) ---------- */
#include "video/meta.c"                  /* cabecalhos de MP4/MOV, Matroska/WebM e AVI */
#include "video/decode.c"                /* plugin decodificador (quadros em PPM), arquivo em gravacao recusado */
#include "video/scan.c"                  /* cortes, movimento, quadros-chave, linha do tempo */
#include "video/ask.c"                   /* perguntas em lotes de quadros, fora do contexto da conversa */
#include "video/tool.c"                  /* Video e katana video */

static const CtTool MOD_VIDEO_TOOLS[] = {
    {"Video", ct_video, 1, CT_VIDEO_DESC, CT_VIDEO_PROPS, CT_VIDEO_REQ, 0, "question", "path"},
};
static const ModCmd MOD_VIDEO_CMDS[] = {
    {"video", video_main, "  katana video info|timeline|ask ...   video ja gravado: metadados, cenas e quadros-chave, perguntas (docs/video.md)\n"},
};
#ifndef _WIN32
static const ReadHandler MOD_VIDEO_READ = { vd_is, vd_read };
static const ModPlug MOD_VIDEO_PLUGS[] = { {"read.file", &MOD_VIDEO_READ} };
#endif
static const Module MOD_video = {
    .name = "video",
    .desc = "recorded video files: metadata, scenes, key frames and questions about them",
    MOD_LIST(tools, MOD_VIDEO_TOOLS),
    MOD_LIST(cmds, MOD_VIDEO_CMDS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_VIDEO_PLUGS),
#endif
    .data = "~/.katana/plugins/ffmpeg or plugins/ffmpeg (decoder)",
};
