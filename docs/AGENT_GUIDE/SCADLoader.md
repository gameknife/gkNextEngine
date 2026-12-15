# SCAD（OpenSCAD DSL）加载器

本文记录当前 `ScadLoader` 可选模块。它实现 OpenSCAD 风格子集，不是完整 OpenSCAD 兼容层；功能判断以 `src/Modules/ScadLoader/` 和 `[Scad]` 单测为准。

## 入口与文件

应用链接 `ScadLoader` 后，在加载/扫描场景前调用 `Modules::Scad::Register()`，把 `.scad` loader 注册到 `Assets::FLoaderRegistry`。主要文件：

- `ScadModule.*`：模块注册。
- `FScadLexer.*` / `FScadParser.*` / `FScadTypes.h`：词法、AST 与值模型。
- `FScadEvaluator.cpp`、`.Expr.cpp`、`.Geometry.cpp`：作用域、语言求值和几何分发。
- `FScadGeometry.*` / `FScadCsg.*` / `FScadTess.*` / `FScadText.*`：图元、Manifold boolean、earcut 和 FreeType text。
- `FScadShared.*`：scene 与 rig 共用的 `use/include` 闭包、坐标转换和法线工具。
- `FScadSourceIndex.*`：顶层语句与 module/function 定义的**字节区间索引**。parser 在解析时
  记录每条顶层语句的 `[begin, end)`（`ScadParser::Parse` 的 `outTopLevelSpans`），`use/include`
  只做掩码不删字节，因此索引里的偏移直接寻址调用方的原始源码。编辑器靠它做单语句改写；
  `ApplyScadSourceEdits` 从后往前套用编辑并丢弃重叠的陈旧区间。
- `FScadLoader.*`：颜色桶、module 调用树、Model/Node/材质组装。
- `FScadRig.*`：ScadRig 资产读取；约定见 [ScadRig](ScadRig.md)。

不要再从旧的 `src/Engine/Assets/Loaders/FScad*` 路径寻找实现；2026-06-10 后它属于 `Modules/ScadLoader`，Engine 核心不依赖该模块。

## 数据流

```text
.scad + use/include closure
  → Lexer → Parser → AST
  → evaluator（动态变量作用域、局部 module/function 定义、transform/color 栈）
  → SCAD-space triangle soup + user-module 调用树 + RGBA bucket
  → loader：Z-up → Y-up、scale、法线、材质、Model/Node 层级
```

坐标转换是右手 Z-up 到右手 Y-up：`world=(x,z,-y)`，等价绕 X -90°，不翻 winding。`sys.scadToWorldScale` 写入 `ScadLoadOptions::scadToWorldScale`，默认 1；默认 `smoothAngleDegrees=35`。

每个 user module 调用实例形成逻辑 Node；直属几何按量化 RGBA 分桶并尽量合并进多-section Model。材质槽超过引擎上限时拆成同名 render 子节点。alpha `< 0.99` 的 bucket 使用透明 Dielectric 路径。

**"直属"是字面意思**：只有 module body 里由 builtin 产生的几何留在该 Node 上，body 里每一次
user module 调用都另开一个子 Node 带走自己的几何。库里的材质包装（`ab_gold(c) { ... }` 这类
`gk_material` 的一行别名）也是 user module，所以一个 kit 件的调用节点常常自己不画任何东西，
几何全在下面一两层。玩法代码按模块名索引到的是那个调用节点，隐藏/显示/量尺寸要走
`Assets::NodeUtils` 的 `SetVisibleRecursive` / `SetRayCastVisibleRecursive` /
`GetSubtreeWorldBounds`，只改根节点会静默无效。

**`gk_flatten() { ... }`**：声明"以下全是几何、不是场景结构"，抑制子树内的 Node 创建，
几何并入最近的外层 Node。规则库（`kit_road` 把一张路网表展开成几千个子段调用）必须用它——
否则每个 module 调用各成一个 Node，也就各成一个 Model 和碰撞体。实测 1km 香港 tile
不加是 7683 个 Node、物理 shape cooking 1.2 秒；加上后 90 个 Node、34 毫秒。
分块粒度仍由调用方控制，每块要留在 65535 三角的 Model 上限之下。

**每个 user module 调用的具名参数写进 `Node::metadata`**（`"k=v;k=v"`，`ParseScadMetadata` 读回）：
数字、布尔、字符串照原样；扁平向量写成逗号连接的元素（`travel=0,0,3`、`on=plate_a,plate_b`），
嵌套向量、range、含分隔符的字符串被丢弃。`MetadataNumber` 要求整个值都是数字，向量不会被当成它的第一个元素。

**`collision = "none"`**：module 带这个参数时，整棵子树的网格以射线不可见方式构建——不生成隐式静态碰撞体，
CPU 射线（镜头吊臂、拾取、NavGrid）也穿过它。收集物、触发区、纯装饰用；默认参与碰撞。

**引擎节点 instance id = 节点在加载输出里的序号**，同一次加载内唯一。不要拿它去匹配求值器的
`instanceId`（64 位，并行求值时每条顶层语句从 `(k + 1) << 40` 起编号）；要回到源码用根节点的
`scad-placement:<字节偏移>` tag。

**给"边编辑边运行"的宿主**：`Modules::Scad::Register()` 同时注册了 `.scad` 的源文件预检
（`FLoaderRegistry::FindSceneSourceCheck`：只解析 use/include 闭包、不求值，返回首个错误和全部依赖文件），
每次加载也会发布加载报告（`FindLoadReport`：成败、警告原文、依赖、节点数、三角数、耗时、递增 serial）。
引擎在解析新文件**之前**就丢弃当前场景，所以一个运行中重建关卡的宿主必须先预检；C# 侧是
`Assets.CheckSceneSource` / `GetSceneCheckReport` / `GetSceneLoadReport`，用例见 [ScadPlay](ScadPlay.md)。

