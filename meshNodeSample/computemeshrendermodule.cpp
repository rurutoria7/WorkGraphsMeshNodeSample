// Compute Mesh Render Module - Implementation
// Milestone 1.A: Cube
// Milestone 1.B: Flower
// Milestone 1.C: Mushroom + Simultaneous Rendering
// Milestone 1.D: Bee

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
#include "imgui.h"

using namespace cauldron;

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

void ComputeMeshRenderModule::Init(const json& initData)
{
    InitRenderTargets();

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

    // UI
    UISection uiSection = {};
    uiSection.SectionName = "Compute Mesh Renderer";
    uiSection.AddCheckBox("Render Cubes", &m_RenderCube);
    uiSection.AddCheckBox("Render Flowers", &m_RenderFlower);
    uiSection.AddCheckBox("Render Mushrooms", &m_RenderMushroom);
    uiSection.AddCheckBox("Render Bees", &m_RenderBee);
    uiSection.AddIntSlider("Instance Count", reinterpret_cast<int32_t*>(&m_InstanceCount), 1, 256);
    GetUIManager()->RegisterUIElements(uiSection);

    SetModuleReady(true);
    Log::Write(LOGLEVEL_INFO, L"ComputeMeshRenderModule initialized (Cube + Flower + Mushroom + Bee)");
}

void ComputeMeshRenderModule::Execute(double deltaTime, cauldron::CommandList* pCmdList)
{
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

    // Render all enabled geometry types.
    // Only the first pass clears the render targets.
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
    m_pRenderTarget = GetFramework()->GetColorTargetForCallback(GetName());
    CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"Could not get render target");

    m_pDepthTarget = GetFramework()->GetRenderTexture(L"GBufferDepthTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pDepthTarget != nullptr, L"GBufferDepthTarget not found");

    m_pRenderTargetRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);
    m_pDepthRasterView = GetRasterViewAllocator()->RequestRasterView(m_pDepthTarget, ViewDimension::Texture2D);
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
