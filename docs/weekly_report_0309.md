# Weekly Report 0309

## 本周進度

- Offscreen Rendering Slides
    - [x] 完成 Sponza source code
    - [x] 生出 PPTX
        1. 從 Web Chat 偷出 PPTX Skill
        2. 在本地建立 Claude Code Skill
        3. 安裝環境（python lib）、統一 Style
        4. 產生 PPTX
        5. 微調（透過更動 PPTX Script）
- GPU Slides
    - [x] 生出 PPTX
- PIX Slides
    - [ ] PIX 操作截圖
    - [ ] 產生 PPTX
- Mesh Node Sample
    - [x] MultiView Throughput Estimation
    - [x] 驗證 Instance Count 相同
    - [x] Profile & 找到 EI 瓶頸
    - [ ] 修正 EI 瓶頸
    - [ ] 3/27 MTK Slides
        - [ ] Profile 資料傳遞是否造成 Overhead
        - [ ] Summarize Work Graphs

## Problem: WG is x2.~ Faster than EI
---

### Verify Instance Count
####
- Initial View: ![alt text](image-3.png)
- Bird View: ![alt text](image-4.png)
- Near View: ![alt text](image-6.png)

<details>
<summary>EI Raw Log</summary>

```
[17:00:56][Trace]   Content loading took 0.022354 seconds
[17:01:04][Trace]   [EI Stats] FPS: 46.4, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:05][Trace]   [EI Stats] FPS: 46.3, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:07][Trace]   [EI Stats] FPS: 46.3, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:08][Trace]   [EI Stats] FPS: 46.4, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:09][Trace]   [EI Stats] FPS: 45.5, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:11][Info]    Camera: Teleported to preset 1 (Overview)
[17:01:11][Trace]   [EI Stats] FPS: 46.3, Mushroom: 119, Terrain: 1168, Flower: 2593/7300, Bee: 9, Butterfly: 1, DenseGrass: 45278, SparseGrass: 2407, TreeSpline: 160568, RockSpline: 11541
[17:01:12][Trace]   [EI Stats] FPS: 55.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, TreeSpline: 181081, RockSpline: 10357
[17:01:13][Trace]   [EI Stats] FPS: 55.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, TreeSpline: 181081, RockSpline: 10357
[17:01:14][Trace]   [EI Stats] FPS: 55.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, TreeSpline: 181081, RockSpline: 10357
[17:01:15][Trace]   [EI Stats] FPS: 56.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, TreeSpline: 181081, RockSpline: 10357
[17:01:16][Trace]   [EI Stats] FPS: 56.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, TreeSpline: 181081, RockSpline: 10357
[17:01:17][Info]    Camera: Teleported to preset 2 (View 2)
[17:01:17][Trace]   [EI Stats] FPS: 49.5, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43273, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:18][Trace]   [EI Stats] FPS: 49.0, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43273, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:19][Trace]   [EI Stats] FPS: 49.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43272, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:21][Trace]   [EI Stats] FPS: 48.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43273, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:22][Trace]   [EI Stats] FPS: 49.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43273, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:23][Trace]   [EI Stats] FPS: 45.9, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43274, SparseGrass: 147, TreeSpline: 168068, RockSpline: 11921
[17:01:24][Trace]   Shutting down sample.
[17:01:24][Trace]   Shutting down cauldron framework.
```

</details>

#### WG
- Initial View: ![alt text](image-7.png)
- Bird View: ![alt text](image-8.png)
- Near View: ![alt text](image-9.png)

<details>
<summary>WG Raw Log</summary>

