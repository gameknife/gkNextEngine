// ============================================================================
// longtake_antarctic.scad — NextWandering 第二段长镜头：南极地心发动机建设工地（78 秒，一镜到底）
//
// 逐帧对位《流浪地球3》宣传片 4:20.83–5:38.83 的 78 s 长镜头：
//   0-10 s    纪念广场：近景人群与左前巨型 X 天线桅、黑色纪念碑、左侧 02 号大雷达站、
//             右侧紧贴山脚的 3 辆重型 8×8 运载车与越野车、占满上半屏的黑岩陡山
//   10-17 s   越过前山俯瞰雪谷工地排车，穿过薄云飞越尖锐前山雪脊
//   17-23.5 s 贴着陡峭嶙峋的主峰黑岩南壁向上仰冲（右上角刀锋副峰，无天空），22 s 见 03 雷达罩探头
//   23.5-27.5 s 逼近山顶 03 号雷达站（左侧后方即见 1 号超级挖掘机巨塔，右上角多架运输无人机），
//             从 03 号雷达站【左侧】紧贴擦过（雷达站从右下方滑出）
//   27.5-36 s 紧贴左侧 1 号双塔巨型挖掘机右侧掠过，再飞越中右侧 2 号 V 形双臂巨型挖掘机与井口环堤
//   36-52 s   无横滚（roll=0）越过井口南沿、低头推至井心垂直俯视高密度井壁城市并缓慢拉升
//   52-57.5 s 指数急速拉升至 35 km，四周冰川群山与云海合拢；粉色极光光幕中切到地球层
//   57.5-67 s 地球层（1:1000）：+38° 斜滚转使地平线斜跨左上角、太阳紧贴左上大气边缘、满屏丝带极光、
//             入夜后压低视角全屏暗青色夜面云海
//   67-78 s   南极行星发动机阵列点火：先近处几簇粗壮光束斜射右下，随后镜头从偏侧极速后拉（69-70 s
//             地球偏右、左缘露黑太空与光刺、万道光柱向右喷涌），71-72 s 归中正对南极并拉远至片名构图
//
// 漫游（Tab）时这张图是 S-1 竖井南工区的货运地图：站点、服务道路、雪窝、黑冰由 antarctic_map.py 生成，
// 建筑与货物见第 4.7 节，合同在 assets/configs/nextwandering/contracts_antarctic.json。
//
// 布局（x 东、y 北、z 上）：广场在原点，主峰山顶 WA_SUMMIT，竖井中心 WA_SHAFT（R = 2000 m，平台 650 m）。
// 地形由 tools/nextwandering/antarctic_map.py 生成（antarctic_layout.scad + antarctic/*.hmap）。
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering.scad>
use <../../lib/kit_wandering_antarctic.scad>
use <../../lib/kit_wandering_haul.scad>
include <antarctic_layout.scad>

$fn = 12;

wa_terrain();

// ============================================================================
// 1. 纪念广场（z = 0 平场）
// ============================================================================
PLAQUE = [0.5, 31.0];
translate([PLAQUE[0], PLAQUE[1], 0]) wa_memorial_plaque();

// 6 座 X 形重钢天线桅：左前近景超大主桅 + 左中 + 右前 + 碑左右两座 + 远右
MASTS = [
    [-2.8,   3.6, 9.2,  10],   // 最醒目的左前景大 X 支架（t=0-4s 贯穿纵深、切在碑左缘前）
    [-9.8,  13.5, 8.2,  24],   // 画面最左侧中景支架
    [ 8.4,   5.5, 9.2, -16],   // 画面右侧前景支架
    [-5.0,  26.5, 7.6,  14],   // 纪念碑左侧紧邻支架
    [ 8.2,  22.5, 8.0, -18],   // 纪念碑右侧紧邻支架
    [17.5,  31.0, 7.8, -26],   // 远右辅助支架
];
for (m = MASTS)
    translate([m[0], m[1], 0]) rotate([0, 0, m[3]])
        wa_antenna_mast(h = m[2], seed = round(m[0] * 7 + m[1]));

// 人群（约 32 人，自然分散、朝向多样：前景主角面朝镜头交谈、左右行走者、碑前瞻仰者）
CROWD_EXACT = [
    // 前景面对镜头/微侧交谈的两位核心人物（t=0-1.5s 位于中偏左）
    [-2.4, -5.6, 162], [-1.3, -5.3, 198],
    // 前景左缘与右缘近人
    [-5.1, -6.2, 130], [-4.1, -5.2, 175], [ 2.6, -5.0, 170], [ 3.8, -5.8, -28],
    // 中景穿行人群（错落分散，不排方阵）
    [-6.2, -1.5,  35], [-3.8,  1.2, 155], [-0.4, -1.2, 185], [ 1.1,  0.5, 165],
    [ 4.2, -0.8, 210], [ 6.1,  2.2, 145], [-7.5,  6.5,  15], [-2.0,  7.8, 172],
    [ 0.6,  8.5, -18], [ 2.8,  9.2, 190], [ 5.4,  8.0, -35], [-4.5, 13.0,  20],
    [-1.2, 14.5, 168], [ 3.4, 15.2, 195], [ 7.0, 14.0, 155], [-3.0, 19.5,  10],
    [ 1.8, 20.5, 175], [ 5.2, 21.0, -20],
    // 纪念碑前驻足观看的一小群人（面朝碑，即 yaw ~ 0）
    [-2.2, 27.6,  12], [-0.9, 28.0,  -6], [ 0.4, 27.8,   5], [ 1.9, 27.5, -14],
    [ 3.3, 27.9, -22], [ 4.6, 27.2, -30], [-6.8, 24.5,  25], [ 9.5, 25.0, -40],
];
wa_crowd(pts = CROWD_EXACT, seed = 7);

// 停在碑后右侧山脚下的 3 辆重型 8×8 运载卡车（横向车头朝西）+ 2 辆小型极地越野车（无彩色集装箱）
// 只演电影：fleet = false，不进漫游车队（工区车队停在 4.7 节的调度站）
TRUCKS = [
    [ 2.0,  88.0, 184],
    [22.0,  93.0, 180],
    [39.0,  89.0, 176],
];
for (k = [0 : len(TRUCKS) - 1])
    translate([TRUCKS[k][0], TRUCKS[k][1], 0]) rotate([0, 0, TRUCKS[k][2]])
        we_veh_transport(id = str("wa_truck_", k), slot = k, speed = 0, fleet = false);

SUVS = [[12.5, 86.0, 155], [29.5, 83.0, 18]];
for (k = [0 : len(SUVS) - 1])
    translate([SUVS[k][0], SUVS[k][1], 0]) rotate([0, 0, SUVS[k][2]])
        wa_polar_suv(seed = 11 + k);

// 左侧 02 号大雷达站（紧贴西北侧岩石雪坡台地，t=0-10.5s 稳稳卡在画面最左缘！）
translate([WA_RADOME02[0], WA_RADOME02[1], wa_ground(WA_RADOME02[0], WA_RADOME02[1])])
    wa_radome_station(r = 16, label = "02", deck = 10, label_yaw = 24);

// ============================================================================
// 2. 雪原山谷工地（t=11.5-13.5 s "咱们身后的工地"：一排灰暗施工箱房与车辆）
// ============================================================================
VALLEY_SITE = [
    [-115, 790, 22], [-55, 825, 18], [5, 858, 20], [65, 892, 16], [130, 925, 24],
    [-85, 880, -10], [35, 945, -12],
];
for (k = [0 : len(VALLEY_SITE) - 1])
    let (p = VALLEY_SITE[k])
    translate([p[0], p[1], wa_ground(p[0], p[1])]) rotate([0, 0, p[2]])
    {
        if (k % 2 == 0) wa_work_hut(seed = 200 + k, w = 26, d = 11, h = 7);
        else we_veh_ore_hauler(seed = 200 + k, loaded = true);
    }

