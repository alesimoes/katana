/* ---------- modulo studio_motion: tudo o que da movimento: pessoa que anda, luta e usa armas (docs/studio/motion.md), bicho, e andar no cenario com
 * colisao (docs/body/engines.md) ---------- */
#include "body/motion_all.c"
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/motion/rig.c"
#include "studio/motion/make.c"
#include "studio/motion/walk.c"
#include "studio/object/shape.c"      /* as armas por codigo */
#include "studio/motion/human.c"
#include "studio/motion/ground.c"
#include "studio/motion/grip.c"
#include "studio/motion/keys.c"
#include "studio/motion/frames.c"
#include "studio/motion/twist.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/swing.c"
#include "studio/motion/check.c"
#include "studio/motion/fit.c"
#include "studio/motion/life.c"
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
static const StMaker MOD_STUDIO_MOTION_PART = {smm_make, SMM_KIND, SMM_HELP, SMM_SAMPLE, 0, "walk", smm_walk_main};
static const StMaker MOD_STUDIO_MOTION_LIFE = {mvl_make, MVL_KIND, MVL_HELP, MVL_SAMPLE, 0, "life", mvl_main};
static const StMaker MOD_STUDIO_MOTION_RIG = {MO_MAKER, 1, NULL, NULL};      /* bonecos simples: so para teste */
static const ModPlug MOD_STUDIO_MOTION_PLUGS[] = { {"studio.part", &MOD_STUDIO_MOTION_PART}, {"studio.part", &MOD_STUDIO_MOTION_LIFE}, {"studio.part", &MOD_STUDIO_MOTION_RIG} };
#include "studio/motion/tool.c"
static const CtTool MOD_STUDIO_MOTION_TOOLS[] = {
    {"StudioMotion", ct_stmotion, 0, CT_STMOTION_DESC, CT_STMOTION_PROPS, "\"file\"", CTF_STEP},
};
static const Module MOD_studio_motion = {
    .name = "studio_motion",
    .desc = "game studio: every movement of a person (walk, jump, roll, box, kick, capoeira, sword, bow, crossbow), gaits of animals, and a walk through a scene with collision",
    .needs = "studio, studio_import",
    MOD_LIST(tools, MOD_STUDIO_MOTION_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_MOTION_PLUGS),
};
