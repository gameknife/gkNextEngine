// ============================================================================
// wandering_showcase.scad — NextWandering 全量元件分组审阅目录 + 极地地形展场
//
// 面向逐件审阅与定点修改：按逻辑分成 7 个独立展排（G1..G7）+ 外围极地地形展区（G8），
// 每个元件独立占位、互不遮挡，正前方配 FreeType 双行中英对照立体铭牌（上行中文名称、
// 下行精确 module 名），方便随时定位并提出单件修改意见。
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering.scad>
use <../../lib/kit_wandering_haul.scad>
use <../../lib/kit_wandering_antarctic.scad>

$fn = 12;

// ============================================================================
// 0. 极地地形渲染（G8：外围完整极地地貌 + 中央平整审阅展场）
// ============================================================================

SHOW_RIVER = [
    [-255, 110], [-228, 45], [-212, -20], [-218, -95], [-238, -175], [-265, -260]
];
SHOW_ROAD = [
    [-180, -182], [-90, -182], [0, -182], [90, -182], [180, -182],
    [194, -120], [194, 0], [194, 120], [180, 225]
];

TERR = [
    "gkterr1",
    [680, 660],
    [240, 232],
    2075,
    [0.0, 2.0, 0.46, 52.0],
    undef,
    "polar",
    [
        // 北侧与东西外围极地群山、雪脊（高海拔自动新雪，陡坡自动黑岩）
        ["mountain", [-250, 275], 95, 52, 0.65],
        ["mountain", [0,    295], 92, 46, 0.60],
        ["mountain", [245,  270], 98, 48, 0.62],
        ["ridge", [[-300, 248], [-150, 282], [0, 290], [155, 280], [300, 245]], 52, 30],
        ["mountain", [-290, -140], 72, 26, 0.50],
        ["mountain", [290,  -150], 74, 28, 0.52],

        // 西北雷达观察高台 & 东南台地
        ["plateau", [-248, 155], 44, 16, 0.25],
        ["plateau", [255, -80],  36, 11, 0.22],

        // 西侧冰蚀河谷（跨河断桥）与东侧极地冰湖
        ["river", SHOW_RIVER, 15, 5.2],
        ["lake",  [248, 52],  34, 4.5],

        // 外围主干运输公路（detail road ribbon）
        ["road", SHOW_ROAD, 8.5],

        // 中央大型平整审阅展场（保证 G1..G7 全部共面、精准贴地、无坡度歪斜）
        ["pad", [4, 24], [344, 424], 0, 14, "snow"],

        // 地表生物群系与材质示范区（风壳雪 / 深雪 / 裸黑冰 / 冰碛砾石）
        ["paint", [[-340, -330], [340, -330], [340, 330], [-340, 330]], "grass"],
        ["paint", [[-155, -214], [-85, -214], [-85, -194], [-155, -194]], "dry_grass"],
        ["paint", [[-75,  -214], [-5,  -214], [-5,  -194], [-75,  -194]], "sand"],
        ["paint", [[5,    -214], [75,  -214], [75,  -194], [5,    -194]], "grass_dark"],
        ["paint", [[85,   -214], [155, -214], [155, -194], [85,   -194]], "grass"]
    ]
];

gk_terrain(TERR, detail = true, snow_cover = true);

function sw_z(x, y) = gk_terrain_height(TERR, x, y);
module sw_at(x, y, yaw = 0, dz = 0)
{
    translate([x, y, sw_z(x, y) + dz]) rotate([0, 0, yaw]) children();
}

// ============================================================================
// FreeType 双行中英对照铭牌系统（原生 text() + linear_extrude() 走 FreeType UTF-8）
// ============================================================================

// 估算字符串视觉宽度（ASCII 按 0.68、UTF-8 多字节汉字按 ~0.42*字节数 估算，保证背板宽裕不溢出）
function sw_text_w(s, sz) = len(s) * sz * 0.70;

