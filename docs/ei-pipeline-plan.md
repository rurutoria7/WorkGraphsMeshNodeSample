# Execute Indirect Pipeline - Implementation Plan

## Goal
Replace the simple MVP instance generation (grid placement) with a full procedural generation pipeline using Compute Shader + ExecuteIndirect, reusing the original Work Graph terrain/biome/noise logic. Start with mushrooms as complete pipeline proof-of-concept, then expand to all geometry types.

---

## Architecture Overview

### Original Work Graph Pipeline (for reference)
```
CPU DispatchGraph -> World -> ChunkGrid -> Tile[biome] -> Mesh Nodes
                    (thread)  (broadcast)  (broadcast)   (mesh)
```

### New Execute Indirect Pipeline
```
CPU Dispatch           Compute Shaders              Mesh Shaders
-----------     ---------------------------    --------------------
                Pass 0: Clear Counters CS
                         | UAV Barrier
Frustum calc -> Pass 1: Generate Instances CS
  on CPU         (one group per tile,
                  8x8 threads per group =
                  one per detailed tile)
                         | UAV Barrier
                Pass 2: Finalize Args CS
                  (read counters -> write
                   DispatchMesh args)
                         | UAV Barrier
                         | Transition: UAV -> IndirectArgument
                                            Pass 3: Render
                                              BeginRaster
                                              SetPSO(mushroom)
                                              ExecuteIndirect
                                              SetPSO(flower)
                                              ExecuteIndirect
                                              ... per geometry type
                                              EndRaster
```

### Key Design Decisions
1. **Single CS generates ALL instance types** - one dispatch covers all biomes/geometry. Simpler than multi-pass with ExecuteIndirect between stages.
2. **CPU computes chunk grid bounds** - same frustum math as the original World node. Avoids needing an extra GPU indirect dispatch.
3. **Reuse original terrain logic** - include `heightmap.hlsl` and `utils.hlsl` directly. Port biome/tree functions from `common.hlsl`/`biomes.hlsl`.
4. **Use `WorkGraphCBData` layout** - extend with chunk grid offset/size fields. Keeps compatibility with existing shader utility functions.
5. **One PSO per geometry type** - ExecuteIndirect can't switch PSOs, so each geometry needs a separate call within the same BeginRaster/EndRaster block.

### Buffer Layout
```
CounterBuffer (RWByteAddressBuffer):
  [0]  Mushroom instance count
  [4]  Flower instance count
  [8]  Bee instance count
  [12] Butterfly instance count
  [16] TerrainChunk count
  ... (4 bytes per counter)

Per-geometry Instance Buffers (RWStructuredBuffer / StructuredBuffer):
  MushroomInstanceBuffer[MAX_MUSHROOM_INSTANCES]  -> float3 position
  FlowerInstanceBuffer[MAX_FLOWER_INSTANCES]      -> float2 position (XZ)
  ...

Per-geometry IndirectArgs Buffers:
  MushroomIndirectArgs  -> {ThreadGroupCountX, Y, Z}
  FlowerIndirectArgs    -> {ThreadGroupCountX, Y, Z}
  ...
```

### Barrier Sequence per Frame
```
1. Clear Counters CS dispatch
2. UAV Barriers: CounterBuffer, all InstanceBuffers, all IndirectArgsBuffers
3. Generate Instances CS dispatch (CPU-computed grid size)
4. UAV Barriers: CounterBuffer, all InstanceBuffers
5. Finalize Args CS dispatch (1,1,1)
6. UAV Barrier: all IndirectArgsBuffers
7. Transitions:
   - IndirectArgsBuffers: UAV -> IndirectArgument
   - RenderTargets: SRV -> RTV
   - DepthTarget: SRV -> DSV
8. BeginRaster + Clear
9. For each geometry type: SetPSO -> ExecuteIndirect
10. EndRaster
11. Reverse transitions
```

---

## Phase 1: Mushroom Pipeline (todo I.B)

### Step 1: Update `computemeshcommon.h`
**File:** `meshNodeSample/shaders/computemeshcommon.h`

Extend the cbuffer to include fields needed by terrain/biome logic:
```cpp
// C++ struct
struct EICBData {
    Mat4     ViewProjection;
    Mat4     PreviousViewProjection;
    Mat4     InverseViewProjection;      // NEW - needed for frustum corner calc
    Vec4     CameraPosition;
    Vec4     PreviousCameraPosition;     // NEW
    uint32_t ShaderTime;                 // NEW
    uint32_t PreviousShaderTime;         // NEW
    float    WindStrength;               // NEW
    float    WindDirection;              // NEW
    int32_t  ChunkGridOffsetX;           // NEW - EI specific
    int32_t  ChunkGridOffsetY;           // NEW - EI specific
};
```

