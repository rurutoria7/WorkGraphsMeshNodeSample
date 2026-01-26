// Flower Instance Generation Compute Shader
// Part of Milestone 1.B: Procedural Flower Rendering
//
// Generates flower patch positions and indirect dispatch arguments

#include "computemeshcommon.h"

// ==========================================
// Buffers
// ==========================================

RWStructuredBuffer<FlowerInstanceData> g_FlowerInstances : register(u0);
RWStructuredBuffer<DispatchMeshArguments> g_IndirectArgs : register(u1);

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
    return Hash(seed) / float(~0u);
}

uint CombineSeed(uint a, uint b)
{
    return a ^ Hash(b) + 0x9e3779b9 + (a << 6) + (a >> 2);
}

// ==========================================
// Generate Flower Instances
// ==========================================

[numthreads(64, 1, 1)]
void GenerateFlowerInstancesCS(uint3 dtid : SV_DispatchThreadID)
{
    uint instanceId = dtid.x;

    if (instanceId >= InstanceCount)
        return;

    FlowerInstanceData instance;

    // Generate a grid of flower patches
    uint gridSize = (uint)ceil(sqrt((float)InstanceCount));
    uint x = instanceId % gridSize;
    uint z = instanceId / gridSize;

    // Spacing between flower patches
    float spacing = 2.0;
    float gridOffset = (gridSize * spacing) * 0.5;

    // Base position
    float3 basePos;
    basePos.x = (x * spacing) - gridOffset;
    basePos.y = 0.0;
    basePos.z = (z * spacing) - gridOffset + 15.0;  // Offset forward for visibility

    // Add some randomness to positions
    uint seed = CombineSeed(instanceId, Time);
    float randomOffsetX = (Random(seed) - 0.5) * 0.5;
    float randomOffsetZ = (Random(CombineSeed(seed, 12345)) - 0.5) * 0.5;

    instance.Position = float4(basePos.x + randomOffsetX, basePos.y, basePos.z + randomOffsetZ, 1.0);

    // Store instance data
    g_FlowerInstances[instanceId] = instance;
}

// ==========================================
// Generate Indirect Arguments
// ==========================================

[numthreads(1, 1, 1)]
void GenerateFlowerIndirectArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    DispatchMeshArguments args;

    // One thread group per flower instance
    args.ThreadGroupCountX = InstanceCount;
    args.ThreadGroupCountY = 1;
    args.ThreadGroupCountZ = 1;

    g_IndirectArgs[0] = args;
}
