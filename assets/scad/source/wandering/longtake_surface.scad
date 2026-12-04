// ============================================================================
// longtake_surface.scad — NextWandering 54 秒太空拉远长镜头 × 极地露天矿坑越野
//
// 严格对齐目标长镜头调度（t = 0..54 s，单场景三层宇宙栈无缝贯通，无切屏）：
//   Beat 1 (0–4.6s)   : 明亮暴雪矿坑低机位迎车 → 侧拉俯瞰 8x8 运矿重卡车队（向右行驶）
//   Beat 2 (4.6–9.8s) : 斜向拉升穿过高耸塔吊/黄舱吊臂群与采矿雪道
//   Beat 3 (9.8–16.5s): 贴脸掠过巨型斗轮挖掘机锯齿巨轮与桁架长臂，俯冲穿过 18 m 履带拱门底盘
//   Beat 4 (16.5–22.4s): 腾空飞跃 3 条并排红蓝光轨斜坡传送带，直面北侧行星发动机装甲巨壁
//   Beat 5 (22.4–25.4s): 沿巨壁冲入翻滚冷灰高空云海
//   Beat 6 (25.4–30.6s): 跃出云层俯瞰巨型炽橙 12 辐射桁架环形喷口与蓝白主光柱
//   Beat 7 (30.6–34.8s): 紧贴主光柱垂直冲破平流层，展现蔚蓝地球大气弧与远方细针光柱
//   Beat 8 (34.8–41.0s): 俯瞰覆盖欧亚大陆的 65 道纤细蓝白光针 → 飞离地球弧面进入漆黑深空
//   Beat 9 (41.0–48.2s): 远望蓝环暗面地球与耀眼太阳 → 高速倒飞穿过领航员空间站四层巨环走廊
//   Beat 10(48.2–54.0s): 宏大宇宙定格：领航员国际空间站占右侧 60%，左侧深空微小地球与太阳
//
// 任意时刻按 Tab 立刻切回地面 1:1 可玩极地露天矿坑，开启 SnowRunner 8x8 越野与火石转运！
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering.scad>

$fn = 12;

// ---- Layer 1: 1 km 明亮极地雪原露天矿坑地形（176x176 格，<=180 物理网格上限） ----
TERR = [
    "gkterr1",
    [1000, 1000],
    [176, 176],
    2075,
    [0.0, 2.4, 0.45, 58.0],
    undef,
    "alpine",
    [
        // 东西远侧与南侧冰封矿山脊，形成明亮极地冰雪山谷天际线
        ["ridge", [[-450, -340], [-420, 40], [-430, 420]], 165, 58],
        ["ridge", [[450, -320], [420, 80], [440, 440]], 175, 64],
        ["mountain", [-310, 430], 175, 48, 0.55],
        ["mountain", [330, 440], 185, 52, 0.55],
        ["mountain", [-290, -420], 155, 36, 0.45],
        ["mountain", [290, -410], 160, 38, 0.45],

        // 东侧深雪采掘槽谷（南/东线 SnowRunner 深雪挑战区）
        ["river", [[88, -145], [112, -45], [118, 55], [104, 155], [76, 235]], 52, 2.6],
        // 西侧冰蚀浅沟（北/西线黑冰断桥跨越区）
        ["river", [[-115, -35], [-74, -18], [-45, -8]], 26, 2.5],

        // 运矿主干车辙雪道（7.5 m 窄车辙，在纯白雪原上勾勒清晰工业胎印，直抵 3 号火石中继台）
        ["road", [[-185, -172], [-70, -172], [35, -168], [82, -120], [82, 25], [72, 230]], 7.8],
        // 伴行矿道与西侧黑冰断桥捷径
        ["road", [[-165, -152], [-45, -152], [-74, -85], [-74, 85], [18, 125], [72, 230]], 6.8],

        // 纯白雪面压实作业坪（视觉亮白积雪，物理保持 kFlagPad = PackedRoad 承重！）
        ["pad", [-45, -170], [116, 54], 0, 14, "snow"],
        ["pad", [72, 230], [48, 48], 0, 14, "snow"],

        // 全局涂色：全域覆盖明亮极地白雪（还原视频白茫茫暴雪矿坑质感！）
        ["paint", [[-510, -510], [510, -510], [510, 510], [-510, 510]], "snow"],
        // 东西远侧矿壁浅雪风蚀冻岩（保留 ShallowSnow 4 态地表之一）
        ["paint", [[-510, -510], [-240, -510], [-240, 510], [-510, 510]], "rock_high"],
        ["paint", [[240, -510], [510, -510], [510, 510], [240, 510]], "rock_high"],
        // 西侧黑冰断桥区域（BlackIce = Rock）
        ["paint", [[-108, -110], [-42, -110], [-42, 95], [-108, 95]], "rock"]
    ]
];

