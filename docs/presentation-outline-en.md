# Execute Indirect vs Work Graph - Presentation Outline

## Slide 1: Problem Definition

**Title**: Execute Indirect vs Work Graph: Which is Better for GPU-Driven Rendering?

**Bullet Points**:

- **Two Different GPU-Driven Approaches**
  - Work Graph: Hardware-managed scheduling, implicit data passing
  - Execute Indirect: Explicit Compute Passes + indirect draw calls

- **Questions We Want to Answer**
  - Is there a significant difference in memory footprint?
  - Which has better VRAM throughput (read/write bandwidth)?
  - How does performance scale under different workloads?

- **Motivation**
  - Work Graph is a new technology, but only supported on AMD RDNA3+
  - Execute Indirect is the traditional approach with broad hardware support
  - Need experimental data to make informed technology decisions

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Concept Diagram | High-level illustration of both approaches (no numbers) |
| Question Icons | Annotate with "Memory?", "Throughput?", "Performance?" |

---

## Slide 2: Test Case - MeshNodeSample

**Title**: Test Case: AMD Work Graphs Mesh Node Sample

**Bullet Points**:

- **Hierarchical Architecture**
  - World → ChunkGrid → Tile → Geometry Instances
  - Procedural world generation (not pre-loaded)

- **Procedural Instance Generation**
  - Mushrooms, Terrain Tiles
  - Flowers, Bees, Butterflies (planned)

- **Substantial Intermediate Data**
  - Each tile requires biome detection, LOD calculation, frustum culling
  - Counter synchronization, indirect argument generation

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Hierarchy Diagram | World → Chunk → Tile → Instance structure |
| Screenshot | Rendered scene (mushrooms + terrain) |

---

## Slide 3: Work Graph Pipeline Overview

**Title**: Work Graph Pipeline Architecture

**Bullet Points**:

- **Single DispatchGraph Call**
- **Automatic Node Scheduling**
  - World Node → ChunkGrid Node → Tile Node → Mesh Nodes
- **Implicit Data Passing** (driver-managed)
- **Limitation**: AMD RDNA3+ only

**Suggested Visuals**:

```
┌─────────────────────────────────────────────┐
│              DispatchGraph()                │
└──────────────────┬──────────────────────────┘
                   ▼
        ┌──────────────────┐
        │    World Node    │ ← Frustum Culling
        └────────┬─────────┘
                 ▼
        ┌──────────────────┐
        │  ChunkGrid Node  │ ← Chunk Traversal
        └────────┬─────────┘
                 ▼
        ┌──────────────────┐
        │    Tile Node     │ ← Biome Detection
        └────────┬─────────┘
                 ▼
    ┌────────────┴────────────┐
    ▼                         ▼
┌─────────┐             ┌──────────┐
│Mushroom │             │ Terrain  │
│Mesh Node│             │Mesh Node │
└─────────┘             └──────────┘
```

| Type | Content |
|------|---------|
| Flowchart | Work Graph DAG (as above) |
| Annotations | Implicit data flow (dashed arrows) |

---

## Slide 4: Execute Indirect Pipeline Overview

**Title**: Execute Indirect Pipeline Architecture

**Bullet Points**:

- **5 Explicit Passes**
  - Pass 0: ClearCountersCS
  - Pass 1: GenerateInstancesCS
  - Pass 2: FinalizeArgsCS
  - Pass 3: ExecuteIndirect → Mesh Shaders
  - Pass 4: Deferred Shading

- **Explicit Buffer Management**
  - Counter Buffer
  - Instance Buffers
  - Indirect Args

- **Full Hardware Support**: All DX12 GPUs

**Suggested Visuals**:

```
Pass 0        Pass 1           Pass 2         Pass 3          Pass 4
────────────────────────────────────────────────────────────────────►
                                                               Time
┌──────┐   ┌────────────┐   ┌──────────┐   ┌────────────┐   ┌──────┐
│Clear │──►│ Generate   │──►│ Finalize │──►│ Execute    │──►│Shade │
│Count │   │ Instances  │   │   Args   │   │ Indirect   │   │      │
└──────┘   └────────────┘   └──────────┘   └────────────┘   └──────┘
  │              │                │              │
  ▼              ▼                ▼              ▼
[Counter]   [Instance       [Indirect      [G-Buffer]
            Buffers]         Args]
```

| Type | Content |
|------|---------|
| Timeline Diagram | 5-pass flow (as above) |
| Annotations | Buffer locations |

---

## Slide 5: Current Implementation

**Title**: Current Implementation Status

**Bullet Points**:

