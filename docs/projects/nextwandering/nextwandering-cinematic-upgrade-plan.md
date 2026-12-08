---
title: "NextWandering 电影质感画面升级实施计划"
category: plan
status: 进行中（P0 + P1 + C2-1 + C2-2 已完成，C2-3 进行中）
owner: NextWandering
created: 2026-12-08
last_updated: 2026-12-08
---

# NextWandering 电影质感画面升级实施计划

配套设计：[NextWandering 电影质感画面升级设计（零场景资产修改）](nextwandering-cinematic-upgrade-design.md)。
本文按 `AGENTS.md` 工作流只排**未完成任务的执行顺序、文件边界与验收闸门**。后续接手 Agent 每完成一步单独提交（提交信息带任务编号，如 `nextwandering: add AgX tonemapper and per-stage CDL grading (C0-2)`）并更新本文进度表；全部完成后将长期契约并入 `docs/AGENT_GUIDE/NextWandering.md` 与 `nextwandering-cinematic-upgrade-design.md`，再删除本计划文档。

## 执行原则（接手必读）

- **零场景资产修改红线**：全程**严禁修改** `assets/scad/**`、`*.hmap`、`tools/nextwandering/n017_map.py` 及已有贴图/模型资产。每步提交前用 `git status` 自检，确保变更仅落在 `src/`、`assets/shaders/`、`assets/configs/nextwandering/` 与测试/文档目录。
- **非 `NextWandering` 应用零回归**：所有加在 Engine 层的后处理与大气开关默认值必须保持引擎原有表现（`0` 或 `false`），仅在 `NextWanderingGameInstance::ConfigureCVars` 中覆盖开启，保证其他子项目与视觉回归基线不受影响。
- **同机位 Before/After 肉眼闭环**：在动手改渲染前先跑 `C0-1` 留存 10 个长镜头节拍与驾驶/步行固定机位的 Before 基准图；后续每步都在同一时间点抓图对比高光色相、景深层次、体积光束与暗部纯净度。
- **定向最小化构建（严禁并发构建）**：
  - 改动 `src/Engine/**` 或 `assets/shaders/**`：`.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - 仅改动 `src/Application/Game/NextWandering/**` 或其配置：`.\gnb.bat build NextWandering gkNextUnitTests`；
  - 严禁在构建未返回前启动第二个 `gnb` / `cmake` / `ninja` 进程。
- **DLSS-RR 与参考模式护栏**：严禁污染 `RT_SINGLE_DIFFUSE` / `RT_SINGLE_SPECULAR` 解调输入；`GOption->ReferenceMode`、`offlineProgressivePathTracing`、`ShowHeatmap`、`GTAODebugMode != 0` 下所有新增电影光学后处理必须自动旁路。

## 进度总览

| 阶段 | 任务编号 | 状态 | 核心产出 |
| :--- | :--- | :--- | :--- |
| P0 基线、色彩与宽银幕光学底座 | `C0-1` | 已完成 | 10 节拍 + 驾驶/太空固定机位 Before 基准截图留档 |
| P0 基线、色彩与宽银幕光学底座 | `C0-2` | 已完成 | AgX 色貌映射、分段 ASC CDL / Split-Toning 调色、Halation、光学暗角、微色散与胶片颗粒 |
| P0 基线、色彩与宽银幕光学底座 | `C0-3` | 已完成 | 变形宽银幕水平拉丝眩光（Anamorphic Streak）、分段自动曝光导演曲线与 180° 快门校准 |
| P1 空间尺度、景深与体积光影 | `C1-1` | 已完成 | Post-Upscale 1.8x 椭圆散景景深（`Process.DepthOfField`）与代码层自动跟焦导演 |
| P1 空间尺度、景深与体积光影 | `C1-2` | 已完成 | 4 级太阳 CSM 阴影体积雾（God Rays）、逆光米氏散射与地表平流吹雪密度场 |
| P1 空间尺度、景深与体积光影 | `C1-3` | 已完成 | 确定性镜头气浪/机械共振/点火冲击波微震、“太空静默”反差与驾驶室头部弹簧惯性 |
| P2 动态光源交互与材质粒子精修 | `C2-1` | 已完成 | 运行时自动挂灯（车灯/灯塔/喷口点火脉冲主光）与车头双聚光解析体积光锥 |
| P2 动态光源交互与材质粒子精修 | `C2-2` | 已完成 | 太空地球运行时派生海洋高光粗糙度与球壳瑞利晨昏线 + 极寒雪地冷色包裹/微晶闪烁 |
| P2 动态光源交互与材质粒子精修 | `C2-3` | 进行中 | 8 轮动态卷雪尾流（Wheel Spray）、等离子光针 `RT_UPSCALER_REACTIVE` 保护与全量收口验收 |

---

## P0：基准留档、电影色彩科学与变形宽银幕光学底座

### `C0-1` 采集 Before 视觉基准图（不改代码）
- **状态**：已完成
- **范围**：只运行现有工具将基准截图保存至未入库输出目录 `out/nextwandering/cinematic_baseline/`（不提交二进制大图进 Git）。
- **内容**：
  1. 构建 `.\gnb.bat build NextWandering`；
  2. 使用 `tools/nextwandering/align.py` 抓取长镜头全部 10 个节拍与关键过渡帧（`t = 1.5, 11.5, 21.3, 27.5, 29.0, 34.3, 38.5, 45.3, 52.0`），涵盖开场重卡迎面暴雪、露天矿坑斗轮机、基座巨构城浓雾、12 辐喷口先导火舌与主光柱点火、地球海洋与发动机光针群、晨昏线入夜、领航员空间站定格；
  3. 用 `gnb.bat shot --target NextWandering` 配合 `+set nw.shotTime` / `nextwandering-haul` 关键帧留存 `Drive`（`Orbit` + `InCab`）两张实机游玩视角基准图。
- **完成与闸门**：
  - 基准图齐备并确认 `nextwandering-smoke.agentscript.json` 绿灯通过。

### `C0-2` 实现 AgX 色貌映射、分段 DI 调色、Halation、暗角、微色散与胶片颗粒
- **状态**：已完成
- **范围**：
  - `assets/shaders/common/Tonemap.slang`、`assets/shaders/Process.TonemapAfterUpscaler.comp.slang`
  - `src/Engine/Runtime/Config/{UserSettings.hpp,EngineCVars.cpp}`
  - `src/Engine/Rendering/VulkanBaseRenderer.{hpp,cpp}`（扩展 Tonemap 后处理参数块或 UBO 地址传递，注意 Vulkan Push Constant 128-byte 上限，超出部分放进小型 GPU 参数结构或复用 `CameraUbo` / `Exposure` 旁路缓冲）
  - `src/Application/Game/NextWandering/{NextWanderingConfig.*,NextWanderingGameInstance.*,World/Atmosphere.*}`
- **内容**：
  1. 在 `common/Tonemap.slang` 实现 `AgX_Tonemapping`（SDR 路径含 Inset 矩阵、对数 Sigmoid 曲线、Outset 还原与高光自然退饱和；HDR10/Extended sRGB 路径同步引入 AgX 色域内缩防荧光色偏），通过 `r.tonemap.operator`（默认 `0 = GT`）切换；
  2. 在 `Process.TonemapAfterUpscaler.comp.slang` 按设计 §2.1 顺序接入：
     - 线性曝光空间 $\cos^4\theta$ 光学暗角（`r.post.vignette`，在 `OrbitalMap` 展开期间随 `mapProgress` 自动归零）；
     - 基于 `Bloom` 高亮层差值的窄半径红敏层反光晕染（`r.post.halation`）；
     - 线性/准对数空间 ASC CDL（`Slope / Offset / Power / Saturation`）与冷暖分离（Split-Toning）；
     - Tonemap 之后的外圈（归一化半径 $r > 0.45$）亚像素切向微色散（`r.post.chromaticAberration`，中心零偏移）与亮度包络 $4Y(1-Y)$ 调制的双频时域胶片颗粒（`r.post.filmGrain`，深空纯黑处平滑归零）；
  3. 在 `NextWandering` 默认启用 `AgX` 与胶片光学参数，并在 `FAtmosphere::ApplyForShot` 中按“地面极寒冷钢青 → 喷口冷灰与炽橙强张力 → 深空纯黑高反差”三段平滑插值 DI 调色参数（`nw.cinemaGrade`）。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering` 编译零警告；
  - `.\out\build\windows\bin\gkNextUnitTests.exe` 与 `.\gnb.bat validate --all --tag smoke` 全部通过（确认默认 CVar 下其他场景无漂移，且 `ReferenceMode` 下全旁路）；
  - 重新抓取 `C0-1` 对比图：确认 `28.8–29.5 s` 点火橙红等离子与蓝色主光柱高光中心自然退向炽白而不再偏柠檬黄/荧光青，地面雪原呈冷冽胶片颗粒质感，太空背景纯黑无颗粒噪点。

### `C0-3` 实现变形宽银幕水平拉丝眩光、分段自动曝光曲线与 180° 电影快门校准
- **状态**：已完成
- **范围**：
  - `assets/shaders/Process.Bloom.comp.slang`、`assets/shaders/Process.TonemapAfterUpscaler.comp.slang`
  - `src/Engine/Rendering/Bloom/BloomPass.{hpp,cpp}`（或当前 Bloom 宿主类）、`src/Engine/Runtime/Config/{UserSettings.hpp,EngineCVars.cpp}`
  - `src/Application/Game/NextWandering/{NextWanderingGameInstance.*,World/Atmosphere.*}`
- **内容**：
  1. 在 `BloomPass` 与 `Process.Bloom.comp.slang` 新增 `Mode 3/4` 变形宽银幕水平拉丝链：复用预滤波高亮源，做 3 级仅水平降采样与横向宽核展开，当 `r.bloom.anamorphicIntensity <= 0` 时不派发；在 `TonemapAfterUpscaler` 中乘冷青蓝 `anamorphicTint` 叠加；
  2. 在 `NextWanderingGameInstance::ConfigureCVars` 默认启用 `r.autoExposure = true`，由 `FAtmosphere::ApplyForShot` 按阶段动态驱动曝光 `MinEV / MaxEV / CompensationEV`（保证 `28.83 s` 点火保留约 `0.3 s` 震撼高光爆发后平滑收光圈，`37–54 s` 深空段限制 `MaxEV <= 0.2` 严防黑太空发灰）；
  3. 将 `r.motionBlur.shutterMs` 校准为标准 24 fps 180° 快门角等效值 `20.8 ms`（空间站收尾段收至 `14 ms`），新增 `nw.lock24fps` 开关，并在 `Drive` 模式开放克制运动模糊（鼠标急转视角时按相机角速度自动压低快门比例）。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - `.\gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json` 与 `nextwandering-haul.agentscript.json` 通过；
  - 对照 `t = 1.5, 27.5, 38.5, 45.3` 截图：确认重卡车灯、塔顶红灯、喷口火丝与地球边缘露出的太阳拉出干净克制的水平冷蓝光丝，深空段背景依然深邃纯黑，运动模糊干脆利落不拖泥带水。

---

## P1：空间尺度、变形散景景深与体积光影突破

### `C1-1` 实现 Post-Upscale 椭圆散景景深（`Process.DepthOfField`）与自动跟焦导演
- **状态**：已完成
- **范围**：
  - 新建 `assets/shaders/Process.DepthOfField.comp.slang`、`src/Engine/Rendering/PostProcess/DepthOfFieldPass.{hpp,cpp}`（命名与现有 `MotionBlurPass` / `BloomPass` 目录规范对齐）
  - `src/Engine/Rendering/VulkanBaseRenderer.{hpp,cpp}`、`src/Engine/Assets/GPU/BindlessTexture.*`（如需固定中间 RT 槽位）
  - `src/Engine/Runtime/Config/{UserSettings.hpp,EngineCVars.cpp}`
  - `src/Application/Game/NextWandering/{NextWanderingGameInstance.*,Vehicle/VehicleCamera.cpp,Player/SuitPlayer.cpp}`
- **内容**：
  1. 实现 `DepthOfFieldPass`（插在 `ApplyToneMappingAfterUpscaler` 内 `AutoExposure` 之后、`MotionBlur` 之前）：
     - 阶段 A：半分辨率 CoC 计算 + 预乘颜色降采样 + 近景负 CoC Tile 膨胀（防前景边缘漏锐边）；
     - 阶段 B：Vogel 螺旋核 Gather，支持 `r.dof.anamorphicSqueeze = 1.8` 竖椭圆变形宽银幕散景光斑与高光点光斑亮度保持，近焦区（`|CoC| < 1.5 px`）无损直通原图；`r.dof.enable == false` 或 `Aperture <= 1e-4f` 时零派发直接跳过；
  2. 在 `NextWandering` 实现 `nw.autoFocus` 代码层焦点导演（不改 `.scad`）：
     - `Shot` 模式：当轨道采样出的 `Aperture == 0` 时，按镜头段落自动计算目标对焦距离（`0–4.5 s` 实时追踪领头运载车距离、`10–17 s` 锁定斗轮机拱门、`26–29.5 s` 锁定喷口中心、`30–41 s` 远焦地球、`43–54 s` 锁定空间站环面并令背景地球柔和虚化）与等效光圈曲线；
     - `Drive` 模式：`InCab` 聚焦车前 `18 m`（使方向盘与窗框呈自然近景浅虚化），`Orbit` 聚焦车体距离 `distance_`；`OrbitalMap` 展开时平滑收小光圈至全清晰。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - `.\gnb.bat validate --all --tag smoke` 与全部 4 个 `nextwandering-*.agentscript.json` 通过；
  - 抓图检查：`t = 1.5 s` 重卡近景锐利而远处矿山微柔并带竖椭圆光斑、`t = 50 s` 空间站结构锐利而背景地球/星点柔和分离、`InCab` 驾驶室近处球形方向盘与窗外雪原产生真实电影层次且无前景深度漏光伪影。

### `C1-2` 升级阴影体积雾（太阳 CSM God Rays）、各向异性散射与贴地平流吹雪
- **状态**：已完成
- **范围**：
  - `assets/shaders/Process.AtmosphereComposite.comp.slang`、`assets/shaders/common/AtmosphereRay.slang`
  - `src/Engine/Rendering/Atmosphere/*`、`src/Engine/Runtime/Config/{UserSettings.hpp,EngineCVars.cpp}`
  - `src/Application/Game/NextWandering/{NextWanderingGameInstance.*,World/Atmosphere.*}`
- **内容**：
  1. 在 `Process.AtmosphereComposite.comp.slang` 中新增 `r.atmosphere.volumetricShadow` 分支：
     - 在近中景 `[FogStartDistance, min(distance, 420m)]` 区间执行 16 步指数分布步进，采样相位使用结合 `camera.TotalFrames` 的动态 PCG 随机偏移（**严禁使用静态 Bayer/R2 图案**），超出区间部分与原有解析 `HeightFogTransmittance` 精确拼接；
     - 每步世界坐标查询 `camera.SunCascadeViewProjection[0..3]` 对应的太阳 CSM 阴影贴图，将雾内散射拆为“天光全向漫射底色 + 受太阳可见度与 Henyey-Greenstein（$g = 0.72$）前向散射调制的阳光项”；
  2. 对距地表高度基准 `0–6 m` 的地面阶段采样点叠加随风向 `wind = (7.4, -1.65, 2.2)` 平流的双频 3D 噪声密度调制，生成阵风贴地吹雪流雾；
  3. 确保在 `--forcenort`（`SoftwareTracing` / `SoftwareModern`）与 `PathTracing` 下表现一致，并在深空无高度雾阶段零额外开销。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - 运行 `.\out\build\windows\bin\gkNextUnitTests.exe "[Atmosphere]"`、`.\gnb.bat validate --script assets/agentscripts/atmosphere.agentscript.json` 与 `upscaler-flicker.agentscript.json`（确认非 RR 升采样无闪烁劣化）；
  - 抓图检查 `t = 11.5 s`（下矿坑）、`t = 15.5 s`（斗轮机拱门）、`t = 22.5 s`（发动机基座巨构峡谷）：确认阳光穿过坑沿、栈桥桁架与支撑巨臂在雾中切出清晰的丁达尔光束（God Rays），且逆光雾气具备通透银边。

### `C1-3` 实现确定性镜头气流/点火冲击波微震、“太空静默”反差与驾驶室头部弹簧惯性
- **状态**：已完成
- **范围**：
  - 新建或扩展 `src/Application/Game/NextWandering/Shot/CameraShake.{hpp,cpp}`
  - `src/Application/Game/NextWandering/{NextWanderingGameInstance.*,Vehicle/VehicleCamera.*}`
  - `src/Tests/Test_NextWandering.cpp`
- **内容**：
  1. 实现基于 `shotTime` 纯函数求值的确定性镜头旋转微震器（零位置偏移，严格防穿模）：
     - `0–3.8 s` 重卡擦肩气浪中频震颤；
     - `13.0–16.8 s` 斗轮机履带拱门低频机械共振；
     - `26.0–29.8 s` 喷口热对流颠簸 + `28.83 s` 主光柱点火瞬间的指数衰减冲击波脉冲；
     - `30.5 s` 进入太空后平滑**完全归零**，营造真空绝对静默反差；
  2. 在 `FVehicleCamera::InCab` 加入二阶弹簧阻尼头部惯性（响应纵向加速度俯仰、横向离心倾侧、车轮垂向冲击缓冲与怠速微颤），通过 `nw.cameraShake` 统一缩放（`0` 可完全关闭以做像素级几何对位）；
  3. 在 `Test_NextWandering.cpp` 补充单测：验证同一 `shotTime` 重复采样微震结果逐位确定，且 `t >= 31.0 s` 时旋转偏移严格为 `0`。
- **完成与闸门**：
  - `.\gnb.bat build NextWandering gkNextUnitTests`；
  - `.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"` 与全部 4 个 `nextwandering-*.agentscript.json` 通过（注意确认微震不触发任何穿模黑帧）。

---

## P2：运行时动态灯光、行星/冰雪材质精修与车轮卷雪收口

### `C2-1` 实现运行时动态挂灯、车头双聚光体积光锥与喷口点火脉冲照明
- **状态**：已完成
- **范围**：
  - 新建 `src/Application/Game/NextWandering/World/RuntimeLights.{hpp,cpp}`
  - `src/Application/Game/NextWandering/NextWanderingGameInstance.{hpp,cpp}`
  - `assets/shaders/Process.AtmosphereComposite.comp.slang`、`src/Engine/Rendering/Atmosphere/*`（传递少量解析聚光锥参数）
- **内容**：
  1. 在 `BeforeSceneRebuild` 预分配固定数量的动态 `Assets::LightObject` 槽位（不改 `.scad`），在 `OnTick` 按模式动态更新：
     - 近景活跃 CN171 运载车（开场领头车队 / 玩家当前驾驶车辆）的双前照灯、刹车红尾灯与火石芯冰蓝背光；
     - 距相机最近若干座 `we_prop_light_mast` 路灯塔的冷白工业投光灯；
     - `25.7–30.15 s` 喷口井口中心的动态高能量脉冲主光（随先导火舌橙色闪烁 → `28.83 s` 点火攀升为炽白/电蓝强光，照亮 `we_mega_nozzle` 12 辐金属内壁）；
  2. 在大气合成阶段对主运载车双前大灯做解析射线-圆锥区间散射积分，生成刺破暴风雪雾气的车头双体积光束（`nw.runtimeLights` 控制总开关）。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - `.\gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json` 与 `nextwandering-snow.agentscript.json` 通过；
  - 抓图检查 `t = 1.5 s`（重卡冲出白墙时两道强劲车灯体积光束与地面车辙阴影）及 `t = 28.9 s`（喷口 12 根辐射金属桁架被中心火柱真实照亮并打出高光）。

### `C2-2` 升级太空地球海洋镜面高光与瑞利晨昏线 + 极寒雪地冷色包裹/微晶闪烁
- **状态**：已完成
- **范围**：
  - `src/Application/Game/NextWandering/NextWanderingGameInstance.cpp`（`ConfigureEarthSurface` 与 `BeforeSceneRebuild` 材质微调）
  - `assets/shaders/common/BSDF.slang`（确保非皮肤类冰雪材质或特定参数支持冷色包裹/微晶高光而不破坏现有 NextDayz 暖肤色 SSS 契约）
- **内容**：
  1. 升级 `ConfigureEarthSurface`：读取 `nextwandering_earth.jpg` 像素在内存中派生同分辨率粗糙度贴图（按深蓝海洋色度比识别海面赋 `roughness ≈ 0.22`，陆地赋 `0.85`，冰盖赋 `0.65`），改用 `Material::Mixture` 替换原纯 `Lambertian`；同时增强地球边缘与晨昏线过渡带的瑞利大气散射表现；
  2. 在 `BeforeSceneRebuild` 中原地识别 `NextWandering` 雪地/冰面材质（严禁影响其他游戏）：赋予微弱掠射粉雪 `Sheen` 与尺度自适应的程序化法线微晶高光闪烁（远距离按像素足迹自动衰减为零，防止远山闪烁）。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - `.\out\build\windows\bin\gkNextUnitTests.exe` 与 `.\gnb.bat validate --all --tag smoke` 通过（确认 NextDayz 皮肤暖色 SSS 等既有 BSDF 行为零回归）；
  - 抓图检查 `t = 36.5 s` 与 `t = 39.0 s`：确认太阳擦过地球边缘时北大西洋海面浮现真实的金色/银蓝镜面反光带，晨昏线过渡柔和自然；近景雪坡逆光具备清透极寒粉雪质感。

### `C2-3` 实现 8 轮动态卷雪尾流、等离子光针 Reactive Mask 保护与全量收口验收
- **状态**：未开始
- **范围**：
  - `src/Application/Game/NextWandering/World/Snowfall.{hpp,cpp}`、`src/Application/Game/NextWandering/NextWanderingGameInstance.cpp`
  - `assets/shaders/common/NextWanderingSnowfall.slang`、`assets/shaders/NextWandering.Snowfall.{vert,frag}.slang`
  - `assets/shaders/Process.NextWanderingPlasma.comp.slang`
  - `docs/AGENT_GUIDE/NextWandering.md`、`docs/projects/nextwandering/nextwandering-cinematic-upgrade-design.md`、`docs/README.md`
- **内容**：
  1. 扩展 `FSnowfall` 与雪花着色器：传入活跃运载车（或开场领头车）的轮组包络、车速与平均打滑率 `WheelSlips`，新增车轮后方湍流膨胀卷雪尾流粒子层（`nw.wheelSpray`），叠加前照灯暖白与车尾红灯散射染色；
  2. 在 `Process.NextWanderingPlasma.comp.slang` 写入发光辐射时同步抬高 `RT_UPSCALER_REACTIVE`，保护消费反应掩码的超分路径下地球表面 300 根细微发动机光针清晰无拖尾；
  3. 全量回归测试与性能剖析：确认 1080p/1440p 下新增电影后处理总 GPU 开销控制在预算内，所有自动化脚本全绿；
  4. 按 `docs/README.md` 生命周期规范，将新 CVar 与渲染契约并入 `docs/AGENT_GUIDE/NextWandering.md` 与 `nextwandering-cinematic-upgrade-design.md`（状态改为“已实施”），从 `docs/README.md`“剩余计划”移除并删除本 `plan.md` 文件。
- **完成与闸门**：
  - `.\gnb.bat build gkNextRenderer gkNextUnitTests NextWandering`；
  - `.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"` 通过；
  - `.\gnb.bat validate --all --target NextWandering` 与 `.\gnb.bat validate --all --tag smoke` 全部通过；
  - 运行 `tools/nextwandering/align.py --beats 1-10 --frames 40` 输出完整 After 成片对比图集，完成最终视觉审阅，且 `git diff --name-only` 确认 `assets/scad/` 下零文件改动。
