// ============================================================================
// longtake_surface.scad — NextWandering 54 秒太空拉远长镜头 × 极地露天矿场
//
// 对照参考片 wandering_clone.mp4 00:02..00:56（片内时间 = 视频时间 - 2.75 s）逐秒排布，单场景一镜到底：
//   0-5 s   暴雪堆场低机位：CN171 重卡迎面驶来、从右侧擦过，镜头转向跟拍侧面并开始上升
//   5-9 s   穿过堆取料机斜拉索，俯瞰堆场（矿卡车阵、信号灯、矿堆、塔吊），沿下坑栈桥飞向矿坑
//   9-14 s  掠过斗轮机 B 的斗轮与长臂，俯瞰台阶状矿坑，横移看斗轮机 A 的侧面剪影
//   14-17 s 贴地钻进斗轮机 A 的履带拱门，穿出后掠过坑底穹顶生活舱
//   17-21 s 贴着北坑壁爬升，越过坑口红光传送带，沿架空传送带飞过北侧工业区
//   21-26 s 越过发动机基座巨构城，贴着装甲塔身直上，冲入云层
//   26-30 s 云层之上俯瞰 12 辐炽橙喷口与淡紫光丝，冲进主光柱（白屏中切换到地球层）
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
WEST_ROAD = [[-125, -292], [-205, -268], [-255, -200], [-262, -90], [-262, 95], [-252, 205], [-215, 290],
             [-140, 340], [-20, 352], [110, 350], [178, 340]];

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
        // 西线冰蚀沟（黑冰断桥跨越处）
        ["river", [[-320, -24], [-262, -8], [-205, 4]], 26, 2.5],
        ["road", EAST_ROAD, 7.8],
        ["road", WEST_ROAD, 6.8],
        // 南侧矿卡堆场与北侧中继坪（视觉为压实雪面，物理为 PackedRoad）
        ["pad", [0, -292], [250, 60], 0, 14, "snow"],
        ["pad", [200, 336], [48, 48], 0, 14, "snow"],
        ["paint", [[-510, -510], [510, -510], [510, 510], [-510, 510]], "snow"],
        ["paint", [[-510, -510], [-345, -510], [-345, 510], [-510, 510]], "rock_high"],
        ["paint", [[345, -510], [510, -510], [510, 510], [345, 510]], "rock_high"],
        ["paint", [[-296, -110], [-228, -110], [-228, 95], [-296, 95]], "rock"]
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

we_far_ice_horizon();

// ============================================================================
// Layer 1a: 南侧矿卡堆场（Beat 1-2）
// ============================================================================

// 3 台 CN171-11 8x8 运载车沿 y = -292 车道向东（+X）以 8 m/s 驶过：镜头开场正对头车，头车从右侧擦过
for (k = [0 : 2])
    ter_place(TERR, -34 - k * 30, -292)
        we_veh_transport(id = str("cn171_", 373 + k), slot = k, speed = 8.0);

// 北侧车道排队待装的矿用重卡与南侧停车列
for (p = [[-95, -270, 1], [-70, -270, 2], [35, -269, 3], [62, -269, 4]])
    ter_place(TERR, p[0], p[1]) we_veh_ore_hauler(seed = p[2]);
for (p = [[-112, -316, 5], [-86, -316, 6], [86, -316, 7], [112, -316, 8]])
    ter_place(TERR, p[0], p[1]) rotate([0, 0, 180]) we_veh_ore_hauler(seed = p[2], loaded = false);

// 车道信号灯（绿 = 放行，红 = 待装）与南侧探照灯柱（兼作绞盘锚点）
for (p = [[16, -279, 1], [-40, -281, 1], [60, -281, 0], [-90, -303, 1], [100, -303, 0]])
    ter_place(TERR, p[0], p[1]) we_prop_signal(go = p[2] == 1);
for (mx = [-100, -60, -20, 20, 60, 100])
    ter_place(TERR, mx, -326) we_prop_light_mast();

// 斜拉索堆取料机：S1 的长臂与白色拉索在镜头上升时从前景斜穿画面
ter_place(TERR, -10, -262) rotate([0, 0, -40]) we_prop_stacker(boom = 46, pitch = 18, h = 11);
ter_place(TERR, 88, -258) rotate([0, 0, 205]) we_prop_stacker(boom = 40, pitch = 14, h = 10);
ter_place(TERR, -80, -248) rotate([0, 0, -25]) we_prop_stacker(boom = 44, pitch = 16, h = 11);

