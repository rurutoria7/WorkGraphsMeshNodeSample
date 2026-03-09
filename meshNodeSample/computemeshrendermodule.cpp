// Compute Mesh Render Module - Implementation
// Milestone 1.A: Cube
// Milestone 1.B: Flower
// Milestone 1.C: Mushroom + Simultaneous Rendering
// Milestone 1.D: Bee
// Phase I.B: World-gen procedural pipeline via ExecuteIndirect

#include "computemeshrendermodule.h"

#include "core/framework.h"
#include "core/scene.h"
#include "core/uimanager.h"
#include "misc/assert.h"

#include "render/buffer.h"
#include "render/device.h"
#include "render/dynamicresourcepool.h"
#include "render/parameterset.h"
#include "render/pipelinedesc.h"
#include "render/pipelineobject.h"
#include "render/profiler.h"
#include "render/rasterview.h"
#include "render/rootsignature.h"
#include "render/rootsignaturedesc.h"
#include "render/texture.h"

#include "misc/log.h"

#include "render/dx12/buffer_dx12.h"
#include "render/dx12/commandlist_dx12.h"
#include "render/dx12/device_dx12.h"
#include "render/dx12/gpuresource_dx12.h"
#include "render/dx12/rootsignature_dx12.h"

#include "shadercompiler.h"

#include "shaders/shadingcommon.h"

#include <cmath>
#include <algorithm>

using namespace cauldron;

// World grid constants (must match ei_common.hlsl / common.hlsl)
static const float s_GrassSpacing     = 0.25f;
static const float s_DetailedTileSize = 16.0f * s_GrassSpacing;   // 4.0
static const float s_TileSize         = 8.0f * s_DetailedTileSize; // 32.0
static const float s_ChunkSize        = 8.0f * s_TileSize;        // 256.0
static const uint32_t s_TilesPerChunk = 8;
static const float s_WorldGridMaxDistance = 2000.f;

ComputeMeshRenderModule::ComputeMeshRenderModule()
    : RenderModule(L"ComputeMeshRenderModule")
{
}

ComputeMeshRenderModule::~ComputeMeshRenderModule()
{
    CleanupPipeline(m_CubePipeline);
    CleanupPipeline(m_FlowerPipeline);
    CleanupPipeline(m_MushroomPipeline);
    CleanupPipeline(m_BeePipeline);
    CleanupWorldGenPipeline();
}

void ComputeMeshRenderModule::CleanupPipeline(GeometryPipeline& p)
{
    if (p.pMeshPipelineState) p.pMeshPipelineState->Release();
    if (p.pCommandSignature)  p.pCommandSignature->Release();
    if (p.pMeshParameterSet)  delete p.pMeshParameterSet;
    if (p.pMeshRootSignature) delete p.pMeshRootSignature;
    if (p.pGenerateInstancesPipeline) delete p.pGenerateInstancesPipeline;
    if (p.pGenerateArgsPipeline) delete p.pGenerateArgsPipeline;
    if (p.pComputeParameterSet) delete p.pComputeParameterSet;
    if (p.pComputeRootSignature) delete p.pComputeRootSignature;
    if (p.pInstanceDataBuffer) delete p.pInstanceDataBuffer;
    if (p.pIndirectArgsBuffer) delete p.pIndirectArgsBuffer;
    p = {};
}

void ComputeMeshRenderModule::CleanupWorldGenPipeline()
{
    if (m_pWorldGenMushroomPSO) m_pWorldGenMushroomPSO->Release();
    if (m_pWorldGenTerrainPSO) m_pWorldGenTerrainPSO->Release();
    if (m_pWorldGenFlowerPSO) m_pWorldGenFlowerPSO->Release();
    if (m_pWorldGenFlowerSparsePSO) m_pWorldGenFlowerSparsePSO->Release();
    if (m_pWorldGenBeePSO) m_pWorldGenBeePSO->Release();
    if (m_pWorldGenButterflyPSO) m_pWorldGenButterflyPSO->Release();
    if (m_pWorldGenDenseGrassPSO) m_pWorldGenDenseGrassPSO->Release();
    if (m_pWorldGenSparseGrassPSO) m_pWorldGenSparseGrassPSO->Release();
    if (m_pWorldGenTreeSplinePSO) m_pWorldGenTreeSplinePSO->Release();
    if (m_pWorldGenRockPSO) m_pWorldGenRockPSO->Release();
    if (m_pComputeCommandSig) m_pComputeCommandSig->Release();
    if (m_pWorldGenCommandSig)  m_pWorldGenCommandSig->Release();
    if (m_pWorldGenMeshParamSet)  delete m_pWorldGenMeshParamSet;
    if (m_pWorldGenMeshRootSig)   delete m_pWorldGenMeshRootSig;
    if (m_pWorldGenTerrainParamSet)  delete m_pWorldGenTerrainParamSet;
    if (m_pWorldGenTerrainRootSig)   delete m_pWorldGenTerrainRootSig;
    if (m_pWorldGenFlowerParamSet)  delete m_pWorldGenFlowerParamSet;
    if (m_pWorldGenFlowerRootSig)   delete m_pWorldGenFlowerRootSig;
    if (m_pWorldGenFlowerSparseParamSet)  delete m_pWorldGenFlowerSparseParamSet;
    if (m_pWorldGenFlowerSparseRootSig)   delete m_pWorldGenFlowerSparseRootSig;
    if (m_pWorldGenBeeParamSet)  delete m_pWorldGenBeeParamSet;
    if (m_pWorldGenBeeRootSig)   delete m_pWorldGenBeeRootSig;
    if (m_pWorldGenButterflyParamSet)  delete m_pWorldGenButterflyParamSet;
    if (m_pWorldGenButterflyRootSig)   delete m_pWorldGenButterflyRootSig;
    if (m_pDenseGrassComputeParamSet)  delete m_pDenseGrassComputeParamSet;
    if (m_pDenseGrassComputeRootSig)   delete m_pDenseGrassComputeRootSig;
    if (m_pGenerateDenseGrassPipeline) delete m_pGenerateDenseGrassPipeline;
    if (m_pFinalizeDetailedTileArgsPipeline) delete m_pFinalizeDetailedTileArgsPipeline;
    if (m_pWorldGenDenseGrassParamSet) delete m_pWorldGenDenseGrassParamSet;
    if (m_pWorldGenDenseGrassRootSig)  delete m_pWorldGenDenseGrassRootSig;
    if (m_pWorldGenSparseGrassParamSet) delete m_pWorldGenSparseGrassParamSet;
    if (m_pWorldGenSparseGrassRootSig)  delete m_pWorldGenSparseGrassRootSig;
    if (m_pWorldGenTreeSplineParamSet) delete m_pWorldGenTreeSplineParamSet;
    if (m_pWorldGenTreeSplineRootSig)  delete m_pWorldGenTreeSplineRootSig;
    if (m_pWorldGenRockParamSet)       delete m_pWorldGenRockParamSet;
    if (m_pWorldGenRockRootSig)        delete m_pWorldGenRockRootSig;
    if (m_pClearCountersPipeline)    delete m_pClearCountersPipeline;
    if (m_pGenerateInstancesPipeline) delete m_pGenerateInstancesPipeline;
    if (m_pFinalizeArgsPipeline)     delete m_pFinalizeArgsPipeline;
    if (m_pWorldGenComputeParamSet) delete m_pWorldGenComputeParamSet;
    if (m_pWorldGenComputeRootSig)  delete m_pWorldGenComputeRootSig;
    if (m_pCounterBuffer)             delete m_pCounterBuffer;
    if (m_pWorldGenMushroomBuffer)    delete m_pWorldGenMushroomBuffer;
    if (m_pWorldGenMushroomArgs)      delete m_pWorldGenMushroomArgs;
    if (m_pWorldGenTerrainBuffer)     delete m_pWorldGenTerrainBuffer;
    if (m_pWorldGenTerrainArgs)       delete m_pWorldGenTerrainArgs;
    if (m_pWorldGenFlowerBuffer)      delete m_pWorldGenFlowerBuffer;
    if (m_pWorldGenFlowerArgs)        delete m_pWorldGenFlowerArgs;
    if (m_pWorldGenFlowerSparseBuffer) delete m_pWorldGenFlowerSparseBuffer;
    if (m_pWorldGenFlowerSparseArgs)   delete m_pWorldGenFlowerSparseArgs;
    if (m_pWorldGenBeeBuffer)          delete m_pWorldGenBeeBuffer;
    if (m_pWorldGenBeeArgs)            delete m_pWorldGenBeeArgs;
    if (m_pWorldGenButterflyBuffer)    delete m_pWorldGenButterflyBuffer;
    if (m_pWorldGenButterflyArgs)      delete m_pWorldGenButterflyArgs;
    if (m_pWorldGenDetailedTileBuffer) delete m_pWorldGenDetailedTileBuffer;
    if (m_pWorldGenDetailedTileArgs)   delete m_pWorldGenDetailedTileArgs;
    if (m_pWorldGenDenseGrassBuffer)   delete m_pWorldGenDenseGrassBuffer;
    if (m_pWorldGenDenseGrassArgs)     delete m_pWorldGenDenseGrassArgs;
    if (m_pWorldGenSparseGrassBuffer)  delete m_pWorldGenSparseGrassBuffer;
    if (m_pWorldGenSparseGrassArgs)    delete m_pWorldGenSparseGrassArgs;
    if (m_pWorldGenTreeSplineBuffer)   delete m_pWorldGenTreeSplineBuffer;
    if (m_pWorldGenTreeSplineArgs)     delete m_pWorldGenTreeSplineArgs;
    if (m_pWorldGenRockBuffer)         delete m_pWorldGenRockBuffer;
    if (m_pWorldGenRockArgs)           delete m_pWorldGenRockArgs;

    // Stats readback buffer cleanup
    if (m_pCounterReadbackBuffer) m_pCounterReadbackBuffer->Release();

    // Shading pipeline cleanup
    if (m_pShadingPipeline)       delete m_pShadingPipeline;
    if (m_pShadingParameterSet)   delete m_pShadingParameterSet;
    if (m_pShadingRootSignature)  delete m_pShadingRootSignature;

    m_pWorldGenMushroomPSO = nullptr;
    m_pWorldGenTerrainPSO = nullptr;
    m_pWorldGenFlowerPSO = nullptr;
    m_pWorldGenFlowerSparsePSO = nullptr;
    m_pWorldGenBeePSO = nullptr;
    m_pWorldGenButterflyPSO = nullptr;
    m_pWorldGenDenseGrassPSO = nullptr;
    m_pWorldGenSparseGrassPSO = nullptr;
    m_pWorldGenTreeSplinePSO = nullptr;
    m_pWorldGenRockPSO = nullptr;
    m_pComputeCommandSig = nullptr;
    m_pWorldGenCommandSig = nullptr;
    m_pWorldGenMeshParamSet = nullptr;
    m_pWorldGenMeshRootSig = nullptr;
    m_pWorldGenTerrainParamSet = nullptr;
    m_pWorldGenTerrainRootSig = nullptr;
    m_pWorldGenFlowerParamSet = nullptr;
    m_pWorldGenFlowerRootSig = nullptr;
    m_pWorldGenFlowerSparseParamSet = nullptr;
    m_pWorldGenFlowerSparseRootSig = nullptr;
    m_pWorldGenBeeParamSet = nullptr;
    m_pWorldGenBeeRootSig = nullptr;
    m_pWorldGenButterflyParamSet = nullptr;
    m_pWorldGenButterflyRootSig = nullptr;
    m_pDenseGrassComputeParamSet = nullptr;
    m_pDenseGrassComputeRootSig = nullptr;
    m_pGenerateDenseGrassPipeline = nullptr;
    m_pFinalizeDetailedTileArgsPipeline = nullptr;
    m_pWorldGenDenseGrassParamSet = nullptr;
    m_pWorldGenDenseGrassRootSig = nullptr;
    m_pWorldGenSparseGrassParamSet = nullptr;
    m_pWorldGenSparseGrassRootSig = nullptr;
    m_pWorldGenTreeSplineParamSet = nullptr;
    m_pWorldGenTreeSplineRootSig = nullptr;
    m_pWorldGenRockParamSet = nullptr;
    m_pWorldGenRockRootSig = nullptr;
    m_pClearCountersPipeline = nullptr;
    m_pGenerateInstancesPipeline = nullptr;
    m_pFinalizeArgsPipeline = nullptr;
    m_pWorldGenComputeParamSet = nullptr;
    m_pWorldGenComputeRootSig = nullptr;
    m_pCounterBuffer = nullptr;
    m_pWorldGenMushroomBuffer = nullptr;
    m_pWorldGenMushroomArgs = nullptr;
    m_pWorldGenTerrainBuffer = nullptr;
    m_pWorldGenTerrainArgs = nullptr;
    m_pWorldGenFlowerBuffer = nullptr;
    m_pWorldGenFlowerArgs = nullptr;
    m_pWorldGenFlowerSparseBuffer = nullptr;
    m_pWorldGenFlowerSparseArgs = nullptr;
    m_pWorldGenBeeBuffer = nullptr;
    m_pWorldGenBeeArgs = nullptr;
    m_pWorldGenButterflyBuffer = nullptr;
    m_pWorldGenButterflyArgs = nullptr;
    m_pWorldGenDetailedTileBuffer = nullptr;
    m_pWorldGenDetailedTileArgs = nullptr;
    m_pWorldGenDenseGrassBuffer = nullptr;
    m_pWorldGenDenseGrassArgs = nullptr;
    m_pWorldGenSparseGrassBuffer = nullptr;
    m_pWorldGenSparseGrassArgs = nullptr;
    m_pWorldGenTreeSplineBuffer = nullptr;
    m_pWorldGenTreeSplineArgs = nullptr;
    m_pWorldGenRockBuffer = nullptr;
    m_pWorldGenRockArgs = nullptr;

    m_pCounterReadbackBuffer = nullptr;

    m_pShadingPipeline = nullptr;
    m_pShadingParameterSet = nullptr;
    m_pShadingRootSignature = nullptr;
}