// 单个元件双行铭牌：上行亮白中文名 + 下行冰青色 module 名，仰面斜立面向 -Y
module sw_label(cn, en, x, y, sz = 0.85, tilt = 38)
{
    sz_cn = sz * 1.15;
    sz_en = sz * 0.78;
    // 中文在 UTF-8 中每字占 3 字节，按每字节 ~0.42*sz_cn 估算宽度（混合 ASCII 时也够宽）
    w_cn = len(cn) * sz_cn * 0.44 + 2.2;
    w_en = len(en) * sz_en * 0.74 + 2.2;
    bw = max(6.8, max(w_cn, w_en));
    bh = sz_cn * 1.45 + sz_en * 1.45 + 1.0;
    sw_at(x, y, 0)
    gk_flatten()
    {
        // 双钢立柱
        we_m_grime([0.14, 0.15, 0.17], s = 1.0)
            for (sx = [-bw * 0.34, bw * 0.34])
                translate([sx, 0, 0]) we_slab([0.16, 0.16, 0.65]);
        // 仰面斜立铭牌背板 + 亮黄底边线 + 双行 FreeType 立体字
        translate([0, 0, 0.65 + bh * 0.42]) rotate([-tilt, 0, 0])
        {
            we_m_grime([0.05, 0.06, 0.08], s = 1.0)
                we_boxc([bw, 0.16, bh]);
            we_m_paint(we_HAZARD())
                translate([0, -0.06, -bh * 0.5 + 0.09]) we_boxc([bw, 0.08, 0.16]);
            // 上行：中文名称（亮白高对比度）
            we_m_emit([1.0, 0.98, 0.92], e = 3.6)
                translate([0, -0.10, bh * 0.18]) rotate([90, 0, 0])
                    linear_extrude(height = 0.06, center = true)
                        text(cn, size = sz_cn, halign = "center", valign = "center", $fn = 6);
            // 下行：精确模块名（浅青蓝）
            we_m_emit([0.62, 0.88, 1.0], e = 2.8)
                translate([0, -0.10, -bh * 0.22]) rotate([90, 0, 0])
                    linear_extrude(height = 0.05, center = true)
                        text(en, size = sz_en, halign = "center", valign = "center", $fn = 6);
        }
    }
}

// 分组总标题牌（双行：上行金黄中文组名 + 下行浅白英文代号）+ 分区地面引导线
module sw_group_banner(cn, en, x0, x1, y_banner, sz = 1.65)
{
    cx = (x0 + x1) * 0.5;
    sz_cn = sz * 1.15;
    sz_en = sz * 0.72;
    bw = max(26, max(len(cn) * sz_cn * 0.46, len(en) * sz_en * 0.74) + 5.0);
    bh = sz_cn * 1.5 + sz_en * 1.4 + 1.4;
    sw_at(x0 - 12, y_banner, 0)
    gk_flatten()
    {
        we_m_grime([0.13, 0.14, 0.16], s = 1.5)
            for (sx = [-bw * 0.36, bw * 0.36])
                translate([sx, 0, 0]) we_slab([0.34, 0.34, 1.9]);
        translate([0, 0, 1.9 + bh * 0.45]) rotate([-30, 0, 0])
        {
            we_m_grime([0.05, 0.06, 0.08], s = 1.5)
                we_boxc([bw, 0.26, bh]);
            we_m_paint(we_HAZARD())
            {
                translate([0, -0.09,  bh * 0.5 - 0.15]) we_boxc([bw, 0.12, 0.28]);
                translate([0, -0.09, -bh * 0.5 + 0.15]) we_boxc([bw, 0.12, 0.28]);
            }
            we_m_emit([1.0, 0.85, 0.24], e = 4.2)
                translate([0, -0.16, bh * 0.18]) rotate([90, 0, 0])
                    linear_extrude(height = 0.10, center = true)
                        text(cn, size = sz_cn, halign = "center", valign = "center", $fn = 6);
            we_m_emit([0.82, 0.90, 0.98], e = 3.0)
                translate([0, -0.16, -bh * 0.22]) rotate([90, 0, 0])
                    linear_extrude(height = 0.08, center = true)
                        text(en, size = sz_en, halign = "center", valign = "center", $fn = 6);
        }
    }
    we_m_paint(we_HAZARD())
        translate([cx, y_banner + 1.5, sw_z(cx, y_banner + 1.5) + 0.04])
            cube([x1 - x0 + 18, 0.35, 0.06], center = true);
}

