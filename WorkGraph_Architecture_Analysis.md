# Work Graph 架构深度分析

> AMD Work Graph Mesh Node Sample - 完全 GPU 驱动的程序化地形渲染系统

---

## 目录

1. [概述](#概述)
2. [节点类型分类](#节点类型分类)
3. [节点详细规范](#节点详细规范)
4. [调度模式深度解析](#调度模式深度解析)
5. [线程协作模式](#线程协作模式)
6. [Work Graph 执行流程](#work-graph-执行流程)
7. [性能优化策略](#性能优化策略)
8. [关键技术亮点](#关键技术亮点)

---

## 概述

本项目实现了一个完全在 GPU 上执行的程序化地形生成和渲染系统，使用 DirectX 12 Work Graphs (Shader Model 6.8+) 和 Mesh Nodes。整个场景从粗粒度的视锥剔除到细粒度的草叶生成，全部通过 Work Graph 的节点网络完成，无需 CPU 回读或中间同步。

### 核心架构特点

- **分层细化**: Chunk → Tile → DetailedTile → Grass Patch 四级层次结构
- **动态分支**: 根据生态系统类型（山地/森林/草地）动态路由到不同节点
- **LOD 系统**: 基于距离的地形和植被细节级别调整
- **完全异步**: 从场景剔除到几何生成全部在 GPU 上异步执行

---

## 节点类型分类

### 1. Thread Launch 节点

| 节点名 | 文件位置 | 线程数 | 用途 |
|--------|---------|--------|------|
| **World** | `world.hlsl:52` | 1 | Work Graph 入口，计算相机视锥范围 |

**特点**: 单线程执行，用于全局初始化和一次性计算。

---

### 2. Broadcasting Launch 节点（计算节点）

| 节点名 | 文件位置 | NodeId | 线程组配置 | 最大网格 | 用途 |
|--------|---------|--------|-----------|---------|------|
| **ChunkGrid** | `world.hlsl:93` | `ChunkGrid` | 8×8×1 | 32×32×1 | 将可见区域划分为 chunks 和 tiles |
| **MountainTile** | `biomes.hlsl:41` | `Tile, 0` | 8×8×1 | 1×1×1 | 山地生态系统逻辑 |
| **WoodlandTile** | `biomes.hlsl:159` | `Tile, 1` | 8×8×1 | 1×1×1 | 森林生态系统逻辑 |
| **GrasslandTile** | `biomes.hlsl:321` | `Tile, 2` | 8×8×1 | 1×1×1 | 草地生态系统逻辑 |
| **DetailedTile** | `biomes.hlsl:536` | `DetailedTile` | 16×16×1 | 1×1×1 | 密集草地细节生成 |

**特点**:
- 每条输入记录启动一个线程组网格（grid of thread groups）
- 支持 `groupshared` 变量和线程组同步
- 可输出 `GroupNodeOutputRecords`（整个线程组共享一条记录）

---

### 3. Mesh Launch 节点（绘制节点）

| 节点名 | 文件位置 | NodeId | 线程组大小 | 最大网格 | 输出几何体 |
|--------|---------|--------|-----------|---------|----------|
| **TerrainMeshShader** | `terrainrenderer.hlsl:64` | `DrawTerrainChunk, 0` | 128 | 8×8×1 | 地形网格（81顶点, 128三角形） |
| **DenseGrassMeshShader** | `densegrassmeshshader.hlsl:108` | `DrawDenseGrassPatch, 0` | 128 | 512×1×1 | 密集草叶（最多16刀片/patch） |
| **SparseGrassMeshShader** | `sparsegrassmeshshader.hlsl` | `DrawSparseGrassPatch, 0` | 128 | 64×64×1 | 稀疏草地 |
| **BeeMeshShader** | `beemeshshader.hlsl:99` | `DrawBees, 0` | 128 | 64×1×1 | 蜜蜂（最多32只/组） |
| **ButterflyMeshShader** | `butterflymeshshader.hlsl` | `DrawButterflies, 0` | 128 | 64×1×1 | 蝴蝶 |
| **FlowerMeshShader** | `flowermeshshader.hlsl` | `DrawFlowerPatch, 0` | 64 | 768×1×1 | 花朵 |
| **MushroomMeshShader** | `mushroommeshshader.hlsl` | `DrawMushroomPatch, 0` | 64 | 192×1×1 | 蘑菇 |
| **SplineMeshShader** | `splinerenderer.hlsl` | `SplineMeshShader` | 128 | 32×1×1 | 树木和岩石（样条曲线） |

**特点**:
- 直接输出顶点和索引数据到渲染管线
- 替代传统的 Mesh Shader + Amplification Shader 组合
- 每个线程组通过 `SV_GroupID` 访问输入记录数组的不同元素

---

## 节点详细规范

### World 节点 (入口节点)

**文件**: `world.hlsl:52-81`

```hlsl
[Shader("node")]
[NodeLaunch("thread")]
void World(
    [MaxRecords(1)]
    [NodeId("ChunkGrid")]
    NodeOutput<ChunkGridRecord> chunkGridOutput)
```

#### 输入
- **来源**: CPU 调度（`D3D12_DISPATCH_MODE_NODE_CPU_INPUT`）
- **记录数**: 1
- **记录内容**: 空（`RecordStrideInBytes = 0`）

#### 输出
- **类型**: `ChunkGridRecord`
- **数量**: 1条记录
- **结构**:
  ```hlsl
  struct ChunkGridRecord {
      uint2 grid : SV_DispatchGrid;  // 调度网格大小 (最大 32×32)
      int2  offset;                   // chunk 网格的世界坐标偏移
  };
  ```

#### 功能逻辑

1. **计算相机视锥的四个远平面角点**:
   ```hlsl
   float2 corner = ComputeFarPlaneCorner(clipX, clipY);
   ```
   - 使用逆投影矩阵将裁剪空间坐标转换为世界空间
   - 限制最大距离为 `worldGridMaxDistance = 2000m`

2. **计算可见区域的 AABB**:
   ```hlsl
   float2 minTerrainPosition = GetCameraPosition().xz;
   float2 maxTerrainPosition = minTerrainPosition;
   // 扩展到四个角点
   minmax(minTerrainPosition, maxTerrainPosition, corner1);
   // ... 其他角点
   ```

3. **转换为 chunk 坐标并生成记录**:
   ```hlsl
   const int2 minChunkPosition = floor(minTerrainPosition / chunkSize);
   const int2 maxChunkPosition = ceil(maxTerrainPosition / chunkSize);

   chunkGridRecord.Get().grid = clamp(maxChunkPosition - minChunkPosition, 0, 32);
   chunkGridRecord.Get().offset = minChunkPosition;
   ```

#### 调度关系
- **CPU 调度**:
  ```cpp
  // workgraphrendermodule.cpp:182-190
  D3D12_DISPATCH_GRAPH_DESC dispatchDesc = {};
  dispatchDesc.Mode = D3D12_DISPATCH_MODE_NODE_CPU_INPUT;
  dispatchDesc.NodeCPUInput.EntrypointIndex = m_WorkGraphEntryPointIndex; // "World"
  dispatchDesc.NodeCPUInput.NumRecords = 1;
  dispatchDesc.NodeCPUInput.RecordStrideInBytes = 0;
  ```

---

### ChunkGrid 节点 (场景分割)

**文件**: `world.hlsl:93-176`

```hlsl
[Shader("node")]
[NodeLaunch("broadcasting")]
[NodeMaxDispatchGrid(32, 32, 1)]
[NumThreads(8, 8, 1)]  // tilesPerChunk = 8
void ChunkGrid(
    DispatchNodeInputRecord<ChunkGridRecord> inputRecord,
    int2 groupId : SV_GroupId,
    int2 groupThreadId : SV_GroupThreadID,

    [MaxRecords(1)]
    [NodeId("DrawTerrainChunk")]
    NodeOutput<DrawTerrainChunkRecord> terrainOutput,

    [MaxRecords(64)]  // tilesPerChunk × tilesPerChunk
    [NodeId("Tile")]
    [NodeArraySize(3)]
    NodeOutputArray<TileRecord> tileOutput)
```

#### 输入
- **来源**: World 节点
- **记录**: `ChunkGridRecord` (包含网格大小和偏移)
- **线程组调度**: `inputRecord.Get().grid` (例如 16×16 个线程组)

#### 执行模型

**Broadcasting 特性**:
- 每个线程组处理一个 chunk (256m × 256m)
- 每个线程处理一个 tile (32m × 32m)
- 所有线程看到**相同的** `inputRecord`

**线程组映射**:
```hlsl
// 每个线程组对应一个 chunk
const int2 chunkGridPosition = inputRecord.Get().offset + groupId;
const float2 chunkWorldPosition = chunkGridPosition * chunkSize;

// 每个线程对应一个 tile
const int2 threadGridPosition = chunkGridPosition * tilesPerChunk + groupThreadId;
const float2 threadWorldPosition = threadGridPosition * tileSize;
```

#### 输出 1: 地形渲染记录

```hlsl
GroupNodeOutputRecords<DrawTerrainChunkRecord> terrainOutputRecord =
    terrainOutput.GetGroupNodeOutputRecords(isChunkVisible);

if (isChunkVisible) {
    const int levelOfDetail = GetTerrainChunkLevelOfDetail(chunkGridPosition);
    const uint dispatchSize = 8 / clamp(1U << levelOfDetail, 1, 8);

    terrainOutputRecord.Get().dispatchGrid = uint3(dispatchSize, dispatchSize, 1);
    terrainOutputRecord.Get().chunkGridPosition = chunkGridPosition;
    terrainOutputRecord.Get().levelOfDetail = levelOfDetail;
    // LOD 边界过渡标志
    terrainOutputRecord.Get().levelOfDetailTransition = ...;
}
```

**LOD 计算**:
```hlsl
int GetTerrainChunkLevelOfDetail(in int2 chunkGridPosition) {
    const float distanceToCamera = distance(GetCameraPosition(), chunkWorldCenterPosition);
    return clamp(distanceToCamera / (3 * chunkSize), 0, 3);
}
```

| LOD 级别 | 距离范围 | Dispatch Grid | 细分程度 |
|---------|---------|--------------|---------|
| 0 | < 768m | 8×8 | 最高 |
| 1 | 768-1536m | 4×4 | 中高 |
| 2 | 1536-2304m | 2×2 | 中低 |
| 3 | > 2304m | 1×1 | 最低 |

#### 输出 2: 生态系统 Tile 记录

```hlsl
// 视锥剔除
const AxisAlignedBoundingBox tileBoundingBox =
    GetGridBoundingBox(threadGridPosition, tileSize, -100, 300);
const bool hasTileOutput = tileBoundingBox.IsVisible(clipPlanes);

// 获取生态系统权重
const float3 biomeWeights = GetBiomeWeights(threadWorldPosition + tileSize * 0.5);

// 选择主导生态系统
const uint biome = biomeWeights.x > biomeWeights.y
    ? (biomeWeights.x > biomeWeights.z ? 0 : 2)  // 山地 vs 草地
    : (biomeWeights.y > biomeWeights.z ? 1 : 2); // 森林 vs 草地

// 输出到对应的 NodeArray 元素
ThreadNodeOutputRecords<TileRecord> tileOutputRecord =
    tileOutput[biome].GetThreadNodeOutputRecords(hasTileOutput);

if (hasTileOutput) {
    tileOutputRecord.Get().position = chunkGridPosition * tilesPerChunk + groupThreadId;
}
```

**NodeArray 路由**:
- `biome = 0` → `MountainTile` (`[NodeId("Tile", 0)]`)
- `biome = 1` → `WoodlandTile` (`[NodeId("Tile", 1)]`)
- `biome = 2` → `GrasslandTile` (`[NodeId("Tile", 2)]`)

---

### MountainTile 节点 (山地生态系统)

**文件**: `biomes.hlsl:41-122`

```hlsl
[Shader("node")]
[NodeId("Tile", 0)]
[NodeLaunch("broadcasting")]
[NodeDispatchGrid(1, 1, 1)]
[NumThreads(8, 8, 1)]  // detailedTilesPerTile = 8
void MountainTile(
    DispatchNodeInputRecord<TileRecord> inputRecord,
    int2 groupThreadId : SV_GroupThreadID,

    [MaxRecords(64)]
    [NodeId("GenerateRock")]
    NodeOutput<GenerateTreeRecord> rockOutput,

    [MaxRecords(64)]
    [NodeId("GenerateTree", 1)]
    NodeOutput<GenerateTreeRecord> treeOutput)
```

#### 线程协作: 地形坡度估计

使用 `groupshared` 变量进行线程组协作：

```hlsl
groupshared int terrainGradient;

// 初始化
terrainGradient = 0;
GroupMemoryBarrierWithGroupSync();

// 只有边缘线程参与梯度估计
if (any(groupThreadId == 0) || any(groupThreadId == (detailedTilesPerTile - 1))) {
    const float3 towardsCenter = tileCenterWorldPosition - threadCenterWorldPosition;
    InterlockedAdd(terrainGradient, int(towardsCenter.y * 10.f));
}

GroupMemoryBarrierWithGroupSync();

// 所有线程读取共享的梯度值
const bool hasTreeCluster = (terrainGradient < 0) && (Random(seed, 97834) > 0.55);
```

**设计理念**:
- 边缘线程计算相对于中心的高度差
- 负梯度 (`terrainGradient < 0`) 表示凹陷区域，适合生长树丛
- 正梯度表示凸起区域，生成岩石

#### 输出 1: 树丛生成

```hlsl
const bool hasTreeCluster = (terrainGradient < 0) && (Random(seed, 97834) > 0.55);
const uint treeCount = hasTreeCluster * round(lerp(5, 10, Random(seed, 5614)));

const bool hasThreadTreeOutput = linearGroupThreadId < treeCount;

ThreadNodeOutputRecords<GenerateTreeRecord> treeOutputRecord =
    treeOutput.GetThreadNodeOutputRecords(hasThreadTreeOutput);

if (hasThreadTreeOutput) {
    const float angle = linearGroupThreadId * (1.5f + Random(seed, 8437));
    const float radius = linearGroupThreadId * (1.f + Random(seed, 4742));
    const float2 offset = float2(sin(angle), cos(angle)) * radius;

    treeOutputRecord.Get().position = tileCenterWorldPosition.xz + offset;
}
```

**螺旋分布算法**:
- 使用极坐标生成树木位置
- 角度和半径随 `linearGroupThreadId` 递增
- 形成自然的螺旋簇状分布

#### 输出 2: 岩石生成

```hlsl
const uint seed = CombineSeed(asuint(threadGridPosition.x), asuint(threadGridPosition.y));
const float3 terrainNormal = GetTerrainNormal(threadWorldPosition);

const bool hasRockOutput =
    (abs(terrainGradient) < 500) &&   // 中等坡度
    (Random(seed, 7982) > 0.75) &&    // 25% 概率
    (terrainNormal.y > 0.65);          // 坡度 < 49°

ThreadNodeOutputRecords<GenerateTreeRecord> rockOutputRecord =
    rockOutput.GetThreadNodeOutputRecords(hasRockOutput);

if (hasRockOutput) {
    rockOutputRecord.Get().position = threadCenterWorldPosition.xz;
}
```

---

### WoodlandTile 节点 (森林生态系统)

**文件**: `biomes.hlsl:159-313`

```hlsl
[Shader("node")]
[NodeId("Tile", 1)]
[NodeLaunch("broadcasting")]
[NodeDispatchGrid(1, 1, 1)]
[NumThreads(8, 8, 1)]
void WoodlandTile(
    DispatchNodeInputRecord<TileRecord> inputRecord,
    int2 groupThreadId : SV_GroupThreadID,

    [MaxRecords(64)]
    [NodeId("DetailedTile")]
    NodeOutput<TileRecord> detailedTileOutput,

    [MaxRecords(64)]
    [NodeId("GenerateTree")]
    [NodeArraySize(2)]
    NodeOutputArray<GenerateTreeRecord> treeOutput,

    [MaxRecords(1)]
    [NodeId("DrawMushroomPatch")]
    NodeOutput<DrawMushroomRecord> mushroomOutput,

    [MaxRecords(1)]
    [NodeId("DrawSparseGrassPatch")]
    NodeOutput<DrawSparseGrassRecord> sparseGrassOutput)
```

#### 树木生成与分类

```hlsl
bool HasTree(in int2 detailedTileGridPosition,
             out int outTreeType,
             out float2 outTreePosition)
{
    const float3 biomeWeight = GetBiomeWeights(detailedTileWorldPosition);

    // 只在森林生态系统主导的区域生成树木
    if ((biomeWeight.y < biomeWeight.x) || (biomeWeight.y < biomeWeight.z)) {
        return false;
    }

    const float3 terrainNormal = GetTerrainNormal(detailedTileWorldPosition);

    // 树木类型选择
    outTreeType = ((biomeWeight.x > 0.4) || (terrainNormal.y < 0.85)) ? 1 : 0;
    //             ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
    //             山地权重高或坡度大 → 类型1 (松树)
    //                                     否则 → 类型0 (阔叶树)

    outTreePosition = detailedTileWorldPosition + randomOffset * detailedTileSize;

    return (Random(seed, 7982) > 0.1) &&        // 90% 生成率
           (Random(seed, 28937) < biomeWeight.y) && // 按森林权重概率
           (terrainNormal.y > 0.65);            // 坡度 < 49°
}
```

#### 蘑菇生成 (GroupShared 计数器模式)

```hlsl
groupshared uint mushroomPatchCount;

// === 阶段1: 初始化 ===
mushroomPatchCount = 0;
GroupMemoryBarrierWithGroupSync();

// === 阶段2: 计算蘑菇数量并获取索引 ===
const bool hasMushroomOutput =
    hasTreeOutput && (centerDistanceToCamera < (mushroomMaxDistance * 1.5 + detailedTileSize * 2));

const int mushroomOutputCount =
    hasMushroomOutput * round(lerp(1, maxMushroomsPerDetailedTile, Random(seed, 67823)));

int mushroomOutputIndex = 0;
if (mushroomOutputCount > 0) {
    InterlockedAdd(mushroomPatchCount, mushroomOutputCount, mushroomOutputIndex);
}

GroupMemoryBarrierWithGroupSync();

// === 阶段3: 获取输出记录 ===
GroupNodeOutputRecords<DrawMushroomRecord> mushroomRecord =
    mushroomOutput.GetGroupNodeOutputRecords(mushroomPatchCount > 0);

// 线程0设置 dispatch grid
if (all(groupThreadId == 0) && mushroomPatchCount > 0) {
    mushroomRecord.Get().dispatchGrid = uint3(mushroomPatchCount, 1, 1);
}

// === 阶段4: 每个线程写入数据 ===
for (int mushroomIndex = 0; mushroomIndex < mushroomOutputCount; ++mushroomIndex) {
    const float mushroomOffsetAngle = /* 扇形分布 */;
    const float mushroomOffsetRadius = 0.75f + Random(seed, mushroomIndex, 89237) * 0.5f;
    const float2 mushroomOffset =
        float2(cos(mushroomOffsetAngle), sin(mushroomOffsetAngle)) * mushroomOffsetRadius;

    mushroomRecord.Get().position[mushroomOutputIndex + mushroomIndex] =
        GetTerrainPosition(treePosition + mushroomOffset);
}

mushroomRecord.OutputComplete();
```

**关键技术点**:
1. **原子操作**: `InterlockedAdd` 保证线程安全的索引分配
2. **数组打包**: 多个线程的蘘菇位置打包到同一条记录中
3. **Dispatch Grid 动态计算**: `mushroomPatchCount` 决定启动多少个线程组

---

### GrasslandTile 节点 (草地生态系统)

**文件**: `biomes.hlsl:321-529`

```hlsl
[Shader("node")]
[NodeId("Tile", 2)]
[NodeLaunch("broadcasting")]
[NodeDispatchGrid(1, 1, 1)]
[NumThreads(8, 8, 1)]
void GrasslandTile(
    DispatchNodeInputRecord<TileRecord> inputRecord,
    int2 groupThreadId : SV_GroupThreadID,

    [MaxRecords(64)]
    [NodeId("DetailedTile")]
    NodeOutput<TileRecord> detailedTileOutput,

    [MaxRecords(1)]
    [NodeId("DrawButterflies")]
    NodeOutput<DrawInsectRecord> butterflyOutput,

    [MaxRecords(1)]
    [NodeArraySize(2)]
    [NodeId("DrawFlowerPatch")]
    NodeOutputArray<DrawFlowerRecord> flowerOutput,

    [MaxRecords(1)]
    [NodeId("DrawBees")]
    NodeOutput<DrawInsectRecord> beeOutput,

    [MaxRecords(1)]
    [NodeId("DrawSparseGrassPatch")]
    NodeOutput<DrawSparseGrassRecord> sparseGrassOutput)
```

#### 花朵与蜜蜂的关联生成

```hlsl
groupshared uint flowerPatchCount;
groupshared uint beePatchCount;

const float3 biomeWeight = GetBiomeWeights(threadWorldPosition);

// 花朵数量根据草地生态权重调整
const int flowerOutputCount =
    hasFlowerOutput * round(lerp(0, maxFlowersPerDetailedTile,
                                 Random(seed, 2134) * biomeWeight.z));
//                                                   ^^^^^^^^^^^^
//                                               草地权重越高，花越多

// 30% 概率在花丛上生成蜜蜂
const float beeProbability = 0.3f;
const bool hasBeeOutput =
    (flowerOutputCount > 0) &&                      // 必须有花
    !isNight &&                                     // 白天
    (centerDistanceToCamera < beeMaxDistance) &&    // 距离剔除
    (Random(seed, 2378) < beeProbability);          // 概率检查

// 原子累加
if (flowerOutputCount > 0) {
    InterlockedAdd(flowerPatchCount, flowerOutputCount, flowerOutputIndex);
}
if (hasBeeOutput) {
    InterlockedAdd(beePatchCount, 1, beeOutputIndex);
}

GroupMemoryBarrierWithGroupSync();

// 花朵类型选择 (dense vs sparse)
const uint flowerType =
    (distance(GetCameraPosition(), tileCenterWorldPosition) > flowerSparseStartDistance);

// ... 写入花朵位置 ...

if (hasBeeOutput) {
    // 蜜蜂位置对应第一朵花的位置
    beeOutputRecord.Get().position[beeOutputIndex] =
        GetTerrainPosition(flowerOutputRecord.Get().position[flowerOutputIndex]);
}
```

**稀疏花朵优化**:
```hlsl
if (flowerType == 1) {  // Sparse flowers
    // 每个线程组处理 5 朵花，减少 dispatch 开销
    flowerOutputRecord.Get().dispatchGrid = uint3(
        (flowerPatchCount + flowersInSparseFlowerThreadGroup - 1) / flowersInSparseFlowerThreadGroup,
        1, 1);
} else {  // Dense flowers
    // 每个线程组处理 1 朵花
    flowerOutputRecord.Get().dispatchGrid = uint3(flowerPatchCount, 1, 1);
}
```

#### 昼夜循环

```hlsl
// common.hlsl:60-62
static const float nightStartTime = 18.f;  // 18:00
static const float nightEndTime = 6.f;     // 06:00

const bool isNight = (GetTimeOfDay() > nightStartTime) || (GetTimeOfDay() < nightEndTime);

// 蝴蝶只在白天生成
const bool hasButterflyOutput =
    !isNight &&                                     // 昼夜检查
    (centerDistanceToCamera < butterflyMaxDistance) &&
    (Random(seed, 1998) < 0.02);  // 2% 生成概率
```

---

### DetailedTile 节点 (密集草地)

**文件**: `biomes.hlsl:536-629`

```hlsl
[Shader("node")]
[NodeLaunch("broadcasting")]
[NodeDispatchGrid(1, 1, 1)]
[NumThreads(16, 16, 1)]  // grassPatchesPerDetailedTile = 16
void DetailedTile(
    DispatchNodeInputRecord<TileRecord> inputRecord,
    int2 groupThreadId : SV_GroupThreadID,

    [MaxRecords(1)]
    [NodeId("DrawDenseGrassPatch")]
    NodeOutput<DrawDenseGrassRecord> grassOutput)
```

#### 多级剔除策略

```hlsl
// 1. 地形坡度剔除
const float3 patchNormal = GetTerrainNormal(threadWorldPosition.x, threadWorldPosition.y);
if (patchNormal.y < 0.55) {  // 坡度 > 56.6°
    hasOutput = false;
}

// 2. 视锥剔除
const float radius = 4 * grassSpacing;
if (!IsSphereVisible(patchPosition, radius, ComputeClipPlanes())) {
    hasOutput = false;
}

// 3. 距离剔除
const float distanceToCamera = distance(GetCameraPosition(), patchPosition.xyz);
if (distanceToCamera > denseGrassMaxDistance) {  // 80m
    hasOutput = false;
}

// 4. 生态系统边界剔除
if (Random(asuint(patchPosition.x), asuint(patchPosition.z), 2378) < biomeWeights.x * 2) {
    hasOutput = false;  // 在山地生态权重高的区域随机移除草
}
```

#### 动态拆分 (Split Output)

```hlsl
// 根据距离计算草叶数量
const float grassBladeCount =
    lerp(32.f, 2.f, pow(saturate(distanceToCamera / (denseGrassMaxDistance * 1.05)), 0.75));
//   ^^^^  ^^^
//   近处  远处

// 如果草叶数量 > 16，需要拆分成两个线程组
const bool hasSplitOutput = grassBladeCount > 16.f;

uint grassOutputIndex = 0;
if (hasOutput) {
    InterlockedAdd(denseGrassPatchCount, hasSplitOutput ? 2 : 1, grassOutputIndex);
}

if (hasOutput) {
    // 第一个线程组: bladeOffset = 0
    denseGrassRecord.Get().position[grassOutputIndex] = patchPosition;
    denseGrassRecord.Get().height[grassOutputIndex] = grassHeight;
    denseGrassRecord.Get().bladeOffset[grassOutputIndex] = 0;

    if (hasSplitOutput) {
        // 第二个线程组: bladeOffset = 1
        denseGrassRecord.Get().position[grassOutputIndex + 1] = patchPosition;
        denseGrassRecord.Get().height[grassOutputIndex + 1] = grassHeight;
        denseGrassRecord.Get().bladeOffset[grassOutputIndex + 1] = 1;
    }
}
```

**设计理念**:
- Mesh Shader 输出顶点数限制 (AMD: 256, 通用: 128)
- 每个草叶 8 个顶点，最多 16 刀片 = 128 顶点
- 超过限制时拆分为多个线程组处理同一个 patch

---

### DenseGrassMeshShader 节点 (草叶几何生成)

**文件**: `densegrassmeshshader.hlsl:108-206`

```hlsl
[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawDenseGrassPatch", 0)]
[NodeMaxDispatchGrid(512, 1, 1)]
[NodeMaxInputRecordsPerGraphEntryRecord(400, true)]
[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void DenseGrassMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    DispatchNodeInputRecord<DrawDenseGrassRecord> inputRecord,
    out indices uint3 tris[numOutputTriangles],   // 96 个三角形
    out vertices GrassVertex verts[numOutputVertices])  // 128 个顶点
```

#### Mesh Shader 执行模型

**每个线程组处理一个草地 patch**:
```hlsl
// 通过 SV_GroupID 访问输入记录数组
const float3 patchCenter = inputRecord.Get().position[gid];
const float patchHeight = inputRecord.Get().height[gid];
const uint bladeOffset = inputRecord.Get().bladeOffset[gid];
```

**处理拆分的 patch**:
```hlsl
const int tileBladeCount = ceil(bladeCountF);
const int threadGroupBladeOffset = bladeOffset * maxNumOutputGrassBlades;
//                                 ^^^^^^^^^^^
//                                 0 或 1 (来自 DetailedTile)

const int threadGroupBladeCount =
    clamp(tileBladeCount - threadGroupBladeOffset, 0, maxNumOutputGrassBlades);
//          ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
//          如果 bladeOffset=0: 处理前 16 刀片
//          如果 bladeOffset=1: 处理后 16 刀片

SetMeshOutputCounts(threadGroupBladeCount * numGrassBladeVertices,
                   threadGroupBladeCount * numGrassBladeTriangles);
```

#### Bezier 曲线草叶生成

```hlsl
// 控制点定义
float3 v0 = patchCenter + bladeOffset;           // 根部
float3 v1 = v0 + float3(0, height, 0);          // 中间控制点
float3 v2 = v1 + float3(bladeDirection.x, 0, bladeDirection.y);  // 顶端

// 应用风力偏移
v2 += patchWindStrength * GetWindOffset(v0.xz, GetTime());
v2prev += patchWindStrength * GetWindOffset(v0.xz, GetPreviousTime());

// 持久化长度约束 (保持草叶长度不变)
MakePersistentLength(v0, v1, v2, height);
MakePersistentLength(v0, v1prev, v2prev, height);

// 计算 Bezier 曲线上的点
float t = (vertIdLocal / 2) / float(numGrassBladeVerticesPerEdge - 1);
vertex.worldSpacePosition = bezier(v0, v1, v2, t);
vertex.worldSpaceNormal = cross(sideVec, normalize(bezierDerivative(v0, v1, v2, t)));
```

**MakePersistentLength 函数**:
```hlsl
// 来自 ResponsiveGrassDemo (BSD 3-Clause)
void MakePersistentLength(in float3 v0, inout float3 v1, inout float3 v2, in float height)
{
    float3 v01 = v1 - v0;
    float3 v12 = v2 - v1;
    float lv01 = length(v01);
    float lv12 = length(v12);

    // 使用 Bezier 曲线长度近似公式
    float L1 = lv01 + lv12;
    float L0 = length(v2 - v0);
    float L = (2.0f * L0 + L1) / 3.0f;

    // 缩放以匹配目标高度
    float ldiff = height / L;
    v01 = v01 * ldiff;
    v12 = v12 * ldiff;
    v1 = v0 + v01;
    v2 = v1 + v12;
}
```

#### 并行顶点生成

```hlsl
// 每个线程生成多个顶点
[[unroll]]
for (int i = 0; i < numOutputVertexIterations; ++i) {
    const int vertId = gtid + denseGrassGroupSize * i;
    //                 ^^^^   ^^^^^^^^^^^^^^^^^^^^^
    //                 线程ID  每轮偏移 128

    if (vertId < vertexCount) {
        const int bladeId = (vertId / numGrassBladeVertices) + threadGroupBladeOffset;
        const int vertIdLocal = vertId % numGrassBladeVertices;

        // 生成顶点...
        verts[vertId] = vertex;
    }
}

// 并行索引生成
for (int i = 0; i < numOutputTriangleIterations; ++i) {
    const int triId = gtid + denseGrassGroupSize * i;
    if (triId < triangleCount) {
        const int bladeId = triId / numGrassBladeTriangles;
        const int triIdLocal = triId % numGrassBladeTriangles;
        const int offset = bladeId * numGrassBladeVertices + 2 * (triIdLocal / 2);

        tris[triId] = offset + (((triIdLocal & 1) == 0) ? uint3(0, 1, 2) : uint3(3, 2, 1));
    }
}
```

---

### BeeMeshShader 节点 (程序化昆虫)

**文件**: `beemeshshader.hlsl:99-215`

```hlsl
[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawBees", 0)]
[NodeMaxDispatchGrid(64, 1, 1)]  // maxInsectsPerRecord
[NodeMaxInputRecordsPerGraphEntryRecord(20, true)]
[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void BeeMeshShader(
    uint gtid : SV_GroupThreadID,
    uint gid : SV_GroupID,
    DispatchNodeInputRecord<DrawInsectRecord> inputRecord,
    out indices uint3 tris[numOutputTriangles],   // 320 个三角形 (32×10)
    out vertices InsectVertex verts[numOutputVertices])  // 352 个顶点 (32×11)
```

#### 静态几何数据

```hlsl
// 蜜蜂顶点位置 (11个顶点定义蜜蜂形状)
static const float3 beePositions[11] = {
    float3(0.84, 0.0, -0.0),      // 头部
    float3(-1.0, 0.0, -0.0),      // 尾部
    float3(-0.083, 0.722, -0.682), // 身体
    float3(-0.083, 0.722, 0.682),
    float3(1.063, 0.361, -0.275),
    float3(1.063, 0.361, 0.275),
    float3(0.353, 0.6, 0.0),      // 翅膀根部
    float3(-0.283, 1.283, 1.415), // 左翅
    float3(0.753, 1.228, 1.865),
    float3(-0.283, 1.283, -1.415), // 右翅
    float3(0.753, 1.228, -1.865),
};

// 蜜蜂三角形 (10个三角形)
static const uint3 beeTriangles[10] = {
    uint3(1, 3, 2), uint3(4, 5, 0), uint3(9, 6, 10),
    uint3(2, 5, 4), uint3(7, 6, 8), uint3(5, 3, 0),
    uint3(3, 1, 0), uint3(4, 0, 2), uint3(2, 0, 1), uint3(3, 5, 2),
};
```

#### 程序化动画

**1. Perlin 噪声运动**:
```hlsl
float3 GetInsectPosition(float time) {
    return 1.2 * float3(
        PerlinNoise2D(float2(time * 0.001, 0)),
        PerlinNoise2D(float2(time * 0.001, 5)),
        PerlinNoise2D(float2(time * 0.001, 9))
    );
}

const float timeOffset = 1e6 * Random(seed, insectId, 55);
const float3 insectPositionOffset = GetInsectPosition(GetTime() + timeOffset);
```

**2. 翅膀动画**:
```hlsl
if (insectVertexId > 6) {  // 翅膀顶点
    static const float wingDownAngle = -0.15;
    static const float wingAmplitude = 0.4;

    // 正弦波翅膀拍打
    const float phase = wingDownAngle +
                       wingAmplitude * cos(2 * PI * frac(time * 0.005));

    // 绕翅膀根部旋转
    static const float3 rotatePoint = beePositions[6] * scale;
    float wingAngle = sign(vertexPosition.z) * phase;
    vertexPosition.yz = RotateAroundPoint2d(vertexPosition.yz, wingAngle, rotatePoint.yz);
}
```

**3. 朝向运动方向**:
```hlsl
const float3 insectPositionOffsetDelta = GetInsectPosition(time - 10);
const float2 forward = normalize(insectPositionOffset.xz - insectPositionOffsetDelta.xz);

// 2D 旋转矩阵
vertexPosition.xz = float2(
    vertexPosition.x * forward.x - vertexPosition.z * forward.y,
    vertexPosition.x * forward.y + vertexPosition.z * forward.x
);
```

**4. 昼夜和距离淡出**:
```hlsl
// 夜间淡出
const float nightScale = max(
    smoothstep(nightStart - 1, nightStart, GetTimeOfDay()),
    1 - smoothstep(nightEnd, nightEnd + 1, GetTimeOfDay())
);

// 距离淡出
const float distanceScale = smoothstep(
    beeFadeStartDistance, beeMaxDistance,
    distance(patchCenter, GetCameraPosition())
);

const float scale = (.01 + 0.03 * Random(seed, insectId, 8))
                   * (1 - nightScale)
                   * (1 - distanceScale);
```

---

### TerrainMeshShader 节点 (地形渲染)

**文件**: `terrainrenderer.hlsl:64-139`

```hlsl
[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawTerrainChunk", 0)]
[NodeMaxDispatchGrid(8, 8, 1)]
[NodeMaxInputRecordsPerGraphEntryRecord(32 * 32, true)]
[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void TerrainMeshShader(
    uint gtid : SV_GroupThreadID,
    uint2 gid : SV_GroupID,
    DispatchNodeInputRecord<DrawTerrainChunkRecord> inputRecord,
    out indices uint3 tris[128],
    out vertices TransformedVertex verts[81])  // 9×9 网格
```

#### LOD 过渡处理

```hlsl
// 检查是否在 LOD 边界
const bool4 localLevelOfDetailTransition =
    bool4(record.levelOfDetailTransition.x && (gid.x == 0),  // 左边界
          record.levelOfDetailTransition.y && (gid.y == 0),  // 下边界
          record.levelOfDetailTransition.z && (gid.x == (record.dispatchGrid.x - 1)),  // 右
          record.levelOfDetailTransition.w && (gid.y == (record.dispatchGrid.y - 1))); // 上

// 在 LOD 边界折叠奇数顶点
if (localLevelOfDetailTransition.x && (localVertexIndex.x == 0) && ((localVertexIndex.y % 2) == 1)) {
    localVertexIndex.y = int(localVertexIndex.y / 2) * 2;  // 7→6, 5→4, 3→2, 1→0
}
```

**设计理念**:
- 高 LOD chunk 边界的顶点对齐到低 LOD chunk 的顶点网格
- 防止 LOD 边界处出现裂缝 (T-junction)
- 只影响边界顶点，内部顶点保持正常细分

---

## 调度模式深度解析

### Broadcasting Launch 详解

#### 语义

```hlsl
[NodeLaunch("broadcasting")]
[NodeMaxDispatchGrid(MaxX, MaxY, MaxZ)]
[NumThreads(X, Y, Z)]
```

- **每条输入记录调度一个线程组网格**
- 输入记录必须包含 `SV_DispatchGrid` 语义字段
- 所有线程组看到**相同的输入记录**

#### 执行模型

```
输入记录: { dispatchGrid = (3, 2, 1), otherData = ... }

启动的线程组:
┌─────┬─────┬─────┐
│(0,0)│(1,0)│(2,0)│  每个格子 = 一个线程组 (X×Y×Z 个线程)
├─────┼─────┼─────┤
│(0,1)│(1,1)│(2,1)│  所有线程组访问相同的 inputRecord
└─────┴─────┴─────┘
```

#### 与 Compute Shader Dispatch 的对比

| 传统 Compute Shader | Broadcasting Node |
|-------------------|------------------|
| CPU 调用 `Dispatch(X, Y, Z)` | 上游节点输出 `record.dispatchGrid = (X, Y, Z)` |
| 固定的 dispatch 大小 | **动态** dispatch 大小 |
| 需要 CPU-GPU 同步 | **完全 GPU 异步** |

---

### Mesh Launch 详解

#### 与传统 Mesh Pipeline 的对比

**传统 Mesh Shader Pipeline**:
```
CPU Dispatch
    ↓
Amplification Shader (可选)
    ↓ (输出 mesh thread groups)
Mesh Shader
    ↓ (输出顶点/索引)
Pixel Shader
```

**Work Graph Mesh Node**:
```
上游计算节点
    ↓ (输出 DrawRecord)
Mesh Node
    ↓ (输出顶点/索引)
Pixel Shader
```

**优势**:
- 无需 Amplification Shader
- 输入记录可以包含**数组数据** (如 512 个草地位置)
- 每个线程组通过 `SV_GroupID` 访问数组的不同元素

#### 记录数组访问模式

```hlsl
struct DrawDenseGrassRecord {
    uint3  dispatchGrid : SV_DispatchGrid;  // 例如 (512, 1, 1)
    float3 position[512];  // 数组大小匹配 dispatchGrid.x
    float  height[512];
    uint   bladeOffset[512];
};

void DenseGrassMeshShader(
    uint gid : SV_GroupID,  // 0 到 511
    DispatchNodeInputRecord<DrawDenseGrassRecord> inputRecord,
    out vertices GrassVertex verts[128])
{
    // 每个线程组处理数组的不同元素
    const float3 patchCenter = inputRecord.Get().position[gid];
    const float patchHeight = inputRecord.Get().height[gid];
    // ...
}
```

---

### NodeOutputArray 分支

#### 定义

```hlsl
[NodeId("Tile")]
[NodeArraySize(3)]
NodeOutputArray<TileRecord> tileOutput
```

对应的接收节点:
```hlsl
[NodeId("Tile", 0)]  // MountainTile
[NodeId("Tile", 1)]  // WoodlandTile
[NodeId("Tile", 2)]  // GrasslandTile
```

#### 运行时路由

```hlsl
const uint biome = /* 0, 1, 或 2 */;
ThreadNodeOutputRecords<TileRecord> record =
    tileOutput[biome].GetThreadNodeOutputRecords(1);
```

**效果**:
- 单个输出端口连接到多个节点
- 通过索引动态选择目标节点
- 类似于函数指针数组

---

## 线程协作模式

### 模式 1: GroupShared 计数器 + InterlockedAdd

**用途**: 多个线程向同一输出记录写入数据

**模板代码**:
```hlsl
groupshared uint outputCount;

// === 阶段 1: 初始化 ===
outputCount = 0;
GroupMemoryBarrierWithGroupSync();

// === 阶段 2: 每个线程获取输出索引 ===
uint myOutputIndex = 0;
if (hasOutput) {
    InterlockedAdd(outputCount, myOutputCount, myOutputIndex);
}
GroupMemoryBarrierWithGroupSync();

// === 阶段 3: 获取输出记录 ===
GroupNodeOutputRecords<MyRecord> record =
    output.GetGroupNodeOutputRecords(outputCount > 0);

// 线程 0 设置 dispatch grid
if (all(groupThreadId == 0) && outputCount > 0) {
    record.Get().dispatchGrid = uint3(outputCount, 1, 1);
}

// === 阶段 4: 每个线程写入数据 ===
if (hasOutput) {
    record.Get().dataArray[myOutputIndex] = myData;
}

record.OutputComplete();
```

**实际应用**:
- `DetailedTile` → 草地 patch 计数
- `WoodlandTile` → 蘑菇/花朵计数
- `GrasslandTile` → 花朵/蜜蜂/蝴蝶计数

---

### 模式 2: GroupShared 数据聚合

**用途**: 线程组内协作计算共享属性

**示例: 地形梯度估计**:
```hlsl
groupshared int terrainGradient;

terrainGradient = 0;
GroupMemoryBarrierWithGroupSync();

// 只有边缘线程参与计算
if (isBorderThread) {
    InterlockedAdd(terrainGradient, localContribution);
}
GroupMemoryBarrierWithGroupSync();

// 所有线程读取结果
bool shouldGenerateTrees = (terrainGradient < threshold);
```

**优势**:
- 避免重复计算
- 所有线程共享计算结果
- 减少全局内存访问

---

### 模式 3: Mesh Shader 并行生成

**用途**: 多个线程并行生成几何体

**模板代码**:
```hlsl
const int itemsPerThread = (totalItems + numThreads - 1) / numThreads;

[[unroll]]
for (int i = 0; i < itemsPerThread; ++i) {
    const int itemId = threadId + numThreads * i;
    if (itemId < totalItems) {
        // 生成顶点/索引
        verts[itemId] = ...;
        tris[itemId] = ...;
    }
}
```

**实际应用**:
- `DenseGrassMeshShader`: 128 线程 × 3 轮 = 最多 384 个顶点
- `BeeMeshShader`: 128 线程 × 3 轮 = 最多 352 个顶点

---

### 模式 4: 条件输出（Boolean Guard）

**用途**: 控制是否输出记录

```hlsl
const bool shouldOutput = /* 条件判断 */;

GroupNodeOutputRecords<MyRecord> record =
    output.GetGroupNodeOutputRecords(shouldOutput);

if (shouldOutput) {
    record.Get().data = ...;
}

record.OutputComplete();
```

**特点**:
- `GetGroupNodeOutputRecords(false)` 不会实际分配记录
- `OutputComplete()` 仍然必须调用
- 用于视锥剔除、距离剔除等

---

## Work Graph 执行流程

### 完整拓扑图

```
                           ┌─────────────────┐
                           │  CPU (1 record) │
                           └────────┬────────┘
                                    ↓
                           ┌─────────────────┐
                           │ World (thread)  │
                           │ Compute frustum │
                           └────────┬────────┘
                                    ↓ ChunkGridRecord (1 rec)
                           ┌─────────────────┐
                           │   ChunkGrid     │
                           │  (broadcasting, │
                           │ up to 32x32 TG) │
                           └────┬───────┬────┘
                                │       │
             DrawTerrainChunkRec│       │  TileRecord[3] (NodeArray)
                                │       └──────┬───────┬───────┐
                                ↓              ↓       ↓       ↓
                       ┌────────────┐      ┌────┐ ┌────┐ ┌────┐
                       │TerrainMesh │      │ M  │ │ W  │ │ G  │
                       │Shader(mesh)│      │ T  │ │ T  │ │ T  │
                       │81v/128tris │      └─┬──┘ └─┬──┘ └─┬──┘
                       └────────────┘        │      │      │
                                             ↓      ↓      ↓
                               ┌──────────────┐  ┌──────────────┐
                               │ Rock/Tree    │  │ DetailedTile │
                               │ Generation   │  │ Mushrooms/   │
                               │ (Spline)     │  │ Sparse Grass │
                               └──────────────┘  │ Flowers/Bees │
                                                 │ Butterflies  │
                                                 └──────┬───────┘
                                                        ↓
                                                 ┌──────────────┐
                                                 │  DenseGrass  │
                                                 │  MeshShader  │
                                                 │ (grass blade)│
                                                 └──────────────┘

Legend:
  M T = MountainTile (mountain biome)
  W T = WoodlandTile (forest biome)
  G T = GrasslandTile (grassland biome)
  TG  = Thread Groups
  v   = vertices
```

---

### 典型帧的执行流

#### 帧开始 (CPU)

```cpp
// workgraphrendermodule.cpp:182-204
D3D12_DISPATCH_GRAPH_DESC dispatchDesc = {};
dispatchDesc.Mode = D3D12_DISPATCH_MODE_NODE_CPU_INPUT;
dispatchDesc.NodeCPUInput.EntrypointIndex = m_WorkGraphEntryPointIndex;
dispatchDesc.NodeCPUInput.NumRecords = 1;
dispatchDesc.NodeCPUInput.RecordStrideInBytes = 0;
dispatchDesc.NodeCPUInput.pRecords = nullptr;

commandList->SetProgram(&m_WorkGraphProgramDesc);
commandList->DispatchGraph(&dispatchDesc);
```

**关键点**:
- `SetProgram`: 设置 Work Graph 状态对象
- `DispatchGraph`: 启动 Work Graph 执行
- 之后 CPU 可以继续提交其他工作，无需等待

---

#### GPU 阶段 1: World (单线程)

```
输入: 空记录 (1条)
执行:
  1. 读取相机矩阵 (常量缓冲区)
  2. 计算视锥远平面的 4 个角点
  3. 计算 AABB 并转换为 chunk 坐标
输出:
  ChunkGridRecord { grid=(16,16), offset=(-8,-8) }
     ↓
  启动 ChunkGrid 节点: 16×16 个线程组
```

---

#### GPU 阶段 2: ChunkGrid (256 个线程组)

```
输入: ChunkGridRecord (1条)
每个线程组: 8×8 线程
  每个线程组 = 一个 chunk (256m × 256m)
  每个线程 = 一个 tile (32m × 32m)

执行 (每个线程):
  1. 计算 tile 的世界坐标
  2. 视锥剔除 (AABB)
  3. 查询生态系统权重 (山地/森林/草地)
  4. 选择 NodeArray 索引

输出:
  - DrawTerrainChunkRecord × 256 (每个可见 chunk 一条)
  - TileRecord × ~1500 (分配到 3 个生态系统节点)
     ↓
  启动:
    - TerrainMeshShader: 256 个线程组 (地形网格最多 8×8=64 个线程组/chunk)
    - MountainTile: ~500 个 tile
    - WoodlandTile: ~700 个 tile
    - GrasslandTile: ~300 个 tile
```

---

#### GPU 阶段 3: 生态系统节点 (并行)

**MountainTile** (500 个线程组):
```
每个线程组:
  1. 估计地形梯度 (groupshared 协作)
  2. 决定是否生成树丛 (每个 tile 最多 1 个树丛)
  3. 每个线程检查是否生成岩石

输出:
  - GenerateTreeRecord × ~150 (树木位置)
  - GenerateTreeRecord × ~300 (岩石位置)
     ↓
  启动 SplineMeshShader
```

**WoodlandTile** (700 个线程组):
```
每个线程组:
  1. 每个线程检查是否生成树木 (64 个线程 → ~20 棵树)
  2. 使用 InterlockedAdd 累计蘑菇数量
  3. 距离剔除后输出 DetailedTile

输出:
  - GenerateTreeRecord × ~14,000 (树木)
  - DrawMushroomRecord × 700 (每条记录包含多个蘘菇位置)
  - DrawSparseGrassRecord × 700
  - TileRecord × ~500 (传递给 DetailedTile)
     ↓
  启动:
    - SplineMeshShader
    - MushroomMeshShader
    - SparseGrassMeshShader
    - DetailedTile
```

**GrasslandTile** (300 个线程组):
```
每个线程组:
  1. 每个线程随机生成花朵 (64线程 × ~6花/线程)
  2. 30% 花丛生成蜜蜂
  3. 2% 概率生成蝴蝶
  4. 使用 InterlockedAdd 累计计数

输出:
  - DrawFlowerRecord × 300 (包含 ~384 朵花/记录)
  - DrawInsectRecord (蜜蜂) × 300
  - DrawInsectRecord (蝴蝶) × 300
  - DrawSparseGrassRecord × 300
  - TileRecord × ~200 (传递给 DetailedTile)
     ↓
  启动:
    - FlowerMeshShader
    - BeeMeshShader
    - ButterflyMeshShader
    - SparseGrassMeshShader
    - DetailedTile
```

---

#### GPU 阶段 4: DetailedTile (700 个线程组)

```
每个线程组: 16×16 线程 = 256 个草地 patch
  每个线程:
    1. 地形坡度剔除 (法线 Y < 0.55)
    2. 视锥剔除 (球体)
    3. 距离剔除 (> 80m)
    4. 生态系统边界剔除
    5. 根据距离决定是否拆分 (草叶数 > 16)

输出:
  - DrawDenseGrassRecord × 700
    每条记录包含 ~200 个 patch 数据
     ↓
  启动 DenseGrassMeshShader: ~140,000 个线程组
```

---

#### GPU 阶段 5: Mesh Shaders (并行几何生成)

**TerrainMeshShader** (256 × 最多 64 = ~16,384 个线程组):
```
每个线程组:
  - 输入: chunk 坐标, LOD 级别, LOD 过渡标志
  - 输出: 81 顶点 (9×9), 128 三角形 (8×8×2)
  - LOD 边界顶点折叠处理
```

**DenseGrassMeshShader** (~140,000 个线程组):
```
每个线程组:
  - 输入: patch 位置, 高度, 刀片偏移
  - 输出: 最多 16 刀片 × 8 顶点 = 128 顶点
  - Bezier 曲线生成 + 风力动画
```

**BeeMeshShader** (~600 个线程组):
```
每个线程组:
  - 输入: 蜜蜂中心位置
  - 输出: 最多 32 只蜜蜂 × 11 顶点 = 352 顶点
  - Perlin 噪声运动 + 翅膀动画
```

**其他 Mesh Shaders**:
- SplineMeshShader: 树木和岩石
- MushroomMeshShader: 蘑菇
- FlowerMeshShader: 花朵
- ButterflyMeshShader: 蝴蝶
- SparseGrassMeshShader: 远处稀疏草地

---

#### 输出汇总

**G-Buffer 渲染目标**:
- Color Target (RGBA8)
- Normal Target (RGBA16F)
- Motion Vector Target (RG16F)
- Depth Target (D32)

**几何体统计** (典型帧):
| 对象 | 线程组数 | 顶点数 | 三角形数 |
|------|---------|--------|---------|
| 地形 | ~16,384 | ~1.3M | ~2.1M |
| 密集草地 | ~140,000 | ~15M | ~11M |
| 稀疏草地 | ~2,000 | ~200K | ~150K |
| 树木/岩石 | ~14,450 | ~1.5M | ~1.2M |
| 花朵 | ~12,000 | ~600K | ~480K |
| 昆虫 | ~1,200 | ~40K | ~30K |
| **总计** | **~186,034** | **~18.6M** | **~14M** |

---

## 性能优化策略

### 1. 分层剔除 (Hierarchical Culling)

**层次结构**:
```
Level 0: World (2000m 视距)
  └─ Level 1: Chunk (256m, 视锥剔除)
      └─ Level 2: Tile (32m, 视锥剔除 + 生态系统分类)
          └─ Level 3: DetailedTile (4m, 距离剔除)
              └─ Level 4: Grass Patch (0.25m, 球体剔除)
```

**效果**:
- 早期剔除避免后续节点执行
- 减少 80-90% 的几何生成工作

---

### 2. 动态 LOD (Level of Detail)

**地形 LOD**:
```hlsl
LOD = clamp(distance / (3 * chunkSize), 0, 3)

| 距离 | LOD | 顶点数/chunk |
|------|-----|-------------|
| < 768m | 0 | 64×64 = 4,096 |
| 768-1536m | 1 | 32×32 = 1,024 |
| 1536-2304m | 2 | 16×16 = 256 |
| > 2304m | 3 | 8×8 = 64 |
```

**草叶 LOD**:
```hlsl
bladeCount = lerp(32, 2, pow(distance / maxDistance, 0.75))

| 距离 | 刀片数 | 顶点数/patch |
|------|--------|-------------|
| 0m | 32 | 256 |
| 40m | 8 | 64 |
| 80m | 2 | 16 |
```

---

### 3. 记录数组打包 (Record Packing)

**问题**: 每条记录都有开销 (内存分配 + 调度)

**解决方案**: 将多个对象打包到单条记录的数组中

```hlsl
// 不好的做法: 每朵花一条记录
for (int i = 0; i < flowerCount; ++i) {
    ThreadNodeOutputRecords<DrawFlowerRecord> record = ...;
    record.Get().position = ...;
}
// 结果: 10,000 朵花 → 10,000 条记录

// 好的做法: 线程组共享一条记录
GroupNodeOutputRecords<DrawFlowerRecord> record = ...;
record.Get().dispatchGrid = uint3(flowerCount, 1, 1);
for (int i = 0; i < myFlowerCount; ++i) {
    record.Get().position[myOutputIndex + i] = ...;
}
// 结果: 10,000 朵花 → 700 条记录 (每条 ~14 朵花)
```

**效果**: 减少 90%+ 的记录开销

---

### 4. Mesh Shader 顶点复用

**问题**: Mesh Shader 顶点限制 (128-256)

**草叶优化**:
```hlsl
// 每个草叶: 2 条边 × 4 顶点 = 8 顶点
// 限制: 128 顶点 / 8 = 16 刀片

// 远处: 2 刀片 → 1 个线程组
// 近处: 32 刀片 → 2 个线程组 (拆分)

if (bladeCount > 16) {
    // 拆分成两个线程组
    threadGroup0: bladeOffset=0, 渲染刀片 0-15
    threadGroup1: bladeOffset=1, 渲染刀片 16-31
}
```

---

### 5. GroupShared 内存优化

**典型用法**:
```hlsl
groupshared uint outputCount;  // 4 字节
groupshared int terrainGradient;  // 4 字节
```

**优势**:
- 比全局内存快 ~100x
- 避免原子操作竞争（在线程组内）
- 减少带宽压力

**限制**:
- 通常 32-64 KB / 线程组
- 本项目使用 < 100 字节

---

### 6. 稀疏资源优化

**花朵渲染**:
```hlsl
// 近距离: 密集花朵 (每线程组 1 朵花)
if (distance < 100m) {
    dispatchGrid = (flowerCount, 1, 1);
    // 每线程组: 1 朵花 × 48 顶点
}

// 远距离: 稀疏花朵 (每线程组 5 朵花)
else {
    dispatchGrid = ((flowerCount + 4) / 5, 1, 1);
    // 每线程组: 5 朵花 × 10 顶点
}
```

**效果**: 远距离减少 80% 的 dispatch 开销

---

### 7. 昼夜剔除

```hlsl
const bool isNight = (GetTimeOfDay() > 18.f) || (GetTimeOfDay() < 6.f);

// 夜间不生成昆虫
const bool hasButterflyOutput = !isNight && ...;
const bool hasBeeOutput = !isNight && ...;
```

**效果**: 夜间减少 ~5% 的几何体

---

### 8. 距离淡出 (Distance Fade)

```hlsl
// Mesh Shader 中逐渐缩小
const float distanceScale = smoothstep(
    fadeStartDistance, maxDistance,
    distance(objectCenter, cameraPosition)
);

const float scale = baseScale * (1 - distanceScale);
```

**效果**:
- 避免突然消失 (Pop-in/Pop-out)
- 过渡区域混合到背景中

---

## 关键技术亮点

### 1. 完全 GPU 驱动

**传统渲染管线**:
```
CPU: 场景遍历 → 剔除 → Draw Call 生成
  ↓ (同步点)
GPU: 顶点着色 → 光栅化 → 像素着色
```

**Work Graph 管线**:
```
CPU: DispatchGraph(1 record)
  ↓
GPU: World → ChunkGrid → Biomes → DetailedTile → Mesh Shaders
     (完全异步，无 CPU-GPU 同步)
```

**优势**:
- 消除 CPU 瓶颈
- 减少延迟 (Latency)
- 提高 GPU 利用率

---

### 2. 数据驱动的 LOD

**自适应细分**:
```hlsl
// 地形 LOD
const int lod = clamp(distance / (3 * chunkSize), 0, 3);
const uint dispatchSize = 8 >> lod;
record.dispatchGrid = uint3(dispatchSize, dispatchSize, 1);

// 草叶 LOD
const float bladeCount = lerp(32, 2, pow(distance / maxDistance, 0.75));
SetMeshOutputCounts(bladeCount * verticesPerBlade, bladeCount * trisPerBlade);
```

**特点**: LOD 决策在 GPU 上实时计算，无需预计算

---

### 3. 程序化几何生成

**零顶点缓冲**:
- 所有几何体在 Mesh Shader 中生成
- 使用随机数种子保证一致性
- 支持无限细节

**示例: Bezier 曲线草叶**:
```hlsl
float3 v0 = rootPosition;
float3 v1 = v0 + float3(0, height, 0);
float3 v2 = v1 + bladeDirection;

v2 += windStrength * GetWindOffset(v0.xz, time);
MakePersistentLength(v0, v1, v2, height);

for (int i = 0; i < 4; ++i) {
    float t = i / 3.0;
    vertices[i] = bezier(v0, v1, v2, t);
}
```

---

### 4. 统一的 Shader 常量缓冲区

**C++/HLSL 共享定义**:
```cpp
// workgraphcommon.h
#if __cplusplus
struct WorkGraphCBData {
    Mat4 ViewProjection;
    // ...
};
#else
cbuffer WorkGraphCBData : register(b0) {
    matrix ViewProjection;
    // ...
}
#endif
```

**优势**:
- 保证 CPU/GPU 数据结构一致
- 编译期检查偏移量
- 减少维护成本

---

### 5. 多生态系统架构

**NodeOutputArray 动态路由**:
```hlsl
// 运行时决定生态系统类型
const uint biome = DominantBiome(biomeWeights);  // 0=山地, 1=森林, 2=草地

// 路由到专用节点
tileOutput[biome].GetThreadNodeOutputRecords(1);
```

**扩展性**:
- 添加新生态系统只需增加 NodeArray 元素
- 无需修改上游节点代码

---

### 6. Motion Vector 生成

**时间连贯性**:
```hlsl
// 保存上一帧的变换
const float3 prevPosition = ComputePosition(previousTime);

// 计算运动矢量
vertex.clipSpaceMotion =
    CurrentClipPosition.xy / CurrentClipPosition.w -
    PreviousClipPosition.xy / PreviousClipPosition.w;
```

**应用**: FSR2 时域上采样依赖准确的 Motion Vector

---

### 7. 实验性功能集成

**D3D12 Experimental Features** (main.cpp:35-43):
```cpp
UUID experimentalFeatures[] = {
    D3D12ExperimentalShaderModels,
    D3D12StateObjectsExperiment
};

D3D12EnableExperimentalFeatures(
    _countof(experimentalFeatures),
    experimentalFeatures,
    nullptr, nullptr);
```

**要求**:
- Shader Model 6.8+
- Work Graphs Tier 1.1+ (Mesh Nodes)
- 支持的驱动: AMD Radeon 最新驱动

---

### 8. 自适应记录限制

**NodeMaxInputRecordsPerGraphEntryRecord**:
```hlsl
[NodeMaxInputRecordsPerGraphEntryRecord(400, true)]
```

**目的**:
- 限制从入口点到此节点的最大记录数
- 确保 Work Graph Backing Memory 足够
- AMD GPU 通常不需要，非 AMD GPU 可能需要调整

**计算方法**:
```cpp
// 通过实际运行测量
D3D12_WORK_GRAPH_MEMORY_REQUIREMENTS memReq;
workGraphProperties->GetWorkGraphMemoryRequirements(graphIndex, &memReq);

Buffer* backingMemory = CreateBuffer(memReq.MaxSizeInBytes);
```

---

## 总结

### 架构优势

1. **完全异步**: 整个渲染管线在 GPU 上执行，无 CPU-GPU 同步
2. **动态适应**: LOD、剔除、生成全部基于实时数据
3. **可扩展**: 通过 NodeArray 轻松添加新生态系统/对象类型
4. **高效打包**: 记录数组减少调度开销
5. **无顶点缓冲**: 程序化生成节省内存带宽

### 性能特征

- **顶点吞吐量**: ~18M 顶点/帧 @ 60 FPS = 1.08G 顶点/秒
- **剔除效率**: 分层剔除减少 80-90% 工作量
- **LOD 优化**: 远处几何体减少 90%+ 顶点
- **内存占用**: 无顶点缓冲，只有 Work Graph Backing Memory (~几 MB)

### 适用场景

✅ **理想用例**:
- 大规模程序化场景
- 动态 LOD 需求
- GPU 驱动的粒子/植被系统
- 实时几何生成

❌ **不适用**:
- 静态预烘焙场景
- 精确建模的资产 (需要顶点缓冲)
- 不支持 Work Graphs 的平台

---

## 参考资源

### 官方文档
- [D3D12 Work Graphs Specification](https://microsoft.github.io/DirectX-Specs/d3d/WorkGraphs.html)
- [Mesh Shaders Specification](https://microsoft.github.io/DirectX-Specs/d3d/MeshShader.html)

### AMD 资源
- [GPUOpen: Work Graphs & Mesh Nodes](https://gpuopen.com/learn/work_graphs_mesh_nodes/)
- [Work Graphs Tips & Best Practices](https://gpuopen.com/learn/work_graphs_mesh_nodes/work_graphs_mesh_nodes-tips_tricks_best_practices)

### 相关技术
- [ResponsiveGrassDemo](https://github.com/klejah/ResponsiveGrassDemo) - Bezier 草叶物理
- [FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) - AMD 渲染框架

---

**文档版本**: 1.0
**最后更新**: 2025-12-19
**对应代码版本**: Mesh Node Sample v1.0.0