// ============================================================================
// 3. 主峰山顶：03 号雷达站 + 重型运输无人机编队（紧贴真实山顶地形，零悬空）
// ============================================================================
SUMMIT_GZ = wa_ground(WA_SUMMIT[0], WA_SUMMIT[1]);
translate([WA_SUMMIT[0], WA_SUMMIT[1], SUMMIT_GZ])
    wa_radome_station(r = 18, label = "03", deck = 14, label_yaw = -16);

// 无人机群：第一架是 26-27 s 画面右上角极清晰的近景运输机，其余在峰顶和井口云雾上空盘旋
DRONES = [
    [  36, 3112, SUMMIT_GZ + 52, -25, 1.05],  // 右上近景主角无人机
    [ -36, 3195, SUMMIT_GZ + 62,  30, 1.00],  // 左上中景无人机
    [  18, 3330, SUMMIT_GZ + 74,  70, 1.10],  // 中上远景无人机
    [ -95, 3390, SUMMIT_GZ + 68,  45, 1.05],  // 左前上空无人机
    [  88, 3530, SUMMIT_GZ + 64, 130, 1.15],  // 井口右侧无人机
    [  -5, 3690, SUMMIT_GZ + 78,  15, 1.10],  // 井口前方高空无人机
];
for (d = DRONES)
    translate([d[0], d[1], d[2]]) rotate([0, 0, d[3]])
        wa_drone(scale_k = d[4], seed = round(d[1] / 10));

// ============================================================================
// 4. 井口南侧大型露天矿工地：多条平行车辙矿道 + 60+ 辆运转中巨型矿卡 + 巨型采矿机械群 + 黑灰矿渣堆
// ============================================================================
function wa_shaft_r(x, y) = norm([x - WA_SHAFT[0], y - WA_SHAFT[1]]);
function wa_to_shaft(x, y) = atan2(WA_SHAFT[1] - y, WA_SHAFT[0] - x);
function wa_flat(pts) = [for (p = pts, c = p) c];
// 货运站点与服务道路的避让：离每个站点 > ms、离每条服务道路中线 > mr
function wa_seg_d(p, a, b) =
    let (dx = b[0] - a[0], dy = b[1] - a[1],
         t = max(0, min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy))))
        norm([p[0] - a[0] - dx * t, p[1] - a[1] - dy * t]);
function wa_haul_clear(x, y, ms = 70, mr = 22) =
    min([for (s = WA_HAUL_SITES) norm([x - s[1], y - s[2]])]) > ms &&
    min([for (r = WA_HAUL_ROADS, i = [0 : len(r[0]) - 2]) wa_seg_d([x, y], r[0][i], r[0][i + 1])]) > mr;
// 沿竖井同心弧生成的双向往返闭合运矿环线（供 SceneMotion anim_route 驱动矿卡川流不息运转）
function wa_arc_loop(R, a0, a1, lane_off = 10, n = 18) =
    concat(
        [for (k = [0 : n]) let (a = a0 + (a1 - a0) * k / n) [WA_SHAFT[0] + (R - lane_off) * cos(a), WA_SHAFT[1] + (R - lane_off) * sin(a), WA_PLATEAU_Z]],
        [for (k = [0 : n]) let (a = a1 - (a1 - a0) * k / n) [WA_SHAFT[0] + (R + lane_off) * cos(a), WA_SHAFT[1] + (R + lane_off) * sin(a), WA_PLATEAU_Z]]
    );

// ---- 4.1 四条同心超宽 3D 多车道平行车辙矿区大公路 + 西南进场坡道与南北联络道 ----
// Leave the graded service roads exposed at the depot, garage and east climb.
// Constant-height decorative mine decks and berms otherwise bury turning rigs.
for (road = [[2088, -142, -38, 44, 0],
             [2175, -142, -121, 38, 1], [2175, -114, -106, 38, 1],
             [2175, -106, -64, 38, 1], [2175, -57, -46, 38, 1], [2175, -46, -38, 38, 1],
             [2340, -138, -121, 44, 2], [2340, -117, -114, 44, 2],
             [2340, -114, -68, 44, 2], [2340, -62, -42, 44, 2],
             [2520, -130, -60, 46, 3], [2520, -54, -50, 46, 3]])
    let (R = road[0], amin = road[1], amax = road[2], w = road[3], rseed = road[4], step = 12)
    for (a0 = [amin : step : amax - 1])
        let (a1 = min(amax, a0 + step), am = (a0 + a1) / 2,
             px = WA_SHAFT[0] + R * cos(am), py = WA_SHAFT[1] + R * sin(am),
             zm = wa_ground(px, py))
            translate([px, py, zm])
                wa_mine_road_sector(R = R, a0 = a0, a1 = a1, width = w, z_mid = zm, seed = rseed * 100 + round(a0 + 200));

// 西南进场盘山坡道与三条南北联络岔道（3D 车辙带贴合坡度）
MINE_LINKS = [
    [[-560, 3280], [-440, 3370], 28], [[-440, 3370], [-320, 3450], 28], [[-320, 3450], [-180, 3505], 28],
    [[-520, 3550], [-430, 3890], 26], [[42, 3480], [50, 3835], 28], [[560, 3560], [470, 3900], 26],
];
for (lnk = MINE_LINKS)
    let (a = [lnk[0][0], lnk[0][1], wa_ground(lnk[0][0], lnk[0][1])],
         b = [lnk[1][0], lnk[1][1], wa_ground(lnk[1][0], lnk[1][1])],
         m = (a + b) / 2)
        translate(m) wa_mine_road_straight(a, b, width = lnk[2]);

// ---- 4.2 两条核心超巨型挖掘机 + 臂下移动破碎转载站 ----
// 1 号超级双塔履带挖掘机（26 s 探出于 03 雷达站左后方，28-31.5 s 整机连同 325 m 斜机身与斗轮完整占满左半屏！）
D1_POS = [-130, 3785];
translate([D1_POS[0], D1_POS[1], wa_ground(D1_POS[0], D1_POS[1])])
    rotate([0, 0, 26])
        wa_mega_digger(seed = 1, tower_h = 248, body_len = 325, side_arm = 175);
// 1 号机右侧水平输送臂落料口正下方的移动破碎转载站（对照 30.0 s 画面右下角！）
translate([103, 3746, wa_ground(103, 3746)]) rotate([0, 0, 12]) wa_transfer_station(seed = 11);

// 2 号 V 形双臂巨型挖掘机（紧凑等比尺寸 arm_len=140，28.5-31 s 在中右方，32-33.5 s 完整居中偏右，34.5 s 从右下角滑出！）
D2_POS = [155, 3868];
translate([D2_POS[0], D2_POS[1], wa_ground(D2_POS[0], D2_POS[1])])
    rotate([0, 0, -20])
        wa_v_digger(seed = 2, arm_len = 140);
// 2 号机右侧输送臂落料口下方的移动破碎转载站
translate([276, 3790, wa_ground(276, 3790)]) rotate([0, 0, -16]) wa_transfer_station(seed = 12);

// 远景东西两翼各配 1 台巨型 V 形挖掘机
// 西翼那台让开西井口吊装台（-113.5° → -122°，仍在井沿上）
for (fd = [[-1051, 4317, -43], [880, 4220, 40]])
    translate([fd[0], fd[1], wa_ground(fd[0], fd[1])]) rotate([0, 0, fd[2]])
        wa_v_digger(seed = round(fd[0]), arm_len = 145);

