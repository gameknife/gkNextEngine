# NextWandering — 极地长镜头交互复刻 × SnowRunner 8×8 越野指南

## 原创北区样板 NW-08

`NextWanderingNorth` 是独立目标，启动即为单趟驾驶。W 前进，S 刹车，A / D 转向。出发时按住 W 有轻微方向修正，第一次手动转向后解除。M 或 Esc 查看地面调度台。风标站停稳按 T，Enter 交班，再按 Enter 看约 10 秒回放。样板没有按站续玩、步行或演示选图。关闭重开可重新运输。

```powershell
python tools/nextwandering/ui_glyphs.py
.\gnb.bat build NextWanderingNorth
.\gnb.bat run NextWanderingNorth
```

[样板依赖、验收与制作估算](../projects/nextwandering/nextwandering-north-assets.md)包含实际驾驶脚本和资产追踪。下文按原版目标说明。

## 原版演示

`NextWandering` 是基于 `gkNextEngine` 纯原生 C++ 与 SCAD 工作流打造的极地科幻交互式 Demo：将 54 秒"暴雪露天矿场 8×8 运矿重卡车队 → 堆取料机与塔吊 → 巨型斗轮挖掘机与履带拱门 → 红光斜坡传送带与北侧工业区 → 行星发动机基座巨构城、贴装甲塔身穿云 → 12 辐炽橙喷口与主光柱白屏 → 地球顶冠云海与成片发动机光针 → 整颗地球转入背阳面、太阳从边缘升起、星海银河 → 穿过四环领航员国际空间站并定格"一镜到底实时光追长镜头（逐秒对照参考片排布），与 ***SnowRunner* 风格 8×8 重型极地卡车越野（分动箱 `L/A/H/R` + `AWD` + `DiffLock` 互锁 + 多挂点物理绞盘 + 七类极地路况）与火石保障区 N-017 的合同运输地图** 融为一体。玩法关卡和长镜头是两份场景：班次只加载关卡（北线 `n017_level.scad`、南线 `s1_level.scad`），只有在首页 `影像` 页浏览长镜头时才加载叠了宇宙层和镜头摆设的长镜头场景；游戏和长镜头之间不能互相切换。

相关设计文档：[NextWandering 设计与 MVP](../projects/nextwandering/nextwandering-mvp-design.md)、
[货运任务地图（SnowRunner 式合同运输）](../projects/nextwandering/nextwandering-haul-design.md)、
[UI 重设计（视觉语言、组件与管理主界面）](../projects/nextwandering/nextwandering-ui-design.md)、
[电影质感画面升级设计（零场景资产修改）](../projects/nextwandering/nextwandering-cinematic-upgrade-design.md)（已实施）、
[北区故事线（剧情、电台、开场片、手提件送货上门）](../projects/nextwandering/nextwandering-north-story.md)。

**西线复通试驾**　在无场景参数的首页按 Enter。新档从 SC-04 侦察车起步，有存档时继续上次工区。
北区远征按 `contracts.json` 的 `expedition.required` 完成六项主线。启用 `nw.classicFleet` 的经典车队仍按 `shift.required` 完成三单。

东谷入口和抢修点附近的风积雪由 `tools/nextwandering/n017_map.py` 的 `EAST_DRIFTS` 生成。东线先按 1 用低速挡，有需要时按 Q 恢复全驱、按 X 锁差速，回到硬路按 2 恢复自动挡。主动装载抛锚车点火芯会暂时追踪中继台，交付、退货或损毁后恢复原任务，手动切换追踪会取消恢复。

第一段钢梁交付后保留北侧桁架，第二段合龙和观测站复电使用可按 Space 跳过的镜头。存档只保存交付结果，读档直接恢复对应阶段。用 `nextwandering-fleet` 验证六项合同、实际雪段驾驶、点火芯绕行、两趟架桥、复电和交班。该脚本在部分站点间传送，用 `game.deliveryFilm`（bridge / ridge / off）和 `game.deliveryTime` 检查演出。

`game.requiredDone`、`game.shiftComplete` 独立于全区进度。正式班次自动保存。数字 1、2 和显式指定场景的演示独立运行，不读写班次进度。
北区关键路线在 `World/HaulWorld.cpp` 的 `GuideRoad` 里，按 `n017_map.py` 和 `n017_layout.scad` 的东、北坐标选取弯道和具名路口。改路后同步核对这些点。驾驶时只显示前方约 175 m 内的一个地标，偏离建议线超过 65 m 时保留自由驾驶和终点指引。`game.routeHint` 返回左上角实时提示，合同站点仍查 `game.nextStop`。

**开发控制台**　按 Esc 下方的反引号键（无需 Shift）打开，输入命令后按 Enter 执行并自动关闭，Esc 取消。驾驶时可用 `nw.debugWarp relay3` 传送到中继台，停稳后按 T 交付。传送只改变位置，不会补齐货物或完成合同。控制台打开期间隐藏前景 HUD。回归已合并进 `nextwandering-console`，`game.consoleOpen` 用于查询开关状态。

**交班回看**　主线完成后停车或步行按 Enter。再次按 Enter 播放 10 秒，Space 跳过，结果卡上按 Esc 返回。全图按 N 选择区域后也可按 Enter。机位取自 `bridge_w` 和 `ridge_obs`，改站点或桥长后检查桥面中心偏移和塔顶留白。`ShiftFeedback.cpp` 负责冻结和恢复物理及相机，`Shot/ShiftReview.hpp` 只计算镜头。回归已合并进 `nextwandering-fleet` 末尾，查询 `game.review`（ground / report / flight）、`game.reviewTime` 和 `game.hopperVisible`。

**北区故事**　北区合同串成一条故事线，文本全部在 `contracts.json`（合同的 `chapter` / `story` / `radio`、货物的 `desc`、`story` 开场与交班台词、`expedition` 远征班次内容），改剧情不用改代码。第一次追踪合同时自动展开委托卡（`L` 开关）并播开场电台，完成时播收尾电台。新开远征班次先播约一分钟的开场片，`Space` 按两次跳过，`nw.prologue` 控制（验证运行默认关）。旧城七号口、钟楼西门、西脊气闸门是步行门口：车停附近，下车按 `T` 从车上抱起手提件，走进门口的圈再按 `T` 放下。代码在 `NextWanderingStory.cpp` 和 `UI/StoryHud.cpp`，用 `nextwandering-story` 验证，见[故事线设计](../projects/nextwandering/nextwandering-north-story.md)。

**对白配音**　每句台词带 `id` / `speaker` / `emotion`（可选 `direction` / `channel` / `say`），人物画像与音色描述在 `characters.json`。`tools/voiceover/vo.py`：Gemini Voice design 给每个人物定音色并读一段参考音频（`vo_refs/`），本地 IndexTTS2（或 CosyVoice）按参考音频和情绪渲染每一句，后期加对讲机声道、统一响度，输出 `assets/sounds/nextwandering/vo/<id>.wav`。改台词后先跑 `vo.py check`；游戏内播放尚未接入。见[对白配音流程](../projects/nextwandering/nextwandering-voiceover.md)。

**驾驶声音**　`Vehicle/DriveMix.hpp` 按转速、实际油门和载重混合 idle、pull、high，按每个接地轮的材质、车速和滑移混合 road、ice、snow、deep 以及 skid_road、skid_ice、skid_snow。冰雪边界可以同时听到多种地表，离地轮无贡献。收绳播放 reel，交货单独播放 received。`ShiftFeedback.cpp` 通过 `NextAudio::UpdateLoop` 平滑调节增益和音高，各轨按自身长度循环。用 `nw.driveAudio=false` 关闭，`game.playingCues` 可查播放状态。

**本机试听**　启动后首次驾驶时按文件名优先查找运行根目录下的 `local/nextwandering/<轨名>.wav`（仅循环轨）。试听文件不纳入版本管理或发行清单。移出本地目录并重启即恢复 `assets/sounds/nextwandering/` 的原创样音，可用 Python 和 NumPy 运行 `python tools/nextwandering/drive_audio.py` 重新合成。制作发行包时使用无本地覆盖的运行目录。

**氛围与配乐**　驾驶和步行时，6 条环境床（开阔风、强风、高处呼啸、工业站、冰面、车库）和 6 组点缀音按地形高度、离站点远近、脚下冰面混合。配乐大部分时间安静：开班先留 25–45 秒风声，平静曲之间静 80–170 秒，车被困时让位。完成合同、北区故事节点、班次结束和开场片各有短乐句或情绪曲，对白播放时配乐压低。规则全部在 `soundscape.json`，代码在 `World/Soundscape.hpp`（导演，可单测）和 `ShiftSoundscape.cpp`（上下文与驱动量）。试听配乐与环境声来自本机 SnowRunner 导出，用 `python tools/nextwandering/soundscape.py import --source <导出目录>` 导入运行根目录的 `local/nextwandering/soundscape/`，不纳入版本管理或发行清单；没有试听文件时只有两条原创风声（`soundscape.py synth`），NextWanderingNorth 也只用原创声音。用 `nextwandering-soundscape` 验证。见[氛围声与配乐](../projects/nextwandering/nextwandering-soundscape.md)。

数字 1、2 和显式场景参数仍进入原演示。正式班次验收见 `nextwandering-fleet`，货源防串单由 `Test_NextWandering.cpp` 单测覆盖。
详见[独立游戏设计](../projects/nextwandering/nextwandering-indie-design.md)。

## 后斗换装与分批交付

正式班次默认每车 2 格带框斗。北区在 3 号升降井地表站，南区在 S-1 调度站，空车停稳按 K。1 选带框斗，2 选平板斗，Enter 免费安装并保存，Esc 取消。T 交货或装一件，U 在原装货站退回本站货物。B 救援保留后斗与已交数量。数字键演示和北区样板沿用各自原规则。

- 带框斗可装整斗散料。平板只装实物，当前用载荷系数减少 0.10 模拟减重，影响阻力和油耗。相同冲击下易损货损伤乘 1.25。单段梁的货重仍为原整车参考载荷的一半。
- 西桥每段钢梁占两格。首交后合同显示 1/2，断桥保持，按北向路线回仓。若第二段已在别车上，用 M 接管。第二段交完再通车。旧档整斗散料直接换算，超过两格的实物保留在旧斗里，交完或退空后回到两格。
- 本地验收可在启动进程时设置环境变量 `NW_TRIAL=1`，使用独立的 `trial` 存档目录。正常启动继续读取 `work`。测试脚本仍走隔离路径。北区可用 `nw.debugWarp` 依次前往 `relay3`、`warehouse`、`bridge_w`、`warehouse`、`bridge_w`、`garage`，每站停稳操作。
- 后斗换装与围板显隐由 [三维车库脚本](../../assets/agentscripts/nextwandering-garage.agentscript.json) 和单测 `Test_NextWandering.cpp` 覆盖，两趟修桥由 [北区远征车队](../../assets/agentscripts/nextwandering-fleet.agentscript.json) 覆盖。可查询 `game.flatbed`、`game.frameVisible`、`game.workshop`、`game.bayCapacity`。

## 引擎与轮胎

空车在北区地表站或南区调度站停稳按 **K**。按 **3** 在原厂与重载低转引擎之间切换，按 **4** 循环选择公路、深雪或冰钉胎。1、2 仍选后斗。Enter 一次安装全部预选项，Esc 放弃。驾驶仪表和地图车辆详情显示已安装配置。旧档默认原厂引擎与公路胎，后斗和货物按旧档保留。

| 轮胎 | 压实路 | 深雪 | 黑冰 | 主要取舍 |
| --- | --- | --- | --- | --- |
| 公路 | 100% | 100% | 100% | 保留原有抓地，硬路滚阻最低 |
| 深雪 | 86% | 155% | 82% | 加宽胎肩，深雪沉陷与阻力乘 0.56 |
| 冰钉 | 92% | 78% | 215% | 冰上制动和横向抓地更强，深雪沉陷和阻力更大 |

