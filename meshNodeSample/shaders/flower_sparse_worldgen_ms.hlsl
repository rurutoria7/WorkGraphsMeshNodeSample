// Sparse Flower Mesh Shader - World-Gen Version (Phase 2)
// Ported from flowermeshshader.hlsl SparseFlowerMeshShader for Execute Indirect pipeline.
// Uses billboard geometry (4 vertices, 2 triangles per flower) for distant LOD.
// This shader handles flowers at distance >= 100m (flowerSparseStartDistance)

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

// Include heightmap.hlsl (which includes utils.hlsl for Random/CombineSeed)
#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct FlowerInstanceData
{
    float4 Position;    // xyz = world position of flower patch (xz), w = reserved
};

StructuredBuffer<FlowerInstanceData> g_FlowerSparseInstances : register(t0);

// ==========================================
// Constants (from flowermeshshader.hlsl)
// ==========================================

static const int flowerGroupSize = 128;

// Sparse flower geometry: billboard quad (4 vertices, 2 triangles)
static const int sparseFlowerVertexCount = 4;
static const int sparseFlowerTriangleCount = 2;

// Maximum output limits
static const int sparseOutputMaxVertexCount = 128;
static const int sparseOutputMaxTriangleCount = 64;

// Maximum flower count calculation (same as dense for consistency)
static const int headMaxRingCount = 6;
static const int stemVertexCount = 6;
static const int headMaxVertexCount = headMaxRingCount * 2 + 2;
static const int flowerMaxVertexCount = stemVertexCount + headMaxVertexCount;
static const int outputMaxVertexCount = 128;
static const int outputMaxTriangleCount = 256;
static const int flowerMaxTriangleCount = 6 + headMaxRingCount * 4;
static const int maxFlowerCount =
    min(outputMaxVertexCount / flowerMaxVertexCount, outputMaxTriangleCount / flowerMaxTriangleCount);

// Each sparse flower patch renders its flowers as billboards
static const int numSparseOutputVertices = maxFlowerCount * sparseFlowerVertexCount;
static const int numSparseOutputTriangles = maxFlowerCount * sparseFlowerTriangleCount;

// Radius of curved world
static const float earthRadius = 6000.f;

// World grid sizes (must match common.hlsl)
static const float chunkSize = 256.0;

// ==========================================
// Flower Helper Functions (from flowermeshshader.hlsl)
// ==========================================

float GetFlowerHeight(in int flowerId, in uint seed)
{
    return .5f + Random(seed, 79823, flowerId) * 0.2f;
}

float2 GetFlowerPosition(in int flowerId, in uint seed)
{
    const float flowerPositionAngle  = flowerId + Random(seed, 324897, flowerId);
    const float flowerPositionRadius = 0.05f + (flowerId * 0.05f) + Random(seed, flowerId, 4732) * 0.1f;
    return float2(cos(flowerPositionAngle), sin(flowerPositionAngle)) * flowerPositionRadius;
}

float3 GetFlowerColor(in int flowerId, in uint seed)
{
    static const float3 flowerColor[] = {
        float3(1.0, 0.95, 0.95),
        float3(1.0, 0.95, 0.95),
        float3(1.0, 0.95, 0.95),
        float3(1.0, 0.2, 0.3),
        float3(1.0, 0.4, 1.0),
        float3(0.95, 0.8, 0.0),
        float3(0.7, 0.7, 1.0),
    };

    return flowerColor[Random(seed, flowerId) * 7];
}

int GetFlowerCount(in int seed)
{
    return round(lerp(2, maxFlowerCount, Random(seed, 6145)));
}

static const float3 flowerStemColor = pow(float3(0.82, 0.89, 0.58), 2.2);

// ==========================================
// Mesh Shader Output
// ==========================================

struct FlowerVertex
{
    float4 clipSpacePosition : SV_POSITION;
    float3 objectSpacePosition : POSITION0;
    float2 clipSpaceMotion : TEXCOORD0;
    float3 color : NORMAL0;
};

// G-Buffer output for deferred rendering
struct DeferredPixelShaderOutput
{
    float4 baseColor : SV_Target0;
    float4 normal : SV_Target1;
    float2 motion : SV_Target2;
};

// ==========================================
// LOD Visualization Colors
// ==========================================

// Dense flowers: Bright Green (in dense shader)
// Sparse flowers: Red
static const float3 DENSE_FLOWER_DEBUG_COLOR = float3(0.0, 1.0, 0.0);   // Green
static const float3 SPARSE_FLOWER_DEBUG_COLOR = float3(1.0, 0.0, 0.0);  // Red

// ==========================================
// Utility Functions
// ==========================================

float3 GetCameraPositionLocal()
{
    return CameraPosition.xyz;
}

float3 GetPreviousCameraPositionLocal()
{
    return PreviousCameraPosition.xyz;
}

// Computes position on curved world relative to current camera position
float3 GetCurvedWorldSpacePosition(in float3 worldSpacePosition, in bool previousCenter = false)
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

