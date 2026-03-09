// Compute Mesh Pipeline - Shared Definitions
// This file is shared between C++ and HLSL
//
// Milestone 1.A: ExecuteIndirect + Mesh Shader MVP (Cube)
// Milestone 1.B: Procedural Flower Rendering
// Milestone 1.C: Multiple Geometry Types (Mushroom)
// Milestone 1.D: Bee Geometry
// Phase I.B: World-gen procedural pipeline via ExecuteIndirect

#pragma once

#if __cplusplus
#include "misc/math.h"
#endif  // __cplusplus

// ==========================================
// Constants
// ==========================================

// Maximum instances that can be rendered in a single ExecuteIndirect call
#define COMPUTE_MESH_MAX_INSTANCES 1024

// Cube mesh shader constants
#define CUBE_VERTICES_PER_INSTANCE 24    // 6 faces * 4 vertices
#define CUBE_TRIANGLES_PER_INSTANCE 12   // 6 faces * 2 triangles
#define CUBE_MESH_SHADER_GROUP_SIZE 32

// Flower mesh shader constants (Milestone 1.B)
#define FLOWER_MAX_INSTANCES 1024
#define FLOWER_MESH_SHADER_GROUP_SIZE 128

// Mushroom mesh shader constants (Milestone 1.C)
#define MUSHROOM_MAX_INSTANCES 1024

// Bee mesh shader constants (Milestone 1.D)
#define BEE_MAX_INSTANCES 1024

// ==========================================
// World-Gen EI Pipeline Constants (Phase I.B)
// ==========================================

// Counter indices in the counter buffer (byte offsets = index * 4)
#define COUNTER_MUSHROOM      0
#define COUNTER_FLOWER        1
#define COUNTER_BEE           2
#define COUNTER_BUTTERFLY     3
#define COUNTER_TERRAIN       4  // Legacy: chunk-based (unused with tile-based)
#define COUNTER_TERRAIN_TILE  5  // Tile-based terrain instances
#define COUNTER_FLOWER_SPARSE 6  // Sparse flower LOD (>= 100m)
#define COUNTER_DETAILED_TILE 7  // Intermediate tiles for dense grass CS
#define COUNTER_DENSE_GRASS   8  // Dense grass instances (< 80m)
#define COUNTER_SPARSE_GRASS  9  // Sparse grass instances (80-250m)
#define COUNTER_TREE_SPLINE   10 // All tree spline instances (trunk + branch + leaves)
#define COUNTER_ROCK          11 // Rock instances
#define COUNTER_COUNT         12

// Maximum world-gen instances per geometry type
// EXPERIMENT: Increased from 8192 to 65536 for EI vs WG performance comparison
//   Original:  8192  (supports Baseline & Medium)
//   Expanded: 65536  (supports High & Extreme conditions)
#define MAX_WORLDGEN_MUSHROOM_INSTANCES  65536
#define MAX_WORLDGEN_FLOWER_INSTANCES    16384
#define MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES 16384  // Sparse flowers (100-300m)
#define MAX_WORLDGEN_BEE_INSTANCES       2048
#define MAX_WORLDGEN_BUTTERFLY_INSTANCES 2048
#define MAX_WORLDGEN_TERRAIN_TILES       16384  // Tile-based: up to 64 tiles per chunk
#define MAX_WORLDGEN_DETAILED_TILES      16384  // Intermediate tiles for dense grass generation
#define MAX_WORLDGEN_DENSE_GRASS_INSTANCES  1048576  // Dense grass (< 80m), 1M instances (32 MB)
#define MAX_WORLDGEN_SPARSE_GRASS_INSTANCES 16384   // Sparse grass (80-250m)
#define MAX_WORLDGEN_TREE_SPLINE_INSTANCES  262144  // Tree spline instances (trunk+branch+leaves), needs AS for >65535
#define TREE_SPLINE_AS_BATCH_SIZE           32      // AS dispatches up to 32 MS groups per batch (matching WG coalescing batch size)
#define MAX_WORLDGEN_ROCK_INSTANCES         16384   // Rock instances
#define ROCK_AS_BATCH_SIZE                  32      // AS dispatches up to 32 MS groups per batch (matching WG coalescing batch size)
#define DENSE_GRASS_DISPATCH_DIM            1024    // DispatchMesh per-dim limit for dense grass 2D dispatch