void ComputeMeshRenderModule::Init(const json& initData)
{
    InitRenderTargets();

    // ==========================================
    // Simple mode pipelines (original milestones)
    // ==========================================

    // Cube (1.A)
    InitGeometryBuffers(m_CubePipeline,
        L"CubeInstanceBuffer", L"CubeIndirectArgs",
        sizeof(CubeInstanceData), COMPUTE_MESH_MAX_INSTANCES);
    InitGeometryComputePipelines(m_CubePipeline,
        L"CubeComputeRootSig",
        L"generate_cube_args_cs.hlsl",
        L"GenerateCubeInstancesCS", L"GenerateIndirectArgsCS",
        L"CubeGenInstances", L"CubeGenArgs");
    InitGeometryMeshPipeline(m_CubePipeline,
        L"CubeMeshRootSig",
        L"cube_ms.hlsl",
        L"CubeMeshShader", L"CubePixelShader",
        D3D12_CULL_MODE_BACK);

    // Flower (1.B)
    InitGeometryBuffers(m_FlowerPipeline,
        L"FlowerInstanceBuffer", L"FlowerIndirectArgs",
        sizeof(FlowerInstanceData), FLOWER_MAX_INSTANCES);
    InitGeometryComputePipelines(m_FlowerPipeline,
        L"FlowerComputeRootSig",
        L"generate_flower_args_cs.hlsl",
        L"GenerateFlowerInstancesCS", L"GenerateFlowerIndirectArgsCS",
        L"FlowerGenInstances", L"FlowerGenArgs");
    InitGeometryMeshPipeline(m_FlowerPipeline,
        L"FlowerMeshRootSig",
        L"flower_ms.hlsl",
        L"FlowerMeshShader", L"FlowerPixelShader",
        D3D12_CULL_MODE_NONE);

    // Mushroom (1.C)
    InitGeometryBuffers(m_MushroomPipeline,
        L"MushroomInstanceBuffer", L"MushroomIndirectArgs",
        sizeof(MushroomInstanceData), MUSHROOM_MAX_INSTANCES);
    InitGeometryComputePipelines(m_MushroomPipeline,
        L"MushroomComputeRootSig",
        L"generate_mushroom_args_cs.hlsl",
        L"GenerateMushroomInstancesCS", L"GenerateMushroomIndirectArgsCS",
        L"MushroomGenInstances", L"MushroomGenArgs");
    InitGeometryMeshPipeline(m_MushroomPipeline,
        L"MushroomMeshRootSig",
        L"mushroom_ms.hlsl",
        L"MushroomMeshShader", L"MushroomPixelShader",
        D3D12_CULL_MODE_NONE);

    // Bee (1.D)
    InitGeometryBuffers(m_BeePipeline,
        L"BeeInstanceBuffer", L"BeeIndirectArgs",
        sizeof(BeeInstanceData), BEE_MAX_INSTANCES);
    InitGeometryComputePipelines(m_BeePipeline,
        L"BeeComputeRootSig",
        L"generate_bee_args_cs.hlsl",
        L"GenerateBeeInstancesCS", L"GenerateBeeIndirectArgsCS",
        L"BeeGenInstances", L"BeeGenArgs");
    InitGeometryMeshPipeline(m_BeePipeline,
        L"BeeMeshRootSig",
        L"bee_ms.hlsl",
        L"BeeMeshShader", L"BeePixelShader",
        D3D12_CULL_MODE_NONE);

    // ==========================================
    // World-gen EI pipeline (Phase I.B)
    // ==========================================
    InitWorldGenPipeline();
    InitShadingPipeline();
    InitStatsReadback();

    // UI
    UISection uiSection = {};
    uiSection.SectionName = "Compute Mesh Renderer";
    uiSection.AddCheckBox("World-Gen Mode", &m_UseWorldGen);
    uiSection.AddCheckBox("Color By LOD", &m_ColorByLOD);
    uiSection.AddCheckBox("Log Pipeline Stats", &m_ShowPipelineStats);
    uiSection.AddCheckBox("Render Cubes", &m_RenderCube);
    uiSection.AddCheckBox("Render Flowers", &m_RenderFlower);
    uiSection.AddCheckBox("Render Mushrooms", &m_RenderMushroom);
    uiSection.AddCheckBox("Render Bees", &m_RenderBee);
    uiSection.AddIntSlider("Instance Count", reinterpret_cast<int32_t*>(&m_InstanceCount), 1, 256);
    GetUIManager()->RegisterUIElements(uiSection);

    // Log buffer allocation info at startup
    Log::Write(LOGLEVEL_INFO, L"[EI Pipeline] Buffer Allocation:");
    Log::Write(LOGLEVEL_INFO, L"  Counter Buffer:     %u bytes", BUFFER_SIZE_COUNTER);
    Log::Write(LOGLEVEL_INFO, L"  Mushroom Buffer:    %.2f KB (%u max instances)",
        BUFFER_SIZE_MUSHROOM_INST / 1024.0f, MAX_WORLDGEN_MUSHROOM_INSTANCES);
    Log::Write(LOGLEVEL_INFO, L"  Terrain Buffer:     %.2f KB (%u max tiles)",
        BUFFER_SIZE_TERRAIN_TILE / 1024.0f, MAX_WORLDGEN_TERRAIN_TILES);
    Log::Write(LOGLEVEL_INFO, L"  Flower Buffer:      %.2f KB (%u max instances)",
        BUFFER_SIZE_FLOWER_INST / 1024.0f, MAX_WORLDGEN_FLOWER_INSTANCES);
    Log::Write(LOGLEVEL_INFO, L"  Flower Sparse:      %.2f KB (%u max instances)",
        BUFFER_SIZE_FLOWER_SPARSE_INST / 1024.0f, MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES);
    Log::Write(LOGLEVEL_INFO, L"  Total Allocated:    %.2f KB", BUFFER_SIZE_TOTAL / 1024.0f);

    SetModuleReady(true);
    Log::Write(LOGLEVEL_INFO, L"ComputeMeshRenderModule initialized (Simple + World-Gen)");
}

// ==========================================
// World-Gen Pipeline Initialization
// ==========================================

