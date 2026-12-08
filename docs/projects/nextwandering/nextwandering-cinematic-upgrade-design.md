---
title: "NextWandering 电影质感画面升级设计（零场景资产修改）"
category: design
status: 已实施（零场景资产修改；现行 CVar 与渲染契约见 docs/AGENT_GUIDE/NextWandering.md）
owner: NextWandering
created: 2026-12-08
last_updated: 2026-12-08
---

# NextWandering 电影质感画面升级设计（零场景资产修改）

关联文档：[NextWandering 专题指南](../../AGENT_GUIDE/NextWandering.md) · [NextWandering MVP 设计](nextwandering-mvp-design.md) · [货运任务地图设计](nextwandering-haul-design.md) · [直接样本后处理与 Upscaler 输入链](../../designs/direct-sample-post-chain.md) · [大气散射与高度雾架构](../../designs/atmosphere-and-height-fog-design.md)。

## 1. 目标、硬约束与现状诊断

### 1.1 目标与硬约束

本设计的目标是在 `NextWandering` 现有 54 秒一镜到底实时光追长镜头（`Shot` 模式）与 1.6 km 冰川盆地重卡越野（`Foot` / `Drive` 模式）基础上，将画面品质从“高规格实时光追 Demo”推向《流浪地球》式的 **IMAX 2.39:1 硬科幻重工业胶片电影质感**。

**唯一硬性前置约束：零场景资产修改（Zero Scene-Asset Touch）**
- **严禁修改** `assets/scad/**`（包括 `longtake_surface.scad`、`n017_layout.scad`、`kit_wandering.scad`、`we_suit.scad` 等）、`tools/nextwandering/n017_map.py`、地形 `.hmap` 及现有的磁盘纹理/模型文件。
- 所有视觉提升**必须且只能**通过以下三类途径实现：
  1. **引擎通用渲染/后处理管线扩展**（`src/Engine/Rendering/**`、`assets/shaders/Process.*.slang`、`assets/shaders/common/*.slang`，默认 CVar 对其他应用保持向后兼容）；
  2. **`NextWandering` 专属 External Render Pass 与着色器升级**（`Process.NextWanderingPlasma.comp.slang`、`NextWandering.Snowfall.{vert,frag}.slang` 及新增后处理分支）；
  3. **`NextWandering` C++ 运行时编排与场景加载钩子**（`BeforeSceneRebuild` / `OnSceneLoaded` / `OnTick` / `OverrideRenderCamera` / `FAtmosphere` / `gameplay.json`）。

### 1.2 现状源码审计与七大“实时 CG 感”瓶颈

当前 `NextWandering` 已具备硬件 `PathTracing` + `DLSSRayReconstruction` + `SHARC` + `ReSTIR DI`、局部体积云、三层对流风雪粒子、点火/轨道等离子光柱以及 `FAtmosphere::ApplyForShot` 分段环境光过渡。经源码逐层审计，制约其逼近电影成片质感的核心短板如下：

1. **色彩映射逐通道色偏与电影 DI 调色/胶片纹理空白**
   - `Process.TonemapAfterUpscaler.comp.slang` 与 `common/Tonemap.slang` 仅执行曝光、Bloom 累加与**逐通道 `GT_Tonemapping`**，无任何色域压缩、Color Grading（CDL / Split-Toning / LUT）、胶片红敏层光晕（Halation）或胶片颗粒（Film Grain）。
   - 逐通道曲线在超高动态辐射下引发明显色相偏移（Notorious 6 Hue Skew）：喷口炽橙等离子（功率 `1500`）偏成刺眼柠檬黄，主光柱深蓝偏成荧光青；同时 `DLSS-RR` 在低频雪原与装甲立面上过于平滑，缺少胶片颗粒打破“AI 降噪塑料感”。
2. **实时光追路径下景深（DoF）100% 失效，呈无限景深针孔画面**
   - 尽管 `FCameraRail` 已对 `FocalDistance` 和 `Aperture` 做了 PCHIP Hermite 插值并写入 `UniformBufferObject`，但实时 `Core.PathTracing.comp.slang` 主光线采用光栅化 `FVisibilityBufferRayCaster`（保证喂给 `DLSS-RR` 确定性的针孔 G-Buffer 与 Motion Vector），**完全忽略了 `Camera.Aperture`**；引擎后处理链也不存在屏幕空间景深 Pass，且 `camkey_` 与 `FVehicleCamera` 的 `Aperture` 默认均为 `0.0`。
   - 从眼前 1 m 的飞雪/轮胎到 10 km 外的行星发动机与 144 km 外的空间站同等锐利，丧失了巨构工业题材赖以建立体量感（Scale）的焦平面分离。
