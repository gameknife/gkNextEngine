---
title: "神经辐射缓存（NRC）与 Slang 神经着色底座"
category: design
status: 实施中
owner: engine/rendering
created: 2026-12-03
last_updated: 2026-12-04
---

# 神经辐射缓存（NRC）与 Slang 神经着色底座

在 PathTracing 中加入引擎的第一个神经着色器：一个**在线训练**的小型 MLP，配合多分辨率哈希网格，
作为 radiance cache 与 SHARC 并列，可以在运行时切换并做 A/B 对比。它同时搭起神经着色的底座：
设备能力、Slang MLP 前向与反向、优化器、训练数据通路和调试视图。以后其他神经特性复用这套底座，
不再各写一份。

## 1. 目标与非目标

目标：

- 作为 `IRadianceCache` 的新实现接入 PathTracing。SHARC 保持默认，`r.nrc.enable` 切到 NRC。
- 回答“值不值”：同等耗时下比较 NRC 与 SHARC 相对参考图的误差，验收标准见 §11。
- 留下可复用的部分：设备能力探测、`Shader.Neural` Slang 模块（MLP 的 CoopVec 与标量两个后端、哈希网格编码、Adam）、单元测试。

非目标：

- 价值得到证明之前，不替换 SHARC 的默认地位。
- 不做离线训练、预训练权重和数据集。所有学习都在运行时在线完成，场景加载后从零开始。
- 不触碰 PathTracingLite、SoftwareTracing 和 AmbientCube。
- 不追求跨厂商：只用 NV 扩展，其他设备继续用 SHARC（§9）。
- 神经材质、神经纹理压缩、神经降噪暂不做，理由见 §13。

## 2. 平台与工具链事实

以下内容于 2026-12-03 在开发机上用 Slang 2026.23.1 核实。升级 Slang、SDK 或驱动时，重新运行 M0 的单元测试（§11）确认。

| 项 | 事实 |
|---|---|
| GPU / 驱动 | RTX 4070（Ada），驱动 621.01，Vulkan 1.4.357 |
| 协作向量 | 驱动暴露 `VK_NV_cooperative_vector` rev 4。没有 KHR/EXT 跨厂商版本 |
| 附带能力 | 驱动支持 `VK_EXT_shader_replicated_composites`、`VK_EXT_shader_atomic_float`（`shaderBufferFloat32AtomicAdd`）、`VK_NV_shader_atomic_float16_vector`、`vulkanMemoryModel` 和 `shaderFloat16`。fp32 buffer 原子加只要设备有就开启，标量后端训练也要用它；replicated composites 和内存模型随 CoopVec 一起开启（§9） |
| Slang | `gnb.toml` 的 `[external.slang]` 固定 2026.23.1，不再用 Vulkan SDK 1.4.341.1 自带的 2026.1（见 [CMake 结构与目标维护](../guides/cmake-structure.md)）；`gk_compile_slang_shader` 按 `-target spirv` 编译 |
| 推理 | `coopVecMatMulAdd` 生成 `OpCooperativeVectorMatrixMulAddNV`，需要 `CooperativeVectorNV`、`Float16`、`VulkanMemoryModel` 和 `ReplicatedCompositesEXT` 四个 capability |
| SPIR-V 版本 | CoopVec 模块只能是 SPIR-V 1.6：指定 `spirv_1_5` 时 slangc 会隐式升级（E41012）。1.6 需要 Vulkan 1.3。桌面 instance 因此请求 `min(加载器版本, 1.3)`（`Instance::ApiVersion()`），Android / iOS 仍是 1.2；其余 shader 都是 1.5 |
| 训练 | `coopVecMatMul`（`transpose = true`，`TrainingOptimal`）、`coopVecOuterProductAccumulate`（可累加到 Float32 矩阵）和 `coopVecReduceSumAccumulate` 都能编译并通过 spirv-val，额外需要 `CooperativeVectorTrainingNV` |
| 自动微分 | `CoopVec<T, N>` 在 2026.23.1 里已是 `IDifferentiable`，但 `coopVecMatMulAdd` 等矩阵操作不可反向微分（E41022）。MLP 的反向传播仍须手写（§10） |
| Slang `neural` 模块 | `import slang.neural;`，编译要加 `-experimental-feature`。提供 `FFLayer`、激活函数和 `PermutoEncoder`；向量后端有标量的 `InlineVector`，和用 KHR cooperative matrix 模拟协作向量的 `WaveTangledVector`；训练走 `bwd_diff`。**不使用**，原因见下 |
| 运行时能力 | 由 `Vulkan::ProbeCooperativeVector` 实测（vulkaninfo 不打印这些）：`cooperativeVectorTraining` 为真；训练累加 fp32、fp16 都支持；`maxCooperativeVectorComponents` 1024；supported stages 含 compute。`vkGetPhysicalDeviceCooperativeVectorPropertiesNV` 列出 16 个组合：**唯一的浮点组合是 f16/f16 × f16 + f16 → f16**，标记为可转置；其余是 13 个 s8/u8（含 packed）× s8/u8 + s32 → s32 的整数组合，以及 2 个 f16 输入 × e4m3 / e5m2 矩阵 + f16 → f16 的 fp8 组合。没有 fp32 矩阵的推理组合 |
| 组合的 `transpose` 字段 | 表示这个组合的矩阵**还可以**转置使用，不是另外一条只能转置的组合。所以前向（不转置）和反向（`dx = Wᵀ dy`）共用上面那一条 f16 组合 |

