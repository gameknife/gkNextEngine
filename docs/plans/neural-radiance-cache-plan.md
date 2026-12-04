---
title: "神经辐射缓存（NRC）实施计划"
category: plan
status: 实施中
owner: engine/rendering
created: 2026-12-03
last_updated: 2026-12-04
---

# 神经辐射缓存（NRC）实施计划

按 [神经辐射缓存（NRC）与 Slang 神经着色底座](../designs/neural-radiance-cache-design.md) 实施。
本文只写还没做完的部分：每完成一项就把它从这里删掉或改成下一步；全部完成后，仍然有价值的结论并回设计文档，
再删除本文件。

- **编号**：`N<里程碑>-<序号>`。一项一个提交，提交信息带编号并写明跑过哪些检查，例如 `nrc: probe cooperative vector caps (N0-3)`。
- **M0 写到可以直接开工的粒度**。M1–M3 只列出项和完成标准，M0 完成后再展开，因为它们依赖 M0 的实测。

## 每项合入前的检查

| 检查 | 命令 | 通过标准 |
|---|---|---|
| 构建 | `gnb.bat build`（默认 `gkNextRenderer` + `gkNextUnitTests`） | 通过 |
| 神经单测 | `out/build/windows/bin/gkNextUnitTests.exe "[Neural]"` | 全部通过，或在不支持的设备上带说明跳过 |
| 全量单测 | `out/build/windows/bin/gkNextUnitTests.exe` | 不新增失败。基线见下 |
| validation 下的 GPU 单测 | `GK_TEST_VULKAN_VALIDATION=1 out/build/windows/bin/gkNextUnitTests.exe "[GPU]"` | 除基线外没有失败；validation 报错会让对应用例失败 |
| smoke | `gnb.bat validate --all --tag smoke` | 13/13 |
| 行数 | `gnb.bat loc` | Engine 低于 50k；NRC 的 C++ 合计不超过 800 行（设计 §10） |

**全量单测的已知失败基线**（N0-6 合入时，619 个用例中 8 个失败，都与 NRC 无关。其中 6 个带 `[GPU]` tag：物理推进的 5 个和 `Terrain walkability`）：

- 物理推进：`Physical Simulation of Static Body Visibility`、`SetBodyVelocity Reactivates Resting Dynamic Body`、
  `Dynamic Physics Offset Uses Local Space`、`Wheeled vehicle suspension and drivetrain telemetry`、
  `Geo city walkability: streets connect, towers block, harbour is off limits`；
- 缺生成数据：`Terrain walkability: river blocks, bridge connects`、`Geo POI sidecars describe places inside their tile`；
- 翻译表：`NextDayz translations cover item descriptions and preserve format contracts`。

这些用例被修好后，从基线里删掉。

## 开工前已确认、影响计划的事实

- **CoopVec shader 只能是 SPIR-V 1.6。**
  - 用 Slang 2026.23.1 加 `-profile spirv_1_5` 编译 CoopVec，slangc 会隐式升级到 1.6（警告 E41012）。
  - spirv-val 在 Vulkan 1.2 语义下拒绝 1.6 的模块。
  - 桌面 instance 已在 N0-1 升到 1.3（`Engine.cpp` 的 `CreateRenderer`，版本可用 `Instance::ApiVersion()` 查询）；
    Android / iOS 仍是 1.2。其余 shader 都是 1.5。
  - N0-3 的开启条件因此包括 instance 与设备的 API 版本都 ≥ 1.3。
- **设备能力已能查询（N0-3）。** `Engine/Vulkan/CooperativeVector.{hpp,cpp}` 探测并开启 CoopVec；
  `VulkanBaseRenderer` 提供 `SupportsNeuralShading()`、`CooperativeVector()`（`CooperativeVectorCaps`）和
  `CooperativeVectorFunctions()`（`vkCmdConvertCooperativeVectorMatrixNV` / `vkConvertCooperativeVectorMatrixNV`）。
  `--forcenoneural` 强制关闭。4070 的实测结果写在设计 §2，对后面几项有影响的是：
  - 浮点组合只有一条 f16/f16 × f16 + f16 → f16，前向和转置反向都用它（组合的 `transpose` 字段表示“还可以转置”）。
    没有 fp32 矩阵的推理组合，fp32 只能用在训练累加上；
  - fp32、fp16 训练累加都支持；N0-5 起 fp32 累加和 `storageBuffer16BitAccess` 都是开启条件；
  - `maxCooperativeVectorComponents` 是 1024，NRC 的 64 宽层远低于它。
