# docs/CLAUDE.md

## Implementation Status

所有幾何類型已移植完成。

| Phase | Description | Status | Date |
|-------|-------------|--------|------|
| Phase 1 | Mushroom 蘑菇 | ✅ Done | - |
| Phase 6 | Terrain 地形 + LOD | ✅ Done | 2026-02-03 |
| Phase 2 | Flowers 花朵 | ✅ Done | 2026-02-09 |
| Phase 3 | Bees & Butterflies | ✅ Done | 2026-02-23 |
| Phase 4 | Grass (Dense + Sparse) | ✅ Done | 2026-02-26 |
| Phase 5 | Trees & Rocks | ✅ Done | 2026-03-02 |

## Documentation Files

| 檔案 | 內容 |
|------|------|
| `ei-pipeline-plan.md` | 完整實作計劃 |
| `ei-pipeline-dag.md` | WG vs EI 概念說明 + DAG 圖表 |

## Debugging Tips

### 調試 Shader

1. 修改 `shadercompiler.cpp` 中的編譯標誌啟用 debug
2. 在 shader 中使用 UAV debug buffer

### 性能分析

- F2 顯示幀時間和實例計數
- F3 查看日誌（含 instance count 統計）
- GPU 工具：RenderDoc、PIX

### 密度控制

`shaders/ei_common.hlsl` 調整：
- `maxMushroomsPerDetailedTile`：3=Baseline, 10=Medium, 30=High
- `maxFlowersPerDetailedTile`：12

對應 WG 版本在 `shaders/common.hlsl`。