**为什么不用 `slang.neural`。** 用它写了 32 → 64 → 64 → 16 的 MLP 和一个训练步来实测：

- 试过的两个向量后端都不走 `VK_NV_cooperative_vector`，用不上驱动的 CoopVec 训练指令和 TrainingOptimal 布局。
- 训练代码膨胀：一个训练步编译出 1.8–18 MB SPIR-V（`InlineVector` fp32 1.79 MB，`WaveTangledVector` fp16 1.86 MB，
  `WaveTangledVector` fp32 18.2 MB）。作为对照，引擎全部 77 个 shader 合计 7.05 MB；同一网络只做推理是 39 KB。
- 梯度靠原子累加：
  - `InlineVector` 对每个权重做一次 fp32 `atomicAdd`；
  - fp16 `WaveTangledVector` 需要 `AtomicFloat16AddEXT`（`VK_EXT_shader_atomic_float2`），本机驱动不提供；
  - fp32 `WaveTangledVector` 又引入了 `SPV_NV_cooperative_matrix2`。
- 模块仍是实验性的。
- 有一点值得留意：`WaveTangledVector` 的推理只依赖 `SPV_KHR_cooperative_matrix`，是跨厂商的（§13）。

## 3. 为什么从 radiance cache 入手

**SHARC 的局限正好是神经网络的长处。**

- 本引擎编译 SHARC 时用的是 `SHARC_ENABLE_SH_ENCODING 0`。每个哈希体素只存一个与方向无关的辐射值，
  体素尺寸随相机距离分级。
- 结果是三个限制：
  - 查询只能用在粗糙表面上（`r.sharc.queryRoughnessMin` 默认 0.35，排除反射和金属命中）；
  - 体素边界处有块状感；
  - 薄墙和墙角会漏光。
- NRC 以（位置哈希特征、入射方向、法线、粗糙度、反照率、金属度）为输入，天然与方向相关，
  并在空间上连续插值。

**接入成本低，因为通道都已存在。**

- `PathTracingRenderer.slang` 的 `Render<TCache : IRadianceCache>` 已经对缓存泛型化。
- 更新、解析、查询三段 pass，5×5 旋转稀疏像素，以及 `MultiBounceIntensity` / `IndirectIntensity`
  的约定，都已经为 SHARC 写好。
- NRC 的新代码集中在网络本身。

**可以度量。** 同一套 pass 结构只换缓存实现，误差与耗时直接可比（§11）。

## 4. 总体结构

```
PathTracingRenderer::Render
  r.nrc.enable 关闭或设备不支持：
    sharc update → sharc resolve → sharc query                (现状，不变)
  r.nrc.enable 开启且设备支持：
    Core.NrcTrainSample   仅主视图：稀疏像素训练路径 → 训练记录（特征 + 目标辐射）
    Core.NrcTrain         每条记录：编码 → 前向 → loss → 反向 → 梯度
                          MLP 梯度：TrainingOptimal fp32；哈希特征梯度：fp32 atomic
    vkCmdConvertCooperativeVectorMatrixNV    MLP 梯度 → row-major fp32
    Core.NrcOptimize      逐元素 Adam（row-major fp32 主权重 + 哈希特征）+ 推理权重 EMA
    vkCmdConvertCooperativeVectorMatrixNV    EMA 权重 → fp16 InferencingOptimal / TrainingOptimal
    Core.NrcQuery         主路径追踪，FNrcQueryCache 截断，并在 bounce 循环后统一推理
  ReSTIR spatial shade、sample post chain：不变
```

- **资源归属**：
  - `PathTracingRenderer` 持有 `FNrcState`，与 `sharc_` 并列。场景或 generation 变化时整体重置，
    规则与 SHARC 的 `ownerScene` / `ownerSceneGeneration` 相同。网络随场景从零开始学。
  - 训练只在主视图进行；其他视图只用当前权重查询。原因是：多视图训练会成倍增加成本，
    同一帧多次更新同一组权重也有竞争。
