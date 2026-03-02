// Tree World-Gen Mesh Shader (Phase 5)
// Ported from tree.hlsl (Work Graph GenerateOakTree/GeneratePineTree nodes)
//
// Uses Amplification Shader to handle >65535 spline instances.
// AS dispatches batches of TREE_SPLINE_AS_BATCH_SIZE MS groups.
// Each MS group renders one tree spline instance via spline_common.hlsli.

#include "ei_common.hlsl"
#include "spline_common.hlsli"

// Instance buffer (SRV for mesh shader)
StructuredBuffer<TreeSplineInstanceData> g_Instances : register(t0);

// Counter buffer (SRV for amplification shader to read total count)
ByteAddressBuffer g_CountersSRV : register(t1);

// G-Buffer output
struct DeferredPixelShaderOutput
{
    float4 baseColor : SV_Target0;
    float4 normal : SV_Target1;
    float2 motion : SV_Target2;
};

// ==========================================
// Amplification Shader payload
// ==========================================

struct TreeSplinePayload
{
    uint baseIndex;
};

// ==========================================
// Oak Tree control point generation
// Ported from tree.hlsl GenerateOakTree
// ==========================================

SplineData GenerateOakTrunk(in float2 basePositionXZ)
{
    SplineData spline;

    const float3 basePosition = GetTerrainPosition(basePositionXZ);
    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float  rotationAngle = Random(seed, 78923) * 2 * PI;
    const float3 forward       = float3(sin(rotationAngle), 0, cos(rotationAngle));
    const float3 up            = lerp(float3(0, 1, 0), GetTerrainNormal(basePositionXZ), 0.1);
    const float3 side          = normalize(cross(forward, up));

    const float upScale   = lerp(0.5, 1.2, Random(seed, 546));
    const float sideScale = lerp(0.6, 1.0, Random(seed, 9487));

    spline.color             = float3(0.18, 0.12, 0.10) * 6;
    spline.rotationOffset    = 0;
    spline.windStrength      = float2(0, 0);
    spline.controlPointCount = 5;

    spline.controlPointPositions[0]       = basePosition - up;
    spline.controlPointVertexCounts[0]    = 5;
    spline.controlPointRadii[0]           = float2(0.5 * sideScale, 0.5 * sideScale);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    spline.controlPointPositions[1]       = basePosition + 2 * upScale * up;
    spline.controlPointVertexCounts[1]    = 4;
    spline.controlPointRadii[1]           = float2(0.35 * sideScale, 0.35 * sideScale);
    spline.controlPointNoiseAmplitudes[1] = 0.5;

    spline.controlPointPositions[2]       = basePosition + 4 * upScale * up + 1 * sideScale * forward;
    spline.controlPointVertexCounts[2]    = 3;
    spline.controlPointRadii[2]           = float2(0.25 * sideScale, 0.25 * sideScale);
    spline.controlPointNoiseAmplitudes[2] = 0.0;

    spline.controlPointPositions[3]       = basePosition + 4.5 * upScale * up + 1.5 * sideScale * forward + 0.5 * sideScale * side;
    spline.controlPointVertexCounts[3]    = 2;
    spline.controlPointRadii[3]           = float2(0.3 * sideScale, 0.3 * sideScale);
    spline.controlPointNoiseAmplitudes[3] = 0.0;

    spline.controlPointPositions[4]       = basePosition + 5.5 * upScale * up + 2 * sideScale * forward + 1 * sideScale * side;
    spline.controlPointVertexCounts[4]    = 1;
    spline.controlPointRadii[4]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[4] = 0.0;

    return spline;
}

