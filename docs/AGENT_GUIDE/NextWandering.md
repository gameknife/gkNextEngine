# NextWandering — 极地长镜头交互复刻 × SnowRunner 8×8 越野指南

`NextWandering` 是基于 `gkNextEngine` 纯原生 C++ 与 SCAD 工作流打造的极地科幻交互式 Demo：将 54 秒"明亮暴雪露天矿坑 8×8 运矿重卡车队 → 塔吊群 → 巨型斗轮挖掘机与履带拱门 → 三条红蓝斜坡传送带 → 行星发动机巨壁穿云 → 12 辐射桁架炽橙喷口 → 平流层与 80 道地球蓝光针 → 深空四环领航员国际空间站与红条标题牌"一镜到底实时光追长镜头，与 ***SnowRunner* 风格 8×8 重型极地卡车越野（分动箱 `L/A/H/R` + `AWD` + `DiffLock` 互锁 + 多挂点物理绞盘 + 四态冰雪路况 + 火石转运）** 融为一体，并支持任意时刻 `Tab` 定格下车探索与一键无损回轨。

相关设计文档：[NextWandering 设计与 MVP](../projects/nextwandering/nextwandering-mvp-design.md)。

## 1. 架构与目录

- **纯原生 C++ 子应用**：`src/Application/Game/NextWandering/`（`gk_add_application` 链接 `ScadLoader` 与 `NextGameplay`，不依赖任何 C# / `.NET` 运行时）。
  - `NextWanderingGameInstance.{hpp,cpp}`：主状态机（`Shot` / `FreeCam` / `Foot` / `Drive`）、CVar 注册、`RegisterAgentQueries` 与输入分发。
  - `Shot/`：`FShotClock`（`shotTime` 与 `decorTime` 双时钟分离，定格时尾焰持续脉动）、`FCameraRail`（Centripetal Catmull-Rom + SQUAD 样条）、`FCameraHandoff`（模式间平滑飞镜）、`FFreeCam`（`F9` 自由调镜 + `K` 追加关键帧至 `.scad`）。
  - `Level/`：`FLevelIndex`（扫描 `camkey_*`、`we_veh_transport`、`we_part_portal_gate`、`we_part_plume`、`we_road_ice_bridge` 物理体、`we_bldg_relay_pad`、`we_veh_fuel_tanker`、三层宇宙阶段节点 `we_sky_cloud_ring`/`we_mega_nozzle`/`we_sky_earth_arc`/`we_sky_earth_sun`/`we_sky_station_hero`、地面层可见性隔离集合 `GroundStageNodes` 与全部 `winch = true` 锚点）、`FLiveScadWatcher`（0.25 s 轮询源码改动并经 `FindSceneSourceCheck` 预检后热重建）。
  - `World/`：`FAtmosphere`（`ApplyForShot` 实现明亮极地暴雪日光 → 钴蓝平流层 → 纯黑深空正面 3/4 定向光照平滑插值）、`FEnginePlume`、`FConvoySystem`（按载具编排朝向 `baseRot * +X` 驱动车队/闸门/8 轮与 `RestoreTransporter` 无损复原）、`FSurfaceQuery`（四态极地路况逐轮分类）、`FFlintMission`（火石抗震完好度、东线油罐车补油区、3 号中继台交付与灯塔点亮）。
  - `Player/`：`FSuitPlayer`（`BeforeSceneRebuild` 注入 `we_suit.scad` 防寒服 Rig + `NextCharacterController` 步行勘路 + 1 km 边界提示）。
  - `Vehicle/`：`FTransporterVehicle`（16.5 t 8×8 双前桥阿克曼转向、8 轮空间最近邻映射、分动箱 `R/N/L/A/H` 与 `DiffLock` 互锁、深雪 `-0.22 m` 车轮视觉下陷与雪阻）、`FVehicleCamera`（SnowRunner 低角度看胎视角 + `C` 键通透驾驶室球形方向盘视角）、`FWinchSystem`（4 车身挂点、射程锚点评分、`AddForceAtPosition` 受控偏心拉拔 `<= 1.4*m*g` + 绷紧防溜索 + 3D 拉伸钢缆渲染）。
  - `UI/WanderingHud.{hpp,cpp}`：2.39:1 宽银幕遮幅、第 10 节拍（`t = 49..54s`）左下角红条"领航员国际空间站"中英双语标题牌、SnowRunner 双底角仪表集群（油耗/火石完好度/挡位盘/AWD/DIFF/8 轮实时状态）以及世界空间 3D 锚点圆标与中继台航标。

## 2. SCAD 资产与地形契约