- **Shader 侧寻址**：
  - `FTracingExtras` 增加一个 `uint64_t NrcResources` 字段，指向 NRC 自己的地址表
    （记录缓冲、计数器、权重、哈希表、参数）。
  - `GPUScene` 的 128 字节 push constant 不动。
  - `FTracingExtras` 由 C++ 直接 include `BasicTypes.slang` 共享。加字段后结构体从 64 字节变为
    80 字节（`ALIGN_16`），`PathTracingRenderer.cpp` 和 `RestirDI.cpp` 里的 `static_assert` 要同步修改。
  - 可用性判断沿用现有规则：看字段是否非零，而不是看表指针。

## 5. `IRadianceCache` 接口改动

NRC 需要 SHARC 不需要的信息：每个顶点的入射方向和材质，以及一个 warp 重聚点。接口改为：

```slang
[mutating] bool OnSurfaceHit(Vertex vertex, float3 incomingDir, float3 directLighting, inout uint4 randomSeed);
[mutating] bool TryQueryRadiance(Vertex vertex, float3 incomingDir, bool hitReflect, bool hitMetal,
                                 uint bounce, float segmentLength, out float4 radiance);
// 新增：每个样本的 bounce 循环结束后调用一次；Null / SHARC 为空实现
[mutating] void ResolvePending(inout float4 rayColor);
```

- `RecordSurfaceHit` 和发光终止点两处调用，本来就持有 `vertex` 与入射方向，直接传入即可。
  SHARC 实现只读 `vertex.Position` / `vertex.Normal`。
- Slang 会对缓存参数单态化，多出的参数在 Null 和 SHARC 路径上编译后没有任何开销。
- **约束**：这次改动单独成为一个提交。SHARC 与 Null 路径的输出必须不变，
  `gkNextVisualTest` 中 PathTracing 场景的 baseline 不能变化。

## 6. 网络与编码

初始配置。所有数字都是 M2 的调参起点，不是结论：

| 项 | 初值 | 说明 |
|---|---|---|
| 位置编码 | 多分辨率哈希网格：L = 10 级，每级 F = 2 个特征，每级 T = 2^16 项（`r.nrc.hashTablePow2`） | 世界空间，三线性插值。格尺寸从 `r.nrc.coarsestCell`（16 m）到 `r.nrc.finestCell`（0.1 m）按几何级数分布：第 l 级每米 `coarsestScale · levelGrowth^l` 格，`levelGrowth = (16 / 0.1)^(1/9) ≈ 1.758`。所有级都哈希（世界无界，没有 instant-ngp 粗级的直接索引），哈希是 instant-ngp 的三素数异或。表为 fp32，每级 512 KiB，共 5 MiB |
| 其他输入 | 入射方向 3、法线 3、粗糙度 `1 − e^(−r)` 1、diffuse albedo 3、金属度 1 | 共 11 维，加上 20 个哈希特征为 31，补零到 32。材质读取方式与 `SharcMaterialRoughness` 相同 |
| MLP | 32 → 64 → 64 → 64 → 16 | 隐层 ReLU，输出层线性，只用前 3 个输出，使用时取 `max(0, ·)`。约 1.15 万参数 |
| 精度 | 前向 fp16；MLP 梯度 fp32 累加；主权重和 Adam 状态 fp32 | fp32 训练累加是开启条件（§9），不做 fp16 累加的回退。fp16 累加加 loss scaling 只作为 M3 的性能实验 |
| 损失 | 相对 L2：`(ŷ − y)² / (sg(ŷ)² + ε)`，ε = 1e-2（与 instant-ngp、NRC 相同），按通道平均 | 防止高亮样本主导梯度 |
| 优化器 | Adam，初值参考 instant-ngp（lr ≈ 1e-2，β1 = 0.9，β2 = 0.99） | 哈希特征用 lazy 更新：梯度为零的项本帧不动，避免没被看到的区域漂移 |
| 推理权重 | 主权重的 EMA（衰减 0.99） | 压时域闪烁；M2 用开关对比确认收益 |

**学习目标**：NRC 学习的量必须与 SHARC 在 `TryQueryRadiance` 返回、并被乘进 `RayColor` 的量逐项一致。

- 两者由同一组 `OnSurfaceHit` / `OnSegmentThroughput` / `OnMiss` 回调累积。
- `MultiBounceIntensity` 对段吞吐的加权与 `FSharcUpdateCache` 相同；`IndirectIntensity` 只在查询命中时乘入。
- 这样 A/B 比较的只是缓存本身。
- NRC 论文中“除以反照率”的分解，作为 M2 的对比项再决定。

