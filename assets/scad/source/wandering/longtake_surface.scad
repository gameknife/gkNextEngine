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
use <../../lib/kit_wandering_haul.scad>
// N-017 货运地图的布局（地形高度场、路网、地点、自然散布）由 tools/nextwandering/n017_map.py 生成
include <n017_layout.scad>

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

// ---- 火石保障区 N-017：1.6 km 冰川盆地（见 docs/projects/nextwandering/nextwandering-haul-design.md） ----
// 长镜头只穿过盆地中部（堆场、矿坑、北侧工业区），这一带保留原来的地形高度；四周是西岭与冰封河、西南冰湖、
// 南部冰碛平原与融水沟、东岭与雪谷、东南冰川、东北台地。高度场、路网（按坡度选线、挖填方放坡）、地表覆盖
// 都来自生成的 include：底色风壳雪 = grass，深雪 = grass_dark，裸冰 = dry_grass，冰碛砾石 = sand（polar 调色板）；
// 雪线（48 m）以上的山脊自动转为新雪，陡坡露岩，地图上能读出起伏。
TERR = [
    "gkterr1",
    [N017_SIZE, N017_SIZE],
    [N017_CELLS, N017_CELLS],
    2075,
    [0.0, 0.0, 0.45, 80.0],
    undef,
    "polar",
    concat([["hmap", N017_HMAP, "set", 1, 0]], N017_ROAD_FEATURES, N017_PAD_FEATURES, [["pad", [-182,-334], [92,76], 0, 10, "pad"]], N017_PAINT_FEATURES)
];

gk_terrain(TERR, detail = true, snow_cover = true);

// 中景支脊和远景雪峰共用南极竖井的坡面积雪。两圈在 ±2.4 km 处对齐，内侧下沉。
module nw_range(size, cells, path, seed)
{
    gk_terrain(["gkterr1", [size, size], [cells, cells], seed, [0, 0, 0.45, 80], undef, "polar",
                [["hmap", path, "set", 1, 0]]], detail = true, snow_cover = true);
}
nw_range(N017_OUTER_SIZE, N017_OUTER_CELLS, N017_OUTER_HMAP, 2076);
nw_range(N017_FAR_SIZE, N017_FAR_CELLS, "assets/scad/source/wandering/n017_far.hmap", 2077);

// 道路中线（2D）与到折线的距离
function n2(P) = [for (q = P) [q[0], q[1]]];
function nw_dseg(p, a, b) =
    let (d = b - a, t = max(0, min(1, ((p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1]) / max(0.01, d[0] * d[0] + d[1] * d[1]))))
        norm(p - (a + d * t));
function nw_droad(p, road) = min([for (i = [0 : len(road) - 2]) nw_dseg(p, road[i], road[i + 1])]);

// ---- 拉远轴与宇宙层坐标（地球顶冠正对发动机主光柱） ----
EARTH_R = 4600;
EARTH_C = [0, 1120, 1450 - EARTH_R];
PULL_DIR = [0, -0.55, 0.835];
PULL_UP = [0, 0.835, 0.551];
// 太阳藏在地球背后偏右上：镜头拉远到 ~28 km 时恰好从地球边缘露出（参考 t≈40 s），之后贴着地球圆盘
SUN_C = EARTH_C - PULL_DIR * 14000 + [3900, 0, 0] + PULL_UP * 6755;
STATION_C = EARTH_C + PULL_DIR * 144000;

// 外圈地形之外的无垠冰原（仅地面层显示）：外圈地形边缘落在 -3 m，冰原顶面略低于它
module we_far_ice_horizon(collision = "none")
{
    gk_flatten()
    {
        we_m_snow([0.56, 0.61, 0.68], s = 140.0)
        {
            translate([0, 4600, -4.2]) cube([14000, 4400, 2.0], center = true);
            translate([0, -4600, -4.2]) cube([14000, 4400, 2.0], center = true);
            translate([4600, 0, -4.2]) cube([4400, 4900, 2.0], center = true);
            translate([-4600, 0, -4.2]) cube([4400, 4900, 2.0], center = true);
        }
    }
}

// 坑口转运塔（下坑栈桥在此转到地面栈桥）：X 撑格构塔脚 + 装甲错缝钢转运机房 + 外挂除尘筒与爬梯 + 带框观测窗与航空红灯
module nw_transfer_tower(h = 22)
{
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s = 2.6)
            for (sx = [-4, 4], sy = [-4, 4])
                translate([sx, sy, -0.5]) we_slab([1.8, 1.8, 1.4]);
        we_m_grime([0.16, 0.17, 0.19], s = 2.6)
        {
            for (sx = [-4, 4], sy = [-4, 4])
                translate([sx, sy, 0.8]) we_slab([0.78, 0.78, h - 6.8]);
            for (z = [5.5, 10.5, 15.5])
                translate([0, 0, z]) we_frame_rect(w = 8.8, d = 8.8, bar = 0.45, h = 0.45);
            for (z0 = [1.0, 6.0, 11.0])
            {
                for (sy = [-4, 4])
                {
                    we_link([-4, sy, z0], [4, sy, z0 + 4.8], 0.22, 4);
                    we_link([4, sy, z0], [-4, sy, z0 + 4.8], 0.22, 4);
                }
                for (sx = [-4, 4])
                {
                    we_link([sx, -4, z0], [sx, 4, z0 + 4.8], 0.22, 4);
                    we_link([sx, 4, z0], [sx, -4, z0 + 4.8], 0.22, 4);
                }
            }
        }
        // 顶部装甲钢转运机房（带外部检修环廊、旋风除尘筒与排风管）
        we_m_plate([0.28, 0.31, 0.35], s = 2.8, rows = 3, cols = 3, chip = 0.08, frost = 0.14, seed = 231)
        {
            translate([0, 0, h - 2.4]) gk_round_box([10.4, 10.4, 7.2], r = 0.18, segs = 1);
            translate([0, 0, h - 5.9]) we_boxc([11.8, 11.8, 0.35]);
            // 侧挂旋风除尘器
            translate([6.1, 2.0, h - 2.6]) cylinder(r = 1.25, h = 3.8, $fn = 12);
            translate([6.1, 2.0, h - 4.4]) cylinder(r1 = 0.45, r2 = 1.25, h = 1.8, $fn = 12);
            translate([0, 0, h + 1.35]) gk_round_box([6.8, 6.8, 0.9], r = 0.10, segs = 1);
        }
        we_m_paint(we_HAZARD())
        {
            translate([0, 0, h - 4.9]) we_frame_rect(w = 11.6, d = 11.6, bar = 0.08, h = 0.08);
            for (sx = [-5.75, 0, 5.75], sy = [-5.75, 5.75])
                translate([sx, sy, h - 5.4]) we_boxc([0.08, 0.08, 1.0]);
        }
        we_m_metal([0.13, 0.14, 0.15], r = 0.45)
        {
            translate([0, -5.22, h - 2.4]) we_win_frame(w = 7.2, h = 1.15, depth = 0.18, bar = 0.12);
            for (sx = [-0.25, 0.25])
                translate([sx - 4.6, -4.4, h * 0.5 - 2.8]) we_boxc([0.06, 0.06, h - 6.0]);
        }
        we_m_snow(we_SNOW(), s = 3.0)
            translate([0, 0, h + 1.25]) we_boxc([10.2, 10.2, 0.28]);
        translate([0, 0, h + 1.8]) we_beacon_lamp(r = 0.45, c = we_LAMP_RED(), e = 26.0);
        we_m_emit(we_LAMP_WARM(), e = 9.0)
            translate([0, -5.18, h - 2.4]) we_boxc([6.8, 0.08, 0.88]);
        for (sx = [-3.2, 3.2])
            translate([sx, -5.25, h - 5.5]) rotate([0, 0, -90]) rotate([0, 32, 0])
                we_flood_lamp(w = 0.85, h = 0.28, depth = 0.22, c = we_LAMP_COLD(), e = 18.0);
    }
}

// 坑北缘的头部转运厂房：三条下坑传送带在此汇入，再接架空平段北上（现浇重混凝土 + 装甲瓦楞上部 + 扶壁柱 + 除尘器与带框长窗）
module nw_headhouse(w = 84, d = 20, h = 40)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 6.0)
        {
            we_slab([w, d, h * 0.45]);
            for (x = [-w * 0.5 + 6 : 12 : w * 0.5 - 4], sy = [-1, 1])
                translate([x, sy * (d * 0.5 + 0.45), 0]) we_slab([1.3, 0.9, h]);
            translate([0, 0, h + 0.65]) we_frame_rect(w = w + 0.6, d = d + 0.6, bar = 0.8, h = 1.3);
        }
        we_m_corrugated([0.27, 0.30, 0.34], s = 4.2, ribs = 18, rust = 0.14)
        {
            translate([0, 0, h * 0.45]) we_slab([w - 0.1, d - 0.1, h * 0.55]);
            translate([-w * 0.3, 0, h]) we_slab([w * 0.30, d * 0.80, 8.2]);
        }
        // 屋顶重型除尘旋风塔组 + 检修吊车梁 + 侧向加固腰梁
        we_m_plate(we_STEELD(), s = 3.5, rows = 2, cols = 3, chip = 0.08, frost = 0.14, seed = 235)
        {
            for (z = [12, 24, 36])
                translate([0, -d * 0.5 - 0.35, z]) we_boxc([w + 0.6, 0.7, 0.75]);
            for (k = [0 : 3])
                translate([w * 0.08 + k * 7.2, 2.0, h]) cylinder(r = 2.1, h = 9.5, $fn = 12);
            translate([w * 0.18, 2.0, h + 9.5]) we_boxc([26, 2.2, 1.2]);
        }
        we_m_snow(we_SNOW(), s = 5.0)
        {
            translate([0, 0, h + 0.25]) we_boxc([w * 0.96, d * 0.94, 0.42]);
            translate([-w * 0.3, 0, h + 8.3]) we_boxc([w * 0.29, d * 0.78, 0.36]);
        }
        we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            for (z = [8 : 8 : h - 4])
                translate([0, -d * 0.5 - 0.08, z]) we_win_frame(w = w * 0.86, h = 1.25, depth = 0.22, bar = 0.16);
        we_m_emit(we_LAMP_COLD(), e = 8.5)
            for (z = [8 : 8 : h - 4])
                translate([0, -d * 0.5 - 0.04, z]) we_boxc([w * 0.84, 0.08, 0.92]);
        for (x = [-w * 0.5 + 2.5, w * 0.5 - 2.5])
            translate([x, 0, h + 1.3]) we_beacon_lamp(r = 0.55, c = we_LAMP_RED(), e = 26.0);
    }
}

// 北侧选矿主厂房（架空传送带终点）：宏伟工业选矿厂房 + 6 跨天窗 + 4 座带加强环与顶廊桥巨型矿仓 + 回火烟囱
module nw_process_hall(w = 120, d = 44, h = 34)
{
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s = 7.5)
        {
            we_slab([w, d, h * 0.42]);
            for (x = [-w * 0.46 : 12 : w * 0.47], sy = [-1, 1])
                translate([x, sy * (d * 0.5 + 0.45), 0]) we_slab([1.4, 0.9, h]);
        }
        we_m_corrugated([0.23, 0.26, 0.30], s = 5.0, ribs = 18, rust = 0.15)
        {
            translate([0, 0, h * 0.42]) we_slab([w - 0.1, d - 0.1, h * 0.58]);
            for (k = [0 : 5])
                translate([-w * 0.42 + k * w * 0.168, 0, h]) we_slab([w * 0.145, d, 6.0]);
        }
        we_m_plate(we_STEEL(), s = 4.0, rows = 3, cols = 3, chip = 0.08, frost = 0.14, seed = 239)
        {
            for (k = [0 : 3])
            {
                sy = -d * 0.3 + k * 9.0;
                translate([w * 0.5 + 10, sy, 0]) cylinder(r = 3.6, h = h + 14, $fn = 14);
                for (z = [12, 24, 36, h + 13])
                    translate([w * 0.5 + 10, sy, z]) cylinder(r = 3.82, h = 0.45, $fn = 14);
            }
            // 四座矿仓顶部贯通输料廊桥
            translate([w * 0.5 + 10, -d * 0.3 + 13.5, h + 15.2]) we_boxc([4.2, 32, 2.4]);
            translate([w * 0.5 + 5, 0, h + 4]) we_boxc([12, 3.6, 2.8]);
        }
        // 高温排烟主烟囱（回火耐热钢 + 双道航空红白箍 + 检修平台）
        we_m_heat(6.0, seed = 241)
            translate([-w * 0.35, d * 0.2, h + 6]) cylinder(r1 = 2.45, r2 = 1.62, h = 36, $fn = 14);
        we_m_paint([0.55, 0.18, 0.10])
            for (z = [h + 26, h + 36])
                translate([-w * 0.35, d * 0.2, z]) cylinder(r = 2.15 - (z - h - 6) * 0.022, h = 2.6, $fn = 14);
        we_m_snow(we_SNOW(), s = 6.0)
            translate([0, 0, h + 6.2]) we_boxc([w * 0.96, d * 0.94, 0.42]);
        we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            for (z = [6 : 7 : h - 3])
                translate([0, -d * 0.5 - 0.08, z]) we_win_frame(w = w * 0.90, h = 1.35, depth = 0.22, bar = 0.16);
        we_m_emit(we_LAMP_WARM(), e = 8.5)
            for (z = [6 : 7 : h - 3])
                translate([0, -d * 0.5 - 0.04, z]) we_boxc([w * 0.88, 0.08, 1.0]);
        translate([-w * 0.35, d * 0.2, h + 42.1]) we_beacon_lamp(r = 0.72, c = we_LAMP_RED(), e = 26.0);
    }
}

