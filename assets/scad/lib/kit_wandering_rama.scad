// ============================================================================
// kit_wandering_rama.scad — NextWandering 第三章预研独立零件库
// 「新伏尔加扇区 · 罗摩七号筒状太空港」(Novaya Volga Sector · Clarke Cylindrical Spaceport)
//
// 视觉母题：
//   1. 俄罗斯巡回画派（列维坦《金秋》/ 萨弗拉索夫《乡间泥路》/ 希什金《松林》）低饱和醇厚油画色阶；
//   2. MudRunner / SnowRunner 俄式翻浆期（Rasputitsa）黑泥深辙、镜面积水、柴排垫木与 ПДН 预制混凝土板路；
//   3. 阿瑟·克拉克《与罗摩相会》/ 奥尼尔滚筒式千米级回环太空港内穹顶、三条轴向天光灯带、倒悬对岸农田陆带与南北阶梯穹壁。
//
// 结构契约：
//   - 纯零件库：仅含 function / module 定义，无顶层几何；命名空间前缀 "wr_"。
//   - 常量一律零参 function（use 语义不传播顶层变量）。
//   - 放置契约：落地件底面 z = 0；有朝向建筑/道具 front = -y；载具车头朝 +x、轮底 z = 0；
//     桥梁沿 x 跨越，z = 0 为引桥路面高度，桥墩向下探入河床（zMin < 0 为预期）。
//   - 高空回环穹顶件（wr_mega_*）使用 shadow = false + collision = "none"：主视角清晰呈现千米回环巨构，
//     同时不遮挡太阳直射阴影与路径追踪天光 GI，令地面油画风景获得自然天光。
// ============================================================================

use <gk_texgraph.scad>
use <gk_flora.scad>

// ---- 确定性伪随机（含平方项，消除连续 seed 线性伪影） ----
function wr_sq(x) = (x * x + x * 617 + 47) % 65521;
function wr_rnd(s, m) = wr_sq(wr_sq(((s % 65521) + 65521) % 65521) + 23) % m;
function wr_rndf(s) = wr_rnd(s, 1000) / 999;
function wr_rndr(s, a, b) = a + (b - a) * wr_rndf(s);

// ---- 巡回画派 × 苏联重工 × 罗摩穹顶调色板（PT 强天光下压低反照率，0.46 即读作灰白） ----
function wr_MUD_DEEP()   = [0.065, 0.050, 0.038]; // 翻浆湿黑乌泥（带油润微高光）
function wr_MUD_CRUST()  = [0.135, 0.105, 0.078]; // 半干车辙泥埂
function wr_MUD_WATER()  = [0.026, 0.033, 0.031]; // 车辙积水镜面（映出白桦与回环穹顶）
function wr_CONC_PDN()   = [0.285, 0.280, 0.262]; // 苏联 ПДН 预制钢筋混凝土路板
function wr_CONC_DARK()  = [0.175, 0.172, 0.162]; // 潮湿混凝土基座 / 桥墩
function wr_BRICK_RED()  = [0.275, 0.125, 0.088]; // 旧苏联红砖（泵站 / 车库）
function wr_PLASTER_W()  = [0.415, 0.398, 0.352]; // 剥落暖灰白石灰抹灰
function wr_PLASTER_G()  = [0.255, 0.302, 0.258]; // 苏式工业灰绿墙裙
function wr_LOG_AGED()   = [0.185, 0.140, 0.098]; // 木刻楞风化圆木
function wr_LOG_FRESH()  = [0.335, 0.235, 0.138]; // 新伐松木原木断面 / 柴排木
function wr_ROOF_SLATE() = [0.205, 0.212, 0.208]; // 石棉瓦波纹屋面
function wr_ROOF_RUST()  = [0.235, 0.138, 0.098]; // 氧化红褐铁皮屋顶
function wr_TRIM_BLUE()  = [0.165, 0.268, 0.335]; // 俄式农舍雕花窗框天蓝漆
function wr_STEEL_HULL() = [0.215, 0.238, 0.268]; // 太空港重钢结构
function wr_STEEL_DARK() = [0.115, 0.125, 0.140]; // 深色桁架 / 底盘大梁
function wr_TRUCK_OLIVE()= [0.162, 0.195, 0.128]; // MAZ-537 重卡经典暗橄榄绿装甲漆
function wr_TRUCK_OCHRE()= [0.365, 0.255, 0.095]; // 工程重卡赭黄漆
function wr_HAZARD_YEL() = [0.460, 0.325, 0.065]; // 龙门吊 / 警示黄
function wr_SIGNAL_ORG() = [0.445, 0.185, 0.068]; // 乌拉尔油罐橙

// 植被色阶（列维坦金秋 × 希什金松林）
function wr_BIRCH_BARK() = [0.445, 0.432, 0.405]; // 白桦粉白树皮
function wr_BIRCH_GOLD() = [0.415, 0.292, 0.078]; // 列维坦金秋桦叶
function wr_BIRCH_RUST() = [0.385, 0.188, 0.068]; // 晚秋暖赭红桦叶
function wr_BIRCH_OLIVE()= [0.225, 0.275, 0.132]; // 初秋灰橄榄桦叶
function wr_PINE_BARK()  = [0.295, 0.158, 0.092]; // 希什金樟子松赤铜树干
function wr_PINE_NEEDLE()= [0.125, 0.195, 0.112]; // 樟子松深青针叶
function wr_SPRUCE_DARK()= [0.088, 0.145, 0.092]; // 北方泰加暗云杉
function wr_REED_OCHRE() = [0.345, 0.285, 0.155]; // 枯黄芦苇丛

// 高空穹顶大气透视调色板（混入 2~3 km 筒内空气瑞利雾灰蓝，拉开巨构尺度纵深）
function wr_VAULT_RIB()  = [0.275, 0.318, 0.372]; // 高空回环主拱肋雾钢色
function wr_VAULT_DARK() = [0.195, 0.232, 0.282]; // 高空背光腹板与端盖阶梯暗面
function wr_SKY_FIELD1() = [0.255, 0.308, 0.258]; // 倒悬对岸远方草场（带空气雾蓝）
function wr_SKY_FIELD2() = [0.338, 0.326, 0.252]; // 倒悬对岸金麦条田
function wr_SKY_FIELD3() = [0.218, 0.232, 0.228]; // 倒悬对岸翻耕黑土带
function wr_SKY_FOREST() = [0.185, 0.242, 0.215]; // 倒悬对岸林带
function wr_SKY_CANAL()  = [0.205, 0.288, 0.358]; // 倒悬对岸环形运河与圆柱海

// 变体调色板函数
function wr_shutter_c(s) = [
    wr_TRIM_BLUE(),
    [0.155, 0.245, 0.182],
    [0.315, 0.215, 0.125],
    [0.395, 0.382, 0.340]
][wr_rnd(s, 4)];

function wr_birch_c(autumn, s) =
    autumn == 0 ? wr_BIRCH_OLIVE() :
    autumn == 2 ? wr_BIRCH_RUST() :
    [wr_BIRCH_GOLD(), [0.435, 0.325, 0.095], [0.390, 0.245, 0.072]][wr_rnd(s, 3)];

function wr_sky_patch_c(s) = [
    wr_SKY_FIELD1(),
    wr_SKY_FIELD2(),
    wr_SKY_FIELD3(),
    wr_SKY_FOREST(),
    [0.305, 0.322, 0.275]
][wr_rnd(s, 5)];

// ---- PBR 材质包装（多孔材质 roughness=1 + 印花；湿泥/积水/漆面/金属分层高光） ----
module wr_m_conc(c = wr_CONC_PDN(), s = 2.8)
{
    gk_material(c, roughness = 1.0) gk_texture("concrete", scale = s, relief = 0.75) children();
}

module wr_m_brick(c = wr_BRICK_RED(), s = 1.3)
{
    gk_material(c, roughness = 1.0) gk_texture("brick", scale = s, relief = 0.85) children();
}

module wr_m_plaster(c = wr_PLASTER_W(), s = 3.0)
{
    gk_material(c, roughness = 1.0) gk_texture("plaster", scale = s, relief = 0.7) children();
}

module wr_m_wood(c = wr_LOG_AGED(), s = 1.5)
{
    gk_material(c, roughness = 1.0) gk_texture("planks", scale = s, relief = 0.8) children();
}

module wr_m_stone(c = [0.27, 0.26, 0.24], s = 2.2)
{
    gk_material(c, roughness = 1.0) gk_texture("stone", scale = s, relief = 0.85) children();
}

module wr_m_roof_corrugated(c = wr_ROOF_SLATE(), s = 1.8)
{
    gk_material(c, roughness = 1.0, metalness = 0.0) gk_texture("corrugated", scale = s, relief = 0.75) children();
}

module wr_m_mud_wet(c = wr_MUD_DEEP())
{
    gk_material(c, roughness = 0.20, metalness = 0.0, ior = 1.36)
        gk_texture("dirt", scale = 2.4, relief = 0.85) children();
}

module wr_m_mud_crust(c = wr_MUD_CRUST())
{
    gk_material(c, roughness = 1.0, metalness = 0.0)
        gk_texture("dirt", scale = 3.2, relief = 0.8) children();
}

module wr_m_puddle(c = wr_MUD_WATER())
{
    gk_material(c, roughness = 0.025, metalness = 0.0, ior = 1.34) children();
}

module wr_m_paint(c = wr_TRUCK_OLIVE(), r = 0.54)
{
    gk_material(c, roughness = r, metalness = 0.08)
        gk_texture("concrete", scale = 3.6, relief = 0.25) children();
}

module wr_m_rust_steel(c = [0.19, 0.18, 0.17])
{
    gk_material([1, 1, 1], roughness = 0.82, metalness = 0.72)
        gk_texture("rust", palette = [c, [0.21, 0.085, 0.035], [0.09, 0.04, 0.02]], scale = 1.2, relief = 0.7) children();
}

module wr_m_steel(c = wr_STEEL_HULL(), r = 0.44, m = 0.58)
{
    gk_material(c, roughness = r, metalness = m) children();
}

module wr_m_rubber()
{
    gk_material([0.055, 0.055, 0.058], roughness = 0.88, metalness = 0.0) children();
}

module wr_m_glass()
{
    gk_material([0.055, 0.075, 0.085], roughness = 0.05, metalness = 0.12, shadow = false) children();
}

module wr_m_emit(c = [1.0, 0.68, 0.30], e = 10.0)
{
    gk_material(c, emission = e) children();
}

// 高空回环穹顶专用无阴影大气透视材质（主可见性保留，不遮挡太阳直射阴影与天光 GI；
// 辐照标度 e ≈ 0.85~1.75 对齐引擎室外日光曝光下的油画天光亮度）
module wr_m_vault(c = wr_VAULT_RIB(), r = 0.72, m = 0.28, e = 1.15)
{
    gk_material(c, roughness = r, metalness = m, emission = e, shadow = false) children();
}

module wr_m_vault_land(c = wr_SKY_FIELD1(), e = 1.22)
{
    gk_material(c, roughness = 1.0, metalness = 0.0, emission = e, shadow = false)
        gk_texture("meadow", scale = 90.0, relief = 0.2) children();
}

// ---- 基础几何小工具 ----
module wr_boxc(s)
{
    cube(s, center = true);
}

module wr_slab(L = 4, D = 4, t = 0.2)
{
    translate([0, 0, t * 0.5]) cube([L, D, t], center = true);
}

// 两端点精确连杆（彻底避免倾斜塔腿正负号搞反）
module wr_beam(a, b, r = 0.09, fn = 6)
{
    d = b - a;
    l = norm(d);
    if (l > 0.001)
    {
        cz = max(-1, min(1, d[2] / l));
        translate(a) rotate([0, acos(cz), atan2(d[1], d[0])]) cylinder(h = l, r = r, $fn = fn);
    }
}

