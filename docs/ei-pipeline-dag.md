# Execute Indirect Pipeline DAG

## Implementation Status

| Phase | Geometry | Status | Approach |
|-------|----------|--------|----------|
| Phase 1 | Mushroom | ✅ COMPLETED | Standard MS |
| Phase 2 | Flowers (Dense + Sparse) | Planned | Standard MS (2 LOD) |
| Phase 3 | Bees + Butterflies | Planned | Standard MS |
| Phase 4 | Grass (Dense + Sparse) | Planned | **Option B: Separate CS Pass** |
| Phase 5 | Trees + Rocks | Planned | **Amplification Shader + MS** |
| Phase 6 | Terrain Chunks | Planned | Standard MS |

---

## Phase 1: Mushroom Pipeline ✅ COMPLETED

每个 buffer 状态是独立的节点，清楚显示 compute shader 之间如何用 buffer 传递数据。

```mermaid
flowchart LR
    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end

    subgraph Buffers0["After Clear"]
        Counter0[["Counter = 0"]]
        MushInst0[["MushInst = empty"]]
        MushArgs0[["MushArgs = {0,1,1}"]]
    end

    subgraph Pass1["Pass 1: Generate"]
        Generate(("GenerateInstancesCS"))
    end

    subgraph Buffers1["After Generate"]
        Counter1[["Counter = N"]]
        MushInst1[["MushInst = positions[N]"]]
    end

    subgraph Pass2["Pass 2: Finalize"]
        Finalize(("FinalizeArgsCS"))
    end

    subgraph Buffers2["After Finalize"]
        MushArgs1[["MushArgs = {N,1,1}"]]
    end

    subgraph Pass3["Pass 3: Render"]
        MushMS(("MushroomMS"))
    end

    %% Clear outputs
    Clear --> Counter0
    Clear --> MushInst0
    Clear --> MushArgs0

    %% Generate inputs/outputs
    Counter0 --> Generate
    Generate --> Counter1
    Generate --> MushInst1

    %% Finalize inputs/outputs
    Counter1 --> Finalize
    Finalize --> MushArgs1

    %% Mesh shader inputs
    MushInst1 --> MushMS
    MushArgs1 -->|"ExecuteIndirect"| MushMS
```

## 简化线性视图 (Phase 1)

```
┌─────────────────┐
│ ClearCountersCS │
└────────┬────────┘
         │ writes
         ▼
┌─────────────────────────────────────────────────┐
│  Counter = 0    MushInst = []    MushArgs = 0   │
└─────────────────────────┬───────────────────────┘
                          │ reads Counter
                          ▼
              ┌───────────────────────┐
              │ GenerateInstancesCS   │
              │ (dispatch: tiles×tiles)│
              └───────────┬───────────┘
                          │ writes
                          ▼
┌─────────────────────────────────────────────────┐
│  Counter = N              MushInst = [pos0..N]  │
└──────────┬──────────────────────────┬───────────┘
           │ reads Counter            │
           ▼                          │
   ┌───────────────┐                  │
   │ FinalizeArgsCS│                  │
   └───────┬───────┘                  │
           │ writes                   │
           ▼                          │
┌────────────────────┐                │
│ MushArgs = {N,1,1} │                │
└─────────┬──────────┘                │
          │                           │
          │ ExecuteIndirect           │ SRV (t0)
          │ (dispatch count)          │ (instance data)
          ▼                           ▼
        ┌───────────────────────────────┐
        │      MushroomWorldGenMS       │
        │   (renders N mushrooms)       │
        └───────────────────────────────┘
```

---

## Phase 4: Grass (Option B: Separate Dense Grass Pass)

### 决策：采用 Option B

**原因：** 原始 Work Graph 使用 `DetailedTile` 节点生成 dense grass，每个 detailed tile 有 16×16 = 256 个 grass patches。在单一 CS 中嵌套 256 次迭代会导致严重的性能问题。

### Two-Stage Dense Grass Generation

