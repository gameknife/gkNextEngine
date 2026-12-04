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
- **M0 底座已完成**（N0-1～N0-7）：桌面 Vulkan 1.3、CoopVec 能力探测、`Shader.Neural` 模块（MLP 的两个后端、哈希网格、
  相对 L2 loss、Adam）和设计 §11 的四个单元测试。结论在设计 §2 / §6 / §10 / §11 / §13。
- **M1 写到可以直接开工的粒度**。M2、M3 只列出项和完成标准，M1 完成后再展开，因为它们依赖 M1 的实测
  （loss 曲线、训练 pass 的耗时、每帧的记录数）。

## 每项合入前的检查

| 检查 | 命令 | 通过标准 |
|---|---|---|
| 构建 | `gnb.bat build`（默认 `gkNextRenderer` + `gkNextUnitTests`） | 通过 |
| 神经单测 | `GK_TEST_VULKAN_VALIDATION=1 out/build/windows/bin/gkNextUnitTests.exe "[Neural]"` | 全部通过、0 个 validation 报错，或在不支持的设备上带说明跳过 |
| 全量单测 | `out/build/windows/bin/gkNextUnitTests.exe` | 不新增失败。基线见下 |
| validation 下的 GPU 单测 | `GK_TEST_VULKAN_VALIDATION=1 out/build/windows/bin/gkNextUnitTests.exe "[GPU]"` | 除基线外没有失败；validation 报错会让对应用例失败 |
| smoke | `gnb.bat validate --all --tag smoke` | 13/13 |
| validation 下的 smoke | `gnb.bat validate --script assets/agentscripts/smoke.agentscript.json -- --validation`，再加 `--forcenoneural` 跑一次 | 7/7；`runner.log` 里 0 个 `[Vulkan][ERROR]`（基线是 46 条 INFO、2 条 PERFORMANCE） |
| NRC 脚本（N1-2 起） | `gnb.bat validate --script assets/agentscripts/nrc-m1.agentscript.json`，再加 `-- --validation` 跑一次 | 全部步骤通过；validation 下 0 个 ERROR |
| 行数 | `gnb.bat loc` | Engine 低于 50k（N0-6 时 43110）；NRC 的 C++ 合计不超过 800 行（设计 §10） |

**全量单测的已知失败基线**（N0-6 合入时，619 个用例中 8 个失败，都与 NRC 无关。其中 6 个带 `[GPU]` tag：物理推进的 5 个和 `Terrain walkability`）：

- 物理推进：`Physical Simulation of Static Body Visibility`、`SetBodyVelocity Reactivates Resting Dynamic Body`、
  `Dynamic Physics Offset Uses Local Space`、`Wheeled vehicle suspension and drivetrain telemetry`、
  `Geo city walkability: streets connect, towers block, harbour is off limits`；
- 缺生成数据：`Terrain walkability: river blocks, bridge connects`、`Geo POI sidecars describe places inside their tile`；
- 翻译表：`NextDayz translations cover item descriptions and preserve format contracts`。

这些用例被修好后，从基线里删掉。

## 已确认、影响 M1 的事实

### 底座提供什么

- **设备能力**：`VulkanBaseRenderer::SupportsNeuralShading()` 为真时，CoopVec、fp32 训练累加、16-bit storage、
  fp32 buffer 原子加和 API 1.3 都已开启（设计 §9）。`CooperativeVectorFunctions()` 给出矩阵转换函数；
  `--forcenoneural` 强制关闭。CoopVec shader 只能是 SPIR-V 1.6，只在支持的设备上加载。所有 `.comp.slang` 在所有
  平台都会编译（包括 Android），1.6 的模块在那里编得过，只是不会被加载。
- **`Shader.Neural` 模块**（`import Shader.Neural;`）：
  - `CoopVecMlp<32, 64, 3, 16>`：`Evaluate` 读 InferencingOptimal，`Forward` / `Backward` 读 TrainingOptimal，
    `Backward` 返回对输入的梯度；`PackBias` 写 fp16 偏置。权重和梯度通过 `CoopVecMlpWeights` / `CoopVecMlpGradients`
    描述表传入。
  - `HashGridEncoding<10>`：`Encode` 输出 `float2 features[10]`，`Backward` 把表的梯度原子累加进 `grid.gradients`。
    `HashGridParams` 的 `coarsestScale = 1 / coarsest`、`levelGrowth = pow(coarsest / finest, 1 / 9)` 由 C++ 算。
  - `RelativeL2LossBackward<N>`、`AdamStep` / `AdamSettings`、`AccumulateGradient`。`ScalarMlp` 只作参照，不进 NRC。