// 元件 + 双行铭牌便捷封装
module sw_slot(cn, en, x, y, yaw = 0, dz = 0, label_dy = -10, sz = 0.85)
{
    sw_at(x, y, yaw, dz) children();
    sw_label(cn, en, x, y + label_dy, sz = sz);
}

// ============================================================================
// G8 — 外围地形渲染与地表材质示范带（南缘示范条 + 西侧冰河断桥 + 四周地貌标注）
// ============================================================================

we_m_ice(we_ICE(), s = 4.0)
    translate([-120, -204, sw_z(-120, -204) + 0.04]) cube([62, 16, 0.06], center = true);

sw_label("裸冰/黑冰示范带",   "TERRAIN: dry_grass + ICE", -120, -217, sz = 1.05);
sw_label("冰碛砾石地表",     "TERRAIN: sand",            -40,  -217, sz = 1.05);
sw_label("深雪覆盖地表",     "TERRAIN: grass_dark",       40,  -217, sz = 1.05);
sw_label("风壳雪地表",       "TERRAIN: grass",            120, -217, sz = 1.05);
sw_label("地形公路丝带",     "TERRAIN: road",             0,   -189, sz = 1.00);

// 西侧冰河 + 黑冰高架断桥
sw_at(-214, -18, 6, dz = 1.8) we_road_ice_bridge(length = 42, deck_z = 5.4);
sw_label("冰蚀河谷与黑冰断桥", "RIVER + we_road_ice_bridge", -214, -44, sz = 1.25);

// 远景地形特征标注牌
sw_label("极地观察高台",     "TERRAIN: plateau",          -248, 128, sz = 1.45);
sw_label("极地冰湖水面",     "TERRAIN: lake",              248,  12, sz = 1.45);
sw_label("极地群山与雪脊",   "TERRAIN: mountain & ridge",    0, 256, sz = 1.80);

// ============================================================================
// G1 — 载具与无人机（Row 1, y = -152）
// ============================================================================
sw_group_banner("G1 载具与无人机", "G1: VEHICLES & DRONE", -136, 98, -169);

sw_slot("CN171-11重卡",   "we_veh_transport",   -126, -152, 22,  label_dy = -11) we_veh_transport(id = "showcase_373", slot = 0, speed = 0, fleet = true);
sw_slot("SC-04侦察车", "we_veh_transport / scout", -126, -127, 24, label_dy = -7)
    we_veh_transport(id="scout_04",model="scout",speed=0);
sw_slot("LT-06轻卡", "we_veh_transport / light", -101, -127, 18, label_dy = -7)
    we_veh_transport(id="light_06",model="light",speed=0);
sw_slot("维修后斗", "we_service_repair", 107, -127, 16, label_dy = -7) we_service_repair();
sw_slot("油罐后斗", "we_service_tank", 128, -127, 16, label_dy = -7) we_service_tank();
sw_slot("火石核心舱",     "we_part_flint_core", -98,  -152, 0,   label_dy = -11) we_part_flint_core();
sw_slot("矿石货斗",       "we_part_ore_load",   -80,  -152, 0,   label_dy = -11) we_part_ore_load();
sw_slot("极地补给油罐车", "we_veh_fuel_tanker", -56,  -152, -16, label_dy = -11) we_veh_fuel_tanker();
sw_slot("矿用自卸卡车",   "we_veh_ore_hauler",  -28,  -152, 18,  label_dy = -11) we_veh_ore_hauler(seed = 1, loaded = true);
sw_slot("履带钻机",       "we_veh_drill_rig",   0,    -152, -18, label_dy = -11) we_veh_drill_rig(tilt = 8);
sw_slot("极地越野车",     "wa_polar_suv",       24,   -152, 18,  label_dy = -11) wa_polar_suv(seed = 1);
sw_slot("南极重型矿卡",   "wa_mine_hauler",     56,   -152, -15, label_dy = -11) wa_mine_hauler(seed = 1, loaded = true);
sw_slot("重型运输无人机", "wa_drone",           94,   -152, -25, dz = 7.0, label_dy = -11) wa_drone(scale_k = 1.0, seed = 1);