// 双坡屋面 polyhedron（正脊沿 X，底面 z=0）
module wr_gable_roof(L = 8, D = 6, h = 2.0, ov = 0.45)
{
    hw = L * 0.5 + ov;
    hd = D * 0.5 + ov;
    polyhedron(
        points = [[-hw, -hd, 0], [hw, -hd, 0], [hw, hd, 0], [-hw, hd, 0], [-hw, 0, h], [hw, 0, h]],
        faces = [[0, 1, 2, 3], [4, 5, 1, 0], [5, 4, 3, 2], [5, 2, 1], [4, 0, 3]]
    );
}

// ============================================================================
// 1. 地面铺装、翻浆泥沼与桥梁（ground / prop）
// ============================================================================

// 苏联式 ПДН 预制钢筋混凝土板铺装路（沿 X 延伸，双列 6m x 2m 大板 + 板缝泥浆 + 冻融轻微错台 + 钢吊耳）
module wr_ground_pdn_road(L = 18, W = 7.2, wear = 1, seed = 1)
{
    nCols = max(1, round(L / 6.0));
    slabL = L / nCols - 0.14;
    slabW = (W - 0.55) * 0.5;
    gk_flatten()
    {
        // 碎石砂砾路基垫层与两侧泥肩
        wr_m_mud_crust([0.18, 0.145, 0.11])
            wr_slab(L + 0.4, W + 1.1, 0.08);
        wr_m_stone([0.24, 0.23, 0.21], s = 1.6)
            translate([0, 0, 0.04]) wr_slab(L + 0.1, W + 0.25, 0.07);

        // 双排预制混凝土大板
        for (ix = [0 : nCols - 1], iy = [-1, 1])
        {
            k = seed * 17 + ix * 7 + (iy + 1) * 3;
            px = -L * 0.5 + (ix + 0.5) * (L / nCols);
            py = iy * (slabW * 0.5 + 0.09);
            tiltX = wear * wr_rndr(k + 1, -1.3, 1.3);
            tiltY = wear * wr_rndr(k + 2, -1.6, 1.6);
            dz = wear > 1 ? wr_rndr(k + 3, -0.03, 0.03) : 0;
            shade = wr_rndr(k + 4, 0.91, 1.07);
            broken = (wear >= 2) && (wr_rnd(k + 5, 5) == 0);

            translate([px, py, 0.10 + dz]) rotate([tiltX, tiltY, 0])
            {
                wr_m_conc([0.285 * shade, 0.280 * shade, 0.262 * shade], s = 2.6)
                    gk_round_box([broken ? slabL * 0.82 : slabL, slabW, 0.16], r = 0.025, segs = 1);
                // 四角预埋钢吊环与压边暗锈
                wr_m_rust_steel([0.16, 0.15, 0.14])
                    for (sx = [-1, 1], sy = [-1, 1])
                        translate([sx * (slabL * 0.43), sy * (slabW * 0.41), 0.075])
                            wr_boxc([0.22, 0.14, 0.03]);
                // 随每块预制板倾角贴合的车轮带泥轨迹（避免与错台板面斜向穿插）
                if (!broken)
                    wr_m_mud_crust([0.19, 0.155, 0.12])
                        translate([0, -iy * 0.16, 0.082]) wr_boxc([slabL * 0.94, 0.62, 0.008]);
            }
        }
    }
}

// 站场 ПДН 预制混凝土板硬化广场（带板缝、油污斑与磨损黄标线）
module wr_ground_pdn_apron(L = 24, D = 16, seed = 1)
{
    nx = max(2, round(L / 6.0));
    ny = max(2, round(D / 2.2));
    sx = L / nx - 0.10;
    sy = D / ny - 0.10;
    gk_flatten()
    {
        wr_m_mud_crust([0.16, 0.13, 0.10])
            wr_slab(L + 0.6, D + 0.6, 0.07);
        for (ix = [0 : nx - 1], iy = [0 : ny - 1])
        {
            k = seed * 31 + ix * 11 + iy * 5;
            sh = wr_rndr(k, 0.90, 1.06);
            px = -L * 0.5 + (ix + 0.5) * (L / nx);
            py = -D * 0.5 + (iy + 0.5) * (D / ny);
            wr_m_conc([0.28 * sh, 0.276 * sh, 0.26 * sh], s = 2.8)
                translate([px, py, 0.12]) gk_round_box([sx, sy, 0.14], r = 0.02, segs = 1);
        }
        // 广场边缘黄黑警示导引线
        wr_m_paint(wr_HAZARD_YEL(), r = 0.65)
            for (side = [-1, 1])
                translate([0, side * (D * 0.5 - 0.45), 0.193]) wr_boxc([L - 1.2, 0.18, 0.01]);
    }
}

// 萨弗拉索夫《乡间泥路》式重度翻浆黑泥沼段（全哑光黑钙土泥埂防掠射发白 + 唯独双车辙槽内保留镜面积水反光！）
module wr_ground_mud_mire(L = 22, W = 7.6, seed = 1)
{
    gk_flatten()
    {
        // 底层哑光黑褐湿土浅滩（两端贴地薄边，无灰色反光框）
        wr_m_mud_crust([0.14, 0.108, 0.078])
            translate([0, 0, 0.012]) gk_round_box([L * 0.98, W * 0.92, 0.032], r = 0.015, segs = 1);

        // 中央翻浆深黑乌泥底床（高粗糙度哑光黑土，杜绝低角度掠射泛白！）
        wr_m_mud_crust([0.072, 0.055, 0.042])
            translate([0, 0, 0.028]) gk_round_box([L * 0.92, W * 0.68, 0.042], r = 0.02, segs = 1);

        // 双道蜿蜒积水车辙镜面（唯有车辙雨水是低粗糙度高光镜面，映出天穹与金桦！）
        wr_m_puddle(wr_MUD_WATER())
            for (sy = [-1.38, 1.38])
                translate([0, sy, 0.054]) wr_boxc([L * 0.88, 0.88, 0.014]);

        // 四道不规则蜿蜒起伏的挤压黑泥埂（两端自然沉入地面 z=-0.06，消除香肠端头感）
        wr_m_mud_crust([0.088, 0.066, 0.048])
            for (ry = [-2.18, -0.64, 0.64, 2.18])
            {
                k = seed * 13 + round((ry + 3) * 10);
                w0 = wr_rndr(k + 1, -0.24, 0.24);
                w1 = wr_rndr(k + 2, -0.32, 0.32);
                w2 = wr_rndr(k + 3, -0.28, 0.28);
                gk_sweep(
                    [
                        [-L * 0.47, ry + w0, -0.06],
                        [-L * 0.24, ry - w1,  0.11],
                        [ 0.0,      ry + w2,  0.14],
                        [ L * 0.25, ry - w0,  0.12],
                        [ L * 0.47, ry + w1, -0.06]
                    ],
                    [0.10, 0.34, 0.38, 0.32, 0.10], fn = 7, cap = "round"
                );
            }

        // 辙间与路肩零星野草泥簇
        for (i = [0 : 5])
        {
            k = seed * 23 + i * 11;
            kx = wr_rndr(k, -L * 0.38, L * 0.38);
            ky = (i % 2 == 0) ? wr_rndr(k + 1, -0.28, 0.28) : (i % 4 == 1 ? -2.55 : 2.55);
            sx = wr_rndr(k + 2, 0.8, 1.8);
            sy = wr_rndr(k + 3, 0.45, 0.80);
            gf_leaf([0.19, 0.23, 0.11], 0.45, 0.12)
                translate([kx, ky, 0.08]) scale([sx, sy, 0.28]) sphere(r = 0.42, $fn = 7);
        }
    }
}

// MudRunner 经典「柴排路」原木垫泥道（半沉在黑泥水洼里的横铺圆木排）
module wr_ground_corduroy(L = 14, W = 5.4, seed = 1)
{
    nLogs = max(6, floor(L / 0.46));
    stepX = (L - 0.8) / nLogs;
    gk_flatten()
    {
        // 底层黑泥水床
        wr_m_mud_wet(wr_MUD_DEEP())
            wr_slab(L, W + 0.8, 0.11);
        wr_m_puddle(wr_MUD_WATER())
            for (sy = [-1.35, 1.35])
                translate([0, sy, 0.115]) wr_boxc([L * 0.92, 1.05, 0.014]);

        // 横铺松木圆木排（高低不齐、偶有斜翘）
        for (i = [0 : nLogs - 1])
        {
            k = seed * 19 + i * 7;
            px = -L * 0.5 + 0.4 + (i + 0.5) * stepX;
            yaw = wr_rndr(k + 1, -3.5, 3.5);
            roll = wr_rndr(k + 2, -1.6, 1.6);
            rad = wr_rndr(k + 3, 0.15, 0.20);
            lenY = W * wr_rndr(k + 4, 0.92, 1.04);
            cLog = i % 3 == 0 ? wr_LOG_AGED() : [0.24, 0.175, 0.115];
            wr_m_wood(cLog, s = 1.2)
                translate([px, wr_rndr(k + 5, -0.14, 0.14), 0.13])
                    rotate([roll, 0, yaw]) rotate([90, 0, 0])
                        cylinder(h = lenY, r = rad, center = true, $fn = 8);
        }
        // 两侧压木纵梁
        wr_m_wood([0.16, 0.12, 0.085], s = 1.4)
            for (sy = [-W * 0.44, W * 0.44])
                translate([0, sy, 0.25]) rotate([0, 90, 0])
                    cylinder(h = L - 0.6, r = 0.11, center = true, $fn = 7);
    }
}

// 苏联式双肋预制混凝土公路大桥（沿 X 跨越，z=0 为引桥路面；broken=true 时中跨坍塌入河、露钢筋）
module wr_prop_bridge_concrete(L = 36, W = 8.4, broken = false, seed = 1)
{
    pierX = L * 0.24;
    gk_flatten()
    {
        // 两岸桥台与八字翼墙（向下深入河岸 -5.5m 防止悬空）
        wr_m_conc(wr_CONC_DARK(), s = 3.0)
            for (sx = [-1, 1])
            {
                translate([sx * (L * 0.5 - 1.4), 0, -2.6]) wr_boxc([3.2, W + 1.6, 5.4]);
                translate([sx * pierX, 0, -3.2])
                {
                    wr_boxc([2.2, W - 0.6, 6.2]);
                    // 破冰尖棱分水鼻
                    for (sy = [-1, 1])
                        translate([0, sy * (W * 0.5 - 0.1), 0]) rotate([0, 0, 45]) wr_boxc([1.3, 1.3, 6.0]);
                }
            }

        if (!broken)
        {
            // 完整桥面：双主纵肋梁 + 预制混凝土行车道板 + 路缘护轮坎
            wr_m_conc(wr_CONC_DARK(), s = 3.2)
                for (sy = [-W * 0.34, W * 0.34])
                    translate([0, sy, -0.65]) wr_boxc([L, 0.85, 1.15]);
            wr_m_conc(wr_CONC_PDN(), s = 2.6)
            {
                translate([0, 0, -0.04]) wr_boxc([L + 0.8, W, 0.32]);
                for (sy = [-1, 1])
                    translate([0, sy * (W * 0.5 - 0.28), 0.24]) wr_boxc([L + 0.6, 0.52, 0.26]);
            }
            // 锈蚀钢管桥栏杆与混凝土端柱
            wr_m_conc(wr_PLASTER_W(), s = 2.0)
                for (sx = [-1, 1], sy = [-1, 1])
                    translate([sx * (L * 0.5 - 0.4), sy * (W * 0.5 - 0.26), 0.78]) wr_boxc([0.65, 0.58, 1.15]);
            wr_m_rust_steel([0.18, 0.18, 0.17])
                for (sy = [-1, 1])
                {
                    ry = sy * (W * 0.5 - 0.24);
                    for (px = [-L * 0.46 : 2.8 : L * 0.46])
                        translate([px, ry, 0.76]) wr_boxc([0.09, 0.09, 0.92]);
                    translate([0, ry, 1.18]) wr_boxc([L - 0.8, 0.10, 0.08]);
                    translate([0, ry, 0.82]) wr_boxc([L - 0.8, 0.07, 0.06]);
                }
        }
        else
        {
            // 断桥叙事态：两侧悬臂残跨 + 坍塌斜插入河床的断裂桥板 + 扭曲外露钢筋
            spanSide = L * 0.31;
            for (sx = [-1, 1])
            {
                cx = sx * (L * 0.5 - spanSide * 0.5);
                wr_m_conc(wr_CONC_DARK(), s = 3.0)
                    for (sy = [-W * 0.34, W * 0.34])
                        translate([cx, sy, -0.65]) wr_boxc([spanSide, 0.85, 1.15]);
                wr_m_conc(wr_CONC_PDN(), s = 2.6)
                {
                    translate([cx, 0, -0.04]) wr_boxc([spanSide, W, 0.32]);
                    for (sy = [-1, 1])
                        translate([cx, sy * (W * 0.5 - 0.28), 0.24]) wr_boxc([spanSide, 0.52, 0.26]);
                }
                // 断口扭曲外露钢筋
                wr_m_rust_steel([0.15, 0.12, 0.10])
                    for (i = [-3 : 3])
                    {
                        bx = sx * (L * 0.5 - spanSide);
                        wr_beam([bx, i * 1.05, -0.05], [bx - sx * 1.65, i * 1.05 + wr_rndr(seed + i + 9, -0.25, 0.25), -0.55], r = 0.035, fn = 5);
                    }
            }
            // 斜坠河床的断裂中跨残板
            wr_m_conc([0.23, 0.225, 0.21], s = 2.6)
            {
                translate([-2.4, 0.3, -2.35]) rotate([6, 24, -4]) wr_boxc([7.5, W * 0.88, 0.34]);
                translate([3.2, -0.4, -2.75]) rotate([-5, -19, 6]) wr_boxc([6.4, W * 0.82, 0.34]);
            }
        }
    }
}

