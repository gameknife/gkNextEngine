---
title: "大气散射与高度雾架构"
category: design
status: 现行
owner: engine/rendering
created: 2026-07-29
last_updated: 2026-11-04
---

# 大气散射与高度雾架构

本文定义 gkNextEngine 的程序化大气（sky atmosphere）与高度雾（height fog）架构。
核心约束是**与现有渲染路径解耦**：大气子系统只做"生产者"，渲染器通过既有抽象消费，
不在任何 logic renderer 内部出现大气代码。

实现入口：`src/Engine/Rendering/Atmosphere/`、`assets/shaders/Sky.*.comp.slang`、
`assets/shaders/common/Sky.slang`、`assets/shaders/Process.AtmosphereComposite.comp.slang`。

M0–M3 已于 2026-07-29 实现并验收。体积雾光轴与真正的介质散射是按需候选方向，不属于当前
实现承诺。

> **2026-08-05 至 2026-09-14 期间本功能处于关闭状态。** `Common.SampleSkyRadiance` 的大气分支
> 连同它的 `if (!AtmosphereEnabled(camera))` 一起被整段注释掉（commit `b40f1d00`，起因是
> lavapipe 软件 ICD 上的异常），结果是 LUT 照常计算、composite 照常跑，但天空本身永远取 IBL
> 回落值——开了大气的场景表现为纯黑天空。2026-09-14 已恢复并在 Android 真机确认正常。
> **不要再用注释 shader 的方式排除大气**，用下面的 `r.atmosphere.enable`。

## 当前实现与验证入口

- `TimeOfDayObservatory.proc` 是昼夜效果演示场景，由 Environment `AnimationTrack` 连续驱动太阳高度角；
  天空和太阳基础色保持白色，昼夜色彩由大气散射与透射统一产生。
- `assets/agentscripts/atmosphere.agentscript.json` 验证场景大气开关、运行状态与 LUT 调试视图并截图。
- `KilometerWorld.proc` 同样默认启用大气、空中透视与高度雾，用于大尺度世界距离效果验证。
- `gkNextRenderer` 的 Renderer Settings 中提供统一的 `Environment` 面板，将天空/太阳光照、
  大气、空中透视和高度雾放在同一处调整。
- `FogStartDistance` 是**相对相机的射线距离**：介质积分从
  `cameraPosition + rayDirection * FogStartDistance` 开始，不依赖世界原点。
- 高度雾同时覆盖表面和环境天空；天空射线积分到无穷远，向上逐渐离开雾层，地平线达到
  `FogMaxOpacity`。Studio 背景、强制黑底和关闭的天空不参与，天空不重复叠加 AP volume。
- `RT_SCENE_COLOR` 在 Compose / GTAOCompose 后已经乘过 `PaperWhiteNit / 40000`；
  composite 必须对 AP 与高度雾的内散射应用同样曝光，不能直接混入未曝光辐射亮度。
- `r.atmosphere.enable` 是渲染器级总开关，独立于场景的 `EnvironmentSetting::AtmosphereEnabled`，
  见下面"参数所有权与编辑器集成"。
- NextDayz 的过程天光用 `FTimeConfig::DaySkyLuminanceScale` 标定可见天空与 GI 的共同光源；
  `OvercastSkyFactor` 独立控制阴天漫射天光，不能沿用关闭直射太阳时的衰减来压暗整个天空。
- CPU 天空 SH 除太阳方向与大气参数外，也跟踪入射辐照度和相机海拔；太阳不动时修改颜色或
  强度同样会刷新。`Test_Atmosphere.cpp` 用真实引擎帧验证这一点。
- M4 的 froxel 体积雾光轴与 PathTracing 真正介质散射留待明确需求后另行设计。

## 目标与非目标

**目标**

- 物理基础的程序化天空：Rayleigh + Mie + 臭氧吸收 + 多次散射，随太阳高度角连续变化（地平线红移、蓝时刻、黄昏）。
- 大气透视（aerial perspective）：远处几何按距离与高度产生消光与内散射。
- 指数高度雾：可独立于大气开关的美术向雾，含起始距离、最大不透明度、雾色。
- 太阳直射色随大气透射率变化（日落变红），且**不改动任何直接光照 / CSM / ReSTIR 代码**。
- **所有会采样天空的渲染器表现一致**：PathTracing、PathTracingLite、SoftwareTracing、
  SoftwareModern、SoftwareModernNoAmbient。这个约束是"对所有已注册且消费天空的渲染器成立"，
  不是对某个固定清单成立——`ERT_PathTracingLite` 就是成文之后加进来的。
  **VoxelTracing 例外且不在此约束内**：`Core.VoxelTracing.comp.slang` 只在
  `BACKGROUND_MODE_STUDIO` 下调 `SampleVisibleBackground`，其余情况背景是写死的
  `float4(10,10,10,0)` 常量，因此它既看不到 IBL 天空也看不到大气天空。这是它自身的取舍，
  与大气无关，不要当成大气回归。