3. **2.39:1 仅有 UI 遮幅黑边，缺失变形宽银幕镜头（Anamorphic Lens）光学特征**
   - 缺少变形宽银幕镜头标志性的**水平拉丝眩光（Anamorphic Horizontal Streak）**、线性曝光空间物理暗角（$\cos^4\theta$ Optical Vignette）以及画面外边缘的切向微色散（Chromatic Aberration）。
4. **高度雾为各向同性常数混合，缺失太阳体积阴影（God Rays）与贴地吹雪流**
   - `Process.AtmosphereComposite.comp.slang` 中无局部云覆盖的像素仅执行 `lerp(params.FogInscatteringColor * exposure, color, fogTransmittance)`。
   - 既无太阳方向的米氏（Mie）前向散射银边，也未采样引擎现成的 4 级太阳 CSM 阴影贴图——28° 低仰角阳光穿过 52 m 深露天矿坑台阶、斗轮机巨臂与发动机基座峡谷时，空气中没有切割出任何丁达尔体积光柱，远景如同平铺一层均匀灰蓝幕布。
5. **自发光几何体与等离子光柱“只自亮、不照物、不穿雾”**
   - 场景中的 CN171 车头大灯、照明塔（`we_prop_light_mast`）、火石芯与警示灯均由 `we_m_emit` 自发光网格构成，无对应 `LightObject`。虽然 `NextWandering.Snowfall.vert.slang` 用解析锥体照亮了单辆车前的雪花，但**空气中无车灯体积光锥，车前凹凸雪辙也没有被车头聚光灯打出贴地长影**。
   - `Process.NextWanderingPlasma.comp.slang` 在主着色后直接加法写入 `RT_SCENE_COLOR`；25.7–30.1 s 点火期间，下方的 **12 辐金属喷口内壁（`we_mega_nozzle`）** 未受到脉动等离子强光的实时直接照明与高光反射。
6. **固定死曝光、刚性无震动滑轨与非标快门角**
   - `UserSettings::AutoExposure` 默认 `false` 且 `NextWandering` 未启用，全片固定曝光削弱了“幽暗坑底 → 数千兆瓦喷口点火眩目过曝 → 冲入漆黑深空星海浮现”的物理光比冲击。
   - `FCameraRail` 与 `FVehicleCamera::InCab` 刚性平滑，缺少重卡擦肩气浪、斗轮机机械共振与 28.83 s 点火冲击波微震（以及冲入太空真空瞬间归零的动静反差）。
   - `Shot` 模式硬锁 24 fps + `40 ms` 快门（接近 346° 全开快门，比标准电影 180° 快门的 `20.8 ms` 拖影长近一倍，且在 60/144 Hz 显示器上易出现非整倍刷新率采样顿挫），而 `Drive` / `Foot` 模式则一刀切关闭了运动模糊。
7. **太空地球纯朗伯着色、雪地缺次表面/冰晶微闪、车轮缺卷雪尾流**
   - `ConfigureEarthSurface` 将 `nextwandering_earth.jpg` 绑定为纯 `Material::Lambertian`，36–40 s 太阳贴近地球边缘时大西洋海面毫无镜面反光带，晨昏线也缺少球壳瑞利散射冷暖过渡。
   - 地面雪材质为纯漫反射粗糙电介质，未启用冰青色次表面包裹与逆光微晶闪烁；8×8 重卡行驶/打滑时车轮后方无卷雪尾流（Tire Snow Rooster-Tails）；`Process.NextWanderingPlasma` 未写 `RT_UPSCALER_REACTIVE`，在消费该掩码的超分路径（如 FSR）下易导致地球表面 300 根细微发动机光针被历史帧压暗。

---

## 2. 渲染管线拓扑与引擎架构护栏

### 2.1 升级后的帧管线数据流

为严格遵守 [直接样本后处理与 Upscaler 输入链](../../designs/direct-sample-post-chain.md) 的核心契约，新增处理按**升采样前（渲染分辨率）**与**升采样后（显示分辨率，纯单帧无颜色历史）**两段精确落位：