// ============================================================================
// G2 — 全部 12 种货运道具 nw_cargo（Row 2, y = -112）
// ============================================================================
sw_group_banner("G2 货运道具(12种)", "G2: NW_CARGO (12 TYPES)", -86, 86, -125);

CARGO_ITEMS = [
    ["钢桁梁段",   "girder"],
    ["保温管段",   "pipe"],
    ["高压电缆盘", "cable"],
    ["绝缘子组",   "insulator"],
    ["聚变电池组", "cell"],
    ["防寒给养",   "supply"],
    ["钻杆束",     "drill_pipe"],
    ["测绘仪器箱", "survey_kit"],
    ["中继模块",   "relay_module"],
    ["井壁环片",   "lining"],
    ["箱式变压器", "transformer"],
    ["火石点火芯", "flint_core"]
];
for (i = [0 : len(CARGO_ITEMS) - 1])
{
    cx = -77 + i * 14;
    sw_slot(CARGO_ITEMS[i][0], str("cargo:", CARGO_ITEMS[i][1]), cx, -112, 0, label_dy = -6.5, sz = 0.68)
        nw_cargo(type = CARGO_ITEMS[i][1], home = "showcase", idx = i);
}

// ============================================================================
// G3 — 近景场站道具与南极纪念广场（Row 3, y = -74）
// ============================================================================
sw_group_banner("G3 场站道具与纪念广场", "G3: FIELD PROPS & PLAZA", -148, 146, -89);

