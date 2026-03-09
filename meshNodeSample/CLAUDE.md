# meshNodeSample/CLAUDE.md

## Execute Indirect Pipeline Architecture

```
Pass 0: ClearCountersCS       → 清除計數器
Pass 1: GenerateInstancesCS   → 生成 Terrain + Mushroom + Flower + Bee + Butterfly 實例
Pass 2: FinalizeArgsCS        → 計數器 → DispatchMesh args
Pass 3: ExecuteIndirect       → Mesh Shaders (Terrain → Mushroom → Flower → Bee → Butterfly)
Pass 4: Shading               → Deferred lighting + Skybox
```

## Key C++ Files

| 檔案 | 用途 |
|------|------|
| `computemeshrendermodule.cpp/h` | EI Pipeline 主實現 |
| `workgraphrendermodule.cpp/h` | 原始 Work Graph 實現 |

## GPU Buffer Configuration

| Buffer | Type | Size | 用途 |
|--------|------|------|------|
| `m_pCounterBuffer` | RWByteAddressBuffer | 28 bytes | 7 個計數器 |
| `m_pWorldGenMushroomBuffer` | RWStructuredBuffer | 1 MB | 65536 instances |
| `m_pWorldGenMushroomArgs` | RWStructuredBuffer | 12 bytes | DispatchMesh args |
| `m_pWorldGenTerrainBuffer` | RWStructuredBuffer | 512 KB | 16384 tiles |
| `m_pWorldGenTerrainArgs` | RWStructuredBuffer | 12 bytes | DispatchMesh args |
| `m_pWorldGenFlowerBuffer` | RWStructuredBuffer | 256 KB | 16384 instances |
| `m_pWorldGenFlowerArgs` | RWStructuredBuffer | 12 bytes | DispatchMesh args |
| `m_pWorldGenBeeBuffer` | RWStructuredBuffer | 32 KB | 2048 instances |
| `m_pWorldGenBeeArgs` | RWStructuredBuffer | 12 bytes | DispatchMesh args |
| `m_pWorldGenButterflyBuffer` | RWStructuredBuffer | 32 KB | 2048 instances |
| `m_pWorldGenButterflyArgs` | RWStructuredBuffer | 12 bytes | DispatchMesh args |

## G-Buffer Format

```cpp
RTVFormats[0] = DXGI_FORMAT_R10G10B10A2_UNORM;  // BaseColor
RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT; // Normal
RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;       // Motion
```

## Adding New Geometry Type

1. `shaders/computemeshcommon.h`: 添加 counter index, instance struct
2. `shaders/ei_common.hlsl`: 添加 instance struct, UAV buffer
3. `shaders/ei_generate_instances_cs.hlsl`: 添加生成邏輯
4. `shaders/ei_finalize_args_cs.hlsl`: 添加 indirect args 生成
5. `shaders/ei_clear_counters_cs.hlsl`: 添加清除邏輯
6. `shaders/*_worldgen_ms.hlsl`: 移植原始 mesh shader
7. `computemeshrendermodule.h`: 添加成員變數
8. `computemeshrendermodule.cpp`: 添加 buffer, root sig, PSO, ExecuteIndirect

## Statistics System

`EIPipelineStats` 結構收集：
- 實例計數 (Mushroom, Terrain, Flower)
- 緩衝區使用率 (%)
- 記憶體通量估算 (bytes/frame)
