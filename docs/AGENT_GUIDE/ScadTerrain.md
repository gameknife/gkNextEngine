# SCAD Terrain（gk_terrain 低模可行走地形）

语言/数据描述 → 连续 low-poly 高度场地形（山/河/湖/路/建筑基座）→ 可渲染、可寻路、可物理行走。
设计：`docs/designs/scad-terrain-design.md`。

## 三种用法（从高到低）

```bash
# 1. 一句话生成（LLM）：spec + gen scad + 出图
gnb scad generate "北面雪山，一条河流经桥入南边平原，西侧小村庄"

# 2. 手写 spec JSON → compose（推荐的创作路径）
gnb scad compose --spec assets/scad/specs/overhill_valley.json
gnb shot --scene assets/scad/proc/generated/overhill_valley.scad

# 3. 手写 scad（直接用 builtin + 组合子）
gnb shot --scene assets/scad/proc/terrain_demo.scad          # 纯地形 7 特征 demo
gnb shot --scene assets/scad/proc/terrain_layout_demo.scad   # 地形 + kit 贴地混摆 demo
```

## 语言面（engine 扩展，`gk_` 前缀，OpenSCAD 本体不认识）

```scad
gk_terrain(TERR);                        // module：生成地形网格 + 半透明水面
gk_terrain(TERR, water=[c|undef, roughness, metalness]);  // 可选：只给水面 gk_material 材质
gk_terrain(TERR, detail=true);           // 可选：细节外观（地表印花 + 平滑道路带）
h    = gk_terrain_height(TERR, x, y);    // 纯函数：地表高度（与渲染网格逐三角形一致）
info = gk_terrain_info(TERR, x, y);      // [height, slopeDeg, water(0/1), biomeId]
```

- `water=` 是渲染选择，不进 TERR：高度/信息查询与地形缓存键都不受影响。`c` 为 `undef` 时保留调色板
  水色；不传时水面仍是旧的哑光 Lambertian。低 roughness（0.02–0.08）在路径追踪下给出 Fresnel 天空
  与岸线反射；水体色要压暗（反照率 ~0.1），亮度交给反射。`gnb geo expedition` 的 recipe 用
  `gameplay.water: {color, roughness, metalness}` 输出这个参数。
- `detail=true` 同样是渲染选择、不进 TERR（高度/信息查询、碰撞、缓存键都不变），不传时外观与以前
  逐字节一致，已发布的地图不受影响。打开后：
  - **地表印花**：每个 biome 按材质名配一张 `gk_texture` 调制印花（草地 `meadow`、沙土 `dirt`、岩石
    `rock`、河床 `gravel`、耕地 `dirt`、广场 pad `stone`），表在 `FScadEvaluator.Geometry.cpp`
    `TerrainPrint()`。印花低对比、色阶化（单测守着均值 > 160、标准差 < 40），块面明暗仍然决定造型，
    保留低模味道；不要为了"更真实"去拉高对比。印花也带法线起伏（草丛、土块、石面鼓起、岩层台阶），
    地形统一用 `relief = 0.7`，且着色器在掠射角下淡出起伏——远处地面不会出摩尔纹，详见
    [SCADLoader](SCADLoader.md) 的"印花的表面"。
  - **道路带**：道路 feature 压出的路基面不再整格涂成路色（那会顺着网格走成横平竖直、斜走成锯齿），
    而是保留原生地表（`FTerrainData::roadBedGeom`）；路面改由沿 Chaikin 平滑中心线生成的带状贴花
    （`roadDecalGeom`）画出：路肩 + 路面（宽 ≥ 5.5 m 沥青、≥ 3.6 m 碎石、更窄是两道车辙中间夹草带的
    土路），边缘用低频 1D 噪声轻微起伏，两端是圆头。每个带状三角形都按下面的地形三角面裁剪，贴在
    面上抬高 2–6 cm，不穿插也不悬空；外缘压到面下 1 cm，与地面交成一条干净的线（抬起的边沿在视平线
  上会露出阴影缝，读成一道黑边）；层按抬高排序（路肩 < 土路 < 碎石 < 沥青 < 草带），路口处
    等级高的路面自然盖住低的。遇水格断开（桥面负责过河）。
  - 贴花在 loader 里拆到 `<name>__decals` 子节点，rayCast 不可见、无碰撞——行走、寻路、草地生长
    仍以路基（压平的地形）为准。
  - `gnb geo expedition` 的 recipe 用 `gameplay.terrainDetail: true` 输出这个参数。

