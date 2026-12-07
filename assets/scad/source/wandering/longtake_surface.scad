// ============================================================================
// longtake_surface.scad — NextWandering 54 秒太空拉远长镜头 × 极地露天矿场
//
// 对照参考片 wandering_clone.mp4 00:02..00:56（片内时间 = 视频时间 - 2.75 s）逐秒排布，单场景一镜到底：
// 地面段（0-25 s）是"后退拉高"：除开场迎着车队，镜头始终面朝来路（朝南）往北倒飞、一边升高，结构从画面下沿
// 冒出再退远，roll 随转弯带正负倾角：
//   0-5 s   暴雪堆场低机位：CN171 重卡迎面驶来、从右侧擦过，镜头转向贴着车侧跟拍，3.5 s 起朝来路倒飞拉高
//   5-9 s   倒飞越过堆场：堆取料机长臂、桅塔林斜拉管与碎矿料场从画面下沿掠过，矿卡车阵与车辙在下方后退
//   9-14 s  倒退越过南坑口、沿南坑壁下坑：斗轮机 B 的斗轮从右侧摆进画面，长臂斜贯画面，坑底满地碎石
//   14-17 s 坑底倒退穿过斗轮机 A 的履带拱门，穹顶生活舱在画面中退远
//   17-21 s 夹在两条斜坡传送带之间贴北坑壁倒退爬升，越过坑口头部厂房，退到管线走廊上空
//   21-26 s 倒退拉高越过发动机基座巨构城，沿南支撑臂外侧上升，冲入灰蓝云层
//   26-30 s 云海之上以约 37° 俯角绕深井式 12 辐炽橙喷口环绕后退，冲进主光柱（白屏中切换到地球层）
//   30-41 s 地球顶冠：平流层地平线 → 俯瞰云海大陆与成片发动机光针 → 拉远成整颗地球、转入背阳面
//   41-48 s 深空：地球缩成小圆盘、太阳在其边缘；急刹进入领航员空间站，贴着中轴与核心环之间穿过
//   48-54 s 从背面正对空间站环面，再侧移后拉成空间站居右、太阳居左的定格构图
//
// 地球（球心 EARTH_C）、太阳、星空与空间站都沿同一条拉远轴 PULL_DIR 排布，镜头全程不跳切。
// 任意时刻按 Tab 定格下车，在 1:1 矿场里步行 / 驾驶 8x8 运载车。
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering.scad>

$fn = 12;

// ---- 露天矿坑：坑口半径 200 m、坑底半径 80 m、深 52 m、9 级台阶，坑心在原点 ----
PIT_R0 = 80;
PIT_R1 = 200;
PIT_D = 52;
PIT_N = 9;
PIT_LIFT = 2.6;
PIT_FLOOR = -PIT_D + PIT_LIFT + 0.2;
function pit_h(x, y) = -PIT_D * max(0, min(1, (PIT_R1 - norm([x, y])) / (PIT_R1 - PIT_R0)));
// 台阶顶面高度（坑内摆件用）
function pit_top(r) = r < PIT_R0 ? PIT_FLOOR
                    : -PIT_D + (floor((r - PIT_R0) / ((PIT_R1 - PIT_R0) / PIT_N)) + 1) * (PIT_D / PIT_N) + PIT_LIFT;
PIT_GRID = [for (j = [0 : 40]) for (i = [0 : 40]) pit_h(-500 + i * 25, -500 + j * 25)];

// ---- 道路：南侧堆场分出东西两条运输线，绕开矿坑，汇合到北侧火石中继坪 ----
EAST_ROAD = [[125, -292], [200, -270], [255, -205], [272, -80], [270, 60], [258, 190], [232, 285], [205, 322]];
// 西线在冰蚀沟两岸断开（y -38..22 没有路面，断桥 / 新钢桥跨过这一段）
WEST_ROAD_S = [[-125, -292], [-205, -268], [-255, -200], [-262, -90], [-262, -38]];
WEST_ROAD_N = [[-262, 22], [-262, 95], [-252, 205], [-215, 290], [-140, 340], [-20, 352], [110, 350], [178, 340]];
// 货运任务地图（火石保障区 N-017，见 docs/projects/nextwandering/nextwandering-haul-design.md）
GARAGE_SPUR = [[-168, -279], [-176, -296], [-182, -310]];
WAREHOUSE_SPUR = [[-201, 301], [-208, 322], [-212, 338]];
RIDGE_OBS = [-364, 296];
RIDGE_TRAIL = [[-338, 150], [-350, 200], [-358, 250], [-363, 283]];
BRIDGEHEAD_TRACK = [[-280, 19], [-244, 19]];

TERR = [
    "gkterr1",
    [1000, 1000],
    [176, 176],
    2075,
    [0.0, 2.4, 0.45, 58.0],
    undef,
    "alpine",
    [
        // 锥形矿坑（地形只给大形，台阶细节由 we_mine_pit 网格覆盖）
        ["hmap", [41, 41], PIT_GRID, "add", 1, 0],
        // 东西远侧冰封山脊与四角矿山，围出极地雪原山谷天际线
        ["ridge", [[-450, -340], [-420, 40], [-430, 420]], 165, 58],
        ["ridge", [[450, -320], [420, 80], [440, 440]], 175, 64],
        ["mountain", [-330, 440], 175, 48, 0.55],
        ["mountain", [340, 450], 185, 52, 0.55],
        ["mountain", [-300, -430], 155, 36, 0.45],
        ["mountain", [300, -420], 160, 38, 0.45],
        // 东线深雪槽谷（横穿东线运输路）
        ["river", [[330, -130], [272, -112], [214, -96]], 30, 2.4],
        // 西线冰蚀沟（约 7 m 深的干沟：黑冰沟坡、深雪沟底；西线断桥跨越处）
        ["river", [[-320, -24], [-262, -8], [-205, 4]], 24, 6.5, "dry"],
        ["road", EAST_ROAD, 7.8],
        ["road", WEST_ROAD_S, 6.8],
        ["road", WEST_ROAD_N, 6.8],
        // 货运任务地图：车库与仓库支路、西脊盘山路
        ["road", GARAGE_SPUR, 6.8],
        ["road", WAREHOUSE_SPUR, 6.8],
        ["road", RIDGE_TRAIL, 5.0],
        // 北桥头工地便道：沿冰蚀沟北沿压实，连起两根绞盘桩（挂绞盘爬出沟后有能抓地的落脚处）
        ["road", BRIDGEHEAD_TRACK, 6.0],
        // 南侧矿卡堆场与北侧中继坪（视觉为压实雪面，物理为 PackedRoad）
        ["pad", [0, -292], [250, 60], 0, 14, "snow"],
        ["pad", [200, 336], [48, 48], 0, 14, "snow"],
        // 3 号升降井地表站（车库）、南堆场 1 号装车站、工业区综合仓库、西脊观测站
        ["pad", [-182, -334], [72, 46], 0, 12, "snow"],
        ["pad", [168, -300], [52, 36], 0, 10, "snow"],
        ["pad", [-212, 356], [56, 34], 0, 10, "snow"],
        ["pad", RIDGE_OBS, [26, 22], 0, 8, "snow"],
        ["paint", [[-510, -510], [510, -510], [510, 510], [-510, 510]], "snow"],
        ["paint", [[-510, -510], [-345, -510], [-345, 510], [-510, 510]], "rock_high"],
        ["paint", [[345, -510], [510, -510], [510, 510], [345, 510]], "rock_high"],
        ["paint", [[-296, -110], [-228, -110], [-228, 95], [-296, 95]], "rock"],
        // 冰蚀沟沟底的风积深雪（沟中线两侧各约 7 m）
        ["paint", [[-300, -25.5], [-262, -15], [-224, -7], [-224, 7], [-262, -1], [-300, -11.5]], "snow"]
    ]
];

gk_terrain(TERR, detail = true);

// ---- 拉远轴与宇宙层坐标（地球顶冠正对发动机主光柱） ----
EARTH_R = 4600;
EARTH_C = [0, 1120, 1450 - EARTH_R];
PULL_DIR = [0, -0.55, 0.835];
PULL_UP = [0, 0.835, 0.551];
// 太阳藏在地球背后偏右上：镜头拉远到 ~28 km 时恰好从地球边缘露出（参考 t≈40 s），之后贴着地球圆盘
SUN_C = EARTH_C - PULL_DIR * 14000 + [3900, 0, 0] + PULL_UP * 6755;
STATION_C = EARTH_C + PULL_DIR * 144000;

// 地形之外的无垠冰原裙边（仅地面层显示）
module we_far_ice_horizon(collision = "none")
{
    gk_flatten()
    {
        we_m_snow([0.56, 0.61, 0.68], s = 140.0)
        {
            translate([0, 2200, -4.0]) cube([8500, 3600, 2.0], center = true);
            translate([-2500, 0, -4.0]) cube([4200, 1400, 2.0], center = true);
            translate([2500, 0, -4.0]) cube([4200, 1400, 2.0], center = true);
            translate([0, -2200, -4.0]) cube([8500, 3600, 2.0], center = true);
        }
    }
}

// 坑口转运塔（下坑栈桥在此转到地面栈桥）
module nw_transfer_tower(h = 22)
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (sx = [-4, 4], sy = [-4, 4])
                translate([sx, sy, 0]) we_slab([0.8, 0.8, h]);
            for (z = [6 : 7 : h])
                translate([0, 0, z]) we_boxc([9.0, 9.0, 0.5]);
        }
        we_m_frost(we_CONC(), s = 3.0)
            translate([0, 0, h - 6]) we_slab([10, 10, 7]);
        we_m_snow(we_SNOW(), s = 3.0)
            translate([0, 0, h + 1]) we_boxc([10.2, 10.2, 0.3]);
        we_m_emit(we_LAMP_RED(), e = 28.0)
            translate([0, 0, h + 1.6]) sphere(r = 0.5, $fn = 8);
        we_m_emit(we_LAMP_WARM(), e = 10.0)
            translate([0, -5.05, h - 3]) we_boxc([7, 0.12, 0.9]);
    }
}

// 坑北缘的头部转运厂房：三条下坑传送带在此汇入，再接架空平段北上
module nw_headhouse(w = 84, d = 20, h = 40)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 6.0)
        {
            we_slab([w, d, h]);
            translate([-w * 0.3, 0, h]) we_slab([w * 0.3, d * 0.8, 8]);
        }
        we_m_steel(we_STEELD(), s = 4.0)
        {
            for (x = [-w * 0.5 + 6 : 12 : w * 0.5 - 4])
                translate([x, -d * 0.5 - 0.4, 0]) we_slab([1.2, 0.8, h]);
        }
        we_m_snow(we_SNOW(), s = 5.0)
            translate([0, 0, h + 0.2]) we_boxc([w * 0.98, d * 0.96, 0.4]);
        we_m_emit(we_LAMP_COLD(), e = 9.0)
        {
            for (z = [8 : 8 : h - 4])
                translate([0, -d * 0.5 - 0.05, z]) we_boxc([w * 0.86, 0.12, 1.0]);
        }
        we_m_emit(we_LAMP_RED(), e = 28.0)
        {
            for (x = [-w * 0.5 + 2, w * 0.5 - 2])
                translate([x, 0, h + 1.2]) sphere(r = 0.6, $fn = 8);
        }
    }
}

// 北侧选矿主厂房（架空传送带终点）
module nw_process_hall(w = 120, d = 44, h = 34)
{
    gk_flatten()
    {
        we_m_frost(we_CONCD(), s = 8.0)
        {
            we_slab([w, d, h]);
            for (k = [0 : 5])
                translate([-w * 0.42 + k * w * 0.168, 0, h]) we_slab([w * 0.15, d, 6]);
        }
        we_m_steel(we_STEEL(), s = 4.0)
        {
            for (k = [0 : 3])
                translate([w * 0.5 + 10, -d * 0.3 + k * 9, 0]) cylinder(r = 3.6, h = h + 14, $fn = 12);
            translate([-w * 0.35, d * 0.2, h + 6]) cylinder(r1 = 2.4, r2 = 1.6, h = 36, $fn = 10);
        }
        we_m_snow(we_SNOW(), s = 6.0)
            translate([0, 0, h + 6.2]) we_boxc([w * 0.96, d * 0.94, 0.4]);
        we_m_emit(we_LAMP_WARM(), e = 9.0)
        {
            for (z = [6 : 7 : h - 3])
                translate([0, -d * 0.5 - 0.05, z]) we_boxc([w * 0.9, 0.12, 1.1]);
        }
        we_m_emit(we_LAMP_RED(), e = 28.0)
            translate([-w * 0.35, d * 0.2, h + 43]) sphere(r = 0.8, $fn = 8);
    }
}

// 架空管廊（工业区里成排的保温管与支架）
module nw_pipe_rack(length = 140)
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (x = [0 : 12 : length])
            {
                for (sy = [-2.4, 2.4])
                    translate([x, sy, 0]) we_slab([0.6, 0.6, 9]);
                translate([x, 0, 9]) we_boxc([0.6, 5.6, 0.6]);
            }
        }
        we_m_steel([0.34, 0.37, 0.40], s = 3.0)
        {
            for (k = [0 : 3])
                translate([length * 0.5, -1.8 + k * 1.2, 9.8]) rotate([0, 90, 0]) cylinder(r = 0.45, h = length, center = true, $fn = 8);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length * 0.5, 0, 10.35]) we_boxc([length, 4.6, 0.12]);
    }
}