```text
[Core Shading (PathTracing / SwTracing / SwModern)]
   │  (运行时已注入车灯/灯塔/点火喷口动态 LightObject；冰雪材质启用冷色 SSS/Sheen/微晶闪烁；地球启用海洋粗糙度)
   ▼
[RestirSpatialShade] ──► [DisocclusionFilter] ──► [Process.Compose] (写 RT_SCENE_COLOR + RT_UPSCALER_REACTIVE)
   │
   ▼
[Process.AtmosphereComposite]  ◄── 升级：太阳 4 级 CSM 抖动体积雾阴影 (God Rays) + Mie/Rayleigh 相位
   │                                    + 地表 0~5m 平流吹雪噪声 + 运载车前大灯解析体积光锥
   ▼
[AfterPrimaryView: Process.NextWanderingPlasma] ◄── 升级：写入等离子辐射的同时同步抬高 RT_UPSCALER_REACTIVE
   │
   ▼
[Temporal Upscaler (DLSS-RR / FSR 3.1 / Native TAAU / SGSR2)] ──► 输出显示分辨率线性 HDR (RT_TONEMAP_INPUT)
   │  (注：DLSS-RR 依然直接读取未污染的原始 RT_SINGLE_DIFFUSE / RT_SINGLE_SPECULAR)
   ▼
[Process.AutoExposure]         ◄── 激活：64x64 中心加权对数直方图非对称适应 + NextWandering 分段 EV 护栏
   │
   ▼
[新增: Process.DepthOfField]   ◄── 1.8x 变形宽银幕椭圆散景 (Anamorphic Oval Bokeh)，半分辨率 CoC Gather + 前景防漏光
   │
   ▼
[Process.MotionBlur]           ◄── 校准：20.8 ms 标准 180° 电影快门等效曝光弧长；开放 Drive 模式克制快门
   │
   ▼
[BeforeBloom LateHdr: NextWandering.Snowfall] ◄── 升级：叠加 8 轮接地打滑卷雪尾流 (Wheel Spray) + 车尾红灯雾染
   │
   ▼
[Process.Bloom]                ◄── 升级：原 Jimenez 双滤波多级链 + 新增 Anamorphic 水平宽核拉丝眩光链
   │
   ▼
[Process.TonemapAfterUpscaler] ◄── 升级：曝光 & Bloom/Streak 合成 -> 线性空间光学暗角 -> 窄核红敏 Halation
   │                                    -> 分段 ASC CDL / Split-Toning 电影调色 -> AgX 色貌映射 (含 HDR10/EDR 路径)
   │                                    -> 外圈切向微色散 -> 亮度包络时域胶片颗粒 -> RT_TONEMAP_OUTPUT
   ▼
[ImGui HUD / 2.39:1 Letterbox] ──► Swapchain Present
```

### 2.2 必须遵守的架构不变量与护栏

1. **严禁污染 `DLSS-RR` 原始输入与建立额外颜色历史**：
   - `RT_SINGLE_DIFFUSE` 与 `RT_SINGLE_SPECULAR` 的解调契约保持不变；所有镜头光学、景深、眩光、调色与颗粒一律在 **Post-Upscale 显示分辨率线性 HDR 域**单帧无状态执行，严禁引入任何跨帧颜色累积缓冲。
2. **验证与调试模式干净旁路**：
   - 当 `GOption->ReferenceMode`、`offlineProgressivePathTracing`、`outputUbo.ShowHeatmap` 或 `outputUbo.GTAODebugMode != 0` 激活时，新增的 `DepthOfField`、Anamorphic Streak、光学暗角、色散、颗粒、分段 CDL 调色与镜头震动一律自动旁路，确保离线渐进参考图与调试视图绝对纯净。
3. **非 `NextWandering` 应用零视觉漂移**：
   - 引擎层新增 CVar（如 `r.tonemap.operator`、`r.dof.enable`、`r.bloom.anamorphicIntensity`、`r.post.vignette`、`r.post.filmGrain`、`r.atmosphere.volumetricShadow`）默认值保持与当前行为一致（即 `GT`、关闭 DoF/颗粒/暗角/体积阴影）；仅在 `NextWanderingGameInstance::ConfigureCVars` 中设默认开启，确保 `gkNextVisualTest` 及其他游戏基线零意外变更。