Add counter index defines:
```cpp
#define COUNTER_MUSHROOM  0
#define COUNTER_FLOWER    1
#define COUNTER_BEE       2
// ...
#define MAX_MUSHROOM_INSTANCES 8192
```

Keep existing per-geometry instance data structs (MushroomInstanceData with float4 Position).

### Step 2: Create `ei_common.hlsl`
**File:** `meshNodeSample/shaders/ei_common.hlsl` (NEW)

Purpose: shared HLSL header for all EI compute shaders. Replaces `common.hlsl` for the EI pipeline.

Contents:
- Include `computemeshcommon.h` (gets cbuffer at b0)
- Include `utils.hlsl` (gets Random, Hash, PerlinNoise, ClipPlanes, AABB, etc.)
- Include `heightmap.hlsl` (gets GetTerrainHeight, GetBiomeWeights, GetTerrainNormal, etc.)
- Define world grid constants (same values as `common.hlsl`):
  ```
  grassPatchesPerDetailedTile = 16
  detailedTilesPerTile = 8
  tilesPerChunk = 8
  grassSpacing = 0.25
  detailedTileSize, tileSize, chunkSize (derived)
  mushroomMaxDistance, flowerMaxDistance, etc.
  ```
- Define utility functions (ported from `common.hlsl`):
  ```
  GetCameraPosition(), ComputeClipPlanes()
  GetCurvedWorldSpacePosition()
  GetGridBoundingBox()
  ```
- Port `HasTree()` from `biomes.hlsl`
- Declare UAV/SRV buffers:
  ```
  RWByteAddressBuffer g_Counters : register(u0);
  RWStructuredBuffer<MushroomInstanceData> g_MushroomInstances : register(u1);
  RWStructuredBuffer<DispatchMeshArguments> g_MushroomIndirectArgs : register(u2);
  ```

### Step 3: Create `ei_clear_counters_cs.hlsl`
**File:** `meshNodeSample/shaders/ei_clear_counters_cs.hlsl` (NEW)

```hlsl
#include "ei_common.hlsl"

[numthreads(1, 1, 1)]
void ClearCountersCS(uint3 dtid : SV_DispatchThreadID)
{
    g_Counters.Store(COUNTER_MUSHROOM * 4, 0);
    // ... zero other counters

    g_MushroomIndirectArgs[0] = (DispatchMeshArguments)0;
    // ... zero other indirect args
}
```

### Step 4: Create `ei_generate_instances_cs.hlsl`
**File:** `meshNodeSample/shaders/ei_generate_instances_cs.hlsl` (NEW)

This is the core shader. Replaces World + ChunkGrid + BiomeTile nodes.

```hlsl
#include "ei_common.hlsl"

groupshared bool g_IsChunkVisible;

[numthreads(detailedTilesPerTile, detailedTilesPerTile, 1)]  // 8x8 = 64 threads
void GenerateInstancesCS(
    uint2 groupId : SV_GroupID,          // tile within dispatch grid
    uint2 groupThreadId : SV_GroupThreadID  // detailed tile within tile
)
{
    // Derive positions from dispatch grid
    int2 tileGridPos = int2(ChunkGridOffsetX, ChunkGridOffsetY) * tilesPerChunk + int2(groupId);
    int2 chunkGridPos = tileGridPos / tilesPerChunk;
    float2 tileWorldPos = tileGridPos * tileSize;

    // Chunk-level frustum cull (thread 0 computes, all threads read)
    if (all(groupThreadId == 0)) {
        AxisAlignedBoundingBox chunkBB = GetGridBoundingBox(chunkGridPos, chunkSize, -100, 300);
        g_IsChunkVisible = chunkBB.IsVisible(ComputeClipPlanes());
    }
    GroupMemoryBarrierWithGroupSync();
    if (!g_IsChunkVisible) return;

    // Determine biome
    float3 biomeWeights = GetBiomeWeights(tileWorldPos + tileSize * 0.5);
    uint biome = /* classify dominant biome from weights */;

    // Detailed tile level
    int2 detailedTileGridPos = tileGridPos * detailedTilesPerTile + groupThreadId;
    float2 detailedTileWorldPos = detailedTileGridPos * detailedTileSize;
    float3 detailedTileCenter = GetTerrainPosition(detailedTileWorldPos + detailedTileSize * 0.5);
    float distToCamera = distance(GetCameraPosition(), detailedTileCenter);

    // Woodland biome -> mushroom generation
    if (biome == 1) // woodland
    {
        int treeType;
        float2 treePos;
        bool hasTree = HasTree(detailedTileGridPos, treeType, treePos);

        if (hasTree && distToCamera < mushroomMaxDistance * 1.5) {
            uint seed = CombineSeed(asuint(detailedTileGridPos.x), asuint(detailedTileGridPos.y));
            int mushroomCount = round(lerp(1, 3, Random(seed, 67823)));

            for (int i = 0; i < mushroomCount; ++i) {
                // Compute mushroom position near tree (same logic as biomes.hlsl)
                float2 offset = /* ... */;
                float3 mushroomPos = GetTerrainPosition(treePos + offset);

                // AtomicAdd to get write index
                uint idx;
                g_Counters.InterlockedAdd(COUNTER_MUSHROOM * 4, 1, idx);

                if (idx < MAX_MUSHROOM_INSTANCES) {
                    g_MushroomInstances[idx].Position = float4(mushroomPos, 1.0);
                }
            }
        }
    }
}
```

