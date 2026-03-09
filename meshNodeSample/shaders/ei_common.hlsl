// Execute Indirect Pipeline - Common HLSL Header
// Phase I.B: World-gen procedural pipeline
//
// This replaces common.hlsl for the EI pipeline.
// Includes terrain/biome logic and defines UAV/SRV buffer bindings.

#pragma once

// ==========================================
// EI Constant Buffer (matches EICBData in C++)
// ==========================================

cbuffer EICBData : register(b0)
{
    matrix ViewProjection;
    matrix PreviousViewProjection;
    matrix InverseViewProjection;
    float4 CameraPosition;
    float4 PreviousCameraPosition;
    uint   ShaderTime;
    uint   PreviousShaderTime;
    float  WindStrength;
    float  WindDirection;
    int    ChunkGridOffsetX;
    int    ChunkGridOffsetY;
    uint   ChunkGridSizeX;
    uint   ChunkGridSizeY;
    uint   ColorByLOD;
    uint   Padding[3];
}

// ==========================================
// Include utility libraries
// ==========================================

#include "utils.hlsl"
#include "heightmap.hlsl"

// ==========================================
// Constants (same as common.hlsl)
// ==========================================

// Counter indices (byte offsets = index * 4)
#define COUNTER_MUSHROOM      0
#define COUNTER_FLOWER        1
#define COUNTER_BEE           2
#define COUNTER_BUTTERFLY     3
#define COUNTER_TERRAIN       4  // Legacy: chunk-based (unused with tile-based)
#define COUNTER_TERRAIN_TILE  5  // Tile-based terrain instances
#define COUNTER_FLOWER_SPARSE 6  // Sparse flower LOD (>= 100m)
#define COUNTER_DETAILED_TILE 7  // Intermediate tiles for dense grass CS
#define COUNTER_DENSE_GRASS   8  // Dense grass instances (< 80m)
#define COUNTER_SPARSE_GRASS  9  // Sparse grass instances (80-250m)
#define COUNTER_TREE_SPLINE   10 // All tree spline instances (trunk + branch + leaves)
#define COUNTER_ROCK          11 // Rock instances
#define COUNTER_COUNT         12

// Max world-gen instances per type
// EXPERIMENT: Increased from 8192 to 65536 for EI vs WG performance comparison
#define MAX_WORLDGEN_MUSHROOM_INSTANCES  65536
#define MAX_WORLDGEN_FLOWER_INSTANCES    16384
#define MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES 16384  // Sparse flowers (100-300m)
#define MAX_WORLDGEN_BEE_INSTANCES       2048
#define MAX_WORLDGEN_BUTTERFLY_INSTANCES 2048
#define MAX_WORLDGEN_TERRAIN_TILES       16384  // Tile-based: up to 64 tiles per chunk
#define MAX_WORLDGEN_DETAILED_TILES      16384  // Intermediate tiles for dense grass generation
#define MAX_WORLDGEN_DENSE_GRASS_INSTANCES  1048576  // Dense grass (< 80m), 1M instances (32 MB)
#define MAX_WORLDGEN_SPARSE_GRASS_INSTANCES 16384   // Sparse grass (80-250m)
#define MAX_WORLDGEN_TREE_SPLINE_INSTANCES  262144  // Tree spline instances (trunk+branch+leaves), needs AS for >65535
#define MAX_WORLDGEN_ROCK_INSTANCES         16384   // Rock instances
#define TREE_SPLINE_AS_BATCH_SIZE           32      // AS dispatches up to 32 MS groups per batch (matching WG coalescing batch size)
#define ROCK_AS_BATCH_SIZE                  32      // AS dispatches up to 32 MS groups per batch (matching WG coalescing batch size)
#define DENSE_GRASS_DISPATCH_DIM            1024    // DispatchMesh per-dim limit for dense grass 2D dispatch

// World grid definitions (DO NOT CHANGE - must match common.hlsl)
static const uint grassPatchesPerDetailedTile = 16;
static const uint detailedTilesPerTile        = 8;
static const uint tilesPerChunk               = 8;

// World grid sizes derived from grass blade spacing
static const float grassSpacing     = 0.25;
static const float detailedTileSize = grassPatchesPerDetailedTile * grassSpacing;
static const float tileSize         = detailedTilesPerTile * detailedTileSize;
static const float chunkSize        = tilesPerChunk * tileSize;

// Distance limits for procedural generation
static const float worldGridMaxDistance = 2000.f;

static const float denseGrassMaxDistance  = 80.f;
static const float sparseGrassMaxDistance = 250.f;

static const float flowerMaxDistance         = 300.f;
static const float flowerSparseStartDistance = 100.f;

static const float mushroomMaxDistance = denseGrassMaxDistance;

static const float butterflyMaxDistance       = 25.f;
static const float butterflyFadeStartDistance = 20.f;
static const float beeMaxDistance             = 40.f;
static const float beeFadeStartDistance       = 30.f;