- **C++ 侧的布局转换**：`CooperativeVectorMatrixPack` 加 `NeuralMlpMatrices(32, 64, 3, 16)`。每个训练步的顺序
  （训练 → 梯度矩阵转回 flat 并清零 → Adam → 参数转回 fp16 并 `PackBias`）照 `Test_NeuralMlp.cpp` 的
  `FNeuralCoopVecNetwork` 写。两条约束：
  - 参与转换的缓冲用 `BufferAllocationOptions::MinAlignment = 64` 分配，否则 validation 报
    `srcData/dstData.deviceAddress must be 64 byte aligned`；
  - 转换在 sync2 才有的 stage 里执行，引擎没开 sync2，barrier 用 `VK_PIPELINE_STAGE_ALL_COMMANDS_BIT`（测试里的
    `NeuralBarrier`）。
- **推理权重要有自己的 fp16 偏置**：测试里推理和训练共用一份 fp16 偏置，因为两者来自同一组参数。NRC 推理用的是
  EMA 权重，偏置不同，两份都要写。

### PathTracing 的接入点

- **`IRadianceCache`**（`common/RadianceCache.slang`）有三个实现：`FNullRadianceCache`，以及 `common/Sharc.slang` 的
  `FSharcUpdateCache` / `FSharcQueryCache`。`FPathTracingRenderer::Render<TCache>`（`common/PathTracingRenderer.slang`）
  的调用方有 `Core.PathTracing`、`Core.SharcUpdate`、`Core.SharcQuery`，以及 PathTracingLite、SoftwareModern、
  SoftwareTracing 的 shading（后几个都用 Null 缓存）。
- **回调的位置**（`PathTracingRenderer.slang`）：
  - `RecordSurfaceHit`：主顶点和每次弹射，它手里有顶点和入射方向；
  - 发光终止点的 `OnSurfaceHit`；
  - `TryQueryRadiance`；
  - bounce 循环结束后、`hitMetal` 乘 `primaryAlbedo_` 之前，是 `ResolvePending` 的位置。
- **C++ 的 pass 顺序**（`PathTracingRenderer::Render`）：
  - SHARC 的 update → resolve → query 每个视图都跑；`isPrimaryView`（`ActiveViewBankBase() == 0`）目前只用来限制 ReSTIR；
  - `FTracingExtras` 由 `UpdateExtrasTable` 写，只在地址变化时重写，避免和在途帧撕裂；
  - `sizeof(FTracingExtras) == 64` 的 `static_assert` 在 `PathTracingRenderer.cpp` 和 `RestirDI.cpp` 两处
    （SoftwareTracing 的 ReSTIR 自己也建一张表）。
- **SHARC 缓存的可能是除过反照率的量**：直接光取的是 `DiffuseDemodulated`，debug mode 4（`Core.SharcQuery`）显示时
  乘了 `primaryAlbedo_`（`WriteDebugCachedRadiance`）。NRC 的学习目标必须与它逐项一致（设计 §6），N1-3 先确认。
- **调试输出**：`WriteDebugCachedRadiance` → `WriteDebugColor` 把 G-buffer 写成中性值，后处理链照常运行。
  SHARC 的 debug mode 4 就走这条路，NRC 的调试视图照抄。

### 配置与验证工具

- **CVar**：`EngineCVars.cpp` 里 `r.sharc.*` 一组用 `GK_CVAR_*` 宏绑定 `UserSettings.hpp` 的 `Sharc*` 字段；
  `r.nrc.*` 放在它们后面。设置面板在 `assets/configs/ui/settings_panel.json`。
- **agentscript 查询**：加在 `NextValidationModule.cpp` 的 `Query` 里，参照 `ambient.*`；同时更新
  `docs/guides/agentscript-reference.md` 的内建查询表。Module 不能依赖 `PathTracingRenderer`，所以统计放在
  `VulkanBaseRenderer` 能返回的一个结构里。
