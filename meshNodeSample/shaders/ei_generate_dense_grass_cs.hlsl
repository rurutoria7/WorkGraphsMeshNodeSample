// Execute Indirect Pipeline - Generate Dense Grass Instances Compute Shader
// Phase 4: Grass
//
// Dispatched via ExecuteIndirect (compute) with one thread group per DetailedTile.
// Each thread group is [16,16,1] = 256 threads, one per grass patch.
// Ported from biomes.hlsl DetailedTile node (lines 536-630).

// ==========================================
// Own cbuffer (same layout as EICBData)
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

#include "heightmap.hlsl"

// ==========================================
// Constants (must match ei_common.hlsl / common.hlsl)
// ==========================================

static const uint grassPatchesPerDetailedTile = 16;
static const float grassSpacing = 0.25;
static const float detailedTileSize = grassPatchesPerDetailedTile * grassSpacing;
static const float denseGrassMaxDistance = 80.f;
static const float earthRadius = 6000.f;

#define COUNTER_DENSE_GRASS   8
#define MAX_WORLDGEN_DENSE_GRASS_INSTANCES 1048576

// ==========================================
// Bindings
// ==========================================

struct DetailedTileRecord
{
    int GridPositionX;
    int GridPositionY;
};

struct DenseGrassInstanceData
{
    float3 Position;
    float  Height;
    uint   BladeOffset;
    uint   Pad[3];
};

StructuredBuffer<DetailedTileRecord>         g_DetailedTiles  : register(t0);
RWByteAddressBuffer                          g_Counters       : register(u0);
RWStructuredBuffer<DenseGrassInstanceData>   g_DenseGrassOut  : register(u1);

// ==========================================
// Helper: GetGrassOffset (from common.hlsl:295-302)
// ==========================================

float2 GetGrassOffset(in const int2 grid)
{
    float              theta               = 2. * PI * Random(grid.x, grid.y, 1337);
    float              radius              = sqrt(Random(grid.x, 19, grid.y));
    static const float patchCenterVariance = 0.4;

    return patchCenterVariance * radius * float2(cos(theta), sin(theta));
}

// ==========================================
// Helper: Curved world (from ei_common.hlsl)
// ==========================================

float3 GetCameraPosition_()
{
    return CameraPosition.xyz;
}

float3 GetCurvedWorldSpacePosition_(in float3 worldSpacePosition)
{
    const float2 center           = GetCameraPosition_().xz;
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

ClipPlanes ComputeClipPlanes_()
{
    return ComputeClipPlanes(ViewProjection);
}

// ==========================================
// Main: One thread group per DetailedTile, 16x16 threads per group
// ==========================================

groupshared uint g_DenseGrassCount;
groupshared uint g_GlobalBaseIndex;

[numthreads(grassPatchesPerDetailedTile, grassPatchesPerDetailedTile, 1)]
void GenerateDenseGrassCS(
    uint  groupId       : SV_GroupID,
    int2  groupThreadId : SV_GroupThreadID)
{
    // Clear groupshared counter
    if (all(groupThreadId == 0))
    {
        g_DenseGrassCount = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    // Read the detailed tile record
    const DetailedTileRecord tile = g_DetailedTiles[groupId];
    const int2 tileGridPosition = int2(tile.GridPositionX, tile.GridPositionY);
    const float2 tileWorldPosition = tileGridPosition * detailedTileSize;

    // Compute per-thread grass patch position
    const int2   threadGridPosition  = tileGridPosition * (int)grassPatchesPerDetailedTile + groupThreadId;
    const float2 threadWorldPosition = (threadGridPosition + GetGrassOffset(threadGridPosition)) * grassSpacing;

    // Get terrain data
    const float3 patchPosition = GetTerrainPosition(threadWorldPosition.x, threadWorldPosition.y);
    const float3 patchNormal   = GetTerrainNormal(threadWorldPosition.x, threadWorldPosition.y);
    const float3 biomeWeights  = GetBiomeWeights(threadWorldPosition);

    bool hasOutput = true;

    // Don't spawn grass on extremely steep slopes
    if (patchNormal.y < 0.55)
    {
        hasOutput = false;
    }

    // Cull against view frustum
    const float radius = 4 * grassSpacing;
    if (!IsSphereVisible(patchPosition, radius, ComputeClipPlanes_()))
    {
        hasOutput = false;
    }

    const float distanceToCamera = distance(GetCameraPosition_(), patchPosition.xyz);

    // Cull against distance to camera
    if (distanceToCamera > denseGrassMaxDistance)
    {
        hasOutput = false;
    }

    // Cull at biome transitions to mountain biome
    if (Random(asuint(patchPosition.x), asuint(patchPosition.z), 2378) < biomeWeights.x * 2)
    {
        hasOutput = false;
    }

    // Compute grass height
    const float minGrassHeight = 0.2;
    const float maxGrassHeight = minGrassHeight + .35;
    const float grassHeight    = minGrassHeight + (maxGrassHeight - minGrassHeight) *
        Random(threadGridPosition.x, threadGridPosition.y, 34567);

    // Each dense grass mesh shader can only render 16 grass blades.
    // If grass patch has more than 16 blades, we require two thread groups to draw this patch
    const bool hasSplitOutput =
        lerp(32.f, 2., pow(saturate(distanceToCamera / (denseGrassMaxDistance * 1.05)), 0.75)) > 16.f;

    // Output dense grass instances
    uint grassOutputIndex = 0;

    if (hasOutput)
    {
        InterlockedAdd(g_DenseGrassCount, hasSplitOutput ? 2 : 1, grassOutputIndex);
    }

    GroupMemoryBarrierWithGroupSync();

    // Thread 0 allocates the global range for all outputs from this tile
    if (all(groupThreadId == 0) && g_DenseGrassCount > 0)
    {
        g_Counters.InterlockedAdd(COUNTER_DENSE_GRASS * 4, g_DenseGrassCount, g_GlobalBaseIndex);
    }

    GroupMemoryBarrierWithGroupSync();

    if (hasOutput && (g_GlobalBaseIndex + grassOutputIndex) < MAX_WORLDGEN_DENSE_GRASS_INSTANCES)
    {
        uint idx = g_GlobalBaseIndex + grassOutputIndex;

        DenseGrassInstanceData inst;
        inst.Position    = patchPosition;
        inst.Height      = grassHeight;
        inst.BladeOffset = 0;
        inst.Pad[0] = 0;
        inst.Pad[1] = 0;
        inst.Pad[2] = 0;
        g_DenseGrassOut[idx] = inst;

        if (hasSplitOutput && (idx + 1) < MAX_WORLDGEN_DENSE_GRASS_INSTANCES)
        {
            DenseGrassInstanceData inst2;
            inst2.Position    = patchPosition;
            inst2.Height      = grassHeight;
            inst2.BladeOffset = 1;
            inst2.Pad[0] = 0;
            inst2.Pad[1] = 0;
            inst2.Pad[2] = 0;
            g_DenseGrassOut[idx + 1] = inst2;
        }
    }
}