4. **体积雾采样抖动防闪烁铁律**：
   - 根据 `direct-sample-post-chain.md` 实测结论，严禁在 Pre-Upscale 的 `Process.AtmosphereComposite` 中使用静态屏幕空间结构化图案（如固定 8×8 Bayer / R2），否则会导致非 RR 升采样器把它当成高频信号锁入历史、引发帧间闪烁。体积雾步进相位偏移必须结合 `camera.TotalFrames` 使用逐帧更新的 PCG / 动态 Interleaved Gradient Noise，并通过 `upscaler-flicker` 噪声脚本校验。
5. **跨渲染器兼容（Lavapipe Smoke CI 守卫）**：
   - 所有新增 Compute Pass 与着色器分支必须在 `--forcenort`（`SoftwareTracing` / `SoftwareModern`）及 Linux Lavapipe 环境下正常编译与执行，不得硬编码依赖硬件 Ray Query。

---

## 3. 核心子系统技术规格

### 3.1 电影色彩科学、分段 DI 调色、Halation 与有机胶片颗粒

1. **AgX 色貌映射器（`common/Tonemap.slang`）**
   - 新增 `r.tonemap.operator`（`0 = GT` 默认，`1 = AgX`，`2 = ACES`；`NextWandering` 默认 `1`）。
   - **SDR 路径**：线性 Rec.709 经 AgX Inset 压缩矩阵（将高饱和三原色向消色差轴微收，防止裁剪前撞上色域边界）→ $\log_2$ 空间有理 Sigmoid 曲线（覆盖约 $-10\text{ EV} \sim +6.5\text{ EV}$ 动态范围，保留柔和高光肩部与深沉暗部脚趾）→ AgX Outset 还原矩阵与高光自然退饱和（Path-to-White）。
   - **HDR10 / Extended sRGB 路径**：保留高动态峰值亮度（按 `PaperWhiteNit` 定标至 `1000–2000 nits` 软滚降），同样在进入 PQ / 线性扩展输出前施加 AgX 色域内缩与高光色相保护，消除 HDR 屏幕上的荧光色偏。
2. **分段电影 DI 调色（ASC CDL + Split-Toning）**
   - 在曝光后、AgX 映射前的线性/准对数工作空间执行轻量级调色：
     - **ASC CDL**：`color = pow(max(color * Slope + Offset, 0.0), Power)`，外加全局与高光/暗部分离饱和度；
     - **冷暖分离（Split-Toning）**：按感知亮度 $Y$ 在暗部乘入冷钢青色偏、在中高光乘入暖琥珀色偏。
   - `NextWandering` 在 `FAtmosphere`（或新增 `FCinematicDirector`）中按镜头阶段平滑驱动三套 DI 影调：
     - **地面极寒重工段（`0–25 s` 及 `Foot`/`Drive`）**：暗部冷青蓝（`Slope` 微冷、`Offset` 压实黑位防发灰、`Power` 约 `1.06` 增强体块反差），保留车灯/火石/红灯高光暖度，整体饱和度约 `0.88` 呈现凛冽纪实感；
     - **喷口穿云与点火段（`25–30.15 s`）**：加大冷灰云海与炽热橙白先导喷流的冷暖张力，高光柔和滚降不死白；
     - **平流层与深空空间站段（`30.15–54 s`）**：高反差 IMAX 70mm 太空影调，黑位零抬升（深空纯黑），强化地球海洋蔚蓝与太阳硬光质感。
3. **胶片红敏层反光晕染（Film Halation）**
   - 利用 `BloomPass` 的 `mip0` / `mip1` 高亮能量与原图做局部差值，在强光高对比边缘叠加窄半径红橙色渗光（权重偏向 `float3(1.0, 0.28, 0.08)`，强度由 `r.post.halation` 控制，`NextWandering` 默认 `0.06`），令暗夜中的红色障碍灯、车灯边框与空间站边缘的太阳呈现微妙的胶片乳剂温润感。
4. **感知亮度包络时域胶片颗粒（Organic Film Grain）**
   - 在最终显示编码空间叠加随帧变化的双频高斯近似噪声，幅度受显示亮度包络 `w = 4 * Y * (1 - Y)`（并在 `Y < 0.015` 深空纯黑处平滑归零）调制：既消除雾气与天空色带、瓦解 `DLSS-RR` 平滑区域的涂抹感，又不会在宇宙纯黑背景上制造恼人的彩色雪花噪点。

