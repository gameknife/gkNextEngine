---
title: "NextWandering 货运任务地图实施计划（W5）"
category: plan
status: 进行中
owner: NextWandering
created: 2026-12-05
last_updated: 2026-12-05
---

# NextWandering 货运任务地图实施计划（W5）

设计见 [nextwandering-haul-design.md](nextwandering-haul-design.md)。一步一个提交，提交信息带任务编号。

## W5-1 场景：地点、路线、货物与世界状态节点

- `kit_wandering.scad`：`we_part_flint_core` 的矿石与火石芯拆成子模块 `we_part_ore_load`（几何不变）。
- `longtake_surface.scad`：
  - 地形：冰蚀沟加深到 6.5 m；车库、装车站、仓库、观测站的 pad；车库与仓库支路；西脊盘山路。
  - 删掉两段冰高架；断桥 `nw_state(west_bridge, pending)` 残骸 + `nw_state(west_bridge, done)` 新钢桥。
  - 车库、装车站、仓库、观测站、中继台加油站、倒塔/立塔、抛锚车、路标杆。
  - 9 个 `nw_site`、10 件 `nw_cargo`。
- 完成标准：`gnb build NextWandering` 后游戏加载 0 warning；`gnb build ScadCatalog` + `gnb scad catalog`
  无新 warning；地点高度探针确认 pad 平整、盘山路坡度 ≤ 12°；`align.py` 第 1、2 拍画面无新物体。

## W5-2 货运逻辑 `FHaulBook`

- 纯逻辑类 + `contracts.json` 读取，替换 `FFlintMission`（删除其源文件与单测）。
- 完成标准：`gnb build gkNextUnitTests`，`gkNextUnitTests "[NextWandering]"` 全过（新增合同、装卸、易碎、救援用例）。

## W5-3 接入游戏 `FHaulWorld`

- 节点绑定、货物道具摆放、世界状态与碰撞体切换、加油点、信标；下车留车、换车停车、每车油量；
  载重对油耗与雪阻的影响；`T` / `B` / `J`；`deck = true` 结构表面。
- 完成标准：`gnb build NextWandering`；原 smoke 脚本通过。

## W5-4 HUD、全图、agent 查询与任务 smoke

- 合同面板、装卸提示、目标世界标记、`M` 全图；`game.contracts*` / `game.bay*` / `game.nearSite` 查询；
  `nw.debugWarp`。
- 新增 `nextwandering-haul.agentscript.json`。
- 完成标准：`gnb validate --lint`；两个 NextWandering 脚本通过；截图人工检查 HUD 与全图。

## W5-5 文档收尾

- 更新 `AGENT_GUIDE/NextWandering.md`（键位、契约、查询）与 MVP 设计的相关段落；设计文档状态改为已实施；删除本 plan。
