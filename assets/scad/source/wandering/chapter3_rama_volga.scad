// ============================================================================
// chapter3_rama_volga.scad — NextWandering 第三章非雪景地图概念预研（纯 SCAD 视觉概念验证，无运行时 Gameplay 依赖）
// 「C-03 新伏尔加扇区 · 罗摩七号筒状太空港」(Sector C-03 "Novaya Volga" · Clarke Cylindrical Spaceport)
//
// 设计概要：
//   1. 美术母题：俄罗斯巡回画派（萨弗拉索夫《乡间泥路》/ 列维坦《金秋》《永恒的宁静之上》/ 希什金《松林》）
//      低饱和油画大地色阶 × MudRunner / SnowRunner 俄式翻浆期（Rasputitsa）黑泥积水车辙与苏联 ПДН 预制混凝土板路。
//   2. 空间背景：1.2 km × 1.2 km 平整域地形坐落于阿瑟·克拉克《与罗摩相会》式直径 2.5 km、长 3.3 km 的
//      旋转滚筒太空港底部第三陆带。两侧界山顺着巨型山麓锚固扶壁自然向上翻卷为 9 榀贯通天穹的回环拱肋；
//      天空中倒悬着两条对岸农田港湾陆带与三条轴向人工太阳灯带，南北地平线由两座 2.5 km 环形阶梯穹壁与零重力星际船坞收束。
//   3. 任务点节奏与 POI 难度起伏（7 大 POI 构成张弛有度的越野心流）：
//      - POI 1 南港重卡车库   [★☆☆☆☆ 铺装起点]  → 西岸 ПДН 混凝土预制板干线疾驰热身
//      - POI 2 桦林三岔转运站 [★★☆☆☆ 路线抉择]  → 北上混凝土路 vs 东进河湾林场道
//      - POI 3 峡口混凝土断桥 [★★★★☆ 咽喉受阻]  → 主桥坍塌，迫使切入砾石浅滩涉水或绕行上游木桥
//      - POI 4 曙光集体林场   [★★★★★→★☆☆☆☆] → 先闯过「萨弗拉索夫翻浆黑泥沼 + 柴排路」（泥泞最高潮），再入硬化木场喘息
//      - POI 5 东麓筒壁泄洪闸 [★★★☆☆ 巨构交汇]  → 碎石混凝土混合爬坡，直抵深入山岩的太空港筒壁锚固巨型扶壁
//      - POI 6 鹰嘴脊天光雷达 [★★★★★ 山形高潮]  → 连续发卡弯险峻窄山道爬升 ~65m 高差登顶，俯瞰全谷与回环天穹
//      - POI 7 北港轴心升降站 [★★★★☆→★☆☆☆☆] → 北林泥道与西岸复通混凝土大道汇流，驶入连接北穹壁轴心船坞的终章编组港
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_layout.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering_rama.scad>

$fn = 12;

// ---- 筒状太空港几何常量（筒轴沿南北 Y，圆心悬于 [0, y, R_CYL]） ----
R_CYL = 1250;

// ---- 水系折线 ----
RIVER_VOLGA = [
    [185, 590], [135, 440], [35, 305], [-95, 205],
    [-210, 130], [-375, 130],               // 西峡口东西向河段（与 x=-310 混凝土干线正交于 [-310, 130]）
    [-415, 25], [-260, -65],
    [-175, -90], [-175, -210],              // 中游南北向河段（与 y=-150 林场路正交于 [-175, -150]）
    [-130, -320], [-95, -460], [-75, -590]
];

CREEK_SLUICE = [
    [380, -85], [285, -118], [210, -135], [125, -145], [25, -225], [-65, -245], [-158, -248]
];

// ---- 分级路网折线（detail=true 下：≥5.5m 铺装干线，3.6~5.4m 碎石林道，<3.6m 双辙泥土乡道） ----
// 1. 西岸 ПДН 混凝土预制板主干道（南港车库 → 桦林三岔口 → 断桥峡口 → 北港编组站）
ROAD_CONC_SOUTH = [
    [-310, -370], [-310, -240], [-310, -90]
];
ROAD_CONC_BRIDGE = [
    [-310, -10], [-310, 85], [-310, 175], [-290, 275], [-225, 360], [-165, 395]
];