// 南北走向的地面管线走廊（镜头 t≈20-23 s 倒飞时，成束的管道沿视线方向汇向远处）
module nw_pipe_run(length = 300, n = 6, big = false, seed = 1)
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 3.0)
        {
            for (y = [0 : 14 : length])
            {
                for (sx = [-n * 0.75 - 0.6, n * 0.75 + 0.6])
                    translate([sx, y, 0]) we_slab([0.7, 0.7, 7.4]);
                translate([0, y, 7.4]) we_boxc([n * 1.5 + 2.4, 0.7, 0.7]);
            }
        }
        we_m_steel([0.34, 0.37, 0.41], s = 4.0)
        {
            for (k = [0 : n - 1])
            {
                r = big ? we_rndr(seed * 17 + k, 0.9, 1.6) : we_rndr(seed * 17 + k, 0.35, 0.8);
                translate([-n * 0.75 + 0.75 + k * 1.5, length * 0.5, 8.2 + r])
                    rotate([90, 0, 0]) cylinder(r = r, h = length, center = true, $fn = 8);
            }
        }
        we_m_snow(we_SNOW(), s = 3.0)
            translate([0, length * 0.5, 8.0 + (big ? 3.4 : 1.8)]) we_boxc([n * 1.5, length, 0.14]);
        we_m_emit(we_LAMP_WARM(), e = 16.0)
        {
            for (y = [7 : 42 : length])
                translate([n * 0.75 + 0.9, y, 7.9]) sphere(r = 0.45, $fn = 6);
        }
    }
}

// 堆场格构桅塔：四腿方桁架 + 顶部红/绿航标灯 + 两根粗白斜拉管落地（参考 t≈5-9 s 堆场上空一片斜拉白管与
// 细缆交织的"桅塔林"，镜头倒飞拉高时它们成排从画面下方掠过）
module nw_yard_pylon(h = 28, seed = 1, away = -999)
{
    w = 1.6 + h * 0.035;
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 2.0)
        {
            for (sx = [-w, w], sy = [-w, w])
                we_link([sx, sy, 0], [sx * 0.45, sy * 0.45, h], 0.22, 4);
            for (z = [3 : 4.5 : h - 1])
            {
                k = 1 - 0.55 * z / h;
                translate([0, 0, z]) difference()
                {
                    we_boxc([2 * w * k + 0.3, 2 * w * k + 0.3, 0.25]);
                    we_boxc([2 * w * k - 0.3, 2 * w * k - 0.3, 0.4]);
                }
                for (sx = [-1, 1])
                    we_link([sx * w * k, -w * k, z], [-sx * w * k, w * k, z + 4.5], 0.09, 4);
            }
            translate([0, 0, h]) we_boxc([2.4, 2.4, 0.5]);
        }
        we_m_frost(we_CONC(), s = 2.0) we_boxc([2 * w + 1.2, 2 * w + 1.2, 0.8]);
        // 粗白斜拉管：塔顶 -> 远处地锚（两根，方位随 seed）
        we_m_paint([0.66, 0.68, 0.70])
        {
            for (k = [0 : 1])
            {
                a = away < -500 ? we_rnd(seed * 7 + k, 360) + k * 150 : away + (k == 0 ? -32 : 36);
                d = we_rndr(seed * 5 + k, 0.9, 1.5) * h;
                we_link([0, 0, h - 1.5], [d * cos(a), d * sin(a), 0.4], 0.38 + 0.12 * k, 6);
                translate([d * cos(a), d * sin(a), 0]) we_boxc([2.2, 2.2, 1.0]);
            }
        }
        // 细黑拉索（四向）
        we_m_steel([0.10, 0.11, 0.12], s = 1.0)
        {
            for (k = [0 : 3])
            {
                a = away < -500 ? 45 + k * 90 + we_rnd(seed + k, 20) : away + (k - 1.5) * 34;
                we_link([0, 0, h - 3], [h * 0.75 * cos(a), h * 0.75 * sin(a), 0.2], 0.07, 4);
            }
        }
        we_m_emit(seed % 3 == 0 ? [0.30, 1.0, 0.45] : we_LAMP_RED(), e = 36.0)
            translate([0, 0, h + 0.9]) sphere(r = 0.55, $fn = 8);
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            translate([0, -w * 0.5, h * 0.6]) we_boxc([0.6, 0.2, 0.35]);
    }
}

// 发动机基座城的超高层支撑塔楼：四级收分，每级是深色玻璃幕墙芯（立面印花：楼板带 + 窗格）+ 四角钢柱 +
//   竖向翼肋 + 每三层一道混凝土腰带，零星亮窗；收分处是带女儿墙的退台（积雪 + 四角红色航空灯），顶上是机房与
//   格构通信桅杆。镜头 t≈23-24 s 从西北侧贴着两座塔倒退上升，四个立面都要有东西。
module nw_base_tower(h = 300, w = 30, seed = 1)
{
    hk = h / 4;
    gk_flatten()
    {
        // 基座
        gk_material([0.30, 0.32, 0.35], roughness = 1.0) gk_texture("concrete", scale = 6)
            we_slab([w + 3, w + 3, 5]);
        for (k = [0 : 3])
        {
            wk = w * (1 - 0.13 * k);
            z0 = h * k / 4;
            nf = max(1, floor((wk - 4.8) / 6.3) + 1);
            L = (nf - 1) * 6.3 / 2;
            // 玻璃幕墙芯
            we_m_facade([0.17, 0.19, 0.22], s = 12.6, floors = 3, bays = 4, seed = seed * 7 + k)
                translate([0, 0, z0]) we_slab([wk - 1.2, wk - 1.2, hk]);
            // 四角钢柱、竖向翼肋、退台楼板与女儿墙
            we_m_plate([0.15, 0.16, 0.18], s = 9, rows = 3, cols = 2, chip = 0.03, frost = 0.12, seed = seed * 11 + k)
            {
                for (sx = [-1, 1], sy = [-1, 1])
                    translate([sx * (wk / 2 - 0.9), sy * (wk / 2 - 0.9), z0]) we_slab([1.8, 1.8, hk]);
                for (f = [0 : 3], i = [0 : nf - 1])
                    rotate([0, 0, f * 90]) translate([-L + i * 6.3, -(wk / 2 - 0.375), z0]) we_slab([0.4, 0.55, hk]);
                if (k < 3)
                {
                    translate([0, 0, z0 + hk]) we_slab([wk + 0.6, wk + 0.6, 0.7]);
                    for (f = [0 : 3])
                        rotate([0, 0, f * 90]) translate([0, -(wk / 2 + 0.10), z0 + hk + 0.6]) we_slab([wk + 0.56, 0.36, 1.3]);
                }
            }
            // 每三层一道混凝土腰带（在翼肋之后、玻璃之前）
            gk_material([0.36, 0.38, 0.41], roughness = 1.0) gk_texture("concrete", scale = 6)
                for (f = [0 : 3], m = [1 : floor(hk / 12.6)])
                    if (z0 + m * 12.6 < z0 + hk - 1)
                        rotate([0, 0, f * 90]) translate([0, -(wk / 2 - 0.45), z0 + m * 12.6]) we_boxc([wk - 3.4, 0.4, 0.9]);
            // 退台积雪
            if (k < 3)
                we_m_snow(we_SNOW(), s = 8)
                    translate([0, 0, z0 + hk + 0.7]) we_boxc([wk - 0.2, wk - 0.2, 0.14]);
            // 零星亮窗（落在两根翼肋之间、两道腰带之间）：冷白为主，少量暖橙
            for (f = [0 : 3], i = [0 : nf], j = [0 : floor(hk / 4.2) - 1])
            {
                sd = seed * 7919 + k * 1597 + f * 211 + i * 37 + j * 5;
                x = -L - 3.15 + i * 6.3;
                if (abs(x) < wk / 2 - 2.9 && we_rnd(sd, 100) < 10)
                    we_m_emit(we_rnd(sd + 1, 100) < 28 ? we_LAMP_WARM() : [0.80, 0.88, 1.0], e = we_rnd(sd + 1, 100) < 28 ? 4.5 : 4.0)
                        rotate([0, 0, f * 90]) translate([x, -(wk / 2 - 0.58), z0 + 2.1 + j * 4.2]) we_boxc([1.8, 0.1, 1.3]);
            }
            // 退台四角红色航空灯
            if (k < 3)
                we_m_emit(we_LAMP_RED(), e = 28.0)
                    for (sx = [-1, 1], sy = [-1, 1])
                        translate([sx * (wk / 2 + 0.1), sy * (wk / 2 + 0.1), z0 + hk + 2.2]) sphere(r = 0.55, $fn = 8);
        }
        // 屋顶机房、设备箱与格构通信桅杆（两面抛物面天线）
        wt = w * (1 - 0.39);
        we_m_facade([0.20, 0.22, 0.25], s = 8.4, floors = 2, bays = 3, seed = seed * 5 + 9)
            translate([-wt * 0.12, 0, h]) we_slab([wt * 0.55, wt * 0.45, 7]);
        we_m_plate([0.26, 0.27, 0.29], s = 3, rows = 2, cols = 2, chip = 0.06, frost = 0.25, seed = seed * 3)
        {
            translate([wt * 0.28, wt * 0.22, h]) we_slab([3.2, 2.4, 2.4]);
            translate([wt * 0.28, -wt * 0.20, h]) we_slab([2.6, 3.0, 1.9]);
            translate([-wt * 0.12, 0, h + 7]) we_slab([wt * 0.3, wt * 0.2, 1.6]);
        }
        we_m_snow(we_SNOW(), s = 8)
            translate([0, 0, h]) we_boxc([wt - 1.4, wt - 1.4, 0.16]);
        we_m_metal([0.30, 0.31, 0.33], r = 0.5)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([sx * 1.6, sy * 1.6, h], [sx * 0.35, sy * 0.35, h + 24], 0.16, 4);
            for (z = [h + 3 : 3.5 : h + 22])
            {
                q = 1.6 - 1.25 * (z - h) / 24;
                translate([0, 0, z]) difference()
                {
                    we_boxc([2 * q + 0.25, 2 * q + 0.25, 0.18]);
                    we_boxc([2 * q - 0.25, 2 * q - 0.25, 0.4]);
                }
            }
            for (d = [[1, 0, 9, 0], [0, -1, 14, 70]])
                translate([d[0] * 1.6, d[1] * 1.6, h + d[2]]) rotate([0, 0, d[3]]) rotate([0, 80, 0])
                    cylinder(r1 = 1.3, r2 = 0.25, h = 0.5, $fn = 14);
        }
        we_m_emit(we_LAMP_RED(), e = 30.0)
            translate([0, 0, h + 25]) sphere(r = 1.2, $fn = 8);
    }
}

we_far_ice_horizon();

// 碎石场：一片低模棱角碎矿块（约 40% 顶上压一层积雪），pts = [[x, y, z, 尺寸, seed], ...]。参考片里堆场与
// 坑底满地黑白相间的碎石，是镜头倒飞拉高时"脚下飞速后退"的速度感来源。纯装饰、不生成碰撞体；
// 每次调用一个 Model，调用方把点表切成每段 ≤ 2400 块（≈ 45k 三角）
module nw_rubble_field(pts, cap = 0.55, collision = "none")
{
    gk_flatten()
    {
        we_m_frost([0.13, 0.14, 0.16], s = 2.0)
            for (p = pts)
                translate([p[0], p[1], p[2] + p[3] * 0.1])
                    rotate([we_rndr(p[4], -25, 25), we_rndr(p[4] + 1, -25, 25), we_rnd(p[4] + 2, 360)])
                        scale([p[3], p[3] * we_rndr(p[4] + 3, 0.55, 0.95), p[3] * we_rndr(p[4] + 4, 0.35, 0.7)])
                            cube(center = true);
        we_m_snow(we_SNOW(), s = 3.0)
            for (p = pts)
                if (we_rndf(p[4] + 5) < cap)
                    translate([p[0], p[1], p[2] + p[3] * 0.3]) rotate([0, 0, we_rnd(p[4] + 2, 360) + 20])
                        scale([p[3] * 0.7, p[3] * 0.5, p[3] * 0.2]) cube(center = true);
    }
}

// 车辙：贴地的压实灰雪带，paths 为已贴地的 3D 折线（纯装饰，不生成碰撞体，车轮仍压在地形上）
module nw_tracks(paths, w = 0.8, collision = "none")
{
    gk_flatten()
        we_m_snow([0.40, 0.44, 0.50], s = 2.0)
            for (P = paths)
                for (i = [0 : len(P) - 2])
                {
                    d = P[i + 1] - P[i];
                    L = norm(d);
                    translate((P[i] + P[i + 1]) / 2) rotate([0, -asin(d[2] / L), atan2(d[1], d[0])])
                        cube([L + 0.3, w, 0.14], center = true);
                }
}

// ============================================================================
// Layer 1a: 南侧矿卡堆场（Beat 1-2）
// ============================================================================