```mermaid
flowchart LR
    subgraph Pass1["Pass 1: Generate Instances"]
        Gen1(("GenerateInstancesCS<br/>8×8 threads per group"))
    end

    subgraph TileData["Intermediate Data"]
        DTR[["DetailedTileRecords[Ndt]<br/>(grass-eligible tiles)"]]
        DTCount[["Counter[DETAILED_TILE] = Ndt"]]
        SGrass[["SparseGrassInst[Nsg]<br/>(80-250m)"]]
    end

    subgraph Pass1a["Pass 1a: Finalize Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph TileArgs["Tile IndirectArgs"]
        DTArgs[["DetailedTileArgs = {Ndt, 1, 1}"]]
    end

    subgraph Pass1b["Pass 1b: Generate Dense Grass"]
        Gen2(("GenerateDenseGrassCS<br/>16×16 threads per group<br/>ExecuteIndirect"))
    end

    subgraph GrassData["Dense Grass Data"]
        DGrass[["DenseGrassInst[Ndg]<br/>(< 80m)"]]
    end

    Gen1 --> DTR
    Gen1 --> DTCount
    Gen1 --> SGrass

    DTCount --> FinTile
    FinTile --> DTArgs

    DTR --> Gen2
    DTArgs -->|"ExecuteIndirect"| Gen2
    Gen2 --> DGrass
```

### 数据流详解

```
Pass 1: GenerateInstancesCS
├── Input: ChunkGrid bounds from CPU
├── Per DetailedTile (if dist < 80m && biome != mountain):
│   └── Write DetailedTileRecord {GridPosition, BiomeWeights, Distance}
└── Per DetailedTile (if 80m < dist < 250m):
    └── Write SparseGrassInstance {GridPosition}

        ↓ UAV Barrier

Pass 1a: FinalizeDetailedTileArgsCS
├── Input: Counter[DETAILED_TILE]
└── Output: DetailedTileArgs = {Ndt, 1, 1}

        ↓ UAV Barrier + Transition

Pass 1b: GenerateDenseGrassCS (ExecuteIndirect)
├── Dispatch: {DetailedTileCount, 1, 1}
├── ThreadGroup: 16×16 = 256 threads (one per grass patch)
├── Input: DetailedTileRecords[groupId]
└── Per Grass Patch:
    ├── Terrain normal check
    ├── Biome transition cull
    ├── Distance + frustum cull
    └── Write DenseGrassInstance {Position, Height, BladeOffset}

        ↓ UAV Barrier

Pass 2: FinalizeArgsCS (normal)
```

### 为什么 Option B 更好？

| Metric | Option A (Nested Loop) | Option B (Separate Pass) |
|--------|------------------------|--------------------------|
| Iterations/thread | 256 | 1 |
| Terrain lookups | 64×256 = 16384 per tile | 256 per tile (in Pass 1b) |
| Thread divergence | High (early exits) | Low (one grass patch per thread) |
| Memory coherence | Poor | Good |
| Parallelism | Limited | Fully parallel |

---

## Phase 5: Trees & Rocks (Amplification Shader)

### 决策：采用 Amplification Shader 生成 Spline

**原因：**
1. 原始 `DrawSplineRecord` 结构非常大 (~8KB for 32 splines)
2. 树需要动态生成 spline 控制点（trunk, branch, leaves）
3. AS 可以在 MS 之前执行计算，通过 payload 传递数据

### Amplification Shader Architecture

```mermaid
flowchart LR
    subgraph Pass1["Pass 1: Generate Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph TreeData["Tree Instance Data"]
        TreeInst[["TreeInstanceBuffer[Nt]<br/>{position, type, seed}"]]
        TreeCount[["Counter[TREE] = Nt"]]
    end

    subgraph Pass2["Pass 2: Finalize"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph TreeArgs["Tree IndirectArgs"]
        TArgs[["TreeArgs = {Nt, 1, 1}"]]
    end

    subgraph Pass3["Pass 3: Render Trees"]
        subgraph ASGroup["Per Tree (ExecuteIndirect)"]
            AS(("TreeAmplificationShader<br/>[numthreads(1,1,1)]"))
            Payload[["SplinePayload<br/>~900 bytes per tree<br/>(3 splines × 8 control points)"]]
            MS(("SplineMeshShader<br/>[numthreads(128,1,1)]<br/>DispatchMesh(numSplines,1,1)"))
        end
    end

    Gen --> TreeInst
    Gen --> TreeCount
    TreeCount --> Fin
    Fin --> TArgs

    TreeInst --> AS
    TArgs -->|"ExecuteIndirect"| AS
    AS -->|"generates"| Payload
    AS -->|"DispatchMesh(2-3)"| MS
    Payload -->|"in payload"| MS
```

