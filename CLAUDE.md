# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

这是 AMD 的 Work Graphs Mesh Node Sample，展示了使用 DirectX 12 Work Graphs 和 Mesh Nodes 实现完全 GPU 驱动的渲染。项目基于 AMD FidelityFX SDK 和 Cauldron 框架构建。

## Architecture

### Core Components

#### 1. Work Graph Render Module (`workgraphrendermodule.cpp/h`)
- 核心渲染模块，实现 D3D12 Work Graphs 功能
- 创建并执行 work graph state object
- 管理 backing memory buffer 用于 work graph 执行
- 渲染到 G-Buffer (Color, Normal, Motion Vector, Depth)
- 关键类成员:
  - `m_pWorkGraphStateObject`: D3D12 state object for work graph
  - `m_pWorkGraphBackingMemoryBuffer`: 工作图执行所需的内存
  - `D3D12_SET_PROGRAM_DESC m_WorkGraphProgramDesc`: 程序描述符
  - `m_WorkGraphEntryPointIndex`: 入口节点索引

#### 2. Shader Compiler (`shadercompiler.cpp/h`)
- 自定义 shader 编译器，使用 DXC 编译 HLSL
- 支持编译 mesh shaders 和 work graph programs
- 包含 shader model 6.8+ 实验性功能

#### 3. Mesh Shaders (`shaders/*meshshader.hlsl`)
- 各种程序化生成对象的 mesh shaders:
  - `beemeshshader.hlsl`: 蜜蜂
  - `butterflymeshshader.hlsl`: 蝴蝶
  - `densegrassmeshshader.hlsl`: 密集草地
  - `flowermeshshader.hlsl`: 花朵
  - `mushroommeshshader.hlsl`: 蘑菇
  - `sparsegrassmeshshader.hlsl`: 稀疏草地
- 每个 mesh shader 都作为 work graph 的一个节点

#### 4. Supporting Shaders
- `terrainrenderer.hlsl`: 地形渲染
- `skybox.hlsl`: 天空盒
- `shading.hlsl`: 延迟着色 compute shader
- `workgraphcommon.h`: Work graph 常量缓冲区定义 (C++/HLSL 共享)
- `shadingcommon.h`: 着色相关的共享定义

#### 5. FSR2 Integration (`fsr2rendermodule.cpp/h`)
- AMD FidelityFX Super Resolution 2.0 集成
- 提供高质量的时域上采样和抗锯齿

#### 6. Camera Component (`samplecameracomponent.cpp/h`)
- 自定义相机组件，替代 Cauldron 默认实现
- 处理相机移动和视图矩阵计算

### Project Structure

```
meshNodeSample/          # 主要示例代码
  ├── workgraphrendermodule.cpp/h  # Work graph 渲染模块
  ├── fsr2rendermodule.cpp/h       # FSR2 集成
  ├── shadercompiler.cpp/h         # Shader 编译器
  ├── samplecameracomponent.cpp/h  # 相机组件
  ├── main.cpp                     # 入口点，启用实验性功能
  ├── shaders/                     # HLSL shaders
  │   ├── *meshshader.hlsl        # 各种 mesh node shaders
  │   ├── terrainrenderer.hlsl    # 地形渲染
  │   ├── shading.hlsl            # 延迟着色
  │   ├── workgraphcommon.h       # Work graph 共享定义
  │   └── shadingcommon.h         # 着色共享定义
  └── config/
      └── meshnodesampleconfig.json  # 渲染配置

imported/                # 依赖管理
  ├── CMakeLists.txt    # FidelityFX SDK fetch
  ├── patch-ffx.cmake   # FFX SDK 补丁
  └── *.patch           # 各种补丁文件

bin/                    # 运行时输出
  ├── configs/         # 配置文件
  ├── shaders/         # 编译后的 shaders
  └── D3D12/           # D3D12 资源
```

### Key Technical Details