// 3 台 CN171-11 8x8 运载车沿 y = -292 车道向西（-X）以 8 m/s 驶过：镜头开场在车道北侧迎着头车，头车从右侧
// （南）擦过；镜头随即转向南贴着头车侧面跟拍，3.5 s 起朝着来路倒飞拉高（参考片的"后退拉高"运镜）
for (k = [0 : 2])
    ter_place(TERR, 34 + k * 30, -292) rotate([0, 0, 180])
        we_veh_transport(id = str("cn171_", 373 + k), slot = k, speed = 8.0);

// 北侧车道排队待装的矿用重卡（镜头倒飞时从画面下沿掠过）与南侧停车列
YARD_HAULERS = [[-95, -270, 1], [-70, -270, 2], [35, -269, 3], [62, -269, 4], [-58, -257, 9], [-18, -258, 10],
                [12, -256, 11], [40, -250, 12]];
for (p = YARD_HAULERS)
    ter_place(TERR, p[0], p[1]) rotate([0, 0, p[0] > 0 ? 180 : 0]) we_veh_ore_hauler(seed = p[2]);
for (p = [[-112, -316, 5], [-86, -316, 6], [86, -316, 7], [112, -316, 8]])
    ter_place(TERR, p[0], p[1]) rotate([0, 0, 180]) we_veh_ore_hauler(seed = p[2], loaded = false);

// 车道信号灯（绿 = 放行，红 = 待装）与南侧探照灯柱（兼作绞盘锚点）
for (p = [[16, -279, 1], [-40, -281, 1], [60, -281, 0], [-90, -303, 1], [100, -303, 0]])
    ter_place(TERR, p[0], p[1]) we_prop_signal(go = p[2] == 1);
for (mx = [-100, -60, -20, 20, 60, 100])
    ter_place(TERR, mx, -326) we_prop_light_mast();

// 斜拉索堆取料机：S1 的长臂朝东南横跨在镜头路线南侧上空，镜头倒飞拉高时（t≈4-7 s）它和白色拉管横在画面前景
ter_place(TERR, -30, -268) rotate([0, 0, -20]) we_prop_stacker(boom = 46, pitch = 18, h = 11);
ter_place(TERR, 88, -258) rotate([0, 0, 205]) we_prop_stacker(boom = 40, pitch = 14, h = 10);
ter_place(TERR, -80, -248) rotate([0, 0, -25]) we_prop_stacker(boom = 44, pitch = 16, h = 11);
YARD_STACKERS = [[62, -350, 150], [-58, -352, 28], [128, -296, 196], [-146, -338, -14], [8, -392, 95], [-100, -412, 60]];
for (p = YARD_STACKERS)
    ter_place(TERR, p[0], p[1]) rotate([0, 0, p[2]]) we_prop_stacker(boom = 44, pitch = 16, h = 11);

// 堆场矿卡环线：北道 y = -303 向西、南道 y = -315 向东，两端半径 6 m 掉头（3 台矿卡沿线行驶，漫游时给玩家让路）
YARD_LOOP_X = 64;
function nw_arc(c, r, a0, a1, n) = [for (i = [1 : n - 1]) let (a = a0 + (a1 - a0) * i / n) [c[0] + r * cos(a), c[1] + r * sin(a), 0]];
YARD_LOOP = concat([[YARD_LOOP_X, -303, 0], [-YARD_LOOP_X, -303, 0]], nw_arc([-YARD_LOOP_X, -309], 6, 90, 270, 8),
                   [[-YARD_LOOP_X, -315, 0], [YARD_LOOP_X, -315, 0]], nw_arc([YARD_LOOP_X, -309], 6, -90, 90, 8));
function nw_flat(pts) = [for (p = pts, c = p) c];
for (h = [[0, 21], [110, 22], [205, 23]])
    we_veh_ore_hauler(seed = h[1], anim_route = nw_flat(YARD_LOOP), anim_speed = 5.0, anim_phase = h[0], anim_ground = "terrain");
function nw_in_yard_loop(x, y) = abs(x) < 76 && abs(y + 309) < 12;
// 桅塔斜拉管贴地的一段（离地 7 m 以下）不能横穿环线
function nw_guys_clear(x, y, h, seed) = len([for (k = [0 : 1], s = [0, 5, 10])
    let (a = we_rnd(seed * 7 + k, 360) + k * 150, d = we_rndr(seed * 5 + k, 0.9, 1.5) * h, f = 1 - s / d)
    if (nw_in_yard_loop(x + f * d * cos(a), y + f * d * sin(a))) 1]) == 0;

// 桅塔林：堆场全域的格构桅塔 + 粗白斜拉管 + 塔顶之间下垂的细缆（避开车道、镜头路线、停车列与堆取料机）
function nw_near_stacker(x, y) = len([for (q = YARD_STACKERS) if (norm([q[0] - x, q[1] - y]) < 24) 1]) > 0;
YARD_PYLONS = [for (j = [1 : 5]) for (i = [0 : 8])
    let (x = -168 + i * 42 + we_rndr(i * 9 + j * 31, -9, 9), y = -232 - j * 44 + we_rndr(i * 13 + j * 7, -8, 8))
    if (!(abs(y + 292) < 14) && !(abs(x) < 24 && y > -300) && !(abs(y + 270) < 12 && x > -110 && x < 75)
        && !(abs(y + 316) < 10 && abs(x) > 70 && abs(x) < 125) && !nw_near_stacker(x, y)
        && !(abs(x) < 80 && abs(y + 309) < 16) && nw_guys_clear(x, y, 24 + we_rndr(i * 5 + j * 11, 0, 12), i * 9 + j))
        [x, y, 24 + we_rndr(i * 5 + j * 11, 0, 12), i * 9 + j, gk_terrain_height(TERR, x, y)]];
for (p = YARD_PYLONS)
    translate([p[0], p[1], p[4]]) nw_yard_pylon(h = p[2], seed = p[3]);
// 紧贴镜头路线两侧的两座高桅塔（拉索都朝外）：t≈5-8 s 镜头倒飞拉高时从画面两侧近距离掠过
ter_place(TERR, 30, -242) nw_yard_pylon(h = 34, seed = 61, away = 0);
ter_place(TERR, -36, -246) nw_yard_pylon(h = 32, seed = 62, away = 180);
we_m_steel([0.10, 0.11, 0.12], s = 1.0)
    for (a = YARD_PYLONS, b = YARD_PYLONS)
        if (a[3] < b[3] && norm([b[0] - a[0], b[1] - a[1]]) < 50)
        {
            ta = [a[0], a[1], a[4] + a[2] - 1];
            tb = [b[0], b[1], b[4] + b[2] - 1];
            mid = (ta + tb) / 2 - [0, 0, 4];
            we_link(ta, mid, 0.08, 4);
            we_link(mid, tb, 0.08, 4);
        }

// 覆雪矿堆（t≈8-9 s 镜头从大矿堆上方倒飞掠过）
for (p = [[-55, -236, 14, 8, 1], [-12, -226, 18, 12, 2], [55, -238, 15, 9, 3], [108, -250, 10, 6, 4], [-118, -252, 12, 7, 5]])
    ter_place(TERR, p[0], p[1]) we_prop_ore_heap(r = p[2], h = p[3], seed = p[4]);

// 堆取料机下的碎矿料场（参考 t≈7-9.5 s 画面中部一大片黑白碎石，栈桥从中穿过）、全场零星碎石与车辙。
// 避开车道、矿卡、桅塔、堆取料机底座、信号灯、栈桥与转运塔
YARD_KEEP = concat([[30, -242, 5], [-36, -246, 5], [-30, -268, 7], [88, -258, 7], [-80, -248, 7], [16, -279, 2],
                    [-40, -281, 2], [60, -281, 2], [20, -214, 10], [-125, -228, 4], [122, -222, 4]],
                   [for (q = YARD_STACKERS) [q[0], q[1], 7]], [for (mx = [-100 : 40 : 100]) [mx, -326, 2]],
                   [for (q = YARD_PYLONS) [q[0], q[1], 4.5]]);
function nw_yard_clear(x, y) =
    abs(y + 292) > 7.5 && !(x > 15.5 && x < 24.5 && y > -257 && y < -205) && !(abs(x) < 74 && abs(y + 309) < 9)
    && len([for (h = YARD_HAULERS) if (abs(x - h[0]) < 8.5 && abs(y - h[1]) < 4.5) 1]) == 0
    && len([for (h = [[-112, -316], [-86, -316], [86, -316], [112, -316]]) if (abs(x - h[0]) < 8.5 && abs(y - h[1]) < 4.5) 1]) == 0
    && len([for (q = YARD_KEEP) if (norm([x - q[0], y - q[1]]) < q[2]) 1]) == 0;
function nw_slice(v, i0, i1) = [for (i = [i0 : min(i1, len(v)) - 1]) v[i]];
YARD_BED = [for (k = [0 : 3599])
    let (u = sqrt((k + 0.5) / 3600), a = k * 137.508, e = 0.8 + 0.2 * sin(a * 3 + 40) * cos(a * 2 + 10),
         x = -5 + 105 * u * e * cos(a) + we_rndr(k * 3 + 1, -1.5, 1.5),
         y = -262 + 26 * u * e * sin(a) + we_rndr(k * 3 + 2, -1.5, 1.5))
    if (nw_yard_clear(x, y))
        [x, y, gk_terrain_height(TERR, x, y), 0.3 + 1.1 * pow(we_rndf(k * 5 + 7), 2), k * 11 + 3]];
nw_rubble_field(nw_slice(YARD_BED, 0, 1600));
nw_rubble_field(nw_slice(YARD_BED, 1600, 3600));
YARD_GRAVEL = [for (k = [0 : 899])
    let (x = we_rndr(k * 7 + 1, -175, 175), y = we_rndr(k * 7 + 2, -430, -205))
    if (nw_yard_clear(x, y))
        [x, y, gk_terrain_height(TERR, x, y), 0.25 + 0.7 * pow(we_rndf(k * 7 + 3), 2), k * 17 + 9]];
nw_rubble_field(YARD_GRAVEL, cap = 0.35);
function nw_track(y0, x0, x1, amp, ph) =
    [for (x = [x0 : 5 : x1]) let (y = y0 + amp * sin(x * 2.3 + ph)) [x, y, gk_terrain_height(TERR, x, y) + 0.04]];
nw_tracks([for (l = [[-292, -170, 170, 0.6, 0], [-281, -150, 150, 1.4, 40], [-303, -150, 150, 0.4, 90],
                     [-270, -120, 90, 1.0, 130], [-315, -150, 150, 0.5, 200]])
               for (o = [-1.7, 1.7]) nw_track(l[0] + o, l[1], l[2], l[3], l[4])]);

// 堆场塔吊
ter_place(TERR, -125, -228) we_prop_crane(h = 46, jib = 34, yaw = 22, swing = 28, swing_period = 46);
ter_place(TERR, 122, -222) we_prop_crane(h = 50, jib = 38, yaw = 160, swing = 22, swing_period = 38, swing_phase = 120);

// 地面栈桥 → 坑口转运塔 → 下坑栈桥（镜头 t≈8-10 s 沿它飞进矿坑）
// 矿料从转运塔顺着地面栈桥流向堆场（下坡），两条下坑栈桥从坑底向上送料
ter_place(TERR, 20, -252) we_bldg_belt_gallery(length = 42, pitch = 24, legs = 12, flow = -2.5);
ter_place(TERR, 20, -214) nw_transfer_tower(h = 22);
translate([20, -75, PIT_FLOOR]) rotate([0, 0, 180]) we_bldg_belt_gallery(length = 150, pitch = 26, legs = 40);
ter_place(TERR, -103, -187) nw_transfer_tower(h = 20);
translate([-55, -55, PIT_FLOOR]) rotate([0, 0, 160]) we_bldg_belt_gallery(length = 150, pitch = 26, legs = 40);

// 坑口南缘信号灯与探照灯
ter_place(TERR, -20, -207) we_prop_signal(go = false);
ter_place(TERR, 44, -207) we_prop_signal(go = true);
for (a = [200, 225, 290, 315, 340])
    ter_place(TERR, 214 * cos(a), 214 * sin(a)) we_prop_light_mast();

// ============================================================================
// Layer 1b: 露天矿坑（Beat 3）
// ============================================================================

we_mine_pit(r_floor = PIT_R0, r_rim = PIT_R1, depth = PIT_D, benches = PIT_N, face = 4.5, lift = PIT_LIFT, fn = 64);
// 坑壁之字形运输坡道：西南（镜头下坑时右侧坑壁）与正东（坑底回望时左侧坑壁）。方位角避开两条下坑栈桥
// （225-241°、275-285°）、北侧三条斜坡传送带（40-92°）与坑底装车环线
PIT_SB = [[182, 212], [-12, 14]];
for (sb = PIT_SB)
    we_pit_switchback(a0 = sb[0], a1 = sb[1], r_floor = PIT_R0, r_rim = PIT_R1, depth = PIT_D, benches = PIT_N, face = 4.5,
                      lift = PIT_LIFT);
function nw_angdiff(a, b) = ((a - b + 540) % 360) - 180;
// 坡道走廊（含两端掉头平台）里不放碎石和摆件
function nw_sb_clear(x, y) =
    let (r = norm([x, y]), a = atan2(y, x))
        len([for (sb = PIT_SB) let (m = 17 / max(r, 1) * 180 / PI)
                 if (r > PIT_R0 - 14 && r < PIT_R1 + 2 && nw_angdiff(a, sb[0]) > -m && nw_angdiff(a, sb[1]) < m) 1]) == 0;
