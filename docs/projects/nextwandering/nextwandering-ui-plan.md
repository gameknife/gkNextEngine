---
title: "NextWandering UI 重设计计划"
category: plan
status: 实施中
owner: NextWandering
created: 2026-12-08
last_updated: 2026-12-08
---

# NextWandering UI 重设计计划

设计见 [nextwandering-ui-design.md](nextwandering-ui-design.md)。W7-1（UI kit）、W7-2（驾驶 / 步行 HUD）、W7-3（电影模式）、W7-4（管理主界面外壳）、W7-5（合同追踪与车队）已完成。一步一个提交，提交信息带编号（如
`nextwandering: ui kit (W7-1)`）。每步合入前都要：

- `./gnb.sh build NextWandering`（改到单测源时加 `gkNextUnitTests`，并跑 `gkNextUnitTests "[NextWandering]"`）
- `gnb validate --script assets/agentscripts/nextwandering-haul.agentscript.json`、`nextwandering-smoke` 与
  `nextwandering-console`（管理主界面；W7-5 / W7-6 往里加步骤）
- 看该步涉及界面的截图（haul 脚本已覆盖驾驶、站点提示、全图；新增界面加截图步骤）

| 编号 | 内容 | 完成标准 |
| --- | --- | --- |
| W7-6 | 站点信息卡与 N-017 全局进度：供需、交付进度、世界变化、加油状态，站点卡加"设为目标"（`Enter` 同）；`systems` 数据与进度环 | 站点卡截图；`n017Progress` 查询随交付变化 |
| W7-7 | 收尾：agent 查询（`mapTab` / `mapSelected` / `n017Progress`）写进 AGENT_GUIDE，设计文档定稿，删除本计划 | 文档与代码一致；本文件删除 |