// 井口北缘 12 点钟方向宏伟跨堤枢纽大门（对照 28.5-33.5 s 对面井口正中建筑群）
translate([0, WA_SHAFT[1] + WA_SHAFT_R + 75, 650.5]) wa_shaft_north_gate();

// ---- 4.3 多元化重型露天采矿机械群（斗轮挖掘机、堆取料机、塔吊、潜孔钻机、架空矿石输送带） ----
// 3 台动态旋转的大型斗轮挖掘机（分布在西侧、东侧及西南采掘面）
for (b = [[-455, 3695, 35, 1.85, -10], [565, 3735, 145, 1.80, 9], [-325, 3445, -20, 1.55, -12]])
    translate([b[0], b[1], wa_ground(b[0], b[1])])
        we_mega_bwe(scale_k = b[3], boom_pitch = 18, slew = b[2], wheel_spin = b[4], slew_swing = 6, slew_period = 44);

// 6 台斜拉索堆取料机（沿矿道旁堆场分布）
for (s = [[-285, 3615, 22], [355, 3610, 165], [475, 3855, 195], [-565, 3885, -15], [220, 3560, 140], [-195, 3920, -45]])
    translate([s[0], s[1], wa_ground(s[0], s[1])]) rotate([0, 0, s[2]])
        we_prop_stacker(boom = 54, pitch = 18, h = 15, winch = false);

// 8 座缓慢回转的重型工地塔吊（丰富矿工地垂直轮廓）
for (c = [[-225, 3765, 30, 58], [260, 3880, -40, 62], [415, 3720, 110, 54], [-380, 3850, 75, 56],
          [640, 3940, -80, 60], [-640, 3990, 20, 58], [60, 3570, 15, 50], [340, 3510, -25, 52]])
    translate([c[0], c[1], wa_ground(c[0], c[1])])
        we_prop_crane(h = c[3], jib = 42, yaw = c[2], winch = false, swing = 18, swing_period = 38, swing_phase = c[0]);

// 6 台露天重型潜孔钻机 + 4 条长距离动态架空矿石输送带栈桥
for (dr = [[-360, 3555, 15], [-210, 3530, -30], [215, 3615, 40], [435, 3640, 110], [65, 3730, -60], [-515, 3760, 25]])
    translate([dr[0], dr[1], wa_ground(dr[0], dr[1])]) rotate([0, 0, dr[2]])
        scale([1.45, 1.45, 1.45]) we_veh_drill_rig(tilt = 10, winch = false);

for (cv = [[-360, 3660, 82, 220], [310, 3735, -76, 210], [-520, 3830, 48, 240], [500, 3840, -52, 240]])
    translate([cv[0], cv[1], wa_ground(cv[0], cv[1])]) rotate([0, 0, cv[2]])
        we_bldg_conveyor(length = cv[3], slope = 4, pier = 18, winch = false, flow = 4.5);

// ---- 4.4 川流不息运转中的巨型矿卡车队（46 辆沿 4 条闭合矿道环线动态行驶 + 22 辆装卸待命！） ----
// Turn back before the spoil climb, spacing traffic evenly on the shorter loops.
MINE_LOOP_R1 = wa_flat(wa_arc_loop(2520, -128, -61, lane_off = 11, n = 22));  // 外环矿道（32 s 画面底缘大公路）
MINE_LOOP_R2 = wa_flat(wa_arc_loop(2340, -134, -69, lane_off = 10, n = 24));  // 中环矿道（1 号/2 号机之间主动脉）
MINE_LOOP_R3 = wa_flat(wa_arc_loop(2175, -138, -42, lane_off =  9, n = 24));  // 内环井沿矿道
MINE_LOOP_RIM = wa_flat(wa_arc_loop(2085, -136, -44, lane_off = 14, n = 22)); // 井口大环堤双向施工车流（35 s 前景！）
MINE_LOOP_SW = wa_flat([
    [-540, 3295, 650], [-440, 3375, 650], [-330, 3445, 650], [-210, 3502, 650], [-85, 3508, 650],
    [-85, 3524, 650], [-210, 3518, 650], [-340, 3460, 650], [-455, 3390, 650], [-555, 3310, 650],
]);

for (k = [0 : 15])
    wa_mine_hauler(seed = 100 + k, loaded = k % 2 == 0, scale_k = 1.18,
                   anim_route = MINE_LOOP_R1, anim_speed = 13.5, anim_phase = k * (2 * 2520 * 67 * PI / 180 + 44) / 16, anim_ground = "terrain");
for (k = [0 : 17])
    wa_mine_hauler(seed = 200 + k, loaded = k % 2 == 1, scale_k = 1.15,
                   anim_route = MINE_LOOP_R2, anim_speed = 14.5, anim_phase = k * (2 * 2340 * 65 * PI / 180 + 40) / 18 + 90, anim_ground = "terrain");
for (k = [0 : 15])
    wa_mine_hauler(seed = 300 + k, loaded = k % 2 == 0, scale_k = 1.12,
                   anim_route = MINE_LOOP_R3, anim_speed = 13.0, anim_phase = k * 420 + 180, anim_ground = "terrain");
for (k = [0 : 17])
    wa_mine_hauler(seed = 400 + k, loaded = k % 2 == 1, scale_k = 1.05,
                   anim_route = MINE_LOOP_RIM, anim_speed = 12.0, anim_phase = k * 330 + 40, anim_ground = "terrain");
for (k = [0 : 3])
    wa_mine_hauler(seed = 500 + k, loaded = true, scale_k = 1.12,
                   anim_route = MINE_LOOP_SW, anim_speed = 11.0, anim_phase = k * 255 + 30, anim_ground = "terrain");

// ---- 4.5 黑灰碎岩矿渣堆（密布在矿道隔离带与采掘区，严格避开四条环路，彻底打破大片白雪感！） ----
MOUND_SPOTS = [
    [-250, 3560, 54, 34, 15], [-60, 3580, 62, 30, 16], [160, 3575, 58, 32, 16], [380, 3590, 52, 30, 15],
    [-410, 3595, 56, 36, 17], [540, 3620, 60, 34, 16], [-550, 3720, 64, 38, 18], [-310, 3740, 48, 28, 14],
    [  15, 3755, 52, 26, 14], [220, 3745, 48, 26, 14], [435, 3765, 58, 32, 16], [670, 3800, 64, 38, 18],
    [-680, 3920, 72, 42, 20], [-420, 3865, 50, 28, 14], [-265, 3840, 44, 24, 13],
    [ 365, 3845, 48, 26, 14], [560, 3915, 58, 32, 16], [760, 4010, 68, 40, 19], [-180, 3455, 58, 32, 16],
    [ 110, 3440, 64, 34, 17], [320, 3460, 56, 32, 15], [-490, 3480, 60, 36, 16], [490, 3510, 58, 34, 16],
    [-860, 4040, 76, 44, 21], [880, 4060, 74, 44, 20], [-620, 3610, 60, 34, 17], [660, 3670, 62, 36, 17],
];
for (k = [0 : len(MOUND_SPOTS) - 1])
    let (m = MOUND_SPOTS[k])
    if (wa_haul_clear(m[0], m[1], m[2] + 45, m[2] + 10))
    translate([m[0], m[1], wa_ground(m[0], m[1]) - 3]) rotate([0, 0, we_rndr(700 + k, 0, 180)])
        wa_ore_mound(rx = m[2], ry = m[3], h = m[4], seed = 700 + k);