// 坡道上的矿卡：西南两台、正东一台，沿上下行车道往返坑底与坑口（坑口与坑底各有灯泡形掉头）
for (h = [[0, 26], [805, 27]])
    we_veh_ore_hauler(seed = h[1], anim_route = nw_flat(we_sb_route(PIT_SB[0][0], PIT_SB[0][1], PIT_R0, PIT_R1, PIT_D, PIT_N, PIT_LIFT)),
                      anim_speed = 5.5, anim_phase = h[0]);
we_veh_ore_hauler(seed = 28, loaded = false,
                  anim_route = nw_flat(we_sb_route(PIT_SB[1][0], PIT_SB[1][1], PIT_R0, PIT_R1, PIT_D, PIT_N, PIT_LIFT)),
                  anim_speed = 5.5, anim_phase = 360);
// 台阶上散落的碎矿堆：打碎同心台阶过于规整的白色条纹（参考 t≈10-21 s 坑壁是粗糙的覆雪碎石坡）
PIT_RUBBLE = [for (k = [0 : 189])
    let (a = k * 137.508 + we_rndr(k * 3 + 1, -5, 5), b = 1 + k % PIT_N,
         r = PIT_R0 + (b - 1) * (PIT_R1 - PIT_R0) / PIT_N + 4.5 + we_rndr(k * 3 + 2, 0.15, 0.85) * ((PIT_R1 - PIT_R0) / PIT_N - 4.5))
        [r * cos(a), r * sin(a), pit_top(r + 0.01), we_rndr(k * 5 + 1, 2.5, 6.5), we_rndr(k * 5 + 2, 1.2, 3.6)]];
for (p = PIT_RUBBLE) if (nw_sb_clear(p[0], p[1]))
    translate([p[0], p[1], p[2] - 0.3]) we_prop_ore_heap(r = p[3], h = p[4], seed = 60 + round(p[3] * 7));
// 坑底与台阶满地的碎石（参考 t≈12-18 s 镜头贴着坑底倒飞，脚下是连成片的覆雪碎石）：坑底全铺，台阶只铺镜头
// 看得到的南侧（下坑时回望）与北侧（爬坡时脚下），避开穹顶、坑底矿卡与三条斜坡传送带的落脚
PIT_FLOOR_ROCKS = [for (k = [0 : 3399])
    let (u = sqrt((k + 0.5) / 3400), a = k * 137.508,
         x = 77 * u * cos(a) + we_rndr(k * 3 + 1, -1.2, 1.2), y = 77 * u * sin(a) + we_rndr(k * 3 + 2, -1.2, 1.2))
    if (norm([x - 8, y + 68]) > 12.5
        && len([for (h = [[70, 26], [-30, -72], [-24, 40], [44, -66]]) if (norm([x - h[0], y - h[1]]) < 8) 1]) == 0
        && abs(norm([(x - 48) / 15, (y + 40) / 11]) - 1) > 0.32 && nw_sb_clear(x, y)
        && !(y > 42 && (abs(x + 6) < 4.5 || abs(x - 32) < 4.5 || abs(x - 58) < 4.5)))
        [x, y, PIT_FLOOR, 0.35 + 1.4 * pow(we_rndf(k * 5 + 3), 2), k * 13 + 7]];
nw_rubble_field(nw_slice(PIT_FLOOR_ROCKS, 0, 1700));
nw_rubble_field(nw_slice(PIT_FLOOR_ROCKS, 1700, 3400));
PIT_BENCH_ROCKS = [for (k = [0 : 2299])
    let (b = 1 + k % PIT_N, w = (PIT_R1 - PIT_R0) / PIT_N,
         a = we_rndf(k * 7 + 1) < 0.68 ? we_rndr(k * 7 + 2, 200, 340) : we_rndr(k * 7 + 2, 50, 130),
         r = PIT_R0 + (b - 1) * w + 5.2 + we_rndf(k * 7 + 3) * (w - 5.6), x = r * cos(a), y = r * sin(a))
    if (!(y > 40 && (abs(x + 6) < 5 || abs(x - 32) < 5 || abs(x - 58) < 5)) && nw_sb_clear(x, y))
        [x, y, pit_top(r) + 0.35, 0.4 + 1.6 * pow(we_rndf(k * 7 + 4), 2), k * 19 + 11]];
nw_rubble_field(PIT_BENCH_ROCKS);

// 斗轮机 A：坑底主机，履带拱门沿 +Y（镜头 t≈14-16 s 贴地倒退穿过），长臂高扬朝西
translate([22, 8, PIT_FLOOR]) rotate([0, 0, 90])
    we_mega_bwe(scale_k = 1.6, boom_pitch = 20, slew = 90, wheel_spin = -10, slew_swing = 5, slew_period = 50);
// 斗轮机 B：坑底西南，长臂朝南伸向南坑壁。镜头沿它东侧倒退下坑，t≈12 s 斗轮正对镜头，
// 之后长臂从画面右缘斜向左上的斗轮（参考 11.5-13.5 s）
// 斗轮转动；上部不摆（斗轮正对镜头的构图要稳）
translate([-28, -40, PIT_FLOOR]) we_mega_bwe(scale_k = 1.3, boom_pitch = 10, slew = -75, wheel_spin = -9);

// 坑底穹顶生活舱（镜头下坑落到坑底时从它东侧掠过）
translate([8, -68, PIT_FLOOR]) we_bldg_dome_habitat(r = 11);

// 坑底与台阶上的矿卡、碎矿堆
for (p = [[-30, -72, 100, 10], [-24, 40, -10, 11], [44, -66, 160, 15]])
    translate([p[0], p[1], PIT_FLOOR]) rotate([0, 0, p[2]]) we_veh_ore_hauler(seed = p[3]);
for (p = [[-99, -99, -45, 12], [106.8, 68, 122.5, 13], [117.9, -117.9, 45, 14]])
    translate([p[0], p[1], pit_top(norm([p[0], p[1]]))]) rotate([0, 0, p[2]]) we_veh_ore_hauler(seed = p[3]);
// 坑底装车环线：两台矿卡绕着东南的碎矿堆（52, -40）转圈装车，避开斗轮机 A 的履带与镜头穿越走廊
PIT_LOOP = [for (i = [0 : 23]) let (a = -i * 15) [48 + 15 * cos(a), -40 + 11 * sin(a), PIT_FLOOR]];
for (h = [[0, 24], [41, 25]])
    we_veh_ore_hauler(seed = h[1], anim_route = nw_flat(PIT_LOOP), anim_speed = 4.0, anim_phase = h[0]);
for (p = [[58, -6, 9, 6, 7], [-62, -16, 8, 5, 8], [52, -40, 7, 5, 16], [-56, 40, 8, 6, 17]])
    translate([p[0], p[1], PIT_FLOOR]) we_prop_ore_heap(r = p[2], h = p[3], seed = p[4]);
// 台阶与坑底的移动照明塔（灯头朝坑心）与潜孔钻机（钻架朝台阶外缘）：[台阶号（0 = 坑底）, 方位角]
function nw_bench_r(b, from_face) = b == 0 ? PIT_R0 - from_face : PIT_R0 + b * (PIT_R1 - PIT_R0) / PIT_N - from_face;
PIT_LIGHT_TOWERS = [for (q = [[0, 160], [0, 120], [2, 120], [3, 250], [4, 160], [4, 335], [5, 25], [5, 300], [6, 135],
                              [7, 262], [8, 172]])
    let (r = nw_bench_r(q[0], 2.8)) [r * cos(q[1]), r * sin(q[1]), pit_top(r) + 0.35, q[1] + 180]];
for (p = PIT_LIGHT_TOWERS)
    translate([p[0], p[1], p[2]]) rotate([0, 0, p[3]]) we_prop_light_tower(h = 9);
PIT_DRILLS = [for (q = [[3, 150, 6], [6, 292, 10], [2, 325, 4], [5, 168, 12]])
    let (r = nw_bench_r(q[0], (PIT_R1 - PIT_R0) / PIT_N - 4.5 - 2.6)) [r * cos(q[1]), r * sin(q[1]), pit_top(r) + 0.35, q[1] + 180, q[2]]];
for (p = PIT_DRILLS)
    translate([p[0], p[1], p[2]]) rotate([0, 0, p[3]]) we_veh_drill_rig(tilt = p[4]);

// 三条红光导引斜坡传送带：坑底 → 北坑口头部厂房（镜头 t≈18-19 s 越过坑口时从它们上方掠过）
for (x = [-6, 32, 58])
    translate([x, 48, PIT_FLOOR]) we_bldg_conveyor(length = 190, slope = 24);
ter_place(TERR, 26, 230) nw_headhouse(w = 96);

// ============================================================================
// Layer 1c: 北侧工业区（Beat 4 前半）
// ============================================================================

// 架空平段传送带北上直通选矿主厂房（离地 22 m，西线运输路从下方穿过）
for (x = [-6, 32, 58])
    translate([x, 238, 22]) we_bldg_conveyor(length = 170, slope = 0, pier = 36);
ter_place(TERR, 32, 430) nw_process_hall();

for (p = [[-120, 262, 1], [-70, 292, 2], [-150, 395, 3], [-160, 440, 4], [120, 265, 6], [140, 410, 7], [96, 300, 8]])
    ter_place(TERR, p[0], p[1]) we_bldg_plant(seed = p[2]);
ter_place(TERR, -160, 320) nw_pipe_rack(length = 140);
ter_place(TERR, 80, 322) nw_pipe_rack(length = 96);
// 沿北坑口的东西向地面管线（t≈19.5-20.5 s 镜头越过头部厂房后，它们横在画面下部、矿坑在其后）
ter_place(TERR, -24, 238) rotate([0, 0, 90]) nw_pipe_run(length = 126, n = 6, seed = 6);
ter_place(TERR, -24, 226) rotate([0, 0, 90]) nw_pipe_run(length = 110, n = 4, big = true, seed = 7);
// 坑口北侧横跨镜头路线的东西向管廊（t≈19.5-20 s 从画面下沿横穿）
ter_place(TERR, -40, 276) nw_pipe_rack(length = 190);
// 南北向管线走廊：从工业区一直铺到发动机基座城
for (p = [[-40, 292, 340, 7, false, 1], [-58, 314, 316, 5, true, 2], [-80, 320, 308, 8, false, 3],
          [-104, 340, 290, 6, false, 4], [112, 330, 250, 6, false, 5]])
    ter_place(TERR, p[0], p[1]) nw_pipe_run(length = p[2], n = p[3], big = p[4], seed = p[5]);
for (p = [[-142, 486, 9], [-12, 520, 10], [-144, 590, 11], [8, 600, 12], [70, 520, 13]])
    ter_place(TERR, p[0], p[1]) we_bldg_plant(seed = p[2]);

// 工业带加密（参考 t≈19-24 s 镜头倒飞拉高时脚下连成片的厂区）：在现有厂房、管廊、传送带走廊、西线、仓库、
// 中继坪与铁路专用线之外，按 27 × 28 m 街区网格排车间、储罐组、冷却塔、变电站、工房与集装箱堆
IND_PLANTS = [[-120, 262], [-70, 292], [-150, 395], [-160, 440], [120, 265], [140, 410], [96, 300],
              [-142, 486], [-12, 520], [-144, 590], [8, 600], [70, 520]];
IND_RECTS = concat(
    [[-24, 212, 76, 456],                                                // 头部厂房 + 架空传送带 + 选矿主厂房
     [-42, 272, 152, 280], [-162, 316, -18, 324], [78, 318, 178, 326],   // 东西向管廊
     [-152, 220, -22, 244],                                              // 坑口北侧地面管线
     [-47, 290, -33, 634], [-63, 312, -53, 632], [-87, 318, -73, 630], [-110, 338, -98, 632], [106, 328, 118, 582],
     [-240, 339, -184, 373], [176, 312, 224, 360], [205, 308, 225, 330], // 仓库、中继坪、加油岛
     [60, 372, 204, 388]],                                               // 铁路专用线与站台
    [for (p = IND_PLANTS) [p[0] - 24, p[1] - 21, p[0] + 52, p[1] + 17]]);
function nw_rect_clear(x, y, m) = len([for (q = IND_RECTS) if (x > q[0] - m && x < q[2] + m && y > q[1] - m && y < q[3] + m) 1]) == 0;
IND_BLOCKS = [for (j = [0 : 14]) for (i = [0 : 16])
    let (k = j * 17 + i, x = -236 + i * 27 + we_rndr(k * 5 + 1, -3, 3), y = 206 + j * 28 + we_rndr(k * 5 + 2, -3, 3))
    if (norm([x, y]) > 226 && nw_rect_clear(x, y, 11)
        && min([for (r = [WEST_ROAD_N, EAST_ROAD, WAREHOUSE_SPUR]) nw_droad([x, y], r)]) > 19)
        [x, y, we_rnd(k * 5 + 3, 100), we_rnd(k * 5 + 4, 4) * 90 + we_rndr(k * 5 + 5, -4, 4), k]];