`SceneEvalResult::SceneNode` 同时保留 module 调用的源行、求值后的具名参数、调用点颜色和
局部变换。ScadLibrary 使用这些作者元数据沿 module 调用树提取 Kit 实例；它不改变
运行时 Node/Model 的装配语义。

## ScadLibrary 的统一场景文档

**一个 `.scad` 根文件没有"类型"。** `FScadSceneDocument`（`Application/Editor/ScadLibrary/
ScadSceneDocument.*`）把打开的文件解析成一串顶层节点，逐条分类：

| 节点 | 源码形态 | 归谁编辑 |
| --- | --- | --- |
| `Instance` | `[color] translate rotate scale kit_module(args);` | 对象列表 + 视口 Gizmo |
| `Terrain` | `TERR = [...]` 赋值与 `gk_terrain(TERR)` 调用 | 地形画布 |
| `TerrainRule` | 顶层 `ter_*` 贴地规则 | 过程规则列表 |
| `Source` | 其余一切：循环、条件、`module`/`function` 定义、自由几何 | 源码页，可整条开关 |

四类在同一个文件里共存：`source/` 下的程序可以直接加实例和地形，`evaluated/` 下的实例
列表也可以加循环。目录只决定归档位置，不再决定能用哪个编辑器。

被识别为 `Instance` 的条件是保守的：变换参数必须是字面量，且按 `color → translate →
rotate → scale` 顺序最多各出现一次，终点是 kit 表里能解析到的 module。不满足就留作
`Source`——对象编辑器只认领它能逐字写回的语句。终点调用的实参**从源码字节切片**读取，
所以 AST 打印不回来的表达式也能原样保留。

写回是**按语句拼接**（`FScadSceneDocument::BuildSource` + `ApplyScadSourceEdits`），只重写
真正改动过的语句：文档保留解析时的实例副本与 terrain/规则序列化快照，逐条比对。打开再保存
一个没动过的场景是字节级 no-op，注释、格式和不支持的语法全部保留。`Test_ScadSceneDocument.cpp`
用 `old_city.scad` 与 `terrain_layout_demo.scad` 守这条不变量。

### 逐节点关闭与展开

`Source` 节点里的**调用语句**可以原地关掉——在语句前加 OpenSCAD 的 `*` 修饰符，求值器
（`FScadEvaluator.Detail.h` 与 `.Geometry.cpp`）本来就跳过它。赋值和 `module`/`function`
定义不接受修饰符，`FScadSceneDocument::IsSwitchable` 会拒绝。

"关闭并展开为实例"求值**整个文件**（结构依赖它前面的变量和 module，片段无法单独求值），
按顶层语句的行区间 `[line, endLine]` 把 root SceneNode 归属回该语句，转成实例写在它后面，
再关闭原语句。这是过去"整文件 Source → Evaluated 转换"的逐结构替代品；保存前可撤销。
若该结构只产生图元或未知模块（没有可归属的 Kit root），操作会带原因失败，而不是静默产出空结果。

### Gizmo 与点选

场景对象 Gizmo 在引擎 Y-up 与 SCAD Z-up 之间用 `ScadToWorldBasis` 双向转换。
拖动期间直接更新匹配实例的运行时 Node，并用 `Scene::MarkTransformDirty()` 刷新 GPU 变换；
松手把该实例写回它所在的那条语句，不重写文件其余部分，也不触发 SCAD 重载。

视口点选使用引擎 CPU Picking 返回的 render-node instance ID，再沿 `Node::GetParent()` 向上
追溯 Kit 调用节点，优先匹配 evaluator 保留的稳定 instance ID，同名实例以世界变换消歧。
选中状态同步到对象列表和 Gizmo；首次点选的同一次鼠标按压不会立即抓取刚出现的 Gizmo。

## 当前语言面

- **图元 3D**：`cube`、`sphere`、`cylinder`(含 r1/r2 圆锥)、`polyhedron`
- **图元 2D**（在 extrude 内）：`circle`、`square`、`polygon`(含 `paths` 洞)、`text`(FreeType, CJK)
- **变换**：`translate`、`rotate`(欧拉/角轴)、`scale`、`mirror`、`multmatrix`、`color`(rgba/命名色)、
  `gk_material`(颜色 + roughness/metalness)、`gk_texture`(过程纹理印花)
- **CSG**：`union`、`difference`、`intersection`、`hull`（Manifold）；`minkowski`(近似为 union)
- **拉伸**：`linear_extrude`(凹/带洞/嵌套变换)、`rotate_extrude`(angle，360 闭合/部分端盖)
- **控制流**：`for`(笛卡尔多绑定)、`if/else`、`let`、`intersection_for`(按 for)
- **表达式位置的 `let`**：`function f(v) = let (l = norm(v)) [v[0]/l, v[1]/l];`。规则库的
  函数体靠它给共享子式命名（`kit_geo_city` 的轮廓外扩、`kit_road` 的单位向量）；
  没有它只能把每个共享项内联展开，既难读又重复求值。绑定不外泄，且 `let` 覆盖的是
  **整个**后续表达式（`let (a = 1) a + 2` 得 3）。列表推导里的 `let` 语义不变（拼接元素）。
- **`include <f>` 在指令处展开**：被包含文件的顶层语句（赋值与几何）按 OpenSCAD 语义插在 `include`
  那一行的位置，嵌套 include 深度优先展开；主文件里 `include` 之后的顶层赋值可以直接用被包含文件的
  常量（`W = SIDE * 3`）。`use <f>` 仍只引入 module/function。以前被包含文件的语句被追加到主文件末尾，
  依赖它们的顶层赋值全是 undef（NextWandering 生成的 `n017_layout.scad` 因此报过 485 条 warning）。
