// Flower Mesh Shader - World-Gen Version (Phase 2)
// Ported from flowermeshshader.hlsl for Execute Indirect pipeline.
// Uses EI pipeline constant buffer and reads instances from StructuredBuffer.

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

StructuredBuffer<FlowerInstanceData> g_FlowerInstances : register(t0);

// ==========================================
// Constants (from flowermeshshader.hlsl)
// ==========================================

static const int flowerGroupSize = 128;

static const int stemVertexCount   = 6;
static const int stemTriangleCount = 6;

static const int headMaxRingCount     = 6;
static const int headMaxVertexCount   = headMaxRingCount * 2 + 2;
static const int headMaxTriangleCount = headMaxRingCount * 4;

static const int flowerMaxVertexCount   = stemVertexCount + headMaxVertexCount;
static const int flowerMaxTriangleCount = stemTriangleCount + headMaxTriangleCount;

static const int outputMaxVertexCount   = 128;
static const int outputMaxTriangleCount = 256;
static const int maxFlowerCount =
    min(outputMaxVertexCount / flowerMaxVertexCount, outputMaxTriangleCount / flowerMaxTriangleCount);

static const int numOutputVertices  = maxFlowerCount * flowerMaxVertexCount;
static const int numOutputTriangles = maxFlowerCount * flowerMaxTriangleCount;

static const int numOutputVertexIterations   = (numOutputVertices + (flowerGroupSize - 1)) / flowerGroupSize;
static const int numOutputTriangleIterations = (numOutputTriangles + (flowerGroupSize - 1)) / flowerGroupSize;

// PI is already defined in utils.hlsl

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

// Dense flowers: Bright Green
// Sparse flowers: Red (in sparse shader)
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

uint GetTime()
{
    return ShaderTime;
}

uint GetPreviousTime()
{
    return PreviousShaderTime;
}

float GetWindStrengthLocal()
{
    return WindStrength;
}