- **GPU 耗时**：`SCOPED_GPU_TIMER` 只进 Tracy。脚本要读到数字，就参照 `VulkanBaseRenderer` 的 `GpuFrameTimingState`
  （timestamp query pool，结果晚几帧读回）。
- **脚本里没有现成的“移动光源”**：没有控制太阳的 CVar，控制台命令也只操作 CVar，同样不能换场景。光照变化用
  `r.atmosphere.enable` 开关（程序化大气 ↔ IBL 天空）制造；变化不够大时，换一个有动画光源的场景。
- **视觉测试的 baseline**：`gnb visual -- --update-baseline` 写到程序的可写数据目录（`ResolveWritablePath`），
  比对时读运行时根目录下的 `assets/visual_test_baselines`（仓库里只有 `.gitignore`）。生成后要拷到读取位置再比对。

### 构建与测试约定

- **单测**：设 `GK_TEST_VULKAN_VALIDATION=1` 后，validation ERROR 会计为失败。CoopVec 用错时常常不报错、只是结果
  不对，所以 NRC 的单测都在这个开关下跑。可复用的测试辅助在 `Test_NeuralMlp.cpp` 的匿名命名空间里：
  `FNeuralDeviceBuffer`（device address，64 字节对齐）、`NeuralBarrier` / `NeuralDispatch`、`NeuralInitialParams`、
  `FNeuralHashGrid`（哈希网格的 CPU 实现）。
- **测试 shader**：`common/NeuralMlpTest.slang` 放 mode 表和 push constant（mode 0–6 已用）。每个 `.comp.slang`
  只有一个 `main`（`SlangShaders.cmake` 传 `-entry main`），功能靠 mode 切换。
- **新单测文件要手动登记**：加在 `src/Tests/CMakeLists.txt` 末尾（`list(APPEND unitTestSources ...)`）。插在列表
  中间会打乱 unity 分批，曾让 `Test_NextDayzContracts.cpp` 里匿名命名空间的函数撞名。

## M1 训练旁路

做完时：打开 `r.nrc.enable`，网络在后台跟着场景学，`r.nrc.debugMode 1` 能看到它学到的辐射；最终画面仍由 SHARC
出（查询在 M2）。开关关着或设备不支持时，画面与现在相同。

### N1-1 `IRadianceCache` 接口改动

- **做法**（设计 §5）：
  - 第一步，在改任何 shader 之前生成 baseline：`gnb visual -- --update-baseline`，拷到读取位置，再跑一次 `gnb visual`，
    确认改动前自己能比对通过，记下各场景的 RMSE 作为噪声底。
  - `OnSurfaceHit(Vertex vertex, float3 incomingDir, float3 directLighting, inout uint4 randomSeed)`；
  - `TryQueryRadiance(Vertex vertex, float3 incomingDir, bool hitReflect, bool hitMetal, uint bounce, float segmentLength, out float4 radiance)`；
  - 新增 `ResolvePending(inout float4 rayColor)`，每个样本的 bounce 循环之后调用一次。
  - 三个实现跟着改：Null / SHARC 不读新参数，`ResolvePending` 为空。调用处只改参数，不动计算顺序和随机数的取用。
- **单测**：不新增；这一项的保证是画面不变。
- **完成标准**：`gnb visual` 全部场景比对通过，RMSE 不高于噪声底；smoke 13/13。smoke 覆盖了 PathTracingLite、
  SoftwareModern、SoftwareTracing，它们也走 `Render<TCache>`。
- **验证**：通用检查，加上面两次 `gnb visual`。单独一个提交，不夹带 NRC 代码。

### N1-2 `NeuralRadianceCache` 骨架：资源、配置、查询