- GI（AmbientCube 烘焙）与天空保持一致，不出现"天空变了但间接光没变"。

**明确的非目标**（本设计不覆盖，后续里程碑另行授权）

- froxel 体积雾与体积阴影（god rays / 光轴）。当前设计留出接口但不实现。
- PathTracing 的真正介质散射（光线在雾中多次散射）。PT 与光栅渲染器一样走屏幕空间大气透视。
- 云层、天气系统、降水。
- **跳过 AP volume、按机型分档、运行时自适应质量**。移动端目前是一套固定的减半档位（见下面
  "移动端档位"），不随设备性能变化，也不会在低端机上进一步退化。

## 现状与约束

改动前的事实（均已在代码中核实）：

- 全仓没有任何 fog 实现。天空的唯一来源是 HDR equirect IBL。
- 天空辐射采样只有一个入口族：`Common.SampleIBL` / `SampleIBLRough` / `SampleIBLDiffuse`
  （`assets/shaders/common/SceneSampling.slang`）。高频走 bindless 贴图，辐照度走
  `GPUScene.HDRSHs[SkyIdx]` 的 3 阶球谐。
- 全仓天空采样点：`common/PathTracingRenderer.slang`（bounce miss、primary miss）、
  `common/SwModernShading.slang`（SoftwareModern 家族的背景、`FSkyIndirect` / `FAmbientCubeIndirect` 的 diffuse 与 specular）、
  `common/AmbientCubeBaker.slang`（GI 烘焙）、`Bake.ClearAmbientCubeCache.comp.slang`（cache 默认值）。
- 太阳是解析 disk：角半径 0.25°，`Common.EvaluateAnalyticSunDisk` 返回 `SunColor.rgb / SunSolidAngle()`。
  即**引擎把 `UniformBufferObject::SunColor` 当作太阳辐照度使用**。
- 五个渲染器全部写 `Bindless.RT_PREV_DEPTHBUFFER`（当帧 NDC 深度，名字是历史遗留），
  GTAO 已依赖它重建世界位置。
- 五个渲染器全部以写 `Bindless.RT_SCENE_COLOR` 结束。
- `VulkanBaseRenderer::RenderViewToBank()` 中 `logicRenderer.Render()` 之后是唯一
  "所有渲染器都跑完、upscale/resolve 之前"的统一位置，且天然按 RenderView bank 工作。
- `UniformBufferObject` 在 `assets/shaders/common/BasicTypes.slang` 中由 C++ 与 Slang 共享
  （C++ 侧经 `Engine/Assets/GPU/UniformBuffer.hpp` include）。
- AmbientCube 每帧逐 cascade 持续烘焙，因此天空变化无需显式失效接口，会自然渐进收敛。
- `VoxelTracing` 的 contract 只声明 `ERenderOutput::Color`，不含 `Depth`。

## 架构总览

大气子系统是纯生产者：算 LUT、发布参数、提供一个 composite pass。引擎侧只有**三个消费接缝**。

```
                    ┌─────────────────────────────────────────┐
                    │  FAtmosphereSubsystem (Engine/Rendering) │
                    │  · 参数脏检测与 LUT 生命周期              │
                    │  · 每帧 dispatch 4 个 compute pass        │
                    │  · CPU 侧 SH 投影 + 太阳透射率            │
                    └───────────────┬─────────────────────────┘
                                    │ 发布
        ┌───────────────────────────┼───────────────────────────┐
        │                           │                           │
  Seam A: 辐射源              Seam B: 视线介质            Seam C: GI 一致性
  common/Sky.slang         Process.Atmosphere-        hdrSphericalHarmonics_
  （7 个采样点各改一行）      Composite.comp.slang        + ubo.SunColor
                            （RenderViewToBank 内一次）   （渲染器零改动）
```