// 林场重型原木栈桥（沿 X 跨越，双排松木桩排架 + 原木纵梁 + 厚木桥面与护轮木）
module wr_prop_bridge_timber(L = 26, W = 5.4, seed = 1)
{
    nBents = max(3, floor(L / 6.2));
    nPlanks = max(16, floor(L / 0.42));
    gk_flatten()
    {
        // 原木排架桥墩（向下深入河床 -4.5m）
        wr_m_wood(wr_LOG_AGED(), s = 1.4)
        {
            for (i = [0 : nBents])
            {
                bx = -L * 0.5 + 1.2 + i * ((L - 2.4) / nBents);
                for (sy = [-W * 0.38, -W * 0.13, W * 0.13, W * 0.38])
                    translate([bx, sy, -4.5]) cylinder(h = 4.35, r = 0.19, $fn = 8);
                translate([bx, 0, -0.28]) rotate([90, 0, 0]) cylinder(h = W + 0.4, r = 0.20, center = true, $fn = 8);
                // 排架剪刀斜撑
                wr_beam([bx, -W * 0.38, -3.2], [bx, W * 0.38, -0.4], r = 0.10, fn = 6);
                wr_beam([bx, W * 0.38, -3.2], [bx, -W * 0.38, -0.4], r = 0.10, fn = 6);
            }
            // 四根主承重圆木纵梁
            for (sy = [-W * 0.38, -W * 0.14, W * 0.14, W * 0.38])
                translate([0, sy, -0.10]) rotate([0, 90, 0]) cylinder(h = L + 0.8, r = 0.21, center = true, $fn = 8);
        }

        // 横铺厚桥板与双侧粗护轮圆木
        for (k = [0 : nPlanks - 1])
        {
            px = -L * 0.5 + (k + 0.5) * (L / nPlanks);
            sh = wr_rndr(seed + k * 5, 0.86, 1.10);
            wr_m_wood([0.25 * sh, 0.185 * sh, 0.125 * sh], s = 1.2)
                translate([px, wr_rndr(seed + k * 3, -0.06, 0.06), 0.12])
                    wr_boxc([(L / nPlanks) * 0.86, W, 0.10]);
        }
        wr_m_wood(wr_LOG_FRESH(), s = 1.3)
            for (sy = [-1, 1])
                translate([0, sy * (W * 0.5 - 0.22), 0.28]) rotate([0, 90, 0])
                    cylinder(h = L + 0.4, r = 0.16, center = true, $fn = 8);
    }
}

// ============================================================================
// 2. 巡回画派俄式自然生态（nature：白桦 / 希什金赤松 / 泰加云杉 / 灌柳 / 芦苇 / 倒木 / 苔岩）
// ============================================================================

// 俄罗斯白桦（修长微弯粉白树干 + 根部深黑裂皮靴 + 斑驳黑节疤 + 列维坦金秋/灰绿树冠）
module wr_nature_birch(h = 11.5, autumn = 1, seed = 1)
{
    bx = wr_rndr(seed * 3 + 1, -0.85, 0.85);
    by = wr_rndr(seed * 3 + 2, -0.85, 0.85);
    cLeaf = wr_birch_c(autumn, seed);
    gk_flatten()
    {
        // 根部粗糙深黑裂皮靴（0 ~ 1.3m）
        gf_bark([0.11, 0.105, 0.098], s = 0.5)
            gf_trunk(h * 0.15, h * 0.023, h * 0.018, bend = [bx * 0.1, by * 0.1], flare = 1.55, fn = 7);
        // 主干粉白桦树皮
        gf_bark(wr_BIRCH_BARK(), s = 0.75)
        {
            gf_trunk(h * 0.84, h * 0.019, h * 0.007, bend = [bx, by], flare = 1.15, fn = 7);
            gf_limbs(seed, 4, h * 0.46, h * 0.22, h * 0.80, h * 0.009, fn = 5);
        }
        // 树干黑褐菱形横斑环
        gf_bark([0.10, 0.095, 0.09], s = 0.4)
            for (i = [1 : 5])
            {
                fz = 0.18 + i * 0.11;
                translate([bx * fz * 0.75, by * fz * 0.75, h * fz])
                    cylinder(h = 0.14, r = h * (0.0195 - fz * 0.012), $fn = 7);
            }
        // 轻盈通透分层树冠
        gf_crown(seed, [bx * 0.9, by * 0.9, h * 0.74], h * 0.24, cLeaf, squash = 1.15, n = 7, spread = 0.76, transmission = 0.65, fn = 9);
        gf_crown(seed + 17, [bx * 0.55 + 0.5, by * 0.55 - 0.4, h * 0.54], h * 0.15, cLeaf, squash = 0.95, n = 4, spread = 0.68, transmission = 0.65, fn = 8);
    }
}

// 巡回画派经典三干共生白桦簇（一丛高低斜倚的金黄与灰绿白桦）
module wr_nature_birch_clump(seed = 1)
{
    gk_flatten()
    {
        translate([-0.55, -0.35, 0]) rotate([3, -4, 0]) wr_nature_birch(h = 12.2, autumn = 1, seed = seed);
        translate([0.65, 0.25, 0]) rotate([-4, 5, 40]) wr_nature_birch(h = 9.8, autumn = (seed % 2 == 0 ? 2 : 1), seed = seed + 11);
        translate([-0.10, 0.72, 0]) rotate([5, 2, 130]) wr_nature_birch(h = 7.6, autumn = 0, seed = seed + 23);
    }
}

// 希什金《松林的早晨》式欧洲赤松/樟子松（高耸赤铜色裸干 + 冠顶舒展云片状松针团）
module wr_nature_scots_pine(h = 15.0, seed = 1)
{
    bx = wr_rndr(seed * 5 + 1, -0.65, 0.65);
    by = wr_rndr(seed * 5 + 2, -0.65, 0.65);
    gk_flatten()
    {
        // 基部灰褐厚鳞皮
        gf_bark([0.16, 0.13, 0.11], s = 0.7)
            gf_trunk(h * 0.28, h * 0.026, h * 0.021, bend = [bx * 0.18, by * 0.18], flare = 1.5, fn = 7);
        // 中上部标志性赤铜赭红树皮与虬曲侧枝
        gf_bark(wr_PINE_BARK(), s = 0.85)
        {
            gf_trunk(h * 0.88, h * 0.022, h * 0.008, bend = [bx, by], flare = 1.1, fn = 7);
            gf_limbs(seed + 3, 4, h * 0.64, h * 0.24, h * 0.86, h * 0.011, fn = 5);
        }
        // 高悬顶部的不对称扁平云片松冠
        gf_crown(seed, [bx, by, h * 0.87], h * 0.22, wr_PINE_NEEDLE(), squash = 0.56, n = 6, spread = 0.82, transmission = 0.42, fn = 9);
        gf_crown(seed + 19, [bx * 0.75 + 1.1, by * 0.75 - 0.6, h * 0.71], h * 0.14, wr_PINE_NEEDLE(), squash = 0.50, n = 4, spread = 0.70, transmission = 0.42, fn = 8);
    }
}

// 北方泰加暗云杉（沉郁墨绿下垂层叠枝盘，构成远山深色油画底调）
module wr_nature_spruce(h = 13.5, seed = 1)
{
    gk_flatten()
    {
        gf_conifer(seed, h, h * 0.21, wr_SPRUCE_DARK(), [0.18, 0.13, 0.10], tiers = 7, crownBase = 0.14, droop = 0.34, overlap = 1.75, fn = 9);
    }
}

// 河滩灰绿灌柳丛
module wr_nature_willow_shrub(r = 2.2, seed = 1)
{
    gk_flatten()
    {
        gf_shrub(seed, r, [0.20, 0.26, 0.16], n = 6, spread = 0.68, squash = 0.74, transmission = 0.55, fn = 8);
    }
}

// 泥沼与浅滩枯黄芦苇香蒲丛
module wr_nature_reeds(r = 2.0, seed = 1)
{
    gk_flatten()
    {
        for (i = [0 : 17])
        {
            k = seed * 29 + i * 7;
            ang = wr_rndr(k, 0, 360);
            dist = r * sqrt(wr_rndf(k + 1));
            px = dist * cos(ang);
            py = dist * sin(ang);
            rh = wr_rndr(k + 2, 1.35, 2.25);
            tx = wr_rndr(k + 3, -0.28, 0.28);
            ty = wr_rndr(k + 4, -0.28, 0.28);
            gf_leaf(wr_REED_OCHRE(), 0.55, 0.08)
                wr_beam([px, py, -0.05], [px + tx, py + ty, rh], r = 0.032, fn = 4);
            if (i % 3 == 0)
            {
                wr_m_wood([0.16, 0.095, 0.055], s = 0.4)
                    translate([px + tx * 0.88, py + ty * 0.88, rh * 0.82])
                        cylinder(h = 0.24, r = 0.055, $fn = 6);
            }
        }
    }
}

// 伐木树桩与泥滩横卧倒木（kind=0 老树桩锚点，kind=1 连根拔起倒木）
module wr_nature_stump_log(kind = 0, seed = 1)
{
    gk_flatten()
    {
        if (kind == 0)
        {
            gf_bark([0.19, 0.14, 0.10], s = 0.7)
            {
                gf_trunk(0.82, 0.34, 0.27, bend = [0.04, -0.03], flare = 1.65, fn = 8);
                for (a = [0 : 72 : 288])
                    rotate([0, 0, a + wr_rndr(seed + a, -12, 12)])
                        wr_beam([0.18, 0, 0.18], [0.72, 0, -0.06], r = 0.11, fn = 6);
            }
            wr_m_wood(wr_LOG_FRESH(), s = 0.6)
                translate([0.04, -0.03, 0.81]) cylinder(h = 0.03, r = 0.25, $fn = 8);
        }
        else
        {
            gf_bark([0.18, 0.135, 0.095], s = 0.8)
            {
                gk_sweep([[-2.8, -0.2, 0.20], [-0.8, 0.15, 0.24], [1.4, -0.1, 0.19], [2.9, 0.2, 0.14]],
                         [0.30, 0.25, 0.20, 0.13], fn = 8, cap = "flat");
                wr_beam([0.6, 0.05, 0.24], [1.4, 0.85, 0.78], r = 0.08, fn = 5);
            }
            wr_m_wood(wr_LOG_FRESH(), s = 0.6)
                translate([-2.8, -0.2, 0.20]) rotate([0, 90, 0]) cylinder(h = 0.04, r = 0.28, $fn = 8);
        }
    }
}

