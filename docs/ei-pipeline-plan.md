# Execute Indirect Pipeline - Implementation Plan

## Goal
Replace the simple MVP instance generation (grid placement) with a full procedural generation pipeline using Compute Shader + ExecuteIndirect, reusing the original Work Graph terrain/biome/noise logic. Start with mushrooms as complete pipeline proof-of-concept, then expand to all geometry types.

---

## Implementation Status

| Phase | Description | Status | Notes |
|-------|-------------|--------|-------|
| Phase 1 | Mushroom Pipeline | **COMPLETED** | Full pipeline working |
| Phase 2 | Flowers (2 LOD) | Planned | High feasibility |
| Phase 3 | Bees & Butterflies | Planned | High feasibility |
| Phase 4 | Grass (Dense + Sparse) | Planned | **Option B: Separate CS Pass** |
| Phase 5 | Trees & Rocks (Spline) | Planned | **Amplification Shader approach** |
| Phase 6 | Terrain Chunks | Planned | Per-chunk generation |

---

## Architecture Overview

### Original Work Graph Pipeline (for reference)
```
CPU DispatchGraph → World → ChunkGrid → Tile[biome] → Mesh Nodes
                    (thread)  (broadcast)  (broadcast)   (mesh)
```

### New Execute Indirect Pipeline
```
CPU Dispatch           Compute Shaders              Mesh Shaders
-----------     ---------------------------    --------------------
                Pass 0: Clear Counters CS
                         ↓ UAV Barrier
Frustum calc → Pass 1: Generate Instances CS
  on CPU         (one group per tile,
                  8x8 threads per group =
                  one per detailed tile)
                         ↓ UAV Barrier
                Pass 1b: Generate Dense Grass CS  ← NEW (Option B)
                  (ExecuteIndirect, 16x16 threads
                   per detailed tile)
                         ↓ UAV Barrier
                Pass 2: Finalize Args CS
                  (read counters → write
                   DispatchMesh args)
                         ↓ UAV Barrier
                         ↓ Transition: UAV → IndirectArgument
                                            Pass 3: Render
                                              BeginRaster
                                              SetPSO(terrain)
                                              ExecuteIndirect
                                              SetPSO(tree) ← AS+MS
                                              ExecuteIndirect
                                              ... per geometry type
                                              EndRaster
```

### Key Design Decisions
1. **Single CS generates ALL instance types** - one dispatch covers all biomes/geometry. Simpler than multi-pass with ExecuteIndirect between stages.
2. **CPU computes chunk grid bounds** - same frustum math as the original World node. Avoids needing an extra GPU indirect dispatch.
3. **Reuse original terrain logic** - include `heightmap.hlsl` and `utils.hlsl` directly. Port biome/tree functions from `common.hlsl`/`biomes.hlsl`.
4. **Use `WorkGraphCBData` layout** - extend with chunk grid offset/size fields. Keeps compatibility with existing shader utility functions.
5. **One PSO per geometry type** - ExecuteIndirect can't switch PSOs, so each geometry needs a separate call within the same BeginRaster/EndRaster block.
6. **Separate Dense Grass Pass (Option B)** - Avoids 256 nested iterations per thread in main CS.
7. **Amplification Shader for Spline Trees** - Generates spline control points per-tree, dispatches appropriate MS thread groups.

---

## Phase 1: Mushroom Pipeline ✅ COMPLETED

### Completed Files
| File | Status | Description |
|------|--------|-------------|
| `shaders/computemeshcommon.h` | ✅ | EICBData, counter indices, instance structs |
| `shaders/ei_common.hlsl` | ✅ | Shared HLSL header with terrain/biome functions |
| `shaders/ei_clear_counters_cs.hlsl` | ✅ | Clear all counters + indirect args |
| `shaders/ei_generate_instances_cs.hlsl` | ✅ | Mushroom generation (woodland biome) |
| `shaders/ei_finalize_args_cs.hlsl` | ✅ | Counter → DispatchMesh indirect args |
| `shaders/mushroom_worldgen_ms.hlsl` | ✅ | World-gen mushroom mesh shader |
| `computemeshrendermodule.cpp` | ✅ | Pipeline setup + execute flow |
| `computemeshrendermodule.h` | ✅ | World-gen pipeline member variables |

### Current Buffer Layout
```
CounterBuffer (RWByteAddressBuffer, 16 bytes):
  [0]  COUNTER_MUSHROOM   - Mushroom instance count
  [4]  COUNTER_FLOWER     - (reserved)
  [8]  COUNTER_BEE        - (reserved)
  [12] COUNTER_BUTTERFLY  - (reserved)

MushroomInstanceBuffer (RWStructuredBuffer<MushroomInstanceData>):
  MAX_WORLDGEN_MUSHROOM_INSTANCES = 8192
  Each: float4 Position (xyz = world position, w = reserved)

MushroomIndirectArgs (RWStructuredBuffer<DispatchMeshArguments>):
  Single element: {ThreadGroupCountX, Y, Z}
```

