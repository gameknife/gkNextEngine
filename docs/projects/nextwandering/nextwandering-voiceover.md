# NextWandering 对白配音流程

北区故事的 82 句对白（开场片、合同电台、交班报告、收尾）要配上语音。流程默认由 **Gemini TTS** 统一完成：
先为每个人物设计并锁定音色，再用同一套音色按每句的情绪与表演指示渲染台词；同时保留本地 **Qwen3-TTS** 克隆链路
（以 Gemini 生成的参考音频作母带），方便离线或大批量低成本扩展。
工具是 [`tools/voiceover/vo.py`](../../../tools/voiceover/vo.py)，只依赖 NumPy；本地模型跑在各自的 `.venv` 里。

```
characters.json ──design──▶ Gemini Voice design ──pick──▶ voice_… id ──(可选 reference)──▶ vo_refs/<人物>.wav
                                                             │                                  │（本地克隆）
contracts.json 里的台词 ──check──▶ 校验 + 台本 ──render──▶ Gemini（默认）/ Qwen3-TTS ──▶ raw ──post──▶ vo/<id>.wav
```

为什么分两段：Gemini 擅长从一句描述“造”出一个有辨识度的声音，但 82 句全走云端既贵又难复现；本地零样本模型
克隆一段参考音频的音色很稳，情绪可控，改一句只重渲一句。参考音频是两段之间唯一的接口，提交进仓库，它就是
人物声音的“母带”。

## 1. 数据

### 1.1 人物：[`characters.json`](../../../assets/configs/nextwandering/characters.json)

| 字段 | 用途 |
|---|---|
| `id` | `speaker` 引用的人物 id，lower_snake_case |
| `name`、`labels` | 显示名；`labels` 是对白 `who` 允许的字幕名（宋知微断电时显示“西脊观测站”，旁白是 `""`） |
| `role`、`gender`、`age`、`profile`、`personality`、`speech` | 人物画像，给人看、也给写台词的人对口径 |
| `voice.brief` | 中文音色描述，给人看 |
| `voice.design` | 交给 Gemini Voice design 的描述：英文 1–2 句，只写不变的特征（年龄、性别、音色、口音、基础语态） |
| `voice.gender`、`voice.pitch` | Voice design 的性别；pitch 只给占位音用 |
| `voice.reference.text` / `.style` | 用定好的音色读一遍得到参考音频：10–18 秒、角色常态、情绪平稳，不用剧本原句 |

情绪不写进 `design`：Gemini 文档明确建议把不变的嗓音放在 Voice design，把逐句情绪放在 `style`，否则音色漂移。

### 1.2 台词：`contracts.json` 里的每一句

原来的 `["老周", "台词"]` 换成对象，游戏读 `who` / `text` / `if`（`HaulBook.cpp` 的 `JsonLines` 本来就认对象形式），
配音流程读其余字段：

```json
{ "id": "patrol_start_02", "speaker": "lao_zhou", "who": "老周", "emotion": "焦虑压在平静底下，语速略快",
  "text": "小林那辆车的应答器还在响，就是太弱。往堆场东南开，靠近了检测仪会叫。" }
```

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | 是 | 全项目唯一，也是音频文件名。约定 `<合同>_<start|done>_<nn>`、`prologue_<nn>`、`finale_<nn>`、`epilogue_<nn>`；**定了就不改**，插新句子用新编号，不重排 |
| `speaker` | 是 | `characters.json` 的人物 id（决定声音） |
| `who` | 旁白以外 | 字幕上的名字（决定显示），必须在该人物的 `labels` 里。显示名留在合同文件里，是因为 UI 字体的字形表从这里收集 |
| `emotion` | 是 | 这一句的情绪，中文短语。Gemini 当 `style`，CosyVoice 拼进指令 |
| `direction` | 否 | 情境与表演指示（“信号极差，每个省略号处停顿”）；只有 Gemini 后端读，本地模型不读，留给人工复听对照 |
| `channel` | 否 | 后期声道：`radio`（默认，对讲机）、`radio_weak`（断续信号）、`clean`（旁白、当面说话） |
| `say` | 否 | 读法与字幕不同时写：`N-017` → `N零一七`，`CN171-07` → 赵师傅读 `CN幺七幺洞拐`。可带 Gemini 行内标签（`<sigh>`、`<short pause>`），本地模型渲染前会去掉 |
| `intensity` | 否 | 0–1，保留的逐句情绪强度覆盖字段（默认 `render.emoAlpha`） |
| `seed` | 否 | 整数，换一条 take：参数都满意、只是这一遍读得不好时 +1 重渲 |
| `if` | 否 | 原有含义：该合同完成才播 |