for (b = IND_BLOCKS)
    ter_place(TERR, b[0], b[1]) rotate([0, 0, b[3]])
    {
        if (b[2] < 26) we_bldg_shed(seed = b[4]);
        else if (b[2] < 46) we_bldg_tank_cluster(seed = b[4]);
        else if (b[2] < 54) we_bldg_cooling_tower(h = 20 + we_rnd(b[4], 7), r = 8.5 + we_rnd(b[4] * 3, 3) * 0.5);
        else if (b[2] < 64) we_bldg_substation(seed = b[4]);
        else if (b[2] < 88) we_bldg_workshop(seed = b[4]);
        else if (b[2] < 96)
            for (c = [0 : 2 + we_rnd(b[4], 3)])
                translate([(c % 2) * 7.0 - 3.5, floor(c / 2) * 3.2 - 3.2, 0]) we_prop_container(seed = b[4] * 7 + c, stack = 1 + we_rnd(b[4] + c, 2));
    }
// 西线穿过厂区的一段两侧围墙（留出厂门缺口；架空传送带从墙头 22 m 上方跨过）
for (sd = [-13, 13], x0 = [-16 : 40 : 100])
    ter_place(TERR, x0, 351.5 + sd - x0 * 0.0154) rotate([0, 0, -0.88]) we_prop_wall(length = 33);
// 选矿主厂房东侧的铁路专用线：装车站台 + 一列漏斗矿车
ter_place(TERR, 62, 378) we_rail_siding(length = 140, wagons = 4);

// 东线：高压电塔、补给油罐车、冻岩（绞盘锚点）。E2 电塔 (292, -40) 随合同 east_power 变化，见 Layer 1e
for (p = [[290, -150], [290, 70], [282, 180]])
    ter_place(TERR, p[0], p[1]) we_prop_pylon();
ter_place(TERR, 289, 10) rotate([0, 0, 95]) we_veh_fuel_tanker();
ter_place(TERR, 250, -30) we_prop_boulder(seed = 14);
ter_place(TERR, 246, 120) we_prop_boulder(seed = 17);
ter_place(TERR, 236, 236) we_prop_boulder(seed = 21);


// 终点：3 号火石中继交付坪
ter_place(TERR, 200, 336) we_bldg_relay_pad();

// ============================================================================
// Layer 1e: 货运任务地图（火石保障区 N-017）
//
// 地点、货物道具和随合同变化的结构。全部在长镜头路线（x ≈ 0..30）之外；1 号装车站在开场暴雪里只剩剪影。
// 契约（游戏按名字与参数绑定，见 docs/projects/nextwandering/nextwandering-haul-design.md）：
//   nw_site(id, kind, r)          判定圈 = 地面发光圈桩；局部 +X 是车库回收时的车头朝向
//   nw_cargo(type, home, idx)     货物道具，局部原点在底面中心、+X 沿车长；游戏把它搬上车 / 摆到交付点
//   nw_state(contract, when)      when = "pending" | "done"：合同完成前 / 后才存在的结构（含碰撞）
//   deck = true                   结构表面按压实路面算（新钢桥）
// ============================================================================

module nw_state(contract = "", when = "done")
{
    children();
}

module nw_site(id = "site", kind = "load", r = 18, collision = "none")
{
    c = kind == "deliver" ? we_LAMP_WARM()
      : kind == "garage" ? [0.35, 1.00, 0.55]
      : kind == "fuel" ? [1.00, 0.80, 0.22]
      : we_FLINT_GLW();
    n = max(10, round(r * 0.7));
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 1.6)
        {
            for (k = [0 : n - 1])
                rotate([0, 0, k * 360 / n]) translate([r, 0, 0]) cylinder(r = 0.14, h = 0.85, $fn = 6);
            translate([r + 2.2, 0, 0]) cylinder(r = 0.16, h = 4.6, $fn = 6);
        }
        we_m_emit(c, e = 14.0)
        {
            for (k = [0 : n - 1])
                rotate([0, 0, k * 360 / n]) translate([r, 0, 0.85]) cylinder(r = 0.2, h = 0.2, $fn = 6);
            translate([r + 2.2, 0, 4.9]) we_boxc([0.36, 2.2, 0.7]);
        }
    }
}

// ---- 货物道具（collision = "none"：装上车后跟着车走，不能和车身互撞） ----
module nw_cargo(type = "girder", home = "warehouse", idx = 0, collision = "none")
{
    gk_flatten()
    {
        if (type == "girder")
        {
            // 钢桁梁段（2 货位）：上下弦杆 + 斜腹杆的华伦桁架
            we_m_paint([0.46, 0.30, 0.07])
            {
                for (sy = [-1.0, 1.0], z = [0.12, 1.42])
                    translate([0, sy, z]) we_boxc([2.6, 0.22, 0.24]);
                for (sy = [-1.0, 1.0], k = [0 : 3])
                    translate([-1.3 + k * 0.866 + 0.433, sy, 0.77]) rotate([0, k % 2 == 0 ? 56 : -56, 0]) we_boxc([0.16, 0.16, 1.55]);
                for (x = [-1.2, 0, 1.2], z = [0.12, 1.42])
                    translate([x, 0, z]) we_boxc([0.16, 2.0, 0.16]);
            }
            we_m_snow(we_SNOW(), s = 1.0)
                for (sy = [-1.0, 1.0]) translate([0, sy, 1.57]) we_boxc([2.5, 0.26, 0.06]);
        }
        else if (type == "pipe")
        {
            // 保温管段（2 货位）：三根保温大管，两端橙色管箍
            we_m_frost([0.58, 0.60, 0.62], s = 1.4)
            {
                for (p = [[-0.46, 0.44], [0.46, 0.44], [0, 1.22]])
                    translate([0, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 2.6, center = true, $fn = 12);
            }
            we_m_paint(we_TANKER())
            {
                for (x = [-1.12, 1.12], p = [[-0.46, 0.44], [0.46, 0.44], [0, 1.22]])
                    translate([x, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.45, h = 0.14, center = true, $fn = 12);
            }
            we_m_steel(we_STEELD(), s = 1.2)
                for (x = [-0.9, 0.9]) translate([x, 0, 0.06]) we_boxc([0.24, 1.9, 0.12]);
        }
        else if (type == "cable")
        {
            // 高压电缆盘（1 货位）：轴线沿车宽
            translate([0, 0, 0.9])
            {
                we_m_steel(we_STEEL(), s = 1.2)
                    for (sy = [-0.58, 0.58]) translate([0, sy, 0]) rotate([90, 0, 0]) cylinder(r = 0.88, h = 0.1, center = true, $fn = 16);
                we_m_rubber()
                    rotate([90, 0, 0]) cylinder(r = 0.7, h = 1.08, center = true, $fn = 16);
                we_m_paint(we_HAZARD())
                    rotate([90, 0, 0]) cylinder(r = 0.2, h = 1.34, center = true, $fn = 8);
            }
            we_m_steel(we_STEELD(), s = 1.2)
                for (x = [-0.42, 0.42]) translate([x, 0, 0.08]) we_boxc([0.2, 1.5, 0.16]);
        }
        else if (type == "insulator")
        {
            // 绝缘子组（1 货位）：木箱 + 竖放的瓷绝缘子串
            gk_material([0.36, 0.26, 0.16], roughness = 0.85)
                translate([0, 0, 0.42]) we_boxc([1.2, 1.9, 0.84]);
            gk_material([0.62, 0.74, 0.76], roughness = 0.2, metalness = 0.0)
            {
                for (sy = [-0.55, 0, 0.55], sx = [-0.3, 0.3], d = [0 : 5])
                    translate([sx, sy, 0.86 + d * 0.13]) cylinder(r = 0.2, h = 0.07, $fn = 10);
            }
            we_m_steel(we_STEEL(), s = 1.0)
                for (sy = [-0.55, 0, 0.55], sx = [-0.3, 0.3]) translate([sx, sy, 0.84]) cylinder(r = 0.05, h = 0.8, $fn = 6);
        }
        else if (type == "cell")
        {
            // 聚变电池组（1 货位）：深色电池箱 + 冰蓝灯带
            we_m_steel(we_STEELD(), s = 1.4)
                translate([0, 0, 0.72]) we_boxc([1.15, 1.8, 1.44]);
            we_m_emit(we_FLINT_GLW(), e = 18.0)
            {
                for (z = [0.45, 1.05])
                {
                    translate([0, -0.91, z]) we_boxc([0.95, 0.04, 0.08]);
                    translate([0, 0.91, z]) we_boxc([0.95, 0.04, 0.08]);
                }
            }
            we_m_paint(we_HAZARD())
                for (sy = [-0.5, 0.5]) translate([0, sy, 1.5]) cylinder(r = 0.12, h = 0.16, $fn = 8);
        }
        else if (type == "supply")
        {
            // 防寒给养（1 货位）：橙色篷布箱 2 x 2 堆
            we_m_paint(we_TANKER())
                for (sy = [-0.48, 0.48], z = [0, 0.66]) translate([0, sy, z + 0.32]) we_boxc([1.1, 0.88, 0.62]);
            we_m_paint([0.12, 0.13, 0.14])
                for (sy = [-0.48, 0.48]) translate([0, sy, 0.66]) we_boxc([1.14, 0.92, 0.05]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 1.3]) we_boxc([1.05, 1.8, 0.06]);
        }
        else if (type == "flint_core")
        {
            // 火石点火芯（1 货位，易碎）：防震框里竖放的发光罐
            we_m_steel(we_STEELD(), s = 1.2)
            {
                for (sx = [-0.5, 0.5], sy = [-0.5, 0.5]) translate([sx, sy, 0]) we_slab([0.1, 0.1, 1.9]);
                for (z = [0.1, 0.95, 1.85]) translate([0, 0, z]) difference()
                {
                    we_boxc([1.1, 1.1, 0.08]);
                    we_boxc([0.9, 0.9, 0.2]);
                }
            }
            we_m_steel(we_STEEL(), s = 1.0)
            {
                translate([0, 0, 0.12]) cylinder(r = 0.42, h = 0.22, $fn = 12);
                translate([0, 0, 1.56]) cylinder(r = 0.42, h = 0.22, $fn = 12);
            }
            we_m_emit(we_FLINT_GLW(), e = 26.0)
                translate([0, 0, 0.34]) cylinder(r = 0.34, h = 1.22, $fn = 12);
        }
    }
}

// ---- 共用小件 ----
module nw_winch_post(winch = true)
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 2.0)
            we_slab([1.3, 1.3, 2.2]);
        we_m_paint(we_HAZARD())
            translate([0, 0, 1.6]) we_boxc([1.36, 1.36, 0.32]);
        we_m_steel(we_STEEL(), s = 1.0)
            translate([0, 0, 2.2]) cylinder(r = 0.26, h = 0.5, $fn = 8);
    }
}

// 橙色雪地路标杆（深雪里的无路段）
module nw_marker_poles(pts, collision = "none")
{
    gk_flatten()
    {
        we_m_paint(we_TANKER())
            for (p = pts) translate([p[0], p[1], p[2]]) cylinder(r = 0.07, h = 2.6, $fn = 5);
        we_m_emit(we_LAMP_WARM(), e = 12.0)
            for (p = pts) translate([p[0], p[1], p[2] + 2.6]) cylinder(r = 0.1, h = 0.14, $fn = 5);
    }
}

// 加油岛：两台加油机 + 卧式油罐
module nw_fuel_station()
{
    gk_flatten()
    {
        we_m_frost(we_CONCD(), s = 2.0)
            we_slab([8.5, 3.2, 0.3]);
        we_m_paint(we_TANKER())
        {
            for (sx = [-2.4, 2.4]) translate([sx, 0, 0.3]) we_slab([0.9, 0.7, 1.9]);
            translate([0, 4.6, 1.4]) rotate([0, 90, 0]) cylinder(r = 1.15, h = 8, center = true, $fn = 14);
        }
        we_m_steel(we_STEELD(), s = 1.6)
            for (sx = [-3, 0, 3]) translate([sx, 4.6, 0]) we_slab([0.4, 2.0, 0.5]);
        we_m_emit(we_LAMP_WARM(), e = 18.0)
            for (sx = [-2.4, 2.4]) translate([sx, -0.36, 1.75]) we_boxc([0.6, 0.06, 0.4]);
    }
}

// ---- G1 3 号升降井地表站（车库）：井架、车棚、供暖站、仓储；局部 +Y = 北（支路从北侧进场） ----
module nw_garage()
{
    gk_flatten()
    {
        // 升降井井架：四腿桁架塔 + 天轮
        we_m_steel(we_STEELD(), s = 2.6)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                translate([-22 + sx * 4.2, -12 + sy * 4.2, 15]) rotate([sy * 7, sx * -7, 0]) we_boxc([0.6, 0.6, 30.5]);
            for (z = [8, 16, 24])
            {
                rz = 4.2 - (z - 15) * tan(7);
                translate([-22, -12, z]) difference()
                {
                    we_boxc([rz * 2 + 0.5, rz * 2 + 0.5, 0.36]);
                    we_boxc([rz * 2 - 0.5, rz * 2 - 0.5, 1]);
                }
            }
            translate([-22, -12, 30]) we_boxc([5.4, 5.4, 0.6]);
        }
        we_m_paint(we_HAZARD())
            for (sy = [-1.3, 1.3]) translate([-22, -12 + sy, 32.4]) rotate([90, 0, 0]) cylinder(r = 2.2, h = 0.3, center = true, $fn = 16);
        we_m_emit(we_LAMP_RED(), e = 20.0)
            translate([-22, -12, 35]) sphere(r = 0.4, $fn = 8);
        // 井口房
        we_m_frost(we_CONC(), s = 3.2)
            translate([-22, -12, 0]) we_slab([12, 12, 7.5]);
        we_m_emit(we_LAMP_WARM(), e = 10.0)
            translate([-22, -5.95, 4.6]) we_boxc([6, 0.1, 1.2]);