TERR 编码（compose 自动生成，手写参考 `assets/scad/proc/terrain_demo.scad` 头注释）：

```scad
TERR = ["gkterr1", [sizeX, sizeY], [cellsX, cellsY], seed,
        [baseHeight, relief, roughness, paletteSpan?], waterLevel /*或 undef*/, "temperate",
        [ ["mountain", [x,y], radius, height, rugged],
          ["ridge",    [[x,y],...], width, height],
          ["plateau",  [x,y], radius, height],
          ["lake",     [x,y], radius, depth],
          ["river",    [[x,y],...], width, depth(, "dry")], // 上游→下游；"dry" = 只下切不放水（干沟）
          ["road",     [[x,y],...], width],            // 填方>0.9 的深沟留空给桥
          ["road_overlay", [[x,y],...], width],        // 仅绘制随地形起伏的路面，保留原地形、路况与碰撞
          ["pad",      [x,y], [w,d], rotDeg(, apron)(, "surface")(, "loose_snow")],  // 建筑基座压平
          ["hmap",     path|[cols,rows][,grid], mode, zScale, zBias],      // 采样高度场
          ["paint",    [[x,y],...], "biome"(, ["alt", period, angleDeg])] ]];  // 土地覆盖涂色
```

- features **按序作用**：hmap→山→河（下切+水面）→路（压平）→pad（最后压平）。
- `river` 的水面是半透明、不挡射线也不碰撞的子节点：车会穿过去落到河床。要一道看得见沟底、
  只能架桥或下沟绕行的冲沟（冰蚀沟、干河道），给 river 加 `"dry"`：下切和河床形状不变，不生成水面，
  沟底也不算水（`kFlagWater` / `bed` 地表都没有），按自然地表上色。
- 全部 seed 确定性；同 TERR 逐字节同网格。cells 上限 256（评估器 clamp + warn）。
- `paletteSpan`（可选第 4 项）：调色板色带覆盖的起伏（米，从 baseHeight 起算）。省略时用本块
  地形自己的最高点 —— 单块地形正确，**一片由多块地形拼成的区域就不行**：每块各按自己的最高
  点定色带，接缝两侧会变色。`gnb geo` 的大地块统一发整块区域的值。
- `urban` 另有一条 `minGreenRiseM = 40`：起伏不到 40m 就完全不上绿色。色带本来是"本块起伏的
  百分比"，这对城市问错了问题 —— 曼哈顿建成区总共只有 27m 起伏，55% 就是 15m，半个中城会被
  涂成山坡。
- 调色板：`temperate` / `arid` / `alpine` / `urban` / `savanna`（东非稀树草原：金色草地、漂白的过牧地、红土路与院落、深色河岸林下；同样只靠 paint 上色，且 `unpavedRoads`——细节道路带不出沥青，宽路是土色的 murram）/ `continental`（中欧农林：偏深偏冷的草绿、
  卡其色麦茬与褐色土路，与运行时草叶同色系；颜色只来自 paint，不随海拔变干、不下雪）；biomeId 枚举见 `FScadTerrain.h`
  `ETerrainBiome`（grass=0, grass_dark, dry_grass, sand, rock, rock_high, snow, bed, road, pad）。
  `urban` 把低平地染成混凝土、把高处染成绿坡并**彻底关掉雪线**（城市丘陵只有一两百米，
  用 temperate 会在山顶盖雪），给真实地理数据生成的城市关卡使用。