// 覆雪矿堆
for (p = [[-55, -236, 14, 8, 1], [5, -234, 11, 7, 2], [55, -238, 15, 9, 3], [108, -250, 10, 6, 4], [-118, -252, 12, 7, 5]])
    ter_place(TERR, p[0], p[1]) we_prop_ore_heap(r = p[2], h = p[3], seed = p[4]);

// 堆场塔吊
ter_place(TERR, -125, -228) we_prop_crane(h = 46, jib = 34, yaw = 22);
ter_place(TERR, 122, -222) we_prop_crane(h = 50, jib = 38, yaw = 160);

// 地面栈桥 → 坑口转运塔 → 下坑栈桥（镜头 t≈8-10 s 沿它飞进矿坑）
ter_place(TERR, 20, -252) we_bldg_belt_gallery(length = 42, pitch = 24, legs = 12);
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

// 斗轮机 A：坑底主机，履带拱门沿 +Y（镜头 t≈14-16 s 贴地穿过），长臂朝西啃西坑壁
translate([-40, 5, PIT_FLOOR]) rotate([0, 0, 90]) we_mega_bwe(scale_k = 1.6, boom_pitch = 10, slew = 90);
// 斗轮机 B：长臂朝南伸向南坑壁（镜头 t≈10 s 从斗轮上方掠过）
translate([45, -30, PIT_FLOOR]) we_mega_bwe(scale_k = 1.3, boom_pitch = 4, slew = -90);

// 坑底穹顶生活舱
translate([-20, 58, PIT_FLOOR]) we_bldg_dome_habitat(r = 11);

// 坑底与台阶上的矿卡、碎矿堆
for (p = [[62, 30, 110, 9], [5, -50, 70, 10], [-4, 38, -10, 11]])
    translate([p[0], p[1], PIT_FLOOR]) rotate([0, 0, p[2]]) we_veh_ore_hauler(seed = p[3]);
for (p = [[-99, -99, -45, 12], [106.8, 68, 122.5, 13], [117.9, -117.9, 45, 14]])
    translate([p[0], p[1], pit_top(norm([p[0], p[1]]))]) rotate([0, 0, p[2]]) we_veh_ore_hauler(seed = p[3]);
translate([20, 25, PIT_FLOOR]) we_prop_ore_heap(r = 8, h = 6, seed = 7);
translate([-8, -30, PIT_FLOOR]) we_prop_ore_heap(r = 7, h = 5, seed = 8);

// 三条红光导引斜坡传送带：坑底 → 北坑口头部厂房（镜头 t≈18-19 s 越过坑口时从它们上方掠过）
for (x = [6, 32, 58])
    translate([x, 48, PIT_FLOOR]) we_bldg_conveyor(length = 190, slope = 24);
ter_place(TERR, 32, 230) nw_headhouse();

// ============================================================================
// Layer 1c: 北侧工业区（Beat 4 前半）
// ============================================================================

// 架空平段传送带北上直通选矿主厂房（离地 22 m，西线运输路从下方穿过）
for (x = [6, 32, 58])
    translate([x, 238, 22]) we_bldg_conveyor(length = 170, slope = 0, pier = 36);
ter_place(TERR, 32, 430) nw_process_hall();

for (p = [[-120, 262, 1], [-70, 292, 2], [-150, 395, 3], [-85, 430, 4], [120, 265, 6], [140, 410, 7], [96, 300, 8]])
    ter_place(TERR, p[0], p[1]) we_bldg_plant(seed = p[2]);
ter_place(TERR, -160, 320) nw_pipe_rack(length = 140);
ter_place(TERR, 80, 322) nw_pipe_rack(length = 96);

// 东线：高压电塔、补给油罐车、冻岩（绞盘锚点）
for (p = [[290, -150], [292, -40], [290, 70], [282, 180]])
    ter_place(TERR, p[0], p[1]) we_prop_pylon();
