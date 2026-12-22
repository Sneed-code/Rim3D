#include "ColonySim/TerrainDress.h"

#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "TerrainField.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

namespace colony {

namespace {

// Roles in kit.names (0..22 existing rock kit, 23..89 standalone props).
// All dimensions below are measured mesh bounds, including leaves.
enum class TerrainDressKind : uint16_t {
    kOneA,
    kOneB,
    kFourA,
    kFourB,
    kFourC,
    kEight,
    kOuter,
    kInner,
    kFootA,
    kFootB,
    kLipA,
    kLipB,
    kSmall,
    kMedium,
    kLarge,
    kFallLipA,
    kFallLipB,
    kFallFaceA,
    kFallFaceB,
    kRimA,
    kRimB,
    kRimC,
    kBed,
    kMossyBoulder,
    kLichenBoulder,
    kCliffFernA,
    kCliffFernB,
    kMossClump,
    kScreeStoneA,
    kScreeStoneB,
    kRidgeRock,
    kTreeRoot,
    kFallenLog,
    kRockCluster,
    kMossRock01,
    kMossRock02,
    kMossRock03,
    kMossRock04,
    kMossRock05,
    kMossRock06,
    kMossRock07,
    kMossRock09,
    kMossRock10,
    kMossRock11,
    kMossRock12,
    kMossRock13,
    kBoulderCragA,
    kBoulderCragB,
    kBoulderCragC,
    kBoulderCragD,
    kBoulderCragE,
    kRockClusterB,
    kRockClusterC,
    kFlatSlabA,
    kFlatSlabB,
    kFlatSlabC,
    kScreeStoneC,
    kScreeStoneD,
    kScreeStoneE,
    kScreePileA,
    kScreePileB,
    kPebbleClusterA,
    kPebbleClusterB,
    kPebbleClusterC,
    kPebbleClusterD,
    kFallenLogB,
    kTreeStumpA,
    kTreeStumpB,
    kTreeRootB,
    kTreeRootC,
    kFallenBranchA,
    kFallenBranchB,
    kDeadTreeSnagA,
    kDeadTreeSnagB,
    kDriftwoodA,
    kDriftwoodB,
    kCustomMoss02,
    kCustomMoss03,
    kMossMoundA,
    kBostonFern02,
    kSilverLadyFern02,
    kWildFern01,
    kFernClumpA,
    kTaro01,
    kJungleGinger01,
    kKikuyuGrass01,
    kGrassClumpA,
    kGrassClumpB,
    kGroundCover01,
    kDeadLeaves01,
    kCount
};

struct TerrainDressBounds {
    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
};

constexpr std::array<TerrainDressBounds, static_cast<size_t>(TerrainDressKind::kCount)> kTerrainDressBounds = {{
    {-0.5f, 0.5f, -0.0212f, 0.9f, 0.0f, 1.0f},             // 0: Cliff_Face_1m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 1.0f},                 // 1: Cliff_Face_1m_B
    {-0.5f, 0.5f, -0.0205f, 0.9f, 0.0f, 4.0f},             // 2: Cliff_Face_4m_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 3: Cliff_Face_4m_B
    {-0.5f, 0.5f, -0.0389f, 0.9f, 0.0f, 4.0f},             // 4: Cliff_Face_4m_C
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 8.0f},                 // 5: Cliff_Face_8m
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 6: Cliff_Corner_Outer
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 4.0f},                 // 7: Cliff_Corner_Inner
    {-0.5f, 0.5f, -0.0462f, 0.9f, 0.0f, 1.2f},             // 8: Cliff_Foot_A
    {-0.5f, 0.5f, -0.0445f, 0.9f, 0.0f, 1.2f},             // 9: Cliff_Foot_B
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},                 // 10: Cliff_Lip_A
    {-0.5f, 0.5f, 0.0f, 0.9f, 0.0f, 0.8f},                 // 11: Cliff_Lip_B
    {-0.215f, 0.215f, -0.1745f, 0.1745f, 0.0f, 0.315f},    // 12: Rock_Boulder_S
    {-0.3725f, 0.3725f, -0.315f, 0.315f, 0.0f, 0.59f},     // 13: Rock_Boulder_M
    {-0.484f, 0.484f, -0.4135f, 0.4135f, 0.0f, 1.325f},    // 14: Rock_Boulder_L
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 1.0251f},           // 15: Fall_Lip_A
    {-2.0f, 2.0f, 0.0f, 1.26f, -0.58f, 0.9247f},           // 16: Fall_Lip_B
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},                // 17: Fall_Face_A
    {-1.0f, 1.0f, 0.0f, 0.84f, 0.0f, 4.0f},                // 18: Fall_Face_B
    {-0.465f, 0.465f, -0.41f, 0.41f, -0.3446f, 0.4045f},   // 19: Pool_Rim_A
    {-0.485f, 0.485f, -0.38f, 0.38f, -0.2006f, 0.3379f},   // 20: Pool_Rim_B
    {-0.395f, 0.395f, -0.455f, 0.455f, -0.2931f, 0.4351f}, // 21: Pool_Rim_C
    {-5.0f, 5.0f, -5.0f, 5.0f, -2.2f, 0.0f},               // 22: Pool_Bed
    {-0.603f, 0.603f, -0.492f, 0.492f, -0.011f, 0.518f},   // 23: rock_moss_set_02_rock08
    {-0.636f, 0.636f, -0.915f, 0.915f, -0.074f, 0.930f},   // 24: boulder_01
    {-0.275f, 0.275f, -0.275f, 0.275f, 0.0f, 0.38f},       // 25: SM_BostonFern_01
    {-0.25f, 0.25f, -0.25f, 0.25f, 0.0f, 0.34f},           // 26: SM_SilverLadyFern_01
    {-0.24f, 0.24f, -0.22f, 0.22f, 0.0f, 0.12f},           // 27: SM_CustomMoss_01
    {-0.0725f, 0.0725f, -0.037f, 0.037f, 0.0f, 0.033f},    // 28: Scree_Stone_A
    {-0.0735f, 0.0735f, -0.0445f, 0.0445f, 0.0f, 0.072f},  // 29: Scree_Stone_B
    {-0.160f, 0.160f, -0.0845f, 0.0845f, 0.0f, 0.144f},    // 30: Ridge_Rock_A
    {-0.2775f, 0.2775f, -0.918f, 0.918f, 0.0f, 0.178f},    // 31: Tree_Root_A
    {-1.5255f, 1.5255f, -0.139f, 0.139f, 0.0f, 0.290f},    // 32: Fallen_Log_A
    {-2.0195f, 2.0195f, -1.874f, 1.874f, 0.0f, 1.331f},    // 33: Rock_Cluster_A
    {-1.114f, 1.124f, -1.668f, 1.701f, -0.657f, 0.816f},   // 34: rock_moss_set_01_rock01
    {-1.273f, 1.382f, -1.619f, 1.644f, -0.466f, 0.796f},   // 35: rock_moss_set_01_rock02
    {-1.018f, 1.091f, -1.056f, 1.024f, -0.411f, 0.689f},   // 36: rock_moss_set_01_rock03
    {-0.950f, 1.177f, -1.077f, 0.887f, -0.661f, 1.107f},   // 37: rock_moss_set_01_rock04
    {-0.861f, 0.957f, -1.648f, 1.351f, -0.573f, 0.633f},   // 38: rock_moss_set_01_rock05
    {-1.201f, 0.925f, -1.277f, 1.480f, -0.528f, 0.734f},   // 39: rock_moss_set_01_rock06
    {-1.314f, 1.179f, -0.888f, 0.902f, -0.470f, 0.627f},   // 40: rock_moss_set_02_rock07
    {-0.778f, 0.851f, -0.485f, 0.526f, -0.038f, 0.572f},   // 41: rock_moss_set_02_rock09
    {-1.064f, 1.139f, -0.767f, 0.785f, -0.024f, 0.744f},   // 42: rock_moss_set_02_rock10
    {-0.986f, 0.968f, -0.575f, 0.954f, -0.257f, 1.053f},   // 43: rock_moss_set_02_rock11
    {-0.758f, 0.822f, -0.717f, 0.726f, -0.032f, 0.704f},   // 44: rock_moss_set_02_rock12
    {-1.085f, 1.007f, -0.004f, 1.134f, -0.659f, 0.597f},   // 45: rock_moss_set_02_rock13
    {-1.266f, 1.266f, -0.617f, 0.617f, -0.059f, 0.824f},   // 46: Boulder_Crag_A
    {-1.204f, 1.204f, -1.533f, 1.533f, -0.015f, 1.458f},   // 47: Boulder_Crag_B
    {-1.261f, 1.261f, -1.248f, 1.248f, -0.029f, 1.871f},   // 48: Boulder_Crag_C
    {-0.682f, 0.682f, -0.374f, 0.374f, -0.010f, 0.528f},   // 49: Boulder_Crag_D
    {-0.338f, 0.338f, -0.606f, 0.606f, -0.018f, 0.634f},   // 50: Boulder_Crag_E
    {-1.356f, 1.356f, -1.064f, 1.064f, -0.140f, 2.332f},   // 51: Rock_Cluster_B
    {-2.477f, 2.477f, -1.914f, 1.914f, -0.034f, 3.530f},   // 52: Rock_Cluster_C
    {-2.314f, 2.314f, -1.942f, 1.942f, -0.104f, 0.431f},   // 53: Flat_Slab_A
    {-4.982f, 4.982f, -5.751f, 5.751f, -0.064f, 0.782f},   // 54: Flat_Slab_B
    {-0.182f, 0.182f, -0.276f, 0.276f, -0.002f, 0.250f},   // 55: Flat_Slab_C
    {-0.056f, 0.056f, -0.043f, 0.043f, -0.002f, 0.056f},   // 56: Scree_Stone_C
    {-0.060f, 0.060f, -0.087f, 0.087f, -0.004f, 0.050f},   // 57: Scree_Stone_D
    {-0.036f, 0.036f, -0.041f, 0.041f, -0.002f, 0.071f},   // 58: Scree_Stone_E
    {-0.114f, 0.114f, -0.109f, 0.109f, -0.001f, 0.151f},   // 59: Scree_Pile_A
    {-0.123f, 0.123f, -0.126f, 0.126f, -0.006f, 0.196f},   // 60: Scree_Pile_B
    {-0.043f, 0.043f, -0.046f, 0.046f, -0.001f, 0.054f},   // 61: Pebble_Cluster_A
    {-0.049f, 0.049f, -0.037f, 0.037f, -0.012f, 0.048f},   // 62: Pebble_Cluster_B
    {-0.076f, 0.076f, -0.041f, 0.041f, -0.002f, 0.082f},   // 63: Pebble_Cluster_C
    {-0.106f, 0.106f, -0.056f, 0.056f, -0.003f, 0.072f},   // 64: Pebble_Cluster_D
    {-2.026f, 2.026f, -0.528f, 0.528f, -0.328f, 0.727f},   // 65: Fallen_Log_B
    {-0.713f, 0.713f, -0.795f, 0.795f, -0.193f, 0.380f},   // 66: Tree_Stump_A
    {-0.761f, 0.761f, -0.697f, 0.697f, -0.233f, 0.289f},   // 67: Tree_Stump_B
    {-0.870f, 0.870f, -0.413f, 0.413f, -0.022f, 0.122f},   // 68: Tree_Root_B
    {-0.165f, 0.165f, -0.625f, 0.625f, -0.026f, 0.113f},   // 69: Tree_Root_C
    {-0.076f, 0.076f, -0.520f, 0.520f, -0.063f, 0.079f},   // 70: Fallen_Branch_A
    {-0.074f, 0.074f, -0.286f, 0.286f, -0.041f, 0.057f},   // 71: Fallen_Branch_B
    {-0.153f, 0.153f, -0.134f, 0.134f, 0.012f, 2.006f},    // 72: Dead_Tree_Snag_A
    {-2.062f, 2.062f, -1.342f, 1.342f, -0.045f, 1.464f},   // 73: Dead_Tree_Snag_B
    {-0.128f, 0.128f, -0.114f, 0.114f, 0.001f, 0.440f},    // 74: Driftwood_A
    {-0.144f, 0.144f, -0.101f, 0.101f, 0.002f, 0.528f},    // 75: Driftwood_B
    {-0.23f, 0.23f, -0.21f, 0.21f, 0.0f, 0.11f},           // 76: SM_CustomMoss_02
    {-0.26f, 0.26f, -0.23f, 0.23f, 0.0f, 0.13f},           // 77: SM_CustomMoss_03
    {-0.009f, 0.009f, -0.007f, 0.007f, 0.0f, 0.028f},      // 78: Moss_Mound_A
    {-0.26f, 0.26f, -0.26f, 0.26f, 0.0f, 0.36f},           // 79: SM_BostonFern_02
    {-0.24f, 0.24f, -0.24f, 0.24f, 0.0f, 0.33f},           // 80: SM_SilverLadyFern_02
    {-0.27f, 0.27f, -0.25f, 0.25f, 0.0f, 0.36f},           // 81: SM_Fern_01
    {-0.276f, 0.276f, -0.307f, 0.307f, -0.029f, 0.258f},   // 82: Fern_Clump_A
    {-0.29f, 0.29f, -0.27f, 0.27f, 0.0f, 0.42f},           // 83: SM_Taro_01
    {-0.26f, 0.26f, -0.24f, 0.24f, 0.0f, 0.40f},           // 84: SM_JungleGinger_01
    {-0.22f, 0.22f, -0.22f, 0.22f, 0.0f, 0.14f},           // 85: SM_KikuyuGrass_01
    {-0.060f, 0.060f, -0.060f, 0.060f, -0.003f, 0.154f},   // 86: Grass_Clump_A
    {-0.093f, 0.093f, -0.081f, 0.081f, -0.002f, 0.138f},   // 87: Grass_Clump_B
    {-0.23f, 0.23f, -0.22f, 0.22f, 0.0f, 0.12f},           // 88: SM_GroundCover_01
    {-0.21f, 0.21f, -0.20f, 0.20f, 0.0f, 0.06f}            // 89: SM_DeadLeaves_01
}};

