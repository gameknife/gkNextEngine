// ============================================================================
// longtake_surface.scad — NextWandering 正式 54 秒"出洞"长镜头与双路线极地雪原 (W3-2)
//
// 尺度架构（全在默认 r.camera.farPlane = 10,000 m Reverse-Z 视锥内）：
//   L1 1:1 可玩盆地（1 km alpine gk_terrain, 176x176 格，<=180 物理网格上限）：
//      - 地下城地表出入口 (0, -240) + 可升降防爆钢闸门
//      - 2 台 CN171-11 8x8 重型运载车（collision = "none"，防自碰撞）
//      - 北线：黑冰断桥高架捷径 (x = -38)
//      - 南线：冰封古河道深雪谷 (x = +35..+115, paint "snow") + 绞盘电塔/冻岩 + 补给油罐车
//      - 终点：3 号火石中继交付坪 (0, 320)
//   L2 强制透视巨构：主行星发动机 (0, 1400) + 3 座远方发动机阵列 (3.2–4.4 km)
//   L3 天幕：木星风暴云带与大红斑 (5.6 km) + 领航员国际空间站 (2.5 km)
//
// 四态 SnowRunner 路况地形语义（SurfaceQuery 逐轮实时采样）：
//   - kFlagRoad / kFlagPad  -> PackedRoad（清扫冻土公路 / 作业坪）
//   - 桥面实体 / Rock (4)   -> BlackIce（黑冰极低侧向抓地）
//   - RockHigh (5)          -> ShallowSnow（默认全域灰白硬雪）
//   - Snow (6)              -> DeepSnow（南线亮白厚积雪谷，高阻 + 车轮深陷）
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering.scad>

$fn = 12;

// ---- 1 km 极地盆地地形（176x176 格，确定性种子 2075） ----
TERR = [
    "gkterr1",
    [1000, 1000],
    [176, 176],
    2075,
    [0.0, 2.2, 0.45, 55.0],
    undef,
    "alpine",
    [
        // 东西远侧冰封山脊，围合出末世雪谷地平线
        ["ridge", [[-460, -320], [-420, 40], [-440, 420]], 165, 52],
        ["ridge", [[460, -300], [430, 80], [450, 440]], 175, 58],
        ["mountain", [-310, 450], 170, 42, 0.55],
        ["mountain", [340, 460], 185, 48, 0.55],
        ["mountain", [-280, -420], 155, 34, 0.45],
        ["mountain", [290, -410], 160, 36, 0.45],

        // 南线干涸冰封古河道（浅凹谷，供厚雪堆积形成深雪越野挑战区）
        ["river", [[56, -155], [76, -55], [92, 45], [82, 145], [46, 245]], 54, 2.8],

        // 北线冰蚀浅沟（黑冰断桥跨越区）
        ["river", [[-90, -25], [-42, -12], [-18, -5]], 26, 2.6],

        // 主干运输公路（贴合车队行进路线）
        ["road", [[0, -260], [0, -185], [6, -90], [2, 15], [-4, 120], [2, 225], [0, 320]], 16.5],
        // 北线岔路引道（接通黑冰断桥两端）
        ["road", [[0, -145], [-38, -110], [-38, 95], [0, 160]], 11.5],

        // 两个严格找平的作业基座：地下城出入口 & 3 号火石中继坪
        ["pad", [0, -240], [46, 52], 0, 14],
        ["pad", [0, 320], [46, 46], 0, 14],

        // 全局涂色：先全域覆成灰白硬雪（ShallowSnow = RockHigh）杜绝任何绿草
        ["paint", [[-510, -510], [510, -510], [510, 510], [-510, 510]], "rock_high"],

        // 南线古河道大面积纯白厚雪带（DeepSnow = Snow，肉眼高亮可辨）
        ["paint", [[26, -155], [136, -145], [148, 65], [128, 225], [64, 275], [22, 235], [38, 85], [22, -45]], "snow"],

        // 中继台外围东/西积雪包（增加终点冲刺越野感）
        ["paint", [[-115, 195], [-26, 195], [-26, 335], [-115, 335]], "snow"],

        // 北线冰沟与桥头滑坡黑冰区（BlackIce = Rock）
        ["paint", [[-78, -115], [-14, -115], [-14, 105], [-78, 105]], "rock"]
    ]
];

