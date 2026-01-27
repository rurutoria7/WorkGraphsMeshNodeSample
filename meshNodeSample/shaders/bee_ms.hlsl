// Bee Mesh Shader - Non-Work Graph Version
// Part of Milestone 1.D: Bee Geometry
//
// Simplified bee: body (11 vertices, 10 triangles) with wing animation
// Based on the original beemeshshader.hlsl static vertex/index buffers

#include "computemeshcommon.h"

#define PI 3.14159265359

static const uint kGroupSize = 64;

// Bee geometry: 11 vertices, 10 triangles (from original)
static const uint kNumVertices = 11;
static const uint kNumTriangles = 10;

// Static "vertex buffer" for bee body (from original beemeshshader.hlsl)
static const float3 beePositions[kNumVertices] = {
    float3(0.84, 0.0, -0.0),       // 0: front body
    float3(-1.0, 0.0, -0.0),       // 1: rear body
    float3(-0.083, 0.722, -0.682), // 2: top-left body
    float3(-0.083, 0.722, 0.682),  // 3: top-right body
    float3(1.063, 0.361, -0.275),  // 4: front-left
    float3(1.063, 0.361, 0.275),   // 5: front-right
    float3(0.353, 0.6, 0.0),       // 6: wing base
    float3(-0.283, 1.283, 1.415),  // 7: right wing inner
    float3(0.753, 1.228, 1.865),   // 8: right wing outer
    float3(-0.283, 1.283, -1.415), // 9: left wing inner
    float3(0.753, 1.228, -1.865),  // 10: left wing outer
};

// Static vertex colors (yellow/black body, white wings)
static const float3 beeColors[kNumVertices] = {
    float3(0.72, 0.56, 0.032),  // 0: yellow
    float3(0, 0, 0),            // 1: black
    float3(0.72, 0.56, 0.032),  // 2: yellow
    float3(0.72, 0.56, 0.032),  // 3: yellow
    float3(0, 0, 0),            // 4: black
    float3(0, 0, 0),            // 5: black
    float3(0.85, 0.85, 0.85),   // 6: wing base (white)
    float3(0.85, 0.85, 0.85),   // 7: wing (white)
    float3(0.85, 0.85, 0.85),   // 8: wing (white)
    float3(0.85, 0.85, 0.85),   // 9: wing (white)
    float3(0.85, 0.85, 0.85),   // 10: wing (white)
};

// Static "index buffer" for bee (from original)
static const uint3 beeTriangles[kNumTriangles] = {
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
// Instance Data Buffer
// ==========================================

StructuredBuffer<BeeInstanceData> g_BeeInstances : register(t0);

// ==========================================
// Vertex Output Structure
// ==========================================

struct BeeVertexOutput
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

// Simple 2D rotation
float2 Rotate2D(float2 p, float angle)
{
    float c = cos(angle);
    float s = sin(angle);
    return float2(p.x * c - p.y * s, p.x * s + p.y * c);
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(kGroupSize, 1, 1)]
[OutputTopology("triangle")]
void BeeMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[kNumTriangles],
    out vertices BeeVertexOutput verts[kNumVertices])
{
    uint instanceIndex = gid;

    uint vertexCount = (instanceIndex < InstanceCount) ? kNumVertices : 0;
    uint triangleCount = (instanceIndex < InstanceCount) ? kNumTriangles : 0;
    SetMeshOutputCounts(vertexCount, triangleCount);

    if (instanceIndex >= InstanceCount)
    {
        return;
    }

    // Load instance data
    BeeInstanceData instance = g_BeeInstances[instanceIndex];
    float3 basePosition = instance.Position.xyz;

    // Random properties per bee
    uint seed = Hash(asuint(basePosition.x) ^ asuint(basePosition.z));
    float scale = 0.15 + Random(seed) * 0.1;  // 0.15 to 0.25

    // Simple bobbing motion using Time
    float timeOffset = Random(seed ^ 5555u) * 6283.0;  // Random phase
    float bobFreq = 0.002 + Random(seed ^ 6666u) * 0.001;
    float bobY = sin((float)Time * bobFreq + timeOffset) * 0.3;
    float bobX = cos((float)Time * bobFreq * 0.7 + timeOffset) * 0.2;
    float bobZ = sin((float)Time * bobFreq * 0.5 + timeOffset + 1.5) * 0.2;

    float3 animOffset = float3(bobX, bobY, bobZ);

    // Wing animation angle
    float wingPhase = -0.15 + 0.4 * cos(2.0 * PI * frac((float)Time * 0.005 + Random(seed ^ 7777u)));

    // Compute facing direction from movement (simplified)
    float facingAngle = (float)Time * bobFreq * 0.7 + timeOffset + PI * 0.5;
    float2 forward = float2(cos(facingAngle), sin(facingAngle));

    // ==========================================
    // Generate vertices
    // ==========================================
    if (gtid < kNumVertices)
    {
        float3 localPos = beePositions[gtid] * scale;

        // Animate wing vertices (indices 7, 8, 9, 10)
        if (gtid >= 7)
        {
            // Wing base point (vertex 6, scaled)
            float3 wingBase = beePositions[6] * scale;

            // Rotate wings around wing base in YZ plane
            float wingAngle = sign(localPos.z) * wingPhase;
            float2 yz = localPos.yz - wingBase.yz;
            float2 rotYZ = Rotate2D(yz, wingAngle);
            localPos.y = wingBase.y + rotYZ.x;
            localPos.z = wingBase.z + rotYZ.y;
        }

        // Rotate bee to face movement direction (XZ plane)
        float2 rotXZ = float2(
            localPos.x * forward.x - localPos.z * forward.y,
            localPos.x * forward.y + localPos.z * forward.x);
        localPos.x = rotXZ.x;
        localPos.z = rotXZ.y;

        float3 worldPos = basePosition + animOffset + localPos;

        // Compute a simple normal from the vertex position relative to body center
        float3 bodyCenter = basePosition + animOffset;
        float3 normal = normalize(worldPos - bodyCenter);
        // For wing vertices, use an upward normal
        if (gtid >= 6)
        {
            normal = float3(0.0, 1.0, 0.0);
        }

        BeeVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = normal;
        vert.Color = beeColors[gtid];

        verts[gtid] = vert;
    }

    // ==========================================
    // Generate triangles
    // ==========================================
    if (gtid < kNumTriangles)
    {
        tris[gtid] = beeTriangles[gtid];
    }
}

// ==========================================
// Pixel Shader
// ==========================================

float4 BeePixelShader(BeeVertexOutput input) : SV_Target0
{
    float3 lightDir = normalize(float3(0.5, 1.0, 0.3));
    float ndotl = max(0.3, dot(input.Normal, lightDir));

    return float4(input.Color * ndotl, 1.0);
}
