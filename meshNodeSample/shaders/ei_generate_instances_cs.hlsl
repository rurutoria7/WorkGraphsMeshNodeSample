// Execute Indirect Pipeline - Generate Instances Compute Shader
// Phase I.B: World-gen procedural pipeline (Mushroom)
//
// This is the core shader that replaces World + ChunkGrid + BiomeTile nodes.
// Dispatched as (numTilesX, numTilesY, 1) where each group = one tile,
// and each thread within a group = one detailed tile (8x8 = 64 threads).
//
// Currently generates mushroom instances only.
// Future phases will add flowers, bees, butterflies, etc.

#include "ei_common.hlsl"

// Groupshared chunk visibility flag (computed by thread 0)
groupshared bool g_IsChunkVisible;

[numthreads(detailedTilesPerTile, detailedTilesPerTile, 1)]
void GenerateInstancesCS(
    uint2 groupId       : SV_GroupID,        // tile index within dispatch grid
    uint2 groupThreadId : SV_GroupThreadID    // detailed tile index within tile
)
{
    // ==========================================
    // Derive grid positions
    // ==========================================

    // Each group corresponds to one tile in the chunk grid.
    // The dispatch grid covers all tiles in the visible chunk region.
    // Tile grid position = chunk grid offset * tilesPerChunk + group index within dispatch
    const int2 tileGridPos = int2(ChunkGridOffsetX, ChunkGridOffsetY) * (int)tilesPerChunk + int2(groupId);
    const int2 chunkGridPos = int2(floor(float2(tileGridPos) / float(tilesPerChunk)));
    const float2 tileWorldPos = tileGridPos * tileSize;

    // ==========================================
    // Chunk-level frustum cull (thread 0)
    // ==========================================

    if (all(groupThreadId == 0))
    {
        AxisAlignedBoundingBox chunkBB = GetGridBoundingBox(chunkGridPos, chunkSize, -100, 300);
        g_IsChunkVisible = chunkBB.IsVisible(ComputeClipPlanes());
    }
    GroupMemoryBarrierWithGroupSync();

    if (!g_IsChunkVisible)
        return;

    // ==========================================
    // Terrain Tile Generation (BEFORE tile-level cull!)
    // Only thread (0,0) of tile (0,0) within each chunk generates terrain tiles.
    // This matches the original ChunkGrid behavior where terrain is generated
    // per-chunk, independent of individual tile visibility.
    //
    // LOD determines how many tiles are generated per chunk:
    //   LOD 0: 8×8 = 64 tiles (highest detail)
    //   LOD 1: 4×4 = 16 tiles
    //   LOD 2: 2×2 = 4 tiles
    //   LOD 3: 1×1 = 1 tile (lowest detail)
    // ==========================================

    int2 localTileInChunk = tileGridPos - chunkGridPos * (int)tilesPerChunk;

    if (all(groupThreadId == 0) && all(localTileInChunk == 0))
    {
        // Calculate LOD based on chunk center distance to camera
        // (same as GetTerrainChunkLevelOfDetail in world.hlsl)
        float2 chunkCenterWorld = (float2(chunkGridPos) + 0.5) * chunkSize;
        float3 chunkTerrainCenter = GetTerrainPosition(chunkCenterWorld);
        float chunkDist = distance(GetCameraPosition(), chunkTerrainCenter);

        // LOD = clamp(distance / (3 * chunkSize), 0, 3)
        int lod = clamp((int)(chunkDist / (3.0 * chunkSize)), 0, 3);

        // Compute dispatch size based on LOD: 8, 4, 2, or 1
        uint dispatchSize = 8u >> (uint)lod;

        // Compute LOD transition flags by checking neighbor chunks
        // Flag is set if neighbor has HIGHER LOD (lower detail)
        uint lodTransitionFlags = 0;

        // Check neighbor chunks' LOD
        // -X direction
        {
            float2 neighborCenter = (float2(chunkGridPos + int2(-1, 0)) + 0.5) * chunkSize;
            float3 neighborTerrainCenter = GetTerrainPosition(neighborCenter);
            float neighborDist = distance(GetCameraPosition(), neighborTerrainCenter);
            int neighborLod = clamp((int)(neighborDist / (3.0 * chunkSize)), 0, 3);
            if (neighborLod > lod) lodTransitionFlags |= 0x1;  // x bit
        }
        // -Y direction
        {
            float2 neighborCenter = (float2(chunkGridPos + int2(0, -1)) + 0.5) * chunkSize;
            float3 neighborTerrainCenter = GetTerrainPosition(neighborCenter);
            float neighborDist = distance(GetCameraPosition(), neighborTerrainCenter);
            int neighborLod = clamp((int)(neighborDist / (3.0 * chunkSize)), 0, 3);
            if (neighborLod > lod) lodTransitionFlags |= 0x2;  // y bit
        }
        // +X direction
        {
            float2 neighborCenter = (float2(chunkGridPos + int2(1, 0)) + 0.5) * chunkSize;
            float3 neighborTerrainCenter = GetTerrainPosition(neighborCenter);
            float neighborDist = distance(GetCameraPosition(), neighborTerrainCenter);
            int neighborLod = clamp((int)(neighborDist / (3.0 * chunkSize)), 0, 3);
            if (neighborLod > lod) lodTransitionFlags |= 0x4;  // z bit
        }
        // +Y direction
        {
            float2 neighborCenter = (float2(chunkGridPos + int2(0, 1)) + 0.5) * chunkSize;
            float3 neighborTerrainCenter = GetTerrainPosition(neighborCenter);
            float neighborDist = distance(GetCameraPosition(), neighborTerrainCenter);
            int neighborLod = clamp((int)(neighborDist / (3.0 * chunkSize)), 0, 3);
            if (neighborLod > lod) lodTransitionFlags |= 0x8;  // w bit
        }

        // Generate tiles for this chunk
        for (uint ty = 0; ty < dispatchSize; ++ty)
        {
            for (uint tx = 0; tx < dispatchSize; ++tx)
            {
                // AtomicAdd to get write index
                uint idx;
                g_Counters.InterlockedAdd(COUNTER_TERRAIN_TILE * 4, 1, idx);

                if (idx < MAX_WORLDGEN_TERRAIN_TILES)
                {
                    TerrainTileInstanceData inst;
                    inst.ChunkGridPositionX = chunkGridPos.x;
                    inst.ChunkGridPositionY = chunkGridPos.y;
                    inst.TileIndexX = (int)tx;
                    inst.TileIndexY = (int)ty;
                    inst.LevelOfDetail = lod;
                    inst.LODTransitionFlags = lodTransitionFlags;
                    inst.Padding[0] = 0;
                    inst.Padding[1] = 0;
                    g_TerrainInstances[idx] = inst;
                }
            }
        }
    }

    // ==========================================
    // Tile-level frustum cull (for tile-based geometry like mushrooms)
    // NOTE: Removed to match Work Graph behavior - WG version doesn't have tile-level cull
    // ==========================================

    // const AxisAlignedBoundingBox tileBB = GetGridBoundingBox(tileGridPos, tileSize, -100, 300);
    // if (!tileBB.IsVisible(ComputeClipPlanes()))
    //     return;

    // ==========================================
    // Determine biome from tile center
    // ==========================================

    const float3 biomeWeights = GetBiomeWeights(tileWorldPos + tileSize * 0.5);

    // Classify dominant biome: 0=mountain, 1=woodland, 2=grassland
    const uint biome = biomeWeights.x > biomeWeights.y
                     ? (biomeWeights.x > biomeWeights.z ? 0 : 2)
                     : (biomeWeights.y > biomeWeights.z ? 1 : 2);

    // ==========================================
    // Detailed tile calculations
    // ==========================================

    const int2   detailedTileGridPos  = tileGridPos * (int)detailedTilesPerTile + int2(groupThreadId);
    const float2 detailedTileWorldPos = detailedTileGridPos * detailedTileSize;
    const float3 detailedTileCenter   = GetTerrainPosition(detailedTileWorldPos + detailedTileSize * 0.5);
    const float  distToCamera         = distance(GetCameraPosition(), detailedTileCenter);

    // Detailed tile frustum cull
    const AxisAlignedBoundingBox detailedBB = GetGridBoundingBox(detailedTileGridPos, detailedTileSize, -100, 300);
    const bool isDetailedTileVisible = detailedBB.IsVisible(ComputeClipPlanes());

    // ==========================================
    // Mushroom generation (woodland biome)
    // ==========================================

    if (biome == 1) // woodland
    {
        int treeType;
        float2 treePos;
        bool hasTree = HasTree(detailedTileGridPos, treeType, treePos);

        // NOTE: Removed isDetailedTileVisible check to match Work Graph behavior
        // WG version (biomes.hlsl:261-262) only checks distance, not visibility
        if (hasTree && distToCamera < (mushroomMaxDistance * 1.5 + detailedTileSize * 2))
        {
            const uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));
            const int mushroomCount = (int)round(lerp(1, maxMushroomsPerDetailedTile, Random(seed, 67823)));

            for (int i = 0; i < mushroomCount; ++i)
            {
                // Compute mushroom position near tree (same logic as biomes.hlsl WoodlandTile)
                const float mushroomAngleRange = PI / 2;
                const float mushroomOffsetAngle =
                    (-mushroomAngleRange / 2.f) +
                    (i * (mushroomAngleRange / mushroomCount)) +
                    (Random(seed, i, 23456) - 1.f) * (mushroomAngleRange / mushroomCount);
                const float  mushroomOffsetRadius = 0.75f + Random(seed, i, 89237) * 0.5f;
                const float2 mushroomOffset =
                    float2(cos(mushroomOffsetAngle), sin(mushroomOffsetAngle)) * mushroomOffsetRadius;

                float3 mushroomPos = GetTerrainPosition(treePos + mushroomOffset);

                // AtomicAdd to get write index
                uint idx;
                g_Counters.InterlockedAdd(COUNTER_MUSHROOM * 4, 1, idx);

                if (idx < MAX_WORLDGEN_MUSHROOM_INSTANCES)
                {
                    MushroomInstanceData inst;
                    inst.Position = float4(mushroomPos, 1.0);
                    g_MushroomInstances[idx] = inst;
                }
            }
        }
    }

    // Future phases will add more geometry types here:
    // - Grassland biome: flowers, bees, butterflies
    // - All biomes: grass
}