- `polar`（NextWandering 的冰封世界）：biome 保留玩法含义、只换外观——`grass` = 风壳雪（底色）、
  `grass_dark` = 深粉雪（雪窝、河槽、雪垄）、`dry_grass` = 裸冰（冰湖、冰舌）、`sand` = 冰碛砾石、`snow` =
  新雪。雪线在 `0.6 × paletteSpan` 以上（所以底色要铺 `grass` 而不是 `snow`，山脊才会自己转白、
  地图上读得出起伏），陡于 33° 的面露岩；`unpavedRoads`，细节道路的车辙层用 `terrain_road_snow`
  （保留旧名）。混凝土的横向坐标以道路中心线为零，纵向按沿线里程计算，裁剪时插值到每个顶点。
  轮印为静态磨耗，按 3.1 m 轮距布置。没有中心线的极地 `paint road` 使用 `terrain_haul_yard`，南区矿道另有独立车辙。
  在 `detail=true` 的极地地形上加 `road_paint=[0.96,0.61,0.14]`，可给混凝土带绘制带磨损的高光断续中线。
  `["road", points, width, [24, -24]]` 的可选第四项指定减速横纹位置，正值从起点量，负值从终点量，单位为米。贴图对齐到最近的 12 米周期中心，距端点不足 6 米的中心会跳过。`road_overlay` 同样支持。
  NextWandering 中，`["pad", [0,-292], [250,60], 0, 14, "snow", "loose_snow"]` 让平整场地保留压实路面抓地力，轮胎按浅雪堆起雪脊。道路优先保持压实，重叠场地以最后一块为准。
  同时启用 `snow_cover=true` 时，混凝土带按实际横断面向两侧渐变积雪，保留中央标线。
  `["paint", polygon, "road", "snow_bed"]` 在细节模式下显示积雪路基，路况查询仍返回道路。
  `road_overlay` 适合已经整平且用 `paint` 指定了路况的服务路。它不生成路肩，也不改变地形查询。
  跨瓦片时传入同一条完整中心线，逐瓦片减去原点，保持虚线相位连续。南区示例见 `tools/nextwandering/antarctic_map.py`。
  细节模式下极地水面默认用低粗糙度冰层，显式 `water` 参数优先。冰碛砾石用顶点明暗保留远景色差。
  NextWandering 把地表映射成玩法路况，见 [NextWandering](NextWandering.md)。
  `gk_terrain(TERR, detail = true, snow_cover = true)` 可为极地雪岩地表启用连续积雪，南极长镜头使用该外观。
  坡度、坡向与世界空间噪声决定积雪覆盖，地形高度、碰撞、biome 和道路贴花沿用原数据。
- **内外两圈地形套接**（细节内圈 + 粗外圈背景）：渲染网格的顶点会在格内抖动最多 0.35 格（只有地形自己
  最外一圈不抖），所以外圈在内圈边界上的那一圈顶点并不老老实实停在接缝上，往里抖就采到下沉区、在接缝处
  露出内圈深色的裙边。外圈要在内圈边界**往里再保持一格同高**（高 0.2 m 盖住裙边）后才下沉，内圈最外一格
  铺成外圈网格的双线性面；外圈紧挨边界的几格也要把与内圈边缘的高差渐变掉，否则边界上是一圈陡坎。
  `tools/nextwandering/n017_map.py` 的 `stitch_border` / `outer_grid` 是实现样例。

### paint 与地块 pad（plot）

- `paint`：闭合多边形内把自然地表改成指定 biome（`grass`/`grass_dark`/`dry_grass`/`sand`/`rock`/
  `road`/`pad`…，不能是 `bed`），不改高度。水、道路、pad、陡崖与雪优先；后写的 paint 覆盖先写的。
  `cellBiome` 跟着变，所以 `ter_scatter` 的 biome 过滤、运行时草地（只长在 grass/grass_dark/dry_grass）
  都会尊重它：涂成 `road` 的翻耕地不长草。可选第四项 `["alt", period, angle]` 让多边形按平行条带在两种
  地表间交替（条田、麦茬行）；period 小于约 4 个格会混叠成噪点。
