# Execute Indirect vs Work Graph 簡報規劃

## 投影片 1: Problem Definition

**標題**: Execute Indirect vs Work Graph：哪種更適合 GPU-Driven Rendering？

**Bullet Points**:

- **兩種不同的 GPU 驅動方式**
  - Work Graph: 硬體自動調度、隱式數據傳遞
  - Execute Indirect: 顯式 Compute Pass + 間接繪製

- **我們想了解的問題**
  - 記憶體佔用空間是否有顯著差異？
  - VRAM 吞吐量（讀/寫頻寬）哪個更有效率？
  - 在不同負載下，性能表現如何變化？

- **研究動機**
  - Work Graph 是新技術，但僅 AMD RDNA3+ 支援
  - Execute Indirect 是傳統方法，廣泛支援
  - 需要實驗數據來做技術選型決策

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 概念對比圖 | 兩種方法的高階示意圖（不含數字） |
| 問號圖示 | 標註「Memory?」「Throughput?」「Performance?」 |

---

## 投影片 2: Test Case - MeshNodeSample

**標題**: 測試案例：AMD Work Graphs Mesh Node Sample

**Bullet Points**:

- **階層式架構**
  - World → ChunkGrid → Tile → Geometry Instances
  - 程序化世界生成（非預先載入）

- **程序化實例生成**
  - Mushrooms、Terrain Tiles
  - Flowers, Bees, Butterflies (規劃中)

- **大量中介數據**
  - 每 tile 需判斷 biome、LOD、frustum culling
  - 計數器同步、間接參數生成

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 階層圖 | World → Chunk → Tile → Instance 的結構 |
| 截圖 | 程式渲染畫面（蘑菇 + 地形） |

---

## 投影片 3: Work Graph Pipeline Overview

**標題**: Work Graph 管線架構

**Bullet Points**:

- **單一 DispatchGraph 呼叫**
- **Node 自動調度**
  - World Node → ChunkGrid Node → Tile Node → Mesh Nodes
- **隱式數據傳遞**（驅動管理）
- **限制**: 僅 AMD RDNA3+ 支援

**建議圖表**:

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
        │  ChunkGrid Node  │ ← Chunk 遍歷
        └────────┬─────────┘
                 ▼
        ┌──────────────────┐
        │    Tile Node     │ ← Biome 判斷
        └────────┬─────────┘
                 ▼
    ┌────────────┴────────────┐
    ▼                         ▼
