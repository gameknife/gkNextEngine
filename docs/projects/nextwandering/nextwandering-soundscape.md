# NextWandering 氛围声与配乐

驾驶和步行时，耳边是随地形变化的风和工业站的机械声。配乐只在合适的时候出现：大部分时间安静，偶尔来一段慢速吉他，剧情推进时换成更有情绪的曲子，进车库换车库曲。

全部规则在 [soundscape.json](../../../assets/configs/nextwandering/soundscape.json)。改音量、曲目、情绪事件都不用改代码。

## 组成

| 层 | 内容 | 由什么驱动 |
|---|---|---|
| 环境床 | 6 条无缝循环：开阔风、强风、高处呼啸、工业站、冰面、车库 | 每帧测出的 6 个驱动量（下表），平滑过渡约 1 秒 |
| 点缀 | 6 组单次音：阵风、山脊阵风、金属吱嘎、站区阵风、远处金属呻吟、冰裂 | 同一组驱动量，按 `every` 区间随机间隔，随机挑一条（不连续重复） |
| 配乐 | 曲目（track）归入情绪（mood），情绪有优先级 | 时间节奏 + 游戏事件（cue） |
| 短乐句 | 开班、完成支线、完成主线、脱困 4 种 sting | 游戏事件 |

驱动量（0–1），在 `ShiftSoundscape.cpp` 里每帧测：

| 驱动 | 计算 |
|---|---|
| `outdoor` | 在外面就是 1 |
| `height` | 以全部站点的高度范围为尺度：从范围 40% 的高度开始，到最高站点以上 10 m 平滑升到 1；站点高差不足 20 m 时为 0 |
| `exposure` | `0.35 + 0.65 × height` |
| `industry` | 离最近站点（步行门口除外）半径外 20 m 内为 1，到 160 m 降到 0 |
| `ice` | 驾驶时接地轮里冰面（黑冰、裸冰）的比例；步行时脚下是冰为 1 |
| `garage` | 只在车库页为 1；在车库时其余驱动都为 0 |

坐在驾驶室视角时，室外环境床和点缀乘 `cabGain`（0.55）。

## 上下文

| 上下文 | 何时 | 环境 | 配乐 |
|---|---|---|---|
| `off` | 首页、长镜头、加载中 | 淡出 | 淡出，不起新曲 |
| `field` | 驾驶、步行 | 1.0 | 正常 |
| `map` | 轨道全图、北区调度台 | 0.6 | 正常，时钟照走 |
| `film` | 北区开场片 | 0.85 | 只放事件点的曲（开场曲） |
| `garage` | 车库页 | 车库床 | 车库曲循环 |
| `review` | 交班回看 | 0.55 | 0.9，不起新曲 |
| `menu` | 暂停菜单 | 0.45 | 0.6，不起新曲 |

## 配乐节奏

- 进入一班后先留 25–45 秒只有风声，再放第一首平静曲。
- 一首放完后静 80–170 秒再放下一首。7 首平静曲洗牌轮放，新一轮不会以上一轮的最后一首开头。
- 车被困或翻车（`NeedsSupport`）时平静曲 3 秒淡出，脱困 20 秒后才可能再起。困住超过 6 秒、脱困后又稳定 4 秒，播 `relief` 短乐句。
- 进车库：当前曲 3 秒淡出，换车库曲循环。出车库 1.5 秒淡出，20–40 秒后才回到平静曲。
- 电台对白播放时，配乐压到 40%、环境压到 72%，对白结束后约 1.3 秒恢复。短乐句播放时配乐压到 30%。
- 设置页 5、6 键分别开关背景音乐和环境音效（本次运行有效）。

## 情绪事件

游戏代码只发事件名（`soundscape_.Cue("...")`），事件对应什么在 JSON 的 `music.cues` 里：

| 事件 | 何时发 | 内容 |
|---|---|---|
| `prologue` | 开场片开始 | 开场曲（优先级 5） |
| `shiftStart` | 开班（无开场片时）、开场片结束 | 开班短乐句，只在无配乐时 |
| `contract` | 完成支线合同 | 任务短乐句 |
| `mainContract` | 完成本班必做合同 | 合同短乐句 |
| `done:<合同 id>` | 完成某合同 | 北区故事节点合同：10 秒后起剧情曲（优先级 3），正好铺在收尾电台下面 |
| `finale` | 本班全部完成 | 9 秒后起终曲（优先级 5） |
| `epilogue` | 远征全部完成 | 8 秒后起尾声曲（优先级 4） |
| `relief` | 脱困（见上） | 脱困短乐句，只在无配乐时 |

优先级低的请求不会打断高的（终曲放着时，后到的剧情曲请求作废）。事件在不允许放曲的上下文里最多等 6 秒。

加一个剧情节点：在 `cues` 里加 `"done:<合同 id>": {"mood": "story", "delay": 10}`。单元测试会核对每个 `done:` 后面的 id 都是 `contracts.json` 里真实存在的合同。

## 曲目

试听版的配乐用 SnowRunner 的 Kola 慢速吉他曲。按情绪选曲，依据是对整首曲子的亮度、起音密度和响度走向的分析：