### Amplification Shader 数据流

```
ExecuteIndirect → TreeAmplificationShader (per tree)
│
├── Read TreeInstanceData[groupId]
│   └── {Position, TreeType, Seed}
│
├── Compute basePosition = GetTerrainPosition(Position)
│
├── if TreeType == OAK:
│   ├── Generate Trunk Spline (5 control points)
│   ├── Generate Branch Spline (3 control points)
│   ├── Generate Leaves Spline (4 control points)
│   └── numSplines = 3
│
├── else if TreeType == PINE:
│   ├── Generate Trunk Spline (2 control points)
│   ├── Generate Leaves Spline (7 control points)
│   └── numSplines = 2
│
├── Pack into SplinePayload:
│   └── For each spline: Color, RotationOffset, WindStrength,
│       ControlPointCount, ControlPoints[8]
│
└── DispatchMesh(numSplines, 1, 1)
         │
         ▼
    SplineMeshShader (per spline)
    ├── Read spline data from payload
    ├── Generate vertex rings for each control point
    ├── Connect rings with triangles
    └── Output vertices + indices
```

### SplinePayload 结构 (AS → MS)

```
SplinePayload (per tree, ~900 bytes total):
┌─────────────────────────────────────────────────────┐
│ Spline 0 (Trunk)                                    │
│   ├── SplineColor: float3                           │
│   ├── RotationOffset: float                         │
│   ├── WindStrength: float2                          │
│   ├── ControlPointCount: uint                       │
│   └── ControlPoints[8]:                             │
│       └── {Position:float3, VertexCount:uint,       │
│            Radius:float2, NoiseAmplitude:float}     │
├─────────────────────────────────────────────────────┤
│ Spline 1 (Branch/Leaves)                            │
│   └── ... same structure                            │
├─────────────────────────────────────────────────────┤
│ Spline 2 (Leaves, Oak only)                         │
│   └── ... same structure                            │
└─────────────────────────────────────────────────────┘

Per-spline: ~288 bytes
Total (3 splines): ~864 bytes << 16KB payload limit ✅
```

### Amplification Shader vs Other Approaches

| Approach | Visual Quality | Complexity | Performance | Memory |
|----------|---------------|------------|-------------|--------|
| Billboard | Low (flat) | Simple | Best | Minimal |
| CS → Buffer → MS | High | High | Medium | ~8KB/tree |
| **AS → MS (chosen)** | High | Medium | Good | ~1KB/tree payload |

---

## Complete Pipeline DAG (All Phases)

