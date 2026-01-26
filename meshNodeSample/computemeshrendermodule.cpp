// Compute Mesh Render Module - Implementation
// Milestone 1.A: ExecuteIndirect + Mesh Shader MVP (Cube)
// Milestone 1.B: Procedural Flower Rendering

#include "computemeshrendermodule.h"

#include "core/framework.h"
#include "core/scene.h"
#include "core/uimanager.h"
#include "misc/assert.h"

// Render components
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

// Logging
#include "misc/log.h"

// D3D12 Cauldron implementation
#include "render/dx12/buffer_dx12.h"
#include "render/dx12/commandlist_dx12.h"
#include "render/dx12/device_dx12.h"
#include "render/dx12/gpuresource_dx12.h"
#include "render/dx12/rootsignature_dx12.h"

// Shader compiler
#include "shadercompiler.h"

// ImGui for UI
#include "imgui.h"

using namespace cauldron;

ComputeMeshRenderModule::ComputeMeshRenderModule()
    : RenderModule(L"ComputeMeshRenderModule")
{
}

ComputeMeshRenderModule::~ComputeMeshRenderModule()
{
    // Clean up Cube pipeline
    if (m_pCubeMeshPipelineState)
        m_pCubeMeshPipelineState->Release();
    if (m_pCubeCommandSignature)
        m_pCubeCommandSignature->Release();
    if (m_pCubeMeshParameterSet)
        delete m_pCubeMeshParameterSet;
    if (m_pCubeMeshRootSignature)
        delete m_pCubeMeshRootSignature;
    if (m_pCubeGenerateInstancesPipeline)
        delete m_pCubeGenerateInstancesPipeline;
    if (m_pCubeGenerateArgsPipeline)
        delete m_pCubeGenerateArgsPipeline;
    if (m_pCubeComputeParameterSet)
        delete m_pCubeComputeParameterSet;
    if (m_pCubeComputeRootSignature)
        delete m_pCubeComputeRootSignature;
    if (m_pCubeInstanceDataBuffer)
        delete m_pCubeInstanceDataBuffer;
    if (m_pCubeIndirectArgsBuffer)
        delete m_pCubeIndirectArgsBuffer;

    // Clean up Flower pipeline
    if (m_pFlowerMeshPipelineState)
        m_pFlowerMeshPipelineState->Release();
    if (m_pFlowerCommandSignature)
        m_pFlowerCommandSignature->Release();
    if (m_pFlowerMeshParameterSet)
        delete m_pFlowerMeshParameterSet;
    if (m_pFlowerMeshRootSignature)
        delete m_pFlowerMeshRootSignature;
    if (m_pFlowerGenerateInstancesPipeline)
        delete m_pFlowerGenerateInstancesPipeline;
    if (m_pFlowerGenerateArgsPipeline)
        delete m_pFlowerGenerateArgsPipeline;
    if (m_pFlowerComputeParameterSet)
        delete m_pFlowerComputeParameterSet;
    if (m_pFlowerComputeRootSignature)
        delete m_pFlowerComputeRootSignature;
    if (m_pFlowerInstanceDataBuffer)
        delete m_pFlowerInstanceDataBuffer;
    if (m_pFlowerIndirectArgsBuffer)
        delete m_pFlowerIndirectArgsBuffer;
}

void ComputeMeshRenderModule::Init(const json& initData)
{
    InitRenderTargets();
    InitBuffers();

    // Initialize Cube pipeline (Milestone 1.A)
    InitCubeComputePipelines();
    InitCubeMeshPipeline();

    // Initialize Flower pipeline (Milestone 1.B)
    InitFlowerComputePipelines();
    InitFlowerMeshPipeline();

    // Register UI
    UISection uiSection = {};
    uiSection.SectionName = "Compute Mesh Renderer";

    // Render mode selection
    static std::vector<std::string> renderModeNames = {"Cube", "Flower"};
    uiSection.AddCombo("Render Mode", reinterpret_cast<int32_t*>(&m_RenderMode), &renderModeNames);
    uiSection.AddIntSlider("Instance Count", reinterpret_cast<int32_t*>(&m_InstanceCount), 1, 256);

    GetUIManager()->RegisterUIElements(uiSection);

    SetModuleReady(true);
    Log::Write(LOGLEVEL_INFO, L"ComputeMeshRenderModule initialized successfully (Cube + Flower)");
}

void ComputeMeshRenderModule::Execute(double deltaTime, cauldron::CommandList* pCmdList)
{
    m_Time += static_cast<uint32_t>(deltaTime * 1000.0);

    // Get render resolution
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

    // Execute based on render mode
    switch (m_RenderMode)
    {
    case ComputeMeshRenderMode::Cube:
        ExecuteCube(deltaTime, pCmdList, width, height);
        break;
    case ComputeMeshRenderMode::Flower:
        ExecuteFlower(deltaTime, pCmdList, width, height);
        break;
    }
}