| 情绪 | 曲目（导出文件名） | 理由 |
|---|---|---|
| `calm` ×7 | kola_day__2/3/4、kola_morning__2/3/4、kola_evening__1 | 起伏小，适合长时间驾驶的背景 |
| `prologue` | kola_evening__2 | 全组最暗、最稀疏，配开场的失联与出发 |
| `story` | kola_night__2、kola_day__1 | night__2 有全组最大的情绪高点；day__1 开头近乎无声、动态最宽，适合在收尾电台下面慢慢起来 |
| `finale` | kola_night__1 | 最慢，6 分钟里从 −20 dB 一路推到 −12 dB |
| `epilogue` | kola_morning__1 | 最亮最响，作为整段远征结束后的释放 |
| `garage` | garage_kola | 原作的车库曲 |
| 短乐句 | jingle_kola_level_intro / task / contract / watchtower | 开班 / 支线 / 主线 / 脱困 |

## 素材来源与版权

本仓库公开，SnowRunner 音频是第三方素材，不能提交，也不能进发行包。做法和驾驶声音的本机试听一致：

- **试听文件**：`python tools/nextwandering/soundscape.py import --source <导出目录>`，导出目录下应有 `SnowRunner_环境氛围音效/` 和 `SnowRunner_背景音乐/`。脚本切无缝循环（2 秒等功率交叉淡化）、裁点缀音、统一响度，写进 `out/build/<preset>/local/nextwandering/soundscape/`（git 忽略），并写一份 `SOURCE.json` 记录来源。`status` 查看每个运行根目录找得到哪些文件，`clean` 删除试听文件。导入后重启游戏才会重新查找。
- **原创兜底**：`python tools/nextwandering/soundscape.py synth` 合成两条滤波噪声风声（`amb/wind_open.wav`、`amb/wind_strong.wav`），已提交。没有试听文件时只有这两条环境床，没有配乐。
- 游戏按文件名先找 `local/…/soundscape/`，再找 `assets/sounds/nextwandering/soundscape/`。**NextWanderingNorth（原创北区样板）不读试听文件**，只用原创声音，和它的驾驶声音规则一样。
- 发行包要有配乐，需要换成有授权的曲子：放进 `assets/sounds/nextwandering/soundscape/music/`，文件名同 JSON。

响度：环境床 −26 LUFS，点缀 −22，配乐和短乐句 −18（对白约 −19，驾驶 idle 约 −18）。循环轨用 32 kHz 16 位 PCM WAV（MP3 不能无缝循环，引擎未编入 FLAC 解码），配乐和点缀用 MP3。

## 代码与验证

- 混音和配乐导演：[World/Soundscape.hpp](../../../src/Application/Game/NextWandering/World/Soundscape.hpp)，不依赖引擎，经 `ISoundOut` 出声，单元测试用假输出驱动。
- 游戏接入：[ShiftSoundscape.cpp](../../../src/Application/Game/NextWandering/ShiftSoundscape.cpp)（上下文、驱动量、脱困判断），每帧在 `OnTick` 开头调用，暂停页也在跑。
- 引擎：`NextAudio::SetSoundVolume`（只改音量，不重启、不改循环）和 `GetSoundLength`，配乐淡入淡出依赖它们。
- CVar：`nw.music`、`nw.ambience`（开关），`nw.musicVolume`、`nw.ambienceVolume`（0–2）。
- 查询：`game.soundContext`、`game.musicMood`、`game.musicTrack`、`game.stingPlaying`、`game.ambienceBeds`、`game.ambienceLevel`。启动日志 `[NextWandering] soundscape: N/6 ambience beds, M/13 music tracks` 说明找到了多少文件。
- 单元测试：`gkNextUnitTests "[NextWandering]"` 里的 soundscape 三条（配置与合同 id、试听/原创选择、配乐导演全流程）。
- 回归脚本：`.\gnb.bat validate --script assets/agentscripts/nextwandering-soundscape.agentscript.json`，只断言没有试听文件也成立的部分（上下文切换、风声起落、关闭配乐）。

自动验证听不到声音。音量、曲目分配和情绪时机要人在游戏里听过再调 JSON。

### N-017 驾驶试听

在本地执行 `python tools/nextwandering/vehicle_audio.py --source "<驾驶音效目录>" --runtime-root out/build/windows`。源目录下应有 `trucks/`，脚本依赖 NumPy。重启后进入远征，日志中的 `NextWandering drive audio` 会列出车型和当前怠速文件。

SC-04 采用 Wrangler，LT-06 采用 Loadstar 1700，分别混合怠速、低转负荷和高转。CN171 保留原有行驶录音，启停用 Azov 4220。换挡、四驱、差速锁和手刹按车辆实际状态变化触发。KRS 58 的吊机声跟随作业时长。关闭 `nw.driveAudio` 可静音驾驶循环并停止触发机械声。

试听文件仅保存在运行根目录的 `local/nextwandering/vehicles/`，不加入公开仓库和发行包。没有本地录音时会沿用原有行驶音轨，缺少的机械音效跳过。
