// Butterfly Mesh Shader - World-Gen Version (Phase 3)
// Ported from butterflymeshshader.hlsl for Execute Indirect pipeline.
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

struct ButterflyInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

StructuredBuffer<ButterflyInstanceData> g_ButterflyInstances : register(t0);

// ==========================================
// Constants
// ==========================================

static const float earthRadius = 6000.f;
static const float butterflyFadeStartDistance = 20.f;
static const float butterflyMaxDistance = 25.f;

// ==========================================
// Butterfly Geometry (from butterflymeshshader.hlsl)
// ==========================================

static const int numButterflyVertices = 16;
static const float3 butterflyPositions[numButterflyVertices] = {
    float3(-0.548, 0.0, -0.0),
    float3(-0.41, 0.0, 0.226),
    float3(-0.41, -0.0, -0.226),
    float3(-0.948, 0.239, 0.528),
    float3(-1.048, 0.238, 0.468),
    float3(-0.948, 0.239, -0.528),
    float3(-1.048, 0.238, -0.468),
    float3(0.747, 0.0, 0.125),
    float3(0.747, -0.0, -0.125),
    float3(-0.194, 0.139, -0.0),
    float3(0.384, -0.046, -0.0),
    float3(-0.297, 0.092, -0.0),
    float3(-0.651, 0.324, 2.446),
    float3(1.621, -0.0, 0.785),
    float3(-0.651, 0.324, -2.446),
    float3(1.621, -0.0, -0.785),
};

static const float3 butterflyColors[numButterflyVertices] = {
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0., 0., 0.),
    float3(0.2, 0.2, .7),
    float3(0.2, 0.2, .7),
    float3(0.2, 0.2, .7),
    float3(0.2, 0.2, .7)
};

static const int numButterflyTriangles = 14;
static const uint3 butterflyTriangles[numButterflyTriangles] = {
    uint3(1, 10, 0),
    uint3(3, 4, 0),
    uint3(5, 0, 6),
    uint3(10, 2, 0),
    uint3(7, 1, 9),
    uint3(1, 0, 9),
    uint3(2, 9, 0),
    uint3(2, 8, 9),
    uint3(7, 9, 8),
    uint3(7, 10, 1),
    uint3(7, 8, 10),
    uint3(2, 10, 8),
    uint3(12, 13, 11),
    uint3(11, 14, 15),
};

// ==========================================
// Mesh Shader Constants
// ==========================================

static const int butterflyGroupSize = 128;

static const int maxNumButterflies  = min(32, min(256 / numButterflyVertices, 192 / numButterflyTriangles));
static const int numOutputVertices  = maxNumButterflies * numButterflyVertices;
static const int numOutputTriangles = maxNumButterflies * numButterflyTriangles;

static const int numOutputVertexIterations   = (numOutputVertices + (butterflyGroupSize - 1)) / butterflyGroupSize;
static const int numOutputTriangleIterations = (numOutputTriangles + (butterflyGroupSize - 1)) / butterflyGroupSize;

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
// Perlin flight animation (from butterflymeshshader.hlsl)
// 4x amplitude compared to bee
// ==========================================

