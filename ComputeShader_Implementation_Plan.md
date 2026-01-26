# Compute Shader 實現計劃

基於 `WorkGraph_Analysis.md` 的分析，本計劃將 Work Graph 管線轉換為傳統的 Compute Shader + ExecuteIndirect + Mesh Shader 管線。

## 架構對比

| 方面 | Work Graph 方案 | Compute Shader 方案 |
|------|----------------|---------------------|
| 調度方式 | `DispatchGraph()` | `ExecuteIndirect()` + `DispatchMesh()` |
| 節點調度 | GPU 自動調度 | 手動管理依賴與 Barrier |
| 記憶體 | Backing Memory | 手動分配 Buffer |
| 靈活性 | 節點間自動通信 | 需要手動設計資料流 |

---

## Phase I: Mesh Shader 基礎管線

### ✅ Milestone 1.A: ExecuteIndirect + Mesh Shader MVP
**目標**: 驗證 ExecuteIndirect + Mesh Shader 管線

**已完成**:
- `ComputeMeshRenderModule.cpp/h` - 渲染模組
- `cube_ms.hlsl` - Cube Mesh Shader
- `generate_cube_args_cs.hlsl` - Instance 生成 Compute Shader
- `computemeshcommon.h` - C++/HLSL 共享定義

**結果**: 藍色背景 + 立方體網格可見 ✅

---

### 📋 Milestone 1.B: 程序化花朵 - 簡單物件策略
**目標**: 實現程序化花朵渲染（對應 Work Graph 的「簡單物件」策略）

根據 `WorkGraph_Analysis.md`:
> **策略二：簡單物件 (花、蘑菇、昆蟲) - 無需 Generate 節點**
> - Biome 節點收集實例位置列表
> - Draw...Patch 節點直接繪製

**實現方式**:
1. **Compute Shader**: 生成花朵 patch 的世界座標位置列表
2. **Mesh Shader**: 讀取位置列表，程序化生成花朵幾何體

**新建文件**:
- `shaders/flower_ms.hlsl` - 花朵 Mesh Shader（移植自 flowermeshshader.hlsl）
- `shaders/generate_flower_args_cs.hlsl` - 花朵實例生成 Compute Shader

**修改文件**:
- `computemeshcommon.h` - 添加花朵相關結構
- `computemeshrendermodule.cpp/h` - 添加花朵渲染 Pass

---

### 📋 Milestone 1.C: 多種幾何體類型
**目標**: 同時渲染 Cube + Flower

**實現方式**:
- 為每種物件類型維護獨立的 Instance Buffer 和 Indirect Args Buffer
- 使用多個 ExecuteIndirect 調用

---

## Phase II: 完整場景生成

### 📋 Milestone 2.A: 草地渲染
**目標**: 實現 Dense Grass 和 Sparse Grass

對應原始 Work Graph 節點:
- `DrawDenseGrassPatch` (mesh node)
- `DrawSparseGrassPatch` (mesh node)

---

### 📋 Milestone 2.B: 複雜物件 - 樹木/岩石
**目標**: 實現需要 Generate 節點的複雜物件

根據 `WorkGraph_Analysis.md`:
> **策略一：複雜物件 (樹、岩石) - 需要 Generate 節點**
> - Biome 節點輸出位置請求
> - Generate 節點執行程序化幾何計算
> - DrawSpline 節點繪製

**實現方式**:
1. **Compute Shader 1**: 生成物件位置請求
2. **Compute Shader 2**: 批次處理位置請求，生成詳細幾何參數（模擬 coalescing）
3. **Mesh Shader**: 繪製樣條幾何體

---

### 📋 Milestone 2.C: 昆蟲 (Bee, Butterfly)
**目標**: 實現動態動畫物件

---

### 📋 Milestone 2.D: 地形 + 天空盒 + 延遲著色
**目標**: 完整渲染管線整合

---

## Phase III: 優化與完善

### 📋 Milestone 3.A: GPU Culling
- 視錐剔除 (Frustum Culling)
- 遮擋剔除 (Occlusion Culling)

### 📋 Milestone 3.B: LOD 系統
- 距離基礎 LOD
- 動態細節調整

### 📋 Milestone 3.C: 性能對比分析
- Work Graph vs Compute Shader 性能對比
- 記憶體使用對比
- GPU 占用率分析

---

## 當前進度

| Milestone | 狀態 | 說明 |
|-----------|------|------|
| 1.A | ✅ 完成 | Cube 渲染成功 |
| 1.B | 🔄 進行中 | 花朵網格 |
| 1.C | 📋 待開始 | 多種幾何體 |
| 2.A | 📋 待開始 | 草地渲染 |
| 2.B | 📋 待開始 | 樹木/岩石 |
| 2.C | 📋 待開始 | 昆蟲 |
| 2.D | 📋 待開始 | 完整管線 |
| 3.A | 📋 待開始 | GPU Culling |
| 3.B | 📋 待開始 | LOD |
| 3.C | 📋 待開始 | 性能分析 |

---

## 文件結構

```
meshNodeSample/
├── computemeshrendermodule.cpp    # Compute+Mesh 渲染模組
├── computemeshrendermodule.h
├── shaders/
│   ├── computemeshcommon.h        # 共享定義
│   ├── cube_ms.hlsl               # Cube Mesh Shader (1.A)
│   ├── generate_cube_args_cs.hlsl # Cube 生成 CS (1.A)
│   ├── flower_ms.hlsl             # Flower Mesh Shader (1.B)
│   └── generate_flower_args_cs.hlsl # Flower 生成 CS (1.B)
└── config/
    └── meshnodesampleconfig.json
```