百分比表示同一地表相对于公路胎的纵向和横向摩擦系数。实际轮胎按各自接地点取样。重载引擎低转扭矩增加 32%，高转衰减更早，额外油耗随油门和载荷上升，最高增加 40%。参数见 [TruckSetup.hpp](../../src/Application/Game/NextWandering/Vehicle/TruckSetup.hpp) 和 [车辆物理](../../src/Application/Game/NextWandering/Vehicle/TransporterVehicle.cpp)。

[改装对照脚本](../../assets/agentscripts/nextwandering-truck-setup.agentscript.json)使用满斗散料和全轮驱动，按相同路线单独换一个部件。控制台用 `nw.debugWarp @222,-403,0` 到北区深雪，`nw.debugWarp @-628,-564,0` 到北区冰面，`nw.debugWarp @1330,3880,4` 到南区坡道。自动测试日志搜索 `[NW drive]` 查看距离、秒数、耗油与首尾速度。脚本还核对 `game.heavyEngine`、`game.tires`、`game.tireMeshes`，跨进程恢复用 `python tools/nextwandering/verify_save.py`。

下表是 2026-12-13 同一次脚本运行的读数。站点和起点靠调试传送衔接，测试段由脚本实际驾驶，每次只换一个部件。数值供调校对照，人工验收仍需检查行驶手感与整条路线。

| 路段 | 原厂引擎、公路胎 | 单项改装 |
| --- | --- | --- |
| 北区深雪，自动挡起步约 20 m | 5.55 s，2.95 L | 深雪胎 4.35 s，1.79 L |
| 北区冰湖，低挡锁差速，19.89 km/h 制动到低于 1 km/h | 5.21 m | 冰钉胎 2.60 m |
| 南区出渣坡，低挡锁差速，松手刹起步约 40 m | 9.21 s，3.07 L | 重载低转 8.67 s，3.49 L |

## 三维车库与车队

关卡内按 **Esc → K** 直接进入室内车库，也可在北区车库或南区调度站卸空摘挂、停稳后直接按 **K**。按 HUD 提示驶入同号纵向车位，停稳并摘挂。以车身中心计，允许左右偏移 3.2 米、前后偏移 4.5 米，车头朝里或朝外均可，斜角不超过约 45°。前场可调车，两侧有半挂停车线。仅经过站点、横停或停在其他车位不会入库。缺席车辆保留空位。菜单可查看空库和在库车，外勤车辆与半挂仅在地图管理。安装还需卸空。退出恢复现场位置、灯光和天气。拖动鼠标或用 **A / D** 环绕，滚轮缩放，**R** 复位。左侧选项支持点击。

| 输入 | 行为 |
| --- | --- |
| 0 | 裸车架，零货位，不能挂接半挂。可随时重新选择货斗或牵引座 |
| 6 / 7 / 8 | 独立装卸琥珀色雾灯组、防撞梁和车顶救援装备架。属于外观配件，随实装和收藏保存 |
| 1 / 2 / 5 | 预览带框斗、平板斗或牵引座。散料只用带框斗 |
| 3 / 4 | 切换引擎或轮胎。面板左数值为实装，右数值为预览，以原厂引擎和公路胎为 100%。油耗一栏越低越省油 |
| P / L | 为本工区当前车辆收藏一套方案，或调用收藏到预览。再次收藏会替换旧方案 |
| Enter / Esc | 安装并保存，或丢弃未安装的预览。显式收藏会保留 |
| Tab | 在改装与车队之间切换。上下键或点击使镜头滑向在库车辆。Tab 改装选中车辆，Enter 接管选中的其他车辆。查看不会移动货物 |

驾驶时 P 或手柄 B 切换驻车挡。驻车时切断动力并保持制动，再按恢复原挡。空格为临时手刹，S 或 LT 制动。左摇杆转向，右摇杆环视，RT 加速，十字键上下升降挡、左右控制全驱和差速锁。A 装卸，Y 上下车，X 换视角或步行跳跃，RB 快挂并收缆。按 Start 进入暂停菜单查看组合键图解。

HUD 和操作说明随最近使用的设备切换。使用支持双马达震动的手柄驾驶时，低频随发动机实时输出功率变化，高频随实际制动力和车速变化。停车、挂 P、进入地图或暂停时停止震动。验证模式只计算强度，不驱动实体手柄。可通过 nextwandering-controller 脚本检查 game.rumbleLow 和 game.rumbleHigh。

DualSense 建议用 USB 直连，并保留系统中的四声道手柄播放设备。无需将它设为默认扬声器。日志出现 `DualSense haptic output` 表示已找到对应端点。驾驶时由 miniaudio 在后两个通道合成发动机转速与负载、制动、左右轮路感和悬架冲击，前两个通道保持静音。蓝牙、缺少四声道端点或多个候选端点时回退到普通震动。SDL 识别出原生 Sony PS5 手柄时独立发送自适应扳机效果，R2 油门与 L2 制动均有渐进阻力，打滑时出现脉冲。自动挡使用 L2 倒车时调换踏板反馈。切换键鼠、驻车、暂停、进入全图或退出驾驶时解除扳机反馈。

M 或 View 打开全图。左右键或 LB/RB 切换列表，上下键或十字键选择条目，Enter/A 确认追踪、换车或设置目标。左摇杆平移，右摇杆旋转，LT/RT 缩放。Y 查看进度，X 切换合同，L3 重新定位，R3 关闭详情卡，B 或 View 返回。

驾驶时按住 Tab，车辆制动，挂点按实际三维位置投影到当前视野，镜头保持原视角。直接从本车黄色挂点拖到其他车辆的蓝色挂点或白色固定锚点，也可依次点击两端。选中本车挂点后只显示该点可达的目标。右键拖动旋转视角，滚轮缩放，松开 Tab 隐藏选点标记。F 仍可快速挂固定锚点，按住 F 收缆，G 脱钩。Z 发起驻车支援和扶正。

- 拖车时仍驾驶当前车。未解锁的救援车只能被拖动，电影背景车辆和已挂半挂的目标车不参与。
- 两辆自有车辆以车头连车尾时默认联动，受困目标默认被动牵引。连接后按住 Tab 再按 V 切换。建议同向排好再连接。前进时转向输入控制前车，即使玩家坐在后车也是如此。后车按前车走过的路线转向，按缆长与相对速度调节油门和制动。倒车时交换领车与跟随车，换向、脱钩或切换模式会清除旧轨迹。两套底盘分别计算载荷、抓地与油耗。
- 下车、换车和脱钩会停放目标车。续玩沿用安全站点规则，不保留缆绳。交互回归脚本为 `assets/agentscripts/nextwandering-tow.agentscript.json`。

存档中车辆上次安全站点为车库时，未入位记录为 `apron: true`，读档在前场恢复。旧档缺省时使用同号工位。独立车库试驾使用 `NW_TRIAL=garage`。

### 翻覆、泥雪车辙与车队救援

- 雪坡先用 **1** 低挡，检查 AWD 灯，未亮再按 **Q**，按 **X** 锁差速。高挡起步、关闭全驱、带载原地空转会挖深松软地面。仪表显示当前轮下最深的车辙百分比。浅陷时及时收油、低挡绕行或倒出。切换车辆不会填平坑，换区或重新读档后地面重置。
- 翻覆或陷深达到 72% 且车速低于 4 km/h 时，可用 **M** 调另一辆已入队的车。与受困车相距 **10–26 米** 停稳，按 **P** 接索，系统自动切回受困车，支援车留在原地作锚点。深车辙建议在车头或车尾方向拉开约 23 米，给受困车留出驶离旧辙的距离。按住 **F** 绞收，**G** 脱钩。翻正或距离过近自动脱索。车队有可用援车时重度受困不能靠 R 免费移位。没有援车时仍可 R 自救，**B** 保留回库选项。
- 快速体验可在独立档控制台输入 `nw.debugWarp @222,-403,0`。满载公路胎重卡关全驱，按 3 挂高挡后按住 W。对照组请在新鲜地面用 1、全驱和差速锁。西脊泥滩用 `nw.debugWarp @-465,155,0`。翻覆演练用 `nw.debugWarp @222,-403,0,96`，最后一项是初始横滚角。换车后用 `nw.debugWarp @222,-422,-90` 布置援车。
- `nextwandering-recovery` 统一覆盖高挡陷车和拖出、低挡通行与泥地识别、倒扣后的双车扶正。调试传送只用于布置现场，车辙、翻滚与救援都走实际物理更新。

### NW-10E 重载试驾

PowerShell 可用 `$env:NW_TRIAL='load'` 选择 `load-trial`，未准备存档时按新档开局。正常启动用 `work`。右下角地表旁显示载荷吨数，挂车上的货物只计在挂车。按 4 后用 W 倒车，按 2 恢复自动挡。I 切挂接俯视，Y 摘挂。折角变红时向前拉直。停稳后 R 尝试就近扶正保货，若空间不足，用 F 绞盘或 B 回库。

回归脚本均放在 `assets/agentscripts/`。逐个运行 `gnb.bat validate --script assets/agentscripts/nextwandering-load-drive.agentscript.json` 等，先等前一次退出。

- `nextwandering-load-drive` 用同一 CN171、原厂引擎、公路胎，在同一路段先满载再空载。查 `runner.log` 的 `[NW drive]` 比较前 20 米、油耗及约 33 km/h 起刹到低于 1 km/h 的位移。制动触发位置随加速变化，日志地表取停止时主导轮面。脚本还检查吊装与 R 扶正保货。
- `nextwandering-semi-relay` 统一覆盖 S05 两梁一盘、原仓位倒回、换车接挂、倒车限速与 R 扶正、部分交付、B 退货及 S04 倒车接挂与支腿收放。`nextwandering-truck-setup` 和 `nextwandering-wheel-tracks` 测轮胎、地表与积雪。
- 站间传送只布置测试现场。转弯手感、窄位修正、真实翻覆和倒车镜性能仍需人工检查。

验证用 [北区车库](../../assets/agentscripts/nextwandering-garage.agentscript.json) 和 [S-1 章节脚本](../../assets/agentscripts/nextwandering-s1-chapters.agentscript.json)（开头含南区车库验证）。运行 `python tools/nextwandering/verify_save.py --garage` 检查跨进程收藏和调用。存档的 `vehicles[车辆 ID].preset` 可缺省，旧档首次进入没有收藏。

## 半挂运输

1. 正式班次空车停稳在车库，按 **K → 5 → Enter** 换牵引座。牵引座自身没有货位。引擎与轮胎仍可单独选配。散装矿和渣土必须用带框斗。
2. 北区综合仓库、南区物资总库各有 **S04** 和 **S05**。按 **M** 看挂车位置、载货和牵引车。靠近目标挂车，按 **I** 切俯视，**4 → W** 倒车，空格停稳。主销水平距离 ≤1.5 米、偏角 ≤18°、高度差 ≤0.65 米时按 **Y** 接挂。再按 **2** 回自动挡，**I** 退出俯视。按 **T** 每次装一件，到站一次卸下本站所需货物。
3. 在平地拉直停稳，**Y** 摘挂。货物留在原挂车，开走车头后，用 **M → 2** 接管另一台装好牵引座的车来接。**R** 轻度扶正保货，重度受困时优先派车支援。**B** 整组救援会退回实物并将挂车送回仓库。只救车头请先摘挂。**Esc → 5 → 6 / 7 → Enter** 单独召回已摘下的短挂或长挂，实物退库。已交进度保留。
4. 独立试玩可先在 PowerShell 设置 `$env:NW_TRIAL='semi'` 再启动游戏，使用 `semi-trial` 目录。新北区班次在控制台输入 `nw.debugWarp relay3`，停稳按 T 交完首班，再用 `nw.debugWarp garage` 改装。`nw.debugWarp S04` 或 `nw.debugWarp S05` 只把未挂接车头放到主销前，需要自行倒车接挂。要快速验货可用 `nw.debugWarp @-300,54,-90` 到西桥。先装两段梁，再给长挂装电缆，西桥交完应剩一格。
5. [北区半挂综合](../../assets/agentscripts/nextwandering-semi-relay.agentscript.json)与[南区分站](../../assets/agentscripts/nextwandering-semi-south.agentscript.json)均用 `gnb validate --script`。跨进程复测用 `python tools/nextwandering/verify_save.py --trailers`，原有直车回归仍用无参数版本。

