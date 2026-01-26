// Compute Mesh Render Module - Header
// Milestone 1.A: ExecuteIndirect + Mesh Shader MVP (Cube)
// Milestone 1.B: Procedural Flower Rendering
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

// Render mode enum
enum class ComputeMeshRenderMode
{
    Cube = 0,
    Flower = 1
};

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
     *          3. Render geometry (mesh shader via ExecuteIndirect)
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
     * @brief   Initialize GPU buffers for all geometry types
     */
    void InitBuffers();

    /**
     * @brief   Initialize cube compute pipelines
     */
    void InitCubeComputePipelines();

    /**
     * @brief   Initialize cube mesh shader pipeline
     */
    void InitCubeMeshPipeline();

    /**
     * @brief   Initialize flower compute pipelines
     */
    void InitFlowerComputePipelines();

    /**
     * @brief   Initialize flower mesh shader pipeline
     */
    void InitFlowerMeshPipeline();

    /**
     * @brief   Execute cube rendering
     */
    void ExecuteCube(double deltaTime, cauldron::CommandList* pCmdList, uint32_t width, uint32_t height);

    /**
     * @brief   Execute flower rendering
     */
    void ExecuteFlower(double deltaTime, cauldron::CommandList* pCmdList, uint32_t width, uint32_t height);

    // ==========================================
    // Render targets
    // ==========================================
    const cauldron::Texture*    m_pRenderTarget = nullptr;
    const cauldron::RasterView* m_pRenderTargetRasterView = nullptr;
    const cauldron::Texture*    m_pDepthTarget = nullptr;
    const cauldron::RasterView* m_pDepthRasterView = nullptr;

    // ==========================================
    // Cube Pipeline (Milestone 1.A)
    // ==========================================
    cauldron::RootSignature*  m_pCubeComputeRootSignature = nullptr;
    cauldron::ParameterSet*   m_pCubeComputeParameterSet = nullptr;
    cauldron::PipelineObject* m_pCubeGenerateInstancesPipeline = nullptr;
    cauldron::PipelineObject* m_pCubeGenerateArgsPipeline = nullptr;

    cauldron::RootSignature*  m_pCubeMeshRootSignature = nullptr;
    cauldron::ParameterSet*   m_pCubeMeshParameterSet = nullptr;
    ID3D12PipelineState*      m_pCubeMeshPipelineState = nullptr;
    ID3D12CommandSignature*   m_pCubeCommandSignature = nullptr;

    cauldron::Buffer*         m_pCubeInstanceDataBuffer = nullptr;
    cauldron::Buffer*         m_pCubeIndirectArgsBuffer = nullptr;

    // ==========================================
    // Flower Pipeline (Milestone 1.B)
    // ==========================================
    cauldron::RootSignature*  m_pFlowerComputeRootSignature = nullptr;
    cauldron::ParameterSet*   m_pFlowerComputeParameterSet = nullptr;
    cauldron::PipelineObject* m_pFlowerGenerateInstancesPipeline = nullptr;
    cauldron::PipelineObject* m_pFlowerGenerateArgsPipeline = nullptr;

    cauldron::RootSignature*  m_pFlowerMeshRootSignature = nullptr;
    cauldron::ParameterSet*   m_pFlowerMeshParameterSet = nullptr;
    ID3D12PipelineState*      m_pFlowerMeshPipelineState = nullptr;
    ID3D12CommandSignature*   m_pFlowerCommandSignature = nullptr;

    cauldron::Buffer*         m_pFlowerInstanceDataBuffer = nullptr;
    cauldron::Buffer*         m_pFlowerIndirectArgsBuffer = nullptr;

    // ==========================================
    // State
    // ==========================================
    ComputeMeshRenderMode m_RenderMode = ComputeMeshRenderMode::Flower;  // Default to Flower for 1.B
    uint32_t m_InstanceCount = 64;  // Number of instances to render
    uint32_t m_Time = 0;
};