```
[16:42:47][Trace]   Content loading took 0.020123 seconds
[16:42:50][Trace]   [WG Stats] FPS: 91.8, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:51][Trace]   [WG Stats] FPS: 91.5, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45295, SparseGrass: 2408, Spline: 172106
[16:42:52][Trace]   [WG Stats] FPS: 91.4, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:52][Trace]   [WG Stats] FPS: 94.1, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45295, SparseGrass: 2408, Spline: 172106
[16:42:53][Trace]   [WG Stats] FPS: 90.6, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:54][Trace]   [WG Stats] FPS: 88.1, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45295, SparseGrass: 2408, Spline: 172106
[16:42:54][Trace]   [WG Stats] FPS: 86.3, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:55][Trace]   [WG Stats] FPS: 92.3, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45295, SparseGrass: 2408, Spline: 172106
[16:42:56][Trace]   [WG Stats] FPS: 90.5, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:57][Trace]   [WG Stats] FPS: 87.7, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45295, SparseGrass: 2408, Spline: 172106
[16:42:57][Trace]   [WG Stats] FPS: 83.9, Mushroom: 119, Terrain: 1168, Flower: 2590/7300, Bee: 9, Butterfly: 1, DenseGrass: 45269, SparseGrass: 2408, Spline: 172106
[16:42:58][Info]    Camera: Teleported to preset 1 (Overview)
[16:42:58][Trace]   [WG Stats] FPS: 184.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:42:58][Trace]   [WG Stats] FPS: 185.7, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:42:58][Trace]   [WG Stats] FPS: 184.4, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:42:59][Trace]   [WG Stats] FPS: 183.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:42:59][Trace]   [WG Stats] FPS: 184.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:42:59][Trace]   [WG Stats] FPS: 185.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:00][Trace]   [WG Stats] FPS: 187.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:00][Trace]   [WG Stats] FPS: 178.5, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:00][Trace]   [WG Stats] FPS: 185.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:01][Trace]   [WG Stats] FPS: 186.5, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:01][Trace]   [WG Stats] FPS: 184.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:01][Trace]   [WG Stats] FPS: 189.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:02][Trace]   [WG Stats] FPS: 179.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:02][Trace]   [WG Stats] FPS: 185.5, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:02][Trace]   [WG Stats] FPS: 169.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:03][Trace]   [WG Stats] FPS: 176.0, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:03][Trace]   [WG Stats] FPS: 184.1, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:03][Trace]   [WG Stats] FPS: 188.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:04][Trace]   [WG Stats] FPS: 182.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:04][Trace]   [WG Stats] FPS: 188.5, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:04][Trace]   [WG Stats] FPS: 183.7, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:05][Trace]   [WG Stats] FPS: 182.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:05][Trace]   [WG Stats] FPS: 189.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:05][Trace]   [WG Stats] FPS: 185.7, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:06][Trace]   [WG Stats] FPS: 185.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:06][Trace]   [WG Stats] FPS: 186.0, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:06][Trace]   [WG Stats] FPS: 188.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:07][Trace]   [WG Stats] FPS: 191.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:07][Trace]   [WG Stats] FPS: 182.1, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:07][Trace]   [WG Stats] FPS: 184.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:08][Trace]   [WG Stats] FPS: 175.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:08][Trace]   [WG Stats] FPS: 181.6, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:08][Trace]   [WG Stats] FPS: 181.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:09][Trace]   [WG Stats] FPS: 186.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:09][Trace]   [WG Stats] FPS: 174.4, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:09][Trace]   [WG Stats] FPS: 180.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:10][Trace]   [WG Stats] FPS: 187.4, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:10][Trace]   [WG Stats] FPS: 182.7, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:10][Trace]   [WG Stats] FPS: 183.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:10][Trace]   [WG Stats] FPS: 182.0, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:11][Trace]   [WG Stats] FPS: 182.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:11][Trace]   [WG Stats] FPS: 181.3, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:11][Trace]   [WG Stats] FPS: 189.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:12][Trace]   [WG Stats] FPS: 187.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:12][Trace]   [WG Stats] FPS: 176.7, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:12][Trace]   [WG Stats] FPS: 182.2, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:13][Trace]   [WG Stats] FPS: 184.4, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:13][Trace]   [WG Stats] FPS: 173.8, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:13][Trace]   [WG Stats] FPS: 185.5, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:14][Trace]   [WG Stats] FPS: 179.9, Mushroom: 0, Terrain: 1221, Flower: 0/0, Bee: 0, Butterfly: 0, DenseGrass: 0, SparseGrass: 0, Spline: 191448
[16:43:14][Info]    Camera: Teleported to preset 2 (View 2)
[16:43:14][Trace]   [WG Stats] FPS: 110.5, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43272, SparseGrass: 147, Spline: 179955
[16:43:15][Trace]   [WG Stats] FPS: 113.7, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43271, SparseGrass: 147, Spline: 179978
[16:43:15][Trace]   [WG Stats] FPS: 113.7, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43270, SparseGrass: 147, Spline: 179955
[16:43:16][Trace]   [WG Stats] FPS: 116.4, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43269, SparseGrass: 147, Spline: 179978
[16:43:16][Trace]   [WG Stats] FPS: 111.1, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43272, SparseGrass: 147, Spline: 179955
[16:43:17][Trace]   [WG Stats] FPS: 106.2, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43270, SparseGrass: 147, Spline: 179978
[16:43:17][Trace]   [WG Stats] FPS: 108.1, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43273, SparseGrass: 147, Spline: 179955
[16:43:18][Trace]   [WG Stats] FPS: 112.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43272, SparseGrass: 147, Spline: 179978
[16:43:18][Trace]   [WG Stats] FPS: 112.1, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43272, SparseGrass: 147, Spline: 179955
[16:43:19][Trace]   [WG Stats] FPS: 114.4, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43274, SparseGrass: 147, Spline: 179978
[16:43:19][Trace]   [WG Stats] FPS: 110.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43276, SparseGrass: 147, Spline: 179978
[16:43:20][Trace]   [WG Stats] FPS: 113.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43275, SparseGrass: 147, Spline: 179978
[16:43:21][Trace]   [WG Stats] FPS: 107.0, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43276, SparseGrass: 147, Spline: 179978
[16:43:21][Trace]   [WG Stats] FPS: 110.0, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43274, SparseGrass: 147, Spline: 179978
[16:43:22][Trace]   [WG Stats] FPS: 108.7, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43275, SparseGrass: 147, Spline: 179978
[16:43:22][Trace]   [WG Stats] FPS: 112.4, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43275, SparseGrass: 147, Spline: 179978
[16:43:23][Trace]   [WG Stats] FPS: 114.1, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43276, SparseGrass: 147, Spline: 179978
[16:43:23][Trace]   [WG Stats] FPS: 108.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43275, SparseGrass: 147, Spline: 179978
[16:43:24][Trace]   [WG Stats] FPS: 106.6, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43276, SparseGrass: 147, Spline: 179978
[16:43:24][Trace]   [WG Stats] FPS: 104.7, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43275, SparseGrass: 147, Spline: 179978
[16:43:25][Trace]   [WG Stats] FPS: 106.2, Mushroom: 694, Terrain: 1228, Flower: 39/590, Bee: 7, Butterfly: 1, DenseGrass: 43276, SparseGrass: 147, Spline: 179978

```