## 南区两翼接力

NW-10 原基线每车四格，两块环片或复电物资能一次运完。NW-10A 正式班次按下表分批作业。

`NextWandering` 首页 PageDown 直接进入 S-1，PageUp 进入北区，Enter 继续上次班次。旧档按站恢复，保留原来的追踪合同，可用 J 或 M 切换。数字 2 仍进南区演示，演示不启用四单交班。

| 关键合同 | 装货与交付 | 现场变化 |
| --- | --- | --- |
| 第一环井壁环片 | 总库每趟取一块环片，送西井口吊装台两趟 | 门机和信标点亮，总库余两块 |
| 井口复电 | 总库先取两格变压器，再取一格电缆盘，分两趟沿外环送到东井口变电站 | 井沿灯带通电，第一环也完成后可做第二环 |
| 首车出渣 | 东翼装车站装满一斗，爬升约 79 米到排土场 | 渣土卸空，排土场补给开放 |
| 第二环井壁环片 | 西翼总库再送两块环片到吊装台 | 门机连续作业，信标加强 |

四单完成即可交班，支线独立计数。复电后可先做第二环。东翼追踪第二环且下一站是总库时，优先在调度站停车区、总库和吊装台找空车。油量至少 20%，按距总库最近选择。按 M 可查看推荐站点、车号、燃油、装载，Enter 接管。没有合适车辆就自行返程。若所需实货都在别车上，先定位载货车。车辆停在作业圈外不会被当成站内车辆，调度站另含 46 米停车区。

[合同配置](../../assets/configs/nextwandering/contracts_antarctic.json)记录八单和四份关键合同的推荐顺序。[双车脚本](../../assets/agentscripts/nextwandering-shift-south.agentscript.json)检查直达、装卸、接管与回放（单车支线与反序逻辑由 `Test_NextWandering.cpp` 单测覆盖）。脚本以调试传送衔接站点。双车脚本在出渣坡道上用低挡和差速锁满载行驶 160 米，检查能否越过矿道交叉口并保持整斗载货。两条矿车线在坡道前折返，跨翼环道仍有车流。全程驾驶手感和实际往返耗时需人工验收。

## 暂停与救援

- 从首页按 Enter 进入的班次和独立北风线样板都使用地面暂停菜单。地面按 Esc 或游戏失焦时暂停。全图或调度台打开时，Esc 先收图。交班回看沿用原先的跳过与返回。首页数字键进入的演示保留原有 Esc 操作说明和 B 快速救援。
- 暂停后可鼠标点击或按键选择。Enter / Esc 继续，2 看操作，3 切换本次运行的驾驶音效、飘雪和界面，设置页再按 4 进入画质设置并实时预览当前场景，5、6 开关背景音乐和环境音效。可存档班次按 4 选工区，F6 保存并继续。驾驶时按 5 查看救援说明。6 进入退出确认，Enter 退出，原版可按 1 返回首页。退出前提示续玩停车点，无法保存时保留现场，可重试或二次确认停止写档。操作系统强制终止进程不会经过这个确认页。
- 行车中有货按 B 先确认，Enter 退货回库，Esc 取消。空车直接救援。R 轻度扶正保留货物，深陷和翻覆按 Z 发起车队救援。关卡加载失败后可按 Enter 重试，Esc 返回原版首页或退出单趟样板。
- [ShiftPause.cpp](../../src/Application/Game/NextWandering/ShiftPause.cpp) 在进入和离开时清理输入，只恢复自己暂停的物理。暂停期间跳过游戏更新、驾驶循环音效和鼠标镜头。验证命令为 `.\gnb.bat validate --script assets/agentscripts/nextwandering-pause.agentscript.json`。脚本用坡上挂绞盘 5 秒检查物理步数、车位、油量、货舱和恢复输入。仅自动验证注册 `nw.testFocusLost` 和 `nw.testSaveError`，用于模拟失焦和写盘失败。人工仍要验证实际窗口切换。

## 按站存档与验证

- 启动时不传场景。首页 Enter 开始或继续。地面按 PageUp / PageDown 切换工区，两区共用一个本地档，分别保留车队、货物、合同和交班已读状态。演示入口的切图维持原有行为。
- 车辆停稳在站点作业圈内会更新续玩停车点。装卸、退货、货损、换车、救援、追踪变化会触发保存，交班、切区、正常卸载场景时同步提交。F6 手动保存。续玩时保货、保油，按站重新停车，失效站点回车库。未动过的车辆保留初始位置。坡上姿态、速度和绞盘连接不写入存档。
- 桌面正式档在 `NextPlatform::UserPaths::GetUserDataDir("NextWandering")/work`，Windows 默认是 `%APPDATA%\gkNextRenderer\NextWandering\work`。主档 `shift.json`，备份 `shift.bak`。同目录临时文件写后重读校验，再替换主档。版本过新或主备都无法读取时保留原件，进入不保存的试驾。写入失败时先处理磁盘空间或权限，再按 F6 重试。Ctrl+F7 只在失败时进入放弃确认，确认后本次不再写档。
- `ShiftPersistence.cpp` 负责车辆及工区切换，`World/ShiftStore.cpp` 负责文件与合同簿快照。实物以来源、品种、编号对应，货舱按车辆显式 ID 关联。任务以合同、品种、来源、终点定位。只在全部校验成功后替换初装货和任务进度，恢复场景时不派发完成事件。
- `gnb validate` 只用内存档，`nextwandering-save-write` / `nextwandering-save-read` 放在 `assets/agentscripts/fixtures/` 专供 `verify_save.py` 调用（`--all` 自动跳过）。`nextwandering-save-areas` 验证双区切换与恢复。运行 `python tools/nextwandering/verify_save.py` 生成一次性 `NW_TEST_SAVE_SLOT`，串行启动多个进程验证主档、交班前后重启、备份修复和停车点失效。该变量仅对验证进程生效，路径是系统临时目录下的 `NextWandering-validation/<slot>`，日常批量验证请勿设置。
- 查询 `game.saveStatus` 可能返回 `empty / ready / backup / invalid / newer / failed`。`game.resumed` 表示当前工区是否恢复过，`game.resumeSite` 是当前车的续玩站点，`game.pendingResult` 表示三单已完成且尚未打开交班记录。

## 1. 架构与目录

- **纯原生 C++ 子应用**：`src/Application/Game/NextWandering/`（`gk_add_application` 链接 `ScadLoader` 与 `NextGameplay`，不依赖任何 C# / `.NET` 运行时）。
  - `NextWanderingGameInstance.{hpp,cpp}`：主状态机（`Shot` / `FreeCam` / `Foot` / `Drive`）、CVar 注册、`RegisterAgentQueries` 与输入分发；下车留车、换车停车、每车油量与货运按键（`T`/`B`/`J`/`M`）。
  - `Shot/`：`FShotClock`（`shotTime` 与 `decorTime` 双时钟分离，定格时尾焰持续脉动）、`FCameraRail`（路径形状与节奏分离求解：向心 Catmull-Rom 定形状，弧长对时间做 PCHIP 单调插值定节奏，速度 C1 连续、中途 key 不刹车；朝向用按时间加权角速度的四元数 Bezier）、`FCameraShake`（确定性气浪/斗轮机共振/点火冲击波微震，太空 `t >= 30.5 s` 严格归零）、`FCameraHandoff`（模式间平滑飞镜）、`FFreeCam`（`F9` 自由调镜 + `K` 追加关键帧至 `.scad`）、`FOrbitalMap`（`M` 轨道全图：见 §8）。
  - `Level/`：`FLevelIndex`（扫描 `camkey_*`、`we_veh_transport`、`we_part_portal_gate`、`we_part_plume`、`we_road_ice_bridge` 物理体、`we_bldg_relay_pad`、`we_veh_fuel_tanker`、宇宙阶段节点 `we_sky_cloud_ring`/`we_mega_nozzle`/`we_sky_earth_arc`/`we_sky_earth_limb`/`we_sky_sun`/`we_sky_stars`/`we_sky_station_hero`、地面层可见性隔离集合 `GroundStageNodes`、全部 `winch = true` 锚点，以及货运地图的 `nw_site` / `nw_cargo` / `nw_state` / `deck` 节点、`nw_trail_line` 预置车辙与 `nw_bridge_wreck` 冰体）、`FLiveScadWatcher`（0.25 s 轮询源码改动并经 `FindSceneSourceCheck` 预检后热重建）。
  - `World/`：`FAtmosphere`（`ApplyForShot` 按 `Shot/ShotStages.hpp` 的阶段时间做暴雪白屏、工业区浓雾、穿云白屏、等离子白屏、地球侧光、入夜与空间站补光的平滑过渡，同时驱动三段电影 ASC CDL / Split-Toning 调色与分段自动曝光导演曲线）、`FRuntimeLights`（`BeforeSceneRebuild` 预分配固定动态光源槽位：活跃运载车双前照灯/刹车尾灯/火石芯背光、近距照明塔投光、喷口点火脉冲主光，并向大气合成输出 4 路车头解析体积光锥）、`FEnginePlume`、`FSnowfall`（三层世界空间风雪 + 8 轮动态卷雪尾流）、`FConvoySystem`（按载具编排朝向 `baseRot * +X` 驱动车队/闸门/8 轮与 `RestoreTransporter` 无损复原）、`FSurfaceQuery`（七类极地路况逐轮分类）、`FHaulBook`（纯逻辑合同簿：合同前置与状态、各车货舱、装卸 / 退回 / 救援规则、易碎货物抗震，读 `contracts.json`，单测直接覆盖）、`FHaulWorld`（把合同簿绑到场景：判定圈、货物道具随车与交付后摆放、`nw_state` 结构切换并停放其静态碰撞体、加油点、中继台信标、小地图）、`FSceneMotion`（按 SCAD 里声明的 `anim_*` 参数驱动场景里会动的机器：斗轮、塔吊、矿料流、空间站轮盘与沿路线行驶的矿卡，见 §2"会动的部件"）。
  - `Player/`：`FSuitPlayer`（`BeforeSceneRebuild` 注入 `we_suit.scad` 防寒服 Rig；步行 3C 移植自 NextDayz：加速度积分移动、读实测速度的混合空间、倾斜弹簧、头部看向镜头、起跳 / 滞空 / 落地三段、相机臂防穿墙，见 §7；作业边界提示与夹紧，边界是 `gameplay.json` 的 `bounds` 矩形）。
  - `Vehicle/`：`FTransporterVehicle`（16.5 t 8×8 双前桥阿克曼转向、8 轮空间最近邻映射、分动箱 `R/N/L/A/H` 与 `DiffLock` 互锁、深雪 `-0.22 m` 车轮视觉下陷与雪阻）、`FVehicleCamera`（SnowRunner 低角度看胎视角 + `C` 键通透驾驶室球形方向盘视角）、`FWinchSystem`（4 车身挂点、射程锚点评分、`AddForceAtPosition` 受控偏心拉拔 `<= 1.4*m*g` + 绷紧防溜索 + 3D 拉伸钢缆渲染）。
  - `UI/`（视觉语言与布局见 [UI 设计](../projects/nextwandering/nextwandering-ui-design.md)）：`Kit/` 是工业硬科幻 UI kit（`UiTheme` 颜色与字体、`UiDraw` 切角面板 / 键帽 / 仪表、`UiAnim` 动效、`NotificationFeed` 通知与里程碑横幅、`UiGlyphs.inl` 预烘焙字形）；`WanderingHud` 只按模式分发；`CinemaHud` 是长镜头的电影模式（遮幅、时间轴、节拍标题牌、关键帧条）；`GroundHud` 是驾驶 / 步行 HUD（双底角仪表、合同面板、交互提示、追踪目标的世界标记、`Esc` 操作说明、绞盘锚点圆标）；`MapConsole` 是 `M` 轨道全图上的管理主界面（见 §8）。

## 2. SCAD 资产与地形契约