### Seam A — 天空辐射：一个函数替换现有 IBL 调用

新增 `assets/shaders/common/Sky.slang`，提供唯一的天空查询入口：

```slang
namespace Common
{
    public bool   AtmosphereEnabled(UniformBufferObject camera);
    // 世界空间方向的天空辐射亮度。roughness 只用于 IBL 回落路径的 mip 选择。
    public float4 SampleSkyRadiance(float3 dir, float roughness);
    // 可见背景（Studio 灰底 / ForceBlackBackground 优先，否则转 SampleSkyRadiance）。
    public float4 SampleVisibleBackground(float3 dir);
    // Lambert cosine 卷积后的天空辐照度。目前**没有调用方**——diffuse 与 GI 都直接用
    // SampleSkyRadiance(n, 1.0) 或 HDR SH 路径。保留为公开入口，删除前先确认。
    public float4 SampleSkyIrradiance(float3 normal);
}
```

内部分发：

```
SampleSkyRadiance(dir, roughness):
    if (!AtmosphereEnabled(camera))
        return Camera.HasSky ? SampleIBL(SkyIdx, dir, SkyRotation, roughness)
                               * SkyColor * SkyIntensity
                             : 0;
    lutRadiance   = SkyViewLut.SampleLevel(SkyViewUv(dir, sunDir))
    // 解析单次散射兜底：LUT 尚未收敛、或某个方向在 LUT 参数化下天然取不到值时接管。
    // 地平线以下的半球主要由它供光——SkyView LUT 那里被地面截断，近似为 0。
    analytic      = (1 - T_view) * (scattering / extinction) * T_sun * (rayleighPhase + miePhase)
    unitRadiance  = max(lutRadiance, analytic)
    return unitRadiance * Camera.SunColor.rgb * SkyColor.rgb * SkyLuminanceScale;
```

`max(lutRadiance, analytic)` 是有意为之，不是冗余：去掉它地平线以下会塌成纯黑。改动这一行前
先用 `r.atmosphere.debugMode 3` 看一眼 LUT 本身长什么样。

7 个采样点各改一行。**五个渲染器的着色逻辑、AmbientCube 烘焙、GTAO compose 均无需其它改动。**

> 曾评估过的备选方案：把大气渲成 equirect 贴图，经 `GlobalTexturePool::BindSampleTexture`
> 绑定后把 `EnvironmentSetting::SkyIdx` 指过去，可做到渲染器零改动。**不采用**，原因是
> 它需要 GPU→CPU readback 才能产出 SH（延迟一帧）、多一次 equirect 重采样损失，且
> `SampleIBL` 中 `min(float4(10,10,10,1), ...)` 的硬 clamp 会截断太阳附近的高亮度。
> 该路径可作为 M1 前的一次性原型验证手段，不作为交付形态。

### Seam B — 大气透视与高度雾：一个 pass 覆盖全部渲染器

`Process.AtmosphereComposite.comp.slang`，在 `RenderViewToBank()` 里 `logicRenderer.Render()` 之后执行：

1. 读 `RT_PREV_DEPTHBUFFER`，用 `Camera.ProjectionInverseUnJit` / `ModelViewInverse` 重建世界位置与视距。
2. 天空像素（深度为远平面/无效值）**跳过**——天空辐射本身已含全部大气效应，再叠加会双重计数。
3. 视距在 `AerialPerspectiveMaxDistance` 内：采 AP froxel volume 得到 `(inScatter, transmittance)`；
   超出则钳到最后一片（Hillaire 的标准做法）。
4. 若高度雾开启，再叠加解析指数高度雾（与大气透视相乘合成，顺序在下面"合成顺序"一节固定）。
5. `sceneColor.rgb = inScatter + sceneColor.rgb * transmittance`。
6. **保持 `sceneColor.a` 不变**——`Process.Compose.comp.slang` 用 alpha=0 表示 `noSkyBackground`
   （编辑器透明背景），雾不得污染该语义。

门控条件（不出现任何 renderer-type switch）：

```cpp
HasAll(contract.outputs, ERenderOutput::Color | ERenderOutput::Depth) && atmosphereEnabled
```

VoxelTracing 因此自动豁免。

**为什么放在 upscale 之前**：大气透视是低频信号，在渲染分辨率施加后交给 DLSS/FSR 与几何一起
重建，与 UE 的做法一致；放在 upscale 之后会与 motion vector 不匹配并在边缘产生 ghosting。