- **做法**：
  - `src/Engine/Rendering/PathTracing/NeuralRadianceCache.{hpp,cpp}`，`PathTracingRenderer` 持有一个，与 `sharc_` 并列。
    它拥有：
    - **一块 fp32 参数**：MLP 的 flat 参数（11472 个）在前，哈希表（10 × 2^16 × 2 个）在后，表的起点 45888 字节，
      64 字节对齐。梯度、Adam 的两个矩和 EMA 用同一布局，优化器因此只要一个 pass；
    - CoopVec 副本：训练用的 fp16 TrainingOptimal、推理用的 fp16 InferencingOptimal（来自 EMA）、fp32 TrainingOptimal
      梯度矩阵，以及训练和推理各一份 fp16 偏置；
    - 训练记录缓冲（`r.nrc.maxTrainRecords` 条）、计数器和统计；
    - 地址表 `FNrcResources`（在 `common/Nrc.slang` 定义，C++ 镜像加 `static_assert`）。`FTracingExtras` 增加
      `NrcResources` 指向它，结构从 64 字节变成 80 字节，两处 `static_assert` 同步改。
  - 初始化用固定种子：MLP 用 He-uniform（同 `NeuralInitialParams`），哈希表用 U(−1e-4, 1e-4)（instant-ngp），EMA 等于
    初值，矩清零。场景或 generation 变化时整体重置，规则与 SHARC 的 `ownerScene` / `ownerSceneGeneration` 相同；
    `r.nrc.hashTablePow2` 变化时重新分配，也走同一个重置。
  - CVar 放在 `EngineCVars.cpp` 的 `r.sharc.*` 之后，并加对应的 `UserSettings` 字段：
    - `r.nrc.enable`（默认关）、`r.nrc.debugMode`；
    - `r.nrc.trainSampleRatio`（0.03）、`r.nrc.maxTrainRecords`（65536）；
    - `r.nrc.hashTablePow2`（16）、`r.nrc.coarsestCell`（16）、`r.nrc.finestCell`（0.1）；
    - `r.nrc.learningRate`（1e-2）、`r.nrc.emaDecay`（0.99）。
    查询相关的 CVar 到 M2 再加。
  - `r.nrc.enable` 打开且 `SupportsNeuralShading()` 时分配，关掉时释放。不支持时打一次 warning，SHARC 照常。
    分配时打一行日志（仿照 SHARC 的 `cache allocated`），写明各块缓冲的大小。
  - 统计结构挂在 `VulkanBaseRenderer` 上，由 `PathTracingRenderer` 写入。NextValidation 加三个查询：`nrc.supported`、
    `nrc.allocated`、`nrc.resets`。
  - 新建 `assets/agentscripts/nrc-m1.agentscript.json`，不进 smoke（CI 的 Lavapipe 没有 CoopVec）：
    - 开 `r.nrc.enable` → 断言 `nrc.allocated` 为真；关掉 → 为假；
    - 再开，改 `r.nrc.hashTablePow2` → 断言 `nrc.resets` 加 1。
- **单测**：不加 GPU 单测，这一项的行为都在脚本里断言。
- **完成标准**：
  - 脚本通过；
  - `--forcenoneural` 下打开 `r.nrc.enable`，只打一次 warning，`nrc.allocated` 始终为假；
  - 默认画面不变：smoke 13/13。
- **验证**：通用检查。

### N1-3 训练样本 `Core.NrcTrainSample`

- **做法**：
  - 先确认学习目标：查清 SHARC 缓存的是不是除过反照率的量（见上面的事实），把结论写进设计 §6 的“学习目标”。
    NRC 的目标与它逐项一致：同一组 `OnSurfaceHit` / `OnSegmentThroughput` / `OnMiss` 回调，段吞吐同样按
    `MultiBounceIntensity` 加权。
  - 新模块 `Shader/Nrc.slang`（`module Nrc;`，`__include "common/Nrc.slang"`），import `Shader.PathTracing` 和
    `Shader.Neural`。只有 `Core.Nrc*` 用它，其他 PathTracing shader 不受影响。内容：
    - `FNrcResources` 地址表；
    - `FNrcTrainRecord`：位置、入射方向、法线、粗糙度、漫反射反照率、金属度、目标辐射，80 字节；
    - `NrcSurfaceFeatures`：材质的读法同 `SharcMaterialRoughness`；
    - `FNrcPathRecorder`：最多 `kNrcMaxTrainVertices`（6）个顶点的槽号、直接光和段吞吐，路径结束时从后往前回填
      `L_k = d_k + t_k ⊙ L_{k+1}`。它是纯函数，不碰 `Bindless`，单测直接测它；
    - `FNrcTrainCache : IRadianceCache`：
      - `OnSurfaceHit` 用原子计数申请记录槽、写特征。超过上限时只计入丢弃数，路径照常追踪，辐射照常往回累加；
      - 第 6 个顶点返回 false，结束路径；
      - `ResolvePending` 做回填。
  - **训练像素的选择要改**：SHARC 的 5×5 旋转 tile 粒度是 4%（3% 会向上取到 4%）。1080p 下 4% 约 8 万个像素，
    每条路径好几个顶点，会远超 65536 条记录；先到先得的槽位在空间上有偏。所以：
    - tile 改成 16×16 旋转（粒度约 0.4%）；
    - 实际比例在 GPU 上逐帧自适应：按上一帧的请求数把比例调到“请求数 ≈ 上限”（NRC 论文的做法），不经 CPU；
    - `r.nrc.trainSampleRatio` 只作初值和上限；
    - 这处改动写回设计 §7。
  - `Core.NrcTrainSample.comp.slang` 仿照 `Core.SharcUpdate`：`RestirPrimary = false`、`SecondaryDirectMode = 2`、
    `UseAmbientCubeTerminal = false`、`SampleDownscale = 2`、`WriteOutputs = false`。只在主视图派发；派发前用
    `vkCmdFillBuffer` 清零计数器。
  - 统计：请求数、写入数、丢弃数和当前比例，按在途帧的环形 readback 读回。查询 `nrc.records`、
    `nrc.droppedRecords`、`nrc.trainRatio`。
