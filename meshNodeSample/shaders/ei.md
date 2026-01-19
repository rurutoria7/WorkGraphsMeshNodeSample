# Work Graph 到 Execute Indirect 转换方案

## 目录
1. [Work Graph 完整数据流分析](#1-work-graph-完整数据流分析)
2. [Execute Indirect 实现架构](#2-execute-indirect-实现架构)
3. [详细 Pass 设计](#3-详细-pass-设计)
4. [Buffer 设计](#4-buffer-设计)
5. [性能对比分析](#5-性能对比分析)

---

## 1. Work Graph 完整数据流分析

### 1.1 节点拓扑图

```
[CPU Entry]
    │
    └─→ [World] (thread launch)
           │
           └─→ [ChunkGrid] (broadcasting launch)
                 ├─→ [DrawTerrainChunk] (mesh) ────────────────→ [G-Buffer]
                 │
                 └─→ [Tile Array[3]] (根据 biome 索引分发)
                      │
                      ├─→ [Tile[0]: MountainTile] (broadcasting launch)
                      │     ├─→ [GenerateRock] (coalescing) ─→ [DrawSpline] (mesh) ─→ [G-Buffer]
                      │     └─→ [GenerateTree[1]] (coalescing) ─→ [DrawSpline] (mesh) ─→ [G-Buffer]
                      │
                      ├─→ [Tile[1]: WoodlandTile] (broadcasting launch)
                      │     ├─→ [DetailedTile] (broadcasting) ─→ [DrawDenseGrassPatch] (mesh) ─→ [G-Buffer]
                      │     ├─→ [GenerateTree[0/1]] (coalescing) ─→ [DrawSpline] (mesh) ─→ [G-Buffer]
                      │     ├─→ [DrawMushroomPatch] (mesh) ────────────────────────────→ [G-Buffer]
                      │     └─→ [DrawSparseGrassPatch] (mesh) ─────────────────────────→ [G-Buffer]
                      │
                      └─→ [Tile[2]: GrasslandTile] (broadcasting launch)
                            ├─→ [DetailedTile] (broadcasting) ─→ [DrawDenseGrassPatch] (mesh) ─→ [G-Buffer]
                            ├─→ [DrawButterflies] (mesh) ─────────────────────────────→ [G-Buffer]
                            ├─→ [DrawFlowerPatch[0/1]] (mesh) ────────────────────────→ [G-Buffer]
                            ├─→ [DrawBees] (mesh) ────────────────────────────────────→ [G-Buffer]
                            └─→ [DrawSparseGrassPatch] (mesh) ─────────────────────────→ [G-Buffer]
```

---

### 1.2 详细节点数据流

#### 节点 1: World
**文件位置**: `world.hlsl:52-81`

**节点属性**:
- Launch Mode: `thread`
- Thread Count: 1

**输入**:
- CPU Input: 1 record (无数据，仅触发执行)

**输出**:
```hlsl
ChunkGridRecord {
    uint2 grid : SV_DispatchGrid;  // 动态网格大小 (最大 32x32)
    int2  offset;                   // 网格偏移量 (世界坐标)
}
```
- **数量**: 1 个 record
- **目标节点**: ChunkGrid
- **数据内容**:
  - `grid`: 基于视锥体裁剪计算的 chunk 网格大小 (line 77)
  - `offset`: chunk 网格的起始位置 (line 78)

**计算逻辑**:
```hlsl
// 计算视锥体的 AABB
float2 minTerrainPosition = CameraPosition.xz;
float2 maxTerrainPosition = minTerrainPosition;
// 添加远平面四个角到 AABB
minmax(..., ComputeFarPlaneCorner(-1, -1));
minmax(..., ComputeFarPlaneCorner(-1, +1));
minmax(..., ComputeFarPlaneCorner(+1, -1));
minmax(..., ComputeFarPlaneCorner(+1, +1));

// 转换为 chunk 坐标并输出
grid = clamp(maxChunkPosition - minChunkPosition, 0, 32);
offset = minChunkPosition;
```

---

#### 节点 2: ChunkGrid
**文件位置**: `world.hlsl:97-176`

**节点属性**:
- Launch Mode: `broadcasting`
- Max Dispatch Grid: `32x32x1`
- Thread Group Size: `8x8x1` (64 threads)

**输入**:
```hlsl
DispatchNodeInputRecord<ChunkGridRecord> inputRecord
```
- **数量**: 1 个 record (来自 World)
- **内容**: grid size + offset

**输出 1 - 地形渲染**:
```hlsl
DrawTerrainChunkRecord {
    uint3 dispatchGrid : SV_DispatchGrid;  // Mesh Shader 调度网格
    int2  chunkGridPosition;                // Chunk 位置
    int   levelOfDetail;                    // LOD 等级 (0-3)
    bool4 levelOfDetailTransition;          // 边界 LOD 过渡标志
}
```
- **数量**: 每个可见 chunk 1 个 (最多 32x32 = 1024)
- **目标节点**: DrawTerrainChunk (Mesh Shader)
- **输出方式**: `GroupNodeOutputRecords` (每个 thread group 输出 1 个)
- **代码位置**: line 125-146

**输出 2 - Biome Tiles**:
```hlsl
TileRecord {
    int2 position;  // Tile 网格位置
}
```
- **数量**: 每个可见 tile 1 个 (每个 chunk 有 8x8=64 tiles，最多 1024 * 64 = 65536)
- **目标节点**: `Tile[biome]` - 根据 biome 索引分发 (line 163-164)
  - `Tile[0]`: MountainTile
  - `Tile[1]`: WoodlandTile
  - `Tile[2]`: GrasslandTile
- **输出方式**: `ThreadNodeOutputRecords` (每个 thread 输出 0-1 个)
- **代码位置**: line 149-175

**计算逻辑**:
```hlsl
// 每个 thread group 对应一个 chunk
const int2 chunkGridPosition = inputRecord.offset + groupId;

// 视锥体裁剪
const AxisAlignedBoundingBox chunkBoundingBox = GetGridBoundingBox(...);
const bool isChunkVisible = chunkBoundingBox.IsVisible(clipPlanes);

// 输出地形 (每个 thread group)
if (isChunkVisible) {
    // 计算 LOD
    const int levelOfDetail = GetTerrainChunkLevelOfDetail(chunkGridPosition);
    terrainOutputRecord.Get().levelOfDetail = levelOfDetail;
    terrainOutputRecord.Get().dispatchGrid = uint3(dispatchSize, dispatchSize, 1);
}

// 输出 tile (每个 thread)
if (isChunkVisible) {
    const int2 threadGridPosition = chunkGridPosition * tilesPerChunk + groupThreadId;
    const float3 biomeWeights = GetBiomeWeights(threadWorldPosition);
    const uint biome = /* 选择主导 biome */;

    tileOutput[biome].GetThreadNodeOutputRecords(hasTileOutput);
}
```

---

#### 节点 3: DrawTerrainChunk (Mesh Shader)
**文件位置**: `terrainrenderer.hlsl:64-143`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `8x8x1`
- Max Input Records Per Entry: `1024` (32*32 chunks)
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawTerrainChunkRecord> inputRecord
```
- **数量**: 可变 (每个可见 chunk 1 个)
- **来源**: ChunkGrid

**输出**:
- **Vertices**: 81 个 (9x9 网格)
- **Indices**: 128 个三角形 (8x8 quad grid * 2)
- **渲染目标**: G-Buffer (Color, Normal, Motion Vector, Depth)

**每帧统计** (来自代码 line 91-95):
```hlsl
if (gtid == 0) {
    InterlockedAdd(g_StatisticsBuffer[0].totalVertices, 81);
    InterlockedAdd(g_StatisticsBuffer[0].totalIndices, 128 * 3);
}
```

---

#### 节点 4: MountainTile
**文件位置**: `biomes.hlsl:41-122`

**节点属性**:
- Launch Mode: `broadcasting`
- Dispatch Grid: `1x1x1`
- Thread Group Size: `8x8x1` (64 threads)

**输入**:
```hlsl
DispatchNodeInputRecord<TileRecord> inputRecord
```
- **数量**: 可变 (由 ChunkGrid 分发的 mountain biome tiles)

**输出 1 - 岩石**:
```hlsl
GenerateTreeRecord {
    float2 position;  // XZ 位置
}
```
- **数量**: 0-64 (每个 detailed tile 可能输出 0-1 个)
- **目标节点**: GenerateRock (coalescing)
- **输出方式**: `ThreadNodeOutputRecords`
- **条件**: `abs(terrainGradient) < 500 && Random(...) > 0.75 && terrainNormal.y > 0.65`
- **代码位置**: line 104-121

**输出 2 - 树木簇**:
```hlsl
GenerateTreeRecord {
    float2 position;  // XZ 位置
}
```
- **数量**: 5-10 (如果有树簇，由 random 决定)
- **目标节点**: GenerateTree[1] (PineTree, coalescing)
- **输出方式**: `ThreadNodeOutputRecords`
- **条件**: `terrainGradient < 0 && Random(...) > 0.55`
- **代码位置**: line 81-101

---

#### 节点 5: WoodlandTile
**文件位置**: `biomes.hlsl:159-313`

**节点属性**:
- Launch Mode: `broadcasting`
- Dispatch Grid: `1x1x1`
- Thread Group Size: `8x8x1` (64 threads)

**输入**:
```hlsl
DispatchNodeInputRecord<TileRecord> inputRecord
```

**输出 1 - DetailedTile**:
```hlsl
TileRecord { int2 position; }
```
- **数量**: 0-64 (每个 thread 可能输出 0-1 个)
- **目标节点**: DetailedTile
- **条件**: `isVisible && distance < denseGrassMaxDistance + 2*detailedTileSize`
- **代码位置**: line 300-312

**输出 2 - 树木 (Oak/Pine)**:
```hlsl
GenerateTreeRecord { float2 position; }
```
- **数量**: 0-64 (每个 detailed tile 可能输出 0-1 个)
- **目标节点**: `GenerateTree[treeType]` - type 0=Oak, type 1=Pine
- **条件**: 见 `HasTree()` 函数 (line 124-151)
- **代码位置**: line 246-258

**输出 3 - 蘑菇批次** (Group Output):
```hlsl
DrawMushroomRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    float3 position[maxMushroomsPerRecord];  // 最多 192 (64*3)
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawMushroomPatch (Mesh Shader)
- **输出方式**: `GroupNodeOutputRecords` (所有 threads 协作输出)
- **内容**: 所有 threads 收集的蘑菇位置
- **代码位置**: line 262-296

**输出 4 - 稀疏草地批次** (Group Output):
```hlsl
DrawSparseGrassRecord {
    uint3 dispatchGrid : SV_DispatchGrid;
    int2  position[maxSparseGrassPatchesPerRecord];  // 最多 64
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawSparseGrassPatch (Mesh Shader)
- **代码位置**: line 205-243

---

#### 节点 6: GrasslandTile
**文件位置**: `biomes.hlsl:321-529`

**节点属性**:
- Launch Mode: `broadcasting`
- Dispatch Grid: `1x1x1`
- Thread Group Size: `8x8x1` (64 threads)

**输入**:
```hlsl
DispatchNodeInputRecord<TileRecord> inputRecord
```

**输出 1 - DetailedTile**:
```hlsl
TileRecord { int2 position; }
```
- **数量**: 0-64
- **目标节点**: DetailedTile
- **代码位置**: line 516-528

**输出 2 - 蝴蝶批次** (Group Output):
```hlsl
DrawInsectRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    float3 position[maxInsectsPerRecord];  // 最多 64
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawButterflies (Mesh Shader)
- **条件**: `!isNight && distance < butterflyMaxDistance && Random() < 0.02`
- **代码位置**: line 413-443

**输出 3 - 花朵批次** (Group Output):
```hlsl
DrawFlowerRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    uint   flowerPatchCount;
    float2 position[maxFlowersPerRecord];  // 最多 768 (64*12)
}
```
- **数量**: 0-1 个 record
- **目标节点**: `DrawFlowerPatch[flowerType]` - type 0=dense, type 1=sparse
- **代码位置**: line 446-513

**输出 4 - 蜜蜂批次** (Group Output):
```hlsl
DrawInsectRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    float3 position[maxInsectsPerRecord];  // 最多 64
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawBees (Mesh Shader)
- **条件**: 花朵存在 && !isNight && distance < beeMaxDistance && Random() < 0.3
- **代码位置**: line 458-512

**输出 5 - 稀疏草地批次** (Group Output):
```hlsl
DrawSparseGrassRecord {
    uint3 dispatchGrid : SV_DispatchGrid;
    int2  position[maxSparseGrassPatchesPerRecord];  // 最多 64
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawSparseGrassPatch (Mesh Shader)
- **代码位置**: line 374-411

---

#### 节点 7: DetailedTile
**文件位置**: `biomes.hlsl:536-630`

**节点属性**:
- Launch Mode: `broadcasting`
- Dispatch Grid: `1x1x1`
- Thread Group Size: `16x16x1` (256 threads)

**输入**:
```hlsl
DispatchNodeInputRecord<TileRecord> inputRecord
```
- **来源**: WoodlandTile 或 GrasslandTile

**输出 - 密集草地批次** (Group Output):
```hlsl
DrawDenseGrassRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    float3 position[maxDenseGrassPatchesPerRecord];  // 最多 512 (16*16*2)
    float  height[maxDenseGrassPatchesPerRecord];
    uint   bladeOffset[maxDenseGrassPatchesPerRecord];
}
```
- **数量**: 0-1 个 record
- **目标节点**: DrawDenseGrassPatch (Mesh Shader)
- **输出方式**: `GroupNodeOutputRecords`
- **代码位置**: line 599-629

**计算逻辑**:
```hlsl
// 每个 thread 对应一个 grass patch (16x16 grid)
groupshared uint denseGrassPatchCount = 0;

// 每个 thread 检查是否输出
bool hasOutput = /* 视锥体裁剪 && 距离裁剪 && 坡度检查 */;
bool hasSplitOutput = /* 草叶数量 > 16，需要 2 个 thread groups */;

if (hasOutput) {
    InterlockedAdd(denseGrassPatchCount, hasSplitOutput ? 2 : 1, grassOutputIndex);
}

GroupMemoryBarrierWithGroupSync();

// Thread 0 设置 dispatch grid
if (all(groupThreadId == 0) && denseGrassPatchCount > 0) {
    denseGrassRecord.Get().dispatchGrid = uint3(denseGrassPatchCount, 1, 1);
}

// 每个 thread 填充数据
if (hasOutput) {
    denseGrassRecord.Get().position[grassOutputIndex] = patchPosition;
    denseGrassRecord.Get().height[grassOutputIndex] = grassHeight;
    // ...
}
```

---

#### 节点 8: GenerateOakTree (Coalescing)
**文件位置**: `tree.hlsl:27-174`

**节点属性**:
- Launch Mode: `coalescing`
- Thread Group Size: `32x1x1`
- Max Input Records: 32

**输入**:
```hlsl
GroupNodeInputRecords<GenerateTreeRecord> inputRecord
```
- **数量**: 可变 (最多 32 个 records 会被合并到一个 thread group)
- **来源**: WoodlandTile 的 GenerateTree[0] 输出

**输出**:
```hlsl
DrawSplineRecord {
    uint3  dispatchGrid : SV_DispatchGrid;
    float3 color[maxSplinesPerRecord];  // 32
    float  rotationOffset[maxSplinesPerRecord];
    float2 windStrength[maxSplinesPerRecord];
    uint   controlPointCount[maxSplinesPerRecord];
    float3 controlPointPositions[maxSplinesPerRecord * splineMaxControlPointCount];  // 32*8
    uint   controlPointVertexCounts[maxSplinesPerRecord * splineMaxControlPointCount];
    float2 controlPointRadii[maxSplinesPerRecord * splineMaxControlPointCount];
    float  controlPointNoiseAmplitudes[maxSplinesPerRecord * splineMaxControlPointCount];
}
```
- **数量**: 3 个 records (trunk, branch, leaves)
- **目标节点**: DrawSpline (Mesh Shader)
- **输出方式**: `GroupNodeOutputRecords`
- **代码位置**: line 41-173

**关键逻辑**:
```hlsl
// 每个 thread 处理一个树 (最多 32 个)
if (threadId < inputRecord.Count()) {
    const int splineIndex = threadId;

    // 输出 3 个 spline records (trunk, branch, leaves)
    outputRecord.Get(0).dispatchGrid = uint3(inputRecord.Count(), 1, 1);
    outputRecord.Get(0).color[splineIndex] = /* trunk color */;
    outputRecord.Get(0).controlPointCount[splineIndex] = 5;
    // ... 设置 trunk 的控制点

    outputRecord.Get(1)./* branch data */;
    outputRecord.Get(2)./* leaves data */;
}
```

---

#### 节点 9: GeneratePineTree (Coalescing)
**文件位置**: `tree.hlsl:178-300`

**节点属性**:
- Launch Mode: `coalescing`
- Thread Group Size: `32x1x1`
- Max Input Records: 32

**输入**:
```hlsl
GroupNodeInputRecords<GenerateTreeRecord> inputRecord
```
- **来源**: WoodlandTile 或 MountainTile 的 GenerateTree[1] 输出

**输出**:
```hlsl
DrawSplineRecord { /* 与 Oak 相同结构 */ }
```
- **数量**: 2 个 records (trunk, leaves)
- **目标节点**: DrawSpline (Mesh Shader)

---

#### 节点 10: GenerateRock (Coalescing)
**文件位置**: `rock.hlsl:26-92`

**节点属性**:
- Launch Mode: `coalescing`
- Thread Group Size: `32x1x1`
- Max Input Records: 32

**输入**:
```hlsl
GroupNodeInputRecords<GenerateTreeRecord> inputRecord
```
- **来源**: MountainTile

**输出**:
```hlsl
DrawSplineRecord { /* 与树相同结构 */ }
```
- **数量**: 1 个 record
- **目标节点**: DrawSpline (Mesh Shader)

---

#### 节点 11: DrawSpline (Mesh Shader)
**文件位置**: `splinerenderer.hlsl:40-52`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `32x1x1`
- Max Input Records Per Entry: `10000`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawSplineRecord> inputRecord
```
- **来源**: GenerateOakTree, GeneratePineTree, GenerateRock

**输出**:
- **Vertices**: 最多 64
- **Indices**: 最多 128 个三角形
- **渲染目标**: G-Buffer

---

#### 节点 12: DrawDenseGrassPatch (Mesh Shader)
**文件位置**: `densegrassmeshshader.hlsl:96-213`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `512x1x1` (maxDenseGrassPatchesPerRecord)
- Max Input Records Per Entry: `400`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawDenseGrassRecord> inputRecord
```
- **来源**: DetailedTile

**输出**:
- **Vertices**: 最多 128 (16 草叶 * 8 顶点/草叶)
- **Indices**: 最多 96 个三角形 (16 草叶 * 6 三角形/草叶)
- **渲染目标**: G-Buffer

**每 Thread Group 统计**:
```hlsl
const int vertexCount = threadGroupBladeCount * numGrassBladeVertices;
const int triangleCount = threadGroupBladeCount * numGrassBladeTriangles;
InterlockedAdd(g_StatisticsBuffer[0].totalVertices, vertexCount);
InterlockedAdd(g_StatisticsBuffer[0].totalIndices, triangleCount * 3);
```

---

#### 节点 13: DrawSparseGrassPatch (Mesh Shader)
**文件位置**: `sparsegrassmeshshader.hlsl:47-152`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `64x8x1` (patches * thread groups per patch)
- Max Input Records Per Entry: `100`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawSparseGrassRecord> inputRecord
```
- **来源**: WoodlandTile, GrasslandTile

**输出**:
- **Vertices**: 128 (32 patches * 4 顶点/patch)
- **Indices**: 64 个三角形 (32 patches * 2 三角形/patch)
- **渲染目标**: G-Buffer

---

#### 节点 14: DrawBees (Mesh Shader)
**文件位置**: `beemeshshader.hlsl:87-222`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `64x1x1` (maxInsectsPerRecord)
- Max Input Records Per Entry: `20`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawInsectRecord> inputRecord
```
- **来源**: GrasslandTile

**输出**:
- **Vertices**: 352 (32 蜜蜂 * 11 顶点/蜜蜂)
- **Indices**: 320 个三角形 (32 蜜蜂 * 10 三角形/蜜蜂)
- **渲染目标**: G-Buffer

---

#### 节点 15: DrawButterflies (Mesh Shader)
**文件位置**: `butterflymeshshader.hlsl` (结构与 Bee 类似)

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `64x1x1`
- Max Input Records Per Entry: `20`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawInsectRecord> inputRecord
```
- **来源**: GrasslandTile

**输出**:
- **Vertices**: 384 (32 蝴蝶 * 12 顶点/蝴蝶)
- **Indices**: 320 个三角形 (32 蝴蝶 * 10 三角形/蝴蝶)
- **渲染目标**: G-Buffer

---

#### 节点 16: DrawFlowerPatch (Mesh Shader)
**文件位置**: `flowermeshshader.hlsl:96-99`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `768x1x1` (maxFlowersPerRecord)
- Max Input Records Per Entry: `500`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawFlowerRecord> inputRecord
```
- **来源**: GrasslandTile

**输出**:
- **Vertices**: 128 (3 花朵 * ~42 顶点/花朵)
- **Indices**: 256 个三角形
- **渲染目标**: G-Buffer

---

#### 节点 17: DrawMushroomPatch (Mesh Shader)
**文件位置**: `mushroommeshshader.hlsl:89-100`

**节点属性**:
- Launch Mode: `mesh`
- Max Dispatch Grid: `192x1x1` (maxMushroomsPerRecord)
- Max Input Records Per Entry: `50`
- Thread Group Size: `128x1x1`
- Output Topology: `triangle`

**输入**:
```hlsl
DispatchNodeInputRecord<DrawMushroomRecord> inputRecord
```
- **来源**: WoodlandTile

**输出**:
- **Vertices**: 最多 256
- **Indices**: 最多 192 个三角形
- **渲染目标**: G-Buffer

---

### 1.3 数据流总结

| 节点 | Launch Mode | 输入数量 | 输出类型 | 输出数量 | 下游节点数 |
|------|------------|---------|---------|---------|-----------|
| World | thread | 1 | ChunkGridRecord | 1 | 1 |
| ChunkGrid | broadcasting | 1 | DrawTerrainChunkRecord | 0-1024 | 1 |
|  |  |  | TileRecord | 0-65536 | 3 |
| MountainTile | broadcasting | 可变 | GenerateTreeRecord | 0-74 | 2 |
| WoodlandTile | broadcasting | 可变 | TileRecord | 0-64 | 1 |
|  |  |  | GenerateTreeRecord | 0-64 | 2 |
|  |  |  | DrawMushroomRecord | 0-1 | 1 |
|  |  |  | DrawSparseGrassRecord | 0-1 | 1 |
| GrasslandTile | broadcasting | 可变 | TileRecord | 0-64 | 1 |
|  |  |  | DrawInsectRecord | 0-2 | 2 |
|  |  |  | DrawFlowerRecord | 0-1 | 2 |
|  |  |  | DrawSparseGrassRecord | 0-1 | 1 |
| DetailedTile | broadcasting | 可变 | DrawDenseGrassRecord | 0-1 | 1 |
| GenerateOakTree | coalescing | 0-32 | DrawSplineRecord | 3 | 1 |
| GeneratePineTree | coalescing | 0-32 | DrawSplineRecord | 2 | 1 |
| GenerateRock | coalescing | 0-32 | DrawSplineRecord | 1 | 1 |
| DrawTerrainChunk | mesh | 0-1024 | Geometry | - | G-Buffer |
| DrawSpline | mesh | 可变 | Geometry | - | G-Buffer |
| DrawDenseGrassPatch | mesh | 0-400 | Geometry | - | G-Buffer |
| DrawSparseGrassPatch | mesh | 0-100 | Geometry | - | G-Buffer |
| DrawBees | mesh | 0-20 | Geometry | - | G-Buffer |
| DrawButterflies | mesh | 0-20 | Geometry | - | G-Buffer |
| DrawFlowerPatch | mesh | 0-500 | Geometry | - | G-Buffer |
| DrawMushroomPatch | mesh | 0-50 | Geometry | - | G-Buffer |

---

## 2. Execute Indirect 实现架构

### 2.1 整体架构对比

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Work Graph 架构 (GPU 驱动)                                                   │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│  CPU: DispatchGraph(entry="World", records=1)                               │
│   │                                                                          │
│   └─→ GPU: 完全自动调度                                                       │
│        ├─ World → ChunkGrid → Biome Tiles → Draw Nodes                      │
│        ├─ 硬件管理 Backing Memory                                            │
│        ├─ 硬件自动同步节点依赖                                                │
│        └─ 零 CPU 参与的渲染决策                                               │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────────────┐
│ Execute Indirect 架构 (多 Pass 流水线)                                       │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                              │
│  Pass 1: [Compute] 视锥体裁剪 & Chunk 计算                                    │
│   └─→ Output: ChunkBuffer, ChunkCountBuffer                                 │
│        ↓ (UAV Barrier)                                                      │
│                                                                              │
│  Pass 2: [Compute] Biome 分类 & Tile 处理                                    │
│   └─→ Output: TileBuffers (Mountain/Woodland/Grassland)                     │
│        ↓ (UAV Barrier)                                                      │
│                                                                              │
│  Pass 3: [Compute] 实例收集 & 裁剪                                            │
│   └─→ Output: InstanceBuffers (Terrain, Grass, Trees, etc.)                 │
│        ↓ (UAV Barrier)                                                      │
│                                                                              │
│  Pass 4: [Compute] 构建 ExecuteIndirect Commands                             │
│   └─→ Output: CommandBuffer (D3D12_DISPATCH_MESH_ARGUMENTS[])               │
│        ↓ (UAV Barrier)                                                      │
│                                                                              │
│  Pass 5: [ExecuteIndirect] 批量绘制所有对象                                   │
│   ├─→ Terrain Mesh Shader (读 TerrainInstanceBuffer)                        │
│   ├─→ Grass Mesh Shader (读 GrassInstanceBuffer)                            │
│   ├─→ Tree Mesh Shader (读 TreeInstanceBuffer)                              │
│   └─→ ... 其他对象类型                                                       │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

### 2.2 关键差异

| 特性 | Work Graph | Execute Indirect |
|------|-----------|------------------|
| **调度方式** | GPU 完全自动 | CPU 触发多个 Pass |
| **内存管理** | Backing Memory (自动) | 手动预分配所有 Buffer |
| **同步** | 硬件自动 | 显式 UAV Barrier (4-5 个) |
| **灵活性** | 动态节点拓扑 | 固定 Pass 顺序 |
| **调试** | 困难 (黑盒) | 容易 (可检查中间 Buffer) |
| **硬件要求** | Work Graphs Tier 1.1+ | Mesh Shader + ExecuteIndirect |
| **性能** | 最优 (硬件优化) | 良好 (额外同步开销) |

---

## 3. 详细 Pass 设计

### Pass 1: 视锥体裁剪与 Chunk 计算

#### 输入 (CPU 端)
```cpp
struct PassInput {
    Mat4 ViewProjection;
    Vec4 CameraPosition;
    // 常量
};
```

#### Compute Shader
```hlsl
// compute_frustum_culling.hlsl
[numthreads(1, 1, 1)]  // 单线程，对应 World 节点
void CSFrustumCulling(uint3 dtid : SV_DispatchThreadID)
{
    // 复制 world.hlsl:57-78 的逻辑
    float2 minTerrainPosition = CameraPosition.xz;
    float2 maxTerrainPosition = minTerrainPosition;

    // 添加远平面四个角
    minmax(minTerrainPosition, maxTerrainPosition, ComputeFarPlaneCorner(-1, -1));
    minmax(minTerrainPosition, maxTerrainPosition, ComputeFarPlaneCorner(-1, +1));
    minmax(minTerrainPosition, maxTerrainPosition, ComputeFarPlaneCorner(+1, -1));
    minmax(minTerrainPosition, maxTerrainPosition, ComputeFarPlaneCorner(+1, +1));

    // 计算 chunk 范围
    int2 minChunkPosition = floor(minTerrainPosition / chunkSize);
    int2 maxChunkPosition = ceil(maxTerrainPosition / chunkSize);

    // 输出 chunks
    uint chunkIndex = 0;
    for (int y = minChunkPosition.y; y < maxChunkPosition.y; y++) {
        for (int x = minChunkPosition.x; x < maxChunkPosition.x; x++) {
            // 视锥体裁剪
            AxisAlignedBoundingBox chunkBoundingBox = GetGridBoundingBox(int2(x, y), chunkSize, -100, 300);
            if (chunkBoundingBox.IsVisible(ComputeClipPlanes())) {
                g_ChunkBuffer[chunkIndex].position = int2(x, y);
                g_ChunkBuffer[chunkIndex].levelOfDetail = GetTerrainChunkLevelOfDetail(int2(x, y));
                chunkIndex++;
            }
        }
    }

    g_ChunkCountBuffer[0] = chunkIndex;
}
```

#### 输出 Buffers
```cpp
struct ChunkData {
    int2 position;           // Chunk 网格位置
    int  levelOfDetail;      // LOD 等级
    int  padding;
};

RWStructuredBuffer<ChunkData> g_ChunkBuffer;      // 最多 1024 (32*32)
RWStructuredBuffer<uint>      g_ChunkCountBuffer; // [0] = chunk count
```

#### CPU 调度代码
```cpp
void Pass1_FrustumCulling(CommandList* pCmdList)
{
    // 绑定参数
    m_pPass1ParameterSet->UpdateRootConstantBuffer(&cameraData, 0);
    m_pPass1ParameterSet->SetBufferUAV(m_pChunkBuffer, 0);
    m_pPass1ParameterSet->SetBufferUAV(m_pChunkCountBuffer, 1);

    // 绑定 pipeline 和参数
    m_pPass1ParameterSet->Bind(pCmdList, m_pPass1Pipeline);
    SetPipelineState(pCmdList, m_pPass1Pipeline);

    // 单线程调度
    Dispatch(pCmdList, 1, 1, 1);

    // Barrier
    Barrier barrier = Barrier::UAV(m_pChunkBuffer->GetResource());
    ResourceBarrier(pCmdList, 1, &barrier);
}
```

---

### Pass 2: Biome 分类与 Tile 处理

#### 输入
```cpp
// 来自 Pass 1
StructuredBuffer<ChunkData> g_ChunkBuffer;
StructuredBuffer<uint>      g_ChunkCountBuffer;
```

#### Compute Shader
```hlsl
// compute_biome_tiles.hlsl
[numthreads(8, 8, 1)]  // 每个 thread group 对应一个 chunk (对应 ChunkGrid 节点)
void CSBiomeTiles(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    // 读取 chunk 数据
    uint chunkIdx = gid.x;
    if (chunkIdx >= g_ChunkCountBuffer[0]) return;

    ChunkData chunk = g_ChunkBuffer[chunkIdx];
    int2 chunkGridPosition = chunk.position;

    // 每个 thread 对应一个 tile (8x8 = 64 tiles per chunk)
    int2 tileGridPosition = chunkGridPosition * tilesPerChunk + gtid.xy;
    float2 tileWorldPosition = tileGridPosition * tileSize;

    // 计算 biome weights
    float3 biomeWeights = GetBiomeWeights(tileWorldPosition + tileSize * 0.5);

    // 分类到 biome
    uint biome = biomeWeights.x > biomeWeights.y ?
                 (biomeWeights.x > biomeWeights.z ? 0 : 2) :
                 (biomeWeights.y > biomeWeights.z ? 1 : 2);

    // 视锥体裁剪
    AxisAlignedBoundingBox tileBoundingBox = GetGridBoundingBox(tileGridPosition, tileSize, -100, 300);
    bool isVisible = tileBoundingBox.IsVisible(ComputeClipPlanes());

    if (isVisible) {
        uint idx;
        if (biome == 0) {  // Mountain
            InterlockedAdd(g_MountainTileCountBuffer[0], 1, idx);
            g_MountainTileBuffer[idx].position = tileGridPosition;
        }
        else if (biome == 1) {  // Woodland
            InterlockedAdd(g_WoodlandTileCountBuffer[0], 1, idx);
            g_WoodlandTileBuffer[idx].position = tileGridPosition;
        }
        else {  // Grassland
            InterlockedAdd(g_GrasslandTileCountBuffer[0], 1, idx);
            g_GrasslandTileBuffer[idx].position = tileGridPosition;
        }
    }
}
```

#### 输出 Buffers
```cpp
struct TileData {
    int2 position;
    int2 padding;
};

// Biome-specific tile buffers
RWStructuredBuffer<TileData> g_MountainTileBuffer;   // 最多 65536
RWStructuredBuffer<TileData> g_WoodlandTileBuffer;   // 最多 65536
RWStructuredBuffer<TileData> g_GrasslandTileBuffer;  // 最多 65536

RWStructuredBuffer<uint> g_MountainTileCountBuffer;  // [0] = count
RWStructuredBuffer<uint> g_WoodlandTileCountBuffer;  // [0] = count
RWStructuredBuffer<uint> g_GrasslandTileCountBuffer; // [0] = count
```

#### CPU 调度代码
```cpp
void Pass2_BiomeTiles(CommandList* pCmdList)
{
    // 绑定输入
    m_pPass2ParameterSet->SetBufferSRV(m_pChunkBuffer, 0);
    m_pPass2ParameterSet->SetBufferSRV(m_pChunkCountBuffer, 1);

    // 绑定输出
    m_pPass2ParameterSet->SetBufferUAV(m_pMountainTileBuffer, 0);
    m_pPass2ParameterSet->SetBufferUAV(m_pWoodlandTileBuffer, 1);
    m_pPass2ParameterSet->SetBufferUAV(m_pGrasslandTileBuffer, 2);
    // ... count buffers

    m_pPass2ParameterSet->Bind(pCmdList, m_pPass2Pipeline);
    SetPipelineState(pCmdList, m_pPass2Pipeline);

    // 调度：每个 chunk 一个 thread group
    // ChunkCount 可能是 0-1024，所以最多 1024 个 thread groups
    // 需要从 GPU 读取 count，或使用保守估计
    Dispatch(pCmdList, 1024, 1, 1);  // 最坏情况

    // Barriers
    Barrier barriers[] = {
        Barrier::UAV(m_pMountainTileBuffer->GetResource()),
        Barrier::UAV(m_pWoodlandTileBuffer->GetResource()),
        Barrier::UAV(m_pGrasslandTileBuffer->GetResource()),
    };
    ResourceBarrier(pCmdList, 3, barriers);
}
```

---

### Pass 3: 实例收集与裁剪

这个 Pass 最复杂，需要处理所有 biome tiles 并收集渲染实例。

#### Pass 3a: Mountain Tile 处理

##### 输入
```cpp
StructuredBuffer<TileData> g_MountainTileBuffer;
StructuredBuffer<uint>     g_MountainTileCountBuffer;
```

##### Compute Shader
```hlsl
// compute_mountain_instances.hlsl
[numthreads(8, 8, 1)]  // 对应 MountainTile 的 thread group 大小
void CSMountainInstances(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    uint tileIdx = gid.x;
    if (tileIdx >= g_MountainTileCountBuffer[0]) return;

    TileData tile = g_MountainTileBuffer[tileIdx];
    int2 tileGridPosition = tile.position;
    float2 tileWorldPosition = tileGridPosition * tileSize;

    // 每个 thread 对应一个 detailed tile (8x8)
    int2 detailedTileGridPosition = tileGridPosition * detailedTilesPerTile + gtid.xy;
    float2 detailedTileWorldPosition = detailedTileGridPosition * detailedTileSize;
    float3 detailedTileCenterWorldPosition = GetTerrainPosition(detailedTileWorldPosition + detailedTileSize * 0.5);

    uint seed = CombineSeed(asuint(detailedTileGridPosition.x), asuint(detailedTileGridPosition.y));

    // === Rock 生成 (对应 biomes.hlsl:104-121) ===
    float3 terrainNormal = GetTerrainNormal(detailedTileWorldPosition);
    bool shouldGenerateRock = /* 条件检查 */;

    if (shouldGenerateRock) {
        uint idx;
        InterlockedAdd(g_RockCountBuffer[0], 1, idx);
        g_RockInstanceBuffer[idx].position = detailedTileCenterWorldPosition.xz;
    }

    // === Tree Cluster 生成 (对应 biomes.hlsl:81-101) ===
    // 使用 groupshared 计算 terrain gradient
    groupshared int terrainGradient;
    if (all(gtid == 0)) {
        terrainGradient = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    if (any(gtid == 0) || any(gtid == (detailedTilesPerTile - 1))) {
        float3 tileCenterWorldPosition = GetTerrainPosition(tileWorldPosition + tileSize * 0.5);
        float3 towardsCenter = tileCenterWorldPosition - detailedTileCenterWorldPosition;
        InterlockedAdd(terrainGradient, int(towardsCenter.y * 10.f));
    }

    GroupMemoryBarrierWithGroupSync();

    uint seedTile = CombineSeed(asuint(tileGridPosition.x), asuint(tileGridPosition.y));
    bool hasTreeCluster = (terrainGradient < 0) && (Random(seedTile, 97834) > 0.55);
    uint treeCount = hasTreeCluster * round(lerp(5, 10, Random(seedTile, 5614)));

    int linearThreadId = gtid.x + gtid.y * 8;
    if (linearThreadId < treeCount) {
        float3 tileCenterWorldPosition = GetTerrainPosition(tileWorldPosition + tileSize * 0.5);
        float angle = linearThreadId * (1.5f + Random(seedTile, 8437));
        float radius = linearThreadId * (1.f + Random(seedTile, 4742));
        float2 offset = float2(sin(angle), cos(angle)) * radius;

        uint idx;
        InterlockedAdd(g_PineTreeCountBuffer[0], 1, idx);
        g_PineTreeInstanceBuffer[idx].position = tileCenterWorldPosition.xz + offset;
    }
}
```

##### 输出 Buffers
```cpp
struct RockInstance {
    float2 position;    // XZ 位置
    float2 padding;
};

struct TreeInstance {
    float2 position;    // XZ 位置
    int    treeType;    // 0=Oak, 1=Pine
    int    padding;
};

RWStructuredBuffer<RockInstance> g_RockInstanceBuffer;      // 最多 65536 (每 tile 最多 64)
RWStructuredBuffer<TreeInstance> g_OakTreeInstanceBuffer;   // 最多 65536
RWStructuredBuffer<TreeInstance> g_PineTreeInstanceBuffer;  // 最多 65536

RWStructuredBuffer<uint> g_RockCountBuffer;
RWStructuredBuffer<uint> g_OakTreeCountBuffer;
RWStructuredBuffer<uint> g_PineTreeCountBuffer;
```

#### Pass 3b: Woodland Tile 处理

##### Compute Shader
```hlsl
// compute_woodland_instances.hlsl
[numthreads(8, 8, 1)]
void CSWoodlandInstances(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    uint tileIdx = gid.x;
    if (tileIdx >= g_WoodlandTileCountBuffer[0]) return;

    TileData tile = g_WoodlandTileBuffer[tileIdx];
    // ... 类似 MountainTile 的逻辑

    // === Sparse Grass 收集 (对应 biomes.hlsl:205-243) ===
    groupshared uint sparseGrassPatchCount;
    if (all(gtid == 0)) {
        sparseGrassPatchCount = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    bool hasSparseGrassOutput = /* 视锥体裁剪 && 距离裁剪 */;
    uint outputIndex = 0;

    if (hasSparseGrassOutput) {
        InterlockedAdd(sparseGrassPatchCount, 1, outputIndex);
    }

    GroupMemoryBarrierWithGroupSync();

    // 写入全局 buffer
    uint globalBaseIndex = 0;
    if (all(gtid == 0) && sparseGrassPatchCount > 0) {
        InterlockedAdd(g_SparseGrassCountBuffer[0], sparseGrassPatchCount, globalBaseIndex);
    }

    // 广播 globalBaseIndex 给所有 threads
    // (需要使用 groupshared 变量)
    groupshared uint sharedGlobalBaseIndex;
    if (all(gtid == 0)) {
        sharedGlobalBaseIndex = globalBaseIndex;
    }
    GroupMemoryBarrierWithGroupSync();

    if (hasSparseGrassOutput) {
        g_SparseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex].position = detailedTileGridPosition;
    }

    // === Mushroom 收集 (对应 biomes.hlsl:262-296) ===
    // ... 类似逻辑

    // === DetailedTile 输出 (对应 biomes.hlsl:300-312) ===
    bool hasDetailedTileOutput = /* 条件 */;
    if (hasDetailedTileOutput) {
        uint idx;
        InterlockedAdd(g_DetailedTileCountBuffer[0], 1, idx);
        g_DetailedTileBuffer[idx].position = detailedTileGridPosition;
    }
}
```

##### 输出 Buffers
```cpp
struct SparseGrassInstance {
    int2 position;      // 网格位置
    int2 padding;
};

struct MushroomInstance {
    float3 position;    // 世界位置
    float  padding;
};

RWStructuredBuffer<SparseGrassInstance> g_SparseGrassInstanceBuffer;  // 最多 65536
RWStructuredBuffer<MushroomInstance>    g_MushroomInstanceBuffer;     // 最多 65536*3
RWStructuredBuffer<TileData>            g_DetailedTileBuffer;         // 最多 65536

RWStructuredBuffer<uint> g_SparseGrassCountBuffer;
RWStructuredBuffer<uint> g_MushroomCountBuffer;
RWStructuredBuffer<uint> g_DetailedTileCountBuffer;
```

#### Pass 3c: Grassland Tile 处理

##### Compute Shader
```hlsl
// compute_grassland_instances.hlsl
[numthreads(8, 8, 1)]
void CSGrasslandInstances(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    // ... 类似 WoodlandTile

    // === Butterfly 收集 ===
    // === Flower 收集 ===
    // === Bee 收集 ===
    // === Sparse Grass 收集 ===
    // === DetailedTile 输出 ===
}
```

##### 输出 Buffers
```cpp
struct InsectInstance {
    float3 position;
    float  padding;
};

struct FlowerInstance {
    float2 position;
    float2 padding;
};

RWStructuredBuffer<InsectInstance> g_ButterflyInstanceBuffer;  // 最多 65536
RWStructuredBuffer<InsectInstance> g_BeeInstanceBuffer;        // 最多 65536
RWStructuredBuffer<FlowerInstance> g_FlowerInstanceBuffer;     // 最多 65536*12
```

#### Pass 3d: DetailedTile 处理

##### Compute Shader
```hlsl
// compute_detailed_tile_instances.hlsl
[numthreads(16, 16, 1)]  // 对应 DetailedTile 的 256 threads
void CSDetailedTileInstances(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    uint tileIdx = gid.x;
    if (tileIdx >= g_DetailedTileCountBuffer[0]) return;

    TileData tile = g_DetailedTileBuffer[tileIdx];

    // === Dense Grass 收集 (对应 biomes.hlsl:546-629) ===
    groupshared uint denseGrassPatchCount;
    if (all(gtid == 0)) {
        denseGrassPatchCount = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    // 每个 thread 对应一个 grass patch
    int2 threadGridPosition = tileGridPosition * grassPatchesPerDetailedTile + gtid.xy;
    float2 threadWorldPosition = (threadGridPosition + GetGrassOffset(threadGridPosition)) * grassSpacing;

    float3 patchPosition = GetTerrainPosition(threadWorldPosition);
    float3 patchNormal = GetTerrainNormal(threadWorldPosition);

    bool hasOutput = /* 视锥体裁剪 && 距离裁剪 && 坡度检查 */;

    float dist = distance(patchPosition, GetCameraPosition());
    bool hasSplitOutput = lerp(32.f, 2., pow(saturate(dist / (denseGrassMaxDistance * 1.05)), 0.75)) > 16.f;

    uint outputIndex = 0;
    if (hasOutput) {
        InterlockedAdd(denseGrassPatchCount, hasSplitOutput ? 2 : 1, outputIndex);
    }

    GroupMemoryBarrierWithGroupSync();

    // 写入全局 buffer
    uint globalBaseIndex = 0;
    if (all(gtid == 0) && denseGrassPatchCount > 0) {
        InterlockedAdd(g_DenseGrassCountBuffer[0], denseGrassPatchCount, globalBaseIndex);
    }

    groupshared uint sharedGlobalBaseIndex;
    if (all(gtid == 0)) {
        sharedGlobalBaseIndex = globalBaseIndex;
    }
    GroupMemoryBarrierWithGroupSync();

    if (hasOutput) {
        float grassHeight = /* 计算高度 */;

        g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex].position = patchPosition;
        g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex].height = grassHeight;
        g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex].bladeOffset = 0;

        if (hasSplitOutput) {
            g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex + 1].position = patchPosition;
            g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex + 1].height = grassHeight;
            g_DenseGrassInstanceBuffer[sharedGlobalBaseIndex + outputIndex + 1].bladeOffset = 1;
        }
    }
}
```

##### 输出 Buffers
```cpp
struct DenseGrassInstance {
    float3 position;
    float  height;
    uint   bladeOffset;
    uint3  padding;
};

RWStructuredBuffer<DenseGrassInstance> g_DenseGrassInstanceBuffer;  // 最多 1000000
RWStructuredBuffer<uint>               g_DenseGrassCountBuffer;
```

#### CPU 调度代码
```cpp
void Pass3_InstanceCollection(CommandList* pCmdList)
{
    // Pass 3a: Mountain Tiles
    {
        m_pPass3aMountainParameterSet->Bind(pCmdList, m_pPass3aMountainPipeline);
        SetPipelineState(pCmdList, m_pPass3aMountainPipeline);

        // 调度：每个 mountain tile 一个 thread group
        // 保守估计或从 GPU 读取 count
        Dispatch(pCmdList, 65536, 1, 1);  // 最坏情况

        Barrier barriers[] = {
            Barrier::UAV(m_pRockInstanceBuffer->GetResource()),
            Barrier::UAV(m_pPineTreeInstanceBuffer->GetResource()),
        };
        ResourceBarrier(pCmdList, 2, barriers);
    }

    // Pass 3b: Woodland Tiles
    {
        m_pPass3bWoodlandParameterSet->Bind(pCmdList, m_pPass3bWoodlandPipeline);
        SetPipelineState(pCmdList, m_pPass3bWoodlandPipeline);
        Dispatch(pCmdList, 65536, 1, 1);

        Barrier barriers[] = {
            Barrier::UAV(m_pSparseGrassInstanceBuffer->GetResource()),
            Barrier::UAV(m_pMushroomInstanceBuffer->GetResource()),
            Barrier::UAV(m_pDetailedTileBuffer->GetResource()),
        };
        ResourceBarrier(pCmdList, 3, barriers);
    }

    // Pass 3c: Grassland Tiles
    {
        m_pPass3cGrasslandParameterSet->Bind(pCmdList, m_pPass3cGrasslandPipeline);
        SetPipelineState(pCmdList, m_pPass3cGrasslandPipeline);
        Dispatch(pCmdList, 65536, 1, 1);

        Barrier barriers[] = {
            Barrier::UAV(m_pButterflyInstanceBuffer->GetResource()),
            Barrier::UAV(m_pBeeInstanceBuffer->GetResource()),
            Barrier::UAV(m_pFlowerInstanceBuffer->GetResource()),
        };
        ResourceBarrier(pCmdList, 3, barriers);
    }

    // Pass 3d: DetailedTile Processing
    {
        m_pPass3dDetailedTileParameterSet->Bind(pCmdList, m_pPass3dDetailedTilePipeline);
        SetPipelineState(pCmdList, m_pPass3dDetailedTilePipeline);
        Dispatch(pCmdList, 65536, 1, 1);

        Barrier barrier = Barrier::UAV(m_pDenseGrassInstanceBuffer->GetResource());
        ResourceBarrier(pCmdList, 1, &barrier);
    }
}
```

---

### Pass 4: 构建 ExecuteIndirect 命令

#### 输入
```cpp
// 所有 count buffers from Pass 3
StructuredBuffer<uint> g_TerrainCountBuffer;
StructuredBuffer<uint> g_DenseGrassCountBuffer;
StructuredBuffer<uint> g_SparseGrassCountBuffer;
// ... 其他 count buffers
```

#### Compute Shader
```hlsl
// compute_build_commands.hlsl
[numthreads(1, 1, 1)]
void CSBuildCommands()
{
    uint commandIndex = 0;

    // === Terrain Draw Command ===
    if (g_TerrainCountBuffer[0] > 0) {
        D3D12_DISPATCH_MESH_ARGUMENTS args;
        args.ThreadGroupCountX = g_TerrainCountBuffer[0];
        args.ThreadGroupCountY = 1;
        args.ThreadGroupCountZ = 1;

        g_CommandBuffer[commandIndex] = args;
        g_CommandTypeBuffer[commandIndex] = COMMAND_TYPE_TERRAIN;
        commandIndex++;
    }

    // === Dense Grass Draw Command ===
    if (g_DenseGrassCountBuffer[0] > 0) {
        D3D12_DISPATCH_MESH_ARGUMENTS args;
        args.ThreadGroupCountX = g_DenseGrassCountBuffer[0];
        args.ThreadGroupCountY = 1;
        args.ThreadGroupCountZ = 1;

        g_CommandBuffer[commandIndex] = args;
        g_CommandTypeBuffer[commandIndex] = COMMAND_TYPE_DENSE_GRASS;
        commandIndex++;
    }

    // === Sparse Grass Draw Command ===
    // (需要特殊处理，因为有多个 thread groups per patch)
    if (g_SparseGrassCountBuffer[0] > 0) {
        D3D12_DISPATCH_MESH_ARGUMENTS args;
        args.ThreadGroupCountX = g_SparseGrassCountBuffer[0];
        args.ThreadGroupCountY = sparseGrassThreadGroupsPerRecord;  // 8
        args.ThreadGroupCountZ = 1;

        g_CommandBuffer[commandIndex] = args;
        g_CommandTypeBuffer[commandIndex] = COMMAND_TYPE_SPARSE_GRASS;
        commandIndex++;
    }

    // === Tree Draw Commands ===
    // 需要先运行 GenerateTree compute pass 生成 spline data

    // === Insect Draw Commands ===
    if (g_BeeCountBuffer[0] > 0) {
        D3D12_DISPATCH_MESH_ARGUMENTS args;
        args.ThreadGroupCountX = g_BeeCountBuffer[0];
        args.ThreadGroupCountY = 1;
        args.ThreadGroupCountZ = 1;

        g_CommandBuffer[commandIndex] = args;
        g_CommandTypeBuffer[commandIndex] = COMMAND_TYPE_BEE;
        commandIndex++;
    }

    // ... 其他对象类型

    g_TotalCommandCountBuffer[0] = commandIndex;
}
```

#### 输出 Buffers
```cpp
// 命令类型枚举
#define COMMAND_TYPE_TERRAIN       0
#define COMMAND_TYPE_DENSE_GRASS   1
#define COMMAND_TYPE_SPARSE_GRASS  2
#define COMMAND_TYPE_SPLINE        3
#define COMMAND_TYPE_BEE           4
#define COMMAND_TYPE_BUTTERFLY     5
#define COMMAND_TYPE_FLOWER        6
#define COMMAND_TYPE_MUSHROOM      7

struct DrawCommand {
    D3D12_DISPATCH_MESH_ARGUMENTS args;
};

RWStructuredBuffer<DrawCommand> g_CommandBuffer;      // 最多 20 个命令
RWStructuredBuffer<uint>        g_CommandTypeBuffer;  // 对应每个命令的类型
RWStructuredBuffer<uint>        g_TotalCommandCountBuffer;  // [0] = 总命令数
```

#### CPU 调度代码
```cpp
void Pass4_BuildCommands(CommandList* pCmdList)
{
    m_pPass4ParameterSet->Bind(pCmdList, m_pPass4Pipeline);
    SetPipelineState(pCmdList, m_pPass4Pipeline);

    Dispatch(pCmdList, 1, 1, 1);

    Barrier barrier = Barrier::UAV(m_pCommandBuffer->GetResource());
    ResourceBarrier(pCmdList, 1, &barrier);
}
```

---

### Pass 5: ExecuteIndirect 批量绘制

这个 Pass 不需要 compute shader，而是使用 D3D12 的 ExecuteIndirect 功能批量调度 Mesh Shaders。

#### 方案 A: 多次 ExecuteIndirect 调用 (简单，但更多 API 开销)

```cpp
void Pass5A_ExecuteIndirectDraw(CommandList* pCmdList)
{
    // 开始光栅化
    BeginRaster(pCmdList, 3, m_pGBufferRasterViews.data(), m_pGBufferDepthRasterView, nullptr);
    SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

    ID3D12GraphicsCommandList6* cmdList6;
    pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

    // === 绘制地形 ===
    {
        // 绑定地形 Mesh Shader PSO
        cmdList6->SetPipelineState(m_pTerrainMeshPSO);

        // 绑定地形 root signature 和参数
        cmdList6->SetGraphicsRootSignature(m_pTerrainRootSignature->GetImpl()->DX12RootSignature());
        cmdList6->SetGraphicsRootShaderResourceView(0, m_pChunkBuffer->GetResource()->GetGPUVirtualAddress());
        cmdList6->SetGraphicsRootConstantBufferView(1, /* camera data */);

        // ExecuteIndirect
        cmdList6->ExecuteIndirect(
            m_pDispatchMeshCommandSignature,     // Command Signature
            1,                                     // MaxCommandCount
            m_pCommandBuffer->GetResource(),      // ArgumentBuffer
            0 * sizeof(DrawCommand),              // ArgumentBufferOffset (index 0)
            m_pChunkCountBuffer->GetResource(),   // CountBuffer
            0                                      // CountBufferOffset
        );
    }

    // === 绘制密集草地 ===
    {
        cmdList6->SetPipelineState(m_pDenseGrassMeshPSO);
        cmdList6->SetGraphicsRootSignature(m_pDenseGrassRootSignature->GetImpl()->DX12RootSignature());
        cmdList6->SetGraphicsRootShaderResourceView(0, m_pDenseGrassInstanceBuffer->GetResource()->GetGPUVirtualAddress());
        cmdList6->SetGraphicsRootConstantBufferView(1, /* camera data */);

        cmdList6->ExecuteIndirect(
            m_pDispatchMeshCommandSignature,
            1,
            m_pCommandBuffer->GetResource(),
            1 * sizeof(DrawCommand),              // 命令索引 1
            m_pDenseGrassCountBuffer->GetResource(),
            0
        );
    }

    // === 绘制稀疏草地 ===
    {
        cmdList6->SetPipelineState(m_pSparseGrassMeshPSO);
        cmdList6->SetGraphicsRootSignature(m_pSparseGrassRootSignature->GetImpl()->DX12RootSignature());
        cmdList6->SetGraphicsRootShaderResourceView(0, m_pSparseGrassInstanceBuffer->GetResource()->GetGPUVirtualAddress());

        cmdList6->ExecuteIndirect(
            m_pDispatchMeshCommandSignature,
            1,
            m_pCommandBuffer->GetResource(),
            2 * sizeof(DrawCommand),              // 命令索引 2
            m_pSparseGrassCountBuffer->GetResource(),
            0
        );
    }

    // === 绘制蜜蜂 ===
    {
        cmdList6->SetPipelineState(m_pBeeMeshPSO);
        cmdList6->SetGraphicsRootSignature(m_pInsectRootSignature->GetImpl()->DX12RootSignature());
        cmdList6->SetGraphicsRootShaderResourceView(0, m_pBeeInstanceBuffer->GetResource()->GetGPUVirtualAddress());

        cmdList6->ExecuteIndirect(
            m_pDispatchMeshCommandSignature,
            1,
            m_pCommandBuffer->GetResource(),
            4 * sizeof(DrawCommand),
            m_pBeeCountBuffer->GetResource(),
            0
        );
    }

    // ... 其他对象类型

    cmdList6->Release();
    EndRaster(pCmdList, nullptr);
}
```

#### 方案 B: 单次 Multi-Draw ExecuteIndirect (高级，更高效)

需要使用 Multi-Draw Indirect 扩展或自定义 command signature。

```cpp
// Command Signature 定义
D3D12_INDIRECT_ARGUMENT_DESC argumentDescs[2];
argumentDescs[0].Type = D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;
argumentDescs[0].Constant.RootParameterIndex = 0;  // PSO index
argumentDescs[0].Constant.DestOffsetIn32BitValues = 0;
argumentDescs[0].Constant.Num32BitValuesToSet = 1;

argumentDescs[1].Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

D3D12_COMMAND_SIGNATURE_DESC commandSignatureDesc = {};
commandSignatureDesc.ByteStride = sizeof(MultiDrawCommand);
commandSignatureDesc.NumArgumentDescs = 2;
commandSignatureDesc.pArgumentDescs = argumentDescs;

struct MultiDrawCommand {
    uint psoIndex;  // 用于切换 PSO
    D3D12_DISPATCH_MESH_ARGUMENTS args;
};
```

---

### Pass 5 补充: Mesh Shader 修改

所有 Mesh Shaders 需要修改为从 Instance Buffer 读取数据，而不是从 InputRecord。

#### 示例: Terrain Mesh Shader

```hlsl
// mesh_terrain_instanced.hlsl
struct TerrainInstance {
    int2 chunkGridPosition;
    int  levelOfDetail;
    // ... 其他数据
};

StructuredBuffer<TerrainInstance> g_TerrainInstanceBuffer : register(t0);

[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void TerrainMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,  // gid 现在是 instance index
    out indices uint3 tris[128],
    out vertices TransformedVertex verts[81])
{
    // 读取实例数据
    TerrainInstance instance = g_TerrainInstanceBuffer[gid];

    // 复制原 terrainrenderer.hlsl 的逻辑
    const int2 chunkGridPosition = instance.chunkGridPosition;
    const int levelOfDetail = instance.levelOfDetail;

    // ... 顶点和索引生成逻辑保持不变
}
```

#### 示例: Dense Grass Mesh Shader

```hlsl
// mesh_dense_grass_instanced.hlsl
struct DenseGrassInstance {
    float3 position;
    float  height;
    uint   bladeOffset;
};

StructuredBuffer<DenseGrassInstance> g_DenseGrassInstanceBuffer : register(t0);

[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void DenseGrassMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    out indices uint3 tris[numOutputTriangles],
    out vertices GrassVertex verts[numOutputVertices])
{
    // 读取实例数据
    DenseGrassInstance instance = g_DenseGrassInstanceBuffer[gid];

    const float3 patchCenter = instance.position;
    const float  patchHeight = instance.height;
    const uint   bladeOffset = instance.bladeOffset;

    // ... 复制原 densegrassmeshshader.hlsl 的逻辑
}
```

---

## 4. Buffer 设计

### 4.1 Buffer 大小估算

基于最坏情况 (1024 chunks, 所有可见):

| Buffer 名称 | 元素类型 | 最大数量 | 每元素大小 | 总大小 (MB) |
|------------|---------|---------|-----------|------------|
| ChunkBuffer | ChunkData | 1,024 | 16 bytes | 0.016 |
| ChunkCountBuffer | uint | 1 | 4 bytes | 0.000004 |
| MountainTileBuffer | TileData | 65,536 | 16 bytes | 1.0 |
| WoodlandTileBuffer | TileData | 65,536 | 16 bytes | 1.0 |
| GrasslandTileBuffer | TileData | 65,536 | 16 bytes | 1.0 |
| DetailedTileBuffer | TileData | 65,536 | 16 bytes | 1.0 |
| TerrainInstanceBuffer | ChunkData | 1,024 | 16 bytes | 0.016 |
| DenseGrassInstanceBuffer | DenseGrassInstance | 1,000,000 | 32 bytes | 30.5 |
| SparseGrassInstanceBuffer | SparseGrassInstance | 100,000 | 16 bytes | 1.5 |
| RockInstanceBuffer | RockInstance | 10,000 | 16 bytes | 0.15 |
| OakTreeInstanceBuffer | TreeInstance | 10,000 | 16 bytes | 0.15 |
| PineTreeInstanceBuffer | TreeInstance | 10,000 | 16 bytes | 0.15 |
| BeeInstanceBuffer | InsectInstance | 10,000 | 16 bytes | 0.15 |
| ButterflyInstanceBuffer | InsectInstance | 10,000 | 16 bytes | 0.15 |
| FlowerInstanceBuffer | FlowerInstance | 100,000 | 16 bytes | 1.5 |
| MushroomInstanceBuffer | MushroomInstance | 10,000 | 16 bytes | 0.15 |
| CommandBuffer | DrawCommand | 20 | 16 bytes | 0.00032 |
| **总计** | | | | **~38 MB** |

### 4.2 Work Graph Backing Memory 对比

Work Graph 的 Backing Memory 大小由驱动动态计算，通常在 **10-50 MB** 范围内，取决于：
- 节点数量
- 最大并发 records
- 硬件实现

Execute Indirect 方案需要 **~38 MB** 预分配内存，相对接近但稍高。

### 4.3 优化策略

1. **动态分配**: 使用 ring buffer 或 frame-based allocation
2. **压缩数据**: 使用更紧凑的数据结构 (如 half float)
3. **分帧更新**: 不需要每帧清空所有 buffer
4. **层级裁剪**: 更激进的视锥体和距离裁剪

---

## 5. 性能对比分析

### 5.1 理论性能对比

| 指标 | Work Graph | Execute Indirect |
|------|-----------|------------------|
| **GPU 同步点** | 0 (硬件自动) | 4-5 个 UAV Barriers |
| **CPU API 调用** | 1 (DispatchGraph) | ~25 (4 Compute Dispatches + ~20 ExecuteIndirect) |
| **内存带宽** | 低 (优化的 Backing Memory) | 中等 (多次读写 Instance Buffers) |
| **GPU 占用** | 最优 (硬件调度器) | 良好 (多个 Compute Passes 可并行) |
| **灵活性** | 极高 (动态图拓扑) | 中等 (固定 Pass 顺序) |
| **调试难度** | 高 (无法检查中间状态) | 低 (可 readback 所有 buffers) |
| **硬件兼容性** | 低 (Work Graphs Tier 1.1+) | 高 (Mesh Shader + ExecuteIndirect) |

### 5.2 实测性能估算

假设场景: 1080p, 1024 visible chunks, 100K grass instances

| 阶段 | Work Graph (μs) | Execute Indirect (μs) | 差异 |
|------|----------------|----------------------|------|
| 视锥体裁剪 | ~50 (内置) | ~100 (Pass 1) | +50 μs |
| Biome 分类 | ~100 (内置) | ~200 (Pass 2) | +100 μs |
| 实例收集 | ~500 (内置) | ~800 (Pass 3a-3d) | +300 μs |
| 命令构建 | 0 (硬件) | ~50 (Pass 4) | +50 μs |
| 绘制调度 | ~10 (1 call) | ~100 (20 calls) | +90 μs |
| UAV Barriers | 0 | ~50 (5 barriers) | +50 μs |
| **总计** | **~660 μs** | **~1300 μs** | **+97% 开销** |

**结论**: Execute Indirect 方案预计比 Work Graph 慢约 **2 倍**，但在 1080p@60fps 预算 (16.7ms) 下仍可接受。

### 5.3 优化机会

1. **异步 Compute**: Pass 1-4 可在前一帧的渲染期间执行
2. **减少 Barriers**: 合并某些 Passes，减少同步点
3. **Multi-Draw Indirect**: 使用单次 ExecuteIndirect 调用所有对象
4. **GPU-Driven Culling**: 在 GPU 端进行更多裁剪，减少实例数量

---

## 6. 实现路线图

### 阶段 1: 基础框架 (1-2 周)
- [ ] 创建所有 Buffer 资源
- [ ] 实现 Pass 1: 视锥体裁剪
- [ ] 实现 Pass 4: 命令构建
- [ ] 实现 Pass 5: 地形绘制 (仅地形)
- [ ] 验证基本流程可行

### 阶段 2: Biome 系统 (2-3 周)
- [ ] 实现 Pass 2: Biome 分类
- [ ] 实现 Pass 3a: Mountain Tile 处理
- [ ] 实现 Pass 3b: Woodland Tile 处理
- [ ] 实现 Pass 3c: Grassland Tile 处理
- [ ] 测试多 biome 场景

### 阶段 3: 草地渲染 (1-2 周)
- [ ] 实现 Pass 3d: DetailedTile 处理
- [ ] 修改 DenseGrassMeshShader 读取 Instance Buffer
- [ ] 修改 SparseGrassMeshShader 读取 Instance Buffer
- [ ] 集成到 Pass 5
- [ ] 性能测试

### 阶段 4: 其他对象 (2-3 周)
- [ ] 实现 Tree/Rock 生成 (需要额外 Compute Pass)
- [ ] 实现 Insect 渲染 (Bee, Butterfly)
- [ ] 实现 Flower 渲染
- [ ] 实现 Mushroom 渲染
- [ ] 完整场景测试

### 阶段 5: 优化 (1-2 周)
- [ ] 实现异步 Compute
- [ ] 优化 Barrier 位置
- [ ] 实现 Multi-Draw Indirect
- [ ] 性能 profiling 和调优
- [ ] 与 Work Graph 性能对比

### 阶段 6: 文档与发布 (1 周)
- [ ] 完善代码注释
- [ ] 编写技术文档
- [ ] 准备演示场景
- [ ] 代码审查与清理

**总计**: 8-13 周 (约 2-3 个月)

---

## 7. 技术难点与解决方案

### 难点 1: GroupNodeOutputRecords 的模拟

**问题**: Work Graph 的 `GroupNodeOutputRecords` 允许整个 thread group 协作输出单个 record。Execute Indirect 需要手动实现这种聚合逻辑。

**解决方案**:
```hlsl
// 使用 groupshared 计数器和两阶段写入
groupshared uint localCount;
groupshared uint globalBaseIndex;

// Phase 1: 本地计数
if (all(gtid == 0)) {
    localCount = 0;
}
GroupMemoryBarrierWithGroupSync();

uint localIndex = 0;
if (hasOutput) {
    InterlockedAdd(localCount, 1, localIndex);
}

GroupMemoryBarrierWithGroupSync();

// Phase 2: 分配全局索引
if (all(gtid == 0) && localCount > 0) {
    InterlockedAdd(g_GlobalCountBuffer[0], localCount, globalBaseIndex);
}

GroupMemoryBarrierWithGroupSync();

// Phase 3: 写入全局 buffer
if (hasOutput) {
    g_InstanceBuffer[globalBaseIndex + localIndex] = myData;
}
```

### 难点 2: Coalescing Nodes 的模拟

**问题**: Work Graph 的 coalescing nodes (如 GenerateOakTree) 会自动将多个 input records 合并到一个 thread group。Execute Indirect 需要额外的 pass。

**解决方案**:
```cpp
// 新增 Pass: Tree/Rock Spline 生成
void PassTreeGeneration(CommandList* pCmdList)
{
    // Compute Shader: 读取 TreeInstanceBuffer，生成 SplineDataBuffer
    // 每个 thread group 处理 32 个树实例

    uint treeCount = ReadCountFromGPU(m_pOakTreeCountBuffer);
    uint threadGroups = (treeCount + 31) / 32;

    Dispatch(pCmdList, threadGroups, 1, 1);
}
```

### 难点 3: 动态调度网格

**问题**: Work Graph 的 `SV_DispatchGrid` 字段由上游节点动态设置。Execute Indirect 需要在 GPU 端构建命令。

**解决方案**: 已在 Pass 4 中实现，使用 Compute Shader 构建 `D3D12_DISPATCH_MESH_ARGUMENTS`。

### 难点 4: 多层级依赖

**问题**: Work Graph 自动处理节点间依赖 (如 ChunkGrid → Tile → DetailedTile)。Execute Indirect 需要显式调度顺序。

**解决方案**: 严格按照拓扑顺序执行 Passes，使用 UAV Barriers 同步。

---

## 8. 调试与验证策略

### 8.1 逐步验证

1. **Pass 1 验证**: Readback `ChunkCountBuffer`，检查 chunk 数量是否合理
2. **Pass 2 验证**: Readback biome tile counts，确认分类正确
3. **Pass 3 验证**: Readback instance counts，对比 Work Graph 的统计数据
4. **Pass 4 验证**: Readback `CommandBuffer`，检查调度参数
5. **Pass 5 验证**: 使用 PIX/RenderDoc 捕获帧，检查绘制调用

### 8.2 对比测试

创建 debug mode，同时运行 Work Graph 和 Execute Indirect，对比：
- 实例数量
- 顶点/三角形统计
- 渲染结果 (像素差异)

### 8.3 性能 Profiling

使用 PIX 分析:
- 每个 Pass 的 GPU 时间
- UAV Barrier 的开销
- ExecuteIndirect 的调度时间
- 内存带宽使用

---

## 9. 总结

### 优势
- ✅ **更高兼容性**: 适用于不支持 Work Graphs 的硬件
- ✅ **更好调试性**: 可检查所有中间 buffer
- ✅ **更灵活控制**: 可在 CPU 端干预调度

### 劣势
- ❌ **性能损失**: 约 2 倍的 GPU 时间开销
- ❌ **代码复杂度**: 需要手动管理 5 个 Passes 和 15+ 个 Buffers
- ❌ **内存占用**: 需要预分配约 38 MB 的 GPU 内存

### 适用场景
- 不支持 Work Graphs 的硬件 (NVIDIA, Intel 早期 GPU)
- 需要精确控制渲染流程的场景
- 研究和学习 GPU-Driven Rendering 技术

---

**文档版本**: v1.0
**创建日期**: 2026-01-14
**作者**: Claude Sonnet 4.5
**许可**: 与项目主许可一致 (MIT License)