### Current Root Signature Layout
**Compute Shaders:**
```
b0: CBV  - EICBData (constant buffer)
u0: UAV  - CounterBuffer (RWByteAddressBuffer)
u1: UAV  - MushroomInstanceBuffer (RWStructuredBuffer)
u2: UAV  - MushroomIndirectArgs (RWStructuredBuffer)
```

**Mesh Shaders:**
```
b0: CBV  - EICBData (constant buffer)
t0: SRV  - MushroomInstanceBuffer (StructuredBuffer)
```

---

## Phase 2: Flowers (Grassland Biome)

### Feasibility: ✅ HIGH

**Source Analysis** (`biomes.hlsl:446-513`):
- Flowers generated in `GrasslandTile` node
- Generation logic:
  ```hlsl
  const float flowerCullDistance = flowerMaxDistance - Random(seed, 8437) * flowerMaxDistance * 0.2;
  const bool hasFlowerOutput = isThreadVisible && (centerDistanceToCamera < flowerCullDistance);
  const int flowerOutputCount = hasFlowerOutput * round(lerp(0, maxFlowersPerDetailedTile, Random(seed, 2134) * biomeWeight.z));
  ```
- LOD selection based on distance:
  - Dense (< 100m): `flowerType == 0`, one flower per thread group
  - Sparse (> 100m): `flowerType == 1`, 5 flowers per thread group

### Instance Data Structure
```cpp
// FlowerInstanceData - matches original DrawFlowerRecord position format
struct FlowerInstanceData {
    float2 Position;  // XZ world position (terrain height computed in MS)
};
```

### Counter & Buffer Additions
```cpp
#define COUNTER_FLOWER_DENSE   1  // close flowers (< 100m)
#define COUNTER_FLOWER_SPARSE  2  // far flowers (100-300m)

#define MAX_WORLDGEN_FLOWER_DENSE_INSTANCES   16384
#define MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES  8192
```

### Generation Logic (add to `ei_generate_instances_cs.hlsl`)
```hlsl
// Grassland biome → flower generation
if (biome == 2) // grassland
{
    const float3 biomeWeight = GetBiomeWeights(detailedTileWorldPos);
    const float flowerCullDistance = flowerMaxDistance - Random(seed, 8437) * flowerMaxDistance * 0.2;
    const bool hasFlowerOutput = isDetailedTileVisible && (distToCamera < flowerCullDistance);
    const int flowerCount = hasFlowerOutput * round(lerp(0, maxFlowersPerDetailedTile, Random(seed, 2134) * biomeWeight.z));

    // LOD selection
    const bool isSparseLOD = (distToCamera > flowerSparseStartDistance);

    for (int i = 0; i < flowerCount; ++i) {
        float2 offset = float2(
            Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), i, 4387),
            Random(asuint(detailedTileWorldPos.x), asuint(detailedTileWorldPos.y), i, 8327)
        ) * detailedTileSize;
        float2 flowerPos = detailedTileWorldPos + offset;

        uint counterIdx = isSparseLOD ? COUNTER_FLOWER_SPARSE : COUNTER_FLOWER_DENSE;
        uint maxInstances = isSparseLOD ? MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES : MAX_WORLDGEN_FLOWER_DENSE_INSTANCES;

        uint idx;
        g_Counters.InterlockedAdd(counterIdx * 4, 1, idx);
        if (idx < maxInstances) {
            if (isSparseLOD)
                g_FlowerSparseInstances[idx].Position = flowerPos;
            else
                g_FlowerDenseInstances[idx].Position = flowerPos;
        }
    }
}
```

### New Files Required
| File | Purpose |
|------|---------|
| `shaders/flower_dense_worldgen_ms.hlsl` | Dense flower mesh shader (port from FlowerMeshShader) |
| `shaders/flower_sparse_worldgen_ms.hlsl` | Sparse flower mesh shader (port from SparseFlowerMeshShader) |

### PSO & ExecuteIndirect
- **2 PSOs**: `FlowerDenseMS`, `FlowerSparseMS`
- **2 ExecuteIndirect calls** in render pass

---

## Phase 3: Bees & Butterflies (Grassland Biome Insects)

### Feasibility: ✅ HIGH

**Source Analysis** (`biomes.hlsl:456-461`, `414-443`):
- Bees: 30% chance on flower, distance < 40m, daytime only
- Butterflies: 2% chance per detailed tile, distance < 25m, daytime only
- Both use `DrawInsectRecord` with `float3 position`

### Instance Data Structure
```cpp
// InsectInstanceData - same as original DrawInsectRecord
struct BeeInstanceData {
    float4 Position;  // xyz = world position, w = reserved
};
struct ButterflyInstanceData {
    float4 Position;  // xyz = world position, w = reserved
};
```

### Counter & Buffer Additions
```cpp
#define COUNTER_BEE        3
#define COUNTER_BUTTERFLY  4

#define MAX_WORLDGEN_BEE_INSTANCES        2048
#define MAX_WORLDGEN_BUTTERFLY_INSTANCES  2048
```

