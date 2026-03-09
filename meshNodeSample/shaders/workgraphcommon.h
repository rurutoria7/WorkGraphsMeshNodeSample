// This file is part of the AMD Work Graph Mesh Node Sample.
//
// Copyright (c) 2024 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#pragma once

#if __cplusplus
#include "misc/math.h"
#endif  // __cplusplus

#if __cplusplus
struct WorkGraphCBData {
    Mat4     ViewProjection;
    Mat4     PreviousViewProjection;
    Mat4     InverseViewProjection;
    Vec4     CameraPosition;
    Vec4     PreviousCameraPosition;
    uint32_t ShaderTime;
    uint32_t PreviousShaderTime;
    float    WindStrength;
    float    WindDirection;
};

struct MeshStatistics {
    uint32_t totalVertices;
    uint32_t totalIndices;
    uint32_t mushroomCount;
    uint32_t terrainCount;
    uint32_t flowerCount;
    uint32_t flowerSparseCount;
    uint32_t beeCount;
    uint32_t butterflyCount;
    uint32_t denseGrassCount;
    uint32_t sparseGrassCount;
    uint32_t splineCount;
    uint32_t padding;
};
#else
cbuffer WorkGraphCBData : register(b0)
{
    matrix ViewProjection;
    matrix PreviousViewProjection;
    matrix InverseViewProjection;
    float4 CameraPosition;
    float4 PreviousCameraPosition;
    uint   ShaderTime;
    uint   PreviousShaderTime;
    float  WindStrength;
    float  WindDirection;
}

struct MeshStatistics {
    uint totalVertices;
    uint totalIndices;
    uint mushroomCount;
    uint terrainCount;
    uint flowerCount;
    uint flowerSparseCount;
    uint beeCount;
    uint butterflyCount;
    uint denseGrassCount;
    uint sparseGrassCount;
    uint splineCount;
    uint padding;
};
#endif  // __cplusplus