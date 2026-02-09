# Work Graphs to Execute Indirect: A Practical Guide

This document explains the core concepts of the D3D12 Work Graphs API and provides a detailed breakdown of how the procedural generation logic from the original Work Graph sample can be reimplemented using a multi-pass `Execute Indirect` pipeline.

## 1. What are Work Graphs?

Work Graphs are a new paradigm in D3D12 for GPU-driven rendering. They allow the GPU to manage its own work by creating a graph of compute or mesh "nodes".

### Key Concepts:

-   **GPU-Driven**: Once initiated by the CPU with a single command, the GPU autonomously decides which nodes to run and how many times, based on the data produced by preceding nodes. This significantly reduces CPU-GPU synchronization and overhead.
-   **Nodes**: Each node is a shader (Compute, Mesh, or Amplification). It takes input "records" from other nodes and can output new records to trigger downstream nodes.
-   **Dynamic Work Generation**: A node can generate a variable amount of work. For example, a culling node can process one chunk and output 64 tile-processing requests, which the GPU then automatically schedules.
-   **Hardware Scheduling**: The GPU hardware and driver are responsible for managing memory for the records and scheduling node executions, providing optimal efficiency.

### Example Flow in this Sample:

1.  **CPU**: Dispatches a single record to the `World` node.
2.  **`World` Node (GPU)**: Culls the world to a grid of visible chunks and outputs records for each.
3.  **`ChunkGrid` Node (GPU)**: Processes each chunk record, culls to find visible tiles, and outputs records for each tile to different "Biome" nodes.
4.  **`Biome` Nodes (GPU)**: Process tile records and generate requests (records) to draw specific objects like trees, grass, or flowers.
5.  **`Draw` Nodes (GPU)**: Receive the drawing requests and render the geometry.