┌─────────┐             ┌──────────┐
│Mushroom │             │ Terrain  │
│Mesh Node│             │Mesh Node │
└─────────┘             └──────────┘
```

| 圖表類型 | 內容 |
|---------|------|
| 流程圖 | Work Graph DAG（如上） |
| 標註 | 隱式數據流（虛線箭頭） |

---

## 投影片 4: Execute Indirect Pipeline Overview

**標題**: Execute Indirect 管線架構

**Bullet Points**:

- **5 個顯式 Pass**
  - Pass 0: ClearCountersCS
  - Pass 1: GenerateInstancesCS
  - Pass 2: FinalizeArgsCS
  - Pass 3: ExecuteIndirect → Mesh Shaders
  - Pass 4: Deferred Shading

- **顯式 Buffer 配置**
  - Counter Buffer
  - Instance Buffers
  - Indirect Args

- **完整硬體支援**: 所有 DX12 GPU

**建議圖表**:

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

| 圖表類型 | 內容 |
|---------|------|
| 時序圖 | 5 Pass 流程（如上） |
| 標註 | 每個 Buffer 的位置 |

---

## 投影片 5: Current Implementation

**標題**: 目前實作狀態

**Bullet Points**:

- **已完成**
  - ✅ Phase 1: Mushroom 渲染
  - ✅ Phase 6: Terrain LOD 動態調整

- **規劃中**
  - 🔄 Flowers (Dense + Sparse)
  - 🔄 Bees & Butterflies
  - 🔄 Grass, Trees, Rocks

- **關鍵功能**
  - LOD 0-3 動態切換
  - 計數器實時統計 (UI)

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 進度條/甘特圖 | 各 Phase 完成狀態 |
| 截圖 | UI 統計面板 |
| 表格 | Geometry 類型 + 最大實例數 |

---

## 投影片 6: Experiment

**標題**: 實驗目標與方法

**Bullet Points**:

- **目標**: 比較 EI vs WG 在不同負載下的表現

- **變數**: `maxMushroomsPerDetailedTile` (3 / 10 / 30 / 100)

- **測量指標**:
  - Frame Time (ms)
  - GPU Memory Usage
  - VRAM Throughput (讀/寫 bytes)
  - Instance Count

- **基準**: 確保兩管線渲染結果完全一致

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 表格 | 實驗參數設定 |
| 流程圖 | 實驗流程（修改參數 → 編譯 → 測量 → 記錄） |

---

## 投影片 7: Experiment Setting

**標題**: 實驗環境與設定

**Bullet Points**:

- **硬體**
  - GPU: (填入 GPU 型號)
  - VRAM: XX GB
  - CPU: (型號)

- **軟體**
  - Windows 11 / DX12
  - Agility SDK 1.xxx

- **測試場景**
  - ChunkGrid: 8×8 chunks
  - 固定相機位置
  - 4 種 mushroom 密度設定

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 規格表格 | 硬體/軟體環境 |
| 截圖 | 測試場景視角 |
| 參數表 | 4 種密度對應的預期實例數量 |

---

## 投影片 8: Experiment Results

**標題**: 實驗結果

| 圖表類型 | 內容 |
|---------|------|
| 折線圖 | Frame Time vs Instance Count (EI vs WG) |
| 長條圖 | Memory Usage 對比 |
| 散點圖 | Throughput vs Instance Count |

---

## 投影片 9: Observations & Hypothesis

**標題**: 觀察與假設

**Bullet Points**:

- **A. 關於 Work Graph 的空白時間**
  - 每個 tile 執行 30 mushroom 的迴圈
  - 為什麼 WG 在 long-tail 時不做其他工作？
  - 可能的調度限制或 occupancy 問題

- **B. Execute Indirect 的 L2 Cache 優勢**
  - 在此場景中，資料可能完全留在 L2 cache
  - Memory flush 的問題較少
  - **關鍵觀察**: L2 Cache hit rate 可反映資料大小的臨界點

- **C. On-Chip Memory 的應用條件**
  - Work Graph 可能在 L1 cache 很低的情況下有優勢
  - 特定條件下才能發揮 on-chip memory 效益

- **D. 中介資料量在當前場景很小**
  - Instance data 總量可能小於 cache 容量
  - 導致兩種方法差異不明顯

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 時序圖 | Work Graph long-tail 空白示意 |
| 示意圖 | L2 Cache 與資料流的關係 |

---

## 投影片 10: Execute Indirect 的潛在硬傷

**標題**: Execute Indirect 的架構限制

**Bullet Points**:

- **寫入 Buffer 的固定成本**
  - AtomicAdd 操作無法省略
  - 真實的 R/W Time（讀寫時間）

- **資料量小的情況**
  - EI: R/W Time 可省（留在 cache），但 AtomicAdd 省不掉
  - WG: R/W Time 可省，且 AtomicAdd 也能省掉（隱式傳遞）

- **資料量大的情況**
  - WG 資料會被寫出至 Ring Buffer
  - 此時 WG 與 EI 的開銷趨於一致

- **觀察: Overlapping**
  - 看到了某種程度的執行重疊

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 對比表格 | EI vs WG 在不同資料量下的開銷 |
| 示意圖 | AtomicAdd + R/W 的成本結構 |

---

## 投影片 11: Conclusion & Next Steps

**標題**: 結論與後續工作

**Bullet Points**:

- **初步結論**
  - 在當前小規模場景下，EI 與 WG 表現接近
  - EI 的顯式管理在除錯和可預測性上有優勢
  - WG 的優勢可能在更大規模場景才會顯現

- **Next: 完成完整 Pipeline**
  - 加入更多幾何類型（Flowers, Grass, Trees）
  - 在更大規模、更複雜的場景下測試
  - 預期可能出現 **crossover point**（WG 開始領先的臨界點）

- **Next: 隔離測試 Memory Bandwidth**
  - 獨立測量 AtomicAdd 的影響
  - 獨立測量 R/W Throughput 的影響
  - 找出 L2 Cache hit rate 下降的資料量臨界點

**建議圖表**:

| 圖表類型 | 內容 |
|---------|------|
| 路線圖 | 後續工作計畫 |
| 預測曲線圖 | 假設的 crossover point 示意（EI vs WG vs 資料量） |
