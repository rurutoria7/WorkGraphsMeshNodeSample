// Mushroom Mesh Shader - World-Gen Version (Phase I.B)
// Ported from mushroommeshshader.hlsl for Execute Indirect pipeline.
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

// Include utils.hlsl for Random/CombineSeed functions (must match original)
#include "utils.hlsl"

// ==========================================
// Instance Data
// ==========================================

struct MushroomInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

StructuredBuffer<MushroomInstanceData> g_MushroomInstances : register(t0);

// ==========================================
// Mushroom Type Definitions (from original)
// ==========================================

struct ShroomType {
    int hatPoints;
    int stemPoints;

    float hatRingInnerRadius;
    float hatRingOuterRadius;
    float stemRingRadius;

    float hatRingInnerDepth;
    float hatRingOuterDepth;

    float hatTilt;
    float shroomCountBiasPow;
    float positionNoise;

    float3 stemColor;
    float3 hatColor;
};

static const int numShroomTypes = 2;
static const ShroomType shroomTypes[numShroomTypes] = {
    {
        // brown shroom
        7,                              // int hatPoints;
        5,                              // int stemPoints;
        .25,                            // float hatRingInnerRadius;
        .4,                             // float hatRingOuterRadius;
        .1,                             // float stemRingRadius;
        .075,                           // float hatRingInnerDepth;
        .25,                            // float hatRingOuterDepth;
        .65,                            // float hatTilt;
        1,                              // float shroomCountBiasPow;
        .025,                           // float positionNoise;
        float3(0.33, 0.21, 0.14) * .8,  // float3 stemColor
        float3(0.33, 0.21, 0.14) * .8   // float3 hatColor
    },
    {
        // red shroom
        8,                           // int hatPoints;
        5,                           // int stemPoints;
        .25,                         // float hatRingInnerRadius;
        .4,                          // float hatRingOuterRadius;
        .1,                          // float stemRingRadius;
        .05,                         // float hatRingInnerDepth;
        .15,                         // float hatRingOuterDepth;
        .1,                          // float hatTilt;
        1,                           // float shroomCountBiasPow;
        .025,                        // float positionNoise;
        float3(1, 1, 1) * .6,        // float3 stemColor
        float3(.225, 0.05, 0.) * .5  // float3 hatColor
    },
};

static const float radiusMin = 0.2;
static const float radiusV   = 0.2;
static const float scale     = .6;

static const int mushroomGroupSize       = 128;
static const int numOutputVerticesLimit  = 256;
static const int numOutputTrianglesLimit = 192;

static const int numOutputVertexIterations   = (numOutputVerticesLimit + (mushroomGroupSize - 1)) / mushroomGroupSize;
static const int numOutputTriangleIterations = (numOutputTrianglesLimit + (mushroomGroupSize - 1)) / mushroomGroupSize;

// Radius of curved world
static const float earthRadius = 6000.f;

// ==========================================
// Mesh Shader Output (matches InsectVertex)
// ==========================================

struct MushroomVertex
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

// World grid sizes (must match common.hlsl)
static const float chunkSize = 256.0;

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

int CalculateLODFromDistance(float distanceToCamera)
{
    return clamp(int(distanceToCamera / (3 * chunkSize)), 0, 3);
}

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

// Compute clip space position and motion vector
void ComputeClipSpacePositionAndMotion(
    inout MushroomVertex vertex,
    in float3 worldSpacePosition)
{
    const float3 curvedWorldSpacePosition         = GetCurvedWorldSpacePosition(worldSpacePosition);
    const float3 previousCurvedWorldSpacePosition = GetCurvedWorldSpacePosition(worldSpacePosition, true);

    vertex.clipSpacePosition = mul(ViewProjection, float4(curvedWorldSpacePosition, 1));

    const float4 previousClipSpacePosition =
        mul(PreviousViewProjection, float4(previousCurvedWorldSpacePosition, 1));
    vertex.clipSpaceMotion = (previousClipSpacePosition.xy / previousClipSpacePosition.w) -
                             (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);
}

// ==========================================
// Mesh Shader (ported from original)
// ==========================================