void ComputeMeshRenderModule::InitWorldGenPipeline()
{
    // --- GPU Buffers ---

    // Counter buffer (RWByteAddressBuffer): COUNTER_COUNT * 4 bytes
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenCounterBuffer",
            COUNTER_COUNT * sizeof(uint32_t),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pCounterBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Mushroom instance buffer (RWStructuredBuffer<MushroomInstanceData>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenMushroomBuffer",
            sizeof(MushroomInstanceData) * MAX_WORLDGEN_MUSHROOM_INSTANCES,
            sizeof(MushroomInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenMushroomBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Mushroom indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenMushroomArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenMushroomArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Terrain tile instance buffer (RWStructuredBuffer<TerrainTileInstanceData>)
    // Size increased to support LOD-based tile generation:
    // LOD 0 = 64 tiles/chunk, worst case ~256 chunks = 16384 tiles
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenTerrainBuffer",
            sizeof(TerrainTileInstanceData) * MAX_WORLDGEN_TERRAIN_TILES,
            sizeof(TerrainTileInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenTerrainBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Terrain indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenTerrainArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenTerrainArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Flower instance buffer (RWStructuredBuffer<FlowerInstanceData>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenFlowerBuffer",
            sizeof(FlowerInstanceData) * MAX_WORLDGEN_FLOWER_INSTANCES,
            sizeof(FlowerInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenFlowerBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Flower indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenFlowerArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenFlowerArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Flower sparse instance buffer (RWStructuredBuffer<FlowerInstanceData>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenFlowerSparseBuffer",
            sizeof(FlowerInstanceData) * MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES,
            sizeof(FlowerInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenFlowerSparseBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Flower sparse indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenFlowerSparseArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenFlowerSparseArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Bee instance buffer (RWStructuredBuffer<BeeInstanceData>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenBeeBuffer",
            sizeof(BeeInstanceData) * MAX_WORLDGEN_BEE_INSTANCES,
            sizeof(BeeInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenBeeBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Bee indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenBeeArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenBeeArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Butterfly instance buffer (RWStructuredBuffer<ButterflyInstanceData>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenButterflyBuffer",
            sizeof(ButterflyInstanceData) * MAX_WORLDGEN_BUTTERFLY_INSTANCES,
            sizeof(ButterflyInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenButterflyBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Butterfly indirect args buffer (RWStructuredBuffer<DispatchMeshArguments>)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenButterflyArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenButterflyArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // DetailedTile records buffer (Phase 4 - intermediate for dense grass)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenDetailedTileBuffer",
            sizeof(DetailedTileRecord) * MAX_WORLDGEN_DETAILED_TILES,
            sizeof(DetailedTileRecord),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenDetailedTileBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // DetailedTile compute dispatch args
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenDetailedTileArgs",
            sizeof(DispatchArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenDetailedTileArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Dense grass instance buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenDenseGrassBuffer",
            sizeof(DenseGrassInstanceData) * MAX_WORLDGEN_DENSE_GRASS_INSTANCES,
            sizeof(DenseGrassInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenDenseGrassBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Dense grass DispatchMesh args
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenDenseGrassArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenDenseGrassArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Sparse grass instance buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenSparseGrassBuffer",
            sizeof(SparseGrassInstanceData) * MAX_WORLDGEN_SPARSE_GRASS_INSTANCES,
            sizeof(SparseGrassInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenSparseGrassBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Sparse grass DispatchMesh args
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenSparseGrassArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenSparseGrassArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Tree spline instance buffer (Phase 5)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenTreeSplineBuffer",
            sizeof(TreeSplineInstanceData) * MAX_WORLDGEN_TREE_SPLINE_INSTANCES,
            sizeof(TreeSplineInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenTreeSplineBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Tree spline indirect args buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenTreeSplineArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenTreeSplineArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Rock instance buffer (Phase 5)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenRockBuffer",
            sizeof(RockInstanceData) * MAX_WORLDGEN_ROCK_INSTANCES,
            sizeof(RockInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenRockBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Rock indirect args buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorldGenRockArgs",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pWorldGenRockArgs = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // --- Compute Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // u0: UAV (CounterBuffer - RWByteAddressBuffer)
    // u1: UAV (MushroomInstanceBuffer)
    // u2: UAV (MushroomIndirectArgs)
    // u3: UAV (TerrainInstanceBuffer)
    // u4: UAV (TerrainIndirectArgs)
    // u5: UAV (FlowerInstanceBuffer)
    // u6: UAV (FlowerIndirectArgs)
    // u7: UAV (FlowerSparseInstanceBuffer)
    // u8: UAV (FlowerSparseIndirectArgs)
    // u9: UAV (BeeInstanceBuffer)
    // u10: UAV (BeeIndirectArgs)
    // u11: UAV (ButterflyInstanceBuffer)
    // u12: UAV (ButterflyIndirectArgs)
    // u13: UAV (DetailedTileRecords)
    // u14: UAV (DetailedTileArgs)
    // u15: UAV (SparseGrassInstances)
    // u16: UAV (SparseGrassIndirectArgs)
    // u17: UAV (DenseGrassInstances)
    // u18: UAV (DenseGrassIndirectArgs)
    // u19: UAV (TreeSplineInstances)
    // u20: UAV (TreeSplineIndirectArgs)
    // u21: UAV (RockInstances)
    // u22: UAV (RockIndirectArgs)
    {
        RootSignatureDesc rootSigDesc;
        rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);  // b0
        rootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);       // u0
        rootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);       // u1
        rootSigDesc.AddBufferUAVSet(2, ShaderBindStage::Compute, 1);       // u2
        rootSigDesc.AddBufferUAVSet(3, ShaderBindStage::Compute, 1);       // u3
        rootSigDesc.AddBufferUAVSet(4, ShaderBindStage::Compute, 1);       // u4
        rootSigDesc.AddBufferUAVSet(5, ShaderBindStage::Compute, 1);       // u5
        rootSigDesc.AddBufferUAVSet(6, ShaderBindStage::Compute, 1);       // u6
        rootSigDesc.AddBufferUAVSet(7, ShaderBindStage::Compute, 1);       // u7
        rootSigDesc.AddBufferUAVSet(8, ShaderBindStage::Compute, 1);       // u8
        rootSigDesc.AddBufferUAVSet(9, ShaderBindStage::Compute, 1);       // u9
        rootSigDesc.AddBufferUAVSet(10, ShaderBindStage::Compute, 1);      // u10
        rootSigDesc.AddBufferUAVSet(11, ShaderBindStage::Compute, 1);      // u11
        rootSigDesc.AddBufferUAVSet(12, ShaderBindStage::Compute, 1);      // u12
        rootSigDesc.AddBufferUAVSet(13, ShaderBindStage::Compute, 1);      // u13
        rootSigDesc.AddBufferUAVSet(14, ShaderBindStage::Compute, 1);      // u14
        rootSigDesc.AddBufferUAVSet(15, ShaderBindStage::Compute, 1);      // u15
        rootSigDesc.AddBufferUAVSet(16, ShaderBindStage::Compute, 1);      // u16
        rootSigDesc.AddBufferUAVSet(17, ShaderBindStage::Compute, 1);      // u17
        rootSigDesc.AddBufferUAVSet(18, ShaderBindStage::Compute, 1);      // u18
        rootSigDesc.AddBufferUAVSet(19, ShaderBindStage::Compute, 1);      // u19
        rootSigDesc.AddBufferUAVSet(20, ShaderBindStage::Compute, 1);      // u20
        rootSigDesc.AddBufferUAVSet(21, ShaderBindStage::Compute, 1);      // u21
        rootSigDesc.AddBufferUAVSet(22, ShaderBindStage::Compute, 1);      // u22

        m_pWorldGenComputeRootSig = RootSignature::CreateRootSignature(L"WorldGenComputeRootSig", rootSigDesc);

        m_pWorldGenComputeParamSet = ParameterSet::CreateParameterSet(m_pWorldGenComputeRootSig);
        m_pWorldGenComputeParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pCounterBuffer, 0);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenMushroomBuffer, 1);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenMushroomArgs, 2);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenTerrainBuffer, 3);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenTerrainArgs, 4);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenFlowerBuffer, 5);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenFlowerArgs, 6);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenFlowerSparseBuffer, 7);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenFlowerSparseArgs, 8);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenBeeBuffer, 9);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenBeeArgs, 10);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenButterflyBuffer, 11);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenButterflyArgs, 12);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenDetailedTileBuffer, 13);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenDetailedTileArgs, 14);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenSparseGrassBuffer, 15);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenSparseGrassArgs, 16);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenDenseGrassBuffer, 17);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenDenseGrassArgs, 18);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenTreeSplineBuffer, 19);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenTreeSplineArgs, 20);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenRockBuffer, 21);
        m_pWorldGenComputeParamSet->SetBufferUAV(m_pWorldGenRockArgs, 22);
    }

    // --- Compute Pipelines (compiled by Cauldron's built-in shader compiler) ---
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pWorldGenComputeRootSig);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(
            L"ei_clear_counters_cs.hlsl", L"ClearCountersCS", ShaderModel::SM6_6));
        m_pClearCountersPipeline = PipelineObject::CreatePipelineObject(L"EI_ClearCounters", psoDesc);
    }
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pWorldGenComputeRootSig);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(
            L"ei_generate_instances_cs.hlsl", L"GenerateInstancesCS", ShaderModel::SM6_6));
        m_pGenerateInstancesPipeline = PipelineObject::CreatePipelineObject(L"EI_GenerateInstances", psoDesc);
    }
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pWorldGenComputeRootSig);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(
            L"ei_finalize_args_cs.hlsl", L"FinalizeArgsCS", ShaderModel::SM6_6));
        m_pFinalizeArgsPipeline = PipelineObject::CreatePipelineObject(L"EI_FinalizeArgs", psoDesc);
    }
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pWorldGenComputeRootSig);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(
            L"ei_finalize_args_cs.hlsl", L"FinalizeDetailedTileArgsCS", ShaderModel::SM6_6));
        m_pFinalizeDetailedTileArgsPipeline = PipelineObject::CreatePipelineObject(L"EI_FinalizeDetailedTileArgs", psoDesc);
    }

    // --- Mesh Shader Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // t0: SRV (MushroomInstanceBuffer - same resource, viewed as SRV)
    {
        RootSignatureDesc meshRootSigDesc;
        meshRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        meshRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        meshRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenMeshRootSig = RootSignature::CreateRootSignature(L"WorldGenMeshRootSig", meshRootSigDesc);

        m_pWorldGenMeshParamSet = ParameterSet::CreateParameterSet(m_pWorldGenMeshRootSig);
        m_pWorldGenMeshParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenMeshParamSet->SetBufferSRV(m_pWorldGenMushroomBuffer, 0);
    }

    // --- Mesh Shader PSO (compiled with custom ShaderCompiler for ms_6_6) ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"mushroom_worldgen_ms.hlsl", L"ms_6_6", L"MushroomWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile mushroom world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"mushroom_worldgen_ms.hlsl", L"ps_6_6", L"MushroomWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile mushroom world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenMeshRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        // G-Buffer output: 3 render targets (BaseColor, Normal, Motion)
        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());  // BaseColor
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;              // Normal
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;                    // Motion

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenMushroomPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();

        // Command signature for ExecuteIndirect (DispatchMesh)
        D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

        D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
        sigDesc.ByteStride = sizeof(DispatchMeshArguments);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;
        sigDesc.NodeMask = 0;

        hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&m_pWorldGenCommandSig));
        CauldronThrowOnFail(hr);

        d3dDevice->Release();
    }

    // --- Terrain Mesh Shader Root Signature & PSO ---
    // b0: CBV (EICBData)
    // t0: SRV (TerrainInstanceBuffer)
    {
        RootSignatureDesc terrainRootSigDesc;
        terrainRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        terrainRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        terrainRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenTerrainRootSig = RootSignature::CreateRootSignature(L"WorldGenTerrainRootSig", terrainRootSigDesc);

        m_pWorldGenTerrainParamSet = ParameterSet::CreateParameterSet(m_pWorldGenTerrainRootSig);
        m_pWorldGenTerrainParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenTerrainParamSet->SetBufferSRV(m_pWorldGenTerrainBuffer, 0);
    }

    // --- Terrain Mesh Shader PSO ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"terrain_worldgen_ms.hlsl", L"ms_6_6", L"TerrainWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile terrain world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"terrain_worldgen_ms.hlsl", L"ps_6_6", L"TerrainWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile terrain world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenTerrainRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        // G-Buffer output: 3 render targets (BaseColor, Normal, Motion)
        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());  // BaseColor
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;              // Normal
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;                    // Motion

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenTerrainPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Flower Mesh Shader Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // t0: SRV (FlowerInstanceBuffer)
    {
        RootSignatureDesc flowerRootSigDesc;
        flowerRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        flowerRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        flowerRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenFlowerRootSig = RootSignature::CreateRootSignature(L"WorldGenFlowerRootSig", flowerRootSigDesc);

        m_pWorldGenFlowerParamSet = ParameterSet::CreateParameterSet(m_pWorldGenFlowerRootSig);
        m_pWorldGenFlowerParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenFlowerParamSet->SetBufferSRV(m_pWorldGenFlowerBuffer, 0);
    }

    // --- Flower Mesh Shader PSO ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"flower_worldgen_ms.hlsl", L"ms_6_6", L"FlowerWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile flower world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"flower_worldgen_ms.hlsl", L"ps_6_6", L"FlowerWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile flower world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenFlowerRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Flowers need no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        // G-Buffer output: 3 render targets (BaseColor, Normal, Motion)
        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());  // BaseColor
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;              // Normal
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;                    // Motion

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenFlowerPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Flower Sparse Mesh Shader Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // t0: SRV (FlowerSparseInstanceBuffer)
    {
        RootSignatureDesc flowerSparseRootSigDesc;
        flowerSparseRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        flowerSparseRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        flowerSparseRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenFlowerSparseRootSig = RootSignature::CreateRootSignature(L"WorldGenFlowerSparseRootSig", flowerSparseRootSigDesc);

        m_pWorldGenFlowerSparseParamSet = ParameterSet::CreateParameterSet(m_pWorldGenFlowerSparseRootSig);
        m_pWorldGenFlowerSparseParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenFlowerSparseParamSet->SetBufferSRV(m_pWorldGenFlowerSparseBuffer, 0);
    }

    // --- Flower Sparse Mesh Shader PSO ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"flower_sparse_worldgen_ms.hlsl", L"ms_6_6", L"FlowerSparseWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile flower sparse world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"flower_sparse_worldgen_ms.hlsl", L"ps_6_6", L"FlowerSparseWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile flower sparse world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenFlowerSparseRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Billboards need no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        // G-Buffer output: 3 render targets (BaseColor, Normal, Motion)
        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());  // BaseColor
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;              // Normal
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;                    // Motion

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenFlowerSparsePSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Bee Mesh Shader Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // t0: SRV (BeeInstanceBuffer)
    {
        RootSignatureDesc beeRootSigDesc;
        beeRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        beeRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        beeRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenBeeRootSig = RootSignature::CreateRootSignature(L"WorldGenBeeRootSig", beeRootSigDesc);

        m_pWorldGenBeeParamSet = ParameterSet::CreateParameterSet(m_pWorldGenBeeRootSig);
        m_pWorldGenBeeParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenBeeParamSet->SetBufferSRV(m_pWorldGenBeeBuffer, 0);
    }

    // --- Bee Mesh Shader PSO ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"bee_worldgen_ms.hlsl", L"ms_6_6", L"BeeWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile bee world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"bee_worldgen_ms.hlsl", L"ps_6_6", L"BeeWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile bee world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenBeeRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenBeePSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Butterfly Mesh Shader Root Signature & Parameter Set ---
    // b0: CBV (EICBData)
    // t0: SRV (ButterflyInstanceBuffer)
    {
        RootSignatureDesc butterflyRootSigDesc;
        butterflyRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        butterflyRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        butterflyRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenButterflyRootSig = RootSignature::CreateRootSignature(L"WorldGenButterflyRootSig", butterflyRootSigDesc);

        m_pWorldGenButterflyParamSet = ParameterSet::CreateParameterSet(m_pWorldGenButterflyRootSig);
        m_pWorldGenButterflyParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenButterflyParamSet->SetBufferSRV(m_pWorldGenButterflyBuffer, 0);
    }

    // --- Butterfly Mesh Shader PSO ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"butterfly_worldgen_ms.hlsl", L"ms_6_6", L"ButterflyWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile butterfly world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"butterfly_worldgen_ms.hlsl", L"ps_6_6", L"ButterflyWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile butterfly world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenButterflyRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenButterflyPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Dense Grass Compute Root Signature & Pipeline ---
    // Separate root sig for GenerateDenseGrassCS (dispatched via compute ExecuteIndirect)
    // b0: CBV (EICBData)
    // t0: SRV (DetailedTileRecords - read input)
    // u0: UAV (CounterBuffer)
    // u1: UAV (DenseGrassOutput)
    {
        RootSignatureDesc denseGrassComputeRootSigDesc;
        denseGrassComputeRootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);  // b0
        denseGrassComputeRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::Compute, 1);        // t0
        denseGrassComputeRootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);        // u0
        denseGrassComputeRootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);        // u1

        m_pDenseGrassComputeRootSig = RootSignature::CreateRootSignature(L"DenseGrassComputeRootSig", denseGrassComputeRootSigDesc);

        m_pDenseGrassComputeParamSet = ParameterSet::CreateParameterSet(m_pDenseGrassComputeRootSig);
        m_pDenseGrassComputeParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pDenseGrassComputeParamSet->SetBufferSRV(m_pWorldGenDetailedTileBuffer, 0);  // t0: DetailedTile input
        m_pDenseGrassComputeParamSet->SetBufferUAV(m_pCounterBuffer, 0);                // u0: Counter
        m_pDenseGrassComputeParamSet->SetBufferUAV(m_pWorldGenDenseGrassBuffer, 1);     // u1: DenseGrass output
    }
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pDenseGrassComputeRootSig);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(
            L"ei_generate_dense_grass_cs.hlsl", L"GenerateDenseGrassCS", ShaderModel::SM6_6));
        m_pGenerateDenseGrassPipeline = PipelineObject::CreatePipelineObject(L"EI_GenerateDenseGrass", psoDesc);
    }

    // --- Compute Command Signature for ExecuteIndirect (D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH) ---
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;

        D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
        sigDesc.ByteStride = sizeof(DispatchArguments);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;
        sigDesc.NodeMask = 0;

        HRESULT hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&m_pComputeCommandSig));
        CauldronThrowOnFail(hr);

        d3dDevice->Release();
    }

    // --- Dense Grass Mesh Shader Root Signature & PSO ---
    // b0: CBV (EICBData)
    // t0: SRV (DenseGrassInstanceBuffer)
    // t1: SRV (CounterBuffer - for bounds checking with 2D dispatch)
    {
        RootSignatureDesc denseGrassRootSigDesc;
        denseGrassRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        denseGrassRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 2);        // t0, t1
        denseGrassRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenDenseGrassRootSig = RootSignature::CreateRootSignature(L"WorldGenDenseGrassRootSig", denseGrassRootSigDesc);

        m_pWorldGenDenseGrassParamSet = ParameterSet::CreateParameterSet(m_pWorldGenDenseGrassRootSig);
        m_pWorldGenDenseGrassParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenDenseGrassParamSet->SetBufferSRV(m_pWorldGenDenseGrassBuffer, 0);  // t0
        m_pWorldGenDenseGrassParamSet->SetBufferSRV(m_pCounterBuffer, 1);             // t1
    }
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"dense_grass_worldgen_ms.hlsl", L"ms_6_6", L"DenseGrassWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile dense grass world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"dense_grass_worldgen_ms.hlsl", L"ps_6_6", L"DenseGrassWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile dense grass world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenDenseGrassRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Grass blades need no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenDenseGrassPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Sparse Grass Mesh Shader Root Signature & PSO ---
    // b0: CBV (EICBData)
    // t0: SRV (SparseGrassInstanceBuffer)
    {
        RootSignatureDesc sparseGrassRootSigDesc;
        sparseGrassRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        sparseGrassRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        sparseGrassRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenSparseGrassRootSig = RootSignature::CreateRootSignature(L"WorldGenSparseGrassRootSig", sparseGrassRootSigDesc);

        m_pWorldGenSparseGrassParamSet = ParameterSet::CreateParameterSet(m_pWorldGenSparseGrassRootSig);
        m_pWorldGenSparseGrassParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenSparseGrassParamSet->SetBufferSRV(m_pWorldGenSparseGrassBuffer, 0);
    }
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* msBlob = compiler.CompileShader(
            L"sparse_grass_worldgen_ms.hlsl", L"ms_6_6", L"SparseGrassWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile sparse grass world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"sparse_grass_worldgen_ms.hlsl", L"ps_6_6", L"SparseGrassWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile sparse grass world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenSparseGrassRootSig->GetImpl()->DX12RootSignature();
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Billboard grass needs no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenSparseGrassPSO));
        CauldronThrowOnFail(hr);

        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Tree Spline AS + MS Root Signature & PSO (Phase 5) ---
    // b0: CBV (EICBData)
    // t0: SRV (TreeSplineInstanceBuffer)
    // t1: SRV (CounterBuffer - for AS to read total spline count)
    {
        RootSignatureDesc treeSplineRootSigDesc;
        treeSplineRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        treeSplineRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        treeSplineRootSigDesc.AddBufferSRVSet(1, ShaderBindStage::VertexAndPixel, 1);        // t1
        treeSplineRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenTreeSplineRootSig = RootSignature::CreateRootSignature(L"WorldGenTreeSplineRootSig", treeSplineRootSigDesc);

        m_pWorldGenTreeSplineParamSet = ParameterSet::CreateParameterSet(m_pWorldGenTreeSplineRootSig);
        m_pWorldGenTreeSplineParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenTreeSplineParamSet->SetBufferSRV(m_pWorldGenTreeSplineBuffer, 0);
        m_pWorldGenTreeSplineParamSet->SetBufferSRV(m_pCounterBuffer, 1);
    }
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* asBlob = compiler.CompileShader(
            L"tree_worldgen_ms.hlsl", L"as_6_6", L"TreeWorldGenAS");
        CauldronAssert(ASSERT_CRITICAL, asBlob != nullptr, L"Failed to compile tree world-gen amplification shader");

        IDxcBlob* msBlob = compiler.CompileShader(
            L"tree_worldgen_ms.hlsl", L"ms_6_6", L"TreeWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile tree world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"tree_worldgen_ms.hlsl", L"ps_6_6", L"TreeWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile tree world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenTreeSplineRootSig->GetImpl()->DX12RootSignature();
        psoDesc.AS = CD3DX12_SHADER_BYTECODE(asBlob->GetBufferPointer(), asBlob->GetBufferSize());
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Splines need no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenTreeSplinePSO));
        CauldronThrowOnFail(hr);

        asBlob->Release();
        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    // --- Rock AS + MS Root Signature & PSO (Phase 5) ---
    // b0: CBV (EICBData)
    // t0: SRV (RockInstanceBuffer)
    // t1: SRV (CounterBuffer - for AS to read total rock count)
    {
        RootSignatureDesc rockRootSigDesc;
        rockRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // b0
        rockRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // t0
        rockRootSigDesc.AddBufferSRVSet(1, ShaderBindStage::VertexAndPixel, 1);        // t1
        rockRootSigDesc.m_PipelineType = PipelineType::Graphics;

        m_pWorldGenRockRootSig = RootSignature::CreateRootSignature(L"WorldGenRockRootSig", rockRootSigDesc);

        m_pWorldGenRockParamSet = ParameterSet::CreateParameterSet(m_pWorldGenRockRootSig);
        m_pWorldGenRockParamSet->SetRootConstantBufferResource(
            GetDynamicBufferPool()->GetResource(), sizeof(EICBData), 0);
        m_pWorldGenRockParamSet->SetBufferSRV(m_pWorldGenRockBuffer, 0);
        m_pWorldGenRockParamSet->SetBufferSRV(m_pCounterBuffer, 1);
    }
    {
        ID3D12Device2* d3dDevice = nullptr;
        GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

        ShaderCompiler compiler;

        IDxcBlob* asBlob = compiler.CompileShader(
            L"rock_worldgen_ms.hlsl", L"as_6_6", L"RockWorldGenAS");
        CauldronAssert(ASSERT_CRITICAL, asBlob != nullptr, L"Failed to compile rock world-gen amplification shader");

        IDxcBlob* msBlob = compiler.CompileShader(
            L"rock_worldgen_ms.hlsl", L"ms_6_6", L"RockWorldGenMS");
        CauldronAssert(ASSERT_CRITICAL, msBlob != nullptr, L"Failed to compile rock world-gen mesh shader");

        IDxcBlob* psBlob = compiler.CompileShader(
            L"rock_worldgen_ms.hlsl", L"ps_6_6", L"RockWorldGenPS");
        CauldronAssert(ASSERT_CRITICAL, psBlob != nullptr, L"Failed to compile rock world-gen pixel shader");

        D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_pWorldGenRockRootSig->GetImpl()->DX12RootSignature();
        psoDesc.AS = CD3DX12_SHADER_BYTECODE(asBlob->GetBufferPointer(), asBlob->GetBufferSize());
        psoDesc.MS = CD3DX12_SHADER_BYTECODE(msBlob->GetBufferPointer(), msBlob->GetBufferSize());
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob->GetBufferPointer(), psBlob->GetBufferSize());

        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Splines need no culling

        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

        psoDesc.NumRenderTargets = 3;
        psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());
        psoDesc.RTVFormats[1] = DXGI_FORMAT_R16G16B16A16_FLOAT;
        psoDesc.RTVFormats[2] = DXGI_FORMAT_R16G16_FLOAT;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
        D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
        streamDesc.SizeInBytes = sizeof(psoStream);
        streamDesc.pPipelineStateSubobjectStream = &psoStream;

        HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pWorldGenRockPSO));
        CauldronThrowOnFail(hr);

        asBlob->Release();
        msBlob->Release();
        psBlob->Release();
        d3dDevice->Release();
    }

    Log::Write(LOGLEVEL_INFO, L"World-Gen EI pipeline initialized (Mushroom + Terrain + Flower + Bee + Butterfly + Grass + Tree + Rock)");
}