// 2. 断桥东侧河滩涉水绕行泥辙（★★★★☆ 陡岸切滩涉水线）
ROAD_FORD_BYPASS = [
    [-305, 55], [-255, 82], [-242, 130], [-252, 178], [-302, 208]
];

// 3. 中部河湾「翻浆黑泥沼」主联络线 + 北向「弗拉基米尔泥路」山冈捷径
ROAD_BOG_WEST = [
    [-275, -52], [-225, -115], [-175, -150], [-115, -165], [-85, -182]
];
ROAD_BOG_MIRE = [
    [-85, -182], [-42, -185], [15, -185], [65, -185]
];
ROAD_VLADIMIRKA = [
    [-42, -182], [-36, -125], [-28, -55], [-22, 35], [-20, 128]
];

// 4. 东麓爬坡工业检修路（曙光林场 → 跨渠混凝土桥 → 东麓筒壁冷凝水闸）
ROAD_EAST_SLUICE = [
    [142, -182], [190, -152], [230, -122], [305, -95], [358, -82]
];

// 5. 鹰嘴脊之字形险峻盘山窄道（★★★★★ 山形起伏爬升线：海拔 22m → 66m）
ROAD_RIDGE_CLIMB = [
    [368, -48], [418, 22], [335, 95], [422, 172], [340, 232], [352, 266]
];

// 6. 北部白桦泰加混交林泥泞伐木迂回道（连接林场/山麓与北港轴心站，★★★★☆）
ROAD_NORTH_LOGGING = [
    [115, -145], [128, -35], [85, 75], [95, 190], [25, 285], [-65, 372]
];