### 3.2 变形宽银幕光学层：椭圆散景景深（Bokeh DoF）与水平拉丝眩光

1. **`Process.DepthOfField.comp.slang`（Post-Upscale 变形宽银幕散景）**
   - **插入位置**：`ApplyToneMappingAfterUpscaler` 内，`AutoExposure` 之后、`MotionBlur` 之前；仅在 `r.dof.enable && outputUbo.Aperture > 1e-4f` 时分配并派发，关闭时零开销。
   - **物理薄透镜 CoC**：从当前主视图 `RT_PREV_DEPTHBUFFER`（通过消抖导向坐标采样，与 `Process.MotionBlur` 的 `GuidePixel` 一致）还原线性视空间深度 $z$，计算有符号弥散圆半径（像素单位）：
     $$\text{CoC} = \text{clamp}\left(\frac{A \cdot f \cdot (z - D_{\text{focus}})}{z \cdot (D_{\text{focus}} - f)} \cdot \frac{H_{\text{out}}}{H_{\text{sensor}}}, -R_{\max}, +R_{\max}\right)$$
   - **双阶段半分辨率/分层 Gather**：
     1. 降采样预计算半分辨率HDR颜色 + 有符号 CoC，并对近景负 CoC 做邻域膨胀（Foreground Tile Dilation），防止近处失焦物体边缘出现锐利伪轮廓；
     2. 采用 Vogel 螺旋圆盘采样核，将采样偏移按变形宽银幕挤压比（`r.dof.anamorphicSqueeze = 1.8`，水平收窄、垂直拉伸）变形为**竖椭圆光斑**，并用 Karis/亮度权重保留高光点光源的明亮散景光斑（Bokeh Highlights），全分辨率平滑混合近焦过渡带（`|CoC| < 1.5 px` 直通原图保锐度）。
   - **`NextWandering` 无损跟焦导演（不改 `.scad`）**：
     - `Shot` 模式：当 `camkey_` 的 `Aperture == 0` 时，由代码按 `shotTime` 注入电影光圈与焦距包络——`0–4.5 s` 跟焦领头 CN171 车头（远景矿山微柔化）→ `5–25 s` 大景深俯瞰兼顾前景桁架近擦虚化 → `26–29.5 s` 聚焦喷口深井中心 → `30–41 s` 无穷远对焦地球 → `43–54 s` 聚焦领航员空间站环面与轮盘（背景缩小的地球与太阳呈轻微柔焦层次）。
     - `Drive` / `Foot` 模式：`InCab` 视角对焦车前 `18 m` 路面（近处球形方向盘与窗框边缘呈现真实浅景深虚化），`Orbit` 视角动态锁定 `distance_`，`Foot` 模式锁定角色高度加微弱远景虚化。
2. **变形宽银幕水平拉丝眩光（Anamorphic Lens Streak）**
   - 在 `BloomPass` 中复用 `Mode 0` Karis 预滤波高阈值提取结果，新增一条 `3–4` 级**仅水平方向 `2x–4x` 降采样 + 9-tap 横向高斯展开**的轻量化 Streak 链（总像素量不足全屏 15%，GPU 耗时 `< 0.1 ms`）。
   - 在 `Process.TonemapAfterUpscaler.comp.slang` 中以冷青蓝色调（`r.bloom.anamorphicTint = [0.42, 0.72, 1.0]`，`r.bloom.anamorphicIntensity = 0.14`）叠加：运载车双前灯、矿坑红色警示灯串、喷口先导火舌与地球边缘露出的太阳均自动生成克制而凌厉的水平光学拉丝。
3. **线性光学暗角与外圈微色散**
   - **光学暗角**：在 Tonemap 之前的线性 HDR 空间乘以 $\cos^4(\theta \cdot k_{\text{vignette}})$（长镜头与驾驶模式适度生效，轨道全图 `OrbitalMap` 打开时自动淡出以免压暗地图边缘信息）。
   - **外圈切向微色散**：在 Tonemap 之后对距屏幕中心归一化半径 $r > 0.45$ 的外围区域，对 R/B 通道做二次方渐进的亚像素径向重采样偏移（最大不超过 `1.2 px @ 1080p`），屏幕中心保持 100% 像素级锐利。

