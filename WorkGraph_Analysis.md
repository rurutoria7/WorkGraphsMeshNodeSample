# WorkGraph 渲染管線資料流分析

本文檔旨在詳細分析 `WorkGraphsMeshNodeSample` 專案中 Direct3D 12 Work Graph 的內部資料流、節點行為以及渲染策略。

## 1. 整體資料流與拓樸

此專案的 Work Graph 透過一連串的節點，從宏觀的區塊（Chunk）剔除，到微觀的物件（如花草樹木）生成，完全在 GPU 上以資料驅動的方式完成。

### 1.1 節點拓樸圖 (簡化)

```
[CPU 啟動]
    │
    └─→ [World] (計算可見世界範圍)
           │
           └─→ [ChunkGrid] (剔除 Chunks，分派 Tiles)
                 ├─→ [DrawTerrainChunk] (繪製地形) ─→ G-Buffer
                 │
                 └─→ [分派到不同 Biome Tile 節點]
                      ├─→ [MountainTile] (山地生態)
                      │     ├─→ [GenerateRock] ───┐
                      │     └─→ [GeneratePineTree] ┤
                      │                           ├─→ [DrawSpline] (繪製樣條物件) ─→ G-Buffer
                      ├─→ [WoodlandTile] (林地生態) │
                      │     ├─→ [GenerateOakTree] ──┘
                      │     ├─→ [DetailedTile] ─→ [DrawDenseGrassPatch] (繪製濃密草地) ─→ G-Buffer
                      │     └─→ [DrawMushroomPatch] (繪製蘑菇) ─→ G-Buffer
                      │
                      └─→ [GrasslandTile] (草地生態)
                            ├─→ [DrawFlowerPatch] (繪製花朵) ─→ G-Buffer
                            └─→ [DrawBees] (繪製蜜蜂) ─→ G-Buffer
```

### 1.2 詳細資料流與執行緒關係

1.  **`World` -> `ChunkGrid` (1 對 1)**
    *   **輸入**: CPU 發起 1 個啟動 Record。
    *   **處理**: `World` 節點 (1 個執行緒) 計算攝影機可見的 chunk 範圍。
    *   **輸出**: 1 個 `ChunkGridRecord`，描述可見 chunk 的二維網格。

2.  **`ChunkGrid` -> `DrawTerrainChunk` & `Biome Tiles` (1 對 多)**
    *   **輸入**: 1 個 `ChunkGridRecord`。
    *   **處理**: `ChunkGrid` 節點為每個 chunk 啟動一個 8x8=64 緒的 Thread Group。Group 判斷 chunk 可見性，而 Group 內的每個執行緒處理一個 Tile (共 8x8=64 tiles)。
    *   **輸出**:
        *   **地形**: 每個可見 chunk 的 Thread Group 合作輸出 **1 個** `DrawTerrainChunkRecord`。
        *   **生態**: 每個執行緒為其可見的 Tile 輸出 **1 個** `TileRecord`，並根據生態類型分派到下游節點。 (1 個 chunk 最多輸出 64 個 `TileRecord`)。

3.  **Biome Tile 節點 (例如 `MountainTile`) -> 物件生成 (1 對 多)**
    *   **輸入**: `TileRecord`。
    *   **處理**: 每個 `TileRecord` 啟動一個 8x8=64 緒的 Thread Group。每個執行緒判斷是否要生成岩石或樹木。
    *   **輸出**: 每個執行緒可能輸出 **0 或 1 個** `GenerateTreeRecord` (一個位置請求)。

4.  **Coalescing 節點 (例如 `GenerateRock`) -> `DrawSpline` (多 對 少)**
    *   **輸入**: 大量、零散的 `GenerateTreeRecord`。
    *   **處理**: `coalescing` 節點會自動收集**最多 32 個** `GenerateTreeRecord`，打包給一個 32 緒的 Thread Group 並行處理。每個執行緒負責計算一個物件的詳細幾何數據。
    *   **輸出**: 整個 Group 合作將結果填充到**少量**的 `DrawSplineRecord` 中。(例如 `GenerateRock` 是 32:1，`GenerateOakTree` 是 32:3)。

