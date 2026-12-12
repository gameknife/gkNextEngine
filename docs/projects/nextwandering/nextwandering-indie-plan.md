---
title: "NextWandering 独立游戏开发计划"
category: project
status: 试驾中
owner: NextWandering
created: 2026-12-12
last_updated: 2026-12-12
---

# NextWandering 独立游戏开发计划

[产品设计与契约](nextwandering-indie-design.md) · [现行实现](../../AGENT_GUIDE/NextWandering.md) · [验证命令见文末](#验证清单)

**当前验收点是 NW-08 原创北区样板。** NW-07 按站续玩已验收。NW-06 按决定跳过，仍缺新玩家盲测数据。

1. 运行 `NextWanderingNorth`，直接在满载的 R8-04 上出发。按 M 看调度台，确认能从车位、货物和站名判断往哪开。
2. 沿橙色路标向东行驶 280 米，S 停稳，T 卸货。核对空斗、站内亮灯和补给开放。按 Enter 查看交班，再按 Enter 回看，Esc 返回驾驶。
3. 判断车身轮廓、站点变化和回看机位能否独立表达运输成果。样板单趟运行，不读写原版班次。详见[资产边界与制作估算](nextwandering-north-assets.md)。
4. 通过后进入 NW-09。原版存档路径和隔离测试见[开发指南](../../AGENT_GUIDE/NextWandering.md#按站存档与验证)。

随后按门槛逐段投入。公开版本按原创内容规划，不以取得现有演示的发布授权为前提。

| 阶段 | 决策 | 初估人日 |
| --- | --- | --- |
| A · 北区原型 | 玩家会不会主动用自己修的桥，能否独立交一单 | 5.5–11，含第一次实路检查 |
| B · 可恢复试玩 | 退出、坏档、换车和换区后是否仍能放心继续 | 8–13 |
| C · 双区成品 | 同一套系统能否支持两种不同的运输决策 | 6–10，另计原创资产制作 |
| D · 候选包 | 在目标设备和干净安装环境中能否稳定交付 | 6–11，另计硬件适配和缺陷返工 |

以上按一名熟悉该仓库的开发者估算，包含任务内自测。试玩招募、外部审批、音画资产生产与渠道接入未计入。
美术按北区样板拆件估算，第二件同类资产完成后校准。任一关未通过，先修该关最早出现的阻塞点。
编号对应独立可验收的改动。每项末尾的字母指向文末检查，完成即移除，所有工作结束后将稳定约定并入设计或指南并删除本计划。

## B · 让试玩能被放心关掉

### NW-09　暂停、救援和退出　2–3 日

- 接入继续、工区选择、按键表、设置和保存状态。暂停参考 [NextAstrobot 的流程](../../../src/Application/Game/NextAstrobot/NextAstrobotGameInstance.cpp)
  同步控制应用更新与 `NextPhysics::SetPaused`。确认有损救援，交班与切区先检查保存结果。
- **完成**　坡上、绞盘中、全图和失焦分别验证。暂停 30 秒车位、油量、货物不变。恢复无残留油门。
  加载和写盘失败可返回或重试。新增 `nextwandering-pause`，检查 **V、H**。

## C · 两个工区各有一道难题

### NW-10　南区接力　3–5 日

- 按设计 §3.3 接入四单。修正散装料显示，确保南区仍空车起步。保留已有矿道车流与井沿护栏。
  在东翼交货后，按实际车况推荐西翼空车。完成原创井沿灯带镜头。
- **完成**　用两台车接力与一台车往返都能收工。验证先做第二环再出渣、先做支线、装满 4 格后换车。
  检查渣土外观由空到满再清空。新增 `nextwandering-shift-south`。检查 **U、V、H**。

### NW-11　双区交班与自由委托　3–5 日

- 完成原创内容替换与调度文字，核对合同承诺和现场变化。首区完成推荐另一区，两区收工后保留全清和回看入口。
  把两区默认顺序全清、只做 7 份关键合同、跨区中断三种路径固化为回归脚本。
- **完成**　南区先开和北区先开都能看总览。3/11 和 4/8 已可通关，11/11 和 8/8 另有完工记录。
  两区不会串货、串车、串解锁。暂缓所有新车型、新地图与经济系统。检查 **U、V、H**。

## D · 候选包

### NW-12　独立预设和干净安装　2–4 日

- 按设计 §6 新增独立预设和发布配置。验证两图的入口、地形、依赖库与可选资源，生成包含来源和用途的交付清单。
  检查[现有发布工具](../../../tools/gnb/internal/packager/packager.go)自动收集的文件，避免夹带无关内容。
- **完成**　从解包目录离线启动，换工作目录后仍能在普通用户权限下完成两区、保存、退出、再加载。
  无工程目录、无本地 WAV、无调试入口依赖。默认预设和其他游戏的发布物不变。检查 **D、P、H**。

### NW-13　兼容性、性能和回归稳定性　2–4 日

- 首轮选择一台支持硬件光追的 Windows PC 和一台关闭硬件光追的对照机，记录真实硬件、驱动、渲染路径与分辨率。
  现有 Windows 默认请求 PathTracing 与 DLSS-RR，验证降档路径。基准路线含北区雪沟、南区环道车流、全图升降、
  交班镜头与连续切区。记录冷启动、热启动和按场景分开的帧时间。
- 排查 `nextwandering-wheel-tracks` 黑冰段的间歇失败。`game.wheelTrackTiles` 读整张车辙图集。
  [Record](../../../src/Application/Game/NextWandering/World/WheelTracks.cpp) 在传送时重置轮迹连续性，图集仍保留。
  分别采样上车、传送前后、冰面起止的计数与各轮着地点。分清已有印迹和本段新印迹，再修场景、逻辑或断言。
- **完成**　建议最低档 1080p 输出、稳定驾驶段帧时间 P95 ≤ 33.3 ms，选图到可驾驶冷启 ≤ 45 秒，
  连续换区 10 次不崩溃、无持续资源增长。未达标优先减少远景和非交互负载，依据实测确定最低配置。
  原车辙用例连续通过 5 次且保留黑冰不新增印迹的检验。检查 **U、V、H、P**。

### NW-14　发布前复测　2–3 日

- 用候选包复跑一次全流程盲测，覆盖第一次接触、跨天续玩、救援、两区收工、旧档升级和全清。
  完成按键与设置说明、制作名单、版本说明、来源与授权核对、已知问题和回退包。
- **完成**　至少 4/5 新玩家能独立首交，至少 3/5 完成北区并自主尝试南区。所有关键路线有无传送实驾记录。
  崩溃、丢档、无法通关、资产来源不清、干净机缺依赖任一未清零都不对外发包。
  检查 **D、U、V、H、P**。通过后进入人工发布决策。

## 验证清单

**D · 文档与数据。** 运行 `git diff --check`，检查相对链接、字段名和实际包清单。仅文档改动无需 C++ 构建。
涉及合同或场景数据时，再过对应的 U 和 V。所有命令从仓库根目录串行执行。

**U · 合同与状态单测。** 应用通过 glob 收源，[测试目标](../../../src/Tests/CMakeLists.txt) 单独列源。
新源文件未被收录时才重新配置。

```powershell
.\gnb.bat build NextWandering gkNextUnitTests
.\out\build\windows\bin\gkNextUnitTests.exe "[NextWandering]"
```

**V · 游戏与交互回归。** 界面源码新增中文时先跑 `python tools/nextwandering/ui_glyphs.py`，再构建。
已按 U 构建同一版本时跳过重复构建。写脚本前看[字段表](../../guides/agentscript-reference.md)。
计划中的新脚本随任务添加，当前用 `--all` 跑已有集合。

```powershell
.\gnb.bat build NextWandering
.\gnb.bat validate --lint
.\gnb.bat validate --all --target NextWandering
python tools/nextwandering/verify_save.py
```

- 检查两图 `committed scene`。复用 `game.tracked / nextStop / completed / bayCargo / fuelOpen / areaProgress`。
  班次与读档可查 `game.requiredDone / shiftComplete / pendingResult / saveStatus / resumeSite / resumed / hopperVisible`。显式传场景的演示测试保留原语义，新流程从首页或产品入口测试。
- 允许用 `nw.debugWarp` 覆盖货运状态组合，不能据此判定路线能开、耗时合理。保留原有西沟绞盘、
  实过钢桥、井沿护栏、车辙、镜头与 UI 用例。新增跨进程存档检查须隔离测试档，结束后核对正式档未被改写。

**H · 实驾和盲测。** 开发版用 `.\gnb.bat run NextWandering`，候选版从解包后的 exe 启动。
不传场景、不传送、不无限油。记录版本、硬件、工区、首次可控与交货时刻、路线、救援、人工提示和退出原因。
看一次 1280×720 与高 DPI 的提示遮挡、按键焦点和缺字。真实 DLSS 另走正常可见窗口并检查激活日志。
隐藏验证不能证明其生效。每次盲测把未完成者也计入分母。

**P · 包验证。** 下列为 NW-12 新增 `nextwandering` 预设后的目标命令，当前仓库还不能直接用。
在独立发布构建目录收集并合并双区运行追踪，按实际文件表复核。若预设实现涉及 Go，在
`tools/gnb` 下跑 `go test ./internal/packager ./cmd/gnb`。NW-08 只需对样板做依赖审查。

```powershell
.\gnb.bat build --tracy=off NextWandering Packager
.\gnb.bat package windows --package-preset nextwandering --asset-trace out/nextwandering/release/assets.txt --version rc1
```

核对归档清单、运行时 manifest 与实际解包内容。在没有源码、开发缓存和可选资源的环境中执行 H。
每个候选版本保留构建标识、可复现的测试结果及对应的前一版恢复办法。