- **Completed**
  - ✅ Phase 1: Mushroom rendering
  - ✅ Phase 6: Terrain with dynamic LOD

- **Planned**
  - 🔄 Flowers (Dense + Sparse)
  - 🔄 Bees & Butterflies
  - 🔄 Grass, Trees, Rocks

- **Key Features**
  - LOD 0-3 dynamic switching
  - Real-time counter statistics (UI)

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Progress Bar / Gantt Chart | Phase completion status |
| Screenshot | UI statistics panel |
| Table | Geometry types + max instance counts |

---

## Slide 6: Experiment

**Title**: Experiment Objectives and Methodology

**Bullet Points**:

- **Objective**: Compare EI vs WG performance under varying workloads

- **Independent Variable**: `maxMushroomsPerDetailedTile` (3 / 10 / 30 / 100)

- **Metrics**:
  - Frame Time (ms)
  - GPU Memory Usage
  - VRAM Throughput (read/write bytes)
  - Instance Count

- **Baseline**: Ensure identical rendering output between both pipelines

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Table | Experiment parameter settings |
| Flowchart | Experiment workflow (modify params → compile → measure → record) |

---

## Slide 7: Experiment Setting

**Title**: Experiment Environment and Configuration

**Bullet Points**:

- **Hardware**
  - GPU: (insert GPU model)
  - VRAM: XX GB
  - CPU: (model)

- **Software**
  - Windows 11 / DX12
  - Agility SDK 1.xxx

- **Test Scene**
  - ChunkGrid: 8×8 chunks
  - Fixed camera position
  - 4 mushroom density settings

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Spec Table | Hardware/software environment |
| Screenshot | Test scene camera view |
| Parameter Table | 4 density levels with expected instance counts |

---

## Slide 8: Experiment Results

**Title**: Experiment Results

| Type | Content |
|------|---------|
| Line Chart | Frame Time vs Instance Count (EI vs WG) |
| Bar Chart | Memory Usage comparison |
| Scatter Plot | Throughput vs Instance Count |

---

## Slide 9: Observations & Hypothesis

**Title**: Observations & Hypothesis

**Bullet Points**:

- **A. Work Graph Idle Time**
  - Loop of 30 mushrooms per tile
  - Why doesn't WG do other work during long-tail execution?
  - Possible scheduling limitations or occupancy issues

- **B. Execute Indirect L2 Cache Advantage**
  - In this scenario, data may stay entirely in L2 cache
  - Less memory flush overhead
  - **Key Insight**: L2 Cache hit rate reveals the data size threshold

- **C. On-Chip Memory Application Conditions**
  - Work Graph may have advantages when L1 cache is limited
  - On-chip memory benefits only under specific conditions

- **D. Small Intermediate Data in Current Scenario**
  - Total instance data may fit within cache capacity
  - Results in minimal difference between the two approaches

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Timeline Diagram | Work Graph long-tail idle time illustration |
| Diagram | L2 Cache and data flow relationship |

---

## Slide 10: Execute Indirect Architectural Limitations

**Title**: Execute Indirect Architectural Limitations

**Bullet Points**:

- **Fixed Cost of Buffer Writes**
  - AtomicAdd operations cannot be eliminated
  - Real R/W Time (read/write latency)

- **When Data is Small**
  - EI: R/W Time can be saved (stays in cache), but AtomicAdd remains
  - WG: R/W Time can be saved, AND AtomicAdd is eliminated (implicit passing)

- **When Data is Large**
  - WG data spills to Ring Buffer
  - At this point, WG and EI overhead converges

- **Observation: Overlapping**
  - Some degree of execution overlap observed

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Comparison Table | EI vs WG overhead at different data sizes |
| Diagram | AtomicAdd + R/W cost structure |

---

## Slide 11: Conclusion & Next Steps

**Title**: Conclusion & Next Steps

**Bullet Points**:

- **Preliminary Conclusions**
  - In current small-scale scenario, EI and WG perform similarly
  - EI's explicit management offers better debugging and predictability
  - WG advantages may only emerge at larger scales

- **Next: Complete Full Pipeline**
  - Add more geometry types (Flowers, Grass, Trees)
  - Test in larger-scale, more complex scenes
  - Expect to find a **crossover point** (where WG starts to outperform)

- **Next: Isolated Memory Bandwidth Testing**
  - Measure AtomicAdd impact independently
  - Measure R/W Throughput impact independently
  - Find the data size threshold where L2 Cache hit rate drops

**Suggested Visuals**:

| Type | Content |
|------|---------|
| Roadmap | Future work plan |
| Projected Curve Chart | Hypothetical crossover point (EI vs WG vs data size) |