- `pad` 尾部可选操作数（顺序任意）：数字 = 缓坡宽度（默认 0.35×短边），字符串 = 渲染地表
  （农家院用 `road` 夯土、花园用 `grass`）。地表只改颜色，格子仍是 pad 语义（不长草、植被避让）。
- **带任一可选操作数的 pad 是地块（plot）**：平整区外扩一个网格对角线的"肩"，保证声明矩形在渲染网格上
  逐三角形都平；且后写的地块不会改动先写地块的矩形与肩。所以不同高度的地块之间至少留 2 个肩宽
  （256 格／1 km 时约 11 m，聚落规划取 12 m）。不带操作数的旧 pad 行为不变，已发布地图不受影响。

### hmap：把任意采样高度场喂进地形

真实 DEM、手绘遮罩等"数据型"高度场用 `hmap` 算子注入，它是 features 的一员，因此后面的
`road`/`pad` 压平和全套 `ter_*` 组合子行为不变：

```scad
["hmap", "assets/geo/hk_victoria/terrain.hmap", "set", 1, 0]   // side-car 文件（推荐）
["hmap", [cols, rows], [h00, h01, ...], "add", 1, 0]                // 内联字面量
```

- `mode`：`"set"` 替换当前高度（丢弃 base fbm），`"add"` 叠加。域外 clamp 到边界值，无接缝。
- 路径是 **runtime-root 相对路径**（含 `assets/` 前缀），走 `FScadShared::ScadReadAsset`
  → `FPackageFileSystem` + loose 回退，打包进 pak 后行为一致。
- `.hmap` 是小端二进制：`"GKHM"` + u32 version/cols/rows + f32 originX/originY/cellX/cellY/scale/bias
  + `int16[cols*rows]`（行主序，x 最快，row 递增 = +y）；`h = raw * scale + bias`。176² 约 62KB。
- **别用内联形式放大网格**：`Scad::Value` 按值持有 `std::vector<Value>`，几万元素的 TERR
  字面量会让每次 `gk_terrain_height(TERR, x, y)` 传参深拷贝数 MB。文件形式让 TERR 保持 ~2KB。
- 网格按路径进程级缓存；`SpecCacheKey` 纳入 path + 内容 hash，改了 `.hmap` 会正确失效。
- 生成器见 [真实地理数据 → 城市关卡](../designs/geo-city-generation-design.md)（`gnb geo`）。
  超过 1km 的范围由**多块地形拼接**实现（同一场景里 N 个 TERR，各自 `translate` 到位），
  不是把一块地形拉大 —— cells 上限决定了一块地形最细只能覆盖 1km。多地形场景的位置派发用
  `TerrainComponent::ContainsWorld`；每个查询都在自己域内 clamp，取第一个地形是错的。

## 贴地组合子（`assets/scad/lib/kit_terrain.scad`，catalog 不收录）

```scad
ter_place(t, x, y, dz = 0) { ... }                        // 贴地平移（pad/路面上高度精确）
ter_place_tilt(t, x, y, dz = 0, maxTilt = 12) { ... }     // 贴地 + 随坡倾斜（岩石/倒木；建筑别用）
ter_snap(t, at = [0, 0], dz = 0) { ... }                  // 每个 child 按各自 XY 贴地（配 lay_grid）
ter_along(t, pts, step = 6, seed = 0, offset = 0) { ... } // 折线贴地撒点（$idx/$t/$seed 穿透）
ter_scatter(t, seed, n, region, filt) { ... }             // 拒绝采样散布；filt=[hMin,hMax,slopeMax,avoidWater,biomes]
ter_ok(t, x, y, filt) / ter_biome(name)                   // 过滤谓词 / biome 名→id（供自定义规则）
```
实例内随机用 `lay_randr($seed, i, lo, hi)`（kit_layout 的 PRNG 族）。

## Spec 层（`gnb scad compose`）

`terrain` 段字段见 `docs/designs/scad-terrain-design.md` §4 或样例
`assets/scad/specs/overhill_valley.json`。放置规则扩展：