// ---- 4.6 作业台地工业配套设施：停靠装车矿卡、深灰厂房、油罐群、变电站与探照灯塔 ----
PLATEAU_PROPS = [for (k = [0 : 109])
    let (x = we_rndr(9100 + k * 3, -1050, 1100), y = we_rndr(9101 + k * 3, 3420, 3970),
         r = wa_shaft_r(x, y))
        if (r > WA_SHAFT_R + 140 &&
            abs(r - 2175) > 26 && abs(r - 2340) > 28 && abs(r - 2520) > 30 &&
            norm([x - D1_POS[0], y - D1_POS[1]]) > 120 &&
            norm([x - (D1_POS[0] + 68), y - (D1_POS[1] - 165)]) > 105 &&
            norm([x - D2_POS[0], y - D2_POS[1]]) > 115 &&
            wa_haul_clear(x, y, 75, 24))
            [x, y, we_rndr(9102 + k * 3, 0, 360), k]];
for (p = PLATEAU_PROPS)
    translate([p[0], p[1], wa_ground(p[0], p[1])]) rotate([0, 0, p[2]])
    {
        if (p[3] % 4 == 0) wa_mine_hauler(seed = p[3] + 800, loaded = p[3] % 8 == 0, scale_k = 0.92);
        else if (p[3] % 4 == 1) wa_work_hut(seed = p[3], w = 22 + (p[3] % 3) * 10, d = 11 + (p[3] % 2) * 5, h = 7 + (p[3] % 3) * 3);
        else if (p[3] % 4 == 2) we_bldg_tank_cluster(seed = p[3]);
        else we_prop_light_mast(winch = false);
    }

// ---- 4.7 货运地图：S-1 竖井南工区（漫游玩法；合同见 contracts_antarctic.json） ----
// 站点坐标、地坪高度、朝向、判定圈半径来自 WA_HAUL_SITES（antarctic_map.py 已把地坪压平、铺成压实路面）。
// 西翼：调度站（车库）— 物资总库 — 西井口吊装台 / 热融站；东翼：出渣装车站 — 排土场 / 变电站 — 井壁监测站。
// 两翼之间没有服务道路，跨翼要走四条环形矿道（矿卡会给玩家让行）。
function wa_site(id) = [for (s = WA_HAUL_SITES) if (s[0] == id) s][0];
// 站点局部坐标 → 世界坐标：p = [x, y] 在站点处按 rot 旋转，z 取地坪高度 + dz
function wa_at(s, rot, p, dz = 0) =
    [s[1] + p[0] * cos(rot) - p[1] * sin(rot), s[2] + p[0] * sin(rot) + p[1] * cos(rot), s[3] + dz];

SITE_GARAGE = wa_site("garage");
SITE_DEPOT = wa_site("depot");
SITE_LIFT = wa_site("rim_lift");
SITE_THAW = wa_site("thaw");
SITE_LOADER = wa_site("loader");
SITE_DUMP = wa_site("dump");
SITE_SUB = wa_site("substation");
SITE_SURVEY = wa_site("survey");
SITE_STRANDED = wa_site("stranded");

// 判定圈：kind 只决定贴地虚线颜色；+X 是车库回收时的车头朝向
for (s = WA_HAUL_SITES)
    translate([s[1], s[2], s[3]]) rotate([0, 0, s[5]])
        nw_site(id = s[0], r = s[4],
                kind = s[0] == "garage" ? "garage"
                     : (s[0] == "depot" || s[0] == "loader" || s[0] == "stranded") ? "load" : "deliver");

// 调度站（第二车库）：与第一段同一套地表站建筑，敞口一侧朝站点朝向。救援把车送回最近的车库，
// 台地上出事就回这里；改装在南麓转运站（4.8）
GARAGE_ROT = SITE_GARAGE[5] - 90;
translate([SITE_GARAGE[1], SITE_GARAGE[2], SITE_GARAGE[3]]) rotate([0, 0, GARAGE_ROT])
{
    nw_garage();
    nw_garage_heat();
}
// 车队 3 台 CN171：两台随远征从南麓转运站出发（停在车库敞口外、与车道对齐、车头朝北），
// 一台留守台地调度站敞口外，供两翼接力
SITE_BASE = wa_s1_site("base");
for (k = [0 : 1])
    translate([SITE_BASE[1] + [13.5, 4.5][k], SITE_BASE[2] + 14, SITE_BASE[3]]) rotate([0, 0, SITE_BASE[5]])
        we_veh_transport(id = str("s1_cn171_", k), slot = 10 + k, speed = 0, equipment = true);
translate(wa_at(SITE_GARAGE, GARAGE_ROT, [29, 27])) rotate([0, 0, GARAGE_ROT + 90])
    we_veh_transport(id = "s1_cn171_2", slot = 12, speed = 0, equipment = true);

// 物资总库：库房在站点西北（站点朝向与库房正面平行），敞口朝两条来路之间；货场前排就是这张图的全部可运货物
DEPOT_ROT = SITE_DEPOT[5];
translate(wa_at(SITE_DEPOT, DEPOT_ROT, [0, 7])) rotate([0, 0, DEPOT_ROT]) nw_warehouse();
translate(wa_at(SITE_DEPOT, DEPOT_ROT, [-8, -14], 1.84)) rotate([0,0,DEPOT_ROT-90]) nw_semi(slots=4);
translate(wa_at(SITE_DEPOT, DEPOT_ROT, [8, -14], 1.84)) rotate([0,0,DEPOT_ROT-90]) nw_semi(slots=5);
DEPOT_CARGO = [["lining", 0], ["lining", 1], ["lining", 2], ["lining", 3], ["transformer", 0],
               ["cable", 0], ["pipe", 0], ["pipe", 1], ["survey_kit", 0], ["relay_module", 0], ["supply", 0]];
for (k = [0 : len(DEPOT_CARGO) - 1])
    translate(wa_at(SITE_DEPOT, DEPOT_ROT, [-21 + k * 3.8, -7])) rotate([0, 0, DEPOT_ROT + 90])
        nw_cargo(type = DEPOT_CARGO[k][0], home = "depot", idx = DEPOT_CARGO[k][1]);

// 东翼出渣装车站：跨车道溜槽（车道沿站点 +X）
translate([SITE_LOADER[1], SITE_LOADER[2], SITE_LOADER[3]]) rotate([0, 0, SITE_LOADER[5]]) nw_flint_loader();

// 东台地排土场：挡车埂 + 渣山；首车出渣后开放加油岛
translate([SITE_DUMP[1], SITE_DUMP[2], SITE_DUMP[3]]) rotate([0, 0, SITE_DUMP[5]])
{
    wa_spoil_dump(seed = 5);
    translate([-10, -27, 0]) we_prop_light_mast();
    nw_state(contract = "muck_first", when = "done") translate([-12, 26, 0]) nw_fuel_station();
}

// 西井口吊装台：门机 +X 指向井心，跨过井沿矿道把环片吊到井口上空；两份环片合同点亮门机顶的信标
LIFT_ROT = wa_to_shaft(SITE_LIFT[1], SITE_LIFT[2]);
translate([SITE_LIFT[1], SITE_LIFT[2], SITE_LIFT[3]]) rotate([0, 0, LIFT_ROT])
{
    wa_rim_gantry();
    nw_state(contract = "lining_ring", when = "done") wa_rim_gantry_lit();
    translate([14, 0, 36 + 9.9]) we_part_relay_beacon();
}

// 井下热融站：管廊朝井口方向，断管处结着冰瘤；供管后冒汽亮灯、开放加油岛
THAW_ROT = wa_to_shaft(SITE_THAW[1], SITE_THAW[2]) - 90;
translate([SITE_THAW[1], SITE_THAW[2], SITE_THAW[3]]) rotate([0, 0, THAW_ROT])
{
    wa_thaw_station();
    nw_state(contract = "thaw_heat", when = "pending") wa_thaw_burst();
    nw_state(contract = "thaw_heat", when = "done")
    {
        wa_thaw_lit();
        translate([-25, 8, 0]) nw_fuel_station();
    }
}