// ============================================================================
// 1. 1200m × 1200m 巡回画派河谷丘陵地形（176×176 网格，continental 无雪线油画调色板）
// ============================================================================
TERR = [
    "gkterr1",
    [1200, 1200],
    [176, 176],
    1892,                                   // 1892：列维坦《弗拉基米尔路》创作年份致敬
    [4.0, 3.2, 0.48, 95.0],
    undef,
    "continental",
    [
        // ---- 东西两侧承接太空港环形筒壁的界山山脉 ----
        ["ridge", [[-570, -560], [-548, -200], [-562, 150], [-545, 520]], 165, 64],
        ["mountain", [-535, 220], 195, 36, 0.52],
        ["mountain", [-525, -240], 175, 28, 0.48],

        ["ridge", [[568, -560], [545, -190], [555, 170], [565, 530]], 175, 68],
        ["mountain", [465, -350], 215, 44, 0.55],

        // ---- 东北主峰：鹰嘴脊（POI 6 制高点） ----
        ["mountain", [385, 305], 235, 56, 0.50],
        ["plateau",  [355, 285], 64, 14],

        // ---- 盆地内部柔和冈峦起伏（拒绝死平，营造巡回画派层叠山冈） ----
        ["plateau",  [-25, 135], 145, 15],
        ["mountain", [-15, 155], 115, 11, 0.35],
        ["plateau",  [155, -345], 135, 12],
        ["mountain", [-195, -335], 95, 8, 0.30],

        // ---- 水系：新伏尔加河、冷凝泄洪支流与河湾沼泽浅湖 ----
        ["lake",  [-62, -238], 42, 1.8],
        ["river", RIVER_VOLGA, 15, 3.0],
        ["river", CREEK_SLUICE, 9, 2.0],

        // ---- 分级路网 ----
        ["road", ROAD_CONC_SOUTH,    8.2],
        ["road", ROAD_CONC_BRIDGE,   8.2],
        ["road", ROAD_FORD_BYPASS,   3.3],
        ["road", ROAD_BOG_WEST,      4.6],
        ["road", ROAD_BOG_MIRE,      3.4],
        ["road", ROAD_VLADIMIRKA,    3.3],
        ["road", ROAD_EAST_SLUICE,   5.8],
        ["road", ROAD_RIDGE_CLIMB,   3.5],
        ["road", ROAD_NORTH_LOGGING, 3.4],

        // ---- 7 大 POI 与泥沼盆地压平基座 (plot pads) ----
        ["pad", [-310, -415], [96, 74],  0, 14, "pad"],   // POI 1 南港重卡车库（混凝土硬化）
        ["pad", [-310, -50],  [66, 52],  0, 12, "road"],  // POI 2 桦林三岔转运村（夯土场院）
        ["pad", [-25,  -185], [96, 26],  0, 10, "road"],  // 萨弗拉索夫翻浆黑泥沼东西长廊
        ["pad", [-38,  -138], [24, 68],  7,  8, "road"],  // 北向弗拉基米尔泥沼爬坡口
        ["pad", [108,  -185], [76, 56],  0, 12, "road"],  // POI 4 曙光集体林场
        ["pad", [392,  -80],  [62, 54],  0, 12, "pad"],   // POI 5 东麓筒壁泄洪泵站
        ["pad", [355,  285],  [42, 38],  0, 10, "pad"],   // POI 6 鹰嘴脊天光雷达站
        ["pad", [-125, 418],  [114, 72], 0, 14, "pad"],   // POI 7 北港轴心升降货运总站

        // ---- 巡回画派油画大地肌理涂色 (paint land-cover) ----
        // 1. 列维坦金秋枯黄草坡与麦茬山冈
        ["paint", [[-165, 20], [95, 20], [125, 235], [-145, 255]], "dry_grass"],
        ["paint", [[-475, -210], [-345, -210], [-345, 75], [-485, 75]], "dry_grass"],
        ["paint", [[45, -455], [320, -455], [345, -245], [35, -265]], "dry_grass", ["road", 30, 18]],
        ["paint", [[245, 45], [475, 45], [485, 365], [255, 345]], "dry_grass"],

        // 2. 河湾冲积潮湿暗绿苔草低地
        ["paint", [[-245, -315], [45, -315], [55, -110], [-235, -105]], "grass_dark"],
        ["paint", [[-395, 75], [-165, 75], [-145, 205], [-395, 195]], "grass_dark"],
        ["paint", [[-35, 245], [245, 245], [255, 540], [-45, 520]], "grass_dark"],

        // 3. 翻浆泥沼与黑土伐木场周边裸露泥地
        ["paint", [[-115, -218], [155, -218], [155, -148], [-115, -148]], "road"],
        ["paint", [[55, -60], [155, -60], [135, 215], [45, 215]], "road"],

        // 4. 浅滩涉水口鹅卵石砂砾河滩与盘山碎石坡
        ["paint", [[-280, 96], [-210, 96], [-210, 166], [-280, 166]], "sand"],
        ["paint", [[315, -15], [445, -15], [445, 255], [315, 255]], "sand"]
    ]
];

// 低粗糙度暗青绿河水（在路径追踪下倒映金秋白桦与天空回环拱肋）
gk_terrain(TERR, detail = true, water = [[0.045, 0.062, 0.058], 0.035, 0.0]);