// Returns 2D wind offset as 3D vector
float3 GetWindOffset(in const float2 pos, in const float time)
{
    float posOnSineWave = cos(WindDirection) * pos.x - sin(WindDirection) * pos.y;

    float t     = 0.007 * time + posOnSineWave + 4 * PerlinNoise2D(0.1 * pos);
    float windx = 2 * sin(.5 * t);
    float windz = 1 * sin(1. * t);

    return 0.04 * float3(windx, 0, windz);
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

// Compute clip space position and motion vector
void ComputeClipSpacePositionAndMotion(
    inout FlowerVertex vertex,
    in float3 worldSpacePosition,
    in float3 previousWorldSpacePosition)
{
    const float3 curvedWorldSpacePosition         = GetCurvedWorldSpacePosition(worldSpacePosition);
    const float3 previousCurvedWorldSpacePosition = GetCurvedWorldSpacePosition(previousWorldSpacePosition, true);

    vertex.clipSpacePosition = mul(ViewProjection, float4(curvedWorldSpacePosition, 1));

    const float4 previousClipSpacePosition =
        mul(PreviousViewProjection, float4(previousCurvedWorldSpacePosition, 1));
    vertex.clipSpaceMotion = (previousClipSpacePosition.xy / previousClipSpacePosition.w) -
                             (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);
}

// ==========================================
// Mesh Shader (ported from flowermeshshader.hlsl FlowerMeshShader)
// ==========================================

[NumThreads(flowerGroupSize, 1, 1)]
[OutputTopology("triangle")]
void FlowerWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numOutputTriangles],
    out vertices FlowerVertex verts[numOutputVertices])
{
    // Each group = one flower patch instance
    FlowerInstanceData instance = g_FlowerInstances[gid];

    // Get terrain position at flower patch location
    const float2 patchPosition2D = instance.Position.xz;
    const float3 patchPosition = GetTerrainPosition(patchPosition2D);
    const uint   seed          = CombineSeed(asuint(patchPosition.x), asuint(patchPosition.z));

    const int flowerCount         = GetFlowerCount(seed);
    const int headRingVertexCount = round(lerp(4, headMaxRingCount, Random(seed, 7878)));

    const int headVertexCount   = headRingVertexCount * 2 + 2;
    const int headTriangleCount = headRingVertexCount * 4;

    const int totalStemVertexCount   = flowerCount * stemVertexCount;
    const int totalStemTriangleCount = flowerCount * stemTriangleCount;

    const int totalHeadVertexCount   = flowerCount * headVertexCount;
    const int totalHeadTriangleCount = flowerCount * headTriangleCount;

    const int vertexCount   = totalStemVertexCount + totalHeadVertexCount;
    const int triangleCount = totalStemTriangleCount + totalHeadTriangleCount;

    SetMeshOutputCounts(vertexCount, triangleCount);

    // Generate vertices
    [[unroll]]
    for (uint i = 0; i < numOutputVertexIterations; ++i)
    {
        const int vertId = gtid + flowerGroupSize * i;

        int    flowerId;
        float3 localVertexPosition;
        float3 color;

        if (vertId < totalStemVertexCount)
        {
            // vertex is stem vertex
            flowerId               = vertId / stemVertexCount;
            const int stemVertexId = vertId % stemVertexCount;

            const bool isTopVertex = stemVertexId >= 3;

            const float flowerHeight       = GetFlowerHeight(flowerId, seed);
            const float stemRadius         = .03f * (isTopVertex ? 0.8f : 1.f) + Random(seed, 87324, flowerId) * 0.02f;
            const float stemRotationOffset = flowerId;

            const float  vertexAngle        = stemRotationOffset + stemVertexId * ((2 * PI) / 3.f);
            const float2 vertexRingPosition = float2(cos(vertexAngle), sin(vertexAngle)) * stemRadius;

            const float vertexY = isTopVertex ? flowerHeight : 0;
            localVertexPosition = float3(vertexRingPosition.x, vertexY, vertexRingPosition.y);

            color = flowerStemColor;
        }
        else if (vertId < (totalStemVertexCount + totalHeadVertexCount))
        {
            const int vertexOffset = totalStemVertexCount;

            flowerId               = (vertId - vertexOffset) / headVertexCount;
            const int headVertexId = (vertId - vertexOffset) % headVertexCount;

            const bool isBottomVertex = headVertexId == 0;
            const bool isTopVertex    = headVertexId == (headVertexCount - 1);
            const int  headVertexRing = (headVertexId - 1) / headRingVertexCount;

            const float flowerHeight = GetFlowerHeight(flowerId, seed);
            const float headRadius   = (isBottomVertex || isTopVertex) ? 0.f : (.08f * (1 + (headVertexRing * 0.2)));
            const float headRotationOffset = flowerId;

            const float  vertexAngle = headRotationOffset + headVertexId * ((2 * PI) / float(headRingVertexCount));
            const float2 vertexRingPosition = float2(cos(vertexAngle), sin(vertexAngle)) * headRadius;

            const float ringHeight = 0.05f;
            float       vertexY    = flowerHeight + headVertexRing * ringHeight;
            if (isTopVertex)
            {
                vertexY = flowerHeight + 0 * ringHeight;
            }
            if (isBottomVertex)
            {
                vertexY = flowerHeight - ringHeight;
            }

            localVertexPosition = float3(vertexRingPosition.x, vertexY, vertexRingPosition.y);

            color = GetFlowerColor(flowerId, seed);
        }

        if (vertId < vertexCount)
        {
            const float2 flowerPositionOffset = GetFlowerPosition(flowerId, seed);
            const float3 windOffset           = localVertexPosition.y * GetWindStrengthLocal() *
                                                GetWindOffset(patchPosition.xz + flowerPositionOffset, GetTime());
            const float3 previousWindOffset = localVertexPosition.y * GetWindStrengthLocal() *
                                              GetWindOffset(patchPosition.xz + flowerPositionOffset, GetPreviousTime());

            FlowerVertex vertex;
            vertex.objectSpacePosition =
                float3(flowerPositionOffset.x, 0, flowerPositionOffset.y) + localVertexPosition + windOffset;

            // Color selection: LOD visualization or original flower color
            if (ColorByLOD)
            {
                // Dense flowers use bright green for debug visualization
                vertex.color = DENSE_FLOWER_DEBUG_COLOR;
            }
            else
            {
                vertex.color = color;
            }

            const float3 worldSpaceBasePosition =
                patchPosition + float3(flowerPositionOffset.x, 0, flowerPositionOffset.y) + localVertexPosition;

            ComputeClipSpacePositionAndMotion(
                vertex, worldSpaceBasePosition + windOffset, worldSpaceBasePosition + previousWindOffset);

            verts[vertId] = vertex;
        }
    }

    // Generate triangles
    [[unroll]]
    for (uint i = 0; i < numOutputTriangleIterations; ++i)
    {
        const int triId = gtid + flowerGroupSize * i;

        uint3 triangleIndices = uint3(0, 1, 2);

        if (triId < totalStemTriangleCount)
        {
            // triangle is stem triangle
            const int flowerId       = triId / stemTriangleCount;
            const int stemTriangleId = triId % stemTriangleCount;

            const int stemVertexOffset = flowerId * stemVertexCount;

            const uint  base = stemTriangleId / 2;
            // z -- w
            // | \  |
            // |  \ |
            // y -- x
            const uint4 quad = uint4(base, (base + 1) % 3, (base + 1) % 3 + 3, base + 3);

            triangleIndices = stemVertexOffset + ((stemTriangleId & 0x1) ? quad.xyz : quad.xzw);
        }
        else if (triId < (totalStemTriangleCount + totalHeadTriangleCount))
        {
            // triangle is head triangle
            const int triangleOffset = totalStemTriangleCount;

            const int headId         = (triId - triangleOffset) / headTriangleCount;
            const int headTriangleId = (triId - triangleOffset) % headTriangleCount;

            const int bottomVertexId         = 0;
            const int topVertexId            = 1 + (2 * headRingVertexCount);
            const int firstRingVertexOffset  = 1;
            const int secondRingVertexOffset = 1 + headRingVertexCount;

            const int headVertexOffset = totalStemVertexCount + headId * headVertexCount;

            triangleIndices = headVertexOffset + uint3(0, 0, 0);

            if (headTriangleId < (2 * headRingVertexCount))
            {
                const uint  base         = headTriangleId / 2;
                const uint3 ringTriangle = uint3(bottomVertexId,
                                                 firstRingVertexOffset + base,
                                                 firstRingVertexOffset + (base + 1) % headRingVertexCount);

                triangleIndices =
                    headVertexOffset + ((headTriangleId & 0x1) ? (topVertexId - ringTriangle) : ringTriangle);
            }
            else
            {
                const uint base = (headTriangleId - (2 * headRingVertexCount)) / 2;

                const uint3 ringTriangle = uint3(firstRingVertexOffset + base,
                                                 firstRingVertexOffset + (base + 1) % headRingVertexCount,
                                                 firstRingVertexOffset + base + headRingVertexCount);

                triangleIndices =
                    headVertexOffset + ((headTriangleId & 0x1) ? (topVertexId - ringTriangle) : ringTriangle);
            }
        }

        if (triId < triangleCount)
        {
            tris[triId] = triangleIndices;
        }
    }
}

// ==========================================
// Pixel Shader (ported from insectpixelshader.hlsl)
// ==========================================

DeferredPixelShaderOutput FlowerWorldGenPS(FlowerVertex input)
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