        // 车棚：三面墙 + 屋顶，朝北敞口，净高 8 m
        we_m_steel(we_STEEL(), s = 3.0)
        {
            translate([20, -21.5, 0]) we_slab([28, 0.8, 10]);
            for (sx = [-1, 1]) translate([20 + sx * 13.6, -14, 0]) we_slab([0.8, 15.8, 10]);
            translate([20, -14, 10]) we_boxc([29.5, 16.6, 0.6]);
        }
        we_m_snow(we_SNOW(), s = 3.0)
            translate([20, -14, 10.4]) we_boxc([29, 16, 0.3]);
        we_m_emit(we_LAMP_COLD(), e = 16.0)
            for (sx = [-8, 0, 8]) translate([20 + sx, -10, 9.5]) we_boxc([2.4, 0.4, 0.2]);
        we_m_paint(we_HAZARD())
            for (sx = [-1, 1]) translate([20 + sx * 13.6, -6.0, 0]) we_slab([0.9, 0.9, 2.4]);

        // 供暖站：锅炉房 + 烟囱（合同 shaft_heat 完成后冒汽亮灯，见 nw_garage_heat）
        we_m_frost(we_CONCD(), s = 3.0)
        {
            translate([-26, 12, 0]) we_slab([10, 8, 6]);
            translate([-29, 14, 0]) cylinder(r = 1.1, h = 17, $fn = 10);
        }
        we_m_steel(we_STEEL(), s = 1.6)
            translate([-21, 12, 3]) rotate([0, 90, 0]) cylinder(r = 0.6, h = 8, $fn = 8);

        // 仓储区：货架与码放的箱子（装饰），聚变电池与给养货物放在这里
        we_m_steel(we_STEELD(), s = 2.0)
            for (sx = [-1, 1], sy = [-1, 1]) translate([26 + sx * 6, 12 + sy * 2.2, 0]) we_slab([0.3, 0.3, 5]);
        we_m_steel(we_STEELD(), s = 2.0)
            for (z = [1.6, 3.3]) translate([26, 12, z]) we_boxc([12.4, 4.8, 0.16]);
        we_m_paint(we_TANKER())
            for (k = [0 : 4]) translate([21.5 + k * 2.2, 12, 1.7]) we_slab([1.6, 3.6, 1.2]);
    }
    for (p = [[-34, -22], [36, 2], [-34, 20]])
        translate([p[0], p[1], 0]) we_prop_light_mast();
    translate([-6, 16, 0]) nw_fuel_station();
}

module nw_garage_heat()
{
    gk_flatten()
    {
        // 烟囱顶的蒸汽团与锅炉房暖窗
        we_m_snow([0.80, 0.83, 0.86], s = 2.0)
        {
            for (k = [0 : 4])
                translate([-29 + k * 0.6, 14 + k * 0.9, 18.5 + k * 2.6]) sphere(r = 1.6 + k * 0.55, $fn = 10);
        }
        we_m_emit(we_LAMP_WARM(), e = 20.0)
        {
            for (sx = [-3, 0, 3]) translate([-26 + sx, 7.95, 3.6]) we_boxc([1.6, 0.1, 1.2]);
            translate([-29, 14, 17.2]) cylinder(r = 1.25, h = 0.4, $fn = 10);
        }
    }
}

// ---- L1 南堆场 1 号装车站：跨车道的料仓 + 上料皮带 + 矿堆；车道沿 X ----
module nw_flint_loader()
{
    gk_flatten()
    {
        we_m_steel(we_STEELD(), s = 2.6)
        {
            for (sx = [-5.5, 5.5], sy = [-6.2, 6.2]) translate([sx, sy, 0]) we_slab([0.9, 0.9, 7.2]);
            for (sy = [-6.2, 6.2]) translate([0, sy, 7.2]) we_boxc([12, 0.7, 0.7]);
            for (sx = [-5.5, 5.5]) translate([sx, 0, 7.2]) we_boxc([0.7, 13, 0.7]);
        }
        // 料仓与下料溜槽（溜槽口离地 5.3 m，车高 4.1 m）
        we_m_armor(we_ARMOR(), s = 2.4)
        {
            translate([0, 0, 7.6]) we_slab([10, 9, 6.5]);
            translate([0, 0, 5.3]) cylinder(r1 = 1.0, r2 = 3.2, h = 2.4, $fn = 4);
        }
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0, 14.15]) we_boxc([10.2, 9.2, 0.25]);
        we_m_emit(we_FLINT_GLW(), e = 18.0)
            for (sy = [-4.55, 4.55]) translate([0, sy, 10.8]) we_boxc([7, 0.1, 0.5]);
        we_m_emit(we_LAMP_COLD(), e = 24.0)
            for (sx = [-4, 4]) translate([sx, 0, 7.3]) we_boxc([1.6, 0.5, 0.2]);
        // 上料皮带：从南侧矿堆斜升到料仓顶
        we_m_steel(we_STEEL(), s = 2.0)
            translate([0, -20, 6]) rotate([28, 0, 0]) we_boxc([2.2, 30, 0.6]);
        we_m_steel(we_STEELD(), s = 2.0)
            for (k = [0 : 2]) translate([0, -30 + k * 7, 0]) we_slab([0.5, 0.5, 1.2 + k * 3.7]);
    }
    translate([-6, -34, 0]) we_prop_ore_heap(r = 11, h = 7, seed = 31);
    translate([12, -30, 0]) we_prop_ore_heap(r = 8, h = 5, seed = 32);
}

// ---- L2 工业区综合仓库：后排库房 + 前排露天货场 + 门式吊；局部 +Y = 北 ----
module nw_warehouse()
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 3.6)
        {
            translate([-4, 10, 0]) we_slab([34, 14, 11]);
        }
        we_m_steel(we_STEEL(), s = 3.0)
            translate([-4, 10, 11]) we_boxc([35, 15, 0.6]);
        we_m_snow(we_SNOW(), s = 3.0)
            translate([-4, 10, 11.4]) we_boxc([34.5, 14.5, 0.3]);
        we_m_steel(we_STEELD(), s = 2.0)
            for (sx = [-14, -2, 10]) translate([sx, 2.95, 0]) we_slab([7, 0.2, 6.5]);
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            for (sx = [-14, -2, 10]) translate([sx, 2.8, 7.0]) we_boxc([5, 0.2, 0.3]);
        // 门式吊：跨前排货场
        we_m_paint(we_HAZARD())
        {
            for (sx = [-26, 18]) translate([sx, -9, 0]) we_slab([0.8, 0.8, 12]);
            translate([-4, -9, 12]) we_boxc([45, 1.2, 1.2]);
            translate([-12, -9, 10.2]) we_boxc([2.2, 2.0, 1.6]);
        }
        we_m_steel(we_STEELD(), s = 1.0)
            translate([-12, -9, 5.6]) cylinder(r = 0.05, h = 4, $fn = 4);
        // 码放的存货（装饰）：钢梁、管段、木箱
        we_m_paint([0.46, 0.30, 0.07])
            for (k = [0 : 2]) translate([20, -2 + k * 0.9, 0.45 + k * 0.9]) we_boxc([7, 0.5, 0.8]);
        we_m_frost([0.58, 0.60, 0.62], s = 1.4)
            for (k = [0 : 3]) translate([21, 4 + (k % 2) * 0.9, 0.45 + floor(k / 2) * 0.8]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 6, center = true, $fn = 10);
        gk_material([0.36, 0.26, 0.16], roughness = 0.85)
            for (k = [0 : 3]) translate([-24 + (k % 2) * 1.6, 2 + floor(k / 2) * 1.6, 0.7]) we_boxc([1.4, 1.4, 1.4]);
    }
    for (p = [[-28, -15], [24, -15]])
        translate([p[0], p[1], 0]) we_prop_light_mast();
}

// ---- 西脊观测站：小屋 + 雷达桅杆（合同 ridge_station 完成后亮灯并开放加油，见 nw_ridge_lit） ----
module nw_ridge_station()
{
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 2.6)
            translate([-6, 5, 0]) we_slab([9, 6.5, 4.2]);
        we_m_steel(we_STEEL(), s = 2.0)
            translate([-6, 5, 4.2]) we_boxc([9.6, 7, 0.4]);
        we_m_glass()
            translate([-6, 1.7, 2.6]) we_boxc([6.5, 0.1, 1.1]);
        we_m_steel(we_STEELD(), s = 2.0)
        {
            translate([4, 6, 0]) cylinder(r1 = 0.6, r2 = 0.3, h = 16, $fn = 8);
            translate([4, 6, 16]) rotate([0, 35, 0]) cylinder(r1 = 0.2, r2 = 2.4, h = 1.0, $fn = 14);
        }
    }
}

module nw_ridge_lit()
{
    gk_flatten()
    {
        we_m_emit(we_LAMP_WARM(), e = 22.0)
            translate([-6, 1.62, 2.6]) we_boxc([6.3, 0.05, 1.0]);
        we_m_emit(we_LAMP_RED(), e = 28.0)
            translate([4, 6, 17.4]) sphere(r = 0.45, $fn = 8);
        we_m_emit(we_FLINT_GLW(), e = 18.0)
            for (sx = [-1, 1], sy = [-1, 1]) translate([sx * 11, sy * 9, 0]) cylinder(r = 0.25, h = 1.6, $fn = 6);
    }
}

// ---- 西线断桥：塌落的旧冰桥（南半跨斜插沟底，北半跨斜靠北岸）与新建钢桁梁桥；局部 +X = 北 ----
module nw_bridge_wreck(length = 64)
{
    gk_flatten()
    {
        // 南半跨：铰在南岸，北端塌进沟里（可以顺着滑下沟底）
        we_m_ice(we_ICE(), s = 4.0)
        {
            translate([-length * 0.5, 0, 0]) rotate([0, 13, 0]) translate([14.5, 0, -0.45]) we_boxc([29, 11.6, 0.9]);
            // 北半跨：南端扎进沟底，北端靠在北岸上（陡冰坡，要挂北桥头的绞盘桩）
            translate([length * 0.5 - 2, 0, -0.6]) rotate([0, -19, 0]) translate([-13, 0, -0.45]) we_boxc([26, 11.6, 0.9]);
        }
        we_m_frost(we_CONC(), s = 3.6)
        {
            // 断裂的护栏残段与倒伏的桥墩
            translate([-length * 0.5, 0, 0]) rotate([0, 13, 0]) translate([10, 5.85, 0.55]) we_boxc([20, 0.5, 0.9]);
            translate([length * 0.5 - 2, 0, -0.6]) rotate([0, -19, 0]) translate([-9, -5.85, 0.5]) we_boxc([16, 0.5, 0.9]);
            // 倒在沟底两侧、桥宽之外：沿中线留出一条能蹚过深雪的通道
            translate([-3, 10.5, -6.2]) rotate([0, 78, 20]) we_boxc([2.2, 2.2, 8]);
            translate([4, -10.5, -6.4]) rotate([10, 84, -14]) we_boxc([2.2, 2.2, 7]);
            // 两岸桥台
            for (sx = [-1, 1]) translate([sx * (length * 0.5 + 1.5), 0, -4.5]) we_boxc([3.5, 13, 9]);
        }
    }
}

module nw_bridge_closed(length = 64, collision = "none")
{
    // 两岸封路警示灯桩（不挡车：顺断桥面下沟是唯一的近路）
    gk_flatten()
    {
        we_m_paint(we_HAZARD())
            for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (length * 0.5 + 4), sy * 6.5, 0]) cylinder(r = 0.18, h = 1.6, $fn = 6);
        we_m_emit(we_LAMP_RED(), e = 22.0)
            for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (length * 0.5 + 4), sy * 6.5, 1.6]) sphere(r = 0.26, $fn = 8);
    }
}

module nw_steel_bridge(length = 64, deck = true)
{
    gk_flatten()
    {
        // 桥面：顶面 z = 0，与两岸路面齐平
        we_m_frost(we_CONCD(), s = 3.0)
            translate([0, 0, -0.45]) we_boxc([length + 6, 11.4, 0.9]);
        we_m_snow([0.42, 0.45, 0.50], s = 3.0)
            translate([0, 0, 0.02]) we_boxc([length + 5.6, 9.6, 0.06]);
        // 两侧钢桁梁（华伦桁架，高 3.4 m）
        we_m_paint([0.46, 0.30, 0.07])
        {
            for (sy = [-5.4, 5.4])
            {
                translate([0, sy, 0.3]) we_boxc([length, 0.45, 0.45]);
                translate([0, sy, 3.6]) we_boxc([length - 6, 0.45, 0.45]);
                for (k = [0 : 9])
                    translate([-length * 0.5 + 3.2 + k * (length - 6.4) / 9, sy, 1.95])
                        rotate([0, k % 2 == 0 ? 52 : -52, 0]) we_boxc([0.32, 0.32, 4.2]);
            }
        }
        // 桥墩与两岸桥台
        we_m_frost(we_CONC(), s = 3.6)
        {
            for (sx = [-0.2, 0.2]) translate([sx * length, 0, -5.4]) we_boxc([2.4, 8.5, 9.6]);
            for (sx = [-1, 1]) translate([sx * (length * 0.5 + 1.5), 0, -4.5]) we_boxc([3.5, 13, 9]);
        }
        we_m_emit(we_LAMP_WARM(), e = 16.0)
            for (sx = [-1, 1], sy = [-5.4, 5.4]) translate([sx * (length * 0.5 - 3), sy, 4.1]) sphere(r = 0.24, $fn = 8);
    }
}