**参数布局**：MLP 的权威状态是 row-major fp32（主权重、m、v、EMA）。

- `vkCmdConvertCooperativeVectorMatrixNV` 是唯一的布局转换入口，负责转出 fp16 InferencingOptimal / TrainingOptimal
  副本，以及把 TrainingOptimal 梯度转回 row-major。
- Adam 只处理同一种布局的数组，不依赖不透明布局的内部排列。
- MLP 参数只有约 1 万个，每帧转换的开销可以忽略。
- 转换只能收窄精度（fp32 → fp16），不能放宽。所以梯度矩阵存成 **fp32** TrainingOptimal，换回 row-major 时仍是 fp32，
  直接落进与参数同布局的 flat 梯度数组；fp16 的副本也只能往返回 fp16 row-major。
- 偏置不经过转换：反向时 `coopVecReduceSumAccumulate` 直接累加到 flat 梯度数组里偏置的位置；推理和训练用的
  fp16 偏置由一个小 pass（`CoopVecMlp::PackBias`）从 fp32 参数写出。
- 转换的源与目的地址都必须 64 字节对齐。参与转换的缓冲用 `BufferAllocationOptions::MinAlignment = 64` 分配
  （VMA 的子分配默认只保证 16 字节）。flat 布局里第 l 个矩阵的起点是前面各层 `Out × (In + 1)` 之和，
  除最后一层外各层输出宽是 32 的倍数时，它在 fp32 和 fp16 下都落在 64 字节边界上；NRC 的 64 宽层满足这一点。
- 每个训练步的顺序：训练 pass（fp16 TrainingOptimal 权重）→ 梯度矩阵转回 flat fp32 梯度，`vkCmdFillBuffer` 清零梯度矩阵
  → Adam（与标量后端同一个 pass）→ 参数转成 fp16 TrainingOptimal 并写 fp16 偏置。推理前再把参数转成
  InferencingOptimal。转换在只有 sync2 才有的 `CONVERT_COOPERATIVE_VECTOR_MATRIX` stage 执行；引擎没开 sync2，
  sync1 barrier 用 `ALL_COMMANDS` 覆盖它。

## 7. 训练数据

- **像素选择**：沿用 SHARC 的 5×5 旋转 tile（`ShouldShadePixel`）。SHARC 的 tile 单位是 8×4 像素块，也就是
  一个 32 lane 的 wave，不是单个像素：逐像素挑选时几乎每个 wave 都有零星活跃 lane 跑完整路径，比例降到 25%
  耗时只降约四分之一。NRC 改 tile 时也要按 wave 大小的块挑。比例 `r.nrc.trainSampleRatio` 默认 3%。
- **记录上限**：`r.nrc.maxTrainRecords` 默认 65536。超出上限的记录丢弃，并计入统计。
- **路径状态**：每条训练路径最多记录 `kNrcMaxTrainVertices`（6）个顶点。
  - 命中时立即用原子计数申请记录槽，写入特征。
  - 路径内的寄存器只保留槽号、累计辐射和吞吐，以降低寄存器压力。
  - 路径结束后从后往前回填每个记录的目标辐射。
- **自训练**：训练路径因最大长度或俄罗斯轮盘终止时，以 15/16 的概率用上一帧的推理权重补上尾部辐射，
  让网络学到多次反弹；剩下 1/16 不补，作为无偏子集，防止偏差自我强化。
- **路径设置**：训练路径与 `Core.SharcUpdate` 相同：`RestirPrimary = false`，`SecondaryDirectMode = 2`，
  `UseAmbientCubeTerminal = false`，`SampleDownscale = 2`。ReSTIR 的样本是相关的，同样不能喂给 NRC。
- **训练步数**：每帧一步，样本即全部记录。分成多个 minibatch、每帧多步的做法放到 M3 评估。

## 8. 查询与推理

- **查询条件**：
  - 起步时与 `FSharcQueryCache::CanQueryAtBounce` 一致：`r.nrc.queryMinBounce` 默认 1；
    排除 Dielectric 和 DiffuseLight；粗糙度不低于 `r.nrc.queryRoughnessMin`（默认 0.35）；
    排除 hitReflect / hitMetal。
  - “段长 ≥ 局部格尺寸”这条规则改用哈希网格的最细格尺寸。
  - 放宽到光泽面，是 NRC 相对 SHARC 的主要预期收益之一，在 M2 单独度量。
    NRC 论文的路径展开（spread）截断启发式也作为 M2 的对比项。
