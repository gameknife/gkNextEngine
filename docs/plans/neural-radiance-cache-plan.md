---
title: "神经辐射缓存（NRC）实施计划"
category: plan
status: 待实施
owner: engine/rendering
created: 2026-12-03
last_updated: 2026-12-03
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

**全量单测的已知失败基线**（N0-2 合入时，613 个用例中 8 个失败，都与 NRC 无关。其中 6 个带 `[GPU]` tag：物理推进的 5 个和 `Terrain walkability`）：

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
  - 所以 N0-3 的开启条件要包括：instance 与设备的 API 版本都 ≥ 1.3。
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

M0 不改动渲染。N0-1（桌面 Vulkan 1.3 instance）和 N0-2（单测可开 validation layer）已完成。做完时：设备能力有一行 `[Neural]` 日志，`NeuralMlp.slang` 有两个后端，设计 §11 的四个单元测试全部通过。

### N0-3 设备能力探测

- **做法**：
  - 新增 `src/Engine/Vulkan/CooperativeVector.{hpp,cpp}`，负责：
    - 能力探测；
    - 组合查询，通过 `vkGetPhysicalDeviceCooperativeVectorPropertiesNV`；
    - 设备函数指针：`vkCmdConvertCooperativeVectorMatrixNV`、`vkConvertCooperativeVectorMatrixNV`。
  - `SetPhysicalDeviceImpl` 只调用它，并按结果开启扩展和特性：
    - 扩展：`VK_NV_cooperative_vector`、`VK_EXT_shader_replicated_composites`、`VK_EXT_shader_atomic_float`；
    - 特性：`cooperativeVector`、`cooperativeVectorTraining`、`vulkanMemoryModel`、`shaderReplicatedComposites`、`shaderBufferFloat32AtomicAdd`。
  - 结果记入 `caps_`：
    - 总开关 `supportNeuralShading`；
    - `trainingFloat32Accumulation`；
    - 选中的推理组合和训练组合。
  - 对外提供 `SupportsNeuralShading()`。
  - 开启条件：设计 §9 的全部条件，其中包括 `Instance::ApiVersion()` 与设备 API 版本都 ≥ 1.3。
  - 新增 `--forcenoneural` 选项（与 `--forcenort` 对称），在支持的设备上也能走回退路径。
- **完成标准**：
  - 4070 上打出一行 `[Neural]` 日志，写明是否开启、fp32 累加是否可用、选中了哪些组合；
  - 加 `--forcenoneural` 时这行显示关闭；
  - 把设计 §2 的“运行时待确认”一行换成实测结果。
- **验证**：通用检查；`gnb.bat shot --scene assets/models/playground.glb` 的日志里有这行 `[Neural]`。

### N0-4 `NeuralMlp.slang` 标量后端、loss 与 Adam

- **做法**：
  - 新增 `assets/shaders/common/NeuralMlp.slang`：
    - 层宽作为泛型参数；
    - fp32 标量前向和手写反向，梯度用 fp32 `atomicAdd` 累加；
    - 相对 L2 loss（设计 §6）；
    - 逐元素 Adam。
  - 新增测试 shader `assets/shaders/Util.NeuralMlpTestScalar.comp.slang`，用 mode 字段选择：前向、训练一步（前向 + loss + 反向）、Adam。
  - 新增 `src/Tests/Test_NeuralMlp.cpp`，tag 为 `[GPU][Unit][Neural]`，登记在 `src/Tests/CMakeLists.txt` 列表最后。
- **单测 1（标量部分）**：拟合二维函数 `f(x, y) = sin(πx)·cos(πy)`，定义域 [-1, 1]²。
  - 输入：x、y 各取 8 个频率的 sin/cos 编码，凑成 32 维；
  - 网络：与 NRC 相同的 32 → 64 → 64 → 64 → 16，只用第一个输出；
  - 训练：Adam，lr 1e-2，每步 4096 个均匀随机样本，共 1000 步；
  - 初始阈值：留出集上的相对 L2 低于 1e-2；
  - 阈值按实测调整，并在测试注释里写明依据。
- **单测 3（loss 部分）**：在 64 个随机点上，loss 对网络输出的梯度与中心有限差分比较，相对误差低于 1e-3。
- **完成标准**：上面两个测试在任何支持 compute 的设备上都通过。
- **验证**：通用检查。

### N0-5 CoopVec 后端与布局转换

- **做法**：
  - 在同一个模块里加 CoopVec 后端：
    - 前向：`coopVecMatMulAdd`，fp16，InferencingOptimal；
    - 反向：`coopVecMatMul`（转置，TrainingOptimal）、`coopVecOuterProductAccumulate`（按 N0-3 的结果选 fp32 或 fp16）、`coopVecReduceSumAccumulate`。
  - `CooperativeVector.cpp` 提供布局转换：
    - row-major fp32 → fp16 InferencingOptimal / TrainingOptimal；
    - TrainingOptimal 梯度 → row-major fp32。
    - 这部分属于底座，NRC 和以后的神经特性共用。
  - 新增测试 shader `assets/shaders/Util.NeuralMlpTest.comp.slang`。
- **单测**：
  - **1（CoopVec 部分）**：同一个拟合任务，初始阈值为相对 L2 低于 2e-2（fp16）。
  - **2**：相同权重下，CoopVec 与标量前向的差值不超过 `1e-2 · max(1, |y|)`。
  - **4**：
    - row-major fp32 → InferencingOptimal fp16 → row-major fp32 的结果，与原数据舍入到 fp16 后逐位相同；
    - TrainingOptimal fp32 往返逐位相同。
  - 不支持的设备上，CoopVec 测试用 `SKIP` 跳过并说明原因。
- **完成标准**：4070 上四个测试都通过；`GK_TEST_VULKAN_VALIDATION=1` 下没有 validation 报错。
- **验证**：通用检查，再加 `GK_TEST_VULKAN_VALIDATION=1 gkNextUnitTests "[Neural]"`。

### N0-6 哈希网格编码（Slang 自动微分）

- **做法**：
  - 新增 `assets/shaders/common/Nrc.slang`，内容是多分辨率哈希网格：
    - 参数：L = 10、F = 2、T = 2^16，格尺寸从 16 m 到 0.1 m（设计 §6）；
    - 三线性插值标为 `[Differentiable]`，梯度用 `bwd_diff` 求，不手写。
  - 测试 shader 扩展到 `Util.NeuralMlpTestScalar.comp.slang` 里，新增一个 mode。
- **单测 3（哈希网格部分）**：在 64 个随机点上，`bwd_diff` 得到的特征梯度与中心有限差分比较，相对误差低于 1e-3。
  采样点要避开格边界，因为三线性插值在格边界上不可导。
- **完成标准**：设计 §11 的四个测试全部就位、全部通过。
- **验证**：通用检查。

### N0-7 M0 收尾

- 把 M0 的实测结论写回设计 §2 / §6：可用的组合、测试阈值的实际取值、标量与 CoopVec 后端的单步耗时（粗测即可）。
- 把 M1 在本文展开到 M0 的粒度。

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

只在 M2 判定 NRC 值得继续时做：CoopVec 与标量后端的加速倍数、每帧多个 minibatch、fp16 累加、查询压缩 pass。
不值得继续时，在设计文档里写明原因，并删除本计划。