gk_terrain(TERR, detail = true);

// L1 远景无垠极地冰原裙边（仅 Ground 阶段显示，入轨后自动隐藏绝不穿帮太空！）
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
we_far_ice_horizon();

// ---- Beat 1: 3 台满载矿石与火石核心的 CN171-11 8x8 重型运载车（朝 +X 向右驰骋！） ----
translate([-48, -172, gk_terrain_height(TERR, -48, -172)])
    rotate([0, 0, 0]) we_veh_transport(id = "cn171_373", slot = 0);
translate([-76, -154, gk_terrain_height(TERR, -76, -154)])
    rotate([0, 0, -3]) we_veh_transport(id = "cn171_374", slot = 1);
translate([-18, -142, gk_terrain_height(TERR, -18, -142)])
    rotate([0, 0, 6]) we_veh_transport(id = "cn171_375", slot = 2);

// ---- Beat 2: 矿坑高耸斜拉塔吊/黄舱吊臂群（镜头 t=5–10s 直接从塔吊吊臂间穿行！） ----
ter_place(TERR, -42, -130) we_prop_crane(h = 42, jib = 34, yaw = 22);
ter_place(TERR,  -6, -124) we_prop_crane(h = 50, jib = 38, yaw = -35);
ter_place(TERR,  28, -132) we_prop_crane(h = 44, jib = 32, yaw = 148);
ter_place(TERR, -58,  -82) we_prop_crane(h = 52, jib = 40, yaw = 14);
ter_place(TERR, -14,  -78) we_prop_crane(h = 46, jib = 36, yaw = -52);
ter_place(TERR,  34,  -80) we_prop_crane(h = 54, jib = 40, yaw = 165);
ter_place(TERR, -38,  -34) we_prop_crane(h = 44, jib = 32, yaw = 38);
ter_place(TERR,  58,  -28) we_prop_crane(h = 48, jib = 36, yaw = -140);

// 矿道沿线照明灯柱与深雪谷绞盘锚点
for (mx = [-95, -55, -15, 25, 65])
    ter_place(TERR, mx, -186) we_prop_light_mast();
ter_place(TERR, 94, -95) we_prop_pylon();
ter_place(TERR, 108, -18) we_prop_pylon();
ter_place(TERR, 96,  48) rotate([0, 0, 118]) we_veh_fuel_tanker();
ter_place(TERR, 94, 122) we_prop_pylon();
ter_place(TERR, 92, 185) we_prop_pylon();
ter_place(TERR, 82,  16) we_prop_boulder(seed = 14);
ter_place(TERR, 76,  86) we_prop_boulder(seed = 17);
ter_place(TERR, 62, 158) we_prop_boulder(seed = 21);

// 西侧北线黑冰高架断桥（保留 SnowRunner 冰桥路线）
ter_place(TERR, -74, -46) rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.4);
ter_place(TERR, -74,   4) rotate([0, 7, 90]) we_road_ice_bridge(length = 48, deck_z = 3.7);
ter_place(TERR, -74,  56) rotate([0, 0, 90]) we_road_ice_bridge(length = 44, deck_z = 3.4);

// ---- Beat 3: 双巨型斗轮挖掘机阵（主 BWE 朝 152° -> 巨型斗轮高悬左上、斜桁架贯通右下、履带拱门对准镜头！） ----
ter_place(TERR,  28,  36) rotate([0, 0, 152]) we_mega_bwe();
ter_place(TERR, -98,  86) rotate([0, 0,  28]) we_mega_bwe();

