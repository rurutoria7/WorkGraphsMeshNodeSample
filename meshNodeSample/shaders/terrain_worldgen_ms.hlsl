// Terrain Mesh Shader - World-Gen Version (Phase 6)
// Uses EI pipeline constant buffer and reads instances from StructuredBuffer.
// Ported from terrainrenderer.hlsl for Execute Indirect pipeline.
//
// Each thread group renders one terrain chunk.
// The mesh is an 8x8 grid of cells (9x9 vertices, 128 triangles).

#define PI 3.14159265359

// ==========================================
// EI Constant Buffer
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
}

// ==========================================
// Utility Includes
// ==========================================

// heightmap.hlsl already includes utils.hlsl
#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct TerrainChunkInstanceData
{
    int  ChunkGridPositionX;
    int  ChunkGridPositionY;
    int  LevelOfDetail;
    uint LODTransitionFlags;  // packed bool4
};

StructuredBuffer<TerrainChunkInstanceData> g_TerrainInstances : register(t0);

// ==========================================
// Mesh Shader Constants
// ==========================================

// Grid configuration: 8x8 primitives per axis = 9x9 vertices
static const int kPrimitivesPerAxis = 8;
static const int kVerticesPerAxis   = kPrimitivesPerAxis + 1;  // 9
static const int kNumVertices       = kVerticesPerAxis * kVerticesPerAxis;  // 81
static const int kNumPrimitives     = kPrimitivesPerAxis * kPrimitivesPerAxis * 2;  // 128

// World grid constants (must match common.hlsl / ei_common.hlsl)
static const float chunkSize = 256.0;  // tilesPerChunk * tileSize = 8 * 32

// Thread group size
static const uint kGroupSize = 128;

// ==========================================
// Mesh Shader Output
// ==========================================

struct TerrainVertexOutput
{
    float4 clipSpacePosition : SV_POSITION;
    float3 worldSpacePosition : POSITION0;
    float3 normal : NORMAL0;
    float2 clipSpaceMotion : TEXCOORD0;
};

// G-Buffer output for deferred rendering
struct DeferredPixelShaderOutput
{
    float4 baseColor : SV_Target0;
    float4 normal : SV_Target1;
    float2 motion : SV_Target2;
};

// ==========================================
// Helper Functions
// ==========================================

float3 GetCameraPositionLocal()
{
    return CameraPosition.xyz;
}

float3 GetPreviousCameraPositionLocal()
{
    return PreviousCameraPosition.xyz;
}

// Radius of curved world (same as common.hlsl)
static const float earthRadius = 6000.f;

