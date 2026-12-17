---
title: "SoftwareModern 物理正确性与效率改进计划"
category: plan
status: 实施中（SM-1～SM-12、SM-15、SM-16 已完成，SM-13、SM-14 部分完成）
owner: engine/rendering
created: 2026-12-17
last_updated: 2026-12-18
---

# SoftwareModern 物理正确性与效率改进计划

目标：在不引入随机采样与时域历史的前提下，让 SoftwareModern（以及共用探针数据的 PathTracing /
SoftwareTracing 终止项）在可见性、探针 GI 辐射度量、BRDF 与环境光上向物理正确靠拢，同时降低着色成本。
现行契约见 [SoftwareModern 渲染家族与 GTAO](../designs/software-modern-rendering.md) 与
[GI 缓存与体素资源](../designs/gi-cache-architecture.md)；全部完成后把仍成立的结论并入这两篇，本文删除。

## 1. 基线（2026-12-17，RTX 4070）

PathTracing 参考曾有两处偏暗，SM-14 已修：面光源记录与 half 精度的发光网格不重合，掠射方向的阴影射线
打中光源自己（Cornell 后墙上沿整条没有直接光）；渐进累积的历史是 fp16，1500 帧后 Cornell 后墙暗了 19%。
**此前记录的所有 PT 对比数值都偏暗**，下表是修正后重测的。对比间接光用 `r.sharc.queryMinBounce 99`、
`r.bounces 16` 的 PT（默认从第一次弹射起查询 SHARC，低估多次弹射）；`r.bounces 0` 是主表面直接光。
CornellBox.proc，1500 帧，按区域取线性亮度：

| 区域 | PT | PT 仅直接光 | SoftwareModern |
|---|---|---|---|
| 天花板（只有间接光） | 0.228 | 0.001 | 0.275 |
| 后墙上沿（与灯几乎同高） | 0.293 | 0.165 | 0.274 |
| 后墙 | 0.487 | 0.347 | 0.488 |
| 地板 | 0.486 | 0.382 | 0.462 |
| 球下阴影 | 0.013 | 0.001 | 0.005 |

conf_room 1080p 整帧：PT 27.6 ms，SoftwareModern 6.34 ms（SM-5 起含体素局部光阴影），NoAmbient 4.41 ms，
GTAO ≈0.6 ms。PathTracingLite 的探针终止路径另有偏暗，留给 SM-14。

## 2. 任务

每项一个提交，提交信息带编号。每项合入前至少：`./gnb.sh build gkNextRenderer gkNextUnitTests`、
`gkNextUnitTests "[Unit][Rendering]"`、`gnb validate --all --tag smoke`，并用 Cornell / MaterialShowcase /
conf_room / GIBootcamp 与 PT 做 A/B 截图（`assets/agentscripts/softwaremodern-vs-pathtracing.agentscript.json`）。

### P0

- ~~SM-1 天空 IBL~~ 已完成：预滤波改为 NoL 加权的 filtered importance sampling，mip 与 `roughness * 7` 对齐；
  漫反射天光读 SH 余弦卷积；大气高光按粗糙度在 LUT 与带衰减的 SH 之间过渡；大气 SH 投影改用与着色器一致的基函数。
- ~~SM-2 BRDF 对齐~~ 已完成：直接光逐样本调用 `EvaluateSurfaceBSDF`；环境光按解析 DFG 的方向反照率分给高光与
  漫反射/透射；Lambertian 无高光；Dielectric 用 `RefractionIndex2`；太阳按日盘做代表点 + 能量归一化。
- ~~SM-3 探针烘焙辐射度量~~ 已完成：每次更新从探针中心向整个球面发 32 条光线，按余弦计入面前的三个面；
  命中点算太阳与一盏灯（都带阴影）加上命中点处探针的间接光，多次弹射自然收敛；注册发光体只进
  `SkyEmissiveDirect`，天空只经可见度给出；背面命中算黑（不再把墙外的阳光带进室内）；反弹面用线性加权的
  滑动平均，压掉"早期邻居未收敛"留下的斑块，32 轮即与 128 轮一样平滑。Cornell 天花板 0.075 → 0.213
  （无 SHARC 的 PT 0.185），PathTracingLite / SoftwareTracing 同向靠拢。
- ~~SM-4 级联过渡与 gather 合并~~ 已完成：SoftwareModern 在过渡带内确定性混合两级；固定锚点不再在 −Y 面
  留过渡带（地面曾有四分之三取自粗一级，MaterialShowcase 发光球下的椒盐噪点即由此而来）；漫反射与高光共用
  一次 gather。`r.gtao.strength` 保持 5：与无 SHARC 的 PT 对比，1 让 playground 整帧亮 20%，偏差集中在物体脚下，
  是探针可见度偏高，转入 SM-13。MaterialShowcase 未注册发光球的近场光偏亮且呈探针格子形状，1/d² 的近场是
  0.25 m 探针插值的固有误差，留待 SM-13 一并评估。