- **语言**：`module`/`function` 定义（含局部 helper 与后向引用）与默认参/关键字参、`children()`/`children(i)`/`$children`、list comprehension(`for`/`if`/`let`/`each`)、`echo`/`assert`/`str`、`$fn`/`$fa`/`$fs`（作用域赋值或按调用传参）
- **内置函数**：`max min abs floor ceil round sqrt pow exp ln log sign sin cos tan asin acos atan atan2 len norm concat str`（三角函数为角度制）
- **引擎扩展（`gk_` 前缀，非 OpenSCAD 标准）**：`gk_terrain(TERR)` 低模高度场地形 module +
  `gk_terrain_height(TERR,x,y)` / `gk_terrain_info(TERR,x,y)` 纯函数（`FScadTerrain.{h,cpp}`）。
  TERR 的 `["hmap", ...]` 算子可引用 `.hmap` 二进制 side-car（真实 DEM 等采样高度场），
  路径为 runtime-root 相对、经 `ScadReadAsset` 读取，pak 与 loose 行为一致。
  地形桶带 faceted 标志（loader 跳过法线平滑）、水面桶拆分为 `__water` 子节点（rayCast 不可见、
  无物理体）、地形数据经 `SceneTerrain` payload 挂成引擎 `TerrainComponent`。
  `gk_terrain(TERR, water=[c|undef, roughness, metalness])` 只给水面桶设 `gk_material` 参数。
  详见 `AGENT_GUIDE/ScadTerrain.md`。

`gk_material(c, roughness = 1, metalness = 0, alpha = 1) children();` 是材质表达扩展。
`roughness` 和 `metalness` 都会被限制到 `0..1`，并随几何桶传入 GPU 材质；未包在
`gk_material` 中的旧 `color()` 仍然生成 roughness=1、metalness=0 的 Lambertian，
因此既有资产不改变外观。材质参数也参与颜色桶合并键，避免相同颜色的玻璃和墙面被错误合并。

**roughness < 1 的电介质不是"稍微粗糙一点的漫反射"**：它走 Mixture 模型，在整块表面叠一层
约 3.4% 的 GGX 镜面高光，路径追踪下布料、帆布、纸板会因此发灰、像塑料。布料一律用
`roughness = 1, metalness = 0`（Lambertian），质感交给 `gk_texture`；高光只留给真正有光泽的
材料——皮革（0.45~0.65）、哑光漆（0.7~0.75）、塑料扣（0.45）、清漆木（0.4）、油浸木（0.6~0.65）、
橡胶（0.85）、金属件（metalness 0.9~1）。同一件装备里按部件分层，比整件一个粗糙度更有质感。

**触感与自发光参数（只认关键字参数）**：`gk_material(c, roughness, metalness, ior = 自动, subsurface = 0, sheen = 0, emission = 0)`。
不写时与以前逐字节一致。映射集中在 `Assets::Material::Surface`（`Material.hpp`），场景节点与
ScadRig 部件（`FRigPart::sectionStyles` → `SceneBuilder::AddRigSectionMaterial`）共用：

| 参数 | GPU 字段 | 效果 |
| :--- | :--- | :--- |
| `ior`（1..2） | Mixture `RefractionIndex` / `RefractionIndex2` | 非金属 F0 = ((ior−1)/(ior+1))²。抹灰/陶土/风化木 1.18~1.25 只有约 1% 的温润微光泽。不写时：roughness < 1 为 1.45；roughness = 1 但带了 subsurface/sheen 时为 **1.0（无镜面）**，所以布料写 `sheen` 不会裹上塑料膜。 |
| `subsurface`（0..1） | Mixture `Reserved2` | 漫反射余弦换成能量守恒的包裹 `saturate((N·L + w)/(1 + w)²)`，`w = 0.45·subsurface`；包裹多出来的光（明暗交界带）带暖红色，再乘反照率。皮肤 0.5 左右，蜡与温润木件更低。 |
| `sheen`（0..1） | Mixture `Reserved3` | 掠射角织物绒光 `sheen·0.25/π·mix(1, base, 0.5)·(1−N·V)⁴·saturate(N·L + 0.3)`，正面保持哑光、轮廓泛光。外套、裤装、背包 0.3~0.5。 |
| `emission`（> 0） | `Material::DiffuseLight(c * emission * 50)` | 自发光面光源（标度对齐 glTF `KHR_materials_emissive_strength`，`1..50` 即可在日光/极寒天光下自然发亮），直接产生 HDR 辐射亮度并在 PathTracing / GI 烘焙中照亮周围几何；可叠加 `gk_texture` 印花。样板场景：`assets/scad/source/others/gk_emission_demo.scad`。 |

**透光窗玻璃**：`gk_material(..., shadow = false)` 的几何进独立的 `<节点名>__glass` 子节点：照常绘制、
照常碰撞（射线拾取、物理），但不投阴影（不进太阳阴影射线的 TLAS mask，也不进 CSM）、不进光追场景
（`SetRayTraceVisible(false)`，GI 与天光射线穿过它）、不参与 GI 烘焙。室外看它仍是深色高光的反射板，
太阳和天光则能穿过窗洞照进屋里。NextDayz 的四个地域 kit 的 `*_m_glass()` 都用它。

`gk_foliage(c, transmission = 0.65, thickness = 0.10) { ... }` 生成 `Material::Foliage`（Lambertian +
`Reserved2/3`），走引擎给运行时草地做的主表面背光透射：逆光时叶面被太阳透亮。它只作用于主表面
直接光；透射阴影射线穿过的距离由 `thickness` 限定（≤ 0.35 m），整团闭合的大树冠背面会挡住它，
所以透光主要出现在树冠边缘和薄团块上。外层的 `gk_texture` 印花保留。