// 架空管廊（工业区成排保温主管道 + 管箍法兰 + 斜撑门架 + 顶维修通道）
module nw_pipe_rack(length = 140)
{
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s = 2.4)
            for (x = [0 : 12 : length], sy = [-2.4, 2.4])
                translate([x, sy, -0.3]) we_slab([1.15, 1.15, 0.85]);
        we_m_grime([0.16, 0.17, 0.19], s = 2.6)
        {
            for (x = [0 : 12 : length])
            {
                for (sy = [-2.4, 2.4])
                {
                    translate([x, sy, 0.5]) we_slab([0.55, 0.55, 8.6]);
                    we_link([x, sy, 7.2], [x, sy * 0.45, 9.0], 0.16, 4);
                }
                translate([x, 0, 9.0]) we_boxc([0.55, 5.6, 0.55]);
            }
            for (sy = [-2.4, 2.4])
                translate([length * 0.5, sy, 8.9]) we_boxc([length, 0.28, 0.34]);
        }
        we_m_plate([0.36, 0.39, 0.43], s = 3.0, rows = 1, cols = 4, chip = 0.06, frost = 0.12, seed = 245)
            for (k = [0 : 3])
                translate([length * 0.5, -1.8 + k * 1.2, 9.8]) rotate([0, 90, 0]) cylinder(r = 0.45, h = length, center = true, $fn = 10);
        // 管箍法兰环（每隔 12 m）
        we_m_paint(we_TANKER())
            for (x = [6 : 12 : length - 4], k = [0 : 3])
                translate([x, -1.8 + k * 1.2, 9.8]) rotate([0, 90, 0]) cylinder(r = 0.50, h = 0.22, center = true, $fn = 10);
        we_m_snow(we_SNOW(), s = 2.0)
            translate([length * 0.5, 0, 10.35]) we_boxc([length, 4.4, 0.12]);
    }
}

// 南北走向的地面管线走廊（镜头 t≈20-23 s 倒飞时，成束的管道沿视线方向汇向远处）
module nw_pipe_run(length = 300, n = 6, big = false, seed = 1, origin = [])
{
    gk_flatten()
    {
        we_m_grime([0.16, 0.17, 0.19], s = 3.0)
        {
            // 南北向管廊跨越工业路，成对移除侵入路面或路肩的排架。
            for (y = [0 : 14 : length])
            if (len(origin) == 0 || nw_droad([origin[0], origin[1] + y], n2(N017_ROAD_IND_LINE)) > 13)
            {
                for (sx = [-n * 0.75 - 0.6, n * 0.75 + 0.6])
                {
                    translate([sx, y, 0]) we_slab([0.68, 0.68, 7.4]);
                    we_link([sx, y, 5.6], [sx * 0.72, y, 7.4], 0.18, 4);
                }
                translate([0, y, 7.4]) we_boxc([n * 1.5 + 2.4, 0.68, 0.68]);
            }
        }
        we_m_plate([0.34, 0.37, 0.41], s = 4.0, rows = 1, cols = 4, chip = 0.06, frost = 0.14, seed = seed % 3)
            for (k = [0 : n - 1])
            {
                r = big ? we_rndr(seed * 17 + k, 0.9, 1.6) : we_rndr(seed * 17 + k, 0.35, 0.8);
                translate([-n * 0.75 + 0.75 + k * 1.5, length * 0.5, 8.2 + r])
                    rotate([90, 0, 0]) cylinder(r = r, h = length, center = true, $fn = 10);
            }
        we_m_paint(we_HAZARD())
            for (y = [14 : 28 : length - 10], k = [0 : n - 1])
            {
                r = big ? we_rndr(seed * 17 + k, 0.9, 1.6) : we_rndr(seed * 17 + k, 0.35, 0.8);
                translate([-n * 0.75 + 0.75 + k * 1.5, y, 8.2 + r])
                    rotate([90, 0, 0]) cylinder(r = r + 0.06, h = 0.28, center = true, $fn = 10);
            }
        we_m_snow(we_SNOW(), s = 3.0)
            translate([0, length * 0.5, 8.0 + (big ? 3.4 : 1.8)]) we_boxc([n * 1.5, length, 0.14]);
        for (y = [7 : 42 : length])
            translate([n * 0.75 + 0.9, y, 7.8]) we_beacon_lamp(r = 0.34, c = we_LAMP_WARM(), e = 16.0);
    }
}

// 堆场格构桅塔：四腿方桁架（4 杆拼框替代慢 CSG difference）+ 混凝土墩 + 顶部红/绿带笼航标灯 + 粗白斜拉管落地
module nw_yard_pylon(h = 28, seed = 1, away = -999)
{
    w = 1.6 + h * 0.035;
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.2)
            we_slab([2 * w + 1.2, 2 * w + 1.2, 0.85]);
        we_m_plate([0.18, 0.20, 0.23], s = 2.4, rows = 2, cols = 1, chip = 0.08, frost = 0.12, seed = seed % 4)
        {
            for (sx = [-w, w], sy = [-w, w])
                we_link([sx, sy, 0.6], [sx * 0.45, sy * 0.45, h], 0.22, 5);
            for (z = [3 : 4.5 : h - 1])
            {
                k = 1 - 0.55 * z / h;
                translate([0, 0, z]) we_frame_rect(w = 2 * w * k + 0.3, d = 2 * w * k + 0.3, bar = 0.24, h = 0.24);
                for (sx = [-1, 1])
                    we_link([sx * w * k, -w * k, z], [-sx * w * k, w * k, z + 4.5], 0.09, 4);
            }
            translate([0, 0, h]) we_boxc([2.4, 2.4, 0.5]);
        }
        we_m_hazard(0.6)
            translate([0, 0, 1.35]) we_frame_rect(w = 2 * w + 0.35, d = 2 * w + 0.35, bar = 0.26, h = 0.42);
        // 粗白斜拉管：塔顶 -> 远处混凝土锚墩（两根，方位随 seed）
        we_m_plate([0.64, 0.66, 0.69], s = 2.4, rows = 2, cols = 1, chip = 0.04, frost = 0.08, seed = seed % 3)
            for (k = [0 : 1])
            {
                a = away < -500 ? we_rnd(seed * 7 + k, 360) + k * 150 : away + (k == 0 ? -32 : 36);
                d = we_rndr(seed * 5 + k, 0.9, 1.5) * h;
                we_link([0, 0, h - 1.5], [d * cos(a), d * sin(a), 0.55], 0.38 + 0.12 * k, 6);
            }
        we_m_conc(we_CONCD(), s = 2.0)
            for (k = [0 : 1])
            {
                a = away < -500 ? we_rnd(seed * 7 + k, 360) + k * 150 : away + (k == 0 ? -32 : 36);
                d = we_rndr(seed * 5 + k, 0.9, 1.5) * h;
                translate([d * cos(a), d * sin(a), 0]) we_slab([2.3, 2.3, 1.1]);
            }
        // 细黑拉索（四向）
        we_m_grime([0.11, 0.12, 0.13], s = 1.0)
            for (k = [0 : 3])
            {
                a = away < -500 ? 45 + k * 90 + we_rnd(seed + k, 20) : away + (k - 1.5) * 34;
                we_link([0, 0, h - 3], [h * 0.75 * cos(a), h * 0.75 * sin(a), 0.2], 0.07, 4);
            }
        translate([0, 0, h + 0.25]) we_beacon_lamp(r = 0.46, c = seed % 3 == 0 ? [0.28, 1.0, 0.45] : we_LAMP_RED(), e = 30.0);
        translate([0, -w * 0.65, h * 0.6]) rotate([0, 0, -90]) we_flood_lamp(w = 0.58, h = 0.30, depth = 0.20, c = we_LAMP_WARM(), e = 14.0);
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
            gk_box_batch([for (p = pts) let (s = p[3], seed = p[4])
                [[p[0], p[1], p[2] + s * 0.1],
                 [we_rndr(seed, -25, 25), we_rndr(seed + 1, -25, 25), we_rnd(seed + 2, 360)],
                 [s, s * we_rndr(seed + 3, 0.55, 0.95), s * we_rndr(seed + 4, 0.35, 0.7)]]]);
        we_m_snow(we_SNOW(), s = 3.0)
            gk_box_batch([for (p = pts) let (s = p[3], seed = p[4]) if (we_rndf(seed + 5) < cap)
                [[p[0], p[1], p[2] + s * 0.3], [0, 0, we_rnd(seed + 2, 360) + 20], [s * 0.7, s * 0.5, s * 0.2]]]);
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
        we_veh_transport(id = str("cn171_", 373 + k), slot = k, speed = 8.0, equipment = true);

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
YARD_STACKERS = [[62, -350, 150], [-58, -352, 28], [128, -296, 196], [8, -392, 95], [-100, -412, 60]];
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
function nw_on_apron(x,y) = abs(x+182)<47 && abs(y+334)<42;
function nw_guys_clear(x, y, h, seed) = len([for (k = [0 : 1], s = [0, 5, 10])
    let (a = we_rnd(seed * 7 + k, 360) + k * 150, d = we_rndr(seed * 5 + k, 0.9, 1.5) * h, f = 1 - s / d)
    if (nw_in_yard_loop(x + f * d * cos(a), y + f * d * sin(a)) || nw_on_apron(x + f * d * cos(a), y + f * d * sin(a))) 1]) == 0;