// ==========================================
// Structures
// ==========================================

#if __cplusplus

// Constant buffer data for compute mesh rendering (simple grid mode)
struct ComputeMeshCBData {
    Mat4     ViewProjection;
    Mat4     PreviousViewProjection;
    Vec4     CameraPosition;
    uint32_t InstanceCount;
    uint32_t Time;
    float    Padding[2];
};

// Constant buffer data for world-gen EI pipeline
struct EICBData {
    Mat4     ViewProjection;
    Mat4     PreviousViewProjection;
    Mat4     InverseViewProjection;
    Vec4     CameraPosition;
    Vec4     PreviousCameraPosition;
    uint32_t ShaderTime;
    uint32_t PreviousShaderTime;
    float    WindStrength;
    float    WindDirection;
    int32_t  ChunkGridOffsetX;
    int32_t  ChunkGridOffsetY;
    uint32_t ChunkGridSizeX;
    uint32_t ChunkGridSizeY;
    uint32_t ColorByLOD;
    uint32_t Padding[3];  // Align to 16 bytes
};

// Per-instance data for Cube (Milestone 1.A)
struct CubeInstanceData {
    Vec4 Position;      // xyz = position, w = scale
    Vec4 Color;         // rgb = color, a = reserved
};

// Per-instance data for Flower (Milestone 1.B)
struct FlowerInstanceData {
    Vec4 Position;      // xyz = world position of flower patch, w = reserved
};

// Per-instance data for Mushroom (Milestone 1.C)
struct MushroomInstanceData {
    Vec4 Position;      // xyz = world position, w = reserved
};

// Per-instance data for Bee (Milestone 1.D)
struct BeeInstanceData {
    Vec4 Position;      // xyz = world position, w = reserved
};

// Per-instance data for Butterfly (Phase 3)
struct ButterflyInstanceData {
    Vec4 Position;      // xyz = world position, w = reserved
};

// Intermediate record for dense grass generation (Phase 4)
struct DetailedTileRecord {
    int32_t  GridPositionX;
    int32_t  GridPositionY;
};

// Per-instance data for Dense Grass (Phase 4, < 80m)
// NOTE: Use float[3] instead of Vec3 to match HLSL float3 (12 bytes, not 16).
// Vec3 is __m128 (16 bytes) which would create a stride mismatch with the HLSL struct.
struct DenseGrassInstanceData {
    float    PositionX;
    float    PositionY;
    float    PositionZ;
    float    Height;
    uint32_t BladeOffset;
    uint32_t Padding[3];
};

// Per-instance data for Sparse Grass (Phase 4, 80-250m)
struct SparseGrassInstanceData {
    int32_t  GridPositionX;
    int32_t  GridPositionY;
};

// D3D12_DISPATCH_ARGUMENTS for compute ExecuteIndirect (Phase 4)
struct DispatchArguments {
    uint32_t ThreadGroupCountX;
    uint32_t ThreadGroupCountY;
    uint32_t ThreadGroupCountZ;
};

// Per-instance data for Tree Spline (Phase 5)
// Each instance = one spline of a tree (trunk, branch, or leaves)
struct TreeSplineInstanceData {
    float    PositionX;
    float    PositionY;      // XZ world position of tree base
    uint32_t TreeType;       // 0 = Oak, 1 = Pine
    uint32_t SplineIndex;    // 0 = trunk, 1 = branch (oak only), 2 = leaves (oak) / 1 = leaves (pine)
};

// Per-instance data for Rock (Phase 5)
struct RockInstanceData {
    Vec4 Position;           // xyz = world position (xz from terrain)
};

