---
title: "SoftwareTracing 与 AmbientCube 烘焙性能分析"
category: design
status: 待实施；代码审计完成，GPU 分项归因待验证
owner: engine/rendering
created: 2026-09-14
last_updated: 2026-12-17
---

# SoftwareTracing 与 AmbientCube 烘焙性能分析

## 1. 定位与结论

三个软件 renderer 的分工（2026-12 重新定位）：

| Renderer | 直接光 | 间接光 | 成本 |
| --- | --- | --- | --- |
| SoftwareModernNoAmbient | 光栅 deferred：解析太阳 + CSM、有限光源 | sky IBL + GTAO | 最低 |
| SoftwareModern | 与 NoAmbient 相同 | AmbientCube 探针（反弹 + 按可见度遮蔽的天空）+ GTAO | 低：每像素一次确定性探针 gather |
| SoftwareTracing | 软件 NEE（CSM + DDA 有限光源阴影） | 屏幕空间 + 体素 DDA，命中后 AmbientCube terminal，随机采样 | 最高，画质接近硬件路径追踪 |

SoftwareModern 原本与 SoftwareTracing 共用 `FPathTracingRenderer` 的随机采样流程，只替换间接光求值，
所以两者成本接近、Modern 画面又脏。它现在改走 NoAmbient 的 deferred 光栅管线，只把间接光换成探针
（见 [SoftwareModern 渲染家族](software-modern-rendering.md)），本文旧版针对 Modern 的问题
（probe tracer 的 glossy MIS 契约、`r.gi.indirectIntensity` 未生效、双位置 jitter gather、
analytic delta 面积光循环、`Full` sampler 的能量重叠）随那条路径一起消失。

仍然成立、需要测量的是：

1. **SoftwareTracing 不是逐像素追踪 primary ray 的传统软件路径追踪器。** 它同样从 Visibility/G-buffer
   回放首交点，普通不透明材质在第一次反弹后就查询 AmbientCube 终止；它的成本集中在 DDA、软件光源
   阴影和完整的 tracing 输出链。
2. **烘焙有固定成本。** 每次有效 bake dispatch 前都复制整个 cascade cube pool（3.1）；它对所有用探针
   的 renderer 都存在，只在烘焙活跃期出现。
3. **整帧 FPS 不足以归因。** 本机隐藏窗口、720p 的整帧记录曾贴近 120 FPS 显示节奏；比较 renderer
   必须看 GPU 分项时间（第 5、7 节）。

本文分为代码确定事实、基于实现的性能推断和测量方法，不把逻辑访存次数当作实际 DRAM 流量，不给出
未经 GPU 计时支持的提速承诺。

## 2. SoftwareTracing 的成本构成

主要入口：

- [SoftwareTracingRenderer.cpp](../../src/Engine/Rendering/SoftwareTracing/SoftwareTracingRenderer.cpp)：`Render`。
- [SwTracingShading.slang](../../assets/shaders/common/SwTracingShading.slang)：`ShadeSwTracingPixel`。
- [PathTracingRenderer.slang](../../assets/shaders/common/PathTracingRenderer.slang)：`Render`、`ScatterAndTrace`。

`SampleDownscale=2` **只是减少路径样本数，不是宽高减半**。默认 `r.samples=2` 时每个参与着色像素
一个间接样本；`r.samples=1` 仍然是一个，调成 4 才变成两个。棋盘格是另外的开关，且 SurfaceBuild 仍按
全分辨率执行。

`FNullRadianceCache` 不请求每次 bounce 的 direct lighting；不能看到通用 `RecordSurfaceHit` 调用，就
认定每跳都重复算直射。普通表面的 primary direct 在样本循环之后计算一次。也不能把 Slang 的接口/泛型
直接等同于运行时虚函数成本，需要看实际生成的 shader。

实时链路**没有旧的 diffuse/specular 时域降噪 + 多轮 a-trous 引擎降噪器**。`SamplePostChain` 主要做
compose；progressive accumulation 只在显式 progressive 模式运行。Native TAAU/FSR 后面的可选
post-filter 是另一层工作。见[直接样本后处理契约](direct-sample-post-chain.md)。

```text
Tracing GPU = 公共前处理 + 软件直射（CSM + DDA 阴影）+ DDA/terminal + 公共后处理 + 可选烘焙
Modern  GPU = 公共前处理 + 光栅直射 + 一次探针 gather + GTAO + 轻量 compose + 可选烘焙
```

NoAmbient 是公共 raster/post 成本的下界参照；Modern 与它的差就是探针 gather（及 Voxel/Ambient 资源）。

## 3. 可以从代码确认的问题

