// Terrain Mesh Shader - World-Gen Version (Phase 6 - LOD-aware Tile-Based)
// Uses EI pipeline constant buffer and reads instances from StructuredBuffer.
// Ported from terrainrenderer.hlsl for Execute Indirect pipeline.
//
// Each thread group renders one terrain TILE (not chunk).
// The tile count per chunk depends on LOD:
//   LOD 0: 8x8 = 64 tiles per chunk (highest detail)
//   LOD 1: 4x4 = 16 tiles per chunk
//   LOD 2: 2x2 = 4 tiles per chunk
//   LOD 3: 1x1 = 1 tile per chunk (lowest detail)
//
// Each tile renders an 8x8 grid of cells (9x9 vertices, 128 triangles).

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
    uint   ColorByLOD;
    uint   Padding[3];
}

// ==========================================
// Utility Includes
// ==========================================

// heightmap.hlsl already includes utils.hlsl
#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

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

StructuredBuffer<TerrainTileInstanceData> g_TerrainInstances : register(t0);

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

// Base thread groups per chunk axis at LOD 0
static const int kBaseThreadGroupsPerChunkAxis = 8;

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
    nointerpolation int levelOfDetail : TEXCOORD1;  // LOD for visualization
};

// ==========================================
// LOD Visualization Colors
// ==========================================

float3 GetLODColor(int lod)
{
    static const float3 lodColors[4] = {
        float3(0.0, 1.0, 0.0),  // LOD 0: Green
        float3(1.0, 1.0, 0.0),  // LOD 1: Yellow
        float3(1.0, 0.5, 0.0),  // LOD 2: Orange
        float3(1.0, 0.0, 0.0)   // LOD 3: Red
    };
    return lodColors[clamp(lod, 0, 3)];
}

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
    // Each group = one terrain tile instance
    TerrainTileInstanceData instance = g_TerrainInstances[gid];

    const int2 chunkGridPosition = int2(instance.ChunkGridPositionX, instance.ChunkGridPositionY);
    const int2 tileIndex         = int2(instance.TileIndexX, instance.TileIndexY);
    const int  levelOfDetail     = instance.LevelOfDetail;

    // Unpack LOD transition flags
    // Each flag indicates if the neighbor chunk has HIGHER LOD (lower detail)
    bool4 lodTransition = bool4(
        (instance.LODTransitionFlags & 0x1) != 0,  // -X neighbor
        (instance.LODTransitionFlags & 0x2) != 0,  // -Y neighbor
        (instance.LODTransitionFlags & 0x4) != 0,  // +X neighbor
        (instance.LODTransitionFlags & 0x8) != 0); // +Y neighbor

    // Compute thread groups per chunk axis: 8, 4, 2, or 1
    const int threadGroupsPerChunkAxis = kBaseThreadGroupsPerChunkAxis >> levelOfDetail;
    // Scale factor for vertex indices: 1, 2, 4, or 8
    const int threadGroupIdScale = kBaseThreadGroupsPerChunkAxis / threadGroupsPerChunkAxis;

    // Scale for individual vertices within the mesh
    // At LOD 0: 256 / (8 * 8) = 4 units per vertex
    // At LOD 3: 256 / (8 * 1) = 32 units per vertex (but scaled by threadGroupIdScale in localVertexIndex)
    const float scale = chunkSize / float(kPrimitivesPerAxis * kBaseThreadGroupsPerChunkAxis);

    SetMeshOutputCounts(kNumVertices, kNumPrimitives);

    // Compute tile position in global grid (equivalent to gid.xy * threadGroupIdScale in original)
    // tile = chunkGridPosition * baseThreadGroupsPerChunkAxis + tileIndex * threadGroupIdScale
    const int2 tile = chunkGridPosition * kBaseThreadGroupsPerChunkAxis + tileIndex * threadGroupIdScale;

    // Determine local LOD transition flags for THIS tile
    // Only tiles at chunk edges need LOD transition
    const bool4 localLevelOfDetailTransition =
        bool4(lodTransition.x && (tileIndex.x == 0),
              lodTransition.y && (tileIndex.y == 0),
              lodTransition.z && (tileIndex.x == (threadGroupsPerChunkAxis - 1)),
              lodTransition.w && (tileIndex.y == (threadGroupsPerChunkAxis - 1)));

    // Generate vertices
    if (gtid < kNumVertices)
    {
        TerrainVertexOutput vertex;

        int2 localVertexIndex = int2(gtid % kVerticesPerAxis, gtid / kVerticesPerAxis);

        // Collapse vertices along LOD borders to prevent T-junctions
        // When neighbor chunk has lower detail, we need to collapse odd vertices
        // to match the coarser mesh on the boundary
        if (localLevelOfDetailTransition.x && (localVertexIndex.x == 0) && ((localVertexIndex.y % 2) == 1)) {
            localVertexIndex.y = int(localVertexIndex.y / 2) * 2;
        }
        if (localLevelOfDetailTransition.y && (localVertexIndex.y == 0) && ((localVertexIndex.x % 2) == 1)) {
            localVertexIndex.x = int(localVertexIndex.x / 2) * 2;
        }
        if (localLevelOfDetailTransition.z && (localVertexIndex.x == kPrimitivesPerAxis) && ((localVertexIndex.y % 2) == 1)) {
            localVertexIndex.y = int(localVertexIndex.y / 2) * 2;
        }
        if (localLevelOfDetailTransition.w && (localVertexIndex.y == kPrimitivesPerAxis) && ((localVertexIndex.x % 2) == 1)) {
            localVertexIndex.x = int(localVertexIndex.x / 2) * 2;
        }

        // Scale local vertex index by LOD scale factor
        localVertexIndex *= threadGroupIdScale;

        // Compute global vertex index
        const int2 globalVertexIndex = tile * kPrimitivesPerAxis + localVertexIndex;
        const float2 globalVertexPosition = float2(globalVertexIndex) * scale;

        const float3 worldSpacePosition =
            float3(globalVertexPosition.x, GetTerrainHeight(globalVertexPosition), globalVertexPosition.y);

        vertex.normal = GetTerrainNormal(worldSpacePosition.xz);
        vertex.worldSpacePosition = worldSpacePosition;
        vertex.levelOfDetail = levelOfDetail;  // Pass LOD to pixel shader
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

// Terrain color matching original v1.0.0 TerrainPixelShader (terrainrenderer.hlsl)
float3 GetTerrainBiomeColor(float2 worldPos, float3 biomeWeights)
{
    const float  biomeFactor = lerp(1.0, 0.75, biomeWeights.y);

    const float3 grassColor = pow(float3(0.41, 0.44, 0.29) * 2, 2.2) * 0.65 * biomeFactor *
                              (0.75 + 0.25 * PerlinNoise2D(0.25 * worldPos));
    const float3 rockColor  = float3(0.24, 0.24, 0.24);

    return lerp(grassColor, rockColor, biomeWeights.x);
}

DeferredPixelShaderOutput TerrainWorldGenPS(TerrainVertexOutput input)
{
    DeferredPixelShaderOutput output;

    output.normal = float4(normalize(input.normal), 1);
    output.motion = input.clipSpaceMotion;

    // Color selection: LOD visualization or biome-based terrain color
    if (ColorByLOD)
    {
        output.baseColor.rgb = GetLODColor(input.levelOfDetail);
    }
    else
    {
        const float3 biomeWeights = GetBiomeWeights(input.worldSpacePosition.xz);
        output.baseColor.rgb = GetTerrainBiomeColor(input.worldSpacePosition.xz, biomeWeights);
    }
    output.baseColor.a = 1.0;

    return output;
}