树木灌木的共用积木在 `assets/scad/lib/gk_flora.scad`（`gf_` 前缀），各地域 kit 的 `*_nature_*`
都用它：`gf_trunk` / `gf_limb` / `gf_limbs` 是 `gk_sweep` 树干与枝（根部外扩、略弯、根颈埋进地面
0.1 m）；`gf_crown` 是"核心椭球 + 上表面团块"的阔叶树冠，`gf_shrub` 是贴地灌丛，`gf_conifer`
是边缘下垂的层叠枝盘（`gf_tier`，不是纸片圆锥）。三者都包在 `gk_crease(70) gk_puff_normals(...)`
里——先把每个团块的 45° 棱面法线抹平再按体积外弯，否则棱面还在；叶子是 `gk_foliage`，颜色按团块
高度走三档色阶（`gf_ramp`：底部偏暗偏冷、顶部偏亮偏暖），一棵树最多三种叶材质。树皮 `gf_bark`
带 `bark` 印花。

着色器侧（`common/BSDF.slang`）：`BSDFWrappedDiffuseCosine` / `BSDFSheen` 两个辅助函数被所有直接光
入口共用——追踪类渲染器的太阳与灯光 NEE（`Lighting.slang`，含 ReSTIR 目标函数）和 NoAmbient；
subsurface 与 sheen 为 0 时它们退化为原来的 `saturate(N·L)` 与 0。只修饰直接光的漫反射项，采样的
BSDF、pdf 与次级射线不变。

平滑低模表面的明暗交界线：太阳阴影射线若从平面三角形出发，会被相邻面挡住，在插值法线仍朝光的
地方切出台阶状的阴影边（包裹光下更显眼）。主表面重建（`get_material_data`）按 Hanika 2021
"Hacking the shadow terminator" 算出顶点法线所描述的光滑曲面高出该三角形多少（平面、凹处、背面为 0），
以 8 bit 对数量化存进 `RT_BSDF_DATA.y` 的高 8 位（`Shader/SurfaceBuffer.slang`）；主命中的太阳与
灯光阴影射线（含 ReSTIR 的可见性校验）和 CSM 查询都从沿着色法线抬高后的点出发。代价是约一个
三角形弓高（几毫米到几厘米）以内的接触阴影会变淡。

### 雕塑原语与法线控制

引擎原生生成网格，不走 Manifold，也不靠 `hull()` 拼。对照台：
`gnb shot --scene assets/scad/source/others/gk_sculpt_demo.scad`。

- **`gk_round_box(size, r = 0.02, segs = 3, power = 2, center = true)`**：圆角盒。每 1/4 圆弧
  `segs` 段；每个面拥有自己的平面部分和两侧 45° 以内的圆弧，所以六个面在接缝上共用完全相同的
  顶点（水密，平滑法线跨缝连续）。`segs >= 3` 时相邻面夹角 ≤ 30°，在默认 35° 阈值下整块圆角
  连续受光；`segs = 1` 是单段切角，保留折痕。`r` 钳到 `0.49 * min(size)`，`r = 0` 退化为 `cube`；
  `power > 2` 把角收成超椭球（越大越方）。`center` 缺省为 true（与 `cube` 相反）。
- **`gk_sweep(points, radii, fn = 12, cap = "round", twist = 0)`**：沿 ≥ 2 个 3D 点的弦长参数化
  Catmull-Rom 曲线扫掠圆截面；`radii` 是一个数或每点一个半径（线性插值）。截面沿平行传输
  （最小扭转）标架推进，拐点不会像 Frenet 标架那样翻转 180°。`cap`：`"none"` 开口 /
  `"flat"` 平盖 / `"round"` 半球盖；`twist` 为全长累计旋转角（度）。用于弯曲树干、枝杈、
  管线、织带。
- **`gk_box_batch(boxes)`** 批量生成同一材质的盒子，例如矿场碎石。`boxes` 中每项为
  `[position, rotation, scale]`，依次对应 `translate`、欧拉角 `rotate`（度）和 `scale`，每个向量有三个数。
  所有项共用一个居中单位立方体，直接合成一份三角网格。
- **`$gk_detail`**（默认 1）：两个原语的细节倍率——`segs`、`fn` 与扫掠的弯折采样都乘它。
  给弱设备烘焙时在文件顶层写 `$gk_detail = 0.5;`。
- **`gk_crease(angle) { ... }`**：子树里生成的全部几何（包括嵌套 module 自己的节点）改用
  `angle` 度作为法线平滑阈值；`0` 为纯硬面。`$fn = 8` 的柱/球相邻面 45°，默认 35° 下是硬棱
  八棱柱，`gk_crease(50)` 才读成圆的。穿过 `difference` / `hull` / `intersection` 时结果沿用
  第一个子件的设置。
- **`gk_puff_normals(strength = 0.65, upBias = 0.25) { ... }`**：把子树当成一团体积（多球拼的
  树冠、灌木）：法线按 `normalize(mix(N, normalize(P - C + up * upBias * R), strength))`
  弯向包围盒中心 `C` 的放射方向（`R` 为包围盒最长边的一半），消掉球与球穿插处的黑缝。
  它会像 `gk_flatten` 一样压平子树（中心只对留在同一节点的几何有意义）；内层的
  `gk_puff_normals` 保留自己那一团。