#### Work Graphs
- 使用 D3D12 实验性功能: `D3D12ExperimentalShaderModels` 和 `D3D12StateObjectsExperiment`
- 需要在 `wWinMain` 中通过 `D3D12EnableExperimentalFeatures` 启用
- 要求硬件支持 `D3D12_WORK_GRAPHS_TIER_1_1` 或更高
- Work graph backing memory 必须按 `D3D12_WORK_GRAPHS_BACKING_MEMORY_ALIGNMENT_IN_BYTES` 对齐

#### Shader Compilation
- 使用 DXC (DirectX Shader Compiler) 而非 FXC
- Shader Model 6.8+ 用于 mesh shaders 和 work graphs
- HLSL 文件在运行时编译 (通过 `shadercompiler.cpp`)
- 所有 shader 源文件复制到 `bin/shaders/` 以便运行时访问

#### Rendering Pipeline
1. Work Graph 执行 -> 生成 G-Buffer (通过 mesh nodes)
2. Deferred Shading Compute Shader -> 从 G-Buffer 计算最终颜色
3. FSR2 -> 时域上采样
4. Tone Mapping -> 最终输出

#### Constant Buffer Sharing
`workgraphcommon.h` 使用预处理器宏在 C++ 和 HLSL 之间共享结构体定义:
```cpp
#if __cplusplus
struct WorkGraphCBData { ... };
#else
cbuffer WorkGraphCBData : register(b0) { ... }
#endif
```

### External Dependencies

#### FidelityFX SDK
- 通过 CMake FetchContent 自动下载 (版本: fsr3-v3.0.4)
- 提供 Cauldron 框架 (渲染框架)
- 提供 FSR2 实现
- 位置: `build/_deps/ffxsdk-src/`

#### Agility SDK
- 通过 `imported/update-agilitysdk.cmake` 下载
- 提供最新的 D3D12 功能
- 运行时 DLL 位于 `bin/D3D12/`

#### DirectX Shader Compiler (DXC)
- 通过 CMake 脚本下载
- 编译 HLSL 到 DXIL
- 位于 `bin/dxcompiler.dll`

### Configuration Files

#### meshnodesampleconfig.json
- 定义渲染资源 (G-Buffer targets)
- 配置渲染模块加载顺序
- 设置 GPU/CPU 资源视图池大小 (200,000 each)
- 控制深度模式和场景曝光

## Common Development Tasks

### 修改 Work Graph 逻辑
1. 编辑相关的 mesh shader: `meshNodeSample/shaders/*meshshader.hlsl`
2. 如果更改 work graph 结构，更新 `workgraphrendermodule.cpp` 中的 `InitWorkGraphProgram()`
3. Shaders 在运行时编译，因此重新构建 C++ 代码后重启应用即可

### 添加新的 Mesh Node
1. 在 `meshNodeSample/shaders/` 中创建新的 `*meshshader.hlsl`
2. 在 `workgraphrendermodule.cpp` 的 `InitWorkGraphProgram()` 中添加节点到 work graph
3. 更新 `CMakeLists.txt` 以确保新 shader 被复制到输出目录

### 调试 Shaders
- 使用 PIX for Windows (已包含 `WinPixEventRuntime.dll` 和 `WinPixGpuCapturer.dll`)
- 或使用 RenderDoc (已包含 `renderdoc` 支持)
- Shader 源文件在 `bin/shaders/` 中可用于调试

### 修改渲染配置
编辑 `bin/configs/meshnodesampleconfig.json` 或 `meshNodeSample/config/meshnodesampleconfig.json`

## Important Notes

- **仅支持 Windows DirectX 12**: 不支持 Vulkan 或其他平台
- **实验性功能**: Work Graphs 和 Mesh Nodes 是 D3D12 实验性功能，需要特定驱动支持
- **Cauldron 框架**: 大部分基础设施来自 FidelityFX Cauldron，理解其架构对深入开发很重要
- **运行时 Shader 编译**: Shaders 不是预编译的，而是在应用启动时编译，这使得 shader 开发更灵活但增加了启动时间
- **Missing Media Folder**: Cauldron 的 media 文件夹缺失，因此在 `main.cpp` 中手动跳过了某些纹理加载 (SpecularIBL, DiffuseIBL, BrdfLut)