// ==========================================
// CPU-side Frustum / Chunk Grid Calculation
// ==========================================
// Ported from World node in world.hlsl

void ComputeMeshRenderModule::ComputeChunkGrid(
    const CameraComponent* cam,
    int32_t& outOffsetX, int32_t& outOffsetY,
    uint32_t& outSizeX, uint32_t& outSizeY)
{
    // Get camera position and inverse view-projection matrix
    Mat4 vp = cam->GetProjection() * cam->GetView();
    Mat4 invVP = InverseMatrix(vp);
    Vec4 camPos4 = cam->GetCameraTranslation();
    float camX = camPos4.getX();
    float camZ = camPos4.getZ();

    // Start AABB with camera position
    float minX = camX, maxX = camX;
    float minZ = camZ, maxZ = camZ;

    // Compute far plane corners and expand AABB
    auto expandWithCorner = [&](float clipX, float clipY) {
        // Compute world-space position of frustum corner on far plane
        Vec4 clipPos(clipX, clipY, 1.0f, 1.0f);
        Vec4 worldPos4 = invVP * clipPos;
        float w = worldPos4.getW();
        if (std::abs(w) < 1e-6f) return;
        float wx = worldPos4.getX() / w;
        float wz = worldPos4.getZ() / w;

        // Limit view vector to max terrain distance
        float dx = wx - camX;
        float dz = wz - camZ;
        float dist = std::sqrt(dx * dx + dz * dz);
        float scale = std::min(s_WorldGridMaxDistance / std::max(dist, 0.001f), 1.0f);

        float finalX = camX + dx * scale;
        float finalZ = camZ + dz * scale;

        minX = std::min(minX, finalX);
        maxX = std::max(maxX, finalX);
        minZ = std::min(minZ, finalZ);
        maxZ = std::max(maxZ, finalZ);
    };

    expandWithCorner(-1.0f, -1.0f);
    expandWithCorner(-1.0f, +1.0f);
    expandWithCorner(+1.0f, -1.0f);
    expandWithCorner(+1.0f, +1.0f);

    // Convert to chunk grid coordinates
    int32_t minChunkX = static_cast<int32_t>(std::floor(minX / s_ChunkSize));
    int32_t minChunkZ = static_cast<int32_t>(std::floor(minZ / s_ChunkSize));
    int32_t maxChunkX = static_cast<int32_t>(std::ceil(maxX / s_ChunkSize));
    int32_t maxChunkZ = static_cast<int32_t>(std::ceil(maxZ / s_ChunkSize));

    // Clamp grid size (same as world.hlsl: max 32x32 chunks)
    uint32_t sizeX = static_cast<uint32_t>(std::max(0, std::min(maxChunkX - minChunkX, 32)));
    uint32_t sizeZ = static_cast<uint32_t>(std::max(0, std::min(maxChunkZ - minChunkZ, 32)));

    outOffsetX = minChunkX;
    outOffsetY = minChunkZ;
    outSizeX = sizeX;
    outSizeY = sizeZ;
}

