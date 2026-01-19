// Generate Cube Arguments - Compute Shader
// Part of Milestone 1.A: ExecuteIndirect + Mesh Shader MVP
//
// This compute shader:
// 1. Generates instance data for cubes
// 2. Fills the indirect arguments buffer for ExecuteIndirect

#include "computemeshcommon.h"

// ==========================================
// Resources
// ==========================================

// Output: Instance data buffer
RWStructuredBuffer<CubeInstanceData> g_InstanceData : register(u0);

// Output: Indirect arguments buffer
RWStructuredBuffer<DispatchMeshArguments> g_IndirectArgs : register(u1);

// ==========================================
// Compute Shader - Generate Instances
// ==========================================

[numthreads(64, 1, 1)]
void GenerateCubeInstancesCS(uint3 dtid : SV_DispatchThreadID)
{
    uint instanceIndex = dtid.x;

    // For MVP: generate a simple grid of cubes
    // This will be replaced with more complex generation logic later

    if (instanceIndex >= InstanceCount)
        return;

    // Create a grid of cubes
    uint gridSize = (uint)ceil(sqrt((float)InstanceCount));
    uint x = instanceIndex % gridSize;
    uint z = instanceIndex / gridSize;

    float spacing = 3.0;  // Space between cubes
    float gridOffset = (gridSize - 1) * spacing * 0.5;

    CubeInstanceData instance;

    // Position cubes in a fixed grid in world space (not relative to camera)
    // This makes them visible and stationary
    instance.Position.x = (x * spacing) - gridOffset;
    instance.Position.y = 0.0;  // At ground level
    instance.Position.z = (z * spacing) - gridOffset + 20.0;  // 20 units in front of origin
    instance.Position.w = 1.0;  // Scale

    // Generate a color based on position (simple gradient)
    float t = (float)instanceIndex / (float)max(1, InstanceCount - 1);
    instance.Color.r = 0.3 + 0.7 * frac(t * 3.0);
    instance.Color.g = 0.3 + 0.7 * frac(t * 5.0 + 0.33);
    instance.Color.b = 0.3 + 0.7 * frac(t * 7.0 + 0.66);
    instance.Color.a = 1.0;

    g_InstanceData[instanceIndex] = instance;
}

// ==========================================
// Compute Shader - Generate Indirect Args
// ==========================================

[numthreads(1, 1, 1)]
void GenerateIndirectArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    // Each mesh shader group renders one cube instance
    // So ThreadGroupCountX = number of instances
    DispatchMeshArguments args;
    args.ThreadGroupCountX = InstanceCount;
    args.ThreadGroupCountY = 1;
    args.ThreadGroupCountZ = 1;

    g_IndirectArgs[0] = args;
}