sw_slot("照明灯杆",       "we_prop_light_mast",   -142, -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_light_mast();
sw_slot("移动照明灯塔",   "we_prop_light_tower",  -126, -74, 20,  label_dy = -8.5, sz = 0.65) we_prop_light_tower(h = 9.0);
sw_slot("通行信号灯(绿)", "we_prop_signal(go)",   -110, -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_signal(go = true);
sw_slot("禁行信号灯(红)", "we_prop_signal(stop)", -94,  -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_signal(go = false);
sw_slot("绞盘锚桩",       "nw_winch_post",        -78,  -74, 0,   label_dy = -8.5, sz = 0.65) nw_winch_post();
sw_slot("油桶堆",         "we_prop_barrels",      -62,  -74, 15,  label_dy = -8.5, sz = 0.65) we_prop_barrels(seed = 1);
sw_slot("单层集装箱",     "we_prop_container1",   -44,  -74, 10,  label_dy = -8.5, sz = 0.65) we_prop_container(seed = 1, stack = 1);
sw_slot("双层集装箱",     "we_prop_container2",   -24,  -74, -8,  label_dy = -8.5, sz = 0.65) we_prop_container(seed = 2, stack = 2);
sw_slot("极地施工工棚",   "we_prop_hut",          -4,   -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_hut(seed = 1);
sw_slot("覆雪冻岩",       "we_prop_boulder",      14,   -74, 20,  label_dy = -8.5, sz = 0.65) we_prop_boulder(seed = 3);
sw_slot("风积雪丘",       "we_prop_drift",        30,   -74, 10,  label_dy = -8.5, sz = 0.65) we_prop_drift(seed = 1);
sw_slot("防雪栅栏",       "we_prop_snow_fence",   50,   -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_snow_fence(length = 14, seed = 1);
sw_slot("工业围墙",       "we_prop_wall",         74,   -74, 0,   label_dy = -8.5, sz = 0.65) we_prop_wall(length = 18);
sw_slot("竖井衬砌构件",   "wa_lining_piece",      96,   -74, 0,   label_dy = -8.5, sz = 0.65) wa_lining_piece(seed = 1);
sw_slot("X形重钢天线桅",  "wa_antenna_mast",      112,  -74, 14,  label_dy = -8.5, sz = 0.65) wa_antenna_mast(h = 8.5, seed = 1);
sw_slot("黑色纪念碑",     "wa_memorial_plaque",   128,  -74, 0,   label_dy = -8.5, sz = 0.65) wa_memorial_plaque();
sw_slot("极地人员群像",   "wa_crowd",             144,  -74, 0,   label_dy = -8.5, sz = 0.65) wa_crowd(pts = [
    [-2.4, -1.2, 165], [-0.8, -0.8, 195], [0.8, -1.0, 175], [2.4, -0.5, -20],
    [-1.8, 1.5, 10],   [0.0, 1.8, -5],    [1.8, 1.4, -15]
], seed = 7);

// ============================================================================
// G4 — 货运玩法核心站点建筑、4 类判定圈与矿区堆场设备（Row 4, y = -20）
// ============================================================================
sw_group_banner("G4 货运站点与矿区设备", "G4: HAUL SITES & MINING", -144, 148, -46);

sw_slot("3号升降井地表站(车库)", "nw_garage + heat", -124, -16, 0, label_dy = -24, sz = 1.0) { nw_garage(); nw_garage_heat(); }
sw_slot("1号火石装车站",         "nw_flint_loader",  -66,  -18, 0, label_dy = -22, sz = 1.0) nw_flint_loader();
sw_slot("工业区综合仓库",        "nw_warehouse",     -8,   -16, 0, label_dy = -24, sz = 1.0) nw_warehouse();
sw_slot("极地加油岛",            "nw_fuel_station",  42,   -20, 0, label_dy = -20, sz = 1.0) nw_fuel_station();

sw_slot("4类站点圈+路标杆",      "nw_site(4) + poles", 72, -20, 0, label_dy = -20, sz = 0.90)
{
    translate([-9,  7, 0]) nw_site(id = "demo_load",    kind = "load",    r = 4.2);
    translate([ 9,  7, 0]) nw_site(id = "demo_deliver", kind = "deliver", r = 4.2);
    translate([-9, -7, 0]) nw_site(id = "demo_garage",  kind = "garage",  r = 4.2);
    translate([ 9, -7, 0]) nw_site(id = "demo_fuel",    kind = "fuel",    r = 4.2);
}
sw_at(0, 0, 0) nw_marker_poles([
    for (kx = [60, 68, 76, 84]) [kx, -34, sw_z(kx, -34)]
]);

sw_slot("堆取料机",     "we_prop_stacker",  114, -16, 20, label_dy = -24, sz = 1.0) we_prop_stacker(boom = 30, pitch = 18, h = 10);
sw_slot("露天矿石堆",   "we_prop_ore_heap", 144, -26, 0,  label_dy = -14, sz = 0.85) we_prop_ore_heap(r = 8.5, h = 5.0, seed = 1);
sw_slot("南极碎矿堆",   "wa_ore_mound",     144, -4,  15, label_dy = -12, sz = 0.85) wa_ore_mound(rx = 11, ry = 8, h = 4.5, seed = 2);

// ============================================================================
// G5 — 极地工业建筑、铁轨、传送带、电塔与地下城（Row 5a & 5b, y = +38 / +88）
// ============================================================================
sw_group_banner("G5 工业建筑与基础设施", "G5: INDUSTRIAL & INFRASTRUCTURE", -150, 154, 14);

// ---- Row 5a (y = +38): 单体工业建筑 ----
sw_slot("3号中继台",     "we_bldg_relay_pad",     -140, 38, 0,  label_dy = -19, sz = 0.90) we_bldg_relay_pad();
sw_slot("穹顶生活舱",    "we_bldg_dome_habitat",  -102, 38, 0,  label_dy = -19, sz = 0.90) we_bldg_dome_habitat(r = 10);
sw_slot("锯齿屋顶车间",  "we_bldg_shed",          -68,  38, 0,  label_dy = -19, sz = 0.90) we_bldg_shed(seed = 1);
sw_slot("多层工房",      "we_bldg_workshop",      -34,  38, 0,  label_dy = -19, sz = 0.90) we_bldg_workshop(seed = 2);
sw_slot("极地变电站",    "we_bldg_substation",    2,    38, 0,  label_dy = -19, sz = 0.90) we_bldg_substation(seed = 1);
sw_slot("立式储罐组",    "we_bldg_tank_cluster",  38,   38, 0,  label_dy = -19, sz = 0.90) we_bldg_tank_cluster(seed = 1);
sw_slot("工业冷却塔",    "we_bldg_cooling_tower", 74,   38, 0,  label_dy = -19, sz = 0.90) we_bldg_cooling_tower(h = 22, r = 8.5);
sw_slot("北侧综合厂房",  "we_bldg_plant",         114,  38, 0,  label_dy = -19, sz = 0.90) we_bldg_plant(seed = 1);
sw_slot("矿区塔吊",      "we_prop_crane",         152,  38, 25, label_dy = -19, sz = 0.90) we_prop_crane(h = 34, jib = 22, yaw = 25);

// ---- Row 5b (y = +88): 长条输送设施、双电塔跨线、地下城大门与冰封高楼 ----
sw_slot("矿区铁轨与矿车",  "we_rail_siding",       -136, 88, 0,  label_dy = -18, sz = 0.90) we_rail_siding(length = 42, wagons = 3);
sw_slot("矿石传送带栈桥",  "we_bldg_conveyor",     -78,  88, 0,  label_dy = -18, sz = 0.90) we_bldg_conveyor(length = 40, slope = 10, pier = 8, pier_pitch = 16);
sw_slot("封闭皮带通廊",    "we_bldg_belt_gallery", -20,  88, 0,  label_dy = -18, sz = 0.90) we_bldg_belt_gallery(length = 36, pitch = 12, legs = 9);

sw_at(24, 88, 0) we_prop_pylon();
sw_at(56, 88, 0) we_prop_pylon();
we_power_span(
    [24, 88, sw_z(24, 88) + 22],
    [56, 88, sw_z(56, 88) + 22],
    sag = 2.8
);
sw_label("高压输电塔与跨线", "we_prop_pylon + power_span", 40, 70, sz = 0.90);

sw_slot("地下城出入口",    "we_bldg_portal",       98,   88, 0,   label_dy = -18, sz = 0.90) we_bldg_portal();
sw_slot("冰封倾斜高楼",    "we_bldg_frozen_tower", 144,  88, -15, label_dy = -18, sz = 0.90) we_bldg_frozen_tower(h = 46, tilt = 8, seed = 2);

// ============================================================================
// G6 — 南极地心发动机工地设施（Row 6, y = +146）
// ============================================================================
sw_group_banner("G6 南极工地设施", "G6: ANTARCTIC FACILITIES", -148, 156, 120);

sw_slot("03号大雷达站",       "wa_radome_station",   -134, 146, -15, label_dy = -21, sz = 0.95) wa_radome_station(r = 10, label = "03", deck = 8, label_yaw = -15);
sw_slot("南极施工箱房",       "wa_work_hut",         -96,  146, 0,   label_dy = -21, sz = 0.95) wa_work_hut(seed = 1, w = 18, d = 9, h = 6);
sw_slot("极地测绘观测塔",     "wa_survey_post",      -66,  146, 0,   label_dy = -21, sz = 0.95) { wa_survey_post(h = 18); wa_survey_lit(h = 18); }
sw_slot("南极高杆泛光灯",     "wa_flood_mast",       -38,  146, 0,   label_dy = -21, sz = 0.95) wa_flood_mast(h = 18, lit = true);
sw_slot("东台地排土场",       "wa_spoil_dump",       -4,   140, 90,  label_dy = -15, sz = 0.95) wa_spoil_dump(seed = 5);

sw_at(42, 114, 0) { wa_thaw_station(); wa_thaw_lit(); }
sw_label("极地热融站", "wa_thaw_station", 42, 125, sz = 0.95);

sw_at(84, 118, 0) { wa_substation(); wa_substation_lit(); }
sw_label("东井口变电站", "wa_substation", 84, 125, sz = 0.95);

sw_slot("竖井井沿龙门吊",     "wa_rim_gantry",       122,  146, 0,   label_dy = -21, sz = 0.95) { wa_rim_gantry(span = 20, h = 22, reach = 34); wa_rim_gantry_lit(span = 20, h = 22, reach = 34); }
sw_slot("履带重型转载塔",     "wa_transfer_station", 156,  146, -15, label_dy = -21, sz = 0.95) scale([0.35, 0.35, 0.35]) wa_transfer_station(seed = 1);

// ============================================================================
// G7 — 巨构与太空缩比展排（Row 7, y = +206）
// ============================================================================
sw_group_banner("G7 巨构与太空缩比", "G7: MEGA STRUCTURES & SPACE", -144, 148, 178);

sw_slot("斗轮挖掘机(0.22x)",      "we_mega_bwe",         -132, 206, -15, label_dy = -24, sz = 1.05) we_mega_bwe(scale_k = 0.22, boom_pitch = 22);
sw_slot("1号双塔挖掘机(0.11x)",   "wa_mega_digger",      -78,  206, 15,  label_dy = -24, sz = 1.05) scale([0.11, 0.11, 0.11]) wa_mega_digger(seed = 1);
sw_slot("行星发动机(0.08x)",      "we_mega_engine",      -22,  208, 0,   label_dy = -26, sz = 1.05) we_mega_engine(scale_k = 0.08);
sw_slot("发动机深井喷口(0.055x)", "we_mega_nozzle",       32,  206, 0,   dz = 5.5, label_dy = -24, sz = 1.05) scale([0.055, 0.055, 0.055]) we_mega_nozzle(clouds = false, plasma_meshes = false);
sw_slot("2号V形挖掘机(0.15x)",    "wa_v_digger",          84,  206, -20, label_dy = -24, sz = 1.05) scale([0.15, 0.15, 0.15]) wa_v_digger(seed = 2);
sw_slot("竖井北门塔楼(0.16x)",    "wa_shaft_north_gate", 138,  208, -8,  label_dy = -26, sz = 1.05) scale([0.16, 0.16, 0.16]) wa_shaft_north_gate();

// 领航员空间站精细版（高悬东北上空，避开光柱，并在正下方立铭牌）
sw_at(78, 212, 24, dz = 72) scale([0.055, 0.055, 0.055]) we_sky_station_hero(spin = 5);
sw_label("领航员空间站(空中0.055x)", "we_sky_station_hero", 78, 174, sz = 1.05);

// ============================================================================
// 审阅机位（总览 + G1..G8 逐组专属审阅机位）
// ============================================================================
gk_camera_lookat(eye = [-115, -328, 134], target = [4, 10, 8],     name = "overview",      fov = 52);
gk_camera_lookat(eye = [-15,  -208, 26],  target = [-12, -152, 4], name = "g1_vehicles",   fov = 48);
gk_camera_lookat(eye = [0,    -150, 18],  target = [0, -112, 2],   name = "g2_cargo",      fov = 48);
gk_camera_lookat(eye = [0,    -128, 26],  target = [0, -74, 4],    name = "g3_props",      fov = 52);
gk_camera_lookat(eye = [0,    -98,  44],  target = [4, -18, 6],    name = "g4_haul_mining",fov = 52);
gk_camera_lookat(eye = [0,    -48,  58],  target = [4, 58, 10],    name = "g5_industry",   fov = 52);
gk_camera_lookat(eye = [0,     52,  52],  target = [8, 146, 12],   name = "g6_antarctic",  fov = 52);
gk_camera_lookat(eye = [0,     96,  64],  target = [4, 206, 24],   name = "g7_mega_space", fov = 54);
gk_camera_lookat(eye = [-275, -135, 58],  target = [-205, 8, 6],   name = "g8_terrain",    fov = 50);