- 有 `terrain` 时 placements/grids/rows/rings/alongs/scatters **默认贴地**；
  `"snap": "none"` 关闭（水面船只）；`"snap": "terrain"` 无地形时报错。
- `"snapAt": [x, y]`（placements）：取高点与摆放点分离——**桥必用**（锚在岸上路面）。
- scatters 加 `"where": {"hMin","hMax","slopeMax","avoidWater","biome":[...]}` 过滤。
- 校验：`terrain`/`ground` 互斥、折线 ≥2 点且在域内、cells 4..256、biome 枚举、
  hMin≤hMax、pad 压河告警、blockGrids 不贴地告警。

## ScadLibrary 过程编辑

`ScadLibrary --scene assets/scad/proc/terrain_layout_demo.scad` 会自动打开 Terrain“过程”页：

- TERR 画布参数和 7 类有序 feature 均为类型化控件；折线 feature 可增删折点，feature 可调整顺序。
- 中央视口会把 feature 直接画在地形表面：山峰/台地/湖泊显示半径轮廓，山峰/台地显示高度标尺，
  ridge/river/road 显示中心折线、宽度边界和控制点，pad 显示旋转后的占地框。
- 右侧列表与视口选择双向同步；拖动中心点或折线控制点可直接改 XY，选中圆形 feature 后还可拖动
  半径手柄。山峰/台地/山脊的竖直手柄编辑高度，湖泊/河流的竖直手柄编辑深度，
  ridge/river/road 的横向手柄编辑宽度。覆盖层使用当前 TERR 的网格高度缓存，拖动时不重建，
  松手后一次性刷新预览。
- Terrain 自动刷新、手动预览和保存后的场景重建会保留当前相机位置、方向与缩放；只有真正打开
  另一个 SCAD 场景时才重新按场景边界取景。
- 视口相机使用右键拖动旋转、空白处左键拖动平移、滚轮缩放；右键旋转优先于可视化编辑，
  左键只有命中并拖动手柄时才修改参数。平移和缩放速度会参考场景 bounds，公里级地形无需大量滚轮。
- 过程规则也显示在地形表面：`ter_place/place_tilt/snap` 为落点（tilt 另带 probe 圈），
  `ter_along` 为折线和方形折点，`ter_scatter` 为区域轮廓；高度锚点同时连接摆放点与取样点。
  方形手柄可拖动。按 `offset/step` 展开的 along 实例点，以及经过高度/坡度/水域/biome
  过滤后的 scatter 确定性点集，仅在对应规则被选中时显示，避免过程结果遮挡场景。选中 scatter
  后还会显示 `count` 竖直手柄，上下拖动可直接调整散布数量。
- 视口采用两阶段编辑：首次点击未选中手柄只选择并定位右侧面板，再次按住已选中手柄并拖动才
  修改参数；Feature 与规则共享单一选中态，右侧只展开当前项。按住 Shift 拖动已选中项的手柄
  会先复制完整 Feature/规则，再继续编辑新副本；未超过拖动阈值时不会产生副本。
- 顶层 `ter_place/place_tilt/snap/along/scatter` 的语义参数可视化编辑，child SCAD 原样保留；
  桥梁用的 `gk_terrain_height(TERR, sampleX, sampleY)` 高度锚点会拆分显示摆放点与岸上取样点。
- 从左侧 Kit 浏览器添加模块时，过程场景会生成 `ter_place(TERR, x, y)`，而不是平地对象。
- 保存采用源码增量改写：未识别的桥高表达式、自由 SCAD 和注释不会因过程编辑而丢失。
- 非字面量组合子参数不强行结构化；面板提示后交给“源码”页维护。

回归：

```bash
gkNextUnitTests "[TerrainProcess]"  # demo 解析、编辑、再解析、真实 Kit 求值 0 warning
gnb validate --script assets/agentscripts/scadlibrary-terrain-process.agentscript.json
```
`ter_scatter` 的 region 推荐 `[cx,cy,r]` 圆形区域；旧 `[x0,y0,x1,y1]` AABB 仍兼容。