### 3.3 阴影体积雾（CSM God Rays）、逆光米氏散射与贴地吹雪

在 `Process.AtmosphereComposite.comp.slang` 中，当 `r.atmosphere.volumetricFog` 开启且 `ATMOSPHERE_FLAG_HEIGHT_FOG` 有效时，将原有的常数颜色 `lerp` 升级为受阴影与相位调制的分段射线积分（对远距离超出 CSM 覆盖范围的部分无缝衔接回原有的解析指数雾积分，确保无穷远地平线严格连续）：

1. **复用 4 级太阳 CSM 采样体积阴影**：
   - 在 `[FogStartDistance, min(surfaceDistance, VolumetricMaxDistance)]`（默认 `VolumetricMaxDistance = 420 m`，覆盖整个露天矿坑、堆场与基座峡谷近中景）区间内做 `N = 16` 步指数分布步进（近密远疏），采样起点加上随 `TotalFrames` 旋转的逐像素 PCG 随机相位 `[0, 1)`。
   - 每步世界坐标投影进 `camera.SunCascadeViewProjection[0..3]` 做单 tap 硬件/比较深度查询，得到该体积微元的直射阳光可见度 $V_{\text{sun}} \in [0, 1]$。
2. **各向异性散射与环境天光分离**：
   - 将雾的内散射拆分为**全向天光漫射基底**（不受建筑局部阴影完全掐灭，保证阴影内仍有冷蓝雾气厚度）与**受 $V_{\text{sun}}$ 调制的太阳前向米氏散射项**（Henyey-Greenstein 相位 $g \approx 0.72$）。
   - 效果：逆光望向东坑沿、栈桥桁架、斗轮机巨臂与行星发动机支撑臂时，阴影与亮雾交织出极具压迫感的工业丁达尔光束（God Rays），且迎光方向雾气呈现通透温暖的银边。
3. **贴地平流吹雪密度场（Ground Blizzard Advection）**：
   - 当采样点距近似地面/基准高度差在 `0–6 m` 内且处于地面阶段时，复用 `CloudNoise` 对雾消光密度乘以随风向 `wind = (7.4, -1.65, 2.2)` 平流的双频 3D 噪声调制，使冰原表层与矿坑底部浮现阵风贴地卷雪的流动质感。

### 3.4 运行时动态挂灯、车灯体积光锥与喷口点火脉冲照明

完全不改 `.scad`，在 `NextWandering` C++ 运行时与大气/外部着色器中补齐局部动态光源交互：

1. **运行时 `LightObject` 动态编排（`World/RuntimeLights.{hpp,cpp}`）**：
   - 在 `BeforeSceneRebuild` 预留固定槽位（避免运行期反复扩容 GPU Light Buffer），并在 `OnTick` 按当前状态实时更新世界变换与辐射强度：
     - **活跃/近景 CN171 运载车**（`Shot` 模式下的车队前 3 台领头车、`Drive`/`Foot` 模式下距相机最近的 2 台车）：车头两侧前照灯投射暖白面光/点光，车尾在刹车/驻车时投射深红尾灯光斑，货斗装载火石芯时发出冰蓝微光；
     - **矿坑与干道照明塔**（`FLevelIndex` 已扫描的 `we_prop_light_mast`）：在柱顶灯头下方挂载冷白工业投光灯，照亮弯道路面与绞盘作业区；
     - **行星发动机喷口点火动态主光**（`Shot` 模式 `25.7–30.15 s`）：在 `NozzleNode` 井口上方挂载高能量动态光源，前期随 22 股先导喷流高频闪烁琥珀橙光，28.83 s 主光柱点火后迅速攀升为高强度炽白/电蓝强光，真实照亮 `we_mega_nozzle` 的 12 根辐射桁架与炉口内壁并投射光追阴影。
2. **解析车头双聚光体积光锥（Analytic Volumetric Headlight Cones）**：
   - 将当前主运载车（或开场领头车队前 2 台车）的车灯位姿传入 `AtmosphereComposite`（或轻量级体积光叠加），利用射线与双圆锥的解析区间积分计算车灯在暴风雪雾气中的内散射光束（含随距离平方衰减与前向散射），无需高分辨率 Froxel 网格即可获得锐利无锯齿的刺破风雪车灯光柱。