// 东井口变电站：+Y 朝井口；复电后新主变就位，井沿 4 座照明塔亮起
SUB_ROT = wa_to_shaft(SITE_SUB[1], SITE_SUB[2]) - 90;
translate([SITE_SUB[1], SITE_SUB[2], SITE_SUB[3]]) rotate([0, 0, SUB_ROT])
{
    wa_substation();
    nw_state(contract = "rim_power", when = "done") wa_substation_lit();
}
// S-1 service circuit. Place the amber markers on the inner shoulder, away from haul traffic.
nw_state(contract = "rim_power", when = "done")
    gk_flatten()
        for (a = [-112 : 1 : -58])
            let (p = [WA_SHAFT[0], WA_SHAFT[1]] + [cos(a), sin(a)] * 2048)
                translate([p[0], p[1], wa_ground(p[0], p[1])]) rotate([0, 0, a])
                {
                    gk_material([0.18,0.21,0.24]) translate([0,0,4]) cube([0.45,0.45,10], center=true);
                    gk_material([1,0.52,0.09], emission=7) translate([0,0,9]) cube([0.9,6,1.2], center=true);
                }
for (a = [-58, -55, -52, -49])
    let (p = [WA_SHAFT[0], WA_SHAFT[1]] + [cos(a), sin(a)] * 2060)
        translate([p[0], p[1], wa_ground(p[0], p[1])]) rotate([0, 0, a + 180])
        {
            nw_state(contract = "rim_power", when = "pending") wa_flood_mast(lit = false);
            nw_state(contract = "rim_power", when = "done") wa_flood_mast(lit = true);
        }

// 东北井壁监测站：+Y 朝井口；监测仪与中继模块到位后塔顶激光射向井壁
SURVEY_ROT = wa_to_shaft(SITE_SURVEY[1], SITE_SURVEY[2]) - 90;
translate([SITE_SURVEY[1], SITE_SURVEY[2], SITE_SURVEY[3]]) rotate([0, 0, SURVEY_ROT])
{
    wa_survey_post();
    nw_state(contract = "wall_watch", when = "done") wa_survey_lit();
}

// 深雪窝里的抛锚车 CN171-07（不进车队）：火石点火芯卸在车旁；向北一串绞盘桩通到排土场道路
translate(wa_at(SITE_STRANDED, SITE_STRANDED[5], [2, 13], 0.4)) rotate([0, 0, SITE_STRANDED[5] - 8])
    we_veh_transport(id = "s1_cn171_07", slot = 20, speed = 0, fleet = false);
translate(wa_at(SITE_STRANDED, SITE_STRANDED[5], [-3, 4])) rotate([0, 0, SITE_STRANDED[5]])
    nw_cargo(type = "flint_core", home = "stranded", idx = 0);
for (q = [[1243, 3728], [1258, 3758], [1266, 3790], [1270, 3822]])
    translate([q[0], q[1], wa_ground(q[0], q[1])]) nw_winch_post();

// 井口防坠护栏：从西到东护住整条南侧作业弧（甲板没有碰撞，护栏以内就是竖井）
for (a0 = [-136 : 8 : -48])
    translate([WA_SHAFT[0], WA_SHAFT[1], 0] + wa_polar(2046, a0 + 4, 650))
        wa_rim_guard(R = 2046, a0 = a0, a1 = a0 + 8);

// 服务道路折点外侧的照明塔（兼作绞盘锚点）
for (r = WA_HAUL_ROADS, i = [1 : len(r[0]) - 2])
    let (a = r[0][i - 1], b = r[0][i + 1], d = [b[0] - a[0], b[1] - a[1]] / norm([b[0] - a[0], b[1] - a[1]]),
         p = r[0][i] + [d[1], -d[0]] * (r[1] + 6))
        translate([p[0], p[1], wa_ground(p[0], p[1])]) we_prop_light_mast();

// ---- 4.8 S-1 远征：盆地、雪谷、天路与冰川（第二张货运地图，设计见 nextwandering-s1-expedition-design.md） ----
// 站点来自 WA_S1_SITES：[id, x, y, 地坪 z, 判定圈半径, 朝向, 作业台半径]，地坪与道路由 s1_network.py 压平铺好。

// 南麓 7 号升降井转运站（主车库）：车库敞口朝北，两条环路从停车坪北缘出发；改装（K）、补给（O）都在这里。
// 车队摆在 4.7 节（保持运载车在场景里的先后顺序）
translate([SITE_BASE[1], SITE_BASE[2], SITE_BASE[3]]) rotate([0, 0, SITE_BASE[5]])
    nw_site(id = "base", r = SITE_BASE[4], kind = "garage");
translate([SITE_BASE[1], SITE_BASE[2], SITE_BASE[3]]) rotate([0, 0, SITE_BASE[5] - 90])
{
    nw_garage(label = "LIFT 07");
    nw_garage_heat();
}

// 站点局部坐标 p = [沿行车方向, 左侧]（有路穿过的站点，朝向就是那条路的方向）→ 世界坐标
function s1_at(s, p, dz = 0) = wa_at(s, s[5], p, dz);
// 路旁两侧哪边是上坡（挖方一侧）：+1 左、-1 右
function s1_uphill(s, d = 14) = wa_ground(s1_at(s, [0, d])[0], s1_at(s, [0, d])[1]) >
                                wa_ground(s1_at(s, [0, -d])[0], s1_at(s, [0, -d])[1]) ? 1 : -1;
module s1_place(s, p, rot = 0, dz = 0) translate(s1_at(s, p, dz)) rotate([0, 0, s[5] + rot]) children();

// 判定圈（天路关口只有建筑，不是任务站点）
for (s = WA_S1_SITES)
    if (s[0] != "base" && s[0] != "pass_gate")
        translate([s[1], s[2], s[3]]) rotate([0, 0, s[5]])
            nw_site(id = s[0], r = s[4],
                    kind = (s[0] == "base_depot" || s[0] == "valley_camp" || s[0] == "glacier_camp") ? "load" : "deliver");

// 南麓物资库：东环路从站前穿过，库房在路北侧、敞口朝路；路与库门之间一排货物（远征前三章的物资都从这里出）
SITE_BDEPOT = wa_s1_site("base_depot");
s1_place(SITE_BDEPOT, [0, 14]) nw_warehouse();
BASE_DEPOT_CARGO = [["relay_module", 0], ["pipe", 0], ["pipe", 1], ["charge", 0], ["supply", 0],
                    ["cell", 0], ["survey_kit", 0], ["lining", 0], ["lining", 1]];
for (k = [0 : len(BASE_DEPOT_CARGO) - 1])
    s1_place(SITE_BDEPOT, [-19 + k * 3.8, 8], 90)
        nw_cargo(type = BASE_DEPOT_CARGO[k][0], home = "base_depot", idx = BASE_DEPOT_CARGO[k][1]);
s1_place(SITE_BDEPOT, [24, -10]) we_prop_light_mast(winch = false);

// 02 号雷达站中继台：支路尽头的八角坪台，车开上去卸模块；坪台边一间设备棚和天线桅，接通后桅顶信标亮起
module s1_relay_pad(r = 14.5)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 3.6)
        {
            cylinder(r1 = r, r2 = r - 0.9, h = 0.42, $fn = 8);
            translate([0, 0, -0.6]) cylinder(r = r, h = 0.62, $fn = 8);
        }
        we_m_hazard(0.8)
            for (k = [0 : 7]) rotate([0, 0, k * 45 + 22.5]) translate([r - 2.2, 0, 0.43]) we_boxc([0.5, 4.2, 0.03]);
    }
}
SITE_R02 = wa_s1_site("radome02");
s1_place(SITE_R02, [0, 0]) s1_relay_pad();
s1_place(SITE_R02, [4, 15], -90) we_prop_hut(seed = 31, winch = false);
s1_place(SITE_R02, [-11, 11], 40) wa_antenna_mast(h = 14, seed = 7, collision = "mesh");
nw_state(contract = "radio_02", when = "done")
    s1_place(SITE_R02, [-11, 11], 40, 14.3) we_beacon_lamp(r = 0.34, c = we_LAMP_RED(), e = 40.0);