- **推理时机**：
  - `FNrcQueryCache::TryQueryRadiance` 在这里只记录特征、返回单位辐射并终止路径，**不在 bounce 循环内推理**。
  - 真正的推理在 `ResolvePending` 里统一执行，这里是 bounce 循环结束、warp 重聚的位置。
    没有待处理查询的线程用占位输入陪同执行，然后丢弃结果，保证 CoopVec 在一致的控制流里运行。
  - `sampleMultiplier` 逐像素不同，样本循环本身就不一致；CoopVec 规范允许这种情况，只是损失一些效率。
    实测不够时再考虑把查询压缩成独立的推理 pass（M3）。
- **调试视图** `r.nrc.debugMode`：
  - 1：在主命中点直接显示网络预测，不追踪路径，看网络实时学到的辐射场；
  - 2：查询命中或未命中；
  - 3：训练样本密度；
  - 4：左半屏 SHARC、右半屏 NRC。两个缓存同时训练，开销翻倍，只用于调试。

## 9. 设备能力与回退

- **开启条件**：以下能力都满足时才开启，缺任何一项都整体关闭。
  - instance 与设备的 API 版本都不低于 1.3（CoopVec 模块是 SPIR-V 1.6，见 §2）。桌面 instance 改为请求
    `min(加载器版本, 1.3)`，Android / iOS 维持 1.2；
  - `VK_NV_cooperative_vector`，特性位 `cooperativeVector` 与 `cooperativeVectorTraining` 都为真；
  - `cooperativeVectorSupportedStages` 包含 compute；
  - `cooperativeVectorTrainingFloat32Accumulation`（梯度矩阵是 fp32，§6）；
  - `vulkanMemoryModel` 与 `vulkanMemoryModelDeviceScope`；
  - `shaderFloat16`，以及 `storageBuffer16BitAccess`（shader 要把 fp16 偏置写进 buffer）；
  - `VK_EXT_shader_replicated_composites`；
  - `VK_EXT_shader_atomic_float` 的 `shaderBufferFloat32AtomicAdd`。
- **组合检查**：通过 `vkGetPhysicalDeviceCooperativeVectorPropertiesNV` 确认 f16/f16 × f16 + f16 → f16 组合可用，
  并且可转置（反向要用）。
- **实现位置**：探测与开启写在 `Engine/Vulkan/CooperativeVector.{hpp,cpp}`。`VulkanBaseRenderer::SetPhysicalDevice`
  调 `ProbeCooperativeVector` 把结果记进 `caps_.cooperativeVector`，`SetPhysicalDeviceImpl` 用
  `NeuralShadingFeatures` 把扩展与特性链进 `vkCreateDevice`（另外开 `vulkanMemoryModelDeviceScope`，设备级
  原子需要它），设备建好后加载矩阵转换函数 `CooperativeVectorProcedures`。调用方用 `SupportsNeuralShading()`
  判断。fp32 buffer 原子加另由 `ProbeBufferFloat32AtomicAdd` 探测、只要设备有就开启，用
  `SupportsBufferFloat32AtomicAdd()` 查询：标量后端训练只需要它，不需要 CoopVec。Engine 自己的能力（ray query、shader clock）都在这里开启；`IDeviceCreationAugmenter` 是给 Module
  用的扩展点，而 NRC 的使用方 PathTracingRenderer 在 Engine 里。
- **日志**：启动时打一行 `[Neural] cooperative vectors on: …` 或 `off: <第一个不满足的条件>`；`--hwquery`（默认开启）
  时再打一行 `[Neural] combinations: …` 列出设备的全部组合；没有 fp32 buffer 原子加时另打一行说明不能训练。`--forcenoneural` 在支持的设备上也强制关闭，用来跑回退路径。
- **回退**：设备不支持时忽略 `r.nrc.enable`，打一次 warning，继续使用 SHARC。Android 与 SHARC 一样排除在外。
- **标量后端**：同一个 `NeuralMlp` 模块的标量实现，在 v0 中**不作为发布路径**，用途有三个：
  - 让单元测试能在任何有 fp32 buffer 原子加的设备上运行；
  - 作为 CoopVec 后端的正确性参照；
  - 测量 tensor core 带来的加速倍数（M3）。
- **后端选择**：由入口文件决定。每个 NRC 入口有 CoopVec 版和 `*Scalar` 版两个薄文件，共用同一个模块。
  不在运行时分支。

## 10. 代码组织与预算

