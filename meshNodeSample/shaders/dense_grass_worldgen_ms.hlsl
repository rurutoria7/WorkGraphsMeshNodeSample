// Dense Grass Mesh Shader - World-Gen Version (Phase 4)
// Ported from densegrassmeshshader.hlsl for Execute Indirect pipeline.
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

#include "heightmap.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct DenseGrassInstanceData
{
    float3 Position;
    float  Height;
    uint   BladeOffset;
    uint   Pad[3];
};

StructuredBuffer<DenseGrassInstanceData> g_DenseGrassInstances : register(t0);
StructuredBuffer<uint>                   g_CounterBuffer       : register(t1);

// ==========================================
// Constants (from common.hlsl / densegrassmeshshader.hlsl)
// ==========================================

static const float grassSpacing = 0.25;
static const float denseGrassMaxDistance = 80.f;
static const float earthRadius = 6000.f;

// 2D dispatch constants (must match ei_common.hlsl / computemeshcommon.h)
static const uint counterDenseGrassIndex    = 8;
static const uint maxDenseGrassInstances    = 1048576;
static const uint denseGrassDispatchDim     = 1024;

// ==========================================
// Accessor Functions
// ==========================================

float3 GetCameraPosition_()  { return CameraPosition.xyz; }
float3 GetPreviousCameraPosition_() { return PreviousCameraPosition.xyz; }
uint   GetTime_()            { return ShaderTime; }
uint   GetPreviousTime_()    { return PreviousShaderTime; }
float  GetWindStrength_()    { return WindStrength; }
float  GetWindDirection_()   { return WindDirection; }

// ==========================================
// Curved world (from common.hlsl)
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
// Wind animation (from common.hlsl:305-314)
// ==========================================

float3 GetWindOffset(in const float2 pos, in const float time)
{
    float posOnSineWave = cos(GetWindDirection_()) * pos.x - sin(GetWindDirection_()) * pos.y;

    float t     = 0.007 * time + posOnSineWave + 4 * PerlinNoise2D(0.1 * pos);
    float windx = 2 * sin(.5 * t);
    float windz = 1 * sin(1. * t);

    return 0.04 * float3(windx, 0, windz);
}

// ==========================================
// Bezier functions (from densegrassmeshshader.hlsl)
// ==========================================

float3 bezier(float3 v0, float3 v1, float3 v2, float t)
{
    float3 a = lerp(v0, v1, t);
    float3 b = lerp(v1, v2, t);
    return lerp(a, b, t);
}

float3 bezierDerivative(float3 v0, float3 v1, float3 v2, float t)
{
    return 2. * (1. - t) * (v1 - v0) + 2. * t * (v2 - v1);
}

// MakePersistentLength (from densegrassmeshshader.hlsl, BSD 3-Clause from klejah)
void MakePersistentLength(in float3 v0, inout float3 v1, inout float3 v2, in float height)
{
    float3 v01  = v1 - v0;
    float3 v12  = v2 - v1;
    float  lv01 = length(v01);
    float  lv12 = length(v12);

    float L1 = lv01 + lv12;
    float L0 = length(v2 - v0);
    float L  = (2.0f * L0 + L1) / 3.0f;

    float ldiff = height / L;
    v01         = v01 * ldiff;
    v12         = v12 * ldiff;
    v1          = v0 + v01;
    v2          = v1 + v12;
}

// ==========================================
// Grass mesh constants (from densegrassmeshshader.hlsl)
// ==========================================

static const int denseGrassGroupSize = 128;

static const int maxNumOutputVerticesLimit  = 256;
static const int maxNumOutputTrianglesLimit = 192;
static const int numOutputVerticesLimit  = 128;
static const int numOutputTrianglesLimit = 96;

static const int numGrassBladeVerticesPerEdge = 4;
static const int numGrassBladeVertices        = 2 * numGrassBladeVerticesPerEdge;
static const int numGrassBladeTriangles       = 6;
static const int maxNumGrassBlades =
    min(32,
        min(maxNumOutputVerticesLimit / numGrassBladeVertices, maxNumOutputTrianglesLimit / numGrassBladeTriangles));
static const int maxNumOutputGrassBlades =
    min(32, min(numOutputVerticesLimit / numGrassBladeVertices, numOutputTrianglesLimit / numGrassBladeTriangles));
static const int numOutputVertices  = maxNumOutputGrassBlades * numGrassBladeVertices;
static const int numOutputTriangles = maxNumOutputGrassBlades * numGrassBladeTriangles;

// ==========================================
// Vertex Output (GrassVertex equivalent for G-Buffer)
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

struct GBufferOutput
{
    float4 Color  : SV_Target0;
    float4 Normal : SV_Target1;
    float2 Motion : SV_Target2;
};

// ==========================================
// Mesh Shader Entry Point
// ==========================================