### Seam C — GI 与太阳色一致性：CPU 侧产出，渲染器零改动

两件事都在 CPU 完成，因此下游代码完全不知道大气存在：

1. **天空 SH**：`SkyIrradianceProjector` 用同一套大气模型做低成本方向积分（128 方向 × 16 步
   raymarch，移动端步数减半为 8；**方向数两端都是 128**，减半的只有 raymarch），投影成 3 阶 SH，
   写入 `GlobalTexturePool::GetHDRSphericalHarmonics()` 的保留槽位。
   既有的 `Scene::UpdateHDRSH()` 上传路径原样复用，`AmbientCubeBaker` / `SampleIBLDiffuse` 无改动。
2. **太阳透射率**：CPU 求 `TransmittanceToSun(cameraAltitude, sunZenith)`，直接乘进
   `Engine.CameraUbo.cpp` 里填的 `ubo.SunColor`。于是 CSM 直接光、ReSTIR DI、
   `EvaluateAnalyticSunDisk`、PathTracing 的 sun NEE **全部自动获得日落红移**，一行都不用改。

## 数据契约

### FAtmosphereParams

C++ 与 Slang 共享定义，放在 `assets/shaders/common/Atmosphere.slang`（沿用 `BasicTypes.slang`
的 `#ifdef __cplusplus` / `ALIGN_16` 模式）。

```slang
public struct ALIGN_16 FAtmosphereParams
{
    public float3 RayleighScattering;   public float RayleighDensityH;    // 散射系数 1/km，标高 km
    public float3 MieScattering;        public float MieDensityH;
    public float3 MieAbsorption;        public float MiePhaseG;           // Henyey-Greenstein g
    public float3 OzoneAbsorption;      public float OzoneCenterAltitude;
    public float3 GroundAlbedo;         public float OzoneWidth;

    public float BottomRadius;          // 行星半径 km（默认 6360）
    public float TopRadius;             // 大气顶 km（默认 6460）
    public float WorldUnitsPerKm;       // 世界单位 -> km 的换算
    public float WorldOriginAltitude;   // 世界 y=0 对应的海拔 km

    public uint  TransmittanceLutId;    // bindless sample slot
    public uint  MultiScatterLutId;
    public uint  SkyViewLutId;
    public uint  AerialPerspectiveLutId;

    public float AerialPerspectiveMaxDistance; // 世界单位
    public float SkyLuminanceScale;     // 美术向天空亮度倍率（默认 1.0）
    public uint  Flags;                 // bit0 天空 bit1 大气透视 bit2 高度雾
    public float Pad0;

    public float3 FogInscatteringColor; public float FogDensity;
    public float  FogHeightFalloff;     public float FogBaseHeight;
    public float  FogStartDistance;     public float FogMaxOpacity;
};
```

### UBO 只增加一个地址字段

`UniformBufferObject` 已经很臃肿，**不允许**为大气展开一堆散字段。只在尾部追加：

```slang
public uint64_t AtmosphereParams;   // 0 == 大气关闭
public uint64_t AtmosphereReserved0; // 保持 16 字节尾对齐
```

后续新增大气参数只改 `FAtmosphereParams`，UBO 布局不再变动。这是本设计的一条硬性不变量。

### LUT 规格

| LUT | 分辨率 | 格式 | 依赖 | 重算时机 |
|---|---|---|---|---|
| Transmittance | 256 × 64 | RGBA16F | 仅介质参数 | 参数脏 |
| MultiScattering | 32 × 32 | RGBA16F | 介质参数 + 地面反照率 | 参数脏 |
| SkyView | 192 × 108 × `r.atmosphere.skyViewLutScale` | RGBA16F | 太阳方向 + 相机海拔 | 每帧（scene-global） |
| AerialPerspective | 32 × 32 × 32 | RGBA16F | 相机视锥 + 太阳方向 | 每帧（仅 primary view） |

参数化沿用 Hillaire 2020：Transmittance 用 `(cosViewZenith, altitude)`；SkyView 在地平线附近
用 `sqrt` 非线性纬度映射保证地平线细节；AP volume 的 Z 片在 `[0, AerialPerspectiveMaxDistance]` 上线性分布。

显存合计 < 1 MB。

### 移动端档位

Android 与 iOS 跑同一套 shader 和同一条管线，只是**每根轴的分辨率和每条 raymarch 的步数都取桌面的
一半**。没有第二套代码路径，也没有运行时分档。