### P1

- ~~SM-5 局部光阴影~~ 已完成：体素 DDA 测远场（`r.lightObject.voxelShadow`），两端各留 2.5 格，接收面一端由
  4 步屏幕空间接触阴影补；排名与光照合并为一次遍历。
- ~~SM-6 面积光解析积分~~ 已完成：漫反射按裁剪到地平线以上的多边形做 Lambert 边积分，高光用代表点乘
  Karis 归一化、以镜面方向反照率为上限；每盏灯求 BSDF 从 5 次降到 2 次，conf_room 快 0.25 ms。Cornell 后墙
  上沿 0.291（PT 0.293）。立项时"后墙上沿偏亮"的判断来自有偏的 PT 参考（SM-14）；conf_room 墙上的硬边亮斑
  是代表点高光乘了整块灯板，已随归一化消失。conf_room 剩余的偏亮是灯具外壳遮挡，转入 SM-15。
- ~~SM-16 体素阴影的台阶与斜纹~~ 已完成：积分点轮换改为 `frame + frame / 2`（棋盘格下每像素原来只见 2 个点）；
  体素可见度改为距离场锥追踪，锥体宽于 3 格时给连续可见度。Cornell 阴影区不变（0.005 / 0.044），方块旁后墙的
  阶梯与斜纹消失，conf_room 均值 0.257 → 0.256，整帧多约 0.03 ms（噪声内）。仍未解决：大灯带下小物体的阴影
  （单侧半影 + 圆盘近似），MaterialShowcase 地面仍有淡的体素形状阴影，PT 几乎没有。
- ~~SM-15 灯具外壳遮挡~~ 已完成：CPU 端从灯面上发短射线测每条边的等效墙高（外壳壁与灯面中间的隔条都按
  d·tanθ 挡光，拟合成一个值；射线只走到边外一点，房间的墙不算），塞进 `p1.w` / `p3.w`；着色时按接收点把灯面
  裁到墙后露出的矩形，积分、代表点和阴影点都只用这一块。conf_room 的格栅灯测得 2.6 / 5.4 cm。仅直接光：
  左墙 0.631 / 0.226 → 0.478 / 0.144（PT 0.456 / 0.137），后墙 0.294 → 0.192（PT 0.202）；全局光照分块误差
  0.313 → 0.238，均值 1.19× → 1.08×。其余四个场景不变。没有外壳的场景不花时间（Cornell 1.80 / 1.81 ms），
  conf_room 九盏灯 4.35 → 4.53 ms。
- **SM-19 体素烘焙看不到嵌入式灯具**：硬件烘焙追踪真实几何，外壳自然挡光；体素烘焙（无光追的设备、
  `--forcesoftgen`）在命中点对灯面打阴影段时，终点落在吊顶体素里（灯面比吊顶高 2.5 cm），格栅灯对命中点
  一点光都没有——把这项乘 0.25 结果不变。conf_room 体素烘焙比 PT 暗 13%（硬件烘焙亮 7%）。试过的做法：
  体素烘焙的阴影段像 SoftwareModern 的直接光阴影一样停在灯所在层（2.5 格）之前，灯面采样点放进
  `Common.GetAreaLightVisibleUV` 露出的矩形并乘它占灯面的比例，`kCacheVersion` 加一。墙面因此与硬件烘焙一致
  （左墙 0.691 / 硬件 0.680，后墙 0.322 / 0.324），Cornell 暗四分位 −0.24 → −0.17；但体素烘焙本来就偏亮的
  天花板更亮（Cornell 0.313 → 0.340，硬件 0.275，PT 0.228），conf_room 分块误差反而 0.288 → 0.318，所以没有
  合入。先查清体素烘焙比硬件烘焙多出的间接光（只有间接光的天花板 +14%），再一起做。完成标准：conf_room
  体素烘焙与硬件烘焙的分块误差相差 0.02 以内。
- ~~SM-7 间接高光~~ 已完成：间接高光进独立通道（`RT_SINGLE_SPECULAR`），探针项乘 GTAO 推出的高光遮蔽；
  半分辨率追踪 + 全分辨率 resolve 的屏幕空间反射替换屏幕上看得到的部分，约 0.6 ms。conf_room 金球 0.152 →
  0.185（PT 0.196）。屏幕外的反射仍只有探针：可以在 SSR 失败后沿体素 DDA 再走一段、在命中处取探针，作为后续。
  之后补了一条命中条件：穿越点之前射线也须在表面前方厚度之内，否则是从前景物体轮廓背后滑过去（conf_room
  旗座映出黑洞，0.170 → 0.282）。
- ~~SM-8 自发光网格~~ 随 SM-3 完成：未注册发光体的辐亮度作为方向性 radiance 进入探针六面，
  SoftwareModern 经 gather 得到它们的照明。

