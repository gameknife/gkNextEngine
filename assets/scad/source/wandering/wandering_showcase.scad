// ============================================================================
// wandering_showcase.scad — kit_wandering 资产库陈列验收场（W3-1）
//
// 集中检阅 8x8 CN171-11 重卡（8 轮接地、火石核心、球形方向盘轮廓）、补给油罐车、
// 地下城出入口、3 号中继台、黑冰断桥、高压电塔、照明灯杆、覆雪冻岩以及缩比行星发动机。
// ============================================================================

use <../../lib/gk_camera.scad>
use <../../lib/kit_wandering.scad>

$fn = 12;

// 极地风蚀雪地展台（测试 tex_snow 印花）
we_m_snow(we_SNOW(), s = 6.0)
    translate([0, 20, -0.5]) cube([160, 150, 1.0], center = true);

// 前排测试黑冰示范带（测试 tex_ice 印花）
we_m_ice(we_ICE(), s = 4.0)
    translate([0, -18, 0.03]) cube([56, 12, 0.06], center = true);

// ---- 前排：载具与近景绞盘道具 ----
translate([-12, -18, 0]) rotate([0, 0, 18]) we_veh_transport(id = "showcase_373", slot = 0);
translate([6, -18, 0]) rotate([0, 0, -14]) we_veh_fuel_tanker();
translate([21, -20, 0]) we_prop_light_mast();
translate([28, -18, 0]) we_prop_boulder(seed = 3);
translate([35, -16, 0]) we_prop_boulder(seed = 7);

// ---- 中排：黑冰高架桥 + 3 号中继台 + 高压电塔 ----
translate([-28, 12, 0]) we_road_ice_bridge(length = 38, deck_z = 5.0);
translate([10, 16, 0]) we_bldg_relay_pad();
translate([38, 14, 0]) we_prop_pylon();

// ---- 后排：地下城出入口 + 冰封废墟 + 缩比行星发动机 ----
translate([-32, 52, 0]) we_bldg_portal();
translate([44, 58, 0]) we_bldg_frozen_tower(h = 46, tilt = 8, seed = 2);
translate([6, 76, 0]) we_mega_engine(scale_k = 0.08);

// ---- 审阅机位（默认斜向近景总览，同时给一个 8x8 重卡特写机位） ----
gk_camera_lookat(eye = [-26, -42, 13], target = [2, 6, 4], name = "overview", fov = 48);
gk_camera_lookat(eye = [-4, -29, 3.2], target = [-12, -18, 1.8], name = "transport_closeup", fov = 42);