实现：几何带 `ScadShading`，进桶时记成 `SceneMeshBucket::normalSpans`（按三角形区段，
所以一个 `gk_flatten` 的整片树林可以每棵树各自一团）。`gk_round_box` / `gk_sweep` 还**自带
精确法线**（`SceneMeshBucket::normals`，与 tris 平行，零向量 = 由加载器算）：按位置邻接估出的
顶点法线在圆角拐角处会偏 6–12°，渲染出一道凹痕；精确法线随变换走逆转置，镜像下仍朝外。
经过 `difference` / `hull` / `intersection` 的结果是新几何，回落到估算法线。场景加载器、
ScadRig 部件和 Web 关卡都用 `ScadComputeShadedNormals`：不同阈值的三角形分组各自平滑，
精确法线覆盖估算值，最后做 puff 弯折（弯过头、背向自身三角形的法线会被拉回正面一侧）。

平滑法线在低模轮廓处会背向相机（三角形朝向相机，插值法线却朝外），过去这些像素被当成背面
着色成黑边。主表面重建（`common/GeneralFunc.slang` 的 `get_material_data`，所有渲染器共用）
现在把这种法线掰回可见一侧，与浮雕法线的处理一致。
作为调用参数传入的特殊变量与 OpenSCAD 一致：`cylinder(r = 1, $fn = 8)`、`kit_part($fn = 12)`、
`translate(v, $fn = 6) { ... }` 里的 `$fn`/`$fa`/`$fs`（以及任何 `$` 变量）在调用方作用域求值，
只对这一次调用及其整棵子树生效（user module 的函数体、嵌套 module、`children()` 都按动态作用域看到它；
module 体内再赋值或往下再传则覆盖），不会泄漏到下一条语句。`for`/`let`/`echo`/`assert` 的具名参数仍是
它们自己的绑定。

### 烘焙顶点遮蔽与宏尺度打散

加载器给每个 SCAD 网格顶点烘一个遮蔽值，并给带印花的静态表面打一个"宏尺度打散"标记，
都放在 `Vertex::Tangent.w` 的幅值里（`w = ±(1 + payload/64)`，符号仍是切线手性；GPU 上是
`GPUVertex::tangentw` 高字节的 bit 2..7，见 `Vertex.hpp` 的 `EncodeTangentW` 与着色器
`UnpackVertex`）。其它加载器写 ±1，payload 为 0，glTF / LDraw 外观不变。

- **遮蔽**（`ScadComputeVertexOcclusion`，暗化上限 `kVertexMaxOcclusion = 0.45`）：
  - 腔体：邻接顶点高出该顶点切平面（内角、褶皱、口袋缝）就变暗；三角形越大衰减越多，
    免得一个顶点值抹满一整面大墙。
  - 接地：竖直面朝本地高度 0 渐暗（0.6 m 内淡出），即建筑、道具在自己坐标系里的"墙根"；
    地板、屋顶这类水平面不受影响。ScadRig 部件只有腔体项（骨骼坐标的 z = 0 不是地面）。
  - `gk_ao(strength = 1, ground = 0.35) { ... }` 按子树调整，`0` 关闭对应一项；地形、道路贴花、
    水面不烘。
- **宏尺度打散**：带 `gk_texture` 的场景网格（含地形印花）在着色器里按世界坐标 xz 叠两层
  低频噪声（约 13 m 与 37 m，明度 ±6%、冷暖 ±3%），打掉印花在长墙、长路上 2–3 m 一次的
  重复感。角色部件不打（印花不该随世界位置漂移）。
- 两者都在主表面重建里作用到反照率（`SceneSampling.ApplyVertexShading`，遮蔽处略偏冷），
  所以对所有走主表面缓冲的渲染器生效；次级弹射命中点不读它。

### `gk_texture`：过程纹理印花

`gk_texture(name | graph, palette = [[r,g,b], ...], scale = 0.5, seed = 0, relief = 1, cylinder_radius = 0, polar_caps = false, decal_repeat = 0) children();`

**平面喷漆与细节贴图**。车位等大面积标线可用命名参数 `decal_repeat` 开启距离场贴花，默认 0 关闭。参见
`kit_wandering_haul.scad` 的 `_nw_floor` 和 `nw_parking_lines`。只用于无特殊表面样式的不透明非金属。
外层 `gk_material` 指定漆色，`tx_surface` 的颜色和高度给出底材与微表面法线。取 `scale=18, decal_repeat=18`
时，标线覆盖 18 米，底材细节每米平铺一次。外层材质的粗糙度用于底材，图中 `rough` 是漆面粗糙度（原始 UV），两者按掉漆后的覆盖率混合。金属度为零，借用空出的 MRA 蓝通道，
在图中写 `metal=tx_add(0.5,tx_mul(stencil,3))`，其中 `stencil` 是以米计的有符号距离，漆内为负。
渲染时用底材明暗变化侵蚀边缘，按像素覆盖范围抗锯齿。贴花和底材共用同一表面与 UV，不需要另建标线几何。

图案而不是形状的表面——迷彩、雨点纹、帆布织纹、皮革粒面——用几何去拼要上千个小片，还像贴纸。
`gk_texture` 让加载器在 CPU 上烘焙一张可平铺的 sRGB 贴图（`Engine/Assets/Loaders/ProceduralTexture`），
默认给这些三角形按**物体自身坐标**做盒投影 UV（每个三角形取法线最朝向的平面，侧面的 v 沿 +Z，
所以竖条纹保持竖直），材质照常采样 `DiffuseTextureId`。规则：

- **最终反照率 = 外层 `color()`/`gk_material()` 颜色 × 印花**（同 glTF baseColorFactor）。迷彩用白色
  材质 `gk_material([1,1,1], roughness = 1) gk_texture("woodland")`，叠层压暗用 `[0.85,0.85,0.85]`；
  织纹 / 皮纹（默认白色色板，只调明暗）直接乘在本色上：`gk_material(c, 1) gk_texture("twill", scale = 0.1)`。
  没有外层颜色时几何默认 0.78 灰，印花会被压暗。
