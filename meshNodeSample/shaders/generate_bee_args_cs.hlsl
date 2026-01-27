// Bee Instance Generation Compute Shader
// Part of Milestone 1.D: Bee Geometry

#include "computemeshcommon.h"

RWStructuredBuffer<BeeInstanceData> g_BeeInstances : register(u0);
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
void GenerateBeeInstancesCS(uint3 dtid : SV_DispatchThreadID)
{
    uint instanceId = dtid.x;

    if (instanceId >= InstanceCount)
        return;

    BeeInstanceData instance;

    // Grid layout offset from other geometry
    uint gridSize = (uint)ceil(sqrt((float)InstanceCount));
    uint x = instanceId % gridSize;
    uint z = instanceId / gridSize;

    float spacing = 2.5;
    float gridOffset = (gridSize * spacing) * 0.5;

    // Place bees above the ground, offset from flowers/mushrooms
    float3 basePos;
    basePos.x = (x * spacing) - gridOffset;
    basePos.y = 1.5 + Random(Hash(instanceId ^ 0xBEE)) * 1.5;  // 1.5 to 3.0 height
    basePos.z = (z * spacing) - gridOffset + 30.0;  // Further offset in Z

    // Random offset
    uint seed = Hash(instanceId ^ 0xBEEF);
    float rx = (Random(seed) - 0.5) * 1.0;
    float rz = (Random(seed ^ 9999u) - 0.5) * 1.0;

    instance.Position = float4(basePos.x + rx, basePos.y, basePos.z + rz, 1.0);

    g_BeeInstances[instanceId] = instance;
}

[numthreads(1, 1, 1)]
void GenerateBeeIndirectArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    DispatchMeshArguments args;
    args.ThreadGroupCountX = InstanceCount;
    args.ThreadGroupCountY = 1;
    args.ThreadGroupCountZ = 1;

    g_IndirectArgs[0] = args;
}