| | 桌面 | 移动端 |
|---|---|---|
| Transmittance LUT | 256 × 64 | 128 × 32 |
| MultiScattering LUT | 32 × 32 | 16 × 16 |
| SkyView LUT（基准） | 192 × 108 | 96 × 54 |
| AerialPerspective volume | 32³ | 16³（体素数降到 1/8） |
| Transmittance 积分步数 | 40 | 20 |
| SkyView 主步数 / 太阳透射 | 32 / 12 | 16 / 6 |
| AerialPerspective 主步数 / 太阳透射 | 16 / 8 | 8 / 4 |
| CPU SH 投影积分步数 | 16 | 8 |

两处开关必须同时成立，否则分辨率和步数会各走各的：

- C++ 侧（LUT 尺寸、CPU SH 投影）用 `#if IOS || ANDROID`，与仓库其它地方的移动端判断一致。
- Shader 侧用 `PLATFORM_MOBILE`，由 `assets/cmake/SlangShaders.cmake` 在 `ANDROID OR IOS` 时定义。
  **不要用 `PLATFORM_APPLE` 代替**——CMake 的 `APPLE` 在 macOS 和 iOS 上都为真，它回答不了
  "是不是手机"。

步数常量集中在 `Atmosphere.slang` 的 `Atmosphere.STEPS_*`，四个 pass 都从那里取；不要在各自文件里
写字面量，SkyView 和 AerialPerspective 的步数必须保持同一量级，否则两者共享的地平线会对不上。

`r.atmosphere.skyViewLutScale` 在移动端仍然可用，但它是相对**移动端基准**（96×54）缩放的，
所以手机上设 2.0 得到的是 192×108，正好是桌面基准，而不是桌面的两倍。

AP volume 的 dispatch 由 `aerialPerspectiveExtent` 推导（`GetSafeDispatchCount(w, 8), ..., depth`），
不是手写的组数——shader 只按图像自身尺寸做边界检查，手写组数一旦覆盖不全，LUT 尾部会留着上一帧的
旧值，不会报错。

启动时会打印一行 `Atmosphere LUTs (<mobile|desktop> profile): ...`，真机上用它确认档位生效，
不要靠"应该编进去了"推断。

**辐射单位约定（关键）**：LUT 以"太阳辐照度 = 1"的无量纲单位计算，输出的天空辐射亮度单位为 `1/sr`。
运行时乘 `Camera.SunColor.rgb`（引擎已把它当辐照度用）即得引擎单位。这样天空与
`EvaluateAnalyticSunDisk` 的 `SunColor / SunSolidAngle` **自动同尺度，不引入任何魔法常数**。

副作用：大气模式下 `EnvironmentSetting::SkyIntensity` 不再参与天空亮度（它是 IBL 专用旋钮），
天空亮度由 `SunIntensity` 与 `SkyLuminanceScale` 共同决定。切换到大气模式时画面会相对现有 IBL
默认值（`SkyIntensity=100`，被 clamp 到 10 后约为 1000）变暗，属预期，需在 M1 做一次标定。

### 合成顺序（固定，不得更改）

对一个表面像素：

```
E = max(PaperWhiteNit / 40000, 1e-6)         与 Compose 相同的曝光
L_surface                                  logic renderer 输出（已曝光）
L1 = E * inScatter_AP + L_surface * T_AP    大气透视
L2 = E * fogColor * (1-T_fog) + L1 * T_fog  指数高度雾
sceneColor.rgb = L2                        alpha 不变
```

高度雾在大气透视之后，因为它在语义上是"更近的局部介质"。天空不再叠加 AP volume，
但仍沿可见射线积分高度雾，使地平线与被雾遮挡的几何衔接。

## Pass 调度与资源状态

- **Transmittance / MultiScattering**：参数脏时在 `BeginSceneFrame()` 中 dispatch 一次。
- **SkyView**：每帧在 `BeginSceneFrame()` 中 dispatch，视为 scene-global。
  相机海拔取 primary view。这是一处有意的近似——见"已知限制"。
- **AerialPerspective volume**：每帧只为 primary view 在 `PreRenderPerView()` 后 dispatch。
- **Composite**：每个满足 contract 门控的 view 在 `RenderViewToBank()` 中 `logicRenderer.Render()`
  之后执行。非 primary view 没有 AP volume，退化为纯解析高度雾。