### 3.5 自动曝光导演曲线、180° 电影快门与摄影机物理呼吸/震波

1. **激活非对称自动曝光 + 分段 EV 护栏**：
   - `NextWandering` 默认启用 `r.autoExposure = true`（`SpeedToLight = 3.6`，`SpeedToDark = 1.1`），并由 `FAtmosphere::ApplyForShot` 按阶段动态约束 `MinEV / MaxEV / CompensationEV`：
     - 地面与矿坑段：允许在坑底阴影中温和提亮 `+0.35 EV`，迎向天空/白屏时自然压回；
     - 28.83 s 喷口主光柱点火：利用适应延迟保留约 `0.25–0.35 s` 的震撼高光爆发冲击，随后光圈收紧突显等离子芯部结构；
     - 37–54 s 深空与空间站段：**收紧 `MaxEV <= 0.2`**，严防直方图测光看到大面积漆黑太空后强行拉高曝光把黑太空提成灰幕，同时确保空间站受光装甲板曝光精准。
2. **标准 180° 电影快门校准与实机驾驶动态模糊**：
   - 将 `r.motionBlur.shutterMs` 从 `40 ms` 校准为 **`20.8 ms`**（精确对应 24 fps 电影摄影机 **180° 快门角**的物理曝光时长；由于引擎按 `shutterScale = shutterMs / (1000 * dt)` 换算位移，无论开启 24 fps 胶片帧率锁还是在 60/120 Hz 高刷下运行，屏幕运动模糊弧长均恒定等于正宗 24 fps 180° 电影快门，新增 `nw.lock24fps` 开关供用户在“原生 24 帧胶片律动”与“高刷无顿挫 + 180° 等效电影快门”间自由切换）。
   - 开放 `Drive` 模式下的克制运动模糊（`Orbit` 视角 `shutterMs = 12 ms, maxPixels = 36`；鼠标快速甩视角时按相机角速度自动衰减快门系数，保留两侧风雪路面与车轮的飞驰速度感且不晕眩）。
3. **情境感知的镜头气流微震与“太空真空静默”反差**：
   - 在 `OverrideRenderCamera` 末端叠加**零位移（防穿模）、纯旋转（Pitch/Yaw/Roll）+ 微 FOV 呼吸**的多频阻尼连续噪声（以 `shotTime` 为确定性种子，确保 `align.py` 定格抓图与回放完全确定）：
     - `0–3.8 s`：16.5 吨 CN171 迎面擦肩时的中频气浪震颤（峰值约 `0.22°`）；
     - `13.0–16.8 s`：穿越巨型斗轮机履带拱门时的低频重机械共振；
     - `26.0–29.8 s`：喷口上方强上升热气流颠簸，并在 **`28.83 s` 主光柱点火瞬间触发指数衰减冲击波 Trauma**（峰值约 `0.55°`）；
     - **`30.5 s` 起（冲入平流层与深空真空）**：所有震动平滑**彻底归零**，利用从狂暴轰鸣抖动到宇宙真空绝对平稳的极致反差强化太空神圣感。
   - `FVehicleCamera::InCab` 增加二阶弹簧阻尼头部惯性（纵向加减速俯仰、转向横滚补偿、悬挂颠簸垂直缓冲与柴油机怠速微幅高频呼吸）。

### 3.6 运行时材质/粒子精修：太空地球、极寒雪地与车轮卷雪

1. **太空地球行星级着色升级（`ConfigureEarthSurface` + 着色器，零资产改动）**：
   - 当前 `ConfigureEarthSurface` 已在 C++ 代码中接管 `we_sky_earth_surface` 的球体网格与材质创建。将其从纯 `Material::Lambertian` 升级为带运行时派生 PBR 粗糙度贴图的 `Material::Mixture`：
     - 在加载 `nextwandering_earth.jpg` 时于内存中派生一张同尺寸粗糙度纹理：根据海洋深蓝/陆地色度比提取水体掩码（海洋 `roughness ≈ 0.22`、陆地 `0.85`、极地冰雪 `0.68`）；36–40 s 太阳贴近地球边缘时，北大西洋海面自动浮现宽阔壮丽的金色/银蓝太阳镜面高光带。
     - 增强地球球壳边缘的大气瑞利/米氏散射光晕（随视线掠射角与太阳夹角在晨昏线处呈现蔚蓝 → 金橙色散过渡），柔化原有平面圆环 `EarthLimbNode` 的生硬几何感。