- **Shader**：
  - `assets/shaders/common/NeuralMlp.slang`：MLP 前向和反向、两个后端、Adam、相对 L2 loss。与 NRC 无关，供以后复用。
    它属于 `Shader/Neural.slang` 模块，shader 用 `import Shader.Neural;` 引入。已有的部分：
    - `ScalarMlp<In, Hidden, HiddenLayers, Out>`：`Forward`（留下各隐层激活 `Trace`）、`Evaluate`、`Backward`
      （累加参数梯度，并返回对输入的梯度，供有参数的编码继续反传）。参数是一整块 row-major fp32，逐层
      “权重矩阵 + 偏置”，梯度与 Adam 的两个矩用同一布局；
    - `AccumulateGradient`：先 `WaveActiveSum`，每个 wave 只做一次 fp32 原子加；
    - `RelativeL2Loss` 是 `[Differentiable]` 的，stop-gradient 的分母由单独的 `no_diff` 参数 `reference` 传入
      （训练时传预测值本身）；`RelativeL2LossBackward` 用 `bwd_diff` 求对预测的梯度；
    - `AdamStep` / `AdamSettings`：逐元素 Adam，带偏差修正，`gradientScale` 把累加的梯度换成批平均。
    - `CoopVecMlp<In, Hidden, HiddenLayers, Out>`：与 `ScalarMlp` 同形的 CoopVec 后端，层宽必须是 8 的倍数。
      输入输出是 `CoopVec<half, N>`。权重不是指针参数，而是两个描述表：
      - `CoopVecMlpWeights`：矩阵 pack 的地址、fp16 偏置的地址、每个矩阵在 pack 里的偏移；
      - `CoopVecMlpGradients`：fp32 梯度矩阵 pack 的地址、flat fp32 梯度数组的地址、偏移。
      `Evaluate` 读 InferencingOptimal，`Forward` / `Backward` 读 TrainingOptimal；`Backward` 返回对输入的梯度。
      `PackBias` 每线程写一个 fp16 偏置。
      Slang 的 CoopVec 指针重载接收 `void*`、不带偏移参数，偏移要先加到 `uint64_t` 地址上；
      用 `uint8_t*` 做指针运算会引入 Int8 capability。
  - `assets/shaders/common/NeuralHashGrid.slang`：多分辨率哈希网格，同属 `Shader/Neural.slang` 模块，与 NRC 无关。
    - `HashGridParams`：表与梯度表的指针、`tableMask`、`coarsestScale`、`levelGrowth`。第 l 级占第
      `l · T` 起的 T 项，每项两个 fp32 特征；梯度表同布局。
    - `HashGridEncoding<Levels>`：`Encode` 输出 `float2 features[Levels]`；它是 `[Differentiable]` 的，但点的位置
      是 `no_diff`，只对表求导（NRC 不需要对位置的梯度）。`Backward(grid, position, dFeatures)` 就是
      `bwd_diff(Encode)`，把表的梯度累加进梯度表。
    - 读表是一个带 `[BackwardDerivative]` 的函数，它的导数是对梯度表同一项的 fp32 原子加。这样插值的反传完全由
      Slang 生成，读表之外不写任何梯度代码。
  - `assets/shaders/common/NeuralMlpTest.slang`：两个测试 shader 共用的任务、采样、编码、push constant 和 Adam pass。
  - `assets/shaders/common/Nrc.slang`：NRC 专用的部分：输入的拼装、训练记录格式、`FNrcTrainCache` / `FNrcQueryCache`。
  - 入口：`Core.NrcTrainSample`、`Core.NrcTrain`、`Core.NrcOptimize`、`Core.NrcQuery`，每个都有对应的 `*Scalar` 入口。
- **C++**：
  - `Engine/Vulkan/CooperativeVector.{hpp,cpp}` 的布局转换属于底座：
    - `CooperativeVectorMatrixPack`：给定一组矩阵（行 = 输出、列 = 输入、在 flat 数组里的起点）、分量类型和布局，
      用 null dst 查询每个矩阵的大小，按 64 字节对齐排进一块 pack，`Offsets()` 交给 shader；
    - `RecordFromRowMajor` / `RecordToRowMajor` 在命令缓冲里转换；
    - `NeuralMlpMatrices` 给出 `NeuralMlp.slang` flat 布局的矩阵表。
  - `MemoryAllocationRequest::minAlignment` / `BufferAllocationOptions::MinAlignment`：提高单个缓冲的分配对齐，
    转换用的缓冲需要它。
  - `src/Engine/Rendering/PathTracing/NeuralRadianceCache.{hpp,cpp}` 负责缓冲区、布局转换和 dispatch；
    `PathTracingRenderer` 只负责调用它。
  - Engine 目前约 43.1k / 50k 行，NRC 的 C++ 部分控制在 800 行以内。
  - 放在 Engine 而不是做成 Module：缓存是在 `PathTracingRenderer::Render` 内部选择的，
    抽出一个扩展点的代价比它能省下的更大。