// Per-instance data for Terrain Tile (Phase 6 - LOD-aware)
// Each tile = one mesh shader thread group
// LOD 0: 64 tiles per chunk (8x8)
// LOD 1: 16 tiles per chunk (4x4)
// LOD 2: 4 tiles per chunk (2x2)
// LOD 3: 1 tile per chunk (1x1)
struct TerrainTileInstanceData {
    int32_t  ChunkGridPositionX;
    int32_t  ChunkGridPositionY;
    int32_t  TileIndexX;          // 0 ~ (dispatchSize-1), position within chunk
    int32_t  TileIndexY;
    int32_t  LevelOfDetail;
    uint32_t LODTransitionFlags;  // packed bool4: x=(-1,0), y=(0,-1), z=(1,0), w=(0,1)
    uint32_t Padding[2];          // Align to 32 bytes for GPU efficiency
};

// D3D12_DISPATCH_MESH_ARGUMENTS structure (must match D3D12 definition)
struct DispatchMeshArguments {
    uint32_t ThreadGroupCountX;
    uint32_t ThreadGroupCountY;
    uint32_t ThreadGroupCountZ;
};

// ==========================================
// EI Pipeline Statistics (C++ only)
// ==========================================

// Buffer size constants for memory analysis
static const uint32_t BUFFER_SIZE_COUNTER             = COUNTER_COUNT * sizeof(uint32_t);          // 28 bytes
static const uint32_t BUFFER_SIZE_MUSHROOM_INST       = sizeof(MushroomInstanceData) * MAX_WORLDGEN_MUSHROOM_INSTANCES;   // 1 MB
static const uint32_t BUFFER_SIZE_MUSHROOM_ARGS       = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_TERRAIN_TILE        = sizeof(TerrainTileInstanceData) * MAX_WORLDGEN_TERRAIN_TILES;     // 512 KB
static const uint32_t BUFFER_SIZE_TERRAIN_ARGS        = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_FLOWER_INST         = sizeof(FlowerInstanceData) * MAX_WORLDGEN_FLOWER_INSTANCES;       // 256 KB
static const uint32_t BUFFER_SIZE_FLOWER_ARGS         = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_FLOWER_SPARSE_INST  = sizeof(FlowerInstanceData) * MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES; // 256 KB
static const uint32_t BUFFER_SIZE_FLOWER_SPARSE_ARGS  = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_BEE_INST            = sizeof(BeeInstanceData) * MAX_WORLDGEN_BEE_INSTANCES;             // 32 KB
static const uint32_t BUFFER_SIZE_BEE_ARGS            = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_BUTTERFLY_INST      = sizeof(ButterflyInstanceData) * MAX_WORLDGEN_BUTTERFLY_INSTANCES; // 32 KB
static const uint32_t BUFFER_SIZE_BUTTERFLY_ARGS      = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_DETAILED_TILE       = sizeof(DetailedTileRecord) * MAX_WORLDGEN_DETAILED_TILES;           // 128 KB
static const uint32_t BUFFER_SIZE_DETAILED_TILE_ARGS  = sizeof(DispatchArguments);                  // 12 bytes
static const uint32_t BUFFER_SIZE_DENSE_GRASS_INST    = sizeof(DenseGrassInstanceData) * MAX_WORLDGEN_DENSE_GRASS_INSTANCES; // 8 MB
static const uint32_t BUFFER_SIZE_DENSE_GRASS_ARGS    = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_SPARSE_GRASS_INST   = sizeof(SparseGrassInstanceData) * MAX_WORLDGEN_SPARSE_GRASS_INSTANCES; // 128 KB
static const uint32_t BUFFER_SIZE_SPARSE_GRASS_ARGS   = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_TREE_SPLINE_INST    = sizeof(TreeSplineInstanceData) * MAX_WORLDGEN_TREE_SPLINE_INSTANCES; // 1 MB
static const uint32_t BUFFER_SIZE_TREE_SPLINE_ARGS    = sizeof(DispatchMeshArguments);             // 12 bytes
static const uint32_t BUFFER_SIZE_ROCK_INST           = sizeof(RockInstanceData) * MAX_WORLDGEN_ROCK_INSTANCES;              // 256 KB
static const uint32_t BUFFER_SIZE_ROCK_ARGS           = sizeof(DispatchMeshArguments);             // 12 bytes