// 雪谷施工营地：雪谷路从营地中间穿过；左侧两栋工棚，右侧钢梁堆放场；供暖后右侧加油岛开放、锅炉冒汽
SITE_VALLEY = wa_s1_site("valley_camp");
s1_place(SITE_VALLEY, [-13, 16]) wa_work_hut(seed = 311, w = 20, d = 9, h = 7, collision = "mesh");
s1_place(SITE_VALLEY, [13, 17]) wa_work_hut(seed = 314, w = 18, d = 9, h = 6, collision = "mesh");
for (k = [0 : 1])
    s1_place(SITE_VALLEY, [-21 + k * 4.2, -13], 90) nw_cargo(type = "girder", home = "valley_camp", idx = k);
s1_place(SITE_VALLEY, [22, -14]) we_prop_light_mast(winch = false);
nw_state(contract = "valley_heat", when = "done")
{
    s1_place(SITE_VALLEY, [4, -12]) nw_fuel_station();
    s1_place(SITE_VALLEY, [-8, 16], 0, 7.2) we_boiler_vent(seed = 41);
}

// 天路关口：路左侧岗亭、右侧红绿灯；雪崩堆清掉之前一直亮红灯
SITE_GATE = wa_s1_site("pass_gate");
s1_place(SITE_GATE, [6, 12]) we_prop_hut(seed = 17, winch = false);
s1_place(SITE_GATE, [-14, 12]) we_prop_light_mast(winch = false);
nw_state(contract = "pass_clear", when = "pending") s1_place(SITE_GATE, [-6, -6.5], 180) we_prop_signal(go = false, winch = false);
nw_state(contract = "pass_clear", when = "done") s1_place(SITE_GATE, [-6, -6.5], 180) we_prop_signal(go = true, winch = false);

// 东坡雪崩点：雪崩堆横在判定圈上坡 32 m 处（带碰撞，堵死路面），堆身偏向挖方一侧、靠着山坡，
// 不悬在下坡的填方外；爆破清理后只剩上坡一侧路肩的残雪
SITE_SLIDE = wa_s1_site("slide");
nw_state(contract = "pass_clear", when = "pending")
    s1_place(SITE_SLIDE, [32, s1_uphill(SITE_SLIDE) * 5]) wa_avalanche_debris(L = 24, W = 30, h = 7.0, seed = 3);
nw_state(contract = "pass_clear", when = "done")
    for (k = [0 : 1])
        s1_place(SITE_SLIDE, [22 + k * 16, s1_uphill(SITE_SLIDE) * 14]) wa_avalanche_debris(L = 12, W = 8, h = 3.0, seed = 7 + k);

// 断涧桥：天路在融水冲沟两岸断开（各自按路坡压平），桥按两头路面高度带纵坡；
// 交第一段钢梁后南岸推出半跨，两段交齐合龙成钢桥（桥面按压实路面算）
S1_BR = [for (b = WA_S1_BRIDGES) if (b[0] == "sky_road") b][0];
S1_BR_A = S1_BR[1];
S1_BR_B = S1_BR[2];
S1_BR_LEN = norm([S1_BR_B[0] - S1_BR_A[0], S1_BR_B[1] - S1_BR_A[1]]);
S1_BR_MID = (S1_BR_A + S1_BR_B) / 2;
S1_BR_DEPTH = S1_BR_MID[2] - wa_ground(S1_BR_MID[0], S1_BR_MID[1]);
translate(S1_BR_MID) rotate([0, 0, atan2(S1_BR_B[1] - S1_BR_A[1], S1_BR_B[0] - S1_BR_A[0])])
    rotate([0, asin((S1_BR_A[2] - S1_BR_B[2]) / S1_BR_LEN), 0])
{
    nw_state(contract = "gully_bridge", when = "pending") nw_bridge_closed(length = S1_BR_LEN);
    nw_state(contract = "gully_bridge", when = "half") translate([-S1_BR_LEN / 2, 0, 0]) nw_launch_span(length = S1_BR_LEN / 2 - 2);
    nw_state(contract = "gully_bridge", when = "done") nw_steel_bridge(length = S1_BR_LEN, depth = S1_BR_DEPTH, deck = true);
}

// 天路避险屋：东缘台地上的穹顶屋 + 电台天线；补给送到后开放加油
SITE_HUT = wa_s1_site("pass_hut");
s1_place(SITE_HUT, [-2, 17]) we_bldg_dome_habitat(r = 7);
s1_place(SITE_HUT, [-14, 15], 30) wa_antenna_mast(h = 12, seed = 9, collision = "mesh");
s1_place(SITE_HUT, [14, 14]) we_prop_light_mast(winch = false);
nw_state(contract = "pass_hut", when = "done") s1_place(SITE_HUT, [0, -12]) nw_fuel_station();

// 冰川测量营：冰川末端的两间测量小屋 + 形变监测桅；右侧备用电池与标桩；测量仪送到后监测桅上线、开放加油
SITE_GCAMP = wa_s1_site("glacier_camp");
s1_place(SITE_GCAMP, [-10, 14]) we_prop_hut(seed = 23, winch = false);
s1_place(SITE_GCAMP, [3, 15]) we_prop_hut(seed = 26, winch = false);
s1_place(SITE_GCAMP, [16, 15]) wa_survey_post(h = 16);
s1_place(SITE_GCAMP, [-18, -12], 90) nw_cargo(type = "cell", home = "glacier_camp", idx = 0);
s1_place(SITE_GCAMP, [-13, -12], 90) nw_cargo(type = "poles", home = "glacier_camp", idx = 0);
nw_state(contract = "glacier_survey", when = "done")
{
    s1_place(SITE_GCAMP, [16, 15]) wa_survey_lit(h = 16);
    s1_place(SITE_GCAMP, [4, -12]) nw_fuel_station();
}

// 下冰川裂缝区：测量车一头扎进便道边的裂缝雪桥；送去电池后它自己爬出来，停在路肩上
SITE_CREV = wa_s1_site("crevasse");
nw_state(contract = "crevasse_rescue", when = "pending")
    s1_place(SITE_CREV, [4, 15], 70, -1.2) rotate([0, 24, 0]) wa_polar_suv(seed = 41, collision = "mesh");
nw_state(contract = "crevasse_rescue", when = "done")
    s1_place(SITE_CREV, [-16, -8]) wa_polar_suv(seed = 41, collision = "mesh");
for (sx = [-7, 9]) s1_place(SITE_CREV, [sx, 9]) nw_winch_post();

// 冰瀑：阶梯顶端红灯（标桩插好前不建议满载下行）；插好后沿冰瀑阶梯两侧一路亮起频闪标桩
SITE_FALL = wa_s1_site("icefall");
nw_state(contract = "icefall_poles", when = "pending") s1_place(SITE_FALL, [0, -7], 180) we_prop_signal(go = false, winch = false);
S1_GLACIER = wa_s1_road("glacier_road");
nw_state(contract = "icefall_poles", when = "done")
    nw_marker_poles(pts = s1_road_edge(S1_GLACIER, 2050, 2560, 2, S1_GLACIER[1] / 2 + 1.4));