// Per-kind scale normalization so oversized/undersized scans match their family's target world footprint.
constexpr std::array<float, static_cast<size_t>(TerrainDressKind::kCount)> kTerrainDressScaleNorm = {{
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, // 0..11
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,       // 12..22
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,       // 23..33
    0.52f, 0.52f, 0.68f, 0.64f, 0.56f, 0.58f, 0.64f, 0.85f, 0.70f, 0.72f, 0.85f, 0.74f, // 34..45 mossy rocks
    0.72f, 0.62f, 0.65f, 1.05f, 1.15f, 1.15f, 0.78f,                        // 46..52 crags & clusters
    0.36f, 0.17f, 1.0f,                                                     // 53..55 flat slabs
    1.05f, 1.05f, 0.95f, 1.0f, 0.82f,                                       // 56..60 scree
    1.10f, 1.05f, 0.95f, 1.0f,                                              // 61..64 pebbles
    0.48f, 1.0f, 1.0f, 1.05f, 1.10f, 1.0f, 1.20f, 1.0f, 0.48f, 1.0f, 0.86f, // 65..75 wood/logs/stumps/roots/snags/driftwood
    1.0f, 0.95f, 4.0f,                                                      // 76..78 moss
    1.0f, 1.0f, 1.0f, 1.10f, 1.0f, 1.0f,                                    // 79..84 ferns & gully plants
    1.0f, 0.95f, 1.0f, 1.0f, 1.25f                                          // 85..89 grass & ground cover
}};

constexpr CellPos kTerrainDressDirs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

constexpr uint8_t kTerrainDressSeamCoverPad = 1;

constexpr std::array<TerrainDressKind, 13> kTerrainDressMossyBoulders = {{
    TerrainDressKind::kMossyBoulder, TerrainDressKind::kMossRock01, TerrainDressKind::kMossRock02,
    TerrainDressKind::kMossRock03,   TerrainDressKind::kMossRock04, TerrainDressKind::kMossRock05,
    TerrainDressKind::kMossRock06,   TerrainDressKind::kMossRock07, TerrainDressKind::kMossRock09,
    TerrainDressKind::kMossRock10,   TerrainDressKind::kMossRock11, TerrainDressKind::kMossRock12,
    TerrainDressKind::kMossRock13
}};

constexpr std::array<TerrainDressKind, 6> kTerrainDressLichenBoulders = {{
    TerrainDressKind::kLichenBoulder, TerrainDressKind::kBoulderCragA, TerrainDressKind::kBoulderCragB,
    TerrainDressKind::kBoulderCragC,  TerrainDressKind::kBoulderCragD, TerrainDressKind::kBoulderCragE
}};

constexpr std::array<TerrainDressKind, 3> kTerrainDressRockClusters = {{
    TerrainDressKind::kRockCluster, TerrainDressKind::kRockClusterB, TerrainDressKind::kRockClusterC
}};

constexpr std::array<TerrainDressKind, 3> kTerrainDressFlatSlabsRock = {{
    TerrainDressKind::kFlatSlabA, TerrainDressKind::kFlatSlabB, TerrainDressKind::kFlatSlabC
}};