// Compute clip space position and motion vector (simplified for sparse flowers - no wind animation)
void ComputeClipSpacePositionAndMotion(
    inout FlowerVertex vertex,
    in float3 worldSpacePosition)
{
    const float3 curvedWorldSpacePosition = GetCurvedWorldSpacePosition(worldSpacePosition);

    vertex.clipSpacePosition = mul(ViewProjection, float4(curvedWorldSpacePosition, 1));

    // For sparse flowers, use same position for motion (no wind animation)
    const float3 previousCurvedWorldSpacePosition = GetCurvedWorldSpacePosition(worldSpacePosition, true);
    const float4 previousClipSpacePosition =
        mul(PreviousViewProjection, float4(previousCurvedWorldSpacePosition, 1));
    vertex.clipSpaceMotion = (previousClipSpacePosition.xy / previousClipSpacePosition.w) -
                             (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);
}

// ==========================================
// Sparse Flower Mesh Shader
// (ported from SparseFlowerMeshShader in flowermeshshader.hlsl)
// Billboard geometry: 4 vertices, 2 triangles per flower
// ==========================================

[NumThreads(flowerGroupSize, 1, 1)]
[OutputTopology("triangle")]
void FlowerSparseWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numSparseOutputTriangles],
    out vertices FlowerVertex verts[numSparseOutputVertices])
{
    // Each group = one flower patch instance
    FlowerInstanceData instance = g_FlowerSparseInstances[gid];

    // Get terrain position at flower patch location
    const float2 patchPosition2D = instance.Position.xz;
    const float3 patchPosition = GetTerrainPosition(patchPosition2D);
    const uint   seed          = CombineSeed(asuint(patchPosition.x), asuint(patchPosition.z));

    const int flowerCount = GetFlowerCount(seed);

    const int vertexCount   = flowerCount * sparseFlowerVertexCount;
    const int triangleCount = flowerCount * sparseFlowerTriangleCount;

    SetMeshOutputCounts(vertexCount, triangleCount);

    // Generate vertices (billboard quads facing camera)
    if (gtid < (uint)vertexCount)
    {
        const int flowerId       = gtid / sparseFlowerVertexCount;
        const int flowerVertexId = gtid % sparseFlowerVertexCount;

        const float2 flowerPositionOffset = GetFlowerPosition(flowerId, seed);
        const float  flowerHeight         = GetFlowerHeight(flowerId, seed);

        // Compute billboard vectors
        const float3 viewVector = normalize(patchPosition - GetCameraPositionLocal());
        const float3 side       = normalize(cross(viewVector, float3(0, 1, 0)));
        const float3 back       = normalize(float3(viewVector.x, 0, viewVector.z));

        const float width = 0.1;
        const float depth = 0.15;

        float3 localVertexPosition = float3(0, 0, 0);

        // Billboard vertex positions (matching WG SparseFlowerMeshShader)
        // Vertex 0: base (ground level)
        // Vertex 1: top + side
        // Vertex 2: top - side
        // Vertex 3: top + back
        if (flowerVertexId == 1)
        {
            localVertexPosition = float3(0, flowerHeight, 0) + side * width;
        }
        else if (flowerVertexId == 2)
        {
            localVertexPosition = float3(0, flowerHeight, 0) - side * width;
        }
        else if (flowerVertexId == 3)
        {
            localVertexPosition = float3(0, flowerHeight, 0) + back * depth;
        }
        // Vertex 0 stays at origin (base of flower)

        FlowerVertex vertex;
        vertex.objectSpacePosition =
            float3(flowerPositionOffset.x, 0, flowerPositionOffset.y) + localVertexPosition;

        // Color selection
        if (ColorByLOD)
        {
            // Sparse flowers use orange-yellow for debug visualization
            vertex.color = SPARSE_FLOWER_DEBUG_COLOR;
        }
        else
        {
            if (flowerVertexId == 0)
            {
                vertex.color = flowerStemColor;  // Base vertex = stem color
            }
            else
            {
                vertex.color = GetFlowerColor(flowerId, seed);  // Top vertices = flower color
            }
        }

        ComputeClipSpacePositionAndMotion(
            vertex, patchPosition + float3(flowerPositionOffset.x, 0, flowerPositionOffset.y) + localVertexPosition);

        verts[gtid] = vertex;
    }

    // Generate triangles (two triangles per flower billboard)
    if (gtid < (uint)triangleCount)
    {
        const int flowerId         = gtid / sparseFlowerTriangleCount;
        const int flowerTriangleId = gtid % sparseFlowerTriangleCount;

        const int flowerVertexOffset = flowerId * sparseFlowerVertexCount;

        // Two triangles forming the billboard:
        // Triangle 0: (0, 1, 2) - base to top-left to top-right
        // Triangle 1: (2, 1, 3) - top-right to top-left to top-back
        tris[gtid] = flowerVertexOffset + ((flowerTriangleId & 0x1) ? uint3(2, 1, 3) : uint3(0, 1, 2));
    }
}

// ==========================================
// Pixel Shader (same as dense flower)
// ==========================================

DeferredPixelShaderOutput FlowerSparseWorldGenPS(FlowerVertex input)
{
    DeferredPixelShaderOutput output;

    // Compute normal from object space position derivatives
    // Note: order is ddy, ddx (same as insectpixelshader.hlsl)
    output.normal.xyz = normalize(cross(ddy(input.objectSpacePosition), ddx(input.objectSpacePosition)));
    output.normal.w   = 1.0;

    output.motion        = input.clipSpaceMotion;
    output.baseColor.rgb = input.color;
    output.baseColor.a   = 1.0;

    return output;
}
