// Sparse Grass Mesh Shader - World-Gen Version (Phase 4)
// Ported from sparsegrassmeshshader.hlsl for Execute Indirect pipeline.
// Billboard quads for distant grass (80-250m).
// SV_GroupID.x = instance index, SV_GroupID.y = sub-tile offset (0-7)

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

#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct SparseGrassInstanceData
{
    int GridPositionX;
    int GridPositionY;
};

StructuredBuffer<SparseGrassInstanceData> g_SparseGrassInstances : register(t0);

// ==========================================
// Constants (from common.hlsl / sparsegrassmeshshader.hlsl)
// ==========================================

static const uint grassPatchesPerDetailedTile = 16;
static const float grassSpacing = 0.25;
static const float sparseGrassMaxDistance = 250.f;
static const float earthRadius = 6000.f;

static const int sparseGrassGroupSize    = 128;
static const int numOutputVerticesLimit  = 128;
static const int numOutputTrianglesLimit = 64;

// Multiple 8x4 patches fill a detailed tile
static const int2 sparseGrassThreadGroupGridSize = int2(8, 4);
static const int2 spraseGrassThreadGroupsPerAxis = grassPatchesPerDetailedTile / sparseGrassThreadGroupGridSize;

// ==========================================
// Accessor Functions
// ==========================================

float3 GetCameraPosition_()  { return CameraPosition.xyz; }
float3 GetPreviousCameraPosition_() { return PreviousCameraPosition.xyz; }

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
// Helper: GetPatchPosition (from sparsegrassmeshshader.hlsl:32-44)
// ==========================================

float2 GetPatchPosition(in int patch, in int patchOffset, in int2 gridBase)
{
    const int x = patch % sparseGrassThreadGroupGridSize.x;
    const int z = patch / sparseGrassThreadGroupGridSize.x;

    const int offsetX = patchOffset % spraseGrassThreadGroupsPerAxis.x;
    const int offsetZ = patchOffset / spraseGrassThreadGroupsPerAxis.x;

    const int2 grid = int2(x, z) + int2(offsetX, offsetZ) * sparseGrassThreadGroupGridSize;

    return grassSpacing * gridBase +
           (grid + GetGrassOffset(gridBase + grid)) * grassSpacing * (8.0 / sparseGrassThreadGroupGridSize.x);
}

// ==========================================
// Curved world
// ==========================================