// Computes position on curved world relative to current camera position
float3 GetCurvedWorldSpacePositionLocal(in float3 worldSpacePosition, in bool previousCenter = false)
{
    const float2 center           = previousCenter ? GetPreviousCameraPositionLocal().xz : GetCameraPositionLocal().xz;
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

// Compute clip space position and motion vector
void ComputeClipSpacePositionAndMotionLocal(
    inout TerrainVertexOutput vertex,
    in float3 worldSpacePosition)
{
    // Project vertex onto curved world
    const float3 curvedWorldSpacePosition         = GetCurvedWorldSpacePositionLocal(worldSpacePosition);
    const float3 previousCurvedWorldSpacePosition = GetCurvedWorldSpacePositionLocal(worldSpacePosition, true);

    vertex.clipSpacePosition = mul(ViewProjection, float4(curvedWorldSpacePosition, 1));

    const float4 previousClipSpacePosition =
        mul(PreviousViewProjection, float4(previousCurvedWorldSpacePosition, 1));
    vertex.clipSpaceMotion = (previousClipSpacePosition.xy / previousClipSpacePosition.w) -
                             (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);
}

// Get primitive indices for triangle grid
uint3 GetPrimitive(uint index, in uint primitivesPerRow)
{
    uint verticesPerRow = primitivesPerRow + 1;

    uint cell = index / 2;
    uint row  = cell / primitivesPerRow;
    cell      = cell % primitivesPerRow;

    uint base = (row * verticesPerRow) + cell;

    // c - d
    // | / |
    // a - b
    const uint a = base;
    const uint b = base + 1;
    const uint c = base + verticesPerRow;
    const uint d = base + verticesPerRow + 1;

    return (index % 2) == 0 ? uint3(a, c, d) : uint3(d, b, a);
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(kGroupSize, 1, 1)]
[OutputTopology("triangle")]
void TerrainWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[kNumPrimitives],
    out vertices TerrainVertexOutput verts[kNumVertices])
{
    // Each group = one terrain chunk instance
    TerrainChunkInstanceData instance = g_TerrainInstances[gid];

    const int2 chunkGridPosition = int2(instance.ChunkGridPositionX, instance.ChunkGridPositionY);
    const int  levelOfDetail     = instance.LevelOfDetail;

    // Unpack LOD transition flags (simplified: we ignore them for now)
    // bool4 lodTransition = bool4(
    //     (instance.LODTransitionFlags & 0x1) != 0,
    //     (instance.LODTransitionFlags & 0x2) != 0,
    //     (instance.LODTransitionFlags & 0x4) != 0,
    //     (instance.LODTransitionFlags & 0x8) != 0);

    // number of thread groups per chunk axis for LOD 0 is 8
    // For simplicity, we render the entire chunk in one thread group (like LOD 3)
    const int baseThreadGroupsPerChunkAxis = 8;
    const int threadGroupIdScale = baseThreadGroupsPerChunkAxis;  // Simplified: one group = whole chunk

    const float scale = chunkSize / float(kPrimitivesPerAxis);

    SetMeshOutputCounts(kNumVertices, kNumPrimitives);

    // Generate vertices
    if (gtid < kNumVertices)
    {
        int2 localVertexIndex = int2(gtid % kVerticesPerAxis, gtid / kVerticesPerAxis);

        // No LOD transition vertex collapsing (simplified implementation)

        const int2 globalVertexIndex = chunkGridPosition * kPrimitivesPerAxis + localVertexIndex;
        const float2 globalVertexPosition = float2(globalVertexIndex) * scale;

        const float3 worldSpacePosition =
            float3(globalVertexPosition.x, GetTerrainHeight(globalVertexPosition), globalVertexPosition.y);

        TerrainVertexOutput vertex;
        vertex.normal = GetTerrainNormal(worldSpacePosition.xz);
        vertex.worldSpacePosition = worldSpacePosition;
        ComputeClipSpacePositionAndMotionLocal(vertex, worldSpacePosition);

        verts[gtid] = vertex;
    }

    // Generate triangles
    if (gtid < kNumPrimitives)
    {
        tris[gtid] = GetPrimitive(gtid, kPrimitivesPerAxis);
    }
}

// ==========================================
// Pixel Shader (G-Buffer Output)
// ==========================================

DeferredPixelShaderOutput TerrainWorldGenPS(TerrainVertexOutput input)
{
    DeferredPixelShaderOutput output;

    output.normal = float4(normalize(input.normal), 1);
    output.motion = input.clipSpaceMotion;

    const float3 biomeWeights = GetBiomeWeights(input.worldSpacePosition.xz);
    const float  biomeFactor  = lerp(1.0, 0.75, biomeWeights.y);

    const float3 grassColor = pow(float3(0.41, 0.44, 0.29) * 2, 2.2) * 0.65 * biomeFactor *
                              (0.75 + 0.25 * PerlinNoise2D(0.25 * input.worldSpacePosition.xz));
    const float3 rockColor = float3(0.24, 0.24, 0.24);

    output.baseColor.rgb = lerp(grassColor, rockColor, biomeWeights.x);
    output.baseColor.a   = 1.0;

    return output;
}