// Radius of curved world
static const float earthRadius = 6000.f;

// Max mushrooms per detailed tile
// EXPERIMENT: Adjust this value for EI vs WG performance comparison
//   Baseline: 3    (  ~500-1,500 instances)
//   Medium:  10    (~2,000-5,000 instances)
//   High:    30    (~6,000-15,000 instances)
//   Extreme: 100   (~20,000-50,000 instances)
static const uint maxMushroomsPerDetailedTile = 3;

// Max flowers per detailed tile (matches common.hlsl)
static const int maxFlowersPerDetailedTile = 12;

// ==========================================
// Instance data structures
// ==========================================

struct MushroomInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

struct FlowerInstanceData
{
    float4 Position;    // xyz = world position of flower patch, w = reserved
};

struct BeeInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

struct ButterflyInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

// Intermediate record for dense grass generation (Phase 4)
struct DetailedTileRecord
{
    int GridPositionX;
    int GridPositionY;
};

// Per-instance data for Dense Grass (Phase 4, < 80m)
struct DenseGrassInstanceData
{
    float3 Position;
    float  Height;
    uint   BladeOffset;
    uint   Padding[3];
};

// Per-instance data for Sparse Grass (Phase 4, 80-250m)
struct SparseGrassInstanceData
{
    int GridPositionX;
    int GridPositionY;
};

// D3D12_DISPATCH_ARGUMENTS for compute ExecuteIndirect
struct DispatchArguments
{
    uint ThreadGroupCountX;
    uint ThreadGroupCountY;
    uint ThreadGroupCountZ;
};

// Per-instance data for Tree Spline (Phase 5)
struct TreeSplineInstanceData
{
    float2 Position;        // XZ world position of tree base
    uint   TreeType;        // 0 = Oak, 1 = Pine
    uint   SplineIndex;     // 0 = trunk, 1 = branch (oak) / leaves (pine), 2 = leaves (oak)
};

// Per-instance data for Rock (Phase 5)
struct RockInstanceData
{
    float4 Position;        // xyz = world position
};

// Per-instance data for Terrain Tile (Phase 6 - LOD-aware)
// Each tile = one mesh shader thread group
struct TerrainTileInstanceData
{
    int  ChunkGridPositionX;
    int  ChunkGridPositionY;
    int  TileIndexX;          // 0 ~ (dispatchSize-1), position within chunk
    int  TileIndexY;
    int  LevelOfDetail;
    uint LODTransitionFlags;  // packed bool4: x=(-1,0), y=(0,-1), z=(1,0), w=(0,1)
    uint Padding[2];          // Align to 32 bytes
};

// D3D12_DISPATCH_MESH_ARGUMENTS
struct DispatchMeshArguments
{
    uint ThreadGroupCountX;
    uint ThreadGroupCountY;
    uint ThreadGroupCountZ;
};

// ==========================================
// UAV / SRV Buffer Declarations
// ==========================================

RWByteAddressBuffer                          g_Counters                  : register(u0);
RWStructuredBuffer<MushroomInstanceData>     g_MushroomInstances         : register(u1);
RWStructuredBuffer<DispatchMeshArguments>    g_MushroomIndirectArgs      : register(u2);
RWStructuredBuffer<TerrainTileInstanceData>  g_TerrainInstances          : register(u3);
RWStructuredBuffer<DispatchMeshArguments>    g_TerrainIndirectArgs       : register(u4);
RWStructuredBuffer<FlowerInstanceData>       g_FlowerInstances           : register(u5);
RWStructuredBuffer<DispatchMeshArguments>    g_FlowerIndirectArgs        : register(u6);
RWStructuredBuffer<FlowerInstanceData>       g_FlowerSparseInstances     : register(u7);
RWStructuredBuffer<DispatchMeshArguments>    g_FlowerSparseIndirectArgs  : register(u8);
RWStructuredBuffer<BeeInstanceData>          g_BeeInstances              : register(u9);
RWStructuredBuffer<DispatchMeshArguments>    g_BeeIndirectArgs           : register(u10);
RWStructuredBuffer<ButterflyInstanceData>    g_ButterflyInstances        : register(u11);
RWStructuredBuffer<DispatchMeshArguments>    g_ButterflyIndirectArgs     : register(u12);
RWStructuredBuffer<DetailedTileRecord>       g_DetailedTileRecords       : register(u13);
RWStructuredBuffer<DispatchArguments>        g_DetailedTileArgs          : register(u14);
RWStructuredBuffer<SparseGrassInstanceData>  g_SparseGrassInstances      : register(u15);
RWStructuredBuffer<DispatchMeshArguments>    g_SparseGrassIndirectArgs   : register(u16);
RWStructuredBuffer<DenseGrassInstanceData>   g_DenseGrassInstances       : register(u17);
RWStructuredBuffer<DispatchMeshArguments>    g_DenseGrassIndirectArgs    : register(u18);
RWStructuredBuffer<TreeSplineInstanceData>   g_TreeSplineInstances       : register(u19);
RWStructuredBuffer<DispatchMeshArguments>    g_TreeSplineIndirectArgs    : register(u20);
RWStructuredBuffer<RockInstanceData>         g_RockInstances             : register(u21);
RWStructuredBuffer<DispatchMeshArguments>    g_RockIndirectArgs          : register(u22);