- **过程纹理印花**（`assets/scad/lib/gk_texgraph.scad`）：`tex_snow`（自动绑定至 `terrain_snow`）、`tex_frost`、`tex_ice`。
- **零件库**：`assets/scad/lib/kit_wandering.scad`（前缀 `we_`，121 个模块，含矿坑塔吊 `we_prop_crane`、超巨型 25 m 斗轮挖掘机 `we_mega_bwe`、红蓝光轨斜坡传送带 `we_bldg_conveyor`、高空云团环 `we_sky_cloud_ring`、12 辐射桁架炽橙环形喷口 `we_mega_nozzle`、发动机基座巨构城 `we_mega_engine_city`、地球 `we_sky_earth_arc`（底球 + 主光柱 + 按 tile 分块的 300 道光针 / 900 个光点 / 860 团积云）、地球边缘大气光环 `we_sky_earth_limb`、太阳 `we_sky_sun`、星海与银河 `we_sky_stars`、4 环领航员国际空间站 `we_sky_station_hero`，以及矿场的 `we_veh_ore_hauler`、`we_prop_stacker`、`we_bldg_belt_gallery`、`we_bldg_dome_habitat`、`we_bldg_plant`，
  矿坑的之字形运输坡道 `we_pit_switchback`（坡道几何与行车路线 `we_sb_route` 出自同一组函数）、照明塔 `we_prop_light_tower`、
  钻机 `we_veh_drill_rig`，雪原散布件 `we_prop_container` / `we_prop_hut` / `we_prop_barrels` / `we_prop_snow_fence` /
  `we_prop_drift`、高压线 `we_power_span`，北侧工业带的 `we_bldg_shed` / `we_bldg_tank_cluster` / `we_bldg_cooling_tower` /
  `we_bldg_substation` / `we_bldg_workshop` / `we_prop_wall` / `we_rail_siding`，空间站的环面面板舷窗 `we_sta_ring_face`、
  桁架 `we_sta_truss`、散热板 `we_sta_radiator` 与停靠飞船 `we_sta_docked_ship` 等；通过 `ScadCatalog` 0 warning 验证，改了 kit 要 `gnb build ScadCatalog` 后 `gnb scad catalog` 重新生成 `catalog.json`）。
  - **防自碰撞铁律**：`we_veh_transport` 及子件 `we_part_chassis`、`we_part_flint_core`、8×`we_part_wheel` 全部标注 `collision = "none"` 并在 `BeforeSceneRebuild` 排除 raycast，保证 `CreateWheeledVehicle` 零弹飞。
  - **节点命名契约**：`we_part_portal_gate`、`we_part_plume`、`we_part_relay_beacon`、`we_road_ice_bridge`、`we_veh_fuel_tanker`、三层宇宙阶段节点与 `winch = true` 锚点供 `FLevelIndex` 自动绑定。
- **会动的部件（`anim_*` 契约）**：动画写在 SCAD 的 module 参数里，`FSceneMotion` 按参数求值，不按模块名写死。
  会动的部件必须是自己的 module 调用、不能在 `gk_flatten` 里，局部原点就是转轴或滑动起点；一般再加 `collision = "none"`。
  - `anim_spin`（度/秒，持续旋转）、`anim_swing`（摆幅度数，配 `anim_period` 秒，正弦往复）、`anim_slide`（米/秒，
    沿轴平移，每 `anim_repeat` 米回绕，用来做传送带上的矿料流 `we_part_ore_stream`）；`anim_axis = "x" | "y" | "z"`
    是部件自己的 SCAD 轴（默认 `z`），`anim_phase` 对旋转/摆动是度、对滑动是米。
  - 沿路线行驶：`anim_route = [x, y, z, ...]` 是 SCAD 世界坐标的闭合折线，`anim_speed` 米/秒、`anim_phase` 起点里程（米）、
    `anim_base` 轴距（车头朝向 = 后轴 → 前轴采样），`anim_ground = "terrain"` 贴地形（堆场），否则用折线自带的 z（坑内坡道）。
    车要放在场景根部、原点即可；子节点里带 `anim_roll = 半径` 的随里程滚动（`we_part_hauler_axle`）。
  - 长镜头里每个位姿都是 `f(shotTime)`，拖时间轴和对位截图都是确定的；漫游时从定格时刻接着走，车只在自己前方有
    玩家的车、人或同向的车时减速让行（不让对向车道，否则两车互等永远不动），碰撞体只在漫游时随车移动。
  - 空间站是静止中轴 + 旋转轮盘 `we_sky_station_wheel`。`spin_phase` 选得让 45 s 镜头穿过轮盘平面（中轴局部 r ≈ 46.6、
    方位 −23°）时正好落在两根辐条之间；改转速要同时改相位。中轴上加东西避开镜头飞入扇区（方位 −45°..15°、
    z ≈ −90..215），轮盘上 r = 38..54 的环带只能有辐条。
- **角色 Rig**：`assets/scad/characters/we_suit.scad`，沿用 `rig_humanoid.scad` 的 16 根人体骨骼，另有胸椎、肩架、头盔、背包、三根气管和三个接口，共 26 根骨骼，契约见 §7。
- **北线关卡**：`assets/scad/source/wandering/n017_level.scad`（1.6 km 冰川盆地 `gk_terrain` 加 4.8 km 中景支脊和 12.8 km 远景雪峰，高度场与布局 include `n017_layout.scad` 都由 `tools/nextwandering/n017_map.py` 生成，见 [货运地图设计](../projects/nextwandering/nextwandering-haul-design.md) §2 + `y = 1120` 的行星发动机与基座巨构城；云环和喷口云也留在关卡里，它们是体积云的锚点，开场航拍要看到发动机顶冠）。班次只加载这一份。
- **第一段长镜头（`surface`，54 s）**：`assets/scad/source/wandering/longtake_surface.scad` 只 `include <n017_level.scad>`，再加沿拉远轴 `PULL_DIR` 共线排布的地球（`EARTH_R = 4600`，顶冠正对主光柱）、太阳、星壳与空间站（离地心 144 km）和机位轨道；只有浏览长镜头时才加载。游戏把 `r.camera.farPlane` 默认设为 `2,000,000 m`；运行期由 `UpdateShotStageVisuals` 按纯函数 `f(shotTime)` 切换各层可见性，地面层在等离子白屏中换成地球层，深空不会穿帮）。
  - **七类地表编码**（`FSurfaceQuery::ClassifyTerrain`，按顺序）：`we_road_ice_bridge` / `nw_bridge_wreck` 物理体 → `BlackIce`（侧向摩擦 `0.22`）；水面或 `Bed (7)`（冰封河床）→ `DeepSnow`；`kFlagRoad | kFlagPad` → `PackedRoad`（含雪面压实作业台）；`GrassDark (1)`（深粉雪：河槽、雪垄、雪窝）→ `DeepSnow`（高阻 + `-0.22 m` 车轮下陷）；冰湖、冰舌的 `DryGrass (2)` 对应 `BareIce`，冰碛带 `Sand (3)` 默认对应 `Gravel`，`SampleTerrain` 对距深雪沟约 12 米的松散滩地按 `Mud` 判定，陡坡 `Rock (4)` 对应 `BlackIce`，其余风壳雪和新雪对应 `ShallowSnow`；`deck = true` 结构的物理体 → `PackedRoad`。地表由生成器的 paint 决定，不再看局部洼地；外观见 [ScadTerrain](ScadTerrain.md) 的 `polar` 调色板。悬空车轮沿用上次接触的路况、不参与整车路况投票（否则桥面一颠就读到桥下地形）。
- **第二段长镜头（`antarctic`，78 s）**：`assets/scad/source/wandering/longtake_antarctic.scad`（`include <s1_level.scad>`，再加广场上的人群、天线桅、展示用卡车与越野车、地球层和机位轨道）——纪念碑广场人群 →
  雪原与车队 → 山顶 03 号雷达站 → 竖井台地与挖掘机 → 垂直俯视井壁城市 → 拉升穿云 → 1:1000 地球的日出、极光与
  夜面 → 南极发动机阵列按同心环点火 → 地球远去。kit 是 `kit_wandering_antarctic.scad`（`wa_` 前缀），地形与布局
  由 `tools/nextwandering/antarctic_map.py` 生成，阶段时间在 `Shot/AntarcticStages.hpp`，逐阶段导演在
  `Shot/AntarcticTake.cpp` 与 `NextWanderingTakes.cpp`。镜头表在 `gameplay.json` 的 `takes`；`--scene` 指向某段的
  长镜头文件即播放那段，指向关卡文件（`n017_level.scad` / `s1_level.scad`）即直接开那段的新班次。对位用 `python3 tools/nextwandering/align.py --take antarctic --times ...`，设计、尺度和
  已知差距见 [第二段长镜头设计](../projects/nextwandering/nextwandering-longtake2-design.md)。
  南线关卡 `s1_level.scad` 是一张货运地图：S-1 竖井南工区（9 个站点、8 份合同，合同在 `contracts_antarctic.json`，
  站点与服务道路由 `antarctic_map.py` 的 `HAUL_SITES` / `HAUL_ROADS` 压平铺路，建筑在场景第 4.7 节），见
  [南极货运地图设计](../projects/nextwandering/nextwandering-antarctic-haul-design.md)。
  **地形块一块一个 module 调用**：同一 module 里的内建几何会合并成一个模型，超过 10 × 65535 个三角形就会丢光栅
  三角形、弄坏光追（地面道具全黑或设备丢失）。
- **货运地图节点契约**（模块在 `kit_wandering_haul.scad`，两段的场景都 `use` 它；`FLevelIndex` / `FHaulWorld` 按名字和 metadata 绑定）：
  - `nw_site(id, kind, r)`：站点判定圈，地上画发光圈桩和站牌，玩家看到的圈就是判定圈；`id` 对应 `contracts.json` 的 `sites`。
  - `nw_cargo(type, home, idx)`：一件非散装货物的道具。开局在 `home` 仓库，装车后跟车，交付后摆在交付点。散装火石没有道具，显示为料斗里的 `we_part_ore_load`。
  - `nw_state(contract, when = "pending" | "half" | "done")`（`half`：两段货交了第一段）：随合同状态切换的结构（断桥 / 新桥、倒塔 / 立塔、供暖塔、观测站灯、加油岛）。不该存在的一侧整棵子树隐藏，静态碰撞体移到地下 400 m。西脊观测站的油岛常驻，交付只切换无碰撞的灯光与加油资格，避免在停车位置生成实体。
  - `deck = true` 元数据：结构表面按压实路面算（新钢桥）。
  - `nw_winch_post` 与 `winch = true`：绞盘锚点，取节点包围盒中心，所以大件残骸不要标 `winch`。荒野散布的漂砾（`we_prop_boulder`）也是锚点。
  - `we_veh_transport(..., fleet = false)`：只演电影、不进漫游车队的运载车（第二段广场的 3 台只在 `longtake_antarctic.scad` 里，S-1 抛锚车在关卡里）：不能上车，不在车队列表、不占舷号。
  - `nw_prop(kind, seed, site)`：生成器 `SITE_PROPS` 摆的地点建筑与摆件（旧城楼块、钟楼、营地、钻机、观测站、中继塔、抛锚车、油罐车…），带 `site` 的会跟着该地点合同的 `nw_state` 切换（钻机开钻、塔亮灯）。
  - `nw_trail(path, gauge = 3.1, wheel = 0.62, age = 0.35, firm = true)`：前车留下的旧车辙，没有几何。`path` 是场景平面上的
    `[[x, y], ...]` 折点，加载时按 Catmull-Rom 平滑、每 0.45 m 重采样，按轮距铺两条轮印和两侧雪垄（随所经地表：深雪高墙、浅雪矮垄、
    泥地泥边，压实路和冰面只留印）。`age` 越大轮印越淡、雪垄越低越宽。`firm` 时辙内的深雪按浅雪行驶（`FTrailLanes`），
    车辙因此既是提示也是一条真能走的路；玩家沿辙开会复用旧辙，不再堆新雪垄。用在希望玩家越野穿过的雪地：
    东谷雪槽里那条从东线路口翻过雪坎通向抛锚车的辙就是示例（`nextwandering-wheel-tracks` 验证）。折点放在坡度合理处，
    `gnb validate` 里用 `game.groundY` 沿线采样能看出能不能开。
