// Execute Indirect Pipeline - Clear Counters Compute Shader
// Phase I.B: World-gen procedural pipeline
//
// Dispatched as (1,1,1) each frame to zero all counters and indirect args.

#include "ei_common.hlsl"

[numthreads(1, 1, 1)]
void ClearCountersCS(uint3 dtid : SV_DispatchThreadID)
{
    // Clear all counter slots (COUNTER_COUNT = 10)
    [unroll]
    for (uint i = 0; i < COUNTER_COUNT; ++i)
    {
        g_Counters.Store(i * 4, 0);
    }

    // Clear mushroom indirect args
    g_MushroomIndirectArgs[0].ThreadGroupCountX = 0;
    g_MushroomIndirectArgs[0].ThreadGroupCountY = 1;
    g_MushroomIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear terrain indirect args
    g_TerrainIndirectArgs[0].ThreadGroupCountX = 0;
    g_TerrainIndirectArgs[0].ThreadGroupCountY = 1;
    g_TerrainIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear flower (dense) indirect args
    g_FlowerIndirectArgs[0].ThreadGroupCountX = 0;
    g_FlowerIndirectArgs[0].ThreadGroupCountY = 1;
    g_FlowerIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear flower (sparse) indirect args
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountX = 0;
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountY = 1;
    g_FlowerSparseIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear bee indirect args
    g_BeeIndirectArgs[0].ThreadGroupCountX = 0;
    g_BeeIndirectArgs[0].ThreadGroupCountY = 1;
    g_BeeIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear butterfly indirect args
    g_ButterflyIndirectArgs[0].ThreadGroupCountX = 0;
    g_ButterflyIndirectArgs[0].ThreadGroupCountY = 1;
    g_ButterflyIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear detailed tile compute dispatch args (Phase 4)
    g_DetailedTileArgs[0].ThreadGroupCountX = 0;
    g_DetailedTileArgs[0].ThreadGroupCountY = 1;
    g_DetailedTileArgs[0].ThreadGroupCountZ = 1;

    // Clear sparse grass indirect args
    g_SparseGrassIndirectArgs[0].ThreadGroupCountX = 0;
    g_SparseGrassIndirectArgs[0].ThreadGroupCountY = 8;  // sparseGrassThreadGroupsPerRecord
    g_SparseGrassIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear dense grass indirect args
    g_DenseGrassIndirectArgs[0].ThreadGroupCountX = 0;
    g_DenseGrassIndirectArgs[0].ThreadGroupCountY = 1;
    g_DenseGrassIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear tree spline indirect args (Phase 5)
    g_TreeSplineIndirectArgs[0].ThreadGroupCountX = 0;
    g_TreeSplineIndirectArgs[0].ThreadGroupCountY = 1;
    g_TreeSplineIndirectArgs[0].ThreadGroupCountZ = 1;

    // Clear rock indirect args (Phase 5)
    g_RockIndirectArgs[0].ThreadGroupCountX = 0;
    g_RockIndirectArgs[0].ThreadGroupCountY = 1;
    g_RockIndirectArgs[0].ThreadGroupCountZ = 1;
}