// ==========================================
// Execute
// ==========================================

void ComputeMeshRenderModule::Execute(double deltaTime, cauldron::CommandList* pCmdList)
{
    m_PreviousTime = m_Time;
    m_Time += static_cast<uint32_t>(deltaTime * 1000.0);

    const auto  upscaleState = GetFramework()->GetUpscalingState();
    const auto& resInfo      = GetFramework()->GetResolutionInfo();

    uint32_t width, height;
    if (upscaleState == UpscalerState::None || upscaleState == UpscalerState::PostUpscale)
    {
        width  = resInfo.DisplayWidth;
        height = resInfo.DisplayHeight;
    }
    else
    {
        width  = resInfo.RenderWidth;
        height = resInfo.RenderHeight;
    }

    if (m_UseWorldGen)
    {
        // World-gen mode: terrain-aware procedural generation
        ExecuteWorldGen(deltaTime, pCmdList, width, height);
        ExecuteShading(pCmdList, width, height);
        return;
    }

    // Simple mode: grid-based instance placement
    bool firstPass = true;

    if (m_RenderCube)
    {
        ExecuteGeometryPass(m_CubePipeline, pCmdList,
            L"Gen Cube Instances", L"Gen Cube Args", L"Render Cubes",
            firstPass, width, height);
        firstPass = false;
    }

    if (m_RenderFlower)
    {
        ExecuteGeometryPass(m_FlowerPipeline, pCmdList,
            L"Gen Flower Instances", L"Gen Flower Args", L"Render Flowers",
            firstPass, width, height);
        firstPass = false;
    }

    if (m_RenderMushroom)
    {
        ExecuteGeometryPass(m_MushroomPipeline, pCmdList,
            L"Gen Mushroom Instances", L"Gen Mushroom Args", L"Render Mushrooms",
            firstPass, width, height);
        firstPass = false;
    }

    if (m_RenderBee)
    {
        ExecuteGeometryPass(m_BeePipeline, pCmdList,
            L"Gen Bee Instances", L"Gen Bee Args", L"Render Bees",
            firstPass, width, height);
        firstPass = false;
    }

    // If nothing was rendered, still clear the screen
    if (firstPass)
    {
        std::vector<Barrier> barriers;
        barriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::RenderTargetResource));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        float clearColor[4] = {0.2f, 0.3f, 0.4f, 1.0f};
        ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);

        for (auto& barrier : barriers)
            std::swap(barrier.DestState, barrier.SourceState);
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());
    }
}

// ==========================================
// World-Gen Execution
// ==========================================