- **配置**：CVar 用 `r.nrc.*` 前缀，用户设置 `NrcEnable` 等字段与 `Sharc*` 并列放在 `UserSettings.hpp`。
- **自动微分的分工**：
  - MLP 反向传播手写，只用三个 CoopVec 操作：
    `dx = Wᵀ·dy`（`coopVecMatMul` 转置）、`dW += dy·xᵀ`（`coopVecOuterProductAccumulate`）、
    `db += dy`（`coopVecReduceSumAccumulate`）。
  - 哈希网格插值、输入编码和 loss 这些标量部分用 Slang 的 `[Differentiable]` / `bwd_diff`，
    不手写梯度，并用单测校验（§11 测试 3）。
  - 两段在输入处接上：`CoopVecMlp::Backward` 返回对输入的梯度，前 20 维转成 fp32 交给
    `HashGridEncoding::Backward`。
  - Slang 2026.23.1 已让 `CoopVec` 成为 `IDifferentiable`，但矩阵操作本身还不可微。等 `coopVecMatMulAdd`
    有了反向导数，手写的反向传播再改为自动生成。

## 11. 验证与验收

**单元测试**（`gkNextUnitTests`，tag `[Neural]`，使用 `EngineTestFixture`）：

1. 用 MLP 拟合一个二维函数：两个后端都要在 N 步内把 loss 降到阈值以下；
2. 在相同权重下，CoopVec 与标量后端的前向输出在 fp16 容差内一致；
3. 梯度正确（标量 fp32）：
   - loss：`bwd_diff` 的梯度与中心有限差分一致；
   - 哈希网格：64 个随机点（100 m 见方、避开格面）在随机表上的特征，以及 `bwd_diff` 累加出的梯度表，与测试里的
     CPU 实现（`FNeuralHashGrid`）逐项比较。梯度表还要沿一个随机方向，与 GPU 编码的中心差分比较。
     编码对表是线性的，逐项做有限差分只会重算一遍插值权重，所以逐项比较用独立的 CPU 实现，
     有限差分只做方向导数；
4. 布局转换往返（row-major → optimal → row-major）结果不变：fp16 InferencingOptimal、fp16 TrainingOptimal 与原数据的
   fp16 值逐位相同（测试数据本身取 fp16 可精确表示的值），fp32 TrainingOptimal 逐位相同。

设备不支持时，只跳过 CoopVec 相关测试，并输出说明；没有 fp32 buffer 原子加的设备上标量测试也跳过。

4070 实测，测试 1 的设置：32 → 64 → 64 → 64 → 16，每步 4096 个样本，Adam lr 1e-2，1000 步。

| | 留出集相对 L2（从 5.4 起） | 1000 步耗时 | 单步 | 阈值 |
|---|---|---|---|---|
| 标量 | 2e-4–2.8e-3（26 次） | 2.3 s | 约 2.3 ms | 1e-2 |
| CoopVec | 1.7e-4–1.9e-3（20 次，中位数约 4e-4） | 0.072–0.075 s | 约 0.072 ms | 2e-2 |

- 原子累加的顺序不固定，最后一步的抖动决定落点，所以留出集误差有一个数量级的散布。
- 每步含训练、梯度转换、Adam 与权重转换，CoopVec 比标量快约 32 倍。这是 MLP 单独的倍数；
  M3 要量的是 NRC 训练 pass 在整帧里的倍数。
- 测试 2 用初始权重比较 1024 个点的全部 16 个输出，最大差值是容差的 0.46。
- pack 大小（NRC 形状）：fp16 InferencingOptimal 22528 字节，fp16 TrainingOptimal 43008 字节，
  fp32 TrainingOptimal 45056 字节；flat fp32 参数 45888 字节（11472 个）。
- 测试 3 的哈希网格部分，测试 64 个点共写到梯度表 9014 个 float（上限 10240，粗级有共用的角）：
  - 与 CPU 实现比，特征最大误差 1.1e-7，梯度最大误差 5.4e-8，阈值都是 1e-5；
  - 中心差分与方向导数相差 8.6e-8，容差是方向导数的 1e-3（7.7e-3）；
  - 把反向的写入位置故意错开一项时，两项检查都失败。

**接口改动**：§5 的改动提交后，`gkNextVisualTest` 中 PathTracing 场景的 baseline RMSE 不变。

**质量**：

- 在等耗时条件下比较三种配置：无缓存、SHARC、NRC。
- 参考图是关闭缓存、高 spp 渐进累积的 PathTracing。
  注意不是 `IsOfflineProgressivePathTracing` 的 Lite 路径，两者着色不同。
- 误差沿用 `gkNextVisualTest` 已有的 RMSE 计算。
- 场景至少三类：封闭室内（漏光）、光泽地面加漫反射墙（方向相关的间接光）、一张 NextDayz 地理地图（世界尺度与哈希冲突）。