</details>

#### Instance Count 比較

> EI 將 Spline 分為 TreeSpline + RockSpline；WG 合併為 Spline。比較時以合計值對照。

#### Initial View

| 類型 | EI | WG | 結果 |
|------|-----|-----|------|
| Mushroom | 119 | 119 | ✅ 相同 |
| Terrain | 1168 | 1168 | ✅ 相同 |
| Flower | 2593/7300 | 2590/7300 | ❌ 差 3 |
| Bee | 9 | 9 | ✅ 相同 |
| Butterfly | 1 | 1 | ✅ 相同 |
| DenseGrass | 45278 | 45269~45295 | ⚠️ 波動 |
| SparseGrass | 2407 | 2408 | ❌ 差 1 |
| Spline | 160568+11541=172109 | 172106 | ❌ 差 3 |

#### Bird View (Overview)

| 類型 | EI | WG | 結果 |
|------|-----|-----|------|
| Mushroom | 0 | 0 | ✅ |
| Terrain | 1221 | 1221 | ✅ |
| Flower | 0/0 | 0/0 | ✅ |
| Bee / Butterfly | 0 | 0 | ✅ |
| DenseGrass | 0 | 0 | ✅ |
| SparseGrass | 0 | 0 | ✅ |
| Spline | 181081+10357=191438 | 191448 | ❌ 差 10 |

#### Near View

| 類型 | EI | WG | 結果 |
|------|-----|-----|------|
| Mushroom | 694 | 694 | ✅ 相同 |
| Terrain | 1228 | 1228 | ✅ 相同 |
| Flower | 39/590 | 39/590 | ✅ 相同 |
| Bee | 7 | 7 | ✅ 相同 |
| Butterfly | 1 | 1 | ✅ 相同 |
| DenseGrass | 43273 | 43269~43276 | ⚠️ 波動 |
| SparseGrass | 147 | 147 | ✅ 相同 |
| Spline | 168068+11921=179989 | 179955~179978 | ❌ 差 11~34 |

