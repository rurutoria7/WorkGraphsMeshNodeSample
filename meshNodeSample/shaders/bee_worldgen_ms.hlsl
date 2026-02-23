// Bee Mesh Shader - World-Gen Version (Phase 3)
// Ported from beemeshshader.hlsl for Execute Indirect pipeline.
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

// heightmap.hlsl includes utils.hlsl (Random, CombineSeed, PerlinNoise2D, RotateAroundPoint2d)
#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct BeeInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

StructuredBuffer<BeeInstanceData> g_BeeInstances : register(t0);

// ==========================================
// Constants
// ==========================================

static const float earthRadius = 6000.f;
static const float beeFadeStartDistance = 30.f;
static const float beeMaxDistance = 40.f;

// ==========================================
// Bee Geometry (from beemeshshader.hlsl)
// ==========================================

static const int    numBeeVertices               = 11;
static const float3 beePositions[numBeeVertices] = {
    float3(0.84, 0.0, -0.0),
    float3(-1.0, 0.0, -0.0),
    float3(-0.083, 0.722, -0.682),
    float3(-0.083, 0.722, 0.682),
    float3(1.063, 0.361, -0.275),
    float3(1.063, 0.361, 0.275),
    float3(0.353, 0.6, 0.0),
    float3(-0.283, 1.283, 1.415),
    float3(0.753, 1.228, 1.865),
    float3(-0.283, 1.283, -1.415),
    float3(0.753, 1.228, -1.865),
};

static const float3 beeColors[numBeeVertices] = {
    float3(0.72, 0.56, 0.032),
    float3(0, 0, 0),
    float3(0.72, 0.56, 0.032),
    float3(0.72, 0.56, 0.032),
    float3(0, 0, 0),
    float3(0, 0, 0),
    float3(0.85, 0.85, 0.85),
    float3(0.85, 0.85, 0.85),
    float3(0.85, 0.85, 0.85),
    float3(0.85, 0.85, 0.85),
    float3(0.85, 0.85, 0.85),
};

static const int   numBeeTriangles               = 10;
static const uint3 beeTriangles[numBeeTriangles] = {
    uint3(1, 3, 2),
    uint3(4, 5, 0),
    uint3(9, 6, 10),
    uint3(2, 5, 4),
    uint3(7, 6, 8),
    uint3(5, 3, 0),
    uint3(3, 1, 0),
    uint3(4, 0, 2),
    uint3(2, 0, 1),
    uint3(3, 5, 2),
};

// ==========================================
// Mesh Shader Constants
// ==========================================

static const int beeGroupSize = 128;

static const int maxNumBees         = min(32, min(256 / numBeeVertices, 192 / numBeeTriangles));
static const int numOutputVertices  = maxNumBees * numBeeVertices;
static const int numOutputTriangles = maxNumBees * numBeeTriangles;

static const int numOutputVertexIterations   = (numOutputVertices + (beeGroupSize - 1)) / beeGroupSize;
static const int numOutputTriangleIterations = (numOutputTriangles + (beeGroupSize - 1)) / beeGroupSize;

// ==========================================
// Vertex Output (matches InsectVertex)
// ==========================================

struct InsectVertex
{
    float4 clipSpacePosition : SV_POSITION;
    float3 objectSpacePosition : POSITION0;
    float2 clipSpaceMotion : TEXCOORD0;
    float3 color : NORMAL0;
};

struct DeferredPixelShaderOutput
{
    float4 baseColor : SV_Target0;
    float4 normal : SV_Target1;
    float2 motion : SV_Target2;
};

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