SplineData GenerateOakBranch(in float2 basePositionXZ)
{
    SplineData spline;

    const float3 basePosition = GetTerrainPosition(basePositionXZ);
    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float  rotationAngle = Random(seed, 78923) * 2 * PI;
    const float3 forward       = float3(sin(rotationAngle), 0, cos(rotationAngle));
    const float3 up            = lerp(float3(0, 1, 0), GetTerrainNormal(basePositionXZ), 0.1);

    const float upScale   = lerp(0.5, 1.2, Random(seed, 546));
    const float sideScale = lerp(0.6, 1.0, Random(seed, 9487));

    spline.color             = float3(0.18, 0.12, 0.10) * 6;
    spline.rotationOffset    = 0;
    spline.windStrength      = float2(0, 0);
    spline.controlPointCount = 3;

    spline.controlPointPositions[0]       = basePosition + 3 * upScale * up + 0.5 * sideScale * forward;
    spline.controlPointVertexCounts[0]    = 4;
    spline.controlPointRadii[0]           = float2(0.25 * sideScale, 0.25 * sideScale);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    spline.controlPointPositions[1]       = basePosition + 4 * upScale * up - 0.5 * sideScale * forward;
    spline.controlPointVertexCounts[1]    = 3;
    spline.controlPointRadii[1]           = float2(0.2 * sideScale, 0.2 * sideScale);
    spline.controlPointNoiseAmplitudes[1] = 0.25;

    spline.controlPointPositions[2]       = basePosition + 5 * upScale * up - 1 * sideScale * forward;
    spline.controlPointVertexCounts[2]    = 1;
    spline.controlPointRadii[2]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[2] = 0.0;

    return spline;
}

SplineData GenerateOakLeaves(in float2 basePositionXZ)
{
    SplineData spline;

    const float3 basePosition = GetTerrainPosition(basePositionXZ);
    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float  rotationAngle = Random(seed, 78923) * 2 * PI;
    const float3 forward       = float3(sin(rotationAngle), 0, cos(rotationAngle));
    const float3 up            = lerp(float3(0, 1, 0), GetTerrainNormal(basePositionXZ), 0.1);
    const float3 side          = normalize(cross(forward, up));

    const float upScale   = lerp(0.5, 1.2, Random(seed, 546));
    const float sideScale = lerp(0.6, 1.0, Random(seed, 9487));

    spline.color             = float3(0.3, 0.3, 0.0) * lerp(0.7, 1.3, Random(seed, 1456));
    spline.rotationOffset    = rotationAngle;
    spline.windStrength      = float2(0.125, 0.5);
    spline.controlPointCount = 4;

    spline.controlPointPositions[0]       = basePosition + 4 * upScale * up + 0.5 * sideScale * forward;
    spline.controlPointVertexCounts[0]    = 1;
    spline.controlPointRadii[0]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    spline.controlPointPositions[1]       = basePosition + 5 * upScale * up + 0.5 * sideScale * forward;
    spline.controlPointVertexCounts[1]    = round(lerp(5, 7, Random(seed, 2156)));
    spline.controlPointRadii[1]           = float2(2.5, 4) * sideScale;
    spline.controlPointNoiseAmplitudes[1] = 0.7 * upScale;

    spline.controlPointPositions[2]       = basePosition + 6.5 * upScale * up + 0.5 * sideScale * forward;
    spline.controlPointVertexCounts[2]    = round(lerp(3, 5, Random(seed, 458)));
    spline.controlPointRadii[2]           = float2(3.5 * sideScale, 3.5 * sideScale);
    spline.controlPointNoiseAmplitudes[2] = 0.7 * upScale;

    spline.controlPointPositions[3]       = basePosition + 8.5 * upScale * up + 0.5 * sideScale * forward + 0.5 * sideScale * side;
    spline.controlPointVertexCounts[3]    = 1;
    spline.controlPointRadii[3]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[3] = 0.0;

    return spline;
}

// ==========================================
// Pine Tree control point generation
// Ported from tree.hlsl GeneratePineTree
// ==========================================