// 桅塔林：堆场全域的格构桅塔 + 粗白斜拉管 + 塔顶之间下垂的细缆（避开车道、镜头路线、停车列与堆取料机）
function nw_near_stacker(x, y) = len([for (q = YARD_STACKERS) if (norm([q[0] - x, q[1] - y]) < 24) 1]) > 0;
YARD_PYLONS = [for (j = [1 : 5]) for (i = [0 : 8])
    let (x = -168 + i * 42 + we_rndr(i * 9 + j * 31, -9, 9), y = -232 - j * 44 + we_rndr(i * 13 + j * 7, -8, 8))
    if (!nw_on_apron(x,y) && !(abs(y + 292) < 14) && !(abs(x) < 24 && y > -300) && !(abs(y + 270) < 12 && x > -110 && x < 75)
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
function nw_yard_clear(x, y) = !nw_on_apron(x,y) &&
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
    translate([x, 238, 22]) we_bldg_conveyor(length = 170, slope = 0, pier = 36, pier_pitch = 40);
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
    ter_place(TERR, p[0], p[1]) nw_pipe_run(length = p[2], n = p[3], big = p[4], seed = p[5], origin = [p[0], p[1]]);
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
// 穿过工业区的道路：工业路、仓库支路、东西两条运输线的北段
IND_ROADS = [n2(N017_ROAD_IND_LINE), n2(N017_ROAD_WAREHOUSE_SPUR), n2([for (q = N017_ROAD_WEST_LINE) if (q[1] > 150) q]),
             n2([for (q = N017_ROAD_EAST_LINE) if (q[1] > 150) q])];
IND_BLOCKS = [for (j = [0 : 14]) for (i = [0 : 16])
    let (k = j * 17 + i, x = -236 + i * 27 + we_rndr(k * 5 + 1, -3, 3), y = 206 + j * 28 + we_rndr(k * 5 + 2, -3, 3))
    if (norm([x, y]) > 226 && nw_rect_clear(x, y, 11)
        && min([for (r = IND_ROADS) nw_droad([x, y], r)]) > 19)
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
// 这些标记件和共用站点建筑（加油岛、地表站、装车溜槽、综合仓库）在 kit_wandering_haul.scad。
// ============================================================================

// ---- 西脊观测站：高海拔抗风观测主舱 + 气密入户平台 + 16 m 格构雷达塔（合同 ridge_station 完成后亮灯开放加油） ----
module nw_ridge_station()
{
    gk_flatten()
    {
        // 1. 崖脊观测主舱（深扎防冻混凝土基础 + 钢平台 + 圆角装甲舱 + 环绕式倾斜观察窗 + 气密入户梯 + 气象桅杆）
        translate([-6, 5, 0])
        {
            we_m_conc(we_CONCD(), s = 2.6)
            {
                translate([0, 0, -1.6]) we_slab([10.4, 7.8, 2.3]);
                // 扶壁支墩（防崖脊强风）
                for (sx = [-4.6, 0, 4.6], sy = [-3.6, 3.6])
                    translate([sx, sy, 0.7]) we_slab([0.9, 0.9, 1.1]);
            }
            // 主装甲观测舱壳（错缝极地钢板 + 救援橙识别腰带 + 屋顶防雪檐）
            we_m_plate([0.34, 0.37, 0.41], s = 2.2, rows = 2, cols = 3, chip = 0.06, frost = 0.10, seed = 401)
            {
                translate([0, 0, 2.65]) gk_round_box([9.4, 6.8, 3.9], r = 0.14, segs = 2);
                translate([0, 0, 4.68]) gk_round_box([10.0, 7.4, 0.34], r = 0.06, segs = 1);
                // 屋顶设备间与能源舱（电池与供暖核心）
                translate([-2.4, 1.1, 5.25]) gk_round_box([3.2, 2.6, 1.05], r = 0.08, segs = 1);
                // 西侧电池/燃料补给柜
                translate([-5.0, -0.6, 1.95]) gk_round_box([0.9, 3.0, 2.2], r = 0.05, segs = 1);
            }
            we_m_plate(we_TANKER(), s = 1.6, rows = 1, cols = 3, chip = 0.06, frost = 0.03, seed = 403)
                translate([0, 0, 1.25]) we_boxc([9.52, 6.92, 0.42]);
            // 南侧宽景观测窗钢框 + 4 根竖挺 + 上方防雪遮阳眉
            we_m_metal([0.12, 0.13, 0.15], r = 0.45)
            {
                translate([0, -3.44, 2.85]) we_win_frame(w = 6.9, h = 1.32, depth = 0.22, bar = 0.14);
                for (x = [-2.2, -0.75, 0.75, 2.2])
                    translate([x, -3.45, 2.85]) we_boxc([0.10, 0.20, 1.18]);
                translate([0, -3.72, 3.60]) rotate([18, 0, 0]) we_boxc([7.2, 0.65, 0.10]);
                // 东侧气密防爆门 + 门前钢格栅踏步平台
                translate([4.72, -0.5, 1.95]) we_boxc([0.16, 1.35, 2.4]);
                translate([5.55, -0.5, 0.65]) we_boxc([1.5, 2.2, 0.14]);
                translate([6.35, -0.5, 0.32]) we_boxc([0.6, 2.2, 0.14]);
                // 屋顶风速仪气象架 + 烟囱
                translate([2.6, -1.2, 4.85]) cylinder(r = 0.07, h = 3.2, $fn = 6);
                translate([2.6, -1.2, 7.5]) we_boxc([1.6, 0.08, 0.08]);
                translate([2.6, -1.2, 6.8]) we_boxc([0.08, 1.4, 0.08]);
            }
            we_m_paint(we_HAZARD())
            {
                for (sy = [-1.55, 0.55])
                {
                    translate([6.25, sy, 1.15]) cylinder(r = 0.03, h = 1.0, center = true, $fn = 5);
                    we_link([4.75, sy, 1.65], [6.25, sy, 1.65], 0.03, 5);
                }
            }
            we_m_glass()
                translate([0, -3.44, 2.85]) we_boxc([6.6, 0.04, 1.04]);
            we_m_heat(1.4, seed = 405)
                translate([-2.8, 1.2, 5.75]) cylinder(r = 0.18, h = 1.85, $fn = 10);
            we_m_snow(we_SNOW(), s = 2.0)
            {
                translate([0.6, 0.4, 4.92]) scale([4.3, 3.1, 0.22]) sphere(r = 1, $fn = 10);
                translate([0, 4.2, 0]) scale([5.2, 2.0, 1.2]) sphere(r = 1, $fn = 10);
            }
        }

        // 2. 16 m 四腿收分格构雷达塔 + 顶检修平台护栏 + 凹面抛物面雷达碟（带背筋与三脚馈源）
        translate([4, 6, 0])
        {
            we_m_conc(we_CONC(), s = 2.0)
                translate([0, 0, -1.2]) we_slab([4.2, 4.2, 1.8]);
            we_m_plate([0.22, 0.25, 0.28], s = 2.4, rows = 3, cols = 1, chip = 0.08, frost = 0.12, seed = 407)
            {
                for (sx = [-1, 1], sy = [-1, 1])
                    we_link([sx * 1.45, sy * 1.45, 0.5], [sx * 0.55, sy * 0.55, 15.2], 0.14, 5);
                for (j = [0 : 4])
                {
                    z0 = 0.6 + j * 2.9;
                    z1 = z0 + 2.9;
                    r0 = 1.45 - (z0 - 0.5) / 14.7 * 0.90;
                    r1 = 1.45 - (z1 - 0.5) / 14.7 * 0.90;
                    translate([0, 0, z1]) we_frame_rect(w = r1 * 2 + 0.2, d = r1 * 2 + 0.2, bar = 0.14, h = 0.14);
                    for (sy = [-1, 1]) we_link([-r0, sy * r0, z0], [r1, sy * r1, z1], 0.06, 4);
                    for (sx = [-1, 1]) we_link([sx * r0, -r0, z0], [sx * r1, r1, z1], 0.06, 4);
                }
                // 顶检修台与方位转座
                translate([0, 0, 15.2]) cylinder(r = 1.75, h = 0.28, $fn = 12);
                translate([0, 0, 15.48]) cylinder(r1 = 0.55, r2 = 0.42, h = 1.15, $fn = 10);
            }
            we_m_paint(we_HAZARD())
            {
                translate([0, 0, 16.25]) rotate_extrude($fn = 12) translate([1.68, 0, 0]) square([0.07, 0.07], center = true);
                for (k = [0 : 5])
                    rotate([0, 0, k * 60]) translate([1.68, 0, 15.80]) cylinder(r = 0.035, h = 0.95, center = true, $fn = 4);
            }
            // 凹面极地雷达抛物面碟（双层错阶 + 背筋 + 三脚架中心馈源）
            translate([0, 0, 16.95]) rotate([0, 38, 0])
            {
                we_m_plate([0.74, 0.77, 0.80], s = 1.6, rows = 1, cols = 2, chip = 0.04, frost = 0.06, seed = 409)
                {
                    cylinder(r1 = 0.35, r2 = 2.45, h = 0.72, $fn = 18);
                    translate([0, 0, 0.65]) rotate_extrude($fn = 18) translate([2.42, 0, 0]) square([0.14, 0.18], center = true);
                }
                we_m_metal([0.32, 0.34, 0.37], r = 0.4)
                {
                    for (k = [0 : 2])
                        rotate([0, 0, k * 120]) we_link([2.1, 0, 0.65], [0, 0, 2.05], 0.045, 5);
                    translate([0, 0, 2.05]) cylinder(r = 0.22, h = 0.32, center = true, $fn = 10);
                }
            }
        }
        // 连接主舱与雷达塔的架空电缆桥架
        we_m_grime([0.14, 0.15, 0.17], s = 1.0)
            we_link([-1.3, 5.5, 2.4], [3.0, 6.0, 2.4], 0.14, 6);
    }
}

module nw_ridge_lit(collision = "none")
{
    gk_flatten()
    {
        // 主舱温暖室内窗光 + 门顶工作灯 + 雷达塔航空红灯 + 四角带装甲墩的冰蓝导航桩
        we_m_emit(we_LAMP_WARM(), e = 18.0)
            translate([-6, 1.62, 2.85]) we_boxc([6.5, 0.06, 1.00]);
        translate([-1.25, 4.5, 3.4]) we_flood_lamp(w = 0.65, h = 0.20, depth = 0.16, c = we_LAMP_WARM(), e = 18.0);
        translate([4, 6, 19.2]) we_beacon_lamp(r = 0.36, c = we_LAMP_RED(), e = 26.0);
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * 11, sy * 9, 0])
            {
                we_m_grime([0.16, 0.17, 0.19], s = 1.0)
                {
                    cylinder(r = 0.34, h = 0.95, $fn = 8);
                    translate([0, 0, 1.65]) cylinder(r = 0.32, h = 0.12, $fn = 8);
                }
                we_m_emit(we_FLINT_GLW(), e = 18.0)
                    translate([0, 0, 0.95]) cylinder(r = 0.22, h = 0.70, $fn = 8);
            }
    }
}

// ---- 西线断桥：塌落的旧冰桥（南半跨斜插沟底，北半跨斜靠北岸）与新建重载华伦钢桁梁桥；局部 +X = 北 ----
// 严格保持南北两跨黑冰坡面几何与沟底中线通畅，确保 nextwandering-haul 第 8 段下沟+绞盘爬出一次通过！
module nw_bridge_wreck(length = 64, depth = 7)
{
    sa = atan2(depth - 0.4, length * 0.5);
    sl = norm([length * 0.5, depth - 0.4]) + 1.0;
    nr = length * 0.4 - 2;
    na = atan2(depth - 0.2, nr);
    nl = norm([nr, depth - 0.2]) + 1.5;
    gk_flatten()
    {
        // 南北两跨坍塌黑冰桥面（与原版完全一致的可行车顶面）
        we_m_ice(we_ICE(), s = 4.0)
        {
            translate([-length * 0.5, 0, 0]) rotate([0, sa, 0]) translate([sl * 0.5, 0, -0.45]) we_boxc([sl, 11.6, 0.9]);
            translate([length * 0.5 - 2, 0, -0.6]) rotate([0, -na, 0]) translate([-nl * 0.5, 0, -0.45]) we_boxc([nl, 11.6, 0.9]);
        }
        // 桥底断裂的混凝土纵梁 + 残存混凝土防撞护栏 + 倒伏在通道两侧之外的残墩 + 带八字翼墙的破损两岸桥台
        we_m_conc(we_CONC(), s = 3.6)
        {
            translate([-length * 0.5, 0, 0]) rotate([0, sa, 0])
            {
                translate([sl * 0.48, 0, -1.25]) we_boxc([sl * 0.95, 9.6, 0.75]);
                translate([sl * 0.35, 5.85, 0.55]) we_boxc([sl * 0.70, 0.55, 0.92]);
                translate([sl * 0.18, -5.85, 0.55]) we_boxc([sl * 0.36, 0.55, 0.92]);
            }
            translate([length * 0.5 - 2, 0, -0.6]) rotate([0, -na, 0])
            {
                translate([-nl * 0.48, 0, -1.25]) we_boxc([nl * 0.95, 9.6, 0.75]);
                translate([-nl * 0.32, -5.85, 0.50]) we_boxc([nl * 0.62, 0.55, 0.92]);
                translate([-nl * 0.16, 5.85, 0.50]) we_boxc([nl * 0.32, 0.55, 0.92]);
            }
            // 倒在沟底两侧、桥宽之外（|y| >= 10.5）：严格不挡中央深雪车道
            translate([-3, 10.5, -depth + 0.4]) rotate([0, 78, 20]) we_boxc([2.2, 2.2, 8]);
            translate([4, -10.5, -depth + 0.2]) rotate([10, 84, -14]) we_boxc([2.2, 2.2, 7]);
            // 两岸桥台与八字挡土翼墙
            for (sx = [-1, 1])
            {
                translate([sx * (length * 0.5 + 1.5), 0, -4.5]) we_boxc([3.6, 13.4, 9.0]);
                for (sy = [-1, 1])
                    translate([sx * (length * 0.5 + 3.2), sy * 7.8, -2.5]) rotate([0, 0, sx * sy * 22]) we_boxc([4.5, 0.9, 5.2]);
            }
        }
        // 断口处裸露弯曲的锈蚀钢筋束 + 桥底断钢纵梁与歪斜护栏立柱（严格置于桥面下侧或护栏外缘，不侵入中央行车道）
        we_m_grime([0.16, 0.12, 0.09], s = 1.2)
        {
            translate([-length * 0.5, 0, 0]) rotate([0, sa, 0])
            {
                for (sy = [-4.4, -2.2, 0, 2.2, 4.4])
                    translate([sl * 0.96, sy, -0.65]) rotate([0, 82 + sy * 2, sy * 4]) cylinder(r = 0.075, h = 2.6, $fn = 5);
                for (sy = [-4.6, 4.6])
                    translate([sl * 0.92, sy, -1.25]) rotate([0, 12, sy * 2]) we_boxc([3.2, 0.42, 0.52]);
                for (dx = [4, 10, 16, 22])
                    translate([dx, 5.85, 1.15]) rotate([6, dx * 0.6, 0]) we_boxc([0.14, 0.14, 0.62]);
                translate([sl * 0.70, 5.85, 0.82]) rotate([14, 24, 8]) we_boxc([2.4, 0.16, 0.18]);
            }
            translate([length * 0.5 - 2, 0, -0.6]) rotate([0, -na, 0])
            {
                for (sy = [-4.2, -2.0, 0.2, 2.4, 4.4])
                    translate([-nl * 0.95, sy, -0.65]) rotate([0, -80 + sy * 2, sy * 3]) cylinder(r = 0.075, h = 2.5, $fn = 5);
                for (sy = [-4.6, 4.6])
                    translate([-nl * 0.91, sy, -1.25]) rotate([0, -10, sy * 2]) we_boxc([3.0, 0.42, 0.52]);
                for (dx = [-4, -10, -16])
                    translate([dx, -5.85, 1.10]) rotate([-8, dx * 0.5, 0]) we_boxc([0.14, 0.14, 0.60]);
            }
        }
    }
}

module nw_bridge_closed(length = 64, collision = "none")
{
    // 两岸路肩便携式封路警示架与双红闪灯（collision = "none"，放在 sy = ±6.5 不挡行车道）
    gk_flatten()
    {
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (length * 0.5 + 4), sy * 6.6, 0])
            {
                we_m_grime([0.14, 0.15, 0.16], s = 1.0)
                {
                    for (dy = [-0.65, 0.65])
                    {
                        we_link([-0.45, dy, 0], [0, dy, 1.45], 0.05, 5);
                        we_link([ 0.45, dy, 0], [0, dy, 1.45], 0.05, 5);
                    }
                    translate([0, 0, 1.45]) we_boxc([0.14, 1.45, 0.12]);
                }
                we_m_hazard(0.45)
                {
                    translate([0, 0, 1.12]) we_boxc([0.10, 1.65, 0.34]);
                    translate([0, 0, 0.62]) we_boxc([0.10, 1.55, 0.24]);
                }
                translate([0, 0, 1.52]) we_beacon_lamp(r = 0.20, c = we_LAMP_RED(), e = 22.0);
            }
    }
}