// ============================================================================
// 2. 阿瑟·克拉克《与罗摩相会》式千米回环筒状太空港天穹（直径 2.5 km × 长 3.3 km）
// ============================================================================
translate([0, 0, R_CYL])
{
    // 筒内阴晴交织的瑞利散射油画天幕壳（自身圆心上移 58m 使谷底严格对齐 z=0，|θ|>=31° 完全落在 ±600m 地形外侧）
    translate([0, 0, 58]) wr_mega_sky_shell(R = R_CYL + 58, L = 3550);

    // 东西两侧全长（y = -1660..+1660，|x| = 598..688m）外界山护坡林带，通长贯通南北穹壁，彻底杜绝 y=±600 转角黑缝
    for (sx = [-1, 1])
        wr_m_vault_land(wr_SKY_FOREST(), e = 0.88)
            hull()
            {
                translate([sx * 598, 0, -R_CYL - 25]) wr_boxc([14, 3320, 36]);
                translate(wr_cyl_pt(R_CYL + 16, sx * 33, 0)) wr_boxc([14, 3320, 22]);
            }

    // 东西天穹倒悬回环的两条对岸农田与空港陆带（抬头可见大地在天顶两侧弧形合拢！）
    wr_mega_sky_landstrip(R = R_CYL + 8, L = 3240, side =  1, seed = 11);
    wr_mega_sky_landstrip(R = R_CYL + 8, L = 3240, side = -1, seed = 29);

    // 三条横贯 3.2 公里的轴向「人工太阳灯带」（天顶 180° 主灯带 + 东西 ±76° 晨昏副灯带）
    wr_mega_solarium_strip(R = R_CYL - 12, L = 3240, ang = 180);
    wr_mega_solarium_strip(R = R_CYL - 12, L = 3240, ang =  76);
    wr_mega_solarium_strip(R = R_CYL - 12, L = 3240, ang = -76);

    // 9 榀从两侧界山拔地而起、在 2500m 高空完整闭合的巨型回环结构主拱肋
    for (ry = [-1520, -1140, -760, -380, 0, 380, 760, 1140, 1520])
        translate([0, ry, 0]) wr_mega_vault_rib(R = R_CYL, W = 34);

    // 南北远景轴向河谷延伸带（无缝填补 y=±600 到 y=±1650 端盖穹壁之间的谷底）
    translate([0,  1125, 0]) wr_mega_valley_apron(R = R_CYL, L = 1060, seed = 5);
    translate([0, -1125, 0]) wr_mega_valley_apron(R = R_CYL, L = 1060, seed = 9);

    // 北端（y = +1650）：罗摩三级环形阶梯北穹壁 + 轴心零重力港 + 停泊中的 340m 级星际货运母舰
    translate([0,  1650, 0]) wr_mega_rama_endcap(R = R_CYL, north = true);

    // 南端（y = -1650）：南环形穹壁 + 克拉克「圆柱海」水环 + 六叶巨型大气循环涡轮
    translate([0, -1650, 0]) wr_mega_rama_endcap(R = R_CYL, north = false);
}

// 漂浮在滚筒内壁半山腰（海拔 280~540m）的环形冷凝云团，拉开地面与天顶陆带的百倍尺度感
for (c = [
    [-760,  680, 340, 240, 1], [ 790,  520, 365, 260, 2],
    [-840, -120, 410, 220, 3], [ 830, -340, 380, 250, 4],
    [-680,  1250, 460, 290, 5],[ 710,  1180, 445, 270, 6],
    [   0,  1380, 680, 310, 7],[-750, -980, 390, 260, 8],
    [ 770, -1050, 420, 280, 9]
])
    translate([c[0], c[1], c[2]]) wr_mega_sky_cloud(w = c[3], seed = c[4]);

// 东西界山山腰承接回环主拱肋的地面巨型斜扶壁锚座（与 y = -380, 0, +380 三榀天空回环拱肋一一精确卯合！）
for (by = [-380, 0, 380])
{
    ter_place(TERR,  488, by) wr_bldg_hull_buttress(h = 82, seed = 10 + by);
    ter_place(TERR, -488, by) rotate([0, 0, 180]) wr_bldg_hull_buttress(h = 82, seed = 20 + by);
}

// ============================================================================
// 3. 跨河桥梁与重点铺装/泥沼三维路段
// ============================================================================

// [POI 3 核心障碍] 西岸混凝土主干道跨伏尔加河断桥（锚于南岸下切带外 [-310, 100]）
translate([-310, 130, gk_terrain_height(TERR, -310, 100)])
    rotate([0, 0, 90]) wr_prop_bridge_concrete(L = 40, W = 8.6, broken = true, seed = 3);

// 断桥南北桥头封路防撞墩与待命抢修重卡
ter_place(TERR, -310, 104) wr_prop_barricade(seed = 1);
ter_place(TERR, -310, 156) rotate([0, 0, 180]) wr_prop_barricade(seed = 2);
ter_place(TERR, -314, 88) rotate([0, 0, 78]) wr_veh_storm_8x8(cargo = "slab", muddy = true);
// 断桥东侧涉水浅滩引路漂砾与老树桩绞盘点
ter_place(TERR, -250, 114) wr_nature_stump_log(kind = 0, seed = 3);
ter_place(TERR, -236, 146) wr_nature_stump_log(kind = 0, seed = 7);
ter_place(TERR, -252, 133) wr_nature_boulder(s = 1.8, seed = 5);
ter_place(TERR, -234, 126) wr_nature_boulder(s = 1.4, seed = 9);