// 回头弯：每个弯心小岛上一座照明桅
for (h = WA_S1_HAIRPINS) translate([h[0], h[1], h[2]]) we_prop_light_mast(winch = false);

// 山路两侧橙色标杆（每 40 m 一对），雪天和夜里看得出路肩
function s1_road_edge(r, y0 = -1e9, y1 = 1e9, every = 4, off = 5) =
    let (P = r[2], n = len(P))
    [for (i = [1 : every : n - 2]) if (P[i][1] >= y0 && P[i][1] <= y1)
        let (t = [P[i + 1][0] - P[i - 1][0], P[i + 1][1] - P[i - 1][1]], l = max(norm(t), 1e-3),
             nx = -t[1] / l, ny = t[0] / l)
        for (sd = [-1, 1]) [P[i][0] + nx * sd * off, P[i][1] + ny * sd * off, P[i][2]]];
for (name = ["valley_road", "sky_road", "glacier_road", "col_road"])
    let (r = wa_s1_road(name)) nw_marker_poles(pts = s1_road_edge(r, -1e9, 1e9, 4, r[1] / 2 + 2.2));

// ============================================================================
// 5. 竖井：宽阔井口环 36 扇区 + 高密度井壁城市 36 扇区 × 6 深度带 + 井底
// ============================================================================
RIM_Z = 651.2;
WALL_BANDS = [
    [  100,   515, 1.00],
    [ -450,   100, 0.88],
    [-1000,  -450, 0.65],
    [-1600, -1000, 0.42],
    [-2200, -1600, 0.24],
    [-2800, -2200, 0.12],
];
for (k = [0 : 35])
    translate([WA_SHAFT[0], WA_SHAFT[1], 0] + wa_polar(WA_SHAFT_R, k * 10 + 5, RIM_Z))
        wa_shaft_rim_sector(R = WA_SHAFT_R, a0 = k * 10, a1 = k * 10 + 10, zt = RIM_Z, seed = k + 1);
for (k = [0 : 35], b = WALL_BANDS)
    translate([WA_SHAFT[0], WA_SHAFT[1], 0] + wa_polar(WA_SHAFT_R, k * 10 + 5, (b[0] + b[1]) / 2))
        wa_shaft_wall_sector(R = WA_SHAFT_R, a0 = k * 10, a1 = k * 10 + 10, z0 = b[0], z1 = b[1], detail = b[2],
                             seed = k * 7 + round(b[0] / 100) + 40);
translate([WA_SHAFT[0], WA_SHAFT[1], WA_SHAFT_FLOOR]) wa_shaft_floor(R = WA_SHAFT_R - 20);

// ============================================================================
// 6. 局部云层锚点（游戏按 kind 在镜头时间上调度体积云）
// ============================================================================
// 南壁西侧的云团与贴着 03 号雷达站基座翻过山脊的云帽。
translate([-505, 2230, 640]) wa_cloud_anchor(kind = "face", outer = 750, half = 230, edge = 285, ext = 0.0075, noise = 0.0060);
translate([-155, 3140, WA_SUMMIT[2] - 34]) wa_cloud_anchor(kind = "summit", outer = 420, half = 68, edge = 165, ext = 0.0090, noise = 0.012);
// 掘进机台地的低雾，越过井口边缘时仍留在接近地面的高度。
translate([-120, 3680, WA_PLATEAU_Z + 43]) wa_cloud_anchor(kind = "yard", outer = 710, half = 85, edge = 235, ext = 0.0068, noise = 0.0080);
// 深井里的积雾和偏向东侧井壁、位置更高的游离雾团。
translate([WA_SHAFT[0] - 170, WA_SHAFT[1], -1720]) wa_cloud_anchor(kind = "shaft", outer = 2180, half = 1020, edge = 330, ext = 0.0038, noise = 0.0026);
translate([WA_SHAFT[0] + 760, WA_SHAFT[1] - 110, -940]) wa_cloud_anchor(kind = "shaft_wisps", outer = 1070, half = 880, edge = 420, ext = 0.0036, noise = 0.0048);
// 拉升时从井口外逐渐合拢的高空层积云海。
translate([WA_SHAFT[0], WA_SHAFT[1], 2400]) wa_cloud_anchor(kind = "sea", outer = 36000, half = 880, inner = 2050, edge = 2600, ext = 0.0048, noise = 0.0038);

// ============================================================================
// 7. 地球层（1:1000，R = 6371 m）：换层时镜头在南极点上空 110 km
// ============================================================================
EARTH_R = 6371;
SWAP_ALT = 35000;
EARTH_C = [WA_SHAFT[0], WA_SHAFT[1], SWAP_ALT - EARTH_R - 110];
// 61 s 时太阳在相机左前方的地平线切线上
SUN_DIR = [-0.30, 0.94, -0.19];
translate(EARTH_C) wa_earth_layer(R = EARTH_R)
{
    we_sky_earth_surface(R = EARTH_R);
    translate(SUN_DIR / norm(SUN_DIR) * 150000) we_sky_sun(r = 4000);   // 放大日轮：bloom 夹住单像素亮度，眩光大小靠发光面积
    scale([8, 8, 8]) we_sky_stars(star_r = 52500, band_normal = [0.62, -0.18, 0.76]);
}
// 大气边缘环放在顶层（游戏每帧滑到切线圆并朝向镜头；68 s 点火后自动隐去，改由真实径向光刺勾勒轮廓）
translate(EARTH_C) we_sky_earth_limb(R = EARTH_R, view_dir = [0, 0, 1]);

// ============================================================================
// 8. 镜头轨道（路径 "antarctic"，0–78 s；精细逐秒对位参考视频）
// ============================================================================
module ak(t, eye, target, fov = 38, roll = 0, ease = "linear")
{
    gk_camera_lookat_key(eye = eye, target = target, path = "antarctic", t = t, fov = fov, roll = roll, ease = ease);
}

// ---- 节拍 1：纪念广场（0–10 s），中长焦 33°，缓慢垂直爬升 + 微前推，俯角单调下压绝不抬头露天空 ----
ak(0.0,  [-1.5, -12.0,   2.1], [-0.4,   31,   1.6], fov = 33, ease = "in");
ak(2.0,  [-1.4, -11.0,   3.2], [-0.5,   32,   2.5], fov = 33);
ak(4.0,  [-1.3,  -9.0,   5.4], [-0.8,   36,   4.1], fov = 33);
ak(6.0,  [-1.0,  -4.8,  10.4], [-1.6,   48,   6.8], fov = 33);
ak(8.0,  [-0.5,   4.5,  21.5], [-2.5,   88,  11.5], fov = 33);
ak(10.0, [ 0.0,  34.0,  60.0], [-2.0,  260,  17.0], fov = 34);

// ---- 节拍 2–3：越过前山、雪谷工地、高净空平顺掠过前山雪脊、贴主峰南壁爬升（10–23.5 s，18-21 s 绝不提前露天空与雷达站！） ----
ak(12.0, [ 2.0,  205,  228], [  0,  770,   72], fov = 36);
ak(14.0, [ 3.0,  535,  348], [  0, 1280,  138], fov = 38);
ak(16.0, [ 2.0, 1020,  470], [  0, 1880,  245], fov = 38);
ak(17.5, [ 0.0, 1470,  545], [  6, 2400,  375], fov = 38);
ak(19.0, [ -4,  1930,  580], [ 14, 2900,  515], fov = 38);
ak(20.5, [ -9,  2345,  660], [ 20, 3160,  660], fov = 38);
ak(22.0, [-14,  2670,  810], [ 24, 3160,  835], fov = 38);
ak(23.5, [-18,  2860,  905], [ 24, 3160,  922], fov = 38);