### Step 5: Create `ei_finalize_args_cs.hlsl`
**File:** `meshNodeSample/shaders/ei_finalize_args_cs.hlsl` (NEW)

```hlsl
[numthreads(1, 1, 1)]
void FinalizeArgsCS(uint3 dtid : SV_DispatchThreadID)
{
    uint mushroomCount = min(g_Counters.Load(COUNTER_MUSHROOM * 4), MAX_MUSHROOM_INSTANCES);
    g_MushroomIndirectArgs[0].ThreadGroupCountX = mushroomCount;
    g_MushroomIndirectArgs[0].ThreadGroupCountY = 1;
    g_MushroomIndirectArgs[0].ThreadGroupCountZ = 1;
}
```

### Step 6: Update mushroom mesh shader
**File:** `meshNodeSample/shaders/mushroom_ms.hlsl`

Minor changes:
- Replace `InstanceCount` guard with buffer bounds check
- Read position as terrain-aware float3 from float4 (w is padding)
- The mesh shader itself stays largely the same since positions already include terrain height

### Step 7: Refactor `ComputeMeshRenderModule`
**Files:** `meshNodeSample/computemeshrendermodule.cpp`, `meshNodeSample/computemeshrendermodule.h`

Major changes:
- Add `EICBData` filling (ported from `WorkGraphRenderModule::Execute()`)
- Add CPU-side frustum calculation (ported from `World` node in `world.hlsl`):
  ```cpp
  void ComputeChunkGrid(const Camera* cam, int2& outOffset, uint2& outSize) {
      // Compute frustum corners on far plane
      // AABB -> chunk grid bounds
      // Same math as World node
  }
  ```
- Add new buffers:
  ```cpp
  Buffer* m_pCounterBuffer;         // RWByteAddressBuffer
  Buffer* m_pMushroomGlobalBuffer;  // RWStructuredBuffer for world-gen mushrooms
  Buffer* m_pMushroomGlobalArgs;    // IndirectArgs for world-gen mushrooms
  ```
- Add new compute pipelines:
  ```cpp
  PipelineObject* m_pClearCountersPipeline;
  PipelineObject* m_pGenerateInstancesPipeline;
  PipelineObject* m_pFinalizeArgsPipeline;
  RootSignature*  m_pWorldGenRootSignature;
  ParameterSet*   m_pWorldGenParameterSet;
  ```
- New Execute() flow:
  ```
  1. Fill EICBData (ViewProjection, Camera, Time, Wind, ChunkGrid)
  2. Dispatch ClearCounters (1,1,1)
  3. UAV Barriers
  4. Dispatch GenerateInstances (numTilesX, numTilesY, 1)
  5. UAV Barriers
  6. Dispatch FinalizeArgs (1,1,1)
  7. UAV Barrier + Transition IndirectArgs -> IndirectArgument
  8. Transition RenderTargets -> RTV, DepthTarget -> DSV
  9. BeginRaster, Clear
  10. SetPSO(mushroom), ExecuteIndirect
  11. EndRaster
  12. Reverse transitions
  ```
