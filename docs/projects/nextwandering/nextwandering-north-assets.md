# 北风线 · 原创北区样板资产记录

[开发计划](nextwandering-indie-plan.md) · [产品边界](nextwandering-indie-design.md#6-公开版本与现有演示分开) · [启动方法](../../AGENT_GUIDE/NextWandering.md#原创北区样板-nw-08)

## 本轮要回答的问题

玩家能否认出重载车与空车，看懂橙色路标、卸料圈和气象站亮灯的关系，并能从交班镜头辨认刚才抵达的地点？本轮只做一辆车、两个站点、280 米路和一次交付。没有验证多单节奏、存档、完整发行包或品牌可用性。

`NextWanderingNorth` 通过 `NW_NORTH_SAMPLE` 固定入口。两个目标仍共享 C++ 源文件和开发目录。地面复用车辆、货舱、站点、补给、雪地、相机与 UI 绘制。演示独占选图、轨道地图、人物、原镜头轨迹、配乐、本地录音覆盖、热重建和调试传送。打包时还要检查二进制、运行库及松散文件，不能直接发布开发目录。

## 资产与优先级

| 顺序 | 类别与当前来源 | 后续每件估算（人日） | 放行条件 |
| --- | --- | --- | --- |
| 1 | [R8-04](../../../assets/scad/source/frostline/carrier.scad) 新绘短头橙色车、双进气管、低斗、八轮和散料 | 外观精修 2–4，驾驶舱另计 2–3 | 轮轴与碰撞对位，远处读得出装载状态。当前只开放外部视角 |
| 2 | [风标站与堆场](../../../assets/scad/source/frostline/station.scad) 程序几何、材质色和发光窗，无外部模型贴图 | 双态站 1–2，堆场 0.5–1 | 从驾驶位和回看位可见通电前后变化，停在圈内不会被恢复物挤压 |
| 3 | [雪道](../../../assets/scad/source/frostline/relay.scad) 与松林、玄武岩地貌 | 每 300 米 0.5–1，桥或特殊路况另计 | 验证重车直行、转向、制停和路肩净空 |
| 4 | [配置与任务](../../../assets/configs/frostline/jobs.json)、地面调度台、交班报告、站区回看 | 每单含现场机位 0.5–1 | 北风线、霜岭气象网、FR-08 与 R8-04 都是工作名。对外名称、车标、图标、截图和视频需再核 |
| 5 | [驾驶音效生成器](../../../tools/nextwandering/drive_audio.py) 合成 WAV，样板驾驶循环增益乘 0.42 | 新录或委托一套 2–4，混音另计 1 | 试听发动机负载、制动及不同地表，保存源工程、录音和授权记录 |
| 发布前阻塞 | 引擎 HDR 目录、Roboto Regular / BoldCondensed、DroidSansFallback、Font Awesome 三个字库和运行库 | 每组核验 0.5–1，重做另估 | 补齐来源、版本、许可和署名，未核验项移除或替换 |

以上按本轮完成的部件拆分估算，包含接入与自测，未独立计时。用下一件同类资产的实耗校准。先验证轮廓、道路可读性与作业反馈，再批量制作南区资产。

## 复核方法

从仓库根目录运行，先构建样板。每趟用新文件，因为追踪器会追加记录。

```powershell
$f = "assets/agentscripts/nextwandering-north-relay.agentscript.json"
$trace = Join-Path $PWD ("out/north-" + [guid]::NewGuid() + ".txt")
.\gnb.bat validate --lint $f
.\gnb.bat validate --script $f -- --asset-trace $trace
python tools/nextwandering/check_north.py $trace --stage
```

Windows 下 `--stage` 会在 `out/build` 创建独立测试目录，复制当前样板程序、同目录 DLL、追踪的 shader 和核对表里的松散资源。继续运行输出的 `gnb.bat --preset ... validate` 命令。只审追踪记录时省略 `--stage`。这里仍沿用开发 DLL，不能据此确定发布依赖。

脚本检查开局满载、调度台、演示键隔离，通过 W 和 S 到站，T 交付后检查货斗、合同和补给，再播完回看返回驾驶。查看 `fr_start / fr_arrival / fr_lit / fr_report / fr_tower`。

[检查器](../../../tools/nextwandering/check_north.py)核对成功解析的资源、SCAD 引用和字库文件。引擎启动会枚举 11 个 HDR 路径，仓库松散文件只有 river_road_2 和 std_env，其余需结合可选包检查。地面还用引擎 gk_texgraph、公用 shader 和默认配置。追踪仅记录 assets 下成功解析的路径，无法证明本地路径、全部字体或运行库已隔离。另用独立目录复跑，排除原演示 SCAD、旧配置、角色与地球底图、external/nextwandering_ref、local 目录和 longtake 配乐。隔离环境缺少可选 HDR 时引擎使用占位环境，光照可能与开发目录有差异。完整候选包在 NW-12 核验。

## 2026-12-12 验证记录

- Windows 开发目录连续三趟通过，每趟 52 步，追踪到 85 条不同路径。没有使用调试传送。
- 隔离目录通过同一脚本，追踪到 76 条路径。差异是 9 个可选 HDR。另一次隔离复测在出发前增加 B 救援、确认空斗、堆场按 T 重新装满，随后走完交班，共 59 步通过。
- 负例在追踪文件副本中加入旧演示 SCAD，检查器按预期拒绝。人工验收仍要确认驾驶手感、站点反馈和机位，尤其是轻微方向修正退出时是否自然。
