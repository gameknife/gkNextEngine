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

## W5-4 HUD、全图、agent 查询与任务 smoke

- 合同面板、装卸提示、目标世界标记、`M` 全图；`game.contracts*` / `game.bay*` / `game.nearSite` 查询；
  `nw.debugWarp`。
- 新增 `nextwandering-haul.agentscript.json`。
- 完成标准：`gnb validate --lint`；两个 NextWandering 脚本通过；截图人工检查 HUD 与全图。

## W5-5 文档收尾

- 更新 `AGENT_GUIDE/NextWandering.md`（键位、契约、查询）与 MVP 设计的相关段落；设计文档状态改为已实施；删除本 plan。