- `gk_texture` 与 `gk_material` 可任意嵌套：内层 `gk_material` 保留外层印花，`gk_texture` 保留外层粗糙度 / 金属度。
- `scale` 是一个平铺单元覆盖的 SCAD 长度（米），只影响 UV，不影响烘焙；色板和 seed 决定贴图内容，
  相同内容全进程只烘焙、上传一次（主线程同步上传，加载线程走异步 PNG 上传）。
- `cylinder_radius` 大于零时，以 `gk_texture` 所在坐标系的局部 Z 为圆柱轴，侧面 u 沿圆周、v 沿轴向。
  圆周按参考半径和 `scale` 取整圈的平铺次数，闭合处相位连续。实心端面默认做平面投影；环形端面可设
  `polar_caps = true`，让 v 沿半径、u 与侧壁的周向对齐。环的参考半径通常取内外半径的平均值。
- 印花名就是 `assets/scad/lib/gk_texgraph.scad` 里的 `tex_<名字>()`（见下一节，全部用 SCAD 写成，
  C++ 里没有任何图案）：`woodland`（M81 式四色大斑块 + 黑色枝条）、`digital`
  （俄式"数码植物"像素迷彩）、`desert`（DBDU 六色"巧克力片"）、`flora`（VSR-98 竖向"西瓜皮"条纹）、
  `rain`（东德雨点纹）、`canvas` / `twill`（帆布 / 斜纹织纹）、`grain`（皮革粒面）；地表：`meadow`
  （草甸斑块）、`dirt`（土面与碎屑）、`gravel`（碎石）、`asphalt`（沥青：补丁与裂缝）、`rock`（岩层与
  裂隙）；建筑：`plaster`（抹灰：污斑、雨痕、局部剥落露出砖色）、`brick`（顺砖错缝）、`tiles`
  （陶瓦行与苔）、`planks`（竖板与节疤）、`stone`（乱石砌与地衣）、`concrete`（模板线与水渍）、
  `mudplaster`（稀树草原泥 / 牛粪抹墙：手抹弧形抹痕、新补泥片、浅干裂）。砖、瓦、石、板每块带一点
  冷暖色相差（`_tint`，只改色相不改明暗）；地表与抹灰的高频碎坑压得很低，质感是大块柔和的明暗；
  旧金属与木：`chipped`（漆面剥落露钢）、`rust`（钢面锈斑、锈皮与流痕）、`worn`（发蓝 / 磷化涂层
  磨穿处露出亮钢）、`woodgrain`（顺 +u 的连续年轮木纹，枪托、家具）；以及 `corrugated`（锈瓦楞铁）、
  `flagstone`（不规则石板）、`bark`（树皮）、`brickwall`（参数化砖墙）、`tigerstripe` / `splinter`（迷彩）。
  不给 palette 时用该印花 `tx_palette()` 的默认色；迷彩自带一层斜纹织纹明暗。未知名字会告警（列出全部
  已知印花）并按无印花处理。
- **地表 / 建筑印花是调制纹理**：默认色板接近白色，只做低对比、色阶化的明暗（剥落、苔、地衣这类
  第二色由 palette[1] 控制），乘在本色上。它们的作用是给块面加一点颗粒，造型仍由低模块面的明暗承担——
  单测守着这条（均值 > 160、标准差 < 40）。`scale` 取真实尺度：砖 ~1.2 m、抹灰 ~3 m、草地 ~9 m。
  建筑 kit 的做法见 `kit_bohemia.scad` 的 `bh_m_*`：多孔材料（抹灰、砖、石、木、陶瓦、水泥板）一律
  `roughness = 1` + 印花，只有油漆、釉面、玻璃、水、金属保留高光。地形的 `gk_terrain(TERR, detail=true)`
  自动给各 biome 配印花，见 [ScadTerrain](ScadTerrain.md)。
- 带印花的几何单独成一个材质分段（计入每部件 16 段的上限）；ScadRig 部件把它记在
  `FRigPart::sectionTextures`，`SceneBuilder::AddRigSectionMaterial` 取贴图。没有 GPU 贴图池时
  （单测、纯 CPU 工具）材质无贴图但 UV 与印花描述照常保留。
- 样板场景：`assets/scad/source/others/gk_texture_patterns.scad`。

#### 用 SCAD 写印花：纹理节点图（`gk_texgraph.scad`）

**所有印花都是 SCAD 写的纹理节点图**，C++ 只负责求值、烘焙和上传。`gk_texture` 的第一个参数是印花名
或一张节点图：`assets/scad/lib/gk_texgraph.scad` 的 `tx_*` 函数只返回列表数据（`tx_fbm(4)` →
`["fbm", 4, 4, 4, 0]`），加载器把整棵树编译一次（`Engine/Assets/Loaders/TextureGraph`：校验每个节点、相同
子树合并、规范文本作内容键），再在 C++ 里逐 texel 求值——写法在 SCAD，速度是原生的（一张 256² 约 50~100 ms）。
**印花名**由 `Modules/ScadLoader/FScadTexturePrints` 解析：`gk_texture("plaster")` = 库里的 `tex_plaster()`，
求值、编译一次后缓存，库文件改了自动重读（地形印花同样走这里）。在库里加 `function tex_foo() = tx_surface(...);`
就多了 `gk_texture("foo")`；带参数的印花直接调用：`gk_texture(tex_brickwall(rows = 12))`。
不做"每个 texel 调一次 SCAD 函数"：65536 次解释执行太慢，而且"按覆盖率切"这类整图运算表达不了。