```mermaid
flowchart LR
    subgraph CPU["CPU (per frame)"]
        Frustum["Compute Frustum → ChunkGrid bounds"]
    end

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS<br/>dispatch(1,1,1)"))
    end

    subgraph Pass1["Pass 1: Generate Instances"]
        Gen(("GenerateInstancesCS<br/>dispatch(tilesX, tilesY, 1)<br/>8×8 threads per group"))
    end

    subgraph Pass1a["Pass 1a: Finalize Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS<br/>dispatch(1,1,1)"))
    end

    subgraph Pass1b["Pass 1b: Dense Grass"]
        GenGrass(("GenerateDenseGrassCS<br/>ExecuteIndirect<br/>16×16 threads per group"))
    end

    subgraph Pass2["Pass 2: Finalize Args"]
        Fin(("FinalizeArgsCS<br/>dispatch(1,1,1)"))
    end

    subgraph Pass3["Pass 3: Render"]
        direction TB
        Terrain["1. TerrainMS"]
        Tree["2. TreeAS + SplineMS"]
        Rock["3. RockMS"]
        Mush["4. MushroomMS"]
        FlrD["5. FlowerDenseMS"]
        FlrS["6. FlowerSparseMS"]
        GrassD["7. DenseGrassMS"]
        GrassS["8. SparseGrassMS"]
        Bee["9. BeeMS"]
        Butt["10. ButterflyMS"]
    end

    CPU -->|"ChunkGridOffset/Size"| Pass0
    Pass0 --> Pass1
    Pass1 --> Pass1a
    Pass1a --> Pass1b
    Pass1b --> Pass2
    Pass2 --> Pass3

    Terrain --> Tree --> Rock --> Mush --> FlrD --> FlrS --> GrassD --> GrassS --> Bee --> Butt
```

---

## 数据流表格 (完整管线)

| From | Buffer | Content | To |
|------|--------|---------|-----|
| ClearCountersCS | Counters[0-10] | all zeros | GenerateInstancesCS |
| GenerateInstancesCS | DetailedTileRecords | {gridPos, biomeW, dist} | GenerateDenseGrassCS |
| GenerateInstancesCS | TreeInstanceBuffer | {pos, type, seed} | TreeAmplificationShader |
| GenerateInstancesCS | All other instances | positions | Respective MS |
| FinalizeDetailedTileArgsCS | DetailedTileArgs | {Ndt, 1, 1} | GenerateDenseGrassCS |
| GenerateDenseGrassCS | DenseGrassInst | {pos, height, offset} | DenseGrassMS |
| FinalizeArgsCS | All IndirectArgs | {N, 1, 1} | ExecuteIndirect |
| TreeAmplificationShader | SplinePayload | spline control points | SplineMeshShader |

---

## Barrier Sequence (完整管线)

```
1. ClearCountersCS dispatch(1,1,1)

2. UAV Barriers:
   - CounterBuffer
   - ALL InstanceBuffers
   - ALL IndirectArgsBuffers
   - DetailedTileRecords

3. GenerateInstancesCS dispatch(numTilesX, numTilesY, 1)

4. UAV Barriers:
   - CounterBuffer
   - DetailedTileRecords
   - SparseGrassInstances
   - TreeInstances, RockInstances, etc.

5. FinalizeDetailedTileArgsCS dispatch(1,1,1)

6. UAV Barriers:
   - DetailedTileIndirectArgs

7. Transition: DetailedTileIndirectArgs UAV → IndirectArgument

8. ExecuteIndirect → GenerateDenseGrassCS

9. UAV Barriers:
   - DenseGrassInstanceBuffer
   - CounterBuffer (for dense grass count)

10. FinalizeArgsCS dispatch(1,1,1)

11. UAV Barriers:
    - ALL IndirectArgsBuffers

12. Transitions:
    - ALL IndirectArgsBuffers: UAV → IndirectArgument
    - RenderTarget: SRV → RTV
    - DepthTarget: SRV → DSV

13. BeginRaster + Clear

14. Render loop (for each geometry type):
    ├── SetPSO(TerrainMS) → ExecuteIndirect
    ├── SetPSO(TreeAS+SplineMS) → ExecuteIndirect ← AS+MS pipeline
    ├── SetPSO(RockMS) → ExecuteIndirect
    ├── SetPSO(MushroomMS) → ExecuteIndirect
    ├── SetPSO(FlowerDenseMS) → ExecuteIndirect
    ├── SetPSO(FlowerSparseMS) → ExecuteIndirect
    ├── SetPSO(DenseGrassMS) → ExecuteIndirect
    ├── SetPSO(SparseGrassMS) → ExecuteIndirect
    ├── SetPSO(BeeMS) → ExecuteIndirect
    └── SetPSO(ButterflyMS) → ExecuteIndirect

15. EndRaster

16. Reverse Transitions
```

---

## Counter Buffer Layout

