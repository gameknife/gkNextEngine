---
title: "SoftwareModern 物理正确性与效率改进计划"
category: plan
status: 实施中（余 SM-13、SM-18、SM-19 的性能与体素烘焙项）
owner: engine/rendering
created: 2026-12-17
last_updated: 2026-12-19
---

# SoftwareModern 物理正确性与效率改进计划

目标：在不引入随机采样与时域历史的前提下，让 SoftwareModern（以及共用探针数据的 PathTracingLite /
SoftwareTracing 终止项）在可见性、探针 GI 辐射度量、BRDF 与环境光上向物理正确靠拢，同时降低着色成本。
已完成项（SM-1～SM-12、SM-14～SM-16，以及 SM-19 的体素命中与光源段）的结论在
[SoftwareModern 渲染家族与 GTAO](../designs/software-modern-rendering.md) 与
[GI 缓存与体素资源](../designs/gi-cache-architecture.md)；本文只记还没做完的部分，全部完成后删除。

## 1. 基线（2026-12-19，RTX 4070）

参考是 `r.pt.reference true`、`r.bounces 16`、渐进累积 1500 帧的 PathTracing。32 像素分块线性亮度对参考
（均值比，平均 |log2|）；同一配置重跑两次的分块差约 0.017。MaterialShowcase 去掉上方天空的行：PathTracing
画的 HDR 天空比其他渲染器亮，原因未查（见设计文档"与参考对比"）。

| 场景 | SoftwareModern | SoftwareModern（体素烘焙） | PathTracingLite | SoftwareTracing |
|---|---|---|---|---|
| Cornell | 0.983× 0.076 | 0.986× 0.124 | 0.999× 0.010 | 0.994× 0.086 |
| conf_room | 0.997× 0.219 | 1.031× 0.250 | 0.992× 0.056 | 1.021× 0.218 |
| GIBootcamp | 0.993× 0.080 | 0.978× 0.106 | 0.994× 0.022 | 0.984× 0.073 |
| playground | 0.956× 0.169 | 0.857× 0.325 | 0.973× 0.049 | 0.910× 0.163 |
| MaterialShowcase | 0.906× 0.157 | 0.959× 0.143 | 0.991× 0.042 | 1.042× 0.110 |

conf_room 1080p 整帧：SoftwareModern 4.63 ms，PathTracingLite 6.13 ms，SoftwareTracing 8.00 ms。

## 2. 任务

每项一个提交，提交信息带编号。每项合入前至少：`./gnb.sh build gkNextRenderer gkNextUnitTests`、
`gkNextUnitTests`（已知 9 个与渲染无关的失败：PhysicsSync、GeoCityWalkable、GeoPoiSidecar、
NextDayzProductization、TerrainWalkable、NextWandering）、`gnb validate --all --tag smoke`，并用 Cornell /
MaterialShowcase / conf_room / GIBootcamp / playground 对参考做分块对比。改了体素化或烘焙含义就 bump
`AmbientBakeCache.cpp` 的 `kCacheVersion`；迭代烘焙 shader 时加 `r.ambientCube.diskCache=false`，体素烘焙用
`--forcesoftgen`。

- **SM-13 探针漏光与可见度**（余项）：
  1. conf_room 暗处偏亮：格栅灯遮挡把 SoftwareModern 暗四分位偏差从 +0.18 降到约 +0.09，剩下的集中在右下
     椅子与桌下地面（+50%），查探针穿过椅子、桌板这类薄物体的漏光。
  2. MaterialShowcase 偏暗（去掉天空后 bias −0.15）：立项时以为是未注册发光球的近场，实测关掉体素阴影后地面
     与参考差 2% 以内，问题在 SoftwareModern 的体素光源阴影过重。发光体体素胀大两格的问题已修（0.190 →
     0.160），剩下两个来源：角点在实心内部的格子整格算实心（比球面多出至多一格），4 个积分点代表一块
     6 × 3 m 的灯（每点二值可见度）。可以在内部角点的格子里用相邻角点的距离求实心边界，或对大灯换连续的
     可见度估计。
  3. Cornell 地板的间接光低约 30%（整体 0.463，参考 0.501，直接光两者一致）。
  4. GIBootcamp 盒子内后墙顶边一排亮点、盒内物体下有暗颗粒（体素阴影）。

  完成标准：conf_room 暗四分位偏差与 MaterialShowcase（去掉天空）均值偏差都进 ±0.05 log2，其他场景不变差。
- **SM-18 主表面纹理没有 mip**：SurfaceBuild 经 `FetchGBuffer` / `SampleSurfaceMaterial` 对 albedo、法线、
  MRA 一律 `SampleLevel(uv, 0)`，而且材质的 LDR 纹理根本没有 mip 链（`TextureCodecsModule` 解码后固定
  `MipLevels = 1`，Basis/BC7 压缩前也不生成）。PT 的主射线带抖动，多帧平均掉了缩小纹理的混叠；
  SoftwareModern 每像素一个样本，conf_room 桌面的颗粒闪烁（PT 平滑）就是它，缩小的纹理读 mip 0 还白白耗
  带宽。三步：(1) 解码时生成 mip 链再压缩（KTX2 缓存要换版本，显存多 1/3）；(2) 可见性缓冲解码时用相邻
  像素射线与同一三角形平面的交点求 UV 导数，经 `FetchGBuffer` 传给采样，`SampleGrad`（其他调用方传零导数，
  行为不变）；(3) 法线贴图按 mip 过滤后的长度把方差交给几何高光抗锯齿加宽（Toksvig）。完成标准：conf_room
  桌面颗粒与 PT 一致，SurfaceBuild 不变慢。
- **SM-19 SoftwareTracing 的代价与体素烘焙的差距**（体素命中落在表面上、光源段停在灯所在层并看见外壳与格栅
  已完成，见设计文档）：
  1. SoftwareTracing conf_room 8.0 ms，目标 6 ms 以内且对参考不变差。多出的约 2.5 ms 是 SM-14 加的终止点光源
     采样那段体素 DDA（关掉终止点的太阳不省时间）；可以试终止点只对最亮的灯打阴影、或让它与主表面的光源段
     共用一次行走。
  2. 体素烘焙比硬件烘焙差：conf_room 0.250 / 0.219，Cornell 0.124 / 0.076，playground 0.325 / 0.169。Cornell
     天花板（只有间接光）SoftwareTracing 比 PathTracingLite 亮约 15%，反弹与直接光两半都亮（0.057 / 0.050，
     0.191 / 0.162）；PathTracingLite 读体素烘焙的探针时天花板正确，所以偏差在体素命中，不在探针数据。完成标准：
     conf_room 体素烘焙与硬件烘焙的分块误差相差 0.02 以内。
