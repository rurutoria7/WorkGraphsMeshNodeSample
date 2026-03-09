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
    - 只有 Terrain

- EI RGP
    ![alt text](image-10.png)
    - 25% Occupancy
    - No cache counter ???

- WG RGP
    ![alt text](image-11.png)
    - 50% Occupancy
    - No cache counter ???


- Where is the Difference?

### WG Record vs EI Instance 對應關係

#### 粒度不同

| | WG: `DrawTerrainChunkRecord` | EI: `TerrainTileInstanceData` |
|--|---|---|
| **粒度** | 1 Chunk（256×256） | 1 Tile |
| **包含資訊** | `dispatchGrid (SV_DispatchGrid)`, chunkGridPosition, LOD, LODTransition | ChunkGridPosition, TileIndex, LOD, LODTransitionFlags |
| **數量（per chunk）** | 1 個 Record | dispatchSize² 個 Instance（LOD0=64, LOD1=16, LOD2=4, LOD3=1）|

- 1 Record ≠ 1 Instance：Record 是 **chunk 級別**，Instance 是 **tile 級別**
- 1 個 Record 對應 dispatchSize² 個 Instance

#### Data → Thread 對應關係

**WG: 1 Record → 多個 Thread Groups**

```
ChunkGrid 輸出 1 個 DrawTerrainChunkRecord
  └─ dispatchGrid = (dispatchSize, dispatchSize, 1)    ← SV_DispatchGrid 語義
      └─ 產生 dispatchSize² 個 thread groups
          └─ 每個 group 用 SV_GroupID (uint2 gid) 定位 tile 在 chunk 內的位置
              └─ tile = chunkGridPosition * 8 + gid.xy * threadGroupIdScale
```

- Mesh Node 從 `DispatchNodeInputRecord<DrawTerrainChunkRecord>` 直接讀取
- 同一 Record 的所有 thread groups **共享同一份 Record 資料**
- `gid.xy` 由 `SV_DispatchGrid` 自動展開，範圍 `(0,0)` ~ `(dispatchSize-1, dispatchSize-1)`

**EI: 1 Instance → 1 Thread Group**

```
GenerateInstancesCS 為每個 chunk 展開 dispatchSize² 個 TerrainTileInstanceData
  └─ 全部寫入同一個扁平 buffer g_TerrainInstances[]
      └─ FinalizeArgs 寫 DispatchMeshArguments.ThreadGroupCountX = 所有 tile 總數
          └─ ExecuteIndirect → DispatchMesh(totalTileCount, 1, 1)
              └─ 每個 group 用 SV_GroupID (uint gid) 作為 array index
                  └─ instance = g_TerrainInstances[gid]
```

- Mesh Shader 從 SRV buffer 讀取，`gid` 是一維 flat index
- 每個 thread group **獨立讀自己的 Instance**

#### Dispatch Grid 結構差異

| | WG | EI |
|--|---|---|
| **Grid 數量** | 每個 chunk 各一個 2D grid | 全場景只有 1 個 1D grid |
| **Grid 維度** | `(dispatchSize, dispatchSize, 1)` per chunk | `(totalTileCount, 1, 1)` 全域 |
| **Grid 大小** | 動態，由 LOD 決定（8×8 / 4×4 / 2×2 / 1×1） | 動態，等於所有 chunk 的 tile 總和 |
| **誰決定大小** | GPU（ChunkGrid 節點寫 `SV_DispatchGrid`） | GPU（FinalizeArgs 讀 counter 寫 args） |
| **Tile 定位方式** | `gid.xy`（chunk 內的 2D 座標） | `gid`（全域 flat index → 從 buffer 讀 chunk + tile 資訊） |

```
WG:  Chunk A → Grid(4,4,1)    Chunk B → Grid(2,2,1)    Chunk C → Grid(1,1,1)
     每個 chunk 獨立一個 dispatch grid，大小各自不同

EI:  [A的16個tile | B的4個tile | C的1個tile] → 單一 Grid(21, 1, 1)
     所有 chunk 的 tile 攤平成一個 buffer，一次 DispatchMesh 畫完
```

#### 推測：Dispatch Strategy 不同導致 Occupancy 差異？

- **確認**：Dispatch 方式差不多，甚至 EI 更有優勢（draw call 數量比較少：1489 DispatchMesh vs 6082 DrawIndexedInstanced）
- **確認**：Thread Group Size 一樣（都是 128 threads）
- **結論**：應該不是 Dispatch Strategy 導致 Occupancy 差異