// ---- E2 电塔：倒塌的电塔（向东倒，不压东线路面）与抢修后立起的新塔 ----
module nw_pylon_down()
{
    translate([0, 0, 2]) rotate([0, 82, 0]) we_prop_pylon();
    gk_flatten()
    {
        we_m_frost(we_CONC(), s = 2.0)
            for (sx = [-1, 1], sy = [-1, 1]) translate([sx * 3.35, sy * 3.35, 0]) rotate([sx * 9, sy * 7, 0]) we_slab([1.3, 1.3, 0.9]);
        we_m_steel(we_STEELD(), s = 1.0)
            for (k = [0 : 2]) we_link([10 + k * 4, -5 + k * 3, 0.3], [-8 - k * 2, 9 + k * 5, 0.2], r = 0.05, fn = 4);
    }
}

// ---- 场景摆放 ----
// 地点（判定圈）
ter_place(TERR, -182, -334) rotate([0, 0, 90]) nw_site(id = "garage", kind = "garage", r = 24);
ter_place(TERR, 168, -300) nw_site(id = "loader", kind = "load", r = 15);
ter_place(TERR, -212, 349) nw_site(id = "warehouse", kind = "load", r = 18);
ter_place(TERR, 200, 336) nw_site(id = "relay3", kind = "deliver", r = 20);
ter_place(TERR, 279, -40) nw_site(id = "pylon_e2", kind = "deliver", r = 15);
ter_place(TERR, -262, 36) nw_site(id = "bridge_w", kind = "deliver", r = 15);
ter_place(TERR, 314, -122) nw_site(id = "stranded", kind = "load", r = 17);
ter_place(TERR, RIDGE_OBS[0], RIDGE_OBS[1]) nw_site(id = "ridge_obs", kind = "deliver", r = 12);
ter_place(TERR, 289, 10) nw_site(id = "tanker", kind = "fuel", r = 14);

// 车库、装车站、仓库、观测站
ter_place(TERR, -182, -334) nw_garage();
ter_place(TERR, -182, -334) nw_state(contract = "shaft_heat", when = "done") nw_garage_heat();
ter_place(TERR, 168, -300) nw_flint_loader();
ter_place(TERR, -212, 356) nw_warehouse();
ter_place(TERR, RIDGE_OBS[0], RIDGE_OBS[1]) nw_ridge_station();
ter_place(TERR, RIDGE_OBS[0], RIDGE_OBS[1]) nw_state(contract = "ridge_station", when = "done")
{
    nw_ridge_lit();
    translate([-8, -6, 0]) rotate([0, 0, 90]) nw_fuel_station();
}
// 中继台加油岛（首班火石送到后开放）
ter_place(TERR, 214, 318) nw_state(contract = "first_flint", when = "done") nw_fuel_station();

// 西线断桥：两岸路面不等高（道路在沟两岸断开，各自压平），桥面按两端路面高度带一个很小的纵坡，
// 两头都与路面齐平，不留台阶
BRIDGE_Y = -8;
BRIDGE_HALF = 35;
BRIDGE_ZS = gk_terrain_height(TERR, -262, BRIDGE_Y - BRIDGE_HALF);
BRIDGE_ZN = gk_terrain_height(TERR, -262, BRIDGE_Y + BRIDGE_HALF);
translate([-262, BRIDGE_Y, (BRIDGE_ZS + BRIDGE_ZN) / 2]) rotate([0, 0, 90])
    rotate([0, asin((BRIDGE_ZS - BRIDGE_ZN) / (2 * BRIDGE_HALF)), 0])
{
    nw_state(contract = "west_bridge", when = "pending")
    {
        nw_bridge_wreck(length = 64);
        nw_bridge_closed(length = 64);
    }
    nw_state(contract = "west_bridge", when = "done") nw_steel_bridge(length = 64, deck = true);
}
// 北桥头绞盘桩（沿断桥爬出冰沟时挂这里）：车困在沟底时仍在 32 m 绞盘射程内；
// 又离沟沿足够远，收完缆时整台车已经停在工地便道上
for (sx = [-8, 8])
    ter_place(TERR, -262 + sx, 28) nw_winch_post();

// E2 电塔：倒塔 → 立塔
ter_place(TERR, 292, -40) nw_state(contract = "east_power", when = "pending") nw_pylon_down();
ter_place(TERR, 292, -40) nw_state(contract = "east_power", when = "done") we_prop_pylon();

// 抛锚的 CN171：陷在东线深雪槽里，路东 40 m（停着不动，可以上车）
ter_place(TERR, 318, -126) rotate([0, 0, 150]) we_veh_transport(id = "cn171_stranded", slot = 3, speed = 0);
ter_place(TERR, 300, -110) we_prop_light_mast();
ter_place(TERR, 330, -140) we_prop_boulder(seed = 27);

// 西脊：从西线到山脚的深雪无路段用路标杆标出
nw_marker_poles([for (k = [0 : 8]) let (x = -262 - k * 10, y = 186 - k * 4.5)
                     for (s = [-1, 1]) [x, y + s * 5, gk_terrain_height(TERR, x, y + s * 5)]]);

// 货物：仓库前排、车库仓储区、抛锚车旁
CARGO = [["girder", "warehouse", 0, -234, 346, 0], ["girder", "warehouse", 1, -229, 346, 0],
         ["pipe", "warehouse", 0, -223, 346, 0], ["pipe", "warehouse", 1, -218, 346, 0],
         ["cable", "warehouse", 0, -213, 346, 0], ["insulator", "warehouse", 0, -210, 346, 0],
         ["cell", "garage", 0, -158, -328, 0], ["supply", "garage", 0, -154, -328, 0],
         ["flint_core", "stranded", 0, 307, -118, 30]];
for (c = CARGO)
    ter_place(TERR, c[3], c[4]) rotate([0, 0, c[5]]) nw_cargo(type = c[0], home = c[1], idx = c[2]);

// ============================================================================
// Layer 1f: 路边设施与雪原散布（长镜头开场与货运驾驶时路边不再空旷）
// ============================================================================

// 东线高压线：南北各补一座塔并挂上导线；E2 两侧的两档随合同 east_power 完成才出现（之前 E2 倒在地上）
EAST_PYLONS = [[276, -262], [290, -150], [292, -40], [290, 70], [282, 180], [262, 286]];
function nw_pyl(p) = [p[0], p[1], gk_terrain_height(TERR, p[0], p[1])];
for (p = [EAST_PYLONS[0], EAST_PYLONS[5]])
    ter_place(TERR, p[0], p[1]) we_prop_pylon();
for (i = [0, 3, 4])
    we_power_span(nw_pyl(EAST_PYLONS[i]), nw_pyl(EAST_PYLONS[i + 1]));
nw_state(contract = "east_power", when = "done")
{
    we_power_span(nw_pyl(EAST_PYLONS[1]), nw_pyl(EAST_PYLONS[2]));
    we_power_span(nw_pyl(EAST_PYLONS[2]), nw_pyl(EAST_PYLONS[3]));
}

// 路标杆：三条运输线两侧每 30 m 一对（路面边缘外 1.7 m，没有碰撞，开车擦过不会挂住）
function nw_seg_marks(a, b, off, step) =
    let (d = b - a, L = norm(d), u = d / L, n = [-u[1], u[0]])
        [for (i = [0 : floor((L - step * 0.5) / step)]) for (sd = [-1, 1]) a + u * (step * 0.5 + i * step) + n * sd * off];
function nw_road_marks(road, off, step = 30) = [for (i = [0 : len(road) - 2]) for (q = nw_seg_marks(road[i], road[i + 1], off, step)) q];
function nw_mark_ok(q) = !(abs(q[0]) < 140 && q[1] > -330 && q[1] < -255) && !(abs(q[0] - 200) < 30 && abs(q[1] - 336) < 30)
                         && !(abs(q[0] + 212) < 34 && abs(q[1] - 356) < 24);
ROAD_MARKS = [for (r = [[EAST_ROAD, 5.6], [WEST_ROAD_S, 5.1], [WEST_ROAD_N, 5.1]]) for (q = nw_road_marks(r[0], r[1]))
                  if (nw_mark_ok(q)) [q[0], q[1], gk_terrain_height(TERR, q[0], q[1])]];
nw_marker_poles(ROAD_MARKS);

// 弯道外侧的路灯杆（兼作绞盘锚点）
function nw_unit(v) = v / max(norm(v), 0.001);
function nw_bend_out(P, i, d) =
    let (u1 = nw_unit(P[i] - P[i - 1]), u2 = nw_unit(P[i + 1] - P[i]), b = u1 - u2)
        P[i] + (norm(b) > 0.05 ? nw_unit(b) : [-u1[1], u1[0]]) * d;
ROAD_LIGHTS = concat([for (i = [1 : 5]) nw_bend_out(EAST_ROAD, i, 9.5)], [for (i = [1 : 3]) nw_bend_out(WEST_ROAD_S, i, 9.0)],
                     [for (i = [2 : 6]) nw_bend_out(WEST_ROAD_N, i, 9.0)]);
for (q = ROAD_LIGHTS)
    ter_place(TERR, q[0], q[1]) we_prop_light_mast();

// 堆场里通往装车站、车库支路的斜向车辙（与东西向车道交叉）
function nw_bez(a, b, c, n = 18) = [for (i = [0 : n]) let (t = i / n, q = a * (1 - t) * (1 - t) + b * 2 * t * (1 - t) + c * t * t)
                                       [q[0], q[1], gk_terrain_height(TERR, q[0], q[1]) + 0.04]];
function nw_bez_off(a, b, c, o) = let (n = nw_unit([c[1] - a[1], a[0] - c[0]])) nw_bez(a + n * o, b + n * o, c + n * o);
nw_tracks([for (l = [[[96, -288], [130, -296], [158, -300]], [[-96, -290], [-140, -284], [-166, -282]],
                     [[-120, -262], [-80, -290], [-40, -318]], [[44, -262], [80, -300], [118, -322]],
                     [[-10, -335], [24, -300], [70, -268]]])
               for (o = [-1.7, 1.7]) nw_bez_off(l[0], l[1], l[2], o)]);

// 雪原散布：道路、矿坑、堆场、工业区、任务地点、冰沟与槽谷之外的空地上，按位置分成"营地"（板房、集装箱、
// 油桶、防雪栅）与"野地"（雪檐、冻岩）两种气质，不占路面
NW_ROADS = [EAST_ROAD, WEST_ROAD_S, WEST_ROAD_N, GARAGE_SPUR, WAREHOUSE_SPUR, RIDGE_TRAIL, BRIDGEHEAD_TRACK,
            [[-262, 186], [-342, 150]]];
function nw_dseg(p, a, b) =
    let (d = b - a, t = max(0, min(1, ((p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1]) / max(0.01, d[0] * d[0] + d[1] * d[1]))))
        norm(p - (a + d * t));
function nw_droad(p, road) = min([for (i = [0 : len(road) - 2]) nw_dseg(p, road[i], road[i + 1])]);
NW_KEEP_OUT = concat([[-182, -334, 48], [168, -300, 36], [-212, 352, 42], [200, 336, 44], [279, -40, 26], [-262, 20, 44],
                      [314, -122, 32], [-364, 296, 28], [289, 10, 24], [250, -30, 9], [246, 120, 9], [236, 236, 9],
                      [300, -110, 9], [330, -140, 9], [-330, 440, 125], [340, 450, 125], [-300, -430, 105], [300, -420, 105]],
                     [for (p = EAST_PYLONS) [p[0], p[1], 11]], [for (q = ROAD_LIGHTS) [q[0], q[1], 6]]);
function nw_plains_ok(x, y) =
    norm([x, y]) > 228 && !(abs(x) < 185 && y < -195) && !(y > 195 && abs(x) < 205) && abs(x) < 338 && abs(y) < 470
    && min([for (r = NW_ROADS) nw_droad([x, y], r)]) > 16
    && nw_dseg([x, y], [-320, -24], [-262, -8]) > 22 && nw_dseg([x, y], [-262, -8], [-205, 4]) > 22
    && nw_dseg([x, y], [330, -130], [272, -112]) > 24 && nw_dseg([x, y], [272, -112], [214, -96]) > 24
    && len([for (q = NW_KEEP_OUT) if (norm([x - q[0], y - q[1]]) < q[2]) 1]) == 0;
PLAINS = [for (j = [0 : 30]) for (i = [0 : 22])
    let (k = j * 23 + i, x = -330 + i * 30 + we_rndr(k * 7 + 1, -11, 11), y = -460 + j * 30 + we_rndr(k * 7 + 2, -11, 11),
         camp = sin(x * 0.66 + 75) * cos(y * 0.52 - 23) > 0.3, roll = we_rnd(k * 7 + 3, 100))
    if (nw_plains_ok(x, y))
        [x, y, camp ? (roll < 22 ? 1 : roll < 44 ? 2 : roll < 60 ? 3 : roll < 76 ? 4 : roll < 90 ? 0 : -1)
                    : (roll < 46 ? 0 : roll < 64 ? 5 : roll < 70 ? 2 : -1),
         we_rndr(k * 7 + 4, 0, 360), k]];