// 生成可行走、可物理碰撞的 1 km 极地雪原（启用 detail 印花）
gk_terrain(TERR, detail = true);

// L2 远景无垠冰原裙边（纯视觉无碰撞，消除 1 km 盆地边缘与远方发动机之间的地平线断层）
module we_far_ice_horizon(collision = "none")
{
    gk_flatten()
    {
        we_m_snow(we_SNOWD(), s = 120.0)
        {
            translate([0, 3050, -3.5]) cube([10500, 5200, 2.0], center = true);
            translate([-3000, 0, -3.5]) cube([5000, 1200, 2.0], center = true);
            translate([3000, 0, -3.5]) cube([5000, 1200, 2.0], center = true);
            translate([0, -2500, -3.5]) cube([10500, 4000, 2.0], center = true);
        }
    }
}
we_far_ice_horizon();

// ---- L1 核心场景与双路线布局（全部通过 ter_place 精准贴地） ----

// 地下城地表出入口（含可升降防爆钢闸门）
ter_place(TERR, 0, -240) we_bldg_portal();

// 车队：2 台 CN171-11 8x8 重型运载车（+X 为车头，绕 Z +90° 朝北 +Y）
translate([0, -216, gk_terrain_height(TERR, 0, -216)])
    rotate([0, 0, 90]) we_veh_transport(id = "cn171_373", slot = 0);
translate([9.5, -236, gk_terrain_height(TERR, 9.5, -236)])
    rotate([0, 0, 90]) we_veh_transport(id = "cn171_374", slot = 1);

// 主公路沿线极地照明灯塔（兼具绞盘锚点与车队导航光标）
for (ly = [-165, -80, 10, 105, 200, 265])
{
    lx = (ly < 0 ? -12.5 : 13.0);
    ter_place(TERR, lx, ly) we_prop_light_mast();
}

// 北线：黑冰高架断桥（3 段跨越，中段倾斜展现冰灾垮塌张力）
ter_place(TERR, -38, -62) rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.2);
ter_place(TERR, -38, -12) rotate([0, 7, 90]) we_road_ice_bridge(length = 48, deck_z = 3.5);
ter_place(TERR, -38, 40)  rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.2);
// 北线断桥两端缓坡冻岩与照明杆
ter_place(TERR, -52, -98) we_prop_light_mast();
ter_place(TERR, -52, 78)  we_prop_light_mast();
ter_place(TERR, -24, -14) we_prop_boulder(seed = 11);

// 南线：深雪河谷绞盘锚点链（间距 ~42–55 m，配冻岩使任意陷雪点 18 m 内必有锚点）+ 中途油罐车
ter_place(TERR, 42, -108) we_prop_pylon();
ter_place(TERR, 58, -62)  we_prop_boulder(seed = 14);
ter_place(TERR, 74, -22)  we_prop_pylon();
ter_place(TERR, 64, 24)   we_prop_boulder(seed = 17);
ter_place(TERR, 82, 58)   rotate([0, 0, 118]) we_veh_fuel_tanker();
ter_place(TERR, 60, 96)   we_prop_light_mast();
ter_place(TERR, 72, 138)  we_prop_pylon();
ter_place(TERR, 48, 178)  we_prop_boulder(seed = 21);
ter_place(TERR, 36, 224)  we_prop_pylon();
ter_place(TERR, 24, 266)  we_prop_boulder(seed = 25);

// 盆地两侧零星冻岩与防寒废墟群（形成强透视城市冰封峡谷）
ter_place(TERR, -82, -155) rotate([0, 0, 12])  we_bldg_frozen_tower(h = 78,  tilt = 8,   seed = 1);
ter_place(TERR, 112, -125) rotate([0, 0, -18]) we_bldg_frozen_tower(h = 92,  tilt = -10, seed = 2);
ter_place(TERR, -108, 95)  rotate([0, 0, 16])  we_bldg_frozen_tower(h = 122, tilt = 11,  seed = 3);
ter_place(TERR, 132, 165)  rotate([0, 0, -24]) we_bldg_frozen_tower(h = 152, tilt = -9,  seed = 4);
ter_place(TERR, -165, 295) rotate([0, 0, 9])   we_bldg_frozen_tower(h = 178, tilt = 7,   seed = 5);
ter_place(TERR, 185, 340)  rotate([0, 0, 28])  we_bldg_frozen_tower(h = 168, tilt = -12, seed = 6);
ter_place(TERR, -230, 410) rotate([0, 0, -14]) we_bldg_frozen_tower(h = 195, tilt = 6,   seed = 7);
ter_place(TERR, 245, 430)  rotate([0, 0, 21])  we_bldg_frozen_tower(h = 185, tilt = -8,  seed = 8);