```scad
use <../lib/gk_texgraph.scad>
// 30% 覆盖的锈斑：锈是电介质、粗糙、凸起；其余是较光滑的钢。
rusty = tx_top(tx_fbm(5, octaves = 4, seed = 1), 0.3);
gk_material([1, 1, 1], roughness = 0.8, metalness = 0.9)
    gk_texture(tx_surface(tx_select(rusty, tx_palette(1, [0.22, 0.08, 0.03]), tx_palette(0, [0.5, 0.5, 0.5])),
                          height = rusty, rough = tx_select(rusty, 1, 0.5), metal = tx_select(rusty, 0, 1),
                          tilt = 12), scale = 0.8) cube([1, 0.02, 1]);
```

- 根是 `tx_surface(color, height, rough, metal, tilt, blur)`：颜色、起伏高度（烘成法线，只看坡度）、
  粗糙度系数、金属度系数（烘成 MRA）；`tilt` 是最陡 10% 像素的坡度（度），`blur` 是斜面模糊（texel）。
  之后是同一条路：反照率 × 外层颜色、`relief`、`seed`、`palette`、切线、MRA 规则对所有印花都一样。
- 每个节点求值成 RGB，标量三分量相同；数字和 `[r,g,b]` 自动广播，颜色与标量可混算。
- 场：`tx_u/v`、`tx_fbm`（周期 fBm，`cells_v` 少则沿 u 拉长）、`tx_cells`（Voronoi：`dist`/`edge`/`rand`）、
  `tx_course`（砌块：`fu`/`fv`/`edge`/`rand`/`row`/`col`）、`tx_weave`、`tx_stripes`、`tx_checker`、`tx_hash`、
  `tx_palette(i, 默认色)`（可被 `gk_texture(palette = ...)` 换色）。运算：`abs/fract/invert/posterize/smoothstep/
  step/band/pow/add/sub/mul/min/max/mix/select`，`tx_top(field, f)` 按排名精确切出 f 比例。域变换：
  `tx_warp/tile/shear/pixelate/offset`。网格数都是整数，所以任何组合都无缝平铺。
- 写错时加载告警，指出节点和期望参数，并带路径（`<- argument 2 of 'mul'`），几何照常无印花加载；
  `undef` 参数单独提示（多半是参数没给或函数名写错）。注意本求值器没有 `is_undef()`，用 `x == undef`。
- 样板见 `gk_texture_patterns.scad`。新印花写成 `gk_texgraph.scad` 里的 `tex_<名字>()`；单测会对库里
  每个印花检查无缝、确定性、起伏坡度范围，地表 / 建筑印花还要守低对比（均值 > 160、标准差 < 40）。
  真正需要新的**基础节点**（新噪声、新拼法）时才改 `TextureGraph.cpp`。

#### 印花的表面：法线起伏与粗糙度 / 金属度

印花不只有颜色。每个图案同时烘焙出**高度**（砖缝下凹、陶瓦逐行的楔形台阶、石块的鼓面、织物的纱线、
抹灰剥落的凹坑……）和**粗糙度 / 金属度系数**，加载器一起生成三张 256² 贴图：反照率（sRGB）、
切线空间法线（线性）、glTF 式 MRA（线性，G = 粗糙度系数，B = 金属度系数）。

- **法线对所有材质生效**（包括 Lambertian 的布料、抹灰、地形）：加载器按各自的 UV 投影写出匹配的
  切线，所以每个面上的起伏都从正确的方向受光。
- **强度按坡度定义，不按深度**：每个印花在 `tx_surface(tilt = ...)` 给出"最陡的 10% 像素达到多少度"
  的目标（库里的印花在 4°~16°），烘焙时归一化，最大 40°。`relief` 乘在这个坡度上，`relief = 0` 不生成法线贴图。
  起伏只在块面**内部**加颗粒，造型仍由低模块面承担——这是保留 lowpoly 味道的关键，别把坡度调高。
  地形印花用 `relief = 0.7`（地面总在掠射角下远看）。
- **MRA 系数乘在 `gk_material` 上**：粗糙度 = 材质粗糙度 × G，金属度 = 材质金属度 × B。所以材质的
  粗糙度是印花能达到的**最粗糙**值，金属度是**最大**金属度。只有 Mixture 材质（非 roughness=1 且
  metalness=0）读 MRA；全图系数都是 1 的图案不生成 MRA。有系数变化的图案：`grain`（褶皱间的磨光面
  更亮）、`gravel` / `asphalt` / `stone` / `tiles`（石面、补丁、陶瓦比缝隙光滑）、`woodgrain`（清漆
  填平的早材更光滑）、`worn`（磨穿的亮钢最光滑，全部是金属）、`chipped` / `rust`（漆面、锈是电介质，
  露出的钢是金属且更光滑）。
- **`chipped` / `rust` / `worn` 的色板是绝对颜色**（漆和钢的差别在金属度，不只是色调），外层材质用
  白色：`gk_material([1,1,1], roughness = 0.72, metalness = 0.9) gk_texture("chipped", palette = [漆色, 钢色], scale = 0.3)`。
  用例：`ndh_paint`（钢盔哑光漆）、`cw_m_blued` / `cw_m_park`（发蓝 / 磷化钢）、`cw_m_wood` /
  `nd_m_birch` / `nd_m_walnut`（木件）、`bh_m_iron`（锈铁）。
- 着色器侧（`SceneSampling.FetchGBuffer`）：贴图无 mip，掠射角下一个像素覆盖很多 texel，所以扰动按
  `|N·V|` 淡出（地面上这近似于随距离淡出，抑制摩尔纹）；扰动后的法线若背向视线会被掰回，避免黑点。