// 河谷长苔冰川漂砾岩块
module wr_nature_boulder(s = 1.6, seed = 1)
{
    gk_flatten()
    {
        gk_crease(55)
        {
            wr_m_stone([0.26, 0.255, 0.24], s = 2.0)
            {
                translate([0, 0, 0.36 * s]) scale([1.15 * s, 0.88 * s, 0.68 * s]) sphere(r = 0.75, $fn = 8);
                translate([0.45 * s, -0.22 * s, 0.22 * s]) scale([0.65 * s, 0.58 * s, 0.45 * s]) sphere(r = 0.65, $fn = 7);
            }
            // 岩石顶部暗绿地衣苔斑
            gf_leaf([0.17, 0.22, 0.11], 0.3, 0.08)
                translate([-0.08 * s, 0.06 * s, 0.72 * s]) scale([0.72 * s, 0.55 * s, 0.18 * s]) sphere(r = 0.62, $fn = 7);
        }
    }
}

// ============================================================================
// 3. 俄式乡土 × 苏联工业 × 太空港巨构接口建筑（bldg，front = -y）
// ============================================================================

// 俄式木刻楞林场农舍（Izba：井干式咬合圆木出头 + 天蓝雕花木窗板 + 波纹石棉瓦陡顶 + 砖烟囱 + 门廊柴堆）
module wr_bldg_izba(seed = 1)
{
    L = 8.4;
    D = 6.2;
    cShut = wr_shutter_c(seed);
    gk_flatten()
    {
        // 乱石防潮矮台基
        wr_m_stone([0.25, 0.245, 0.23], s = 1.8)
            wr_slab(L + 0.3, D + 0.3, 0.42);

        // 井干式圆木叠砌四壁（两端燕尾出头 0.35m，地道俄式木刻楞剪影！）
        wr_m_wood(wr_LOG_AGED(), s = 1.3)
        {
            translate([0, 0, 0.42]) wr_slab(L - 0.1, D - 0.1, 2.55);
            for (iz = [0 : 8])
            {
                z = 0.56 + iz * 0.28;
                for (sy = [-D * 0.5, D * 0.5])
                    translate([0, sy, z]) rotate([0, 90, 0]) cylinder(h = L + 0.68, r = 0.145, center = true, $fn = 8);
                for (sx = [-L * 0.5, L * 0.5])
                    translate([sx, 0, z + 0.14]) rotate([90, 0, 0]) cylinder(h = D + 0.68, r = 0.145, center = true, $fn = 8);
            }
            // 山墙三角木板封檐
            translate([0, 0, 2.96]) wr_gable_roof(L - 0.1, D - 0.1, 2.15, ov = 0.0);
        }

        // 双坡波纹石棉瓦屋顶 + 破损补丁铁皮 + 红砖暖炉烟囱
        wr_m_roof_corrugated(wr_ROOF_SLATE(), s = 1.6)
            translate([0, 0, 2.98]) wr_gable_roof(L, D, 2.25, ov = 0.55);
        wr_m_brick(wr_BRICK_RED(), s = 1.1)
            translate([1.6, 0.8, 3.6]) wr_slab(0.82, 0.82, 2.15);
        wr_m_conc(wr_CONC_DARK(), s = 1.5)
            translate([1.6, 0.8, 5.75]) wr_slab(0.98, 0.98, 0.14);

        // -Y 正立面门廊（Крыльцо）与厚木门
        wr_m_wood([0.22, 0.165, 0.115], s = 1.2)
        {
            translate([-2.2, -D * 0.5 - 0.85, 0]) wr_slab(2.3, 1.7, 0.42);
            for (sx = [-3.15, -1.25])
                translate([sx, -D * 0.5 - 1.55, 0.42]) wr_slab(0.16, 0.16, 2.15);
            translate([-2.2, -D * 0.5 - 0.90, 2.62]) rotate([14, 0, 0]) wr_boxc([2.6, 2.0, 0.14]);
            translate([-2.2, -D * 0.5 - 0.06, 1.48]) wr_boxc([1.12, 0.14, 2.02]);
        }

        // 俄式传统白框 + 彩色双开窗板（Наличники）+ 室内暖煤油灯光窗与暗窗交替
        for (wx = [0.4, 2.45])
            translate([wx, -D * 0.5 - 0.08, 1.72])
            {
                wr_m_plaster(wr_PLASTER_W(), s = 1.5) wr_boxc([1.08, 0.14, 1.24]);
                wr_m_paint(cShut, r = 0.48)
                    for (sx = [-0.68, 0.68]) translate([sx, -0.03, 0]) wr_boxc([0.32, 0.08, 1.14]);
                if (wx < 1.0)
                    wr_m_emit([1.0, 0.66, 0.28], e = 4.5) translate([0, -0.05, 0]) wr_boxc([0.78, 0.06, 0.94]);
                else
                    wr_m_glass() translate([0, -0.05, 0]) wr_boxc([0.78, 0.06, 0.94]);
            }

        // 东山墙外侧靠墙劈柴垛
        wr_m_wood(wr_LOG_FRESH(), s = 0.8)
            for (iz = [0 : 3], iy = [-2 : 2])
                translate([L * 0.5 + 0.42, iy * 0.42, 0.16 + iz * 0.24])
                    rotate([0, 90, 0]) cylinder(h = 0.72, r = 0.12, center = true, $fn = 6);
    }
}

// 集体林场锯木大棚与原木龙门装卸场（front = -y）
module wr_bldg_timber_mill(seed = 1)
{
    gk_flatten()
    {
        // 木屑夯土加厚站台基座
        wr_m_wood([0.20, 0.15, 0.10], s = 1.8)
            wr_slab(18.5, 11.5, 0.36);

        // 重木立柱与双坡大跨锈铁皮锯木棚（左侧 11m 跨）
        wr_m_wood(wr_LOG_AGED(), s = 1.4)
        {
            for (px = [-8.2, -4.2, -0.2, 3.8], py = [-4.6, 4.6])
            {
                translate([px, py, 0.36]) wr_slab(0.32, 0.32, 4.2);
                wr_beam([px, py, 3.3], [px, py * 0.55, 4.5], r = 0.11, fn = 6);
            }
            for (px = [-8.2, -4.2, -0.2, 3.8])
                translate([px, 0, 4.56]) wr_boxc([0.28, 10.0, 0.28]);
        }
        wr_m_roof_corrugated(wr_ROOF_RUST(), s = 2.0)
            translate([-2.2, 0, 4.65]) wr_gable_roof(13.2, 10.2, 2.1, ov = 0.65);

        // 棚内带锯机台与待切巨型松木
        wr_m_rust_steel([0.18, 0.20, 0.18])
        {
            translate([-2.2, 0, 0.92]) wr_boxc([8.4, 1.35, 1.12]);
            translate([-2.2, -0.1, 1.72]) rotate([90, 0, 0]) cylinder(h = 0.08, r = 0.68, center = true, $fn = 14);
        }
        wr_m_wood(wr_LOG_FRESH(), s = 1.2)
            translate([-1.2, 0, 1.72]) rotate([0, 90, 0]) cylinder(h = 6.8, r = 0.34, center = true, $fn = 9);

        // 右侧双 A 字腿黄色装车龙门吊架（跨出前场供重卡驶入装木）
        wr_m_paint(wr_HAZARD_YEL(), r = 0.56)
        {
            for (gx = [5.4, 11.4])
            {
                wr_beam([gx, -5.0, 0.36], [gx, -3.2, 6.8], r = 0.18, fn = 6);
                wr_beam([gx, -1.4, 0.36], [gx, -3.2, 6.8], r = 0.18, fn = 6);
                wr_beam([gx, 1.4, 0.36], [gx, 3.2, 6.8], r = 0.18, fn = 6);
                wr_beam([gx, 5.0, 0.36], [gx, 3.2, 6.8], r = 0.18, fn = 6);
                translate([gx, 0, 6.95]) wr_boxc([0.46, 8.2, 0.52]);
            }
            for (gy = [-3.2, 3.2])
                translate([8.4, gy, 7.35]) wr_boxc([7.6, 0.38, 0.46]);
        }
        // 龙门吊电动葫芦与悬吊中的一捆原木
        wr_m_rust_steel([0.15, 0.15, 0.16])
        {
            translate([8.4, 0, 6.85]) wr_boxc([1.1, 6.8, 0.42]);
            for (sx = [-1.8, 1.8])
                wr_beam([8.4 + sx, 0, 6.65], [8.4 + sx, 0, 3.45], r = 0.04, fn = 5);
        }
        wr_m_wood(wr_LOG_FRESH(), s = 1.1)
            for (oy = [-0.36, 0.36], oz = [3.15, 3.65])
                translate([8.4, oy, oz]) rotate([0, 90, 0]) cylinder(h = 6.4, r = 0.24, center = true, $fn = 8);

        // 工棚照明暖灯
        for (lx = [-6.2, 1.8, 8.4])
            wr_m_emit([1.0, 0.72, 0.34], e = 9.0)
                translate([lx, -2.2, 4.45]) wr_boxc([0.45, 0.28, 0.16]);
    }
}

// 苏联红砖重卡维修车库与调度塔（Motor Depot，front = -y）
module wr_bldg_motor_depot(seed = 1)
{
    gk_flatten()
    {
        // 混凝土基座
        wr_m_conc(wr_CONC_DARK(), s = 2.8)
            wr_slab(23.0, 14.2, 0.35);

        // 三跨主检修车间（旧红砖墙 + 预制混凝土壁柱 + 灰绿墙裙）
        wr_m_brick(wr_BRICK_RED(), s = 1.4)
            translate([-2.5, 0, 0.35]) wr_slab(17.2, 13.0, 6.4);
        wr_m_paint(wr_PLASTER_G(), r = 0.75)
            translate([-2.5, 0, 0.35]) wr_slab(17.32, 13.12, 1.45);
        wr_m_conc(wr_CONC_PDN(), s = 2.4)
        {
            for (px = [-11.1, -5.4, 0.3, 6.0], sy = [-6.55, 6.55])
                translate([px, sy, 0.35]) wr_slab(0.58, 0.42, 6.55);
            translate([-2.5, 0, 6.75]) wr_slab(17.8, 13.6, 0.36);
        }

        // 屋顶纵向采光高侧天窗（Clerestory）
        wr_m_steel([0.24, 0.26, 0.28], r = 0.55)
            translate([-2.5, 0, 7.11]) wr_slab(13.6, 3.8, 1.35);
        wr_m_emit([0.95, 0.76, 0.44], e = 5.5)
            for (sy = [-1.92, 1.92])
                translate([-2.5, sy, 7.78]) wr_boxc([12.8, 0.08, 0.86]);
        wr_m_roof_corrugated(wr_ROOF_SLATE(), s = 2.0)
            translate([-2.5, 0, 8.46]) wr_gable_roof(14.0, 4.0, 0.75, ov = 0.35);

        // -Y 正面三樘重卡大铁门（两樘军绿关闭，一樘半开启透出检修库内暖光）
        for (i = [0 : 2])
        {
            gx = -8.25 + i * 5.7;
            wr_m_conc(wr_PLASTER_W(), s = 2.0)
                translate([gx, -6.58, 4.95]) wr_boxc([4.6, 0.28, 0.42]);
            if (i == 1)
            {
                gk_material([0.05, 0.045, 0.04], roughness = 1.0)
                    translate([gx, -6.52, 2.55]) wr_boxc([4.1, 0.18, 4.4]);
                wr_m_emit([1.0, 0.68, 0.32], e = 7.0)
                    translate([gx, -6.42, 4.15]) wr_boxc([3.4, 0.12, 0.45]);
                wr_m_paint(wr_TRUCK_OLIVE(), r = 0.58)
                    translate([gx, -6.58, 4.25]) wr_boxc([4.15, 0.22, 1.1]);
            }
            else
            {
                wr_m_paint(wr_TRUCK_OLIVE(), r = 0.58)
                    translate([gx, -6.56, 2.55]) wr_boxc([4.15, 0.18, 4.4]);
                wr_m_paint(wr_HAZARD_YEL(), r = 0.6)
                    translate([gx, -6.66, 0.75]) wr_boxc([4.15, 0.05, 0.32]);
            }
        }

        // 右侧双层抹灰调度塔楼与屋顶无线电天线
        wr_m_plaster(wr_PLASTER_W(), s = 2.8)
            translate([8.4, -0.8, 0.35]) wr_slab(5.2, 10.6, 8.8);
        wr_m_conc(wr_CONC_DARK(), s = 2.2)
            translate([8.4, -0.8, 9.15]) wr_slab(5.7, 11.1, 0.32);
        // 调度室环景观察窗带
        wr_m_emit([1.0, 0.75, 0.42], e = 6.0)
            translate([8.4, -6.12, 7.35]) wr_boxc([4.0, 0.12, 1.35]);
        wr_m_steel([0.30, 0.33, 0.36], r = 0.45)
        {
            translate([8.4, -0.8, 9.47]) cylinder(h = 4.2, r1 = 0.14, r2 = 0.05, $fn = 7);
            wr_beam([8.4, -0.8, 12.2], [9.8, -0.8, 12.2], r = 0.04, fn = 5);
        }
        wr_m_emit([1.0, 0.20, 0.12], e = 18.0)
            translate([8.4, -0.8, 13.75]) sphere(r = 0.16, $fn = 8);
    }
}