`vo.py check` 会在字幕里出现字母或数字却没写 `say` 时警告——这是 TTS 最常读错的地方。

### 1.3 流程配置与产物

| 文件 | 内容 | 提交 |
|---|---|---|
| [`voiceover.json`](../../../assets/configs/nextwandering/voiceover.json) | 数据源、输出位置、Gemini 模型、渲染参数、各后端路径、声道预设 | 是 |
| `assets/configs/nextwandering/voices.lock.json` | 工具写：每个人物的候选音色、选定的 `voice_…` id、参考音频的 hash | 是 |
| `assets/sounds/nextwandering/vo/manifest.json` | 成品台词清单（文件名、时长、后端、缓存 key） | 是 |
| `assets/sounds/nextwandering/vo/<id>.mp3`、`vo_refs/<人物>.wav` | 音频二进制成品（MP3）与参考母带（WAV），与驾驶/环境音频统一打包到 `assets/paks/nextwandering-audio.pak`，通过 `gnb paks fetch nextwandering-audio` 分发 | 否（走 pak） |
| `out/vo/nextwandering/` | 台本（`script.md` / `script.json`）、试音样本、raw 缓存、任务文件 | 否 |

打包命令：`.\gnb.bat build Packager` 后运行 `powershell -ExecutionPolicy Bypass -File tools\nextwandering-audio-pak\build-nextwandering-audio-pak.ps1`，上传用 `.\gnb.bat paks publish nextwandering-audio`。

## 2. 操作

```powershell
$env:GEMINI_API_KEY = "<key>"           # 只在 design / reference / gemini 后端用到
python tools/voiceover/vo.py check      # 校验 + 生成台本 out/vo/nextwandering/script.md
python tools/voiceover/vo.py design     # 每个人物 2 个试音 take（--takes N、--more 追加）
python tools/voiceover/vo.py pick lao_zhou 2
python tools/voiceover/vo.py reference  # 用选定音色读 reference.text → vo_refs/
python tools/voiceover/vo.py render --dry-run
python tools/voiceover/vo.py render     # 默认 gemini；--backend qwen3tts 走本地，--only / --speaker 可筛选
python tools/voiceover/vo.py status
```

1. **选角**：`design` 对每个人物调用 `POST /v1beta/voices`（`type: "prompted"`），拿到一个持久的 `voice_…` id
   和一段试听样本（`out/vo/.../design/<人物>/take<n>.wav`）。听完用 `pick` 选定；不满意就改 `voice.design`
   再 `design`（改过描述后旧 take 不算数）。也可以在 AI Studio 的 Voice Design 里调好，再 `pick <人物> voice_…`
   直接填 id。设计音色每个项目上限 200 个，一年不用自动删除。
2. **参考音频**：`reference` 用选定音色、以 `reference.style` 读 `reference.text`，裁静音、响度归一后写进
   `vo_refs/`。时长不在 6–20 秒时会提示。
3. **渲染**：`render` 对每句算一个 key（读的文字、情绪、强度、参考音频 hash、后端与模型参数、种子），和
   `out/vo/.../raw/<id>.json` 不同才重渲。改一句台词或一个情绪，只重渲那一句；换了参考音频，那个人物的句子全部重渲。