// 重载极地模块化华伦钢桁梁新桥（deck = true）：严格保持平直 z = 0 顶面与两岸齐平；
//   高大箱形钢桁架 + 节点夹板 + 高净空顶部风撑龙门（z = 6.2 m，CN171 高 4.1 m 毫无干涉）+ 破冰锥形桥墩 + 航行警示灯
module nw_steel_bridge(length = 64, depth = 7, deck = true)
{
    gk_flatten()
    {
        // 桥面混凝土承重板（顶面 z = 0 与两岸路面齐平）+ 压实雪道面 + 伸缩缝钢板 + 桥底横梁
        we_m_conc(we_CONCD(), s = 3.2)
            translate([0, 0, -0.45]) we_boxc([length + 6, 11.4, 0.90]);
        we_m_snow([0.42, 0.45, 0.50], s = 3.0)
            translate([0, 0, 0.02]) we_boxc([length + 5.6, 9.6, 0.06]);
        we_m_grime([0.15, 0.16, 0.18], s = 1.8)
        {
            for (sx = [-length * 0.5, length * 0.5])
                translate([sx, 0, 0.03]) we_boxc([0.45, 10.6, 0.05]);
            for (x = [-length * 0.46 : length / 9 : length * 0.47])
                translate([x, 0, -1.15]) we_boxc([0.48, 11.6, 0.55]);
            // 桥面内侧防撞波纹护栏
            for (sy = [-5.05, 5.05])
                translate([0, sy, 0.72]) we_boxc([length + 4.0, 0.16, 0.34]);
        }
        // 两侧重载铆接对称 10 节华伦钢桁梁（高 5.85 m，首尾内收斜门架 + 节点夹板 + 精确落点顶部抗风龙门）
        //   span = length - 4（60 m，x = -30..+30），bay = span / 10（6 m）：
        //   k = 0 从 -30 斜升至 -24，k = 9 从 +24 斜降至 +30，上弦精确贯通 [-24, +24]，零悬臂穿帮！
        span = length - 4.0;
        bay = span / 10.0;
        top_x = span * 0.5 - bay;
        we_m_plate([0.46, 0.30, 0.07], s = 2.6, rows = 2, cols = 4, chip = 0.10, frost = 0.05, seed = 411)
        {
            for (sy = [-5.5, 5.5])
            {
                // 下弦工字大梁 + 严格落于首尾顶节点的上弦工字大梁
                translate([0, sy, 0.28]) we_boxc([span + 1.4, 0.56, 0.52]);
                translate([0, sy, 5.85]) we_boxc([top_x * 2 + 0.9, 0.56, 0.52]);
                // 10 节严格对称华伦斜腹杆 + 每个上下节点的铆接钢夹板
                for (k = [0 : 9])
                {
                    x0 = -span * 0.5 + k * bay;
                    x1 = x0 + bay;
                    up = (k % 2 == 0);
                    we_link([x0, sy, up ? 0.30 : 5.85], [x1, sy, up ? 5.85 : 0.30], 0.22, 6);
                    translate([x0, sy, up ? 0.45 : 5.75]) we_boxc([0.95, 0.66, 0.85]);
                }
                // 北端下弦末节点夹板 + 全部 5 个上弦节点对应的竖向吊杆
                translate([span * 0.5, sy, 0.45]) we_boxc([0.95, 0.66, 0.85]);
                for (k = [0 : 4])
                {
                    ux = -top_x + k * (2 * bay);
                    we_link([ux, sy, 0.35], [ux, sy, 5.80], 0.15, 5);
                }
            }
            // 顶部高净空横向抗风联结横梁与斜腋撑（精确落在 5 个上弦节点 ux = -24, -12, 0, +12, +24，底面 z >= 5.95 m）
            for (k = [0 : 4])
            {
                bx = -top_x + k * (2 * bay);
                translate([bx, 0, 6.25]) we_boxc([0.55, 11.5, 0.48]);
                for (sy = [-1, 1])
                    we_link([bx, sy * 5.4, 4.95], [bx, sy * 3.85, 6.22], 0.16, 4);
            }
            // 顶面 4 跨平联交叉风撑
            for (k = [0 : 3])
            {
                bx0 = -top_x + k * (2 * bay);
                bx1 = bx0 + 2 * bay;
                we_link([bx0, -5.4, 6.25], [bx1,  5.4, 6.25], 0.13, 4);
                we_link([bx0,  5.4, 6.25], [bx1, -5.4, 6.25], 0.13, 4);
            }
        }
        // 桥头端下弦基墩黄黑限宽警示护套（紧贴端节点 x = ±30）
        we_m_hazard(0.7)
            for (sx = [-1, 1], sy = [-5.5, 5.5])
                translate([sx * (span * 0.5), sy, 0.95]) we_boxc([1.05, 0.72, 1.35]);
        // 破冰锥形双混凝土桥墩 + 两岸带翼墙桥台
        we_m_conc(we_CONC(), s = 3.6)
        {
            for (sx = [-0.22, 0.22])
            {
                translate([sx * length, 0, -(depth + 2.2) * 0.5 - 0.8]) we_boxc([2.6, 8.8, depth + 2.2]);
                // 上下游尖角破冰分水锥
                for (sy = [-4.6, 4.6])
                    translate([sx * length, sy, -(depth + 2.2) * 0.5 - 0.8]) cylinder(r = 1.45, h = depth + 1.8, center = true, $fn = 6);
                translate([sx * length, 0, -1.25]) we_boxc([3.2, 11.4, 0.9]);
            }
            for (sx = [-1, 1])
            {
                translate([sx * (length * 0.5 + 1.5), 0, -4.5]) we_boxc([3.6, 13.4, 9.0]);
                for (sy = [-1, 1])
                    translate([sx * (length * 0.5 + 3.2), sy * 7.8, -2.5]) rotate([0, 0, sx * sy * 22]) we_boxc([4.5, 0.9, 5.2]);
            }
        }
        // 桥头龙门顶四角带护笼暖橙示宽航标灯（精确落在首尾顶节点 x = ±top_x）+ 顶梁向下桥面照明灯
        for (sx = [-1, 1], sy = [-5.5, 5.5])
            translate([sx * top_x, sy, 6.15]) we_beacon_lamp(r = 0.24, c = we_LAMP_WARM(), e = 18.0);
        for (x = [-2 * bay, 0, 2 * bay])
            translate([x, 0, 5.95]) rotate([0, 90, 0]) we_flood_lamp(w = 0.52, h = 1.35, depth = 0.20, c = we_LAMP_WARM(), e = 16.0);
    }
}

// ---- E2 电塔：倒塌的电塔（向东倒，不压东线路面，关闭独立塔腿混凝土墩避免浮空）+ 崩裂地脚墩 + 扯断的高压电缆 ----
module nw_pylon_down()
{
    translate([0, 0, 2]) rotate([0, 82, 0]) we_prop_pylon(footings = false);
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.0)
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 3.35, sy * 3.35, -0.2]) rotate([sx * 11, sy * 8, 0]) we_slab([1.5, 1.5, 1.1]);
        we_m_grime([0.14, 0.15, 0.17], s = 1.0)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 3.35, sy * 3.35, 0.95]) rotate([sx * 24, sy * 20, 0]) we_boxc([0.42, 0.42, 0.9]);
            // 扯断散落雪地上的弯曲高压导线（gk_sweep 自然弧度）
            gk_sweep([[11, -5.2, 0.35], [4, -2.0, 0.12], [-2, 4.2, 0.24], [-8, 8.5, 0.15]], 0.055, fn = 5, cap = "flat");
            gk_sweep([[15, -2.5, 0.30], [7, 1.8, 0.14], [1, 7.2, 0.22], [-5, 12.0, 0.14]], 0.055, fn = 5, cap = "flat");
            gk_sweep([[18, 1.2, 0.28], [10, 5.5, 0.14], [2, 10.5, 0.20], [-6, 15.2, 0.12]], 0.055, fn = 5, cap = "flat");
        }
    }
}

// 东线高压线的一档导线：横担沿各塔的 arm 方向（与线路垂直），四根导线挂在横担两端的绝缘子串下
module nw_power_span(a, ta, b, tb, sag = 3.2, collision = "none")
{
    gk_flatten()
        we_m_steel([0.12, 0.13, 0.14], s = 1.0)
            for (c = [[-5.0, 16.3], [5.0, 16.3], [-3.7, 20.7], [3.7, 20.7]])
            {
                pa = a + [c[0] * cos(ta), c[0] * sin(ta), c[1]];
                pb = b + [c[0] * cos(tb), c[0] * sin(tb), c[1]];
                for (i = [0 : 7])
                {
                    t0 = i / 8;
                    t1 = (i + 1) / 8;
                    we_link(pa + (pb - pa) * t0 - [0, 0, 4 * sag * t0 * (1 - t0)],
                            pa + (pb - pa) * t1 - [0, 0, 4 * sag * t1 * (1 - t1)], 0.09, 4);
                }
            }
}

// ---- 冰封旧城（OLD-TOWN）：地下城迁移前的地表小镇，半埋在雪里；镇口地下城避难所还有人值守 ----
// 半埋的旧居民楼：雪面以上露出 2-5 层，带混凝土角柱、挑出阳台窗台、屋顶女儿墙与楼梯间、折断钢筋（破损楼）、经典旧时代鱼骨电视天线
module nw_buried_block(seed = 1, winch = true)
{
    w = we_rndr(seed, 18, 26);
    d = we_rndr(seed + 1, 10, 12.5);
    hh = (2 + we_rnd(seed + 2, 4)) * 3.0;
    broken = we_rnd(seed + 3, 3) == 0;
    dh = min(hh * 0.6, 4.5);
    gk_flatten()
    {
        we_m_facade(we_rnd(seed + 4, 2) == 0 ? [0.30, 0.27, 0.24] : [0.24, 0.26, 0.29], s = 12, floors = 4, bays = 4,
                    seed = we_rnd(seed + 5, 4))
            translate([0, 0, -3]) difference()
            {
                we_slab([w, d, hh + 3]);
                if (broken)
                    translate([w * 0.36, 0, hh + 3]) rotate([0, 30, 14]) we_boxc([w * 0.5, d * 1.6, 7]);
            }
        // 建筑立面立体层次：四角混凝土壁柱 + 挑出层间阳台板 + 屋顶女儿墙 + 楼梯间机房
        we_m_conc(we_CONC(), s = 3.6)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                if (!(broken && sx > 0))
                    translate([sx * (w * 0.5 - 0.15), sy * (d * 0.5 - 0.15), hh * 0.5 - 1.0]) we_boxc([0.65, 0.65, hh + 2.0]);
            // 南立面（背风面）两排挑出老式生活阳台 + 栏板
            for (z = [3.0 : 3.0 : hh - 2.5])
                for (bx = [-w * 0.28, w * 0.12])
                    if (!(broken && bx > 0 && z > hh - 4.5))
                    {
                        translate([bx, -d * 0.5 - 0.55, z]) we_boxc([4.2, 1.15, 0.22]);
                        translate([bx, -d * 0.5 - 1.05, z + 0.52]) we_boxc([4.2, 0.14, 0.92]);
                    }
            // 未坍塌屋顶女儿墙 + 电梯/楼梯出屋面小房
            if (!broken)
            {
                translate([0, 0, hh + 0.45]) we_frame_rect(w = w + 0.25, d = d + 0.25, bar = 0.42, h = 0.90);
                translate([-w * 0.22, 0, hh]) we_slab([4.2, 3.8, 2.8]);
            }
        }
        we_m_snow(we_SNOW(), s = 4.0)
        {
            // 屋面积雪（塌角那头留空）+ 阳台积雪枕
            translate([broken ? -w * 0.13 : 0, 0, hh]) we_boxc([broken ? w * 0.72 : w * 0.94, d * 0.94, 0.65]);
            if (!broken)
                translate([-w * 0.22, 0, hh + 2.85]) we_boxc([4.3, 3.9, 0.35]);
            // 迎风雪坡
            hull()
            {
                translate([0, d * 0.5, -0.5]) we_slab([w * 1.02, 0.6, dh + 0.5]);
                translate([0, d * 0.5 + dh * 2.4, -0.6]) we_slab([w * 1.2, 0.6, 0.5]);
            }
        }
        we_m_snow(we_SNOWD(), s = 4.0)
            translate([0, -d * 0.5 - 1.2, 0]) scale([w * 0.55, 3.0, 1.1]) sphere(r = 1.0, $fn = 10);
        // 屋顶旧时代铁皮水箱 + 鱼骨电视天线 + 破损楼断口露出的弯曲钢筋
        we_m_grime([0.16, 0.17, 0.19], s = 1.2)
        {
            translate([-w * 0.32, d * 0.18, hh]) cylinder(r = 0.055, h = 3.8, $fn = 5);
            for (dz = [2.4, 2.9, 3.4])
                translate([-w * 0.32, d * 0.18, hh + dz]) we_boxc([2.2 - (dz - 2.4) * 0.9, 0.05, 0.05]);
            if (!broken)
                translate([w * 0.25, -d * 0.15, hh + 0.6]) cylinder(r = 0.85, h = 1.6, $fn = 10);
            if (broken)
                for (k = [0 : 4])
                    translate([w * 0.15 + k * 0.7, we_rndr(seed + k, -d * 0.35, d * 0.35), hh - 0.8])
                        rotate([we_rndr(seed + k, -20, 20), 48 + k * 5, 0]) cylinder(r = 0.045, h = 2.0, $fn = 4);
        }
    }
}

// 镇中心钟楼（旧城地标：指针永远停在地表撤离那天）：风化红砖砌体 + 冻石隅石角柱与檐口 + 拱框钟亭与青铜大钟 +
//   12 刻度雕花铁框四面表盘 + 铜绿起脊四坡尖顶与避雷铁尖 + 风雪堆
module nw_bell_tower(winch = true)
{
    gk_flatten()
    {
        // 主砖砌塔身与钟亭四柱（多孔红砖印花）
        we_m_brick([0.38, 0.24, 0.20], s = 1.8)
        {
            translate([0, 0, -2.0]) we_slab([5.6, 5.6, 17.8]);
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * 2.25, sy * 2.25, 16.0]) we_slab([1.1, 1.1, 4.4]);
        }
        // 冻石基座裙台、四角石隅柱、三道雕饰石檐口与钟亭石栏杆
        we_m_conc([0.35, 0.36, 0.38], s = 2.6)
        {
            translate([0, 0, -1.8]) we_slab([6.4, 6.4, 3.8]);
            // 四角凹凸交替石隅块（quoins）
            for (sx = [-1, 1], sy = [-1, 1], z = [2.4 : 1.6 : 14.4])
                translate([sx * 2.75, sy * 2.75, z]) we_boxc([0.55, 0.55, 0.88]);
            // 三层石檐口线脚
            translate([0, 0, 9.6]) we_slab([6.15, 6.15, 0.36]);
            translate([0, 0, 15.5]) we_slab([6.45, 6.45, 0.52]);
            translate([0, 0, 20.3]) we_slab([6.35, 6.35, 0.65]);
            // 钟亭四周石护栏矮墙 + 顶过梁
            translate([0, 0, 16.55]) we_frame_rect(w = 5.4, d = 5.4, bar = 0.42, h = 1.05);
            translate([0, 0, 19.85]) we_frame_rect(w = 5.4, d = 5.4, bar = 0.45, h = 0.55);
        }
        // 四面深凹玻璃条窗（塔身中下段竖长采光缝）
        we_m_metal([0.11, 0.12, 0.14], r = 0.5)
            for (k = [0 : 3])
                rotate([0, 0, k * 90]) translate([2.84, 0, 6.2]) rotate([0, 0, 90]) we_win_frame(w = 1.1, h = 3.4, depth = 0.14, bar = 0.12);
        we_m_glass()
            for (k = [0 : 3])
                rotate([0, 0, k * 90]) translate([2.82, 0, 6.2]) we_boxc([0.04, 0.88, 3.16]);

        // 氧化铜绿四坡尖顶（带 4 条角脊铜筋 + 顶部球饰与铁避雷针）
        we_m_plate([0.18, 0.31, 0.27], s = 2.2, rows = 3, cols = 2, chip = 0.05, frost = 0.14, seed = 421)
        {
            translate([0, 0, 20.95]) rotate([0, 0, 45]) cylinder(r1 = 4.65, r2 = 0.14, h = 7.1, $fn = 4);
            for (k = [0 : 3])
                rotate([0, 0, k * 90 + 45]) we_link([4.6, 0, 20.95], [0.1, 0, 28.05], 0.12, 5);
        }
        we_m_grime([0.14, 0.15, 0.16], s = 1.0)
        {
            translate([0, 0, 27.9]) cylinder(r = 0.24, h = 0.4, $fn = 8);
            translate([0, 0, 28.1]) sphere(r = 0.26, $fn = 10);
            translate([0, 0, 28.2]) cylinder(r1 = 0.07, r2 = 0.025, h = 2.6, $fn = 6);
            // 钟亭内悬钟横木大梁
            translate([0, 0, 19.15]) we_boxc([5.2, 0.38, 0.42]);
        }
        // 钟亭内精细铸青铜大钟（钟冠 + 钟腰 + 外撇钟口唇边 + 钟舌）
        we_m_metal([0.46, 0.35, 0.19], r = 0.42)
        {
            translate([0, 0, 17.55]) cylinder(r1 = 0.92, r2 = 0.50, h = 1.35, $fn = 16);
            translate([0, 0, 17.15]) cylinder(r1 = 1.18, r2 = 0.92, h = 0.42, $fn = 16);
            translate([0, 0, 18.90]) cylinder(r = 0.34, h = 0.32, $fn = 10);
            translate([0, 0, 17.02]) sphere(r = 0.22, $fn = 8);
        }
        // 四面精细表盘：深铁浮雕外框环 + 米白旧珐琅表盘 + 12 整点刻度 + 永远停在撤离时刻的指针
        for (k = [0 : 3])
            rotate([0, 0, k * 90])
            {
                we_m_grime([0.13, 0.14, 0.15], s = 0.8)
                    translate([2.84, 0, 12.6]) rotate([0, 90, 0]) rotate_extrude($fn = 20)
                        translate([1.36, 0, 0]) square([0.16, 0.18], center = true);
                gk_material([0.62, 0.61, 0.56], roughness = 0.82, metalness = 0.0)
                    translate([2.81, 0, 12.6]) rotate([0, 90, 0]) cylinder(r = 1.30, h = 0.09, $fn = 20);
                we_m_grime([0.10, 0.10, 0.11], s = 0.6)
                {
                    // 12 整点刻度条
                    for (h_i = [0 : 11])
                        translate([2.89, 0, 12.6]) rotate([h_i * 30, 0, 0]) translate([0, 0, 1.06])
                            we_boxc([0.05, h_i % 3 == 0 ? 0.11 : 0.06, h_i % 3 == 0 ? 0.26 : 0.16]);
                    // 停住的时针、分针与中心轴帽
                    translate([2.92, 0, 12.6]) rotate([-62, 0, 0]) translate([0, 0, 0.44]) we_boxc([0.06, 0.12, 0.92]);
                    translate([2.93, 0, 12.6]) rotate([28, 0, 0]) translate([0, 0, 0.30]) we_boxc([0.06, 0.16, 0.64]);
                    translate([2.94, 0, 12.6]) rotate([0, 90, 0]) cylinder(r = 0.12, h = 0.08, center = true, $fn = 10);
                }
            }
        we_m_snow(we_SNOW(), s = 3.0)
        {
            translate([0, 0, 16.05]) we_boxc([6.4, 6.4, 0.34]);
            translate([0, 0, 20.98]) we_boxc([6.2, 6.2, 0.28]);
            translate([0, 3.6, 0]) scale([5.0, 3.6, 1.8]) sphere(r = 1.0, $fn = 10);
        }
    }
}

