// Flower Mesh Shader - Non-Work Graph Version
// Part of Milestone 1.B: Procedural Flower Rendering
//
// Simplified version - renders one flower per thread group

#include "computemeshcommon.h"

// ==========================================
// Constants
// ==========================================

#define PI 3.14159265359

static const uint kGroupSize = 64;

// Simple flower geometry: stem (triangular prism) + head (cone)
// Stem: 6 vertices, 6 triangles (2 triangles per side)
// Head: 7 vertices (center + 6 petals), 6 triangles
static const uint kStemVertices = 6;
static const uint kStemTriangles = 6;
static const uint kHeadVertices = 7;
static const uint kHeadTriangles = 6;

static const uint kNumVertices = kStemVertices + kHeadVertices;   // 13
static const uint kNumTriangles = kStemTriangles + kHeadTriangles; // 12

// Stem color (greenish)
static const float3 kStemColor = float3(0.3, 0.6, 0.2);

// ==========================================
// Instance Data Buffer
// ==========================================

StructuredBuffer<FlowerInstanceData> g_FlowerInstances : register(t0);

// ==========================================
// Vertex Output Structure
// ==========================================

struct FlowerVertexOutput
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
void FlowerMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[kNumTriangles],
    out vertices FlowerVertexOutput verts[kNumVertices])
{
    // Each group renders one flower instance
    uint instanceIndex = gid;

    // Determine output counts based on bounds check
    uint vertexCount = (instanceIndex < InstanceCount) ? kNumVertices : 0;
    uint triangleCount = (instanceIndex < InstanceCount) ? kNumTriangles : 0;
    SetMeshOutputCounts(vertexCount, triangleCount);

    // Early exit if this instance is out of bounds
    if (instanceIndex >= InstanceCount)
    {
        return;
    }

    // Load instance data
    FlowerInstanceData instance = g_FlowerInstances[instanceIndex];
    float3 basePosition = instance.Position.xyz;

    // Generate random properties based on position
    // Scale up significantly for visibility
    uint seed = Hash(asuint(basePosition.x) ^ asuint(basePosition.z));
    float flowerHeight = 1.5 + Random(seed) * 1.0;  // 1.5 to 2.5
    float stemRadius = 0.1 + Random(seed ^ 12345u) * 0.05;  // 0.1 to 0.15
    float headRadius = 0.4 + Random(seed ^ 67890u) * 0.2;   // 0.4 to 0.6

    // Flower head color (random warm colors)
    uint colorSeed = seed ^ 11111u;
    float3 headColor;
    uint colorType = colorSeed % 5;
    if (colorType == 0) headColor = float3(1.0, 0.3, 0.3);      // Red
    else if (colorType == 1) headColor = float3(1.0, 0.8, 0.2); // Yellow
    else if (colorType == 2) headColor = float3(1.0, 0.5, 0.8); // Pink
    else if (colorType == 3) headColor = float3(0.8, 0.5, 1.0); // Purple
    else headColor = float3(1.0, 1.0, 0.9);                     // White

    // Generate stem vertices (triangular prism)
    // Bottom ring (3 vertices) at y=0, top ring (3 vertices) at y=height
    if (gtid < kStemVertices)
    {
        uint ringIndex = gtid / 3;  // 0 = bottom, 1 = top
        uint vertIndex = gtid % 3;

        float angle = vertIndex * (2.0 * PI / 3.0);
        float y = ringIndex * flowerHeight;
        float radius = stemRadius * (1.0 - ringIndex * 0.3);  // Taper slightly

        float3 localPos = float3(cos(angle) * radius, y, sin(angle) * radius);
        float3 worldPos = basePosition + localPos;

        FlowerVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = normalize(float3(cos(angle), 0.0, sin(angle)));
        vert.Color = kStemColor;

        verts[gtid] = vert;
    }

    // Generate head vertices (center + 6 petal tips)
    if (gtid >= kStemVertices && gtid < kNumVertices)
    {
        uint headVertIndex = gtid - kStemVertices;

        float3 localPos;
        float3 normal;

        if (headVertIndex == 0)
        {
            // Center vertex
            localPos = float3(0.0, flowerHeight, 0.0);
            normal = float3(0.0, 1.0, 0.0);
        }
        else
        {
            // Petal tip vertices (6 around the center)
            uint petalIndex = headVertIndex - 1;
            float angle = petalIndex * (2.0 * PI / 6.0);
            localPos = float3(cos(angle) * headRadius, flowerHeight - 0.1, sin(angle) * headRadius);
            normal = normalize(float3(cos(angle), 0.5, sin(angle)));
        }

        float3 worldPos = basePosition + localPos;

        FlowerVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = normal;
        vert.Color = headColor;

        verts[gtid] = vert;
    }

    // Generate stem triangles (first 6 triangles)
    if (gtid < kStemTriangles)
    {
        // Two triangles per side of the triangular prism
        uint side = gtid / 2;
        uint triInSide = gtid % 2;

        uint bottomLeft = side;
        uint bottomRight = (side + 1) % 3;
        uint topLeft = side + 3;
        uint topRight = (side + 1) % 3 + 3;

        if (triInSide == 0)
        {
            tris[gtid] = uint3(bottomLeft, topLeft, bottomRight);
        }
        else
        {
            tris[gtid] = uint3(bottomRight, topLeft, topRight);
        }
    }

    // Generate head triangles (6 triangles forming a cone)
    if (gtid >= kStemTriangles && gtid < kNumTriangles)
    {
        uint headTriIndex = gtid - kStemTriangles;

        // Each triangle connects center to two adjacent petal tips
        uint centerVertex = kStemVertices;  // Index 6
        uint petal1 = kStemVertices + 1 + headTriIndex;
        uint petal2 = kStemVertices + 1 + ((headTriIndex + 1) % 6);

        tris[gtid] = uint3(centerVertex, petal1, petal2);
    }
}

// ==========================================
// Pixel Shader
// ==========================================

float4 FlowerPixelShader(FlowerVertexOutput input) : SV_Target0
{
    // Simple diffuse lighting
    float3 lightDir = normalize(float3(0.5, 1.0, 0.3));
    float ndotl = max(0.3, dot(input.Normal, lightDir));

    return float4(input.Color * ndotl, 1.0);
}