4. **后期**：重采样到 24 kHz → 裁首尾静音 → 声道处理 → 响度归一到 −19 LUFS、峰值 −1 dBFS。改声道预设或响度
   只重跑后期（`post`），不碰模型。`radio` 是 320–3300 Hz 带通 + 轻度饱和 + 底噪 + 首尾静噪声；`radio_weak`
   更窄、更脏，随机掉字（按句子 id 定种子，每次结果相同）。
5. **复听**：对照 `script.md` 听 `vo/`；表演不对就改 `emotion` / `intensity` / `say`，参数没问题只是这一遍
   读得不好就给那句加 `"seed": 1`（再不行 2、3…），然后 `render`。随机种子由全局 `render.seed`、句子 id 和
   `seed` 共同决定，所以 `--force` 重渲同一句通常得到同一条 take。

## 3. 本地后端

两个后端都在自己的 Python 环境里跑 `tools/voiceover/workers/` 下的 worker：vo.py 写一个 JSONL 任务文件，
worker 一次加载模型、逐句渲染、逐行打印 `DONE <id>` / `FAIL <id> 原因`。一句失败不影响其他句，退出码非零。

| 后端 | 安装位置（默认） | 说明 |
|---|---|---|
| `gemini`（默认） | — | 直接用设计好的音色在云端读，`emotion` + `direction` 作 `style`，表演和情绪还原度最好 |
| `qwen3tts` | `external/qwen3-tts`，Python 取其 `.venv` | [Qwen3-TTS](https://github.com/QwenLM/Qwen3-TTS)（`Qwen3-TTS-12Hz-1.7B-Base`）：零样本克隆，依赖 `vo_refs/<人物>.wav` 与 `reference.text`，RTX 4070 12 GB 用 bf16 可跑 |
| `cosyvoice` | `external/CosyVoice`，Python 用 `GK_VO_COSYVOICE_PY` 指定（通常是 conda 环境） | [CosyVoice 2/3](https://github.com/FunAudioLLM/CosyVoice) 的 instruct 模式，作为备选 |
| `placeholder` | — | 按真实语速生成的哼声，测时长和游戏内播放，不需要任何模型 |

路径可在 `voiceover.json` 的 `backends` 里改，或用环境变量 `GK_VO_QWEN3TTS_DIR` / `GK_VO_QWEN3TTS_PY`
（cosyvoice 同理）。模型权重下载到对应 `external/` 目录内（`external/` 不进仓库）。

## 4. 进游戏

成品与 `manifest.json` 按台词 id 命名，游戏侧已完成接入：

- `FStoryLine`（`HaulBook.hpp` / `HaulBook.cpp`）读取 `id`；`NextWanderingStory.cpp` 在首次入队或启动开场片时从 `assets/sounds/nextwandering/vo/manifest.json` 加载每句语音时长。
- `FStoryRadio::Push` 带上 `id` 与语音时长，每句停留时长取 `max(文字阅读时长, 语音时长 + 淡出时长)`；开场片（`BeginPrologue`）按同样规则对齐各镜头时长。
- 台词正式上屏（`AirSerial` 递增）时由 `UpdateRadioAudio` 调用 `NextAudio::PlaySound("assets/sounds/nextwandering/vo/<id>.wav", false, 0.90f)`，文件缺失时静默退化为纯字幕。
- 切句、跳过开场片、清队或卸载场景时立刻停掉上一句语音；打开全图或暂停菜单时自动暂停当前语音并在关闭后续播。

## 5. 验证

- `python tools/voiceover/test_vo.py`：响度与 BS.1770 参考值一致、WAV 读写（含 torchaudio 的 32 位浮点）、
  重采样、声道处理确定性、Gemini 请求与响应解析（模拟）、校验能抓到每类错误、增量渲染与清理、用桩模型跑通
  Qwen3-TTS worker 的完整协议；最后对真实的 `contracts.json` 跑一遍 `check`，要求零错误零警告。
- `gkNextUnitTests "[NextWandering]"`：游戏仍能读新格式的台词。
- 真实的 Gemini 调用与本地模型输出需要人工试听：脚本只检查文件、时长和响度，不判断表演。
