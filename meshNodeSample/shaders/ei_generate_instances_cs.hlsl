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

// Groupshared terrain gradient estimate (for mountain biome tree clusters & rocks)
groupshared int g_TerrainGradient;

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
        g_TerrainGradient = 0;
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
    // Terrain gradient estimation (for mountain biome)
    // Border threads contribute to gradient estimate (matches biomes.hlsl MountainTile)
    // ==========================================
    {
        const float2 tileCenterWorld = tileGridPos * tileSize + tileSize * 0.5;
        const float3 tileCenterTerrainPos = GetTerrainPosition(tileCenterWorld);
        const int2   detailedGridPos = tileGridPos * (int)detailedTilesPerTile + int2(groupThreadId);
        const float2 threadWorld     = detailedGridPos * detailedTileSize;
        const float3 threadCenter    = GetTerrainPosition(threadWorld + detailedTileSize * 0.5);

        if (any(groupThreadId == 0) || any(groupThreadId == (detailedTilesPerTile - 1)))
        {
            const float3 towardsCenter = tileCenterTerrainPos - threadCenter;
            InterlockedAdd(g_TerrainGradient, int(towardsCenter.y * 10.f));
        }
    }
    GroupMemoryBarrierWithGroupSync();

    // ==========================================
    // Tile-level frustum cull (matches WG ChunkGrid behavior in world.hlsl:157)
    // WG only sends visible tiles to biome nodes (hasTileOutput = tileBB.IsVisible)
    // ==========================================

    const AxisAlignedBoundingBox tileBB = GetGridBoundingBox(tileGridPos, tileSize, -100, 300);
    if (!tileBB.IsVisible(ComputeClipPlanes()))
        return;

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

    // ==========================================
    // Woodland Tree spline generation (Phase 5)
    // Each tree generates 2-3 spline instances depending on type
    // ==========================================

    if (biome == 1) // woodland
    {
        int treeType;
        float2 treePos;
        bool hasTree = HasTree(detailedTileGridPos, treeType, treePos);

        if (hasTree)
        {
            // Oak → 3 splines (trunk, branch, leaves), Pine → 2 splines (trunk, leaves)
            const uint splineCount = (treeType == 0) ? 3 : 2;

            uint baseIdx;
            g_Counters.InterlockedAdd(COUNTER_TREE_SPLINE * 4, splineCount, baseIdx);

            for (uint s = 0; s < splineCount; ++s)
            {
                uint idx = baseIdx + s;
                if (idx < MAX_WORLDGEN_TREE_SPLINE_INSTANCES)
                {
                    TreeSplineInstanceData inst;
                    inst.Position    = treePos;
                    inst.TreeType    = (uint)treeType;
                    inst.SplineIndex = s;
                    g_TreeSplineInstances[idx] = inst;
                }
            }
        }
    }

    // ==========================================
    // Mountain Tree cluster + Rock generation (Phase 5)
    // Based on biomes.hlsl MountainTile
    // ==========================================

    if (biome == 0) // mountain
    {
        // Tree cluster output (per-tile decision, low linearThreadId threads)
        {
            const uint linearThreadId = groupThreadId.x + groupThreadId.y * detailedTilesPerTile;
            const uint seed = CombineSeed(asuint(tileGridPos.x), asuint(tileGridPos.y));

            const bool hasTreeCluster = (g_TerrainGradient < 0) && (Random(seed, 97834) > 0.55);
            const uint treeCount      = hasTreeCluster ? (uint)round(lerp(5, 10, Random(seed, 5614))) : 0;

            if (linearThreadId < treeCount)
            {
                const float2 tileCenterWorld = tileGridPos * tileSize + tileSize * 0.5;
                const float3 tileCenterTerrain = GetTerrainPosition(tileCenterWorld);

                const float  angle  = linearThreadId * (1.5f + Random(seed, 8437));
                const float  radius = linearThreadId * (1.f + Random(seed, 4742));
                const float2 offset = float2(sin(angle), cos(angle)) * radius;

                const float2 pinePosXZ = tileCenterTerrain.xz + offset;

                // Pine tree → 2 splines (trunk + leaves)
                uint baseIdx;
                g_Counters.InterlockedAdd(COUNTER_TREE_SPLINE * 4, 2, baseIdx);

                for (uint s = 0; s < 2; ++s)
                {
                    uint idx = baseIdx + s;
                    if (idx < MAX_WORLDGEN_TREE_SPLINE_INSTANCES)
                    {
                        TreeSplineInstanceData inst;
                        inst.Position    = pinePosXZ;
                        inst.TreeType    = 1;  // Pine
                        inst.SplineIndex = s;
                        g_TreeSplineInstances[idx] = inst;
                    }
                }
            }
        }

        // Rock output (per-detailed-tile decision)
        {
            const uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));
            const float3 terrainNormal = GetTerrainNormal(detailedTileWorldPos);

            const bool hasRockOutput =
                (abs(g_TerrainGradient) < 500) && (Random(seed, 7982) > 0.75) && (terrainNormal.y > 0.65);

            if (hasRockOutput)
            {
                uint idx;
                g_Counters.InterlockedAdd(COUNTER_ROCK * 4, 1, idx);

                if (idx < MAX_WORLDGEN_ROCK_INSTANCES)
                {
                    RockInstanceData inst;
                    inst.Position = float4(detailedTileCenter.x, 0, detailedTileCenter.z, 0);
                    g_RockInstances[idx] = inst;
                }
            }
        }
    }

    // ==========================================
    // Flower generation (grassland biome)
    // Based on biomes.hlsl:445-513
    // Supports 2-layer LOD system:
    //   Dense (< 100m): Full 3D geometry (stem + head)
    //   Sparse (>= 100m, < 300m): Billboard geometry
    // ==========================================

    // Flowers only in grassland biome (matching WG GrasslandTile)
    if (biome == 2)
    {
        const uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));

        // Distance culling with random variation (matching WG behavior)
        const float flowerCullDistance = flowerMaxDistance - (Random(seed, 8437) * flowerMaxDistance * 0.2);

        // Check visibility and distance (matching WG: isThreadVisible && distance check)
        if (isDetailedTileVisible && distToCamera < flowerCullDistance)
        {
            // Determine LOD based on tile center distance (matching WG biomes.hlsl:477)
            // WG uses tile center (32m x 32m tile) to decide LOD for the entire tile
            // flowerType 0: Dense (< 100m), flowerType 1: Sparse (>= 100m)
            const float3 tileCenterWorld = GetTerrainPosition(tileWorldPos + tileSize * 0.5);
            const float tileCenterDist = distance(GetCameraPosition(), tileCenterWorld);
            const bool useSparseFlower = tileCenterDist > flowerSparseStartDistance;

            // Calculate flower count based on grassland biome weight
            // (matching WG biomes.hlsl:447,453-454)
            // Use per-detailed-tile biome weight (WG uses threadWorldPosition = corner)
            const float3 flowerBiomeWeight = GetBiomeWeights(detailedTileWorldPos);
            const int flowerCount = (int)round(lerp(0, maxFlowersPerDetailedTile,
                Random(seed, 2134) * flowerBiomeWeight.z));

            for (int i = 0; i < flowerCount; ++i)
            {
                // Compute flower position with random offset within detailed tile
                // (matching WG biomes.hlsl:498-501)
                const float2 offset = float2(
                    Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), i, 4387),
                    Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), i, 8327)
                ) * detailedTileSize;

                const float2 flowerPatchPos = detailedTileWorldPos + offset;

                FlowerInstanceData inst;
                inst.Position = float4(flowerPatchPos.x, 0, flowerPatchPos.y, 1.0);

                if (useSparseFlower)
                {
                    // Write to sparse flower buffer (distant LOD)
                    uint idx;
                    g_Counters.InterlockedAdd(COUNTER_FLOWER_SPARSE * 4, 1, idx);

                    if (idx < MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES)
                    {
                        g_FlowerSparseInstances[idx] = inst;
                    }
                }
                else
                {
                    // Write to dense flower buffer (near LOD)
                    uint idx;
                    g_Counters.InterlockedAdd(COUNTER_FLOWER * 4, 1, idx);

                    if (idx < MAX_WORLDGEN_FLOWER_INSTANCES)
                    {
                        g_FlowerInstances[idx] = inst;
                    }
                }
            }
        }
    } // biome == 2 (flowers)

    // ==========================================
    // Butterfly generation (grassland biome, 2% chance)
    // Based on biomes.hlsl:413-443
    // ==========================================
    if (biome == 2)
    {
        const uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));

        const float butterflyProbability = 0.02f;
        const bool hasButterflyOutput =
            (distToCamera < butterflyMaxDistance) &&
            (Random(seed, 1998) < butterflyProbability);

        if (hasButterflyOutput)
        {
            // Position = terrain position at detailed tile center (matches WG: threadCenterWorldPosition)
            float3 butterflyPos = detailedTileCenter;

            uint idx;
            g_Counters.InterlockedAdd(COUNTER_BUTTERFLY * 4, 1, idx);

            if (idx < MAX_WORLDGEN_BUTTERFLY_INSTANCES)
            {
                ButterflyInstanceData inst;
                inst.Position = float4(butterflyPos, 1.0);
                g_ButterflyInstances[idx] = inst;
            }
        }
    } // biome == 2 (butterflies)

    // ==========================================
    // Bee generation (flower-based, 30% chance)
    // Based on biomes.hlsl:456-512
    // Bees spawn at the position of the first flower in the patch
    // ==========================================
    if (biome == 2)
    {
        const uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));

        // Check if this detailed tile has flowers (matching WG biomes.hlsl:447-461)
        // Must replicate the same conditions used for flower generation:
        // biome weight at detailed tile corner + visibility/distance culling
        const float3 beeBiomeWeight = GetBiomeWeights(detailedTileWorldPos);
        const float beeFlowerCullDist = flowerMaxDistance - (Random(seed, 8437) * flowerMaxDistance * 0.2);
        const bool hasFlowerOutput = isDetailedTileVisible && (distToCamera < beeFlowerCullDist);
        const int flowerCount = hasFlowerOutput * (int)round(lerp(0, maxFlowersPerDetailedTile,
            Random(seed, 2134) * beeBiomeWeight.z));

        const float beeProbability = 0.3f;
        const bool hasBeeOutput =
            (flowerCount > 0) &&
            (distToCamera < beeMaxDistance) &&
            (Random(seed, 2378) < beeProbability);

        if (hasBeeOutput)
        {
            // Bee position = terrain position of the first flower
            // (matches WG biomes.hlsl:507-508)
            const float2 firstFlowerOffset = float2(
                Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), 0, 4387),
                Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), 0, 8327)
            ) * detailedTileSize;
            const float3 beePos = GetTerrainPosition(detailedTileWorldPos + firstFlowerOffset);

            uint idx;
            g_Counters.InterlockedAdd(COUNTER_BEE * 4, 1, idx);

            if (idx < MAX_WORLDGEN_BEE_INSTANCES)
            {
                BeeInstanceData inst;
                inst.Position = float4(beePos, 1.0);
                g_BeeInstances[idx] = inst;
            }
        }
    } // biome == 2 (bees)

    // ==========================================
    // Sparse grass generation (woodland + grassland, 80-250m)
    // Based on biomes.hlsl:373-411
    // ==========================================
    if (biome != 0) // exclude mountain (matching WG: only WoodlandTile + GrasslandTile)
    {
        bool hasSparseGrassOutput = true;

        // Frustum cull (sphere test around detailed tile)
        float radius = sqrt((float)(grassPatchesPerDetailedTile * grassPatchesPerDetailedTile)) * grassSpacing;
        float3 detailedTileCurvedCenter = GetCurvedWorldSpacePosition(detailedTileCenter);
        if (!IsSphereVisible(detailedTileCurvedCenter, radius, ComputeClipPlanes()))
        {
            hasSparseGrassOutput = false;
        }

        // Distance cull: only between denseGrassMaxDistance and sparseGrassMaxDistance
        if ((distToCamera + radius) < denseGrassMaxDistance ||
            (distToCamera + radius) > sparseGrassMaxDistance)
        {
            hasSparseGrassOutput = false;
        }

        if (hasSparseGrassOutput)
        {
            uint idx;
            g_Counters.InterlockedAdd(COUNTER_SPARSE_GRASS * 4, 1, idx);

            if (idx < MAX_WORLDGEN_SPARSE_GRASS_INSTANCES)
            {
                SparseGrassInstanceData inst;
                inst.GridPositionX = detailedTileGridPos.x;
                inst.GridPositionY = detailedTileGridPos.y;
                g_SparseGrassInstances[idx] = inst;
            }
        }
    } // biome != 0 (sparse grass)

    // ==========================================
    // Detailed tile output for dense grass (< 80m)
    // Based on biomes.hlsl:515-528 - only woodland + grassland
    // ==========================================
    if (biome != 0) // exclude mountain (matching WG: only WoodlandTile + GrasslandTile)
    {
        const bool hasDetailedTileOutput =
            isDetailedTileVisible && (distToCamera < (denseGrassMaxDistance + (detailedTileSize * 2)));

        if (hasDetailedTileOutput)
        {
            uint idx;
            g_Counters.InterlockedAdd(COUNTER_DETAILED_TILE * 4, 1, idx);

            if (idx < MAX_WORLDGEN_DETAILED_TILES)
            {
                DetailedTileRecord rec;
                rec.GridPositionX = detailedTileGridPos.x;
                rec.GridPositionY = detailedTileGridPos.y;
                g_DetailedTileRecords[idx] = rec;
            }
        }
    } // biome != 0 (dense grass)
}
