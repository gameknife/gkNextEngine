---
title: "NextWandering UI 重设计计划"
category: plan
status: 实施中
owner: NextWandering
created: 2026-12-08
last_updated: 2026-12-08
---

# NextWandering UI 重设计计划

设计见 [nextwandering-ui-design.md](nextwandering-ui-design.md)。一步一个提交，提交信息带编号（如
`nextwandering: ui kit (W7-1)`）。每步合入前都要：

- `./gnb.sh build NextWandering`（改到单测源时加 `gkNextUnitTests`，并跑 `gkNextUnitTests "[NextWandering]"`）
- `gnb validate --script assets/agentscripts/nextwandering-haul.agentscript.json` 与 `nextwandering-smoke`
- 看该步涉及界面的截图（haul 脚本已覆盖驾驶、站点提示、全图；新增界面加截图步骤）

| 编号 | 内容 | 完成标准 |
| --- | --- | --- |
| W7-1 | UI kit：`UI/Kit/` 主题 token、`OnInitUI` 字体（Body/Bold/Heading/Numeral/Caption + CJK 字形范围）、切角底板、分段条、键帽、标题、警示横幅、`FUiAnim`、`FNotificationFeed`；开发信息移入 `nw.debugHud` | 旧界面改用 kit 的颜色和字体后能编译运行；`nw.debugHud=1` 显示原左上信息，默认不显示 |
| W7-2 | 驾驶 / 步行 HUD：追踪合同、罗盘条、车辆状态、驾驶仪表、交互提示、绞盘提示、越界横幅、通知与合同完成横幅、`F1` 键位表 | 驾驶、步行、站点圈内、绞盘挂钩、合同完成各有截图，信息与旧 HUD 等价 |
| W7-3 | 电影模式：遮幅内时间轴与键帽提示（有输入 / 暂停时出现，3 s 后淡出），标题牌换字体 | 长镜头播放中无多余 UI；暂停截图显示时间轴 |
| W7-4 | 管理主界面外壳：顶栏 + 页签、左栏 / 右栏 ImGui 窗口、站点类别图标、地图点选与悬停、`FHudActions` 回传、`FMapConsoleState`；`contracts.json` 站点加 `kind`/`code` | 鼠标点站点能选中并显示占位详情卡；拖动地图不被面板吃掉，面板上点击不拖动地图 |
| W7-5 | 合同板与车队：合同卡片 / 详情 / 追踪、选中合同高亮站点和航线；车队列表 / 镜头飞到车 / 驾驶这台 | 脚本：打开全图 → 选合同 → 追踪变化；选车 → 驾驶这台 → 模式为 `drive` 且是那台车 |
| W7-6 | 站点信息卡与 N-017 全局进度：供需、交付进度、世界变化、加油状态；`systems` 数据与进度环 | 站点卡截图；`n017Progress` 查询随交付变化 |
| W7-7 | 收尾：agent 查询（`mapTab` / `mapSelected` / `n017Progress`）写进 AGENT_GUIDE，设计文档定稿，删除本计划 | 文档与代码一致；本文件删除 |