void ComputeMeshRenderModule::ExecuteWorldGen(
    double deltaTime,
    cauldron::CommandList* pCmdList,
    uint32_t width,
    uint32_t height)
{
    GPUScopedProfileCapture worldGenMarker(pCmdList, L"World-Gen EI");

    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // --- Fill EICBData ---
    EICBData cbData = {};
    cbData.ViewProjection         = currentCamera->GetProjection() * currentCamera->GetView();
    cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
    cbData.InverseViewProjection  = InverseMatrix(cbData.ViewProjection);
    cbData.CameraPosition         = currentCamera->GetCameraTranslation();
    cbData.PreviousCameraPosition = InverseMatrix(currentCamera->GetPreviousView()).getCol3();
    cbData.ShaderTime             = m_Time;
    cbData.PreviousShaderTime     = m_PreviousTime;
    cbData.WindStrength           = m_WindStrength;
    cbData.WindDirection          = DEG_TO_RAD(m_WindDirection);

    // CPU-side chunk grid calculation
    int32_t chunkOffsetX, chunkOffsetY;
    uint32_t chunkSizeX, chunkSizeY;
    ComputeChunkGrid(currentCamera, chunkOffsetX, chunkOffsetY, chunkSizeX, chunkSizeY);

    cbData.ChunkGridOffsetX = chunkOffsetX;
    cbData.ChunkGridOffsetY = chunkOffsetY;
    cbData.ChunkGridSizeX   = chunkSizeX;
    cbData.ChunkGridSizeY   = chunkSizeY;
    cbData.ColorByLOD       = m_ColorByLOD ? 1 : 0;

    // Compute total number of tiles to dispatch
    uint32_t numTilesX = chunkSizeX * s_TilesPerChunk;
    uint32_t numTilesY = chunkSizeY * s_TilesPerChunk;

    // Upload CB data
    BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);

    // --- Pass 0: Clear Counters ---
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Clear Counters");

        m_pWorldGenComputeParamSet->UpdateRootConstantBuffer(&cbInfo, 0);
        m_pWorldGenComputeParamSet->Bind(pCmdList, m_pClearCountersPipeline);
        SetPipelineState(pCmdList, m_pClearCountersPipeline);

        Dispatch(pCmdList, 1, 1, 1);
    }

    // UAV Barriers after clear
    {
        Barrier uavBarriers[] = {
            Barrier::UAV(m_pCounterBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenMushroomBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenMushroomArgs->GetResource()),
            Barrier::UAV(m_pWorldGenTerrainBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenTerrainArgs->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerArgs->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerSparseBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerSparseArgs->GetResource()),
            Barrier::UAV(m_pWorldGenBeeBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenBeeArgs->GetResource()),
            Barrier::UAV(m_pWorldGenButterflyBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenButterflyArgs->GetResource()),
            Barrier::UAV(m_pWorldGenDetailedTileBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenDetailedTileArgs->GetResource()),
            Barrier::UAV(m_pWorldGenDenseGrassBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenDenseGrassArgs->GetResource()),
            Barrier::UAV(m_pWorldGenSparseGrassBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenSparseGrassArgs->GetResource()),
            Barrier::UAV(m_pWorldGenTreeSplineBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenTreeSplineArgs->GetResource()),
            Barrier::UAV(m_pWorldGenRockBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenRockArgs->GetResource()),
        };
        ResourceBarrier(pCmdList, _countof(uavBarriers), uavBarriers);
    }

    // --- Pass 1: Generate Instances ---
    if (numTilesX > 0 && numTilesY > 0)
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Generate Instances");

        m_pWorldGenComputeParamSet->Bind(pCmdList, m_pGenerateInstancesPipeline);
        SetPipelineState(pCmdList, m_pGenerateInstancesPipeline);

        Dispatch(pCmdList, numTilesX, numTilesY, 1);
    }

    // UAV Barriers after generate
    {
        Barrier uavBarriers[] = {
            Barrier::UAV(m_pCounterBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenMushroomBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenTerrainBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerSparseBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenBeeBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenButterflyBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenDetailedTileBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenSparseGrassBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenTreeSplineBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenRockBuffer->GetResource()),
        };
        ResourceBarrier(pCmdList, _countof(uavBarriers), uavBarriers);
    }

    // --- Pass 1a: Finalize DetailedTile compute dispatch args ---
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Finalize DetailedTile Args");

        m_pWorldGenComputeParamSet->Bind(pCmdList, m_pFinalizeDetailedTileArgsPipeline);
        SetPipelineState(pCmdList, m_pFinalizeDetailedTileArgsPipeline);

        Dispatch(pCmdList, 1, 1, 1);
    }

    // UAV Barrier on DetailedTileArgs + transitions for compute dispatch
    // DetailedTileArgs: UAV → IndirectArgument (for ExecuteIndirect)
    // DetailedTileBuffer: UAV → NonPixelShaderResource (read as SRV t0 by GenerateDenseGrassCS)
    {
        Barrier uavBarrier = Barrier::UAV(m_pWorldGenDetailedTileArgs->GetResource());
        ResourceBarrier(pCmdList, 1, &uavBarrier);

        Barrier transitions[] = {
            Barrier::Transition(
                m_pWorldGenDetailedTileArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenDetailedTileBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
        };
        ResourceBarrier(pCmdList, _countof(transitions), transitions);
    }

    // --- Pass 1b: Generate Dense Grass (compute ExecuteIndirect) ---
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Generate Dense Grass");

        // Allocate CB for dense grass compute (same data)
        BufferAddressInfo denseGrassCbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pDenseGrassComputeParamSet->UpdateRootConstantBuffer(&denseGrassCbInfo, 0);
        m_pDenseGrassComputeParamSet->Bind(pCmdList, m_pGenerateDenseGrassPipeline);
        SetPipelineState(pCmdList, m_pGenerateDenseGrassPipeline);

        // ExecuteIndirect using compute command signature
        ID3D12GraphicsCommandList* cmdList = pCmdList->GetImpl()->DX12CmdList();
        ID3D12Resource* detailedTileArgsResource = const_cast<ID3D12Resource*>(
            m_pWorldGenDetailedTileArgs->GetResource()->GetImpl()->DX12Resource());
        cmdList->ExecuteIndirect(m_pComputeCommandSig, 1, detailedTileArgsResource, 0, nullptr, 0);
    }

    // UAV Barriers after dense grass generation + transition buffers back to UAV
    {
        Barrier uavBarriers[] = {
            Barrier::UAV(m_pCounterBuffer->GetResource()),
            Barrier::UAV(m_pWorldGenDenseGrassBuffer->GetResource()),
        };
        ResourceBarrier(pCmdList, _countof(uavBarriers), uavBarriers);

        Barrier transitions[] = {
            Barrier::Transition(
                m_pWorldGenDetailedTileArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenDetailedTileBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
        };
        ResourceBarrier(pCmdList, _countof(transitions), transitions);
    }

    // --- Pass 2: Finalize Args ---
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Finalize Args");

        m_pWorldGenComputeParamSet->Bind(pCmdList, m_pFinalizeArgsPipeline);
        SetPipelineState(pCmdList, m_pFinalizeArgsPipeline);

        Dispatch(pCmdList, 1, 1, 1);
    }

    // Copy counter buffer to readback buffer for statistics (async)
    if (m_pCounterReadbackBuffer && m_ShowPipelineStats)
    {
        // Transition counter buffer to copy source
        Barrier copyBarrier = Barrier::Transition(
            m_pCounterBuffer->GetResource(),
            ResourceState::UnorderedAccess,
            ResourceState::CopySource);
        ResourceBarrier(pCmdList, 1, &copyBarrier);

        // Copy to readback buffer
        const uint32_t readbackOffset = m_CurrentReadbackFrame * COUNTER_COUNT * sizeof(uint32_t);
        ID3D12GraphicsCommandList* cmdList = pCmdList->GetImpl()->DX12CmdList();
        cmdList->CopyBufferRegion(
            m_pCounterReadbackBuffer,
            readbackOffset,
            const_cast<ID3D12Resource*>(m_pCounterBuffer->GetResource()->GetImpl()->DX12Resource()),
            0,
            COUNTER_COUNT * sizeof(uint32_t));

        // Transition back to UAV
        copyBarrier = Barrier::Transition(
            m_pCounterBuffer->GetResource(),
            ResourceState::CopySource,
            ResourceState::UnorderedAccess);
        ResourceBarrier(pCmdList, 1, &copyBarrier);

        // Advance readback frame index
        m_CurrentReadbackFrame = (m_CurrentReadbackFrame + 1) % s_NumReadbackFrames;
    }

    // UAV Barrier on indirect args + transition to IndirectArgument
    {
        Barrier uavBarriers[] = {
            Barrier::UAV(m_pWorldGenMushroomArgs->GetResource()),
            Barrier::UAV(m_pWorldGenTerrainArgs->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerArgs->GetResource()),
            Barrier::UAV(m_pWorldGenFlowerSparseArgs->GetResource()),
            Barrier::UAV(m_pWorldGenBeeArgs->GetResource()),
            Barrier::UAV(m_pWorldGenButterflyArgs->GetResource()),
            Barrier::UAV(m_pWorldGenDenseGrassArgs->GetResource()),
            Barrier::UAV(m_pWorldGenSparseGrassArgs->GetResource()),
            Barrier::UAV(m_pWorldGenTreeSplineArgs->GetResource()),
            Barrier::UAV(m_pWorldGenRockArgs->GetResource()),
        };
        ResourceBarrier(pCmdList, _countof(uavBarriers), uavBarriers);

        Barrier argsTransitions[] = {
            Barrier::Transition(
                m_pWorldGenMushroomArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenTerrainArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenFlowerArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenFlowerSparseArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenBeeArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenButterflyArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenDenseGrassArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenSparseGrassArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenTreeSplineArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
            Barrier::Transition(
                m_pWorldGenRockArgs->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::IndirectArgument),
        };
        ResourceBarrier(pCmdList, _countof(argsTransitions), argsTransitions);
    }

    // Transition instance buffers + counter buffer: UAV → NonPixelShaderResource for mesh shader SRV reads
    // Counter buffer is needed by dense grass mesh shader for 2D dispatch bounds checking
    {
        Barrier instanceTransitions[] = {
            Barrier::Transition(
                m_pWorldGenMushroomBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenTerrainBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenFlowerBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenFlowerSparseBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenBeeBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenButterflyBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenDenseGrassBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenSparseGrassBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenTreeSplineBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pWorldGenRockBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
            Barrier::Transition(
                m_pCounterBuffer->GetResource(),
                ResourceState::UnorderedAccess,
                ResourceState::NonPixelShaderResource),
        };
        ResourceBarrier(pCmdList, _countof(instanceTransitions), instanceTransitions);
    }

    // --- Pass 3: Render ---
    {
        GPUScopedProfileCapture marker(pCmdList, L"EI Render");

        // Transition render targets (G-Buffer: Color, Normal, Motion + Depth)
        std::vector<Barrier> rtBarriers;
        rtBarriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::RenderTargetResource));
        rtBarriers.push_back(Barrier::Transition(m_pGBufferNormalTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::RenderTargetResource));
        rtBarriers.push_back(Barrier::Transition(m_pGBufferMotionTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::RenderTargetResource));
        rtBarriers.push_back(Barrier::Transition(m_pDepthTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::DepthWrite));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(rtBarriers.size()), rtBarriers.data());

        // Clear all G-Buffer targets
        float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float clearNormal[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float clearMotion[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);
        ClearRenderTarget(pCmdList, &m_pGBufferNormalRasterView->GetResourceView(), clearNormal);
        ClearRenderTarget(pCmdList, &m_pGBufferMotionRasterView->GetResourceView(), clearMotion);
        ClearDepthStencil(pCmdList, &m_pDepthRasterView->GetResourceView(), 0.0f);

        // Begin raster with all 3 G-Buffer render targets
        const cauldron::RasterView* rasterViews[] = {
            m_pRenderTargetRasterView,      // SV_Target0: BaseColor
            m_pGBufferNormalRasterView,     // SV_Target1: Normal
            m_pGBufferMotionRasterView      // SV_Target2: Motion
        };
        BeginRaster(pCmdList, 3, rasterViews, m_pDepthRasterView, nullptr);
        SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

        // Get ID3D12GraphicsCommandList6 for mesh shader commands
        ID3D12GraphicsCommandList6* cmdList6 = nullptr;
        pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

        // Allocate CB for mesh shaders
        BufferAddressInfo meshCbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);

        // --- TERRAIN (render first for Early-Z optimization) ---
        {
            m_pWorldGenTerrainParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenTerrainParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenTerrainPSO);

            ID3D12Resource* terrainArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenTerrainArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, terrainArgsResource, 0, nullptr, 0);
        }

        // --- MUSHROOM (render after terrain) ---
        {
            m_pWorldGenMeshParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenMeshParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenMushroomPSO);

            ID3D12Resource* mushroomArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenMushroomArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, mushroomArgsResource, 0, nullptr, 0);
        }

        // --- FLOWER DENSE (render after mushroom, < 100m) ---
        {
            m_pWorldGenFlowerParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenFlowerParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenFlowerPSO);

            ID3D12Resource* flowerArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenFlowerArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, flowerArgsResource, 0, nullptr, 0);
        }

        // --- FLOWER SPARSE (render after dense flowers, >= 100m) ---
        {
            m_pWorldGenFlowerSparseParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenFlowerSparseParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenFlowerSparsePSO);

            ID3D12Resource* flowerSparseArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenFlowerSparseArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, flowerSparseArgsResource, 0, nullptr, 0);
        }

        // --- TREE SPLINE (render after flowers, Phase 5) ---
        {
            m_pWorldGenTreeSplineParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenTreeSplineParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenTreeSplinePSO);

            ID3D12Resource* treeSplineArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenTreeSplineArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, treeSplineArgsResource, 0, nullptr, 0);
        }

        // --- ROCK (render after trees, Phase 5) ---
        {
            m_pWorldGenRockParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenRockParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenRockPSO);

            ID3D12Resource* rockArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenRockArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, rockArgsResource, 0, nullptr, 0);
        }

        // --- DENSE GRASS (render after flowers, < 80m) ---
        {
            m_pWorldGenDenseGrassParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenDenseGrassParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenDenseGrassPSO);

            ID3D12Resource* denseGrassArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenDenseGrassArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, denseGrassArgsResource, 0, nullptr, 0);
        }

        // --- SPARSE GRASS (render after dense grass, 80-250m) ---
        {
            m_pWorldGenSparseGrassParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenSparseGrassParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenSparseGrassPSO);

            ID3D12Resource* sparseGrassArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenSparseGrassArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, sparseGrassArgsResource, 0, nullptr, 0);
        }

        // --- BEE (render after grass) ---
        {
            m_pWorldGenBeeParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenBeeParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenBeePSO);

            ID3D12Resource* beeArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenBeeArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, beeArgsResource, 0, nullptr, 0);
        }

        // --- BUTTERFLY (render after bees) ---
        {
            m_pWorldGenButterflyParamSet->UpdateRootConstantBuffer(&meshCbInfo, 0);
            m_pWorldGenButterflyParamSet->Bind(pCmdList, nullptr);

            cmdList6->SetPipelineState(m_pWorldGenButterflyPSO);

            ID3D12Resource* butterflyArgsResource = const_cast<ID3D12Resource*>(
                m_pWorldGenButterflyArgs->GetResource()->GetImpl()->DX12Resource());
            cmdList6->ExecuteIndirect(m_pWorldGenCommandSig, 1, butterflyArgsResource, 0, nullptr, 0);
        }

        cmdList6->Release();
        EndRaster(pCmdList, nullptr);

        // Reverse render target transitions
        for (auto& barrier : rtBarriers)
            std::swap(barrier.DestState, barrier.SourceState);
        ResourceBarrier(pCmdList, static_cast<uint32_t>(rtBarriers.size()), rtBarriers.data());
    }

    // Transition indirect args back to UAV for next frame
    {
        Barrier argsTransitions[] = {
            Barrier::Transition(
                m_pWorldGenMushroomArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenTerrainArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenFlowerArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenFlowerSparseArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenBeeArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenButterflyArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenDenseGrassArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenSparseGrassArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenTreeSplineArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenRockArgs->GetResource(),
                ResourceState::IndirectArgument,
                ResourceState::UnorderedAccess),
        };
        ResourceBarrier(pCmdList, _countof(argsTransitions), argsTransitions);
    }

    // Transition instance buffers + counter buffer back to UAV for next frame's compute writes
    {
        Barrier instanceTransitions[] = {
            Barrier::Transition(
                m_pWorldGenMushroomBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenTerrainBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenFlowerBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenFlowerSparseBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenBeeBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenButterflyBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenDenseGrassBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenSparseGrassBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenTreeSplineBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pWorldGenRockBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
            Barrier::Transition(
                m_pCounterBuffer->GetResource(),
                ResourceState::NonPixelShaderResource,
                ResourceState::UnorderedAccess),
        };
        ResourceBarrier(pCmdList, _countof(instanceTransitions), instanceTransitions);
    }

    // Update statistics from readback buffer (reads previous frame's data)
    UpdateStats(numTilesX, numTilesY);
}

// ==========================================
// Simple Mode: ExecuteGeometryPass
// ==========================================

