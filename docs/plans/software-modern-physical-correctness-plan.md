---
title: "SoftwareModern 物理正确性与效率改进计划"
category: plan
status: 实施中（SM-1 已完成）
owner: engine/rendering
created: 2026-12-17
last_updated: 2026-12-17
---

# SoftwareModern 物理正确性与效率改进计划

目标：在不引入随机采样与时域历史的前提下，让 SoftwareModern（以及共用探针数据的 PathTracing /
SoftwareTracing 终止项）在可见性、探针 GI 辐射度量、BRDF 与环境光上向物理正确靠拢，同时降低着色成本。
现行契约见 [SoftwareModern 渲染家族与 GTAO](../designs/software-modern-rendering.md) 与
[GI 缓存与体素资源](../designs/gi-cache-architecture.md)；全部完成后把仍成立的结论并入这两篇，本文删除。

## 1. 基线（2026-12-17，RTX 4070）

同一进程内 PT（渐进累积 1200 帧）与 SoftwareModern 截图，按区域取线性亮度。CornellBox.proc：

| 区域 | PT | PT 仅直接光 | SoftwareModern | NoAmbient |
|---|---|---|---|---|
| 天花板（只有间接光） | 0.142 | 0.001 | 0.065 | 0.000 |
| 后墙上沿（灯嵌在天花板里） | 0.048 | 0.002 | 0.218 | 0.151 |
| 球下阴影 | 0.009 | — | 0.400 | 0.370 |

conf_room 1080p 整帧：PT 27.6 ms，SoftwareModern 5.45 ms，NoAmbient 4.41 ms，GTAO ≈0.6 ms，
打开 `r.lightObject.screenSpaceShadow` 再加 ≈3.0 ms。

注意 PathTracing 也不是严格真值：每次弹射后 0.5 概率换成探针终止项，次级弹射只对太阳 NEE。
主表面直接光可信（`r.bounces 0` 与 NoAmbient 在无遮挡处一致）。

## 2. 任务

每项一个提交，提交信息带编号。每项合入前至少：`./gnb.sh build gkNextRenderer gkNextUnitTests`、
`gkNextUnitTests "[Unit][Rendering]"`、`gnb validate --all --tag smoke`，并用 Cornell / MaterialShowcase /
conf_room / GIBootcamp 与 PT 做 A/B 截图（`assets/agentscripts/softwaremodern-vs-pathtracing.agentscript.json`）。

### P0

- ~~SM-1 天空 IBL~~ 已完成：预滤波改为 NoL 加权的 filtered importance sampling，mip 与 `roughness * 7` 对齐；
  漫反射天光读 SH 余弦卷积；大气高光按粗糙度在 LUT 与带衰减的 SH 之间过渡；大气 SH 投影改用与着色器一致的基函数。
- **SM-2 BRDF 对齐**：SoftwareModern 直接光改用 `BSDF.slang`（高度相关 Smith、F82 Fresnel、按 VoH 的 kD、
  Lambertian 无高光叶、f0 取自 IOR、Dielectric 用 `RefractionIndex2`）；环境高光用 DFG 近似替代
  `FresnelSchlickRoughness`；太阳按 0.25° 日盘加宽高光。完成标准：Cornell 墙面直接光与 PT 一致（无遮挡区）。
- **SM-3 探针烘焙辐射度量**：每个探针一次追踪整个球面，按余弦投影到 6 面（光线减半）；去掉
  `* 2.0f` 与 `0.25` 魔法系数；命中点计算真实直接光（太阳 + 光源网格抽一盏灯，都带遮挡）加上前一帧探针的
  间接光（多次弹射自然收敛）；注册发光体只进 `SkyEmissiveDirect`（新语义：注册发光体的各向同性项），
  天空改由天空可见度 × 天空 SH 方向性给出。`AmbientBakeCache` 版本号加一。完成标准：Cornell 天花板向 PT 靠拢，
  点光源产生反弹。
- **SM-4 GTAO 与级联过渡**：`r.gtao.strength` 默认 1；SoftwareModern 的探针 gather 在级联过渡带内做两次
  gather 确定性混合（不再按帧随机）；漫反射与高光两次 gather 合并为一次。

### P1

- **SM-5 局部光阴影**：SoftwareModern 用体素 DDA 测最亮两盏灯的远场遮挡，屏幕空间只负责接触阴影，默认开启；
  排名与光照合并为一次遍历。NoAmbient 没有体素，保持屏幕空间。完成标准：Cornell 球与方块有阴影，后墙上沿变暗。
- **SM-6 面积光解析积分**：矩形光漫反射用裁剪到地平线以上的多边形精确积分（Lambert 边积分），
  高光用代表点 + 能量归一化；去掉 2×2 积分点。完成标准：conf_room 墙顶无亮斑，每盏灯评估次数从 5 降到 2。
- **SM-7 间接高光**：着色输出间接高光到独立通道；compose 对低粗糙度像素做屏幕空间反射，失败回退到探针；
  加高光遮蔽（GTAO + 探针天空可见度）。
- **SM-8 自发光网格**：未注册发光体的辐亮度进入探针 ID 面（方向性），SoftwareModern 经 gather 得到它们的照明。

### P2

- **SM-9 透明与折射**：电介质表面在着色时用屏幕空间 / 体素折射射线取背后的光照，替代只取探针的乳白色透射。
- **SM-10 PCSS**：太阳阴影按 0.25° 日盘与遮挡距离估算半影宽度。
- **SM-11 多次散射能量补偿**：SoftwareModern 直接与间接高光，以及 PT 的 GGX 评估，按 Fdez-Agüera / Turquin 补偿。
- **SM-12 高光抗锯齿**：按法线的屏幕空间变化加宽粗糙度（Tokuyoshi–Kaplanyan）。
- **SM-13 探针漏光**：gather 沿法线与视线方向偏移查询点，并按 clearance 收紧角点权重，减轻薄墙与墙角漏光。
- **SM-14 PT 参考模式**：`r.pt.reference` 关闭探针终止与提前退出，改为带补偿的俄罗斯轮盘赌，次级弹射对所有
  光源做 NEE，作为对比用的无偏参考。