- **单测**（`[GPU][Unit][Neural]`）：
  - 新文件 `src/Tests/Test_Nrc.cpp` 和测试 shader `Util.NrcTest.comp.slang`，登记在 CMakeLists 末尾；
  - `FNeuralDeviceBuffer` 等辅助从 `Test_NeuralMlp.cpp` 挪到 `src/Tests/NeuralTestHelpers.hpp` 共用；
  - 用合成路径驱动 `FNrcPathRecorder`，回填结果与 CPU 逐项一致。覆盖：天空 miss 结束、发光终止、6 个顶点截断、
    中途申请槽位失败（前面的记录照样回填正确，后面的不写）。
- **完成标准**：
  - 单测通过；
  - nrc 脚本里 `nrc.records` 大于 0 且不超过 `maxTrainRecords`；比例收敛后 `nrc.droppedRecords` 小于写入数的 10%；
  - 默认画面不变：smoke 13/13；
  - 把 1080p 下收敛后的比例记进设计 §7。
- **验证**：通用检查和 nrc 脚本。

### N1-4 训练与优化

- **做法**：
  - `Core.NrcTrain.comp.slang`（CoopVec），每条记录一个线程：
    - 按 `maxTrainRecords` 派发，`index >= 记录数` 的线程贡献零梯度，但照常参与 wave 求和（同测试的 TrainStep）；
    - 输入 `NrcInput`（`common/Nrc.slang`）共 32 维：哈希特征 20、入射方向 3、法线 3、`1 − e^(−r)` 1、
      漫反射反照率 3、金属度 1、补零 1；
    - 前向（TrainingOptimal）→ `RelativeL2LossBackward<3>`（前 3 个输出）→ `CoopVecMlp.Backward` → 输入梯度的前 20 维
      → `HashGridEncoding.Backward`；
    - loss 之和进统计。
  - 梯度矩阵转回 flat 并清零，同 `RecordGradients`。
  - `Core.NrcOptimize.comp.slang`，每个参数一个线程，共约 132 万：
    - Adam，`gradientScale = 1 / 记录数`，记录数在 shader 里从计数器读，不经 CPU；
    - 哈希表部分做 lazy 更新：梯度为零的项，参数和两个矩都不动（设计 §6）；
    - 然后更新 EMA（`r.nrc.emaDecay`），清零梯度。
  - 参数转成 fp16 TrainingOptimal 并写训练偏置；EMA 转成 fp16 InferencingOptimal 并写推理偏置（`PackBias` 跑两次，
    各写各的）。
  - 只在主视图训练（设计 §4）。
  - 计时：NRC 的 pass 共用一个 timestamp query pool（参照 `GpuFrameTimingState`），各 pass 再加 `SCOPED_GPU_TIMER`。
  - 统计和查询：`nrc.trainMs`（采样、训练、转换、优化的合计）、`nrc.loss`（最近一个已读回帧的平均相对 L2）、`nrc.steps`。
- **单测**：
  - lazy Adam：梯度为零的项，参数和两个矩逐位不变；非零项与 `AdamStep` 的结果一致；
  - EMA 一步与 CPU 一致。
  - 给测试 shader 加 mode，或让 Adam pass 带一个“lazy 起点”参数。
