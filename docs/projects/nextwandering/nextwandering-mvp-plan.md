---
title: "NextWandering MVP 开发计划"
category: plan
status: 待实施
owner: NextWandering
created: 2026-12-04
last_updated: 2026-12-04
---

# NextWandering MVP 开发计划

配套设计：[NextWandering：《流浪地球》长镜头可玩复刻 × SnowRunner 极地重卡 —— 设计与 MVP](nextwandering-mvp-design.md)。
本项目采用**纯原生 C++ 子应用架构**（`src/Application/Game/NextWandering/`，不涉及任何 C# / `.NET` 绑定），将 54 秒一镜到底实时光追复刻与 ***SnowRunner* 风格 8×8 极地重卡越野（分动箱 `L/A/H/R` + `AWD` + `DiffLock` + 多挂点物理绞盘 + 四态冰雪路况 + 火石转运）** 融为一体。

本文只记录**未完成工作的执行顺序、完成标准与合入前检查**；全部完成后将仍有价值的结论并入设计或
`docs/AGENT_GUIDE/NextWandering.md`，再按文档生命周期规则删除本文。

## 执行原则

- **一步一提交**：每完成一个编号任务单独提交（格式：`nextwandering: <简述> (W1-1)`），提交信息写明实际跑过的构建、单测和视觉/交互验证命令。
- **Targeted Build 优先**：
  - 改 `ScadLoader` / `NextPhysics` / `Engine` 时跑 `gnb.bat build`（涉及 `NextPhysics` 时加跑 `TruckerDemo` 回归）；
  - 只改 `NextWandering` 时只跑 `gnb.bat build NextWandering`（补单测时加 `gkNextUnitTests`）；新增 CMake 子目录首次加 `--reconfigure`。
- **每步可见验收**：几何与光影改动一律 `gnb.bat shot` 读图确认；分动箱/差速锁互锁、绞盘与回轨状态机一律配 Catch2 单测 + `gnb.bat validate` 自动断言。

## 任务清单

### W0：拆镜、双路线地形规划与尺度探针

- **W0-1 逐帧拆镜、极地双路线落位与尺度探针**
  - **内容**：对正片 18:04 起 54 s“出地面”长镜头完成关键节拍拆解，填妥设计文档 §4 拆镜表，并将 *SnowRunner* 双路线（北线镜面黑冰高架断桥 vs 南线深雪冻河谷）对位进镜头近中景布局；编写探针场景 `assets/scad/source/wandering/spike_scale.scad` 实测万米级与强制透视缩比级两组发光喷流表现，敲定最终场景尺度系数。
  - **完成标准**：拆镜表完整；探针场景在 `PathTracing` 与 `SoftwareModern` 下均无 Z-fighting、阴影断层或网格抖动。
  - **合入前检查**：
    - `gnb.bat shot --scene assets/scad/source/wandering/spike_scale.scad --frames 60`

### W1：引擎通用底座（E1 自发光 / E3 相机关键帧 / E4 8×8 转向与偏心绞盘力 / E2 Bloom）

- **W1-1 SCAD 原生自发光 `gk_material(..., emission)` 与 `camkey` metadata（E1 + E3）**
  - **内容**：
    1. 在 `Modules/ScadLoader` 为 `gk_material` 增加关键字参数 `emission = 0`（覆盖场景与 `FScadRig` 部件）：`emission > 0` 时生成 `Assets::Material::DiffuseLight(rgb * emission)` 并纳入材质合并键；新增 `assets/scad/source/others/gk_emission_demo.scad` 并更新 `docs/AGENT_GUIDE/SCADLoader.md`。
    2. 在 `assets/scad/lib/gk_camera.scad` 为 `gk_camera_key` / `gk_camera_lookat_key` 增加可选参数 `ease = "linear"`，并在 `FScadLoader.cpp` 将 `t`、`fov`、`focal`、`aperture`、`ease` 写入 `camkey_*` 节点 `metadata`。
  - **完成标准**：`gk_emission_demo.scad` 在 PathTracing 下照亮地面且 0 warning；`camkey_*` metadata 可准确读回。
  - **合入前检查**：
    - `gnb.bat build`
    - `out/build/windows/bin/gkNextUnitTests.exe "[Scad]"`
    - `gnb.bat shot --scene assets/scad/source/others/gk_emission_demo.scad --frames 60`

