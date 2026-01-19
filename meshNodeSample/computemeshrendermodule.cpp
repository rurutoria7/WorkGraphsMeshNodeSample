// Compute Mesh Render Module - Implementation
// Part of Milestone 1.A: ExecuteIndirect + Mesh Shader MVP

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
    // Clean up mesh pipeline
    if (m_pMeshPipelineState)
        m_pMeshPipelineState->Release();
    if (m_pCommandSignature)
        m_pCommandSignature->Release();
    if (m_pMeshParameterSet)
        delete m_pMeshParameterSet;
    if (m_pMeshRootSignature)
        delete m_pMeshRootSignature;

    // Clean up compute pipelines
    if (m_pGenerateInstancesPipeline)
        delete m_pGenerateInstancesPipeline;
    if (m_pGenerateArgsPipeline)
        delete m_pGenerateArgsPipeline;
    if (m_pComputeParameterSet)
        delete m_pComputeParameterSet;
    if (m_pComputeRootSignature)
        delete m_pComputeRootSignature;

    // Clean up buffers
    if (m_pInstanceDataBuffer)
        delete m_pInstanceDataBuffer;
    if (m_pIndirectArgsBuffer)
        delete m_pIndirectArgsBuffer;
}

void ComputeMeshRenderModule::Init(const json& initData)
{
    InitRenderTargets();
    InitBuffers();
    InitComputePipelines();
    InitMeshPipeline();

    // Register UI
    UISection uiSection = {};
    uiSection.SectionName = "Compute Mesh (MVP)";
    // Use a lambda to handle int to uint32_t conversion
    uiSection.AddIntSlider("Instance Count", reinterpret_cast<int32_t*>(&m_InstanceCount), 1, 256);

    GetUIManager()->RegisterUIElements(uiSection);

    SetModuleReady(true);
    Log::Write(LOGLEVEL_INFO, L"ComputeMeshRenderModule initialized successfully");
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

    const auto* currentCamera = GetScene()->GetCurrentCamera();

    // ==========================================
    // Pass 1: Generate instance data (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Cube Instances");

        // Update constant buffer
        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pComputeParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        // Bind compute pipeline
        m_pComputeParameterSet->Bind(pCmdList, m_pGenerateInstancesPipeline);
        SetPipelineState(pCmdList, m_pGenerateInstancesPipeline);

        // Dispatch - one thread per instance
        uint32_t numGroups = (m_InstanceCount + 63) / 64;
        Dispatch(pCmdList, numGroups, 1, 1);

        // Barrier to ensure instance data is ready
        Barrier instanceBarrier = Barrier::UAV(m_pInstanceDataBuffer->GetResource());
        ResourceBarrier(pCmdList, 1, &instanceBarrier);
    }

    // ==========================================
    // Pass 2: Generate indirect args (Compute)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Generate Indirect Args");

        // Bind compute pipeline (uses same parameter set)
        m_pComputeParameterSet->Bind(pCmdList, m_pGenerateArgsPipeline);
        SetPipelineState(pCmdList, m_pGenerateArgsPipeline);

        // Dispatch single thread
        Dispatch(pCmdList, 1, 1, 1);

        // Barrier to ensure args are ready for ExecuteIndirect
        Barrier argsBarrier = Barrier::Transition(
            m_pIndirectArgsBuffer->GetResource(),
            ResourceState::UnorderedAccess,
            ResourceState::IndirectArgument);
        ResourceBarrier(pCmdList, 1, &argsBarrier);
    }

    // ==========================================
    // Pass 3: Render cubes (Mesh Shader)
    // ==========================================
    {
        GPUScopedProfileCapture marker(pCmdList, L"Render Cubes (Mesh Shader)");

        // Transition render targets
        std::vector<Barrier> barriers;
        barriers.push_back(Barrier::Transition(m_pRenderTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::RenderTargetResource));
        barriers.push_back(Barrier::Transition(m_pDepthTarget->GetResource(),
                                               ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                               ResourceState::DepthWrite));
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        // Clear render targets
        float clearColor[4] = {0.2f, 0.3f, 0.4f, 1.0f};  // Blue-ish background for visibility
        ClearRenderTarget(pCmdList, &m_pRenderTargetRasterView->GetResourceView(), clearColor);
        // Clear depth to 1.0 (far) for standard depth (InvertedDepth: false)
        ClearDepthStencil(pCmdList, &m_pDepthRasterView->GetResourceView(), 1.0f);

        // Begin raster with single render target
        const cauldron::RasterView* rasterViews[] = { m_pRenderTargetRasterView };
        BeginRaster(pCmdList, 1, rasterViews, m_pDepthRasterView, nullptr);
        SetViewportScissorRect(pCmdList, 0, 0, width, height, 0.f, 1.f);

        // Get D3D12 command list
        ID3D12GraphicsCommandList6* cmdList6 = nullptr;
        pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList6));

        // Update constant buffer for mesh shader
        ComputeMeshCBData cbData = {};
        cbData.ViewProjection = currentCamera->GetProjection() * currentCamera->GetView();
        cbData.PreviousViewProjection = currentCamera->GetPrevProjectionJittered() * currentCamera->GetPreviousView();
        cbData.CameraPosition = currentCamera->GetCameraTranslation();
        cbData.InstanceCount = m_InstanceCount;
        cbData.Time = m_Time;

        BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
        m_pMeshParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

        // Bind mesh shader pipeline
        m_pMeshParameterSet->Bind(pCmdList, nullptr);  // Bind resources
        cmdList6->SetPipelineState(m_pMeshPipelineState);

        // Execute indirect - dispatch mesh shader groups
        ID3D12Resource* argsResource = const_cast<ID3D12Resource*>(
            m_pIndirectArgsBuffer->GetResource()->GetImpl()->DX12Resource());
        cmdList6->ExecuteIndirect(m_pCommandSignature, 1, argsResource, 0, nullptr, 0);

        cmdList6->Release();

        EndRaster(pCmdList, nullptr);

        // Transition render targets back
        for (auto& barrier : barriers)
        {
            std::swap(barrier.DestState, barrier.SourceState);
        }
        ResourceBarrier(pCmdList, static_cast<uint32_t>(barriers.size()), barriers.data());

        // Transition indirect args back to UAV for next frame
        Barrier argsBarrier = Barrier::Transition(
            m_pIndirectArgsBuffer->GetResource(),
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
    // For MVP: render directly to the color output target
    m_pRenderTarget = GetFramework()->GetColorTargetForCallback(GetName());
    CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"Could not get render target for ComputeMeshRenderModule");

    m_pDepthTarget = GetFramework()->GetRenderTexture(L"GBufferDepthTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pDepthTarget != nullptr, L"GBufferDepthTarget not found");

    // Create raster views
    m_pRenderTargetRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);
    m_pDepthRasterView = GetRasterViewAllocator()->RequestRasterView(m_pDepthTarget, ViewDimension::Texture2D);
}