### P2

- ~~SM-9 透明与折射~~ 已完成：折射射线走体素 DDA，穿过玻璃自身的格子，在背后第一个表面上按探针 + 解析
  直接光着色。MaterialShowcase 三颗玻璃球 0.98 / 1.00 / 0.99 → 0.43 / 0.60 / 0.29（PT 0.45 / 0.79 / 0.24），
  耗时在噪声内。SM-17（玻璃球上的黑三角）随之消失：那是透射在几何内部查探针取到零。NoAmbient 的玻璃仍只有
  反射（没有场景可追）。
- ~~SM-10 PCSS~~ 已完成：8 点找遮挡物，PCF 半径 = 遮挡距离 × tan 0.25°（至少 3 cm、至多 8 texel），找不到
  遮挡物按最小半径。渐进累积也旋转 disk。GIBootcamp 阴影边缘的台阶消失、远端随距离变软，接近 PT；
  2.386 → 2.355 ms（噪声内）。
- ~~SM-11 多次散射能量补偿~~ 已完成：`EvaluateSurfaceBSDF` 的 GGX 与 `SpecularDirectionalAlbedo` 乘
  1 + f0 (1/E − 1)（Turquin）。MaterialShowcase 最粗的金属球 PT 0.470 → 0.585、SoftwareModern 0.313 → 0.457，
  其余材质不变；conf_room SoftwareModern 均值 0.256 → 0.260。剩下的差距在间接：粗于 `r.ssr.maxRoughness`
  的高光只有六面探针。
- ~~SM-12 高光抗锯齿~~ 已完成：按相邻像素法线的差加宽 α²（Tokuyoshi–Kaplanyan，单侧较小差值，至多 0.18）。
  MaterialShowcase 最光滑的金属球 0.305 → 0.420（PT 0.458，镜面球上 SSR 漏掉的暗斑变小），其余材质不变；
  conf_room 4.31 → 4.37 ms。
- **SM-18 主表面纹理没有 mip**：SurfaceBuild 经 `FetchGBuffer` / `SampleSurfaceMaterial` 对 albedo、法线、
  MRA 一律 `SampleLevel(uv, 0)`，而且材质的 LDR 纹理根本没有 mip 链（`TextureCodecsModule` 解码后固定
  `MipLevels = 1`，Basis/BC7 压缩前也不生成）。PT 的主射线带抖动，多帧平均掉了缩小纹理的混叠；
  SoftwareModern 每像素一个样本，conf_room 桌面的颗粒闪烁（PT 平滑）就是它，缩小的纹理读 mip 0 还白白耗
  带宽。三步：(1) 解码时生成 mip 链再压缩（KTX2 缓存要换版本，显存多 1/3）；(2) 可见性缓冲解码时用相邻
  像素射线与同一三角形平面的交点求 UV 导数，经 `FetchGBuffer` 传给采样，`SampleGrad`（其他调用方传零导数，
  行为不变）；(3) 法线贴图按 mip 过滤后的长度把方差交给 SM-12 的加宽（Toksvig）。完成标准：conf_room 桌面
  颗粒与 PT 一致，SurfaceBuild 不变慢。
- **SM-13 探针漏光与可见度**：`r.gtao.strength` 默认值已改回 1——与修正后的 PT 分块比较，1 的平均误差最小
  （见设计文档"CVar 与调试"），SM-4 时"物体脚下偏亮"是有偏参考造成的，playground 与 Cornell 暗四分位
  的偏差现在只有 −0.05 / −0.04 log2。只有间接光的天花板一直偏亮约 20%：Cornell 0.275（PT 0.228），
  conf_room 0.212（PT 0.178）。基线表里原先的 0.223 是 SM-14 修正面光源记录之前的截图，那时 PT 和
  SoftwareModern 的墙顶都缺直接光。剩下的偏差不在遮蔽强度上：GIBootcamp 敞口盒子的内后墙亮 26%
  （PT 0.399，SoftwareModern 0.504，盒底一致），太阳阴影亮 7–13%。天空 HDR 的能量并不集中（峰值 20° 内只占
  朝上辐照度的 22%），所以不是天空可见度缺方向。先查盒子后墙：探针角点的 clearance 漏光测试对这面墙是否
  生效、盒顶面光源的 SM-6 积分在开口盒里是否偏亮。
- **SM-14 PT 参考模式**：已修两处让参考偏暗的缺陷：`LightObjects::Transform` 把面光源角点按 GPUVertex 的
  half 精度取整，使记录落在发光网格上；渐进累积历史固定为 RGBA32F。剩余：`r.pt.reference` 关闭探针终止与
  提前退出，改为带补偿的俄罗斯轮盘赌，次级弹射对所有光源做 NEE，作为对比用的无偏参考；查明 PathTracingLite
  偏暗。