资源状态一律经 `TransitionActiveViewImages` / `AuxiliaryImageStates()` 声明，不得手写 barrier：

- `RT_SCENE_COLOR`：`Compute` + `ShaderRead | ShaderWrite`（同像素读改写，无竞争）。
- `RT_PREV_DEPTHBUFFER`：`Compute` + `ShaderRead`。
- LUT 图像由大气子系统自己用 `FResourceStateTracker` 管理，写后转 `SHADER_READ_ONLY_OPTIMAL`。

## 参数所有权与编辑器集成

新增 `Assets::AtmosphereSetting`（放在 `Engine/Assets/Core/Model.hpp`，与 `EnvironmentSetting` 并列），
由 `Runtime::EnvironmentComponent` 持有并经 `REFLECT_COMPONENT` 暴露，从而自动获得：
PropertyPanel 编辑 UI、undo/redo、脚本绑定、场景序列化。

场景功能开关属于 `EnvironmentSetting`，并由 `EnvironmentComponent` 反射和序列化：

- `AtmosphereEnabled` — 大气天空总开关（关闭时回落 HDR IBL）
- `AerialPerspectiveEnabled` — 大气透视开关
- `HeightFogEnabled` — 高度雾开关

三个功能开关默认均关闭。以下性能/诊断选项仍是运行时 cvar：

- `r.atmosphere.enable` — **渲染器级总开关，默认开**。它压在场景开关之上：关掉后
  `AtmosphereSubsystem::Enabled()` 返回 false，`ParamsAddress()` 与 `FAtmosphereParams::Flags`
  同时归零，LUT pass 不再 dispatch，全部消费者在同一帧统一回落 IBL 路径。
  这是驱动出问题时的正确排除手段——它取代了历史上"注释掉 `Sky.slang`"的做法。
  设置面板 Environment > Atmosphere & Fog 顶部的 "Atmosphere Supported" 是同一个开关。
- `r.atmosphere.skyViewLutScale` — SkyView LUT 分辨率倍率（性能调试用）
- `r.atmosphere.debugMode` — 0 关 / 1 只看 inScatter / 2 只看 transmittance / 3 只看 SkyView LUT

两级开关分工明确：`AtmosphereEnabled` 回答"这个场景想不想要大气"（场景数据，随 glb/scad 走），
`r.atmosphere.enable` 回答"这台机器能不能跑大气"（本机设置，Archive 到 cvar 用户配置）。

`AtmosphereSetting` 及其三个功能开关都是**场景数据**（存进 glb/scad）。主程序的
Renderer Settings 直接编辑当前 Environment，因此切换场景时会恢复各场景自己的环境状态。

## 不变量

修改本子系统时必须守住：

1. 大气代码不得出现在任何 `LogicRendererBase` 子类内部。渲染器只通过 `common/Sky.slang` 消费。
2. UBO 只持有 `AtmosphereParams` 地址，不得展开字段。
3. composite pass 只按 `FRendererContract` 位门控，不得引入 renderer-type 判断。
4. 天空像素不叠加 AP volume（大气散射已由天空 LUT 计算），高度雾仍覆盖环境天空。
5. `sceneColor.a` 的 `noSkyBackground` 语义不得被修改。
6. LUT 辐射单位是"太阳辐照度 = 1"，与 `EvaluateAnalyticSunDisk` 共尺度；不得引入独立的亮度魔法数。
7. 太阳透射率在 CPU 侧折进 `ubo.SunColor`，不得在着色器里重复施加。
8. 大气关闭时，全部代码路径必须与改动前等价。
   **注意 `gnb shot` 验证不了这一点**：PathTracing 下它不可复现——AmbientCube 烘焙按
   `r.ambientCube.bakeTargetFps` 推进，取决于墙钟时间，因此代码一字未改的两次连拍在 1080p 下
   也会有 max≈166 / mean≈0.8 的逐像素差（2026-09-14 实测）。要证明"没改变桌面行为"，
   用 shader 的 SPIR-V 逐字节对比；截图只能用来判断"看起来还对"。