// ---- Beat 4: 3 条并排 260 m 红蓝灯带斜坡传送带通道 + 东侧 3 号火石中继交付坪 ----
ter_place(TERR, -28, 140) we_bldg_conveyor(length = 260, slope = 12);
ter_place(TERR,   0, 140) we_bldg_conveyor(length = 260, slope = 12);
ter_place(TERR,  28, 140) we_bldg_conveyor(length = 260, slope = 12);
ter_place(TERR,  72, 230) we_bldg_relay_pad();

// 矿坑两侧冰封工业废墟与建筑群
ter_place(TERR, -175,  140) rotate([0, 0,  14]) we_bldg_frozen_tower(h = 95,  tilt = 6,  seed = 1);
ter_place(TERR,  185,  150) rotate([0, 0, -16]) we_bldg_frozen_tower(h = 115, tilt = -8, seed = 2);
ter_place(TERR, -210,  310) rotate([0, 0,  10]) we_bldg_frozen_tower(h = 148, tilt = 5,  seed = 3);
ter_place(TERR,  220,  325) rotate([0, 0,  22]) we_bldg_frozen_tower(h = 142, tilt = -7, seed = 4);

// ---- Beat 4–6: 行星发动机巨型装甲本体（北移至 y = 1120，底座前缘止于 y = 560，彻底解放前方矿坑与传送带！） ----
translate([0, 1120, -25]) we_mega_engine(scale_k = 1.0);
translate([0, 1120, 520]) we_sky_cloud_ring();
translate([0, 1120, 710]) we_mega_nozzle();

// ---- Layer 2 (Beat 7–8, t=30.6–41.0s): 轨道视角暖褐大陆云海地球弧面 + 65 道纤细蓝色光针 ----
translate([0, 1120, 1620]) we_sky_earth_arc();

// ---- Layer 3 (Beat 9–10, t=41.0–54.0s): 漆黑深空同心蓝环暗面地球+太阳，以及四环领航员国际空间站 ----
// 地球光环 rotate([-27,0,0]) 正对俯仰 +27° 的深空机位；空间站 rotate([-22,0,-56]) 呈经典 3/4 透视面向左前！
translate([0, 1120, 1620]) rotate([-27, 0, 0]) we_sky_earth_sun();
translate([320, -4075, 4155]) rotate([-22, 0, -56]) we_sky_station_hero();

// ============================================================================
// 54 秒一镜到底轨道（23 帧连续平滑无跳切，精准对齐 wandering_clone.mp4 00:02..00:55）
// ============================================================================

// Beat 1 (0.0s -> 4.6s): 低机位迎车强白大灯 → 贴车侧掠过巨轮与矿斗 → 拉高 45° 俯瞰雪原重卡车队
gk_camera_lookat_key(eye = [-34.0, -177.2,  2.0], target = [-47.0, -172.0,  2.3], path = "longtake", t = 0.0,  fov = 38, ease = "linear");
gk_camera_lookat_key(eye = [-24.0, -186.0,  5.2], target = [-30.0, -170.0,  2.8], path = "longtake", t = 2.2,  fov = 42, ease = "inout");
gk_camera_lookat_key(eye = [-48.0, -208.0, 20.0], target = [-18.0, -158.0,  3.0], path = "longtake", t = 4.6,  fov = 44, ease = "inout");

// Beat 2 (4.6s -> 9.8s): 加速拔高直接穿过高耸斜拉塔吊/黄舱吊臂森林
gk_camera_lookat_key(eye = [-22.0, -148.0, 48.0], target = [  6.0,  -86.0, 14.0], path = "longtake", t = 7.4,  fov = 48, ease = "inout");
gk_camera_lookat_key(eye = [-14.0,  -95.0, 60.0], target = [  2.0,  -12.0, 28.0], path = "longtake", t = 9.8,  fov = 48, ease = "inout");

// Beat 3 (9.8s -> 16.5s): 贴脸掠过斜向巨型斗轮挖掘机锯齿巨轮与长臂，再低空俯冲穿过 18 m 履带底盘大拱门！
gk_camera_lookat_key(eye = [-10.0,  -42.0, 56.0], target = [ -2.0,   54.0, 34.0], path = "longtake", t = 12.6, fov = 50, ease = "inout");
gk_camera_lookat_key(eye = [ 54.0,   22.0,  5.8], target = [-12.0,   58.0,  7.5], path = "longtake", t = 15.8, fov = 54, ease = "inout");
gk_camera_lookat_key(eye = [ 18.0,   42.0,  6.2], target = [ -6.0,   98.0, 14.0], path = "longtake", t = 16.6, fov = 54, ease = "inout");