#### FPS 比較

| 視角 | EI | WG | WG 倍率 |
|------|-----|-----|---------|
| Initial | ~46 | ~90 | ~2.0x |
| Bird | ~56 | ~184 | ~3.3x |
| Near | ~49 | ~111 | ~2.3x |

#### 結論

- **Mushroom、Terrain、Bee、Butterfly**：完全一致
- **Flower**：Initial View 差 3（2593 vs 2590），Near View 一致
- **SparseGrass**：Initial View 差 1（2407 vs 2408），Near View 一致
- **DenseGrass**：兩邊皆有波動，範圍重疊，基本一致
- **Spline**：合計後差 3~34，不完全相等，可能源自浮點精度或 LOD 邊界判定差異
- 整體而言兩邊非常接近但**並非完全相等**

### Finding Implementation Differences

- Under "Bird View"：引用上述表格，觀察到
    - 最顯著的差異

- EI RGP
    ![alt text](image-10.png)
    - 25% Occupancy
    - No cache counter ???

- WG RGP
    ![alt text](image-13.png)
    - 50% Occupancy
    - No cache counter ???

- Where is the Difference?

### WG Record vs EI Instance 對應關係

#### 推測：Dispatch Strategy 不同導致 Occupancy 差異？

- **排除**：Terrain 渲染開銷極低，且只有一個 DispatchMesh Event；是 Tree & Rock 的
- **猜測**：EI Draw Call 太多？
- **事實**：
    - WG 是一個 spline 一個 tg, 每 32 spline 一個 grid, EI 是一個 spline 一個 tg, 每 128 spline 一個 grid                                                               
    - EI Dispatch 比較少。（1489 DispatchMesh vs 6082 DrawIndexedInstanced）
- **修正**：
    - Align 實作
    - 改成 EI 每 32 spline 一個 grid
- **結果**：
    ![alt text](image-14.png)
    - 5984 Event
    - FPS 仍然一樣。
    - Same Occupancy
- **結論**：Dispatch Strategy 不是瓶頸

### 結論

1. **瓶頸在 Tree（Bird View 最明顯）**
    - Bird View 只剩 Terrain + Spline（Tree+Rock），其餘全部 0

2. **可能原因**
    - **Thread group scheduling**：WG 的 scheduler 可以將不同 node 的 thread groups 同時排到同一個 CU（提高 occupancy）；EI 的每個 ExecuteIndirect 是獨立的 dispatch，GPU 必須等前一個 dispatch drain 才能開始下一個

---

### 理論 Throughput 分析

> 統計各 View 的 instance 數量與中間資料量（instance buffer / WG record），用於評估 bandwidth 是否為瓶頸。

#### Struct / Record 大小參考

##### EI Instance Struct

| 類型 | Struct | Size |
|------|--------|------|
| Mushroom | `MushroomInstanceData` | 16 B |
| Terrain | `TerrainTileInstanceData` | 32 B |
| Flower / FlowerSparse | `FlowerInstanceData` | 16 B |
| Bee | `BeeInstanceData` | 16 B |
| Butterfly | `ButterflyInstanceData` | 16 B |
| DenseGrass | `DenseGrassInstanceData` | 32 B |
| SparseGrass | `SparseGrassInstanceData` | 8 B |
| TreeSpline | `TreeSplineInstanceData` | 16 B |
| Rock | `RockInstanceData` | 16 B |

> EI instance 只存最小參考（位置 + 類型），mesh shader 在執行時重新計算控制點等資料。

##### WG Record

| 類型 | Record | Size | Batch Size |
|------|--------|------|------------|
| Mushroom | `DrawMushroomRecord` | 2,316 B | 192 |
| Terrain | `DrawTerrainChunkRecord` | 40 B | per-chunk |
| Flower | `DrawFlowerRecord` | 6,160 B | 768 |
| Insect (Bee/Butterfly) | `DrawInsectRecord` | 780 B | 64 |
| DenseGrass | `DrawDenseGrassRecord` | 10,252 B | 512 |
| SparseGrass | `DrawSparseGrassRecord` | 524 B | 64 |
| Spline (Tree+Rock) | `DrawSplineRecord` | 8,076 B | 32 |