ter_place(TERR, 289, 10) rotate([0, 0, 95]) we_veh_fuel_tanker();
ter_place(TERR, 250, -30) we_prop_boulder(seed = 14);
ter_place(TERR, 246, 120) we_prop_boulder(seed = 17);
ter_place(TERR, 236, 236) we_prop_boulder(seed = 21);

// 西线：冰蚀沟上的黑冰高架断桥
ter_place(TERR, -262, -46) rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.4);
ter_place(TERR, -262, 4) rotate([0, 7, 90]) we_road_ice_bridge(length = 48, deck_z = 3.7);
ter_place(TERR, -262, 56) rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.4);

// 终点：3 号火石中继交付坪
ter_place(TERR, 200, 336) we_bldg_relay_pad();

// ============================================================================
// Layer 1d: 行星发动机、基座巨构城、云层与喷口（Beat 4 后半 - 6）
// ============================================================================

translate([0, 1120, -25]) we_mega_engine(scale_k = 1.0);
// 基座巨构城：正南留一条峡谷（传送带与镜头沿它进城），东西两侧与背面各一片
translate([0, 1120, 0]) we_mega_engine_city(a0 = -178, a1 = -94, r0 = 480, r1 = 700, seed = 1);
translate([0, 1120, 0]) we_mega_engine_city(a0 = -86, a1 = -2, r0 = 480, r1 = 700, seed = 2);
translate([0, 1120, 0]) we_mega_engine_city(a0 = 2, a1 = 62, r0 = 500, r1 = 660, seed = 3);
translate([0, 1120, 0]) we_mega_engine_city(a0 = 118, a1 = 178, r0 = 500, r1 = 660, seed = 4);
translate([0, 1120, 520]) we_sky_cloud_ring();
translate([0, 1120, 710]) we_mega_nozzle();

// 雾中远山
for (p = [[-1300, 1600, 560, 1000, 1], [1400, 1900, 640, 1100, 2], [-2600, 3000, 900, 1600, 3],
          [2600, 3200, 820, 1500, 4], [0, 4200, 1000, 2200, 5], [-1700, -600, 500, 900, 6], [1800, -400, 520, 900, 7]])
    translate([p[0], p[1], 0]) we_far_mountain(h = p[2], r = p[3], seed = p[4]);

// ============================================================================
// Layer 2-3: 地球、太阳、星海、领航员空间站（Beat 7-10，白屏中与地面层切换）
// ============================================================================

translate(EARTH_C) we_sky_earth_arc(R = EARTH_R, cap_deg = 58, jets = 300, dots = 900);
translate(EARTH_C) we_sky_earth_limb(R = EARTH_R, view_dir = PULL_DIR);
translate(SUN_C) we_sky_sun(r = 460);
// 银河法线与拉远轴垂直：回望地球时银河从左下斜穿到右上。星壳半径 420 km = 局部 52.5 km × 8
//   （顶点是半精度浮点，局部坐标须 < 65504，远处的星壳只能靠节点缩放放大）
translate(STATION_C) scale([8, 8, 8]) we_sky_stars(star_r = 52500, band_normal = [-0.574, 0.684, 0.451]);
// 空间站中轴对准拉远轴：rotate x 让局部 -Y（环轴）指向 PULL_DIR
translate(STATION_C) rotate([-acos(0.55), 0, 0]) scale([3, 3, 3]) we_sky_station_hero();

// ============================================================================
// 54 秒一镜到底轨道（全部 linear：只在两端缓入缓出，中段速度连续，节奏对齐参考片）
// ============================================================================

