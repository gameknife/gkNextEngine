// ============================================================================
// rama_volga_showcase.scad — NextWandering 第三章预研独立 Kit (kit_wandering_rama) 审阅展场
// 按类别分排陈列：
//   Row 1 (南前排)：路面与泥沼模块（ПДН 混凝土板路 / 混凝土站场 / 萨弗拉索夫翻浆黑泥沼 / 原木柴排路）
//   Row 2 (中前排)：MudRunner 风格越野载具与叙事道具（8x8 风暴重卡三形态 / 乌拉尔油罐车 / 履带集材车 / 路碑 / 电杆）
//   Row 3 (中排)  ：巡回画派植被（金秋白桦 / 白桦三干簇 / 希什金赤松 / 泰加暗云杉 / 灌柳 / 芦苇 / 树桩倒木 / 苔岩）
//   Row 4 (后排)  ：乡土与工业建筑（木刻楞农舍 / 集体林场锯木龙门吊 / 苏式红砖维修车库 / 冷凝水泄洪泵站 / 天光雷达站）
//   Row 5 (北远排)：跨河桥梁与巨构接口（完整混凝土桥 / 坍塌断桥 / 原木栈桥 / 北港轴心升降编组站 / 筒壁山麓锚固扶壁）
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_terrain.scad>
use <../../lib/kit_wandering_rama.scad>

$fn = 12;

TERR = [
    "gkterr1",
    [260, 220],
    [96, 84],
    303,
    [0.0, 0.8, 0.4, 30.0],
    undef,
    "continental",
    [
        ["pad", [0, 0], [228, 188], 0, 10, "grass"],
        ["paint", [[-110, -88], [110, -88], [110, -52], [-110, -52]], "dry_grass"]
    ]
];

gk_terrain(TERR, detail = true);

// ---- Row 1: 路面与泥沼 (y = -68) ----
ter_place(TERR, -72, -68) wr_ground_pdn_road(L = 18, W = 7.2, wear = 1, seed = 1);
ter_place(TERR, -44, -68) wr_ground_pdn_road(L = 18, W = 7.2, wear = 2, seed = 4);
ter_place(TERR, -10, -68) wr_ground_pdn_apron(L = 22, D = 14, seed = 2);
ter_place(TERR,  24, -68) wr_ground_mud_mire(L = 22, W = 7.6, seed = 3);
ter_place(TERR,  54, -68) wr_ground_corduroy(L = 16, W = 5.4, seed = 5);

// ---- Row 2: 载具与道具 (y = -40) ----
ter_place(TERR, -84, -40) wr_veh_storm_8x8(cargo = "logs", muddy = true);
ter_place(TERR, -66, -40) wr_veh_storm_8x8(cargo = "container", muddy = false);
ter_place(TERR, -48, -40) wr_veh_storm_8x8(cargo = "slab", muddy = true);
ter_place(TERR, -30, -40) wr_veh_ural_tanker(tilted = false);
ter_place(TERR, -14, -40) wr_veh_ural_tanker(tilted = true);
ter_place(TERR,   0, -40) wr_veh_tractor_skidder(seed = 1);
ter_place(TERR,  14, -40) wr_prop_road_sign(kind = 0, seed = 1);
ter_place(TERR,  22, -40) wr_prop_road_sign(kind = 1, seed = 2);
ter_place(TERR,  31, -40) wr_prop_fuel_cistern(seed = 1);
ter_place(TERR,  43, -40) wr_prop_log_stack(L = 6.4, seed = 2);
ter_place(TERR,  55, -40) wr_prop_fence_wood(L = 8.0, seed = 3);
ter_place(TERR,  67, -40) wr_prop_barricade(seed = 1);
ter_place(TERR,  76, -40) wr_prop_power_pole(seed = 2);

// ---- Row 3: 巡回画派俄式植被 (y = -14) ----
ter_place(TERR, -82, -14) wr_nature_birch(h = 11.5, autumn = 1, seed = 1);
ter_place(TERR, -68, -14) wr_nature_birch(h = 11.0, autumn = 2, seed = 4);
ter_place(TERR, -54, -14) wr_nature_birch(h = 10.5, autumn = 0, seed = 7);
ter_place(TERR, -38, -14) wr_nature_birch_clump(seed = 2);
ter_place(TERR, -20, -14) wr_nature_scots_pine(h = 15.0, seed = 3);
ter_place(TERR,  -4, -14) wr_nature_scots_pine(h = 13.5, seed = 8);
ter_place(TERR,  12, -14) wr_nature_spruce(h = 13.5, seed = 5);
ter_place(TERR,  26, -14) wr_nature_willow_shrub(r = 2.4, seed = 2);
ter_place(TERR,  38, -14) wr_nature_reeds(r = 2.2, seed = 3);
ter_place(TERR,  50, -14) wr_nature_stump_log(kind = 0, seed = 1);
ter_place(TERR,  62, -14) wr_nature_stump_log(kind = 1, seed = 2);
ter_place(TERR,  76, -14) wr_nature_boulder(s = 1.8, seed = 4);

// ---- Row 4: 乡土与工业建筑 (y = 18) ----
ter_place(TERR, -80, 18) wr_bldg_izba(seed = 1);
ter_place(TERR, -64, 18) wr_bldg_izba(seed = 2);
ter_place(TERR, -38, 18) wr_bldg_timber_mill(seed = 1);
ter_place(TERR,  -4, 18) wr_bldg_motor_depot(seed = 1);
ter_place(TERR,  28, 18, dz = 2.4) wr_bldg_pump_sluice(seed = 1);
ter_place(TERR,  56, 18) wr_bldg_solarium_relay(seed = 1);

// ---- Row 5: 桥梁与太空港接口巨构 (y = 60) ----
ter_place(TERR, -74, 58, dz = 3.2) wr_prop_bridge_concrete(L = 32, W = 8.0, broken = false, seed = 1);
ter_place(TERR, -32, 58, dz = 3.2) wr_prop_bridge_concrete(L = 32, W = 8.0, broken = true, seed = 2);
ter_place(TERR,   4, 58, dz = 2.6) wr_prop_bridge_timber(L = 24, W = 5.4, seed = 1);
ter_place(TERR,  44, 58) wr_bldg_spaceport_railhead(seed = 1);
ter_place(TERR,  84, 58, dz = 8.0) rotate([0, 0, -90]) wr_bldg_hull_buttress(h = 32, seed = 1);

// ---- 审阅机位 ----
gk_camera_lookat([0, -135, 58], [0, 8, 4], name = "1_Full_Kit_Overview", fov = 50);
gk_camera_lookat([-48, -88, 12], [-18, -50, 2], name = "2_Roads_Mud_And_Trucks", fov = 46);
gk_camera_lookat([-26, -32, 16], [-18, 18, 4], name = "3_Buildings_And_Flora", fov = 48);