9. **求方位角基准一律走 `Atmosphere.HorizontalDirection()`，不得手写
   `normalize(float3(x,0,z) + epsilon)`。** 正上/正下方向的水平分量恰好为零，epsilon 平方后
   在做降精度或 flush-to-zero 的驱动上会归零，`normalize` 随即产出 NaN；而
   `Bake.ClearAmbientCubeCache` 正好采样 `(0,±1,0)`，这不是边角情况是必然情况。
   更重要的是 SkyView LUT 的正向映射（`Sky.slang`）与反向映射（`Sky.SkyView.comp.slang`）
   必须对同一个兜底轴达成一致，各写各的 epsilon 会让两端错开。
10. 关闭大气的唯一受支持方式是 `r.atmosphere.enable`。不得再通过注释 shader 代码来屏蔽
    ——那样 LUT pass 仍在跑，画面症状（纯黑天空）也不指向真正的原因。
11. 移动端档位的两个条件必须成对改：C++ 的 `#if IOS || ANDROID` 与 shader 的 `PLATFORM_MOBILE`
    （由 `SlangShaders.cmake` 的 `ANDROID OR IOS` 定义）。只改一边会让 LUT 分辨率和 raymarch
    步数在某个平台上错配，而这不会报错，只是画质与开销对不上。

## 已知限制与取舍

- **SkyView LUT 是 scene-global**，用 primary view 的相机海拔计算。多视图若海拔差异巨大
  （例如缩略图相机在地下、主相机在山顶）天空会有偏差。当前多视图用例（缩略图、材质预览）不受影响。
- **AP volume 只给 primary view**。次级 view 退化为解析高度雾，远景大气透视缺失。
- **PathTracing 的二次反弹不带介质**。屏幕空间大气透视只作用于 primary ray 的可见表面，
  镜面反射中的远景不会有雾。这是本期明确的取舍，见"非目标"。
- **3D 图像的 bindless 支持已就绪**，不再是不确定项。引擎侧见
  [渲染运行时架构 · Bindless 资源维度](rendering-runtime-architecture.md#bindless-资源维度)：
  `VulkanBaseRenderer::CreateStorageImage3D` 创建并绑定 volume 资源，
  shader 侧用 `Bindless.GetStorageTexture3D<T>()` / `Bindless.GetSampleTexture3D()` 访问。
  AP volume 因此直接用真 3D 图像，2D tile atlas 退化方案已废弃。
  实施时需注意三点：volume 槽位取自 `RES_VOLUME_BASE` 区间且**不经 `ViewRT()` 重映射**；
  采样器必须用 `SamplerConfig::VolumeLut()`（三轴 clamp、无各向异性），否则 LUT 边界会出接缝；
  写后采样之间要有 `GENERAL -> SHADER_READ_ONLY_OPTIMAL` 的 layout 转换。
- **时间推进的 GI 收敛有延迟**。AmbientCube 每帧只烘一个 cascade，太阳快速移动时间接光会滞后若干帧。
  已确认可接受。

## 修改检查表

新增或修改大气相关代码时至少核对：

- 大气开 / 关两种状态下，**当前注册的每个采样天空的渲染器**都跑过一遍（写这条时是五个：
  PathTracing / PathTracingLite / SoftwareTracing / SoftwareModern / SoftwareModernNoAmbient；
  以 `ERendererType` 为准，不要照抄旧清单）。VoxelTracing 背景是常量，跑它只能验证没崩，
  验证不了天空。`gnb validate` 脚本里用 `r.rendererType` cvar 逐个切换，比每个渲染器开一次
  进程快得多。
- 两条关闭路径都要核：场景 `AtmosphereEnabled=false`，以及 `r.atmosphere.enable 0`。判据是
  "回落到 IBL 天空且不崩"，不是"与基线逐位一致"——见不变量 8。
- 太阳在地平线以下（夜间）、贴地平线（日落）、天顶（正午）三种角度都不出 NaN / 负值。
  天顶那一档专门覆盖不变量 9 的退化方向，不要跳过。
- 编辑器透明背景（`noSkyBackground`）未被雾污染。
- DLSS / FSR 开启与关闭下，摄像机快速移动不产生 ghosting 或雾闪烁。
- 至少两个不同相机的多视图场景（缩略图 + 主视图）渲染正常。
- GPU timer 中大气相关 pass 合计 < 0.5 ms @1080p（桌面预算）。移动端档位尚无实测预算：
  减半是按"桌面的一半"定的，不是从设备 profile 反推的，真机 GPU timer 数据仍然欠着。
- 改了移动端档位后，确认启动日志里 `Atmosphere LUTs (mobile profile)` 的数字是你预期的。
