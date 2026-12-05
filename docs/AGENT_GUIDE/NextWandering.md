# NextWandering — 极地长镜头交互复刻 × SnowRunner 8×8 越野指南

`NextWandering` 是基于 `gkNextEngine` 纯原生 C++ 与 SCAD 工作流打造的极地科幻交互式 Demo：将 54 秒"暴雪露天矿场 8×8 运矿重卡车队 → 堆取料机与塔吊 → 巨型斗轮挖掘机与履带拱门 → 红光斜坡传送带与北侧工业区 → 行星发动机基座巨构城、贴装甲塔身穿云 → 12 辐炽橙喷口与主光柱白屏 → 地球顶冠云海与成片发动机光针 → 整颗地球转入背阳面、太阳从边缘升起、星海银河 → 穿过四环领航员国际空间站并定格"一镜到底实时光追长镜头（逐秒对照参考片排布），与 ***SnowRunner* 风格 8×8 重型极地卡车越野（分动箱 `L/A/H/R` + `AWD` + `DiffLock` 互锁 + 多挂点物理绞盘 + 四态冰雪路况 + 火石转运）** 融为一体，并支持任意时刻 `Tab` 定格下车探索与一键无损回轨。

相关设计文档：[NextWandering 设计与 MVP](../projects/nextwandering/nextwandering-mvp-design.md)。

## 1. 架构与目录

- **纯原生 C++ 子应用**：`src/Application/Game/NextWandering/`（`gk_add_application` 链接 `ScadLoader` 与 `NextGameplay`，不依赖任何 C# / `.NET` 运行时）。
  - `NextWanderingGameInstance.{hpp,cpp}`：主状态机（`Shot` / `FreeCam` / `Foot` / `Drive`）、CVar 注册、`RegisterAgentQueries` 与输入分发。
  - `Shot/`：`FShotClock`（`shotTime` 与 `decorTime` 双时钟分离，定格时尾焰持续脉动）、`FCameraRail`（路径形状与节奏分离求解：向心 Catmull-Rom 定形状，弧长对时间做 PCHIP 单调插值定节奏，速度 C1 连续、中途 key 不刹车；朝向用按时间加权角速度的四元数 Bezier）、`FCameraHandoff`（模式间平滑飞镜）、`FFreeCam`（`F9` 自由调镜 + `K` 追加关键帧至 `.scad`）。
  - `Level/`：`FLevelIndex`（扫描 `camkey_*`、`we_veh_transport`、`we_part_portal_gate`、`we_part_plume`、`we_road_ice_bridge` 物理体、`we_bldg_relay_pad`、`we_veh_fuel_tanker`、宇宙阶段节点 `we_sky_cloud_ring`/`we_mega_nozzle`/`we_sky_earth_arc`/`we_sky_earth_limb`/`we_sky_sun`/`we_sky_stars`/`we_sky_station_hero`、地面层可见性隔离集合 `GroundStageNodes` 与全部 `winch = true` 锚点）、`FLiveScadWatcher`（0.25 s 轮询源码改动并经 `FindSceneSourceCheck` 预检后热重建）。
  - `World/`：`FAtmosphere`（`ApplyForShot` 按 `Shot/ShotStages.hpp` 的阶段时间做暴雪白屏、工业区浓雾、穿云白屏、等离子白屏、地球侧光、入夜与空间站补光的平滑过渡）、`FEnginePlume`、`FConvoySystem`（按载具编排朝向 `baseRot * +X` 驱动车队/闸门/8 轮与 `RestoreTransporter` 无损复原）、`FSurfaceQuery`（四态极地路况逐轮分类）、`FFlintMission`（火石抗震完好度、东线油罐车补油区、3 号中继台交付与灯塔点亮）。
  - `Player/`：`FSuitPlayer`（`BeforeSceneRebuild` 注入 `we_suit.scad` 防寒服 Rig + `NextCharacterController` 步行勘路 + 1 km 边界提示）。
  - `Vehicle/`：`FTransporterVehicle`（16.5 t 8×8 双前桥阿克曼转向、8 轮空间最近邻映射、分动箱 `R/N/L/A/H` 与 `DiffLock` 互锁、深雪 `-0.22 m` 车轮视觉下陷与雪阻）、`FVehicleCamera`（SnowRunner 低角度看胎视角 + `C` 键通透驾驶室球形方向盘视角）、`FWinchSystem`（4 车身挂点、射程锚点评分、`AddForceAtPosition` 受控偏心拉拔 `<= 1.4*m*g` + 绷紧防溜索 + 3D 拉伸钢缆渲染）。
  - `UI/WanderingHud.{hpp,cpp}`：2.39:1 宽银幕遮幅、第 10 节拍（`t = 49..54s`）左下角红条"领航员国际空间站"中英双语标题牌、SnowRunner 双底角仪表集群（油耗/火石完好度/挡位盘/AWD/DIFF/8 轮实时状态）以及世界空间 3D 锚点圆标与中继台航标。

## 2. SCAD 资产与地形契约

