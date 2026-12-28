/* ---------- body/world_scale.c: medidas humanas, com a fonte de cada uma, e materiais por superficie ----------
 * O gerador le daqui, e a conferencia (world_check.c) compara a geometria pronta com min..max. Metros. */
enum { WS_DOOR_W, WS_DOOR_H, WS_RISER, WS_TREAD, WS_BLONDEL, WS_HOMESTAIR_W, WS_STAIR_W, WS_HEADROOM, WS_GUARD_H, WS_HANDRAIL, WS_RAMP, WS_CORRIDOR,
       WS_WALK_BAND, WS_SERVICE, WS_CURB, WS_LANE, WS_CEILING, WS_TABLE, WS_SEAT, WS_ALLEY, WS_ROAD_GRADE, WS_HILL_TREAD, WS_N };
typedef struct { const char *key; double min, use, max; const char *what, *src; } WoScale;
static const WoScale g_wo_ws[WS_N] = {
    [WS_DOOR_W]     = {"door_clear_width", 0.80, 0.82, 1.60, "clear width of a person door", "NBR 9050 6.9.2.1 (0.80 min); ADA 404.2.3 (0.815 min)"},
    [WS_DOOR_H]     = {"door_clear_height", 2.10, 2.10, 2.60, "clear height of a person door", "NBR 9050 6.9.2.1 (2.10 min)"},
    [WS_RISER]      = {"stair_riser", 0.16, 0.175, 0.18, "step height, uniform in a flight", "NBR 9050 6.6.3 (0.16-0.18); ADA 504.2 (0.10-0.18)"},
    [WS_TREAD]      = {"stair_tread", 0.28, 0.28, 0.32, "step depth", "NBR 9050 6.6.3 (0.28-0.32); ADA 504.2 (0.28 min)"},
    [WS_BLONDEL]    = {"stair_2r_plus_t", 0.63, 0.63, 0.65, "two risers plus one tread", "NBR 9050 6.6.3"},
    [WS_HOMESTAIR_W]= {"home_stair_width", 0.914, 0.95, 1.50, "stair width inside one dwelling", "IRC R311.7.1 (0.914 min)"},
    [WS_STAIR_W]    = {"shared_stair_width", 1.20, 1.20, 2.40, "stair width in shared buildings and public stairways", "NBR 9050 6.6.4.3 (1.20 min)"},
    [WS_HEADROOM]   = {"headroom", 2.03, 2.10, 9.0, "free height over a walking path", "ADA 307.4 (2.03); IRC R311.7.2 (2.032)"},
    [WS_GUARD_H]    = {"guard_height", 1.05, 1.10, 1.30, "guard at a drop", "NBR 9077 4.8.1 (1.05 min inside); IBC 1015.3 (1.067)"},
    [WS_HANDRAIL]   = {"handrail_height", 0.865, 0.92, 0.965, "handrail over the step nosing", "ADA 505.4 (0.865-0.965); NBR 9050 (0.92)"},
    [WS_RAMP]       = {"curb_ramp_slope", 0.0, 0.0833, 0.0834, "curb ramp slope", "ADA 405.2 (1:12); NBR 9050 (8.33%)"},
    [WS_CORRIDOR]   = {"corridor_width", 0.915, 1.20, 3.0, "corridor", "ADA 403.5.1 (0.915 min); NBR 9050 (1.20 for shared use)"},
    [WS_WALK_BAND]  = {"sidewalk_free_band", 1.20, 1.70, 9.0, "sidewalk strip with nothing in it", "Sao Paulo sidewalk booklet 2020 (1.20 min); NACTO (5-7 ft residential)"},
    [WS_SERVICE]    = {"sidewalk_service_band", 0.70, 0.80, 1.5, "strip by the curb for posts, trees and benches", "Sao Paulo sidewalk booklet 2020 (0.70 min)"},
    [WS_CURB]       = {"curb_height", 0.15, 0.15, 0.18, "curb and single entrance step", "NBR 9050 6.6.2 (single step 0.15-0.18)"},
    [WS_LANE]       = {"lane_width", 2.70, 3.05, 3.60, "urban travel lane", "NACTO Urban Street Design Guide (10 ft = 3.05)"},
    [WS_CEILING]    = {"ceiling_height", 2.40, 2.65, 5.0, "floor to ceiling", "design value; above the 2.03 clearance everywhere"},
    [WS_TABLE]      = {"table_height", 0.71, 0.75, 0.865, "table top", "ADA 902.3"},
    [WS_SEAT]       = {"seat_height", 0.43, 0.45, 0.485, "chair and bench seat", "ADA 903.5"},
    [WS_ALLEY]      = {"alley_width", 0.81, 1.60, 6.21, "hillside alley between facades", "ten street scenes in Rocinha, 0.81-6.21, state survey plans (arXiv 2105.03235, table A2)"},
    [WS_ROAD_GRADE] = {"road_grade", 0.0, 0.10, 0.14, "slope of a rural road along its axis", "design value for low-volume roads"},
    [WS_HILL_TREAD] = {"informal_stair_tread", 0.254, 0.26, 0.32, "step depth inside self-built hillside homes", "IRC R311.7.5.2 (0.254 min)"},
};
#define WS(k) (g_wo_ws[k].use)