// 中游林场重型原木栈桥（跨南北向河段 [-175, -150]，锚于西岸 [-202, -150]）
translate([-175, -150, gk_terrain_height(TERR, -202, -150)])
    wr_prop_bridge_timber(L = 38, W = 5.6, seed = 2);

// 东麓工业路跨冷凝泄洪渠完整混凝土桥（跨点 [210, -135]，沿路段方位角 36°）
translate([210, -135, gk_terrain_height(TERR, 188, -150)])
    rotate([0, 0, 36]) wr_prop_bridge_concrete(L = 28, W = 7.6, broken = false, seed = 5);

// 西岸主干道显式三维 ПДН 预制混凝土板段（在平缓段叠出真实板缝、钢吊耳与泥胎印细节）
for (py = [-352 : 18.5 : -105])
    ter_place(TERR, -310, py) rotate([0, 0, 90])
        wr_ground_pdn_road(L = 18, W = 7.4, wear = (py > -160 ? 2 : 1), seed = round(abs(py)));

// [全图泥泞高潮] 中部河湾「萨弗拉索夫翻浆黑泥沼 + 柴排原木垫路」（压平泥沼走廊 pad [-25, -185]）
ter_place(TERR, -60, -185) wr_ground_mud_mire(L = 22, W = 7.8, seed = 11);
ter_place(TERR, -38, -185) wr_ground_corduroy(L = 16, W = 5.6, seed = 13);
ter_place(TERR, -16, -185) wr_ground_mud_mire(L = 24, W = 8.0, seed = 17);
ter_place(TERR,   8, -185) wr_ground_mud_mire(L = 22, W = 7.8, seed = 23);
ter_place(TERR,  30, -185) wr_ground_corduroy(L = 16, W = 5.6, seed = 29);

// 泥沼救援叙事焦点 A（东西林场道）：拖木重卡驶向林场
ter_place(TERR,   6, -184.5) rotate([0, 0, -3]) wr_veh_storm_8x8(cargo = "logs", muddy = true);
ter_place(TERR, -48, -193) wr_nature_stump_log(kind = 1, seed = 4);
ter_place(TERR,  -6, -194) wr_nature_stump_log(kind = 0, seed = 8);
ter_place(TERR, -32, -196) wr_nature_reeds(r = 2.6, seed = 2);
ter_place(TERR,  14, -196) wr_nature_reeds(r = 2.8, seed = 5);

// 泥沼叙事焦点 B（北向弗拉基米尔泥路主视觉前景）：翻浆黑泥深辙 + 柴排垫木 + 侧陷油罐车与前导 8x8 重卡直指北穹壁！
ter_place(TERR, -40.5, -160) rotate([0, 0, 83]) wr_ground_mud_mire(L = 24, W = 7.8, seed = 31);
ter_place(TERR, -38.0, -138) rotate([0, 0, 83]) wr_ground_corduroy(L = 16, W = 5.6, seed = 37);
ter_place(TERR, -35.5, -118) rotate([0, 0, 83]) wr_ground_mud_mire(L = 22, W = 7.6, seed = 41);
ter_place(TERR, -40.8, -152) rotate([0, 0, 68]) wr_veh_ural_tanker(tilted = true);
ter_place(TERR, -35.8, -124) rotate([0, 0, 82]) wr_veh_storm_8x8(cargo = "logs", muddy = true);
ter_place(TERR, -47.5, -150) wr_nature_reeds(r = 2.5, seed = 12);
ter_place(TERR, -31.5, -146) wr_nature_stump_log(kind = 0, seed = 15);
ter_place(TERR, -48.5, -132) wr_nature_birch_clump(seed = 19);