- **过程纹理印花**（`assets/scad/lib/gk_texgraph.scad`）：`tex_snow`（自动绑定至 `terrain_snow`）、`tex_frost`、`tex_ice`。
- **零件库**：`assets/scad/lib/kit_wandering.scad`（前缀 `we_`，38 模块，含矿坑塔吊 `we_prop_crane`、超巨型 25 m 斗轮挖掘机 `we_mega_bwe`、红蓝光轨斜坡传送带 `we_bldg_conveyor`、高空云团环 `we_sky_cloud_ring`、12 辐射桁架炽橙环形喷口 `we_mega_nozzle`、80 光针地球弧面 `we_sky_earth_arc`、蓝环暗面地球+太阳 `we_sky_earth_sun` 与 4 环硬表面领航员国际空间站 `we_sky_station_hero`；通过 `ScadCatalog` 0 warning 验证）。
  - **防自碰撞铁律**：`we_veh_transport` 及子件 `we_part_chassis`、`we_part_flint_core`、8×`we_part_wheel` 全部标注 `collision = "none"` 并在 `BeforeSceneRebuild` 排除 raycast，保证 `CreateWheeledVehicle` 零弹飞。
  - **节点命名契约**：`we_part_portal_gate`、`we_part_plume`、`we_part_relay_beacon`、`we_road_ice_bridge`、`we_veh_fuel_tanker`、三层宇宙阶段节点与 `winch = true` 锚点供 `FLevelIndex` 自动绑定。
- **角色 Rig**：`assets/scad/characters/we_suit.scad`（复用了 `kit_char.scad` 标准骨架与步态 + 自发光头灯与呼吸灯）。
- **主场景**：`assets/scad/source/wandering/longtake_surface.scad`（1 km 明亮纯白雪原 `alpine` `gk_terrain` 176×176 格 + 北移至 `y = 1120` 的行星发动机巨构 + 共线三层宇宙栈 `Ground/Nozzle` → `EarthArc` → `DeepSpace/Station`，全部位于默认 `r.camera.farPlane = 10,000 m` Reverse-Z 视锥内；运行期由 `UpdateShotStageVisuals` 按纯函数 `f(shotTime)` 隔离可见性，确保深空零地面穿帮）。
  - **四态地表编码**：`kFlagRoad | kFlagPad` → `PackedRoad`（含纯白雪面压实作业坪）；`we_road_ice_bridge` 物理体或 `Rock (4)` → `BlackIce`（侧向摩擦 `0.22`）；`RockHigh (5)` → `ShallowSnow`；`Snow (6)` → `DeepSnow`（高阻 + `-0.22 m` 车轮下陷）。
- **配置与对位工具**：`assets/configs/nextwandering/gameplay.json`、`tools/nextwandering/align.py`（批量抓取 11 个关键对位时间点净图及叠图对比）。

## 3. 键位速查

| 模式 | 按键 | 功能 |
|---|---|---|
| 全局 | `Tab` | 电影播放 ⇄ 定格步行勘路 / 任意时刻一键无损回归长镜头轨道 |
| 全局 | `H` | 显隐 HUD |
| `Shot` | `Space` / `Left`/`Right` / `1`–`9` | 暂停 / 步进 ±1 s / 跳至第 1–9 节拍 |
| `Shot` | `F9` → `WASD/QE` + `K` | 进入自由调镜相机，按 `K` 将当前机位以 `gk_camera_lookat_key` 追加到 `.scad` |
| `Foot` | `WASD` / `Shift` / `Space` / 右键 / `E` | 防寒服步行勘路 / 急行 / 跳跃 / 视角 / 靠近运载车 12 m 内登车 |
| `Drive` | `WASD` / `Space` / `C` / `E` / `R` | 8×8 驾驶 / 手刹 / 切换看胎轨道与球形方向盘驾驶室视角 / 下车 / 原地扶正 |
| `Drive` | `1`–`5` 或 `Up`/`Down` / `Q` / `X` | 分动箱 `L/A/H/R/N` / `AWD` 全轮驱动 / `DiffLock` 差速锁（严格限 `L/R` 挡） |
| `Drive` | `F` / `V` / `G` | 挂钩并按住绞收（松开即绷紧防溜） / 轮换车身前/后/左/右 4 挂点 / 脱钩 |

## 4. CVar、Agent Queries 与验证命令

- **CVar**：`nw.shotTime`（`>=0` 锁定时间轴）、`nw.letterbox`（2.39:1 宽银幕开关）、`nw.plumeLockToShot`、`nw.infiniteFuel`，另默认启用 `r.camera.farPlane = 10000` 与线性 HDR Bloom (`r.bloom = true`)。
- **Agent Queries**（`game.*`）：`mode`、`shotTime`、`beat`、`paused`、`camKeyCount`、`convoyCount`、`nearTransporter`、`gearMode`、`awd`、`diffLock`、`surface`、`speedKmh`、`fuel`、`winchAttached`、`winchHook`、`winchCandidates`、`flintIntegrity`、`relayDelivered`、`cameraView`、`playerX`、`playerZ`。
- **常用构建与验收**：

```powershell
.\gnb.bat build NextWandering gkNextUnitTests
.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"
.\gnb.bat validate --lint
.\gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json
python tools/nextwandering/align.py --beats 1-11 --frames 35 --ui
.\gnb.bat shot --target NextWandering --frames 120 --ui
```