- **过程纹理印花**（`assets/scad/lib/gk_texgraph.scad`）：`tex_snow`（自动绑定至 `terrain_snow`）、`tex_frost`、`tex_ice`。
- **零件库**：`assets/scad/lib/kit_wandering.scad`（前缀 `we_`，54 个模块，含矿坑塔吊 `we_prop_crane`、超巨型 25 m 斗轮挖掘机 `we_mega_bwe`、红蓝光轨斜坡传送带 `we_bldg_conveyor`、高空云团环 `we_sky_cloud_ring`、12 辐射桁架炽橙环形喷口 `we_mega_nozzle`、发动机基座巨构城 `we_mega_engine_city`、地球 `we_sky_earth_arc`（底球 + 主光柱 + 按 tile 分块的 300 道光针 / 900 个光点 / 860 团积云）、地球边缘大气光环 `we_sky_earth_limb`、太阳 `we_sky_sun`、星海与银河 `we_sky_stars`、4 环领航员国际空间站 `we_sky_station_hero`，以及矿场的 `we_veh_ore_hauler`、`we_prop_stacker`、`we_bldg_belt_gallery`、`we_bldg_dome_habitat`、`we_bldg_plant` 等；通过 `ScadCatalog` 0 warning 验证，改了 kit 要 `gnb build ScadCatalog` 后 `gnb scad catalog` 重新生成 `catalog.json`）。
  - **防自碰撞铁律**：`we_veh_transport` 及子件 `we_part_chassis`、`we_part_flint_core`、8×`we_part_wheel` 全部标注 `collision = "none"` 并在 `BeforeSceneRebuild` 排除 raycast，保证 `CreateWheeledVehicle` 零弹飞。
  - **节点命名契约**：`we_part_portal_gate`、`we_part_plume`、`we_part_relay_beacon`、`we_road_ice_bridge`、`we_veh_fuel_tanker`、三层宇宙阶段节点与 `winch = true` 锚点供 `FLevelIndex` 自动绑定。
- **角色 Rig**：`assets/scad/characters/we_suit.scad`（复用了 `kit_char.scad` 标准骨架与步态 + 自发光头灯与呼吸灯）。
- **主场景**：`assets/scad/source/wandering/longtake_surface.scad`（1 km 露天矿场 `gk_terrain` + `y = 1120` 的行星发动机与基座巨构城 + 沿拉远轴 `PULL_DIR` 共线排布的地球（`EARTH_R = 4600`，顶冠正对主光柱）、太阳、星壳与空间站（离地心 144 km）。游戏把 `r.camera.farPlane` 默认设为 `2,000,000 m`；运行期由 `UpdateShotStageVisuals` 按纯函数 `f(shotTime)` 切换各层可见性，地面层在等离子白屏中换成地球层，深空不会穿帮）。
  - **四态地表编码**：`kFlagRoad | kFlagPad` → `PackedRoad`（含纯白雪面压实作业坪）；`we_road_ice_bridge` 物理体或 `Rock (4)` → `BlackIce`（侧向摩擦 `0.22`）；`RockHigh (5)` → `ShallowSnow`；`Snow (6)` → `DeepSnow`（高阻 + `-0.22 m` 车轮下陷）。
- **配置与对位工具**：`assets/configs/nextwandering/gameplay.json`（`beatTimes` 10 个节拍、`fogRadiance`）、`tools/nextwandering/align.py`（按节拍或任意时间点抓图，与参考帧拼成"参考 | 实机 | 50% 叠图"对比图）。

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

- **CVar**：`nw.shotTime`（`>=0` 锁定时间轴）、`nw.letterbox`（2.39:1 宽银幕开关）、`nw.plumeLockToShot`、`nw.infiniteFuel`，另默认启用 `r.camera.farPlane = 2000000` 与线性 HDR Bloom (`r.bloom = true`)。
- **动态模糊**：播放长镜头时默认开启 `r.motionBlur`，`r.motionBlur.shutterMs` 默认 40 ms，空间站收尾从 49.8 秒起平滑收至 26 ms。`r.motionBlur.maxPixels` 默认将拖影全长限制在 1080p 下 96 px，并按输出高度缩放。暂停、锁定时间轴与切换首帧会跳过运动模糊。
- **Agent Queries**（`game.*`）：`mode`、`shotTime`、`beat`、`paused`、`camKeyCount`、`convoyCount`、`nearTransporter`、`gearMode`、`awd`、`diffLock`、`surface`、`speedKmh`、`fuel`、`winchAttached`、`winchHook`、`winchCandidates`、`flintIntegrity`、`relayDelivered`、`cameraView`、`playerX`、`playerZ`，以及当前相机世界坐标 `camX`、`camY`、`camZ`（对位时确认机位）。
- **常用构建与验收**：

