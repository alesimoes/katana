/* ---------- modulo studio_vehicle: carros e picapes modelados pelo proprio motor, a partir de um pedido curto (docs/studio/vehicle.md) ---------- */
#include "studio/vehicle/all.c"
#include "studio/vehicle/order.c"      /* o pedido em palavras, e o recurso de FiveM */
static const StMaker MOD_STUDIO_VEHICLE_PART = {NULL, "", "a car or pickup modelled by the engine, with bones, distance copies, collision and pictures", "", 1, "vehicle", vh_order};
static const ModPlug MOD_STUDIO_VEHICLE_PLUGS[] = { {"studio.part", &MOD_STUDIO_VEHICLE_PART} };
#include "studio/vehicle/tool.c"
static const CtTool MOD_STUDIO_VEHICLE_TOOLS[] = {
    {"StudioVehicle", ct_stvehicle, 0, CT_STVEH_DESC, CT_STVEH_PROPS, "\"request\"", CTF_STEP, NULL, "*"},      /* outras chaves (docs/studio/vehicle.md) passam */
};
static const Module MOD_studio_vehicle = {
    .name = "studio_vehicle",
    .desc = "game studio: cars and pickups modelled by the engine from a short request, ready for a game or as a finished FiveM resource",
    .needs = "studio,studio_geo,studio_tech",
    MOD_LIST(tools, MOD_STUDIO_VEHICLE_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_VEHICLE_PLUGS),
    .request = vh_hint,
    .data = "the folder it is given; the resources folder of the FiveM server, when it is configured",
};
