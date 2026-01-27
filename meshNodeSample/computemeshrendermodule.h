// Compute Mesh Render Module - Header
// Milestone 1.A: Cube
// Milestone 1.B: Flower
// Milestone 1.C: Mushroom + Simultaneous Rendering
// Milestone 1.D: Bee
//
// Renders multiple procedural geometry types simultaneously using:
// - Compute Shader to generate instance data
// - Mesh Shader for procedural geometry
// - ExecuteIndirect for GPU-driven rendering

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
    // Per-geometry-type pipeline data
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

    // Generic helpers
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
    // Render targets
    // ==========================================
    const cauldron::Texture*    m_pRenderTarget = nullptr;
    const cauldron::RasterView* m_pRenderTargetRasterView = nullptr;
    const cauldron::Texture*    m_pDepthTarget = nullptr;
    const cauldron::RasterView* m_pDepthRasterView = nullptr;

    // ==========================================
    // Geometry Pipelines
    // ==========================================
    GeometryPipeline m_CubePipeline;
    GeometryPipeline m_FlowerPipeline;
    GeometryPipeline m_MushroomPipeline;
    GeometryPipeline m_BeePipeline;

    // ==========================================
    // State
    // ==========================================
    bool     m_RenderCube = true;
    bool     m_RenderFlower = true;
    bool     m_RenderMushroom = true;
    bool     m_RenderBee = true;
    uint32_t m_InstanceCount = 64;
    uint32_t m_Time = 0;
};