- **W1-2 `NextPhysics` 双前桥差角转向与偏心作用力支持（E4）**
  - **内容**：在 `NextPhysics.hpp` 的 `FNextWheelSettings` 增加 `float steerAngleScale = 1.0f`（在 `JoltPhysicsBackend::CreateWheeledVehicle` 中乘上 `maxSteerAngleDeg`，供 8×8 双前桥阿克曼转向使用）；在 `NextPhysics` 与 `FJoltPhysicsBackend` 增加 `AddForceAtPosition(NextBodyID, const glm::vec3& force, const glm::vec3& worldPoint)`（供多挂点物理绞盘产生拉拔与扶正力矩）。
  - **完成标准**：默认参数下 `TruckerDemo` 冒烟验证 100% 通过无退化；偏心力接口在有效刚体上正常工作。
  - **合入前检查**：
    - `gnb.bat build gkNextRenderer gkNextUnitTests TruckerDemo`
    - `gnb.bat validate --script assets/agentscripts/trucker_smoke.agentscript.json`

- **W1-3 线性 HDR Bloom 后处理（E2）**
  - **内容**：在渲染后处理链 tonemap 之前加入轻量双重滤波 HDR Bloom，注册 CVar `r.bloom`（默认 `false`）、`r.bloom.intensity`、`r.bloom.threshold`。
  - **完成标准**：`r.bloom=0` 时现有场景基线不变；`r.bloom=1` 时高亮度发光喷流与探照灯产生柔和光晕。
  - **合入前检查**：
    - `gnb.bat build`
    - `gnb.bat shot --scene assets/scad/source/others/gk_emission_demo.scad --frames 60`
    - `gnb.bat validate --all --tag smoke`

### W2：C++ 工程骨架与白盒长镜头

- **W2-1 建立 `NextWandering` 原生 C++ 目标、镜头样条与 `.scad` 热重建**
  - **内容**：新建 `src/Application/Game/NextWandering/`（`gk_add_application` 链接 `ScadLoader` + `NextGameplay`）；实现 `NextWanderingGameInstance`、`NextWanderingConfig`、`FLiveScadWatcher`（0.25 s 时间戳轮询 + `FindSceneSourceCheck` 预检热重载）、`FLevelIndex`、`FShotClock`、`FCameraRail`；注册 CVar（`nw.shotTime`、`nw.letterbox`、`nw.infiniteFuel`）与 `RegisterAgentQueries`；新建 `src/Tests/Test_NextWandering.cpp`（`[NextWandering]`）。
  - **完成标准**：`NextWandering` 启动输出 `committed scene [...]`；保存 `.scad` 自动热重建；`[NextWandering]` 单测全过。
  - **合入前检查**：
    - `gnb.bat build NextWandering gkNextUnitTests --reconfigure`
    - `out/build/windows/bin/gkNextUnitTests.exe "[NextWandering]"`

- **W2-2 白盒长镜头（含北线断桥/南线雪谷）、车队样条与 `align.py`**
  - **内容**：搭建 `assets/scad/source/wandering/longtake_surface.scad` 灰盒（升降井口、8×8 运载车占位体、北线黑冰断桥、南线深雪谷、前哨中继台、行星发动机与天幕占位体 + 全节拍 `gk_camera_lookat_key`）；实现 `FConvoySystem`、`FFreeCam`（`F9` 自由相机 + `K` 追加关键帧）与 `tools/nextwandering/align.py` 叠图对齐脚本。
  - **完成标准**：数字键 `1`–`9` 与 `nw.shotTime` 精确跳节拍；白盒各节拍地平线与主体屏幕占比误差 `< 5%`。
  - **合入前检查**：
    - `gnb.bat build NextWandering`
    - `gnb.bat shot --target NextWandering --frames 60 --ui`

### W3：`kit_wandering` 资产库、冰雪印花与极寒大气

- **W3-1 冰雪程序印花与 `kit_wandering.scad`（8×8 重卡 + 绞盘锚点件）+ Showcase**
  - **内容**：在 `gk_texgraph.scad` 新增 `tex_snow`、`tex_frost`、`tex_ice`；编写 `kit_wandering.scad`（`we_mega_engine` / `_far`、`we_veh_transport`［拆分 `we_part_chassis` + `we_part_flint_core` + **8×`we_part_wheel`**，全标 `collision = "none"`］、`we_veh_fuel_tanker`、`we_bldg_portal`、`we_bldg_relay_pad`、`we_bldg_frozen_tower`、`we_road_ice_bridge`、带 `winch = true` 的电塔/桥墩/灯柱/冻岩、`we_sky_jupiter`、`we_sky_station`）与 `we_suit.scad` 防寒服 Rig；建 `wandering_showcase.scad` 陈列验收。
  - **完成标准**：`ScadCatalog` 0 bad / 0 warning；过程纹理单测通过；showcase 截图确认 8 轮着地 `z=0`、比例厚重硬朗。
  - **合入前检查**：
    - `gnb.bat build ScadCatalog gkNextUnitTests`
    - `out/build/windows/bin/gkNextUnitTests.exe "[Scad]"`
    - `gnb.bat scad catalog`
    - `gnb.bat shot --scene assets/scad/source/wandering/wandering_showcase.scad --frames 60`