/* material: cor linear, metal, aspereza, alfa; classe da superficie para o motor de fisica. Atrito e valor de partida, nao medida. */
enum { WM_TERRAIN, WM_GRASS, WM_SOIL, WM_ROCK, WM_WATER, WM_ASPHALT, WM_PAINT, WM_CONCRETE, WM_CURB, WM_PAVER, WM_DIRTROAD,
       WM_PLASTER, WM_WHITE, WM_CREAM, WM_OCHRE, WM_ROSE, WM_BLUEW, WM_GREENW, WM_GREY, WM_BRICK, WM_BLOCK, WM_TILE, WM_ROOFTILE, WM_ZINC, WM_WOODFLOOR, WM_WOOD, WM_DARKWOOD,
       WM_BARN, WM_METAL, WM_RUST, WM_GLASS, WM_CERAMIC, WM_FABRIC, WM_LINEN, WM_PLASTICB, WM_PLASTICG, WM_RUBBER, WM_CARA, WM_CARB, WM_CARC, WM_LAMP, WM_RED,
       WM_BARK, WM_LEAF, WM_LEAF2, WM_PINE, WM_PALM, WM_DRY, WM_CROP, WM_MAIZE, WM_HAY, WM_WIRE, WM_N };
typedef struct { const char *name, *surface; float c[4], metal, rough, friction; } WoMat;
static const WoMat g_wm[WM_N] = {
    [WM_TERRAIN] = {"terrain", "soil", {1, 1, 1, 1}, 0, 0.95f, 0.6f}, [WM_GRASS] = {"grass", "grass", {0.13f, 0.24f, 0.06f, 1}, 0, 0.95f, 0.55f},
    [WM_SOIL] = {"soil", "soil", {0.2f, 0.11f, 0.055f, 1}, 0, 0.95f, 0.6f}, [WM_ROCK] = {"rock", "rock", {0.27f, 0.26f, 0.24f, 1}, 0, 0.9f, 0.7f},
    [WM_WATER] = {"water", "water", {0.03f, 0.13f, 0.15f, 0.75f}, 0, 0.05f, 0.05f}, [WM_ASPHALT] = {"asphalt", "asphalt", {0.06f, 0.06f, 0.065f, 1}, 0, 0.92f, 0.8f},
    [WM_PAINT] = {"road_paint", "asphalt", {0.75f, 0.75f, 0.72f, 1}, 0, 0.7f, 0.65f}, [WM_CONCRETE] = {"concrete", "concrete", {0.38f, 0.37f, 0.35f, 1}, 0, 0.88f, 0.75f},
    [WM_CURB] = {"curb_stone", "stone", {0.55f, 0.54f, 0.51f, 1}, 0, 0.8f, 0.7f}, [WM_PAVER] = {"paver", "stone", {0.42f, 0.36f, 0.31f, 1}, 0, 0.88f, 0.75f},
    [WM_DIRTROAD] = {"dirt_road", "soil", {0.36f, 0.21f, 0.11f, 1}, 0, 0.97f, 0.55f},
    [WM_PLASTER] = {"plaster", "plaster", {0.78f, 0.76f, 0.71f, 1}, 0, 0.9f, 0.6f}, [WM_WHITE] = {"paint_white", "plaster", {0.82f, 0.82f, 0.8f, 1}, 0, 0.8f, 0.6f},
    [WM_CREAM] = {"paint_cream", "plaster", {0.74f, 0.62f, 0.42f, 1}, 0, 0.85f, 0.6f}, [WM_OCHRE] = {"paint_ochre", "plaster", {0.62f, 0.34f, 0.12f, 1}, 0, 0.85f, 0.6f},
    [WM_ROSE] = {"paint_rose", "plaster", {0.6f, 0.28f, 0.22f, 1}, 0, 0.85f, 0.6f}, [WM_BLUEW] = {"paint_blue", "plaster", {0.2f, 0.36f, 0.5f, 1}, 0, 0.85f, 0.6f},
    [WM_GREENW] = {"paint_green", "plaster", {0.28f, 0.42f, 0.28f, 1}, 0, 0.85f, 0.6f}, [WM_GREY] = {"paint_grey", "plaster", {0.3f, 0.32f, 0.34f, 1}, 0, 0.8f, 0.6f},
    [WM_BRICK] = {"brick", "brick", {0.36f, 0.13f, 0.08f, 1}, 0, 0.92f, 0.7f}, [WM_BLOCK] = {"hollow_clay_block", "brick", {0.52f, 0.22f, 0.11f, 1}, 0, 0.95f, 0.7f},
    [WM_TILE] = {"floor_tile", "ceramic", {0.62f, 0.6f, 0.55f, 1}, 0, 0.35f, 0.45f}, [WM_ROOFTILE] = {"roof_tile", "ceramic", {0.45f, 0.15f, 0.07f, 1}, 0, 0.85f, 0.6f},
    [WM_ZINC] = {"zinc_sheet", "metal", {0.5f, 0.52f, 0.54f, 1}, 0.8f, 0.5f, 0.4f}, [WM_WOODFLOOR] = {"wood_floor", "wood", {0.33f, 0.18f, 0.08f, 1}, 0, 0.55f, 0.5f},
    [WM_WOOD] = {"wood", "wood", {0.4f, 0.23f, 0.11f, 1}, 0, 0.7f, 0.5f}, [WM_DARKWOOD] = {"dark_wood", "wood", {0.13f, 0.065f, 0.035f, 1}, 0, 0.6f, 0.5f},
    [WM_BARN] = {"barn_wood", "wood", {0.35f, 0.07f, 0.045f, 1}, 0, 0.9f, 0.5f}, [WM_METAL] = {"painted_metal", "metal", {0.12f, 0.14f, 0.15f, 1}, 0.6f, 0.45f, 0.45f},
    [WM_RUST] = {"rebar", "metal", {0.2f, 0.08f, 0.04f, 1}, 0.4f, 0.9f, 0.5f}, [WM_GLASS] = {"glass", "glass", {0.3f, 0.45f, 0.5f, 0.4f}, 0, 0.05f, 0.4f},
    [WM_CERAMIC] = {"sanitary_ware", "ceramic", {0.85f, 0.85f, 0.83f, 1}, 0, 0.15f, 0.4f}, [WM_FABRIC] = {"fabric", "fabric", {0.25f, 0.29f, 0.36f, 1}, 0, 1, 0.7f},
    [WM_LINEN] = {"linen", "fabric", {0.72f, 0.69f, 0.62f, 1}, 0, 1, 0.7f}, [WM_PLASTICB] = {"plastic_blue", "plastic", {0.03f, 0.16f, 0.45f, 1}, 0, 0.45f, 0.4f},
    [WM_PLASTICG] = {"plastic_green", "plastic", {0.03f, 0.22f, 0.1f, 1}, 0, 0.45f, 0.4f}, [WM_RUBBER] = {"rubber", "rubber", {0.02f, 0.02f, 0.02f, 1}, 0, 0.9f, 0.9f},
    [WM_CARA] = {"car_paint_red", "metal", {0.38f, 0.03f, 0.03f, 1}, 0.3f, 0.3f, 0.4f}, [WM_CARB] = {"car_paint_silver", "metal", {0.5f, 0.52f, 0.54f, 1}, 0.6f, 0.3f, 0.4f},
    [WM_CARC] = {"car_paint_blue", "metal", {0.04f, 0.1f, 0.25f, 1}, 0.3f, 0.3f, 0.4f}, [WM_LAMP] = {"lamp_glass", "glass", {1, 0.9f, 0.7f, 1}, 0, 0.3f, 0.4f},
    [WM_RED] = {"sign_red", "metal", {0.6f, 0.03f, 0.03f, 1}, 0.2f, 0.5f, 0.45f}, [WM_BARK] = {"bark", "wood", {0.15f, 0.095f, 0.06f, 1}, 0, 0.98f, 0.65f},
    [WM_LEAF] = {"foliage", "foliage", {0.07f, 0.17f, 0.035f, 1}, 0, 0.9f, 0.4f}, [WM_LEAF2] = {"foliage_light", "foliage", {0.14f, 0.24f, 0.05f, 1}, 0, 0.9f, 0.4f},
    [WM_PINE] = {"needles", "foliage", {0.03f, 0.1f, 0.045f, 1}, 0, 0.95f, 0.4f}, [WM_PALM] = {"palm_leaf", "foliage", {0.09f, 0.2f, 0.05f, 1}, 0, 0.8f, 0.4f},
    [WM_DRY] = {"dry_grass", "foliage", {0.42f, 0.34f, 0.13f, 1}, 0, 1, 0.45f}, [WM_CROP] = {"crop_low", "foliage", {0.09f, 0.22f, 0.045f, 1}, 0, 0.95f, 0.45f},
    [WM_MAIZE] = {"maize", "foliage", {0.17f, 0.27f, 0.06f, 1}, 0, 0.95f, 0.45f}, [WM_HAY] = {"hay", "foliage", {0.55f, 0.4f, 0.14f, 1}, 0, 1, 0.6f},
    [WM_WIRE] = {"wire", "metal", {0.02f, 0.02f, 0.02f, 1}, 0.2f, 0.7f, 0.3f},
};
static const int g_wo_paint[8] = {WM_WHITE, WM_CREAM, WM_OCHRE, WM_ROSE, WM_BLUEW, WM_GREENW, WM_GREY, WM_BRICK};
