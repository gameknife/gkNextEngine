---
title: "SoftwareModern 渲染家族与 GTAO"
category: design
status: 现行
owner: engine/rendering
created: 2026-07-17
last_updated: 2026-12-17
---

# SoftwareModern 渲染家族与 GTAO

`SoftwareModern` 与 `SoftwareModernNoAmbient` 是同一个 deferred 光栅化 renderer
（`SoftwareModernRenderer`）的两种配置，唯一的差别是**间接光从哪里来**：

| Renderer | 间接光 | 场景资源 | 定位 |
| --- | --- | --- | --- |
| `SoftwareModernNoAmbient` | sky IBL（无遮蔽） | LightGrid | 最轻；不需要体素与探针 |
| `SoftwareModern` | AmbientCube 探针 GI | Voxel + Ambient + LightGrid | 干净的直接光 + 低频 GI |
| `SoftwareTracing`（另一条路径） | 体素 DDA + 探针 terminal，随机采样 | Voxel + Ambient + LightGrid | 最贵，画质接近硬件路径追踪 |

两者的直接光完全相同：解析的太阳光 + CSM、有限光源（面积/点光）、PBR specular。每像素只做一次
确定性求值，没有随机采样，也没有引擎时序累积，所以画面在静止与运动时都是干净的。需要随机路径采样与
更高画质时用 SoftwareTracing；它的流程与本文无关。

## Contract 与使用边界

精确 contract 定义在 `VulkanBaseRenderer.cpp` 的 `RendererDescriptors`。两者都：

- prepass 为 Cull、Clear、Visibility、CSM，走 [Primary Surface 路径](visibility-surface-gbuffer-shading-scheduler.md)；
- 输出 Color、Depth、Motion、ObjectId、Normal；
- 允许 spatial upscale 与 debug G-buffer，不允许 temporal post-process；
- history channel 为 `None`。

差别：

- `SoftwareModern` 额外要求 Voxel + Ambient（VoxelData 承载探针的防漏光 clearance，gather 离不开它），
  `supportsSceneOverrideWithoutPrepare=false`；
- `SoftwareModernNoAmbient` 的 scene resources 只有 LightGrid，`supportsSceneOverrideWithoutPrepare=true`，
  材质预览等独立小 Scene 可以安全复用它。

“NoAmbient”指不使用 AmbientCube GI，不表示没有环境光：它仍采样 sky IBL，近中景遮蔽由 GTAO 提供。

## Pass 顺序

`SoftwareModernRenderer::Render`：

1. `Core.SurfaceBuild.comp.slang` 从 visibility buffer 全率解析出 dense G-buffer。
2. `Task.ShadingClassify` + `Task.ShadingClassifyFinalize` 把屏幕分成 8×8 tile 的 Background /
   Emissive / Standard 三个桶。
3. 若 `r.gtao.enable`，`Core.GTAO.comp.slang` 在 half-resolution `R16_SFLOAT` 的 `RT_GTAO` 上计算
   horizon visibility。它排在着色**之前**——读的 depth/normal 来自 Build 而不是着色输出。
4. 每个桶一次 indirect dispatch。Background / Emissive 两个 kernel（`Core.SwModern{Background,Emissive}`）
   两者共用；Standard kernel 按配置二选一：`Core.SwModernStandard`（探针）或
   `Core.SwModernNoAmbientStandard`（天空）。光照逻辑都在 `common/SwModernShading.slang`。
5. 开启 checkerboard 时，`Process.CheckerboardResolve` 的 `SoftwareModern` 集合补全光照通道与反射权重。
6. 若 `r.ssr.enable`，`Core.SwModernReflection`（半分辨率追踪）和 `Core.SwModernReflectionResolve`
   （全分辨率 resolve）用屏幕上看得到的反射替换探针给的间接高光（见下文“反射”）。
