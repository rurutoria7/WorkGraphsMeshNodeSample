// Compute Mesh Render Module - Header
// Milestone 1.A: Cube
// Milestone 1.B: Flower
// Milestone 1.C: Mushroom + Simultaneous Rendering
// Milestone 1.D: Bee
// Phase I.B: World-gen procedural pipeline via ExecuteIndirect
//
// Renders multiple procedural geometry types simultaneously using:
// - Compute Shader to generate instance data
// - Mesh Shader for procedural geometry
// - ExecuteIndirect for GPU-driven rendering
//
// Two modes:
// - Simple mode: grid-based instance placement (original milestones)
// - World-gen mode: terrain-aware procedural generation (Phase I.B+)

#pragma once

#include "render/rendermodule.h"
#include "render/shaderbuilder.h"

// d3dx12 helpers
#include "d3dx12/d3dx12.h"

// Shared definitions with shaders
#include "shaders/computemeshcommon.h"

// Forward declarations
namespace cauldron
{
    class Buffer;
    class CameraComponent;
    class ParameterSet;
    class PipelineObject;
    class RasterView;
    class RootSignature;
    class Texture;
}  // namespace cauldron

class ComputeMeshRenderModule : public cauldron::RenderModule
{
public:
    ComputeMeshRenderModule();
    virtual ~ComputeMeshRenderModule();

    void Init(const json& initData) override;
    void Execute(double deltaTime, cauldron::CommandList* pCmdList) override;
    void OnResize(const cauldron::ResolutionInfo& resInfo) override;

private:
    // ==========================================
    // Per-geometry-type pipeline data (simple mode)
    // ==========================================
    struct GeometryPipeline
    {
        // Compute pipelines
        cauldron::RootSignature*  pComputeRootSignature = nullptr;
        cauldron::ParameterSet*   pComputeParameterSet = nullptr;
        cauldron::PipelineObject* pGenerateInstancesPipeline = nullptr;
        cauldron::PipelineObject* pGenerateArgsPipeline = nullptr;

        // Mesh shader pipeline
        cauldron::RootSignature*  pMeshRootSignature = nullptr;
        cauldron::ParameterSet*   pMeshParameterSet = nullptr;
        ID3D12PipelineState*      pMeshPipelineState = nullptr;
        ID3D12CommandSignature*   pCommandSignature = nullptr;

        // GPU Buffers
        cauldron::Buffer*         pInstanceDataBuffer = nullptr;
        cauldron::Buffer*         pIndirectArgsBuffer = nullptr;
    };

    void InitRenderTargets();

    // Generic helpers (simple mode)
    void InitGeometryComputePipelines(
        GeometryPipeline& pipeline,
        const wchar_t* rootSigName,
        const wchar_t* shaderFile,
        const wchar_t* generateInstancesEntry,
        const wchar_t* generateArgsEntry,
        const wchar_t* genInstancesPsoName,
        const wchar_t* genArgsPsoName);

    void InitGeometryMeshPipeline(
        GeometryPipeline& pipeline,
        const wchar_t* rootSigName,
        const wchar_t* shaderFile,
        const wchar_t* meshShaderEntry,
        const wchar_t* pixelShaderEntry,
        D3D12_CULL_MODE cullMode);

    void InitGeometryBuffers(
        GeometryPipeline& pipeline,
        const wchar_t* instanceBufferName,
        const wchar_t* indirectArgsBufferName,
        uint32_t instanceDataSize,
        uint32_t maxInstances);

    void ExecuteGeometryPass(
        GeometryPipeline& pipeline,
        cauldron::CommandList* pCmdList,
        const wchar_t* genProfileName,
        const wchar_t* argsProfileName,
        const wchar_t* renderProfileName,
        bool clearTargets,
        uint32_t width,
        uint32_t height);

    void CleanupPipeline(GeometryPipeline& pipeline);