float3 GetInsectPosition(float time)
{
    return 4 * float3(PerlinNoise2D(float2(time * 0.001, 0)),
                      PerlinNoise2D(float2(time * 0.001, 5)),
                      PerlinNoise2D(float2(time * 0.001, 9)));
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(butterflyGroupSize, 1, 1)]
[OutputTopology("triangle")]
void ButterflyWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numOutputTriangles],
    out vertices InsectVertex verts[numOutputVertices])
{
    ButterflyInstanceData instance = g_ButterflyInstances[gid];
    const float3 patchCenter = instance.Position.xyz;
    const int    seed        = CombineSeed(asuint(patchCenter.x), asuint(patchCenter.z));

    const int numButterflies = maxNumButterflies;
    const int vertexCount    = numButterflies * numButterflyVertices;
    const int triangleCount  = numButterflies * numButterflyTriangles;

    SetMeshOutputCounts(vertexCount, triangleCount);

    [[unroll]]
    for (int i = 0; i < numOutputTriangleIterations; ++i)
    {
        const int triId = gtid + butterflyGroupSize * i;

        if (triId < triangleCount) {
            const int insectId         = triId / numButterflyTriangles;
            const int insectTriangleId = triId % numButterflyTriangles;

            tris[triId] = butterflyTriangles[insectTriangleId] + insectId * numButterflyVertices;
        }
    }

    [[unroll]]
    for (int i = 0; i < numOutputVertexIterations; ++i)
    {
        const int vertId = gtid + butterflyGroupSize * i;

        if (vertId < vertexCount) {
            const int insectId       = vertId / numButterflyVertices;
            const int insectVertexId = vertId % numButterflyVertices;

            // Distance fade (no night scale)
            const float distanceScale = smoothstep(
                butterflyFadeStartDistance, butterflyMaxDistance, distance(patchCenter, GetCameraPositionLocal()));

            const float scale = (.01 + 0.03 * Random(seed, insectId, 8)) * (1 - distanceScale);

            // radius scale for positioning insects (R=2 for butterfly, vs R=0.2 for bee)
            static const float R      = 2;
            const float        angle  = 2 * PI * Random(seed, insectId, 8);
            const float        radius = sqrt(R * Random(seed, insectId, 98));

            const float3 insectBasePosition =
                float3(radius * cos(angle), 0.75 + 0.5 * Random(seed, insectId, 988), radius * sin(angle));

            const float timeOffset = 1e6 * Random(seed, insectId, 55);
            const float time       = GetTime() + timeOffset;
            const float timePrev   = GetPreviousTime() + timeOffset;

            // compute local insect position offsets (time * 0.25 for butterfly)
            const float3 insectPositionOffset          = GetInsectPosition(time * .25);
            const float3 insectPositionOffsetDelta     = GetInsectPosition((time - 10) * .25);
            const float3 prevInsectPositionOffset      = GetInsectPosition(timePrev * .25);
            const float3 prevInsectPositionOffsetDelta = GetInsectPosition((timePrev - 10) * .25);

            const float3 insectPosition     = insectBasePosition + insectPositionOffset;
            const float3 prevInsectPosition = insectBasePosition + prevInsectPositionOffset;

            // compute forward vectors (negated for butterfly)
            const float2 forward     = -normalize(insectPositionOffset.xz - insectPositionOffsetDelta.xz);
            const float2 prevForward = -normalize(prevInsectPositionOffset.xz - prevInsectPositionOffsetDelta.xz);

            float3 vertexPosition     = butterflyPositions[insectVertexId] * scale;
            float3 prevVertexPosition = vertexPosition;

            // rotate wing vertices (>= 12 for butterfly, vs > 6 for bee)
            if (insectVertexId >= 12) {
                static const float wingDownAngle = -0.15;
                static const float wingAmplitude = 0.6;  // 0.6 for butterfly, vs 0.4 for bee
                const float        phase         = wingDownAngle + wingAmplitude * cos(2 * PI * frac(time * 0.005));
                const float        phasePrev     = wingDownAngle + wingAmplitude * cos(2 * PI * frac(timePrev * 0.005));

                static const float3 rotatePoint = float3(0.353, 0.6, 0.0) * scale;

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

            // Random wing color for butterfly (>= 12)
            if (insectVertexId >= 12) {
                vertex.color = 0.95 * normalize(float3(Random(insectId, seed, 'r'),
                                                       Random(insectId, seed, 'g'),
                                                       Random(insectId, seed, 'b')));
            } else {
                vertex.color = butterflyColors[insectVertexId];
            }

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

DeferredPixelShaderOutput ButterflyWorldGenPS(InsectVertex input)
{
    DeferredPixelShaderOutput output;

    output.normal.xyz = normalize(cross(ddy(input.objectSpacePosition.xyz), ddx(input.objectSpacePosition.xyz)));
    output.normal.w   = 1.0;

    output.motion        = input.clipSpaceMotion;
    output.baseColor.rgb = input.color;
    output.baseColor.a   = 1.0;

    return output;
}