void ComputeClipSpacePositionAndMotion(
    inout InsectVertex vertex,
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
// Perlin flight animation (from beemeshshader.hlsl)
// ==========================================

float3 GetInsectPosition(float time)
{
    return 1.2 * float3(PerlinNoise2D(float2(time * 0.001, 0)),
                        PerlinNoise2D(float2(time * 0.001, 5)),
                        PerlinNoise2D(float2(time * 0.001, 9)));
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(beeGroupSize, 1, 1)]
[OutputTopology("triangle")]
void BeeWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numOutputTriangles],
    out vertices InsectVertex verts[numOutputVertices])
{
    BeeInstanceData instance = g_BeeInstances[gid];
    const float3 patchCenter = instance.Position.xyz;
    const int    seed        = CombineSeed(asuint(patchCenter.x), asuint(patchCenter.z));

    const int numBees       = maxNumBees;
    const int vertexCount   = numBees * numBeeVertices;
    const int triangleCount = numBees * numBeeTriangles;

    SetMeshOutputCounts(vertexCount, triangleCount);

    [[unroll]]
    for (int i = 0; i < numOutputTriangleIterations; ++i)
    {
        const int triId = gtid + beeGroupSize * i;

        if (triId < triangleCount) {
            const int insectId         = triId / numBeeTriangles;
            const int insectTriangleId = triId % numBeeTriangles;

            tris[triId] = beeTriangles[insectTriangleId] + insectId * numBeeVertices;
        }
    }

    [[unroll]]
    for (int i = 0; i < numOutputVertexIterations; ++i)
    {
        const int vertId = gtid + beeGroupSize * i;

        if (vertId < vertexCount) {
            const int insectId       = vertId / numBeeVertices;
            const int insectVertexId = vertId % numBeeVertices;

            // Distance fade (no night scale)
            const float distanceScale =
                smoothstep(beeFadeStartDistance, beeMaxDistance, distance(patchCenter, GetCameraPositionLocal()));

            const float scale = (.01 + 0.03 * Random(seed, insectId, 8)) * (1 - distanceScale);

            // radius scale for positioning insects
            static const float R      = 0.2;
            const float        angle  = 2 * PI * Random(seed, insectId, 8);
            const float        radius = sqrt(R * Random(seed, insectId, 98));

            const float3 insectBasePosition =
                float3(radius * cos(angle), 0.75 + 0.5 * Random(seed, insectId, 988), radius * sin(angle));

            const float timeOffset = 1e6 * Random(seed, insectId, 55);
            const float time       = GetTime() + timeOffset;
            const float timePrev   = GetPreviousTime() + timeOffset;

            // compute local insect position offsets
            const float3 insectPositionOffset          = GetInsectPosition(time);
            const float3 insectPositionOffsetDelta     = GetInsectPosition(time - 10);
            const float3 prevInsectPositionOffset      = GetInsectPosition(timePrev);
            const float3 prevInsectPositionOffsetDelta = GetInsectPosition(timePrev - 10);

            const float3 insectPosition     = insectBasePosition + insectPositionOffset;
            const float3 prevInsectPosition = insectBasePosition + prevInsectPositionOffset;

            // compute forward vectors for rotating insects to face movement direction
            const float2 forward     = normalize(insectPositionOffset.xz - insectPositionOffsetDelta.xz);
            const float2 prevForward = normalize(prevInsectPositionOffset.xz - prevInsectPositionOffsetDelta.xz);

            float3 vertexPosition     = beePositions[insectVertexId] * scale;
            float3 prevVertexPosition = vertexPosition;

            // rotate wing vertices around insect center
            if (insectVertexId > 6) {
                static const float wingDownAngle = -0.15;
                static const float wingAmplitude = 0.4;
                const float        phase         = wingDownAngle + wingAmplitude * cos(2 * PI * frac(time * 0.005));
                const float        phasePrev     = wingDownAngle + wingAmplitude * cos(2 * PI * frac(timePrev * 0.005));

                static const float3 rotatePoint = beePositions[6] * scale;

                float wingAngle       = sign(vertexPosition.z) * phase;
                float prevWingAngle   = sign(vertexPosition.z) * phasePrev;
                vertexPosition.yz     = RotateAroundPoint2d(vertexPosition.yz, wingAngle, rotatePoint.yz);
                prevVertexPosition.yz = RotateAroundPoint2d(prevVertexPosition.yz, prevWingAngle, rotatePoint.yz);
            }

            // rotate insect towards movement direction
            vertexPosition.xz     = float2(vertexPosition.x * forward.x - vertexPosition.z * forward.y,
                                       vertexPosition.x * forward.y + vertexPosition.z * forward.x);
            prevVertexPosition.xz = float2(prevVertexPosition.x * prevForward.x - prevVertexPosition.z * prevForward.y,
                                           prevVertexPosition.x * prevForward.y + prevVertexPosition.z * prevForward.x);

            InsectVertex vertex;
            vertex.objectSpacePosition = insectPosition + vertexPosition;
            vertex.color               = beeColors[insectVertexId];

            ComputeClipSpacePositionAndMotion(vertex,
                                              patchCenter + vertex.objectSpacePosition,
                                              patchCenter + prevInsectPosition + prevVertexPosition);

            verts[vertId] = vertex;
        }
    }
}

// ==========================================
// Pixel Shader (from insectpixelshader.hlsl)
// ==========================================

DeferredPixelShaderOutput BeeWorldGenPS(InsectVertex input)
{
    DeferredPixelShaderOutput output;

    output.normal.xyz = normalize(cross(ddy(input.objectSpacePosition.xyz), ddx(input.objectSpacePosition.xyz)));
    output.normal.w   = 1.0;

    output.motion        = input.clipSpaceMotion;
    output.baseColor.rgb = input.color;
    output.baseColor.a   = 1.0;

    return output;
}