### Generation Logic
```hlsl
// Daytime check (from common.hlsl)
static const float nightStartTime = 18.f;
static const float nightEndTime   = 6.f;
const float timeOfDay = 12.0;  // Fixed for now, or pass from CB
const bool isNight = (timeOfDay > nightStartTime) || (timeOfDay < nightEndTime);

// Inside grassland biome, after flower generation:
// Bee: 30% chance on flower, < 40m, daytime only
if (!isNight && distToCamera < beeMaxDistance && flowerCount > 0 && Random(seed, 2378) < 0.3) {
    uint idx;
    g_Counters.InterlockedAdd(COUNTER_BEE * 4, 1, idx);
    if (idx < MAX_WORLDGEN_BEE_INSTANCES) {
        // Use first flower position
        g_BeeInstances[idx].Position = float4(GetTerrainPosition(detailedTileWorldPos), 1.0);
    }
}

// Butterfly: 2% chance per detailed tile, < 25m, daytime only
if (!isNight && distToCamera < butterflyMaxDistance && Random(seed, 1998) < 0.02) {
    uint idx;
    g_Counters.InterlockedAdd(COUNTER_BUTTERFLY * 4, 1, idx);
    if (idx < MAX_WORLDGEN_BUTTERFLY_INSTANCES) {
        g_ButterflyInstances[idx].Position = float4(detailedTileCenter, 1.0);
    }
}
```

### New Files Required
| File | Purpose |
|------|---------|
| `shaders/bee_worldgen_ms.hlsl` | Bee mesh shader (port from BeeMeshShader) |
| `shaders/butterfly_worldgen_ms.hlsl` | Butterfly mesh shader (port from ButterflyMeshShader) |

### Key Porting Notes
- Original shaders use `GetInsectPosition(time)` for animated flight paths
- Wing animation uses `RotateAroundPoint2d` from `utils.hlsl`
- Distance fade: `smoothstep(beeFadeStartDistance, beeMaxDistance, distance)`
- Night fade: `smoothstep(nightStart, nightStart-1, timeOfDay)`

---

## Phase 4: Grass (Dense & Sparse) - Option B: Separate Pass

### Feasibility: ✅ HIGH (with separate pass)

**决策：采用 Option B - 分离的 Dense Grass Compute Pass**

### Why Option B?
原始 Work Graph 使用两级节点：
1. `BiomeTile` → 输出 `DetailedTile` records
2. `DetailedTile` → 每个 grass patch (16x16 = 256) 作为独立线程

在单一 CS 中嵌套 256 次迭代会导致：
- 每次迭代包含 `GetTerrainPosition`、`GetTerrainNormal`、多次 `Random` 调用
- 64 threads × 256 iterations = 16384 terrain lookups per tile
- 严重的性能问题

**Option B 解决方案：**
```
GenerateInstancesCS → writes DetailedTileRecords (for grass-eligible tiles)
                    ↓ UAV Barrier
FinalizeDetailedTileArgsCS → writes {DetailedTileCount, 1, 1}
                    ↓ UAV Barrier + Transition
ExecuteIndirect(GenerateDenseGrassCS) → 16×16 threads per group
                                       one thread = one grass patch
                    ↓ UAV Barrier
FinalizeArgsCS → normal finalization
```

### Instance Data Structures
```cpp
// DetailedTileRecord - intermediate data for dense grass pass
struct DetailedTileRecord {
    int2   GridPosition;      // Detailed tile grid position
    float3 BiomeWeights;      // Pre-computed biome weights
    float  DistanceToCamera;  // Pre-computed for LOD
};

// DenseGrassInstanceData
struct DenseGrassInstanceData {
    float4 Position;     // xyz = world position with terrain height
    float  Height;       // Grass blade height (0.2 - 0.55)
    uint   BladeOffset;  // 0 or 1 for split rendering
    float  Padding[2];
};

// SparseGrassInstanceData
struct SparseGrassInstanceData {
    int2 GridPosition;  // Grid position (world pos computed in MS)
    int2 Padding;
};
```

### Counter & Buffer Additions
```cpp
#define COUNTER_DETAILED_TILE  5  // For dense grass intermediate pass
#define COUNTER_DENSE_GRASS    6
#define COUNTER_SPARSE_GRASS   7

#define MAX_WORLDGEN_DETAILED_TILE_RECORDS   4096
#define MAX_WORLDGEN_DENSE_GRASS_INSTANCES   65536
#define MAX_WORLDGEN_SPARSE_GRASS_INSTANCES  16384
```