void ComputeMeshRenderModule::ExecuteGeometryPass(
    GeometryPipeline& pipeline,
    cauldron::CommandList* pCmdList,
    const wchar_t* genProfileName,
    const wchar_t* argsProfileName,
    const wchar_t* renderProfileName,
    bool clearTargets,
    uint32_t width,
    uint32_t height)
{
    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // Prepare CB data
    ComputeMeshCBData cbData = {};
    cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
    cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
    cbData.CameraPosition = currentCamera->GetCameraTranslation();
    cbData.InstanceCount = m_InstanceCount;
    cbData.Time = m_Time;

    // Pass 1: Generate instances
    {
        GPUScopedProfileCapture marker(pCmdList, genProfileName);

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        pipeline.pComputeParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        pipeline.pComputeParameterSet->Bind(pCmdList, pipeline.pGenerateInstancesPipeline);
        SetPipelineState(pCmdList, pipeline.pGenerateInstancesPipeline);

        uint32_t numGroups = (m_InstanceCount + 63) / 64;
        Dispatch(pCmdList, numGroups, 1, 1);

        Barrier uavBarrier = Barrier::UAV(pipeline.pInstanceDataBuffer->GetResource());
        ResourceBarrier(pCmdList, 1, &uavBarrier);
    }

    // Pass 2: Generate indirect args
    {
        GPUScopedProfileCapture marker(pCmdList, argsProfileName);

        pipeline.pComputeParameterSet->Bind(pCmdList, pipeline.pGenerateArgsPipeline);
        SetPipelineState(pCmdList, pipeline.pGenerateArgsPipeline);

        Dispatch(pCmdList, 1, 1, 1);

        Barrier argsBarrier = Barrier::Transition(
            pipeline.pIndirectArgsBuffer->GetResource(),
            ResourceState::UnorderedAccess,
            ResourceState::IndirectArgument);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }

    // Pass 3: Render with mesh shader
    {
        GPUScopedProfileCapture marker(pCmdList, renderProfileName);

        std::vector<Barrier> barriers;
        barriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::RenderTargetResource));
        barriers.push_back(Barrier::Transition(m_pDepthTarget->GetResource(),
            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
            ResourceState::DepthWrite));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        if (clearTargets)
        {
            float clearColor[4] = {0.2f, 0.3f, 0.4f, 1.0f};
            ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);
            ClearDepthStencil(pCmdList, &m_pDepthRasterView->GetResourceView(), 1.0f);
        }

        const cauldron::RasterView* rasterViews[] = { m_pRenderTargetRasterView };
        BeginRaster(pCmdList, 1, rasterViews, m_pDepthRasterView, nullptr);
        SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

        ID3D12GraphicsCommandList6* cmdList6 = nullptr;
        pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        pipeline.pMeshParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        pipeline.pMeshParameterSet->Bind(pCmdList, nullptr);
        cmdList6->SetPipelineState(pipeline.pMeshPipelineState);

        ID3D12Resource* argsResource = const_cast<ID3D12Resource*>(
            pipeline.pIndirectArgsBuffer->GetResource()->GetImpl()->DX12Resource());
        cmdList6->ExecuteIndirect(pipeline.pCommandSignature, 1, argsResource, 0, nullptr, 0);

        cmdList6->Release();
        EndRaster(pCmdList, nullptr);

        for (auto& barrier : barriers)
            std::swap(barrier.DestState, barrier.SourceState);
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        Barrier argsBarrier = Barrier::Transition(
            pipeline.pIndirectArgsBuffer->GetResource(),
            ResourceState::IndirectArgument,
            ResourceState::UnorderedAccess);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }
}

void ComputeMeshRenderModule::OnResize(const cauldron::ResolutionInfo& resInfo)
{
}

void ComputeMeshRenderModule::InitRenderTargets()
{
    // For world-gen mode: m_pRenderTarget is used as GBufferColorTarget
    // For simple mode: m_pRenderTarget is the final output (no deferred shading)
    // Use GBufferColorTarget for world-gen G-Buffer rendering
    m_pRenderTarget = GetFramework()->GetRenderTexture(L"GBufferColorTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"GBufferColorTarget not found");

    m_pDepthTarget = GetFramework()->GetRenderTexture(L"GBufferDepthTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pDepthTarget != nullptr, L"GBufferDepthTarget not found");

    // G-Buffer targets for deferred rendering (world-gen mode)
    m_pGBufferNormalTarget = GetFramework()->GetRenderTexture(L"GBufferNormalTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pGBufferNormalTarget != nullptr, L"GBufferNormalTarget not found");

    m_pGBufferMotionTarget = GetFramework()->GetRenderTexture(L"GBufferMotionVectorTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pGBufferMotionTarget != nullptr, L"GBufferMotionVectorTarget not found");

    m_pRenderTargetRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);
    m_pDepthRasterView = GetRasterViewAllocator()->RequestRasterView(m_pDepthTarget, ViewDimension::Texture2D);
    m_pGBufferNormalRasterView = GetRasterViewAllocator()->RequestRasterView(m_pGBufferNormalTarget, ViewDimension::Texture2D);
    m_pGBufferMotionRasterView = GetRasterViewAllocator()->RequestRasterView(m_pGBufferMotionTarget, ViewDimension::Texture2D);
}

void ComputeMeshRenderModule::InitGeometryBuffers(
    GeometryPipeline& pipeline,
    const wchar_t* instanceBufferName,
    const wchar_t* indirectArgsBufferName,
    uint32_t instanceDataSize,
    uint32_t maxInstances)
{
    {
        BufferDesc bufDesc = BufferDesc::Data(
            instanceBufferName,
            instanceDataSize * maxInstances,
            instanceDataSize,
            0,
            ResourceFlags::AllowUnorderedAccess);
        pipeline.pInstanceDataBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    {
        BufferDesc bufDesc = BufferDesc::Data(
            indirectArgsBufferName,
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        pipeline.pIndirectArgsBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }
}

void ComputeMeshRenderModule::InitGeometryComputePipelines(
    GeometryPipeline& pipeline,
    const wchar_t* rootSigName,
    const wchar_t* shaderFile,
    const wchar_t* generateInstancesEntry,
    const wchar_t* generateArgsEntry,
    const wchar_t* genInstancesPsoName,
    const wchar_t* genArgsPsoName)
{
    RootSignatureDesc rootSigDesc;
    rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);

    pipeline.pComputeRootSignature = RootSignature::CreateRootSignature(rootSigName, rootSigDesc);

    pipeline.pComputeParameterSet = ParameterSet::CreateParameterSet(pipeline.pComputeRootSignature);
    pipeline.pComputeParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    pipeline.pComputeParameterSet->SetBufferUAV(pipeline.pInstanceDataBuffer, 0);
    pipeline.pComputeParameterSet->SetBufferUAV(pipeline.pIndirectArgsBuffer, 1);

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(pipeline.pComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(shaderFile, generateInstancesEntry, ShaderModel::SM6_6));
        pipeline.pGenerateInstancesPipeline = PipelineObject::CreatePipelineObject(genInstancesPsoName, psoDesc);
    }

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(pipeline.pComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(shaderFile, generateArgsEntry, ShaderModel::SM6_6));
        pipeline.pGenerateArgsPipeline = PipelineObject::CreatePipelineObject(genArgsPsoName, psoDesc);
    }
}

void ComputeMeshRenderModule::InitGeometryMeshPipeline(
    GeometryPipeline& pipeline,
    const wchar_t* rootSigName,
    const wchar_t* shaderFile,
    const wchar_t* meshShaderEntry,
    const wchar_t* pixelShaderEntry,
    D3D12_CULL_MODE cullMode)
{
    ID3D12Device2* d3dDevice = nullptr;
    GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

    RootSignatureDesc meshRootSigDesc;
    meshRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.m_PipelineType = PipelineType::Graphics;

    pipeline.pMeshRootSignature = RootSignature::CreateRootSignature(rootSigName, meshRootSigDesc);

    pipeline.pMeshParameterSet = ParameterSet::CreateParameterSet(pipeline.pMeshRootSignature);
    pipeline.pMeshParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    pipeline.pMeshParameterSet->SetBufferSRV(pipeline.pInstanceDataBuffer, 0);

    ShaderCompiler compiler;

    IDxcBlob* meshShaderBlob = compiler.CompileShader(shaderFile, L"ms_6_6", meshShaderEntry);
    CauldronAssert(ASSERT_CRITICAL, meshShaderBlob != nullptr, L"Failed to compile mesh shader");

    IDxcBlob* pixelShaderBlob = compiler.CompileShader(shaderFile, L"ps_6_6", pixelShaderEntry);
    CauldronAssert(ASSERT_CRITICAL, pixelShaderBlob != nullptr, L"Failed to compile pixel shader");

    D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = pipeline.pMeshRootSignature->GetImpl()->DX12RootSignature();
    psoDesc.MS = CD3DX12_SHADER_BYTECODE(meshShaderBlob->GetBufferPointer(), meshShaderBlob->GetBufferSize());
    psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize());

    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
    psoDesc.RasterizerState.CullMode = cullMode;

    psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

    psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());

    psoDesc.SampleMask = UINT_MAX;
    psoDesc.SampleDesc.Count = 1;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
    D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
    streamDesc.SizeInBytes = sizeof(psoStream);
    streamDesc.pPipelineStateSubobjectStream = &psoStream;

    HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&pipeline.pMeshPipelineState));
    CauldronThrowOnFail(hr);

    meshShaderBlob->Release();
    pixelShaderBlob->Release();

    // Command signature for ExecuteIndirect
    D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
    argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

    D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
    sigDesc.ByteStride = sizeof(DispatchMeshArguments);
    sigDesc.NumArgumentDescs = 1;
    sigDesc.pArgumentDescs = &argDesc;
    sigDesc.NodeMask = 0;

    hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&pipeline.pCommandSignature));
    CauldronThrowOnFail(hr);

    d3dDevice->Release();
}

// ==========================================
// Deferred Shading Pipeline
// ==========================================

void ComputeMeshRenderModule::InitShadingPipeline()
{
    // Get the shading output target (this is the color target for the callback)
    m_pShadingOutput = GetFramework()->GetColorTargetForCallback(GetName());
    CauldronAssert(ASSERT_CRITICAL, m_pShadingOutput != nullptr, L"Couldn't find shading output target");

    // Root signature:
    // b0: UpscalerInformation (from fullscreen.hlsl)
    // b1: ShadingCBData
    // t0: GBufferColorTarget (BaseColor)
    // t1: GBufferNormalTarget (Normal)
    // u0: RenderTarget (output)
    RootSignatureDesc shadingRootSigDesc;
    shadingRootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);  // b0: UpscalerInfo
    shadingRootSigDesc.AddConstantBufferView(1, ShaderBindStage::Compute, 1);  // b1: ShadingCBData
    shadingRootSigDesc.AddTextureSRVSet(0, ShaderBindStage::Compute, 1);       // t0: BaseColor
    shadingRootSigDesc.AddTextureSRVSet(1, ShaderBindStage::Compute, 1);       // t1: Normal
    shadingRootSigDesc.AddTextureUAVSet(0, ShaderBindStage::Compute, 1);       // u0: RenderTarget

    m_pShadingRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_ShadingRootSignature", shadingRootSigDesc);

    PipelineDesc shadingPsoDesc;
    shadingPsoDesc.SetRootSignature(m_pShadingRootSignature);
    shadingPsoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"shading.hlsl", L"MainCS", ShaderModel::SM6_0));

    m_pShadingPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_ShadingPipeline", shadingPsoDesc);

    m_pShadingParameterSet = ParameterSet::CreateParameterSet(m_pShadingRootSignature);

    m_pShadingParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(UpscalerInformation), 0);
    m_pShadingParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ShadingCBData), 1);
    m_pShadingParameterSet->SetTextureSRV(m_pRenderTarget, ViewDimension::Texture2D, 0);          // BaseColor = GBufferColor
    m_pShadingParameterSet->SetTextureSRV(m_pGBufferNormalTarget, ViewDimension::Texture2D, 1);  // Normal
    m_pShadingParameterSet->SetTextureUAV(m_pShadingOutput, ViewDimension::Texture2D, 0);        // Output
}

void ComputeMeshRenderModule::ExecuteShading(cauldron::CommandList* pCmdList, uint32_t width, uint32_t height)
{
    GPUScopedProfileCapture shadingMarker(pCmdList, L"Shading");

    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // G-Buffer is already in SRV state after ExecuteWorldGen
    // Only need to transition shading output to UAV state
    Barrier barrier = Barrier::Transition(
        m_pShadingOutput->GetResource(),
        ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
        ResourceState::UnorderedAccess);
    ResourceBarrier(pCmdList, 1, &barrier);

    // Update upscaler info
    BufferAddressInfo upscaleInfo =
        GetDynamicBufferPool()->AllocConstantBuffer(sizeof(UpscalerInformation), &GetScene()->GetSceneInfo().UpscalerInfo.FullScreenScaleRatio);
    m_pShadingParameterSet->UpdateRootConstantBuffer(&upscaleInfo, 0);

    // Update shading CB data
    ShadingCBData shadingData = {};
    shadingData.InverseViewProjection = InverseMatrix(currentCamera->GetProjectionJittered() * currentCamera->GetView());
    shadingData.CameraPosition = currentCamera->GetCameraTranslation();

    BufferAddressInfo shadingInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(ShadingCBData), &shadingData);
    m_pShadingParameterSet->UpdateRootConstantBuffer(&shadingInfo, 1);

    // Bind parameters and dispatch
    m_pShadingParameterSet->Bind(pCmdList, m_pShadingPipeline);
    SetPipelineState(pCmdList, m_pShadingPipeline);

    const uint32_t dispatchX = (width + s_shadingThreadGroupSizeX - 1) / s_shadingThreadGroupSizeX;
    const uint32_t dispatchY = (height + s_shadingThreadGroupSizeY - 1) / s_shadingThreadGroupSizeY;
    Dispatch(pCmdList, dispatchX, dispatchY, 1);

    // Transition shading output back to SRV state
    Barrier outputBarrier = Barrier::Transition(
        m_pShadingOutput->GetResource(),
        ResourceState::UnorderedAccess,
        ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
    ResourceBarrier(pCmdList, 1, &outputBarrier);
}