// ============================================================================
// 4. 七大节奏任务点（POI 1 ~ POI 7）场景编排
// ============================================================================

// ---- POI 1：南港重卡车库与混凝土发车广场 ([-310, -415]，★☆☆☆☆ 安全铺装起点) ----
ter_place(TERR, -310, -415)
{
    translate([0, 8, 0]) wr_ground_pdn_apron(L = 44, D = 26, seed = 1);
    translate([-4, 26, 0]) rotate([0, 0, 180]) wr_bldg_motor_depot(seed = 1);
    translate([26, 12, 0]) rotate([0, 0, -90]) wr_prop_fuel_cistern(seed = 1);
    translate([16, 26, 0]) wr_prop_log_stack(L = 6.4, seed = 3);
    // 发车广场整装待发的 8x8 重卡与入口扇区立碑
    translate([-10, 6, 0.18]) rotate([0, 0, 90]) wr_veh_storm_8x8(cargo = "container", muddy = false);
    translate([  4, 4, 0.18]) rotate([0, 0, 102]) wr_veh_storm_8x8(cargo = "logs", muddy = true);
    translate([ 14, 34, 0]) rotate([0, 0, 150]) wr_prop_road_sign(kind = 0, seed = 1);
}

// ---- POI 2：桦林三岔口转运村落与补给点 ([-310, -50]，★★☆☆☆ 铺装终点与路线分岔) ----
ter_place(TERR, -310, -50)
{
    translate([-18,  8, 0]) rotate([0, 0, -90]) wr_bldg_izba(seed = 1);
    translate([-19, -8, 0]) rotate([0, 0, -82]) wr_bldg_izba(seed = 2);
    translate([ 18, 12, 0]) rotate([0, 0, 135]) wr_bldg_izba(seed = 3);
    translate([-12, 18, 0]) wr_prop_fence_wood(L = 12, seed = 1);
    translate([-12,-17, 0]) wr_prop_fence_wood(L = 12, seed = 2);
    translate([ 14, -8, 0]) rotate([0, 0, 180]) wr_prop_fuel_cistern(seed = 2);
    translate([ 13,-14, 0]) rotate([0, 0, 165]) wr_veh_ural_tanker(tilted = false);
    translate([  8,  3, 0]) rotate([0, 0, -35]) wr_prop_road_sign(kind = 1, seed = 2);
}

// ---- POI 4：「曙光」集体林场与原木龙门装卸站 ([108, -185]，泥沼后的硬化场院 ★☆☆☆☆) ----
ter_place(TERR, 108, -185)
{
    translate([-2, 12, 0]) wr_bldg_timber_mill(seed = 1);
    translate([-22, -8, 0]) rotate([0, 0, 15]) wr_prop_log_stack(L = 7.0, seed = 1);
    translate([-22,-15, 0]) rotate([0, 0, 12]) wr_prop_log_stack(L = 7.0, seed = 2);
    translate([ 18, -8, 0]) rotate([0, 0, -8]) wr_prop_log_stack(L = 6.5, seed = 4);
    translate([ 22, 10, 0]) rotate([0, 0, 90]) wr_bldg_izba(seed = 4);
    translate([  5, -5, 0]) rotate([0, 0, 145]) wr_veh_tractor_skidder(seed = 1);
    translate([-10, -2, 0]) rotate([0, 0, 8]) wr_veh_storm_8x8(cargo = "logs", muddy = true);
}

// ---- POI 5：东麓筒壁冷凝水泄洪闸与泵站 ([392, -80]，★★★☆☆ 自然河谷与太空港筒壁的交汇点) ----
ter_place(TERR, 392, -80)
{
    translate([-6, 0, 2.2]) rotate([0, 0, 72]) wr_bldg_pump_sluice(seed = 1);
    translate([-14, -14, 0]) wr_ground_pdn_apron(L = 22, D = 14, seed = 4);
    translate([-14, -14, 0.18]) rotate([0, 0, 22]) wr_veh_ural_tanker(tilted = false);
    // 紧邻泵站后方嵌入东山麓的巨型筒壁锚固斜扶壁
    translate([24, 6, 0]) wr_bldg_hull_buttress(h = 62, seed = 5);
}

