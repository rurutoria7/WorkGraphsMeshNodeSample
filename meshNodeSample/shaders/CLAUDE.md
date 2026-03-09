# shaders/CLAUDE.md

## EI Pipeline Shaders

### Compute Shaders
| 檔案 | Pass | 用途 |
|------|------|------|
| `ei_clear_counters_cs.hlsl` | 0 | 清除計數器 |
| `ei_generate_instances_cs.hlsl` | 1 | 生成實例 (Terrain + Mushroom + Flower + Bee + Butterfly) |
| `ei_finalize_args_cs.hlsl` | 2 | 生成 DispatchMesh args |

### Mesh Shaders
| 檔案 | 來源 | 用途 |
|------|------|------|
| `mushroom_worldgen_ms.hlsl` | mushroommeshshader.hlsl | 蘑菇渲染 |
| `terrain_worldgen_ms.hlsl` | terrainrenderer.hlsl | 地形 Tile-based + 4-level LOD |
| `flower_worldgen_ms.hlsl` | flowermeshshader.hlsl | 花（Dense 3D 幾何）|
| `bee_worldgen_ms.hlsl` | beemeshshader.hlsl | 蜜蜂（Perlin 飛行動畫）|
| `butterfly_worldgen_ms.hlsl` | butterflymeshshader.hlsl | 蝴蝶（4x 運動幅度）|

### Shared Headers
| 檔案 | 內容 |
|------|------|
| `computemeshcommon.h` | Counter indices, instance structs, EICBData |
| `ei_common.hlsl` | 共用函數、距離限制、Grid 參數 |

## Counter Indices (`computemeshcommon.h`)

```c
#define COUNTER_MUSHROOM      0   // ✅ 已實現
#define COUNTER_FLOWER        1   // ✅ 已實現
#define COUNTER_BEE           2   // ✅ 已實現
#define COUNTER_BUTTERFLY     3   // ✅ 已實現
#define COUNTER_TERRAIN       4   // 舊版 (未使用)
#define COUNTER_TERRAIN_TILE  5   // ✅ 已實現
```

## Instance Structures

```c
// Mushroom (16 bytes)
struct MushroomInstanceData {
    float4 Position;  // xyz = world pos
};

// Flower (16 bytes)
struct FlowerInstanceData {
    float4 Position;  // xyz = flower patch world pos (xz)
};

// Terrain Tile (32 bytes)
struct TerrainTileInstanceData {
    int32_t ChunkGridPositionX, ChunkGridPositionY;
    int32_t TileIndexX, TileIndexY;
    int32_t LevelOfDetail;        // 0-3
    uint32_t LODTransitionFlags;  // packed bool4
    uint32_t Padding[2];
};
```

## Max Capacity

```c
#define MAX_WORLDGEN_MUSHROOM_INSTANCES  65536
#define MAX_WORLDGEN_FLOWER_INSTANCES    16384
#define MAX_WORLDGEN_TERRAIN_TILES       16384
```

## Technical Notes

### 法線計算順序 (重要)
```hlsl
// ✅ 正確 (與 insectpixelshader.hlsl 一致)
normalize(cross(ddy(...), ddx(...)));

// ❌ 錯誤 (法線反向)
normalize(cross(ddx(...), ddy(...)));
```

### Random 函數一致性
必須使用 `utils.hlsl` 中的 Random/CombineSeed，不能自己實現。

### Terrain 生成時機
在 tile-level frustum cull 之前生成，依賴 chunk visibility。

## Density Control (`ei_common.hlsl`)

```hlsl
static const uint maxMushroomsPerDetailedTile = 30;
// 3=Baseline, 10=Medium, 30=High, 100=Extreme

static const int maxFlowersPerDetailedTile = 12;
// 匹配 common.hlsl 中的值
```

## Flower Generation Details

花的生成基於 grassland biome (biomeWeights.z)：
- 距離剔除: `flowerMaxDistance = 300.0`
- 每個 detailed tile 最多 12 朵花
- 花的位置在 detailed tile 範圍內隨機分佈
- 使用 Dense 3D 幾何渲染（莖 + 花頭）