### Pass 1: GenerateInstancesCS (Tile Level)
```hlsl
// Sparse grass: tile level, 80-250m distance
if (distToCamera > denseGrassMaxDistance && distToCamera < sparseGrassMaxDistance) {
    if (IsSphereVisible(threadCenterCurvedWorldPos, radius, ComputeClipPlanes())) {
        uint idx;
        g_Counters.InterlockedAdd(COUNTER_SPARSE_GRASS * 4, 1, idx);
        if (idx < MAX_WORLDGEN_SPARSE_GRASS_INSTANCES) {
            g_SparseGrassInstances[idx].GridPosition = detailedTileGridPos;
        }
    }
}

// Dense grass: write DetailedTileRecord for Pass 1b
if (distToCamera < denseGrassMaxDistance) {
    float3 biomeW = GetBiomeWeights(detailedTileWorldPos);
    // Skip mountain biome (biomeW.x dominant)
    if (biomeW.x < 0.5) {
        uint idx;
        g_Counters.InterlockedAdd(COUNTER_DETAILED_TILE * 4, 1, idx);
        if (idx < MAX_WORLDGEN_DETAILED_TILE_RECORDS) {
            g_DetailedTileRecords[idx].GridPosition = detailedTileGridPos;
            g_DetailedTileRecords[idx].BiomeWeights = biomeW;
            g_DetailedTileRecords[idx].DistanceToCamera = distToCamera;
        }
    }
}
```

### Pass 1b: GenerateDenseGrassCS (Grass Patch Level)
```hlsl
// ei_generate_dense_grass_cs.hlsl
// Dispatch: ExecuteIndirect with {DetailedTileCount, 1, 1}
// NumThreads: 16, 16, 1 (one thread per grass patch)

[numthreads(grassPatchesPerDetailedTile, grassPatchesPerDetailedTile, 1)]
void GenerateDenseGrassCS(
    uint  groupId : SV_GroupID,           // DetailedTile index
    uint2 groupThreadId : SV_GroupThreadID  // Grass patch within tile
)
{
    if (groupId >= g_Counters.Load(COUNTER_DETAILED_TILE * 4)) return;

    DetailedTileRecord tile = g_DetailedTileRecords[groupId];
    int2 grassGridPos = tile.GridPosition * grassPatchesPerDetailedTile + int2(groupThreadId);
    float2 grassWorldPos = (grassGridPos + GetGrassOffset(grassGridPos)) * grassSpacing;
    float3 grassPos = GetTerrainPosition(grassWorldPos);

    // Terrain normal check
    float3 patchNormal = GetTerrainNormal(grassWorldPos);
    if (patchNormal.y < 0.55) return;

    // Biome transition cull
    if (Random(asuint(grassPos.x), asuint(grassPos.z), 2378) < tile.BiomeWeights.x * 2) return;

    // Distance check
    float grassDist = distance(GetCameraPosition(), grassPos);
    if (grassDist > denseGrassMaxDistance) return;

    // Frustum cull
    if (!IsSphereVisible(GetCurvedWorldSpacePosition(grassPos), 4 * grassSpacing, ComputeClipPlanes())) return;

    // Height variation
    float grassHeight = lerp(0.2, 0.55, Random(grassGridPos.x, grassGridPos.y, 34567));

    // Split output for high detail (close range)
    bool hasSplitOutput = lerp(32.f, 2., pow(saturate(grassDist / (denseGrassMaxDistance * 1.05)), 0.75)) > 16.f;

    uint idx;
    g_Counters.InterlockedAdd(COUNTER_DENSE_GRASS * 4, hasSplitOutput ? 2 : 1, idx);

    if (idx < MAX_WORLDGEN_DENSE_GRASS_INSTANCES) {
        g_DenseGrassInstances[idx].Position = float4(grassPos, 1.0);
        g_DenseGrassInstances[idx].Height = grassHeight;
        g_DenseGrassInstances[idx].BladeOffset = 0;

        if (hasSplitOutput && idx + 1 < MAX_WORLDGEN_DENSE_GRASS_INSTANCES) {
            g_DenseGrassInstances[idx + 1] = g_DenseGrassInstances[idx];
            g_DenseGrassInstances[idx + 1].BladeOffset = 1;
        }
    }
}
```

### New Files Required
| File | Purpose |
|------|---------|
| `shaders/ei_generate_dense_grass_cs.hlsl` | Dense grass generation (Pass 1b) |
| `shaders/densegrass_worldgen_ms.hlsl` | Dense grass mesh shader |
| `shaders/sparsegrass_worldgen_ms.hlsl` | Sparse grass mesh shader |

### PSO & ExecuteIndirect
- **1 Compute PSO**: `GenerateDenseGrassCS` (ExecuteIndirect)
- **2 Mesh PSOs**: `DenseGrassMS`, `SparseGrassMS`
- **2 ExecuteIndirect calls** in render pass

---

## Phase 5: Trees & Rocks (Spline) - Amplification Shader Approach

### Feasibility Analysis: Amplification Shader for Spline Generation

**Original Work Graph Architecture:**
```
BiomeTile → GenerateTreeRecord (float2 position)
         ↓
GenerateTree (coalescing node, 32 threads)
         ↓ generates spline control points
DrawSplineRecord (complex: 8 control points × position/radius/vertexCount/noise)
         ↓
SplineMeshShader (renders spline geometry)
```