- **fp32 buffer 原子加单独开启（N0-4）。** `ProbeBufferFloat32AtomicAdd` 探测，`NeuralShadingFeatures` 只要设备有就开启，
  不依赖 CoopVec；查询用 `SupportsBufferFloat32AtomicAdd()`。标量后端和测试 shader 都要它，没有时测试 `SKIP`。
- **标量后端已就绪（N0-4）。** `import Shader.Neural;` 得到 `ScalarMlp<In, Hidden, HiddenLayers, Out>`
  （`Forward` / `Evaluate` / `Backward`，`Trace` 存隐层激活）、`AccumulateGradient`、`RelativeL2Loss` /
  `RelativeL2LossBackward`、`AdamStep` / `AdamSettings`，说明见设计 §10。
  - 4070 实测：留出集相对 L2 2e-4–2.8e-3（26 次，阈值 1e-2），1000 步 2.3 s。
- **CoopVec 后端与布局转换已就绪（N0-5）。** 说明见设计 §6 的参数布局和 §10，实测见 §11（1000 步 0.072 s，约为标量的 1/32）。
  M1 直接用到的有：
  - `CoopVecMlp<…>` 的权重通过 `CoopVecMlpWeights` / `CoopVecMlpGradients` 描述表传入，`Backward` 返回对输入的梯度，
    哈希网格的反传从这里接上；
  - 每个训练步的顺序（训练 → 梯度转回 flat 并清零 → Adam → 权重转回 fp16 并 `PackBias`），`Test_NeuralMlp.cpp` 的
    `FNeuralCoopVecNetwork`（`RecordGradients` / `RecordWeights`）就是 `NeuralRadianceCache` 要照抄的那一段；
  - 参与转换的缓冲必须 64 字节对齐，用 `BufferAllocationOptions::MinAlignment = 64` 分配，否则 validation 报
    `srcData/dstData.deviceAddress must be 64 byte aligned`；
  - 转换不在 sync1 的任何 stage 里，barrier 用 `VK_PIPELINE_STAGE_ALL_COMMANDS_BIT`（测试里的 `NeuralBarrier`）。
- **哈希网格已就绪（N0-6）。** 在 `common/NeuralHashGrid.slang`，属于 `Shader.Neural` 模块，不在计划里写的 `Nrc.slang`：
  它与 NRC 无关，`Nrc.slang` 留给 NRC 专用的部分。说明见设计 §6 和 §10。M1 直接用到的有：
  - `HashGridEncoding<10>.Encode(grid, position, features)` 输出 `float2 features[10]`；
    `Backward(grid, position, dFeatures)` 把表的梯度原子累加进 `grid.gradients`；
  - `HashGridParams` 的 `levelGrowth` 由 C++ 算：`pow(coarsest / finest, 1 / (L - 1))`；`coarsestScale = 1 / coarsest`；
  - 表的 Adam 与 MLP 共用 `AdamStep`，但设计 §6 要求 lazy 更新（梯度为零的项不动），N1-4 要在 Adam pass 里加这个判断；
  - 每个样本 160 次原子加，粗级争用重，N1-4 要量训练 pass 的耗时（设计 §13）。
- **测试 shader 共用一个 include。** `assets/shaders/common/NeuralMlpTest.slang` 放任务、采样、`Encode`、目标函数、
  PCG、push constant 和 Adam pass，以及 mode 表：0 Evaluate（每点输出全部 16 个输出）、1 TrainStep、2 Adam、
  3 LossGradient（只在标量版）、4 PackBias（只在 CoopVec 版）、5 HashGridEncode、6 HashGridBackward（只在标量版）。
  push constant 的 `HashTableMask` / `HashCoarsestScale` / `HashLevelGrowth` 给哈希网格用。
  `Util.NeuralMlpTestScalar.comp.slang` 与 `Util.NeuralMlpTest.comp.slang` 各自只写和后端有关的部分。
- **测试辅助。** `src/Tests/Test_NeuralMlp.cpp` 里有可复用的设备缓冲（`FNeuralDeviceBuffer`，带 device address、
  64 字节对齐）、计算 barrier、He 初始化（`NeuralInitialParams`）、拟合流程（`FNeuralFit`）、留出集评估，
  以及哈希网格的 CPU 实现（`FNeuralHashGrid`：逐级逐角给出表项和权重）。
- **单测可开 validation layer（N0-2）。** 设环境变量 `GK_TEST_VULKAN_VALIDATION=1` 后，`EngineTestFixture`
  加上 `--validation`，并把用例运行期间的 validation ERROR（`Vulkan::ValidationErrorCount()`）计为失败。
  CoopVec 用错时常常不报错、只是结果不对，N0-5 起的 CoopVec 单测都要在这个开关下跑。