constexpr std::array<TerrainDressKind, 5> kTerrainDressScreeStones = {{
    TerrainDressKind::kScreeStoneA, TerrainDressKind::kScreeStoneB, TerrainDressKind::kScreeStoneC,
    TerrainDressKind::kScreeStoneD, TerrainDressKind::kScreeStoneE
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressScreePiles = {{
    TerrainDressKind::kScreePileA, TerrainDressKind::kScreePileB
}};

constexpr std::array<TerrainDressKind, 4> kTerrainDressPebbles = {{
    TerrainDressKind::kPebbleClusterA, TerrainDressKind::kPebbleClusterB,
    TerrainDressKind::kPebbleClusterC, TerrainDressKind::kPebbleClusterD
}};

constexpr std::array<TerrainDressKind, 6> kTerrainDressFerns = {{
    TerrainDressKind::kCliffFernA,       TerrainDressKind::kCliffFernB, TerrainDressKind::kBostonFern02,
    TerrainDressKind::kSilverLadyFern02, TerrainDressKind::kWildFern01, TerrainDressKind::kFernClumpA
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressGullyPlants = {{
    TerrainDressKind::kTaro01, TerrainDressKind::kJungleGinger01
}};

constexpr std::array<TerrainDressKind, 4> kTerrainDressMossMounds = {{
    TerrainDressKind::kMossClump, TerrainDressKind::kCustomMoss02,
    TerrainDressKind::kCustomMoss03, TerrainDressKind::kMossMoundA
}};

constexpr std::array<TerrainDressKind, 3> kTerrainDressTreeRoots = {{
    TerrainDressKind::kTreeRoot, TerrainDressKind::kTreeRootB, TerrainDressKind::kTreeRootC
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressFallenLogsRock = {{
    TerrainDressKind::kFallenLog, TerrainDressKind::kFallenLogB
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressTreeStumps = {{
    TerrainDressKind::kTreeStumpA, TerrainDressKind::kTreeStumpB
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressFallenBranches = {{
    TerrainDressKind::kFallenBranchA, TerrainDressKind::kFallenBranchB
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressDeadTrees = {{
    TerrainDressKind::kDeadTreeSnagA, TerrainDressKind::kDeadTreeSnagB
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressDriftwood = {{
    TerrainDressKind::kDriftwoodA, TerrainDressKind::kDriftwoodB
}};

constexpr std::array<TerrainDressKind, 3> kTerrainDressGrassClumps = {{
    TerrainDressKind::kKikuyuGrass01, TerrainDressKind::kGrassClumpA, TerrainDressKind::kGrassClumpB
}};

constexpr std::array<TerrainDressKind, 2> kTerrainDressGroundCovers = {{
    TerrainDressKind::kGroundCover01, TerrainDressKind::kDeadLeaves01
}};

float terrainDressUnit(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

uint8_t terrainDressByte(float v) {
    return static_cast<uint8_t>(255 * terrainDressUnit(v));
}

bool terrainDressRock(const Map& map, CellPos c) {
    return map.onGround(c) && map.terrain(c) == Terrain::Rock;
}

template <size_t N>
TerrainDressKind terrainDressPickPool(uint64_t seed, uint64_t salt, int x, int y, Rng& rng,
                                      const std::array<TerrainDressKind, N>& pool) {
    const float patch = terrainNoise(seed ^ salt, x, y, 22.0f);
    const float mixed = std::clamp(patch * 0.72f + rng.unit() * 0.28f, 0.0f, 0.9999f);
    const size_t idx = std::min(N - 1, static_cast<size_t>(mixed * static_cast<float>(N)));
    return pool[idx];
}

// Match the four-cell mean used at each summit vertex, including where a ridge
// drops away on two sides. Only sample corners belonging to an existing rock.
float terrainDressCorner(const Map& map, int x, int y) {
    float total = 0;
    int count = 0;
    for (int v : {y - 1, y}) {
        for (int u : {x - 1, x}) {
            const CellPos cell{u, v};
            if (terrainDressRock(map, cell)) {
                total += map.groundHeight(cell) + map.rockHeight(cell);
                ++count;
            }
        }
    }
    return count > 0 ? total / static_cast<float>(count) : 0.0f;
}

// Lower and upper height bounds across both possible quad triangulations.
// Always brackets bilinear interpolation: lo <= bilerp <= hi.
void terrainDressQuadRange(float h00, float h10, float h01, float h11, float fx, float fy, float& lo, float& hi) {
    const float triA =
        fx >= fy ? h00 + (h10 - h00) * fx + (h11 - h10) * fy : h00 + (h11 - h01) * fx + (h01 - h00) * fy;
    const float triB = fx + fy <= 1.0f ? h00 + (h10 - h00) * fx + (h01 - h00) * fy
                                       : h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fy);
    lo = std::min(triA, triB);
    hi = std::max(triA, triB);
}

void terrainDressGroundRange(const Map& map, float x, float y, float& lo, float& hi) {
    const float cx = std::clamp(x, 0.0f, static_cast<float>(map.width() - 1));
    const float cy = std::clamp(y, 0.0f, static_cast<float>(map.height() - 1));
    const int x0 = static_cast<int>(cx);
    const int y0 = static_cast<int>(cy);
    const int x1 = std::min(x0 + 1, map.width() - 1);
    const int y1 = std::min(y0 + 1, map.height() - 1);
    terrainDressQuadRange(map.groundHeight(x0, y0), map.groundHeight(x1, y0), map.groundHeight(x0, y1), map.groundHeight(x1, y1),
                          cx - static_cast<float>(x0), cy - static_cast<float>(y0), lo, hi);
}

bool terrainDressRockTopRange(const Map& map, float x, float y, float& lo, float& hi) {
    if (x < 0.0f || y < 0.0f || x >= static_cast<float>(map.width()) || y >= static_cast<float>(map.height())) {
        return false;
    }
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    if (!terrainDressRock(map, {x0, y0})) {
        return false;
    }
    const float fx = std::clamp(x - static_cast<float>(x0), 0.0f, 1.0f);
    const float fy = std::clamp(y - static_cast<float>(y0), 0.0f, 1.0f);
    terrainDressQuadRange(terrainDressCorner(map, x0, y0), terrainDressCorner(map, x0 + 1, y0), terrainDressCorner(map, x0, y0 + 1),
                          terrainDressCorner(map, x0 + 1, y0 + 1), fx, fy, lo, hi);
    return true;
}

// True when (wx, wy) sits on solid rock at least `margin` metres clear of every exposed
// cliff lip (rock/non-rock boundary) and every interior cliff face (drop >= faceGrade).
bool terrainDressLipClear(const Map& map, float wx, float wy, float margin, float faceGrade) {
    if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
        return false;
    }
    const int cx = static_cast<int>(std::floor(wx));
    const int cy = static_cast<int>(std::floor(wy));
    if (!terrainDressRock(map, {cx, cy})) {
        return false;
    }
    const float padMargin = margin + 0.02f;
    const float marginSq = padMargin * padMargin;
    const int reach = static_cast<int>(std::ceil(padMargin));
    for (int ny = cy - reach; ny <= cy + reach; ++ny) {
        for (int nx = cx - reach; nx <= cx + reach; ++nx) {
            const CellPos nc{nx, ny};
            if (!map.onGround(nc)) {
                continue;
            }
            if (!terrainDressRock(map, nc)) {
                const float dx = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                const float dy = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                if (dx * dx + dy * dy < marginSq) {
                    return false;
                }
                continue;
            }
            const float topA = map.groundHeight(nc) + map.rockHeight(nc);
            const CellPos east{nx + 1, ny};
            if (terrainDressRock(map, east)) {
                const float topB = map.groundHeight(east) + map.rockHeight(east);
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = wx - static_cast<float>(nx + 1);
                    const float ey = std::max({static_cast<float>(ny) - wy, 0.0f, wy - static_cast<float>(ny + 1)});
                    if (ex * ex + ey * ey < marginSq) {
                        return false;
                    }
                }
            }
            const CellPos north{nx, ny + 1};
            if (terrainDressRock(map, north)) {
                const float topB = map.groundHeight(north) + map.rockHeight(north);
                if (std::abs(topA - topB) >= faceGrade) {
                    const float ex = std::max({static_cast<float>(nx) - wx, 0.0f, wx - static_cast<float>(nx + 1)});
                    const float ey = wy - static_cast<float>(ny + 1);
                    if (ex * ex + ey * ey < marginSq) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

void terrainDressTransformPoint(float px, float py, float yawRad, float leanRad, float sx, float sy, float sz, bool mirror, float lx,
                                float ly, float lz, float& wx, float& wy, float& rz) {
    float ux = lx * sx;
    if (mirror) {
        ux = -ux;
    }
    const float uy = ly * sy;
    const float uz = lz * sz;
    const float csL = std::cos(leanRad);
    const float snL = std::sin(leanRad);
    const float ry = uy * csL - uz * snL;
    rz = uy * snL + uz * csL;
    const float csY = std::cos(yawRad);
    const float snY = std::sin(yawRad);
    wx = px + ux * csY - ry * snY;
    wy = py + ux * snY + ry * csY;
}

// Verify all 8 transformed corners of a face/seam-cover piece stay inside solid Rock
// cells and behind the owning cell's face plane (zero behind, zero walkable clipping).
bool terrainDressFaceBoxSafe(const Map& map, TerrainDressKind kind, float px, float py, float yawDeg, float leanDeg, float sx, float sy,
                             float sz, bool mirror, CellPos owner, CellPos d, bool allowSharedSeam) {
    const auto& b = kTerrainDressBounds[static_cast<size_t>(kind)];
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float yawRad = yawDeg * kRad;
    const float leanRad = leanDeg * kRad;
    const float dx = static_cast<float>(d.x);
    const float dy = static_cast<float>(d.y);
    const CellPos mapped{static_cast<int>(px - dx * 0.25f), static_cast<int>(py - dy * 0.25f)};
    if (!allowSharedSeam && (mapped.x != owner.x || mapped.y != owner.y)) {
        return false;
    }
    if (!terrainDressRock(map, mapped)) {
        return false;
    }
    float xlo = px, xhi = px, ylo = py, yhi = py;
    for (float lz : {b.minZ, b.maxZ}) {
        for (float ly : {b.minY, b.maxY}) {
            for (float lx : {b.minX, b.maxX}) {
                float wx = 0.0f, wy = 0.0f, rz = 0.0f;
                terrainDressTransformPoint(px, py, yawRad, leanRad, sx, sy, sz, mirror, lx, ly, lz, wx, wy, rz);
                if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
                    return false;
                }
                const float proj = (wx - static_cast<float>(mapped.x) - 0.5f) * dx + (wy - static_cast<float>(mapped.y) - 0.5f) * dy;
                if (proj > 0.4995f) {
                    return false;
                }
                xlo = std::min(xlo, wx);
                xhi = std::max(xhi, wx);
                ylo = std::min(ylo, wy);
                yhi = std::max(yhi, wy);
            }
        }
    }
    const int gx0 = static_cast<int>(std::floor(xlo + 0.0001f));
    const int gx1 = static_cast<int>(std::ceil(xhi - 0.0001f));
    const int gy0 = static_cast<int>(std::floor(ylo + 0.0001f));
    const int gy1 = static_cast<int>(std::ceil(yhi - 0.0001f));
    for (int gy = gy0; gy < gy1; ++gy) {
        for (int gx = gx0; gx < gx1; ++gx) {
            if (!terrainDressRock(map, {gx, gy})) {
                return false;
            }
        }
    }
    return true;
}

// Compute the lowest support height under a cliff column's base footprint (9 points),
// accounting for scale, mirror, yaw and lean.
float terrainDressColumnBase(const Map& map, TerrainDressKind kind, float px, float py, float yawDeg, float leanDeg, float sx, float sy,
                             float sz, bool mirror, bool interior, float fallback) {
    const auto& b = kTerrainDressBounds[static_cast<size_t>(kind)];
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float yawRad = yawDeg * kRad;
    const float leanRad = leanDeg * kRad;
    const float midX = 0.5f * (b.minX + b.maxX);
    const float midY = 0.5f * (b.minY + b.maxY);
    const float xs[] = {b.minX, midX, b.maxX};
    const float ys[] = {b.minY, midY, b.maxY};
    float best = fallback;
    for (float ly : ys) {
        for (float lx : xs) {
            float wx = 0.0f, wy = 0.0f, rz = 0.0f;
            terrainDressTransformPoint(px, py, yawRad, leanRad, sx, sy, sz, mirror, lx, ly, b.minZ, wx, wy, rz);
            float lo = 0.0f, hi = 0.0f;
            if (interior) {
                if (!terrainDressRockTopRange(map, wx, wy, lo, hi)) {
                    terrainDressGroundRange(map, wx, wy, lo, hi);
                }
            } else {
                terrainDressGroundRange(map, wx, wy, lo, hi);
            }
            best = std::min(best, lo - std::max(0.0f, rz - b.minZ * sz));
            best = std::min(best, lo);
        }
    }
    return best;
}

struct TerrainDressSeatArgs {
    TerrainDressKind kind;
    float px;
    float py;
    float yawDeg;
    float leanDeg;
    float sx;
    float sy;
    float sz;
    bool mirror;
    bool onRock;
    bool allowWater;
    float lipMarginM;
    float maxSpanM;
    float sinkFrac;
    float capZ;  // upper bound on z (e.g. pool water level), or +inf
};

// Validate a piece's full rotated footprint (9 base points + 8 3D bounding corners),
// enforce lip margin and support span, compute seated base z, and enforce the 0.15 m
// walkable no-clipping rule. Returns false if the placement must be rejected.
bool terrainDressSeat(const Map& map, const TerrainRules& r, const TerrainDressSeatArgs& a, float& outZ) {
    const auto& b = kTerrainDressBounds[static_cast<size_t>(a.kind)];
    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float yawRad = a.yawDeg * kRad;
    const float leanRad = a.leanDeg * kRad;
    const float midX = 0.5f * (b.minX + b.maxX);
    const float midY = 0.5f * (b.minY + b.maxY);
    const float xs[] = {b.minX, midX, b.maxX};
    const float ys[] = {b.minY, midY, b.maxY};
    const float pieceHeight = (b.maxZ - b.minZ) * a.sz;

    // Fast triangle-inequality check: if the centre is clear by lipMargin + bounding radius,
    // all 9 base samples and all 8 3D corners are guaranteed clear of every cliff lip.
    bool centerClearAll = false;
    if (a.onRock) {
        const float maxRx = std::max(std::abs(b.minX), std::abs(b.maxX)) * a.sx;
        const float maxRy = std::max(std::abs(b.minY), std::abs(b.maxY)) * a.sy;
        const float maxRz = std::max(std::abs(b.minZ), std::abs(b.maxZ)) * a.sz;
        const float boundR = std::hypot(maxRx, maxRy + std::abs(std::sin(leanRad)) * maxRz) + 0.05f;
        centerClearAll = terrainDressLipClear(map, a.px, a.py, a.lipMarginM + boundR, r.faceGrade);
    }

    float minLo = std::numeric_limits<float>::infinity();
    float maxHi = -std::numeric_limits<float>::infinity();
    float minAdjusted = std::numeric_limits<float>::infinity();
    const float minZs = b.minZ * a.sz;

    for (float ly : ys) {
        for (float lx : xs) {
            float wx = 0.0f, wy = 0.0f, rz = 0.0f;
            terrainDressTransformPoint(a.px, a.py, yawRad, leanRad, a.sx, a.sy, a.sz, a.mirror, lx, ly, b.minZ, wx, wy, rz);
            if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
                return false;
            }
            const CellPos sc{static_cast<int>(std::floor(wx)), static_cast<int>(std::floor(wy))};
            if (!map.onGround(sc)) {
                return false;
            }
            float lo = 0.0f, hi = 0.0f;
            if (a.onRock) {
                if (!centerClearAll && !terrainDressLipClear(map, wx, wy, a.lipMarginM, r.faceGrade)) {
                    return false;
                }
                if (!terrainDressRockTopRange(map, wx, wy, lo, hi)) {
                    return false;
                }
            } else {
                const Terrain t = map.terrain(sc);
                if (t == Terrain::Rock) {
                    return false;
                }
                if (!a.allowWater && (t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh)) {
                    return false;
                }
                terrainDressGroundRange(map, wx, wy, lo, hi);
            }
            minLo = std::min(minLo, lo);
            maxHi = std::max(maxHi, hi);
            minAdjusted = std::min(minAdjusted, lo - rz);
        }
    }

    if (maxHi - minLo > a.maxSpanM) {
        return false;
    }

    // Check rotated 3D corners for overhanging a lip and for overlapping walkable cells.
    float xlo = a.px, xhi = a.px, ylo = a.py, yhi = a.py;
    float maxTopRz = b.maxZ * a.sz;
    for (float lz : {b.minZ, b.maxZ}) {
        for (float ly : {b.minY, b.maxY}) {
            for (float lx : {b.minX, b.maxX}) {
                float wx = 0.0f, wy = 0.0f, rz = 0.0f;
                terrainDressTransformPoint(a.px, a.py, yawRad, leanRad, a.sx, a.sy, a.sz, a.mirror, lx, ly, lz, wx, wy, rz);
                if (wx < 0.0f || wy < 0.0f || wx >= static_cast<float>(map.width()) || wy >= static_cast<float>(map.height())) {
                    return false;
                }
                if (a.onRock && lz == b.maxZ && !centerClearAll && !terrainDressLipClear(map, wx, wy, a.lipMarginM, r.faceGrade)) {
                    return false;
                }
                xlo = std::min(xlo, wx);
                xhi = std::max(xhi, wx);
                ylo = std::min(ylo, wy);
                yhi = std::max(yhi, wy);
                if (lz == b.maxZ) {
                    maxTopRz = std::max(maxTopRz, rz);
                }
            }
        }
    }

    const float sinkM = a.sinkFrac * pieceHeight;
    float pz = std::min(minAdjusted, minLo - minZs) - sinkM;
    if (std::isfinite(a.capZ)) {
        pz = std::min(pz, a.capZ);
    }

    // Enforce solid/walkable cell consistency and the 0.15 m walkable no-clipping rule.
    const int gx0 = std::max(0, static_cast<int>(std::floor(xlo + 0.0001f)));
    const int gx1 = std::min(map.width(), static_cast<int>(std::ceil(xhi - 0.0001f)));
    const int gy0 = std::max(0, static_cast<int>(std::floor(ylo + 0.0001f)));
    const int gy1 = std::min(map.height(), static_cast<int>(std::ceil(yhi - 0.0001f)));
    for (int gy = gy0; gy < gy1; ++gy) {
        for (int gx = gx0; gx < gx1; ++gx) {
            const CellPos gc{gx, gy};
            if (!map.onGround(gc)) {
                return false;
            }
            const Terrain t = map.terrain(gc);
            if (a.onRock) {
                if (t != Terrain::Rock) {
                    return false;
                }
            } else {
                if (t == Terrain::Rock) {
                    return false;
                }
                if (!a.allowWater && (t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh)) {
                    return false;
                }
                if (map.groundWalkable(gc)) {
                    pz = std::min(pz, map.groundHeight(gc) + r.showM - maxTopRz);
                }
            }
        }
    }

    // Reject if walkable height clamping buried most of the piece below the surface.
    if (!a.onRock && (pz + b.maxZ * a.sz <= minLo + 0.25f * pieceHeight || pz + b.maxZ * a.sz <= 0.5f * (minLo + maxHi))) {
        return false;
    }

    outZ = pz;
    return true;
}

struct TerrainDressSite {
    float top;
    float rock;
    int wetDist;
    int rockDist;
    int openDist;
    float wall;
};

// Two box passes in each direction give a separable tent. Keep both
// passes in integer precision until the final normalization to bytes.
void terrainDressBlur(const std::vector<CellCover>& raw, int pitch, int radius, int w, int h, CellCover* dst, int dstStride) {
    using Channels = std::array<uint8_t, 6>;
    using Row = std::array<int, 6>;
    std::vector<Row> rows(static_cast<size_t>(w * (h + 2 * radius)));
    for (int y = 0; y < h + 2 * radius; ++y) {
        for (int x = 0; x < w; ++x) {
            Row& sum = rows[static_cast<size_t>(y * w + x)];
            for (int k = -radius; k <= radius; ++k) {
                const auto v = std::bit_cast<Channels>(raw[static_cast<size_t>(y * pitch + x + radius + k)]);
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
        }
    }
    const int weight = (radius + 1) * (radius + 1);
    const int divisor = weight * weight;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            Row sum{};
            for (int k = -radius; k <= radius; ++k) {
                const Row& v = rows[static_cast<size_t>((y + radius + k) * w + x)];
                for (size_t j = 0; j < sum.size(); ++j) {
                    sum[j] += v[j] * (radius + 1 - std::abs(k));
                }
            }
            Channels result{};
            for (size_t j = 0; j < sum.size(); ++j) {
                result[j] = static_cast<uint8_t>((sum[j] + divisor / 2) / divisor);
            }
            dst[static_cast<size_t>(y * dstStride + x)] = std::bit_cast<CellCover>(result);
        }
    }
}

float terrainDressCluster(uint64_t seed, uint64_t salt, int x, int y, float span, float threshold) {
    const float n = terrainNoise(seed ^ salt, x, y, span);
    return terrainRamp((n - threshold) / (1.0f - threshold));
}

// Whether a waterfall comes over this side of the cell.
bool terrainDressSpill(const Map& map, int x, int y, CellPos d) {
    for (const auto& f : map.waterfalls()) {
        if (static_cast<int>(f.x - f.nx * 0.5f) == x && static_cast<int>(f.y - f.ny * 0.5f) == y && static_cast<float>(d.x) == f.nx &&
            static_cast<float>(d.y) == f.ny) {
            return true;
        }
    }
    return false;
}

// A column is owned by the solid cell. Local +Y points into that cell. The back corners of a
// yawed rectangle need lateral clearance too, even where the column stands alone.
struct TerrainDressWriter {
    using enum TerrainDressKind;
    const Map& map;
    const TerrainRules& r;
    std::vector<TerrainPiece>& out;
    Rng rng;
    uint64_t mapSeed = 0;
    float tint = 0, wet = 0, shade = 0;

    void put(TerrainDressKind kind, float x, float y, float z, float yaw, float sx, float sy, float sz, bool mirror, float lean = 0.0f,
             uint8_t padTag = 0) {
        const float height = std::isfinite(map.waterTable()) ? z - map.waterTable() : z;
        const float exposure = terrainDressUnit(height / r.weatherM) * (1 - r.exposure) + (1 - shade) * r.exposure;
        const float tintSample = tint + rng.range(-r.tintJitter, r.tintJitter);
        out.push_back({static_cast<uint16_t>(kind), static_cast<uint8_t>(mirror), terrainDressByte(shade * r.faceMoss + wet * r.faceWet),
                       terrainDressByte(wet), terrainDressByte(exposure), terrainDressByte(tintSample), padTag, x, y, z, yaw, sx, sy, sz,
                       lean});
    }

    // The first moment of the local solid mask estimates the inward normal.
    // Limit each stair's two half faces to its own quadrant, including jitter.
    float normalAngle(CellPos c, CellPos d) const {
        int along = 0, into = 0;
        for (int v = -r.normalRadius; v <= r.normalRadius; ++v) {
            for (int u = -r.normalRadius; u <= r.normalRadius; ++u) {
                if (terrainDressRock(map, {c.x + u, c.y + v})) {
                    along += u * d.y - v * d.x;
                    into -= u * d.x + v * d.y;
                }
            }
        }
        return std::atan2(static_cast<float>(along), static_cast<float>(std::max(1, into)));
    }

    void column(CellPos c, int side, float bottom, float top, float grade, const Waterfall* fall) {
        const auto d = kTerrainDressDirs[side];
        const float dx = static_cast<float>(d.x), dy = static_cast<float>(d.y);
        const float yaw = static_cast<float>(side * 90);
        const float x = static_cast<float>(c.x) + 0.5f + dx * 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f + dy * 0.5f;
        const bool odd = (c.x + c.y) % 2 != 0;
        const CellPos left{c.x + d.y, c.y - d.x};
        const CellPos right{c.x - d.y, c.y + d.x};
        const bool interior = terrainDressRock(map, {c.x + d.x, c.y + d.y});
        bool outer = !interior && !terrainDressRock(map, left);
        bool inner = !interior && terrainDressRock(map, right) && terrainDressRock(map, {right.x + d.x, right.y + d.y});
        const bool mirror = !outer && !inner && rng.below(2) != 0;
        const float origBottom = bottom;
        if (fall && top > bottom + 0.58f) {
            // Replace the centre strip, never lay a second wall on top of it.
            wet = 1;
            const float sillX = x - dx * r.faceInsetM;
            const float sillY = y - dy * r.faceInsetM;
            const float fallSx = 0.5f - rng.range(0.0f, 0.03f);
            const float baseSupport =
                terrainDressColumnBase(map, kFallFaceA, sillX, sillY, yaw, 0.0f, fallSx, 1.0f, 1.0f, mirror, false, bottom);
            float z = baseSupport - r.faceSinkM;
            const int count = static_cast<int>(std::ceil((top - 0.58f - z) / 4.0f));
            for (int n = count; n > 0; --n) {
                const float h = (top - 0.58f - z) / static_cast<float>(n);
                const float courseSx = std::max(0.42f, fallSx - rng.range(0.0f, 0.02f));
                const TerrainDressKind fKind = ((n + (odd ? 1 : 0)) % 2 != 0) ? kFallFaceA : kFallFaceB;
                put(fKind, sillX, sillY, z, yaw, courseSx, 1.0f, h / 4.0f, mirror);
                z += h;
            }
            const bool wide = terrainDressRock(map, left) && terrainDressRock(map, right);
            put(odd ? kFallLipB : kFallLipA, sillX, sillY, top, yaw, (wide ? 3.0f : 1.0f) / 4.0f, (1.0f - r.faceInsetM) / 1.26f, 1.0f,
                mirror);
            return;
        }

        constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
        const float baseNormDeg = interior ? 0.0f : normalAngle(c, d) / kRad;
        // Rich yaw variation on straight and gently curving walls; smoothly taper near 45 deg
        // so crisp diagonal stairs keep accurate return geometry while never clamping identically.
        const float diagBlend = terrainRamp((std::abs(baseNormDeg) - 30.0f) / 11.0f);
        const float effYawJitter = interior ? std::min(r.faceYawJitterDeg, 2.5f) : std::lerp(r.faceYawJitterDeg, r.yawJitter, diagBlend);
        const float paritySign = odd ? 1.0f : -1.0f;
        const float yawBias = paritySign * effYawJitter * 0.25f;
        const float yawRand = yawBias + rng.range(-effYawJitter * 0.72f, effYawJitter * 0.72f);
        const float maxBase = std::max(0.0f, 44.92f - effYawJitter);
        const float clampedBase = std::clamp(baseNormDeg, -maxBase, maxBase);
        const float angle = std::clamp(clampedBase + yawRand, -44.95f, 44.95f);
        const float sn = std::sin(angle * kRad), cs = std::cos(angle * kRad);
        const float skew = std::abs(sn);
        // Fit the full swept box (including leaves) in a rectangle of solid cells.
        const bool deep = terrainDressRock(map, {c.x - d.x, c.y - d.y});
        const auto room = [&](CellPos n) {
            return terrainDressRock(map, n) && (!deep || terrainDressRock(map, {n.x - d.x, n.y - d.y})) ? 1.5f : 0.5f;
        };
        const float shift = (sn < 0 ? room(right) : room(left)) > 0.5f ? -sn / 2.0f : 0.0f;
        const float lo = room(left) + shift;
        const float hi = room(right) - shift;
        const float back = deep ? 2.0f : 1.0f;
        constexpr float kKitDepth = 0.9f;
        const float widthRand = rng.range(-r.widthJitter, r.widthJitter);
        const float span = (1.0f + r.overlapM + widthRand) / (cs + skew);
        const float maxSafeWidth = std::min({2.0f * ((sn > 0 ? lo : hi) - skew * kKitDepth / 2.0f) / cs,
                                             2.0f * (std::min(lo, hi) - skew * r.faceInsetM) / cs,
                                             (back - 2.0f * r.faceInsetM) / std::max(skew, 0.5f)});
        // Prevent adjacent columns from saturating at the exact same geometric width cap.
        const float width = std::min(span, maxSafeWidth * rng.range(0.94f, 1.0f));
        // Smooth wave-like base recess avoids exposing sheer vertical box sides between columns.
        const float recessWave = terrainNoise(mapSeed ^ 0x72656365ULL, c.x, c.y, r.seamRecessSpanM);
        const float recessRaw =
            std::clamp(recessWave * r.insetRangeM * 0.65f + rng.unit() * r.seamRecessJitterM, 0.0f, r.insetRangeM);
        const float recess = recessRaw * (cs - skew);
        const float front = r.faceInsetM + skew * width / 2.0f + recess;
        float clearance = (back - front - skew * width / 2.0f) / cs;
        if (skew > 0) {
            clearance = std::min(clearance, ((sn > 0 ? lo : hi) - cs * width / 2.0f) / skew);
        }
        const float leanRoll = !interior ? rng.unit() : 1.0f;
        const float leanPitch = (!interior && leanRoll < r.leanChance) ? rng.range(r.leanMinDeg, r.leanMaxDeg) : 0.0f;
        const float depth = std::min(1.0f - rng.unit() * r.depthJitter, clearance / kKitDepth);

        // Seat the lowest course below the full rotated base footprint (including lean corner lift).
        const float patchA = terrainNoise(mapSeed, c.x, c.y, r.patchSpanM);
        const float patchB = terrainNoise(mapSeed ^ 0x66616365ULL, c.x, c.y, 7.0f);
        const TerrainDressKind footKind = (patchB + (odd ? 0.12f : -0.12f)) < 0.5f ? kFootA : kFootB;
        const TerrainDressKind baseKind = interior ? (patchA < 0.5f ? kFourB : kFourC) : footKind;
        const float footPx = x - dx * front - dy * shift;
        const float footPy = y - dy * front + dx * shift;
        float seatedBottom =
            terrainDressColumnBase(map, baseKind, footPx, footPy, yaw + angle, 0.0f, width, depth, 1.0f, mirror, interior, origBottom);
        if (interior) {
            seatedBottom = std::min(
                seatedBottom,
                terrainDressColumnBase(map, kFourC, footPx, footPy, yaw + angle, 0.0f, width, depth, 1.0f, mirror, true, origBottom));
            seatedBottom = std::min(
                seatedBottom,
                terrainDressColumnBase(map, kFourB, footPx, footPy, yaw + angle, 0.0f, width, depth, 1.0f, mirror, true, origBottom));
        }
        seatedBottom -= r.faceSinkM;

        float lean = 0.0f;
        if (leanPitch > 0.0f) {
            const float leanBottom = terrainDressColumnBase(map, baseKind, footPx, footPy, yaw + angle, -leanPitch, width, depth, 1.0f,
                                                            mirror, interior, origBottom) -
                                     r.faceSinkM;
            const float drift = (top - leanBottom) * std::tan(leanPitch * kRad);
            if (std::abs(shift) + drift * skew < 0.5f && drift <= r.insetRangeM && drift + kKitDepth <= clearance) {
                lean = leanPitch;
                seatedBottom = leanBottom;
            }
        }

        float z = seatedBottom;
        const float baseOrigin = z;
        int rowIndex = 0;

        const auto course = [&](TerrainDressKind kind, float nominal, float end) {
            const float drift = (z - baseOrigin) * std::tan(lean * kRad);
            const float baseAlong = shift - drift * sn;
            const float baseInto = front + drift * cs;
            float along = baseAlong;
            float into = baseInto;
            float spanM = width;
            float courseYaw = yaw + angle;
            const float courseSz = (end - z) / nominal / std::cos(lean * kRad);

            if (kind == kLipA || kind == kLipB) {
                into -= recess;
            } else if (!interior && kind <= kEight) {
                // Running-bond row alternation + per-course width and subtle yaw variation.
                const float courseSign = ((rowIndex + (odd ? 1 : 0)) % 2 == 0) ? 1.0f : -1.0f;
                const float extRand = rng.range(0.35f, 1.0f);
                const float topDrift = (end - baseOrigin) * std::tan(lean * kRad);
                const float freeSide = (courseSign > 0 ? hi : lo) - cs * width / 2.0f -
                                       skew * (sn * courseSign > 0 ? r.faceInsetM : kKitDepth * depth) - topDrift * skew;
                const float freeBack = back - (front + topDrift * cs) - width * skew / 2.0f - kKitDepth * depth * cs;
                const float extension = std::max(0.0f, std::min({extRand * r.courseShiftM, 0.5f - r.faceInsetM - courseSign * shift,
                                                                 freeSide / (2.0f * cs), freeBack / (2.0f * std::max(skew, r.faceInsetM))}));
                const float candAlong = baseAlong + courseSign * extension * cs;
                const float candInto = baseInto + skew * extension;
                const float widthMul = rng.range(1.0f - r.courseWidthJitter, 1.0f + r.courseWidthJitter);
                const float candSpan = std::max(0.75f, (width + 2.0f * extension) * widthMul);
                const float yawDelta = diagBlend < 0.5f ? rng.range(-1.6f, 1.6f) * (1.0f - diagBlend) : 0.0f;
                const float candYaw = std::clamp(angle + yawDelta, -44.95f, 44.95f) + yaw;
                const float candPx = x - dx * candInto - dy * candAlong;
                const float candPy = y - dy * candInto + dx * candAlong;
                if (terrainDressFaceBoxSafe(map, kind, candPx, candPy, candYaw, -lean, candSpan, depth, courseSz, mirror, c, d, false)) {
                    along = candAlong;
                    into = candInto;
                    spanM = candSpan;
                    courseYaw = candYaw;
                } else {
                    const float safeSpan = width * rng.range(1.0f - r.courseWidthJitter * 0.5f, 1.0f);
                    const float safePx = x - dx * baseInto - dy * baseAlong;
                    const float safePy = y - dy * baseInto + dx * baseAlong;
                    if (terrainDressFaceBoxSafe(map, kind, safePx, safePy, yaw + angle, -lean, safeSpan, depth, courseSz, mirror, c, d,
                                                false)) {
                        spanM = safeSpan;
                    }
                }
            } else if (interior && rowIndex > 0 && kind <= kEight) {
                const float safeSpan = width * rng.range(1.0f - r.courseWidthJitter * 0.5f, 1.0f);
                const float safePx = x - dx * baseInto - dy * baseAlong;
                const float safePy = y - dy * baseInto + dx * baseAlong;
                if (terrainDressFaceBoxSafe(map, kind, safePx, safePy, yaw + angle, -lean, safeSpan, depth, courseSz, mirror, c, d,
                                            false)) {
                    spanM = safeSpan;
                }
            }
            put(kind, x - dx * into - dy * along, y - dy * into + dx * along, z, courseYaw, spanM, depth, courseSz, mirror, -lean);
            z = end;
            ++rowIndex;
        };

        if (!interior) {
            const float footTop = std::min(top, std::min(origBottom + 1.2f, z + 1.6f));
            course(footKind, 1.2f, footTop);
        }
        const bool lip = !interior && grade <= r.lipGrade && top - z > 0.8f;
        const float end = lip ? top - 0.8f : top;

        // Choose broad geological face palettes by noise rather than rigid odd/even vertical stripes.
        const std::array<TerrainDressKind, 3> fours = {{kFourA, kFourB, kFourC}};
        const size_t primaryIdx = std::min<size_t>(2, static_cast<size_t>(patchA * 3.0f));
        const size_t altIdx = (primaryIdx + (patchB < 0.5f ? 1 : 2)) % 3;
        const TerrainDressKind primaryFour = fours[primaryIdx];
        const TerrainDressKind altFour = fours[altIdx];
        const TerrainDressKind oneA = patchB < 0.5f ? kOneA : kOneB;
        const TerrainDressKind oneB = oneA == kOneA ? kOneB : kOneA;
        TerrainDressKind last = kCount;
        while (end > z) {
            const float leftM = end - z;
            TerrainDressKind kind = primaryFour;
            float nominal = 4.0f;
            if (last == kCount && leftM > 4.0f && rng.unit() < r.stagger) {
                kind = rng.below(2) ? oneA : oneB;
                nominal = 1.0f;
            } else if (outer || inner) {
                kind = outer ? kOuter : kInner;
                if (outer) {
                    outer = false;
                } else {
                    inner = false;
                }
            } else if (last != kEight && leftM > 4.5f && (patchB > 0.42f || leftM >= 8.5f) && rng.unit() < 0.48f) {
                kind = kEight;
                nominal = 8.0f;
            } else if (last == primaryFour && leftM > 2.0f) {
                kind = altFour;
            } else if (last == altFour && leftM > 2.0f) {
                kind = primaryFour;
            } else if (leftM <= 2.0f) {
                kind = (last == oneA) ? oneB : oneA;
                nominal = 1.0f;
            } else if (last == kind) {
                kind = (kind == primaryFour) ? altFour : primaryFour;
            }
            const float h = nominal * rng.range(1.0f - r.courseJitter, 1.0f + r.courseJitter);
            float next = leftM <= h + 1.0f ? end : z + h;
            if (inner && kind == kOuter) {
                next = std::min(next, z + leftM / 2.0f);
            }
            course(kind, nominal, next);
            last = kind;
        }
        if (lip) {
            course((patchA + (odd ? 0.1f : -0.1f)) < 0.5f ? kLipA : kLipB, 0.8f, top);
        }

        // Drop a narrow seam-cover rock fin/rib directly across the shared vertical joint between
        // this column and its right neighbour when both expose an open cliff face on the same side.
        if (!interior && terrainDressRock(map, right) && !terrainDressRock(map, {right.x + d.x, right.y + d.y})) {
            const float rightTop = map.groundHeight(right) + map.rockHeight(right);
            const float seamTop = std::min(top, rightTop);
            if (seamTop - origBottom >= r.seamCoverMinHeightM && rng.unit() < r.seamCoverChance) {
                const float seamW = rng.range(r.seamCoverWidthMin, r.seamCoverWidthMax);
                const float seamD = rng.range(0.55f, 0.78f);
                const float seamAngle = rng.range(-3.2f, 3.2f);
                const float seamSkew = std::abs(std::sin(seamAngle * kRad));
                const float seamFront = r.faceInsetM + 0.015f + 0.5f * seamW * seamSkew;
                // Keep pivot just inside owning cell c (< 0.5) so cell ownership is unambiguous
                // while the rib width (0.30..0.46 m) still bridges generously across the seam into right.
                const float seamAlong = 0.485f + rng.range(-0.02f, 0.01f);
                const float seamPx = x - dx * seamFront - dy * seamAlong;
                const float seamPy = y - dy * seamFront + dx * seamAlong;
                const bool seamMirror = rng.below(2) != 0;
                const TerrainDressKind seamKindA = fours[(primaryIdx + 1) % 3];
                const TerrainDressKind seamKindB = fours[(primaryIdx + 2) % 3];
                const float seamBase =
                    terrainDressColumnBase(map, seamKindA, seamPx, seamPy, yaw + seamAngle, 0.0f, seamW, seamD, 1.0f, seamMirror, false,
                                           origBottom) -
                    r.faceSinkM;
                const float coverTop = seamTop - rng.range(0.18f, 0.55f);
                if (coverTop - seamBase >= 1.2f) {
                    const float midZ = seamBase + (coverTop - seamBase) * rng.range(0.45f, 0.62f);
                    const bool splitTwo = (coverTop - seamBase) > 5.5f;
                    const float zTop1 = splitTwo ? midZ : coverTop;
                    const float sz1 = (zTop1 - seamBase) / 4.0f;
                    if (terrainDressFaceBoxSafe(map, seamKindA, seamPx, seamPy, yaw + seamAngle, 0.0f, seamW, seamD, sz1, seamMirror, c, d,
                                                true)) {
                        put(seamKindA, seamPx, seamPy, seamBase, yaw + seamAngle, seamW, seamD, sz1, seamMirror, 0.0f,
                            kTerrainDressSeamCoverPad);
                        if (splitTwo) {
                            const float seamW2 = rng.range(r.seamCoverWidthMin, r.seamCoverWidthMax);
                            const float seamAngle2 = rng.range(-3.2f, 3.2f);
                            const float sz2 = (coverTop - zTop1) / 4.0f;
                            if (terrainDressFaceBoxSafe(map, seamKindB, seamPx, seamPy, yaw + seamAngle2, 0.0f, seamW2, seamD, sz2,
                                                        !seamMirror, c, d, true)) {
                                put(seamKindB, seamPx, seamPy, zTop1, yaw + seamAngle2, seamW2, seamD, sz2, !seamMirror, 0.0f,
                                    kTerrainDressSeamCoverPad);
                            }
                        }
                    }
                }
            }
            // Anchor the seam foot with a low seated scree stone in the open ground right in front.
            if (rng.unit() < r.seamScreeChance) {
                const CellPos frontCell{c.x + d.x, c.y + d.y};
                if (map.onGround(frontCell) && map.groundWalkable(frontCell)) {
                    const TerrainDressKind screeKind =
                        terrainDressPickPool(mapSeed, 0x736d7363ULL, c.x, c.y, rng, kTerrainDressScreeStones);
                    placeProp(screeKind, frontCell, false, r.screeStoneScaleMinB, r.screeStoneScaleMaxB, r.screeStoneSinkFrac, 0.0f,
                              r.propMaxSpanM, true);
                }
            }
        }
    }

    bool boulder(CellPos c, float strength, bool solid) {
        const bool large = solid && rng.unit() < strength * r.largeChance;
        const TerrainDressKind kind = large ? kLarge : solid ? kMedium : kSmall;
        const float radius = large ? 0.637f : solid ? 0.488f : 0.277f;
        float room = 0.5f;
        if (large) {
            bool surrounded = true;
            for (int y = c.y - 1; y <= c.y + 1; ++y) {
                for (int x = c.x - 1; x <= c.x + 1; ++x) {
                    surrounded &= terrainDressRock(map, {x, y});
                }
            }
            if (surrounded) {
                room = 1.5f;
            }
        }
        const float scale = room > 0.5f ? r.clusterScale : 1.0f;
        const float sizeRand = rng.range(r.scaleMin, r.scaleMax);
        const float size = std::min(room / radius, scale * sizeRand * std::lerp(r.scaleMin, 1.0f, strength));
        // Sequence PCG draws explicitly (argument evaluation order differs on MSVC).
        const bool mirrored = rng.below(2) != 0;
        const float yaw = rng.unit() * 360.0f;
        const float px = static_cast<float>(c.x) + 0.5f;
        const float py = static_cast<float>(c.y) + 0.5f;

        float seatedZ = 0.0f;
        const TerrainDressSeatArgs args{kind,
                                        px,
                                        py,
                                        yaw,
                                        0.0f,
                                        size,
                                        size,
                                        size,
                                        mirrored,
                                        solid,
                                        false,
                                        r.lipMarginM,
                                        r.boulderMaxSpanM,
                                        r.boulderSinkFrac,
                                        std::numeric_limits<float>::infinity()};
        if (!terrainDressSeat(map, r, args, seatedZ)) {
            return false;
        }
        put(kind, px, py, seatedZ, yaw, size, size, size, mirrored);
        return true;
    }

    bool placeProp(TerrainDressKind kind, CellPos c, bool onRock, float scaleMin, float scaleMax, float sinkFrac, float lipMargin,
                   float maxSpan, bool allowLean) {
        const float px = static_cast<float>(c.x) + rng.range(0.2f, 0.8f);
        const float py = static_cast<float>(c.y) + rng.range(0.2f, 0.8f);
        const float norm = kTerrainDressScaleNorm[static_cast<size_t>(kind)];
        const float scale = rng.range(scaleMin, scaleMax) * norm;
        const bool mirrored = rng.below(2) != 0;
        const float yaw = rng.unit() * 360.0f;
        const float lean = allowLean && r.propLeanMaxDeg > 0.0f ? rng.range(-r.propLeanMaxDeg, r.propLeanMaxDeg) : 0.0f;
        float seatedZ = 0.0f;
        const TerrainDressSeatArgs args{kind,      px,      py,       yaw,      lean,
                                        scale,     scale,   scale,    mirrored, onRock,
                                        false,     lipMargin, maxSpan, sinkFrac, std::numeric_limits<float>::infinity()};
        if (!terrainDressSeat(map, r, args, seatedZ)) {
            return false;
        }
        put(kind, px, py, seatedZ, yaw, scale, scale, scale, mirrored, lean);
        return true;
    }

    void pool(const Waterfall& f) {
        wet = 1;
        shade = 0;
        const int n = static_cast<int>(std::ceil(2.0f * std::numbers::pi_v<float> * f.poolRadiusM / r.rimSpacingM));
        for (int i = 0; i < n; ++i) {
            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(n);
            const CellPos c{static_cast<int>(f.poolX + std::cos(angle) * f.poolRadiusM),
                            static_cast<int>(f.poolY + std::sin(angle) * f.poolRadiusM)};
            if (!map.onGround(c) || terrainDressRock(map, c)) {
                continue;
            }
            const float px = static_cast<float>(c.x) + 0.5f;
            const float py = static_cast<float>(c.y) + 0.5f;
            const float scale = std::min(0.5f / 0.621f, rng.range(r.scaleMin, r.scaleMax));
            const float yaw = rng.unit() * 360.0f;
            const TerrainDressKind rimKind = static_cast<TerrainDressKind>(static_cast<int>(kRimA) + i % 3);
            float seatedZ = 0.0f;
            const TerrainDressSeatArgs args{rimKind, px,          py,           yaw,
                                            0.0f,    scale,       scale,        scale,
                                            false,   false,       true,         0.0f,
                                            r.rimMaxSpanM, r.rimSinkFrac, f.bottomM};
            if (terrainDressSeat(map, r, args, seatedZ)) {
                put(rimKind, px, py, seatedZ, yaw, scale, scale, scale, false);
            }
        }
        float z = f.bottomM;
        float minPoolGround = f.bottomM;
        const int bedX0 = static_cast<int>(std::floor(f.poolX - f.poolRadiusM));
        const int bedX1 = static_cast<int>(std::ceil(f.poolX + f.poolRadiusM));
        const int bedY0 = static_cast<int>(std::floor(f.poolY - f.poolRadiusM));
        const int bedY1 = static_cast<int>(std::ceil(f.poolY + f.poolRadiusM));
        for (int y = bedY0; y <= bedY1; ++y) {
            for (int x = bedX0; x <= bedX1; ++x) {
                if (map.onGround({x, y})) {
                    const float gh = map.groundHeight(x, y);
                    minPoolGround = std::min(minPoolGround, gh);
                    if (map.groundWalkable({x, y})) {
                        z = std::min(z, gh + r.showM);
                    }
                }
            }
        }
        const float bedSz = std::max(1.0f, (z - (minPoolGround - r.faceSinkM)) / 2.2f);
        put(kBed, f.poolX, f.poolY, z, 0.0f, f.poolRadiusM / 5.0f, f.poolRadiusM / 5.0f, bedSz, false);
    }
};


// Shore and reef props (docs/design/coast-farms.md): each rules group by coast zone, gathered in noise patches,
// seated on the lowest ground under the whole footprint (never floating), low enough on walkable ground, and under
// the water surface where the group is underwater.
bool terrainDressShorePiece(TerrainDressWriter& w, const TerrainRules::ShoreProp& p, size_t which, float px, float py, float yawDeg,
                            float scale) {
    const Map& map = w.map;
    const auto& size = p.sizeM[which];
    const float hx = 0.5f * size[0] * scale;
    const float hy = 0.5f * size[1] * scale;
    const float height = size[2] * scale;
    const float rad = yawDeg * std::numbers::pi_v<float> / 180.0f;
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);
    float minLo = std::numeric_limits<float>::infinity();
    float maxHi = -std::numeric_limits<float>::infinity();
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            const float lx = static_cast<float>(i) * hx;
            const float ly = static_cast<float>(j) * hy;
            const float x = px + lx * cs - ly * sn;
            const float y = py + lx * sn + ly * cs;
            if (x < 0.0f || y < 0.0f || x >= static_cast<float>(map.width()) || y >= static_cast<float>(map.height())) {
                return false;
            }
            const CellPos c{static_cast<int>(x), static_cast<int>(y)};
            if (map.terrain(c) == Terrain::Rock || map.buildingAt(c) != kNoEntity) {
                return false;
            }
            float lo = 0.0f;
            float hi = 0.0f;
            terrainDressGroundRange(map, x, y, lo, hi);
            minLo = std::min(minLo, lo);
            maxHi = std::max(maxHi, hi);
        }
    }
    if (maxHi - minLo > p.maxSpanM) {
        return false;
    }
    float z = minLo - p.sinkFrac * height;
    const float reach = std::max(hx, hy) + 0.5f;
    const int gx0 = std::max(0, static_cast<int>(std::floor(px - reach)));
    const int gx1 = std::min(map.width() - 1, static_cast<int>(std::floor(px + reach)));
    const int gy0 = std::max(0, static_cast<int>(std::floor(py - reach)));
    const int gy1 = std::min(map.height() - 1, static_cast<int>(std::floor(py + reach)));
    for (int gy = gy0; gy <= gy1; ++gy) {
        for (int gx = gx0; gx <= gx1; ++gx) {
            if (map.groundWalkable({gx, gy})) {
                z = std::min(z, map.groundHeight(gx, gy) + w.r.showM - height);  // the 15 cm walkable limit
            }
        }
    }
    if (p.underwater && std::isfinite(map.waterTable())) {
        z = std::min(z, map.waterTable() - 0.08f - height);
    }
    // Buried for the most part: leave it out rather than show a sliver.
    if (z + height <= minLo + 0.25f * height || z + height <= minLo + 0.03f) {
        return false;
    }
    const bool mirror = w.rng.below(2) != 0;
    w.put(static_cast<TerrainDressKind>(p.kinds[which]), px, py, z, yawDeg, scale, scale, scale, mirror);
    return true;
}

void terrainDressShore(TerrainDressWriter& w, uint64_t seed, int x0, int y0, int x1, int y1) {
    const Map& map = w.map;
    const MapCoast& coast = map.coast();
    if (!coast.on || w.r.shoreProps.empty()) {
        return;
    }
    const float shoreYaw = std::atan2(coast.dirY, coast.dirX) * 180.0f / std::numbers::pi_v<float> + 90.0f;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const CellPos c{x, y};
            if (map.terrain(c) == Terrain::Rock) {
                continue;
            }
            const MapCoast::Here h = coast.at(static_cast<float>(x), static_cast<float>(y));
            if (h.zone == CoastZone::Inland) {
                continue;
            }
            const float depth = std::isfinite(map.waterTable()) ? map.waterTable() - map.groundHeight(c) : 0.0f;
            for (size_t g = 0; g < w.r.shoreProps.size(); ++g) {
                const TerrainRules::ShoreProp& p = w.r.shoreProps[g];
                if (std::find(p.zones.begin(), p.zones.end(), h.zone) == p.zones.end() || depth < p.minDepthM || depth > p.maxDepthM ||
                    (p.rocky > 0 && !h.rocky) || (p.rocky < 0 && h.rocky)) {
                    continue;
                }
                const float roll = w.rng.unit();
                if (roll >= p.chance) {
                    continue;
                }
                const uint64_t salt = 0x73686f7265ULL + g * 0x9E37ULL;
                const float cl = terrainDressCluster(seed, salt, x, y, p.patchSpanM, p.clusterThreshold);
                if (roll >= cl * p.chance) {
                    continue;
                }
                const size_t which = w.rng.below(static_cast<uint32_t>(p.kinds.size()));
                const float px = static_cast<float>(x) + w.rng.range(0.15f, 0.85f);
                const float py = static_cast<float>(y) + w.rng.range(0.15f, 0.85f);
                const float scale = w.rng.range(p.scaleMin, p.scaleMax);
                const float yaw = p.alongShore ? shoreYaw + w.rng.range(-25.0f, 25.0f) + (w.rng.below(2) != 0 ? 180.0f : 0.0f)
                                               : w.rng.unit() * 360.0f;
                w.wet = depth > -0.3f ? 1.0f : std::clamp(1.0f + depth, 0.0f, 1.0f);
                w.shade = 0.3f;
                if (terrainDressShorePiece(w, p, which, px, py, yaw, scale)) {
                    break;  // one prop a cell
                }
            }
        }
    }
    w.wet = 0.0f;
    w.shade = 0.0f;
}

} // namespace

void TerrainDress::build(const Map& map, const TerrainRules& rules, uint64_t seed, float green) {
    rules_ = rules;
    green_ = std::clamp(green, 0.0f, 1.0f);
    seed_ = seed;
    width_ = map.width();
    height_ = map.height();
    nx_ = (width_ + kChunk - 1) / kChunk;
    ny_ = (height_ + kChunk - 1) / kChunk;
    revision_ = map.terrainRevision();
    chunks_.assign(static_cast<size_t>(nx_ * ny_), {});
    cover_.clear();
    if (std::min(width_, height_) < 192 || rules.names.size() < static_cast<size_t>(TerrainDressKind::kCount)) {  // shore props follow the kit
        return;
    }
    cover_.resize(static_cast<size_t>(width_ * height_));
    rock_ = -1;
    skin_.clear();
    if (rules_.cliffs.on) {
        rock_ = static_cast<int>(splitMix64(seed ^ 0x726f636bULL) % rules_.cliffs.rocks.size());
        skin_.assign(static_cast<size_t>((width_ + 1) * (height_ + 1)), std::numeric_limits<float>::quiet_NaN());
    }
    for (int cy = 0; cy < ny_; ++cy) {
        for (int cx = 0; cx < nx_; ++cx) {
            rebuild(map, cx, cy);
        }
    }
}

void TerrainDress::refresh(const Map& map) {
    if (revision_ == map.terrainRevision() || cover_.empty()) {
        return;
    }
    std::vector<uint8_t> dirty(chunks_.size());
    constexpr int kBlock = Map::kUpperChunk;
    const int pitch = (width_ + kBlock - 1) / kBlock;
    const auto& revisions = map.terrainBlocks();
    for (size_t i = 0; i < revisions.size(); ++i) {
        if (revisions[i] <= revision_) {
            continue;
        }
        const int x = static_cast<int>(i) % pitch * kBlock;
        const int y = static_cast<int>(i) / pitch * kBlock;
        const int kReach = rock_ >= 0 ? 2 * kBlock : kBlock;  // a scanned cliff reaches further than a kit piece
        for (int cy = std::max(0, y - kReach) / kChunk; cy <= std::min(height_ - 1, y + kBlock - 1 + kReach) / kChunk; ++cy) {
            for (int cx = std::max(0, x - kReach) / kChunk; cx <= std::min(width_ - 1, x + kBlock - 1 + kReach) / kChunk; ++cx) {
                dirty[slot(cx, cy)] = 1;
            }
        }
    }
    for (size_t i = 0; i < dirty.size(); ++i) {
        if (dirty[i]) {
            rebuild(map, static_cast<int>(i) % nx_, static_cast<int>(i) / nx_);
        }
    }
    revision_ = map.terrainRevision();
}

CellCover TerrainDress::cover(CellPos c) const {
    if (cover_.empty() || c.level || c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_) {
        return {};
    }
    return cover_[static_cast<size_t>(c.y * width_ + c.x)];
}

const std::vector<std::string>& TerrainDress::surfaceVariants(TerrainSurface surface) const {
    static const std::vector<std::string> kEmpty;
    const size_t idx = static_cast<size_t>(surface);
    if (idx >= TerrainRules::kSurfaceCount) {
        return kEmpty;
    }
    return rules_.surfaces[idx].layers;
}

SurfaceBlend TerrainDress::surfaceBlend(TerrainSurface surface, CellPos c) const {
    SurfaceBlend blend{};
    const size_t sIdx = static_cast<size_t>(surface);
    if (cover_.empty() || sIdx >= TerrainRules::kSurfaceCount) {
        return blend;
    }
    const auto& group = rules_.surfaces[sIdx];
    const size_t n = std::min(group.layers.size(), SurfaceBlend::kMaxVariants);
    blend.count = static_cast<uint8_t>(n);
    if (n == 0) {
        return blend;
    }
    if (n == 1) {
        blend.weights[0] = 255;
        return blend;
    }

    const int cx = std::clamp(c.x, 0, width_ - 1);
    const int cy = std::clamp(c.y, 0, height_ - 1);
    const CellCover cov = cover({cx, cy, 0});
    const float slopeSig = static_cast<float>(std::max(cov.bareRock, cov.scree)) / 255.0f;
    const float wetSig = static_cast<float>(cov.wet) / 255.0f;
    const float shadeSig = static_cast<float>(std::max(cov.moss, cov.fern)) / 255.0f;

    std::array<float, SurfaceBlend::kMaxVariants> scores{};
    float peak = -std::numeric_limits<float>::infinity();
    const float denom = static_cast<float>(n - 1);
    for (size_t v = 0; v < n; ++v) {
        const uint64_t macroSalt = splitMix64(0x73757266ULL ^ (static_cast<uint64_t>(sIdx) << 16) ^ static_cast<uint64_t>(v));
        const uint64_t detailSalt = splitMix64(0x6465746cULL ^ (static_cast<uint64_t>(sIdx) << 16) ^ static_cast<uint64_t>(v));
        const float macroN = terrainNoise(seed_ ^ macroSalt, cx, cy, group.patchSpanM);
        const float detailN = terrainNoise(seed_ ^ detailSalt, cx, cy, group.detailSpanM);
        // Distribute decorrelated environmental affinities across variants so slope, wetness
        // and shade nudge variant transitions without locking out any patch variant.
        const float pos = static_cast<float>(v) / denom;
        const float slopeTarget = pos;
        const float wetTarget = std::fmod(pos * 1.618034f + 0.37f, 1.0f);
        const float shadeTarget = std::fmod(pos * 2.236068f + 0.61f, 1.0f);
        const float slopeAff = 1.0f - std::abs(slopeSig - slopeTarget);
        const float wetAff = 1.0f - std::abs(wetSig - wetTarget);
        const float shadeAff = 1.0f - std::abs(shadeSig - shadeTarget);
        const float s = macroN * 0.72f + detailN * 0.28f + rules_.surfaceSlopeWeight * slopeAff +
                        rules_.surfaceWetWeight * wetAff + rules_.surfaceShadeWeight * shadeAff;
        scores[v] = s;
        peak = std::max(peak, s);
    }

    std::array<float, SurfaceBlend::kMaxVariants> exps{};
    float sumExp = 0.0f;
    const float sharp = rules_.surfaceBlendSharpness;
    for (size_t v = 0; v < n; ++v) {
        exps[v] = std::exp((scores[v] - peak) * sharp);
        sumExp += exps[v];
    }

    int total = 0;
    size_t bestIdx = 0;
    float bestExp = -1.0f;
    for (size_t v = 0; v < n; ++v) {
        if (exps[v] > bestExp) {
            bestExp = exps[v];
            bestIdx = v;
        }
        const int w = static_cast<int>(std::floor(exps[v] / sumExp * 255.0f + 0.5f));
        blend.weights[v] = static_cast<uint8_t>(std::clamp(w, 0, 255));
        total += blend.weights[v];
    }
    const int diff = 255 - total;
    blend.weights[bestIdx] = static_cast<uint8_t>(std::clamp(static_cast<int>(blend.weights[bestIdx]) + diff, 0, 255));
    return blend;
}

TerrainSurface TerrainDress::cellSurface(const Map& map, CellPos c) const {
    const Terrain t = map.terrain(c);
    const CellCover cov = cover(c);
    if (t == Terrain::Rock) {
        if (cov.wet >= 135) {
            return TerrainSurface::WetRock;
        }
        if (cov.moss >= 150 && cov.bareRock < 160) {
            return TerrainSurface::Moss;
        }
        return TerrainSurface::CliffRock;
    }
    if (t == Terrain::RoughStone) {
        return cov.scree >= 110 ? TerrainSurface::Scree : TerrainSurface::CliffRock;
    }
    if (t == Terrain::Sand) {
        return cov.wet >= 145 ? TerrainSurface::Pebbles : TerrainSurface::Sand;
    }
    if (t == Terrain::Mud || t == Terrain::Marsh) {
        return TerrainSurface::Mud;
    }
    if (t == Terrain::Water || t == Terrain::ShallowWater) {
        return TerrainSurface::Pebbles;
    }
    if (cov.wet >= 195 && cov.scree < 120) {
        return TerrainSurface::Mud;
    }
    if (cov.scree >= 140) {
        return TerrainSurface::Scree;
    }
    if (cov.bareRock >= 140) {
        return TerrainSurface::Gravel;
    }
    if (cov.moss >= 155) {
        return TerrainSurface::Moss;
    }
    if (cov.fern >= 110) {
        return TerrainSurface::ForestFloor;
    }
    if (cov.grass >= 110) {
        return TerrainSurface::Grass;
    }
    if (cov.wet < 60) {
        return TerrainSurface::DryDirt;
    }
    return TerrainSurface::Dirt;
}

int TerrainDress::habitat(const std::string& plant) const {
    if (!cover_.empty()) {
        for (size_t i = 0; i < rules_.affinities.size(); ++i) {
            if (rules_.affinities[i].plant == plant) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

float TerrainDress::commonality(int habitatIndex, CellCover weights) const {
    const auto& a = rules_.affinities[static_cast<size_t>(habitatIndex)];
    const int channels[] = {weights.fern, weights.moss, weights.grass, 255 - std::max(weights.bareRock, weights.scree)};
    return 1.0f + a.boost * static_cast<float>(channels[a.channel]) / 255.0f;
}

void TerrainDress::rebuild(const Map& map, int cx, int cy) {
    auto& block = chunks_[slot(cx, cy)];
    block.pieces.clear();
    ++block.version;
    const auto& r = rules_;
    TerrainDressWriter writer{map, r, block.pieces, Rng(terrainSeed(seed_, cx, cy)), seed_};
    const int x0 = cx * kChunk, y0 = cy * kChunk;
    const int x1 = std::min(width_, x0 + kChunk), y1 = std::min(height_, y0 + kChunk);
    const int blur = r.blurRadius;
    const int pitch = kChunk + 2 * blur;
    std::vector<CellCover> raw(static_cast<size_t>(pitch * pitch));
    const int border = r.radius + blur;
    const int stride = kChunk + 2 * border;
    const float reach = static_cast<float>(r.radius);
    // Local distance transforms with a halo. No dependency on neighbour build order.
    std::vector<TerrainDressSite> sites(static_cast<size_t>(stride * stride));
    for (int v = 0; v < stride; ++v) {
        for (int u = 0; u < stride; ++u) {
            const size_t idx = static_cast<size_t>(v * stride + u);
            const CellPos c{std::clamp(x0 + u - border, 0, width_ - 1), std::clamp(y0 + v - border, 0, height_ - 1)};
            const Terrain t = map.terrain(c);
            const bool water = t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh;
            const float rock = t == Terrain::Rock ? map.rockHeight(c) : 0.0f;
            sites[idx] = {map.groundHeight(c) + rock, rock, water ? 0 : r.radius, rock > 0.0f ? 0 : r.radius,
                          rock > 0.0f ? r.radius : 0, rock};
        }
    }
    const auto relax = [&](int i, int j) {
        auto& a = sites[static_cast<size_t>(i)];
        const auto& b = sites[static_cast<size_t>(j)];
        a.wetDist = std::min(a.wetDist, b.wetDist + 1);
        a.openDist = std::min(a.openDist, b.openDist + 1);
        if (b.rockDist + 1 < a.rockDist) {
            a.rockDist = b.rockDist + 1;
            a.wall = b.wall;
        }
    };
    for (int i = 0; i < stride * stride; ++i) {
        if (i >= stride) {
            relax(i, i - stride);
        }
        if (i % stride) {
            relax(i, i - 1);
        }
    }
    for (int i = stride * stride - 1; i >= 0; --i) {
        if (i + stride < stride * stride) {
            relax(i, i + stride);
        }
        if ((i + 1) % stride) {
            relax(i, i + 1);
        }
    }
    const float table = map.waterTable();
    for (int y = y0 - blur; y < y1 + blur; ++y) {
        for (int x = x0 - blur; x < x1 + blur; ++x) {
            const CellPos c{std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1)};
            const int i = (y - y0 + border) * stride + x - x0 + border;
            const auto& site = sites[static_cast<size_t>(i)];
            const bool solid = site.rock > 0.0f;
            const float dx = (sites[static_cast<size_t>(i + 1)].top - sites[static_cast<size_t>(i - 1)].top) / 2.0f;
            const float dy = (sites[static_cast<size_t>(i + stride)].top - sites[static_cast<size_t>(i - stride)].top) / 2.0f;
            const float grade = std::sqrt(dx * dx + dy * dy);
            const float steep = terrainDressUnit(grade / r.steepGrade);
            const float foot = solid ? 0.0f : 1.0f - static_cast<float>(site.rockDist) / reach;
            const float wall = terrainDressUnit(site.wall / r.fanHeightM);
            const float flow = static_cast<float>(map.runoff(c)) / 255.0f;
            const bool hill = map.hillGround(c);
            const bool range = site.rock > Map::kRockBlockM;
            float hollow = 0.0f;
            if (range || hill) {
                const int k = std::min(r.radius, r.crestRadius);
                for (int step : {-1, 1, -stride, stride}) {
                    const auto& other = sites[static_cast<size_t>(i + k * step)];
                    if ((other.rock > 0.0f) == solid) {
                        hollow += (other.top - site.top) / 4.0f;
                    }
                }
                hollow /= range ? r.ravineDepthM : r.gullyDepthM;
            }
            const float channel = hill || range ? terrainDressUnit(flow * r.gullyWet + hollow * r.ridgeDry) : 0.0f;
            const float apron = hill && !solid ? channel * r.apronScree * (1.0f - terrainRamp(grade / r.talusGrade)) : 0.0f;
            const float fan = std::max(terrainDressUnit(apron), foot * std::lerp(r.fanBase, 1.0f, wall));
            float sky = 0.0f;
            if (site.rockDist < r.radius) {
                for (int step : {-1, 1, -stride, stride}) {
                    float horizon = 0.0f;
                    for (int k = 1; k <= r.radius; ++k) {
                        const auto& nearSite = sites[static_cast<size_t>(i + step * k)];
                        horizon = std::max(horizon, (nearSite.top - site.top) / static_cast<float>(k));
                    }
                    sky += terrainDressUnit(horizon / r.skyGrade);
                }
            }
            const float shade = terrainDressUnit(r.shadeGain * sky + r.aspectGain * dy / (1.0f + grade));
            const float depth = std::isfinite(table) ? site.top - table : r.highM;
            const float wet = terrainDressUnit(
                std::max(1.0f - static_cast<float>(site.wetDist) / reach, r.tableWet * terrainDressUnit(1.0f - depth / r.tableDepthM)) +
                std::max(flow * r.flowWet, channel));
            const float bare =
                terrainDressUnit(std::max(solid ? r.rockBase : 0.0f, steep) + r.highBare * terrainDressUnit(depth / r.highM));
            const float shelf = solid ? 1.0f - terrainRamp(grade / r.shelfGrade) : 1.0f;
            const float moss = shelf * terrainDressUnit(shade + wet * r.wetMoss + foot * r.footMoss + channel * r.gullyMoss);
            const float fern = shelf * wet * std::lerp(1.0f - r.fernShade, 1.0f, shade);
            const float grass = shelf * (1.0f - bare) * (1.0f - r.grassShade * shade);
            const float scree = terrainDressUnit(fan + steep * r.slopeScree);
            raw[static_cast<size_t>((y - y0 + blur) * pitch + x - x0 + blur)] = {terrainDressByte(bare),  terrainDressByte(scree),
                                                                                terrainDressByte(moss),  terrainDressByte(fern),
                                                                                terrainDressByte(grass), terrainDressByte(wet)};
            if (x < x0 || x >= x1 || y < y0 || y >= y1) {
                continue;
            }
            if (!solid) {
                if (!site.wetDist) {
                    continue;
                }
                const bool nearBank = site.wetDist <= std::max(r.pebbleMaxWetDist, r.driftwoodMaxWetDist);
                const bool tryFan = fan > 0.0f;
                const bool nearCliff = site.rockDist <= std::max({r.screeStoneMaxRockDist, r.screePileMaxRockDist,
                                                                  r.cliffFernMaxRockDist, r.mossClumpMaxRockDist,
                                                                  r.treeRootMaxRockDist});
                const bool tryRichGround =
                    scree >= r.screeStoneMinScree || (hill && bare >= r.ridgeRockMinBare) || grade >= r.ridgeRockMinGrade ||
                    nearBank || nearCliff || flow >= r.cliffFernMinRunoff;
                if (!tryFan && !tryRichGround) {
                    // Fast sparse forest-floor / meadow detail on open flat plains without burning noise calls.
                    const float pGrass = (grass >= r.grassClumpMinGrass && grade <= r.grassClumpMaxGrade) ? grass * r.grassClumpChance : 0.0f;
                    const float pCover = (moss >= r.groundCoverMinMoss && grade <= r.groundCoverMaxGrade) ? moss * r.groundCoverChance : 0.0f;
                    const float pBranch =
                        (moss >= r.fallenBranchMinMoss && grade <= r.fallenBranchMaxGrade) ? moss * r.fallenBranchChance * 0.25f : 0.0f;
                    const float totalPlainP = pGrass + pCover + pBranch;
                    if (totalPlainP <= 0.0f) {
                        continue;
                    }
                    const float plainRoll = writer.rng.unit();
                    if (plainRoll >= totalPlainP) {
                        continue;
                    }
                    writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
                    writer.shade = shade;
                    writer.wet = wet;
                    if (plainRoll < pGrass) {
                        const float cl = terrainDressCluster(seed_, 0x67726173ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (plainRoll < cl * pGrass) {
                            const auto kind = terrainDressPickPool(seed_, 0x6772706cULL, x, y, writer.rng, kTerrainDressGrassClumps);
                            writer.placeProp(kind, c, false, 0.65f, 0.95f, r.grassClumpSinkFrac, 0.0f, r.propMaxSpanM, false);
                        }
                    } else if (plainRoll < pGrass + pCover) {
                        const float cl = terrainDressCluster(seed_, 0x636f7672ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (plainRoll - pGrass < cl * pCover) {
                            const auto kind = terrainDressPickPool(seed_, 0x6376706cULL, x, y, writer.rng, kTerrainDressGroundCovers);
                            writer.placeProp(kind, c, false, 0.75f, 1.18f, r.groundCoverSinkFrac, 0.0f, r.propMaxSpanM, false);
                        }
                    } else {
                        const float cl = terrainDressCluster(seed_, 0x62726e63ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (plainRoll - pGrass - pCover < cl * pBranch) {
                            const auto kind =
                                terrainDressPickPool(seed_, 0x6272706cULL, x, y, writer.rng, kTerrainDressFallenBranches);
                            writer.placeProp(kind, c, false, 0.78f, 1.12f, r.fallenBranchSinkFrac, 0.0f, r.propMaxSpanM, false);
                        }
                    }
                    continue;
                }

                writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
                writer.shade = shade;
                writer.wet = wet;
                bool placed = false;
                if (tryFan && writer.rng.unit() < fan * r.fanChance) {
                    placed = writer.boulder(c, fan, false);
                }
                if (!placed) {
                    using enum TerrainDressKind;
                    // Water-bank pebbles and bleached driftwood.
                    if (site.wetDist <= r.pebbleMaxWetDist && grade <= r.pebbleMaxGrade) {
                        const float roll = writer.rng.unit();
                        if (roll < r.pebbleChance) {
                            const float cl = terrainDressCluster(seed_, 0x70656262ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * r.pebbleChance) {
                                const auto kind = terrainDressPickPool(seed_, 0x7062706cULL, x, y, writer.rng, kTerrainDressPebbles);
                                placed = writer.placeProp(kind, c, false, 0.90f, 1.55f, r.pebbleSinkFrac, 0.0f, r.propMaxSpanM, true);
                            }
                        }
                    }
                    if (!placed && site.wetDist <= r.driftwoodMaxWetDist && grade <= r.driftwoodMaxGrade) {
                        const float roll = writer.rng.unit();
                        if (roll < r.driftwoodChance) {
                            const float cl = terrainDressCluster(seed_, 0x64726966ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * r.driftwoodChance) {
                                const auto kind = terrainDressPickPool(seed_, 0x6477706cULL, x, y, writer.rng, kTerrainDressDriftwood);
                                placed = writer.placeProp(kind, c, false, 0.26f, 0.34f, r.driftwoodSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    // Talus scree piles and angular scree stones.
                    if (!placed && scree >= r.screePileMinScree && site.rockDist <= r.screePileMaxRockDist) {
                        const float roll = writer.rng.unit();
                        const float p = scree * r.screePileChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x7370696cULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x7370706cULL, x, y, writer.rng, kTerrainDressScreePiles);
                                placed = writer.placeProp(kind, c, false, 0.62f, 0.85f, r.screePileSinkFrac, 0.0f, r.propMaxSpanM, true);
                            }
                        }
                    }
                    if (!placed && scree >= r.screeStoneMinScree && (site.rockDist <= r.screeStoneMaxRockDist || grade >= r.screeStoneMinGrade)) {
                        const float roll = writer.rng.unit();
                        const float pTotal = scree * (r.screeStoneChanceA + r.screeStoneChanceB);
                        if (roll < pTotal) {
                            const float cl = terrainDressCluster(seed_, 0x73637265ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * pTotal) {
                                const auto kind = terrainDressPickPool(seed_, 0x7373706cULL, x, y, writer.rng, kTerrainDressScreeStones);
                                const bool useA = kind == kScreeStoneA || kind == kScreeStoneC || kind == kScreeStoneD;
                                placed = writer.placeProp(kind, c, false, useA ? r.screeStoneScaleMinA : r.screeStoneScaleMinB,
                                                          useA ? r.screeStoneScaleMaxA : r.screeStoneScaleMaxB, r.screeStoneSinkFrac, 0.0f,
                                                          r.propMaxSpanM, true);
                            }
                        }
                    }
                    // Bare dry ridge rocks and low stepping flat slabs.
                    if (!placed && (hill || grade >= r.ridgeRockMinGrade) && bare >= r.ridgeRockMinBare && wet <= r.ridgeRockMaxWet) {
                        const float roll = writer.rng.unit();
                        const float pRock = bare * r.ridgeRockChance;
                        const float pSlab = bare * r.flatSlabChance * 0.6f;
                        if (roll < pRock + pSlab) {
                            const float cl = terrainDressCluster(seed_, 0x72696467ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * pRock) {
                                placed = writer.placeProp(kRidgeRock, c, false, r.ridgeRockScaleMin, r.ridgeRockScaleMax,
                                                          r.ridgeRockSinkFrac, 0.0f, r.propMaxSpanM, true);
                            } else if (roll < cl * (pRock + pSlab)) {
                                placed = writer.placeProp(kFlatSlabC, c, false, 0.48f, 0.64f, r.flatSlabSinkFrac, 0.0f, r.propMaxSpanM,
                                                          true);
                            }
                        }
                    }
                    // Damp cliff-foot and runoff-gully ferns and tropical gully plants.
                    const bool dampPocket = site.rockDist <= r.cliffFernMaxRockDist || (flow >= r.cliffFernMinRunoff && wet >= r.cliffFernMinWet);
                    if (!placed && dampPocket && fern >= r.cliffFernMinFern && shade >= r.cliffFernMinShade && grade <= r.cliffFernMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float pFern = fern * (r.cliffFernChanceA + r.cliffFernChanceB);
                        const float pGully = (wet >= r.gullyPlantMinWet && fern >= r.gullyPlantMinFern && grade <= r.gullyPlantMaxGrade)
                                                 ? fern * r.gullyPlantChance
                                                 : 0.0f;
                        if (roll < pFern + pGully) {
                            const float cl = terrainDressCluster(seed_, 0x6665726eULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * pFern) {
                                const auto kind = terrainDressPickPool(seed_, 0x6672706cULL, x, y, writer.rng, kTerrainDressFerns);
                                placed = writer.placeProp(kind, c, false, r.cliffFernWalkScaleMin, r.cliffFernWalkScaleMax,
                                                          r.cliffFernSinkFrac, 0.0f, r.propMaxSpanM, false);
                            } else if (roll < cl * (pFern + pGully)) {
                                const auto kind = terrainDressPickPool(seed_, 0x6770706cULL, x, y, writer.rng, kTerrainDressGullyPlants);
                                placed = writer.placeProp(kind, c, false, 0.28f, 0.36f, r.gullyPlantSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    // Moss mounds and cushions.
                    const bool mossPocket = site.rockDist <= r.mossClumpMaxRockDist || (wet >= r.mossClumpMinWet && flow >= r.cliffFernMinRunoff);
                    if (!placed && mossPocket && moss >= r.mossClumpMinMoss && grade <= r.mossClumpMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.mossClumpChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x6d6f7373ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x6d73706cULL, x, y, writer.rng, kTerrainDressMossMounds);
                                placed = writer.placeProp(kind, c, false, r.mossClumpScaleMin, r.mossClumpScaleMax, r.mossClumpSinkFrac,
                                                          0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    // Exposed tree roots, fallen branches, weathered stumps and decaying logs.
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.treeRootMinMoss &&
                        bare <= r.treeRootMaxBare && grade <= r.treeRootMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.treeRootChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x726f6f74ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x7274706cULL, x, y, writer.rng, kTerrainDressTreeRoots);
                                placed = writer.placeProp(kind, c, false, r.treeRootScaleMin, r.treeRootScaleMax, r.treeRootSinkFrac, 0.0f,
                                                          r.propLargeMaxSpanM, false);
                            }
                        }
                    }
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.fallenBranchMinMoss &&
                        grade <= r.fallenBranchMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.fallenBranchChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x62726e63ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind =
                                    terrainDressPickPool(seed_, 0x6272706cULL, x, y, writer.rng, kTerrainDressFallenBranches);
                                placed = writer.placeProp(kind, c, false, 0.78f, 1.15f, r.fallenBranchSinkFrac, 0.0f, r.propMaxSpanM,
                                                          false);
                            }
                        }
                    }
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.treeStumpMinMoss &&
                        grade <= r.treeStumpMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.treeStumpChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x73746d70ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x7374706cULL, x, y, writer.rng, kTerrainDressTreeStumps);
                                placed = writer.placeProp(kind, c, false, 0.24f, 0.32f, r.treeStumpSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    if (!placed && (hill || site.rockDist <= r.treeRootMaxRockDist) && moss >= r.fallenLogMinMoss &&
                        wet >= r.fallenLogMinWet && grade <= r.fallenLogMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.fallenLogChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x6c6f6773ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                placed = writer.placeProp(kFallenLog, c, false, r.fallenLogWalkScaleMin, r.fallenLogWalkScaleMax,
                                                          r.fallenLogWalkSinkFrac, 0.0f, r.propLargeMaxSpanM, false);
                            }
                        }
                    }
                    // Grass clumps and low forest ground cover on hill slopes / margins.
                    if (!placed && grass >= r.grassClumpMinGrass && grade <= r.grassClumpMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = grass * r.grassClumpChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x67726173ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x6772706cULL, x, y, writer.rng, kTerrainDressGrassClumps);
                                placed = writer.placeProp(kind, c, false, 0.65f, 0.95f, r.grassClumpSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                    if (!placed && moss >= r.groundCoverMinMoss && grade <= r.groundCoverMaxGrade) {
                        const float roll = writer.rng.unit();
                        const float p = moss * r.groundCoverChance;
                        if (roll < p) {
                            const float cl = terrainDressCluster(seed_, 0x636f7672ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                            if (roll < cl * p) {
                                const auto kind = terrainDressPickPool(seed_, 0x6376706cULL, x, y, writer.rng, kTerrainDressGroundCovers);
                                writer.placeProp(kind, c, false, 0.75f, 1.18f, r.groundCoverSinkFrac, 0.0f, r.propMaxSpanM, false);
                            }
                        }
                    }
                }
                continue;
            }

            writer.tint = 0.5f + (terrainNoise(seed_, x, y, r.tintSpanM) - 0.5f) * r.tintContrast;
            writer.shade = shade;
            writer.wet = wet;
            for (int side = 0; side < 4; ++side) {
                const auto d = kTerrainDressDirs[side];
                const CellPos next{x + d.x, y + d.y};
                if (!map.onGround(next)) {
                    continue;
                }
                const auto& neighbour = sites[static_cast<size_t>(i + d.x + d.y * stride)];
                const float drop = site.top - neighbour.top;
                if (drop <= 0.0f || (neighbour.rock > 0.0f && drop < r.faceGrade)) {
                    continue;
                }
                // The scanned cliffs stand along every natural wall; the kit keeps the dug ones (tunnel mouths, quarries) and
                // the strips behind a waterfall.
                if (rock_ >= 0 && !(neighbour.rock <= 0.0f && map.roof(next) == Roof::Thick) && !terrainDressSpill(map, x, y, d)) {
                    continue;
                }
                float crown = site.top;
                if (neighbour.rock > 0.0f) {
                    const int u = x + (d.x > 0);
                    const int v = y + (d.y > 0);
                    const float edge =
                        (terrainDressCorner(map, u, v) + terrainDressCorner(map, u + std::abs(d.y), v + std::abs(d.x))) / 2.0f;
                    crown = std::min(crown, edge + r.slopeReliefM);
                    if (crown <= neighbour.top) {
                        continue;
                    }
                }
                const auto& back = sites[static_cast<size_t>(i - d.x - d.y * stride)];
                const float summit = back.rock > 0.0f ? std::abs(site.top - back.top) : 0.0f;
                const Waterfall* spill = nullptr;
                for (const auto& f : map.waterfalls()) {
                    if (static_cast<int>(f.x - f.nx * 0.5f) == x && static_cast<int>(f.y - f.ny * 0.5f) == y &&
                        static_cast<float>(d.x) == f.nx && static_cast<float>(d.y) == f.ny) {
                        spill = &f;
                    }
                }
                writer.shade = terrainDressUnit(shade + (1.0f - static_cast<float>(d.y)) * r.aspectGain);
                writer.wet = std::max(wet, 1.0f - static_cast<float>(neighbour.wetDist) / reach);
                writer.column(c, side, neighbour.top, crown, summit, spill);
            }

            // Summit boulders and rock-top props stay strictly clear of every cliff lip (and of the slope drawn behind the
            // scanned cliffs).
            if (site.openDist < (rock_ >= 0 ? 6 : 2)) {
                continue;
            }
            writer.shade = shade;
            writer.wet = wet;
            const float patch = terrainNoise(seed_ ^ 0x63726167ULL, x, y, r.patchSpanM);
            const float cluster = terrainRamp((patch - r.clusterThreshold) / (1.0f - r.clusterThreshold));
            const float subRimChance = site.openDist == 2 ? r.crownChance * cluster : 0.0f;
            const float slopeChance = grade > r.outcropGrade ? r.outcropChance * cluster : 0.0f;
            const float chance = std::max(subRimChance, slopeChance);
            bool rockPlaced = false;
            if (chance > 0.0f && writer.rng.unit() < chance) {
                rockPlaced = writer.boulder(c, wall, true);
            }
            if (!rockPlaced) {
                using enum TerrainDressKind;
                if (site.openDist >= 3 && bare >= r.rockClusterMinBare && grade <= r.rockClusterMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = bare * r.rockClusterChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x636c7573ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x7263706cULL, x, y, writer.rng, kTerrainDressRockClusters);
                            rockPlaced = writer.placeProp(kind, c, true, r.rockClusterScaleMin, r.rockClusterScaleMax,
                                                          r.rockClusterSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                        }
                    }
                }
                if (!rockPlaced && moss >= r.mossyBoulderMinMoss && shade >= r.mossyBoulderMinShade && grade <= r.mossyBoulderMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = moss * r.mossyBoulderChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x6d626c64ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x6d62706cULL, x, y, writer.rng, kTerrainDressMossyBoulders);
                            rockPlaced = writer.placeProp(kind, c, true, r.mossyBoulderScaleMin, r.mossyBoulderScaleMax,
                                                          r.mossyBoulderSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                        }
                    }
                }
                if (!rockPlaced && bare >= r.lichenBoulderMinBare && grade <= r.lichenBoulderMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = bare * r.lichenBoulderChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x6c696368ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x6c62706cULL, x, y, writer.rng, kTerrainDressLichenBoulders);
                            rockPlaced = writer.placeProp(kind, c, true, r.lichenBoulderScaleMin, r.lichenBoulderScaleMax,
                                                          r.lichenBoulderSinkFrac, r.propLipMarginM, r.propLargeMaxSpanM, true);
                        }
                    }
                }
                if (!rockPlaced && site.openDist >= 3 && bare >= r.flatSlabMinBare && grade <= r.flatSlabMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = bare * r.flatSlabChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x736c6162ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x736c706cULL, x, y, writer.rng, kTerrainDressFlatSlabsRock);
                            const float sMin = kind == kFlatSlabC ? 1.80f : 0.85f;
                            const float sMax = kind == kFlatSlabC ? 2.80f : 1.35f;
                            rockPlaced = writer.placeProp(kind, c, true, sMin, sMax, r.flatSlabSinkFrac, r.propLipMarginM,
                                                          r.propLargeMaxSpanM, true);
                        }
                    }
                }
                if (!rockPlaced && site.openDist >= 3 && bare >= r.deadTreeMinBare && grade <= r.deadTreeMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = bare * r.deadTreeChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x64656164ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x6474706cULL, x, y, writer.rng, kTerrainDressDeadTrees);
                            rockPlaced = writer.placeProp(kind, c, true, 0.60f, 0.95f, r.deadTreeSinkFrac, r.propLipMarginM,
                                                          r.propLargeMaxSpanM, false);
                        }
                    }
                }
                if (!rockPlaced && bare >= r.ridgeRockMinBare && wet <= r.ridgeRockMaxWet) {
                    const float roll = writer.rng.unit();
                    const float p = bare * r.ridgeRockChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x72696467ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            rockPlaced = writer.placeProp(kRidgeRock, c, true, r.ridgeRockRockScaleMin, r.ridgeRockRockScaleMax,
                                                          r.ridgeRockSinkFrac, r.lipMarginM, r.propMaxSpanM, true);
                        }
                    }
                }
                if (!rockPlaced && fern >= r.cliffFernMinFern && shade >= r.cliffFernMinShade && grade <= r.cliffFernMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float pFern = fern * (r.cliffFernChanceA + r.cliffFernChanceB);
                    const float pGully = (wet >= r.gullyPlantMinWet && fern >= r.gullyPlantMinFern && grade <= r.gullyPlantMaxGrade)
                                             ? fern * r.gullyPlantChance
                                             : 0.0f;
                    if (roll < pFern + pGully) {
                        const float cl = terrainDressCluster(seed_, 0x6665726eULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * pFern) {
                            const auto kind = terrainDressPickPool(seed_, 0x6672706cULL, x, y, writer.rng, kTerrainDressFerns);
                            rockPlaced = writer.placeProp(kind, c, true, r.cliffFernRockScaleMin, r.cliffFernRockScaleMax,
                                                          r.cliffFernSinkFrac, r.lipMarginM, r.propMaxSpanM, false);
                        } else if (roll < cl * (pFern + pGully)) {
                            const auto kind = terrainDressPickPool(seed_, 0x6770706cULL, x, y, writer.rng, kTerrainDressGullyPlants);
                            rockPlaced = writer.placeProp(kind, c, true, 0.60f, 1.05f, r.gullyPlantSinkFrac, r.lipMarginM, r.propMaxSpanM,
                                                          false);
                        }
                    }
                }
                if (!rockPlaced && moss >= r.mossClumpMinMoss && wet >= r.mossClumpMinWet && grade <= r.mossClumpMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = moss * r.mossClumpChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x6d6f7373ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x6d73706cULL, x, y, writer.rng, kTerrainDressMossMounds);
                            rockPlaced = writer.placeProp(kind, c, true, r.mossClumpScaleMin, r.mossClumpScaleMax, r.mossClumpSinkFrac,
                                                          r.lipMarginM, r.propMaxSpanM, false);
                        }
                    }
                }
                if (!rockPlaced && site.openDist >= 3 && moss >= r.treeStumpMinMoss && grade <= r.treeStumpMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = moss * r.treeStumpChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x73746d70ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind = terrainDressPickPool(seed_, 0x7374706cULL, x, y, writer.rng, kTerrainDressTreeStumps);
                            rockPlaced = writer.placeProp(kind, c, true, 0.58f, 0.95f, r.treeStumpSinkFrac, r.propLipMarginM,
                                                          r.propLargeMaxSpanM, false);
                        }
                    }
                }
                if (!rockPlaced && site.openDist >= 3 && moss >= r.fallenLogMinMoss && wet >= r.fallenLogMinWet &&
                    grade <= r.fallenLogMaxGrade) {
                    const float roll = writer.rng.unit();
                    const float p = moss * r.fallenLogChance;
                    if (roll < p) {
                        const float cl = terrainDressCluster(seed_, 0x6c6f6773ULL, x, y, r.propPatchSpanM, r.propClusterThreshold);
                        if (roll < cl * p) {
                            const auto kind =
                                terrainDressPickPool(seed_, 0x666c706cULL, x, y, writer.rng, kTerrainDressFallenLogsRock);
                            writer.placeProp(kind, c, true, r.fallenLogRockScaleMin, r.fallenLogRockScaleMax, r.fallenLogRockSinkFrac,
                                             r.propLipMarginM, r.propLargeMaxSpanM, false);
                        }
                    }
                }
            }
        }
    }
    if (rock_ >= 0) {
        cliffs(map, cx, cy, block.pieces);
    }
    terrainDressShore(writer, seed_, x0, y0, x1, y1);
    terrainDressBlur(raw, pitch, blur, x1 - x0, y1 - y0, cover_.data() + static_cast<size_t>(y0 * width_ + x0), width_);
    for (const auto& f : map.waterfalls()) {
        if (static_cast<int>(f.poolX) / kChunk == cx && static_cast<int>(f.poolY) / kChunk == cy) {
            writer.tint = terrainNoise(seed_, static_cast<int>(f.x), static_cast<int>(f.y), r.tintSpanM);
            writer.pool(f);
        }
    }
}

} // namespace colony