// 3 号火石中继交付坪（终点目标）
ter_place(TERR, 0, 320) we_bldg_relay_pad();

// ---- L2 强制透视行星发动机阵列 ----
translate([0, 1400, -12])       we_mega_engine(scale_k = 1.0);
translate([-1550, 3200, -18])   we_mega_engine_far(scale_k = 0.72);
translate([1650, 3600, -18])    we_mega_engine_far(scale_k = 0.68);
translate([-2400, 4400, -18])   we_mega_engine_far(scale_k = 0.62);

// ---- L3 天幕：木星风暴云带 + 领航员空间站 ----
translate([1050, 5600, 2650]) we_sky_jupiter();
translate([-360, 2500, 1450]) rotate([68, 18, 12]) we_sky_station();

// ---- 54 秒 9 节拍一镜到底轨道（gk_camera_lookat_key，FreeCam 按 K 自动追加） ----
// Beat 1 (0.0s): 地下城出入口内低机位，重型防爆钢闸门正在抬升，#373 车队驶入极寒雪原
gk_camera_lookat_key(eye = [-3.6, -242.0, 2.2], target = [0.5, -175.0, 4.5], path = "longtake", t = 0.0, fov = 42, ease = "linear");
// Beat 2 (5.5s): 贴地掠过 8x8 越野巨轮外侧，车队与火石核心清晰驶入冰原
gk_camera_lookat_key(eye = [-13.5, -200.0, 3.2], target = [2.0, -162.0, 3.2], path = "longtake", t = 5.5, fov = 42, ease = "inout");
// Beat 3 (11.5s): 滑过北线黑冰断桥与照明灯塔，车队进入中景，远方废墟天际线展开
gk_camera_lookat_key(eye = [-22.0, -148.0, 9.5], target = [5.0, -35.0, 12.0], path = "longtake", t = 11.5, fov = 42, ease = "inout");
// Beat 4 (18.0s): 摇臂拉起，完整展示前中景 8x8 车队、北线断桥、南线纯白深雪谷电塔与油罐车
gk_camera_lookat_key(eye = [-30.0, -112.0, 26.0], target = [14.0, 180.0, 42.0], path = "longtake", t = 18.0, fov = 44, ease = "inout");
// Beat 5 (24.5s): 越过 3 号火石中继台，仰拍巍峨主行星发动机与冲天蓝色等离子喷流
gk_camera_lookat_key(eye = [-18.0, 70.0, 44.0], target = [0.0, 1400.0, 440.0], path = "longtake", t = 24.5, fov = 46, ease = "inout");
// Beat 6 (31.0s): 沿发光等离子尾焰高速爬升
gk_camera_lookat_key(eye = [-140.0, 120.0, 225.0], target = [15.0, 1400.0, 740.0], path = "longtake", t = 31.0, fov = 48, ease = "inout");
// Beat 7 (38.0s): 广角后撤，展示多座行星发动机阵列齐射宇宙
gk_camera_lookat_key(eye = [-320.0, -180.0, 530.0], target = [60.0, 2200.0, 980.0], path = "longtake", t = 38.0, fov = 50, ease = "inout");
// Beat 8 (45.0s): 高空飞掠领航员国际空间站剪影
gk_camera_lookat_key(eye = [-480.0, 1550.0, 1280.0], target = [280.0, 4200.0, 2050.0], path = "longtake", t = 45.0, fov = 50, ease = "inout");
// Beat 9 (54.0s): 苍穹远景定格，领航员空间站与双蓝色等离子尾焰框住木星大红斑
gk_camera_lookat_key(eye = [-620.0, 780.0, 1480.0], target = [420.0, 5200.0, 2350.0], path = "longtake", t = 54.0, fov = 52, ease = "out");