- **每段镜头自己的货运地图**：`gameplay.json` 根上的 `level` 是北线关卡，每个 take 的 `level` 是那段的关卡（班次加载它），`scene` 是那段的长镜头（`影像` 页加载它）；每个 take 还写 `contracts`（合同文件）、
  `map`（全图范围 `min` / `max`，以及井 / 坑：`pitCenter`、`pitRadius`、`pitBelowY`，小地图把这里画成坑谷、全图地面均高不算它）和
  `bounds.floorY`（车或人掉到这个高度以下就吊回最近的车库；可选 `bounds.pit` 的 `center` / `radius` / `floorY` 只在井口半径内用更高的判定线）。合同文件的 `area` 给出地图名（`code` / `label` / `caption` / `title` /
  `systemsLabel` / `finale`），全图卡片和 HUD 都读它。
- **车库**：合同文件的 `garage` 是主车库（车库车位、改装 `K`、默认停车站），可选 `garages` 列出全部救援车库；`B` 救援与坠落吊回送最近的那个，`O` 补给每个车库都能用。S-1 的主车库是南麓转运站 `base`，台地调度站 `garage` 是第二车库。
- **路网导航**：合同文件可带 `roads`（生成器写的路网 JSON：路折线、站点、`closures`，桥是带 `until` 的两点路）。带了就由 `World/RoadGraph` 自己找路口、按已完成合同开闸、求最短路，HUD 给出路线、转弯提示和地标；不带的地图用 `HaulWorld.cpp` 里 `GuideRoad` 的手写转弯表。改了 S-1 路网重跑 `tools/nextwandering/antarctic_map.py`。
- **加一份合同不用改代码**：在当前镜头的合同文件（第一段 `contracts.json`，第二段 `contracts_antarctic.json`）里加货物、站点和合同（`requires` 是前置合同，`fuelRequires` 让站点在某合同完成后才开放加油，`beaconContracts` 控制中继台信标加强），再在场景里放对应的 `nw_site` / `nw_cargo` / `nw_state`。
- **配置与对位工具**：`assets/configs/nextwandering/gameplay.json`（`beatTimes` 10 个节拍、`fogRadiance`）、`tools/nextwandering/align.py`（按节拍或任意时间点抓图，与参考帧拼成"参考 | 实机 | 50% 叠图"对比图）。

## 3. 键位速查

用 `gnb run NextWandering` 启动后先是引擎启动画面（任意键跳过），然后是首页：`继续运输` / `开始游戏` 进入班次，
两段长镜头在 `影像` 子页里（N-017 · 穿云、S-1 · 点火），`Esc` 返回。选定后才加载场景。
调试和对位工具可传 `--scene` 或 `--cvar "nw.take surface"` 直达指定地图。界面规则见
[UI 设计 §4.0](../projects/nextwandering/nextwandering-ui-design.md)。

| 模式 | 按键 | 功能 |
|---|---|---|
| 首页 | `↑`/`↓` + `Enter` / 左键 / `Esc` | 选择菜单项 / 子页返回；`1` / `2` 直接播放两段长镜头 |
| `Shot` | `Esc`（手柄 `B`） | 离开长镜头回到首页（长镜头没有可以落地的关卡，班次从首页开） |
| 全局 | `H` | 显隐 HUD |
| `Shot` | `Space` / `Left`/`Right` / `1`–`9` | 暂停 / 步进 ±1 s / 跳至第 1–9 节拍 |
| `Shot` | `PageUp` / `PageDown` | 切到另一段长镜头（重载场景，见 §2 "第二段长镜头"） |
| `Shot` | `F9` → `WASD/QE` + `K` | 进入自由调镜相机，按 `K` 将当前机位以 `gk_camera_lookat_key` 追加到 `.scad`；班次里只能用 `nw.debugWarp "#…"` 进入，`F9` 回到原来的车或人，`K` 不可用 |
| `Foot` | `WASD` / `Ctrl` / `Shift` / `Space` / 右键 / 滚轮 / `E` | 防寒服步行勘路（默认慢跑）/ 慢走 / 冲刺 / 跳跃 / 视角 / 相机距离 / 靠近运载车 12 m 内登车（每台车各自记油量和货舱） |
| `Foot` | `T` | 车旁抱起手提件 / 在门口的圈里放下 / 回车旁放回车上（抱着时不能冲刺和跳跃） |
| `Drive` | `WASD` / `Space` / `C` / `E` / `R` | 8×8 驾驶 / 手刹 / 切换看胎轨道与球形方向盘驾驶室视角 / 下车（车拉着手刹留在原地） / 原地扶正 |
| `Drive` | `1`–`5` 或 `Up`/`Down` / `Q` / `X` | 分动箱 `L/A/H/R/N` / `AWD` 全轮驱动 / `DiffLock` 差速锁（严格限 `L/R` 挡） |
| `Drive` | `F` / `V` / `G` | 挂钩并按住绞收（松开即绷紧防溜） / 轮换车身前/后/左/右 4 挂点 / 脱钩 |
| `Drive` | `T` / `U` / `K` | 正式班次停稳后按 T 装卸，原站按 U 退回，空车回库按 K 改装。演示仍用 T 退回 |
| `Drive` | `B` | 呼叫救援：车上的货退回各自仓库，车送回车库停车位 |
| `Foot` / `Drive` | `J` / `M` | 切换追踪的合同 / 镜头拉升到轨道全图或落回地面 |
| `Foot` / `Drive` | `L` | 追踪合同的委托卡（章节、故事、货物说明） |
| 开场片 | `Space` / `Enter` / `Esc` 按两次 | 第一次显示跳过提示，3 秒内再按跳过 |
| `Foot` / `Drive` | `Esc` | 班次中打开暂停菜单（`↑`/`↓` + `Enter`）；演示入口仍是操作说明面板 |
| 主菜单 / 暂停菜单 | `设置` | 画质设置实时预览（方向键、鼠标左右键调整，Esc 返回上一级菜单） |
| 全图 | `WASD`·左键拖动 / `Q`/`E`·右键拖动 / 滚轮 / `Shift` / `M`·`Esc` | 平移 / 旋转与俯仰 / 缩放 / 加速 / 返回地面（车拉手刹、人原地站立，其余车和人的按键无效） |
| 全图 | 左键点选 / `1`/`2`/`3` / `Enter` / `N` | 选中站点、合同或车辆（点空白处取消）/ 切换合同、车队、站点页签 / 详情卡主操作（追踪合同、驾驶这台、把站点的合同设为目标）/ 开关 N-017 保障进度卡 |

长镜头会读取应用数据目录里的 `longtake.wav`（Windows 默认是 `%APPDATA%/gkNext/NextWandering/longtake.wav`）。
配乐跟随 54 秒镜头时钟，支持暂停、跳节拍与循环。文件由本机提供，选定对应地图后读取。

## 4. CVar、Agent Queries 与验证命令

- **CVar**：`nw.take`（`surface` / `antarctic`，选长镜头，改了即重载场景）、`nw.shotTime`（`>=0` 锁定时间轴）、`nw.letterbox`（2.39:1 宽银幕开关）、`nw.plumeLockToShot`、`nw.infiniteFuel`、
  `nw.volumetricClouds`（默认开启，关闭后显示塔身、喷口和地球的网格云，可在同一机位对照）、
  `nw.snow`（默认开启，关闭可单独对照雾效）、
  `nw.wheelSpray`（默认开启，8 轮高速/打滑卷雪尾流与前照灯/尾灯散射染色）、
  `nw.cinemaGrade`（默认开启，按阶段应用极地冷蓝 / 喷口炙热 / 深空冷峻三段 ASC CDL 与 Split-Toning 调色）、
  `nw.autoFocus`（默认开启，按长镜头阶段与驾驶/步行机位驱动 1.8x 变形散景焦平面与光圈，轨道全图自动退隐）、
  `nw.cameraShake`（默认 `1.0`，缩放确定性镜头气浪/共振/点火冲击波微震与 `InCab` 二阶弹簧头部惯性；`0` 为完全刚性便于像素级对位）、
  `nw.runtimeLights`（默认开启，控制运行时车灯/灯塔/喷口点火脉冲主光与车头双聚光体积光锥）、
  `nw.lock24fps`（默认开启，长镜头锁 24 fps 电影节律；关闭时解锁帧率并保持 180° 等效快门）、
  `nw.debugWarp`（调试传送：站点 id —— 驾驶时把车放到站点、步行时把人放到站点旁、其余模式切到自由相机俯拍该站点；
  `@x,y[,heading]` —— 驾驶时把车放到 SCAD 坐标点，heading 为从正东逆时针的角度；
  `#x,y,z>tx,ty,tz` —— 把自由相机放到 SCAD 坐标点并看向目标点，用来俯拍检查排布；班次里车或人原地等着，`F9` 回去）、
  `nw.devPanel` / `nw.devPanelExpanded`（顶部开发者遥测条 / `F5` 展开的明细抽屉；agent 验证下默认隐藏。
  顶栏的 `GI` 段显示 AmbientCube 体素化进度、烘焙遍数与未发布 brick，抽屉里的"环境光 GI"区块列出整图烘焙
  时间线（体素 → 全部发布 → 收敛）、GPU bake 每帧耗时与每 group 成本、每级 cascade 的分配/溢出/待烘、
  体素任务各阶段耗时，以及缓存稳定性计数：brick 缓存命中、滚动时有缓存却没拿到 slot 的 brick、池重置、
  slot 清零、几何重排、pong 拷贝和磁盘缓存 key / 命中结果。"复制"按钮的文本报告也带这一段）、
  `nw.suitColor`（防寒服主色 `red` / `white`，默认 `red`，立即换色不重建场景）、
  `nw.music` / `nw.ambience`（背景音乐、环境音效开关）、`nw.musicVolume` / `nw.ambienceVolume`（0–2）。
- **电影渲染管线默认 CVar（仅在 `NextWanderingGameInstance::ConfigureCVars` 开启，非 NextWandering 应用保持默认关闭/旧行为）**：
  - 色彩与光学后期：`r.tonemap.operator = 1`（`0=GT`, `1=AgX`, `2=ACES`）、`r.post.vignette = 0.28`（线性 $\cos^4\theta$ 暗角，随 `OrbitalMap` 展开归零）、`r.post.halation = 0.06`（红敏层光晕）、`r.post.chromaticAberration = 0.45`（外圈切向微色散）、`r.post.sharpen = 0.35`（防振铃感知亮度 RCAS 微锐化，位于 Bloom 与胶片颗粒之前）、`r.post.lensDirt = 0.45`（程序化光学镜头微尘/寒霜眩光遮罩，仅由高能 Bloom 点亮并随 `OrbitalMap` 展开归零）、`r.post.filmGrain = 0.028`（暗部保护双频时域颗粒，晶格尺度锚定 720p 并做方差保持双线性插值 + 实时高刷轻度补偿，保证 1080p/2K/4K 与高刷下质感与 24fps 长镜头一致）、`r.post.dither = true`（8-bit SDR 末端三角蓝噪点/IGN 抖动，消除雾气与天空色带，纯黑零抬升）、`r.bloom = true`、`r.bloom.anamorphicIntensity = 0.14`（3 级水平宽核变形拉丝眩光）；
  - 曝光、景深与体积雾：`r.exposure.auto = true`（`r.exposure.target = 0.18`，配合 `FAtmosphere::ComputeExposureDirector` 分段 EV 护栏，深空限制 `MaxEV <= 0.12`）、`r.dof.enable = true`（`r.dof.anamorphicSqueeze = 1.8`，Post-Upscale 半分辨率 CoC + 32-tap Vogel 椭圆散景）、`r.atmosphere.volumetricShadow = true`（16 步动态 PCG 抖动 4 级 CSM 体积阴影与地表 `0–8 m` 平流吹雪密度场；`PathTracing` 在高度雾 + 太阳 + 体积阴影激活时按需触发 `DispatchSunShadow`）；
  - 护栏契约：所有新增电影后期在 `GOption->ReferenceMode`、`offlineProgressivePathTracing`、`ShowHeatmap`、`GTAODebugMode != 0` 与 `Studio` 环境下自动旁路；不污染 `RT_SINGLE_DIFFUSE` / `RT_SINGLE_SPECULAR`；`Process.NextWanderingPlasma` 同步抬高 `RT_UPSCALER_REACTIVE` 保护地球 300 根细微发动机光针；`BSDF.slang` 中 `Material::Reserved2 < 0` 启用极地雪面冰青色包裹与近场微晶高光（`10–40 m` 衰减归零），正值暖肤色 SSS 保持兼容；`ConfigureEarthSurface` 运行时在内存中由 `nextwandering_earth.jpg` 派生平滑海洋/冰盖/陆地 MRA 粗糙度贴图并叠加球壳瑞利大气边缘层。
  - 另默认启用 `r.camera.farPlane = 2000000`。