void ComputeMeshRenderModule::ExecuteCube(double deltaTime, cauldron::CommandList* pCmdList, uint32_t width, uint32_t height)
{
    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // ==========================================
    // Pass 1: Generate instance data (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Cube Instances");

        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pCubeComputeParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        m_pCubeComputeParameterSet->Bind(pCmdList, m_pCubeGenerateInstancesPipeline);
        SetPipelineState(pCmdList, m_pCubeGenerateInstancesPipeline);

        uint32_t numGroups = (m_InstanceCount + 63) / 64;
        Dispatch(pCmdList, numGroups, 1, 1);

        Barrier instanceBarrier = Barrier::UAV(m_pCubeInstanceDataBuffer->GetResource());
        ResourceBarrier(pCmdList, 1, &instanceBarrier);
    }

    // ==========================================
    // Pass 2: Generate indirect args (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Cube Indirect Args");

        m_pCubeComputeParameterSet->Bind(pCmdList, m_pCubeGenerateArgsPipeline);
        SetPipelineState(pCmdList, m_pCubeGenerateArgsPipeline);

        Dispatch(pCmdList, 1, 1, 1);

        Barrier argsBarrier = Barrier::Transition(
            m_pCubeIndirectArgsBuffer->GetResource(),
            ResourceState::UnorderedAccess,
            ResourceState::IndirectArgument);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }

    // ==========================================
    // Pass 3: Render cubes (Mesh Shader)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Render Cubes (Mesh Shader)");

        std::vector<Barrier> barriers;
        barriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::RenderTargetResource));
        barriers.push_back(Barrier::Transition(m_pDepthTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::DepthWrite));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        float clearColor[4] = {0.2f, 0.3f, 0.4f, 1.0f};
        ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);
        ClearDepthStencil(pCmdList, &m_pDepthRasterView->GetResourceView(), 1.0f);

        const cauldron::RasterView* rasterViews[] = { m_pRenderTargetRasterView };
        BeginRaster(pCmdList, 1, rasterViews, m_pDepthRasterView, nullptr);
        SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

        ID3D12GraphicsCommandList6* cmdList6 = nullptr;
        pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pCubeMeshParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        m_pCubeMeshParameterSet->Bind(pCmdList, nullptr);
        cmdList6->SetPipelineState(m_pCubeMeshPipelineState);

        ID3D12Resource* argsResource = const_cast<ID3D12Resource*>(
            m_pCubeIndirectArgsBuffer->GetResource()->GetImpl()->DX12Resource());
        cmdList6->ExecuteIndirect(m_pCubeCommandSignature, 1, argsResource, 0, nullptr, 0);

        cmdList6->Release();

        EndRaster(pCmdList, nullptr);

        for (auto& barrier : barriers)
        {
            std::swap(barrier.DestState, barrier.SourceState);
        }
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        Barrier argsBarrier = Barrier::Transition(
            m_pCubeIndirectArgsBuffer->GetResource(),
            ResourceState::IndirectArgument,
            ResourceState::UnorderedAccess);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }
}

void ComputeMeshRenderModule::ExecuteFlower(double deltaTime, cauldron::CommandList* pCmdList, uint32_t width, uint32_t height)
{
    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // ==========================================
    // Pass 1: Generate flower instances (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Flower Instances");

        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pFlowerComputeParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        m_pFlowerComputeParameterSet->Bind(pCmdList, m_pFlowerGenerateInstancesPipeline);
        SetPipelineState(pCmdList, m_pFlowerGenerateInstancesPipeline);

        uint32_t numGroups = (m_InstanceCount + 63) / 64;
        Dispatch(pCmdList, numGroups, 1, 1);

        Barrier instanceBarrier = Barrier::UAV(m_pFlowerInstanceDataBuffer->GetResource());
        ResourceBarrier(pCmdList, 1, &instanceBarrier);
    }

    // ==========================================
    // Pass 2: Generate indirect args (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Flower Indirect Args");

        m_pFlowerComputeParameterSet->Bind(pCmdList, m_pFlowerGenerateArgsPipeline);
        SetPipelineState(pCmdList, m_pFlowerGenerateArgsPipeline);

        Dispatch(pCmdList, 1, 1, 1);

        Barrier argsBarrier = Barrier::Transition(
            m_pFlowerIndirectArgsBuffer->GetResource(),
            ResourceState::UnorderedAccess,
            ResourceState::IndirectArgument);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }

    // ==========================================
    // Pass 3: Render flowers (Mesh Shader)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Render Flowers (Mesh Shader)");

        std::vector<Barrier> barriers;
        barriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::RenderTargetResource));
        barriers.push_back(Barrier::Transition(m_pDepthTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::DepthWrite));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        float clearColor[4] = {0.4f, 0.6f, 0.3f, 1.0f};  // Green-ish background for flowers
        ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);
        ClearDepthStencil(pCmdList, &m_pDepthRasterView->GetResourceView(), 1.0f);

        const cauldron::RasterView* rasterViews[] = { m_pRenderTargetRasterView };
        BeginRaster(pCmdList, 1, rasterViews, m_pDepthRasterView, nullptr);
        SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

        ID3D12GraphicsCommandList6* cmdList6 = nullptr;
        pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pFlowerMeshParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        m_pFlowerMeshParameterSet->Bind(pCmdList, nullptr);
        cmdList6->SetPipelineState(m_pFlowerMeshPipelineState);

        ID3D12Resource* argsResource = const_cast<ID3D12Resource*>(
            m_pFlowerIndirectArgsBuffer->GetResource()->GetImpl()->DX12Resource());
        cmdList6->ExecuteIndirect(m_pFlowerCommandSignature, 1, argsResource, 0, nullptr, 0);

        cmdList6->Release();

        EndRaster(pCmdList, nullptr);

        for (auto& barrier : barriers)
        {
            std::swap(barrier.DestState, barrier.SourceState);
        }
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        Barrier argsBarrier = Barrier::Transition(
            m_pFlowerIndirectArgsBuffer->GetResource(),
            ResourceState::IndirectArgument,
            ResourceState::UnorderedAccess);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }
}

