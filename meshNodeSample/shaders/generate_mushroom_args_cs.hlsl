// Mushroom Instance Generation Compute Shader
// Part of Milestone 1.C: Multiple Geometry Types

#include "computemeshcommon.h"

RWStructuredBuffer<MushroomInstanceData> g_MushroomInstances : register(u0);
RWStructuredBuffer<DispatchMeshArguments> g_IndirectArgs : register(u1);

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

[numthreads(64, 1, 1)]
void GenerateMushroomInstancesCS(uint3 dtid : SV_DispatchThreadID)
{
    uint instanceId = dtid.x;

    if (instanceId >= InstanceCount)
        return;

    MushroomInstanceData instance;

    // Grid layout offset from flowers
    uint gridSize = (uint)ceil(sqrt((float)InstanceCount));
    uint x = instanceId % gridSize;
    uint z = instanceId / gridSize;

    float spacing = 2.0;
    float gridOffset = (gridSize * spacing) * 0.5;

    // Place mushrooms offset from flowers (shifted in X)
    float3 basePos;
    basePos.x = (x * spacing) - gridOffset + 1.0;  // Offset by 1 unit from flowers
    basePos.y = 0.0;
    basePos.z = (z * spacing) - gridOffset + 15.0;

    // Small random offset
    uint seed = Hash(instanceId ^ 0xDEAD);
    float rx = (Random(seed) - 0.5) * 0.4;
    float rz = (Random(seed ^ 7777u) - 0.5) * 0.4;

    instance.Position = float4(basePos.x + rx, basePos.y, basePos.z + rz, 1.0);

    g_MushroomInstances[instanceId] = instance;
}

[numthreads(1, 1, 1)]
void GenerateMushroomIndirectArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    DispatchMeshArguments args;
    args.ThreadGroupCountX = InstanceCount;
    args.ThreadGroupCountY = 1;
    args.ThreadGroupCountZ = 1;

    g_IndirectArgs[0] = args;
}