// 旧路灯：冻歪的铸铁带座灯柱 + 弧形鹅颈灯臂 + 眼镜蛇头灯壳与雪帽（灯早已熄灭）
module nw_street_lamp(seed = 1, collision = "none")
{
    gk_flatten()
        rotate([we_rndr(seed, -9, 9), we_rndr(seed + 1, -6, 6), 0])
        {
            we_m_grime([0.16, 0.17, 0.19], s = 1.2)
            {
                translate([0, 0, -1.0]) cylinder(r1 = 0.26, r2 = 0.18, h = 1.65, $fn = 8);
                translate([0, 0, 0.60]) cylinder(r1 = 0.13, r2 = 0.075, h = 5.4, $fn = 8);
                gk_sweep([[0, 0, 5.85], [0.35, 0, 6.28], [0.85, 0, 6.42], [1.32, 0, 6.36]], 0.048, fn = 6, cap = "flat");
                translate([1.45, 0, 6.34]) gk_round_box([0.78, 0.34, 0.20], r = 0.04, segs = 1);
            }
            we_m_glass()
                translate([1.48, 0, 6.23]) we_boxc([0.56, 0.24, 0.05]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([1.45, 0, 6.47]) scale([0.36, 0.16, 0.06]) sphere(r = 1, $fn = 8);
        }
}

// 地下城 7 号口避难所（旧城仍有人值守的给养入口）：重装甲混凝土防爆掩体 + 斜挑防雪檐 + 带转轮锁闩与 "07" 编号的
//   气密防爆金库大门 + 双核生化防冻进风井 + 备用柴油机箱 + 防撞桩与带罩门灯
module nw_shelter(winch = true)
{
    gk_flatten()
    {
        // 主防爆现浇混凝土掩体（双侧斜扶壁 + 突出防雪门廊 + 顶挡雪檐）
        we_m_conc(we_CONC(), s = 3.0)
        {
            translate([0, -1.0, -0.6]) we_slab([10.4, 7.2, 4.4]);
            translate([0, 3.0, -0.6]) we_slab([6.8, 1.8, 4.2]);
            for (sx = [-5.4, 5.4], sy = [-3.0, 0.5])
                translate([sx, sy, 1.5]) rotate([0, sx > 0 ? 12 : -12, 0]) we_boxc([0.9, 1.2, 3.8]);
            // 门廊上方悬挑混凝土挡雪眉
            translate([0, 4.15, 3.65]) rotate([-14, 0, 0]) we_boxc([7.2, 1.35, 0.38]);
        }
        // 深凹装甲防爆金库门（错缝重钢 + 3 道加强锁闩 + 侧重型铰链 + 黄色中央气密手轮 + "07" 门牌）
        we_m_plate(we_STEEL(), s = 1.8, rows = 2, cols = 2, chip = 0.08, frost = 0.16, seed = 431)
            translate([0, 3.88, 1.55]) gk_round_box([4.25, 0.24, 3.05], r = 0.05, segs = 1);
        we_m_grime([0.14, 0.15, 0.17], s = 1.0)
        {
            for (z = [0.65, 1.55, 2.45]) translate([0, 4.02, z]) we_boxc([4.05, 0.10, 0.16]);
            for (z = [0.85, 2.25]) translate([-2.05, 4.02, z]) cylinder(r = 0.12, h = 0.42, center = true, $fn = 8);
            // 屋顶两座防冻核生化换气塔（带百叶罩与排气管）
            for (sx = [-3.2, 3.2])
            {
                translate([sx, -2.8, 3.6]) cylinder(r = 0.42, h = 2.3, $fn = 10);
                translate([sx, -2.8, 5.55]) cylinder(r1 = 0.72, r2 = 0.62, h = 0.55, $fn = 10);
                translate([sx, -2.8, 6.12]) cylinder(r1 = 0.75, r2 = 0.18, h = 0.28, $fn = 10);
            }
            // 掩体西侧备用柴油发电机箱 + 排烟管
            translate([-5.95, -0.8, 0.95]) gk_round_box([1.35, 2.6, 1.75], r = 0.06, segs = 1);
            translate([-6.1, -1.7, 1.8]) cylinder(r = 0.08, h = 1.4, $fn = 8);
        }
        // 中央气密锁紧手轮 + 门框斜纹警示柱 + 入口两根防撞墩
        we_m_paint(we_HAZARD())
        {
            translate([0.75, 4.08, 1.55]) rotate([90, 0, 0]) rotate_extrude($fn = 14)
                translate([0.36, 0, 0]) square([0.06, 0.06], center = true);
            for (a = [0, 60, 120])
                translate([0.75, 4.08, 1.55]) rotate([0, a, 0]) we_boxc([0.72, 0.05, 0.05]);
        }
        we_m_hazard(0.55)
        {
            for (sx = [-2.35, 2.35]) translate([sx, 3.92, 1.55]) we_boxc([0.36, 0.20, 3.12]);
            for (sx = [-3.1, 3.1]) translate([sx, 4.95, 0.55]) cylinder(r = 0.18, h = 1.1, center = true, $fn = 8);
        }
        // 门上立体发光 "07" 地下城 7 号口标识 + 门顶带罩暖灯 + 两侧带笼气密红灯
        we_m_emit(we_LAMP_COLD(), e = 8.0)
            translate([-0.85, 4.03, 2.05]) rotate([90, 0, 180]) linear_extrude(height = 0.05)
                text("07", size = 0.72, halign = "center", valign = "center");
        translate([0, 3.96, 3.30]) rotate([0, 0, 90]) we_flood_lamp(w = 1.45, h = 0.24, depth = 0.18, c = we_LAMP_WARM(), e = 18.0);
        for (sx = [-2.95, 2.95])
            translate([sx, 3.96, 2.60]) rotate([-90, 0, 0]) we_beacon_lamp(r = 0.14, c = we_LAMP_RED(), e = 18.0);
        we_m_snow(we_SNOW(), s = 3.0)
        {
            translate([0, -1.0, 3.85]) we_boxc([10.5, 7.4, 0.45]);
            translate([0, -5.6, 0]) scale([6.0, 2.4, 1.6]) sphere(r = 1.0, $fn = 10);
            for (sx = [-1, 1]) translate([sx * 5.6, -1, 0]) scale([1.8, 4.2, 1.3]) sphere(r = 1.0, $fn = 8);
        }
    }
}

// 码放的物资箱（木条加强军用木箱 + 橙色极地保温箱混放）
module nw_crates(seed = 1, collision = "none")
{
    gk_flatten()
    {
        for (k = [0 : 4 + we_rnd(seed, 3)])
        {
            s = we_rndr(seed * 7 + k, 0.95, 1.55);
            px = (k % 3) * 1.85 - 1.85 + we_rndr(seed + k, -0.2, 0.2);
            py = floor(k / 3) * 1.85 - 0.9;
            pz = k >= 6 ? 1.55 : 0;
            ang = we_rndr(seed * 5 + k, -14, 14);
            translate([px, py, pz]) rotate([0, 0, ang])
            {
                if (k % 3 == 0)
                    we_m_plate(we_TANKER(), s = 0.9, rows = 1, cols = 2, chip = 0.08, frost = 0.04, seed = (seed + k) % 3)
                        translate([0, 0, s * 0.5]) gk_round_box([s, s * 0.85, s * 0.85], r = 0.05, segs = 1);
                else
                {
                    we_m_wood(k % 3 == 1 ? [0.36, 0.27, 0.18] : [0.26, 0.30, 0.22], s = 0.9)
                        we_slab([s, s, s * 0.92]);
                    we_m_grime([0.14, 0.15, 0.16], s = 0.8)
                    {
                        translate([0, 0, s * 0.14]) we_frame_rect(w = s + 0.05, d = s + 0.05, bar = 0.06, h = 0.07);
                        translate([0, 0, s * 0.80]) we_frame_rect(w = s + 0.05, d = s + 0.05, bar = 0.06, h = 0.07);
                    }
                }
            }
        }
        we_m_snow(we_SNOW(), s = 1.5)
            translate([0, 0, 0]) scale([3.4, 2.6, 0.45]) sphere(r = 1.0, $fn = 8);
    }
}

// 无线电桅杆：混凝土墩 + 底部通信机箱 + 红白航空分色三角格构桅 + 检修小台 + 拉线地锚 + 八木与鼓形微波天线
module nw_radio_mast(h = 26, winch = true)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.0)
        {
            translate([0, 0, -0.3]) we_slab([2.2, 2.2, 0.85]);
            for (k = [0 : 2])
                translate([h * 0.42 * cos(k * 120 + 30), h * 0.42 * sin(k * 120 + 30), -0.2]) we_slab([1.1, 1.1, 0.75]);
        }
        // 底部防水通信配电柜
        we_m_plate([0.32, 0.35, 0.38], s = 1.2, rows = 1, cols = 2, chip = 0.06, frost = 0.08, seed = 435)
            translate([-1.35, 0, 1.05]) gk_round_box([0.95, 1.15, 1.45], r = 0.04, segs = 1);
        // 红白分节三角格构桅杆（3 根立柱 + 节间环杆与斜撑）
        for (seg = [0 : 7])
        {
            z0 = 0.5 + seg * (h - 0.5) / 8;
            z1 = 0.5 + (seg + 1) * (h - 0.5) / 8;
            sc = seg % 2 == 0 ? [0.56, 0.16, 0.10] : [0.74, 0.76, 0.78];
            we_m_plate(sc, s = 1.4, rows = 1, cols = 1, chip = 0.05, frost = 0.05, seed = 437 + seg)
                for (k = [0 : 2])
                {
                    a0 = k * 120;
                    a1 = a0 + 120;
                    we_link([0.62 * cos(a0), 0.62 * sin(a0), z0], [0.62 * cos(a0), 0.62 * sin(a0), z1], 0.065, 5);
                    we_link([0.62 * cos(a0), 0.62 * sin(a0), z0], [0.62 * cos(a1), 0.62 * sin(a1), z1], 0.038, 4);
                    we_link([0.62 * cos(a0), 0.62 * sin(a0), z1], [0.62 * cos(a1), 0.62 * sin(a1), z1], 0.042, 4);
                }
        }
        // 拉索 + 顶避雷针 + 双向八木阵列 + 检修小平台
        we_m_grime([0.15, 0.16, 0.18], s = 1.2)
        {
            for (k = [0 : 2], f = [0.45, 0.85])
                we_link([0, 0, h * f], [h * 0.42 * cos(k * 120 + 30), h * 0.42 * sin(k * 120 + 30), 0.45], 0.028, 4);
            translate([0, 0, h]) cylinder(r = 0.055, h = 4.2, $fn = 6);
            translate([0, 0, h - 8.5]) cylinder(r = 1.25, h = 0.16, $fn = 6);
            for (z = [h - 6.2, h - 3.2])
            {
                translate([0, 0, z]) we_boxc([3.4, 0.08, 0.08]);
                for (sx = [-1.4, -0.7, 0.7, 1.4])
                    translate([sx, 0, z]) we_boxc([0.05, 0.85, 0.05]);
            }
        }
        // 鼓形带天线罩微波定向天线（防结冰鼓罩）
        we_m_plate([0.76, 0.78, 0.80], s = 1.2, rows = 1, cols = 2, chip = 0.04, frost = 0.06, seed = 439)
            translate([0.95, 0, h - 7.4]) rotate([0, 90, 0]) cylinder(r1 = 0.45, r2 = 1.15, h = 0.65, $fn = 14);
        we_m_snow([0.84, 0.86, 0.88], s = 1.0)
            translate([1.62, 0, h - 7.4]) rotate([0, 90, 0]) cylinder(r = 1.15, h = 0.08, $fn = 14);
        translate([0, 0, h + 4.1]) we_beacon_lamp(r = 0.28, c = we_LAMP_RED(), e = 24.0);
    }
}