// ==========================================
// EI Pipeline Statistics
// ==========================================

void ComputeMeshRenderModule::InitStatsReadback()
{
    // Create readback buffer for counter values (triple-buffered)
    // Each frame needs space for COUNTER_COUNT uint32_t values
    const uint32_t readbackSize = COUNTER_COUNT * sizeof(uint32_t) * s_NumReadbackFrames;

    ID3D12Device* d3dDevice = GetDevice()->GetImpl()->DX12Device();

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_READBACK;
    heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

    D3D12_RESOURCE_DESC bufferDesc = {};
    bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufferDesc.Width = readbackSize;
    bufferDesc.Height = 1;
    bufferDesc.DepthOrArraySize = 1;
    bufferDesc.MipLevels = 1;
    bufferDesc.Format = DXGI_FORMAT_UNKNOWN;
    bufferDesc.SampleDesc.Count = 1;
    bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    bufferDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    HRESULT hr = d3dDevice->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &bufferDesc,
        D3D12_RESOURCE_STATE_COPY_DEST,
        nullptr,
        IID_PPV_ARGS(&m_pCounterReadbackBuffer));

    CauldronAssert(ASSERT_WARNING, SUCCEEDED(hr), L"Failed to create counter readback buffer");

    // Initialize stats
    memset(&m_Stats, 0, sizeof(m_Stats));
    memset(m_StatsHistory, 0, sizeof(m_StatsHistory));
    m_StatsHistoryIndex = 0;
    m_CurrentReadbackFrame = 0;

    Log::Write(LOGLEVEL_INFO, L"EI Pipeline statistics readback initialized");
}

void ComputeMeshRenderModule::UpdateStats(uint32_t dispatchTilesX, uint32_t dispatchTilesY)
{
    if (!m_pCounterReadbackBuffer || !m_ShowPipelineStats)
        return;

    // Read counter values from the previous frame's readback
    const uint32_t readbackOffset = ((m_CurrentReadbackFrame + s_NumReadbackFrames - 2) % s_NumReadbackFrames)
                                     * COUNTER_COUNT * sizeof(uint32_t);

    uint32_t counterValues[COUNTER_COUNT] = {};

    // Map readback buffer
    D3D12_RANGE readRange = { readbackOffset, readbackOffset + COUNTER_COUNT * sizeof(uint32_t) };
    void* pMappedData = nullptr;
    HRESULT hr = m_pCounterReadbackBuffer->Map(0, &readRange, &pMappedData);

    if (SUCCEEDED(hr) && pMappedData)
    {
        memcpy(counterValues, static_cast<uint8_t*>(pMappedData) + readbackOffset, COUNTER_COUNT * sizeof(uint32_t));

        D3D12_RANGE writeRange = { 0, 0 };  // We didn't write anything
        m_pCounterReadbackBuffer->Unmap(0, &writeRange);
    }

    // Populate stats structure
    m_Stats.MushroomCount = counterValues[COUNTER_MUSHROOM];
    m_Stats.TerrainTileCount = counterValues[COUNTER_TERRAIN_TILE];
    m_Stats.FlowerCount = counterValues[COUNTER_FLOWER];
    m_Stats.FlowerSparseCount = counterValues[COUNTER_FLOWER_SPARSE];
    m_Stats.BeeCount = counterValues[COUNTER_BEE];
    m_Stats.ButterflyCount = counterValues[COUNTER_BUTTERFLY];
    m_Stats.TreeSplineCount = counterValues[COUNTER_TREE_SPLINE];
    m_Stats.RockCount = counterValues[COUNTER_ROCK];
    m_Stats.DetailedTileCount = counterValues[COUNTER_DETAILED_TILE];
    m_Stats.DenseGrassCount = counterValues[COUNTER_DENSE_GRASS];
    m_Stats.SparseGrassCount = counterValues[COUNTER_SPARSE_GRASS];
    m_Stats.DispatchTilesX = dispatchTilesX;
    m_Stats.DispatchTilesY = dispatchTilesY;

    // Compute memory usage
    m_Stats.MushroomBufferUsed = m_Stats.MushroomCount * sizeof(MushroomInstanceData);
    m_Stats.TerrainBufferUsed = m_Stats.TerrainTileCount * sizeof(TerrainTileInstanceData);
    m_Stats.FlowerBufferUsed = m_Stats.FlowerCount * sizeof(FlowerInstanceData);
    m_Stats.FlowerSparseBufferUsed = m_Stats.FlowerSparseCount * sizeof(FlowerInstanceData);
    m_Stats.DetailedTileBufferUsed = m_Stats.DetailedTileCount * sizeof(DetailedTileRecord);
    m_Stats.DenseGrassBufferUsed = m_Stats.DenseGrassCount * sizeof(DenseGrassInstanceData);
    m_Stats.SparseGrassBufferUsed = m_Stats.SparseGrassCount * sizeof(SparseGrassInstanceData);
    m_Stats.TotalBufferUsed = BUFFER_SIZE_COUNTER +
                              m_Stats.MushroomBufferUsed +
                              BUFFER_SIZE_MUSHROOM_ARGS +
                              m_Stats.TerrainBufferUsed +
                              BUFFER_SIZE_TERRAIN_ARGS +
                              m_Stats.FlowerBufferUsed +
                              BUFFER_SIZE_FLOWER_ARGS +
                              m_Stats.FlowerSparseBufferUsed +
                              BUFFER_SIZE_FLOWER_SPARSE_ARGS +
                              m_Stats.DetailedTileBufferUsed +
                              BUFFER_SIZE_DETAILED_TILE_ARGS +
                              m_Stats.DenseGrassBufferUsed +
                              BUFFER_SIZE_DENSE_GRASS_ARGS +
                              m_Stats.SparseGrassBufferUsed +
                              BUFFER_SIZE_SPARSE_GRASS_ARGS;

    // Compute VRAM throughput estimates
    // Pass 0: ClearCountersCS
    m_Stats.Pass0WriteBytes = COUNTER_COUNT * sizeof(uint32_t) +   // counters
                              sizeof(DispatchMeshArguments) * 8 +   // all 8 DispatchMesh args
                              sizeof(DispatchArguments);             // DetailedTile compute args

    // Pass 1: GenerateInstancesCS + Pass 1b: GenerateDenseGrassCS
    // Read: CB data (broadcast), ~272 bytes effectively constant
    // Write: instance data + atomic counter updates
    m_Stats.Pass1ReadBytes = sizeof(EICBData) +
                             m_Stats.DetailedTileBufferUsed;  // Dense grass CS reads detailed tiles
    m_Stats.Pass1WriteBytes = m_Stats.MushroomBufferUsed +
                              m_Stats.TerrainBufferUsed +
                              m_Stats.FlowerBufferUsed +
                              m_Stats.FlowerSparseBufferUsed +
                              m_Stats.DetailedTileBufferUsed +
                              m_Stats.SparseGrassBufferUsed +
                              m_Stats.DenseGrassBufferUsed +
                              (m_Stats.MushroomCount + m_Stats.TerrainTileCount +
                               m_Stats.FlowerCount + m_Stats.FlowerSparseCount +
                               m_Stats.DetailedTileCount + m_Stats.SparseGrassCount +
                               m_Stats.DenseGrassCount) * sizeof(uint32_t); // atomic ops

    // Pass 2: FinalizeArgsCS
    m_Stats.Pass2ReadBytes = COUNTER_COUNT * sizeof(uint32_t);   // Read all counters
    m_Stats.Pass2WriteBytes = 8 * sizeof(DispatchMeshArguments); // Write all DispatchMesh args

    // Pass 3: Mesh Shader Render
    m_Stats.Pass3ReadBytes = m_Stats.MushroomBufferUsed +
                             m_Stats.TerrainBufferUsed +
                             m_Stats.FlowerBufferUsed +
                             m_Stats.FlowerSparseBufferUsed +
                             m_Stats.DenseGrassBufferUsed +
                             m_Stats.SparseGrassBufferUsed +
                             sizeof(EICBData);  // CB data

    // Totals
    m_Stats.TotalReadBytes = m_Stats.Pass1ReadBytes +
                             m_Stats.Pass2ReadBytes +
                             m_Stats.Pass3ReadBytes;
    m_Stats.TotalWriteBytes = m_Stats.Pass0WriteBytes +
                              m_Stats.Pass1WriteBytes +
                              m_Stats.Pass2WriteBytes;

    // Utilization percentages
    m_Stats.MushroomBufferUtilization = (m_Stats.MushroomCount * 100.0f) / MAX_WORLDGEN_MUSHROOM_INSTANCES;
    m_Stats.TerrainBufferUtilization = (m_Stats.TerrainTileCount * 100.0f) / MAX_WORLDGEN_TERRAIN_TILES;
    m_Stats.FlowerBufferUtilization = (m_Stats.FlowerCount * 100.0f) / MAX_WORLDGEN_FLOWER_INSTANCES;
    m_Stats.FlowerSparseBufferUtilization = (m_Stats.FlowerSparseCount * 100.0f) / MAX_WORLDGEN_FLOWER_SPARSE_INSTANCES;
    m_Stats.DetailedTileBufferUtilization = (m_Stats.DetailedTileCount * 100.0f) / MAX_WORLDGEN_DETAILED_TILES;
    m_Stats.DenseGrassBufferUtilization = (m_Stats.DenseGrassCount * 100.0f) / MAX_WORLDGEN_DENSE_GRASS_INSTANCES;
    m_Stats.SparseGrassBufferUtilization = (m_Stats.SparseGrassCount * 100.0f) / MAX_WORLDGEN_SPARSE_GRASS_INSTANCES;

    // Store in history
    m_StatsHistory[m_StatsHistoryIndex] = m_Stats;
    m_StatsHistoryIndex = (m_StatsHistoryIndex + 1) % 60;

    // Log stats periodically
    RenderStatsUI();
}

void ComputeMeshRenderModule::RenderStatsUI()
{
    // Note: ImGui direct calls are not supported in Cauldron's Execute().
    // Statistics are logged periodically instead of rendered in a window.
    // Use m_Stats to access current frame statistics programmatically.

    if (!m_ShowPipelineStats)
        return;

    // Log stats every 60 frames (approximately once per second at 60fps)
    static uint32_t s_LogCounter = 0;
    if (++s_LogCounter >= 60)
    {
        s_LogCounter = 0;
        const double dt = GetFramework()->GetDeltaTime();
        const double fps = (dt > 0.0) ? (1.0 / dt) : 0.0;

        Log::Write(LOGLEVEL_TRACE,
            L"[EI Stats] FPS: %.1f, Mushroom: %u, Terrain: %u, Flower: %u/%u, "
            L"Bee: %u, Butterfly: %u, DenseGrass: %u, SparseGrass: %u, "
            L"TreeSpline: %u, RockSpline: %u",
            fps,
            m_Stats.MushroomCount,
            m_Stats.TerrainTileCount,
            m_Stats.FlowerCount,
            m_Stats.FlowerSparseCount,
            m_Stats.BeeCount,
            m_Stats.ButterflyCount,
            m_Stats.DenseGrassCount,
            m_Stats.SparseGrassCount,
            m_Stats.TreeSplineCount,
            m_Stats.RockCount);
    }
}
