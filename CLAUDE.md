# CLAUDE.md

> **最後更新**: 2026-03-09

## Project Overview

AMD Work Graphs Mesh Node Sample - D3D12 Work Graphs / Execute Indirect + Mesh Nodes GPU 驅動程序化渲染。

本項目將原始 Work Graphs pipeline 移植為 Execute Indirect pipeline，支持蘑菇、地形、花、蜜蜂、蝴蝶、草、樹、岩石等程序化幾何體。所有幾何類型已移植完成。

## Quick Start

### 前置條件

- CMake 3.17+、Visual Studio 2019+、Windows 10 SDK 10.0.18362.0+
- Vulkan SDK 1.3.239+（Cauldron 依賴）
- 支持 Mesh Nodes 的顯卡驅動（AMD RDNA 或更新）

### 構建（WSL 環境）

```bash
cmake.exe -B build .       # 重新生成項目
cmake.exe --open build      # 開啟 Visual Studio，在 VS 中編譯運行
```

> 本項目在 WSL 中開發，編譯需使用 Windows 工具鏈。修改 C++ 或 HLSL 後需重新執行 cmake。

## Architecture

### 兩種 Pipeline

| Pipeline | 主檔案 | 說明 |
|----------|--------|------|
| Work Graph | `workgraphrendermodule.cpp` | 原始 D3D12 Work Graphs（參考實現）|
| **Execute Indirect** | `computemeshrendermodule.cpp` | Compute + ExecuteIndirect（主實現）|

### Project Structure

```
meshNodeSample/              # 主要源代碼 → 詳見 meshNodeSample/CLAUDE.md
├── computemeshrendermodule.cpp/h   # EI Pipeline
├── workgraphrendermodule.cpp/h     # WG Pipeline
├── shaders/                        # HLSL → 詳見 shaders/CLAUDE.md
│   ├── computemeshcommon.h         # C++/HLSL 共享定義
│   ├── ei_*.hlsl                   # EI compute shaders
│   ├── *_worldgen_ms.hlsl          # EI mesh shaders
│   └── common.hlsl                 # WG 通用定義
docs/                        # 文檔 → 詳見 docs/CLAUDE.md
```

## Technical Constraints

### DXIL SetMeshOutputCounts 限制

不允許多次調用 `SetMeshOutputCounts()`，即使在互斥控制流中。必須用三元運算子合併後單次調用。

### 法線計算順序

必須與 `insectpixelshader.hlsl` 一致：`normalize(cross(ddy(...), ddx(...)))`，不是 `cross(ddx, ddy)`。

### World Grid Constants

C++ 和 HLSL 必須同步（`computemeshrendermodule.cpp` 頂部）：
`grassSpacing=0.25, detailedTileSize=4.0, tileSize=32.0, chunkSize=256.0`
