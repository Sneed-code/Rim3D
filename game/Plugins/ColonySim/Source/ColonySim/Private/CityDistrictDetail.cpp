// What each graphics setting shows of a district. Low keeps every building, landmark and place and drops what only fills
// them; Ultra shows all. The same pieces stay on every setting: a higher setting adds, it never swaps.
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

#include "ColonySim/CityDistrict.h"

namespace colony::district {

namespace {

struct Tier {
    const char* prefix;
    float share[4];  // of the pieces: low, medium, high, ultra
    float see[4];    // metres; 0 = always
};

// First match wins. Anything not listed is structure: always there.
constexpr Tier kTiers[] = {
    {"RM_Table", {1.0f, 1.0f, 1.0f, 1.0f}, {35, 50, 70, 100}},  // in the open rooms; their floors, walls and shopfronts are always there
    {"RM_Goods", {1.0f, 1.0f, 1.0f, 1.0f}, {35, 50, 70, 100}},
    {"RM_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"DX_StringBulb", {0.0f, 0.5f, 1.0f, 1.0f}, {0, 60, 120, 220}},
    {"DX_BrickPatch", {0.5f, 0.8f, 1.0f, 1.0f}, {50, 80, 140, 240}},
    {"DX_WallVent", {0.0f, 0.6f, 1.0f, 1.0f}, {0, 35, 60, 100}},
    {"DX_TiePlate", {0.0f, 0.6f, 1.0f, 1.0f}, {0, 35, 60, 100}},
    {"DX_Conduit", {0.0f, 0.7f, 1.0f, 1.0f}, {0, 40, 70, 120}},
    {"DX_Steam", {0.0f, 0.6f, 1.0f, 1.0f}, {0, 40, 80, 120}},
    {"DX_VentSteam", {0.0f, 1.0f, 1.0f, 1.0f}, {0, 60, 120, 160}},
    {"DX_Cloth", {0.4f, 0.7f, 1.0f, 1.0f}, {60, 90, 160, 260}},
    {"DX_Heap", {0.7f, 1.0f, 1.0f, 1.0f}, {25, 40, 70, 110}},
    {"DX_Basket", {0.7f, 1.0f, 1.0f, 1.0f}, {25, 40, 70, 110}},
    {"DX_Fish", {0.4f, 0.7f, 1.0f, 1.0f}, {15, 25, 45, 70}},
    {"DX_HangingMeat", {0.5f, 1.0f, 1.0f, 1.0f}, {25, 45, 80, 120}},
    {"DX_Drain", {1.0f, 1.0f, 1.0f, 1.0f}, {30, 50, 80, 120}},
    {"SM_FlameTree", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 260, 450, 0}},
    {"SM_SeaHibiscus", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 260, 450, 0}},
    {"SM_Cecropia", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 260, 450, 0}},
    {"SM_FountainFanPalm", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 200, 350, 0}},
    {"SM_TravellersPalm", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 200, 350, 0}},
    {"SM_UnderstoreySapling", {1.0f, 1.0f, 1.0f, 1.0f}, {70, 120, 220, 400}},
    {"SM_Climbing", {0.4f, 0.7f, 1.0f, 1.0f}, {50, 90, 160, 280}},
    {"SM_CreepingVine", {0.0f, 0.5f, 1.0f, 1.0f}, {0, 25, 45, 70}},
    {"SM_SeedGrass", {0.0f, 0.5f, 1.0f, 1.0f}, {0, 25, 45, 70}},
    {"SM_BrownLitter", {0.0f, 0.5f, 1.0f, 1.0f}, {0, 25, 45, 70}},
    {"DX_Moss", {0.4f, 0.8f, 1.0f, 1.0f}, {20, 40, 70, 120}},
    {"DX_LotRubble", {1.0f, 1.0f, 1.0f, 1.0f}, {80, 140, 240, 400}},
    {"SM_CoconutPalm", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"SM_VineCurtain", {0.35f, 0.65f, 1.0f, 1.0f}, {70, 120, 220, 400}},
    {"SM_", {0.3f, 0.6f, 1.0f, 1.0f}, {40, 70, 140, 240}},
    // The tower centre. Its walls are always there, their small signs and what stands on the raised floor only near.
    {"NC_SignGiant", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"NC_Car_", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 320, 500}},
    {"NC_SignRoofline", {0.8f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 900}},
    {"NC_SignSoft", {0.5f, 0.8f, 1.0f, 1.0f}, {60, 110, 180, 300}},
    {"NC_Sign", {0.6f, 0.8f, 1.0f, 1.0f}, {120, 200, 340, 600}},
    {"NC_Screen_Street", {0.6f, 1.0f, 1.0f, 1.0f}, {60, 110, 200, 320}},
    {"NC_Screen_Pillar", {0.6f, 1.0f, 1.0f, 1.0f}, {60, 110, 200, 320}},
    {"NC_Screen", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"NC_StreetLamp", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"NC_StreetDuct", {0.6f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"NC_Street", {0.7f, 1.0f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"NC_WallClutter", {0.6f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"NC_DeckPavilion", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"NC_DeckArt", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 800}},
    {"NC_DeckGrove", {1.0f, 1.0f, 1.0f, 1.0f}, {120, 200, 340, 600}},
    {"NC_DeckBasin", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 420}},
    {"NC_DeckMarket", {0.8f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 420}},
    {"NC_DeckKiosk", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 420}},
    {"NC_DeckParasols", {0.8f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 420}},
    {"NC_DeckBusker", {0.7f, 1.0f, 1.0f, 1.0f}, {50, 90, 160, 260}},
    {"NC_DeckShrine", {0.8f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"NC_DeckMend", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 65, 110, 180}},
    {"NC_DeckDrain", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 65, 110, 180}},
    {"NC_DeckMat", {1.0f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 140}},
    {"NC_DeckSign", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 90, 150, 240}},
    {"NC_DeckPots", {0.8f, 1.0f, 1.0f, 1.0f}, {60, 100, 170, 280}},
    {"NC_DeckTable", {0.8f, 1.0f, 1.0f, 1.0f}, {60, 100, 170, 280}},
    {"NC_DeckBin", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 170, 280}},
    {"NC_DeckTraces", {0.7f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"NC_DeckBench", {0.9f, 1.0f, 1.0f, 1.0f}, {70, 120, 200, 320}},
    {"NC_DeckTrough", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 420}},
    {"NC_DeckGames", {0.8f, 1.0f, 1.0f, 1.0f}, {60, 100, 170, 280}},
    {"NC_DeckStack", {0.8f, 1.0f, 1.0f, 1.0f}, {70, 120, 200, 320}},
    {"NC_DeckWorks", {0.8f, 1.0f, 1.0f, 1.0f}, {70, 120, 200, 320}},
    {"NC_DeckVents", {0.9f, 1.0f, 1.0f, 1.0f}, {80, 140, 230, 380}},
    {"NC_Scooter_", {0.6f, 0.8f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"NC_DeckEdge", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"NC_Edge", {1.0f, 1.0f, 1.0f, 1.0f}, {300, 450, 700, 0}},
    {"NC_RoofGantry", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 0}},
    {"NC_RoofHut", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 0}},
    {"NC_RoofPlant", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 0}},
    {"NC_RoofPool", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 0}},
    {"NC_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"AV_Gutter", {1.0f, 1.0f, 1.0f, 1.0f}, {25, 45, 80, 130}},
    {"AV_Crossing", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"AV_LaneMark", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"AV_Median", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 260, 450, 0}},
    {"AV_Fountain", {1.0f, 1.0f, 1.0f, 1.0f}, {200, 320, 500, 0}},
    {"AV_Cafe", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"AV_", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 320, 500}},
    {"CC_Far", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Face", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Arcade", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Edge", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Screen", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Machines", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 260, 450, 0}},
    {"CC_Mast", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CC_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"CC_Banner", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"CC_TreeGrate", {1.0f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 140}},
    {"CC_Bollard", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"CC_", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"ST_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"RS_Goods_", {1.0f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 140}},
    {"RS_", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"ST_Stall", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"ST_Seats", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"ST_Planter", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"ST_Cabinets", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"RD_StreetLight", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"RD_Signal", {1.0f, 1.0f, 1.0f, 1.0f}, {120, 200, 340, 0}},
    {"RD_Pole", {1.0f, 1.0f, 1.0f, 1.0f}, {120, 200, 340, 0}},
    {"RD_Sign_Overhead", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"RD_PedestrianLamp", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"RD_Barrier", {1.0f, 1.0f, 1.0f, 1.0f}, {110, 180, 300, 480}},
    {"RD_BusShelter", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"RD_Tree_Guard", {0.5f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 140}},
    {"RD_Litter", {0.3f, 0.6f, 1.0f, 1.0f}, {20, 35, 60, 100}},
    {"RD_AC_Unit", {0.6f, 0.85f, 1.0f, 1.0f}, {60, 110, 200, 350}},
    {"RD_", {0.7f, 1.0f, 1.0f, 1.0f}, {45, 75, 140, 230}},
    {"SR_Scooter", {0.6f, 0.8f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"PA_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"PA_Flag", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"FU_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"HG_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"DC_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 80, 150, 240}},
    {"PA_Parterre", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"HG_Hedge", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"PA_Basin", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"PA_Scanner", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"HG_Pool", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"HG_Pergola", {1.0f, 1.0f, 1.0f, 1.0f}, {90, 150, 260, 400}},
    {"HG_Wall", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"HG_Gate", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 240, 400, 0}},
    {"HG_Lawn", {0.0f, 0.6f, 1.0f, 1.0f}, {0, 22, 38, 60}},
    {"GB_Grass", {0.4f, 0.7f, 1.0f, 1.0f}, {20, 35, 60, 100}},
    {"FU_Fence", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"GB_Fence", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"GB_Scarecrow", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"GB_Beds", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 110, 190, 320}},
    {"FU_Heap", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"GB_Scrap", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"GB_Tractor", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"DC_Nets", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"FU_Transformer", {1.0f, 1.0f, 1.0f, 1.0f}, {130, 220, 380, 0}},
    {"FU_Lorry", {1.0f, 1.0f, 1.0f, 1.0f}, {130, 220, 380, 0}},
    {"FU_Rack", {1.0f, 1.0f, 1.0f, 1.0f}, {130, 220, 380, 0}},
    {"GB_Paddy", {1.0f, 1.0f, 1.0f, 1.0f}, {170, 260, 420, 0}},
    {"DC_Walk", {1.0f, 1.0f, 1.0f, 1.0f}, {120, 200, 340, 0}},
    {"PA_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"HG_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"ST_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"FU_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"DO_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"DC_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"GB_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CT_X_Mag", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CT_X_Road", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"UR_Palm", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"VN_Fan", {0.35f, 0.6f, 1.0f, 1.0f}, {90, 130, 200, 320}},
    {"VN_ST_SailTorn", {1.0f, 1.0f, 1.0f, 1.0f}, {150, 250, 400, 0}},
    {"VN_GA_Rack", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_GA_Crate", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_GA_Dummy", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_ST_Litter", {1.0f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 150}},
    {"VN_GA_Drain", {1.0f, 1.0f, 1.0f, 1.0f}, {25, 45, 80, 140}},
    {"VN_GA_Sandbags", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_GA_Genset", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_GA_Cart", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_GA_WingGear", {1.0f, 1.0f, 1.0f, 1.0f}, {60, 100, 180, 300}},
    {"VN_SN_Trolley", {1.0f, 1.0f, 1.0f, 1.0f}, {40, 70, 120, 200}},
    {"VN_SN_Bench", {1.0f, 1.0f, 1.0f, 1.0f}, {50, 90, 160, 260}},
    {"VN_SN_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"VN_RW_Lamp", {1.0f, 1.0f, 1.0f, 1.0f}, {120, 200, 320, 500}},
    {"VN_RW_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"VN_PO_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"VN_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"DX_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"CT_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"IS_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},  // the empire emblem
    {"TC_Stockpot", {0.3f, 0.6f, 1.0f, 1.0f}, {15, 30, 55, 90}},
    {"TC_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"UR_Crates", {0.6f, 1.0f, 1.0f, 1.0f}, {30, 50, 90, 140}},
    {"UR_Weed", {0.3f, 0.6f, 1.0f, 1.0f}, {30, 60, 120, 200}},
    {"UR_Plant", {0.4f, 0.7f, 1.0f, 1.0f}, {50, 90, 180, 300}},
    {"UR_Tank", {1.0f, 1.0f, 1.0f, 1.0f}, {250, 400, 700, 0}},
    {"UR_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"HW_", {1.0f, 1.0f, 1.0f, 1.0f}, {0, 0, 0, 0}},
    {"TR_", {0.5f, 0.8f, 1.0f, 1.0f}, {200, 400, 800, 0}},
    {"SR_RoofHut", {1.0f, 1.0f, 1.0f, 1.0f}, {300, 500, 900, 0}},
    {"SR_WaterTank", {1.0f, 1.0f, 1.0f, 1.0f}, {250, 400, 700, 0}},
    {"SR_", {0.6f, 0.85f, 1.0f, 1.0f}, {60, 110, 200, 350}},
    {"DX_AcBracket", {0.5f, 0.8f, 1.0f, 1.0f}, {50, 90, 160, 260}},  // goes and comes with what stands on it
    {"exterior_aircon", {0.5f, 0.8f, 1.0f, 1.0f}, {50, 90, 160, 260}},
    {"wooden_stool", {1.0f, 1.0f, 1.0f, 1.0f}, {25, 45, 80, 120}},
    {"", {0.25f, 0.6f, 1.0f, 1.0f}, {18, 35, 60, 100}},  // bowls, pots, bottles, crates, potted plants
};

const Tier& tierOf(const std::string& mesh) {
    for (const Tier& t : kTiers) {
        if (mesh.rfind(t.prefix, 0) == 0) {
            return t;
        }
    }
    return kTiers[0];  // not reached: the last prefix matches everything
}

// A second random number from the piece's own seed, so tint and staying do not go together.
bool stays(float seed, float share) {
    const float v = seed * 37.719f;
    return v - static_cast<float>(static_cast<int>(v)) < share;
}

}  // namespace

float viewDistance(const std::string& mesh, Quality quality) { return tierOf(mesh).see[static_cast<int>(quality)]; }

void applyDetail(Output& out, Quality quality, Vec2 focus, double reach) {
    const int q = static_cast<int>(quality);
    for (auto it = out.pieces.begin(); it != out.pieces.end();) {
        const float share = tierOf(it->first).share[q];
        std::vector<Instance>& list = it->second;
        if (share < 1.0f) {
            std::erase_if(list, [&](const Instance& i) { return !stays(i.seed, share); });
        }
        const double see = tierOf(it->first).see[q];
        if (reach > 0.0 && see > 0.0) {
            std::erase_if(list, [&](const Instance& i) { return std::hypot(i.x - focus.x, i.y - focus.y) > reach + see; });
        }
        it = list.empty() ? out.pieces.erase(it) : std::next(it);
    }
    const std::size_t cableStep[] = {3, 2, 1, 1};
    if (cableStep[q] > 1) {
        std::size_t n = 0;
        std::erase_if(out.cables, [&](const Cable& c) { return c.radius < 0.012f && n++ % cableStep[q] != 0; });
    }
}

int lightBudget(Quality quality) {
    const int budget[] = {16, 48, 128, 320};
    return budget[static_cast<int>(quality)];
}

}  // namespace colony::district