// ---- 冰湖钻探营地（CAMP-LAKE）：湖冰上的地热热泵钻机 + 岸上营地；合同 lake_drill 完成后开钻冒蒸汽 ----
// 冰湖热泵钻机（对标坑内潜孔钻机精度）：翘头重载雪橇底盘 + 18 m 四腿 X 撑黄漆井架（天车滑轮、二层猴台、爬梯、游动滑车、
//   钻杆转盘与热泵保温立管/软管）+ 圆角装甲橙色司钻房（带框倾窗雨刷）+ 瓦楞蓝柴油发电机集装箱（百叶与消音器）+ 钻杆架与黄护栏
module nw_lake_drill(winch = true)
{
    gk_flatten()
    {
        // 1. 重载工字钢翘头大雪橇基座 + 防滑格栅甲板 + 四周黄色安全栏杆 + 警示端杠
        we_m_grime([0.14, 0.15, 0.17], s = 2.0)
        {
            for (sy = [-3.4, 3.4])
            {
                translate([0, sy, 0.25]) we_boxc([14.8, 0.62, 0.50]);
                for (sx = [-1, 1])
                    translate([sx * 7.75, sy, 0.42]) rotate([0, sx * -26, 0]) we_boxc([1.05, 0.62, 0.36]);
            }
            translate([0, 0, 0.72]) we_boxc([15.2, 7.6, 0.44]);
            for (sx = [-7.35, 7.35]) translate([sx, 0, 0.35]) we_boxc([0.65, 7.4, 0.55]);
            // 转盘箱、井口防喷保温套管与游动滑车动力头
            translate([3.0, 0, 1.25]) gk_round_box([2.2, 2.2, 0.65], r = 0.08, segs = 1);
            translate([3.0, 0, 0.0]) cylinder(r = 0.58, h = 1.15, $fn = 12);
            translate([3.0, 0, 9.6]) gk_round_box([0.92, 0.92, 1.45], r = 0.06, segs = 1);
            // 地面热泵循环汇管箱
            translate([-0.2, -2.1, 1.55]) gk_round_box([1.4, 1.6, 1.1], r = 0.06, segs = 1);
        }
        we_m_hazard(0.6)
            for (sx = [-7.65, 7.65]) translate([sx, 0, 0.72]) we_boxc([0.10, 7.2, 0.36]);
        we_m_paint(we_HAZARD())
        {
            // 甲板两侧与前缘安全护栏
            for (sy = [-3.68, 3.68])
            {
                translate([1.8, sy, 1.85]) we_boxc([11.2, 0.07, 0.07]);
                for (x = [-3.5, 0.2, 3.8, 7.2]) translate([x, sy, 1.42]) cylinder(r = 0.035, h = 0.96, center = true, $fn = 5);
            }
            translate([7.45, 0, 1.85]) we_boxc([0.07, 7.4, 0.07]);
        }

        // 2. 18 m 四腿收分 X 撑黄漆钻井井架 + 顶天车双滑轮 + 二层猴台 + 攀爬梯
        we_m_plate(we_HAZARD(), s = 2.0, rows = 3, cols = 1, chip = 0.12, frost = 0.035, seed = 441)
        {
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([3.0 + sx * 2.3, sy * 2.3, 0.95], [3.0 + sx * 0.58, sy * 0.58, 18.2], 0.16, 5);
            for (j = [0 : 5])
            {
                z0 = 1.0 + j * 2.85;
                z1 = z0 + 2.85;
                r0 = 2.3 - (z0 - 0.95) / 17.25 * 1.72;
                r1 = 2.3 - (z1 - 0.95) / 17.25 * 1.72;
                translate([3.0, 0, z1]) we_frame_rect(w = r1 * 2 + 0.24, d = r1 * 2 + 0.24, bar = 0.18, h = 0.18);
                for (sy = [-1, 1])
                {
                    we_link([3.0 - r0, sy * r0, z0], [3.0 + r1, sy * r1, z1], 0.07, 4);
                    we_link([3.0 + r0, sy * r0, z0], [3.0 - r1, sy * r1, z1], 0.07, 4);
                }
                for (sx = [-1, 1])
                {
                    we_link([3.0 + sx * r0, -r0, z0], [3.0 + sx * r1, r1, z1], 0.07, 4);
                    we_link([3.0 + sx * r0, r0, z0], [3.0 + sx * r1, -r1, z1], 0.07, 4);
                }
            }
            // 顶部天车架与二层猴台（z = 11.8 m）
            translate([3.0, 0, 18.35]) gk_round_box([1.85, 1.85, 0.65], r = 0.05, segs = 1);
            translate([4.45, 0, 11.8]) we_boxc([1.85, 2.4, 0.18]);
        }
        // 天车滑轮、钻杆、保温泥浆立管与弯曲高压水龙带（gk_sweep）+ 钻杆架
        we_m_metal([0.52, 0.54, 0.57], r = 0.34)
        {
            translate([3.0, 0, 0.9]) cylinder(r = 0.14, h = 16.8, $fn = 10);
            for (sy = [-0.28, 0.28])
                translate([3.0, sy, 18.95]) rotate([90, 0, 0]) cylinder(r = 0.42, h = 0.16, center = true, $fn = 14);
            // 井架侧立管
            translate([1.45, -1.65, 1.0]) cylinder(r = 0.10, h = 10.6, $fn = 8);
            // 后部钻杆架（6 根带接头钻杆 + 钢托架）
            for (k = [0 : 5])
                translate([-6.7, -3.15 + k * 0.24, 1.25 + (k % 2) * 0.20]) rotate([0, 90, 0]) cylinder(r = 0.095, h = 6.2, $fn = 8);
        }
        we_m_hose()
            gk_sweep([[1.45, -1.65, 11.4], [1.85, -1.15, 13.0], [2.55, -0.55, 12.1], [3.0, 0, 10.2]], 0.085, fn = 6, cap = "flat");

        // 3. 装甲橙色圆角司钻控制房（带倾斜观察窗、雨刷、门与排烟筒）
        translate([-3.4, 1.6, 0.94])
        {
            we_m_plate(we_TANKER(), s = 1.8, rows = 2, cols = 2, chip = 0.07, frost = 0.035, seed = 445)
                translate([0, 0, 1.45]) gk_round_box([4.7, 3.6, 2.85], r = 0.10, segs = 2);
            we_m_metal([0.12, 0.13, 0.15], r = 0.45)
            {
                translate([2.36, 0, 1.72]) rotate([0, 0, 90]) we_win_frame(w = 2.45, h = 1.02, depth = 0.14, bar = 0.10);
                translate([2.44, 0, 2.26]) rotate([0, 22, 0]) we_boxc([0.28, 2.55, 0.05]);
                translate([0.6, 1.82, 1.22]) we_boxc([1.05, 0.10, 2.15]);
                translate([-1.6, -1.0, 2.9]) cylinder(r = 0.11, h = 1.25, $fn = 8);
            }
            we_m_glass()
                translate([2.36, 0, 1.72]) we_boxc([0.04, 2.24, 0.82]);
        }

        // 4. 极地蓝柴油发电与热泵机组集装箱（瓦楞压筋 + 散热百叶 + 顶部消音器排气管 + 电缆桥架）
        translate([-3.6, -2.0, 0.94])
        {
            we_m_plate([0.16, 0.26, 0.40], s = 1.8, rows = 2, cols = 3, chip = 0.08, frost = 0.06, seed = 447)
            {
                translate([0, 0, 1.28]) gk_round_box([6.05, 2.42, 2.52], r = 0.08, segs = 1);
                for (x = [-2.4 : 0.6 : 2.4], sy = [-1.23, 1.23])
                    translate([x, sy, 1.28]) we_boxc([0.14, 0.06, 2.15]);
            }
            we_m_grime([0.11, 0.12, 0.13], s = 0.8)
            {
                for (k = [0 : 4])
                    translate([-3.04, 0, 0.72 + k * 0.28]) rotate([0, 30, 0]) we_boxc([0.05, 1.65, 0.14]);
                translate([-1.6, 0, 2.55]) cylinder(r = 0.22, h = 1.35, $fn = 10);
            }
            we_m_heat(1.0, seed = 449)
                translate([-1.6, 0, 3.85]) cylinder(r = 0.16, h = 0.65, $fn = 10);
        }
        we_m_snow(we_SNOW(), s = 2.0)
        {
            translate([-3.4, 1.6, 3.85]) scale([2.2, 1.65, 0.14]) sphere(r = 1, $fn = 10);
            translate([-3.6, -2.0, 3.52]) scale([2.85, 1.15, 0.12]) sphere(r = 1, $fn = 10);
            translate([-0.6, -3.95, -0.05]) scale([6.0, 1.35, 0.34]) sphere(r = 1.0, $fn = 12);
        }
    }
}

module nw_lake_drill_lit()
{
    gk_flatten()
    {
        // 井架双带罩冷白作业探照灯 + 顶带笼红航标 + 司钻房暖光窗 + 热泵冰蓝指示灯 + 翻涌地热蒸汽柱
        for (sy = [-1, 1])
            translate([3.0, sy * 1.45, 15.2]) rotate([0, 0, sy > 0 ? 90 : -90]) rotate([0, 42, 0])
                we_flood_lamp(w = 0.65, h = 0.34, depth = 0.20, c = we_LAMP_COLD(), e = 26.0);
        translate([3.0, 0, 19.3]) we_beacon_lamp(r = 0.34, c = we_LAMP_RED(), e = 26.0);
        we_m_emit(we_LAMP_WARM(), e = 15.0)
            translate([-1.08, 1.6, 2.66]) we_boxc([0.05, 2.18, 0.78]);
        we_m_emit(we_FLINT_GLW(), e = 16.0)
            translate([-0.2, -1.28, 1.65]) we_boxc([0.75, 0.06, 0.22]);
        we_m_snow([0.82, 0.85, 0.89], s = 2.0)
            for (k = [0 : 5])
                translate([-5.2 + k * 0.45, -2.0 + k * 0.75, 4.7 + k * 2.2])
                    scale([1.15, 1.0, 0.85]) sphere(r = 1.2 + k * 0.48, $fn = 12);
    }
}

// 营地亮灯：判定圈外一圈装甲暖色地灯柱（合同完成后营地有了热泵供电）
module nw_camp_lights(r = 20, n = 10)
{
    gk_flatten()
    {
        we_m_grime([0.16, 0.17, 0.19], s = 1.0)
            for (k = [0 : n - 1])
                rotate([0, 0, k * 360 / n + 9]) translate([r, 0, 0])
                {
                    cylinder(r = 0.22, h = 0.14, $fn = 8);
                    cylinder(r = 0.12, h = 1.25, $fn = 8);
                    translate([0, 0, 1.60]) cylinder(r = 0.24, h = 0.08, $fn = 8);
                }
        we_m_emit(we_LAMP_WARM(), e = 18.0)
            for (k = [0 : n - 1])
                rotate([0, 0, k * 360 / n + 9]) translate([r, 0, 1.25]) cylinder(r = 0.16, h = 0.35, $fn = 8);
    }
}

// ---- 冰川观测站（OBS-GLACIER）与东北台地中继塔（TOWER-NE） ----
// 冰川监测亮灯：判定圈外装甲冰川监测信标桩 + 双探照灯架（合同 glacier_watch 完成后）
module nw_glacier_lit()
{
    gk_flatten()
    {
        for (k = [0 : 5])
            rotate([0, 0, k * 60 + 15]) translate([22, 0, 0])
            {
                we_m_grime([0.16, 0.17, 0.19], s = 1.0)
                {
                    cylinder(r = 0.30, h = 0.95, $fn = 8);
                    translate([0, 0, 1.80]) cylinder(r = 0.28, h = 0.10, $fn = 8);
                }
                we_m_emit(we_FLINT_GLW(), e = 16.0)
                    translate([0, 0, 0.95]) cylinder(r = 0.18, h = 0.85, $fn = 8);
            }
        for (k = [0 : 1])
            rotate([0, 0, k * 180 + 60]) translate([12, 0, 0])
            {
                we_m_grime([0.16, 0.17, 0.19], s = 1.2)
                    cylinder(r1 = 0.16, r2 = 0.11, h = 6.0, $fn = 8);
                translate([0, 0, 6.0]) rotate([0, 28, 0])
                    we_flood_lamp(w = 0.65, h = 0.32, depth = 0.20, c = we_LAMP_COLD(), e = 24.0);
            }
    }
}