**Challenge: DrawSplineRecord is LARGE**
```cpp
struct DrawSplineRecord {
    uint3  dispatchGrid;                                    // 12 bytes
    float3 color[32];                                       // 384 bytes
    float  rotationOffset[32];                              // 128 bytes
    float2 windStrength[32];                                // 256 bytes
    uint   controlPointCount[32];                           // 128 bytes
    float3 controlPointPositions[32 * 8];                   // 3072 bytes
    uint   controlPointVertexCounts[32 * 8];                // 1024 bytes
    float2 controlPointRadii[32 * 8];                       // 2048 bytes
    float  controlPointNoiseAmplitudes[32 * 8];             // 1024 bytes
};
// Total: ~8 KB per record (for 32 splines)
```

### Amplification Shader Solution

**Key Insight:** AS payload 有 16KB 限制，但我们可以：
1. 每棵树单独 dispatch AS（不批量处理 32 棵）
2. AS 生成单棵树的 spline 数据（最多 3 splines for Oak, 2 for Pine）
3. 通过 payload 传递给 MS

**Proposed Architecture:**
```
GenerateInstancesCS → TreeInstanceBuffer (position, type, seed)
                    ↓
FinalizeArgsCS → TreeIndirectArgs = {TreeCount, 1, 1}
                    ↓
ExecuteIndirect(TreeAmplificationShader)
                    ↓ per-tree dispatch
TreeAmplificationShader:
  ├── Read TreeInstanceData[groupId]
  ├── Generate spline control points (same logic as tree.hlsl)
  ├── Pack into SplinePayload (~500 bytes per tree)
  └── DispatchMesh(numSplines, splinePayload)
                    ↓
SplineMeshShader:
  ├── Read splinePayload
  └── Render spline geometry (same logic as splinerenderer.hlsl)
```

### Instance Data Structure
```cpp
// TreeInstanceData - input to Amplification Shader
struct TreeInstanceData {
    float2 Position;   // XZ world position
    uint   TreeType;   // 0 = Oak, 1 = Pine
    uint   Seed;       // Pre-computed seed for randomization
};

#define COUNTER_TREE  8
#define MAX_WORLDGEN_TREE_INSTANCES  4096
```

### SplinePayload Structure (AS → MS)
```hlsl
// Per-spline data in payload (fits within 16KB limit)
struct SplineControlPoint {
    float3 Position;
    uint   VertexCount;
    float2 Radius;
    float  NoiseAmplitude;
    float  Padding;
};

struct SplinePayload {
    // Per-spline data (max 3 splines per tree)
    float3 SplineColor;
    float  RotationOffset;
    float2 WindStrength;
    uint   ControlPointCount;
    uint   SplineIndex;
    SplineControlPoint ControlPoints[8];  // 8 control points max
};
// Size: ~3 + 1 + 2 + 1 + 1 + (8 * 8) = 72 floats = 288 bytes per spline
// 3 splines = 864 bytes << 16KB limit ✅
```

### TreeAmplificationShader
```hlsl
// tree_worldgen_as.hlsl

struct TreePayload {
    SplinePayload Splines[3];  // Max 3 splines (Oak has 3, Pine has 2)
};

[numthreads(1, 1, 1)]
void TreeAmplificationShader(
    uint groupId : SV_GroupID,
    out payload TreePayload outPayload
)
{
    TreeInstanceData tree = g_TreeInstances[groupId];
    float3 basePosition = GetTerrainPosition(tree.Position);
    uint seed = tree.Seed;

    uint numSplines = 0;

    if (tree.TreeType == 0) {
        // Oak tree: trunk + branch + leaves (same logic as GenerateOakTree)
        numSplines = 3;

        // Trunk spline
        outPayload.Splines[0].SplineColor = float3(0.18, 0.12, 0.10) * 6;
        outPayload.Splines[0].ControlPointCount = 5;
        // ... fill control points (same logic as tree.hlsl:59-101)

        // Branch spline
        outPayload.Splines[1].SplineColor = float3(0.18, 0.12, 0.10) * 6;
        outPayload.Splines[1].ControlPointCount = 3;
        // ... fill control points

        // Leaves spline
        outPayload.Splines[2].SplineColor = float3(0.3, 0.3, 0.0) * lerp(0.7, 1.3, Random(seed, 1456));
        outPayload.Splines[2].ControlPointCount = 4;
        // ... fill control points

    } else {
        // Pine tree: trunk + leaves (same logic as GeneratePineTree)
        numSplines = 2;

        // Trunk spline
        outPayload.Splines[0].SplineColor = float3(1.08, 0.72, 0.6);
        outPayload.Splines[0].ControlPointCount = 2;
        // ... fill control points

        // Leaves spline
        outPayload.Splines[1].SplineColor = /* computed green color */;
        outPayload.Splines[1].ControlPointCount = 7;
        // ... fill control points
    }

    DispatchMesh(numSplines, 1, 1);
}
```

