# S-1 南极远征实施计划

设计见 [S-1 南极远征](nextwandering-s1-expedition-design.md)。S2-1（生成器：地貌、路网、导航路网）、S2-2（边界、双车库与起点）、S2-3/S2-4（据点、障碍与四章任务线，两步合成一个提交：场景里的 `nw_state` 引用未知合同不会绑定，场景和合同书必须一起落地）已合入。一步一个提交，提交信息带编号（如
`NextWandering: ... (S2-2)`）。每步合入前都要跑：

- `.\gnb.bat build NextWandering`（改了 `World/` 或单测的步骤加 `gkNextUnitTests`，再跑
  `gkNextUnitTests "[NextWandering]"`）
- 原 S-1 回归：`antarctic-haul`、`antarctic-smoke`、`south-solo`、`semi-south`、`garage-south`、`save-areas`
  （`shift-south` 第 105 步是既有失败）；动了共用代码再跑北区 `garage`、`rescue`、`fleet`、`haul`、`smoke`
- 动了生成器或场景：`python tools/nextwandering/align.py --take antarctic --times 4,9,13,16,20,26,31,36`，
  长镜头不能变样

## S2-5 路网导航

- 新增 `World/RoadGraph.{hpp,cpp}`：读 `roads_antarctic.json`，端点与交叉成节点，Dijkstra 求路线；
  `FHaulWorld` 在合同文件带 `roads` 时用它填 `hud.Route` 和 `hud.RouteHint`（下个路口与路名）。
- 单测：建图、交叉点、断涧缺口在桥通前不连通、最短路。
- 完成标准：南区每份新合同 HUD 都有路线，桥未通时路线走冰川。

## S2-6 远征回归脚本与班次

- `nextwandering-s1-chapters`（传送跑完 9 份新合同）已在。再补 `nextwandering-s1-drive`（天路两道回头弯
  与冰瀑下坡的实驾段）、`nextwandering-s1-garages`（两处车库救援与存读档）。
- 班次必做改为设计 §6 的远征清单，同步 `shift-south`、`south-solo`、单测 "South shift permits relay…"
  （`RequiredCount() == 4`），HUD 的"两翼接力"改名。
- 完成标准：新脚本与原 S-1 回归全部通过，`gnb validate --lint` 无错。

## S2-7 文档收尾

- `docs/AGENT_GUIDE/NextWandering.md` 的地图与契约段、[南极货运地图设计](nextwandering-antarctic-haul-design.md)
  并入远征设计；`docs/README.md` 索引；删除本计划。
