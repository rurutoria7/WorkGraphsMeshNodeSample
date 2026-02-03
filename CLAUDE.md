# CLAUDE.md

## Project Overview
AMD Work Graphs Mesh Node Sample - 使用 D3D12 Work Graphs 和 Mesh Nodes 实现 GPU 驱动的程序化渲染。基于 FidelityFX SDK/Cauldron 框架。

## Git Branches & Worktrees

**Branches:**
- `main` - 主分支 (Execute Indirect 開發)
- `workgraph-minimal` - Work Graph 精簡版本

**Worktrees:**
| Path | Branch | 用途 |
|------|--------|------|
| `/mnt/c/CGV/Projects/D3DWorkgraph/WorkGraphsMeshNodeSample` | main | 主開發目錄 (EI Pipeline) |
| `/mnt/c/CGV/Projects/D3DWorkgraph/workgraph` | workgraph-minimal | Work Graph 參考實現 |

## Two Rendering Pipelines

### 1. Work Graph Pipeline (原始)
`workgraphrendermodule.cpp/h` - D3D12 Work Graphs 实验性功能
```
CPU DispatchGraph → World → ChunkGrid → Tile[biome] → Mesh Nodes
```

### 2. Execute Indirect Pipeline (新开发)
`computemeshrendermodule.cpp/h` - 使用 Compute Shader + ExecuteIndirect 替代 Work Graphs
```
Pass 0: ClearCountersCS
Pass 1: GenerateInstancesCS (Mushroom + Terrain)
Pass 2: FinalizeArgsCS
Pass 3: ExecuteIndirect → Mesh Shaders (Terrain first, then Mushroom)
Pass 4: Shading (deferred lighting + skybox)
```

## Implementation Status

| Phase | Description | Status |
|-------|-------------|--------|
| Phase 1 | Mushroom | ✅ COMPLETED |
| Phase 6 | Terrain (基礎版本) | ✅ COMPLETED |
| Phase 6.1 | Terrain LOD 動態 Thread Group | ✅ COMPLETED (2026-02-03) |
| Phase 2 | Flowers | Planned |
| Phase 3 | Bees & Butterflies | Planned |
| Phase 4 | Grass | Planned |
| Phase 5 | Trees & Rocks | Planned |

**详细计划**: `docs/ei-pipeline-plan.md`

## Key Files

**Compute Shaders:**
- `shaders/ei_clear_counters_cs.hlsl` - 清除计数器
- `shaders/ei_generate_instances_cs.hlsl` - 生成实例
- `shaders/ei_finalize_args_cs.hlsl` - 生成 indirect args

**Mesh Shaders:**
- `shaders/mushroom_worldgen_ms.hlsl` - 蘑菇 (from mushroommeshshader.hlsl)
- `shaders/terrain_worldgen_ms.hlsl` - 地形 (from terrainrenderer.hlsl)

**Shared Headers:**
- `shaders/computemeshcommon.h` - EICBData, counter indices, instance structs
  - `TerrainTileInstanceData` - Tile-based terrain (含 LOD + TileIndex)
  - `COUNTER_TERRAIN_TILE` - Tile counter (index 5)
  - `MAX_WORLDGEN_TERRAIN_TILES = 16384` - 最大 tile 數量
- `shaders/ei_common.hlsl` - HLSL shared functions

## Common Tasks

### 添加新几何类型
1. `computemeshcommon.h`: 添加 counter index, instance struct
2. `ei_generate_instances_cs.hlsl`: 添加生成逻辑
3. `ei_finalize_args_cs.hlsl`: 添加 indirect args 生成
4. `*_worldgen_ms.hlsl`: 移植原始 mesh shader
5. `computemeshrendermodule.cpp`: 添加 buffer, PSO, ExecuteIndirect

## Important Notes
- **目標**: 確保渲染結果與原始 Work Graph 版本完全一致
- **編譯/執行**: 交由使用者執行並回報結果
- **G-Buffer**: 使用 deferred rendering (Color, Normal, Motion → Shading pass)
