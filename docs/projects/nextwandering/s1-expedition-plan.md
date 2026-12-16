# S-1 南极远征实施计划

设计见 [S-1 南极远征](nextwandering-s1-expedition-design.md)。S2-1（生成器：地貌、路网、导航路网）已合入。一步一个提交，提交信息带编号（如
`NextWandering: ... (S2-2)`）。每步合入前都要跑：

- `.\gnb.bat build NextWandering`（改了 `World/` 或单测的步骤加 `gkNextUnitTests`，再跑
  `gkNextUnitTests "[NextWandering]"`）
- 原 S-1 回归：`antarctic-haul`、`antarctic-smoke`、`south-solo`、`semi-south`、`garage-south`、`save-areas`
  （`shift-south` 第 105 步是既有失败）
- 动了生成器或场景：`python tools/nextwandering/align.py --take antarctic --times 4,9,13,16,20,26,31,36`，
  长镜头不能变样

## S2-2 地图边界、车库与起点

- `gameplay.json` 的 `antarctic`：`bounds` 与 `map` 扩到 SCAD x −2100..2700、y −820..4700，`floorY` −200，
  `roamStart` 改为 `base`。
- 合同文件加 `garages`（`base` 为主车库、台地 `garage` 为第二车库），`FHaulBook` 读它；救援和坠井吊回送
  最近的已开放车库，改装仍在主车库。北区不写 `garages` 时行为不变。
- 单测：车库解析、最近车库选择、未开放车库跳过。
- 完成标准：南区从转运站开局；`B` 救援在盆地回转运站、在台地回调度站；北区回归不变。

## S2-3 场景：据点、障碍与车队

- `longtake_antarctic.scad` 新增一节，按 `wa_s1_site` / `WA_S1_HAIRPINS` 摆：转运站（车库棚、油岛、物资库）、
  02 站中继台、雪谷营地、天路关口、避险屋、冰川测量营；雪崩堆与残雪（`nw_state("pass_clear")`）、断涧
  钢桥（`nw_state("gully_bridge", "done")`，`deck = true`）、被困测量车与绞盘桩、冰瀑标桩、回头弯灯杆与
  路边标杆；各站 `nw_site` 和新货物 `nw_cargo`。
- 完成标准：长镜头不变样；自由相机勘路截图里每个站点可辨；场景加载无警告。

## S2-4 任务线、角色与配音来源

- `contracts_antarctic.json`：新货物 `charge`、`girder`、`poles`；新站点；四章 11 份新合同（含 `requires`、
  `fuelRequires`、`radio`、`story`、`chapter`）；班次必做清单；`area` 文案改为远征。
- `characters.json` 加马骁、老何、苏芮、彭工、阿吉；`voiceover.json` 加南区来源，
  `python tools/voiceover/vo.py check` 通过。
- 完成标准：合同书加载无错；每份合同的取货点和交付点都在路网上能到。

## S2-5 路网导航

- 新增 `World/RoadGraph.{hpp,cpp}`：读 `roads_antarctic.json`，端点与交叉成节点，Dijkstra 求路线；
  `FHaulWorld` 在合同文件带 `roads` 时用它填 `hud.Route` 和 `hud.RouteHint`（下个路口与路名）。
- 单测：建图、交叉点、断涧缺口在桥通前不连通、最短路。
- 完成标准：南区每份新合同 HUD 都有路线，桥未通时路线走冰川。

## S2-6 远征回归脚本

- 新增 `nextwandering-s1-skyroad`（清雪崩 → 架桥 → 避险屋，含一段实驾回头弯）、`nextwandering-s1-glacier`
  （测量 → 救援 → 标桩，含冰瀑下坡实驾）、`nextwandering-s1-garages`（两处车库救援与存读档）。
- 完成标准：三份脚本与原 S-1 回归全部通过，`gnb validate --lint` 无错。

## S2-7 文档收尾

- `docs/AGENT_GUIDE/NextWandering.md` 的地图与契约段、[南极货运地图设计](nextwandering-antarctic-haul-design.md)
  并入远征设计；`docs/README.md` 索引；删除本计划。