### 3.1 烘焙预算没有直接覆盖整池快照成本

[VulkanBaseRenderer.GiBake.cpp](../../src/Engine/Rendering/VulkanBaseRenderer.GiBake.cpp) 的 `BakeAmbientCubeCascade` 每次有效 dispatch 之前，都把所选 cascade 的**整个已分配 cube pool** 复制到 pong；并不是只复制本帧 dispatch 的 dirty probes。

默认 `192 × 192 × 48` 个 probe、pool ratio 0.5、每 cube 40 B，对应一次约 **33.75 MiB** 的复制，读写两端逻辑流量合计约 67.5 MiB。本机启动日志也报告 pong 33.8 MB。即使本帧只烘焙少量 group，仍付这笔固定成本；实际内存传输时间取决于缓存与驱动。

调度器的 bake timestamp 从复制之后、`vkCmdDispatch` 之前开始。整帧计时仍包含复制，所以不能称为“完全漏计”，但这笔固定烘焙成本被归到了 `nonBakeMilliseconds`，不能由减少 group 数有效缩小。在前台已超预算时至少仍烘焙一个 group，固定复制负担也仍然存在。

**建议：** 分别记录 bake snapshot/copy 和 trace 时间，让预算感知固定成本；再按依赖边界设计快照复用、dirty brick 范围复制或分批更新。不能直接移除 pong 或仅复制当前写入 brick：`interpolateAmbientCubesStable` 可能读邻居，必须保留稳定读视图和防止同一 dispatch 读写竞态。

这是烘焙活跃期的确定成本，两者都会承担；**烘焙收敛后不再 dispatch，不能用它解释所有稳定场景的性能差距**。

## 4. 设计成本与需验证的风险

### 4.1 全分辨率公共成本仍然很大

[SurfaceBufferLayout.hpp](../../src/Engine/Rendering/PipelineCommon/SurfaceBufferLayout.hpp) 定义七个 surface plane，逻辑写入量合计 42 B/pixel；SoftwareTracing 还请求 8 B/pixel 的 specular albedo。仅这部分约为 **50 B/pixel 的逻辑输出**，另有 motion moment 读改写、visibility 输入、纹理解码及后续重新读取。

此外还包括：

- `ShadingSchedulerPass` 的计数器重置、classify、finalize、三次 indirect dispatch 及同步。
- SoftwareTracing 的 diffuse/specular/hit-distance 输出，compose、firefly clamp、outline 等像素处理（SoftwareModern 只有两个光照通道 + `Process.GTAOCompose`）。
- 根据配置启用的 checkerboard resolve、upscaler、post-filter，以及大气/最终输出和 UI。
- 三个软件 renderer 相同的 LightGrid、visibility 与 CSM 需求。CSM 已有 cascade update mask 和共享复用，不能把四级每帧全量重画当作既定事实。

分桶对重 tracing kernel 有利；SoftwareModern 的 kernel 已经很轻，分类及同步可能不划算。应比较“含分类的总 GPU 时间”，而不是只看 bucket kernel 自身变快。

也应按消费者审计 hit-distance/specular-albedo 输出。当前 native temporal 实现没有显式消费这几个输入字段；调试视图、其他 upscaler 和 checkerboard 契约仍要保留。通过需求位控制生成更合理，不能仅凭“在 macOS 上”永久删除资源。

### 4.2 M3 Max 上重点观察访存与占用率，不能只数射线