- **画质设置**：帧耗几乎全在路径追踪（RTX 4070、1080p 输出、内部约 1129×635，行驶中 SHARC query 约占六成，CPU 侧整帧只有约 1.3 ms），
  所以默认值围绕它的成本旋钮。
  - 默认 `r.samples = 1`、`r.lowHistorySampleScale = 2`（引擎默认 2 / 4）：DLSS-RR 从每像素一条路径重建，刚露出的像素补到 2 条。
    同一路线实测 GPU：行驶 33 → 21.4 ms、静止 22.7 → 15.6 ms。再加上 SHARC update 按 8×4 像素块（一个 wave）选像素
    （[Sharc.slang](../../assets/shaders/common/Sharc.slang) `ShouldShadePixel`），行驶时比改动前的 35.3 ms 少约四成。
  - 主菜单的设置页（[QualityPanel.cpp](../../src/Application/Game/NextWandering/UI/QualityPanel.cpp)）左侧显示设置，右侧显示实时渲染的场景。暂停菜单的设置也可进入同一画质页，物理保持暂停。
    画质分为「常用」「光照细节」「镜头效果」「HDR」四页。点击标签、按 Tab / PageUp / PageDown 或手柄 LB / RB 切页。
    在 HDR 页开启输出（`r.hdrOutput`）后，可拖动滑块调节参考白亮度（`r.hdr.paperWhiteNit`，100–600 尼特），左右方向键每次调节 10 尼特。
    右键点击滑块，或选中后按回车或手柄 A，可恢复默认的 203 尼特。关闭 HDR 会保留亮度设置。
    顶部是平滑 0.5 s 的帧率、整帧 GPU 时间和实际渲染分辨率。预设 流畅 / 均衡 / 高 / 极致 一起改补采倍率、反弹、
    SHARC 更新比例和超分档位，都保持 1 spp。"高" 就是默认值，行驶时"流畅"约 12.6 ms。其余各行直接对应 cvar：
    渲染器（路径追踪 / 轻量路径追踪 / 软件追踪 / SoftModern / 光栅化，根据设备能力提供；离开完整路径追踪时 DLSS-RR 自动换为兼容超分，切回来再恢复）、
    超分类型与档位、spp、补采、反弹、SHARC 更新比例、ReSTIR、体积光阴影、景深、运动模糊（所有输出深度与运动矢量的渲染器均可用，含轻量路径追踪、软件追踪、SoftModern 与光栅化）、泛光、镜头微尘（关 / 轻 / 标准 / 强，对应 `r.post.lensDirt`）、画面锐化（关 / 轻 / 标准 / 锐利，对应 `r.post.sharpen`）、胶片颗粒（关 / 轻 / 标准 / 强，对应 `r.post.filmGrain`）。
  - macOS 等设备的软件渲染预设同时调整几何细节、体积光阴影和超分档位。太阳阴影距离、间接光更新目标或环境遮蔽质量也可独立调整。
    软件追踪与 SoftModern 使用随相机移动的体素与 Ambient Cube 网格，首次从光栅化切入时按需构建，覆盖地面车库和独立检修库。
    使用 [软件画质脚本](../../assets/agentscripts/nextwandering-graphics-software.agentscript.json) 和 [车库间接光脚本](../../assets/agentscripts/nextwandering-garage-gi.agentscript.json) 验证。
  - ReSTIR 关掉能省约 6 ms，但近处局部光（车灯的地面光晕）会整个消失，不只是变噪，所以预设不动它。
  - 改动走 cvar 系统，返回上一级菜单时写入用户 cvar 文件（`%APPDATA%/gkNext/NextWandering/assets/configs/cvar_user.json`），退出时引擎也会再存一次；
    `gnb validate` 不读写这个文件。
  - 验证：`.\gnb.bat validate --script assets/agentscripts/nextwandering-graphics.agentscript.json`（主菜单与暂停菜单入口、五种渲染器切换、预设、鼠标左右键、暂停状态与返回导航）。
    脚本按 1080p 布局点击，改了布局尺寸要同步脚本里的坐标。
- **动态模糊**：播放长镜头时默认开启 `r.motionBlur`，`r.motionBlur.shutterMs` 按标准 180° 电影快门校准为 `20.8 ms`，空间站收尾从 49.8 秒起平滑收至 `14 ms`；`Drive` 模式采用随转向角速度衰减的克制快门（经 `RenderView::SetMotionBlurMaxPixelsScale` 抑制镜头急转眩晕）。`r.motionBlur.maxPixels` 默认将拖影全长限制在 1080p 下 96 px，并按输出高度缩放。暂停、锁定时间轴与切换首帧会跳过运动模糊。
- **雪、车轮卷雪与雾**：雪花以世界坐标生成，在升采样、景深与场景动态模糊之后、Bloom 之前绘入 HDR，按场景深度遮挡并随镜头运动拉出拖影；活跃移动或打滑的 CN171 运载车额外在 8 轮后方喷出受暴风雪切变与前照灯/刹车尾灯染色的喷溅（`nw.wheelSpray`），
  样式按每个轮子下的地表区分（见下条）：浅雪 / 压实雪是白色粉雪团，深雪是高扬的雪尾和落下的雪块，泥地是深褐色泥块抛物线和薄泥雾，
  砾石是缓慢飘散的灰褐尘，混凝土路只有高速时贴地的薄水雾，冰面只在空转时溅出闪光冰晶。每轮的样式、强度、打滑和位置
  打包进一个 32 位 emitter（`PackSprayEmitter`，布局见 `GroundFinish.hpp`），由 `NextWandering.Snowfall.vert.slang` 解码。开场和坑底雪势最强，贴塔爬升时逐渐退出。进入驾驶或步行时，雾从当前密度过渡到 `gameplayFogDensity`，`gameplayFogStartDistance` 给路面近处留出视距。`game.snowIntensity` / `game.fogDensity` 可用于验证。
- **地表外观（`World/GroundFinish.hpp`）**：抓地看 `ESurfaceType`，轮子留下什么看 `EGroundFinish`。两者分开，是因为同样按压实路面
  开的混凝土路和雪面作业台，一个该留湿印、一个该留压亮的雪辙。`FWheelTracks::FinishAt` 按地形采样决定：泥地 → `mud`，
  `Road` 标记或混凝土作业台 → `concrete`，雪面作业台 → `packed_snow`，`GrassDark` → `deep_snow`，风壳雪 / 新雪 / 松雪 → `shallow_snow`，
  冰碛砂砾 → `gravel`，裸冰 / 岩坡 / 冰河床 → `ice`；不是带印地形的接触（桥面、冰桥）按物理路况换算（`FinishForSurface`）。
  每种外观一行参数（`groundFinishFx`）：喷溅样式与起喷速度、印痕种类 / 强度 / 宽度、雪垄样式 / 高 / 宽 / 随车辙加深的增高。
  调外观只改这张表。
- **动态车辙**由玩家车逐轮写入场景分块（`FGroundMarkAtlas`，每 texel 2 位种类 + 6 位强度）：浅雪走 Mud 通道，在浅色底上以世界坐标噪声混合灰褐土块和残雪，保留雪垄与雪粉。深雪内的压实引导辙也会露泥。未碾过的深雪和压实雪面仍留压亮的雪辙，泥地是发黑发亮的泥辙，
  混凝土是变暗的湿印，砾石是变粗变浅的擦痕，冰面不留印。笔画沿**轮毂中心**而不是触地点走：触地点会在胎面上左右跳，
  会让车辙抖成锯齿、让雪垄落到上一笔的印痕上。浅雪、深雪和泥地在近处摆出雪垄 / 泥边：同一条线的笔画连成**链**，
  直线段并成最长 1.55 m 的一块，拐弯或地面起伏处另起一块，相接处两块都用开口端（共 4 种端口网格），整条垄看不出接缝；
  一条链断了（后轮追上前轮印迹、换了地表、穿过别的车辙）时，链尾会在 1.4 m 内找同一条线上另一条链的自由端接上，必要时补一块桥接。
  一条垄真正的起止端接一段**坡道**网格：从地面平缓隆起，先变宽再变高，长度只随垄高变（约为垄高的 5 倍：深雪 2.2–2.6 m，浅雪约 1 m），
  端块往回缩，让坡道跨在车辙起止点上。坡道只往空地上伸：前方有别的雪垄就截短，短到 0.4 m 以下就保留端块自带的短尖头
  （被车轮横切开的断口也是短尖头）；孤立的短块按自身长度配短坡道。雪垄沿线起伏分两层：每个接缝随机落在三档高宽之一
  （高 0.8/1.0/1.2、宽 0.88/1.0/1.12），接缝档位记在"以它为 To 端"的那块上，两侧共用，块内从一端档位过渡到另一端；
  块内再叠加噪声：垄顶高度 ±30%、宽度 ±22%、左右偏移 ±14% 垄宽，顶面另有小抖动。网格按 4 份噪声 × 3×3 端口档位 × 6 种形状预先生成，
  按块 id 固定取用。噪声在网格两端 15% 内收回该端档位的截面，法线混回无噪声网格的法线；开口接缝两块各往回缩，只重叠
  4 cm（`jointOverlap`），保证任何块长下重叠都落在这段平直区里，接缝看不出台阶。
  后轴沿旧辙行驶时复用已摆好的雪垄，横切旧雪垄会局部压低，桥面和裸冰跳过。车辙保留到场景重建，整套效果只参与渲染。
  `nw.wheelTrackGeometry=false` 可查看纯材质效果。验证查询：`game.wheelTrackTiles`、`wheelTrackStrokes`、`wheelTrackReusedStrokes`、
  `wheelTrackRidges`（当前画出的块数）、`wheelTrackRidgeTotal`、`wheelTrackLinkedRidges`（与邻块相接的次数，连续的垄应接近总块数）、
  `wheelTrackCutRidges`、`wheelTrackTrails` / `wheelTrackTrailRidges`（预置车辙条数与它铺的雪垄块数）、`wheelFinish`（多数着地轮下的外观码）、
  `sprayLook`（多数轮子的喷溅样式）。`track_surface="mud"` 模块元数据可让该模块下的 `gk_terrain` 整片按泥地留辙。
  `nextwandering-wheel-tracks` 统一覆盖裸冰、混凝土湿印、堆场浅雪连续雪垄、预置车辙 `nw_trail`、深雪雪墙、交叉切开与远距剔除。
- **Agent Queries**（`game.*`）：`mode`、`shotTime`、`beat`、`paused`、`camKeyCount`、`convoyCount`、`liveRebuilds`、`nearTransporter`、`gearMode`、`awd`、`diffLock`、`surface`、`speedKmh`、`fuel`、`winchAttached`、`winchHook`、`winchCandidates`、`winchTargetZ`（F 此刻会挂上的锚点世界 Z，射程内没有时为 0）、`cameraView`、`playerX`、`playerZ`、`groundY`（脚下地面高度），以及当前相机世界坐标 `camX`、`camY`、`camZ`（对位时确认机位）；场景动态有 `motionParts`（会动的部件数）、
  `motionVehicles`（沿路线行驶的车数）、`vehicle0Travel`（第一辆车的里程，长镜头里等于 `anim_phase + anim_speed × shotTime`）。