// Beat 4 (16.6s -> 22.4s): 腾空飞跃 3 条红蓝灯带斜坡传送带，直面远方庞大行星发动机装甲巨壁
gk_camera_lookat_key(eye = [  0.0,  132.0, 48.0], target = [  0.0,  360.0, 52.0], path = "longtake", t = 19.2, fov = 50, ease = "inout");
gk_camera_lookat_key(eye = [-34.0,  395.0, 195.0], target = [ 0.0,  980.0, 360.0], path = "longtake", t = 22.4, fov = 50, ease = "inout");

// Beat 5 (22.4s -> 25.4s): 沿黑色装甲巨壁冲穿高空翻滚冷灰云海
gk_camera_lookat_key(eye = [-72.0,  740.0, 530.0], target = [ 0.0, 1120.0, 680.0], path = "longtake", t = 25.4, fov = 52, ease = "inout");

// Beat 6 (25.4s -> 30.2s): 跃出云海俯瞰清晰 12 辐射桁架炽橙巨型喷口 + 翻滚云环 + 纤细蓝白主光柱！
gk_camera_lookat_key(eye = [-60.0,  735.0, 1085.0], target = [0.0, 1120.0, 725.0], path = "longtake", t = 27.8, fov = 48, ease = "inout");
gk_camera_lookat_key(eye = [-14.0,  865.0, 1400.0], target = [0.0, 1120.0, 1080.0], path = "longtake", t = 30.2, fov = 48, ease = "inout");

// Beat 7 (30.2s -> 35.0s): 紧贴蓝白主光柱冲破平流层，平视蔚蓝地球弧与远方细针光柱群
gk_camera_lookat_key(eye = [  0.0,  860.0, 1840.0], target = [0.0, 1120.0, 1785.0], path = "longtake", t = 32.4, fov = 46, ease = "inout");
gk_camera_lookat_key(eye = [  0.0,  420.0, 2180.0], target = [0.0, 1120.0, 1650.0], path = "longtake", t = 35.0, fov = 48, ease = "inout");

// Beat 8 (35.0s -> 41.0s): 俯瞰覆盖暖褐大陆云海的 80 道纤细蓝色光针（满屏大陆无硬边）→ 脱离大气层
gk_camera_lookat_key(eye = [  0.0,  -120.0, 2340.0], target = [0.0, 1120.0, 1520.0], path = "longtake", t = 37.8, fov = 48, ease = "inout");
gk_camera_lookat_key(eye = [  0.0, -1620.0, 3260.0], target = [0.0, 1120.0, 1600.0], path = "longtake", t = 40.8, fov = 50, ease = "inout");

// Beat 9 (41.0s -> 48.2s): 进入漆黑星海，紧贴领航员国际空间站巨型轴心与四环外掠，正中清晰遥望蓝环地球与太阳！
gk_camera_lookat_key(eye = [ 95.0, -3280.0, 3860.0], target = [ 20.0, 1120.0, 1620.0], path = "longtake", t = 43.2, fov = 52, ease = "inout");
gk_camera_lookat_key(eye = [ 45.0, -4275.0, 4265.0], target = [ 15.0, 1120.0, 1620.0], path = "longtake", t = 45.4, fov = 54, ease = "inout");
gk_camera_lookat_key(eye = [-15.0, -4575.0, 4415.0], target = [880.0, 1120.0, 1620.0], path = "longtake", t = 48.2, fov = 52, ease = "inout");

// Beat 10 (48.2s -> 54.0s): 宏大宇宙定格——四环领航员国际空间站占右侧 60%，左侧纯黑星海远望微小蓝环地球与太阳！
gk_camera_lookat_key(eye = [-105.0, -4740.0, 4505.0], target = [1500.0, 1120.0, 1620.0], path = "longtake", t = 51.4, fov = 49, ease = "inout");
gk_camera_lookat_key(eye = [-140.0, -4810.0, 4540.0], target = [1650.0, 1120.0, 1620.0], path = "longtake", t = 54.0, fov = 48, ease = "out");