> WG record 包含完整渲染資料（控制點、顏色、風力等），大小固定，不論實際填充多少 instance。
> WG record count = ⌈instance_count / batch_size⌉（最佳填充率下限，實際可能更高）。

#### Initial View

**EI** (count × struct size)：

| 類型 | Count | Throughput |
|------|-------|------------|
| Mushroom | 119 | 1.9 KB |
| Terrain | 1,168 | 36.5 KB |
| Flower | 2,593 | 40.5 KB |
| FlowerSparse | 7,300 | 114.1 KB |
| Bee | 9 | 0.1 KB |
| Butterfly | 1 | 0.02 KB |
| DenseGrass | 45,278 | 1,415 KB |
| SparseGrass | 2,407 | 18.8 KB |
| TreeSpline | 160,568 | 2,509 KB |
| Rock | 11,541 | 180.3 KB |
| **合計** | **231,984** | **4,316 KB (4.22 MB)** |

**WG** (⌈count / batch⌉ × record size)：

| 類型 | Count | Records | Throughput |
|------|-------|---------|------------|
| Mushroom | 119 | 1 | 2.3 KB |
| Terrain | 1,168 tiles | ~100 chunks | ~3.9 KB |
| Flower | 9,890 | 13 | 78.2 KB |
| Bee | 9 | 1 | 0.8 KB |
| Butterfly | 1 | 1 | 0.8 KB |
| DenseGrass | 45,282 | 89 | 891 KB |
| SparseGrass | 2,408 | 38 | 19.4 KB |
| Spline | 172,106 | 5,379 | 42,422 KB |
| **合計** | | | **≥43,419 KB (42.4 MB)** |

#### Bird View

**EI**：

| 類型 | Count | Throughput |
|------|-------|------------|
| Terrain | 1,221 | 38.2 KB |
| TreeSpline | 181,081 | 2,829 KB |
| Rock | 10,357 | 161.8 KB |
| **合計** | **192,659** | **3,029 KB (2.96 MB)** |

**WG**：

| 類型 | Count | Records | Throughput |
|------|-------|---------|------------|
| Terrain | 1,221 tiles | ~100 chunks | ~3.9 KB |
| Spline | 191,448 | 5,983 | 47,197 KB |
| **合計** | | | **≥47,201 KB (46.1 MB)** |

#### Near View

**EI**：

| 類型 | Count | Throughput |
|------|-------|------------|
| Mushroom | 694 | 10.8 KB |
| Terrain | 1,228 | 38.4 KB |
| Flower | 39 | 0.6 KB |
| FlowerSparse | 590 | 9.2 KB |
| Bee | 7 | 0.1 KB |
| Butterfly | 1 | 0.02 KB |
| DenseGrass | 43,273 | 1,352 KB |
| SparseGrass | 147 | 1.1 KB |
| TreeSpline | 168,068 | 2,626 KB |
| Rock | 11,921 | 186.3 KB |
| **合計** | **225,968** | **4,225 KB (4.13 MB)** |

**WG**：

| 類型 | Count | Records | Throughput |
|------|-------|---------|------------|
| Mushroom | 694 | 4 | 9.0 KB |
| Terrain | 1,228 tiles | ~100 chunks | ~3.9 KB |
| Flower | 629 | 1 | 6.0 KB |
| Bee | 7 | 1 | 0.8 KB |
| Butterfly | 1 | 1 | 0.8 KB |
| DenseGrass | 43,272 | 85 | 851 KB |
| SparseGrass | 147 | 3 | 1.5 KB |
| Spline | 179,978 | 5,625 | 44,353 KB |
| **合計** | | | **≥45,226 KB (44.2 MB)** |

#### Throughput 總結

| 視角 | EI Throughput | WG Throughput (≥) | WG / EI | EI FPS | WG FPS |
|------|-------------|-------------------|---------|--------|--------|
| Initial | 4.22 MB | 42.4 MB | ≥10.0x | ~46 | ~90 |
| Bird | 2.96 MB | 46.1 MB | ≥15.6x | ~56 | ~184 |
| Near | 4.13 MB | 44.2 MB | ≥10.7x | ~49 | ~111 |

> 以上為單方向資料量（Write 或 Read），實際 RW = 2×（producer 寫入 + consumer 讀取）。
> WG 使用 ≥ 標記是因為假設最佳填充率；實際每個 tile 的 spline 數量 < 32 時，record 數量會更多。