### SplineMeshShader (Modified)
```hlsl
// spline_worldgen_ms.hlsl

[numthreads(128, 1, 1)]
[OutputTopology("triangle")]
void SplineMeshShader(
    uint threadId : SV_GroupThreadID,
    uint splineIndex : SV_GroupID,
    in payload TreePayload inPayload,
    out indices uint3 tris[128],
    out vertices TransformedVertex verts[64]
)
{
    SplinePayload spline = inPayload.Splines[splineIndex];

    // Same rendering logic as original splinerenderer.hlsl
    // but reads from payload instead of DispatchNodeInputRecord
    // ...
}
```

### Rocks: Same Approach (Simpler)
```cpp
// RockInstanceData
struct RockInstanceData {
    float2 Position;
    float  Rotation;
    float  Scale;
};

#define COUNTER_ROCK  9
#define MAX_WORLDGEN_ROCK_INSTANCES  2048
```

Rocks 使用简化的 spline（1-2 个控制点），或者直接使用 Mesh Shader 而不需要 AS。

### Amplification Shader Benefits

| Aspect | Billboard | Amplification Shader |
|--------|-----------|---------------------|
| Visual Quality | Low (flat) | High (3D spline) |
| Complexity | Simple | Medium |
| Performance | Best | Good |
| Memory | Minimal | ~1KB per tree in payload |
| Code Reuse | New code | Reuses tree.hlsl logic |

### New Files Required
| File | Purpose |
|------|---------|
| `shaders/tree_worldgen_as.hlsl` | Tree Amplification Shader (generates splines) |
| `shaders/spline_worldgen_ms.hlsl` | Spline Mesh Shader (renders splines from payload) |
| `shaders/rock_worldgen_ms.hlsl` | Rock mesh shader |

### PSO Configuration
```cpp
// Tree PSO: AS + MS + PS
D3D12_MESH_SHADER_PIPELINE_STATE_DESC treePsoDesc = {};
treePsoDesc.AS = treeAS;
treePsoDesc.MS = splineMS;
treePsoDesc.PS = splinePS;
```

---

## Phase 6: Terrain Chunks

### Feasibility: ✅ HIGH (但需要特殊的 per-chunk 生成)

**Source Analysis:**
- 原始 `DrawTerrainChunkRecord` 包含：chunkGridPosition, levelOfDetail, levelOfDetailTransition
- LOD 基于距离计算
- LOD transition flags 处理相邻 chunk 的 LOD 差异

### Instance Data Structure
```cpp
// TerrainChunkInstanceData
struct TerrainChunkInstanceData {
    int2   ChunkGridPosition;
    int    LevelOfDetail;        // 0 = highest, increases with distance
    uint   LODTransitionFlags;   // Packed bool4 for neighbor LOD transitions
};
```

### Counter & Buffer Additions
```cpp
#define COUNTER_TERRAIN  10

#define MAX_WORLDGEN_TERRAIN_INSTANCES  256
```

### Generation Logic (Per-Chunk, Not Per-Tile)
```hlsl
// Thread 0 of each tile group checks if this is a new chunk
if (all(groupThreadId == 0)) {
    int2 chunkGridPos = tileGridPos / (int)tilesPerChunk;

    // Check if we're the first tile in this chunk (avoid duplicates)
    if (all((tileGridPos % (int)tilesPerChunk) == 0)) {
        // Compute LOD based on distance
        float3 chunkCenter = float3(chunkGridPos.x + 0.5, 0, chunkGridPos.y + 0.5) * chunkSize;
        float3 terrainChunkCenter = GetTerrainPosition(chunkCenter.xz);
        float chunkDist = distance(GetCameraPosition(), terrainChunkCenter);
        int lod = (int)(chunkDist / 100.0);  // LOD 0 at < 100m, etc.

        uint idx;
        g_Counters.InterlockedAdd(COUNTER_TERRAIN * 4, 1, idx);
        if (idx < MAX_WORLDGEN_TERRAIN_INSTANCES) {
            g_TerrainInstances[idx].ChunkGridPosition = chunkGridPos;
            g_TerrainInstances[idx].LevelOfDetail = lod;
            g_TerrainInstances[idx].LODTransitionFlags = 0;  // TODO: neighbor LOD check
        }
    }
}
```

### New Files Required
| File | Purpose |
|------|---------|
| `shaders/terrain_worldgen_ms.hlsl` | Terrain chunk mesh shader (port from terrainrenderer.hlsl) |

---

## Complete Buffer Layout (All Phases)

### Counter Buffer Layout
```
CounterBuffer (RWByteAddressBuffer, 44 bytes):

Offset  Index  Geometry Type          Max Instances
────────────────────────────────────────────────────────
[0]     0      Mushroom               8,192
[4]     1      Flower (Dense)         16,384
[8]     2      Flower (Sparse)        8,192
[12]    3      Bee                    2,048
[16]    4      Butterfly              2,048
[20]    5      DetailedTile (temp)    4,096
[24]    6      Dense Grass            65,536
[28]    7      Sparse Grass           16,384
[32]    8      Tree                   4,096
[36]    9      Rock                   2,048
[40]    10     Terrain Chunk          256
```