SplineData GeneratePineTrunk(in float2 basePositionXZ)
{
    SplineData spline;

    const float3 basePosition   = GetTerrainPosition(basePositionXZ);
    const float3 terrainNormal  = GetTerrainNormal(basePositionXZ);
    const float3 basePositionUp = lerp(float3(0, 1, 0), terrainNormal, 0.1);

    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float stemTerrainFactor = 1.f + (1.f - smoothstep(0.6, 1.0, terrainNormal.y)) * 0.5;

    const float rotationAngle = Random(seed, 14658) * 2 * PI;
    const float stemHeight    = 1 + Random(seed, 2384) * 2 * stemTerrainFactor;

    spline.color             = float3(1.08, 0.72, 0.6);
    spline.rotationOffset    = rotationAngle;
    spline.windStrength      = float2(0.125, 0);
    spline.controlPointCount = 2;

    spline.controlPointPositions[0]       = basePosition - basePositionUp * 4.f;
    spline.controlPointVertexCounts[0]    = 5;
    spline.controlPointRadii[0]           = float2(0.4, 0.4);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    spline.controlPointPositions[1]       = basePosition + float3(0, stemHeight + 0.5, 0);
    spline.controlPointVertexCounts[1]    = 4;
    spline.controlPointRadii[1]           = float2(0.3, 0.3);
    spline.controlPointNoiseAmplitudes[1] = 0;

    return spline;
}

SplineData GeneratePineLeaves(in float2 basePositionXZ)
{
    SplineData spline;

    const float3 basePosition   = GetTerrainPosition(basePositionXZ);
    const float3 terrainNormal  = GetTerrainNormal(basePositionXZ);

    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float stemTerrainFactor = 1.f + (1.f - smoothstep(0.6, 1.0, terrainNormal.y)) * 0.5;

    const float rotationAngle    = Random(seed, 14658) * 2 * PI;
    const float stemHeight       = 1 + Random(seed, 2384) * 2 * stemTerrainFactor;
    const float leafRadiusScale  = 1.5 + Random(seed, 3827);
    const float leafSectionScale = 1.5 + Random(seed, 78934) * 2 * stemTerrainFactor;

    const float  green      = saturate(PerlinNoise2D(0.05 * basePositionXZ));
    const float  brightness = PerlinNoise2D(0.4 * basePositionXZ + float2(498, 345));
    const float3 color      = float3(0.24, 0.25 + green * 0.15, 0.0) * (1.0 + brightness * 0.4);

    spline.color             = color;
    spline.rotationOffset    = rotationAngle;
    spline.windStrength      = float2(0.125, 0.5);
    spline.controlPointCount = 7;

    const float ringHeight0 = stemHeight;
    spline.controlPointPositions[0]       = basePosition + float3(0, ringHeight0, 0);
    spline.controlPointVertexCounts[0]    = 1;
    spline.controlPointRadii[0]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    spline.controlPointPositions[1]       = basePosition + float3(0, ringHeight0 + 0.5, 0);
    spline.controlPointVertexCounts[1]    = 7;
    spline.controlPointRadii[1]           = float2(leafRadiusScale, leafRadiusScale);
    spline.controlPointNoiseAmplitudes[1] = 0.2;

    const float ringHeight1 = stemHeight + 1 * leafSectionScale;
    spline.controlPointPositions[2]       = basePosition + float3(0, ringHeight1, 0);
    spline.controlPointVertexCounts[2]    = 7;
    spline.controlPointRadii[2]           = float2(leafRadiusScale * 0.3, leafRadiusScale * 0.3);
    spline.controlPointNoiseAmplitudes[2] = 0.1;

    spline.controlPointPositions[3]       = basePosition + float3(0, ringHeight1 + 0.5, 0);
    spline.controlPointVertexCounts[3]    = 7;
    spline.controlPointRadii[3]           = float2(leafRadiusScale * 0.8, leafRadiusScale * 0.8);
    spline.controlPointNoiseAmplitudes[3] = 0.2;

    const float ringHeight2 = stemHeight + 2 * leafSectionScale;
    spline.controlPointPositions[4]       = basePosition + float3(0, ringHeight2, 0);
    spline.controlPointVertexCounts[4]    = 7;
    spline.controlPointRadii[4]           = float2(leafRadiusScale * 0.3, leafRadiusScale * 0.3);
    spline.controlPointNoiseAmplitudes[4] = 0.1;

    spline.controlPointPositions[5]       = basePosition + float3(0, ringHeight2 + 0.5, 0);
    spline.controlPointVertexCounts[5]    = 7;
    spline.controlPointRadii[5]           = float2(leafRadiusScale * 0.6, leafRadiusScale * 0.6);
    spline.controlPointNoiseAmplitudes[5] = 0.2;

    const float ringHeight3 = stemHeight + 3 * leafSectionScale;
    spline.controlPointPositions[6]       = basePosition + float3(0, ringHeight3, 0);
    spline.controlPointVertexCounts[6]    = 1;
    spline.controlPointRadii[6]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[6] = 0.0;

    return spline;
}