- **步行查询**：`footGait`（`idle` / `walk` / `jog` / `sprint`，按输入）、`footSpeed`（实测水平速度 m/s）、`footAnim`
  （权重最大的 clip）、`footOnGround`、`footJump`（`none` / `up` / `air` / `down`）、`footSurface`（脚下路况码）、
  `cameraArm`（相机臂当前长度，被挡时变短）、`suitColor`。
- **声音查询**：`soundContext`（`off` / `field` / `map` / `film` / `garage` / `review` / `menu`）、`musicMood`、`musicTrack`（空 = 没有配乐）、
  `stingPlaying`、`ambienceBeds`（听得见的环境床条数）、`ambienceLevel`（环境床增益之和）。
- **故事查询**：`prologue`、`prologueShot`（开场片第几个镜头，-1 = 不在播）、`radioPlayed` / `radioPending`（电台已播 / 待播句数）、`briefOpen`、`carrying`（手里抱着的货物种类）、`handPending`（当前车上待步行送达的手提件数）、`footSite`（所在的步行门口）。验证专用 cvar `nw.testTrack <合同 id>` 直接追踪一单。
- **货运查询**：`contractsDone` / `contractsTotal`、`completed`（已完成合同 id，逗号分隔）、`tracked`（追踪中的合同）、`nextStop`（追踪合同的下一站，由 `FHaulWorld::Destination` 统一提供。北区班次优先在本站补齐，出圈后导航至交付点。货源耗尽且余货在别车时返回 `truck:<索引>`，与 `mapSelected` 对齐）、`activeTruck`、`bayUsed`、`bayCargo`（货物 id 列表）、`nearSite`（所在判定圈）、`fuelOpen`（已开放的加油站点）、`mapOpen`、`mapProgress`（0 = 地面相机，1 = 已到全图机位）、`mapSettled`、`flintIntegrity`（易碎货物完好度）、`relayDelivered`（`first_flint` 是否完成）。
- **画质查询**：`graphicsPanel`（画质设置页是否打开）、`frameMs` / `gpuMs`（平滑约 0.5 s 的帧时间和整帧 GPU 时间，页面关着也更新，
  可在验证脚本里用 `assert ... gt 0` 把各阶段的耗时记进报告）。
- **界面查询**：`controlsOpen`（`Esc` 操作说明面板）、`cinemaUi`（长镜头的时间轴与关键帧条是否显示，暂停或拖动时出现）；
  管理主界面有 `mapTab`（`contracts` / `fleet` / `sites`）、`mapSelected`（`site:<id>` / `contract:<id>` /
  `truck:<n>` / `n017`，空 = 未选）、`mapHover`（光标下的地图标记，同样的键）、`mapFocusX` / `mapFocusZ`
  （全图相机看的地面点，验证平移与"镜头定位"）、`areaProgress`（当前货运地图已完成合同 / 合同总数，0..1；`n017Progress` 是同一个值的旧名）、`areaCode`（`N-017` / `S-1`）。
- **常用构建与验收**：

```powershell
.\gnb.bat build NextWandering gkNextUnitTests
.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"
.\gnb.bat validate --lint
.\gnb.bat validate --all --target NextWandering --tag nw-core   # 日常快速回归（7 个核心脚本）
.\gnb.bat validate --all --target NextWandering                 # 完整回归（20 个脚本）
.\gnb.bat validate --script assets/agentscripts/nextwandering-smoke.agentscript.json
.\gnb.bat validate --script assets/agentscripts/nextwandering-haul.agentscript.json
.\gnb.bat validate --script assets/agentscripts/nextwandering-console.agentscript.json
$env:PYTHONUTF8=1; python tools/nextwandering/align.py --beats 1-10 --frames 40 --ui
$env:PYTHONUTF8=1; python tools/nextwandering/align.py --times "21.25,34.25,43.25" --frames 40 --ui
$env:PYTHONUTF8=1; python tools/nextwandering/align.py --times "30" --view "-20,170,230>0,430,0" --frames 40
.\gnb.bat shot --target NextWandering --frames 120 --ui
.\gnb.bat shot --target NextWandering --scene assets/scad/source/wandering/longtake_surface.scad --frames 120 --ui
```

对位参考帧放在 gitignored 的 `external/nextwandering_ref/`（`beat_<n>.jpg` 或 `t_<镜头秒，两位小数>.jpg`），
镜头时间 = 参考视频时间 − 2.75 s。参考片和抽帧都不能进仓库或 pak。对比图输出到 `out/nextwandering/align/`。
`--view` 用 `nw.debugWarp` 的 `#` 语法从任意机位抓 `v_<t>.jpg`（`--times` 决定场景里会动的东西停在哪一刻），
检查散布件有没有压到路、管廊或彼此穿插。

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
  让东坑沿把坑底大半压在阴影里。贴塔穿云时，局部体积云和灰蓝雾压低远处结构的对比度，近处装甲仍留剪影。
- **喷口是一口深井**，井沿高出炉膛约 155 m，26.3–29 s 以约 37° 俯角环绕。`we_sky_cloud_ring` 和
  `we_sky_nozzle_clouds` 提供体积云的位置，也提供关闭体积云时的网格回退。云的厚度、密度和炉口暖光在
  `World/Atmosphere.cpp` 调整。井口用稀薄的云保留辐条轮廓，30.15 s 切到地球时开始采样球形云层。
- **点火与蓝色喷流**由镜头时间驱动。井口先冒出短促的金色火丝，28.83 s 起中心火柱抬升并照亮云层，白场遮住地球换层。
  地球主柱周围先露出近处的长柱，再显出更远的发动机群。`Process.NextWanderingPlasma.comp.slang` 计算柱芯、外晕和地表光团，
  用场景深度截断，并按视线上的雾和云衰减亮度。