### Instance Buffer Memory Summary
```
Buffer                        Struct Size   Max Instances   Total Size
─────────────────────────────────────────────────────────────────────
MushroomInstanceBuffer        16 bytes      8,192           128 KB
FlowerDenseInstanceBuffer     8 bytes       16,384          128 KB
FlowerSparseInstanceBuffer    8 bytes       8,192           64 KB
BeeInstanceBuffer             16 bytes      2,048           32 KB
ButterflyInstanceBuffer       16 bytes      2,048           32 KB
DetailedTileRecordBuffer      24 bytes      4,096           96 KB
DenseGrassInstanceBuffer      24 bytes      65,536          1.5 MB
SparseGrassInstanceBuffer     16 bytes      16,384          256 KB
TreeInstanceBuffer            16 bytes      4,096           64 KB
RockInstanceBuffer            16 bytes      2,048           32 KB
TerrainChunkInstanceBuffer    16 bytes      256             4 KB
─────────────────────────────────────────────────────────────────────
Total GPU Memory:                                           ~2.4 MB
```

---

## Extended Root Signature Layout

### Compute Shaders (All Phases)
```
Slot  Type  Resource
────────────────────────────────────────────────────
b0    CBV   EICBData (constant buffer)
u0    UAV   CounterBuffer (RWByteAddressBuffer)
u1    UAV   MushroomInstanceBuffer
u2    UAV   MushroomIndirectArgs
u3    UAV   FlowerDenseInstanceBuffer
u4    UAV   FlowerDenseIndirectArgs
u5    UAV   FlowerSparseInstanceBuffer
u6    UAV   FlowerSparseIndirectArgs
u7    UAV   BeeInstanceBuffer
u8    UAV   BeeIndirectArgs
u9    UAV   ButterflyInstanceBuffer
u10   UAV   ButterflyIndirectArgs
u11   UAV   DetailedTileRecordBuffer
u12   UAV   DetailedTileIndirectArgs
u13   UAV   DenseGrassInstanceBuffer
u14   UAV   DenseGrassIndirectArgs
u15   UAV   SparseGrassInstanceBuffer
u16   UAV   SparseGrassIndirectArgs
u17   UAV   TreeInstanceBuffer
u18   UAV   TreeIndirectArgs
u19   UAV   RockInstanceBuffer
u20   UAV   RockIndirectArgs
u21   UAV   TerrainChunkInstanceBuffer
u22   UAV   TerrainChunkIndirectArgs
```

### Mesh Shaders (Per-Geometry PSO)
```
Each mesh shader PSO has its own root signature:
b0    CBV   EICBData
t0    SRV   [GeometryType]InstanceBuffer (same resource as UAV)
```

### Amplification + Mesh Shader (Tree PSO)
```
b0    CBV   EICBData
t0    SRV   TreeInstanceBuffer
// Payload passed via groupshared/payload mechanism
```

---

## Render Order (Z-buffer correctness)

```
1. Terrain       (opaque, large, renders first for early-Z)
2. Trees         (AS+MS, opaque/alpha-test)
3. Rocks         (opaque)
4. Mushrooms     (opaque)
5. Flowers Dense (alpha-test)
6. Flowers Sparse(alpha-test)
7. Dense Grass   (alpha-test)
8. Sparse Grass  (alpha-test)
9. Bees          (alpha-blend, animated)
10. Butterflies  (alpha-blend, animated)
```

---

## Implementation Order

```
Phase 1: Mushroom Pipeline ✅ (已完成)
    ↓
Phase 2: Flowers (2 LOD levels)
    - 2.1: Extend computemeshcommon.h with FlowerInstanceData
    - 2.2: Add flower generation to ei_generate_instances_cs.hlsl
    - 2.3: Create flower_dense_worldgen_ms.hlsl
    - 2.4: Create flower_sparse_worldgen_ms.hlsl
    - 2.5: Add flower buffers/PSOs to computemeshrendermodule
    ↓
Phase 3: Bees & Butterflies
    - 3.1: Add insect generation to ei_generate_instances_cs.hlsl
    - 3.2: Create bee_worldgen_ms.hlsl
    - 3.3: Create butterfly_worldgen_ms.hlsl
    - 3.4: Add insect buffers/PSOs (daytime-only logic)
    ↓
Phase 4: Grass (Option B: Separate Pass)
    - 4.1: Add DetailedTileRecord, grass instance data structures
    - 4.2: Add sparse grass + DetailedTileRecord generation to main CS
    - 4.3: Create ei_generate_dense_grass_cs.hlsl (Pass 1b)
    - 4.4: Update barrier sequence for Pass 1b
    - 4.5: Create densegrass_worldgen_ms.hlsl, sparsegrass_worldgen_ms.hlsl
    ↓
Phase 5: Trees & Rocks (Amplification Shader)
    - 5.1: Add TreeInstanceData, RockInstanceData
    - 5.2: Add tree/rock instance generation using HasTree()
    - 5.3: Create tree_worldgen_as.hlsl (Amplification Shader)
    - 5.4: Create spline_worldgen_ms.hlsl (port splinerenderer.hlsl)
    - 5.5: Create rock_worldgen_ms.hlsl
    - 5.6: Configure AS+MS PSO for trees
    ↓
Phase 6: Terrain
    - 6.1: Add TerrainChunkInstanceData
    - 6.2: Add terrain chunk generation (per-chunk, not per-tile)
    - 6.3: Create terrain_worldgen_ms.hlsl (port from terrainrenderer.hlsl)
```