2. **极寒冰雪次表面包裹、粉雪绒光与微晶闪烁**：
   - 在 `BeforeSceneRebuild` 扫描场景材质表，对雪/冰相关材质（无损原地微调内存中的 `Assets::FMaterial`）注入微弱的冷调掠射 `Sheen`（模拟逆光新雪表层粉晶泛光）与冰青色阴影包裹过渡，并在雪面高光项叠加基于世界坐标的尺度自适应法线微晶闪烁（Micro-Glint，远景自动滤波收敛为零无噪点，近景逆光车灯/阳光下呈现真实极地冰晶碎芒）。
3. **8 轮动态卷雪尾流（Wheel Snow Rooster-Tails）与超分保护**：
   - 扩展 `FSnowfall` 状态与 `NextWandering.Snowfall.vert.slang`：预留一部分粒子实例（或追加第二组轻量 draw call）绑定到活跃运载车/领头车队的轮组接地位置。当车速 `> 2.5 m/s` 或车轮打滑率 `WheelSlips > 0.15` 时，沿车轮后切线与侧风方向发射湍流膨胀雪雾团（柔和低频云雾轮廓，受前大灯与红色尾灯体积染色）。
   - 在 `Process.NextWanderingPlasma.comp.slang` 第 313 行写回 `sceneColor` 时，同步向 `RT_UPSCALER_REACTIVE` 写入 `clamp(maxChannel * 0.6, 0.0, 0.85)`，保护 FSR 等消费反应掩码的超分路径下地球表面 300 根细微发动机光针不被历史帧抹暗或拖尾。

---

## 4. 新增 CVar 契约汇总

| CVar 名称 | 类型 | 引擎默认值 | `NextWandering` 默认值 | 说明 |
| :--- | :---: | :---: | :---: | :--- |
| `r.tonemap.operator` | `int` | `0` (`GT`) | `1` (`AgX`) | 色貌映射曲线：`0=GT`, `1=AgX`, `2=ACES` |
| `r.post.vignette` | `float` | `0.0` | `0.28` | 线性 HDR 空间光学暗角强度（`0` 关闭） |
| `r.post.halation` | `float` | `0.0` | `0.06` | 高反差边缘胶片红敏层光晕强度（`0` 关闭） |
| `r.post.chromaticAberration` | `float` | `0.0` | `0.45` | 外圈切向微色散强度（像素比例，`0` 关闭） |
| `r.post.filmGrain` | `float` | `0.0` | `0.028` | 亮度包络时域胶片颗粒强度（`0` 关闭） |
| `r.bloom.anamorphicIntensity` | `float` | `0.0` | `0.14` | 变形宽银幕水平拉丝眩光强度（`0` 不派发拉丝链） |
| `r.dof.enable` | `bool` | `false` | `true` | Post-Upscale 椭圆散景景深总开关 |
| `r.dof.anamorphicSqueeze` | `float` | `1.0` | `1.8` | 散景光斑变形宽银幕挤压比（`1.0` 圆光斑，`1.8` 竖椭圆） |
| `r.atmosphere.volumetricShadow` | `bool` | `false` | `true` | 高度雾接入 4 级太阳 CSM 阴影步进与各向异性散射 |
| `nw.cinemaGrade` | `bool` | — | `true` | 按长镜头阶段与游玩模式动态驱动 ASC CDL / Split-Toning 调色 |
| `nw.autoFocus` | `bool` | — | `true` | 代码层长镜头分段跟焦与驾驶/步行动态焦平面控制 |
| `nw.cameraShake` | `float` | — | `1.0` | 气浪/机械共振/点火冲击波微震与驾驶室头部惯性倍率（`0` 纯刚性） |
| `nw.lock24fps` | `bool` | — | `true` | `Shot` 播放时是否锁定 24 fps 帧率（关闭则满帧率运行 + 恒定 20.8 ms 等效 180° 快门） |
| `nw.runtimeLights` | `bool` | — | `true` | 运行时自动挂载车灯/照明塔/喷口点火动态光源与车灯体积光锥 |
| `nw.wheelSpray` | `bool` | — | `true` | 运载车轮组动态卷雪尾流粒子 |