void ComputeMeshRenderModule::InitBuffers()
{
    // Create instance data buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_InstanceDataBuffer",
            sizeof(CubeInstanceData) * COMPUTE_MESH_MAX_INSTANCES,
            sizeof(CubeInstanceData),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pInstanceDataBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // Create indirect arguments buffer
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"ComputeMesh_IndirectArgsBuffer",
            sizeof(DispatchMeshArguments),
            sizeof(uint32_t),
            0,
            ResourceFlags::AllowUnorderedAccess);
        m_pIndirectArgsBuffer = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }
}

void ComputeMeshRenderModule::InitComputePipelines()
{
    // Create root signature for compute shaders
    RootSignatureDesc rootSigDesc;
    rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);  // CBV
    rootSigDesc.AddBufferUAVSet(0, ShaderBindStage::Compute, 1);        // Instance data UAV
    rootSigDesc.AddBufferUAVSet(1, ShaderBindStage::Compute, 1);        // Indirect args UAV

    m_pComputeRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_ComputeRootSig", rootSigDesc);

    // Create parameter set
    m_pComputeParameterSet = ParameterSet::CreateParameterSet(m_pComputeRootSignature);
    m_pComputeParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pComputeParameterSet->SetBufferUAV(m_pInstanceDataBuffer, 0);
    m_pComputeParameterSet->SetBufferUAV(m_pIndirectArgsBuffer, 1);

    // Create generate instances pipeline
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_cube_args_cs.hlsl", L"GenerateCubeInstancesCS", ShaderModel::SM6_6));
        m_pGenerateInstancesPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_GenerateInstancesPipeline", psoDesc);
    }

    // Create generate args pipeline
    {
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pComputeRootSignature);
        psoDesc.AddShaderDesc(ShaderBuildDesc::Compute(L"generate_cube_args_cs.hlsl", L"GenerateIndirectArgsCS", ShaderModel::SM6_6));
        m_pGenerateArgsPipeline = PipelineObject::CreatePipelineObject(L"ComputeMesh_GenerateArgsPipeline", psoDesc);
    }
}

