// Spline Common - Shared spline rendering logic for EI pipeline
// Ported from splinerenderer.hlsl (Work Graph mesh node)
//
// Used by tree_worldgen_ms.hlsl and rock_worldgen_ms.hlsl

#pragma once

// Spline rendering constants (from splinerenderer.hlsl)
static const int splineGroupSize         = 128;
static const int numOutputVerticesLimit   = 64;
static const int numOutputTrianglesLimit  = 128;

// Max control points per spline (from common.hlsl: splineMaxControlPointCount)
static const uint splineMaxControlPointCount = 8;

// SplineData: local replacement for DrawSplineRecord per-spline fields
struct SplineData
{
    float3 color;
    float  rotationOffset;
    float2 windStrength;      // x = overall wind strength, y = vertex blend factor
    uint   controlPointCount;
    float3 controlPointPositions[splineMaxControlPointCount];
    uint   controlPointVertexCounts[splineMaxControlPointCount];
    float2 controlPointRadii[splineMaxControlPointCount];
    float  controlPointNoiseAmplitudes[splineMaxControlPointCount];
};

// Vertex output structure (matches splinerenderer.hlsl TransformedVertex)
struct SplineVertexOutput
{
    float4 clipSpacePosition : SV_POSITION;
    float3 objectSpacePosition : NORMAL0;
    float2 clipSpaceMotion : TEXCOORD0;
    float3 color : NORMAL1;
};

// Returns number of line sections in a vertex ring
int GetRingSectionCount(in int ringVertexCount)
{
    return ringVertexCount == 1 ? 0 : ringVertexCount;
}

// Compute clip space position and motion vector for spline vertices
void ComputeClipSpacePositionAndMotion(
    inout SplineVertexOutput vertex,
    in float3 worldSpacePosition,
    in float3 previousWorldSpacePosition)
{
    const float3 curvedWorldSpacePosition         = GetCurvedWorldSpacePosition(worldSpacePosition);
    const float3 previousCurvedWorldSpacePosition = GetCurvedWorldSpacePosition(previousWorldSpacePosition, true);

    vertex.clipSpacePosition = mul(ViewProjection, float4(curvedWorldSpacePosition, 1));

    const float4 previousClipSpacePosition =
        mul(PreviousViewProjection, float4(previousCurvedWorldSpacePosition, 1));
    vertex.clipSpaceMotion = (previousClipSpacePosition.xy / previousClipSpacePosition.w) -
                             (vertex.clipSpacePosition.xy / vertex.clipSpacePosition.w);
}