- **W3-2 正式长镜头场景组装与极寒光影/Bloom 调校**
  - **内容**：在 `longtake_surface.scad` 铺设 1 km 雪原 `gk_terrain`（含 `road` 冻土带、`ice` 区域与南线 `DeepSnow` 积雪多边形 `paint`）与全套 `kit_wandering` 正式资产，接入 `FAtmosphere` 与 `FEnginePlume`，重跑 `align.py` 调准各节拍光比。
  - **完成标准**：全部节拍截图还原原片冷暖色调与巨物压迫感，PathTracing + DLSS 实时播放流畅。
  - **合入前检查**：
    - `gnb.bat build NextWandering`
    - `gnb.bat shot --target NextWandering --frames 90`

### W4：*SnowRunner* 硬核重卡越野、火石转运与无缝回轨闭环

- **W4-1 定格步行勘路 + 8×8 重卡底盘、分动箱（`L/A/H/R`）、`AWD`/`DiffLock` 与四态雪地**
  - **内容**：
    1. 实现 `FSuitPlayer` 与 `FCameraHandoff`（`Tab` 定格下场步行勘路，靠近运载车按 `E` 上下车）。
    2. 实现 `FSurfaceQuery` 与 `FTransporterVehicle`：8 轮空间配对、双前桥阿克曼转向、长行程低频悬挂；分动箱 `L/A/H/R` 状态机与 **`DiffLock` 仅限 `L/R` 挡互锁规则**；8 轮逐帧独立采样 `TerrainComponent` 结算四态摩擦/黏滞阻力与**深雪车轮视觉下陷（`-0.22 m`）**；实现 *SnowRunner* 偏置低角度看胎轨道相机 + 驾驶室球形方向盘视角（`C` 键）。
    3. 在 `Test_NextWandering.cpp` 补充分动箱/差速锁互锁规则与四态地表映射单测。
  - **完成标准**：上车零物理弹飞；在深雪区 `A` 挡明显刨雪受阻，切 `L + AWD + DiffLock` 后稳定蠕行脱困，车轮下陷与悬挂铰接肉眼清晰可读。
  - **合入前检查**：
    - `gnb.bat build NextWandering gkNextUnitTests`
    - `out/build/windows/bin/gkNextUnitTests.exe "[NextWandering]"`

- **W4-2 多挂点物理绞盘、火石转运微循环与一键无损回轨验证**
  - **内容**：
    1. 实现 `FWinchSystem`：18 m 射程环境锚点评分、车身前后左右 4 挂点轮换（`V` 键）、`F` 键挂钩与 `AddForceAtPosition` 偏心拉拔/侧倾扶正、绷紧驻车与 `G` 键脱钩、钢缆节点实时拉伸渲染。
    2. 实现 `FFlintMission` 与 *SnowRunner* 双侧 ImGui HUD（左下燃油/实时滑移油耗惩罚/火石抗震完好度，右下分动箱挡位盘 + `AWD`/`DIFF` + 8 轮状态 + 锚点圆标；抵达 3 号中继台点亮信标灯塔，半途油罐车可补给）。
    3. 打通任意状态按 `Tab` 回收物理车与绞盘钢缆、将运载车与 8 轮精确复原至 `f(shotTime)` 并平滑飞回长镜头轨道；编写 `assets/agentscripts/nextwandering-smoke.agentscript.json` 覆盖“播放 → 定格 → 上车切 `L + AWD + DiffLock` 脱困 → 打绞盘 → 回镜头断言 `shotTime` 与构图复原”全链路。
  - **完成标准**：绞盘能拉动陷雪车辆且侧拉不弹飞；送达中继台正常触发结算；按 `Tab` 回镜头 100% 无损复原，验证脚本一次全过。
  - **合入前检查**：
    - `gnb.bat build NextWandering gkNextUnitTests`
    - `out/build/windows/bin/gkNextUnitTests.exe "[NextWandering]"`
    - `gnb.bat validate --lint`
    - `gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json`
    - `gnb.bat shot --target NextWandering --frames 120 --ui`