    // ==========================================
    // World-gen EI pipeline (Phase I.B)
    // ==========================================
    void InitWorldGenPipeline();
    void ExecuteWorldGen(double deltaTime, cauldron::CommandList* pCmdList,
                         uint32_t width, uint32_t height);
    void CleanupWorldGenPipeline();

    // Deferred shading pipeline (reads G-Buffer, outputs to color target)
    void InitShadingPipeline();
    void ExecuteShading(cauldron::CommandList* pCmdList, uint32_t width, uint32_t height);

    // CPU-side frustum calculation (ported from World node in world.hlsl)
    void ComputeChunkGrid(const cauldron::CameraComponent* cam,
                          int32_t& outOffsetX, int32_t& outOffsetY,
                          uint32_t& outSizeX, uint32_t& outSizeY);

    // ==========================================
    // Render targets
    // ==========================================
    const cauldron::Texture*    m_pRenderTarget = nullptr;
    const cauldron::RasterView* m_pRenderTargetRasterView = nullptr;
    const cauldron::Texture*    m_pDepthTarget = nullptr;
    const cauldron::RasterView* m_pDepthRasterView = nullptr;

    // G-Buffer targets for deferred rendering (world-gen mode)
    const cauldron::Texture*    m_pGBufferNormalTarget = nullptr;
    const cauldron::Texture*    m_pGBufferMotionTarget = nullptr;
    const cauldron::RasterView* m_pGBufferNormalRasterView = nullptr;
    const cauldron::RasterView* m_pGBufferMotionRasterView = nullptr;

    // ==========================================
    // Simple Mode Geometry Pipelines
    // ==========================================
    GeometryPipeline m_CubePipeline;
    GeometryPipeline m_FlowerPipeline;
    GeometryPipeline m_MushroomPipeline;
    GeometryPipeline m_BeePipeline;

    // ==========================================
    // World-Gen EI Pipeline Resources
    // ==========================================

    // Compute pipelines
    cauldron::RootSignature*  m_pWorldGenComputeRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenComputeParamSet = nullptr;
    cauldron::PipelineObject* m_pClearCountersPipeline = nullptr;
    cauldron::PipelineObject* m_pGenerateInstancesPipeline = nullptr;
    cauldron::PipelineObject* m_pFinalizeArgsPipeline = nullptr;

    // Mesh shader pipeline (mushroom world-gen)
    cauldron::RootSignature*  m_pWorldGenMeshRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenMeshParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenMushroomPSO = nullptr;
    ID3D12CommandSignature*   m_pWorldGenCommandSig = nullptr;

    // Terrain mesh shader pipeline (Phase 6)
    cauldron::RootSignature*  m_pWorldGenTerrainRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenTerrainParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenTerrainPSO = nullptr;

    // Flower mesh shader pipeline (Phase 2 - Dense, < 100m)
    cauldron::RootSignature*  m_pWorldGenFlowerRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenFlowerParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenFlowerPSO = nullptr;

    // Flower sparse mesh shader pipeline (Phase 2 - Sparse LOD, >= 100m)
    cauldron::RootSignature*  m_pWorldGenFlowerSparseRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenFlowerSparseParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenFlowerSparsePSO = nullptr;

    // Bee mesh shader pipeline (Phase 3)
    cauldron::RootSignature*  m_pWorldGenBeeRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenBeeParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenBeePSO = nullptr;

    // Butterfly mesh shader pipeline (Phase 3)
    cauldron::RootSignature*  m_pWorldGenButterflyRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenButterflyParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenButterflyPSO = nullptr;

    // Dense grass compute pipeline (Phase 4 - two-stage generation)
    cauldron::RootSignature*  m_pDenseGrassComputeRootSig = nullptr;
    cauldron::ParameterSet*   m_pDenseGrassComputeParamSet = nullptr;
    cauldron::PipelineObject* m_pGenerateDenseGrassPipeline = nullptr;
    cauldron::PipelineObject* m_pFinalizeDetailedTileArgsPipeline = nullptr;
    ID3D12CommandSignature*   m_pComputeCommandSig = nullptr;