- **新单测文件要手动登记。** `src/Tests/CMakeLists.txt` 的源文件列表是手写的，不是 glob；新文件用
  `list(APPEND unitTestSources ...)` 加在最后，和 `Test_SunCascades.cpp` 一样。插在列表中间会打乱 unity 分批，
  已经实测会让 `Test_NextDayzContracts.cpp` 里的匿名命名空间函数撞名而编译失败。
- **GPU 计算单测有现成模式。** `Test_Bindless3DTexture.cpp` 用
  `PipelineCommon::ZeroBindCustomPushConstantPipeline` 加载 `assets/shaders/Util.*.comp.slang.spv`，
  缓冲区地址通过 push constant 传入，用 `SingleTimeCommands::Submit` 提交，结果放在 host-visible 缓冲区里读回。
  NRC 的测试 shader 照此写。
- **shader 的编译方式。**
  - 每个 `.comp.slang` 只有一个 `main` 入口（`SlangShaders.cmake` 传 `-entry main`），测试 shader 用 push constant 里的 mode 字段切换功能。
  - 所有平台都会编译 `assets/shaders/*.comp.slang`，包括 Android；CoopVec shader 在 Android 上能编译，只是永远不会被加载。
- **扩展函数的取法。** 设备级函数用 `vkGetDeviceProcAddr`，参照 `RayTracing/DeviceProcedures.cpp`。
  `vkGetPhysicalDeviceCooperativeVectorPropertiesNV` 是物理设备级函数，要用 `vkGetInstanceProcAddr`。

## M0 底座

M0 不改动渲染。N0-1（桌面 Vulkan 1.3 instance）、N0-2（单测可开 validation layer）、N0-3（设备能力探测）、
N0-4（标量后端、loss、Adam）、N0-5（CoopVec 后端与布局转换）和 N0-6（哈希网格编码）已完成：设备能力有一行
`[Neural]` 日志，`Shader.Neural` 有 MLP 的两个后端和哈希网格，设计 §11 的四个单元测试全部就位、全部通过。

### N0-7 M0 收尾

- M0 的实测结论（组合、测试阈值、两个后端的单步耗时、哈希网格的误差）已随 N0-3 到 N0-6 写进设计 §2 / §6 / §11 / §13，
  不再另补。
- 把 M1 在本文展开到 M0 的粒度：每项的做法、单测、完成标准和验证命令，并把上面“已确认的事实”里只对 M0 有用的条目删掉。
- 更新 `docs/README.md` 里两条索引的进度（M0 完成）。
- 只改文档，一个提交。

## M1 训练旁路（M0 完成后展开）

| 项 | 内容 | 完成标准 |
|---|---|---|
| N1-1 | 设计 §5 的 `IRadianceCache` 接口改动，单独一个提交 | 改动前先用 `gkNextVisualTest --update-baseline` 生成本地 baseline，并空跑一次确认可复现；改动后 PathTracing 场景对比通过 |
| N1-2 | `NeuralRadianceCache.{hpp,cpp}`、`FTracingExtras.NrcResources`（同步两处 `static_assert`）、`r.nrc.*` CVar、`UserSettings` 字段 | 打开 `r.nrc.enable` 后分配资源，关掉后释放；场景切换时重置；不支持的设备上打一次 warning |
| N1-3 | `Core.NrcTrainSample` | 记录数和丢弃数进统计；单测检查记录格式和回填的目标辐射 |
| N1-4 | `Core.NrcTrain`、`Core.NrcOptimize`、布局转换和 EMA | 静态场景里 loss 稳定下降；移动光源后 loss 先升后降 |
| N1-5 | `r.nrc.debugMode 1` 视图，配一个 agentscript 截图 | 截图能认出场景光照；移动光源后能重新适应；默认画面不变（smoke 13/13） |

## M2 查询与评估（M1 完成后展开）

| 项 | 内容 | 完成标准 |
|---|---|---|
| N2-1 | `Core.NrcQuery` 与 `ResolvePending` | NRC 开启后画面合理；关闭时与 SHARC 路径一致 |
| N2-2 | `r.nrc.debugMode 2–4` | 四种视图都有 agentscript 截图 |
| N2-3 | 参考图和等耗时对比：三类场景（设计 §11），复用 `gkNextVisualTest` 的 RMSE | 产出一张表：每类场景下无缓存 / SHARC / NRC 的误差和耗时 |
| N2-4 | 调参与放宽查询条件（光泽面、spread 截断、除以反照率） | 按设计 §11 的价值标准给出结论，写进设计文档 |

## M3 性能（视 M2 的结论而定）

只在 M2 判定 NRC 值得继续时做：NRC 各 pass 在 CoopVec 与标量后端下的加速倍数、每帧多个 minibatch、fp16 累加、查询压缩 pass。
不值得继续时，在设计文档里写明原因，并删除本计划。
