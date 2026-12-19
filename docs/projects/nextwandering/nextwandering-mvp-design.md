---
title: "NextWandering：《流浪地球》长镜头可玩复刻 × SnowRunner 极地重卡 —— 设计与 MVP"
category: project
status: 已实施
owner: NextWandering
created: 2026-12-04
last_updated: 2026-12-12
---

# NextWandering：把《流浪地球》长镜头做成能下场开重卡拉火石的 SnowRunner 极地世界

> 起因是 B 站视频 [BV1wY1gzhEFo](https://www.bilibili.com/video/BV1wY1gzhEFo/)（"Claude 纯代码建模《流浪地球》长镜头"）。
> 该视频对比的是**《流浪地球1》正片 18:04 起约 54 秒**的经典“出地面”一镜到底长镜头（暴雪中的露天矿场与重型运载车 →
> 斗轮挖掘机与传送带 → 行星发动机基座城、贴塔身穿云 → 冲进主光柱 → 拉远成整颗地球 → 领航员号空间站）。
>
> 那条视频交付的是一段离线渲染画面；本项目要交付的是**同一个镜头，外加一套硬核 *SnowRunner* 味道的极地重卡体验**：
> 引擎实时光追播放这个 54 秒长镜头，观众随时按 `Tab` 走出镜头，拉开车门坐进 **CN171-11 型 8×8 重型火石运载车**——
> 切低速挡（`Low`）、挂全驱（`AWD`）、锁死差速锁（`DiffLock`）、往冰封高压电塔打一发救命**绞盘（Winch）**，
> 在零下 84℃ 的及膝深雪坑与镜面黑冰断桥之间把火石运往行星发动机前哨台；随时再按一次 `Tab`，无缝飞回电影镜头接着播。
>
> 工程代号 `NextWandering`（纯原生 C++ 子项目，不依赖 `.NET` / C#）。项目定位见 §8：非商业的致敬与技术演示。
> MVP 已完整实施，现行架构、契约、键位与验证命令见 [AGENT_GUIDE/NextWandering.md](../../AGENT_GUIDE/NextWandering.md)。

## 1. 决策摘要

| 项 | 决定 |
| --- | --- |
| 复刻对象 | 锁定《流浪地球1》正片 18:04 起约 54 s 的“出地面”长镜头（矿场运载车 → 斗轮机与传送带 → 行星发动机穿云 → 地球 → 领航员空间站拉远），逐秒对照本地参考片 `external/wandering_clone.mp4`（00:02–00:56）。 |
| MVP 核心体验 | **镜头模式**（实时播放/暂停/跳节拍）⇄ **Tab 定格下场**（防寒服步行 + ***SnowRunner* 式 8×8 重卡硬核越野拉火石**）⇄ **Tab 无损飞回镜头接着播**。 |
| 玩法灵魂 | 对标 *SnowRunner* 科拉半岛/阿穆尔冰原：**8×8 双前桥转向重卡 + 分动箱（`L/A/H/R`）+ `AWD` + `DiffLock`（限低速挡）+ 多挂点物理绞盘 + 四态逐轮冰雪阻力 + 双路线火石转运挑战**。 |
| 还原标准 | 轮廓、比例、构图、冷暖光色向电影看齐；表面细节用硬核工业块面低模 + 程序印花 + 实时光追 GI。 |
| 技术形态 | **原生 C++ 子应用**（`src/Application/Game/NextWandering/`）；关卡是 `.scad`，保存后经 `FLoaderRegistry` 预检原地热重建；无需任何 C# 或 `.NET` 绑定。 |
| 核心不变量 | 镜头模式下所有动态物体严格为 `f(shotTime)` 的纯函数；定格越野使用临时 Jolt 8×8 `WheeledVehicle`，回镜头时销毁物理车与绞盘并精确复原至 `f(shotTime)`。 |
| 引擎改动 | 四件极轻量通用能力，全部向后兼容：SCAD 自发光（E1）、HDR Bloom（E2）、相机关键帧 metadata（E3）、`NextPhysics` 轮转向比例与偏心力接口（E4）（§5.8）。 |
| MVP 不做 | 多车编队牵引、复杂维修/车损配件树、风雪粒子、NPC 人群、任何原片音频（§7 列出后续顺序）。 |

## 2. 为什么适合 gkNextEngine（纯 C++ + Jolt 物理底座）

| 需求 | 现有原生 C++ 能力 | 缺口与解决路径 |
| --- | --- | --- |
| 公里级硬表面（行星发动机、8×8 运载车、升降井） | `ScadLoader`、`gk_round_box` / `gk_sweep` 雕塑原语、`gk_texture` 印花、FreeType `text()` | 无 |
| 可读地形（雪坑、冰面、冻土路、坡度） | `gk_terrain` + `TerrainComponent`（支持世界坐标逐点查询高度、坡度、`BiomeId`、`SurfaceFlags`） | 新写 `tex_snow` / `tex_frost` / `tex_ice` 印花（纯 SCAD） |
| *SnowRunner* 级 8×8 重卡悬挂与轮胎扫掠 | `JoltPhysicsBackend` 已启用 3D 圆柱轮碰撞（`VehicleCollisionTesterCastCylinder`）、多差速器、`SetVehicleAllWheelDrive`、`SetVehicleDiffLock`、逐轮 `SetVehicleWheelFrictionScale`（`TruckerDemo` 已验证） | 补 `FNextWheelSettings::steerAngleScale`（支持 8×8 双前桥阿克曼差角转向）与 `AddForceAtPosition`（支持偏心绞盘拉正车身）（E4，约 15 行 C++） |
| 电影机位与冷光喷流 | PathTracing + ReSTIR 面光；`Scene::GetEnvSettings()` | 补 `gk_material(..., emission)` 自发光（E1）、HDR Bloom（E2）、`camkey` metadata（E3） |
| 走进画面与热重建 | `CharacterController` + `ScadRig`（`NextAstrobot` 范式）；`FLoaderRegistry::FindSceneSourceCheck` | 新写防寒服 `we_suit.scad` 与 ~60 行 `FLiveScadWatcher` |

## 3. 产品形态与 *SnowRunner* 玩法设计

### 3.1 三态无缝闭环

1. **镜头模式（默认，`EMode::Shot`）**：实时播放 54 s 长镜头（附 2.39:1 电影宽银幕黑边）。空格暂停，`←`/`→` 步进 1 s，数字键 `1`–`9` 跳节拍。车队与升降梯完全按 `f(shotTime)` 驱动。
2. **定格漫游：步行态 `EMode::Foot` ↔ 重卡越野态 `EMode::Drive`（`Tab` 进入）**：
   - 按 `Tab` 冻结 `FShotClock`（发动机喷流翻涌继续运行），黑边收起，防寒服角色落地；走近任意 **CN171-11 型 8×8 重型运载车**（`< 4.8 m`）按 `E` 即可登车启动重型柴油/聚变底盘。
   - （已由 [货运任务地图](nextwandering-haul-design.md) 的七份合同取代，下面是 MVP 时的单一挑战）上车后自动激活 **「火石紧急转运（Flint Relay）」可选挑战**：将背负发光火石舱的重卡从地下城井口区域开往远方行星发动机基座前的 **3 号前哨中继台**（直线约 550 m），途中直面真实的冰雪地形博弈（§3.2、§3.3）。低速下再按 `E` 可随时下车步行勘路（真正的 *SnowRunner* 老司机习惯：下车看一眼前面雪坑有多深、冰桥哪边能挂绞盘！）。
3. **回到镜头（再按 `Tab`）**：无论把重卡开进了深雪沟还是已经送达中继台，再按 `Tab` 立即回收临时角色、Jolt 8×8 车辆与绞盘钢缆，将运载车底盘、火石舱与 8 个车轮精确还原到暂停帧的 `f(shotTime)` 位姿，相机平滑飞回轨道继续播放。

### 3.2 *SnowRunner* 核心驾驶机制四件套

1. **8×8 巨兽底盘与长行程软悬挂（对标 ZikZ 605R / Kolob）**：
   - **4 轴 8 轮构型**：直径 `1.6 m`、宽 `0.62 m` 重型破冰宽胎；第 1、2 轴双前桥转向（第 1 轴最大转角 `30°`，第 2 轴 `steerAngleScale = 0.58` 即 `17.4°`，消除多轴重卡推头感）；
   - **沉重质量与高重心货舱**：整备加火石满载质量 `16,500 kg`，长悬挂行程（`0.20 m ~ 0.72 m`）配低频软阻尼（前 `1.15 Hz` / 后 `1.35 Hz`），碾过冰脊、弹坑和断桥接缝时呈现极具分量的车头起伏点头与八轮独立大幅度扭腰铰接。
2. **分动箱挡位盘（`L` / `A` / `H` / `R`）+ `AWD` + 硬核 `DiffLock` 规则**：
   - **`A`（Auto 自动挡，默认）**：1~5 挡自动升降，适合压实冻土道巡航；但在深雪中猛踩油门会让车轮高速空转刨雪（高 `wheelSlip`），推力骤降且油耗翻倍；
   - **`L`（Low 低速蠕行挡，`Shift` 或 `1` 键切入）**：锁定大减速比并限制轮端最高转速，抑制轮胎空转，是深雪坑脱困与黑冰陡坡缓降的核心手段；
   - **`H`（High 高速冲坡挡，`2` 键切入）**：锁定中速大扭矩挡位，适合借惯性一口气冲上长雪坡（车速过低会闷车退回 `N`）；
   - **`Q` 键开关 `AWD`（全轮驱动）**：切入后前两轴差速器接入动力变为真 8×8 全驱，同时增加实时燃油/热能消耗率（`×1.35`）；
   - **`X` 键开关 `DiffLock`（差速锁）**：**严格还原 *SnowRunner* 规则——仅在 `L` 低速挡与 `R` 倒挡允许锁止！** 切回 `A` / `H` 挡自动解开差速锁。锁止后四轴刚性同步，单侧四轮踩在镜面黑冰或悬空时仍能靠另一侧硬拽脱困。
3. **多挂点物理救命绞盘（Winch：`F` 快速挂钩/收缆、`V` 轮换挂点、`G` 脱钩）**：
   - **车身 4 挂点**：前保险杠中点、车尾拖钩、左右车架中段护杠；
   - **环境锚点（`18 m` 射程）**：冰封高压电塔、高架桥墩、防寒探照灯柱、冻岩巨石与停泊友车均带绞盘挂点（屏幕投射 *SnowRunner* 风格圆环锚标）；
   - **偏心物理牵引**：通过 `AddForceAtPosition` 将拉力精确作用在车身所选挂点上——陷车时挂车头往前硬拔；黑冰横滑或车身侧倾 `> 35°` 濒临翻车时，挂侧面电塔能直接产生扶正力矩把 16 吨重卡拉正！松开 `F` 时保持当前缆长绷紧（可在陡坡上挂着绞盘防溜车），按 `G` 断缆收回。
4. **逐轮独立四态冰雪路况（8 轮各自读取 `TerrainComponent` + 碰撞体材质）**：

| 路况类型 | 触发条件（逐轮独立检测） | 纵向摩擦 | 横向摩擦 | 陷车黏滞阻力 | 车轮下陷视觉 | SnowRunner 地形阅读与应对策略 |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| **压实冻土/基地板 (`PackedRoad`)** | `kFlagPad` / `kFlagRoad` / 升降井平台 | `0.95` | `0.85` | 极低 (`0`) | `0.00 m` | 挂 `A` 挡、关 `AWD` 省油高速推进 |
| **镜面黑冰 (`BlackIce`)** | `ice` 区域 / 冰封断桥桥面 `we_road_ice` | `0.45` | **`0.22`** | 极低 (`40`) | `0.00 m` | **极易甩尾推头与斜坡横滑**；提前收油挂 `L` 控速，备好桥墩绞盘防坠桥 |
| **风吹浅雪原 (`ShallowSnow`)** | 常规 `snow` 地形格 | `0.68` | `0.62` | 中 (`850`) | `0.06 m` | 后四轮两驱明显掉速；开 `AWD` + `A`/`H` 挡稳步碾压 |
| **及膝深雪坑 (`DeepSnow`)** | 沟谷风积雪 `paint` 区 | **`0.38`** | `0.48` | **极高 (`3200`)** | **`0.22 m`**（埋入约 1/3 胎高） | `A` 挡全油门必刨雪趴窝；必须 **`L` + `AWD` + `DiffLock`** 蠕行，或打电塔绞盘拔出 |

> **车轮下陷实现巧思（零网格变形开销）**：物理层用高黏滞阻力 + 低纵向摩擦模拟深雪陷车，视觉层在回写 `we_part_wheel` 节点变换时按该轮当前深雪陷入度平滑下移局部 Y 偏移（最高 `-0.22 m`），肉眼直接看到大宽胎深陷雪窝、缓慢刨雪爬出的 *SnowRunner* 质感！

### 3.3 双路线地形设计（550 m 高密度极地考场）

在 1 km 雪原地形上（兼顾长镜头构图与下场游玩），从 **地下城出井平台** 到 **行星发动机前哨 3 号火石中继台** 规划两条截然不同的路线：

- **北线：冰封高架断桥捷径（约 480 m）**：借用长镜头近景的残破城市高架桥，路面平整无深雪，但全程覆盖**镜面黑冰**、一侧护栏缺失且中段有一处 `14°` 横向倾斜坍塌桥板——追求速度的老司机走这里，但一旦侧滑就必须秒按 `F` 挂住龙门架救车。
- **南线：冻河谷深雪废墟线（约 660 m）**：绕行桥下干涸冰河床与倒塌楼宇碎石坡，不滑但分布两处**及膝深雪沼泽**与一道 `24°` 乱石雪坎——稳扎稳打派走这里，全程考验分动箱 `L/H` 切换、差速锁时机、高压电塔绞盘借力与燃油控制（乱刨雪会把油烧干，半路设一处废弃补给油罐车可蹭油）。
- **翻车/陷死兜底**：车体倾角 `> 80°` 超过 2 s 或燃油耗尽时，HUD 提示按 `R` 紧急呼叫基地起重复位回最近检查台（或直接按 `Tab` 飞回电影镜头）。

## 4. 拆镜表与尺度定案

镜头逐秒对照参考片 `external/wandering_clone.mp4` 的 00:02–00:56 排布（镜头时间 = 视频时间 − 2.75 s；参考片与抽帧只放 gitignored 的 `external/`）。单场景一镜到底，三层空间沿同一条拉远轴共线排布，运行时按 `f(shotTime)` 切换可见性：

- **L1 可玩近景层（1:1，`1000×1000 m`）**：坑心在原点的露天矿坑（坑口半径 200 m、坑底 80 m、深 52 m、9 级台阶）；南侧矿卡堆场（3 台 8×8 运载车沿 `y = -292` 车道向西（−X）驶过，料场碎石与车辙铺满堆场）；坑北头部转运厂房、架空传送带与选矿主厂房；东线高压电塔 / 补给油罐车 / 冻岩，西线黑冰高架断桥，汇合到北侧 3 号火石中继坪 `[200, 336]`。
  - 8×8 CN171-11 重型运载车：`12.2 m` 长 × `3.8 m` 宽 × `4.1 m` 高，车轮直径 `1.6 m`。
- **L2 巨构层（`collision = "none"`）**：行星发动机 `[0, 1120]` 及其基座巨构城（正南留一条进城峡谷）、`z = 520 m` 云层环、`z = 710 m` 的 12 辐炽橙喷口，外圈雾中远山。
- **L3 宇宙层（`collision = "none"`）**：地球半径 `4600 m`，球心在发动机正下方、顶冠正对主光柱；太阳藏在地球背后，拉远到约 28 km 时从地球边缘露出；星壳半径 420 km；领航员空间站在拉远轴上离地心 144 km，中轴对准拉远轴。`r.camera.farPlane` 默认 `2,000,000 m`。

10 节拍拆镜（`gameplay.json` 的 `beatTimes`，数字键 `1`–`9` 跳转前 9 个）：

| 节拍 | 镜头时间 | 机位运动 | 画面主体 | 关键资产 |
| --- | --- | --- | --- | --- |
| 1 | `0 – 5 s` | 暴雪堆场低机位，头车迎面驶来从右侧擦过；镜头转向贴着车侧跟拍，3.5 s 起朝着来路倒飞拉高，开始带正 roll | CN171 车队、暴雪白屏散去、车辙 | `we_veh_transport`, `nw_tracks` |
| 2 | `5 – 9 s` | 面朝来路倒飞拉高：堆取料机长臂、桅塔林斜拉管与碎矿料场不断从画面下沿冒出、退远 | 矿卡车阵、料场碎石、信号灯、矿堆、塔吊 | `we_prop_stacker`, `nw_yard_pylon`, `nw_rubble_field`, `we_veh_ore_hauler` |
| 3 | `9 – 16.8 s` | 倒退越过南坑口、沿南坑壁下坑（roll 渐增到约 10°）：斗轮机 B 的斗轮从右侧摆进画面、长臂斜贯画面；落到坑底后倒退穿过斗轮机 A 的履带拱门 | 台阶状矿坑、满地覆雪碎石、坑底穹顶生活舱 | `we_mega_bwe`, `we_bldg_dome_habitat`, `nw_rubble_field` |
| 4 | `16.8 – 21.3 s` | 夹在两条斜坡传送带之间贴北坑壁倒退爬升，越过坑口头部厂房，退到管线走廊上空，矿坑在画面里远去 | 传送带峡谷、管线、工业浓雾 | `we_bldg_conveyor`, `nw_headhouse`, `nw_pipe_run` |
| 5 | `21.3 – 26.3 s` | 倒退拉高越过基座巨构城，沿南支撑臂外侧上升冲入灰蓝云层 | 基座城、支撑塔楼剪影、穿云 | `we_mega_engine_city`, `nw_base_tower`, `we_mega_engine` |
| 6 | `26.3 – 30.15 s` | 云海之上以约 37° 俯角绕喷口顺时针环绕并后退，冲进主光柱 | 深井式 12 辐炽橙喷口、环抱井口的云海、淡紫光丝，等离子白屏中换到地球层 | `we_mega_nozzle`, `we_sky_cloud_ring` |
| 7 | `30.15 – 34.3 s` | 从地球顶冠拉起，平流层地平线 | 主光柱、云海与发动机光针 | `we_sky_earth_arc` |
| 8 | `34.3 – 41.3 s` | 持续拉远成整颗地球，转入背阳面 | 侧光积云、成片光针、地球边缘光环、太阳从边缘升起、星海银河 | `we_sky_earth_limb`, `we_sky_sun`, `we_sky_stars` |
| 9 | `41.3 – 48.3 s` | 急刹进入空间站，贴着中轴与核心环之间穿过 | 空间站中轴、四环、导航红灯 | `we_sky_station_hero` |
| 10 | `48.3 – 54 s` | 从背面正对环面，侧移后拉成定格 | 空间站居右、地球与太阳居左下，红条中英标题牌 | `we_sky_station_hero` |

地面段（0–25 s）的运镜原则是"后退拉高"：除开场 3.5 s 迎着车队，镜头始终面朝来路（朝南），一边往北倒飞一边
升高，结构从画面下沿冒出再退远；画面下方必须一直有东西（料场碎石、车辙、桅塔林、坑底碎石、传送带）才有速度感。
roll 随转弯带正负倾角（下坑最深处约 +10°，贴南支撑臂上升时略负），不是一直保持水平。

阶段切换时间（白屏、换层、入夜、补光）集中在 `src/Application/Game/NextWandering/Shot/ShotStages.hpp`。对位用 `tools/nextwandering/align.py` 按节拍或任意时间点截图，与参考帧拼成对比图人工比对。

## 5. 技术方案

### 5.1 工程形态（原生 C++ 子项目）

| 内容 | 位置 |
| --- | --- |
| C++ 目标 | `src/Application/Game/NextWandering/`（`gk_add_application(NextWandering SOURCES ... MODULES ${GK_STANDARD_RUNTIME_MODULES} ScadLoader LINK NextGameplay)`） |
| 配置文件 | `assets/configs/nextwandering/gameplay.json`（8×8 悬挂/扭矩曲线、四态冰雪摩擦阻力表、分动箱齿比、绞盘拉力与射程、大气预设） |
| 关卡 | `assets/scad/source/wandering/n017_level.scad`（长镜头 `longtake_surface.scad` 在它上面叠宇宙层与机位） |
| 组件库 | `assets/scad/lib/kit_wandering.scad`（前缀 `we_`） |
| 角色 Rig | `assets/scad/characters/we_suit.scad`（防寒服 rig） |
| 单元测试 | `src/Tests/Test_NextWandering.cpp`（`[NextWandering]`：样条插值、分动箱状态机与差速锁互锁规则、四态地表判定与绞盘选点单测） |

### 5.2 代码结构

```text
src/Application/Game/NextWandering/
├── CMakeLists.txt
├── NextWanderingGameInstance.{hpp,cpp}  生命周期、Shot / Foot / Drive 状态机、输入、CVar、AgentQueries
├── NextWanderingConfig.{hpp,cpp}        gameplay.json 加载与越野/镜头参数结构
├── Level/LevelIndex.{hpp,cpp}           FLevelIndex：扫描 camkey / 运载车 / 绞盘锚点 / 补给与中继台节点及 metadata
├── Level/LiveScadWatcher.{hpp,cpp}      FLiveScadWatcher：0.25s 依赖时间戳轮询 + FindSceneSourceCheck 预检原地热重建
├── Shot/ShotClock.{hpp,cpp}             FShotClock：播放 / 暂停 / 步进 / 跳节拍 / 定格（纯逻辑）
├── Shot/CameraRail.{hpp,cpp}            FCameraRail：向心 Catmull-Rom 位置 + squad 朝向 + 逐 key fov/缓动采样
├── Shot/CameraHandoff.{hpp,cpp}         镜头轨道 ↔ 步行/重卡相机的平滑过渡
├── Shot/FreeCam.{hpp,cpp}               F9 自由调镜相机；K 将当前机位写成 gk_camera_lookat_key 追加至关卡末尾
├── World/ConvoySystem.{hpp,cpp}         运载车队与升降井 f(shotTime) 运动学驱动，及单车接管/无损复原编排
├── World/SurfaceQuery.{hpp,cpp}         FSurfaceQuery：结合 TerrainComponent 与碰撞体前缀解析四态冰雪摩擦、阻力与陷深
├── World/HaulBook.{hpp,cpp}             合同簿（纯逻辑）：合同前置与状态、各车货舱、装卸/退回/救援、易碎货物抗震
├── World/HaulWorld.{hpp,cpp}            合同簿绑到场景：判定圈、货物道具、nw_state 结构切换、加油点、信标、小地图
├── World/EnginePlume.{hpp,cpp}          行星发动机喷流动态翻涌（独立装饰时钟）
├── World/Atmosphere.{hpp,cpp}           极寒天空、低矮暗太阳、冷色高度雾预设
├── Vehicle/TransporterVehicle.{hpp,cpp} 8×8 Jolt 重卡封装：双前桥转向、分动箱(L/A/H/R)、AWD/DiffLock 互锁、油耗与陷轮视觉
├── Vehicle/WinchSystem.{hpp,cpp}        FWinchSystem：32 m 射程锚点搜索评分、车身 4 挂点偏心拉力（AddForceAtPosition）与钢缆节点渲染
├── Vehicle/VehicleCamera.{hpp,cpp}      SnowRunner 风格偏置低角度看胎轨道相机 + 驾驶室球形方向盘第一视角（C 键）
├── Player/SuitPlayer.{hpp,cpp}          防寒服步行控制器（可下车勘路）+ ScadRig + 越肩弹簧臂相机
└── UI/WanderingHud.{hpp,cpp}            宽银幕黑边、左下燃油/实时油耗/货舱、右下 R-N-L-A-H 挡位盘 + AWD/DIFF + 8轮状态 + 绞盘锚标、合同面板与全图
```

### 5.3 8×8 运载车节点与防自碰撞契约

1. **视觉子树全标 `collision = "none"`**：`we_veh_transport` 由直接子节点 `we_part_chassis(collision = "none")`、`we_part_flint_core(collision = "none")`（火石货舱）与 **8 个 `we_part_wheel(collision = "none")`** 构成；`BeforeSceneRebuild` 统一将其子树设为无静态碰撞与无相机射线阻挡（防止弹簧臂撞自身车体）。
2. **8 轮空间最近邻配对**：`FTransporterVehicle` 按车体局部系 4 条车轴 `axleX[0..3]` 与左右 `sideZ` 空间最近邻匹配 8 个 `we_part_wheel` 节点到物理轮索引 `0..7`。
3. **停泊占位盒 ↔ 8×8 动态车辆切换**：停泊时挂 `Kinematic` 盒刚体供步行阻挡与友车绞盘借力；按 `E` 上车时先 `SetBodyActive(parkedBoxId_, false)` 再 `CreateWheeledVehicle`；按 `Tab` 回镜头时销毁物理车与绞盘钢缆，复原 `f(shotTime)` 位姿。

### 5.4 镜头数据契约（SCAD 唯一来源）

- `FScadLoader` 经 E3 将 `t / fov / focal / aperture / ease` 写入 `camkey_longtake_<i>` 节点 `metadata`，C++ `FLevelIndex` 解析后由 `FCameraRail` 采样。
- 调镜热键设为 `F9`（避免与游戏内 `F` 键快速绞盘冲突），对准后按 `K` 追加 `gk_camera_lookat_key(...)` 至 `.scad` 末尾热重建。

### 5.5 参考帧对齐闭环与原生 CVar / AgentQueries

- **CVar**：`nw.shotTime`（强制锁定镜头秒数）、`nw.letterbox`、`nw.infiniteFuel`（验证脚本可选）。
- **AgentQueries**（`game.*`）：`game.mode`（`"shot"` / `"foot"` / `"drive"`）、`game.shotTime`、`game.gearMode`（`"R"`/`"N"`/`"L"`/`"A"`/`"H"`）、`game.awd`、`game.diffLock`、`game.winchAttached`、`game.surface`、`game.speedKmh`、`game.fuel`、`game.flintIntegrity`、`game.relayDelivered`；货运合同的查询见 [AGENT_GUIDE/NextWandering.md](../../AGENT_GUIDE/NextWandering.md) §4。
- 对齐工具 `tools/nextwandering/align.py` 通过 `cvar nw.shotTime` 按节拍（`--beats`）或任意时间点（`--times`）截图，生成"参考 | 实机 | 50% 叠图"对比图；`game.camX/camY/camZ` 查询当前机位。

### 5.6 渲染与环境

- **光照与喷流**：暗蓝灰极寒天空 + 冷色高度雾；升降井暖橙警示灯、运载车车顶探照灯与后背火石青色微光、行星发动机三层同轴高强自发光喷流（E1）+ 线性 HDR Bloom（E2）。
- **冰雪印花**：`gk_texgraph.scad` 新增 `tex_snow`（松软雪面颗粒）、`tex_frost`（重卡装甲结霜斑驳）、`tex_ice`（黑冰裂纹与镜面高光 MRA）。

### 5.7 引擎改动（四件，全部轻量通用且向后兼容）

| 编号 | 改动 | 说明 | 验证 |
| --- | --- | --- | --- |
| E1 | SCAD 自发光 | `gk_material(c, ..., emission = 强度)`：`emission > 0` 时生成 `Material::DiffuseLight(c * emission)`；`FScadRig` 同样支持 | `[Scad]` 单测；`others/gk_emission_demo.scad` 的 `gnb shot` |
| E2 | HDR Bloom | tonemap 前线性 HDR 双重滤波 Bloom，CVar `r.bloom`（默认 `false`）/ `r.bloom.intensity` / `r.bloom.threshold` | 开关前后 `gnb shot`；`smoke` 全过 |
| E3 | camkey metadata | `FScadLoader` 把 `t/fov/focal/aperture/ease` 写进 `camkey_*` 节点 metadata；`gk_camera_key` 加 `ease` | `[Scad]` 单测 |
| E4 | `NextPhysics` 双前桥转向比例与偏心力 | `FNextWheelSettings` 增加 `float steerAngleScale = 1.0f`（默认 `1.0f` 不变）；`NextPhysics` 增加 `AddForceAtPosition(bodyId, force, worldPos)` 供多挂点绞盘施加偏心拉力与扶正力矩 | `gkNextUnitTests`；`TruckerDemo` 冒烟验证无退化 |

### 5.8 MVP 资产清单（`kit_wandering.scad`，前缀 `we_`）

| 模块 | 类别 | 说明 |
| --- | --- | --- |
| `we_mega_engine` / `_far` | mega | 主角万米行星发动机（7 根收分推力臂 + 中心喷口 + 三层自发光喷流）与远景 LOD |
| `we_veh_transport` | veh | CN171-11 型 **8×8 重型运载车**：`we_part_chassis`（装甲车头 + 窗内球形方向盘剪影 + 车顶防寒探照灯架）+ `we_part_flint_core`（发光火石舱）+ **8×`we_part_wheel`**，全标 `collision = "none"` |
| `we_veh_fuel_tanker` | veh | 冰封半途废弃补给油罐车（南线深雪区蹭油点 + 可作绞盘锚点） |
| `we_bldg_portal` | bldg | 地下城出地面垂直升降梯井口与发车平台 |
| `we_bldg_relay_pad` | bldg | 行星发动机前哨 3 号火石中继台（送达后信号灯塔点亮自发光） |
| `we_bldg_frozen_tower` / `we_road_ice_bridge` | bldg | 冰封摩天楼残骸与北线镜面黑冰倾斜断桥 |
| `we_prop_pylon` / `_light_mast` / `_boulder` | prop | 冰封高压输电塔、路灯钢柱、冻岩巨石（带 `winch = true` metadata 供绞盘挂钩） |
| `we_sky_cloud_ring` / `we_mega_nozzle` | sky / mega | 发动机穿过的云层环与 12 辐炽橙喷口 |
| `we_sky_earth_arc` / `_limb` / `we_sky_sun` / `we_sky_stars` | sky | 地球（tile 分块的云团、光针与光点）、边缘大气光环、太阳、星海与银河 |
| `we_sky_station_hero` | sky | 四环领航员国际空间站（中轴、辐条、舷窗灯与导航红灯） |
| `we_sky_jupiter` / `we_sky_station` | sky | 早期木星与空间站剪影，长镜头已不再使用 |
| `we_suit.scad` | rig | 防寒服角色 rig（支持下车步行勘路） |

## 6. MVP 里程碑总览

下列范围对应已实施的演示版。面向发布的后续取舍见[独立游戏设计](nextwandering-indie-design.md)。

- **W0**：54 s 逐帧拆镜 + 尺度探针 + 北线断桥/南线深雪谷路线落位。
- **W1**：引擎四项轻量通用扩展（E1 自发光 + E3 camkey + E4 8×8 差角转向/偏心力 + E2 HDR Bloom）。
- **W2**：C++ 工程骨架、`.scad` 实时热重建、白盒长镜头轨道与 `align.py` 对齐闭环。
- **W3**：冰雪印花、`kit_wandering`（含 8×8 运载车与绞盘锚点件）、防寒服 Rig 与极寒光影调校。
- **W4**：定格步行勘路 + ***SnowRunner* 8×8 硬核驾驶（分动箱/AWD/DiffLock/物理绞盘/四态雪地/火石转运）** + 一键无损飞回长镜头验证闭环。

## 7. MVP 之后（按传播价值排序）

1. **重型半挂拖车与友车救援任务**：利用 Jolt 铰接约束拉超长火石半挂车，或用绞盘把困在冰裂缝里的友方运载车拖回基地。
2. **网格化地形车辙压痕**：将 8 轮走过的深雪区高度与法线实时压出持久双排车辙印。
3. **实时 AI 导演模式**：接入 `NextAI::FAIService`，边开重卡边用自然语言在前方冰谷搭临时钢桥或增加补给点。
4. **风雪视觉层与驾驶室雨刮/除霜视觉**。

## 8. 版权与发布边界

- 《流浪地球》（2019）是受版权保护的作品，由中国电影股份有限公司等出品。
- 仓库和构建产物中只包含本工程原创编写的 SCAD 几何/纹理代码与 C++ 源码。参考帧、原片片段、配乐、台词音频、片方商标一律不进仓库、不进 pak。
- 本项目定位为非商业技术研究与致敬演示，工程与二进制目标统一使用代号 `NextWandering`。
- 公开分发可执行包或商业/展会展示前，须联系版权方取得正式授权。

## 9. 风险与应对

| 风险 | 应对 |
| --- | --- |
| 超远尺度引起阴影级联或浮点抖动 | W0 探针先行实测；必要时远景巨物采用 `collision = "none"` 缩比强制透视层保持相同视张角 |
| 8×8 运载车外观与物理底盘自碰撞弹飞 | 严格执行 §5.3：视觉子树全标 `collision = "none"` 并在 `BeforeSceneRebuild` 关静态体，上车前停用停泊盒 |
| 偏心绞盘拉力过大导致车辆异常弹射 | `FWinchSystem` 对牵引力做最大力钳制（`<= 1.4 × m · g`）与速度阻尼，距离小于目标缆长时只绷紧不推斥 |
| 越野后车辆翻覆或驶远破坏原片构图 | 镜头模式下位姿完全由 `f(shotTime)` 决定；按 `Tab` 回镜头立即销毁物理车并写回 `f(shotTime)` |

## 相关文档

- [独立游戏开发计划](nextwandering-indie-plan.md)
- [SCAD 资产生成实战手册](../../AGENT_GUIDE/ScadAssetPlaybook.md) · [SCAD 加载器](../../AGENT_GUIDE/SCADLoader.md) ·
  [SCAD 地形](../../AGENT_GUIDE/ScadTerrain.md) · [ScadRig](../../AGENT_GUIDE/ScadRig.md)
- [NextAstrobot 架构与契约](../../AGENT_GUIDE/NextAstrobot.md) · [TruckerDemo 架构](../trucker-demo/architecture.md)
- [大气散射与高度雾](../../designs/atmosphere-and-height-fog-design.md) ·
  [直接样本后处理链](../../designs/direct-sample-post-chain.md)
