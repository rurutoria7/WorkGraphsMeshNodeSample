// Compute Mesh Render Module - Header
// Part of Milestone 1.A: ExecuteIndirect + Mesh Shader MVP
//
// This module demonstrates rendering using:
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

    /**
     * @brief   Initialize pipelines, buffers, and resources
     */
    void Init(const json& initData) override;

    /**
     * @brief   Execute rendering:
     *          1. Generate instance data (compute)
     *          2. Generate indirect args (compute)
     *          3. Render cubes (mesh shader via ExecuteIndirect)
     */
    void Execute(double deltaTime, cauldron::CommandList* pCmdList) override;

    /**
     * @brief   Handle resolution changes
     */
    void OnResize(const cauldron::ResolutionInfo& resInfo) override;

private:
    /**
     * @brief   Initialize render targets
     */
    void InitRenderTargets();

    /**
     * @brief   Initialize compute pipelines for instance generation
     */
    void InitComputePipelines();

    /**
     * @brief   Initialize mesh shader pipeline
     */
    void InitMeshPipeline();

    /**
     * @brief   Initialize GPU buffers
     */
    void InitBuffers();

    // ==========================================
    // Render targets
    // ==========================================
    // For MVP: render directly to output (skip G-buffer complexity)
    const cauldron::Texture*    m_pRenderTarget = nullptr;
    const cauldron::RasterView* m_pRenderTargetRasterView = nullptr;
    const cauldron::Texture*    m_pDepthTarget = nullptr;
    const cauldron::RasterView* m_pDepthRasterView = nullptr;

    // ==========================================
    // Compute pipeline (instance generation)
    // ==========================================
    cauldron::RootSignature*  m_pComputeRootSignature = nullptr;
    cauldron::ParameterSet*   m_pComputeParameterSet = nullptr;
    cauldron::PipelineObject* m_pGenerateInstancesPipeline = nullptr;
    cauldron::PipelineObject* m_pGenerateArgsPipeline = nullptr;

    // ==========================================
    // Mesh shader pipeline
    // ==========================================
    cauldron::RootSignature*  m_pMeshRootSignature = nullptr;
    cauldron::ParameterSet*   m_pMeshParameterSet = nullptr;
    ID3D12PipelineState*      m_pMeshPipelineState = nullptr;

    // ==========================================
    // GPU Buffers
    // ==========================================
    cauldron::Buffer*         m_pInstanceDataBuffer = nullptr;
    cauldron::Buffer*         m_pIndirectArgsBuffer = nullptr;

    // Command signature for ExecuteIndirect with DispatchMesh
    ID3D12CommandSignature*   m_pCommandSignature = nullptr;

    // ==========================================
    // State
    // ==========================================
    uint32_t m_InstanceCount = 16;  // Number of cubes to render (4x4 grid)
    uint32_t m_Time = 0;
};
