// Mushroom Mesh Shader - World-Gen Version (Phase I.B)
// Uses EI pipeline constant buffer and reads instances from StructuredBuffer.
// Instance count is encoded in the ExecuteIndirect args (no explicit bound check needed
// since each thread group corresponds to exactly one instance).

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
// Instance Data
// ==========================================

struct MushroomInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

StructuredBuffer<MushroomInstanceData> g_MushroomInstances : register(t0);

// ==========================================
// Mesh Shader Output
// ==========================================

static const uint kGroupSize = 64;

// Stem: 2 hexagonal rings (6 verts each) = 12 verts, 12 triangles
static const uint kStemRingPoints = 6;
static const uint kStemVertices = kStemRingPoints * 2;  // 12
static const uint kStemTriangles = kStemRingPoints * 2; // 12

// Cap: outer ring (6 verts) + top vertex (1) = 7 verts, 6 triangles
static const uint kCapRingPoints = 6;
static const uint kCapVertices = kCapRingPoints + 1;  // 7
static const uint kCapTriangles = kCapRingPoints;     // 6

static const uint kNumVertices = kStemVertices + kCapVertices;    // 19
static const uint kNumTriangles = kStemTriangles + kCapTriangles; // 18

struct MushroomVertexOutput
{
    float4 Position : SV_POSITION;
    float3 WorldPosition : POSITION0;
    float3 Normal : NORMAL0;
    float3 Color : COLOR0;
};

// ==========================================
// Utility Functions
// ==========================================

uint Hash(uint seed)
{
    seed = (seed ^ 61u) ^ (seed >> 16u);
    seed *= 9u;
    seed = seed ^ (seed >> 4u);
    seed *= 0x27d4eb2du;
    seed = seed ^ (seed >> 15u);
    return seed;
}

float Random(uint seed)
{
    return Hash(seed) / float(0xFFFFFFFF);
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(kGroupSize, 1, 1)]
[OutputTopology("triangle")]
void MushroomWorldGenMS(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[kNumTriangles],
    out vertices MushroomVertexOutput verts[kNumVertices])
{
    // Each group = one mushroom instance (count already in indirect args)
    uint instanceIndex = gid;

    SetMeshOutputCounts(kNumVertices, kNumTriangles);

    // Load instance data
    MushroomInstanceData instance = g_MushroomInstances[instanceIndex];
    float3 basePosition = instance.Position.xyz;

    // Random properties based on position
    uint seed = Hash(asuint(basePosition.x) ^ asuint(basePosition.z));
    float stemHeight = 0.6 + Random(seed) * 0.5;           // 0.6 to 1.1
    float stemRadius = 0.08 + Random(seed ^ 1111u) * 0.04; // 0.08 to 0.12
    float capRadius = 0.3 + Random(seed ^ 2222u) * 0.2;    // 0.3 to 0.5
    float capHeight = 0.15 + Random(seed ^ 3333u) * 0.1;   // 0.15 to 0.25

    // Colors: brown stem, red/brown cap
    float3 stemColor;
    float3 capColor;
    uint colorType = (seed ^ 4444u) % 3;
    if (colorType == 0)
    {
        stemColor = float3(0.8, 0.7, 0.5);  // Light brown stem
        capColor = float3(0.7, 0.15, 0.05); // Red cap
    }
    else if (colorType == 1)
    {
        stemColor = float3(0.6, 0.5, 0.35); // Brown stem
        capColor = float3(0.5, 0.35, 0.2);  // Brown cap
    }
    else
    {
        stemColor = float3(0.9, 0.85, 0.7); // White stem
        capColor = float3(0.8, 0.6, 0.1);   // Yellow cap
    }

    // ==========================================
    // Generate stem vertices (hexagonal prism)
    // ==========================================
    if (gtid < kStemVertices)
    {
        uint ringIndex = gtid / kStemRingPoints;  // 0 = bottom, 1 = top
        uint vertIndex = gtid % kStemRingPoints;

        float angle = vertIndex * (2.0 * PI / kStemRingPoints);
        float y = ringIndex * stemHeight;
        float radius = stemRadius * (1.0 - ringIndex * 0.2);  // Slight taper

        float3 localPos = float3(cos(angle) * radius, y, sin(angle) * radius);
        float3 worldPos = basePosition + localPos;

        MushroomVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = normalize(float3(cos(angle), 0.0, sin(angle)));
        vert.Color = stemColor * (0.5 + 0.5 * ringIndex);  // Darker at bottom

        verts[gtid] = vert;
    }

    // ==========================================
    // Generate cap vertices (cone: outer ring + top)
    // ==========================================
    if (gtid >= kStemVertices && gtid < kNumVertices)
    {
        uint capVertIndex = gtid - kStemVertices;

        float3 localPos;
        float3 normal;

        if (capVertIndex < kCapRingPoints)
        {
            // Outer ring vertices
            float angle = capVertIndex * (2.0 * PI / kCapRingPoints);
            localPos = float3(cos(angle) * capRadius, stemHeight - 0.05, sin(angle) * capRadius);
            normal = normalize(float3(cos(angle), 0.3, sin(angle)));
        }
        else
        {
            // Top vertex
            localPos = float3(0.0, stemHeight + capHeight, 0.0);
            normal = float3(0.0, 1.0, 0.0);
        }

        float3 worldPos = basePosition + localPos;

        MushroomVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = normal;
        vert.Color = capColor;

        verts[gtid] = vert;
    }

    // ==========================================
    // Generate stem triangles
    // ==========================================
    if (gtid < kStemTriangles)
    {
        uint side = gtid / 2;
        uint triInSide = gtid % 2;

        uint bottomLeft = side;
        uint bottomRight = (side + 1) % kStemRingPoints;
        uint topLeft = side + kStemRingPoints;
        uint topRight = (side + 1) % kStemRingPoints + kStemRingPoints;

        if (triInSide == 0)
            tris[gtid] = uint3(bottomLeft, topLeft, bottomRight);
        else
            tris[gtid] = uint3(bottomRight, topLeft, topRight);
    }

    // ==========================================
    // Generate cap triangles (cone from ring to top)
    // ==========================================
    if (gtid >= kStemTriangles && gtid < kNumTriangles)
    {
        uint capTriIndex = gtid - kStemTriangles;

        uint topVertex = kStemVertices + kCapRingPoints;  // The top vertex
        uint ring1 = kStemVertices + capTriIndex;
        uint ring2 = kStemVertices + ((capTriIndex + 1) % kCapRingPoints);

        tris[gtid] = uint3(ring1, topVertex, ring2);
    }
}

// ==========================================
// Pixel Shader
// ==========================================

float4 MushroomWorldGenPS(MushroomVertexOutput input) : SV_Target0
{
    float3 lightDir = normalize(float3(0.5, 1.0, 0.3));
    float ndotl = max(0.3, dot(input.Normal, lightDir));

    return float4(input.Color * ndotl, 1.0);
}