gk_camera_lookat_key(eye = [-14.0, -297.5, 1.4], target = [-40.0, -291.0, 2.4], path = "longtake", t = 0.00, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [-11.6, -298.4, 1.7], target = [-21.0, -292.3, 2.6], path = "longtake", t = 1.40, fov = 40, ease = "linear");
gk_camera_lookat_key(eye = [-8.4, -302.2, 2.9], target = [-10.5, -292.5, 2.4], path = "longtake", t = 2.80, fov = 41, ease = "linear");
gk_camera_lookat_key(eye = [-3.0, -307.6, 7.6], target = [0.5, -292.0, 1.0], path = "longtake", t = 4.20, fov = 42, ease = "linear");
gk_camera_lookat_key(eye = [4.6, -313.0, 18.0], target = [10.5, -291.0, 0.0], path = "longtake", t = 5.60, fov = 43, ease = "linear");
gk_camera_lookat_key(eye = [13.0, -300.0, 34.0], target = [19.0, -255.0, -2.0], path = "longtake", t = 7.00, fov = 44, ease = "linear");
gk_camera_lookat_key(eye = [19.0, -262.0, 42.0], target = [22.0, -190.0, -8.0], path = "longtake", t = 8.30, fov = 45, ease = "linear");
gk_camera_lookat_key(eye = [24.0, -212.0, 31.0], target = [30.0, -140.0, -26.0], path = "longtake", t = 9.40, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [29.0, -160.0, 14.0], target = [44.0, -100.0, -20.0], path = "longtake", t = 10.30, fov = 47, ease = "linear");
gk_camera_lookat_key(eye = [24.0, -88.0, 22.0], target = [-40.0, 0.0, -32.0], path = "longtake", t = 11.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [-20.0, -70.0, 0.0], target = [-70.0, 10.0, -14.0], path = "longtake", t = 12.30, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [-56.0, -64.0, -24.0], target = [-78.0, 10.0, -14.0], path = "longtake", t = 13.20, fov = 52, ease = "linear");
gk_camera_lookat_key(eye = [-47.0, -36.0, -39.0], target = [-40.0, 20.0, -40.0], path = "longtake", t = 14.10, fov = 54, ease = "linear");
gk_camera_lookat_key(eye = [-40.5, -6.0, -42.0], target = [-38.0, 54.0, -40.0], path = "longtake", t = 15.00, fov = 55, ease = "linear");
gk_camera_lookat_key(eye = [-40.0, 26.0, -42.0], target = [-36.0, 86.0, -36.0], path = "longtake", t = 15.90, fov = 55, ease = "linear");
gk_camera_lookat_key(eye = [-37.0, 58.0, -34.0], target = [-32.0, 118.0, -22.0], path = "longtake", t = 16.80, fov = 54, ease = "linear");
gk_camera_lookat_key(eye = [-31.0, 108.0, -21.0], target = [-20.0, 170.0, 0.0], path = "longtake", t = 17.70, fov = 52, ease = "linear");
gk_camera_lookat_key(eye = [-18.0, 166.0, 0.0], target = [2.0, 232.0, 26.0], path = "longtake", t = 18.60, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [0.0, 214.0, 62.0], target = [16.0, 300.0, 58.0], path = "longtake", t = 19.40, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [14.0, 300.0, 72.0], target = [8.0, 400.0, 66.0], path = "longtake", t = 20.30, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [10.0, 390.0, 150.0], target = [80.0, 700.0, 80.0], path = "longtake", t = 21.30, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [30.0, 490.0, 225.0], target = [110.0, 800.0, 120.0], path = "longtake", t = 22.30, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [55.0, 585.0, 310.0], target = [130.0, 860.0, 200.0], path = "longtake", t = 23.30, fov = 52, ease = "linear");
gk_camera_lookat_key(eye = [85.0, 690.0, 420.0], target = [140.0, 900.0, 430.0], path = "longtake", t = 24.30, fov = 52, ease = "linear");
gk_camera_lookat_key(eye = [100.0, 740.0, 620.0], target = [60.0, 920.0, 740.0], path = "longtake", t = 25.30, fov = 52, ease = "linear");
gk_camera_lookat_key(eye = [105.0, 700.0, 900.0], target = [40.0, 1000.0, 800.0], path = "longtake", t = 26.30, fov = 50, ease = "linear");
gk_camera_lookat_key(eye = [90.0, 690.0, 1250.0], target = [0.0, 1120.0, 710.0], path = "longtake", t = 27.30, fov = 48, ease = "linear");
gk_camera_lookat_key(eye = [50.0, 900.0, 1200.0], target = [0.0, 1120.0, 700.0], path = "longtake", t = 28.30, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [30.0, 1010.0, 1240.0], target = [0.0, 1120.0, 900.0], path = "longtake", t = 29.00, fov = 46, ease = "linear");
gk_camera_lookat_key(eye = [15.0, 1080.0, 1380.0], target = [0.0, 1120.0, 1500.0], path = "longtake", t = 29.70, fov = 46, ease = "linear");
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
