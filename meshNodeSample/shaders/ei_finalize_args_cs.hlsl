// Execute Indirect Pipeline - Finalize Indirect Args Compute Shader
// Phase I.B: World-gen procedural pipeline
//
// Two entry points:
//   FinalizeDetailedTileArgsCS - Dispatched (1,1,1) after Pass 1 to set up dense grass compute dispatch
//   FinalizeArgsCS - Dispatched (1,1,1) after dense grass generation to set up all DispatchMesh args

#include "ei_common.hlsl"

// Entry point for Pass 1a: Finalize DetailedTile compute dispatch args
// Reads COUNTER_DETAILED_TILE and writes DispatchArguments for GenerateDenseGrassCS
[numthreads(1, 1, 1)]
void FinalizeDetailedTileArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    uint detailedTileCount = min(g_Counters.Load(COUNTER_DETAILED_TILE * 4), MAX_WORLDGEN_DETAILED_TILES);

    // Write compute dispatch args: one thread group per detailed tile
    g_DetailedTileArgs[0].ThreadGroupCountX = detailedTileCount;
    g_DetailedTileArgs[0].ThreadGroupCountY = 1;
    g_DetailedTileArgs[0].ThreadGroupCountZ = 1;
}

// Entry point for Pass 2: Finalize all DispatchMesh args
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

    // Read dense grass count, clamped to max
    uint denseGrassCount = min(g_Counters.Load(COUNTER_DENSE_GRASS * 4), MAX_WORLDGEN_DENSE_GRASS_INSTANCES);

    // Write DispatchMesh args: 2D dispatch to avoid per-dimension overflow (max 65535 per dim)
    // Dense grass can produce 100K-300K+ instances, exceeding the single-dimension limit.
    // Use DENSE_GRASS_DISPATCH_DIM as the X dimension; Y = ceil(count / X).
    // Mesh shader reconstructs 1D index: gid.x + gid.y * DENSE_GRASS_DISPATCH_DIM.
    g_DenseGrassIndirectArgs[0].ThreadGroupCountX = min(denseGrassCount, (uint)DENSE_GRASS_DISPATCH_DIM);
    g_DenseGrassIndirectArgs[0].ThreadGroupCountY = (denseGrassCount + DENSE_GRASS_DISPATCH_DIM - 1) / DENSE_GRASS_DISPATCH_DIM;
    g_DenseGrassIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read sparse grass count, clamped to max
    uint sparseGrassCount = min(g_Counters.Load(COUNTER_SPARSE_GRASS * 4), MAX_WORLDGEN_SPARSE_GRASS_INSTANCES);

    // Write DispatchMesh args: one thread group per sparse grass instance
    // Y = sparseGrassThreadGroupsPerRecord (8 sub-tile patches per instance)
    g_SparseGrassIndirectArgs[0].ThreadGroupCountX = sparseGrassCount;
    g_SparseGrassIndirectArgs[0].ThreadGroupCountY = 8;
    g_SparseGrassIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read tree spline count, clamped to max (Phase 5)
    // Uses Amplification Shader: dispatch AS groups, each handles TREE_SPLINE_AS_BATCH_SIZE MS groups
    uint treeSplineCount = min(g_Counters.Load(COUNTER_TREE_SPLINE * 4), MAX_WORLDGEN_TREE_SPLINE_INSTANCES);

    g_TreeSplineIndirectArgs[0].ThreadGroupCountX = (treeSplineCount + TREE_SPLINE_AS_BATCH_SIZE - 1) / TREE_SPLINE_AS_BATCH_SIZE;
    g_TreeSplineIndirectArgs[0].ThreadGroupCountY = 1;
    g_TreeSplineIndirectArgs[0].ThreadGroupCountZ = 1;

    // Read rock count, clamped to max (Phase 5)
    uint rockCount = min(g_Counters.Load(COUNTER_ROCK * 4), MAX_WORLDGEN_ROCK_INSTANCES);

    // Write DispatchMesh args: AS groups, each handles ROCK_AS_BATCH_SIZE MS groups
    g_RockIndirectArgs[0].ThreadGroupCountX = (rockCount + ROCK_AS_BATCH_SIZE - 1) / ROCK_AS_BATCH_SIZE;
    g_RockIndirectArgs[0].ThreadGroupCountY = 1;
    g_RockIndirectArgs[0].ThreadGroupCountZ = 1;
}