void ComputeMeshRenderModule::OnResize(const cauldron::ResolutionInfo& resInfo)
{
    // Nothing to do - render targets are managed by framework
}

void ComputeMeshRenderModule::InitRenderTargets()
{
    m_pRenderTarget = GetFramework()->GetColorTargetForCallback(GetName());
    CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"Could not get render target for ComputeMeshRenderModule");

    m_pDepthTarget = GetFramework()->GetRenderTexture(L"GBufferDepthTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pDepthTarget != nullptr, L"GBufferDepthTarget not found");

    m_pRenderTargetRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);
    m_pDepthRasterView = GetRasterViewAllocator()->RequestRasterView(m_pDepthTarget, ViewDimension::Texture2D);
}

void ComputeMeshRenderModule::InitBuffers()
{
    // Cube buffers
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_CubeInstanceDataBuffer",
            sizeof(CubeInstanceData) * COMPUTE_MESH_MAX_INSTANCES,
            sizeof(CubeInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pCubeInstanceDataBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_CubeIndirectArgsBuffer",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pCubeIndirectArgsBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Flower buffers
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_FlowerInstanceDataBuffer",
            sizeof(FlowerInstanceData) * FLOWER_MAX_INSTANCES,
            sizeof(FlowerInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pFlowerInstanceDataBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_FlowerIndirectArgsBuffer",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pFlowerIndirectArgsBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }
}

void ComputeMeshRenderModule::InitCubeComputePipelines()
{
    RootSignatureDesc rootSigDesc;
    rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);

    m_pCubeComputeRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_CubeComputeRootSig", rootSigDesc);

    m_pCubeComputeParameterSet = ParameterSet::CreateParameterSet(m_pCubeComputeRootSignature);
    m_pCubeComputeParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pCubeComputeParameterSet->SetBufferUAV(m_pCubeInstanceDataBuffer, 0);
    m_pCubeComputeParameterSet->SetBufferUAV(m_pCubeIndirectArgsBuffer, 1);

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pCubeComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_cube_args_cs.hlsl", L"GenerateCubeInstancesCS", ShaderModel::SM6_6));
        m_pCubeGenerateInstancesPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_CubeGenerateInstancesPipeline", psoDesc);
    }

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pCubeComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_cube_args_cs.hlsl", L"GenerateIndirectArgsCS", ShaderModel::SM6_6));
        m_pCubeGenerateArgsPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_CubeGenerateArgsPipeline", psoDesc);
    }
}