// ==========================================
// Common accessor functions
// ==========================================

float3 GetCameraPosition()
{
    return CameraPosition.xyz;
}

float3 GetPreviousCameraPosition()
{
    return PreviousCameraPosition.xyz;
}

ClipPlanes ComputeClipPlanes()
{
    return ComputeClipPlanes(ViewProjection);
}

uint GetTime()
{
    return ShaderTime;
}

uint GetPreviousTime()
{
    return PreviousShaderTime;
}

float GetWindStrength()
{
    return WindStrength;
}

float GetWindDirection()
{
    return WindDirection;
}

// ==========================================
// Wind offset (from common.hlsl)
// ==========================================

float3 GetWindOffset(in const float2 pos, in const float time)
{
    float posOnSineWave = cos(GetWindDirection()) * pos.x - sin(GetWindDirection()) * pos.y;

    float t     = 0.007 * time + posOnSineWave + 4 * PerlinNoise2D(0.1 * pos);
    float windx = 2 * sin(.5 * t);
    float windz = 1 * sin(1. * t);

    return 0.04 * float3(windx, 0, windz);
}

// ==========================================
// Curved world functions (from common.hlsl)
// ==========================================

float3 GetCurvedWorldSpacePosition(in float3 worldSpacePosition, in bool previousCenter = false)
{
    const float2 center           = previousCenter ? GetPreviousCameraPosition().xz : GetCameraPosition().xz;
    const float2 centerToPos      = worldSpacePosition.xz - center;
    const float  distanceToCenter = length(centerToPos);
    const float2 direction        = centerToPos / max(distanceToCenter, 0.001);

    const float alpha = distanceToCenter / earthRadius;
    const float s     = sin(alpha);
    const float c     = cos(alpha);

    const float3 curvedPosUp = normalize(float3(direction.x * s, c, direction.y * s));
    const float3 centerToCurvedPos =
        float3(direction.x * s * earthRadius, (c * earthRadius) - earthRadius, direction.y * s * earthRadius);

    const float heightScale = smoothstep(2000, 1000, distanceToCenter);

    return float3(center.x, 0, center.y) + centerToCurvedPos +
           curvedPosUp * worldSpacePosition.y * heightScale;
}

// Bounding box for a grid element on curved world
AxisAlignedBoundingBox GetGridBoundingBox(in int2  gridPosition,
                                          in float elementSize,
                                          in float minHeight,
                                          in float maxHeight)
{
    AxisAlignedBoundingBox result;

    const float3 minWorldPosition = float3(gridPosition.x, 0, gridPosition.y) * elementSize;
    const float3 maxWorldPosition = float3(gridPosition.x + 1, 0, gridPosition.y + 1) * elementSize;

    result.min = GetCurvedWorldSpacePosition(minWorldPosition) + float3(0, minHeight, 0);
    result.max = GetCurvedWorldSpacePosition(maxWorldPosition) + float3(0, maxHeight, 0);

    return result;
}

// ==========================================
// HasTree (ported from biomes.hlsl)
// ==========================================

bool HasTree(in int2 detailedTileGridPosition, out int outTreeType, out float2 outTreePosition)
{
    outTreeType     = -1;
    outTreePosition = 1.f / 0.f;  // +inf

    const float2 detailedTileWorldPosition = detailedTileGridPosition * detailedTileSize;

    const uint seed = CombineSeed(asuint(detailedTileGridPosition.x), asuint(detailedTileGridPosition.y));

    const float3 biomeWeight = GetBiomeWeights(detailedTileWorldPosition);

    // check if woodlands is the dominant biome
    if ((biomeWeight.y < biomeWeight.x) || (biomeWeight.y < biomeWeight.z)) {
        return false;
    }

    const float3 terrainNormal = GetTerrainNormal(detailedTileWorldPosition);

    const float2 randomOffset = float2(Random(seed, 82347), Random(seed, 9780));

    outTreeType     = ((biomeWeight.x > 0.4) || (terrainNormal.y < 0.85)) ? 1 : 0;
    outTreePosition = detailedTileWorldPosition + randomOffset * detailedTileSize;

    return (Random(seed, 7982) > 0.1) &&             // Randomly limit tree occurance
           (Random(seed, 28937) < biomeWeight.y) &&   // Only place trees in woodland biome
           (terrainNormal.y > 0.65);                   // Don't place trees on very steep slopes
}