// Total allocated buffer size
static const uint32_t BUFFER_SIZE_TOTAL = BUFFER_SIZE_COUNTER +
                                          BUFFER_SIZE_MUSHROOM_INST +
                                          BUFFER_SIZE_MUSHROOM_ARGS +
                                          BUFFER_SIZE_TERRAIN_TILE +
                                          BUFFER_SIZE_TERRAIN_ARGS +
                                          BUFFER_SIZE_FLOWER_INST +
                                          BUFFER_SIZE_FLOWER_ARGS +
                                          BUFFER_SIZE_FLOWER_SPARSE_INST +
                                          BUFFER_SIZE_FLOWER_SPARSE_ARGS +
                                          BUFFER_SIZE_BEE_INST +
                                          BUFFER_SIZE_BEE_ARGS +
                                          BUFFER_SIZE_BUTTERFLY_INST +
                                          BUFFER_SIZE_BUTTERFLY_ARGS +
                                          BUFFER_SIZE_DETAILED_TILE +
                                          BUFFER_SIZE_DETAILED_TILE_ARGS +
                                          BUFFER_SIZE_DENSE_GRASS_INST +
                                          BUFFER_SIZE_DENSE_GRASS_ARGS +
                                          BUFFER_SIZE_SPARSE_GRASS_INST +
                                          BUFFER_SIZE_SPARSE_GRASS_ARGS +
                                          BUFFER_SIZE_TREE_SPLINE_INST +
                                          BUFFER_SIZE_TREE_SPLINE_ARGS +
                                          BUFFER_SIZE_ROCK_INST +
                                          BUFFER_SIZE_ROCK_ARGS;

// Per-frame statistics collected from GPU counters
struct EIPipelineStats {
    // Instance counts (from counter buffer)
    uint32_t MushroomCount;
    uint32_t TerrainTileCount;
    uint32_t FlowerCount;
    uint32_t FlowerSparseCount;

    // Dispatch dimensions
    uint32_t DispatchTilesX;
    uint32_t DispatchTilesY;

    // Computed memory usage (bytes)
    uint32_t MushroomBufferUsed;      // MushroomCount * sizeof(MushroomInstanceData)
    uint32_t TerrainBufferUsed;       // TerrainTileCount * sizeof(TerrainTileInstanceData)
    uint32_t FlowerBufferUsed;        // FlowerCount * sizeof(FlowerInstanceData)
    uint32_t FlowerSparseBufferUsed;  // FlowerSparseCount * sizeof(FlowerInstanceData)
    uint32_t TotalBufferUsed;         // Sum of all used buffer space

    // VRAM throughput estimates (bytes per frame)
    uint32_t Pass0WriteBytes;       // ClearCountersCS writes
    uint32_t Pass1ReadBytes;        // GenerateInstancesCS reads
    uint32_t Pass1WriteBytes;       // GenerateInstancesCS writes
    uint32_t Pass2ReadBytes;        // FinalizeArgsCS reads
    uint32_t Pass2WriteBytes;       // FinalizeArgsCS writes
    uint32_t Pass3ReadBytes;        // Mesh shader reads
    uint32_t TotalReadBytes;
    uint32_t TotalWriteBytes;

    // Utilization percentages
    float MushroomBufferUtilization;      // MushroomCount / MAX_WORLDGEN_MUSHROOM_INSTANCES * 100
    float TerrainBufferUtilization;       // TerrainTileCount / MAX_WORLDGEN_TERRAIN_TILES * 100
    float FlowerBufferUtilization;        // FlowerCount / MAX_WORLDGEN_FLOWER_INSTANCES * 100
    float FlowerSparseBufferUtilization;  // FlowerSparseCount / MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES * 100

    // Phase 3: Insect & spline stats
    uint32_t BeeCount;
    uint32_t ButterflyCount;
    uint32_t TreeSplineCount;
    uint32_t RockCount;

    // Phase 4: Grass stats
    uint32_t DetailedTileCount;
    uint32_t DenseGrassCount;
    uint32_t SparseGrassCount;
    uint32_t DetailedTileBufferUsed;
    uint32_t DenseGrassBufferUsed;
    uint32_t SparseGrassBufferUsed;
    float    DetailedTileBufferUtilization;
    float    DenseGrassBufferUtilization;
    float    SparseGrassBufferUtilization;
};

