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

    // Read terrain count, clamped to max
    uint terrainCount = min(g_Counters.Load(COUNTER_TERRAIN * 4), MAX_WORLDGEN_TERRAIN_INSTANCES);

    // Write DispatchMesh args: one thread group per terrain chunk instance
    g_TerrainIndirectArgs[0].ThreadGroupCountX = terrainCount;
    g_TerrainIndirectArgs[0].ThreadGroupCountY = 1;
    g_TerrainIndirectArgs[0].ThreadGroupCountZ = 1;
}
