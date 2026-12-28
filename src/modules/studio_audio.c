/* ---------- modulo studio_audio: som do estudio (docs/studio/audio.md) ---------- */
#include "studio/audio/all.c"
static const StMaker MOD_STUDIO_AUDIO_PART = {ST_MAKER_AUDIO, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_AUDIO_PLUGS[] = { {"studio.part", &MOD_STUDIO_AUDIO_PART} };
static const Module MOD_studio_audio = {
    .name = "studio_audio",
    .desc = "game studio: sounds and music made from a description",
    .needs = "studio",
    MOD_LIST(plugs, MOD_STUDIO_AUDIO_PLUGS),
};