// 河畔红砖抹灰泵站与太空港冷凝水泄洪涵闸（front = -y 面向河道/渠口）
module wr_bldg_pump_sluice(seed = 1)
{
    gk_flatten()
    {
        // 深入河岸的水工混凝土挡墙与消力池翼墙（zMin = -2.4m 贴合岸坡）
        wr_m_conc(wr_CONC_DARK(), s = 3.0)
        {
            translate([0, 0, -2.4]) wr_slab(14.5, 9.6, 2.8);
            for (sx = [-6.4, 6.4])
                translate([sx, -6.2, -2.4]) wr_slab(1.4, 4.2, 3.6);
        }
        // 双孔泄水暗涵洞口与铁闸门导槽
        for (sx = [-3.0, 3.0])
        {
            gk_material([0.03, 0.035, 0.035], roughness = 1.0)
                translate([sx, -4.82, -0.75]) wr_boxc([2.6, 0.35, 2.2]);
            wr_m_rust_steel([0.16, 0.17, 0.18])
            {
                translate([sx, -4.92, 0.85]) wr_boxc([3.1, 0.26, 3.6]);
                translate([sx, -4.95, 2.85]) rotate([90, 0, 0]) cylinder(h = 0.18, r = 0.52, center = true, $fn = 12);
            }
        }
        // 上部抹灰泵房与侧置保温冷凝干管
        wr_m_plaster(wr_PLASTER_W(), s = 2.6)
            translate([-1.6, 0.6, 0.4]) wr_slab(9.6, 6.8, 4.4);
        wr_m_brick(wr_BRICK_RED(), s = 1.2)
            translate([-1.6, 0.6, 0.4]) wr_slab(9.72, 6.92, 1.15);
        wr_m_roof_corrugated(wr_ROOF_RUST(), s = 1.8)
            translate([-1.6, 0.6, 4.8]) wr_gable_roof(10.0, 7.2, 1.5, ov = 0.45);
        // 两条银色铝皮大口径冷凝输水总管向后接入山麓筒壁
        wr_m_steel([0.42, 0.44, 0.46], r = 0.36, m = 0.72)
            for (px = [4.0, 5.5])
            {
                translate([px, 2.2, 1.55]) rotate([90, 0, 0]) cylinder(h = 9.2, r = 0.52, center = true, $fn = 12);
                translate([px, -2.2, 0.4]) cylinder(h = 1.25, r = 0.50, $fn = 12);
            }
    }
}

// 山脊微气候与天光校准雷达站（Solarium Ridge Relay，对准头顶轴向太阳灯带）
module wr_bldg_solarium_relay(seed = 1)
{
    gk_flatten()
    {
        // 抗风八角混凝土观测台座
        wr_m_conc(wr_CONC_PDN(), s = 2.8)
        {
            cylinder(h = 1.2, r1 = 7.6, r2 = 7.0, $fn = 8);
            translate([0, -6.8, 0]) wr_slab(3.8, 2.6, 1.1);
        }
        // 苏式灰绿配白条纹保温仪器方舱
        wr_m_paint(wr_PLASTER_G(), r = 0.62)
            translate([-1.8, 0.6, 1.2]) wr_slab(6.4, 4.8, 3.2);
        wr_m_plaster(wr_PLASTER_W(), s = 2.0)
            translate([-1.8, 0.6, 2.55]) wr_boxc([6.52, 4.92, 0.55]);
        wr_m_emit([1.0, 0.72, 0.35], e = 6.5)
            translate([-1.8, -1.84, 2.82]) wr_boxc([2.4, 0.08, 0.85]);

        // 仰指向天顶太阳灯带的抛物面校准碟形天线
        translate([-1.8, 0.6, 4.4])
        {
            wr_m_steel([0.28, 0.30, 0.33], r = 0.5)
                cylinder(h = 1.5, r1 = 0.65, r2 = 0.42, $fn = 10);
            translate([0, 0, 1.65]) rotate([26, 0, 18])
            {
                wr_m_paint([0.44, 0.45, 0.46], r = 0.42)
                    cylinder(h = 0.75, r1 = 0.45, r2 = 2.35, $fn = 16);
                wr_m_steel([0.35, 0.38, 0.40], r = 0.35)
                    for (a = [0, 120, 240])
                        rotate([0, 0, a]) wr_beam([1.9, 0, 0.65], [0, 0, 2.25], r = 0.05, fn = 5);
                wr_m_emit([0.38, 0.85, 1.0], e = 12.0)
                    translate([0, 0, 2.28]) sphere(r = 0.18, $fn = 8);
            }
        }

        // 右侧 14m 格构测风激光信标塔（四腿向顶精准内收）
        tH = 14.0;
        for (sx = [-1, 1], sy = [-1, 1])
        {
            p0 = [3.6 + sx * 1.45, 0.6 + sy * 1.45, 1.2];
            p1 = [3.6 + sx * 0.42, 0.6 + sy * 0.42, 1.2 + tH];
            wr_m_paint(sx * sy > 0 ? wr_SIGNAL_ORG() : wr_PLASTER_W(), r = 0.55)
                wr_beam(p0, p1, r = 0.10, fn = 6);
        }
        wr_m_steel([0.30, 0.32, 0.35], r = 0.5)
            for (lvl = [0.25, 0.50, 0.75, 1.0])
            {
                hw = 1.45 * (1 - lvl) + 0.42 * lvl;
                zz = 1.2 + tH * lvl;
                wr_beam([3.6 - hw, 0.6 - hw, zz], [3.6 + hw, 0.6 - hw, zz], r = 0.06, fn = 5);
                wr_beam([3.6 + hw, 0.6 - hw, zz], [3.6 + hw, 0.6 + hw, zz], r = 0.06, fn = 5);
                wr_beam([3.6 + hw, 0.6 + hw, zz], [3.6 - hw, 0.6 + hw, zz], r = 0.06, fn = 5);
                wr_beam([3.6 - hw, 0.6 + hw, zz], [3.6 - hw, 0.6 - hw, zz], r = 0.06, fn = 5);
            }
        wr_m_emit([1.0, 0.22, 0.12], e = 22.0)
            translate([3.6, 0.6, 1.5 + tH]) sphere(r = 0.24, $fn = 8);
    }
}

// 北端太空港轴心升降货运编组站（Spaceport Axial Railhead，重卡终点与斜升入穹壁磁浮轨交汇处）
module wr_bldg_spaceport_railhead(seed = 1)
{
    gk_flatten()
    {
        // 重型装甲混凝土货运高站台
        wr_m_conc(wr_CONC_PDN(), s = 3.2)
            wr_slab(34.0, 18.0, 1.25);
        wr_m_paint(wr_HAZARD_YEL(), r = 0.6)
            translate([0, -8.85, 1.26]) wr_boxc([33.6, 0.32, 0.06]);

        // 双线太空港宽轨货运钢轨与枕梁
        wr_m_conc(wr_CONC_DARK(), s = 2.0)
            for (rx = [-15 : 1.5 : 15])
                translate([rx, 1.2, 1.28]) wr_boxc([0.36, 6.8, 0.14]);
        wr_m_steel([0.46, 0.48, 0.50], r = 0.30, m = 0.85)
            for (ry = [-1.4, 0.4, 2.0, 3.8])
                translate([0, ry, 1.42]) wr_boxc([33.5, 0.14, 0.18]);

        // 跨站台巨型双腿门式集装箱起重机（黄色箱梁门机）
        for (gx = [-9.5, 9.5])
        {
            wr_m_paint(wr_HAZARD_YEL(), r = 0.52)
            {
                wr_beam([gx, -7.8, 1.25], [gx, -5.8, 11.8], r = 0.38, fn = 6);
                wr_beam([gx, 7.8, 1.25], [gx, 5.8, 11.8], r = 0.38, fn = 6);
                translate([gx, 0, 12.1]) wr_boxc([1.15, 15.6, 0.95]);
            }
        }
        wr_m_paint(wr_HAZARD_YEL(), r = 0.52)
            for (gy = [-4.2, 4.2])
                translate([0, gy, 13.0]) wr_boxc([24.5, 0.85, 1.15]);

        // 站台待发太空港标准化加压货柜群
        for (i = [0 : 3])
        {
            cx = -10.8 + i * 7.2;
            cc = i % 2 == 0 ? wr_SIGNAL_ORG() : wr_TRIM_BLUE();
            wr_m_paint(cc, r = 0.56)
                translate([cx, -4.6, 2.55]) gk_round_box([6.1, 2.5, 2.6], r = 0.08, segs = 1);
            wr_m_steel(wr_STEEL_DARK(), r = 0.55)
                for (sx = [-2.95, 2.95])
                    translate([cx + sx, -4.6, 2.55]) wr_boxc([0.16, 2.56, 2.64]);
        }

        // 后方朝 +Y 北穹壁昂首斜升 34° 的轴心缆车牵引钢栈桥引段
        wr_m_steel(wr_STEEL_HULL(), r = 0.48, m = 0.62)
        {
            for (sx = [-3.8, 3.8])
            {
                wr_beam([sx, 5.5, 1.25], [sx, 26.0, 15.2], r = 0.46, fn = 6);
                wr_beam([sx, 14.0, 1.25], [sx, 14.0, 7.1], r = 0.38, fn = 6);
                wr_beam([sx, 22.5, 1.25], [sx, 22.5, 12.8], r = 0.42, fn = 6);
            }
            for (s = [0 : 5])
            {
                yy = 6.5 + s * 3.6;
                zz = 1.9 + s * 2.45;
                wr_beam([-3.8, yy, zz], [3.8, yy, zz], r = 0.24, fn = 6);
            }
        }
        wr_m_emit([0.35, 0.86, 1.0], e = 14.0)
            for (sx = [-3.4, 3.4])
                wr_beam([sx, 5.8, 1.6], [sx, 25.8, 15.4], r = 0.08, fn = 5);
    }
}