    // Dense grass mesh shader pipeline (Phase 4)
    cauldron::RootSignature*  m_pWorldGenDenseGrassRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenDenseGrassParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenDenseGrassPSO = nullptr;

    // Sparse grass mesh shader pipeline (Phase 4)
    cauldron::RootSignature*  m_pWorldGenSparseGrassRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenSparseGrassParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenSparseGrassPSO = nullptr;

    // Tree spline mesh shader pipeline (Phase 5)
    cauldron::RootSignature*  m_pWorldGenTreeSplineRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenTreeSplineParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenTreeSplinePSO = nullptr;

    // Rock mesh shader pipeline (Phase 5)
    cauldron::RootSignature*  m_pWorldGenRockRootSig = nullptr;
    cauldron::ParameterSet*   m_pWorldGenRockParamSet = nullptr;
    ID3D12PipelineState*      m_pWorldGenRockPSO = nullptr;

    // GPU Buffers
    cauldron::Buffer* m_pCounterBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenMushroomBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenMushroomArgs = nullptr;
    cauldron::Buffer* m_pWorldGenTerrainBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenTerrainArgs = nullptr;
    cauldron::Buffer* m_pWorldGenFlowerBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenFlowerArgs = nullptr;
    cauldron::Buffer* m_pWorldGenFlowerSparseBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenFlowerSparseArgs = nullptr;
    cauldron::Buffer* m_pWorldGenBeeBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenBeeArgs = nullptr;
    cauldron::Buffer* m_pWorldGenButterflyBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenButterflyArgs = nullptr;
    cauldron::Buffer* m_pWorldGenDetailedTileBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenDetailedTileArgs = nullptr;
    cauldron::Buffer* m_pWorldGenDenseGrassBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenDenseGrassArgs = nullptr;
    cauldron::Buffer* m_pWorldGenSparseGrassBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenSparseGrassArgs = nullptr;
    cauldron::Buffer* m_pWorldGenTreeSplineBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenTreeSplineArgs = nullptr;
    cauldron::Buffer* m_pWorldGenRockBuffer = nullptr;
    cauldron::Buffer* m_pWorldGenRockArgs = nullptr;

    // Deferred shading pipeline
    const cauldron::Texture*  m_pShadingOutput = nullptr;
    cauldron::RootSignature*  m_pShadingRootSignature = nullptr;
    cauldron::ParameterSet*   m_pShadingParameterSet = nullptr;
    cauldron::PipelineObject* m_pShadingPipeline = nullptr;

    // ==========================================
    // State
    // ==========================================
    bool     m_UseWorldGen = true;       // Toggle between simple and world-gen mode
    bool     m_RenderCube = true;
    bool     m_RenderFlower = true;
    bool     m_RenderMushroom = true;
    bool     m_RenderBee = true;
    bool     m_ColorByLOD = false;       // Debug: visualize LOD levels with color
    bool     m_ShowPipelineStats = false;  // Log EI pipeline statistics to console
    uint32_t m_InstanceCount = 64;
    uint32_t m_Time = 0;
    uint32_t m_PreviousTime = 0;
    float    m_WindStrength = 0.5f;
    float    m_WindDirection = 45.0f;     // degrees

    // ==========================================
    // EI Pipeline Statistics
    // ==========================================
    void InitStatsReadback();
    void UpdateStats(uint32_t dispatchTilesX, uint32_t dispatchTilesY);
    void RenderStatsUI();

    // Readback buffer for counter values (triple-buffered for async readback)
    static const uint32_t  s_NumReadbackFrames = 3;
    ID3D12Resource*        m_pCounterReadbackBuffer = nullptr;
    uint32_t               m_CurrentReadbackFrame = 0;
    uint64_t               m_ReadbackFenceValues[s_NumReadbackFrames] = {};

    // Current frame statistics
    EIPipelineStats        m_Stats = {};
    EIPipelineStats        m_StatsHistory[60] = {};  // Rolling history for averaging
    uint32_t               m_StatsHistoryIndex = 0;
};