void ComputeMeshRenderModule::InitMeshPipeline()
{
    // Get D3D12 device
    ID3D12Device2* d3dDevice = nullptr;
    GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&d3dDevice));

    // ==========================================
    // Create root signature for mesh shader
    // ==========================================
    RootSignatureDesc meshRootSigDesc;
    meshRootSigDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);  // CBV (also used by mesh shader)
    meshRootSigDesc.AddBufferSRVSet(0, ShaderBindStage::VertexAndPixel, 1);        // Instance data SRV
    meshRootSigDesc.m_PipelineType = PipelineType::Graphics;

    m_pMeshRootSignature = RootSignature::CreateRootSignature(L"ComputeMesh_MeshRootSig", meshRootSigDesc);

    // Create parameter set
    m_pMeshParameterSet = ParameterSet::CreateParameterSet(m_pMeshRootSignature);
    m_pMeshParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(ComputeMeshCBData), 0);
    m_pMeshParameterSet->SetBufferSRV(m_pInstanceDataBuffer, 0);

    // ==========================================
    // Create mesh shader pipeline using D3D12
    // ==========================================
    ShaderCompiler compiler;

    // Compile mesh shader
    IDxcBlob* meshShaderBlob = compiler.CompileShader(L"cube_ms.hlsl", L"ms_6_6", L"CubeMeshShader");
    CauldronAssert(ASSERT_CRITICAL, meshShaderBlob != nullptr, L"Failed to compile CubeMeshShader");

    // Compile pixel shader
    IDxcBlob* pixelShaderBlob = compiler.CompileShader(L"cube_ms.hlsl", L"ps_6_6", L"CubePixelShader");
    CauldronAssert(ASSERT_CRITICAL, pixelShaderBlob != nullptr, L"Failed to compile CubePixelShader");

    // Create pipeline state
    D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = m_pMeshRootSignature->GetImpl()->DX12RootSignature();
    psoDesc.MS = CD3DX12_SHADER_BYTECODE(meshShaderBlob->GetBufferPointer(), meshShaderBlob->GetBufferSize());
    psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize());

    // Rasterizer state
    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.FrontCounterClockwise = TRUE;
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;

    // Blend state
    psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

    // Depth stencil state
    psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;  // Standard depth (InvertedDepth: false)
    psoDesc.DSVFormat = GetDXGIFormat(m_pDepthTarget->GetFormat());

    // Render targets - single output for MVP
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = GetDXGIFormat(m_pRenderTarget->GetFormat());

    psoDesc.SampleMask = UINT_MAX;
    psoDesc.SampleDesc.Count = 1;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream(psoDesc);
    D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
    streamDesc.SizeInBytes = sizeof(psoStream);
    streamDesc.pPipelineStateSubobjectStream = &psoStream;

    HRESULT hr = d3dDevice->CreatePipelineState(&streamDesc, IID_PPV_ARGS(&m_pMeshPipelineState));
    CauldronThrowOnFail(hr);

    // Release shader blobs
    meshShaderBlob->Release();
    pixelShaderBlob->Release();

    // ==========================================
    // Create command signature for ExecuteIndirect
    // ==========================================
    D3D12_INDIRECT_ARGUMENT_DESC argDesc = {};
    argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;

    D3D12_COMMAND_SIGNATURE_DESC sigDesc = {};
    sigDesc.ByteStride = sizeof(DispatchMeshArguments);
    sigDesc.NumArgumentDescs = 1;
    sigDesc.pArgumentDescs = &argDesc;
    sigDesc.NodeMask = 0;

    hr = d3dDevice->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&m_pCommandSignature));
    CauldronThrowOnFail(hr);

    d3dDevice->Release();

    Log::Write(LOGLEVEL_INFO, L"Mesh shader pipeline created successfully");
}
