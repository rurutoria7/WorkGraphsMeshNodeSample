// Execute Indirect Pipeline - Finalize Indirect Args Compute Shader
// Phase I.B: World-gen procedural pipeline
//
// Dispatched as (1,1,1) after instance generation.
// Reads counter values and writes DispatchMesh indirect args.

#include "ei_common.hlsl"

[numthreads(1, 1, 1)]
void FinalizeArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    // Read mushroom count, clamped to max
    uint mushroomCount = min(g_Counters.Load(COUNTER_MUSHROOM * 4), MAX_WORLDGEN_MUSHROOM_INSTANCES);

    // Write DispatchMesh args: one thread group per mushroom instance
    g_MushroomIndirectArgs[0].ThreadGroupCountX = mushroomCount;
    g_MushroomIndirectArgs[0].ThreadGroupCountY = 1;
    g_MushroomIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read terrain tile count, clamped to max
    uint terrainTileCount = min(g_Counters.Load(COUNTER_TERRAIN_TILE * 4), MAX_WORLDGEN_TERRAIN_TILES);

    // Write DispatchMesh args: one thread group per terrain tile instance
    g_TerrainIndirectArgs[0].ThreadGroupCountX = terrainTileCount;
    g_TerrainIndirectArgs[0].ThreadGroupCountY = 1;
    g_TerrainIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read flower count, clamped to max
    uint flowerCount = min(g_Counters.Load(COUNTER_FLOWER * 4), MAX_WORLDGEN_FLOWER_INSTANCES);

    // Write DispatchMesh args: one thread group per flower patch instance
    g_FlowerIndirectArgs[0].ThreadGroupCountX = flowerCount;
    g_FlowerIndirectArgs[0].ThreadGroupCountY = 1;
    g_FlowerIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read sparse flower count, clamped to max
    uint flowerSparseCount = min(g_Counters.Load(COUNTER_FLOWER_SPARSE * 4), MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES);

    // Write DispatchMesh args: one thread group per sparse flower patch instance
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountX = flowerSparseCount;
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountY = 1;
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read bee count, clamped to max
    uint beeCount = min(g_Counters.Load(COUNTER_BEE * 4), MAX_WORLDGEN_BEE_INSTANCES);

    // Write DispatchMesh args: one thread group per bee patch instance
    g_BeeIndirectArgs[0].ThreadGroupCountX = beeCount;
    g_BeeIndirectArgs[0].ThreadGroupCountY = 1;
    g_BeeIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read butterfly count, clamped to max
    uint butterflyCount = min(g_Counters.Load(COUNTER_BUTTERFLY * 4), MAX_WORLDGEN_BUTTERFLY_INSTANCES);

    // Write DispatchMesh args: one thread group per butterfly patch instance
    g_ButterflyIndirectArgs[0].ThreadGroupCountX = butterflyCount;
    g_ButterflyIndirectArgs[0].ThreadGroupCountY = 1;
    g_ButterflyIndirectArgs[0].ThreadGroupCountZ = 1;
}