#else  // HLSL

// Constant buffer for compute mesh rendering (simple grid mode)
// Used by simple per-geometry compute shaders
cbuffer ComputeMeshCBData : register(b0)
{
    matrix ViewProjection;
    matrix PreviousViewProjection;
    float4 CameraPosition;
    uint   InstanceCount;
    uint   Time;
    float  Padding[2];
}

// NOTE: EICBData is defined separately in ei_common.hlsl
// because it uses a different cbuffer layout and cannot
// coexist with ComputeMeshCBData in the same shader.

// Per-instance data for Cube (Milestone 1.A)
struct CubeInstanceData
{
    float4 Position;    // xyz = position, w = scale
    float4 Color;       // rgb = color, a = reserved
};

// Per-instance data for Flower (Milestone 1.B)
struct FlowerInstanceData
{
    float4 Position;    // xyz = world position of flower patch, w = reserved
};

// Per-instance data for Mushroom (Milestone 1.C)
struct MushroomInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

// Per-instance data for Bee (Milestone 1.D)
struct BeeInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

// Per-instance data for Butterfly (Phase 3)
struct ButterflyInstanceData
{
    float4 Position;    // xyz = world position, w = reserved
};

// Intermediate record for dense grass generation (Phase 4)
struct DetailedTileRecord
{
    int GridPositionX;
    int GridPositionY;
};

// Per-instance data for Dense Grass (Phase 4, < 80m)
struct DenseGrassInstanceData
{
    float3 Position;
    float  Height;
    uint   BladeOffset;
    uint   Pad[3];
};

// Per-instance data for Sparse Grass (Phase 4, 80-250m)
struct SparseGrassInstanceData
{
    int GridPositionX;
    int GridPositionY;
};

// D3D12_DISPATCH_ARGUMENTS for compute ExecuteIndirect
struct DispatchArguments
{
    uint ThreadGroupCountX;
    uint ThreadGroupCountY;
    uint ThreadGroupCountZ;
};

// Per-instance data for Tree Spline (Phase 5)
struct TreeSplineInstanceData
{
    float2 Position;        // XZ world position of tree base
    uint   TreeType;        // 0 = Oak, 1 = Pine
    uint   SplineIndex;     // 0 = trunk, 1 = branch (oak) / leaves (pine), 2 = leaves (oak)
};

// Per-instance data for Rock (Phase 5)
struct RockInstanceData
{
    float4 Position;        // xyz = world position
};

// Per-instance data for Terrain Tile (Phase 6 - LOD-aware)
// Each tile = one mesh shader thread group
struct TerrainTileInstanceData
{
    int  ChunkGridPositionX;
    int  ChunkGridPositionY;
    int  TileIndexX;          // 0 ~ (dispatchSize-1), position within chunk
    int  TileIndexY;
    int  LevelOfDetail;
    uint LODTransitionFlags;  // packed bool4: x=(-1,0), y=(0,-1), z=(1,0), w=(0,1)
    uint Padding[2];          // Align to 32 bytes
};

// D3D12_DISPATCH_MESH_ARGUMENTS
struct DispatchMeshArguments
{
    uint ThreadGroupCountX;
    uint ThreadGroupCountY;
    uint ThreadGroupCountZ;
};

#endif  // __cplusplus

// ==========================================
// Vertex Output Structure (HLSL only)
// ==========================================

#ifndef __cplusplus

struct CubeVertexOutput
{
    float4 Position : SV_POSITION;
    float3 WorldPosition : POSITION0;
    float3 Normal : NORMAL0;
    float3 Color : COLOR0;
    float2 MotionVector : TEXCOORD0;
};

// G-Buffer output for deferred rendering
struct CubeGBufferOutput
{
    float4 Color : SV_Target0;      // RGB = albedo, A = reserved
    float4 Normal : SV_Target1;     // RGB = world normal (encoded), A = reserved
    float2 Motion : SV_Target2;     // XY = motion vector
};

#endif  // !__cplusplus