M3 系列硬件本身支持加速光线追踪；这里讨论的是本引擎使用的软件 renderer 路径，不能把 M3 Max 称为没有 RT 硬件的 GPU。实际 Vulkan feature 可用性仍应由所选驱动与 `SupportsRayQuery` 检查决定。[Apple M3 说明](https://www.apple.com/newsroom/2023/10/apple-unveils-m3-m3-pro-and-m3-max-the-most-advanced-chips-for-a-personal-computer/)

对当前 Slang → SPIR-V → MoltenVK/Metal 路径，需优先检查：probe 非连续读取、同址原子竞争、通用材质 shader 的资源占用、全屏 RT 往返和 compute/transfer 同步。把局部数据放进 threadgroup memory 或一律改成 half，并不保证更快；Apple 对 M3/A17 Pro 特别指出应结合新缓存层级、数据类型和资源利用率选择优化。[Metal shader 性能建议](https://developer.apple.com/videos/play/tech-talks/111373/)

“软件 tracing 被带宽/低 occupancy 限制”目前是合理假设，**尚无本轮 GPU counters 支持**。用 Xcode Metal debugger/Instruments 观察 limiter、occupancy、内存等待、spill 和 SIMD 利用率后再定性。[GPU occupancy 检查](https://developer.apple.com/documentation/xcode/finding-your-metal-apps-gpu-occupancy)

## 5. 本机观察：为何仅看 FPS 容易得出错误结论

2026-09-14 在本机 Apple M3 Max（MoltenVK，1280×720，SDR，Immediate，`--agent-validation`）上对
GIBootcamp 的短时整帧测量中，SoftwareTracing 与旧版 SoftwareModern 都约 8.33 ms / 120 FPS。那组数据
针对的是已删除的 Modern 路径，只保留下面的方法论结论。

### 5.1 整帧时间证明什么、没有证明什么

[BenchMark.cpp](../../src/Application/Render/gkNextBenchmark/Common/BenchMark.cpp) 使用 `Window::GetTime()` 累加两次 tick 间的 wall-clock 时间。它测到的是整帧，包含 CPU、等待和提交，**不是 shading GPU timestamp**。

日志明确显示：`delta=wall clock burstLimit=off presentMode=unsynchronized display=120.00Hz`。结果仍贴近 120 Hz，说明这条路径存在强烈的显示/提交节奏限制嫌疑；不能简单归咎于引擎主动限帧，更不能认定 GPU shader 正好各需 8.33 ms。下一步应测 CPU 的 `fence`、`acquire-frame`、present 等待与 GPU `[gpu]`/`shadingpass`。

[FrameSubmission.cpp](../../src/Engine/Rendering/FrameSubmission.cpp) 每次会等前一次 submit fence，`kFramesInFlight=1`；submit 又以 `ALL_COMMANDS` 等待 image-available。这限制了录制/执行的重叠，也把独立 offscreen 工作挂在 drawable 可用性后面。但 CPU/GPU 主循环不是简单的全串行加法，仍需时间线确认实际重叠和空泡。

**不建议把 frames-in-flight 直接改成 2 当作首个修复。** 当前共享 scene buffer、ambient arena 和资源生命周期需要一起审计。更安全的顺序是先分离 GPU 执行耗时与 WSI 等待，再考虑延迟 acquire、独立 offscreen 提交以及资源分帧。

### 5.2 烘焙自适应预算是另一个比较陷阱

[AmbientBakeScheduler.hpp](../../src/Engine/Rendering/AmbientBakeScheduler.hpp) 使用：

```text
targetMs = 1000 / bakeTargetFps × 1.05
bakeBudgetMs = max(0, targetMs - nonBakeGpuMs)
nextGroups ≈ bakeBudgetMs / measuredMsPerGroup
```

默认 60 对应 17.5 ms；若两个 renderer 都有 dirty work，Modern 的更低前台成本可能换成更多 bake groups，整帧仍接近同一预算。收益应表现为更快收敛，不一定立即表现为更多 FPS。这是调度目标，不是硬性 60 FPS cap；没有 dirty brick 时 scheduler idle。

因此必须分别报告：冷启动收敛时间、dirty 更新期间前台帧时间、完全收敛后的稳定帧时间。

## 6. 优化顺序

| 优先级 | 改动 | 验证重点 | 主要边界 |
| --- | --- | --- | --- |
| P0 | 建立 GPU 分项基线、核实 WSI 等待、分离 bake 活跃/稳定状态 | 三个 renderer 的 GPU ms、CPU wait 和实际 render extent | FPS 触顶的数据不能用来算 shader 加速比 |
| P1 | bake 固定复制计入预算，优化快照/dirty 粒度（3.1） | copy ms、trace ms、总收敛时间、动态场景 p95 | 保留邻居读快照和读写同步 |
| P2 | SoftwareModern 的间接 diffuse 半分辨率求值 + 深度/法线引导重建 | 探针 gather 占比、边缘与运动重建质量 | 只有 gather 成为瓶颈时才值得；直接光保持全分辨率 |
| P2 | Tracing 路径按需求写 RT；重评 classify 与 compose 成本 | SurfaceBuild + classify + shade + compose 合计时间 | 保留调试、多视图和 upscaler 输入契约 |
| P3 | 限定精确镜面像素的 DDA/SSR，优化 analytic 面光候选集 | 反射完整性、候选数和追踪耗时 | 不能因减少候选漏掉远方反射光源 |
| P3 | CPU 提交/WSI 重叠与多帧资源模型 | GPU 空泡、CPU 录制、延迟及数据竞争 | 不是简单增加 swapchain image 或 frame 数 |

每项只有在重复测量中超出噪声区间且画质通过时才记为收益。

## 7. 后续可执行验证方案

### 7.1 先做可归因的 baseline

1. 固定代码、编译配置、驱动、GPU、电源/热状态；确认没有其他 GPU 重负载。不要擅自关闭用户程序。记录 scene/camera、材质统计、光源数和渲染像素数。
2. 先用 None upscaler、相同 `r.samples=2`、checkerboard off、post-filter off、相同 CSM/大气/compose 设置。然后单独补测实际使用的 Native TAAU/质量档，核实 render extent，而不仅看窗口尺寸。
3. 静态对比需等待 CPU voxel 工作和 GPU bake 全部 idle；移动/动态场景另开一组。现有固定 warmup 不会自动等待 bake，必须根据日志或新增完成条件确认。
4. 每场景用 ABBA，至少三组；计时窗口建议不少于 10 s，保留每帧样本用于 median/p95。现有 CSV 只有平均值，不能从它推算 p95。
5. 720p、1440p 各一组；若整帧仍贴近显示刷新率，以 GPU 时间为准。`--agent-validation` 适合软件路径隔离，但结果不自动代表正常可见窗口的 present 性能。

场景至少包括：GIBootcamp（probe/漏光）、MaterialShowcase（粗糙度/金属/玻璃）、LightingShowcase（有限光源），加用户实际觉得“差距很小”的场景与视角。`gkNextMotionBenchmark` 当前只接受注册的 `.proc` DemoScene；用户 glTF/SCAD 场景应通过 `gnb validate/shot` 或普通 renderer + Tracy 测，不要直接塞进 benchmark 配置。

基准工具还需注意两个细节：`--benchmark-config` 应传绝对路径，避免运行时工作目录/资源根解析导致读取失败后悄悄运行默认场景；`ApplyCurrentRunSettings` 会为 SoftwareTracing + Native TAAU 自动开启 post-filter，时序又涉及当前 renderer 状态，测试该组合时应明确统一两边的 filter 配置并核实实际生效值。本轮 `upscaler.type=0` 不进入这条特殊分支。现有配置格式可参考 [motion_benchmark.example.json](../../assets/configs/motion_benchmark.example.json)，不要直接采用其三秒预热作为 bake 已完成的保证。

### 7.2 计时与消融

现有 Tracy 区域可以先看：`[gpu]`、`sw-lightbake`、`MShader cull`、`visibility pass`、`shadow pass`、`surface build`、`shading classify`、`shadingpass`、`sample compose`、`temporal upscaler resolve`、`Temporal a-trous filter`、`ui`。参考 [Tracy 使用指南](../guides/tracy-profiling.md)。

各 renderer 的 `shadingpass` 计时范围不一定一致（是否包含资源 transition）。细粒度比较应统一包围范围，或对完整的 SurfaceBuild → Compose 区间计时；不能把差出的同步时间全归为 shader。

建议增加以下**尚未实现**的诊断能力，分别开关，不把它们写成当前已有 CVar：

- primary direct / indirect / glossy proposal 的分项 shader 或计数器；
- 探针 gather 的平均有效角数、cascade fallback 数；
- DDA 步数、光源候选数；
- bake copy 与 bake trace 的独立 GPU 时间；
- 等待 bake idle 的测量起点，以及固定视角/固定相机时间段模式。

一次只改一项。关闭直接光、GI 或防漏光的实验只用于成本归因，不是最终画质验收。`r.gi.indirectIntensity=0` 只把探针反弹能量缩为 0，不是“停止执行 GI”的开关。

### 7.3 画质与回归标准

| 项目 | 最小验证内容 |
| --- | --- |
| 正确性 | 单面积光、单太阳、仅天空分别测试；粗糙度扫描；间接系数 0/1/2；无不合理能量突变 |
| 防漏光 | 薄墙、墙角、室内外接缝、细柱、cascade 交界、缺失 brick |
| 动态质量 | 相机旋转/平移、反遮挡、移动光源、金属/玻璃、低分辨率 GI 的边缘与拖影 |
| 公平性 | 同 scene/camera、samples、实际分辨率、bake 状态和完整后处理配置 |
| 性能 | 稳态 GPU median/p95、前台 CPU 等待、dirty 更新 p95、收敛时长同时报告 |

先完成 P0/P1，再决定是否推进 P2。每项只有在重复测量中超出噪声区间且画质通过时才记为收益；不能用本轮 120 FPS 数据作为未来优化的精确基准。

实际修 shader/engine 时按仓库规则执行 targeted `./gnb.sh build` 和相关单元测试；视觉验证先用 `./gnb.sh shot --scene <scene>`，需要回归对比时再跑 `gkNextVisualTest`。本次文档分析未实施这些修复，也未宣称它们已通过视觉验证。