5.  **Mesh 節點 (例如 `DrawSpline`) -> 最終繪製 (1 對 幾何)**
    *   **輸入**: 1 個 `Draw...Record`。
    *   **處理**: Mesh Shader 讀取 Record 中的數據，生成實際的頂點和三角形。
    *   **輸出**: 直接渲染到 G-Buffer，成為最終畫面。

---

## 2. 節點類型解析：`coalescing` 合併節點

`coalescing` (合併) 是一種 Work Graph 的節點啟動模式，其核心是**為了提升執行效率**。

-   **批次處理**: 它會自動將上游節點產生的大量、零散、獨立的小任務（Records）收集起來，"合併"成一個批次。
-   **高效啟動**: 當收集到足夠的請求（在此專案中是 32 個）後，它才會啟動一次著色器，並行處理這整個批次的任務。
-   **並行處理**: 例如 `GenerateRock` 節點，它會啟動一個有 32 個執行緒的 Thread Group，第 0 個執行緒處理第 0 個岩石請求，第 1 個執行緒處理第 1 個，以此類推。

**總結**：`coalescing` 模式透過將許多小的、獨立的計算任務打包成一個大的並行任務，避免了頻繁啟動著色器所帶來的巨大效能開銷，從而顯著提升 GPU 的利用率。

---

## 3. 兩種渲染策略：`Generate` 節點的有無

專案中，樹木/岩石的渲染流程，與花/蘑菇/昆蟲的渲染流程有所不同。這反映了針對不同複雜度物件的兩種渲染策略。

### 策略一：複雜物件 (樹、岩石) - 需要 `Generate` 節點
此流程可比喻為「**先設計藍圖，再施工**」。

1.  **`Biome` 節點**: 只做高層決策，輸出一個僅含**位置**的 `GenerateTreeRecord` (標記點)。
2.  **`Generate...` 節點 (`coalescing`)**: 扮演「建築師」的角色，接收標記點，執行繁重的**程序化幾何計算**，產生詳細的「施工藍圖」(`DrawSplineRecord`)。
3.  **`DrawSpline` 節點 (`mesh`)**: 扮演「施工隊」，讀取藍圖並將複雜的幾何體實際畫出來。

### 策略二：簡單物件 (花、蘑菇、昆蟲) - 無需 `Generate` 節點
此流程更像是「**GPU 驅動的硬體實例化 (GPU-Driven Instancing)**」。

1.  **`Biome` 節點**: 不僅決策，同時也扮演**數據聚合者**的角色。一個 Thread Group (64 緒) 內的所有執行緒會合作，將找到的所有可放置物件的位置，**收集到同一個大型 Record** 中。這個 Record 本質上就是一個**實例位置列表**。
2.  **`Draw...Patch` 節點 (`mesh`)**: 扮演「專業種植隊」，它接收「實例位置列表」。其著色器本身就內建了繪製一個簡單物件（如一朵花）的邏輯。它只需遍歷列表，在每個位置上畫出一個幾何形狀基本相同的物件即可。

### 結論

| 特性 | 樹 / 岩石 | 花 / 蘑菇 / 昆蟲 |
| :--- | :--- | :--- |
| **幾何複雜度** | 高，程序化生成，每個都獨特 | 低，基於模板，大量重複 |
| **`Generate` 節點** | **需要** (執行複雜的幾何計算) | **不需要** (計算量小，可合併到 Mesh Shader) |
| **`Biome` 節點職責** | 僅輸出「位置請求」 | 收集並輸出「實例位置列表」 |
| **本質** | 程序化生成 | GPU 實例化 |

總之，是否需要 `Generate` 節點，取決於物件的幾何生成邏輯是否足夠複雜，以至於需要一個獨立、高效的 `coalescing` 節點來專門處理。對於簡單的、可大量實例化的物件，則可以省略此步驟，將「位置收集」和「模板繪製」直接串聯，以達到更高效率。