// 太空港筒壁山麓锚固巨型斜扶壁（Hull Buttress：将地面山脉与千米高空回环拱肋铆接为一体！）
// 朝 +X 方向向上扬起 54°，基座向下延伸 -8m 以稳固扎入山坡岩石
module wr_bldg_hull_buttress(h = 48, seed = 1)
{
    gk_flatten()
    {
        // 扎入山岩的巨型重混凝土承台
        wr_m_conc(wr_CONC_DARK(), s = 4.0)
        {
            translate([0, 0, -8.0]) wr_slab(18.0, 22.0, 11.5);
            translate([3.5, 0, 3.5]) wr_slab(14.0, 18.0, 5.5);
        }
        // 双片巨型斜向装甲钢-混凝土复合肋板（顺滚筒切线昂首插向天空）
        wr_m_conc(wr_CONC_PDN(), s = 3.8)
            for (sy = [-6.2, 6.2])
                hull()
                {
                    translate([-3.0, sy, 2.0]) wr_boxc([10.0, 2.6, 8.0]);
                    translate([h * 0.58, sy, h]) wr_boxc([7.5, 2.2, 7.0]);
                }
        // 中央重钢箱梁核心与巨型液压减震阻尼缸
        wr_m_steel(wr_STEEL_HULL(), r = 0.46, m = 0.65)
        {
            hull()
            {
                translate([0, 0, 4.0]) wr_boxc([7.0, 9.8, 6.0]);
                translate([h * 0.56, 0, h - 1.5]) wr_boxc([5.6, 9.2, 5.2]);
            }
            for (sy = [-3.2, 3.2])
                wr_beam([-4.5, sy, 5.5], [h * 0.34, sy, h * 0.62], r = 0.95, fn = 10);
        }
        // 警示黄检修横梁与高空航空障碍红灯
        wr_m_paint(wr_HAZARD_YEL(), r = 0.55)
            for (f = [0.25, 0.55, 0.85])
                translate([h * 0.56 * f - 2.0, 0, 4.0 + (h - 4.0) * f])
                    wr_boxc([1.2, 15.6, 0.85]);
        wr_m_emit([1.0, 0.18, 0.10], e = 26.0)
            for (sy = [-6.2, 6.2])
                translate([h * 0.58, sy, h + 4.0]) sphere(r = 0.48, $fn = 8);
    }
}

// ============================================================================
// 4. 公路与场院叙事小道具（prop）
// ============================================================================

// 苏联式 A 字双柱预制混凝土电线杆（带钢横担与青瓷绝缘子）
module wr_prop_power_pole(seed = 1)
{
    lean = wr_rndr(seed, -2.2, 2.2);
    gk_flatten()
    {
        rotate([lean, 0, 0])
        {
            wr_m_conc(wr_CONC_PDN(), s = 1.8)
            {
                wr_beam([0, 0, -0.3], [0, 0, 8.8], r = 0.15, fn = 7);
                wr_beam([-1.15, 0, -0.3], [0, 0, 6.2], r = 0.12, fn = 7);
            }
            wr_m_rust_steel([0.18, 0.18, 0.19])
            {
                translate([0, 0, 8.15]) wr_boxc([0.14, 2.35, 0.12]);
                translate([0, 0, 7.25]) wr_boxc([0.12, 1.65, 0.10]);
            }
            gk_material([0.45, 0.58, 0.56], roughness = 0.18, metalness = 0.05)
                for (sy = [-1.05, 0, 1.05])
                    translate([0, sy, 8.22]) cylinder(h = 0.24, r1 = 0.09, r2 = 0.06, $fn = 8);
        }
    }
}

// 俄式公路指路牌与太空港扇区混凝土里程碑（kind=0 扇区立碑，kind=1 公路分岔黄牌）
module wr_prop_road_sign(kind = 0, seed = 1)
{
    gk_flatten()
    {
        if (kind == 0)
        {
            // 苏式粗野主义斜切混凝土扇区入口纪念碑：「C-03 ВОЛГА」
            wr_m_conc(wr_CONC_DARK(), s = 2.2)
                wr_slab(3.6, 1.4, 0.45);
            wr_m_conc(wr_PLASTER_W(), s = 2.4)
                hull()
                {
                    translate([-0.2, 0, 0.45]) wr_slab(2.8, 0.65, 0.2);
                    translate([0.35, 0, 3.85]) wr_slab(2.2, 0.48, 0.2);
                }
            wr_m_paint(wr_SIGNAL_ORG(), r = 0.5)
                translate([0.05, -0.33, 2.85]) wr_boxc([2.35, 0.08, 0.62]);
            wr_m_emit([1.0, 0.94, 0.82], e = 3.0)
                translate([0.05, -0.39, 2.85]) rotate([90, 0, 0])
                    linear_extrude(height = 0.05, center = true)
                        text("C-03 VOLGA", size = 0.27, halign = "center", valign = "center", $fn = 6);
        }
        else
        {
            wr_m_rust_steel([0.19, 0.19, 0.20])
                for (sx = [-0.85, 0.85])
                    translate([sx, 0, -0.2]) cylinder(h = 2.75, r = 0.055, $fn = 6);
            wr_m_paint(wr_HAZARD_YEL(), r = 0.48)
                translate([0, -0.06, 2.05]) wr_boxc([2.25, 0.08, 0.88]);
            wr_m_paint([0.08, 0.08, 0.09], r = 0.5)
                translate([0, -0.11, 2.05]) wr_boxc([1.85, 0.03, 0.14]);
        }
    }
}

// 林场待运原木垛与挡桩
module wr_prop_log_stack(L = 6.4, seed = 1)
{
    gk_flatten()
    {
        wr_m_wood(wr_LOG_AGED(), s = 1.2)
            for (sx = [-L * 0.36, L * 0.36], sy = [-1.25, 1.25])
                translate([sx, sy, -0.1]) cylinder(h = 1.65, r = 0.10, $fn = 6);
        for (row = [0 : 2])
        {
            cnt = 4 - row;
            for (j = [0 : cnt - 1])
            {
                py = (j - (cnt - 1) * 0.5) * 0.52;
                pz = 0.26 + row * 0.43;
                sh = wr_rndr(seed + row * 7 + j * 3, 0.86, 1.12);
                wr_m_wood([0.28 * sh, 0.20 * sh, 0.13 * sh], s = 1.3)
                    translate([0, py, pz]) rotate([0, 90, 0])
                        cylinder(h = L + wr_rndr(seed + j, -0.25, 0.25), r = 0.25, center = true, $fn = 8);
            }
        }
    }
}

// 路旁野战卧式储油罐与加油岛
module wr_prop_fuel_cistern(seed = 1)
{
    gk_flatten()
    {
        wr_m_conc(wr_CONC_DARK(), s = 2.0)
        {
            wr_slab(6.4, 3.4, 0.24);
            for (sx = [-1.8, 1.8])
                translate([sx, 0.35, 0.24]) wr_slab(0.48, 1.95, 0.85);
        }
        wr_m_paint(wr_SIGNAL_ORG(), r = 0.52)
        {
            translate([0, 0.35, 1.88]) rotate([0, 90, 0]) cylinder(h = 5.2, r = 0.96, center = true, $fn = 14);
            for (sx = [-2.6, 2.6])
                translate([sx, 0.35, 1.88]) scale([0.38, 1, 1]) sphere(r = 0.96, $fn = 12);
        }
        wr_m_plaster(wr_PLASTER_W(), s = 1.8)
            translate([0, 0.35, 1.88]) rotate([0, 90, 0]) cylinder(h = 1.6, r = 0.975, center = true, $fn = 14);
        // 前侧老式加油机
        wr_m_paint(wr_TRIM_BLUE(), r = 0.5)
            translate([-1.8, -1.15, 0.24]) wr_slab(0.75, 0.52, 1.45);
        wr_m_emit([1.0, 0.78, 0.35], e = 5.0)
            translate([-1.8, -1.42, 1.25]) wr_boxc([0.48, 0.06, 0.28]);
    }
}

// 俄式乡村歪斜木板篱笆（沿 X 延伸）
module wr_prop_fence_wood(L = 8.0, seed = 1)
{
    nP = max(4, floor(L / 0.38));
    gk_flatten()
    {
        wr_m_wood(wr_LOG_AGED(), s = 1.1)
        {
            for (z = [0.42, 0.98])
                translate([0, 0.05, z]) wr_boxc([L, 0.07, 0.11]);
            for (i = [0 : nP - 1])
            {
                px = -L * 0.5 + (i + 0.5) * (L / nP);
                tilt = wr_rndr(seed + i * 5, -4.5, 4.5);
                ph = wr_rndr(seed + i * 3, 1.18, 1.38);
                translate([px, 0, ph * 0.5]) rotate([0, tilt, 0]) wr_boxc([0.16, 0.04, ph]);
            }
        }
    }
}

// 断桥封路红白混凝土防撞墩与警示灯
module wr_prop_barricade(seed = 1)
{
    gk_flatten()
    {
        wr_m_conc(wr_CONC_PDN(), s = 1.8)
            hull()
            {
                wr_slab(3.2, 0.64, 0.18);
                translate([0, 0, 0.85]) wr_slab(3.0, 0.26, 0.12);
            }
        for (i = [-2 : 2])
            wr_m_paint(i % 2 == 0 ? wr_SIGNAL_ORG() : wr_PLASTER_W(), r = 0.55)
                translate([i * 0.56, -0.22, 0.54]) wr_boxc([0.42, 0.08, 0.36]);
        wr_m_emit([1.0, 0.55, 0.10], e = 14.0)
            for (sx = [-1.25, 1.25])
                translate([sx, 0, 1.08]) sphere(r = 0.11, $fn = 8);
    }
}

// ============================================================================
// 5. MudRunner 风格俄式重型越野载具（静态概念摆件，车头朝 +X，轮底 z=0）
// ============================================================================

// 重型低压人字纹泥地巨胎（下半截裹着湿黑泥浆，上半截哑光橡胶）
module wr_part_mud_wheel(r = 0.78, w = 0.56, muddy = true)
{
    rotate([90, 0, 0])
    {
        wr_m_rubber()
            cylinder(h = w, r = r, center = true, $fn = 16);
        if (muddy)
        {
            wr_m_mud_wet([0.10, 0.078, 0.058])
                for (k = [0 : 9])
                    rotate([0, 0, k * 36]) translate([r * 0.96, 0, 0]) wr_boxc([0.08, w * 1.02, 0.14]);
        }
        wr_m_paint(wr_TRUCK_OLIVE(), r = 0.6)
            cylinder(h = w * 1.03, r = r * 0.54, center = true, $fn = 12);
        wr_m_rust_steel([0.16, 0.16, 0.17])
            cylinder(h = w * 1.08, r = r * 0.24, center = true, $fn = 8);
    }
}