- **完成标准**，在 nrc 脚本里断言，场景先用 `LightingShowcase.proc`、相机不动，viewport 1920×1080：
  - 静态场景里 `nrc.loss` 持续下降：第 600 帧低于第 30 帧，具体倍数先实测再写进脚本；全程是有限值；
  - 切换 `r.atmosphere.enable` 后，`nrc.loss` 先升（下一次读数高于切换前）再降（600 帧内回到切换前的 2 倍以内）；
  - `nrc.trainMs` 记进设计 §11。超过 2 ms 时先查哈希表梯度的原子争用（设计 §13），但不阻塞这一项。
- **验证**：通用检查和 nrc 脚本（也在 `--validation` 下跑）。

### N1-5 调试视图 `r.nrc.debugMode 1`

- **做法**：
  - 新 pass `Core.NrcDebug.comp.slang`（CoopVec），只在 `r.nrc.debugMode == 1` 时派发，位置在 SHARC query pass 之后、
    ReSTIR spatial pass 之前。
  - 每个像素先做主命中（同 `Core.SharcQuery`），再对主顶点编码（EMA 哈希表），用 `CoopVecMlp.Evaluate`
    （InferencingOptimal）求值。取前 3 个输出的 `max(0, ·)`，用 `WriteDebugCachedRadiance` 写出。
  - 这和 SHARC 的 debug mode 4 是同一种显示（缓存值 × 主命中反照率），两张图可以直接比。推理不改权重，所以所有
    视图都能看。
- **完成标准**：
  - nrc 脚本截三张图：SHARC debug mode 4；训练 600 帧后的 NRC debug 1；切换大气 600 帧后的 NRC debug 1；
  - NRC 的图能认出场景光照，量级与 SHARC 的图相近，切换后能重新适应；
  - 截图会登记在 `validation_runs`，按“待审阅”流程交给用户看；
  - `r.nrc.debugMode 0` 时画面不变：smoke 13/13。
- **验证**：通用检查和 nrc 脚本。

### N1-6 自训练（设计 §7）

- **做法**：
  - 训练路径被截断时（6 个顶点用完，或被俄罗斯轮盘终止；不包括天空 miss 和发光终止），以 15/16 的概率在终点
    用 EMA 推理权重求网络预测，作为尾部辐射往回填；剩下 1/16 不补，作为无偏子集。
  - 尾顶点自己的记录丢弃，否则网络会学自己的输出；之前的各顶点用 `L_n = 网络(v_n)` 回填。
  - `Core.NrcTrainSample` 因此变成 CoopVec shader（SPIR-V 1.6）。推理只在训练像素的路径终点上做，线程不一致只损失
    效率。
  - 开关 `r.nrc.selfTraining`（默认开），供 A/B。
- **单测**：recorder 的单测加两种情况：截断路径给定尾部辐射后，回填与 CPU 一致；尾顶点不产生记录。
- **完成标准**：
  - nrc 脚本里，`r.nrc.selfTraining` 关和开各训练 600 帧并截图：开的时候，只靠多次反弹照亮的区域更亮；
  - `nrc.loss` 是有限值，2000 帧内不持续上升。
- **验证**：通用检查和 nrc 脚本。

## M2 查询与评估（M1 完成后展开）

| 项 | 内容 | 完成标准 |
|---|---|---|
| N2-1 | `Core.NrcQuery` 与 `ResolvePending` | NRC 开启后画面合理；关闭时与 SHARC 路径一致 |
| N2-2 | `r.nrc.debugMode 2–4` | 四种视图都有 agentscript 截图 |
| N2-3 | 参考图和等耗时对比：三类场景（设计 §11），复用 `gkNextVisualTest` 的 RMSE | 产出一张表：每类场景下无缓存 / SHARC / NRC 的误差和耗时 |
| N2-4 | 调参与放宽查询条件（光泽面、spread 截断、除以反照率） | 按设计 §11 的价值标准给出结论，写进设计文档 |

## M3 性能（视 M2 的结论而定）

只在 M2 判定 NRC 值得继续时做：NRC 各 pass 在 CoopVec 与标量后端下的加速倍数、每帧多个 minibatch、fp16 累加、
哈希表梯度的 wave 内合并、查询压缩 pass。不值得继续时，在设计文档里写明原因，并删除本计划。
