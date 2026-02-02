# CLAUDE.md

## Project Overview
AMD Work Graphs Mesh Node Sample - 使用 D3D12 Work Graphs 和 Mesh Nodes 实现 GPU 驱动的程序化渲染。基于 FidelityFX SDK/Cauldron 框架。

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
Pass 1: GenerateInstancesCS (所有几何类型)
Pass 1a: FinalizeDetailedTileArgsCS (草地中间步骤)
Pass 1b: GenerateDenseGrassCS (ExecuteIndirect)
Pass 2: FinalizeArgsCS
Pass 3: ExecuteIndirect → Mesh Shaders (per geometry type)
```

**实现状态**: 见 `docs/ei-pipeline-plan.md` 和 `docs/ei-pipeline-dag.md`
- Phase 1: Mushroom ✅ COMPLETED
- Phase 2-3: Flowers, Bees, Butterflies (Standard MS)
- Phase 4: Grass (Separate CS Pass for dense grass)
- Phase 5: Trees (Amplification Shader + MS), Rocks
- Phase 6: Terrain Chunks

**关键文件**:
- `shaders/computemeshcommon.h`: EICBData, counter indices, instance structs
- `shaders/ei_*.hlsl`: Compute shaders (clear, generate, finalize)
- `shaders/*_worldgen_ms.hlsl`: World-gen mesh shaders

## Key Technical Details
- **Shader Model 6.8+**, DXC 运行时编译
- **G-Buffer**: Color, Normal, Motion Vector, Depth
- **FSR2**: 时域上采样和抗锯齿
- **共享结构体**: `workgraphcommon.h` / `computemeshcommon.h` (C++/HLSL 预处理器宏)

## Common Tasks

### 修改 Execute Indirect Pipeline
1. 编辑 `shaders/ei_generate_instances_cs.hlsl` 添加几何生成逻辑
2. 创建对应的 `*_worldgen_ms.hlsl` mesh shader
3. 在 `computemeshrendermodule.cpp` 添加 buffer、PSO、ExecuteIndirect 调用

## Important Notes
- 編譯、執行並驗證請交由使用者來執行並回報結果。
