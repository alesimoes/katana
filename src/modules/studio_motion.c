/* ---------- modulo studio_motion: animacao de bicho e de gente, e andar no cenario com colisao (docs/body/engines.md) ---------- */
#ifndef _WIN32
#include "body/motion_all.c"
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#include "studio/motion/rig.c"
#include "studio/motion/make.c"
#include "studio/motion/walk.c"
#pragma GCC pop_options
static const StMaker MOD_STUDIO_MOTION_PART = {smm_make, SMM_KIND, SMM_HELP, SMM_SAMPLE, 0, "walk", smm_walk_main};
static const StMaker MOD_STUDIO_MOTION_RIG = {MO_MAKER, 1, NULL, NULL};      /* bonecos simples: so para teste */
static const ModPlug MOD_STUDIO_MOTION_PLUGS[] = { {"studio.part", &MOD_STUDIO_MOTION_PART}, {"studio.part", &MOD_STUDIO_MOTION_RIG} };
#endif
#include "studio/motion/tool.c"
static const CtTool MOD_STUDIO_MOTION_TOOLS[] = {
    {"StudioMotion", ct_stmotion, 0, CT_STMOTION_DESC, CT_STMOTION_PROPS, "\"op\", \"file\"", CTF_STEP},
};
static const Module MOD_studio_motion = {
    .name = "studio_motion",
    .desc = "game studio: gaits and actions on the skeleton of your realistic models, and a walk through a scene with collision",
    .needs = "studio, studio_import",
    MOD_LIST(tools, MOD_STUDIO_MOTION_TOOLS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_MOTION_PLUGS),
#endif
};
