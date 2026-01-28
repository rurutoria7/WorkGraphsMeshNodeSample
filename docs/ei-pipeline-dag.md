# Execute Indirect Pipeline DAG

## Phase 1: Mushroom Pipeline

每个 buffer 状态是独立的节点，清楚显示 compute shader 之间如何用 buffer 传递数据。

```mermaid
flowchart LR
    subgraph Pass0["Pass 0: Clear"]
        Clear(("ClearCountersCS"))
    end

    subgraph Buffers0["After Clear"]
        Counter0[["Counter = 0"]]
        MushInst0[["MushInst = empty"]]
        MushArgs0[["MushArgs = {0,1,1}"]]
    end

    subgraph Pass1["Pass 1: Generate"]
        Generate(("GenerateInstancesCS"))
    end

    subgraph Buffers1["After Generate"]
        Counter1[["Counter = N"]]
        MushInst1[["MushInst = positions[N]"]]
    end

    subgraph Pass2["Pass 2: Finalize"]
        Finalize(("FinalizeArgsCS"))
    end

    subgraph Buffers2["After Finalize"]
        MushArgs1[["MushArgs = {N,1,1}"]]
    end

    subgraph Pass3["Pass 3: Render"]
        MushMS(("MushroomMS"))
    end

    %% Clear outputs
    Clear --> Counter0
    Clear --> MushInst0
    Clear --> MushArgs0

    %% Generate inputs/outputs
    Counter0 --> Generate
    Generate --> Counter1
    Generate --> MushInst1

    %% Finalize inputs/outputs
    Counter1 --> Finalize
    Finalize --> MushArgs1

    %% Mesh shader inputs
    MushInst1 --> MushMS
    MushArgs1 -->|"ExecuteIndirect"| MushMS
```

## 简化线性视图

```
┌─────────────────┐
│ ClearCountersCS │
└────────┬────────┘
         │ writes
         ▼
┌─────────────────────────────────────────────────┐
│  Counter = 0    MushInst = []    MushArgs = 0   │
└─────────────────────────┬───────────────────────┘
                          │ reads Counter
                          ▼
              ┌───────────────────────┐
              │ GenerateInstancesCS   │
              │ (dispatch: tiles×tiles)│
              └───────────┬───────────┘
                          │ writes
                          ▼
┌─────────────────────────────────────────────────┐
│  Counter = N              MushInst = [pos0..N]  │
└──────────┬──────────────────────────┬───────────┘
           │ reads Counter            │
           ▼                          │
   ┌───────────────┐                  │
   │ FinalizeArgsCS│                  │
   └───────┬───────┘                  │
           │ writes                   │
           ▼                          │
┌────────────────────┐                │
│ MushArgs = {N,1,1} │                │
└─────────┬──────────┘                │
          │                           │
          │ ExecuteIndirect           │ SRV (t0)
          │ (dispatch count)          │ (instance data)
          ▼                           ▼
        ┌───────────────────────────────┐
        │      MushroomWorldGenMS       │
        │   (renders N mushrooms)       │
        └───────────────────────────────┘
```

## 数据流表格

| From | Buffer | Content | To |
|------|--------|---------|-----|
| ClearCountersCS | Counter | 0 | GenerateInstancesCS |
| ClearCountersCS | MushInst | empty | (unused directly) |
| ClearCountersCS | MushArgs | {0,1,1} | (unused directly) |
| GenerateInstancesCS | Counter | N (mushroom count) | FinalizeArgsCS |
| GenerateInstancesCS | MushInst | float4[N] positions | MushroomMS |
| FinalizeArgsCS | MushArgs | {N,1,1} | ExecuteIndirect → MushroomMS |

## Barrier 位置

```
ClearCountersCS
      │
      ▼
[UAV Barrier: Counter, MushInst, MushArgs]
      │
      ▼
GenerateInstancesCS
      │
      ▼
[UAV Barrier: Counter, MushInst]
      │
      ▼
FinalizeArgsCS
      │
      ▼
[UAV Barrier: MushArgs]
[Transition: MushArgs UAV → IndirectArgument]
      │
      ▼
ExecuteIndirect(MushroomMS)
```

---

## Future: 完整管线 (所有几何类型)

```mermaid
flowchart LR
    subgraph Clear["Pass 0"]
        CS0(("ClearCS"))
    end

    subgraph AfterClear["Cleared State"]
        C0[["Counters = {0,0,0,0}"]]
    end

    subgraph Generate["Pass 1"]
        CS1(("GenerateCS"))
    end

    subgraph AfterGen["Generated State"]
        C1[["Counters = {Nm,Nf,Nb,Nt}"]]
        Mush[["MushInst[Nm]"]]
        Flower[["FlowerInst[Nf]"]]
        Bee[["BeeInst[Nb]"]]
        Terrain[["TerrainInst[Nt]"]]
    end

    subgraph Finalize["Pass 2"]
        CS2(("FinalizeCS"))
    end

    subgraph AfterFin["Finalized Args"]
        MushArg[["MushArgs={Nm,1,1}"]]
        FlowerArg[["FlowerArgs={Nf,1,1}"]]
        BeeArg[["BeeArgs={Nb,1,1}"]]
        TerrainArg[["TerrainArgs={Nt,1,1}"]]
    end

    subgraph Render["Pass 3: Render"]
        MS1(("TerrainMS"))
        MS2(("MushroomMS"))
        MS3(("FlowerMS"))
        MS4(("BeeMS"))
    end

    CS0 --> C0
    C0 --> CS1
    CS1 --> C1
    CS1 --> Mush & Flower & Bee & Terrain

    C1 --> CS2
    CS2 --> MushArg & FlowerArg & BeeArg & TerrainArg

    Terrain --> MS1
    TerrainArg --> MS1

    Mush --> MS2
    MushArg --> MS2

    Flower --> MS3
    FlowerArg --> MS3

    Bee --> MS4
    BeeArg --> MS4
```

**要点：**
- 所有几何类型共享同一个 GenerateInstancesCS（按 biome 分支生成不同类型）
- Counters 是一个 buffer，包含所有类型的计数：`{mushroom, flower, bee, terrain}`
- FinalizeArgsCS 一次性读取所有计数，写入各自的 IndirectArgs
- Render Pass 中按顺序 SetPSO + ExecuteIndirect（每种几何一次）
