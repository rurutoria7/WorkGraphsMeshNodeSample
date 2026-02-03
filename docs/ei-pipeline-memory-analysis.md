# ExecuteIndirect Pipeline - Memory and Throughput Analysis

## Overview

This document analyzes the memory footprint and VRAM throughput of the ExecuteIndirect (EI) pipeline,
comparing it with the Work Graph implementation.

---

## 1. Buffer Allocation Summary

### 1.1 Intermediate Data Buffers

| Buffer Name | Struct Size | Max Count | Total Size | Purpose |
|-------------|-------------|-----------|------------|---------|
| CounterBuffer | 4 bytes | 6 | **24 B** | Atomic counters |
| MushroomInstanceBuffer | 16 bytes | 8,192 | **128 KB** | Mushroom instance data |
| MushroomArgsBuffer | 12 bytes | 1 | **12 B** | Indirect dispatch arguments |
| TerrainTileBuffer | 32 bytes | 16,384 | **512 KB** | Terrain tile instances |
| TerrainArgsBuffer | 12 bytes | 1 | **12 B** | Indirect dispatch arguments |
| **Total** | | | **~640 KB** | |

### 1.2 Data Structure Definitions

```cpp
// Mushroom Instance (16 bytes)
struct MushroomInstanceData {
    float4 Position;  // xyz = world pos, w = reserved
};

// Terrain Tile Instance (32 bytes)
struct TerrainTileInstanceData {
    int32_t  ChunkGridPositionX;     // 4B
    int32_t  ChunkGridPositionY;     // 4B
    int32_t  TileIndexX;             // 4B
    int32_t  TileIndexY;             // 4B
    int32_t  LevelOfDetail;          // 4B (0-3)
    uint32_t LODTransitionFlags;     // 4B (packed bool4)
    uint32_t Padding[2];             // 8B (alignment)
};

// Indirect Arguments (12 bytes)
struct DispatchMeshArguments {
    uint32_t ThreadGroupCountX;
    uint32_t ThreadGroupCountY;
    uint32_t ThreadGroupCountZ;
};

// Constant Buffer (272 bytes)
struct EICBData {
    Mat4     ViewProjection;         // 64B
    Mat4     PreviousViewProjection; // 64B
    Mat4     InverseViewProjection;  // 64B
    Vec4     CameraPosition;         // 16B
    Vec4     PreviousCameraPosition; // 16B
    uint32_t ShaderTime;             // 4B
    uint32_t PreviousShaderTime;     // 4B
    float    WindStrength;           // 4B
    float    WindDirection;          // 4B
    int32_t  ChunkGridOffsetX;       // 4B
    int32_t  ChunkGridOffsetY;       // 4B
    uint32_t ChunkGridSizeX;         // 4B
    uint32_t ChunkGridSizeY;         // 4B
    uint32_t ColorByLOD;             // 4B
    uint32_t Padding[3];             // 12B
};
```

---

## 2. Per-Pass VRAM Throughput Analysis

### 2.1 Pass 0: ClearCountersCS (1,1,1 dispatch)

| Operation | Read | Write | Notes |
|-----------|------|-------|-------|
| Clear counters | 0 | 24 B | 6 counters x 4B |
| Clear mushroom args | 0 | 12 B | Set to (0,1,1) |
| Clear terrain args | 0 | 12 B | Set to (0,1,1) |
| **Total** | **0 B** | **48 B** | Minimal workload |

### 2.2 Pass 1: GenerateInstancesCS (numTilesX x numTilesY x 1)

Typical scenario: 8x8 chunks = 64x64 tiles = 4,096 thread groups

| Operation | Est. Count | Per-Item Size | Read | Write |
|-----------|------------|---------------|------|-------|
| CBData read | broadcast | 272 B | 272 B | - |
| Terrain tiles write | ~256-1024 | 32 B | - | 8-32 KB |
| Mushroom instances write | ~512-2048 | 16 B | - | 8-32 KB |
| Atomic counter updates | ~768-3072 | 4 B | 4 B | 4 B |
| **Typical Total** | | | **~4 KB** | **~20-60 KB** |

### 2.3 Pass 2: FinalizeArgsCS (1,1,1 dispatch)

| Operation | Read | Write | Notes |
|-----------|------|-------|-------|
| Read mushroom counter | 4 B | - | counter[0] |
| Read terrain counter | 4 B | - | counter[5] |
| Write mushroom args | - | 4 B | ThreadGroupCountX |
| Write terrain args | - | 4 B | ThreadGroupCountX |
| **Total** | **8 B** | **8 B** | Minimal workload |

### 2.4 Pass 3: ExecuteIndirect (Mesh Shaders)

Assuming: 512 terrain tiles + 1024 mushroom instances

| Operation | Est. Count | Per-Item Size | Read |
|-----------|------------|---------------|------|
| Terrain instance read | 512 | 32 B | 16 KB |
| Mushroom instance read | 1024 | 16 B | 16 KB |
| CBData read | 1536 groups | 272 B | 272 B (broadcast) |
| **Typical Total** | | | **~32 KB** |

