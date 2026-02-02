# Execute Indirect Pipeline - Implementation Plan

## Goal
Replace Work Graph with Compute Shader + ExecuteIndirect pipeline, reusing original terrain/biome/noise logic.

---

## Implementation Status

| Phase | Description | Status |
|-------|-------------|--------|
| Phase 1 | Mushroom | ✅ COMPLETED |
| Phase 6 | Terrain | ✅ COMPLETED |
| Phase 2 | Flowers (2 LOD) | Planned |
| Phase 3 | Bees & Butterflies | Planned |
| Phase 4 | Grass (Dense + Sparse) | Planned |
| Phase 5 | Trees & Rocks (Spline) | Planned |

---

## Architecture

```
Pass 0: ClearCountersCS
Pass 1: GenerateInstancesCS (all geometry types)
Pass 2: FinalizeArgsCS
Pass 3: ExecuteIndirect → Mesh Shaders (per geometry type)
Pass 4: Shading (deferred lighting + skybox)
```

### Key Design Decisions
1. **Single CS generates ALL instance types** - simpler than multi-pass
2. **CPU computes chunk grid bounds** - same frustum math as World node
3. **Reuse original terrain logic** - include `heightmap.hlsl`, `utils.hlsl` directly
4. **G-Buffer deferred rendering** - Color, Normal, Motion → Shading pass
5. **One PSO per geometry type** - ExecuteIndirect per SetPSO

---

## Phase 1 & 6: Mushroom + Terrain ✅ COMPLETED

### Files Created
| File | Description |
|------|-------------|
| `shaders/ei_common.hlsl` | Shared HLSL header |
| `shaders/ei_clear_counters_cs.hlsl` | Clear counters + indirect args |
| `shaders/ei_generate_instances_cs.hlsl` | Instance generation |
| `shaders/ei_finalize_args_cs.hlsl` | Counter → indirect args |
| `shaders/mushroom_worldgen_ms.hlsl` | Mushroom mesh shader |
| `shaders/terrain_worldgen_ms.hlsl` | Terrain mesh shader |

### Porting Lessons Learned

**1. 必須使用原始的 Random/CombineSeed 函數**
```hlsl
// ❌ 錯誤：自己實現會導致隨機數不同
uint CombineSeed(uint a, uint b) { return a ^ (b * 0x1f1f1f1f); }

// ✅ 正確：直接 include utils.hlsl
#include "utils.hlsl"
```

**2. Pixel Shader 法線計算順序**
```hlsl
// ❌ 錯誤：法線方向相反，無光照
output.normal.xyz = normalize(cross(ddx(...), ddy(...)));

// ✅ 正確：與 insectpixelshader.hlsl 一致
output.normal.xyz = normalize(cross(ddy(...), ddx(...)));
```

**3. G-Buffer 需要 3 個 Render Targets**
```cpp
// ❌ 錯誤：只設置 1 個 RT，法線無輸出
psoDesc.NumRenderTargets = 1;

// ✅ 正確：3 個 RT (Color, Normal, Motion)
psoDesc.NumRenderTargets = 3;
psoDesc.RTVFormats[0] = DXGI_FORMAT_R10G10B10A2_UNORM;  // BaseColor
psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT; // Normal
psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;       // Motion
```

**4. 必須有 Shading Pass**
- G-Buffer 只存儲材質數據，不計算光照
- 需要單獨的 compute shader (shading.hlsl) 計算光照 + 繪製天空

**5. Terrain 生成時機**
- 必須在 tile-level frustum cull **之前**生成
- 依賴 chunk visibility，不依賴 tile visibility

**6. 資源分離**
```cpp
// ❌ 錯誤：G-Buffer 和 Shading 輸出是同一個資源
m_pRenderTarget = GetColorTargetForCallback();

// ✅ 正確：分開獲取
m_pRenderTarget = GetRenderTexture(L"GBufferColorTarget");  // G-Buffer
m_pShadingOutput = GetColorTargetForCallback();             // Final output
```

---

## Phase 2: Flowers

### Key Points
- **2 LOD**: Dense (< 100m), Sparse (> 100m)
- **Source**: `biomes.hlsl` GrasslandTile, `flowermeshshader.hlsl`
- **2 PSOs + 2 ExecuteIndirect calls**

---

## Phase 3: Bees & Butterflies

### Key Points
- **Daytime only**: Check `nightStartTime`/`nightEndTime`
- **Distance**: Bee < 40m, Butterfly < 25m
- **Animation**: Uses `ShaderTime` for wing/flight
- **Source**: `biomes.hlsl`, `beemeshshader.hlsl`, `butterflymeshshader.hlsl`

---

## Phase 4: Grass (Option B: Separate Pass)

### Why Separate Pass?
原始 Work Graph 每個 DetailedTile 有 16×16=256 個 grass patches。在單一 CS 中嵌套 256 次迭代會導致性能問題。

### Solution
```
Pass 1:   GenerateInstancesCS → DetailedTileRecords
Pass 1a:  FinalizeDetailedTileArgsCS
Pass 1b:  ExecuteIndirect(GenerateDenseGrassCS) // 16×16 threads per group
Pass 2:   FinalizeArgsCS
```

---

## Phase 5: Trees & Rocks (Amplification Shader)

### Challenge
DrawSplineRecord 結構約 8KB，太大無法用普通 instance buffer。

### Solution: Amplification Shader
```
TreeInstanceBuffer (position, type, seed)
    ↓
TreeAmplificationShader → 生成 spline control points
    ↓ DispatchMesh(numSplines)
SplineMeshShader → 渲染 spline 幾何
```

AS payload < 16KB limit，每棵樹約 ~1KB。

---

## Render Order

```
1. Terrain       (opaque, early-Z)
2. Trees         (AS+MS)
3. Rocks         (opaque)
4. Mushrooms     (opaque)
5. Flowers       (alpha-test)
6. Grass         (alpha-test)
7. Bees          (alpha-blend)
8. Butterflies   (alpha-blend)
```