for (p = PLAINS)
    if (p[2] >= 0)
        ter_place(TERR, p[0], p[1]) rotate([0, 0, p[3]])
        {
            if (p[2] == 0) we_prop_drift(seed = p[4]);
            if (p[2] == 1) we_prop_hut(seed = p[4]);
            if (p[2] == 2) we_prop_container(seed = p[4], stack = we_rnd(p[4], 3) == 0 ? 2 : 1);
            if (p[2] == 3) we_prop_barrels(seed = p[4]);
            if (p[2] == 4) we_prop_snow_fence(length = 14 + we_rnd(p[4], 3) * 4, seed = p[4]);
            if (p[2] == 5) we_prop_boulder(seed = 40 + p[4] % 50);
        }

// ============================================================================
// Layer 1d: 行星发动机、基座巨构城、云层与喷口（Beat 4 后半 - 6）
// ============================================================================

translate([0, 1120, -25]) we_mega_engine(scale_k = 1.0);
// 基座巨构城：正南留一条峡谷（传送带与镜头沿它进城），东西两侧与背面各一片
translate([0, 1120, 0]) we_mega_engine_city(a0 = -178, a1 = -94, r0 = 480, r1 = 700, seed = 1);
translate([0, 1120, 0]) we_mega_engine_city(a0 = -86, a1 = -2, r0 = 480, r1 = 700, seed = 2);
translate([0, 1120, 0]) we_mega_engine_city(a0 = 2, a1 = 62, r0 = 500, r1 = 660, seed = 3);
translate([0, 1120, 0]) we_mega_engine_city(a0 = 118, a1 = 178, r0 = 500, r1 = 660, seed = 4);
// 南侧峡谷里的基座支撑塔楼：镜头 t≈23-24 s 沿南支撑臂外侧倒退上升时，它们在左侧雾里留下深色剪影
for (p = [[18, 600, 300, 30, 1], [-8, 548, 250, 24, 2]])
    ter_place(TERR, p[0], p[1], -2) nw_base_tower(h = p[2], w = p[3], seed = p[4]);
translate([0, 1120, 520]) we_sky_cloud_ring();
translate([0, 1120, 710]) we_mega_nozzle(clouds = false, plasma_meshes = false);
translate([0, 1120, 710]) we_sky_nozzle_clouds();

// 雾中远山
for (p = [[-1300, 1600, 560, 1000, 1], [1400, 1900, 640, 1100, 2], [-2600, 3000, 900, 1600, 3],
          [2600, 3200, 820, 1500, 4], [0, 4200, 1000, 2200, 5], [-1700, -600, 500, 900, 6], [1800, -400, 520, 900, 7]])
    translate([p[0], p[1], 0]) we_far_mountain(h = p[2], r = p[3], seed = p[4]);

// ============================================================================
// Layer 2-3: 地球、太阳、星海、领航员空间站（Beat 7-10，白屏中与地面层切换）
// ============================================================================

translate(EARTH_C) we_sky_earth_arc(R = EARTH_R, cap_deg = 58, plasma_meshes = false);
translate(EARTH_C) we_sky_earth_limb(R = EARTH_R, view_dir = PULL_DIR);
translate(SUN_C) we_sky_sun(r = 460);
// 银河法线与拉远轴垂直：回望地球时银河从左下斜穿到右上。星壳半径 420 km = 局部 52.5 km × 8
//   （顶点是半精度浮点，局部坐标须 < 65504，远处的星壳只能靠节点缩放放大）
translate(STATION_C) scale([8, 8, 8]) we_sky_stars(star_r = 52500, band_normal = [-0.574, 0.684, 0.451]);
// 空间站中轴对准拉远轴：rotate x 让局部 -Y（环轴）指向 PULL_DIR
// 轮盘 5°/s 自转（辐条每 45° 重复）；相位让 45 s 镜头穿越辐条平面时轮盘停在 90°，穿越的空档与静态版一致
translate(STATION_C) rotate([-acos(0.55), 0, 0]) scale([3, 3, 3]) we_sky_station_hero(spin = 5, spin_phase = 90 - 45 * 5);

// ============================================================================
// 54 秒一镜到底轨道（全部 linear：只在两端缓入缓出，中段速度连续，节奏对齐参考片）
// ============================================================================

gk_camera_lookat_key(eye = [14.0, -286.5, 1.4], target = [40.0, -293.0, 2.4], path = "longtake", t = 0.00, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [11.6, -285.6, 1.7], target = [21.0, -291.7, 2.6], path = "longtake", t = 1.40, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [8.4, -281.8, 2.9], target = [10.5, -291.5, 2.4], path = "longtake", t = 2.80, fov = 41, ease = "linear");
gk_camera_lookat_key(eye = [8.5, -278.0, 5.0], target = [3.5, -292.0, 2.2], path = "longtake", t = 3.50, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [2.5, -271.0, 9.5], target = [-1.5, -292.0, 1.8], path = "longtake", t = 4.25, fov = 43, roll = 2, ease = "linear");
gk_camera_lookat_key(eye = [-3.5, -263.0, 15.5], target = [-8.0, -292.0, 1.5], path = "longtake", t = 5.00, fov = 44, roll = 4.5, ease = "linear");
gk_camera_lookat_key(eye = [-7.0, -256.0, 23.0], target = [-16.6, -324.6, -17.0], path = "longtake", t = 5.75, fov = 45, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-8.0, -248.0, 31.0], target = [-14.8, -313.2, -14.9], path = "longtake", t = 6.50, fov = 45, roll = 6, ease = "linear");
gk_camera_lookat_key(eye = [-6.0, -237.0, 39.0], target = [-10.5, -300.7, -9.1], path = "longtake", t = 7.50, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-2.0, -224.0, 42.0], target = [-4.2, -287.0, -7.3], path = "longtake", t = 8.50, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [-2.0, -210.0, 40.0], target = [-4.4, -279.2, 0.0], path = "longtake", t = 9.20, fov = 46, roll = 5.5, ease = "linear");
gk_camera_lookat_key(eye = [4.0, -184.0, 32.0], target = [-3.8, -257.8, 2.0], path = "longtake", t = 10.00, fov = 46, roll = 6, ease = "linear");
gk_camera_lookat_key(eye = [10.0, -154.0, 22.0], target = [-6.3, -230.5, 5.4], path = "longtake", t = 10.70, fov = 47, roll = 7, ease = "linear");
gk_camera_lookat_key(eye = [14.0, -122.0, 8.0], target = [-13.3, -197.0, 2.4], path = "longtake", t = 11.40, fov = 47, roll = 7.5, ease = "linear");
gk_camera_lookat_key(eye = [16.0, -88.0, -14.0], target = [-30.9, -152.6, -8.4], path = "longtake", t = 12.20, fov = 48, roll = 8.5, ease = "linear");
gk_camera_lookat_key(eye = [17.0, -60.0, -30.0], target = [-34.3, -121.1, -24.4], path = "longtake", t = 13.00, fov = 48, roll = 9.5, ease = "linear");
gk_camera_lookat_key(eye = [18.0, -32.0, -39.0], target = [-26.6, -98.2, -33.4], path = "longtake", t = 13.70, fov = 49, roll = 10.5, ease = "linear");
gk_camera_lookat_key(eye = [19.0, -10.0, -42.5], target = [-14.8, -82.5, -42.5], path = "longtake", t = 14.40, fov = 50, roll = 10.5, ease = "linear");
gk_camera_lookat_key(eye = [19.0, 12.0, -43.0], target = [-1.7, -65.2, -45.8], path = "longtake", t = 15.20, fov = 50, roll = 8, ease = "linear");
gk_camera_lookat_key(eye = [19.0, 34.0, -38.5], target = [7.9, -44.8, -46.9], path = "longtake", t = 16.00, fov = 50, roll = 5, ease = "linear");
gk_camera_lookat_key(eye = [15.0, 62.0, -36.0], target = [9.5, -17.0, -47.1], path = "longtake", t = 16.83, fov = 50, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [13.0, 98.0, -22.0], target = [8.9, 19.9, -38.6], path = "longtake", t = 17.59, fov = 49, roll = 4.5, ease = "linear");
gk_camera_lookat_key(eye = [13.0, 144.0, 8.0], target = [9.0, 68.0, -16.7], path = "longtake", t = 18.42, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [4.0, 192.0, 44.0], target = [-2.3, 120.4, 8.9], path = "longtake", t = 19.15, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [-20.0, 236.0, 62.0], target = [-27.2, 167.1, 22.0], path = "longtake", t = 19.71, fov = 48, roll = 4, ease = "linear");
gk_camera_lookat_key(eye = [-32.0, 290.0, 70.0], target = [-40.4, 221.9, 28.8], path = "longtake", t = 20.23, fov = 48, roll = 3.5, ease = "linear");
gk_camera_lookat_key(eye = [-40.0, 350.0, 80.0], target = [-48.4, 281.9, 38.8], path = "longtake", t = 20.76, fov = 48, roll = 3, ease = "linear");
gk_camera_lookat_key(eye = [-45.0, 425.0, 94.0], target = [-52.3, 355.4, 55.2], path = "longtake", t = 21.35, fov = 48, roll = 2, ease = "linear");
gk_camera_lookat_key(eye = [-50.0, 510.0, 120.0], target = [-56.2, 439.0, 83.7], path = "longtake", t = 21.98, fov = 48, roll = 1.5, ease = "linear");
gk_camera_lookat_key(eye = [-54.0, 600.0, 160.0], target = [-59.1, 527.1, 127.5], path = "longtake", t = 22.62, fov = 48, roll = 0.5, ease = "linear");
gk_camera_lookat_key(eye = [-56.0, 700.0, 240.0], target = [-58.7, 624.0, 215.3], path = "longtake", t = 23.38, fov = 48, roll = -1.5, ease = "linear");
gk_camera_lookat_key(eye = [-62.0, 790.0, 350.0], target = [-62.0, 712.4, 330.6], path = "longtake", t = 24.16, fov = 48, roll = -1, ease = "linear");
gk_camera_lookat_key(eye = [-72.0, 830.0, 470.0], target = [-104.5, 760.3, 447.9], path = "longtake", t = 24.80, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [290.0, 610.0, 1040.0], target = [252.9, 663.0, 993.0], path = "longtake", t = 25.50, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [299.5, 601.3, 1144.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 26.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [111.0, 490.7, 1157.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 27.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-122.1, 427.7, 1206.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 28.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-303.1, 369.9, 1264.0], target = [0.0, 1120.0, 705.0], path = "longtake", t = 29.00, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-210.0, 590.0, 1300.0], target = [-120.0, 830.0, 1360.0], path = "longtake", t = 29.70, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-55.0, 1000.0, 1532.0], target = [0.0, 1120.0, 1490.0], path = "longtake", t = 30.45, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-100.0, 790.0, 1810.0], target = [0.0, 1240.0, 1680.0], path = "longtake", t = 31.80, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-140.0, 480.0, 2090.0], target = [0.0, 1600.0, 1550.0], path = "longtake", t = 33.20, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-170.0, 120.0, 2330.0], target = [-60.0, 870.0, 1350.0], path = "longtake", t = 34.30, fov = 47, ease = "linear");
gk_camera_lookat_key(eye = [-190.0, -280.0, 2500.0], target = [-90.0, 120.0, 1330.0], path = "longtake", t = 35.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-200.0, -780.0, 2700.0], target = [-100.0, -380.0, 1150.0], path = "longtake", t = 36.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-180.0, -1480.0, 2950.0], target = [-141.0, 642.0, 1628.0], path = "longtake", t = 37.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-120.0, -2950.0, 3029.0], target = [0.0, 4460.0, -946.0], path = "longtake", t = 38.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [-80.0, -4270.0, 5033.0], target = [0.0, 4393.2, -990.1], path = "longtake", t = 39.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [-40.0, -14555.0, 20647.5], target = [0.0, 2656.4, -2136.2], path = "longtake", t = 40.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [0.0, -35180.0, 51960.0], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 41.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [60.0, -55550.9, 82841.2], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 42.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -77982.1, 116843.1], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 43.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -78064.6, 116968.4], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 44.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [129.0, -78147.1, 117093.6], target = [0.0, 1120.0, -3150.0], path = "longtake", t = 45.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [140.0, -78294.9, 117343.5], target = [2500.0, 1120.0, -3150.0], path = "longtake", t = 46.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [160.0, -78440.4, 117618.9], target = [0.0, -77860.0, 116756.0], path = "longtake", t = 47.30, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [0.0, -78712.5, 118050.2], target = [0.0, -78080.0, 117090.0], path = "longtake", t = 48.30, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [-1011.0, -79161.7, 118652.3], target = [-779.0, -78560.6, 117886.9], path = "longtake", t = 50.30, fov = 41, ease = "linear");
gk_camera_lookat_key(eye = [-1553.0, -79138.7, 119206.5], target = [-1232.0, -78632.9, 118405.9], path = "longtake", t = 52.30, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [-1946.0, -78828.7, 119650.7], target = [-1582.0, -78440.4, 118804.8], path = "longtake", t = 54.00, fov = 40, ease = "linear");