- Keep old simple pipelines (cube, flower, bee) as fallback/toggle
- Add UI toggles for world-gen vs simple mode

### Step 8: Update CMakeLists.txt
**File:** `meshNodeSample/CMakeLists.txt`

Add new shader files to the copy list:
- `ei_common.hlsl`
- `ei_clear_counters_cs.hlsl`
- `ei_generate_instances_cs.hlsl`
- `ei_finalize_args_cs.hlsl`

### Root Signature Layout (Compute Shaders)
```
b0: CBV  - EICBData (constant buffer)
u0: UAV  - CounterBuffer (RWByteAddressBuffer)
u1: UAV  - MushroomInstanceBuffer (RWStructuredBuffer)
u2: UAV  - MushroomIndirectArgs (RWStructuredBuffer)
// Later: u3-u8 for other geometry types
```

### Root Signature Layout (Mesh Shaders)
```
b0: CBV  - EICBData (constant buffer)
t0: SRV  - MushroomInstanceBuffer (StructuredBuffer, same resource as u1)
```

---

## Phase 2: Flowers (todo I.C)

- Add flower generation to `ei_generate_instances_cs.hlsl` (grassland biome branch)
- Port flower placement logic from GrasslandTile in `biomes.hlsl`
- Add LOD: dense flowers (close) vs sparse flowers (far), two dispatch variants
- Add flower counter, instance buffer, indirect args buffer
- Add flower PSO + ExecuteIndirect call to render pass
- Extend root signatures with flower UAV/SRV slots

## Phase 3: Terrain (todo I.D)

- Add terrain chunk record generation to the CS (one per visible chunk, not per tile)
  - Use groupshared flag: thread 0 writes terrain chunk, others skip
- Port terrain mesh shader from original `terrainrenderer.hlsl`
- Create terrain PSO with the original vertex output format
- Add terrain ExecuteIndirect call (before other geometry)

## Phase 4: Grass (todo I.E)

- Add dense grass generation (needs DetailedTile level, which we already have)
- Add sparse grass generation (tile level)
- Port grass mesh shaders from originals
- Two PSOs + two ExecuteIndirect calls

## Phase 5: Trees/Rocks (todo I.F)

- Trees require spline generation (originally a Coalescing node)
- Option A: Extra compute pass: GenerateTree CS -> writes spline data -> DrawSpline MS
- Option B: Simplify trees (e.g., billboard or simpler geometry) initially
- Rocks: similar approach to trees

## Phase 6: Remaining (todo I.G)

- Bees, butterflies (from grassland biome)
- MountainTile specialization (rocks, sparse trees)
- All follow the same pattern: add to generate CS + new PSO + ExecuteIndirect

---

## Files Summary

### New Files
| File | Purpose |
|------|---------|
| `shaders/ei_common.hlsl` | Shared HLSL header for EI compute shaders |
| `shaders/ei_clear_counters_cs.hlsl` | Clear all counters + indirect args |
| `shaders/ei_generate_instances_cs.hlsl` | Main instance generation (replaces Work Graph nodes) |
| `shaders/ei_finalize_args_cs.hlsl` | Counter -> DispatchMesh indirect args |

### Modified Files
| File | Changes |
|------|---------|
| `shaders/computemeshcommon.h` | Extend cbuffer with terrain/wind/grid fields |
| `shaders/mushroom_ms.hlsl` | Minor: instance bounds check update |
| `computemeshrendermodule.cpp` | Major: new pipeline setup + execute flow |
| `computemeshrendermodule.h` | Major: new member variables for world-gen pipeline |
| `CMakeLists.txt` | Add new shader files |

---

## Verification Plan

### Phase 1 (Mushrooms) Testing
1. **Build & Run**: Compile C++, verify shader compilation at startup (DXC output in log)
2. **Visual Check**: Mushrooms should appear scattered across the terrain in woodland biome areas
3. **Camera Movement**: Moving the camera should show frustum-dependent generation (mushrooms appear/disappear as view changes)
4. **UI Toggle**: Switch between simple mode (grid) and world-gen mode to compare
5. **PIX/RenderDoc Capture**: Verify:
   - Counter values after generate pass
   - Instance buffer contents (positions should be terrain-aware)
   - IndirectArgs values after finalize pass
   - Correct number of mesh shader dispatches
6. **Edge Cases**:
   - Camera at world origin
   - Camera looking straight down
   - Camera facing away from terrain (should generate zero mushrooms)