```powershell
.\gnb.bat build NextWandering gkNextUnitTests
.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"
.\gnb.bat validate --lint
.\gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json
$env:PYTHONUTF8=1; python tools/nextwandering/align.py --beats 1-10 --frames 40 --ui
$env:PYTHONUTF8=1; python tools/nextwandering/align.py --times "21.25,34.25,43.25" --frames 40 --ui
.\gnb.bat shot --target NextWandering --frames 120 --ui
```

对位参考帧放在 gitignored 的 `external/nextwandering_ref/`（`beat_<n>.jpg` 或 `t_<镜头秒，两位小数>.jpg`），
镜头时间 = 参考视频时间 − 2.75 s。参考片和抽帧都不能进仓库或 pak。对比图输出到 `out/nextwandering/align/`。

## 5. 长镜头时间轴与踩过的坑

- **阶段时间集中在 `Shot/ShotStages.hpp`**：地面喷流隐藏、工业区浓雾、穿云白屏、等离子白屏、`kEarthSwap`
  （30.15 s，白屏中把地面/喷口层换成地球层）、入夜、太阳 / 星空 / 地球边缘光环 / 空间站出现、空间站两段补光。
  `FAtmosphere` 和 `UpdateShotStageVisuals` 都只读这里，改节奏时一起对照参考帧调整。
- **地面段是"后退拉高"**：0–25 s 镜头面朝来路（朝南，compass ≈ 180–220）往北倒飞拉高，只有 0–3.5 s 迎着
  向西（−X）行驶的车队。key 带 `roll`：3.5–16 s 为正（下坑最深处约 +10°），越过坑口后回落，贴南支撑臂上升时略负。
  改 key 时保持"朝南、往北退"，否则就成了往前推。16.0–24.8 s 的 key 按匀加速（起速 26 m/s）重排过时间，
  所以这一段 key 的 `t` 不是整齐的小数。
- **镜头下方必须有东西**：速度感来自不断后退的近景细节——料场碎石 `YARD_BED`、全场碎石 `YARD_GRAVEL`、车辙
  `nw_tracks`、桅塔林 `YARD_PYLONS`、坑底与台阶碎石 `PIT_FLOOR_ROCKS` / `PIT_BENCH_ROCKS`。点表都避开车道、矿卡、
  桅塔、堆取料机、栈桥和传送带落脚；`nw_rubble_field` / `nw_tracks` 是 `collision = "none"` 的纯装饰，每次调用
  一个 Model，点表切成每段 ≤ 2400 块。
- **镜头穿行要留净空**：14–16 s 镜头在 x = 19 倒退穿过斗轮机 A（`(22, 8)`，履带拱门沿 +Y）的拱门；16–18.6 s 在
  x ≈ 13–15 处贴北坑壁爬升，夹在 x = −6 与 x = 32 两条斜坡传送带之间。挪动这些结构前先核对净空，镜头穿进模型
  会出黑帧。
- **镜头调色**：地面段天光 ×0.68、太阳 ×0.92（参考片雪面偏灰蓝）；10–19 s 坑里把天光补回 ×1.0，因为 28° 的太阳
  让东坑沿把坑底大半压在阴影里。穿云白屏是灰蓝雾而不是纯白，紧挨镜头的装甲壁仍留剪影。
- **喷口是一口深井**：井沿高出炉膛约 155 m，26.3–29 s 以约 37° 俯角环绕。环抱井口的云海和喷口主体合成一个
  Model（约 61k 三角），加云团时注意 65535 上限，超限会在加载日志里告警。
- **镜头 key 只在两端缓入缓出**：中间 key 一律 `linear`，`FCameraRail` 保证速度连续。PCHIP 在急刹段会让相机
  落后于下一个 key（43.3 s 前约 200 m），需要某个时刻在某处时，把 key 放得更深一些，再用 `camX/Y/Z` 查询核对。
- **运行时读的是构建副本**：游戏读 `out/build/windows/assets/` 下的拷贝。改了 `.scad` 后要重新构建
  `NextWandering`（会同步资产），否则截图还是旧场景。
- **半精度顶点**：局部坐标不能超过 65504，细节要靠近节点原点。星壳在 module 内按 52.5 km 建再 ×8，
  地球上的云和光针按 tile 分块。详见 [SCAD 加载器：大尺度场景与顶点精度](SCADLoader.md#大尺度场景与顶点精度)。
- **发光体不受光照**：带 emission 的材质是纯发光体。云、地表这类要被太阳照亮的面不能加 emission。
- **雾色是辐亮度**：雾的内散射颜色 = `FogColor × fogRadiance`（`gameplay.json`），白屏和浓雾都按这个量级给颜色。
- **太空光照方向必须指向太阳节点**：天空会在光照方向画一个解析太阳圆盘，光照方向和 `we_sky_sun` 不一致就会出现
  第二个太阳。深空阶段每帧用"相机 → 太阳节点"作为光照方向。
- **地球边缘光环跟随相机**：`we_sky_earth_limb` 是一个平面光环，镜头靠近时会被地球挡住。游戏每帧把它移到相机看到的
  切点圆上并按 `sqrt(1 - (R/d)^2)` 缩放（`R` 读自 module 参数）。