// 东北台地 42 m 基座中继塔：三腿混凝土承台 + 红白分色航空警示 X 撑三角格构塔 + 三层检修平台护栏 + 波导馈线桥 +
//   三面凹面高增益抛物面微波碟（带三脚馈源与背筋）+ 极地装甲通信机房（空调、门梯、电缆走桥）
module nw_ne_tower(h = 42, winch = true)
{
    gk_flatten()
    {
        // 三脚重型混凝土承台与钢地脚靴
        we_m_conc(we_CONC(), s = 2.2)
            for (k = [0 : 2])
                translate([4.0 * cos(k * 120), 4.0 * sin(k * 120), -0.8]) we_slab([2.0, 2.0, 1.6]);
        // 7 节红白航空分色三角格构塔身（每节独立色段 + 交叉 X 撑 + 横梁）
        for (j = [0 : 6])
        {
            z0 = 0.6 + j * (h - 0.6) / 7;
            z1 = 0.6 + (j + 1) * (h - 0.6) / 7;
            r0 = 4.0 - 3.3 * z0 / h;
            r1 = 4.0 - 3.3 * z1 / h;
            tc = (j == 2 || j == 4 || j == 6) ? [0.56, 0.16, 0.10] : [0.68, 0.71, 0.74];
            we_m_plate(tc, s = 2.4, rows = 2, cols = 1, chip = 0.06, frost = 0.08, seed = 451 + j)
                for (k = [0 : 2])
                {
                    a0 = k * 120;
                    a1 = a0 + 120;
                    we_link([r0 * cos(a0), r0 * sin(a0), z0], [r1 * cos(a0), r1 * sin(a0), z1], 0.21, 6);
                    we_link([r0 * cos(a0), r0 * sin(a0), z0], [r1 * cos(a1), r1 * sin(a1), z1], 0.08, 4);
                    we_link([r0 * cos(a1), r0 * sin(a1), z0], [r1 * cos(a0), r1 * sin(a0), z1], 0.08, 4);
                    we_link([r1 * cos(a0), r1 * sin(a0), z1], [r1 * cos(a1), r1 * sin(a1), z1], 0.09, 4);
                }
        }
        // 三层三角检修环廊平台 + 黄色防坠护栏 + 贯通波导馈线梯 + 顶避雷针桅杆
        for (pz = [14.0, 27.0, 38.0])
        {
            pr = 4.0 - 3.3 * pz / h + 0.95;
            we_m_grime([0.16, 0.17, 0.19], s = 1.6)
                translate([0, 0, pz]) cylinder(r = pr, h = 0.22, $fn = 6);
            we_m_paint(we_HAZARD())
            {
                translate([0, 0, pz + 1.05]) rotate_extrude($fn = 6) translate([pr - 0.06, 0, 0]) square([0.07, 0.07], center = true);
                for (k = [0 : 5])
                    rotate([0, 0, k * 60]) translate([pr - 0.06, 0, pz + 0.56]) cylinder(r = 0.035, h = 0.95, center = true, $fn = 4);
            }
        }
        we_m_grime([0.15, 0.16, 0.18], s = 1.4)
        {
            translate([0, 0, h]) cylinder(r1 = 0.18, r2 = 0.07, h = 6.2, $fn = 6);
            // 沿塔心中轴向上的馈线槽与爬梯
            for (sx = [-0.25, 0.25])
                translate([sx, 0, 0.6]) cylinder(r = 0.04, h = h - 1.0, $fn = 5);
            // 从设备方舱接入塔心的架空波导馈线桥
            we_link([-4.0, -3.5, 2.4], [0, 0, 3.2], 0.22, 6);
        }
        // 三面高增益凹面微波抛物面天线（带支撑臂、背筋与中心馈源三脚架；两面朝西南基地，一面朝北）
        for (a = [[200, 34], [240, 30], [10, 38]])
            rotate([0, 0, a[0]]) translate([4.0 - 3.3 * a[1] / h + 0.55, 0, a[1]]) rotate([0, 90, 0])
            {
                we_m_plate([0.76, 0.79, 0.82], s = 1.4, rows = 1, cols = 2, chip = 0.04, frost = 0.06, seed = 459)
                {
                    cylinder(r1 = 0.35, r2 = 1.55, h = 0.65, $fn = 16);
                    translate([0, 0, 0.58]) rotate_extrude($fn = 16) translate([1.52, 0, 0]) square([0.12, 0.16], center = true);
                }
                we_m_metal([0.30, 0.32, 0.35], r = 0.4)
                {
                    translate([0, 0, -0.35]) cylinder(r = 0.18, h = 0.45, $fn = 8);
                    for (k = [0 : 2])
                        rotate([0, 0, k * 120]) we_link([1.32, 0, 0.58], [0, 0, 1.42], 0.038, 4);
                    translate([0, 0, 1.42]) cylinder(r = 0.18, h = 0.24, center = true, $fn = 8);
                }
            }

        // 极地装甲通信设备方舱（混凝土基座 + 错缝钢壳 + 空调散热机 + 防爆门梯 + 屋顶积雪）
        translate([-7, -4, 0])
        {
            we_m_conc(we_CONCD(), s = 2.0)
                translate([0, 0, -0.4]) we_slab([6.6, 3.6, 0.85]);
            we_m_plate([0.36, 0.39, 0.42], s = 1.8, rows = 2, cols = 3, chip = 0.07, frost = 0.10, seed = 461)
            {
                translate([0, 0, 1.95]) gk_round_box([6.1, 3.1, 3.05], r = 0.10, segs = 2);
                // 侧面双联散热空调机
                translate([-3.35, 0, 1.85]) gk_round_box([0.65, 1.95, 1.45], r = 0.05, segs = 1);
            }
            we_m_grime([0.14, 0.15, 0.17], s = 1.0)
            {
                translate([1.4, -1.58, 1.58]) we_boxc([1.15, 0.12, 2.15]);
                translate([1.4, -2.05, 0.35]) we_boxc([1.35, 0.85, 0.12]);
                for (k = [0 : 3])
                    translate([-3.68, 0, 1.35 + k * 0.28]) rotate([0, 26, 0]) we_boxc([0.04, 1.65, 0.14]);
            }
            we_m_hazard(0.5)
                translate([3.08, 0, 0.72]) we_boxc([0.06, 2.6, 0.22]);
            we_m_snow(we_SNOW(), s = 2.0)
                translate([0, 0, 3.55]) scale([2.95, 1.48, 0.16]) sphere(r = 1, $fn = 10);
        }
        we_m_snow(we_SNOW(), s = 2.4)
            translate([0, 4.0, 0]) scale([6.0, 3.0, 1.2]) sphere(r = 1.0, $fn = 10);
    }
}

module nw_ne_tower_lit(h = 42)
{
    gk_flatten()
    {
        // 塔顶与两层检修平台带护笼航空红灯 + 方舱冰蓝通信状态灯屏与门顶暖灯
        translate([0, 0, h + 6.2]) we_beacon_lamp(r = 0.36, c = we_LAMP_RED(), e = 28.0);
        for (z = [15.1, 28.1], k = [0 : 2])
            translate([(4.0 - 3.3 * z / h + 0.85) * cos(k * 120), (4.0 - 3.3 * z / h + 0.85) * sin(k * 120), z])
                we_beacon_lamp(r = 0.22, c = we_LAMP_RED(), e = 24.0);
        we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            translate([-3.92, -4, 2.35]) rotate([0, 0, 90]) we_win_frame(w = 2.1, h = 0.62, depth = 0.10, bar = 0.08);
        we_m_emit(we_FLINT_GLW(), e = 16.0)
            translate([-3.94, -4, 2.35]) we_boxc([0.05, 1.88, 0.42]);
        translate([-5.6, -5.58, 2.85]) rotate([0, 0, -90]) we_flood_lamp(w = 0.65, h = 0.18, depth = 0.16, c = we_LAMP_WARM(), e = 16.0);
    }
}

// 合同 ne_relay 完成前：被暴风吹断砸进雪堆的微波抛物面天线（带折断支臂、弯曲三脚馈源与半埋雪包）
module nw_ne_dish_down()
{
    gk_flatten()
    {
        translate([6.5, 3.0, 0.72]) rotate([62, 12, 30])
        {
            we_m_plate([0.76, 0.79, 0.82], s = 1.4, rows = 1, cols = 2, chip = 0.14, frost = 0.14, seed = 465)
            {
                cylinder(r1 = 0.35, r2 = 1.55, h = 0.65, $fn = 16);
                translate([0, 0, 0.58]) rotate_extrude($fn = 16) translate([1.52, 0, 0]) square([0.12, 0.16], center = true);
            }
            we_m_grime([0.22, 0.24, 0.26], s = 1.0)
            {
                translate([0, 0, -0.65]) rotate([0, 22, 0]) cylinder(r = 0.16, h = 0.9, $fn = 8);
                for (k = [0 : 1])
                    rotate([0, 0, k * 130]) we_link([1.3, 0, 0.58], [0.25, 0.15, 1.32], 0.04, 4);
                translate([0.25, 0.15, 1.32]) cylinder(r = 0.18, h = 0.24, center = true, $fn = 8);
            }
        }
        we_m_snow(we_SNOW(), s = 1.6)
            translate([6.2, 3.2, 0.05]) scale([2.2, 1.8, 0.45]) sphere(r = 1, $fn = 10);
    }
}

// ---- 自然散布（地点之间的荒野）：枯死的云杉林、柳丛、冻岩、湖面压力脊、冰塔 ----
// 枯死云杉：variant 0 高大挂雪 / 1 中等 / 2 枯桩 / 3 幼树 / 4 拦腰折断；每棵约 100-160 三角
function nw_tree_k(t) = 0.82 + 0.36 * ((t[3] * 7.31) % 1);
function nw_tree_h(t) = [13.5, 10.5, 8.5, 6.0, 5.0][t[4]] * nw_tree_k(t);
module nw_spruce_tiers(t)
{
    v = t[4];
    hh = nw_tree_h(t);
    n = v == 0 ? 4 : v == 3 ? 3 : 3;
    if (v != 2 && v != 4)
        for (i = [0 : n - 1])
        {
            z = hh * (0.22 + 0.2 * i);
            rr = hh * (0.24 - 0.045 * i) * (v == 3 ? 1.3 : 1.0);
            translate([0, 0, z]) rotate([0, 0, i * 37]) cylinder(r1 = rr, r2 = rr * 0.1, h = hh * 0.34, $fn = 6);
        }
}
module nw_spruce_snow(t)
{
    v = t[4];
    hh = nw_tree_h(t);
    n = v == 0 ? 4 : 3;
    if (v != 2 && v != 4)
        for (i = [0 : n - 1])
        {
            z = hh * (0.22 + 0.2 * i) + hh * 0.05;
            rr = hh * (0.24 - 0.045 * i) * (v == 3 ? 1.3 : 1.0) * 0.86;
            translate([0, 0, z]) rotate([0, 0, i * 37 + 30]) cylinder(r1 = rr, r2 = rr * 0.12, h = hh * 0.22, $fn = 5);
        }
    // 树脚的雪窝
    translate([0, 0, 0.25]) scale([hh * 0.16, hh * 0.16, 0.45]) sphere(r = 1.0, $fn = 6);
}
module nw_spruce_trunk(t)
{
    v = t[4];
    hh = nw_tree_h(t);
    if (v == 4)
    {
        // 断口以下的残桩 + 倒在旁边的树冠
        cylinder(r1 = 0.24, r2 = 0.16, h = hh, $fn = 5);
        translate([0.6, 0, 0.5]) rotate([0, 84, 0]) cylinder(r1 = 0.16, r2 = 0.03, h = 8.0, $fn = 4);
    }
    else
    {
        cylinder(r1 = v == 3 ? 0.12 : 0.22, r2 = 0.03, h = hh * (v == 2 ? 0.9 : 1.02), $fn = 5);
        if (v == 2)
            for (i = [0 : 5])
                translate([0, 0, hh * (0.3 + 0.1 * i)]) rotate([0, 100 + i * 4, i * 67]) cylinder(r = 0.04, h = hh * (0.22 - 0.025 * i), $fn = 3);
    }
}
module nw_forest(pts, collision = "none")
{
    gk_flatten()
    {
        gk_material([0.20, 0.17, 0.15], roughness = 0.9)
            for (t = pts) translate([t[0], t[1], t[2]]) rotate([t[5], t[6], t[3]]) nw_spruce_trunk(t);
        gk_material([0.14, 0.17, 0.16], roughness = 0.95)
            for (t = pts) translate([t[0], t[1], t[2]]) rotate([t[5], t[6], t[3]]) nw_spruce_tiers(t);
        we_m_snow(we_SNOW(), s = 2.0)
            for (t = pts) translate([t[0], t[1], t[2]]) rotate([t[5], t[6], t[3]]) nw_spruce_snow(t);
    }
}
// 树干碰撞体（树冠不挡车，树干挡）：开车撞进林子会停在树干上
module nw_forest_trunks(pts)
{
    gk_flatten()
        gk_material([0.20, 0.17, 0.15], roughness = 0.9)
            for (t = pts) translate([t[0], t[1], t[2]]) rotate([t[5], t[6], t[3]]) cylinder(r = 0.3, h = 3.2, $fn = 4);
}

// 枯柳丛：一簇细枝 + 小雪包
module nw_brush(pts, collision = "none")
{
    gk_flatten()
    {
        gk_material([0.26, 0.18, 0.14], roughness = 0.9)
            for (p = pts) translate([p[0], p[1], p[2]])
                for (k = [0 : 4 + we_rnd(p[4], 4)])
                    rotate([we_rndr(p[4] + k, 8, 34), 0, p[3] + k * 71]) cylinder(r1 = 0.05, r2 = 0.015, h = we_rndr(p[4] * 3 + k, 1.0, 2.6), $fn = 3);
        we_m_snow(we_SNOW(), s = 2.0)
            for (p = pts) translate([p[0], p[1], p[2] + 0.1]) rotate([0, 0, p[3]]) scale([1.6, 1.1, 0.5]) sphere(r = 1.0, $fn = 6);
    }
}

// 冻岩露头：陡坡与丘脊上冻裂的岩块，约一半顶上压着雪
module nw_crags(pts)
{
    gk_flatten()
    {
        we_m_frost(we_ROCK(), s = 3.0)
            for (p = pts)
                translate([p[0], p[1], p[2] + p[3] * 0.12])
                {
                    rotate([we_rndr(p[4], -20, 20), we_rndr(p[4] + 1, -20, 20), we_rnd(p[4] + 2, 360)])
                        scale([p[3], p[3] * we_rndr(p[4] + 3, 0.5, 0.9), p[3] * we_rndr(p[4] + 4, 0.4, 0.8)]) cube(center = true);
                    if (p[3] > 3)
                        translate([p[3] * 0.4, p[3] * 0.2, -p[3] * 0.1]) rotate([we_rndr(p[4] + 5, -30, 30), 12, we_rnd(p[4] + 6, 360)])
                            scale([p[3] * 0.6, p[3] * 0.45, p[3] * 0.5]) cube(center = true);
                }
        we_m_snow(we_SNOW(), s = 3.0)
            for (p = pts)
                if (we_rndf(p[4] + 7) < 0.5)
                    translate([p[0], p[1], p[2] + p[3] * 0.42]) rotate([0, 0, we_rnd(p[4] + 2, 360) + 20])
                        scale([p[3] * 0.7, p[3] * 0.5, p[3] * 0.18]) cube(center = true);
    }
}

