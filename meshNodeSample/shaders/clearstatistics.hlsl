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

#include "workgraphcommon.h"

RWStructuredBuffer<MeshStatistics> g_StatisticsBuffer : register(u0);

[numthreads(1, 1, 1)]
void MainCS(uint3 dtid : SV_DispatchThreadID)
{
    g_StatisticsBuffer[0].totalVertices    = 0;
    g_StatisticsBuffer[0].totalIndices     = 0;
    g_StatisticsBuffer[0].mushroomCount    = 0;
    g_StatisticsBuffer[0].terrainCount     = 0;
    g_StatisticsBuffer[0].flowerCount      = 0;
    g_StatisticsBuffer[0].flowerSparseCount = 0;
    g_StatisticsBuffer[0].beeCount         = 0;
    g_StatisticsBuffer[0].butterflyCount   = 0;
    g_StatisticsBuffer[0].denseGrassCount  = 0;
    g_StatisticsBuffer[0].sparseGrassCount = 0;
    g_StatisticsBuffer[0].splineCount      = 0;
    g_StatisticsBuffer[0].padding          = 0;
}