[NumThreads(denseGrassGroupSize, 1, 1)]
[OutputTopology("triangle")]
void DenseGrassWorldGenMS(
    uint                          gtid : SV_GroupThreadID,
    uint3                         gid3 : SV_GroupID,
    out indices uint3             tris[numOutputTriangles],
    out vertices GrassVertexOutput verts[numOutputVertices])
{
    // Reconstruct 1D instance index from 2D dispatch grid
    // (DispatchMesh uses 2D grid to avoid per-dimension overflow of 65535)
    const uint gid = gid3.x + gid3.y * denseGrassDispatchDim;

    // Bounds check: 2D grid may dispatch slightly more groups than actual instances
    const uint actualCount = min(g_CounterBuffer[counterDenseGrassIndex],
                                 maxDenseGrassInstances);
    const bool validInstance = (gid < actualCount);

    // Compute output counts - 0 for out-of-bounds groups
    // (must be computed before SetMeshOutputCounts, which can only be called once)
    float3 patchCenter       = float3(0, 0, 0);
    float  patchHeight       = 0;
    uint   bladeOffset       = 0;
    float  patchWindStrength = 0;
    float3 patchNormal       = float3(0, 1, 0);
    int    seed              = 0;
    float  bladeCountF       = 2;
    int    tileBladeCount         = 0;
    int    threadGroupBladeOffset = 0;
    int    threadGroupBladeCount  = 0;
    int    vertexCount   = 0;
    int    triangleCount = 0;

    if (validInstance)
    {
        const DenseGrassInstanceData instance = g_DenseGrassInstances[gid];
        patchCenter       = instance.Position;
        patchHeight       = instance.Height;
        bladeOffset       = instance.BladeOffset;
        patchWindStrength = GetWindStrength_();
        patchNormal       = GetTerrainNormal(patchCenter.xz);
        seed = CombineSeed(asuint(int(patchCenter.x / grassSpacing)), asuint(int(patchCenter.z / grassSpacing)));

        const float dist = distance(patchCenter, GetCameraPosition_());
        bladeCountF = lerp(float(maxNumGrassBlades), 2., pow(saturate(dist / (denseGrassMaxDistance * 1.05)), 0.75));

        tileBladeCount         = ceil(bladeCountF);
        threadGroupBladeOffset = bladeOffset * maxNumOutputGrassBlades;
        threadGroupBladeCount  = clamp(tileBladeCount - threadGroupBladeOffset, 0, maxNumOutputGrassBlades);

        vertexCount   = threadGroupBladeCount * numGrassBladeVertices;
        triangleCount = threadGroupBladeCount * numGrassBladeTriangles;
    }

    SetMeshOutputCounts(vertexCount, triangleCount);

    const int vertId = gtid;
    if (vertId < vertexCount) {
        const int bladeId     = (vertId / numGrassBladeVertices) + threadGroupBladeOffset;
        const int vertIdLocal = vertId % numGrassBladeVertices;

        const float height = patchHeight + float(Random(seed, bladeId, 20)) / 40.;

        // Position grass around patch center angled by terrain normal
        float3 tangent   = normalize(cross(float3(0, 0, 1), patchNormal));
        float3 bitangent = normalize(cross(patchNormal, tangent));

        float  bladeDirectionAngle = 2. * PI * Random(seed, 4, bladeId);
        float2 bladeDirection      = float2(cos(bladeDirectionAngle), sin(bladeDirectionAngle)) * height * 0.3;

        float  offsetAngle  = 2. * PI * Random(seed, bladeId);
        float  offsetRadius = grassSpacing * sqrt(Random(seed, 19, bladeId));
        float3 bladeOff     = offsetRadius * (cos(offsetAngle) * tangent + sin(offsetAngle) * bitangent);

        float3 v0 = patchCenter + bladeOff;
        float3 v1 = v0 + float3(0, height, 0);
        float3 v2 = v1 + float3(bladeDirection.x, 0, bladeDirection.y);

        float3 v1prev = v1;
        float3 v2prev = v2 + patchWindStrength * GetWindOffset(v0.xz, GetPreviousTime_());

        v2 += patchWindStrength * GetWindOffset(v0.xz, GetTime_());

        MakePersistentLength(v0, v1, v2, height);
        MakePersistentLength(v0, v1prev, v2prev, height);

        float width = 0.03;
        width *= maxNumGrassBlades / bladeCountF;

        if (bladeId == (tileBladeCount - 1)) {
            width *= frac(bladeCountF);
        }

        GrassVertexOutput vertex;
        vertex.height                 = patchHeight;
        vertex.worldSpaceGroundNormal = patchNormal;
        vertex.rootHeight             = v0.y;

        const float3 sideVec = normalize(float3(bladeDirection.y, 0, -bladeDirection.x));
        const float3 offset  = BitSign(vertIdLocal, 0) * width * sideVec;

        v0 += offset * 1.0;
        v1 += offset * 0.7;
        v2 += offset * 0.3;

        v1prev += offset * 0.7;
        v2prev += offset * 0.3;

        float t                   = (vertIdLocal / 2) / float(numGrassBladeVerticesPerEdge - 1);
        vertex.worldSpacePosition = bezier(v0, v1, v2, t);
        vertex.worldSpaceNormal   = cross(sideVec, normalize(bezierDerivative(v0, v1, v2, t)));

        // Compute clip space position and motion (curved world)
        float3 curvedPos     = GetCurvedWorldSpacePosition_(vertex.worldSpacePosition);
        float3 curvedPosPrev = GetCurvedWorldSpacePosition_(bezier(v0, v1prev, v2prev, t), true);

        vertex.clipSpacePosition = mul(ViewProjection, float4(curvedPos, 1));
        float4 prevClipPos = mul(PreviousViewProjection, float4(curvedPosPrev, 1));
        vertex.clipSpaceMotion = (prevClipPos.xy / prevClipPos.w) -
                                 (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);

        verts[vertId] = vertex;
    }

    const int triId = gtid;
    if (triId < triangleCount) {
        const int bladeId    = triId / numGrassBladeTriangles;
        const int triIdLocal = triId % numGrassBladeTriangles;

        const int off = bladeId * numGrassBladeVertices + 2 * (triIdLocal / 2);

        tris[triId] = off + (((triIdLocal & 1) == 0) ? uint3(0, 1, 2) : uint3(3, 2, 1));
    }
}

// ==========================================
// Pixel Shader Entry Point (G-Buffer output)
// Ported from grasspixelshader.hlsl
// ==========================================

[earlydepthstencil]
GBufferOutput DenseGrassWorldGenPS(const GrassVertexOutput input, bool isFrontFace : SV_IsFrontFace)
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