// ---- 节拍 4：直线稳步逼近并从 03 号雷达站【左侧】紧贴掠过（25–28 s，27 s 雷达罩占满右下象限） ----
ak(25.0, [-18,  2960,  958], [ 22, 3160,  962], fov = 38);
ak(26.0, [-17,  3020,  976], [ 16, 3180,  968], fov = 38);
ak(27.0, [-15,  3082,  986], [  6, 3320,  948], fov = 39);
ak(28.0, [-10,  3162,  978], [ -6, 3680,  865], fov = 41);

// ---- 节拍 5：恒速平顺滑过 1 号双塔挖掘机（32 s 从左侧滑出）→ 2 号 V 形巨机（32–34 s 居中偏右）→ 井口大环堤（37 s 环路居中下、38.8 s 退出底缘） ----
ak(29.5, [ 10,  3285,  948], [ 42, 3860,  768], fov = 43);
ak(31.0, [ 30,  3400,  918], [125, 4000,  698], fov = 44);
ak(32.5, [ 38,  3505,  894], [168, 4120,  635], fov = 44);
ak(34.0, [ 28,  3595,  880], [120, 4240,  550], fov = 45);
ak(35.5, [ 12,  3670,  875], [ 38, 4380,  435], fov = 46);
ak(37.0, [  0,  3740,  878], [  0, 4520,  295], fov = 47, roll = 0);

// ---- 节拍 6–7：无横滚（roll=0）平顺越过井口南沿（38.8–39 s 退出底缘）→ 推至井心垂直俯视 → 缓慢垂直拉升（38.5–52 s） ----
ak(38.5, [  0,  3910,  904], [  0, 4620,  -80], fov = 49, roll = 0);
ak(40.2, [  0,  4340,  995], [  0, 4980, -1150], fov = 51, roll = 0);
ak(42.2, [  0,  5090, 1240], [  0, 5440, -2300], fov = 52, roll = 0);
ak(44.8, [  0,  5780, 1640], [  0, 5860, -2500], fov = 52, roll = 0);
ak(47.5, [  0,  5980, 2140], [  0, 5992, -2500], fov = 52, roll = 0);
ak(50.0, [  0,  6000, 2750], [  0, 6001, -2500], fov = 52, roll = 0);
ak(52.0, [  0,  6000, 3680], [  0, 6001, -2500], fov = 52, roll = 0);

// ep(th, ph, h) = 球心 + (R + h) · 单位向量(余纬 th, 方位 ph)；ph = +90 是 +Y 一侧（沿视线前飞！）
function ep(th, ph, h) = EARTH_C + (EARTH_R + h) * [sin(th) * cos(ph), sin(th) * sin(ph), cos(th)];
function edir(yaw, pitch) = [-sin(yaw) * cos(pitch), cos(yaw) * cos(pitch), sin(pitch)];

// ---- 节拍 8：指数急速拉升至 35 km（井口 52 s 刚露四角雪面、54-56 s 每秒约缩半），56.8 s 起平顺预倾衔接地球层 ----
ak(54.0, [  0,  6000,  5850], [  0, 6001, -2500], fov = 52, roll = 0);
ak(55.5, [  0,  6000, 12400], [  0, 6001, -2500], fov = 52, roll = 0);
ak(56.8, [  0,  6000, 24000], [  0, 7900, -2500], fov = 50, roll = 6);
// ease="split" 隔离 1:1 地面层与 1:1000 地球层的空间切线/速度；57.48s 与 57.52s 在粉色极光白幕换层帧保持完全一致的世界朝向（world_pitch=-82°, roll=+16°），零角度跳变！
ak(57.48, [ 0,  6000, SWAP_ALT], [ 0, 6000, SWAP_ALT] + edir(0, -82.0) * 1000, fov = 48, roll = 16, ease = "split");

// ---- 节拍 9–10：地球层（1:1000）----

// 贴近地球弧面单调后拉（57.52–65.8 s，ph = +90，th 从 34.5° 单调递减至 22.5°）：
//   镜头朝 +Y 望向远去的左上地平线，机身沿 -Y 向后滑过极光云海 -> 云海自右下向左上地平线平顺奔流（与原片光流方向完全一致），
//   57.5–59 s 俯视云海，59 s 地平线才探进左上角；太阳由游戏贴着大气弧摆放（RaisedSunDirection），59.5 s 进画、62.4 s 没入弧后；
//   仰角按参考片亮的大气弧对位，roll 从 +16° 单调旋至 +73°！
// [t, th, h, yaw, local_pitch, roll, fov, ease]
EARTH_NEAR = [
    [57.52, 34.5,  190, 0, -47.5, 16,   48, "split"],
    [58.5,  33.1,  250, 2, -49.5, 22,   46, "linear"],
    [59.0,  32.35, 278, 3, -46.5, 24.5, 45, "linear"],   // 59 s 地平线才从左上角探进来，59.5 s 迅速抬起
    [59.5,  31.6,  305, 4, -38.0, 27,   44, "linear"],
    [60.6,  29.8,  345, 5, -35.0, 30,   43, "linear"],
    [61.8,  27.9,  370, 4, -36.0, 36,   42, "linear"],
    [63.2,  25.8,  395, 3, -44.5, 44,   42, "linear"],   // 62.4 s 太阳没入弧后，镜头压向夜面
    [64.5,  24.0,  425, 1, -55.0, 58,   42, "linear"],   // 64.7 s 大气弧退出左上角
    [65.8,  22.5,  465, 0, -65.5, 73,   42, "linear"],
];
for (e = EARTH_NEAR)
    ak(e[0], ep(e[1], 90, e[2]), ep(e[1], 90, e[2]) + edir(e[3], e[4] - e[1]) * 1000, fov = e[6], roll = e[5], ease = e[7]);

// 点火前无缝跨过正下方并沿同一条后拉弧线持续升空归中（67.1–78.0 s，ph = +90，th 继续单调递减 21.4° -> 2.0°）：
//   全程零速度反转、零翻滚！65.8 s（roll=+73°）无缝跨过天底到 67.1 s（roll=-104°）；
//   67.5–68.0 s 光柱向右下 4 点钟方向射出并点亮南极波前；69–70 s 地球左缘稳居画面左侧、右缘在画外；72–78 s 居中缓停！
// [t, th, ph, h, target_offset_from_earth_c, fov, roll]
EARTH_PULL = [
    [67.1, 21.4, 90,   600, [    0, 1250, 5150], 42, -104],
    [68.0, 21.0, 90,  1400, [    0, 1250, 4050], 42,  -98],
    [68.8, 20.6, 90,  2700, [    0, 1650, 2350], 42,  -93],
    [69.6, 19.8, 90,  4600, [    0, 1200, 1050], 42,  -91],
    [70.2, 17.6, 90,  7300, [    0,  560,  250], 41,  -90],
    [71.0, 12.8, 90, 12900, [ -850,  600,    0], 40,  -90],   // 71 s 半径 ≈ 0.27 画宽，略偏上
    [72.0,  7.2, 90, 20300, [-1600, -250,    0], 40,  -90],   // 72 s ≈ 0.19 画宽，略偏左上
    [73.0,  4.8, 90, 26000, [-1750, -150,    0], 40,  -90],
    [74.0,  3.6, 90, 30900, [-1250, -500,    0], 40,  -90],
    [76.0,  2.6, 90, 33600, [ -900, -800,    0], 40,  -90],
];
for (e = EARTH_PULL)
    ak(e[0], ep(e[1], e[2], e[3]), EARTH_C + e[4], fov = e[5], roll = e[6]);

ak(78.0, ep(2.0, 90, 35400), EARTH_C + [-700, -650, 0], fov = 40, roll = -90, ease = "out");

include <motor_pool.scad>