**性能**：

- 每个 pass 用 `SCOPED_GPU_TIMER("nrc …")` 计时，与 SHARC 三段 pass 的合计比较（4070，1080p）。

**价值成立的标准**：

- NRC 合计耗时不超过 SHARC 合计加 1.5 ms；
- 并且在同等耗时下，三类场景里至少两类的误差低于 SHARC。

不满足时，NRC 保留为调试实验，并在本文写明原因；SHARC 继续作为默认。

## 12. 落地顺序

执行计划（编号、完成标准、每步要运行的命令）见 [神经辐射缓存（NRC）实施计划](../plans/neural-radiance-cache-plan.md)。

- **M0 底座**：桌面 Vulkan 1.3 instance、设备能力与 `[Neural]` 日志、`NeuralMlp.slang` 两个后端、§11 的四个单元测试。不改动渲染。
- **M1 训练旁路**：§5 接口改动（单独提交、SHARC 不变），训练样本、训练与优化三个 pass，`r.nrc.debugMode 1`。
  这一步能看到网络实时学到的场景光照，以及移动光源后的重新适应，但不影响最终画面。
- **M2 查询与评估**：`Core.NrcQuery` 与 `ResolvePending`，按 §11 做等耗时对比和调参，决定默认值与放宽查询条件。
- **M3 性能**：NRC 各 pass 在 CoopVec 与标量后端下的耗时倍数（MLP 单独的倍数已在 M0 量过，§11）、minibatch 数、
  fp16 累加、哈希表梯度的 wave 内合并、查询压缩 pass（视 M2 的测量结果而定）。

## 13. 风险、未决项与不选的方向

风险与未决：

- **设备覆盖**：fp32 训练累加和 fp16 可转置组合已在 4070 上确认（§2），并设为开启条件（§9）。
  缺少其中任一项的设备整体回退到 SHARC，不做 fp16 累加的反向传播。
- **大世界**：NextDayz 地图有 1–5 km，世界空间哈希网格可能冲突严重，最细格也可能不够。
  备选方案是参考 SHARC，按相机距离分级。fp32 位置本身够用：5 km 处最细级的格坐标约 5 万，舍入只有 0.4% 格。
- **哈希表梯度的原子争用**：每个训练样本对表做 160 次 fp32 原子加（10 级 × 8 角 × 2 特征）。粗级的格有 16 m，
  一帧 6.5 万个样本里大量落在同一批项上。N1-4 先实测训练 pass 的耗时；不够快时，在 wave 内把同一项的梯度先合并再加
  （M3）。
- **时域稳定性**：在线训练会引入闪烁，可用的手段是 EMA、学习率、每帧步数；与 DLSS-RR 和时域滤波的相互作用要在 M2 观察。
- **确定性**：原子累加的顺序不固定，开启 NRC 后画面不能逐位复现。
  `gnb shot` / `gnb validate` 的 baseline 默认不开 NRC；NRC 自己的视觉测试需要容差。
- **扩展变化**：NV 扩展将来可能被 KHR/EXT 版本取代。扩展名、特性结构和函数指针集中在
  §9 的探测代码与 `NeuralRadianceCache` 两处。

不选的方向（不是“永远不做”，而是不适合作为起点）：

- **神经材质**（例如用 MLP 拟合 Disney BRDF）：本引擎的 BSDF 是 Lambert 加 GGX 的解析式，本来就很便宜，
  换成 MLP 只会更慢、更不准。只有引入了昂贵的分层材质或测量材质之后才有意义。
- **神经纹理压缩**：需要离线训练管线；而主要材质是程序化的 SCAD print，收益很难展示。
- **神经降噪**：依赖数据集和长时间离线训练。
- **Slang `neural` 模块**：见 §2 的实测。Slang 升级时重新评估。它的 `WaveTangledVector` 推理基于 KHR cooperative
  matrix，将来若要在非 NV 设备上跑 NRC 推理，可以作为参考。

## 参考

- T. Müller et al., *Real-time Neural Radiance Caching for Path Tracing*, SIGGRAPH 2021.
- T. Müller et al., *Instant Neural Graphics Primitives with a Multiresolution Hash Encoding*, SIGGRAPH 2022.
- NVIDIA RTXNS（RTX Neural Shaders）示例：CoopVec 训练与矩阵布局转换的参考实现。
- Vulkan `VK_NV_cooperative_vector` 规范。
- 本仓库：[GI 缓存与体素资源](gi-cache-architecture.md) ·
  [Tracing Direct Lighting 与 ReSTIR DI](pathtracing-restir-design.md)