// ---- POI 6：鹰嘴脊天光校准雷达站 ([355, 285]，海拔 ~66m，★★★★★ 盘山终极制高点) ----
ter_place(TERR, 355, 285)
{
    wr_bldg_solarium_relay(seed = 1);
    translate([-10, -11, 0]) rotate([0, 0, 35]) wr_veh_storm_8x8(cargo = "container", muddy = true);
    translate([ 11, -10, 0]) rotate([0, 0, -20]) wr_prop_road_sign(kind = 0, seed = 5);
}

// ---- POI 7：北港太空港轴心升降货运总站 ([-125, 418]，★☆☆☆☆ 终章工业编组枢纽) ----
ter_place(TERR, -125, 418)
{
    translate([0, -12, 0]) wr_ground_pdn_apron(L = 88, D = 32, seed = 7);
    translate([-22, 10, 0]) wr_bldg_spaceport_railhead(seed = 1);
    translate([ 22, 10, 0]) wr_bldg_spaceport_railhead(seed = 2);
    translate([ 44, -8, 0]) rotate([0, 0, 90]) wr_prop_fuel_cistern(seed = 3);
    translate([-28,-14, 0.18]) rotate([0, 0, 12]) wr_veh_storm_8x8(cargo = "container", muddy = true);
    translate([  8,-12, 0.18]) rotate([0, 0, 180]) wr_veh_storm_8x8(cargo = "logs", muddy = true);
    translate([-44,-22, 0]) rotate([0, 0, -25]) wr_prop_road_sign(kind = 0, seed = 9);
}

// 中部金秋白桦山冈上的守林人孤立木刻楞小屋（列维坦《永恒的宁静之上》致敬点景！）
ter_place(TERR, -22, 148)
{
    rotate([0, 0, -28]) wr_bldg_izba(seed = 7);
    translate([7, -5, 0]) rotate([0, 0, 15]) wr_prop_fence_wood(L = 9, seed = 6);
}

// ============================================================================
// 5. 沿路电力杆线与巡回画派俄式森林植被层次散布
// ============================================================================

// 苏联混凝土电线杆沿西岸混凝土干线与东麓工业线延伸
ter_along(TERR, ROAD_CONC_SOUTH, step = 48, seed = 11, offset = 8)
    translate([0, 5.6, 0]) wr_prop_power_pole(seed = $seed);
ter_along(TERR, ROAD_CONC_BRIDGE, step = 52, seed = 13, offset = 10)
    translate([0, 5.6, 0]) wr_prop_power_pole(seed = $seed);
ter_along(TERR, ROAD_EAST_SLUICE, step = 54, seed = 17, offset = 12)
    translate([0, -4.8, 0]) wr_prop_power_pole(seed = $seed);

// 1. 河谷与金秋山冈白桦林（列维坦《金秋》：金黄、暖赭与灰绿白桦簇环绕河湾与草坡）
ter_scatter(TERR, 301, 310, [-520, -520, 520, 520], [3, 38, 23, 4, ["grass", "dry_grass"]],
            rot = true, variants = 10, scale = [1.05, 1.48])
    lay_pick(i = $variant)
    {
        wr_nature_birch(h = 11.5, autumn = 1, seed = $variant_seed);
        wr_nature_birch_clump(seed = $variant_seed);
        wr_nature_birch(h = 11.0, autumn = 2, seed = $variant_seed + 3);
        wr_nature_birch(h = 10.8, autumn = 0, seed = $variant_seed + 7);
    }

// 2. 希什金式高耸赤铜干樟子松与北方暗云杉泰加林（压住东西两侧界山山腰与北部深林，衬托金色白桦）
ter_scatter(TERR, 307, 420, [-535, -535, 535, 535], [14, 92, 30, 5, ["grass", "grass_dark", "dry_grass"]],
            rot = true, variants = 10, scale = [1.15, 1.65])
    lay_pick(i = $variant)
    {
        wr_nature_scots_pine(h = 15.0, seed = $variant_seed);
        wr_nature_spruce(h = 13.8, seed = $variant_seed + 5);
        wr_nature_scots_pine(h = 14.2, seed = $variant_seed + 11);
        wr_nature_spruce(h = 12.8, seed = $variant_seed + 17);
    }