// MAZ-537 / KZKT-7428「风暴」8x8 重型越野卡车（车头朝 +X，轮底 z=0；cargo = "logs" | "container" | "slab"）
module wr_veh_storm_8x8(cargo = "logs", muddy = true)
{
    cBody = cargo == "slab" ? wr_TRUCK_OCHRE() : wr_TRUCK_OLIVE();
    gk_flatten()
    {
        // 8 只 1.56m 直径重型越野宽胎（双前转向桥 + 双后驱动桥）
        for (ax = [3.35, 1.45, -1.85, -3.65], sy = [-1.32, 1.32])
            translate([ax, sy, 0.78]) wr_part_mud_wheel(r = 0.78, w = 0.56, muddy = muddy);

        // 贯穿式重钢大梁、分动箱护板与泥挡
        wr_m_steel(wr_STEEL_DARK(), r = 0.62, m = 0.45)
        {
            translate([-0.2, 0, 1.08]) wr_boxc([9.6, 1.15, 0.36]);
            for (ax = [3.35, 1.45, -1.85, -3.65])
                translate([ax, 0, 0.78]) rotate([90, 0, 0]) cylinder(h = 2.35, r = 0.18, center = true, $fn = 8);
            translate([4.75, 0, 0.98]) wr_boxc([0.48, 2.95, 0.36]);
        }

        // 标志性 MAZ-537 劈风前倾双体驾驶室与中置发动机百叶舱
        wr_m_paint(cBody, r = 0.56)
        {
            // 中置散热发动机舱
            hull()
            {
                translate([3.25, 0, 1.82]) wr_boxc([2.65, 1.05, 1.18]);
                translate([4.52, 0, 1.66]) wr_boxc([0.4, 0.95, 0.92]);
            }
            // 左右独立前倾楔形驾驶舱
            for (sy = [-0.98, 0.98])
                hull()
                {
                    translate([2.95, sy, 1.98]) wr_boxc([2.05, 0.92, 1.42]);
                    translate([4.15, sy, 1.65]) wr_boxc([0.35, 0.88, 0.86]);
                }
            // 前轮宽翼子板与后部备胎油箱架背舱
            for (sy = [-1.28, 1.28])
                translate([2.40, sy, 1.56]) wr_boxc([3.95, 0.64, 0.18]);
            translate([1.25, 0, 2.02]) wr_boxc([1.25, 2.65, 1.55]);
        }

        // 前倾挡风玻璃与侧窗
        wr_m_glass()
            for (sy = [-0.98, 0.98])
            {
                translate([3.96, sy, 2.22]) rotate([0, 22, 0]) wr_boxc([0.10, 0.74, 0.56]);
                translate([2.95, sy * 1.45, 2.22]) wr_boxc([1.15, 0.06, 0.52]);
            }

        // 粗壮双立式排气管、车顶琥珀防雾排灯与双圆大灯
        wr_m_rust_steel([0.16, 0.15, 0.14])
            for (sy = [-1.22, 1.22])
                translate([1.72, sy, 1.65]) cylinder(h = 1.95, r = 0.11, $fn = 8);
        wr_m_emit([1.0, 0.88, 0.62], e = 18.0)
            for (sy = [-1.12, 1.12])
                translate([4.62, sy, 1.38]) rotate([0, 90, 0]) cylinder(h = 0.08, r = 0.16, center = true, $fn = 10);
        wr_m_emit([1.0, 0.58, 0.12], e = 14.0)
            for (sy = [-0.65, 0, 0.65])
                translate([3.35, sy, 2.78]) sphere(r = 0.09, $fn = 8);

        // 后载货平台与三种概念货载
        wr_m_steel(wr_STEEL_DARK(), r = 0.6)
            translate([-2.35, 0, 1.38]) wr_boxc([5.4, 2.72, 0.22]);

        if (cargo == "logs")
        {
            // 原木护栏立柱架（Bunk Stakes）+ 满载长松木捆
            wr_m_paint(wr_HAZARD_YEL(), r = 0.55)
                for (lx = [-0.45, -4.15], sy = [-1.32, 1.32])
                    translate([lx, sy, 2.28]) wr_boxc([0.18, 0.18, 1.65]);
            for (row = [0 : 2], j = [0 : 3 - row])
            {
                py = (j - (3 - row) * 0.5) * 0.54;
                pz = 1.74 + row * 0.44;
                wr_m_wood(row % 2 == 0 ? wr_LOG_AGED() : wr_LOG_FRESH(), s = 1.2)
                    translate([-2.35, py, pz]) rotate([0, 90, 0])
                        cylinder(h = 5.75, r = 0.25, center = true, $fn = 8);
            }
        }
        else if (cargo == "container")
        {
            // 太空港橙蓝模块化维生货柜
            wr_m_paint(wr_TRIM_BLUE(), r = 0.52)
                translate([-2.35, 0, 2.52]) gk_round_box([5.1, 2.48, 2.06], r = 0.08, segs = 1);
            wr_m_paint(wr_HAZARD_YEL(), r = 0.55)
                translate([-2.35, 0, 1.65]) wr_boxc([5.14, 2.52, 0.22]);
        }
        else
        {
            // 抢修桥梁用的叠放 ПДН 混凝土预制板与钢桁架
            wr_m_conc(wr_CONC_PDN(), s = 2.4)
                for (iz = [0 : 2])
                    translate([-2.35, 0, 1.62 + iz * 0.24]) wr_boxc([4.8, 2.2, 0.18]);
            wr_m_paint(wr_SIGNAL_ORG(), r = 0.55)
                translate([-2.35, 0, 2.45]) wr_boxc([4.6, 0.95, 0.48]);
        }
    }
}

// Ural-4320 风格长头 6x6 越野油罐补给车（车头朝 +X；tilted=true 时表现侧陷泥坑待救援姿态）
module wr_veh_ural_tanker(tilted = false)
{
    gk_flatten()
    {
        rotate([tilted ? 14 : 0, tilted ? 4 : 0, 0])
        translate([0, 0, tilted ? -0.24 : 0])
        {
            for (ax = [2.45, -1.25, -2.65], sy = [-1.08, 1.08])
                translate([ax, sy, 0.62]) wr_part_mud_wheel(r = 0.62, w = 0.42, muddy = true);

            wr_m_steel(wr_STEEL_DARK(), r = 0.62)
                translate([-0.2, 0, 0.88]) wr_boxc([7.2, 0.96, 0.28]);

            // 苏式经典圆润长鼻发动机罩与军绿驾驶室
            wr_m_paint(wr_TRUCK_OLIVE(), r = 0.55)
            {
                translate([2.35, 0, 1.48]) gk_round_box([1.75, 1.42, 0.96], r = 0.14, segs = 2);
                translate([1.05, 0, 1.82]) gk_round_box([1.55, 2.22, 1.56], r = 0.12, segs = 2);
                for (sy = [-1.02, 1.02])
                    translate([2.35, sy, 1.22]) wr_boxc([1.55, 0.48, 0.14]);
            }
            wr_m_glass()
                translate([1.84, 0, 2.12]) wr_boxc([0.08, 1.82, 0.52]);
            wr_m_emit([1.0, 0.86, 0.58], e = 14.0)
                for (sy = [-0.88, 0.88])
                    translate([3.24, sy, 1.28]) rotate([0, 90, 0]) cylinder(h = 0.06, r = 0.13, center = true, $fn = 8);

            // 后背高可视橙白椭圆柱燃油罐
            wr_m_paint(wr_SIGNAL_ORG(), r = 0.48)
                translate([-1.75, 0, 1.82]) scale([1, 1.18, 0.92]) rotate([0, 90, 0])
                    cylinder(h = 3.85, r = 0.92, center = true, $fn = 14);
            wr_m_plaster(wr_PLASTER_W(), s = 1.6)
                translate([-1.75, 0, 1.82]) scale([1, 1.19, 0.93]) rotate([0, 90, 0])
                    cylinder(h = 1.15, r = 0.925, center = true, $fn = 14);
        }
    }
}

// 苏联式林场履带集材拖拉机（TDT-55 风格斜头橙黄履带车，车头朝 +X）
module wr_veh_tractor_skidder(seed = 1)
{
    gk_flatten()
    {
        // 双侧泥泞钢履带总成
        for (sy = [-1.02, 1.02])
        {
            wr_m_rust_steel([0.14, 0.13, 0.12])
                translate([0, sy, 0.46]) gk_round_box([3.85, 0.48, 0.92], r = 0.38, segs = 2);
            wr_m_paint(wr_HAZARD_YEL(), r = 0.6)
                for (wx = [-1.35, -0.45, 0.45, 1.35])
                    translate([wx, sy, 0.38]) rotate([90, 0, 0]) cylinder(h = 0.52, r = 0.28, center = true, $fn = 10);
        }
        // 前推土护木铲
        wr_m_rust_steel([0.20, 0.17, 0.14])
        {
            translate([2.38, 0, 0.58]) rotate([0, -14, 0]) wr_boxc([0.22, 2.65, 0.88]);
            for (sy = [-0.75, 0.75])
                wr_beam([1.2, sy, 0.52], [2.32, sy, 0.46], r = 0.09, fn = 6);
        }
        // 橙黄斜顶铁皮驾驶室与后部斜置集材绞盘盾板
        wr_m_paint(wr_TRUCK_OCHRE(), r = 0.58)
        {
            translate([0.55, 0, 1.56]) gk_round_box([2.05, 1.68, 1.48], r = 0.08, segs = 1);
            translate([-1.15, 0, 1.25]) rotate([0, 26, 0]) wr_boxc([1.55, 1.62, 0.28]);
        }
        wr_m_glass()
            translate([1.58, 0, 1.82]) wr_boxc([0.08, 1.38, 0.52]);
    }
}

// ============================================================================
// 6. 阿瑟·克拉克《与罗摩相会》式千米级回环筒状太空港穹顶（mega，局部原点 = 筒轴心 [0, 0, 0]）
//    场景调用约定：translate([0, y, R]) wr_mega_*(R = 1250, ...);
//    其中 θ = 0° 对应正下方地面谷底 (x = 0, z_local = -R)，θ = 180° 对应正上方天顶 (x = 0, z_local = +R)。
//    全部采用 shadow = false + collision = "none"，既在天空中呈现恢弘回环穹顶，又不遮挡地面日光与 GI。
// ============================================================================

function wr_cyl_pt(r, deg, y = 0) = [r * sin(deg), y, -r * cos(deg)];

// 单榀贯通天穹的巨型回环结构主拱肋（从东/西山麓 θ = ±27° 拔地而起，在天顶 θ = 180° 完整回环合拢！）
module wr_mega_vault_rib(R = 1250, W = 34, collision = "none")
{
    gk_flatten()
    {
        // 主箱型环形拱肋（延伸至 |θ| >= 22° 即 |x| ≈ 512m, z ≈ 95m，直接插入界山山腰巨型斜扶壁顶槽，浑然一体！）
        for (a = [-180 : 9 : 171])
        {
            aMid = a + 4.5;
            if (abs(aMid) >= 22)
            {
                p0 = wr_cyl_pt(R, a, 0);
                p1 = wr_cyl_pt(R, a + 9, 0);
                p0Outer = wr_cyl_pt(R + 28, a, 0);
                p1Outer = wr_cyl_pt(R + 28, a + 9, 0);
                wr_m_vault(wr_VAULT_RIB(), r = 0.72, m = 0.28, e = 1.18)
                    hull()
                    {
                        translate(p0) wr_boxc([14, W, 14]);
                        translate(p1) wr_boxc([14, W, 14]);
                    }
                wr_m_vault(wr_VAULT_DARK(), r = 0.80, m = 0.22, e = 0.78)
                    hull()
                    {
                        translate(p0Outer) wr_boxc([10, W * 0.58, 10]);
                        translate(p1Outer) wr_boxc([10, W * 0.58, 10]);
                    }
            }
        }
        // 拱肋内缘周期性航空信标暖光点
        wr_m_emit([1.0, 0.74, 0.40], e = 4.2)
            for (a = [-162 : 18 : 162])
                if (abs(a) >= 36)
                    translate(wr_cyl_pt(R - 9, a, 0)) wr_boxc([9, 12, 9]);
    }
}

// 横贯太空港苍穹的克拉克式轴向「人工太阳灯带」（直接在极坐标上将发光等离子芯置于内圈 R-16，背衬翼板置于外圈 R+6，任何地面视角均无遮挡！）
module wr_mega_solarium_strip(R = 1235, L = 3200, ang = 180, collision = "none")
{
    gk_flatten()
    {
        // 外圈银灰遮光反射背翼（位于 R + 8，衬托内圈亮带）
        for (da = [-2.4, 2.4])
            wr_m_vault([0.40, 0.45, 0.52], r = 0.55, m = 0.42, e = 1.35)
                hull()
                {
                    translate(wr_cyl_pt(R + 10, ang, 0)) wr_boxc([14, L, 14]);
                    translate(wr_cyl_pt(R + 2, ang + da, 0)) wr_boxc([14, L, 14]);
                }
        // 内圈朝向滚筒轴心的暖白炽亮线性天光核心（位于 R - 14，360° 全向可见！）
        wr_m_emit([1.0, 0.95, 0.82], e = 5.2)
            translate(wr_cyl_pt(R - 14, ang, 0)) wr_boxc([24, L - 30, 24]);
    }
}