void ComputeMeshRenderModule::InitCubeMeshPipeline()
{
    ID3D12Device2* d3dDevice = nullptr;
    GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

    RootSignatureDesc meshRootSigDesc;
    meshRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.m_PipelineType = PipelineType::Graphics;

    m_pCubeMeshRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_CubeMeshRootSig", meshRootSigDesc);

    m_pCubeMeshParameterSet = ParameterSet::CreateParameterSet(m_pCubeMeshRootSignature);
    m_pCubeMeshParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pCubeMeshParameterSet->SetBufferSRV(m_pCubeInstanceDataBuffer, 0);

    ShaderCompiler compiler;

    IDxcBlob* meshShaderBlob = compiler.CompileShader(L"cube_ms.hlsl", L"ms_6_6", L"CubeMeshShader");
    CauldronAssert(ASSERT_CRITICAL, meshShaderBlob != nullptr, L"Failed to compile CubeMeshShader");

    IDxcBlob* pixelShaderBlob = compiler.CompileShader(L"cube_ms.hlsl", L"ps_6_6", L"CubePixelShader");
    CauldronAssert(ASSERT_CRITICAL, pixelShaderBlob != nullptr, L"Failed to compile CubePixelShader");

    D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = m_pCubeMeshRootSignature->GetImpl()->DX12RootSignature();
    psoDesc.MS = CD3DX12_SHADER_BYTECODE(meshShaderBlob->GetBufferPointer(), meshShaderBlob->GetBufferSize());
    psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize());

    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;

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

    HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pCubeMeshPipelineState));
    CauldronThrowOnFail(hr);

    meshShaderBlob->Release();
    pixelShaderBlob->Release();

    // Create command signature
    D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
    argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

    D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
    sigDesc.ByteStride = sizeof(DispatchMeshArguments);
    sigDesc.NumArgumentDescs = 1;
    sigDesc.pArgumentDescs = &argDesc;
    sigDesc.NodeMask = 0;

    hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&m_pCubeCommandSignature));
    CauldronThrowOnFail(hr);

    d3dDevice->Release();

    Log::Write(LOGLEVEL_INFO, L"Cube mesh shader pipeline created successfully");
}

void ComputeMeshRenderModule::InitFlowerComputePipelines()
{
    RootSignatureDesc rootSigDesc;
    rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);
    rootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);

    m_pFlowerComputeRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_FlowerComputeRootSig", rootSigDesc);

    m_pFlowerComputeParameterSet = ParameterSet::CreateParameterSet(m_pFlowerComputeRootSignature);
    m_pFlowerComputeParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pFlowerComputeParameterSet->SetBufferUAV(m_pFlowerInstanceDataBuffer, 0);
    m_pFlowerComputeParameterSet->SetBufferUAV(m_pFlowerIndirectArgsBuffer, 1);

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pFlowerComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_flower_args_cs.hlsl", L"GenerateFlowerInstancesCS", ShaderModel::SM6_6));
        m_pFlowerGenerateInstancesPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_FlowerGenerateInstancesPipeline", psoDesc);
    }

    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pFlowerComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_flower_args_cs.hlsl", L"GenerateFlowerIndirectArgsCS", ShaderModel::SM6_6));
        m_pFlowerGenerateArgsPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_FlowerGenerateArgsPipeline", psoDesc);
    }

    Log::Write(LOGLEVEL_INFO, L"Flower compute pipelines created successfully");
}

void ComputeMeshRenderModule::InitFlowerMeshPipeline()
{
    ID3D12Device2* d3dDevice = nullptr;
    GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

    RootSignatureDesc meshRootSigDesc;
    meshRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);
    meshRootSigDesc.m_PipelineType = PipelineType::Graphics;

    m_pFlowerMeshRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_FlowerMeshRootSig", meshRootSigDesc);

    m_pFlowerMeshParameterSet = ParameterSet::CreateParameterSet(m_pFlowerMeshRootSignature);
    m_pFlowerMeshParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pFlowerMeshParameterSet->SetBufferSRV(m_pFlowerInstanceDataBuffer, 0);

    ShaderCompiler compiler;

    IDxcBlob* meshShaderBlob = compiler.CompileShader(L"flower_ms.hlsl", L"ms_6_6", L"FlowerMeshShader");
    CauldronAssert(ASSERT_CRITICAL, meshShaderBlob != nullptr, L"Failed to compile FlowerMeshShader");

    IDxcBlob* pixelShaderBlob = compiler.CompileShader(L"flower_ms.hlsl", L"ps_6_6", L"FlowerPixelShader");
    CauldronAssert(ASSERT_CRITICAL, pixelShaderBlob != nullptr, L"Failed to compile FlowerPixelShader");

    D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = m_pFlowerMeshRootSignature->GetImpl()->DX12RootSignature();
    psoDesc.MS = CD3DX12_SHADER_BYTECODE(meshShaderBlob->GetBufferPointer(), meshShaderBlob->GetBufferSize());
    psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize());

    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // Disable culling for flowers (thin geometry)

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

    HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pFlowerMeshPipelineState));
    CauldronThrowOnFail(hr);

    meshShaderBlob->Release();
    pixelShaderBlob->Release();

    // Create command signature
    D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
    argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

    D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
    sigDesc.ByteStride = sizeof(DispatchMeshArguments);
    sigDesc.NumArgumentDescs = 1;
    sigDesc.pArgumentDescs = &argDesc;
    sigDesc.NodeMask = 0;

    hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&m_pFlowerCommandSignature));
    CauldronThrowOnFail(hr);

    d3dDevice->Release();

    Log::Write(LOGLEVEL_INFO, L"Flower mesh shader pipeline created successfully");
}
