# Mesh Shader 整合到 Cauldron Work Graph 框架指南

本文档详细说明如何将 Mesh Shader 整合到 Cauldron 框架的 Work Graph 系统中，包含完整的代码示例。

---

## 目录

1. [概述](#1-概述)
2. [架构对比](#2-架构对比)
3. [核心概念](#3-核心概念)
4. [整合步骤](#4-整合步骤)
5. [完整示例](#5-完整示例)
6. [常见问题](#6-常见问题)

---

## 1. 概述

### 1.1 什么是 Work Graph Mesh Node？

Work Graph 1.1 引入了 **Mesh Node**，允许 Work Graph 中的节点直接输出网格几何体进行光栅化。这与传统的 `DispatchMesh()` 调用不同，Mesh Node 由 GPU 的 Work Graph 调度器自动管理。

**传统 Mesh Shader 流程**:
```
CPU: DispatchMesh(ThreadGroupCount, 1, 1)
  ↓
GPU: Mesh Shader 执行
  ↓
GPU: Pixel Shader + 光栅化
```

**Work Graph Mesh Node 流程**:
```
CPU: DispatchGraph(inputRecords)
  ↓
GPU: Entry Node (Compute/Coalescing)
  ↓ 输出 Record
GPU: Mesh Node (自动调度)
  ↓
GPU: Pixel Shader + 光栅化
```

### 1.2 适用场景

- **程序化生成**：树木、植被、岩石等需要递归生成的几何体
- **GPU 驱动渲染**：剔除后直接渲染，无需 CPU 回读
- **动态 LOD**：根据视距动态调整几何细节

---

## 2. 架构对比

### 2.1 独立 Mesh Shader vs Work Graph Mesh Node

| 特性 | 独立 Mesh Shader | Work Graph Mesh Node |
|------|-----------------|----------------------|
| 调用方式 | `DispatchMesh()` | `DispatchGraph()` |
| 调度控制 | CPU 控制 | GPU 自动调度 |
| 数据传递 | 根常量/SRV | Work Graph Record |
| 递归支持 | 不支持 | 支持 |
| 编译目标 | `ms_6_5` | `lib_6_9` |
| 根签名 | PSO 内置 | State Object 全局 |

### 2.2 项目中的实现对比

**独立实现** (`meshlet_renderer/MeshletMS.hlsl`):
```hlsl
[NumThreads(128, 1, 1)]
[OutputTopology("triangle")]
void main(uint gtid : SV_GroupThreadID, uint gid : SV_GroupID, ...)
{
    // 直接从 SRV 读取 Meshlet 数据
    Meshlet m = Meshlets[gid];
    // ...
}
```

**Work Graph 实现** (`ivySample/shaders/ivystemrenderer.hlsl`):
```hlsl
[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawIvyStem", 0)]
void IvyStemMeshShader(
    DispatchNodeInputRecord<DrawIvyStemRecord> inputRecord, ...)
{
    // 从 Record 读取变换数据
    float4x4 transform = ToFloat4x4(inputRecord.Get().transform[groupIndex]);
    // ...
}
```

---

## 3. 核心概念

### 3.1 Record 定义

Record 是 Work Graph 节点间传递数据的结构体。对于 Mesh Node，Record 必须包含 `SV_DispatchGrid` 语义。

```hlsl
// common.hlsl 中的定义
struct DrawIvyStemRecord
{
    uint     stemCount : SV_DispatchGrid;    // 线程组数（必须）
    float3x4 transform[maxStemsPerRecord];   // 每个实例的变换
};
```

**关键点**:
- `SV_DispatchGrid` 指定 Mesh Shader 的 DispatchGrid 大小
- 数组用于批量处理多个实例（减少 Record 开销）

### 3.2 Node 属性

```hlsl
[Shader("node")]                              // 标记为 Work Graph 节点
[NodeLaunch("mesh")]                          // 节点类型为 Mesh
[NodeId("DrawIvyStem", 0)]                    // 唯一标识符
[NodeMaxDispatchGrid(32, 1, 1)]               // 最大调度网格
[NumThreads(128, 1, 1)]                       // 每组线程数
[OutputTopology("triangle")]                  // 输出拓扑
```

| 属性 | 说明 |
|------|------|
| `[Shader("node")]` | 声明为 Work Graph 节点 |
| `[NodeLaunch("mesh")]` | 声明为 Mesh Node |
| `[NodeId("Name", ArrayIndex)]` | 节点唯一 ID |
| `[NodeMaxDispatchGrid(X,Y,Z)]` | 最大线程组数 |
| `[NumThreads(X,Y,Z)]` | 每组线程数（通常 128） |
| `[OutputTopology("triangle")]` | 输出三角形列表 |

### 3.3 顶点输出属性

```hlsl
struct VertexOutputAttributes {
    float4 clipSpacePosition : SV_Position;   // 必须
    float3 normal : NORMAL0;
    float4 tangent : TANGENT0;
    float2 texCoord : TEXCOORD0;
    float2 clipSpaceMotion : TEXCOORD1;       // Motion Vector
    int    materialId : BLENDINDICES0;        // 材质索引
};
```

---

## 4. 整合步骤

### 步骤 1: 定义 Record 结构

在 `common.hlsl` 或独立头文件中定义：

```hlsl
// ===== common.hlsl =====

// 常量定义
static const uint maxInstancesPerRecord = 32;  // 每个 Record 的最大实例数

// Mesh Node 输入记录
struct DrawMyMeshRecord
{
    uint     instanceCount : SV_DispatchGrid;     // 线程组数 = 实例数
    float3x4 transforms[maxInstancesPerRecord];   // 实例变换矩阵
};
```

### 步骤 2: 编写 Mesh Shader

创建 `MyMeshRenderer.hlsl`：

```hlsl
// ===== MyMeshRenderer.hlsl =====

#include "common.hlsl"

struct VertexOut {
    float4 position : SV_Position;
    float3 normal   : NORMAL0;
    float2 texCoord : TEXCOORD0;
    int    matId    : BLENDINDICES0;
};

static const uint threadGroupSize    = 128;
static const uint maxOutputVertices  = 64;    // Mesh Shader 限制
static const uint maxOutputTriangles = 126;   // Mesh Shader 限制

// 计算迭代次数（处理超过线程数的顶点/三角形）
static const int vertexIterations   = (maxOutputVertices + threadGroupSize - 1) / threadGroupSize;
static const int triangleIterations = (maxOutputTriangles + threadGroupSize - 1) / threadGroupSize;

[Shader("node")]
[NodeLaunch("mesh")]
[NodeId("DrawMyMesh", 0)]
[NodeMaxDispatchGrid(maxInstancesPerRecord, 1, 1)]
[NumThreads(threadGroupSize, 1, 1)]
[OutputTopology("triangle")]
void MyMeshShader(
    uint threadIndex : SV_GroupThreadId,
    uint groupIndex  : SV_GroupId,                           // 实例索引
    DispatchNodeInputRecord<DrawMyMeshRecord> inputRecord,   // 输入记录
    out indices uint3 tris[maxOutputTriangles],
    out vertices VertexOut verts[maxOutputVertices])
{
    // 1. 从 Record 获取变换矩阵
    const float4x4 transform = ToFloat4x4(inputRecord.Get().transforms[groupIndex]);

    // 2. 获取网格数据（从全局资源或 Record）
    // 假设使用 Surface_Info 系统
    Surface_Info sinfo = g_surface_info.Load(MyMeshSurfaceIndex);

    const int vertexCount   = min((int)sinfo.num_vertices, maxOutputVertices);
    const int triangleCount = min((int)sinfo.num_indices / 3, maxOutputTriangles);

    // 3. 设置输出数量（必须调用）
    SetMeshOutputCounts(vertexCount, triangleCount);

    // 4. 并行输出顶点
    [[unroll]]
    for (int i = 0; i < vertexIterations; ++i)
    {
        const int vertId = threadIndex + threadGroupSize * i;
        if (vertId < vertexCount)
        {
            float3 localPos = FetchFloat3(sinfo.position_attribute_offset, vertId);
            float4 worldPos = mul(transform, float4(localPos, 1.0));

            VertexOut v;
            v.position = mul(ViewProjection, worldPos);
            v.normal   = mul((float3x3)transform, FetchFloat3(sinfo.normal_attribute_offset, vertId));
            v.texCoord = FetchFloat2(sinfo.texcoord0_attribute_offset, vertId);
            v.matId    = sinfo.material_id;

            verts[vertId] = v;
        }
    }

    // 5. 并行输出三角形索引
    [[unroll]]
    for (int i = 0; i < triangleIterations; ++i)
    {
        const int triId = threadIndex + threadGroupSize * i;
        if (triId < triangleCount)
        {
            uint3 indices = (sinfo.index_type == SURFACE_INFO_INDEX_TYPE_U16)
                ? FetchIndicesU16(sinfo.index_offset, triId)
                : FetchIndicesU32(sinfo.index_offset, triId);

            tris[triId] = min(indices, (uint)vertexCount - 1);
        }
    }
}

// Pixel Shader
float4 PixelShader(VertexOut input) : SV_Target0
{
    Material_Info mat = g_material_info.Load(input.matId);

    float4 albedo = float4(1, 1, 1, 1);
    if (mat.albedo_tex_id >= 0)
    {
        albedo = g_textures[mat.albedo_tex_id].Sample(
            g_samplers[mat.albedo_tex_sampler_id],
            input.texCoord
        );
    }

    return albedo;
}
```

### 步骤 3: 编写生成节点（Entry/Coalescing）

```hlsl
// ===== MyGenerator.hlsl =====

#include "common.hlsl"

// 入口节点记录（从 CPU 输入）
struct MyEntryRecord
{
    float4x4 baseTransform;
    uint     instanceCount;
};

// 共享内存用于收集输出
groupshared uint s_outputCount;
groupshared DrawMyMeshRecord s_outputRecord;

[Shader("node")]
[NodeIsProgramEntry]                    // 标记为入口节点
[NodeLaunch("coalescing")]              // Coalescing 节点
[NumThreads(32, 1, 1)]
void MyEntryNode(
    uint threadIndex : SV_GroupThreadId,
    GroupNodeInputRecords<MyEntryRecord> inputRecords,

    [MaxRecords(1)]
    [NodeId("DrawMyMesh")]
    NodeOutput<DrawMyMeshRecord> meshOutput)
{
    const uint recordCount = inputRecords.Count();

    // 初始化共享内存
    if (threadIndex == 0)
    {
        s_outputCount = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    // 处理每个输入记录
    for (uint i = 0; i < recordCount; ++i)
    {
        MyEntryRecord input = inputRecords.Get(i);

        // 为每个实例生成变换
        for (uint j = threadIndex; j < input.instanceCount; j += 32)
        {
            // 计算实例变换（示例：网格排列）
            float4x4 instanceTransform = input.baseTransform;
            instanceTransform[3].x += (j % 10) * 2.0f;
            instanceTransform[3].z += (j / 10) * 2.0f;

            // 原子添加到输出
            uint outputIndex;
            InterlockedAdd(s_outputCount, 1, outputIndex);

            if (outputIndex < maxInstancesPerRecord)
            {
                s_outputRecord.transforms[outputIndex] = (float3x4)instanceTransform;
            }
        }
    }

    GroupMemoryBarrierWithGroupSync();

    // 输出到 Mesh Node
    if (threadIndex == 0 && s_outputCount > 0)
    {
        ThreadNodeOutputRecords<DrawMyMeshRecord> output = meshOutput.GetThreadNodeOutputRecords(1);
        output.Get().instanceCount = min(s_outputCount, maxInstancesPerRecord);

        for (uint k = 0; k < output.Get().instanceCount; ++k)
        {
            output.Get().transforms[k] = s_outputRecord.transforms[k];
        }

        output.OutputComplete();
    }
}
```

### 步骤 4: C++ 初始化代码

```cpp
// ===== MyRenderModule.cpp =====

void MyRenderModule::InitWorkGraphProgram()
{
    // 1. 创建根签名
    RootSignatureDesc rootSigDesc;
    rootSigDesc.AddConstantBufferView(0, ShaderBindStage::Compute, 1);  // 常量数据
    rootSigDesc.AddBufferSRVSet(1, ShaderBindStage::Compute, 1);        // Surface Info
    rootSigDesc.AddBufferSRVSet(2, ShaderBindStage::Compute, 1);        // Material Info
    rootSigDesc.AddTextureSRVSet(3, ShaderBindStage::Compute, 1000);    // 纹理数组
    rootSigDesc.AddBufferSRVSet(4, ShaderBindStage::Compute, 20000);    // 顶点缓冲
    rootSigDesc.AddSamplerSet(5, ShaderBindStage::Compute, 20);         // 采样器

    rootSigDesc.m_PipelineType = PipelineType::Graphics;
    m_pRootSignature = RootSignature::CreateRootSignature(L"MyWorkGraphRootSig", rootSigDesc);

    // 2. 创建状态对象
    ID3D12Device9* device;
    GetDevice()->GetImpl()->DX12Device()->QueryInterface(IID_PPV_ARGS(&device));

    // 检查 Work Graphs 1.1 支持
    D3D12_FEATURE_DATA_D3D12_OPTIONS21 options = {};
    device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS21, &options, sizeof(options));
    if (options.WorkGraphsTier < D3D12_WORK_GRAPHS_TIER_1_1)
    {
        // 不支持 Mesh Node
        return;
    }

    CD3DX12_STATE_OBJECT_DESC stateObjectDesc(D3D12_STATE_OBJECT_TYPE_EXECUTABLE);

    // 2.1 配置使用图形根签名
    auto configSubobject = stateObjectDesc.CreateSubobject<CD3DX12_STATE_OBJECT_CONFIG_SUBOBJECT>();
    configSubobject->SetFlags(D3D12_STATE_OBJECT_FLAG_WORK_GRAPHS_USE_GRAPHICS_STATE_FOR_GLOBAL_ROOT_SIGNATURE);

    // 2.2 设置根签名
    auto rootSigSubobject = stateObjectDesc.CreateSubobject<CD3DX12_GLOBAL_ROOT_SIGNATURE_SUBOBJECT>();
    rootSigSubobject->SetRootSignature(m_pRootSignature->GetImpl()->DX12RootSignature());

    // 2.3 创建 Work Graph
    auto workgraphSubobject = stateObjectDesc.CreateSubobject<CD3DX12_WORK_GRAPH_SUBOBJECT>();
    workgraphSubobject->IncludeAllAvailableNodes();
    workgraphSubobject->SetProgramName(L"MyWorkGraph");

    // 2.4 添加着色器库
    ShaderCompiler compiler;

    // 编译 lib_6_9 (Mesh Shader + 入口节点)
    auto* meshLib = compiler.CompileShader(L"MyMeshRenderer.hlsl", L"lib_6_9", nullptr);
    auto meshLibSubobject = stateObjectDesc.CreateSubobject<CD3DX12_DXIL_LIBRARY_SUBOBJECT>();
    meshLibSubobject->SetDXILLibrary(&CD3DX12_SHADER_BYTECODE(meshLib->GetBufferPointer(), meshLib->GetBufferSize()));

    auto* genLib = compiler.CompileShader(L"MyGenerator.hlsl", L"lib_6_9", nullptr);
    auto genLibSubobject = stateObjectDesc.CreateSubobject<CD3DX12_DXIL_LIBRARY_SUBOBJECT>();
    genLibSubobject->SetDXILLibrary(&CD3DX12_SHADER_BYTECODE(genLib->GetBufferPointer(), genLib->GetBufferSize()));

    // 2.5 编译 Pixel Shader (ps_6_9)
    auto* pixelShader = compiler.CompileShader(L"MyMeshRenderer.hlsl", L"ps_6_9", L"PixelShader");
    auto psSubobject = stateObjectDesc.CreateSubobject<CD3DX12_DXIL_LIBRARY_SUBOBJECT>();
    psSubobject->SetDXILLibrary(&CD3DX12_SHADER_BYTECODE(pixelShader->GetBufferPointer(), pixelShader->GetBufferSize()));
    psSubobject->DefineExport(L"MyPixelShader", L"*");

    // 2.6 配置光栅化状态
    auto rasterizerSubobject = stateObjectDesc.CreateSubobject<CD3DX12_RASTERIZER_SUBOBJECT>();
    rasterizerSubobject->SetFrontCounterClockwise(true);
    rasterizerSubobject->SetFillMode(D3D12_FILL_MODE_SOLID);
    rasterizerSubobject->SetCullMode(D3D12_CULL_MODE_BACK);

    auto topoSubobject = stateObjectDesc.CreateSubobject<CD3DX12_PRIMITIVE_TOPOLOGY_SUBOBJECT>();
    topoSubobject->SetPrimitiveTopologyType(D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE);

    auto depthSubobject = stateObjectDesc.CreateSubobject<CD3DX12_DEPTH_STENCIL_FORMAT_SUBOBJECT>();
    depthSubobject->SetDepthStencilFormat(DXGI_FORMAT_D32_FLOAT);

    auto rtSubobject = stateObjectDesc.CreateSubobject<CD3DX12_RENDER_TARGET_FORMATS_SUBOBJECT>();
    rtSubobject->SetNumRenderTargets(1);
    rtSubobject->SetRenderTargetFormat(0, DXGI_FORMAT_R8G8B8A8_UNORM);

    // 2.7 创建 Generic Program（关联 Mesh Shader + Pixel Shader + 状态）
    auto genericProgram = stateObjectDesc.CreateSubobject<CD3DX12_GENERIC_PROGRAM_SUBOBJECT>();
    genericProgram->AddExport(L"MyMeshShader");      // Mesh Shader 名称
    genericProgram->AddExport(L"MyPixelShader");     // Pixel Shader 名称
    genericProgram->AddSubobject(*rasterizerSubobject);
    genericProgram->AddSubobject(*topoSubobject);
    genericProgram->AddSubobject(*depthSubobject);
    genericProgram->AddSubobject(*rtSubobject);

    // 2.8 创建状态对象
    device->CreateStateObject(stateObjectDesc, IID_PPV_ARGS(&m_pStateObject));

    // 3. 分配后备内存
    ID3D12WorkGraphProperties1* workGraphProps;
    m_pStateObject->QueryInterface(IID_PPV_ARGS(&workGraphProps));

    UINT workGraphIndex = workGraphProps->GetWorkGraphIndex(L"MyWorkGraph");

    // 设置最大输入记录数（Mesh Node 必须）
    workGraphProps->SetMaximumInputRecords(workGraphIndex, 100, 1);

    D3D12_WORK_GRAPH_MEMORY_REQUIREMENTS memReq = {};
    workGraphProps->GetWorkGraphMemoryRequirements(workGraphIndex, &memReq);

    if (memReq.MaxSizeInBytes > 0)
    {
        BufferDesc bufDesc = BufferDesc::Data(
            L"WorkGraphBackingMemory",
            (uint32_t)memReq.MaxSizeInBytes,
            1,
            D3D12_WORK_GRAPHS_BACKING_MEMORY_ALIGNMENT_IN_BYTES,
            ResourceFlags::AllowUnorderedAccess
        );
        m_pBackingMemory = Buffer::CreateBufferResource(&bufDesc, ResourceState::UnorderedAccess);
    }

    // 4. 准备程序描述
    ID3D12StateObjectProperties1* stateProps;
    m_pStateObject->QueryInterface(IID_PPV_ARGS(&stateProps));

    m_programDesc.Type = D3D12_PROGRAM_TYPE_WORK_GRAPH;
    m_programDesc.WorkGraph.ProgramIdentifier = stateProps->GetProgramIdentifier(L"MyWorkGraph");
    m_programDesc.WorkGraph.Flags = D3D12_SET_WORK_GRAPH_FLAG_INITIALIZE;

    if (m_pBackingMemory)
    {
        auto addressInfo = m_pBackingMemory->GetAddressInfo();
        m_programDesc.WorkGraph.BackingMemory.StartAddress = addressInfo.GetImpl()->GPUBufferView;
        m_programDesc.WorkGraph.BackingMemory.SizeInBytes = addressInfo.GetImpl()->SizeInBytes;
    }

    // 5. 获取入口点索引
    m_entryPointIndex = workGraphProps->GetEntrypointIndex(workGraphIndex, {L"MyEntryNode", 0});

    // 清理
    meshLib->Release();
    genLib->Release();
    pixelShader->Release();
    workGraphProps->Release();
    stateProps->Release();
    device->Release();
}
```

### 步骤 5: 执行代码

```cpp
void MyRenderModule::Execute(double deltaTime, CommandList* pCmdList)
{
    // 1. 更新常量数据
    WorkGraphCBData cbData = {};
    cbData.ViewProjection = GetCamera()->GetProjection() * GetCamera()->GetView();
    // ... 设置其他常量

    BufferAddressInfo cbInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(cbData), &cbData);
    m_pParameterSet->UpdateRootConstantBuffer(&cbInfo, 0);

    // 2. 绑定资源
    m_pParameterSet->Bind(pCmdList, nullptr);

    // 3. 设置渲染目标
    // ... SetRenderTargets()

    // 4. 准备输入记录
    MyEntryRecord inputRecord = {};
    inputRecord.baseTransform = DirectX::XMMatrixIdentity();
    inputRecord.instanceCount = 100;

    D3D12_NODE_CPU_INPUT nodeInput = {};
    nodeInput.EntrypointIndex = m_entryPointIndex;
    nodeInput.NumRecords = 1;
    nodeInput.pRecords = &inputRecord;
    nodeInput.RecordStrideInBytes = sizeof(MyEntryRecord);

    D3D12_DISPATCH_GRAPH_DESC dispatchDesc = {};
    dispatchDesc.Mode = D3D12_DISPATCH_MODE_NODE_CPU_INPUT;
    dispatchDesc.NodeCPUInput = nodeInput;

    // 5. 获取 ID3D12GraphicsCommandList10
    ID3D12GraphicsCommandList10* cmdList10;
    pCmdList->GetImpl()->DX12CmdList()->QueryInterface(IID_PPV_ARGS(&cmdList10));

    // 6. 执行 Work Graph
    cmdList10->SetProgram(&m_programDesc);
    cmdList10->DispatchGraph(&dispatchDesc);

    // 7. 清除初始化标志（首次执行后）
    m_programDesc.WorkGraph.Flags &= ~D3D12_SET_WORK_GRAPH_FLAG_INITIALIZE;

    cmdList10->Release();
}
```

---

## 5. 完整示例

### 5.1 文件结构

```
ivySample/
├── shaders/
│   ├── common.hlsl              # 共享记录定义
│   ├── ivycommon.h              # C++/HLSL 共享结构
│   ├── ivy.hlsl                 # Entry/Coalescing 节点
│   ├── ivystemrenderer.hlsl     # Mesh Node (茎秆)
│   └── ivyleafrenderer.hlsl     # Mesh Node (叶片)
├── ivyrendermodule.h
└── ivyrendermodule.cpp
```

### 5.2 关键代码位置

| 功能 | 文件 | 行号 |
|------|------|------|
| Record 定义 | `common.hlsl` | 39-62 |
| Mesh Node 实现 | `ivystemrenderer.hlsl` | 42-126 |
| 入口节点 | `ivy.hlsl` | ~39-250 |
| 状态对象创建 | `ivyrendermodule.cpp` | 396-534 |
| Mesh Node 注册 | `ivyrendermodule.cpp` | 484-518 |
| 后备内存分配 | `ivyrendermodule.cpp` | 558-584 |
| 执行代码 | `ivyrendermodule.cpp` | 175-329 |

### 5.3 记录流动示例

```
CPU DispatchGraph
    │
    ├─► IvyBranchRecord / IvyAreaRecord
    │         │
    ▼         ▼
  IvyBranch (Coalescing)  ◄──────┐
    │                             │ 递归
    ├──► DrawIvyStemRecord ──────┼──► IvyBranchRecord
    │         │                   │
    │         ▼                   │
    │    DrawIvyStem (Mesh Node)  │
    │         │                   │
    │         ▼                   │
    │    光栅化输出               │
    │                             │
    └──► DrawIvyLeafRecord        │
              │                   │
              ▼                   │
         DrawIvyLeaf (Mesh Node)  │
              │                   │
              ▼                   │
         光栅化输出              ─┘
```

---

## 6. 常见问题

### Q1: 编译目标是什么？

| 着色器类型 | 编译目标 |
|-----------|---------|
| Mesh Shader (Work Graph Node) | `lib_6_9` |
| Pixel Shader | `ps_6_9` |
| Entry/Coalescing Node | `lib_6_9` |

### Q2: 最大输出限制是多少？

| 限制 | 值 |
|------|-----|
| 最大输出顶点 | 256 |
| 最大输出三角形 | 256 |
| 推荐每组线程数 | 128 |
| 每个 Meshlet 顶点 | 32-64 |
| 每个 Meshlet 三角形 | 64-126 |

### Q3: 为什么需要 `SetMaximumInputRecords`？

Mesh Node 需要预先分配渲染目标资源。调用此函数告诉驱动最大可能的输入记录数，以便正确分配资源。

```cpp
workGraphProps->SetMaximumInputRecords(workGraphIndex, maxRecords, numEntryPoints);
```

### Q4: 如何调试 Mesh Node？

1. **PIX 捕获**：使用 PIX 捕获帧，查看 Work Graph 执行
2. **Meshlet 颜色**：在 Pixel Shader 中按 GroupId 着色
3. **验证输出**：使用 `SetMeshOutputCounts(0, 0)` 禁用输出进行隔离测试

### Q5: 性能优化建议

1. **批量处理**：每个 Record 包含多个实例（如 32 个）
2. **Coalescing**：使用 Coalescing 节点减少 Record 数量
3. **合理的网格大小**：每个 Mesh Node 输出 64-128 个三角形
4. **避免过深递归**：限制 Work Graph 递归深度

---

## 附录: 相关文件清单

| 文件 | 用途 |
|------|------|
| `ivystemrenderer.hlsl` | Mesh Node 参考实现 |
| `ivyleafrenderer.hlsl` | Mesh Node 参考实现 |
| `ivy.hlsl` | Coalescing 节点参考 |
| `common.hlsl` | Record 定义参考 |
| `ivyrendermodule.cpp` | C++ 初始化参考 |
| `MeshletRenderer.cpp` | 独立 Mesh Shader 参考 |
| `MeshletMS.hlsl` | 独立 Mesh Shader 参考 |