// Main spline rendering function
// Fills vertex and triangle output arrays for a single spline
void RenderSpline(
    in SplineData spline,
    in uint threadId,
    out uint outVertexCount,
    out uint outPrimitiveCount,
    out vertices SplineVertexOutput verts[numOutputVerticesLimit],
    out indices uint3 tris[numOutputTrianglesLimit])
{
    const uint splineControlPointCount = clamp(spline.controlPointCount, 0, splineMaxControlPointCount);
    const uint splineSectionCount      = clamp(int(splineControlPointCount) - 1, 0, splineMaxControlPointCount - 1);

    uint vertexOutputCount    = 0;
    uint primitiveOutputCount = 0;

    // control point for which the current thread will create a vertex
    int threadVertexControlPoint       = 0;
    // index on control point ring which the current thread will generate
    int threadVertexControlPointVertex = 0;

    // control point section for which the current thread will create a triangle
    int threadPrimitiveSection                = 0;
    int threadPrimitiveSectionTriangle        = 0;
    int threadPrimitiveSectionVertexOffset    = 0;

    {
        int lastRingVertexCount = 0;

        // count vertices in first ring
        {
            const int controlPointVertexCount = spline.controlPointVertexCounts[0];

            if (threadId < (uint)controlPointVertexCount)
            {
                threadVertexControlPoint       = 0;
                threadVertexControlPointVertex = threadId;
            }

            vertexOutputCount += controlPointVertexCount;
            lastRingVertexCount = controlPointVertexCount;
        }

        // count vertex & triangles count for every ring
        for (int ring = 1; ring < (int)splineControlPointCount; ++ring)
        {
            const int controlPointVertexCount = spline.controlPointVertexCounts[ring];

            if ((vertexOutputCount <= threadId) && ((vertexOutputCount + controlPointVertexCount) > threadId))
            {
                threadVertexControlPoint       = ring;
                threadVertexControlPointVertex = threadId - int(vertexOutputCount);
            }

            const int lowerSectionCount = GetRingSectionCount(lastRingVertexCount);
            const int upperSectionCount = GetRingSectionCount(controlPointVertexCount);

            const int sectionCount         = min(lowerSectionCount, upperSectionCount);
            const int regularTriangleCount = sectionCount * 2;
            const int irregularTriangleCount = max(lowerSectionCount, upperSectionCount) - sectionCount;
            const int triangleCount = regularTriangleCount + irregularTriangleCount;

            if ((primitiveOutputCount <= threadId) && ((primitiveOutputCount + triangleCount) > threadId))
            {
                threadPrimitiveSection         = ring - 1;
                threadPrimitiveSectionTriangle = threadId - primitiveOutputCount;
                threadPrimitiveSectionVertexOffset = vertexOutputCount - lastRingVertexCount;
            }

            vertexOutputCount += controlPointVertexCount;
            primitiveOutputCount += triangleCount;

            lastRingVertexCount = controlPointVertexCount;
        }
    }

    vertexOutputCount = min(vertexOutputCount, (uint)numOutputVerticesLimit);
    primitiveOutputCount = min(primitiveOutputCount, (uint)numOutputTrianglesLimit);

    outVertexCount = vertexOutputCount;
    outPrimitiveCount = primitiveOutputCount;

    SetMeshOutputCounts(vertexOutputCount, primitiveOutputCount);

    if (threadId < vertexOutputCount)
    {
        SplineVertexOutput vertex;

        const float3 splineBasePosition = spline.controlPointPositions[0];

        const float3 controlPointPosition    = spline.controlPointPositions[threadVertexControlPoint];
        const uint   controlPointVertexCount = spline.controlPointVertexCounts[threadVertexControlPoint];

        // Compute forward vector
        float3 forward = float3(0, 0, 0);
        if (threadVertexControlPoint > 0)
        {
            const float3 previousControlPointPosition = spline.controlPointPositions[threadVertexControlPoint - 1];
            forward += controlPointPosition - previousControlPointPosition;
        }
        if (threadVertexControlPoint < (int)(splineControlPointCount - 1))
        {
            const float3 nextControlPointPosition = spline.controlPointPositions[threadVertexControlPoint + 1];
            forward += nextControlPointPosition - controlPointPosition;
        }

        forward = normalize(forward);

        float3 right = normalize(cross(forward, float3(1, 0, 0)));
        float3 up    = normalize(cross(forward, right));

        const float rotationOffset = spline.rotationOffset;
        const float vertexAlpha    = rotationOffset + (threadVertexControlPointVertex / float(controlPointVertexCount)) * 2.f * PI;

        const float2 radius         = spline.controlPointRadii[threadVertexControlPoint];
        const float  noiseAmplitude = spline.controlPointNoiseAmplitudes[threadVertexControlPoint];

        const float noise = (Random(Hash(controlPointPosition), Hash(vertexAlpha)) * 2.0 - 1.0) * noiseAmplitude;

        const float3 worldSpaceBasePosition =
            controlPointPosition +
            cos(vertexAlpha) * right * radius.y +
            sin(vertexAlpha) * up * radius.x +
            forward * noise;

        const float2 windStr = spline.windStrength;
        const float3 windReferencePosition = lerp(controlPointPosition, worldSpaceBasePosition, windStr.y);
        const float vertexHeight = max(windReferencePosition.y - GetTerrainHeight(windReferencePosition.xz), 0) * windStr.x;

        const float3 windOffset =
            vertexHeight * GetWindStrength() * GetWindOffset(windReferencePosition.xz, GetTime());
        const float3 previousWindOffset =
            vertexHeight * GetWindStrength() * GetWindOffset(windReferencePosition.xz, GetPreviousTime());

        vertex.objectSpacePosition = worldSpaceBasePosition - splineBasePosition + windOffset;
        vertex.color               = spline.color;

        ComputeClipSpacePositionAndMotion(
            vertex, worldSpaceBasePosition + windOffset, worldSpaceBasePosition + previousWindOffset);

        verts[threadId] = vertex;
    }

    if (threadId < primitiveOutputCount)
    {
        const int lowerVertexCount = spline.controlPointVertexCounts[threadPrimitiveSection];
        const int upperVertexCount = spline.controlPointVertexCounts[threadPrimitiveSection + 1];

        const int lowerSectionCount = GetRingSectionCount(lowerVertexCount);
        const int upperSectionCount = GetRingSectionCount(upperVertexCount);

        const int lowerVertexOffset = threadPrimitiveSectionVertexOffset;
        const int upperVertexOffset = lowerVertexOffset + lowerVertexCount;

        const bool isLower = lowerSectionCount <= upperSectionCount;

        const int sectionCount = isLower ? lowerSectionCount : upperSectionCount;
        const float sectionFactor = isLower ? upperSectionCount / float(lowerSectionCount) : lowerSectionCount / float(upperSectionCount);

        const int regularTriangleCount = sectionCount * 2;
        const bool isIrregularTriangle = threadPrimitiveSectionTriangle >= regularTriangleCount;
        const int irregularTriangleIndex = threadPrimitiveSectionTriangle - regularTriangleCount;

        int lowerSection     = 0;
        int upperSection     = 0;
        int sectionJumpCount = 0;

        int section      = 0;
        int otherSection = 0;
        for (; section < sectionCount; ++section)
        {
            int otherSectionTarget = section * sectionFactor;

            for (; otherSection < otherSectionTarget; ++otherSection)
            {
                if (isIrregularTriangle && (sectionJumpCount == irregularTriangleIndex))
                {
                    lowerSection = isLower ? section : otherSection;
                    upperSection = isLower ? otherSection : section;
                }
                sectionJumpCount++;
            }

            if (!isIrregularTriangle && (section == (threadPrimitiveSectionTriangle / 2)))
            {
                lowerSection = isLower ? section : otherSection;
                upperSection = isLower ? otherSection : section;
            }

            otherSection++;
        }
        for (; otherSection < max(lowerSectionCount, upperSectionCount); ++otherSection)
        {
            if (isIrregularTriangle && (sectionJumpCount == irregularTriangleIndex))
            {
                lowerSection = isLower ? section : otherSection;
                upperSection = isLower ? otherSection : section;
            }
            sectionJumpCount++;
        }

        uint3 tri = 0;

        if (isIrregularTriangle) {
            if (isLower) {
                tri = uint3(lowerVertexOffset + ((lowerSection + 1) % lowerVertexCount),
                            upperVertexOffset + ((upperSection + 1) % upperVertexCount),
                            upperVertexOffset + ((upperSection + 0) % upperVertexCount));
            } else {
                tri = uint3(lowerVertexOffset + ((lowerSection + 0) % lowerVertexCount),
                            lowerVertexOffset + ((lowerSection + 1) % lowerVertexCount),
                            upperVertexOffset + ((upperSection + 0) % upperVertexCount));
            }
        } else {
            if (threadPrimitiveSectionTriangle & 0x1) {
                tri = uint3(upperVertexOffset + ((upperSection + 0) % upperVertexCount),
                            lowerVertexOffset + ((lowerSection + 1) % lowerVertexCount),
                            upperVertexOffset + ((upperSection + 1) % upperVertexCount));
            } else {
                tri = uint3(lowerVertexOffset + ((lowerSection + 0) % lowerVertexCount),
                            lowerVertexOffset + ((lowerSection + 1) % lowerVertexCount),
                            upperVertexOffset + ((upperSection + 0) % upperVertexCount));
            }
        }

        tris[threadId] = tri;
    }
}