// 3. 河岸与泥沼低地疏林、灌柳与芦苇水草带
ter_scatter(TERR, 313, 180, [-430, -520, 260, 480], [2, 20, 18, 1, ["grass_dark"]],
            rot = true, variants = 8, scale = [1.0, 1.45])
    lay_pick(i = $variant)
    {
        wr_nature_willow_shrub(r = 2.3, seed = $variant_seed);
        wr_nature_reeds(r = 2.2, seed = $variant_seed + 3);
        wr_nature_birch(h = 10.5, autumn = 1, seed = $variant_seed + 5);
        wr_nature_stump_log(kind = ($variant % 2), seed = $variant_seed + 9);
    }

// 4. 陡坡山岩与河滩冰川漂砾
ter_scatter(TERR, 319, 95, [-560, -560, 560, 560], [2, 95, 48, 0, ["rock", "sand"]],
            rot = true, variants = 6, scale = [1.0, 1.85])
    wr_nature_boulder(s = 1.5, seed = $variant_seed);

// ============================================================================
// 6. 概念预研策展相机机位（cameras[0] 为默认主视觉，UI 相机下拉菜单可一键切换全部 6 个机位）
// ============================================================================

// 机位 1（默认）：萨弗拉索夫《乡间泥路》× 克拉克回环穹顶主视觉
// 经典巡回画派微高 3/4 视点：完整收进近景黑泥积水车辙、侧陷乌拉尔油罐车、柴排原木路与前导 8x8 运木重卡；
// 中景展开蜿蜒河湾、金秋白桦山冈與木刻楞小屋；天空完整呈现 2.5km 回环主拱肋、炽亮太阳灯带、倒悬农田陆带与罗摩北穹壁母舰！
// 机位 1（默认）：萨弗拉索夫《乡间泥路》× 克拉克回环穹顶主视觉
// 经典巡回画派微高 3/4 视点：完整收进近景黑泥积水车辙、侧陷乌拉尔油罐车、柴排原木路与前导 8x8 运木重卡；
// 中景展开蜿蜒河湾、金秋白桦山冈与木刻楞小屋；天空完整呈现 2.5km 回环主拱肋、炽亮太阳灯带、倒悬农田陆带与罗摩北穹壁母舰！
gk_camera_lookat([-60, -184, 11.2], [-12, 175, 112], name = "1_Savrasov_MudRoad_And_RamaVault", fov = 62);

// 机位 2：苏联 ПДН 预制混凝土板主干道、三岔口木刻楞村落与远方回环北穹壁
gk_camera_lookat([-308, -215, 7.8], [-306, 155, 78], name = "2_ConcreteTrunk_IzbaVillage_Vault", fov = 58);

// 机位 3：峡口混凝土断桥与浅滩涉水抉择点（第一波难度陡升节点）
gk_camera_lookat([-334, 66, 14.5], [-265, 165, 22], name = "3_BrokenBridge_And_RiverFord", fov = 55);

// 机位 4：东麓山体巨型筒壁锚固扶壁与冷凝泄洪泵站（自然山脉长入太空港环形外壳）
gk_camera_lookat([285, -145, 24.0], [455, 45, 125], name = "4_EastFoothill_HullButtress_Sluice", fov = 58);

// 机位 5：鹰嘴脊天光校准雷达站制高点俯瞰（海拔 ~86m 俯视全谷 POI 节奏波浪与整座筒状太空港内腔）
gk_camera_lookat([378, 265, 86.0], [-115, -85, 42], name = "5_SolariumRidge_ValleyAndDome_Panorama", fov = 64);

// 机位 6：北港轴心升降货运总站仰望北端 2.5km 罗摩阶梯穹壁与零重力停泊母舰
gk_camera_lookat([-125, 355, 14.0], [-60, 1250, 390], name = "6_NorthRailhead_RamaEndcap_Starship", fov = 60);