[NumThreads(mushroomGroupSize, 1, 1)]
[OutputTopology("triangle")]
void MushroomWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numOutputTrianglesLimit],
    out vertices MushroomVertex verts[numOutputVerticesLimit])
{
    // Each group = one mushroom patch instance
    MushroomInstanceData instance = g_MushroomInstances[gid];
    const float3 patchCenter = instance.Position.xyz;

    const int seed = CombineSeed(asuint(patchCenter.x), asuint(patchCenter.z));

    const int shroomType = numShroomTypes * Random(seed, 11002);

    const int vertsPerStem = 2 * shroomTypes[shroomType].stemPoints;
    const int vertsPerHat = 2 * shroomTypes[shroomType].hatPoints + 1;
    const int vertsPerShroom = vertsPerStem + vertsPerHat;

    const int trisPerStem = 2 * shroomTypes[shroomType].stemPoints;
    const int trisPerHat = 3 * shroomTypes[shroomType].hatPoints;
    const int trisPerShroom = trisPerStem + trisPerHat;

    const int maxNumShrooms = min(numOutputVerticesLimit / vertsPerShroom, numOutputTrianglesLimit / trisPerShroom);

    const float radiusLookup[5] = {
        shroomTypes[shroomType].stemRingRadius,
        shroomTypes[shroomType].stemRingRadius,
        0.,
        shroomTypes[shroomType].hatRingInnerRadius,
        shroomTypes[shroomType].hatRingOuterRadius,
    };
    const float heightLookup[5] = {
        0.,
        0.1,
        .2,
        .2 - shroomTypes[shroomType].hatRingInnerDepth,
        .2 - shroomTypes[shroomType].hatRingOuterDepth,
    };

    const int numShrooms =
        min(maxNumShrooms, 1 + maxNumShrooms * pow(Random(seed, 99990001), shroomTypes[shroomType].shroomCountBiasPow));

    const int vertexCount   = numShrooms * vertsPerShroom;
    const int triangleCount = numShrooms * trisPerShroom;

    SetMeshOutputCounts(vertexCount, triangleCount);

    // Generate triangles
    [[unroll]]
    for (int i = 0; i < numOutputTriangleIterations; ++i)
    {
        const int triId = gtid + mushroomGroupSize * i;

        if (triId < triangleCount) {
            const int shroomIdx = triId / trisPerShroom;
            int ti              = triId % trisPerShroom;

            const bool isHat = ti < trisPerHat;

            if (!isHat) {
                ti -= trisPerHat;
            }

            const int points = isHat ? shroomTypes[shroomType].hatPoints : shroomTypes[shroomType].stemPoints;
            const int ring   = ti / points;

            const int baseVertex = isHat ? (1 + (ring == 2) * points) : (vertsPerHat + ring * points);

            const int vi = ti - ring * points;

            const int a = baseVertex + vi;
            const int b = baseVertex + ((vi + 1) % points);
            int       c = (ring == 1) ? b : a;
            c += ((ring == 1) ^ !isHat) ? points : -points;
            c = max(c, 0);

            tris[triId] = shroomIdx * vertsPerShroom + uint3(a, b, c);
        }
    }

    // Generate vertices
    [[unroll]]
    for (int i = 0; i < numOutputVertexIterations; ++i)
    {
        const int vertId = gtid + mushroomGroupSize * i;

        if (vertId < vertexCount) {
            const int shroomIdx = vertId / vertsPerShroom;
            int vi              = vertId % vertsPerShroom;
            float3    pos       = float3(0, 0, 0);
            bool      isHat     = vi < vertsPerHat;

            vi -= (!isHat) * vertsPerHat;

            int points = isHat ? shroomTypes[shroomType].hatPoints : shroomTypes[shroomType].stemPoints;

            int ring = (vi + (shroomTypes[shroomType].hatPoints - 1) * isHat) / points;

            float angle = frac((vi - isHat) / float(points));

            angle += (isHat && ring == 2) * -1. / (2 * points);

            angle *= 2 * PI;

            float radius = radiusLookup[2 * isHat + ring];

            pos.x += radius * cos(angle);
            pos.y += heightLookup[2 * isHat + ring];
            pos.z += radius * sin(angle);

            float theta = 2 * PI * shroomIdx / numShrooms + .1 * Random(seed, shroomIdx) * PI * 2;
            float rad   = sqrt(Random(seed, 19, shroomIdx)) * shroomTypes[shroomType].hatTilt;

            float3 offset = float3(sin(theta), 0, cos(theta));
            float3 dir    = rad * offset;

            dir.y = sqrt(1 - dir.x * dir.x - dir.z * dir.z);

            float3x3 rotation;
            rotation[0] = normalize(cross(dir, float3(0, 0, 1)));
            rotation[1] = dir;
            rotation[2] = normalize(cross(rotation[0], dir));
            rotation[0] = normalize(cross(dir, rotation[2]));

            if (isHat) {
                // add a little bit of noise
                pos.x += shroomTypes[shroomType].positionNoise * (2. * Random(vertId, 0xFEFA, seed) - 1.);
                pos.y += shroomTypes[shroomType].positionNoise * (2. * Random(vertId, 0xFEFB, seed) - 1.);
                pos.z += shroomTypes[shroomType].positionNoise * (2. * Random(vertId, 0xFEFC, seed) - 1.);

                pos = mul(transpose(rotation), pos);
            }

            float r = Random(seed, 877, shroomIdx);

            float distance = radiusMin + radiusV * r;

            static const float heightMin = .5;
            static const float heightV   = 1.;
            if (isHat || ring == 1) {
                pos.y += heightMin + heightV * (1 - r);
            }

            MushroomVertex vertex;

            // Color selection: LOD visualization or original mushroom color
            if (ColorByLOD)
            {
                float distToCamera = length(GetCameraPositionLocal() - patchCenter);
                int lod = CalculateLODFromDistance(distToCamera);
                vertex.color.rgb = GetLODColor(lod);
            }
            else
            {
                vertex.color.rgb = isHat ? shroomTypes[shroomType].hatColor : shroomTypes[shroomType].stemColor;
            }

            vertex.objectSpacePosition = scale * pos + distance * offset;

            ComputeClipSpacePositionAndMotion(vertex, patchCenter + vertex.objectSpacePosition);

            verts[vertId] = vertex;
        }
    }
}

// ==========================================
// Pixel Shader (ported from insectpixelshader.hlsl)
// ==========================================

DeferredPixelShaderOutput MushroomWorldGenPS(MushroomVertex input)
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