---

## Files Summary (All Phases)

### New Shader Files
| File | Phase | Purpose |
|------|-------|---------|
| `shaders/ei_common.hlsl` | 1 ✅ | Shared HLSL header for EI compute shaders |
| `shaders/ei_clear_counters_cs.hlsl` | 1 ✅ | Clear all counters + indirect args |
| `shaders/ei_generate_instances_cs.hlsl` | 1-6 | Main instance generation (ALL biomes/geometry) |
| `shaders/ei_finalize_args_cs.hlsl` | 1 ✅ | Counter → DispatchMesh indirect args |
| `shaders/mushroom_worldgen_ms.hlsl` | 1 ✅ | World-gen mushroom mesh shader |
| `shaders/flower_dense_worldgen_ms.hlsl` | 2 | World-gen dense flower mesh shader |
| `shaders/flower_sparse_worldgen_ms.hlsl` | 2 | World-gen sparse flower mesh shader |
| `shaders/bee_worldgen_ms.hlsl` | 3 | World-gen bee mesh shader |
| `shaders/butterfly_worldgen_ms.hlsl` | 3 | World-gen butterfly mesh shader |
| `shaders/ei_generate_dense_grass_cs.hlsl` | 4 | Dense grass generation (Pass 1b) |
| `shaders/densegrass_worldgen_ms.hlsl` | 4 | World-gen dense grass mesh shader |
| `shaders/sparsegrass_worldgen_ms.hlsl` | 4 | World-gen sparse grass mesh shader |
| `shaders/tree_worldgen_as.hlsl` | 5 | **Tree Amplification Shader** |
| `shaders/spline_worldgen_ms.hlsl` | 5 | Spline Mesh Shader (from AS payload) |
| `shaders/rock_worldgen_ms.hlsl` | 5 | Rock mesh shader |
| `shaders/terrain_worldgen_ms.hlsl` | 6 | Terrain chunk mesh shader |

### Modified Files
| File | Phase | Changes |
|------|-------|---------|
| `shaders/computemeshcommon.h` | 1-6 | Add all instance structs, counter indices, payload structs |
| `computemeshrendermodule.cpp` | 1-6 | Buffers, PSOs (including AS+MS), root sigs, execute flow |
| `computemeshrendermodule.h` | 1-6 | Member variables for all geometry types |

---

## Verification Plan

### Phase 1 (Mushrooms) ✅
已完成验证。

### Phase 2 (Flowers) Testing
1. **Visual Check**: Flowers in grassland biome areas
2. **LOD Transition**: At ~100m, flowers should switch from dense to sparse rendering
3. **Biome Blending**: Flower density should follow `biomeWeight.z`
4. **PIX**: Verify two separate ExecuteIndirect calls for dense vs sparse

### Phase 3 (Insects) Testing
1. **Daytime Check**: Bees and butterflies only appear during daytime
2. **Distance Check**: Bees < 40m, butterflies < 25m
3. **Animation**: Verify wing/flight animation via ShaderTime

### Phase 4 (Grass) Testing
1. **Pass 1b Execution**: Verify ExecuteIndirect(GenerateDenseGrassCS) dispatches correctly
2. **DetailedTileRecord Count**: Check counter value before/after Pass 1b
3. **Performance**: Compare frame time vs hypothetical nested loop approach
4. **LOD Transition**: Dense (< 80m) to sparse (80-250m) smooth transition

### Phase 5 (Trees/Rocks) Testing
1. **AS Dispatch**: Verify TreeAmplificationShader dispatches correct number of MS groups
2. **Payload Data**: Use PIX to inspect payload contents
3. **Spline Quality**: Compare rendered trees with original Work Graph version
4. **Tree Types**: Oak (3 splines) vs Pine (2 splines) correct
5. **Wind Animation**: Verify wind affects tree leaves

### Phase 6 (Terrain) Testing
1. **Chunk Coverage**: All visible chunks should have terrain
2. **LOD Levels**: Higher LOD at distance
3. **No Gaps**: LOD transitions should not show gaps
4. **Render Order**: Terrain renders first (behind other geometry)