7. `Process.GTAOCompose.comp.slang` 把三个光照通道相加（AO 已经在里面了），画
   selection/hover/lock/danger outline，并编码 HDR 或做 SDR tonemap 到 `RT_SCENE_COLOR`。

## 间接光接口

`ShadeSwModernStandard<TIndirect : ISwModernIndirect>` 是唯一的表面着色函数，间接光通过接口注入：

```text
ISwModernIndirect
  Diffuse(position, normal)                          → 漫反射 irradiance
  Specular(position, normal, direction, roughness)   → 沿反射方向的环境 radiance
  DiffuseAndSpecular(...)                            → 两者一起，供能共享工作的来源
  Transmission(position, direction, roughness, materialId) → 玻璃沿折射方向的 radiance
  HasLightVisibility() / LightVisibility(...)        → 局部光的世界空间可见度（无场景时为 1）
```

- `FSkyIndirect`（NoAmbient）：漫反射读 `Common.SampleSkyDiffuse`（天空 SH 的余弦卷积），高光读
  `Common.SampleSkyRadiance(direction, roughness)`，无遮蔽；透射为 0（没有场景可追，玻璃只剩反射）。
- `FAmbientCubeIndirect`（SoftwareModern）：`interpolateAmbientCubes<IndirectSkyVisibilityAmbientCubeSampler>`
  返回 `(bounce, skyVisibility)`。漫反射为 `bounce + skyVisibility × SampleSkyDiffuse(normal)`，高光为
  `bounce + skyVisibility × SampleSkyRadiance(direction, roughness)`。
  - `bounce` 是六面的余弦加权入射 radiance（反弹光与未注册的自发光网格），乘 `r.gi.indirectIntensity`；
    通道语义见 [GI 缓存与体素资源](gi-cache-architecture.md#ambientcube-通道语义)；
  - 天空项由天空乘六面插值的天空可见度，所以室内不会被整片天空照亮；
  - **不读取** `SkyEmissiveDirect`：它只含注册发光体的各向同性平均，注册光源已经作为直接光计入；
  - Diffuse / Specular 把查询点沿法线抬高一个当前 cascade 的 cell（`SurfaceOffsetCells=1`），避免
    贴地 probe 的自遮挡。两者都要时走 `DiffuseAndSpecular`，一次 gather 读两个方向
    （`interpolateAmbientCubes2`），1080p 省约 0.3 ms；
  - Transmission 沿折射方向走体素 DDA（最多 16 段、32 m），穿过玻璃自己材质的格子（薄表面模型没有出射界面，
    前后两层壳都要穿过去），在第一个别的表面上着色：注册或未注册的发光体取其辐亮度，其余按本渲染器给自己
    表面的方式当 Lambert 面照亮——探针六面与可见天空（`Diffuse`）加所在 light-grid cell 每盏灯的解析积分，
    不算阴影。分辨率是体素格、法线是体素面的，但位置和颜色对；什么都没打到才退回原位置的探针与天空。只取
    探针时玻璃读到的是它周围的光，整颗是乳白色的，在几何内部取到零的位置还会出现黑三角。
  - 级联过渡带内混合两级而不是随机选一级，见 [GI 缓存与体素资源](gi-cache-architecture.md)。

新增间接光来源（例如半分辨率 GI、屏幕空间反射）应实现这个接口，不要在着色函数里加分支。

## 局部光与阴影

LightObject（点光与矩形面积光）在一次遍历里求值：光照网格给出的每盏灯算一次无阴影的贡献
（`EvaluateSwModernLight`），当前像素最亮的 `r.lightObject.maxShadowedLights`（默认 2）盏留到循环结束再乘
可见度，被挤出的灯当场按无阴影累加。

所有直接光都经 PT 的 `EvaluateSurfaceBSDF`（Smith 高度相关遮蔽、F82 Fresnel、按 1 − F 加权的漫反射）。
它的 GGX 波瓣带多次散射补偿（Turquin 2019）：乘 1 + f0 (1/E − 1)，E 是 f0 = 1 时波瓣的方向反照率
（`BSDFEnvironmentBRDF`，Karis 的解析拟合）。单次散射的 GGX 丢掉了微表面之间多次弹射后反射出去的光，粗糙
白金属因此不满足白炉测试；PT 的间接高光反弹只按 Fresnel 颜色加权，从来没丢这部分，补偿让它的 NEE 与间接
一致。`SpecularDirectionalAlbedo`（间接高光的权重，也是下层漫反射与透射被扣掉的份额）含同一项。

着色用的粗糙度先做几何高光抗锯齿（Tokuyoshi & Kaplanyan 2019，`SwModernFilteredRoughness`）：一个像素
覆盖的法线分布（法线贴图的亚像素起伏、小球的曲率）中心一个样本看不到，PT 靠多个样本平均掉，光栅化则把它们
混叠成单像素高光，在 temporal upscaler 下闪。按法线跨像素的变化估计方差，把 α² 加宽 (dx + dy)/π，至多
0.18；每个轴取两侧差值中较小的一个，轮廓处另一侧属于别的表面时不加宽。加宽后的粗糙度也进
`ReflectionWeight`，SSR 按它采样。四次相邻法线读取，conf_room 1080p 约 0.05 ms。

太阳阴影是 CSM 上的 PCSS（`Common.SampleSunShadowCSM`，SoftwareTracing 与 NoAmbient 共用）：先在最宽半影
（30 m 外遮挡物的半影，至多 8 texel）内 8 点找遮挡物，取平均深度得遮挡距离，PCF 半径为距离 × tan 0.25°
（PT 采样的同一日盘），至少 3 cm。8 点找不到遮挡物不等于没有（会跨过细杆），这时按最小半径滤波，不直接判亮。
有帧累积（时域超分或静止相机的渐进累积）时 disk 每帧旋转，否则固定为确定性 PCF。远 cascade 的 texel 已大于
这些半径，行为不变。

面积光每盏只求两次 BSDF（以前 2×2 积分点加代表点共五次）：

- **漫反射**精确积分：`Common.IntegrateAreaLight` 把矩形裁剪到接收面地平线以上（最多 5 个顶点），按 Lambert
  边公式求向量辐照度 F 与立体角 Ω。`dot(F, N)` 就是投影立体角，F 的方向是余弦加权的平均入射方向，BSDF
  沿它求一次。贴着大灯板的接收点拿到的是真实辐照度，而不是四个点的 1/d²。Foliage 透射对 −N 再积一次。
- **高光**用代表点（反射方向与灯面交点，夹到矩形内）：按整个裁剪后的 Ω 从那一点入射，乘 Karis 的
  (α/α')²，α' = α + ½√(Ω/π)，再以镜面方向反照率为上限。GGX 本身保持原粗糙度；用 α' 求 D 会在每个高光外
  扩出一圈灯板宽的亮晕。对同一 GGX 在 conf_room 灯板上做 256 点积分，误差在 10% 以内。

**灯具外壳**：嵌入式灯具（格栅灯、筒灯）的灯面在外壳底部，掠射方向被外壳壁挡住；它在体素阴影跳过的光源
层之内，0.25 m 体素也分辨不出。`Scene::ApplyLightHousings` 在 CPU BVH 上为每盏面积光测每条边的等效墙高：
从灯面网格上朝该边外侧按 45° / 60° / 72° 发短射线，被挡比例按 d·tanθ 拟合成一个 d。外壳壁和灯面中间的
隔条都是这个规律，所以一个值同时表示两者。射线最多走到灯面前 0.2 m、边外一小段，房间的墙不算外壳
（否则会把那面墙自己压暗）；从正前方就被挡住的灯面后面是灯罩或扩散板，探测看不透，按无外壳处理。
四个值以 half 存进 `p1.w` / `p3.w`。缓存以灯的角点为键：灯出现后先稳定几帧再测，之后的几次 BVH 构建再
各测一次，以覆盖还没进 BVH 的外壳实例；之后只在网格变化时重测。只移动实例时不重测，因为 BVH 在有物体移动时
每半秒重建一次，而外壳跟着灯一起动。移动中的灯不测，按无外壳处理。每帧最多测 1 ms。着色时
`Common.GetAreaLightVisibleUV` 按接收点算出墙后露出的矩形：位于某条边外侧、离灯面高 h 的接收点，越过高 d
的墙只能看到灯面上 h/(h−d) 倍偏移之外的部分。`IntegrateAreaLight` 积分、高光代表点和阴影测试点都只用
这一块。追踪真实几何的渲染器（PathTracing、硬件探针烘焙）看得见外壳本身，不能再裁。

墙只挡边外的接收点；灯面中间的格栅隔条对正下方的接收点也挡一部分（conf_room 的格栅灯约五分之一）。
`MeasureLightHousing` 先测格栅：射线从灯面上发出、只走到灯面前 0.1 m 且一直在灯面上方，墙不参与；记下正前方
被挡的比例，以及每个轴上被挡比例随视线正切的增长（30° / 50° 两档，宽 w、高 d 的隔条挡住
(w + d·|tanθ|) / 灯长）。墙高再按格栅留下的部分拟合，两者合起来复现边外各视角的实测。模型以三个 10 bit 比例
存进 `p0.w`（面积光原来不用它），`Common.GetAreaLightGrilleTransmission` 按接收点相对灯面中心的视线求透过率，
超过 50° 不外推。`IntegrateAreaLight` 把灯面辐亮度乘这个透过率；体素 tracer 在灯面上划出同样比例的斜条纹，
落进去的光源点算被挡。conf_room 对参考：SoftwareModern 0.215 → 0.213（暗四分位 +0.18 → +0.07），
SoftwareTracing 直接光桌面 0.242 → 0.193（参考 0.197）。

体素 tracer（SoftwareTracing、体素烘焙）的面积光阴影段（`FHiVoxelDDARayTracer.TraceAreaLightSegment`）用同一套
外壳：墙和格栅在**接收点**上判断（接口多了 receiver 参数，三角形 tracer 忽略它），阴影段停在灯所在层（2.5 格）
之前，并且不越过终点（以前从两格外起步、按全长走，会冲过灯两格）。

不算阴影时，这套积分与路径追踪的直接光一致：在 SoftwareModern 里用 PT 的单样本估计公式 64 点求和，与解析值
逐像素相同；Cornell 的 PT 直接光关掉阴影射线后与 SoftwareModern 只差体素阴影。

可见度（`ShadowSwModernLight`）每帧对灯面上一个积分点做测试，按像素错开、逐帧轮换 4 个点，由 Native
TAAU 积成半影。轮换用 `frame + frame / 2` 而不是 `frame`：棋盘格速率下一个像素隔帧才着色一次，按 `frame`
轮换时每个像素只见到 4 个点里的 2 个，半影上留下静止的斜纹。连续采样（R2）能把体素阶梯磨得更平，但静止
画面上 TAAU 留下明显的点状噪声，所以保留 4 点。

- **SoftwareModern**（`r.lightObject.voxelShadow`，默认开）：`FAmbientCubeIndirect.LightVisibility` 沿体素
  DDA 测世界空间遮挡，屏幕外和被挡住的遮挡体同样有效。DDA 停在体素记录的表面平面上，但角点在实心内部的格子
  整格算实心，表面在各轴正方向上最多厚一格（[体素命中模型](gi-cache-architecture.md#体素命中模型)；这两层是在
  整格算实心、表面厚两格时定的，没有重新收窄过）。射线两端各留 2.5 格不测：起点在射线离开接收面
  这一层的地方（掠射角时更远），终点在进入面积光所在平面那一层之前（安装面挡不住自己的灯）。接收面一端没测的
  那段交给 4 步的屏幕空间接触阴影。体素是 0.25 m，阴影边缘带体素阶梯，小于约 0.6 m 的物体只有接触阴影。
  玻璃不挡这条阴影（`IVoxelWalkVisitor::StopsAt`）：PT 把穿过玻璃球的光以焦散送到地面，没有焦散时挡住就把
  这部分光整个丢了；其他体素行走仍在玻璃处停下。
  每个积分点代表灯面的四分之一（无 jitter 时用中心点代表整块灯），看作一个圆盘：DDA 经过的空格子里，距离场
  给出的到最近实心格的距离（L∞，整格）除以从接收点到灯的锥体在那里的半径，取最小值作可见度（距离场锥追踪，
  同 UE 的 distance field shadows），轴线进入实心格才算全遮。距离按整格计，锥体只有一两格宽时会画出距离场的
  等值线，所以软项在锥体半径从 1 格到 3 格之间淡入，更窄时仍是二值。接收面自身和面积光的安装面不算遮挡：
  格子的距离够到这两个平面（按 L∞ 度量，即欧氏距离除以法线的 L1 范数，否则倾斜的接收面会遮住自己）就跳过。
  半影是单侧的，细长的大灯又被近似成圆盘，所以小物体在大灯下的阴影仍比 PT 重：MaterialShowcase 的 6 m 灯带下，
  PT 的地面几乎看不出球的阴影，这里地面暗 14%（关掉体素阴影后差 2% 以内）。原因是角点在球内的格子整格算实心
  （比球面多出至多一格），以及 4 个积分点代表一块 6 × 3 m 的灯。
- **NoAmbient** 没有体素，只有 `r.lightObject.screenSpaceShadow`（默认关）的屏幕空间阴影。打开它时两种渲染器
  都按 `screenSpaceShadowDistance` / `screenSpaceShadowSteps` 走完整的屏幕空间 march，SoftwareModern 里它与体素
  可见度相乘。

代价（conf_room，1080p，SoftwareModern）：整帧 4.6 ms，其中体素 DDA 约 0.45 ms、接触阴影约 0.55 ms；解析
面积光比 2×2 积分点快约 0.25 ms。Cornell 的球下与方块阴影区从 0.39 / 0.23 降到 0.005 / 0.04。

## 光照通道拆分

- `RT_SINGLE_DIFFUSE` 保存直接光、直接 specular、玻璃透射与 emissive；
- `RT_AMBIENT` 只保存间接 diffuse（天空或探针 GI）；
- `RT_SINGLE_SPECULAR` 保存间接 specular：探针或天空沿镜面方向的 radiance × 镜面方向反照率 × 高光遮蔽，
  反射 pass 在它找到画面的地方替换；
- `RT_SPECULAR_ALBEDO`（这一族的 SurfaceBuild 不写它）保存镜面方向反照率与感知粗糙度，供反射 pass 使用；
  已注册发光体的像素写负的粗糙度；
- Standard kernel 对 `RT_AMBIENT` 乘 `pow(saturate(ao), strength)`，对探针间接 specular 乘由 AO 推出的
  高光遮蔽（Lagarde），compose 只做相加。

不要在 GTAO pass 后对总颜色整体相乘；那会把已有 CSM 的太阳光再次压暗，也会错误遮蔽 specular 和
emissive。若增加新的环境光项，必须先判断它属于可遮蔽的间接 diffuse，还是应留在不受 GTAO 影响的
直接/自发光通道。探针 GI 本身已含大尺度遮蔽，GTAO 只补足探针分辨率以下的接触阴影。

## 反射

探针只有六个方向，天空项室内全无遮挡，所以光滑表面只靠探针时映不出任何东西。反射分两步：

- **追踪**（半分辨率）：每个 2×2 块每帧发一条射线，起点在块内轮换。粗糙度 0.1 以下沿镜面方向，以上按 GGX
  可见法线分布每帧重新采样，靠 temporal upscaler 或渐进累积收敛到模糊的反射。射线按屏幕空间等距步进
  （`r.ssr.steps`，短射线更少），越到深度缓冲之后就二分细化。命中要满足三条，否则继续往前走：在接收面切
  平面之上（射线整条都在，所以平面以下的东西不可能被打到；这也是防止表面映出自己的原因：掠射时射线刚离开
  平面，在接下来很多像素里都比平面在像素中心的深度更深）、穿越点两侧都在厚度阈值（max(5 cm, 2% 视距)）
  之内（之后在表面后面不超过它，之前在那里表面的前面也不超过它；否则是从前景物体的轮廓背后滑过去，例如从
  旗子下面穿过、身后是远处的桌面）、表面朝向射线。结果写到 `RT_DISOCCLUSION_PING` 的左上四分之一：那张图属于追踪类渲染器的
  disocclusion filter，这一族从不运行它。
- **Resolve**（全分辨率）：每个像素取周围 3×3 个块的射线，按到射线起点的距离加高斯权重（宽度随粗糙度从
  0.6 增到 2 像素），只留与自己同一平面、法线相近的，按命中比例在探针结果上混合。粗糙度在
  `r.ssr.maxRoughness`（0.6）之前的最后四分之一里淡出。

命中处的 radiance 是该像素本帧已有的直接光加间接 diffuse，不含它自己的间接 specular（那正是 resolve 在
写的）。已注册的面光源与点光源的发光体命中后返回 0：它们的光已经由直接光的解析高光完整计入。未注册的
发光体（屏幕、灯箱）照常反射。

代价（conf_room，1080p）约 0.6 ms；全分辨率追踪要 1.45 ms。conf_room 金球（PT 0.196）从只用探针的 0.152
提到 0.185，桌面映出旗子与球。屏幕外的东西（金球上半部映的相机身后的房间）仍只有探针。

## 探针天空可见度的累积

烘焙把每面天空可见度存为 8 bit 滑动平均（`AmbientCubeBaker.slang`）。步长是差值的 `1/(n+1)`，很快
小于一个单位；`uint()` 截断会让有噪声的 probe 一路向下漂移，所以更新用随机舍入
（`AmbientBakeBlendSkyVisibility`）保持无偏。SoftwareModern 的天空项与 splat 光照直接使用这份数据；
改变它的含义时要 bump `AmbientBakeCache.cpp` 的 `kCacheVersion`，让磁盘缓存重烘。

## GTAO 采样语义

GTAO 从 `RT_PREV_DEPTHBUFFER` 的 NDC depth 和 `RT_NORMAL` 的 world normal 重建 view-space
position/normal。每个 half-resolution 像素在 2×2 full-resolution footprint 中轮转代表样本，并用
frame/pixel noise 旋转切片；世界半径投影到屏幕后钳制到 2..64 pixels。

`r.gtao.quality` 对应的 slice × step × two-side 样本数是：

| Quality | Slices | Steps | Taps |
| --- | ---: | ---: | ---: |
| 0 | 2 | 4 | 16 |
| 1 | 3 | 6 | 36 |
| 2 | 4 | 8 | 64 |
| 3 | 6 | 10 | 120 |

distance falloff 限制世界半径，thickness heuristic 降低深度断层造成的 halo。shader 输出原始
visibility；用户 strength 只在 `GTAOSkyOcclusion`（Standard kernel 调用）应用一次。不要在采样
shader 和着色/compose 重复加权。

## CVar 与调试

Engine 注册默认值是：`r.gtao.enable=true`、`quality=1`、`radius=1.0`、`strength=1.0`、
`thickness=0.5`、`debugMode=0`。strength 是 visibility 的指数，物理上就是 1。默认值曾是 5，依据是与 PT
对比时 1 偏亮，但那时的 PT 参考本身偏暗（见下文"与参考对比"）。与 `r.pt.reference` 按 32 像素分块比较线性
亮度，Cornell / conf_room / GIBootcamp / playground 的平均 |log2| 误差之和：0.5 → 0.547、1 → 0.556、
2 → 0.615；0.5 在三个场景略好、conf_room 略差，差别在噪声量级，保持 1。用户配置和 application override
可以改变实际值，因此排障时应读取当前 CVar，不要只看 `UserSettings` 成员初始化器。

**与参考对比**用 `r.pt.reference true`、`r.bounces 16`、渐进累积 1500 帧的 PathTracing：每个表面都抽一次
光源，俄罗斯轮盘赌结束路径，不查 SHARC、不用 ReSTIR、不在探针上终止。默认的 PathTracing 是实时路径
追踪器，不能当参考：第一次弹射到达的表面从不抽太阳，之后 `SecondaryDirectMode` TerminateIfLit 在第一个
被照亮的表面结束路径、丢掉那个表面自己的间接光——Cornell 天花板暗 12%，GIBootcamp 整体暗 9%、阴影里暗
得更多。2026-12-19 之前计划与提交里记录的 PT 对比数值都来自它。

PathTracing 画出的 HDR 天空背景比 PathTracingLite / SoftwareTracing / SoftwareModern 亮（MaterialShowcase
3–50%，playground 3–5%；大气天空完全一致），四者调用的是同一个 `Common.SampleVisibleBackground`，原因未查。
天空占画面大的场景（MaterialShowcase 上 40%）对比时去掉天空的行，否则背景差会算成着色误差。

`r.ssr.enable`（默认开）、`r.ssr.steps`（32）、`r.ssr.maxRoughness`（0.6）控制反射；关掉时间接高光
完全来自探针或天空。

`r.gtao.debugMode=1` 显示原始 AO visibility，`debugMode=2` 显示 `RT_AMBIENT`（已乘 AO 的间接
diffuse）。前者用于查采样/上采样，后者用于查光照拆分；二者都不是最终 tonemapped 画质基准。
SoftwareModern 还支持 AmbientCube debug view（`TryAmbientCubeDebugView`），直接显示探针数据。

## 明确没有时序 history

两个 renderer 都不创建或复制 color/AO/反射 history。反射射线每帧换方向，靠 temporal upscaler 积分，
没有自己的累积。`NextEngine::GetUniformBufferObject()` 对它们把
`TemporalFrames` 设为 0；primary jitter 只在 temporal upscaler 生效时打开。Motion output 仍是
upscaler contract 的有效输出，但不能据此宣称它们在执行引擎 TAA。

若未来加入新的时序 AA/AO/GI，必须由 upscaler contract 或独立、明确的 feature design 定义资源与
生命周期，不能恢复已删除的通用颜色 history。通用约束见
[直接样本后处理与 Upscaler 输入链](direct-sample-post-chain.md)。

## 修改与验证

修改这条路径时至少对比：

- GTAO 开/关、四档 quality、两个 debug mode；
- sky/sun/emissive 分离、CSM、HDR/SDR；
- 室外开阔场景（`playground.glb`：开阔草地亮度应与 SoftwareTracing 一致，低于无遮蔽的 NoAmbient）、
  封闭室内（`CornellBox.proc`：注册面积光不应双算，墙面有 color bleeding）、材质场景（金属、玻璃）；
- NoAmbient 的材质 preview SceneOverride，以及两个不同相机。

屏幕空间 AO 不能表示屏外或大尺度封闭关系，那是探针 GI 的职责；不要在 NoAmbient 上用增加
radius/strength 掩盖这一边界。

按 Engine 范围构建 `gkNextRenderer gkNextUnitTests`，用 `gnb shot` 或 `gnb validate`（切换
`r.rendererType` 1/2/4 截图对比）检查画面；GTAO 代表样本会随帧轮转，画质修改还应观察连续帧和相机
运动，而不是只看一张稳定帧。