// ==========================================
// Amplification Shader
// ==========================================

[NumThreads(1, 1, 1)]
void TreeWorldGenAS(uint gid : SV_GroupID)
{
    TreeSplinePayload payload = (TreeSplinePayload)0;

    uint totalCount = min(g_CountersSRV.Load(COUNTER_TREE_SPLINE * 4), MAX_WORLDGEN_TREE_SPLINE_INSTANCES);

    payload.baseIndex = gid * TREE_SPLINE_AS_BATCH_SIZE;

    uint remaining = (totalCount > payload.baseIndex) ? (totalCount - payload.baseIndex) : 0;
    uint batchCount = min(remaining, (uint)TREE_SPLINE_AS_BATCH_SIZE);

    DispatchMesh(batchCount, 1, 1, payload);
}

// ==========================================
// Mesh Shader Entry Point
// ==========================================

[NumThreads(splineGroupSize, 1, 1)]
[OutputTopology("triangle")]
void TreeWorldGenMS(
    uint gid      : SV_GroupID,
    uint threadId : SV_GroupThreadID,
    in payload TreeSplinePayload p,
    out indices uint3              tris[numOutputTrianglesLimit],
    out vertices SplineVertexOutput verts[numOutputVerticesLimit])
{
    uint instanceIdx = p.baseIndex + gid;
    TreeSplineInstanceData inst = g_Instances[instanceIdx];

    // Generate spline based on tree type and spline index
    SplineData spline;
    if (inst.TreeType == 0)
    {
        // Oak: 3 splines (trunk=0, branch=1, leaves=2)
        if (inst.SplineIndex == 0)
            spline = GenerateOakTrunk(inst.Position);
        else if (inst.SplineIndex == 1)
            spline = GenerateOakBranch(inst.Position);
        else
            spline = GenerateOakLeaves(inst.Position);
    }
    else
    {
        // Pine: 2 splines (trunk=0, leaves=1)
        if (inst.SplineIndex == 0)
            spline = GeneratePineTrunk(inst.Position);
        else
            spline = GeneratePineLeaves(inst.Position);
    }

    uint vertCount, primCount;
    RenderSpline(spline, threadId, vertCount, primCount, verts, tris);
}

// ==========================================
// Pixel Shader
// ==========================================

DeferredPixelShaderOutput TreeWorldGenPS(SplineVertexOutput input)
{
    DeferredPixelShaderOutput output;

    output.baseColor = float4(input.color, 1);
    output.motion    = input.clipSpaceMotion;

    // Normal from object space derivatives (cross(ddy, ddx) order matches WG)
    output.normal.xyz = normalize(cross(ddy(input.objectSpacePosition.xyz), ddx(input.objectSpacePosition.xyz)));
    output.normal.w   = 1.0;

    return output;
}