![Simplified Work Graph Dataflow](https://raw.githubusercontent.com/wiki/microsoft/DirectX-Graphics-Samples/images/WorkGraphsMeshNodeSample_Simplified_graph.png)

*Official simplified Work Graph diagram from the sample's documentation.*

The primary benefit is **eliminating the need for the CPU to manage complex culling and rendering logic**. The GPU handles the entire data-driven pipeline on its own.

## 2. Replicating Work Graphs with Execute Indirect

While Work Graphs are powerful, they require very new hardware and drivers. A more compatible approach to achieve GPU-driven rendering is to use a pipeline of Compute Shaders that feed an `Execute Indirect` command.

We can simulate the Work Graph's dataflow by breaking it into a series of explicit compute passes, with buffers acting as the "records" passed between them.

### The Multi-Pass Execute Indirect Pipeline:

Our implementation breaks the single Work Graph dispatch into **5 main passes**:

**Pass 0: Clear Counters**
-   A simple Compute Shader that resets all our atomic counters in various buffers to zero. This is our "reset" state for the frame.

**Pass 1: Generate Instances**
-   This is the largest and most critical Compute Shader pass. It simulates the `World`, `ChunkGrid`, and `Biome` nodes.
-   It performs culling (frustum, distance, etc.) and decides which objects should exist in the world.
-   Instead of outputting "records" to trigger other nodes, it populates large **Instance Buffers** with data for each object (e.g., a buffer with all tree positions, a buffer with all mushroom positions).
-   It uses atomic counters to track how many instances of each object type are generated.

**Pass 1a & 1b (Special Case for Dense Grass):**
-   Dense grass requires special handling because one "tile" can generate 256 grass patches, which is too much work for a single thread.
-   **Pass 1a**: A small shader finalizes the dispatch arguments for the dense grass pass based on the count from Pass 1.
-   **Pass 1b**: An `ExecuteIndirect` call launches a dedicated Compute Shader (`GenerateDenseGrassCS`) to generate the dense grass instances in parallel.

**Pass 2: Finalize Arguments**
-   This pass reads the final counts from the atomic counters (now including the dense grass count).
-   It writes these counts into **Indirect Argument Buffers**. These buffers are formatted specifically for the `ExecuteIndirect` command and tell the GPU how many mesh shader groups to dispatch for each object type.

**Pass 3: Render**
-   This is where the magic happens. Instead of the CPU issuing dozens of draw calls, we issue a single `ExecuteIndirect` command for each object type.
-   This command tells the GPU: "Here is a Mesh Shader. Read the argument buffer at this offset to know how many to run, and read the instance buffer at this offset to get the data for each one."
-   The GPU then dispatches all the rendering work on its own, achieving a similar level of GPU autonomy as Work Graphs for the rendering phase.

### Visualizing the Pipeline

The "Complete Pipeline DAG" diagram below illustrates this entire flow, showing how each Compute Shader (`.CS`) pass writes to buffers, which are then read by the next pass, culminating in the final `Renderers` (Mesh Shaders) pass.

---

# Execute Indirect Pipeline DAG

## Implementation Status

| Phase | Geometry | Status | Approach |
|-------|----------|--------|----------|
| Phase 1 | Mushroom | ✅ COMPLETED | Standard MS |
| Phase 2 | Flowers (Dense + Sparse) | Planned | Standard MS (2 LOD) |
| Phase 3 | Bees + Butterflies | Planned | Standard MS |
| Phase 4 | Grass (Dense + Sparse) | Planned | **Option B: Separate CS Pass** |
| Phase 5 | Trees + Rocks | Planned | **Amplification Shader + MS** |
| Phase 6 | Terrain Chunks | ✅ COMPLETED | Standard MS |

---

## Current Implementation DAG (Terrain + Mushroom)

This diagram shows the simplified pipeline for the currently implemented geometry types: Terrain and Mushrooms.

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end

    subgraph Buffers0["Buffers: After Clear"]
        Counters0[["Counters = 0"]]
        Inst0[("Instance Buffers<br/>(Terrain, Mush) = empty")]
        Args0[("Arg Buffers<br/>(Terrain, Mush) = 0")]
    end

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph Buffers1["Buffers: After Gen"]
        Counters1[["Counters Updated"]]
        TerrainInst[("TerrainInst Populated")]
        MushInst[("MushroomInst Populated")]
    end

    subgraph Pass2["Pass 2: Finalize Args"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph Buffers2["Buffers: Render-Ready"]
        TerrainArgs[("TerrainArgs Populated")]
        MushArgs[("MushroomArgs Populated")]
    end

    subgraph Pass3["Pass 3: Render"]
        direction TB
        TerrainMS(("1. TerrainMS"))
        MushMS(("2. MushroomMS"))
    end

    %% Class Assignments
    class Clear,Gen,Fin,TerrainMS,MushMS shaderNode
    class Counters0,Inst0,Args0,Counters1,TerrainInst,MushInst,TerrainArgs,MushArgs bufferNode

    %% Connections
    Clear --> Buffers0
    
    Buffers0 --> Gen

    Gen --> Counters1
    Gen --> TerrainInst
    Gen --> MushInst

    Counters1 --> Fin
    Fin --> Buffers2

    TerrainInst --> TerrainMS
    MushInst --> MushMS
    TerrainArgs -->|"ExecuteIndirect"| TerrainMS
    MushArgs -->|"ExecuteIndirect"| MushMS
```

---

## Phase 1: Mushroom Pipeline ✅ COMPLETED

每个 buffer 状态是独立的节点，清楚显示 compute shader 之间如何用 buffer 传递数据。

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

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

    %% Class Assignments
    class Clear,Generate,Finalize,MushMS shaderNode
    class Counter0,MushInst0,MushArgs0,Counter1,MushInst1,MushArgs1 bufferNode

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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen1(("GenerateInstancesCS<br/>8×8 threads per group"))
    end

    subgraph TileData["Intermediate Data"]
        DTR[["DetailedTileRecords[Ndt]<br/>(grass-eligible tiles)"]]
        DTCount[["Counter[DETAILED_TILE] = Ndt"]]
        SGrass[["SparseGrassInst[Nsg]<br/>(80-250m)"]]
    end

    subgraph Pass1a["Pass 1a: Fin. Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph TileArgs["Tile IndirectArgs"]
        DTArgs[["DetailedTileArgs = {Ndt, 1, 1}"]]
    end

    subgraph Pass1b["Pass 1b: Gen Dense Grass"]
        Gen2(("GenerateDenseGrassCS<br/>16×16 threads per group<br/>ExecuteIndirect"))
    end

    subgraph GrassData["Dense Grass Data"]
        DGrass[["DenseGrassInst[Ndg]<br/>(< 80m)"]]
    end

    %% Class Assignments
    class Gen1,FinTile,Gen2 shaderNode
    class DTR,DTCount,SGrass,DTArgs,DGrass bufferNode

    %% Connections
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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass1["Pass 1: Gen Instances"]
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

    %% Class Assignments
    class Gen,Fin,AS,MS shaderNode
    class TreeInst,TreeCount,TArgs,Payload bufferNode

    %% Connections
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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px
    classDef cpuNode fill:#90EE90,stroke:#333,stroke-width:2px

    subgraph CPU["CPU"]
        Frustum["Compute Frustum → ChunkGrid bounds"]
    end

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end
    
    subgraph Buffers0["Buffers: After Clear"]
        Counters0[["Counters = 0"]]
        Instances0[["Instance Buffers = empty"]]
        IndirectArgs0[["Indirect Args = 0"]]
    end

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph Buffers1["Buffers: After Gen"]
        Counters1[["Counters Updated<br/>(excl. dense grass)"]]
        Instances1[["Instance Buffers Populated<br/>(Trees, Rocks, Sparse Grass etc.)"]]
        TileRecords[["DetailedTileRecords<br/>(for dense grass)"]]
    end

    subgraph Pass1a["Pass 1a: Fin. Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph Buffers1a["Buffers: Tile Args Ready"]
        TileArgs[["DetailedTileArgs<br/>(Dispatch args for dense grass pass)"]]
    end

    subgraph Pass1b["Pass 1b: Gen Dense Grass"]
        GenGrass(("GenerateDenseGrassCS"))
    end

    subgraph Buffers1b["Buffers: After Dense Grass"]
        Counters2[["Dense Grass Counter Updated"]]
        Instances2[["DenseGrassInst Buffer Populated"]]
    end

    subgraph Pass2["Pass 2: Finalize All Args"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph Buffers2["Buffers: Render-Ready"]
        AllArgs[["All IndirectArgs Populated<br/>(Mushroom, Tree, Grass...)"]]
    end

    subgraph Pass3["Pass 3: Render"]
        Renderers("TerrainMS<br/>TreeAS+SplineMS<br/>RockMS<br/>MushroomMS<br/>FlowerDenseMS<br/>FlowerSparseMS<br/>DenseGrassMS<br/>SparseGrassMS<br/>BeeMS<br/>ButterflyMS")
    end

    %% Class Assignments
    class Frustum cpuNode
    class Clear,Gen,FinTile,GenGrass,Fin,Renderers shaderNode
    class Counters0,Instances0,IndirectArgs0,Counters1,Instances1,TileRecords,TileArgs,Counters2,Instances2,AllArgs bufferNode

    %% Main Flow
    Frustum --> Clear
    Clear --> Buffers0

    Buffers0 --> Gen
    Gen --> Buffers1
    
    Counters1 --> FinTile
    FinTile --> Buffers1a

    TileRecords --> GenGrass
    TileArgs -->|"ExecuteIndirect"| GenGrass
    GenGrass --> Buffers1b
    
    Counters1 --> Fin
    Counters2 --> Fin
    Fin --> Buffers2

    %% Inputs to Render Pass
    Instances1 --> Renderers
    Instances2 --> Renderers
    AllArgs -->|"ExecuteIndirect"| Renderers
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

---

## Work Graph Diagrams

### Simplified Work Graph Dataflow

This diagram shows a simplified dataflow of the original Work Graph implementation. It groups nodes into two main stages: **Instance & Data Generation** and **Rendering**. The red dashed arrows highlight where a large amount of intermediate data (records) is generated and passed between nodes.

```mermaid
graph LR
    classDef entry fill:#FFF,stroke:#333,stroke-width:4px,stroke-dasharray: 5 5;
    classDef compute fill:#bbf,stroke:#333,stroke-width:2px;
    classDef coalescing fill:#fb9,stroke:#333,stroke-width:2px;
    classDef mesh fill:#9fb,stroke:#333,stroke-width:2px;
    classDef gbuffer fill:#ccc,stroke:#333,stroke-width:2px;

    CPU_Entry["CPU Entry Point"]:::entry

    subgraph "Instance & Data Generation"
        World["1. World Culling (thread)"]:::compute
        ChunkGrid["2. Chunk & Tile Dispatch (broadcasting)"]:::compute
        BiomeDispatch["3. Biome Logic (broadcasting)"]:::compute
        GenerateSpline["4a. Generate Spline Data (coalescing)"]:::coalescing
        DetailedTile["4b. Detailed Tile Dispatch (broadcasting)"]:::compute

        CPU_Entry --> World --> ChunkGrid
        
        ChunkGrid -- "Many TileRecords" --> BiomeDispatch
        linkStyle 2 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;
        
        BiomeDispatch -- "Many Tree, Rocks Insts" --> GenerateSpline
        linkStyle 3 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;

        BiomeDispatch -- "Many Grass Requests" --> DetailedTile
        linkStyle 4 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;
    end

    subgraph "Rendering"
        DrawSpline["5a. Draw Splines (mesh)"]:::mesh
        DrawDenseGrass["5b. Draw Dense Grass (mesh)"]:::mesh
        DrawOtherInstanced["5c. Draw Other Instances (mesh)"]:::mesh
        DrawTerrain["Draw Terrain (mesh)"]:::mesh
        GBuffer["G-Buffer"]:::gbuffer

        GenerateSpline --> DrawSpline --> GBuffer
        DetailedTile --> DrawDenseGrass --> GBuffer
        linkStyle 7 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;
        
        BiomeDispatch -- "Many Simple Instances" --> DrawOtherInstanced
        linkStyle 9 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;

        DrawOtherInstanced --> GBuffer
        ChunkGrid -- "Terrain Chunks" --> DrawTerrain --> GBuffer
    end
```

---

## Split Execute Indirect Pipeline DAG for Presentation

The following diagrams split the complete Execute Indirect pipeline into two halves to fit on presentation slides.

### Part 1: Instance Generation Pipeline (Top Half)

This part shows the pipeline from the CPU frustum culling, through clearing buffers, to generating all primary object instances (excluding dense grass) and the intermediate `DetailedTileRecords` needed for the next stage.

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px
    classDef cpuNode fill:#90EE90,stroke:#333,stroke-width:2px

    subgraph CPU["CPU"]
        Frustum["Compute Frustum → ChunkGrid bounds"]
    end

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end
    
    subgraph Buffers0["Buffers: After Clear"]
        Counters0[["Counters = 0"]]
        Instances0[["Instance Buffers = empty"]]
        IndirectArgs0[["Indirect Args = 0"]]
    end

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph Buffers1["Buffers: After Gen"]
        Counters1[["Counters Updated<br/>(excl. dense grass)"]]
        Instances1[["Instance Buffers Populated<br/>(Trees, Rocks, Sparse Grass etc.)"]]
        TileRecords[["DetailedTileRecords<br/>(for dense grass)"]]
    end

    %% Class Assignments
    class Frustum cpuNode
    class Clear,Gen shaderNode
    class Counters0,Instances0,IndirectArgs0,Counters1,Instances1,TileRecords bufferNode

    %% Main Flow
    Frustum --> Clear
    Clear --> Buffers0
    Buffers0 --> Gen
    Gen --> Buffers1
```

### Part 2: Dense Grass Generation & Final Rendering (Bottom Half)

This part continues from the output of Part 1. It shows how `DetailedTileRecords` are used to generate dense grass instances via an ExecuteIndirect call, followed by the finalization of all rendering arguments and the final multi-stage render pass.

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px
    
    subgraph FromPart1["From Part 1"]
        direction LR
        Counters1[["Counters Updated"]]
        Instances1[["Instance Buffers Populated"]]
        TileRecords[["DetailedTileRecords"]]
    end
    
    subgraph Pass1a["Pass 1a: Fin. Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph Buffers1a["Buffers: Tile Args Ready"]
        TileArgs[["DetailedTileArgs<br/>(Dispatch args for dense grass pass)"]]
    end

    subgraph Pass1b["Pass 1b: Gen Dense Grass"]
        GenGrass(("GenerateDenseGrassCS"))
    end

    subgraph Buffers1b["Buffers: After Dense Grass"]
        Counters2[["Dense Grass Counter Updated"]]
        Instances2[["DenseGrassInst Buffer Populated"]]
    end

    subgraph Pass2["Pass 2: Finalize All Args"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph Buffers2["Buffers: Render-Ready"]
        AllArgs[["All IndirectArgs Populated<br/>(Mushroom, Tree, Grass...)"]]
    end

    subgraph Pass3["Pass 3: Render"]
        Renderers("TerrainMS<br/>TreeAS+SplineMS<br/>RockMS<br/>MushroomMS<br/>FlowerDenseMS<br/>FlowerSparseMS<br/>DenseGrassMS<br/>SparseGrassMS<br/>BeeMS<br/>ButterflyMS")
    end

    %% Class Assignments
    class FinTile,GenGrass,Fin,Renderers shaderNode
    class Counters1,Instances1,TileRecords,TileArgs,Counters2,Instances2,AllArgs bufferNode

    %% Connections
    Counters1 --> FinTile
    FinTile --> Buffers1a

    TileRecords --> GenGrass
    TileArgs -->|"ExecuteIndirect"| GenGrass
    GenGrass --> Buffers1b
    
    Counters1 --> Fin
    Counters2 --> Fin
    Fin --> Buffers2

    %% Inputs to Render Pass
    Instances1 --> Renderers
    Instances2 --> Renderers
    AllArgs -->|"ExecuteIndirect"| Renderers
```

## Implementation Status

| Phase | Geometry | Status | Approach |
|-------|----------|--------|----------|
| Phase 1 | Mushroom | ✅ COMPLETED | Standard MS |
| Phase 2 | Flowers (Dense + Sparse) | Planned | Standard MS (2 LOD) |
| Phase 3 | Bees + Butterflies | Planned | Standard MS |
| Phase 4 | Grass (Dense + Sparse) | Planned | **Option B: Separate CS Pass** |
| Phase 5 | Trees + Rocks | Planned | **Amplification Shader + MS** |
| Phase 6 | Terrain Chunks | ✅ COMPLETED | Standard MS |

---

## Current Implementation DAG (Terrain + Mushroom)

This diagram shows the simplified pipeline for the currently implemented geometry types: Terrain and Mushrooms.

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end

    subgraph Buffers0["Buffers: After Clear"]
        Counters0[["Counters = 0"]]
        Inst0[("Instance Buffers<br/>(Terrain, Mush) = empty")]
        Args0[("Arg Buffers<br/>(Terrain, Mush) = 0")]
    end

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph Buffers1["Buffers: After Gen"]
        Counters1[["Counters Updated"]]
        TerrainInst[("TerrainInst Populated")]
        MushInst[("MushroomInst Populated")]
    end

    subgraph Pass2["Pass 2: Finalize Args"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph Buffers2["Buffers: Render-Ready"]
        TerrainArgs[("TerrainArgs Populated")]
        MushArgs[("MushroomArgs Populated")]
    end

    subgraph Pass3["Pass 3: Render"]
        direction TB
        TerrainMS(("1. TerrainMS"))
        MushMS(("2. MushroomMS"))
    end

    %% Class Assignments
    class Clear,Gen,Fin,TerrainMS,MushMS shaderNode
    class Counters0,Inst0,Args0,Counters1,TerrainInst,MushInst,TerrainArgs,MushArgs bufferNode

    %% Connections
    Clear --> Buffers0
    
    Buffers0 --> Gen

    Gen --> Counters1
    Gen --> TerrainInst
    Gen --> MushInst

    Counters1 --> Fin
    Fin --> Buffers2

    TerrainInst --> TerrainMS
    MushInst --> MushMS
    TerrainArgs -->|"ExecuteIndirect"| TerrainMS
    MushArgs -->|"ExecuteIndirect"| MushMS
```

---

## Phase 1: Mushroom Pipeline ✅ COMPLETED

每个 buffer 状态是独立的节点，清楚显示 compute shader 之间如何用 buffer 传递数据。

```mermaid
flowchart LR
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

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

    %% Class Assignments
    class Clear,Generate,Finalize,MushMS shaderNode
    class Counter0,MushInst0,MushArgs0,Counter1,MushInst1,MushArgs1 bufferNode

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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen1(("GenerateInstancesCS<br/>8×8 threads per group"))
    end

    subgraph TileData["Intermediate Data"]
        DTR[["DetailedTileRecords[Ndt]<br/>(grass-eligible tiles)"]]
        DTCount[["Counter[DETAILED_TILE] = Ndt"]]
        SGrass[["SparseGrassInst[Nsg]<br/>(80-250m)"]]
    end

    subgraph Pass1a["Pass 1a: Fin. Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph TileArgs["Tile IndirectArgs"]
        DTArgs[["DetailedTileArgs = {Ndt, 1, 1}"]]
    end

    subgraph Pass1b["Pass 1b: Gen Dense Grass"]
        Gen2(("GenerateDenseGrassCS<br/>16×16 threads per group<br/>ExecuteIndirect"))
    end

    subgraph GrassData["Dense Grass Data"]
        DGrass[["DenseGrassInst[Ndg]<br/>(< 80m)"]]
    end

    %% Class Assignments
    class Gen1,FinTile,Gen2 shaderNode
    class DTR,DTCount,SGrass,DTArgs,DGrass bufferNode

    %% Connections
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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    subgraph Pass1["Pass 1: Gen Instances"]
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

    %% Class Assignments
    class Gen,Fin,AS,MS shaderNode
    class TreeInst,TreeCount,TArgs,Payload bufferNode

    %% Connections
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
    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px
    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px
    classDef cpuNode fill:#90EE90,stroke:#333,stroke-width:2px

    subgraph CPU["CPU"]
        Frustum["Compute Frustum → ChunkGrid bounds"]
    end

    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end
    
    subgraph Buffers0["Buffers: After Clear"]
        Counters0[["Counters = 0"]]
        Instances0[["Instance Buffers = empty"]]
        IndirectArgs0[["Indirect Args = 0"]]
    end

    subgraph Pass1["Pass 1: Gen Instances"]
        Gen(("GenerateInstancesCS"))
    end

    subgraph Buffers1["Buffers: After Gen"]
        Counters1[["Counters Updated<br/>(excl. dense grass)"]]
        Instances1[["Instance Buffers Populated<br/>(Trees, Rocks, Sparse Grass etc.)"]]
        TileRecords[["DetailedTileRecords<br/>(for dense grass)"]]
    end

    subgraph Pass1a["Pass 1a: Fin. Tile Args"]
        FinTile(("FinalizeDetailedTileArgsCS"))
    end

    subgraph Buffers1a["Buffers: Tile Args Ready"]
        TileArgs[["DetailedTileArgs<br/>(Dispatch args for dense grass pass)"]]
    end

    subgraph Pass1b["Pass 1b: Gen Dense Grass"]
        GenGrass(("GenerateDenseGrassCS"))
    end

    subgraph Buffers1b["Buffers: After Dense Grass"]
        Counters2[["Dense Grass Counter Updated"]]
        Instances2[["DenseGrassInst Buffer Populated"]]
    end

    subgraph Pass2["Pass 2: Finalize All Args"]
        Fin(("FinalizeArgsCS"))
    end

    subgraph Buffers2["Buffers: Render-Ready"]
        AllArgs[["All IndirectArgs Populated<br/>(Mushroom, Tree, Grass...)"]]
    end

    subgraph Pass3["Pass 3: Render"]
        Renderers("TerrainMS<br/>TreeAS+SplineMS<br/>RockMS<br/>MushroomMS<br/>FlowerDenseMS<br/>FlowerSparseMS<br/>DenseGrassMS<br/>SparseGrassMS<br/>BeeMS<br/>ButterflyMS")
    end

    %% Class Assignments
    class Frustum cpuNode
    class Clear,Gen,FinTile,GenGrass,Fin,Renderers shaderNode
    class Counters0,Instances0,IndirectArgs0,Counters1,Instances1,TileRecords,TileArgs,Counters2,Instances2,AllArgs bufferNode

    %% Main Flow
    Frustum --> Clear
    Clear --> Buffers0

    Buffers0 --> Gen
    Gen --> Buffers1
    
    Counters1 --> FinTile
    FinTile --> Buffers1a

    TileRecords --> GenGrass
    TileArgs -->|"ExecuteIndirect"| GenGrass
    GenGrass --> Buffers1b
    
    Counters1 --> Fin
    Counters2 --> Fin
    Fin --> Buffers2

    %% Inputs to Render Pass
    Instances1 --> Renderers
    Instances2 --> Renderers
    AllArgs -->|"ExecuteIndirect"| Renderers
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



---



## Work Graph Diagrams



### Simplified Work Graph Dataflow



This diagram shows a simplified dataflow of the original Work Graph implementation. It groups nodes into two main stages: **Instance & Data Generation** and **Rendering**. The red dashed arrows highlight where a large amount of intermediate data (records) is generated and passed between nodes.



```mermaid

graph TD

    classDef entry fill:#FFF,stroke:#333,stroke-width:4px,stroke-dasharray: 5 5;

    classDef compute fill:#bbf,stroke:#333,stroke-width:2px;

    classDef coalescing fill:#fb9,stroke:#333,stroke-width:2px;

    classDef mesh fill:#9fb,stroke:#333,stroke-width:2px;

    classDef gbuffer fill:#ccc,stroke:#333,stroke-width:2px;



    CPU_Entry["CPU Entry Point"]:::entry



    subgraph "Instance & Data Generation"

        World["1. World Culling (thread)"]:::compute

        ChunkGrid["2. Chunk & Tile Dispatch (broadcasting)"]:::compute

        BiomeDispatch["3. Biome Logic (broadcasting)"]:::compute

        GenerateSpline["4a. Generate Spline Data (coalescing)"]:::coalescing

        DetailedTile["4b. Detailed Tile Dispatch (broadcasting)"]:::compute



        CPU_Entry --> World --> ChunkGrid

        

        ChunkGrid -- "Many TileRecords" --> BiomeDispatch

        linkStyle 2 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;

        

        BiomeDispatch -- "Many Spline Requests" --> GenerateSpline

        linkStyle 3 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;



        BiomeDispatch -- "Many Grass Requests" --> DetailedTile

        linkStyle 4 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;

    end



    subgraph "Rendering"

        DrawSpline["5a. Draw Complex Geometry (mesh)"]:::mesh

        DrawDenseGrass["5b. Draw Dense Grass (mesh)"]:::mesh

        DrawOtherInstanced["5c. Draw Other Instances (mesh)"]:::mesh

        DrawTerrain["Draw Terrain (mesh)"]:::mesh

        GBuffer["G-Buffer"]:::gbuffer



        GenerateSpline --> DrawSpline --> GBuffer

        DetailedTile --> DrawDenseGrass --> GBuffer

        

        BiomeDispatch -- "Many Simple Instances" --> DrawOtherInstanced

        linkStyle 9 stroke-width:3px,stroke:red,stroke-dasharray: 5 2;



        DrawOtherInstanced --> GBuffer

        ChunkGrid -- "Terrain Chunks" --> DrawTerrain --> GBuffer

    end

```



---



## Split Execute Indirect Pipeline DAG for Presentation



The following diagrams split the complete Execute Indirect pipeline into two halves to fit on presentation slides.



### Part 1: Instance Generation Pipeline (Top Half)



This part shows the pipeline from the CPU frustum culling, through clearing buffers, to generating all primary object instances (excluding dense grass) and the intermediate `DetailedTileRecords` needed for the next stage.



```mermaid

flowchart LR

    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px

    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    classDef cpuNode fill:#90EE90,stroke:#333,stroke-width:2px



    subgraph CPU["CPU"]

        Frustum["Compute Frustum → ChunkGrid bounds"]

    end



    subgraph Pass0["Pass 0: Clear"]

        Clear(("ClearCountersCS"))

    end

    

    subgraph Buffers0["Buffers: After Clear"]

        Counters0[["Counters = 0"]]

        Instances0[["Instance Buffers = empty"]]

        IndirectArgs0[["Indirect Args = 0"]]

    end



    subgraph Pass1["Pass 1: Gen Instances"]

        Gen(("GenerateInstancesCS"))

    end



    subgraph Buffers1["Buffers: After Gen"]

        Counters1[["Counters Updated<br/>(excl. dense grass)"]]

        Instances1[["Instance Buffers Populated<br/>(Trees, Rocks, Sparse Grass etc.)"]]

        TileRecords[["DetailedTileRecords<br/>(for dense grass)"]]

    end



    %% Class Assignments

    class Frustum cpuNode

    class Clear,Gen shaderNode

    class Counters0,Instances0,IndirectArgs0,Counters1,Instances1,TileRecords bufferNode



    %% Main Flow

    Frustum --> Clear

    Clear --> Buffers0

    Buffers0 --> Gen

    Gen --> Buffers1

```



### Part 2: Dense Grass Generation & Final Rendering (Bottom Half)



This part continues from the output of Part 1. It shows how `DetailedTileRecords` are used to generate dense grass instances via an ExecuteIndirect call, followed by the finalization of all rendering arguments and the final multi-stage render pass.



```mermaid

flowchart LR

    classDef shaderNode fill:#F08080,stroke:#333,stroke-width:2px

    classDef bufferNode fill:#87CEFA,stroke:#333,stroke-width:2px

    

    subgraph FromPart1["From Part 1"]

        direction LR

        Counters1[["Counters Updated"]]

        Instances1[["Instance Buffers Populated"]]

        TileRecords[["DetailedTileRecords"]]

    end

    

    subgraph Pass1a["Pass 1a: Fin. Tile Args"]

        FinTile(("FinalizeDetailedTileArgsCS"))

    end



    subgraph Buffers1a["Buffers: Tile Args Ready"]

        TileArgs[["DetailedTileArgs<br/>(Dispatch args for dense grass pass)"]]

    end



    subgraph Pass1b["Pass 1b: Gen Dense Grass"]

        GenGrass(("GenerateDenseGrassCS"))

    end



    subgraph Buffers1b["Buffers: After Dense Grass"]

        Counters2[["Dense Grass Counter Updated"]]

        Instances2[["DenseGrassInst Buffer Populated"]]

    end



    subgraph Pass2["Pass 2: Finalize All Args"]

        Fin(("FinalizeArgsCS"))

    end



    subgraph Buffers2["Buffers: Render-Ready"]

        AllArgs[["All IndirectArgs Populated<br/>(Mushroom, Tree, Grass...)"]]

    end



    subgraph Pass3["Pass 3: Render"]

        Renderers("TerrainMS<br/>TreeAS+SplineMS<br/>RockMS<br/>MushroomMS<br/>FlowerDenseMS<br/>FlowerSparseMS<br/>DenseGrassMS<br/>SparseGrassMS<br/>BeeMS<br/>ButterflyMS")

    end



    %% Class Assignments

    class FinTile,GenGrass,Fin,Renderers shaderNode

    class Counters1,Instances1,TileRecords,TileArgs,Counters2,Instances2,AllArgs bufferNode



    %% Connections

    Counters1 --> FinTile

    FinTile --> Buffers1a



    TileRecords --> GenGrass

    TileArgs -->|"ExecuteIndirect"| GenGrass

    GenGrass --> Buffers1b

    

    Counters1 --> Fin

    Counters2 --> Fin

    Fin --> Buffers2



    %% Inputs to Render Pass

    Instances1 --> Renderers

    Instances2 --> Renderers

    AllArgs -->|"ExecuteIndirect"| Renderers

```