---

## 3. Per-Frame VRAM Throughput Estimate

### 3.1 Typical Scenario (Medium Density)

| Pass | Read | Write | Notes |
|------|------|-------|-------|
| Pass 0 (Clear) | 0 B | 48 B | 1 thread group |
| Pass 1 (Generate) | ~4 KB | ~40 KB | 64 thread groups |
| Pass 2 (Finalize) | 8 B | 8 B | 1 thread group |
| Pass 3 (Render) | ~32 KB | G-Buffer | Excludes output |
| **Total** | **~36 KB** | **~40 KB** | Excludes G-Buffer |

### 3.2 High Density Scenario (Maximum Load)

| Metric | Value | Notes |
|--------|-------|-------|
| Max mushroom instances | 8,192 | Writes 128 KB |
| Max terrain tiles | 16,384 | Writes 512 KB |
| Max atomic operations | 24,576 | Counter contention |
| Max read (Pass 3) | 640 KB | Full buffer read |

---

## 4. Work Graph vs ExecuteIndirect Comparison

### 4.1 Memory Footprint Comparison

| Component | Work Graph | ExecuteIndirect | Difference |
|-----------|-----------|-----------------|------------|
| Backing/Counters | 100-500 KB (dynamic) | 24 B (fixed) | WG dynamically allocates |
| Instance buffers | 0 KB (implicit) | 640 KB (explicit) | EI requires pre-allocation |
| Statistics buffer | 32 B | 0 B | WG-specific |
| Constant buffer | 240 B | 272 B | Similar |
| **Total** | **100-500 KB** | **~640 KB** | EI slightly higher |

### 4.2 VRAM Throughput Patterns

| Characteristic | Work Graph | ExecuteIndirect |
|----------------|-----------|-----------------|
| **Data flow** | Implicit node-to-node | Explicit buffer R/W |
| **Atomic ops** | Driver-optimized | Manual management |
| **Dispatch overhead** | GPU hardware scheduling | CPU setup + GPU execution |
| **Bandwidth efficiency** | Potentially higher (locality) | Predictable and measurable |
| **Synchronization** | Automatic | Requires UAV Barriers |

### 4.3 Pros and Cons

| Aspect | Work Graph | ExecuteIndirect |
|--------|-----------|-----------------|
| **Hardware support** | AMD RDNA3+ only | All DX12 hardware |
| **Memory control** | Driver-managed | Fully controllable |
| **Debugging** | Harder | Easier |
| **Scalability** | Dynamic node generation | Pre-allocated max size |
| **Performance predictability** | Driver-dependent | Explicitly measurable |

---

## 5. Runtime Statistics

The EI pipeline includes a real-time statistics system accessible via the "Log Pipeline Stats"
checkbox in the UI. When enabled, statistics are logged to the console every ~60 frames.

### Logged Statistics Format
```
[EI Stats] Mushrooms: N (X.X%), Terrain: N (X.X%), Dispatch: WxH, Read: X.XKB, Write: X.XKB
```

### Startup Log (Buffer Allocation)
When the module initializes, it logs the buffer allocation summary:
```
[EI Pipeline] Buffer Allocation:
  Counter Buffer:     24 bytes
  Mushroom Buffer:    128.00 KB (8192 max instances)
  Terrain Buffer:     512.00 KB (16384 max tiles)
  Total Allocated:    640.05 KB
```

### Programmatic Access
Statistics are available via the `m_Stats` member variable (`EIPipelineStats` struct):
- Instance counts (mushrooms, terrain tiles)
- Buffer utilization percentages
- Per-pass read/write byte estimates
- Total throughput calculations

---

## 6. Key File Locations

| File | Path |
|------|------|
| EI Implementation | `meshNodeSample/computemeshrendermodule.cpp` (lines 224-334, 656-896) |
| Shared Definitions | `meshNodeSample/shaders/computemeshcommon.h` |
| Generate Shader | `meshNodeSample/shaders/ei_generate_instances_cs.hlsl` |
| Work Graph | `meshNodeSample/workgraphrendermodule.cpp` (lines 635-660) |

---

## 7. Conclusions

### ExecuteIndirect Pipeline Characteristics:
- **Fixed memory footprint**: ~640 KB (predictable)
- **Explicit control**: Full control over buffer lifecycle
- **Wide compatibility**: Works on all DX12 hardware
- **Per-frame throughput**: Typical ~76 KB (read + write)

### Recommended Monitoring Metrics:
1. Per-frame instance counts (from counter buffer readback)
2. Pass 1 dispatch size and execution time
3. Atomic operation contention (observable with GPU profiler)

### Memory Efficiency Tips:
1. Reduce `MAX_WORLDGEN_MUSHROOM_INSTANCES` if actual usage is consistently low
2. Consider LOD-based culling to reduce terrain tile count
3. Monitor buffer utilization percentages to right-size allocations