- **地球表面与云**。`we_sky_earth_surface` 用 NASA GIBS 的 Blue Marble 底图（NASA Earth Observatory、Reto Stöckli 等），
  通过经纬度 UV 显示海洋、陆地与冰盖。`World/Atmosphere.cpp` 控制地球云底高度、厚度与覆盖率，云与地表共用球心，跟随空间站阶段的原点移动。
  [NASA Blue Marble Next Generation](https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/) · [NASA GIBS 地表底图](https://gibs.earthdata.nasa.gov/wms/epsg4326/best/wms.cgi?SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap&LAYERS=BlueMarble_ShadedRelief_Bathymetry&STYLES=&FORMAT=image/jpeg&SRS=EPSG:4326&BBOX=-180,-90,180,90&WIDTH=4096&HEIGHT=2048)
- **镜头 key 只在两端缓入缓出**：中间 key 一律 `linear`，`FCameraRail` 保证速度连续。PCHIP 在急刹段会让相机
  落后于下一个 key（43.3 s 前约 200 m），需要某个时刻在某处时，把 key 放得更深一些，再用 `camX/Y/Z` 查询核对。
- **运行时读的是构建副本**：游戏读 `out/build/windows/assets/` 下的拷贝。改了 `.scad` 后要重新构建
  `NextWandering`（会同步资产），否则截图还是旧场景。
- **kit 的常量要写成函数**：`use <kit_wandering.scad>` 只导入 module 和 function，库里的顶层赋值在场景里不可见，
  所以坡道参数是 `we_sb_road()` 这样的函数。module 里也不能写 `let (...)` 语句或局部 function，用内联表达式或预先算好的点表。
- **散布件用排除区挑点**：雪原 `PLAINS`、工业带 `IND_BLOCKS`、坑壁照明塔都是"网格 + 抖动 + 排除区"：离道路折线的距离
  （`nw_droad`）、矩形禁区（`IND_RECTS`：厂房、管廊、管线走廊、仓库、中继坪、铁路线）、坑口半径、坡道扇区（`nw_sb_clear`）。
  加新结构时把它的占地补进对应禁区表，再用 `align.py --view` 俯拍确认。
- **半精度顶点**：局部坐标不能超过 65504，细节要靠近节点原点。星壳在 module 内按 52.5 km 建再 ×8，
  地球上的光针和网格回退云按 tile 分块。详见 [SCAD 加载器：大尺度场景与顶点精度](SCADLoader.md#大尺度场景与顶点精度)。
- **发光体不受光照**：带 emission 的材质是纯发光体。云、地表这类要被太阳照亮的面不能加 emission。
- **硬表面材质库**：`kit_wandering.scad` 的 `we_m_*` 封装了带 texgraph 印花的 PBR 材质，新细节优先复用：
  `we_m_plate`（错缝装甲板：漆面 + 磕碰露钢 + 流痕 + 霜斑）、`we_m_heat`（炉口回火钢）、`we_m_facade`（巨构立面窗格）、
  `we_m_skin`（空间站蒙皮马赛克）、`we_m_foil`（金色多层隔热箔）、`we_m_solar`（电池阵）、`we_m_tire` / `we_m_hazard` /
  `we_m_chrome` / `we_m_cabglass`。经验：
  - 霜斑用硬边纯白会读成奶牛斑，要和漆面半混合；
  - 太空里金属度高的板只反射黑色星空，会变成黑块，蒙皮里裸铝板要少、金属度压到 0.5 左右，深色板也不能接近纯黑，
    否则正面看是棋盘格；金箔要粗糙一些（0.4–0.7）才接得住太阳，靠镜头很近的套环不用金箔（只剩银色胶带网格）；
  - 炉口内壁、辐条上不要加横向深色环和横跨辐条的箍：斜俯视时分别读成灯笼格子和板凳，竖向隔板加密就够了；
  - 橙、黄这类亮漆上的霜斑要更少（`frost` ≈ 0.03），暗色漆可以到 0.06–0.10；
  - 轮毂上不要放横贯的辐条条块，远看是一颗黄色五角星，用"黄色盖帽 + 一圈螺母"。
- **车辆按部件拆模块**：CN171 运载车 `we_cn_*`、矿用重卡 `we_hl_*`（车架 / 斗厢 / 驾驶室 / 灯具 / 料堆，
  料堆碎块贴着 `we_hl_heap_z` 的料丘表面摆）、油罐车 `we_tk_*`、钻机 `we_dr_*`；矿卡和油罐车共用
  `we_truck_wheel`（面数比 CN171 的 `we_part_wheel` 少，几十台同屏也压得住），行驶矿卡的
  `we_part_hauler_axle` 就是一组 `we_hl_wheelset`。车灯一律装在带框的灯座里，外框和发光块不共面。
- **空间站主光**：`World/Atmosphere.cpp` 在空间站段把太阳压低 20%（`stationKeyDim`），只防最亮的白漆板过曝，
  明暗层次交给蒙皮马赛克。
- **雾色是辐亮度**：雾的内散射颜色 = `FogColor × fogRadiance`（`gameplay.json`），白屏和浓雾都按这个量级给颜色。
- **太空光照方向必须指向太阳节点**：天空会在光照方向画一个解析太阳圆盘，光照方向和 `we_sky_sun` 不一致就会出现
  第二个太阳。深空阶段每帧用"相机 → 太阳节点"作为光照方向。
- **地球边缘光环跟随相机**：`we_sky_earth_limb` 是一个平面光环，镜头靠近时会被地球挡住。游戏每帧把它移到相机看到的
  切点圆上并按 `sqrt(1 - (R/d)^2)` 缩放（`R` 读自 module 参数）。

## 6. 货运地图踩过的坑

- **静态网格碰撞体不挂 `PhysicsComponent`**：按节点找碰撞体用 `Scene::FindNodePhysicsBody`（先查 Scene 的静态体表，
  再查组件）。只看组件会一个也找不到：冰体、`deck` 体、`nw_state` 碰撞体全是静态网格。
- **沟里不要有路**：`road` 跨过干沟（`river ... "dry"`）时，填方超过 0.9 m 的一段不压平，但路面标记照样铺进沟底，
  车会按压实路开下去再开上来。要一道真正的沟，就把道路在两岸断开。断开后两岸各自压平、不再等高，
  跨沟结构按两端路面高度带坡（`BRIDGE_ZS` / `BRIDGE_ZN`），否则桥头留台阶，车在黑冰上爬不上去。
- **未架桥时重车需借力出沟**。西沟在路基整平后再下切，中心额外下切 9 m。跑 `nextwandering-haul` 第 8 段（南岸下沟 → 深雪 → 绞盘出沟 → 脱钩不滑回）。
  沟底中线不能横着放障碍，北桥头绞盘桩要在沟底车头 32 m 射程内，又要远到收完缆时整车停在便道上。
  南桥头路边有一块漂砾也是锚点，脚本挂钩前要等 `game.winchTargetZ` 指向北桥头的桩。
- **改地图走生成器**：`python3 tools/nextwandering/n017_map.py` 重写高度场和 `n017_layout.scad`，再构建 NextWandering
  同步 assets 副本（游戏读构建目录里的副本，不构建就还是旧地图）。每个交付 / 装货点要有压平的作业台
  （`SITES` 的 pad），E2 当初没有，停在圈里的车顺 23° 的坡溜走，装卸全部失败。
- **地图扩大后要改的脚本坐标**：全图焦点是区域中心向西偏 5% 宽度（±800 时 `mapFocusX = -80`），站牌、站点列表行的
  屏幕位置都会变，`nextwandering-console` / `nextwandering-haul` 里的 `norm` 坐标要跟着改。
- **路况断言看整车投票**：`game.surface` 由当前车型的接地轮投票。优先取至少两轮接触的泥地、深雪、黑冰、裸冰、砾石、浅雪，最后取压实路。
  路面只有 6.8 m 宽、地形格 6.25 m，轮子压到路边的露岩或裸冰就会报 `black_ice`，断言路况要选整车都在同一种表面上的位置。

## 7. 步行角色与 3C

- **上下车**：地面按 `E`。12 m 内登车，车速超过 1 km/h 时先停稳。角色从近侧接近踏板、交替攀梯并转身进驾驶室。下车沿原侧下梯，退开后恢复步行控制。期间车辆拉手刹，重复按键无效。车库仍用 Tab 切换页签。
- `Player/CabAccess.cpp` 负责路径、机位和交接。`we_suit.scad` 提供重卡、轻卡和侦察车各自的 `board` / `exit` 片段。回归已合并进 `nextwandering-smoke`，查询 `game.cabAccess`（idle / boarding / exiting）及 `game.footAnim`。

- **防寒服资产契约**（`we_suit.scad`）：1 单位 = 1 m、Z 向上、面朝 −Y，`_r` 骨骼在 −X。
  - 服装主色写 `ROLECOLOR`（`[1, 0, 1]` 占位色），运行时按 `nw.suitColor` 换成红或白；黑色侧片、护膝、靴子等不写占位色。
  - 硬壳头盔和前置玻璃面罩挂在肩架下的 `bone_helmet` 上，内部的防寒头套、护目镜和呼吸器随 head 转动。玻璃写 `gk_material(半透明色, shadow = false)`：
    ScadRig 把它拆成单独的部件，不投影、不进光追场景和 GI 烘焙（与场景里的玻璃节点一致）。
    少了 `shadow = false`，头罩会挡住头部的阴影和 GI，脸在头罩里是黑的。
  - 运行时要的 clip：`idle`、`walk_` / `run_` / `sprint_` × `f` / `b` / `l` / `r`、`jump_up` / `jump_air_loop` / `jump_down`。
    步态的 `speed` 必须等于 `FSuitPlayer` 的目标速度（慢走 1.4、慢跑 3.2、冲刺 5.4 m/s），否则脚会打滑。
  - `use <>` 进来的文件丢掉顶层赋值，库里的常量和调色板都写成函数。
  - 单测 `NextWandering surface suit rig plants every gait and wears a glass helmet` 检查骨骼和 clip 齐全、每个步态靴底
    贴地且不穿地（最低点在 ±2 cm 内、支撑相足够长）、头罩是唯一一块不投影的玻璃、三角形预算。改了骨架尺寸、靴子或
    步态先跑它。
- **移动**：速度向输入目标积分（地面加速 14、冲刺段 8、刹车 18、空中 2.5 m/s²），厚重防寒服起步和刹停都要时间。
  路况乘系数：黑冰加速 ×0.30、刹车 ×0.18（会滑），深雪限速 ×0.72 且脚下陷 8 cm，浅雪 ×0.92。
  动画读的是实测速度（位置差分后平滑），撞墙时指令速度被吃掉，不会贴墙原地跑。
- **朝向与混合空间**：身体限速转向移动方向（慢走 420°/s，冲刺 220°/s，空中 ×0.35）；混合空间在身体坐标系下读速度，
  急转身时看到的是侧步、后撤步的过渡。播放速率按混合后的步频算，同一 `locomotion` 同步组保证换步态不错脚。
- **脊柱与装备**：`Player/SuitDynamics.hpp` 把动作中的 `bone_torso` 旋转分配给腰、胸和肩架，胸部延迟跟随，肩架保留原有朝向。背包按背带挂点的世界速度变化和转向回弹，气管沿两端连线摆动。修改管线时让 `bone_hose_*` 和 `bone_socket_*` 的原点分别对准管线起点和终点。运行 `[NextWandering][ScadRig]` 测试检查接头和不同帧率下的回弹。
- **程序化层**：躯干按加速度倾斜（阻尼弹簧，目标侧倾最大 9°、前后 7°），双脚保持步态姿势，头部抵消 70% 的倾斜。
- **LookAt**：跟随相机碰撞修正后的拍摄方向。头先转，肩架慢跟，头盔在颈环上小幅转动，随后解算颈部气管。视线目标相对身体左右最多 65°、上仰 18°、下俯 22°。水平夹角从 100° 到 155° 时逐步回正，冲刺和跳跃时减弱。
- **跳跃**：按下当帧起跳，三段 `up`（0.26 s）/ `air`（循环）/ `down`（原地 0.40 s）。接地时速度超过 1.5 m/s 则直接接回步态，0.30 s 内通过腿部 IK 屈膝缓冲。
  走下台阶等非跳跃离地先给 0.15 s 宽限，不会一碰坎就进滞空姿势。
- **相机**：焦点在脚上 1.5 m（竖直方向平滑跟随），冲刺时后拉 0.7 m、FOV +6°。相机臂按 NextDayz 打 3×3 条射线，
  被挡立即收回、只缓慢放出（5 m/s），视点不低于地面 0.4 m。`Spawn` 的 yaw 是视角朝向，身体面朝同一方向；
  下车时取驾驶室相机的朝向，交接不甩镜。
- **两个射线坑**：
  - 运载车整车 `collision = "none"` 且排除 raycast（见 §2 防自碰撞铁律），引擎射线看不到它们。相机臂在游戏层把每台车
    当成盒子（底盘半长宽 + 1.9 m 半高）额外测一次；起点在盒子里的射线忽略该盒子，贴着车走时焦点不会被吞掉。
  - CPU 射线 BVH 只在 `Scene::MarkDirty` 后重建，节点移动（`MarkTransformDirty`）不会更新它，里面的会动部件还停在
    上次重建时的位置。`Spawn` 会 `MarkDirty` 一次刷新它。

## 8. 轨道全图（`M`）

全图不是 2D 界面，而是一个相机：`Shot/OrbitalMap` 的 `FOrbitalMap` 把漫游相机从玩家头顶竖直拉起，掠到能看全
1.6 km 作业区的倾斜俯视机位（北向上、俯角 56°、FOV 40°，距离按 16:9 画面装下四角求出，`SetArea` 用小地图范围和
地面平均高度设置），HUD 再把站点、车辆和航线投影到实时渲染的地形上，包装成领航员空间站的地表调度控制台。

- **一个进度值驱动全部过渡**：打开时 `progress` 1.9 s 升到 1，关闭时 1.3 s 降到 0；`Compose(groundCamera)`
  只依赖这个进度，所以中途反向是连续的。高度在对数空间插值（几米到一公里读起来是匀速拉远），先升（`0..0.72`）
  后平移（`0.22..1`），朝向按偏航 / 俯仰分别插值，不产生滚转。
- **地面相机一直在更新**：步行 / 驾驶相机在全图打开时照常计算，`Compose` 叠在它上面，所以关闭时落回的是玩家
  此刻的视角。
- **打开期间**：驾驶输入换成手刹，步行输入清零，`OnMapKey` 只处理地图按键；场景重建会立即关闭全图（`Reset`）。
- **雾**：全图打开时 `UpdateShotStageVisuals` 按进度把漫游雾的密度降 80%、最大不透明度降 55%，否则从一公里
  高处整片盆地是灰的。
- **HUD**：`FOrbitalMapHud` 带进度和相机信息；`Overlay`（进度 0.8 之后）显示控制台，`Transit` 显示爬升中的
  上行链路横幅。全图可见时地面 HUD（仪表、合同面板、装卸提示、目标标记）全部隐藏。
- **管理主界面**（`UI/MapConsole`，布局见 [UI 设计 §4.4](../projects/nextwandering/nextwandering-ui-design.md)）：
  顶栏（页签、遥测、可点的 N-017 进度）、左栏页签列表、右侧详情卡和路况图都是真正的 ImGui 窗口，会吃掉鼠标；
  地图上的标记画在背景 draw list 上。界面不改游戏状态：`FWanderingHud::Draw` 返回 `FHudActions`
  （切页签、选中、悬停、镜头定位、追踪合同、驾驶这台），游戏在 `Draw` 之后的 `ApplyHudActions` 里统一执行；
  选中状态 `FMapConsoleState` 归游戏所有，关闭全图时保留，场景加载 / 卸载时清空。
  - **点选规则**：悬停要求 `!io.WantCaptureMouse`（光标在面板上时不拾取地图）；点击是左键松开、按下不归 ImGui
    窗口所有、且按下到松开移动不超过 4 px，超过就是拖动平移。平移从按下的位置算起（左键按下时记下光标）。
  - **驾驶这台**：`BoardTruck` 换车，取消正在进行的相机交接，再 `Close()` 全图；轨道下降本身落到新车的追车相机上。
  - **站点的主操作**：`FHaulBook::ContractForSite` 取追踪中且仍需要该站点的合同，否则取第一个有未完成任务经过
    该站点的进行中合同。
  - **合同的系统归属**：`contracts.json` 的 `systems` 列出 N-017 的保障系统，每个合同用 `system` 指向一个；
    站点有 `kind`（决定图标）和 `code`（站牌编号）。未知 system 会让加载失败。
  - **脚本里的点击**：ImGui 把一次按下 / 松开分散到几帧处理，点击之后用 `wait-until` 等 `game.mapSelected`，
    不要紧跟 `assert`。新加中文界面文字后跑 `python3 tools/nextwandering/ui_glyphs.py` 重新烘焙字形。
- **验证**：`nextwandering-console` 覆盖悬停 / 点选、面板上拖动不平移、地图拖动平移、三个页签、`Enter` 追踪合同、
  站点镜头定位、`N` 保障进度、关闭后保留选中，以及从车队卡片"驾驶这台"换车落地；`nextwandering-haul` 第 6 段打开全图，等 `mapSettled` 后截图，断言相机高于 400 m、车速低于 2 km/h，
  关闭后等 `mapProgress` 归零并断言相机回到地面；单测
  `FOrbitalMap lifts the ground camera over the whole area and lands back on it` 覆盖爬升单调、先升后移、
  无滚转、四角入画、中途反向连续和落回实时地面相机。

### N-017 工区表现回归

- `nextwandering-wheel-tracks` 统一对照冰面、车场压实路、预置旧辙与深雪，`game.snowLoad` 查询当前驾驶车辆的轮侧带雪量，南堆场岔出的痕迹仅供辨认方向。东谷 `nw_dig_line` 的 xy 按驶入方向排列，末端与向后 4.8 米处模拟两轴空转刨坑，不加入压实车道。只有原有 firm 引导辙降低深雪阻力。
- `nextwandering-fleet` 中 `game.occupied`、`game.relieved`、`game.crew`、`game.observer` 分别统计已启用的待援驾驶室、获救人员、桥头工程组与观测窗剪影节点组，不代表镜头内可见人数。改动救援坐标时同步检查 `n017_shift.scad` 的车窗贴合和车辆脱困净空。