- 贴图名带像素内容哈希：加载线程的上传路径按名字在磁盘缓存 KTX，改了烘焙代码而参数没变时，
  名字随像素变化，不会读回旧图。

## 相机机位（虚拟点）

场景可内嵌零几何相机标记（`use <../lib/gk_camera.scad>`，marker 是空 module，**不产生三角面、
不进 kit/catalog**）。Loader（`FScadLoader.cpp` `BuildScadCameras`）识别标记节点并转换为与
glTF 相机完全相同的运行时结构：定点机位进 `EnvironmentSetting.cameras`（UI 相机列表可选），
路径机位额外生成根级动画节点 + `AnimationTrack`（选中该机位且 track 播放时由
`Scene::HasCameraAnimation` 驱动画面跟随）。

- `gk_camera(name=..., fov=55, aperture=0, focal=0)` — 定点机位。文件中第一个 `gk_camera`
  即场景默认入场视角（`cameras[0]`）。
- `gk_camera_key(path=..., t=秒, fov=..., ease="linear")` — 路径关键帧。同一 `path` 名 ≥2 个 key 生成一条
  相机动画（按 t 升序，key 世界变换烘焙进 track，引擎侧 ping-pong 回放），同时 loader 会把规范化的
  `path/t/fov/aperture/focal/ease` 写入 `camkey_<path>_<i>` 节点的 `metadata`，便于游戏自行样条采样。
- 推荐用 lookat 便捷模块免除手写旋转：`gk_camera_lookat(eye, target, name, fov, focal, roll)` /
  `gk_camera_lookat_key(eye, target, path, t, fov, aperture, focal, ease, roll)`（focal 缺省取 eye→target 距离）。
  `roll`（度）是绕视线的滚转：正值 = 相机顺时针倾，画面里的地平线逆时针转（右端抬高）；它烘焙进 key 的
  世界旋转，游戏侧的四元数插值会在相邻 key 之间平滑过渡滚转。
- **朝向约定**：手动摆放时相机局部 front = +Y、up = +Z（SCAD 空间），即
  `translate(eye) rotate([pitch,0,yaw])`（pitch 正=抬头；yaw 0=朝 +Y，-90=朝 +X）。
  该约定经 Z-up→Y-up 转换后与引擎相机 front=-Z/up=+Y 一致。
- marker 节点保留在场景层级中（重命名为 `cam_<name>` / `camkey_<path>_<i>` /
  `campath_<path>`），Outliner 可见、便于排查。

变量采用调用链可见的动态作用域，定义使用局部 definition stack；它与 OpenSCAD 的所有边角语义不保证完全一致。遇到不支持语法应补最小 parser/evaluator test，而不是在资产中依赖偶然降级。

## 大尺度场景与顶点精度

GPU 顶点位置是半精度浮点（`GPUVertex` 的 `hdata posx/posy/posz`）：最大 65504，相对精度约 1/2048。
几何按**节点局部坐标**存：每次调用 module 生成一个节点，调用处的变换进节点的 localTransform，module
体在单位变换下求值。所以：

- **局部坐标必须 < 65504**，超出就变成 inf，整块几何消失（不报错）。远处的大壳（星空、天幕）在 module
  里按 < 60 km 建，再在调用处 `scale([k, k, k])` 放大到真实尺寸。
- **细节要靠近节点原点**：离原点 4.6 km 的顶点精度只有约 2 m，小球会变成多边形、薄片会抖。
  巨型球面上的细节（云团、光点）要分成若干 tile，每个 tile 一个子 module，并 `translate` 到 tile
  中心再画，让细节落在局部原点附近。`kit_wandering.scad` 的 `we_sky_earth_tile` 是参考做法。
- `gk_material(..., emission > 0)` 是纯发光体，不再受日光 / 天光照明；要被光照亮的面不要加 emission。

## 后端与降级

- `GK_WITH_MANIFOLD`：真实 CSG。缺失时 difference/intersection 保留第一个 child 并 warning。
- `GK_WITH_FREETYPE`：`text()`。缺失时跳过并 warning。
- `GK_WITH_EARCUT`：凹多边形/洞与 glyph tessellation；iOS 当前关闭。

这些 capability 在 `src/Modules/CMakeLists.txt` 配置。warning 不是成功兼容的证明；正式资产以 0 warning 为目标。

## 资产与 compose

现行手写验证场景使用 `assets/scad/source/beer_cup.scad`、`source/oldcity/old_city.scad` 等。Kit 位于
`assets/scad/lib/`，严格 JSON spec 位于 `assets/scad/specs/`，派生场景位于
`assets/scad/source/generated/` 或 `assets/scad/proc/generated/`。生成管线见
`docs/designs/scad-scene-compose-design.md`。`gnb scad compose` 仍按 spec 有没有 `terrain`
段选择输出目录，但那只是归档：产物打开后照样能同时用对象、地形和结构三个编辑器。
目录约定见 `assets/scad/README.md`。

## 验证

```bash
./gnb.sh build gkNextRenderer gkNextUnitTests
./out/build/<preset>/bin/gkNextUnitTests "[Scad]"
./gnb.sh shot --scene assets/scad/source/oldcity/old_city.scad
./gnb.sh shot --target ScadStudio --scene assets/scad/source/beer_cup.scad --frames 60
./out/build/<preset>/bin/gkNextUnitTests "[SceneDocument]"
./gnb.sh validate --script assets/agentscripts/scadlibrary-mixed-document.agentscript.json
```

排查顺序：先看 `SCAD:` warning 与 include 路径，再看节点/三角形/颜色 bucket 数；几何黑面检查 face winding 和 normal smoothing；复杂 boolean 慢时缩小 CSG 范围，不要对整座场景做一次巨型 operation。