```
CounterBuffer (RWByteAddressBuffer, 44 bytes):

Offset  Index  Geometry Type          Max Instances   Notes
──────────────────────────────────────────────────────────────────
[0]     0      Mushroom               8,192           Woodland biome
[4]     1      Flower (Dense)         16,384          Grassland, < 100m
[8]     2      Flower (Sparse)        8,192           Grassland, 100-300m
[12]    3      Bee                    2,048           Daytime only
[16]    4      Butterfly              2,048           Daytime only
[20]    5      DetailedTile (temp)    4,096           Intermediate for Pass 1b
[24]    6      Dense Grass            65,536          < 80m
[28]    7      Sparse Grass           16,384          80-250m
[32]    8      Tree                   4,096           AS+MS pipeline
[36]    9      Rock                   2,048           Mountain biome
[40]    10     Terrain Chunk          256             Per-chunk
```

---

## Render Order (Z-buffer / Transparency)

```
┌─────────────────────────────────────────────────────────────┐
│  OPAQUE (Front-to-Back for Early-Z efficiency)              │
├─────────────────────────────────────────────────────────────┤
│  1. Terrain        - Large, covers most of screen           │
│  2. Trees          - AS+MS, trunk/branches opaque           │
│  3. Rocks          - Opaque                                 │
│  4. Mushrooms      - Opaque                                 │
├─────────────────────────────────────────────────────────────┤
│  ALPHA-TEST (Any order, but after opaque)                   │
├─────────────────────────────────────────────────────────────┤
│  5. Flowers Dense  - Alpha-test petals                      │
│  6. Flowers Sparse - Alpha-test (simpler geometry)          │
│  7. Dense Grass    - Alpha-test blades                      │
│  8. Sparse Grass   - Alpha-test (fewer blades)              │
├─────────────────────────────────────────────────────────────┤
│  ALPHA-BLEND (Back-to-Front ideally, but small objects)     │
├─────────────────────────────────────────────────────────────┤
│  9. Bees           - Animated, semi-transparent wings       │
│  10. Butterflies   - Animated, colorful wings               │
└─────────────────────────────────────────────────────────────┘
```

---

## PSO Types Summary

| Geometry | PSO Type | Shaders |
|----------|----------|---------|
| Terrain | MS only | TerrainWorldGenMS |
| Trees | **AS + MS** | TreeAmplificationShader + SplineMeshShader |
| Rocks | MS only | RockWorldGenMS |
| Mushrooms | MS only | MushroomWorldGenMS |
| Flowers Dense | MS only | FlowerDenseWorldGenMS |
| Flowers Sparse | MS only | FlowerSparseWorldGenMS |
| Dense Grass | MS only | DenseGrassWorldGenMS |
| Sparse Grass | MS only | SparseGrassWorldGenMS |
| Bees | MS only | BeeWorldGenMS |
| Butterflies | MS only | ButterflyWorldGenMS |

---

## 可行性总结

| Phase | Complexity | Key Challenge | Approach | Feasibility |
|-------|------------|---------------|----------|-------------|
| 1 Mushroom | Low | - | Standard MS | ✅ COMPLETED |
| 2 Flowers | Low | 2 LOD levels | Standard MS | ✅ HIGH |
| 3 Insects | Low | Daytime check | Standard MS | ✅ HIGH |
| 4 Grass | Medium | 256 patches/tile | **Separate CS Pass** | ✅ HIGH |
| 5 Trees | Medium | Spline generation | **Amplification Shader** | ✅ HIGH |
| 5 Rocks | Low | Simple geometry | Standard MS | ✅ HIGH |
| 6 Terrain | Low | Per-chunk generation | Standard MS | ✅ HIGH |

**总体可行性: ✅ HIGH**

关键决策：
1. **Phase 4 (Grass)**: Option B - 分离的 Dense Grass Compute Pass，避免 256 次嵌套循环
2. **Phase 5 (Trees)**: Amplification Shader + Mesh Shader，通过 payload 传递 spline 数据，保持高视觉质量