## 引擎侧（可行走闭环）

- **TerrainComponent**（`src/Engine/Runtime/Components/TerrainComponent.hpp`，loader 自动挂在
  地形节点）：`SampleHeight/SampleNormal/SampleSlopeDegrees/IsWater/WaterSurface/IsWalkable/BiomeId`
  （引擎世界空间 XZ）。数据与渲染网格/物理网格来自同一份三角化结果，永不漂移。
- **运行时草地**：`Runtime::FTerrainGrassSystem` 按 biome / 水域 / 道路 / pad 生长实体草，
  近/中/远三档各共享 9 个风姿态 mesh/BLAS，风只改实例。NextDayz 默认覆盖到 192 m，不需要往 SCAD 写草。
  接入方式与预算见 [运行时草地](../designs/runtime-terrain-grass.md)。
- **物理**：地形自动获得静态 MeshBody；水面节点 rayCast 不可见 → **无碰撞体**（落水物沉底）。
  限制：单 Model 索引 ≥65535×3（约 6.5 万三角形 / 180² cells）时引擎跳过 MeshShape。
- **寻路**（`src/Gameplay/AI/NavGrid.h`）：Build 后必须补水域语义否决（缓坡河岸挡不住涉水）：

```cpp
navGrid.Build(scene.GetCPUAccelerationStructure(), settings);
navGrid.MaskUnwalkable([&](const glm::vec3& cellPos) {
    return terrain->IsWater(cellPos.x, cellPos.z) &&
           cellPos.y < terrain->WaterSurface(cellPos.x, cellPos.z) + 0.05f;
});  // RebuildDirtyRegion 后需要重新应用
```

- 集成测试范例：`src/Tests/Test_TerrainWalkable.cpp`（河挡路/桥连通/落球物理）、
  `src/Tests/Test_GeoCityWalkable.cpp`（真实地理城市：街道连通/楼体挡路/维港不可走）。

**城市尺度的 NavGrid 四条契约**（`Test_GeoCityWalkable.cpp` 踩出来的，照抄）：

- `sampleCeiling` 是**绝对世界 Y**（默认 50），必须高于区域内最高屋顶，否则向下的射线从楼内部开始。
- **平屋顶是"可走"格**（法线朝上、净空够）。密集城区里绝大多数格子是屋顶，所以判断"楼挡住了"
  必须用**可达性**（`IsCellReachable` / `BuildReachabilityMask`），不能用 `IsCellWalkable`。
- `floorHeightTolerance` 是绕**查询参考高度**的绝对带宽、不沿路径传播（它是用来分楼层的）。
  放在有坡的地形上必须覆盖整个区域的起伏，否则上坡一米就算另一层楼，什么都不可达。
- NavGrid 区域要**宽到装得下一条街级路线**。紧贴两个端点画的框会被中间街区封死，
  寻路正确地找不到路——这不是 bug。

## 桥的布置契约（血泪经验）

河岸下切带宽 = 2.2×半河宽。**桥长 ≥ 2.5×河宽**（引桥落在下切带外），`snapAt` 锚岸上路面。
否则引桥落在坡里，下桥台阶超过 maxStepHeight，NavGrid 上桥两端断连。

## 调试

- 单测：`gkNextUnitTests "[ScadTerrain]"`（解码/确定性/单调水线/pad/着色/查询一致性）、
  `"[Integration][Terrain]"`（NavGrid+物理，需 GPU）。
- Go 侧：`cd tools/gnb && go test ./internal/scadcompose/ ./internal/scadgen/`
  （few-shot 有"必须能对真实 catalog compose"守卫）。
- 地形不对劲先 `gnb shot`；高度查询与画面不一致 = 不可能（同一份数据），先查坐标系
  （engine (x,z) = scad (x,−y)，world Y = scad z）。
- 已知限制：地形不得参与场景级 CSG；不支持倾斜地形查询（local up 必须对齐 world up）；
  gen 场景含 `gk_*` 后不再兼容 OpenSCAD 本体。