// 风吹雪垄（一个节点）：同 we_prop_drift 的形状，长轴横着北北东来风
module nw_drifts(pts, collision = "none")
{
    gk_flatten()
        we_m_snow(we_SNOW(), s = 3.0)
            for (p = pts)
            {
                l = we_rndr(p[4] + 1, 10, 24);
                h = we_rndr(p[4] + 2, 0.8, 1.9);
                translate([p[0], p[1], p[2]]) rotate([0, 0, p[3]])
                    hull()
                    {
                        scale([l * 0.5, h * 2.6, h * 0.5]) sphere(r = 1.0, $fn = 12);
                        translate([0, -h * 0.9, h * 0.55]) scale([l * 0.42, h * 0.5, h * 0.45]) sphere(r = 1.0, $fn = 10);
                    }
            }
}

// 湖面压力脊：沿冰裂缝挤起来的斜冰板
module nw_ice_plates(pts)
{
    gk_flatten()
    {
        we_m_ice([0.36, 0.48, 0.58], s = 3.0)
            for (p = pts)
                translate([p[0], p[1], p[2]]) rotate([0, 0, p[3]]) rotate([p[5], 0, 0])
                    we_boxc([p[4] * 1.6, p[4], 0.35]);
        we_m_snow(we_SNOW(), s = 2.0)
            for (p = pts)
                translate([p[0], p[1], p[2]]) rotate([0, 0, p[3]]) translate([0, p[5] > 0 ? -p[4] * 0.45 : p[4] * 0.45, 0])
                    scale([p[4] * 0.9, p[4] * 0.35, 0.35]) sphere(r = 1.0, $fn = 6);
    }
}

// 冰塔：冰川舌部崩裂的冰块
module nw_seracs(pts)
{
    gk_flatten()
    {
        we_m_ice([0.48, 0.62, 0.74], s = 4.0)
            for (p = pts)
                translate([p[0], p[1], p[2] + p[4] * 0.45]) rotate([we_rndr(p[5], -14, 14), we_rndr(p[5] + 1, -14, 14), p[3]])
                    scale([p[4], p[4] * we_rndr(p[5] + 2, 0.6, 0.9), p[4] * we_rndr(p[5] + 3, 0.9, 1.5)]) cube(center = true);
        we_m_snow(we_SNOW(), s = 3.0)
            for (p = pts)
                translate([p[0], p[1], p[2] + p[4] * (0.45 + 0.5 * we_rndr(p[5] + 3, 0.9, 1.5)) ]) rotate([0, 0, p[3]])
                    scale([p[4] * 0.8, p[4] * 0.55, 0.4]) cube(center = true);
    }
}

// 地点摆件分发：kind 见 tools/nextwandering/n017_map.py 的 SITE_PROPS；亮灯 / 加油类摆件跟着该地点的合同状态
function nw_site_gate(site) = site == "lake_camp" ? "lake_drill" : site == "glacier_st" ? "glacier_watch"
                            : site == "ne_tower" ? "ne_relay" : "";
module nw_prop(kind = "", seed = 1, site = "")
{
    if (kind == "block") nw_buried_block(seed = seed);
    if (kind == "bell") nw_bell_tower();
    if (kind == "lamp") nw_street_lamp(seed = seed);
    if (kind == "shelter") nw_shelter();
    if (kind == "crates") nw_crates(seed = seed);
    if (kind == "hut") we_prop_hut(seed = seed);
    if (kind == "dome") we_bldg_dome_habitat(r = 8);
    if (kind == "mast") we_prop_light_mast();
    if (kind == "radio") nw_radio_mast(h = 24);
    if (kind == "barrels") we_prop_barrels(seed = seed);
    if (kind == "fence") we_prop_snow_fence(length = 22, seed = seed);
    if (kind == "container") we_prop_container(seed = seed);
    if (kind == "boulder") we_prop_boulder(seed = seed);
    if (kind == "fuel_tanker") we_veh_fuel_tanker();
    if (kind == "ne_tower")
    {
        nw_ne_tower(h = 42);
        nw_state(contract = "ne_relay", when = "pending") nw_ne_dish_down();
    }
    if (kind == "drill")
    {
        nw_lake_drill();
        nw_state(contract = "lake_drill", when = "done") nw_lake_drill_lit();
    }
    if (kind == "fuel_station") nw_state(contract = nw_site_gate(site), when = "done") nw_fuel_station();
    if (kind == "lake_lit") nw_state(contract = "lake_drill", when = "done") nw_camp_lights(r = 21);
    if (kind == "glacier_lit") nw_state(contract = "glacier_watch", when = "done") nw_glacier_lit();
    if (kind == "tower_lit") nw_state(contract = "ne_relay", when = "done") nw_ne_tower_lit(h = 42);
}

// ---- 场景摆放（位置、地面高度都来自 n017_layout.scad） ----
// 地点（判定圈）：kind 只决定地面圈桩的颜色，游戏里的图标、名字在 contracts.json
NW_SITE_RING = [["garage", "garage", 24], ["loader", "load", 15], ["warehouse", "load", 18], ["relay3", "deliver", 20],
                ["pylon_e2", "deliver", 15], ["tanker", "fuel", 14], ["stranded", "load", 17], ["bridge_w", "deliver", 15],
                ["ridge_obs", "deliver", 12], ["oldtown", "load", 18], ["lake_camp", "deliver", 18],
                ["glacier_st", "deliver", 15], ["ne_tower", "deliver", 15]];
for (r = NW_SITE_RING)
    for (s = [n017_site(r[0])])
        translate([s[1], s[2], s[3]]) rotate([0, 0, r[0] == "garage" ? 90 : s[4]]) nw_site(id = r[0], kind = r[1], r = r[2]);

// 车库、装车站、仓库、观测站（长镜头附近这几处的地面高度没变）
ter_place(TERR, -182, -334) nw_garage();
ter_place(TERR, -182, -334) nw_state(contract = "shaft_heat", when = "done") nw_garage_heat();
ter_place(TERR, 168, -300) nw_flint_loader();
ter_place(TERR, -212, 356) nw_warehouse();
translate([-215,340.35,1.55]) rotate([0,0,-90]) nw_semi(slots=4);
translate([-204,343.05,1.55]) rotate([0,0,-90]) nw_semi(slots=5);
for (s = [n017_site("ridge_obs")])
    translate([s[1], s[2], s[3]]) rotate([0, 0, s[4]])
    {
        nw_ridge_station();
        // 油岛实体始终在场，通电时只启用服务和无碰撞灯光。
        translate([-5, -10.5, 0]) nw_fuel_station();
        nw_state(contract = "ridge_station", when = "done") nw_ridge_lit();
    }
// 中继台加油岛（首班火石送到后开放）
ter_place(TERR, 214, 318) nw_state(contract = "first_flint", when = "done") nw_fuel_station();

// 新地点的建筑与摆件、抛锚车、补给油罐车、湖上钻机
for (p = N017_PROPS)
    translate([p[1], p[2], p[3]]) rotate([0, 0, p[4]])
    {
        // The live vehicle takes world poses. A transformed nw_prop parent would apply the site pose twice.
        if (p[0] == "stranded") we_veh_transport(id = "cn171_stranded", slot = 3, speed = 0, equipment = true);
        else nw_prop(kind = p[0], seed = p[5], site = p[6]);
    }

// 西线断桥：道路在冰蚀沟两岸断开（各自按坡度压平），桥按两头路面高度带一个小纵坡，两端各搭上路面 3 m
BR_S = N017_BRIDGE[0];
BR_N = N017_BRIDGE[1];
BR_LEN = norm([BR_N[0] - BR_S[0], BR_N[1] - BR_S[1]]);
BR_MID = (BR_S + BR_N) / 2;
BR_DEPTH = BR_MID[2] - gk_terrain_height(TERR, BR_MID[0], BR_MID[1]);
translate(BR_MID) rotate([0, 0, atan2(BR_N[1] - BR_S[1], BR_N[0] - BR_S[0])]) rotate([0, asin((BR_S[2] - BR_N[2]) / BR_LEN), 0])
{
    nw_state(contract = "west_bridge", when = "pending")
    {
        nw_bridge_wreck(length = BR_LEN, depth = BR_DEPTH);
        nw_bridge_closed(length = BR_LEN);
    }
    nw_state(contract = "west_bridge", when = "done") nw_steel_bridge(length = BR_LEN, depth = BR_DEPTH, deck = true);
}
// 北桥头绞盘桩（顺北半跨冰坡爬出沟时挂这里）：车困在沟底时仍在绞盘射程内，收完缆时整台车停在桥头便道上
for (sx = [-8, 8])
    ter_place(TERR, BR_N[0] + sx, BR_N[1] + 4) nw_winch_post();

// 东线高压线：塔的横担与线路垂直；E2 随合同 east_power 倒塔 → 立塔，两侧两档导线也随之出现
function nw_unit2(v) = v / max(norm(v), 0.001);
function nw_pyl_arm(i) =
    let (P = N017_PYLONS, n = len(P),
         a = nw_unit2([P[min(i + 1, n - 1)][0] - P[max(i - 1, 0)][0], P[min(i + 1, n - 1)][1] - P[max(i - 1, 0)][1]]))
        atan2(a[1], a[0]) + 90;
for (i = [0 : len(N017_PYLONS) - 1])
    if (i != N017_PYLON_E2)
        translate(N017_PYLONS[i]) rotate([0, 0, nw_pyl_arm(i)]) we_prop_pylon();
for (i = [0 : len(N017_PYLONS) - 2])
    if (i != N017_PYLON_E2 && i + 1 != N017_PYLON_E2)
        nw_power_span(N017_PYLONS[i], nw_pyl_arm(i), N017_PYLONS[i + 1], nw_pyl_arm(i + 1));
translate(N017_PYLONS[N017_PYLON_E2])
{
    nw_state(contract = "east_power", when = "pending") nw_pylon_down();
    nw_state(contract = "east_power", when = "done") rotate([0, 0, nw_pyl_arm(N017_PYLON_E2)]) we_prop_pylon();
}
nw_state(contract = "east_power", when = "done")
    for (i = [N017_PYLON_E2 - 1, N017_PYLON_E2])
        nw_power_span(N017_PYLONS[i], nw_pyl_arm(i), N017_PYLONS[i + 1], nw_pyl_arm(i + 1));

// 货物：仓库前排、车库仓储区；旧城、抛锚车旁的货物来自 N017_CARGO
CARGO = [["girder", "warehouse", 0, -234, 346, 0], ["girder", "warehouse", 1, -229, 346, 0],
         ["pipe", "warehouse", 0, -223, 346, 0], ["pipe", "warehouse", 1, -218, 346, 0],
         ["cable", "warehouse", 0, -213, 346, 0], ["insulator", "warehouse", 0, -210, 346, 0],
         ["cable", "warehouse", 1, -207, 346, 0], ["relay_module", "warehouse", 0, -204, 346, 0],
         ["survey_kit", "warehouse", 0, -201, 346, 0],
         ["cell", "garage", 0, -153, -335, 0], ["supply", "garage", 0, -149, -335, 0], ["cell", "garage", 1, -145, -335, 0]];
for (c = CARGO)
    ter_place(TERR, c[3], c[4]) rotate([0, 0, c[5]]) nw_cargo(type = c[0], home = c[1], idx = c[2]);
for (c = N017_CARGO)
    translate([c[3], c[4], c[5]]) rotate([0, 0, c[6]]) nw_cargo(type = c[0], home = c[1], idx = c[2]);

// ============================================================================
// Layer 1f: 路边设施与荒野散布（长镜头开场与货运驾驶时路边不再空旷）
// ============================================================================

// 路标杆：每条路两侧每 30 m（小路 36 m）一对，路面边缘外 1.7 m，没有碰撞
nw_marker_poles([for (p=N017_MARKS) if (!nw_on_apron(p[0],p[1])) p]);
// 主干线弯道外侧的路灯杆（兼作绞盘锚点）
for (q = N017_LIGHTS) if (!nw_on_apron(q[0],q[1]))
    translate(q) we_prop_light_mast();

// 堆场里通往装车站、车库支路的斜向车辙（与东西向车道交叉）
function nw_unit(v) = v / max(norm(v), 0.001);
function nw_bez(a, b, c, n = 18) = [for (i = [0 : n]) let (t = i / n, q = a * (1 - t) * (1 - t) + b * 2 * t * (1 - t) + c * t * t)
                                       [q[0], q[1], gk_terrain_height(TERR, q[0], q[1]) + 0.04]];
function nw_bez_off(a, b, c, o) = let (n = nw_unit([c[1] - a[1], a[0] - c[0]])) nw_bez(a + n * o, b + n * o, c + n * o);
nw_tracks([for (l = [[[96, -288], [130, -296], [158, -300]], [[-96, -290], [-140, -284], [-166, -282]],
                     [[-120, -262], [-80, -290], [-40, -318]], [[44, -262], [80, -300], [118, -322]],
                     [[-10, -335], [24, -300], [70, -268]]])
               for (o = [-1.7, 1.7]) nw_bez_off(l[0], l[1], l[2], o)]);

// 荒野：枯死的云杉林（河阶地、湖岸、山脚成片）、柳丛、陡坡冻岩、漂砾（绞盘锚点）、雪垄、湖面压力脊、冰塔
for (c = N017_FOREST)
{
    nw_forest(c);
    nw_forest_trunks(c);
}
for (c = N017_BRUSH)
    nw_brush(c);
for (c = N017_CRAGS)
    nw_crags(c);
for (b = N017_BOULDERS)
    translate([b[0], b[1], b[2]]) rotate([0, 0, b[3]]) we_prop_boulder(seed = b[4]);
nw_drifts(N017_DRIFTS);
nw_ice_plates(N017_ICE);
nw_seracs(N017_SERACS);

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

// The patrol starts on the garage apron. The disabled LT sits beside the dispatch road.
ter_place(TERR,-182,-320) we_veh_transport(id="scout_04",slot=4,speed=0,equipment=true,model="scout");
ter_place(TERR,-45,-292) we_veh_transport(id="light_06",slot=5,speed=0,equipment=true,model="light");
ter_place(TERR,-45,-292) nw_site(id="breakdown",kind="load",r=16);
include <motor_pool.scad>