float3 GetCurvedWorldSpacePosition_(in float3 worldSpacePosition, in bool previousCenter = false)
{
    const float2 center           = previousCenter ? GetPreviousCameraPosition_().xz : GetCameraPosition_().xz;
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

// ==========================================
// Vertex Output
// ==========================================

struct GrassVertexOutput
{
    float4 clipSpacePosition : SV_POSITION;
    float3 worldSpacePosition : POSITION0;
    float2 clipSpaceMotion : TEXCOORD0;
    float3 worldSpaceNormal : NORMAL0;
    float3 worldSpaceGroundNormal : NORMAL1;
    float  rootHeight : BLENDWEIGHT0;
    float  height : BLENDWEIGHT1;
};

struct GrassCullPrimitive
{
    bool cull : SV_CullPrimitive;
};

struct GBufferOutput
{
    float4 Color  : SV_Target0;
    float4 Normal : SV_Target1;
    float2 Motion : SV_Target2;
};

// ==========================================
// Mesh Shader Entry Point
// ==========================================

[NumThreads(sparseGrassGroupSize, 1, 1)]
[OutputTopology("triangle")]
void SparseGrassWorldGenMS(
    uint                          gtid : SV_GroupThreadID,
    uint2                         gid  : SV_GroupID,
    out indices uint3             tris[numOutputTrianglesLimit],
    out primitives GrassCullPrimitive prims[numOutputTrianglesLimit],
    out vertices GrassVertexOutput verts[numOutputVerticesLimit])
{
    const int bladeCount    = sparseGrassThreadGroupGridSize.x * sparseGrassThreadGroupGridSize.y;
    const int vertexCount   = bladeCount * 4;
    const int triangleCount = bladeCount * 2;

    SetMeshOutputCounts(vertexCount, triangleCount);

    float low  = .05;
    float high = .45;

    // Read instance data
    const SparseGrassInstanceData instance = g_SparseGrassInstances[gid.x];
    const int2 gridBase = int2(instance.GridPositionX, instance.GridPositionY) * (int)grassPatchesPerDetailedTile;

    GrassVertexOutput vertex;

    if (gtid < (uint)vertexCount) {
        int  vertexId = gtid;
        int  patch    = vertexId / 4;
        int  vi       = vertexId % 4;
        bool isLow    = vi == 0 || vi == 1;
        bool isRight  = vi == 0 || vi == 2;

        const float2 pos = GetPatchPosition(patch, gid.y, gridBase);

        float3 patchNormal = GetTerrainNormal(pos);

        float3 center = float3(pos.x, GetTerrainHeight(pos), pos.y);

        // Fade grass into the ground in the distance
        const float distanceScale = smoothstep(sparseGrassMaxDistance * 0.9, sparseGrassMaxDistance, distance(center, GetCameraPosition_()));
        center.y -= high * distanceScale;

        float3 center2cam = normalize(GetCameraPosition_() - center);

        float3 forward = normalize(float3(center2cam.x, min(0.2, center2cam.y), center2cam.z));
        float3 right   = normalize(cross(center2cam, float3(0, 1, 0)));

        float3 up = normalize(cross(right, forward));

        vertex.worldSpacePosition = center;
        vertex.worldSpacePosition += right * BitSign((uint)isRight, 0) * grassSpacing;
        vertex.worldSpacePosition += up * (isLow ? (low) : high);

        vertex.worldSpacePosition.xz += center2cam.xz * (length(center2cam) / 1000.);
        vertex.worldSpacePosition.y = center.y + (isLow ? (low + center2cam.y * 0.2) : high);

        vertex.rootHeight             = center.y + .08;
        vertex.height                 = high;
        vertex.worldSpaceNormal       = isLow ? normalize(float3(center2cam.x, 0, center2cam.z)) : float3(0, 1, 0);
        vertex.worldSpaceGroundNormal = patchNormal;

        // Compute clip space position and motion (curved world)
        float3 curvedPos = GetCurvedWorldSpacePosition_(vertex.worldSpacePosition);
        float3 curvedPosPrev = GetCurvedWorldSpacePosition_(vertex.worldSpacePosition, true);
        vertex.clipSpacePosition = mul(ViewProjection, float4(curvedPos, 1));
        float4 prevClipPos = mul(PreviousViewProjection, float4(curvedPosPrev, 1));
        vertex.clipSpaceMotion = (prevClipPos.xy / prevClipPos.w) -
                                 (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);

        verts[vertexId] = vertex;
    }

    if (gtid < (uint)triangleCount) {
        const int patch = gtid / 2;
        const int base  = 4 * patch;

        const float2 pos    = GetPatchPosition(patch, gid.y, gridBase);
        const float3 center = float3(pos.x, GetTerrainHeight(pos), pos.y);

        const float3 terrainNormal = GetTerrainNormal(pos);
        const float3 biomeWeight   = GetBiomeWeights(pos);

        const bool cullPrim = (Random(asuint(pos.x), asuint(pos.y), 2378) < biomeWeight.x * 2) ||
                              (terrainNormal.y < 0.55);

        uint3 tri = (gtid % 2) == 0 ? uint3(base, base + 1, base + 2) : uint3(base + 3, base + 2, base + 1);

        tris[gtid]       = tri;
        prims[gtid].cull = cullPrim;
    }
}

// ==========================================
// Pixel Shader Entry Point (G-Buffer output)
// Ported from grasspixelshader.hlsl
// ==========================================

[earlydepthstencil]
GBufferOutput SparseGrassWorldGenPS(const GrassVertexOutput input, bool isFrontFace : SV_IsFrontFace)
{
    GBufferOutput output;
    output.Motion = input.clipSpaceMotion.xy;

    const float3 biomeWeights = GetBiomeWeights(input.worldSpacePosition.xz);
    const float  biomeFactor  = lerp(1.0, 0.75, biomeWeights.y);

    float selfshadow     = clamp(pow((input.worldSpacePosition.y - input.rootHeight) / input.height, 1.5), 0, 1);
    output.Color.rgb = pow(float3(0.41, 0.44, 0.29) * 2, 2.2) * selfshadow * biomeFactor;
    output.Color.rgb *= 0.75 + 0.25 * PerlinNoise2D(0.25 * input.worldSpacePosition.xz);
    output.Color.a = 1;

    float3 normal = normalize(input.worldSpaceNormal);

    if (!isFrontFace) {
        normal = -normal;
    }

    float3 groundNormal = normalize(lerp(normalize(input.worldSpaceGroundNormal), float3(0, 1, 0), 0.5));
    output.Normal.xyz   = normalize(lerp(groundNormal, normal, 0.25));
    output.Normal.w     = 1.0;

    return output;
}