// 倒悬在天穹两侧上方的回环对岸农业与港湾陆带（side = 1 东天穹 94°..164°，side = -1 西天穹 -164°..-94°）
// 抬头看天时清晰呈现：弧形弯曲合拢的远方几何条田、林带、环形银色运河与悬垂货运栈桥！
module wr_mega_sky_landstrip(R = 1255, L = 3100, side = 1, seed = 1, collision = "none")
{
    nRowsY = 10;
    segL = L / nRowsY;
    gk_flatten()
    {
        // 背衬滚筒外壁弧形装甲壳
        for (i = [0 : 6])
        {
            a0 = side * (92 + i * 10.5);
            a1 = side * (92 + (i + 1) * 10.5);
            wr_m_vault(wr_VAULT_DARK(), r = 0.82, m = 0.22, e = 0.82)
                hull()
                {
                    translate(wr_cyl_pt(R + 14, a0, 0)) wr_boxc([12, L, 12]);
                    translate(wr_cyl_pt(R + 14, a1, 0)) wr_boxc([12, L, 12]);
                }
        }

        // 拼接在弧形内壁上的巡回画派远方大地色块（草场 / 金麦 / 翻耕黑土 / 林带 / 环形轴向运河）
        for (iy = [0 : nRowsY - 1], ia = [0 : 6])
        {
            k = seed * 41 + iy * 13 + ia * 7;
            y0 = -L * 0.5 + (iy + 0.5) * segL;
            a0 = side * (94 + ia * 10.0);
            a1 = side * (94 + (ia + 1) * 10.0);
            isCanal = (ia == 3);
            pA = wr_cyl_pt(R, a0, y0);
            pB = wr_cyl_pt(R, a1, y0);

            if (isCanal)
            {
                // 倒悬在半空的远方银蓝色人工运河带
                wr_m_vault([0.34, 0.45, 0.56], r = 0.18, m = 0.15, e = 1.55)
                    hull()
                    {
                        translate(pA) wr_boxc([10, segL - 12, 10]);
                        translate(pB) wr_boxc([10, segL - 12, 10]);
                    }
            }
            else
            {
                wr_m_vault_land(wr_sky_patch_c(k), e = 1.24)
                    hull()
                    {
                        translate(pA) wr_boxc([12, segL - 18, 12]);
                        translate(pB) wr_boxc([12, segL - 18, 12]);
                    }
            }
        }

        // 沿陆带边缘向天空垂落的对岸太空港微缩栈桥与灯火聚落点
        for (iy = [1 : 2 : nRowsY - 1])
        {
            yDock = -L * 0.5 + iy * segL;
            aDock = side * 95;
            wr_m_vault(wr_VAULT_RIB(), r = 0.6, m = 0.35, e = 1.15)
                hull()
                {
                    translate(wr_cyl_pt(R, aDock, yDock)) wr_boxc([18, 46, 18]);
                    translate(wr_cyl_pt(R - 65, aDock, yDock)) wr_boxc([12, 28, 12]);
                }
            wr_m_emit([1.0, 0.76, 0.42], e = 3.8)
                translate(wr_cyl_pt(R - 68, aDock, yDock)) wr_boxc([10, 16, 10]);
        }
    }
}

// 南北两端直径 2.5 公里的克拉克《与罗摩相会》式回环阶梯穹壁与零重力轴心星际船坞
// 局部原点 = 穹壁圆心 [0, 0, 0]；north=true 为北端（朝 -Y 面向谷地，停泊星际母舰），north=false 为南端（朝 +Y，圆柱海 + 六叶大气涡轮）
module wr_mega_rama_endcap(R = 1250, north = true, collision = "none")
{
    dirY = north ? 1 : -1;
    gk_flatten()
    {
        // 三级同心巨型罗摩环形阶梯锥壁（360° 完整圆环，一眼看出大地在天空中闭合成筒！）
        for (tier = [0 : 2])
        {
            rOuter = R * (1.0 - tier * 0.24);
            rInner = R * (1.0 - (tier + 1) * 0.24);
            yOff0 = dirY * (tier * 135);
            yOff1 = dirY * ((tier + 1) * 135);
            cTier = tier % 2 == 0 ? wr_VAULT_DARK() : wr_VAULT_RIB();
            eTier = tier == 0 ? 0.92 : tier == 1 ? 1.16 : 1.02;

            for (a = [0 : 15 : 345])
            {
                wr_m_vault(cTier, r = 0.78, m = 0.24, e = eTier)
                    hull()
                    {
                        translate(wr_cyl_pt(rOuter, a, yOff0)) wr_boxc([18, 26, 18]);
                        translate(wr_cyl_pt(rOuter, a + 15, yOff0)) wr_boxc([18, 26, 18]);
                        translate(wr_cyl_pt(rInner, a, yOff1)) wr_boxc([16, 26, 16]);
                        translate(wr_cyl_pt(rInner, a + 15, yOff1)) wr_boxc([16, 26, 16]);
                    }
            }
        }
        // 轴心封底穹盘（彻底封死端盖圆心背景黑洞）
        wr_m_vault(wr_VAULT_DARK(), r = 0.85, m = 0.20, e = 0.82)
            translate([0, dirY * 430, 0]) rotate([90, 0, 0]) cylinder(h = 24, r = R * 0.30, center = true, $fn = 24);

        // 12 道从筒壁直达轴心零重力港口的辐射状巨型结构主梁（北端正下方 0° 即轴心升降缆车轨！）
        for (k = [0 : 11])
        {
            ang = k * 30;
            wr_m_vault([0.33, 0.37, 0.43], r = 0.62, m = 0.35, e = 1.32)
                hull()
                {
                    translate(wr_cyl_pt(R * 0.98, ang, 0)) wr_boxc([24, 34, 24]);
                    translate(wr_cyl_pt(R * 0.22, ang, dirY * 410)) wr_boxc([18, 30, 18]);
                }
        }

        // 中央零重力轴心巨型环形锚泊港（半径 275m，高悬在天空正中央 z_world = 1250m！）
        for (a = [0 : 15 : 345])
        {
            wr_m_vault([0.36, 0.40, 0.46], r = 0.55, m = 0.42, e = 1.42)
                hull()
                {
                    translate(wr_cyl_pt(R * 0.22, a, dirY * 395)) wr_boxc([28, 72, 28]);
                    translate(wr_cyl_pt(R * 0.22, a + 15, dirY * 395)) wr_boxc([28, 72, 28]);
                }
        }
        // 轴心港环内圈信标灯链
        wr_m_emit(north ? [0.42, 0.85, 1.0] : [1.0, 0.68, 0.32], e = 5.0)
            for (a = [0 : 30 : 330])
                translate(wr_cyl_pt(R * 0.19, a, dirY * 355)) wr_boxc([14, 18, 14]);

        if (north)
        {
            // 致敬《与罗摩相会》北极三根巨型轴向尖角天线 + 轴心停泊的 340m 级远航星际货运母舰！
            for (a = [30, 150, 270])
            {
                pBase = wr_cyl_pt(R * 0.18, a, 360);
                pTip = wr_cyl_pt(R * 0.08, a, 65);
                wr_m_vault([0.36, 0.40, 0.46], r = 0.50, m = 0.48, e = 1.38)
                    hull()
                    {
                        translate(pBase) wr_boxc([26, 26, 26]);
                        translate(pTip) wr_boxc([8, 8, 8]);
                    }
            }
            // 停泊在轴心零重力港口的星际重型运输母舰（龙骨桁架 + 六联球形推进剂罐 + 货舱模块 + 领航灯）
            wr_m_vault([0.42, 0.45, 0.50], r = 0.48, m = 0.50, e = 1.52)
            {
                translate([0, 180, 0]) wr_boxc([44, 340, 44]);
                translate([0, 35, 0]) wr_boxc([96, 85, 62]);
                for (sy = [110, 195, 280], sx = [-58, 58])
                    translate([sx, sy, 0]) sphere(r = 34, $fn = 12);
                // 十字散热翼板
                translate([0, 250, 0]) wr_boxc([240, 75, 8]);
                translate([0, 250, 0]) wr_boxc([8, 75, 240]);
            }
            wr_m_emit([1.0, 0.78, 0.42], e = 5.5)
                translate([0, -12, 0]) wr_boxc([36, 14, 22]);
        }
        else
        {
            // 南端：克拉克经典「圆柱海」环形水带 + 六叶巨型大气循环涡轮风车
            for (a = [-48 : 12 : 36])
            {
                wr_m_vault([0.28, 0.40, 0.50], r = 0.15, m = 0.18, e = 1.40)
                    hull()
                    {
                        translate(wr_cyl_pt(R - 8, a, 55)) wr_boxc([14, 150, 14]);
                        translate(wr_cyl_pt(R - 8, a + 12, 55)) wr_boxc([14, 150, 14]);
                    }
            }
            for (k = [0 : 5])
            {
                ang = k * 60 + 15;
                wr_m_vault([0.35, 0.39, 0.45], r = 0.52, m = 0.45, e = 1.32)
                    hull()
                    {
                        translate(wr_cyl_pt(R * 0.16, ang, -340)) wr_boxc([24, 16, 24]);
                        translate(wr_cyl_pt(R * 0.56, ang + 14, -260)) wr_boxc([52, 12, 52]);
                    }
            }
            wr_m_vault([0.30, 0.34, 0.40], r = 0.55, m = 0.45, e = 1.15)
                translate([0, -355, 0]) rotate([90, 0, 0]) cylinder(h = 90, r = 115, center = true, $fn = 16);
        }
    }
}

// 漂浮在滚筒内壁半山腰的冷凝云带团（增强地面到 2.5km 天顶之间的空气层次）
module wr_mega_sky_cloud(w = 180, seed = 1, collision = "none")
{
    gk_crease(70) gk_puff_normals(strength = 0.75, upBias = 0.35)
    {
        gk_material([0.62, 0.63, 0.65], roughness = 1.0, metalness = 0.0, emission = 1.62, shadow = false)
        {
            scale([1.0, 0.48, 0.24]) sphere(r = w * 0.5, $fn = 10);
            for (i = [0 : 4])
            {
                ox = wr_rndr(seed + i * 3, -w * 0.38, w * 0.38);
                oy = wr_rndr(seed + i * 5, -w * 0.16, w * 0.16);
                oz = wr_rndr(seed + i * 7, -w * 0.05, w * 0.08);
                rr = w * wr_rndr(seed + i * 11, 0.22, 0.36);
                translate([ox, oy, oz]) scale([1.0, 0.55, 0.30]) sphere(r = rr, $fn = 9);
            }
        }
    }
}

// 巡回画派阴晴交织的筒内瑞利大气天幕壳（局部底点严格对齐地面 z=-R，且仅从 |θ| >= 31° 即 |x| >= 675m 界山外侧升起，绝不遮挡 ±600m 内任何山峰与树冠！）
module wr_mega_sky_shell(R = 1310, L = 3600, collision = "none")
{
    gk_flatten()
    {
        for (a = [-180 : 10 : 170])
        {
            aMid = abs(a + 5);
            if (aMid >= 31)
            {
                // 低仰角萨弗拉索夫暖雾白 → 中仰角阴云银灰蓝 → 天顶太阳灯带柔白晕光
                t = min(1.0, max(0.0, (aMid - 31) / 134));
                cSky = aMid > 158 ? [0.56, 0.59, 0.64]
                     : [0.60 * (1 - t) + 0.43 * t,
                        0.57 * (1 - t) + 0.51 * t,
                        0.52 * (1 - t) + 0.62 * t];
                eSky = aMid > 158 ? 1.72 : (1.62 - 0.16 * t);
                wr_m_vault(cSky, r = 1.0, m = 0.0, e = eSky)
                    hull()
                    {
                        translate(wr_cyl_pt(R, a, 0)) wr_boxc([14, L, 14]);
                        translate(wr_cyl_pt(R, a + 10, 0)) wr_boxc([14, L, 14]);
                    }
            }
        }
    }
}

// 轴向远景河谷与外侧界山延伸带（衔接 y=±600 直至 y=±1650 南北罗摩穹壁，并横向延展至 ±32° 与天幕壳及拱肋无缝咬合，无翘角断边）
module wr_mega_valley_apron(R = 1250, L = 1040, seed = 1, collision = "none")
{
    nRows = 5;
    segY = L / nRows;
    gk_flatten()
    {
        for (iy = [0 : nRows - 1], ia = [-4 : 3])
        {
            k = seed * 37 + iy * 11 + (ia + 5) * 7;
            y0 = -L * 0.5 + (iy + 0.5) * segY;
            a0 = ia * 8.0;
            a1 = (ia + 1) * 8.0;
            isRiver = (ia == 0);
            cPatch = isRiver ? [0.20, 0.28, 0.34]
                   : abs(ia) >= 3 ? wr_SKY_FOREST()
                   : wr_sky_patch_c(k);
            ePatch = abs(ia) >= 3 ? 0.86 : (isRiver ? 1.22 : 0.96);
            wr_m_vault_land(cPatch, e = ePatch)
                hull()
                {
                    translate(wr_cyl_pt(R + 12, a0, y0)) wr_boxc([12, segY + 8, 10]);
                    translate(wr_cyl_pt(R + 12, a1, y0)) wr_boxc([12, segY + 8, 10]);
                }
        }
    }
}
