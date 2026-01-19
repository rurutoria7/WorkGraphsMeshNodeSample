// Cube Mesh Shader - ExecuteIndirect + Mesh Shader MVP
// Part of Milestone 1.A
//
// This is a standalone mesh shader (NOT a Work Graph node)
// Renders procedural cubes using ExecuteIndirect

#include "computemeshcommon.h"

// ==========================================
// Resources
// ==========================================

// Instance data buffer (contains transforms and colors for each cube)
StructuredBuffer<CubeInstanceData> g_InstanceData : register(t0);

// ==========================================
// Constants
// ==========================================

static const uint kNumVertices = 24;    // 6 faces * 4 vertices per face
static const uint kNumTriangles = 12;   // 6 faces * 2 triangles per face
static const uint kGroupSize = 32;

// Cube vertex positions (unit cube centered at origin)
// Each face has 4 vertices for proper normals
static const float3 kCubePositions[24] = {
    // Front face (z = +0.5)
    float3(-0.5, -0.5,  0.5),
    float3( 0.5, -0.5,  0.5),
    float3( 0.5,  0.5,  0.5),
    float3(-0.5,  0.5,  0.5),
    // Back face (z = -0.5)
    float3( 0.5, -0.5, -0.5),
    float3(-0.5, -0.5, -0.5),
    float3(-0.5,  0.5, -0.5),
    float3( 0.5,  0.5, -0.5),
    // Top face (y = +0.5)
    float3(-0.5,  0.5,  0.5),
    float3( 0.5,  0.5,  0.5),
    float3( 0.5,  0.5, -0.5),
    float3(-0.5,  0.5, -0.5),
    // Bottom face (y = -0.5)
    float3(-0.5, -0.5, -0.5),
    float3( 0.5, -0.5, -0.5),
    float3( 0.5, -0.5,  0.5),
    float3(-0.5, -0.5,  0.5),
    // Right face (x = +0.5)
    float3( 0.5, -0.5,  0.5),
    float3( 0.5, -0.5, -0.5),
    float3( 0.5,  0.5, -0.5),
    float3( 0.5,  0.5,  0.5),
    // Left face (x = -0.5)
    float3(-0.5, -0.5, -0.5),
    float3(-0.5, -0.5,  0.5),
    float3(-0.5,  0.5,  0.5),
    float3(-0.5,  0.5, -0.5)
};

// Cube normals (one per face, repeated for each vertex of that face)
static const float3 kCubeNormals[24] = {
    // Front face
    float3(0, 0, 1), float3(0, 0, 1), float3(0, 0, 1), float3(0, 0, 1),
    // Back face
    float3(0, 0, -1), float3(0, 0, -1), float3(0, 0, -1), float3(0, 0, -1),
    // Top face
    float3(0, 1, 0), float3(0, 1, 0), float3(0, 1, 0), float3(0, 1, 0),
    // Bottom face
    float3(0, -1, 0), float3(0, -1, 0), float3(0, -1, 0), float3(0, -1, 0),
    // Right face
    float3(1, 0, 0), float3(1, 0, 0), float3(1, 0, 0), float3(1, 0, 0),
    // Left face
    float3(-1, 0, 0), float3(-1, 0, 0), float3(-1, 0, 0), float3(-1, 0, 0)
};

// Triangle indices (2 triangles per face, 6 faces)
static const uint3 kCubeIndices[12] = {
    // Front face
    uint3(0, 1, 2), uint3(0, 2, 3),
    // Back face
    uint3(4, 5, 6), uint3(4, 6, 7),
    // Top face
    uint3(8, 9, 10), uint3(8, 10, 11),
    // Bottom face
    uint3(12, 13, 14), uint3(12, 14, 15),
    // Right face
    uint3(16, 17, 18), uint3(16, 18, 19),
    // Left face
    uint3(20, 21, 22), uint3(20, 22, 23)
};

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(kGroupSize, 1, 1)]
[OutputTopology("triangle")]
void CubeMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[kNumTriangles],
    out vertices CubeVertexOutput verts[kNumVertices])
{
    // Each group renders one cube instance
    uint instanceIndex = gid;

    // Determine output counts based on bounds check
    // SetMeshOutputCounts can only be called once per shader invocation
    uint vertexCount = (instanceIndex < InstanceCount) ? kNumVertices : 0;
    uint triangleCount = (instanceIndex < InstanceCount) ? kNumTriangles : 0;
    SetMeshOutputCounts(vertexCount, triangleCount);

    // Early exit if this instance is out of bounds
    if (instanceIndex >= InstanceCount)
    {
        return;
    }

    // Load instance data
    CubeInstanceData instance = g_InstanceData[instanceIndex];
    float3 position = instance.Position.xyz;
    float scale = instance.Position.w;
    float3 color = instance.Color.rgb;

    // Output vertices (multiple threads work together)
    // With 32 threads and 24 vertices, some threads output 1 vertex, some output 0
    if (gtid < kNumVertices)
    {
        float3 localPos = kCubePositions[gtid] * scale;
        float3 worldPos = localPos + position;

        CubeVertexOutput vert;
        vert.WorldPosition = worldPos;
        vert.Position = mul(ViewProjection, float4(worldPos, 1.0));
        vert.Normal = kCubeNormals[gtid];
        vert.Color = color;

        // Compute motion vector (for now, assume static objects)
        float4 prevClipPos = mul(PreviousViewProjection, float4(worldPos, 1.0));
        vert.MotionVector = (prevClipPos.xy / prevClipPos.w) - (vert.Position.xy / vert.Position.w);

        verts[gtid] = vert;
    }

    // Output indices (12 triangles, first 12 threads handle this)
    if (gtid < kNumTriangles)
    {
        tris[gtid] = kCubeIndices[gtid];
    }
}

// ==========================================
// Pixel Shader
// ==========================================

float4 CubePixelShader(CubeVertexOutput input) : SV_Target0
{
    // Simple diffuse lighting for visualization
    float3 lightDir = normalize(float3(0.5, 1.0, 0.3));
    float ndotl = max(0.3, dot(input.Normal, lightDir));

    return float4(input.Color * ndotl, 1.0);
}
