// Rock World-Gen Mesh Shader (Phase 5)
// Ported from rock.hlsl (Work Graph GenerateRock node)
//
// Each thread group renders one rock instance (one spline).
// Reads RockInstanceData from SRV, generates 4 control points,
// then renders via shared spline_common.hlsli.

#include "ei_common.hlsl"
#include "spline_common.hlsli"

// Instance buffer (SRV for mesh shader)
StructuredBuffer<RockInstanceData> g_Instances : register(t0);

// Counter buffer (SRV for amplification shader)
ByteAddressBuffer g_CountersSRV : register(t1);

// Amplification Shader payload
struct RockPayload
{
    uint baseIndex;
};

// G-Buffer output
struct DeferredPixelShaderOutput
{
    float4 baseColor : SV_Target0;
    float4 normal : SV_Target1;
    float2 motion : SV_Target2;
};

// Generate rock control points (ported from rock.hlsl)
SplineData GenerateRockSpline(in float2 basePositionXZ)
{
    SplineData spline;

    const uint seed = CombineSeed(asuint(basePositionXZ.x), asuint(basePositionXZ.y));

    const float3 basePosition   = GetTerrainPosition(basePositionXZ);
    const float3 terrainNormal  = GetTerrainNormal(basePositionXZ);
    const float3 basePositionUp = lerp(float3(0, 1, 0), terrainNormal, 1 + Random(seed, 456) * 0.5);

    const float rotationAngle = Random(seed, 14658) * 2 * PI;

    const float  upScale   = lerp(0.5, 1.2, Random(seed, 546));
    const float  a         = 1.05f + Random(seed, 6514);
    const float2 sideScale = lerp(0.6, 5.0, Random(seed, 9487)) * float2(a, 1);

    const float f = 1.05f + Random(seed, 1564);
    const float c = lerp(0.5, 0.9, Random(seed, 49827));

    spline.color             = float3(0.1, 0.1, 0.1) * 3.5;
    spline.rotationOffset    = rotationAngle;
    spline.windStrength      = float2(0, 0);
    spline.controlPointCount = 4;

    // Control point 0: underground anchor
    spline.controlPointPositions[0]       = basePosition - terrainNormal;
    spline.controlPointVertexCounts[0]    = 1;
    spline.controlPointRadii[0]           = float2(0, 0);
    spline.controlPointNoiseAmplitudes[0] = 0.0;

    // Control point 1: base
    spline.controlPointPositions[1]       = basePosition;
    spline.controlPointVertexCounts[1]    = round(lerp(5, 7, Random(seed, 4145)));
    spline.controlPointRadii[1]           = sideScale;
    spline.controlPointNoiseAmplitudes[1] = 0.5 * upScale;

    // Control point 2: mid
    spline.controlPointPositions[2]       = basePosition + upScale * basePositionUp;
    spline.controlPointVertexCounts[2]    = round(lerp(5, 7, Random(seed, 4578)));
    spline.controlPointRadii[2]           = c * sideScale;
    spline.controlPointNoiseAmplitudes[2] = 0.5 * upScale;

    // Control point 3: top
    spline.controlPointPositions[3]       = basePosition + f * upScale * basePositionUp;
    spline.controlPointVertexCounts[3]    = 1;
    spline.controlPointRadii[3]           = float2(Random(seed, 89514), Random(seed, 89514));
    spline.controlPointNoiseAmplitudes[3] = 0;

    return spline;
}

// ==========================================
// Amplification Shader (batch 32)
// ==========================================

[NumThreads(1, 1, 1)]
void RockWorldGenAS(uint gid : SV_GroupID)
{
    RockPayload payload = (RockPayload)0;

    uint totalCount = min(g_CountersSRV.Load(COUNTER_ROCK * 4), MAX_WORLDGEN_ROCK_INSTANCES);

    payload.baseIndex = gid * ROCK_AS_BATCH_SIZE;

    uint remaining = (totalCount > payload.baseIndex) ? (totalCount - payload.baseIndex) : 0;
    uint batchCount = min(remaining, (uint)ROCK_AS_BATCH_SIZE);

    DispatchMesh(batchCount, 1, 1, payload);
}

// ==========================================
// Mesh Shader
// ==========================================

[NumThreads(splineGroupSize, 1, 1)]
[OutputTopology("triangle")]
void RockWorldGenMS(
    uint gid      : SV_GroupID,
    uint threadId : SV_GroupThreadID,
    in payload RockPayload p,
    out indices uint3              tris[numOutputTrianglesLimit],
    out vertices SplineVertexOutput verts[numOutputVerticesLimit])
{
    uint instanceIdx = p.baseIndex + gid;
    RockInstanceData inst = g_Instances[instanceIdx];
    SplineData spline = GenerateRockSpline(inst.Position.xz);

    uint vertCount, primCount;
    RenderSpline(spline, threadId, vertCount, primCount, verts, tris);
}

DeferredPixelShaderOutput RockWorldGenPS(SplineVertexOutput input)
{
    DeferredPixelShaderOutput output;

    output.baseColor = float4(input.color, 1);
    output.motion    = input.clipSpaceMotion;

    // Normal from object space derivatives (cross(ddy, ddx) order matches WG)
    output.normal.xyz = normalize(cross(ddy(input.objectSpacePosition.xyz), ddx(input.objectSpacePosition.xyz)));
    output.normal.w   = 1.0;

    return output;
}
