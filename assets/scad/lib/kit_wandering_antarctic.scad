// ============================================================================
// kit_wandering_antarctic.scad — NextWandering 第二段长镜头（南极竖井）零件库
//
// 纯零件库：只含 module/function 定义，无顶层几何。命名空间前缀 "wa_"，常量一律零参 function。
// 与 kit_wandering.scad 共用材质与随机数（we_m_* / we_rnd*），场景需同时 use 两个 kit。
//
// 布局约定（SCAD 米制，x 东、y 北、z 上）见 assets/scad/source/wandering/longtake_antarctic.scad。
// 货运地图站点建筑（吊装门机、排土场、热融站、监测站、变电站、井口护栏）在第 9 节。
// 矿区机械与台地建筑共用的细节件（履带、护栏、斜梯、窗带、百叶、机房、输送带、斗轮）在第 4 节开头；
// 大量实例化的件里，材质印花只用固定 seed（每组印花参数各烘一张纹理）。
// 游戏按模块名绑定的标记件：
//   wa_cloud_anchor  局部云层锚点（kind / outer / half / inner / edge / ext / noise 写进节点 metadata）
//   wa_earth_layer   地球层根节点（R = 地球半径，1:1000），子节点是地球、晨昏光环、太阳与星空
//   wa_memorial_plaque 开场纪念碑（对焦距离按它计算）
// 竖井城与井口按扇区 × 深度带分块：每块一个节点、几何贴近节点原点（GPU 顶点是半精度浮点），
// 每块三角数留在 65535 以下。
// ============================================================================

use <kit_wandering.scad>

// ---- 色板 ----
function wa_GRANITE()  = [0.055, 0.062, 0.072]; // 纪念碑深黑磨砂花岗岩
function wa_PARKA()    = [0.025, 0.028, 0.034]; // 极地深色派克大衣
function wa_FUR()      = [0.26, 0.21, 0.16];    // 兜帽暗棕毛领
function wa_SKIN()     = [0.48, 0.36, 0.30];
function wa_MASTGREY() = [0.36, 0.39, 0.43];    // 天线桅杆冷灰重钢
function wa_RADOME()   = [0.66, 0.70, 0.74];    // 雷达罩玻璃钢面板（冷灰白）
function wa_SHAFT()    = [0.15, 0.165, 0.185];  // 竖井井壁冷钢混凝土
function wa_TERRACE()  = [0.38, 0.41, 0.45];    // 井壁环形平台（东壁受光清晰）
function wa_CRANE()    = [0.85, 0.54, 0.12];    // 井壁塔吊 / 升降轨道的醒目警示橙黄

// ---- 小工具 ----
function wa_cross(a, b) = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function wa_dot(a, b) = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
function wa_unit(v) = v / norm(v);
function wa_polar(r, a, z = 0) = [r * cos(a), r * sin(a), z];

// ============================================================================
// 0. 标记件（空几何，参数进 metadata）
// ============================================================================

// 局部云层锚点：kind = face（主峰南坡云带）/ summit（山顶云帽）/ shaft（竖井雾）/ sea（升空后的云海）
module wa_cloud_anchor(kind = "face", outer = 600, half = 200, inner = 0, edge = 200, ext = 0.02, noise = 0.004)
{
}

// 地球层根节点（局部原点 = 球心）。地球按 1:1000 建（R = 6371 m），子节点放地球、太阳与星空。
module wa_earth_layer(R = 6371)
{
    children();
}

// ============================================================================
// 1. 纪念广场
// ============================================================================

// 纪念碑（局部原点 = 底座地面中心，碑面朝 -Y）：深黑磨砂花岗岩碑身 + 右侧拼缝 + 徽章 + 铭文
module wa_memorial_plaque(collision = "none")
{
    gk_flatten()
    {
        // 矮平灰石底座（双层台阶）
        we_m_conc([0.24, 0.26, 0.29], s = 2.0)
        {
            translate([0, 0, 0.12]) we_boxc([10.4, 2.2, 0.24]);
            translate([0, 0, 0.32]) we_boxc([9.6, 1.6, 0.18]);
        }
        // 主碑身：左右两块拼接（中间偏右留一条细暗竖缝，对应原片碑面分割线）
        gk_material(wa_GRANITE(), roughness = 0.45, metalness = 0.05)
        {
            translate([-1.05, 0, 0.41 + 2.15]) we_boxc([6.8, 0.85, 4.3]);
            translate([3.52, 0, 0.41 + 2.15]) we_boxc([2.1, 0.85, 4.3]);
        }
        // 右侧竖缝内的浅灰金属收边（不发光！）
        we_m_metal([0.52, 0.55, 0.59], r = 0.45)
        {
            translate([2.41, -0.43, 0.41 + 2.15]) we_boxc([0.07, 0.04, 4.2]);
            translate([0, -0.435, 0.41 + 4.26]) we_boxc([9.1, 0.05, 0.08]);
            translate([0, -0.435, 0.41 + 0.04]) we_boxc([9.1, 0.05, 0.08]);
        }
        // 徽章：环 + 经纬内盘（浅冷灰金属）
        we_m_metal([0.52, 0.55, 0.58], r = 0.35)
            translate([-0.8, -0.435, 3.85]) rotate([90, 0, 0])
            {
                difference()
                {
                    cylinder(r = 0.44, h = 0.04, $fn = 28);
                    translate([0, 0, -0.1]) cylinder(r = 0.36, h = 0.25, $fn = 28);
                }
                cylinder(r = 0.24, h = 0.04, $fn = 20);
                for (a = [0 : 30 : 150]) rotate([0, 0, a]) we_boxc([0.66, 0.03, 0.05]);
            }
        // 纪念碑主铭文和下方的细刻线。
        we_m_metal([0.58, 0.61, 0.65], r = 0.4)
        {
            translate([-0.8, -0.435, 3.15]) rotate([90, 0, 0])
                linear_extrude(height = 0.025)
                    text("PERMANENT MEMORIAL OF THE UEG", size = 0.24, halign = "center", valign = "center");
            for (k = [0 : 5])
                translate([-0.9 + (k % 2) * 0.2, -0.435, 2.28 - k * 0.26])
                    we_boxc([5.2 - (k % 3) * 0.7, 0.02, 0.05]);
        }
        // 碑顶积雪
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0.05, 4.74]) scale([1, 1, 0.22]) we_boxc([9.1, 0.9, 0.35]);
    }
}

// X 形重钢支腿天线桅（局部原点 = 地面，h = 桅顶高度）：双交叉粗腿 + 后斜撑 + 竖桅 + 气象传感器头
module wa_antenna_mast(h = 8.5, seed = 1, collision = "none")
{
    gk_flatten()
    {
        // 两根粗槽钢交叉腿 + 后撑（厚重冷灰钢）
        we_m_plate(wa_MASTGREY(), s = 1.6, rows = 3, cols = 1, chip = 0.1, frost = 0.25, seed = seed)
        {
            we_link([-1.85, -0.30, 0], [0.95, 0.20, h * 0.88], r = 0.14, fn = 4);
            we_link([1.85, 0.30, 0], [-0.95, -0.20, h * 0.88], r = 0.14, fn = 4);
            we_link([0.15, 2.2, 0], [0, -0.05, h * 0.72], r = 0.11, fn = 4);
            // 交叉点箍件与竖直主桅杆
            translate([0, 0, h * 0.56]) we_boxc([0.75, 0.35, 0.28]);
            translate([0, 0, h * 0.40]) cylinder(r = 0.095, h = h * 0.60, $fn = 6);
            // 支腿根部法兰底座
            for (p = [[-1.85, -0.30], [1.85, 0.30], [0.15, 2.2]])
                translate([p[0], p[1], 0.15]) we_boxc([0.48, 0.48, 0.30]);
        }
        // 挂在桅上的深灰设备箱与垂缆
        we_m_plate([0.24, 0.26, 0.29], s = 0.6, rows = 1, cols = 1, seed = seed)
            translate([0.22, -0.24, h * 0.46]) we_boxc([0.50, 0.30, 0.68]);
        we_m_hose() we_link([0.22, -0.24, h * 0.46 - 0.34], [0.55, -0.7, 0], r = 0.025, fn = 4);
        // 顶部多级气象/通信传感器阵列
        we_m_metal([0.50, 0.53, 0.57], r = 0.45)
        {
            translate([0, 0, h * 0.96]) cylinder(r = 0.34, h = 0.45, $fn = 12);
            translate([0, 0, h * 0.96 + 0.45]) cylinder(r1 = 0.34, r2 = 0.14, h = 0.18, $fn = 12);
            translate([0, 0, h * 0.82]) we_boxc([1.25, 0.12, 0.12]);
            for (sx = [-0.55, 0.55])
                translate([sx, 0, h * 0.82]) cylinder(r = 0.07, h = 0.65, $fn = 8);
        }
        // 顶部细鞭状天线
        we_m_hose([0.14, 0.15, 0.16]) for (k = [-1, 1])
            translate([k * 0.22, 0.1, h * 0.96]) cylinder(r = 0.016, h = 1.4 + (k + 1) * 0.3, $fn = 4);
        // 支腿根部薄雪堆
        we_m_snow(we_SNOW(), s = 1.5)
            for (p = [[-1.85, -0.30], [1.85, 0.30], [0.15, 2.2]])
                translate([p[0], p[1], 0]) scale([1, 1, 0.26]) sphere(r = 0.52, $fn = 8);
    }
}

// 一个人（局部原点 = 双脚中间的地面，面朝 +Y）：深黑派克大衣、暗毛领兜帽或皮帽、低调胸牌
module wa_figure_body(seed = 1)
{
    hood = we_rndf(seed * 3 + 1) < 0.52;
    tall = we_rndr(seed * 3 + 2, 0.94, 1.07);
    walk = we_rndr(seed * 3 + 3, -15, 15);
    scale([tall, tall, tall])
    {
        // 腿与雪地靴
        gk_material([0.022, 0.024, 0.028], roughness = 1.0, sheen = 0.25)
            for (sx = [-1, 1])
                translate([sx * 0.11, 0, 0.08]) rotate([sx * walk, 0, 0]) cylinder(r1 = 0.085, r2 = 0.095, h = 0.78, $fn = 6);
        gk_material([0.035, 0.035, 0.038], roughness = 0.65)
            for (sx = [-1, 1]) translate([sx * 0.11, 0.04, 0.06]) we_boxc([0.13, 0.28, 0.12]);
        // 厚派克大衣
        gk_material(wa_PARKA(), roughness = 1.0, sheen = 0.35)
        {
            translate([0, 0, 0.48]) cylinder(r1 = 0.31, r2 = 0.24, h = 0.98, $fn = 9);
            translate([0, 0, 1.44]) scale([1.0, 0.78, 0.5]) sphere(r = 0.255, $fn = 9);
            for (sx = [-1, 1])
                translate([sx * 0.27, 0, 1.42]) rotate([sx * 6 - walk * 0.6, sx * -10, 0])
                    translate([0, 0, -0.6]) cylinder(r1 = 0.072, r2 = 0.098, h = 0.62, $fn = 6);
        }
        // 低调工作胸牌（贴在 +Y 胸前，不发光）
        gk_material([0.62, 0.65, 0.68], roughness = 0.5)
            translate([0.09, 0.24, 1.18]) we_boxc([0.075, 0.01, 0.105]);
        // 头
        gk_material(wa_SKIN(), roughness = 0.85, subsurface = 0.35)
            translate([0, 0.02, 1.62]) sphere(r = 0.105, $fn = 8);
        if (hood)
            gk_material(wa_FUR(), roughness = 1.0, sheen = 0.5)
                translate([0, 0.0, 1.63]) scale([1.0, 0.92, 1.1]) difference()
                {
                    sphere(r = 0.175, $fn = 10);
                    translate([0, 0.16, 0]) sphere(r = 0.11, $fn = 8);
                }
        else
            gk_material([0.04, 0.042, 0.048], roughness = 1.0, sheen = 0.3)
                translate([0, 0.01, 1.68]) cylinder(r1 = 0.125, r2 = 0.12, h = 0.12, $fn = 9);
        if (we_rndf(seed * 3 + 7) < 0.28)
            gk_material([0.03, 0.03, 0.032], roughness = 0.6)
                translate([0.33, 0.0, 0.60]) we_boxc([0.09, 0.38, 0.30]);
    }
}

// 人群（局部原点 = 广场中心）：pts = [[x, y, yaw], ...]，整群合并成一个节点
module wa_crowd(pts = [], seed = 1, collision = "none")
{
    gk_flatten()
        for (k = [0 : len(pts) - 1])
            translate([pts[k][0], pts[k][1], 0]) rotate([0, 0, pts[k][2]]) wa_figure_body(seed * 101 + k);
}

// 极地小型越野工程车（广场重卡之间的辅助小车，局部原点 = 地面中心，车头朝 +X）
module wa_polar_suv(seed = 1, collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.26, 0.28, 0.31], s = 1.2, rows = 1, cols = 2, seed = seed)
        {
            translate([0, 0, 1.05]) we_boxc([5.2, 2.2, 1.15]);
            translate([-0.4, 0, 1.95]) we_boxc([3.2, 2.05, 0.85]);
        }
        we_m_cabglass() translate([-0.35, 0, 1.98]) we_boxc([2.9, 2.08, 0.62]);
        we_m_tire() for (sx = [-1.65, 1.65], sy = [-1.05, 1.05])
            translate([sx, sy, 0.56]) rotate([90, 0, 0]) cylinder(r = 0.56, h = 0.42, center = true, $fn = 12);
    }
}

// ============================================================================
// 2. 雷达站（测地线雷达罩 + 粗壮工业立柱平台）
// ============================================================================

function wa_ico_v() = let (t = (1 + sqrt(5)) / 2)
    [[-1, t, 0], [1, t, 0], [-1, -t, 0], [1, -t, 0], [0, -1, t], [0, 1, t], [0, -1, -t], [0, 1, -t],
     [t, 0, -1], [t, 0, 1], [-t, 0, -1], [-t, 0, 1]];
function wa_ico_f() =
    [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8],
     [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]];
function wa_bary(A, B, C, i, j, f) = wa_unit(A + (B - A) * i / f + (C - A) * j / f);
function wa_orient(T) = wa_dot(wa_cross(T[1] - T[0], T[2] - T[0]), T[0] + T[1] + T[2]) > 0 ? T : [T[0], T[2], T[1]];
function wa_geo_tris(f) =
    [for (F = wa_ico_f())
        let (A = wa_ico_v()[F[0]], B = wa_ico_v()[F[1]], C = wa_ico_v()[F[2]])
            for (i = [0 : f - 1]) for (j = [0 : f - 1 - i])
                each concat(
                    [wa_orient([wa_bary(A, B, C, i, j, f), wa_bary(A, B, C, i + 1, j, f), wa_bary(A, B, C, i, j + 1, f)])],
                    (i + j < f - 1)
                        ? [wa_orient([wa_bary(A, B, C, i + 1, j, f), wa_bary(A, B, C, i + 1, j + 1, f), wa_bary(A, B, C, i, j + 1, f)])]
                        : [])];
function wa_panel_tris(f, zmin, shrink) =
    [for (T = wa_geo_tris(f))
        if ((T[0][2] + T[1][2] + T[2][2]) / 3 > zmin)
            let (c = (T[0] + T[1] + T[2]) / 3)
                [for (p = T) c + (p - c) * shrink]];

module wa_panel_shell(r, tris)
{
    polyhedron(points = [for (T = tris) each [T[0] * r, T[1] * r, T[2] * r]],
               faces = [for (k = [0 : len(tris) - 1]) [3 * k, 3 * k + 2, 3 * k + 1]]);
}

// 雷达罩（局部原点 = 球心）：测地线三角面板 + 清晰深缝 + 编号（朝西南面面向从左侧掠过的镜头）
module wa_radome(r = 18, label = "03", label_yaw = -16)
{
    gk_crease(0)
        gk_material(wa_RADOME(), roughness = 0.80, metalness = 0.0)
            wa_panel_shell(r, wa_panel_tris(6, -0.60, 0.974));
    gk_material([0.30, 0.33, 0.37], roughness = 0.92)
        sphere(r = r * 0.994, $fn = 40);
    // 编号与两行工程字（贴在面向镜头的球面上）
    gk_material([0.04, 0.045, 0.055], roughness = 0.72)
    {
        rotate([0, 0, label_yaw]) translate([0, -r * 1.005, -r * 0.14]) rotate([90, 0, 0])
            linear_extrude(height = 0.08)
                text(label, size = r * 0.24, halign = "center", valign = "center");
        rotate([0, 0, label_yaw]) translate([0, -r * 0.985, -r * 0.36]) rotate([90, 0, 0])
            for (k = [0 : 1])
                translate([0, -k * r * 0.075, 0]) linear_extrude(height = 0.06)
                    text(k == 0 ? "UEG-SPO-03" : "PS-0071", size = r * 0.045, halign = "center", valign = "center");
    }
}

// 雷达站（局部原点 = 地面中心）：粗大中央核心筒 + 8 根粗混凝土立柱 + 厚实圆台底座 + 测地线雷达罩
module wa_radome_station(r = 18, label = "03", deck = 14, label_yaw = -16, collision = "none")
{
    gk_flatten()
    {
        rd = r * 0.86;
        // 厚重立柱群与中央粗塔筒（埋深 16 m 牢牢咬进陡坡山顶）
        we_m_conc([0.40, 0.43, 0.47], s = 3.5)
        {
            // 中央巨型圆筒
            translate([0, 0, -16]) cylinder(r = rd * 0.42, h = deck + 16, $fn = 20);
            // 外圈 8 根粗方/圆柱
            for (k = [0 : 7])
                translate(wa_polar(rd * 0.90, k * 45 + 22.5, -16)) cylinder(r = 1.45, h = deck + 16, $fn = 10);
            // 双层厚重环形底座与悬挑台面
            translate([0, 0, deck - 2.2]) cylinder(r = rd + 1.8, h = 2.4, $fn = 40);
            translate([0, 0, deck + 0.2]) cylinder(r = rd + 2.6, h = 1.8, $fn = 40);
            translate([0, 0, deck * 0.48]) cylinder(r = rd * 0.94, h = 1.6, $fn = 32);
        }
        // 外圈钢梁斜撑与检修栏杆
        we_m_steel([0.26, 0.28, 0.31], s = 2.5)
        {
            for (k = [0 : 7])
            {
                a0 = k * 45 + 22.5;
                a1 = a0 + 45;
                we_link(wa_polar(rd * 0.90, a0, deck * 0.12), wa_polar(rd * 0.90, a1, deck * 0.50), r = 0.32, fn = 4);
                we_link(wa_polar(rd * 0.90, a1, deck * 0.12), wa_polar(rd * 0.90, a0, deck * 0.50), r = 0.32, fn = 4);
            }
            translate([0, 0, deck + 3.1]) difference()
            {
                cylinder(r = rd + 2.45, h = 0.14, $fn = 40);
                translate([0, 0, -1]) cylinder(r = rd + 2.25, h = 2, $fn = 40);
            }
            for (k = [0 : 35])
                translate(wa_polar(rd + 2.35, k * 10, deck + 2.0)) cylinder(r = 0.08, h = 1.15, $fn = 4);
        }
        // 平台积雪与顶部微小航标灯
        we_m_snow(we_SNOW(), s = 4.0) translate([0, 0, deck + 2.0]) cylinder(r = rd + 2.1, h = 0.45, $fn = 36);
        we_m_emit(we_LAMP_RED(), e = 24.0) translate([0, 0, deck + 2.0 + r * 1.60 + 0.3]) sphere(r = 0.45, $fn = 8);
        translate([0, 0, deck + 2.0 + r * 0.60]) wa_radome(r, label, label_yaw);
    }
}

// ============================================================================
// 3. 重型极地四旋翼运输无人机（参考 25-28.5 s 峰顶与井口上空编队）
// ============================================================================
module wa_drone(scale_k = 1.0, seed = 1, collision = "none")
{
    gk_flatten()
    scale([scale_k, scale_k, scale_k])
    {
        // 主机舱 + 底部吊挂货舱 + 起落滑撬
        we_m_plate([0.38, 0.41, 0.45], s = 1.2, rows = 2, cols = 2, seed = seed)
        {
            we_boxc([4.4, 2.4, 1.35]);
            translate([0, 0, -0.95]) we_boxc([2.6, 1.8, 0.7]);
            for (a = [42, 138, 222, 318])
                rotate([0, 0, a]) translate([2.6, 0, 0.25]) we_boxc([3.2, 0.38, 0.28]);
        }
        we_m_steel([0.20, 0.22, 0.25], s = 1.0)
        {
            for (sy = [-1.15, 1.15])
            {
                translate([0, sy, -1.55]) we_boxc([3.8, 0.14, 0.14]);
                for (sx = [-1.1, 1.1]) we_link([sx, sy * 0.8, -0.55], [sx, sy, -1.55], r = 0.08, fn = 4);
            }
            // 四个涵道旋翼护环
            for (a = [42, 138, 222, 318])
                rotate([0, 0, a]) translate([4.1, 0, 0.32]) difference()
                {
                    cylinder(r = 1.35, h = 0.38, center = true, $fn = 16);
                    cylinder(r = 1.15, h = 0.5, center = true, $fn = 16);
                }
        }
        // 半透明高速旋翼盘
        gk_material([0.14, 0.16, 0.18, 0.48], roughness = 0.4)
            for (a = [42, 138, 222, 318])
                rotate([0, 0, a]) translate([4.1, 0, 0.36]) cylinder(r = 1.12, h = 0.04, $fn = 14);
        we_m_emit(we_LAMP_RED(), e = 50.0) translate([-2.25, 0, 0.1]) sphere(r = 0.16, $fn = 6);
        we_m_emit(we_LAMP_COLD(), e = 40.0) translate([2.25, 0, -0.1]) sphere(r = 0.15, $fn = 6);
    }
}

// ============================================================================
// 4. 巨型挖掘机群（1 号双塔超级链斗机 + 2 号 V 形双臂巨机）
// ============================================================================

// 方截面格构桁架：a -> b，截面宽 w，n 节，弦杆半径 rc，腹杆半径 rw
module wa_truss(a, b, w = 6, n = 10, rc = 0.45, rw = 0.22, up = [0, 0, 1])
{
    d = b - a;
    L = norm(d);
    t = d / L;
    u0 = abs(wa_dot(wa_unit(up), t)) > 0.95 ? [1, 0, 0] : up;
    s = wa_unit(wa_cross(t, u0));
    u = wa_cross(s, t);
    cs = [s * (w / 2) + u * (w / 2), s * (-w / 2) + u * (w / 2), s * (-w / 2) + u * (-w / 2), s * (w / 2) + u * (-w / 2)];
    for (c = cs) we_link(a + c, b + c, r = rc, fn = 4);
    for (k = [0 : n - 1], q = [0 : 3])
    {
        p0 = a + d * (k / n);
        p1 = a + d * ((k + 1) / n);
        we_link(p0 + cs[q], p0 + cs[(q + 1) % 4], r = rw, fn = 4);
        we_link(p0 + cs[q], p1 + cs[(q + 1) % 4], r = rw * 0.78, fn = 4);
    }
}

// ---- 细节件：履带、栏杆、梯子、窗带、百叶、机房（矿区机械与台地建筑共用，尺度由参数给） ----

// 履带总成（局部原点 = 履带接地面中心，沿 X；L 长、W 宽、H 高）：
//   链板环带（两端绕驱动轮 / 导向轮）+ 上下两排履带板齿 + 端部包角齿，环内是履带架、支重轮、托链轮、
//   张紧油缸；两端轮毂盖刷警示黄。
module wa_crawler(L = 20, W = 6, H = 6, seed = 1)
{
    r = H / 2;
    x0 = L / 2 - r;
    np = max(8, min(34, round(2 * x0 / (H * 0.30))));
    pitch = 2 * x0 / np;
    nw = max(3, min(9, round(2 * x0 / (r * 1.15))));
    we_m_plate([0.12, 0.125, 0.135], s = max(1.6, H * 0.5), rows = 1, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
    {
        difference()
        {
            hull() for (sx = [-x0, x0]) translate([sx, 0, r]) rotate([90, 0, 0]) cylinder(r = r, h = W, center = true, $fn = 16);
            hull() for (sx = [-x0, x0]) translate([sx, 0, r]) rotate([90, 0, 0]) cylinder(r = r * 0.86, h = W + 0.2, center = true, $fn = 16);
        }
        for (i = [0 : np - 1], z = [H * 0.006, H * 0.994])
            translate([-x0 + (i + 0.5) * pitch, 0, z]) we_boxc([pitch * 0.42, W * 1.02, H * 0.045]);
        for (sx = [-1, 1], a = [-60 : 30 : 60])
            translate([sx * x0, 0, r]) rotate([0, sx * a, 0]) translate([sx * r * 0.99, 0, 0]) we_boxc([H * 0.045, W * 1.02, pitch * 0.42]);
    }
    we_m_plate([0.15, 0.16, 0.18], s = max(1.6, H * 0.6), rows = 1, cols = 3, chip = 0.12, frost = 0.06, seed = 1)
    {
        translate([0, 0, r]) we_boxc([2 * x0, W * 0.62, H * 0.42]);
        // 履带架侧面减重孔加强筋
        for (i = [1 : nw - 1], sy = [-1, 1])
            translate([-x0 + i * 2 * x0 / nw, sy * W * 0.315, r]) we_boxc([H * 0.05, H * 0.04, H * 0.40]);
    }
    we_m_metal([0.30, 0.31, 0.32], r = 0.5)
    {
        for (sx = [-x0, x0]) translate([sx, 0, r]) rotate([90, 0, 0]) cylinder(r = r * 0.8, h = W * 0.9, center = true, $fn = 14);
        for (i = [0 : nw - 1])
            translate([-x0 + (i + 0.5) * 2 * x0 / nw, 0, r * 0.38]) rotate([90, 0, 0]) cylinder(r = r * 0.26, h = W * 0.86, center = true, $fn = 10);
        for (i = [1 : 2])
            translate([-x0 + i * 2 * x0 / 3, 0, H - r * 0.32]) rotate([90, 0, 0]) cylinder(r = r * 0.16, h = W * 0.5, center = true, $fn = 8);
    }
    we_m_chrome() translate([x0 * 0.55, 0, r * 1.15]) rotate([0, 90, 0]) cylinder(r = r * 0.08, h = x0 * 0.55, center = true, $fn = 8);
    we_m_paint(we_HAZARD())
        for (sx = [-x0, x0], sy = [-1, 1])
            translate([sx, sy * W * 0.46, r]) rotate([90, 0, 0]) cylinder(r = r * 0.32, h = W * 0.04, center = true, $fn = 12);
}

// 护栏：a → b 两点之间的立柱 + 扶手 + 中横杆 + 踢脚（警示黄漆）
module wa_rail(a, b, h = 1.1, step = 2.0, c = we_HAZARD())
{
    L = norm(b - a);
    n = max(1, min(30, round(L / step)));
    we_m_paint(c)
    {
        for (i = [0 : n]) let (p = a + (b - a) * i / n) translate(p) cylinder(r = 0.045, h = h, $fn = 5);
        we_link(a + [0, 0, h], b + [0, 0, h], 0.04, 5);
        we_link(a + [0, 0, h * 0.52], b + [0, 0, h * 0.52], 0.03, 5);
    }
}

// 斜梯：a（下端）→ b（上端），宽 w：两侧槽钢梯梁 + 踏板 + 两侧扶手
module wa_stair(a, b, w = 1.0, rail = true)
{
    d = b - a;
    hz = abs(d[2]);
    n = max(3, min(40, round(hz / 0.26)));
    side = wa_unit(wa_cross(d, [0, 0, 1]) + [1e-6, 0, 0]);
    we_m_steel(we_STEELD(), s = 1.2)
    {
        for (s = [-1, 1]) we_link(a + side * s * w / 2, b + side * s * w / 2, 0.07, 4);
        for (i = [1 : n - 1])
            let (p = a + d * i / n)
                we_link(p - side * w / 2, p + side * w / 2, 0.045, 4);
    }
    if (rail)
        we_m_paint(we_HAZARD())
            for (s = [-1, 1])
                we_link(a + side * s * w / 2 + [0, 0, 1.0], b + side * s * w / 2 + [0, 0, 1.0], 0.035, 5);
}

// 一排窗（局部原点 = 窗带中心，窗面朝 -Y）：带框玻璃，lit 时部分窗透出暖光
module wa_windows(L = 12, n = 4, h = 1.2, w = 1.6, lit = true, seed = 1)
{
    we_m_metal([0.10, 0.105, 0.11], r = 0.5)
        for (i = [0 : n - 1])
            translate([-L / 2 + (i + 0.5) * L / n, 0, 0]) difference()
            {
                we_boxc([w + 0.2, 0.12, h + 0.2]);
                we_boxc([w, 0.3, h]);
            }
    we_m_glass()
        for (i = [0 : n - 1])
            if (!lit || we_rnd(seed * 31 + i, 3) != 0)
                translate([-L / 2 + (i + 0.5) * L / n, 0.02, 0]) we_boxc([w, 0.05, h]);
    if (lit)
        we_m_emit(we_LAMP_WARM(), e = 7.0)
            for (i = [0 : n - 1])
                if (we_rnd(seed * 31 + i, 3) == 0)
                    translate([-L / 2 + (i + 0.5) * L / n, 0.02, 0]) we_boxc([w, 0.05, h]);
}

// 百叶通风口（局部原点 = 中心，朝 -Y）
module wa_louvre(w = 2.0, h = 1.2)
{
    we_m_metal([0.20, 0.21, 0.23], r = 0.55)
    {
        difference() { we_boxc([w + 0.16, 0.14, h + 0.16]); we_boxc([w, 0.3, h]); }
        for (z = [-h / 2 + 0.1 : 0.2 : h / 2 - 0.05])
            translate([0, -0.02, z]) rotate([30, 0, 0]) we_boxc([w, 0.03, 0.18]);
    }
}

// 工业机房（局部原点 = 地面中心，w 沿 X、d 沿 Y、h 高）：混凝土勒脚 + 瓦楞钢墙 + 角柱 + 女儿墙与积雪屋面、
//   两长边窗带、-X 端门（雨棚 + 台阶）、+X 端百叶、屋顶空调机组 / 风帽 / 排气管、落水管
module wa_house(w = 20, d = 10, h = 7, seed = 1, lit = true, c = [0.26, 0.29, 0.33])
{
    we_m_conc(we_CONC(), s = 3.0) translate([0, 0, -1.2]) we_slab([w + 0.4, d + 0.4, 1.7]);
    we_m_cladding(c, 5.8) translate([0, 0, 0.5]) we_slab([w, d, h - 0.5]);
    we_m_plate(we_STEELD(), s = 2.0, rows = 2, cols = 1, chip = 0.1, frost = 0.12, seed = 3)
    {
        for (sx = [-1, 1], sy = [-1, 1]) translate([sx * w / 2, sy * d / 2, 0.5]) we_slab([0.42, 0.42, h + 0.1]);
        for (x = [-w / 2 + 6 : 6 : w / 2 - 3], sy = [-1, 1]) translate([x, sy * (d / 2 + 0.06), 0.5]) we_slab([0.26, 0.16, h - 0.5]);
        // 女儿墙压顶
        for (sy = [-1, 1]) translate([0, sy * d / 2, h]) we_slab([w + 0.3, 0.3, 0.55]);
        for (sx = [-1, 1]) translate([sx * w / 2, 0, h]) we_slab([0.3, d + 0.3, 0.55]);
    }
    we_m_snow(we_SNOW(), s = 3.0) translate([0, 0, h]) we_slab([w - 0.3, d - 0.3, 0.38]);
    nwin = max(1, floor(w / 4.5));
    for (sy = [-1, 1])
        translate([0, sy * (d / 2 + 0.05), h * 0.62]) rotate([0, 0, sy > 0 ? 180 : 0])
            wa_windows(L = w - 3.0, n = nwin, h = min(1.3, h * 0.2), w = 1.7, lit = lit, seed = seed + (sy > 0 ? 7 : 0));
    // 门 + 雨棚 + 台阶
    we_m_steel([0.20, 0.22, 0.25], s = 1.0)
    {
        translate([-w / 2 - 0.06, -d * 0.18, 0.5]) we_slab([0.12, 1.3, 2.3]);
        translate([-w / 2 - 0.6, -d * 0.18, 3.0]) rotate([0, 8, 0]) we_boxc([1.3, 2.1, 0.12]);
        for (k = [0 : 1]) translate([-w / 2 - 0.5 - k * 0.35, -d * 0.18, 0.18 - k * 0.2]) we_boxc([0.4 + k * 0.35, 1.6, 0.18]);
    }
    we_m_emit(we_LAMP_WARM(), e = lit ? 14.0 : 0.0) translate([-w / 2 - 0.12, -d * 0.18, 2.95]) we_boxc([0.08, 0.4, 0.14]);
    translate([w / 2 + 0.08, 0, h * 0.45]) rotate([0, 0, 90]) wa_louvre(w = min(d * 0.5, 3.0), h = min(h * 0.35, 2.0));
    // 屋顶设备
    we_m_plate([0.40, 0.42, 0.44], s = 1.2, rows = 1, cols = 2, chip = 0.05, frost = 0.08, seed = 5)
    {
        translate([w * 0.22, -d * 0.12, h + 0.38]) we_slab([2.4, 1.6, 1.1]);
        translate([-w * 0.25, d * 0.15, h + 0.38]) cylinder(r = 0.45, h = 1.0, $fn = 10);
    }
    we_m_metal([0.12, 0.12, 0.13], r = 0.5)
    {
        translate([w * 0.22, -d * 0.12 - 0.81, h + 0.93]) we_boxc([1.6, 0.04, 0.7]);
        translate([-w * 0.32, -d * 0.2, h + 0.38]) cylinder(r = 0.14, h = 2.4, $fn = 8);
        for (sx = [-1, 1]) translate([sx * (w / 2 - 0.4), -d / 2 - 0.12, 0.5]) cylinder(r = 0.07, h = h, $fn = 6);
    }
}

// 输送机皮带段：a → b（两端都在桁架顶面中心），带宽 w：黑色胶带 + 下层回程带 + 半圆防雪罩（每隔一段开窗）
//   + 一侧检修走道与护栏；托辊架隐含在罩下
module wa_belt(a, b, w = 4, hood = true, walk = 1)
{
    d = b - a;
    side = wa_unit(wa_cross(d, [0, 0, 1]) + [1e-6, 0, 0]);
    we_m_tire(1.4)
    {
        hull() { translate(a) we_boxc([0.6, w, 0.25]); translate(b) we_boxc([0.6, w, 0.25]); }
    }
    if (hood)
        we_m_corrugated([0.40, 0.42, 0.44], s = 2.0, ribs = 14, rust = 0.0, seed = 4)
            hull() { translate(a + [0, 0, 0.9]) we_boxc([0.6, w + 0.8, 1.6]); translate(b + [0, 0, 0.9]) we_boxc([0.6, w + 0.8, 1.6]); }
    if (walk != 0)
    {
        we_m_steel(we_STEELD(), s = 1.5)
            hull() { translate(a + side * walk * (w / 2 + 1.0) - [0, 0, 0.3]) we_boxc([0.6, 1.2, 0.12]);
                     translate(b + side * walk * (w / 2 + 1.0) - [0, 0, 0.3]) we_boxc([0.6, 1.2, 0.12]); }
        wa_rail(a + side * walk * (w / 2 + 1.6) - [0, 0, 0.3], b + side * walk * (w / 2 + 1.6) - [0, 0, 0.3], h = 1.1, step = 6);
    }
}

// 巨型机械立面细节：在一个 w × d × h（底面中心原点）机壳的四面挂百叶、窗带、竖肋，并在顶面挂一圈护栏
module wa_shell_detail(w, d, h, seed = 1, win = true, rail = true)
{
    // 竖向加劲肋
    we_m_plate(we_STEELD(), s = 3.0, rows = 2, cols = 1, chip = 0.1, frost = 0.12, seed = 3)
    {
        for (x = [-w / 2 + 4 : 6 : w / 2 - 2], sy = [-1, 1]) translate([x, sy * (d / 2 + 0.12), 0]) we_slab([0.4, 0.3, h]);
        for (y = [-d / 2 + 4 : 6 : d / 2 - 2], sx = [-1, 1]) translate([sx * (w / 2 + 0.12), y, 0]) we_slab([0.3, 0.4, h]);
    }
    // 百叶
    for (x = [-w / 2 + 7 : 12 : w / 2 - 4], sy = [-1, 1])
        translate([x, sy * (d / 2 + 0.2), h * 0.35]) rotate([0, 0, sy > 0 ? 180 : 0]) wa_louvre(w = 3.2, h = min(2.4, h * 0.3));
    if (win)
        for (sx = [-1, 1])
            translate([sx * (w / 2 + 0.2), 0, h * 0.72]) rotate([0, 0, sx > 0 ? 90 : -90])
                wa_windows(L = d - 4, n = max(2, floor(d / 4.5)), h = 1.3, w = 1.8, lit = true, seed = seed + (sx > 0 ? 3 : 0));
    if (rail)
    {
        wa_rail([-w / 2 + 0.3, -d / 2 + 0.3, h], [w / 2 - 0.3, -d / 2 + 0.3, h], step = 3);
        wa_rail([-w / 2 + 0.3, d / 2 - 0.3, h], [w / 2 - 0.3, d / 2 - 0.3, h], step = 3);
        wa_rail([-w / 2 + 0.3, -d / 2 + 0.3, h], [-w / 2 + 0.3, d / 2 - 0.3, h], step = 3);
        wa_rail([w / 2 - 0.3, -d / 2 + 0.3, h], [w / 2 - 0.3, d / 2 - 0.3, h], step = 3);
    }
}

// 双斗轮滚筒（局部原点 = 轮轴中心，轴沿 X；R 轮半径、n 每轮斗数）：两只轮缘 + 辐条 + 中心轮毂、
//   每轮一圈带三齿的铲斗、轮毂盖警示黄
module wa_bucket_wheels(R = 26, gap = 25, ww = 14, n = 12)
{
    for (sx = [-1, 1])
        translate([sx * gap / 2, 0, 0])
        {
            we_m_plate([0.18, 0.19, 0.21], s = 5.0, rows = 2, cols = 3, chip = 0.14, frost = 0.1, seed = sx > 0 ? 61 : 63)
            {
                rotate([0, 90, 0]) difference()
                {
                    cylinder(r = R * 0.86, h = ww, center = true, $fn = 24);
                    cylinder(r = R * 0.76, h = ww + 1, center = true, $fn = 24);
                }
                for (a = [0 : 45 : 315]) rotate([a, 0, 0]) translate([0, 0, R * 0.42]) we_boxc([ww * 0.3, 1.4, R * 0.74]);
            }
            for (k = [0 : n - 1])
                rotate([k * 360 / n, 0, 0]) translate([0, 0, R * 0.9])
                {
                    we_m_plate([0.26, 0.24, 0.20], s = 3.0, rows = 1, cols = 2, chip = 0.2, frost = 0.15, seed = 65)
                        hull()
                        {
                            translate([0, 0, -R * 0.06]) we_boxc([ww * 0.9, R * 0.22, 0.4]);
                            translate([0, R * 0.06, R * 0.08]) we_boxc([ww * 0.9, R * 0.12, 0.4]);
                        }
                    we_m_metal([0.50, 0.51, 0.52], r = 0.35)
                        for (t = [-1, 0, 1]) translate([t * ww * 0.3, -R * 0.12, R * 0.1]) rotate([-30, 0, 0]) we_boxc([0.9, 0.7, 2.0]);
                }
            we_m_paint(we_HAZARD()) rotate([0, 90, 0]) cylinder(r = R * 0.18, h = ww + 0.6, center = true, $fn = 14);
        }
    we_m_grime([0.14, 0.145, 0.155], s = 3.0) rotate([0, 90, 0]) cylinder(r = R * 0.28, h = gap + ww + 3, center = true, $fn = 16);
}

// 1 号超级履带双塔掘进机（参考 26-31.5 s 左侧巨无霸前景主机）：
//   局部原点 = 双塔主架底部地面
//   +Y = 朝向井口方向；-Y = 朝向镜头方向延伸的 320 m 超长斜履带机身与斗轮前端；+X = 向右水平伸出的长输送臂
//   主塔下两条 86 m 履带、机身下两组行走台车（履带 + 格构支腿）；主承台四面百叶 / 窗带 / 环形走道，
//   上面是带窗的控制楼；机身两只机壳挂百叶与窗带；前端双斗轮带铲斗与斗齿；侧臂与副臂上有输送带与防雪罩
module wa_mega_digger(seed = 1, tower_h = 245, body_len = 330, side_arm = 175, collision = "none")
{
    y1 = -body_len * 0.42;
    y2 = -body_len * 0.82;
    gk_flatten()
    {
        // 主塔下两条巨型履带（垫块下探到 -10 m 贴合斜坡）+ 机身下两组行走台车
        for (sx = [-26, 26])
        {
            translate([sx, 0, 0]) rotate([0, 0, 90]) wa_crawler(L = 86, W = 18, H = 18, seed = seed + 1);
            translate([sx * 0.95, y1, -4]) rotate([0, 0, 90]) wa_crawler(L = 68, W = 14, H = 14, seed = seed + 2);
            translate([sx * 0.78, y2, -7]) rotate([0, 0, 90]) wa_crawler(L = 54, W = 12, H = 12, seed = seed + 3);
        }
        we_m_plate([0.12, 0.125, 0.135], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
            for (sx = [-26, 26])
            {
                translate([sx, 0, -10]) we_slab([16, 80, 10.2]);
                translate([sx * 0.95, y1, -14]) we_slab([12, 62, 10.2]);
                translate([sx * 0.78, y2, -17]) we_slab([10, 48, 10.2]);
            }
        // 主承台（承台底 17 m、顶 39 m）+ 四面细节 + 外挑环形走道与通往地面的斜梯
        we_m_plate([0.17, 0.18, 0.20], s = 8.0, rows = 3, cols = 3, chip = 0.1, frost = 0.0, seed = seed + 4)
        {
            translate([0, -18, 17]) we_slab([64, 96, 22]);
            for (sx = [-26, 26]) translate([sx, 0, 17.5]) we_boxc([12, 30, 1.2]);
            translate([0, -18, 38.6]) we_slab([70, 102, 0.5]);
        }
        translate([0, -18, 17]) wa_shell_detail(64, 96, 22, seed = seed + 5, win = true, rail = false);
        wa_rail([-35, -69, 39.1], [35, -69, 39.1], step = 3.5);
        wa_rail([-35, 33, 39.1], [35, 33, 39.1], step = 3.5);
        for (sx = [-35, 35]) wa_rail([sx, -69, 39.1], [sx, 33, 39.1], step = 3.5);
        wa_stair([36, -40, 0.2], [36, -10, 17.0], w = 1.6);
        wa_stair([36, -10, 17.0], [36, 12, 39.0], w = 1.6);
        // 控制楼（窗带 + 门 + 屋顶机组）
        translate([0, -10, 39]) rotate([0, 0, 90]) wa_house(w = 60, d = 54, h = 19, seed = seed + 6, c = [0.24, 0.26, 0.29]);

        // 重钢巨型结构：高耸双柱门式主塔 + 超长斜向机身栈桥 + 侧向水平输送臂 + 密集拉索
        we_m_steel([0.16, 0.175, 0.195], s = 6.0)
        {
            wa_truss([-21, 0, 32], [-21, 8, tower_h], w = 18, n = 15, rc = 1.15, rw = 0.52);
            wa_truss([21, 0, 32], [21, 8, tower_h], w = 18, n = 15, rc = 1.15, rw = 0.52);
            for (zh = [tower_h * 0.36, tower_h * 0.66, tower_h - 10])
                wa_truss([-28, 4, zh], [28, 4, zh], w = 12, n = 6, rc = 0.95, rw = 0.45);
            we_link([-21, 4, tower_h * 0.36], [21, 4, tower_h * 0.66], r = 0.8, fn = 4);
            we_link([21, 4, tower_h * 0.36], [-21, 4, tower_h * 0.66], r = 0.8, fn = 4);
            we_link([-21, 6, tower_h * 0.66], [21, 8, tower_h - 10], r = 0.8, fn = 4);
            we_link([21, 6, tower_h * 0.66], [-21, 8, tower_h - 10], r = 0.8, fn = 4);

            wa_truss([-17, -25, 44], [-13, -body_len, 28], w = 16, n = 18, rc = 1.15, rw = 0.54);
            wa_truss([17, -25, 44], [13, -body_len, 28], w = 16, n = 18, rc = 1.15, rw = 0.54);
            // 行走台车格构支腿：台车顶 → 机身桁架底
            for (sx = [-1, 1])
            {
                wa_truss([sx * 24.7, y1, 10], [sx * 15.6, y1, 31], w = 6, n = 4, rc = 0.6, rw = 0.28);
                wa_truss([sx * 20.3, y2, 5], [sx * 13.4, y2, 24], w = 5, n = 4, rc = 0.55, rw = 0.26);
            }
            // 斗轮臂头：两块侧板夹住轮轴
            for (sx = [-1, 1]) hull()
            {
                translate([sx * 18, -body_len + 6, 28]) we_boxc([2.0, 12, 16]);
                translate([sx * 18, -body_len - 16, 26]) rotate([0, 90, 0]) cylinder(r = 6, h = 2.0, center = true, $fn = 12);
            }

            wa_truss([20, -body_len * 0.45, 34], [20 + side_arm, -body_len * 0.42, 46], w = 10, n = 13, rc = 0.65, rw = 0.30);
            translate([20 + side_arm, -body_len * 0.42, 24]) cylinder(r = 2.6, h = 22, $fn = 8);
            wa_truss([18, -body_len * 0.72, 26], [18 + side_arm * 0.62, -body_len * 0.70, 34], w = 7, n = 9, rc = 0.50, rw = 0.24);
            wa_truss([0, 12, 82], [0, 108, 66], w = 14, n = 7, rc = 0.85, rw = 0.40);

            for (sx = [-20, 20], f = [0.28, 0.55, 0.80, 0.98])
                we_link([sx, 8, tower_h], [sx * 0.65, -body_len * f, 36 - 18 * f + 6], r = 0.55, fn = 4);
            we_link([21, 8, tower_h], [20 + side_arm * 0.55, -body_len * 0.43, 45], r = 0.48, fn = 4);
            we_link([21, 8, tower_h], [20 + side_arm * 0.95, -body_len * 0.42, 50], r = 0.48, fn = 4);
            for (sx = [-18, 18])
                we_link([sx, 8, tower_h], [sx * 0.4, 106, 72], r = 0.55, fn = 4);
        }
        // 机身栈桥的七道门式横框
        we_m_plate([0.16, 0.17, 0.19], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
            for (k = [1 : 7])
                translate([0, -25 - (body_len - 25) * k / 8, 44 - 16 * k / 8]) we_boxc([44, 10, 15]);
        // 塔顶天车滑轮门梁（带滑轮组与检修走道）
        we_m_plate([0.21, 0.23, 0.26], s = 6.0, rows = 2, cols = 4, chip = 0.1, frost = 0.0, seed = seed + 7)
            translate([0, 8, tower_h + 1]) we_slab([68, 22, 10]);
        we_m_metal([0.30, 0.31, 0.33], r = 0.45)
            for (sx = [-24 : 8 : 24]) translate([sx, -3.4, tower_h + 2.5]) rotate([90, 0, 0]) cylinder(r = 2.4, h = 1.2, center = true, $fn = 14);
        wa_rail([-34, -3.2, tower_h + 11], [34, -3.2, tower_h + 11], step = 4);
        // 前端双斗轮
        translate([0, -body_len - 16, 26]) wa_bucket_wheels(R = 26, gap = 25, ww = 14, n = 12);
        // 输送带：侧臂、副臂、机身栈桥
        wa_belt([20, -body_len * 0.45, 39.2], [20 + side_arm, -body_len * 0.42, 51.2], w = 4.0);
        wa_belt([18, -body_len * 0.72, 29.7], [18 + side_arm * 0.62, -body_len * 0.70, 37.7], w = 3.2);
        wa_belt([0, -26, 52.2], [0, -body_len + 8, 36.2], w = 5.0, hood = true, walk = -1);
        // 配重箱与机身两只机壳
        we_m_plate([0.21, 0.23, 0.26], s = 8.0, rows = 3, cols = 3, chip = 0.1, frost = 0.0, seed = seed)
        {
            translate([0, 114, 56]) we_boxc([36, 22, 28]);
            translate([0, -body_len * 0.36, 35]) we_slab([30, 56, 18]);
            translate([0, -body_len * 0.68, 26]) we_slab([26, 48, 16]);
        }
        translate([0, -body_len * 0.36, 35]) rotate([0, 0, 90]) wa_shell_detail(56, 30, 18, seed = seed + 8);
        translate([0, -body_len * 0.68, 26]) rotate([0, 0, 90]) wa_shell_detail(48, 26, 16, seed = seed + 9);
        we_m_hazard(2.5)
            for (sx = [-1, 1]) translate([sx * 18.2, 114, 44]) we_boxc([0.3, 20, 3]);
        we_m_snow(we_SNOW(), s = 6.0)
        {
            translate([0, -body_len * 0.36, 53]) we_slab([28, 54, 0.4]);
            translate([0, -body_len * 0.68, 42]) we_slab([24, 46, 0.4]);
            translate([0, 114, 70]) we_slab([35, 21, 0.4]);
        }
        // 航空红灯与冷白作业灯
        we_m_emit(we_LAMP_RED(), e = 65.0)
        {
            for (sx = [-26, 26]) translate([sx, 8, tower_h + 12]) sphere(r = 1.2, $fn = 6);
            for (z = [90, 150, 200]) translate([26, 4, z]) sphere(r = 0.9, $fn = 6);
            translate([20 + side_arm, -body_len * 0.42, 52]) sphere(r = 1.1, $fn = 6);
        }
        we_m_emit(we_LAMP_COLD(), e = 28.0)
        {
            for (k = [1 : 4])
                translate([18, -body_len * k / 5, 36 - 16 * k / 5 + 8]) we_boxc([2.2, 1.0, 1.4]);
            for (sx = [-33, 33], y = [-66, -40, 6, 30]) translate([sx, y, 37.5]) we_boxc([1.2, 1.6, 0.8]);
        }
    }
}

// 2 号 V 形双臂巨型挖掘机（对照 28.5-34.5 s 画面中右标志性巨机）：
//   局部原点 = 履带回转底盘中心地面；整体按 arm_len 等比缩放，两根厚重格构斜塔呈紧凑 V 字冲天张开
//   + 朝右上方斜翘起的粗重采掘/配重主臂 + 侧向水平装车输送桁架臂与密集拉索。
//   两条履带 + 回转支承（滚轮圈）+ 带百叶 / 窗带 / 顶部护栏的主机房 + 控制楼 + 斜梯；
//   主臂顶端是带窗的头部机房，装车臂上有输送带与防雪罩
module wa_v_digger(seed = 2, arm_len = 140, collision = "none")
{
    s = arm_len / 195;
    gk_flatten()
    scale([s, s, s])
    {
        for (sy = [-24, 24]) translate([0, sy, -6]) wa_crawler(L = 92, W = 18, H = 20, seed = seed + 1);
        we_m_plate([0.12, 0.125, 0.135], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
            for (sy = [-24, 24]) translate([0, sy, -10]) we_slab([84, 16, 4.2]);
        // 回转支承：底座圆台 + 滚轮圈 + 齿圈
        we_m_plate([0.13, 0.14, 0.16], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
        {
            translate([0, 0, 14]) we_slab([70, 30, 2.5]);
            translate([0, 0, 16]) cylinder(r = 32, h = 6, $fn = 28);
        }
        we_m_metal([0.30, 0.31, 0.33], r = 0.45)
        {
            for (a = [0 : 15 : 345]) rotate([0, 0, a]) translate([31, 0, 23.5]) rotate([90, 0, 0]) cylinder(r = 1.5, h = 1.6, center = true, $fn = 8);
            translate([0, 0, 22]) difference() { cylinder(r = 33, h = 3.0, $fn = 28); translate([0, 0, -1]) cylinder(r = 29, h = 5, $fn = 28); }
        }
        we_m_paint(we_HAZARD()) translate([0, 0, 25]) difference() { cylinder(r = 33.2, h = 0.8, $fn = 28); translate([0, 0, -1]) cylinder(r = 32.4, h = 3, $fn = 28); }
        // 主机房 + 控制楼
        we_m_plate([0.20, 0.22, 0.25], s = 8.0, rows = 3, cols = 4, chip = 0.12, frost = 0.0, seed = seed)
            translate([0, 0, 26]) we_slab([74, 48, 24]);
        translate([0, 0, 26]) wa_shell_detail(74, 48, 24, seed = seed + 2);
        translate([-8, 0, 50]) wa_house(w = 42, d = 32, h = 14, seed = seed + 3, c = [0.25, 0.27, 0.30]);
        wa_stair([46, -30, 0.5], [46, 4, 26], w = 1.8);
        wa_stair([38.5, 4, 26], [38.5, -20, 50], w = 1.8);
        we_m_steel(we_STEELD(), s = 1.5) translate([42, -10, 25.6]) we_slab([8, 30, 0.4]);
        // V 形双巨塔 + 主工作臂 + 接地掘进走廊 + 装车输送臂 + 拉索
        we_m_steel([0.16, 0.175, 0.195], s = 5.0)
        {
            wa_truss([-11, 0, 40], [-72, 0, 174], w = 22, n = 13, rc = 1.35, rw = 0.62);
            wa_truss([ 11, 0, 40], [ 66, 0, 170], w = 22, n = 13, rc = 1.35, rw = 0.62);
            we_link([-44, 0, 108], [40, 0, 104], r = 1.3, fn = 4);
            wa_truss([16, 12, 36], [148, 86, 128], w = 24, n = 12, rc = 1.25, rw = 0.55);
            wa_truss([-18, -14, 34], [-155, -52, 16], w = 15, n = 11, rc = 0.95, rw = 0.42);
            wa_truss([24, -18, 36], [195, -44, 46], w = 12, n = 13, rc = 0.78, rw = 0.36);
            translate([195, -44, 22]) cylinder(r = 2.8, h = 24, $fn = 8);
            we_link([ 66, 0, 170], [148, 86, 134], r = 0.75, fn = 4);
            we_link([-72, 0, 174], [148, 86, 134], r = 0.65, fn = 4);
            we_link([ 66, 0, 170], [192, -43, 50], r = 0.62, fn = 4);
            we_link([-72, 0, 174], [-150, -50, 22], r = 0.68, fn = 4);
            we_link([-72, 0, 174], [ 66, 0, 170], r = 0.60, fn = 4);
            // 塔顶滑轮座
            for (p = [[-72, 0, 174], [66, 0, 170]]) translate(p) we_boxc([10, 14, 6]);
        }
        // 主臂头部机房
        we_m_plate([0.23, 0.25, 0.28], s = 6.0, rows = 2, cols = 3, frost = 0.0, seed = seed + 9)
        {
            translate([152, 88, 124]) we_slab([42, 32, 20]);
            translate([152, 88, 144]) we_slab([36, 26, 8]);
        }
        translate([152, 88, 124]) wa_shell_detail(42, 32, 20, seed = seed + 11);
        we_m_snow(we_SNOW(), s = 5.0) translate([152, 88, 152]) we_slab([35, 25, 0.5]);
        // 掘进走廊端部的斗轮（单轮）
        translate([-158, -53, 16]) rotate([0, 0, 18]) wa_bucket_wheels(R = 16, gap = 0, ww = 10, n = 10);
        // 装车臂输送带
        wa_belt([24, -18, 42.2], [195, -44, 52.2], w = 4.2);
        wa_belt([-18, -14, 41.7], [-150, -50, 23.7], w = 4.2, walk = -1);
        we_m_emit(we_LAMP_RED(), e = 58.0)
        {
            translate([-72, 0, 178]) sphere(r = 1.2, $fn = 6);
            translate([ 66, 0, 174]) sphere(r = 1.2, $fn = 6);
            translate([152, 88, 155]) sphere(r = 1.2, $fn = 6);
        }
        we_m_emit(we_LAMP_COLD(), e = 36.0)
        {
            for (k = [1 : 3])
                translate([24 + 48 * k, -18 - 6 * k, 44]) we_boxc([2.4, 1.2, 1.4]);
            for (sx = [-36, 36], sy = [-23, 23]) translate([sx, sy, 49]) we_boxc([1.4, 1.4, 1.0]);
        }
    }
}

// 移动破碎 / 装车转载塔（对照 30.0 s 1 号机与 2 号机侧臂下方的履带式重型转载站）：
//   四条履带 + 格构支腿 + 带百叶 / 窗带的破碎机房 + 顶层平台护栏与受料斗 + 斜梯 + 卸料臂输送带与溜槽
module wa_transfer_station(seed = 1, collision = "none")
{
    gk_flatten()
    {
        for (sx = [-18, 18], sy = [-14, 14]) translate([sx, sy, -1]) wa_crawler(L = 18, W = 8, H = 9, seed = seed + 1);
        we_m_plate([0.12, 0.125, 0.135], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
            for (sx = [-18, 18], sy = [-14, 14]) translate([sx, sy, -5]) we_slab([15, 7, 4.2]);
        we_m_plate([0.15, 0.16, 0.17], s = 8.0, rows = 3, cols = 4, chip = 0.05, frost = 0.0, seed = 2)
            for (sy = [-14, 14]) translate([0, sy, 6]) we_boxc([40, 3.0, 3.0]);
        we_m_steel([0.18, 0.20, 0.22], s = 4.0)
        {
            for (sx = [-16, 16], sy = [-12, 12]) wa_truss([sx, sy, 8], [sx, sy, 46], w = 6, n = 6, rc = 0.55, rw = 0.26);
            wa_truss([16, 0, 28], [62, 0, 22], w = 6, n = 6, rc = 0.45, rw = 0.22);
        }
        we_m_plate([0.24, 0.26, 0.29], s = 6.0, rows = 2, cols = 3, chip = 0.1, frost = 0.0, seed = seed)
        {
            translate([0, 0, 13]) we_slab([34, 24, 18]);
            translate([0, 0, 41.5]) we_slab([40, 30, 5]);
            // 受料斗（八棱台）+ 斗沿
            translate([0, 0, 46.5]) cylinder(r1 = 10, r2 = 16, h = 7, $fn = 8);
        }
        translate([0, 0, 13]) wa_shell_detail(34, 24, 18, seed = seed + 2, rail = false);
        we_m_metal([0.30, 0.31, 0.33], r = 0.45)
            translate([0, 0, 53.5]) difference() { cylinder(r = 16.6, h = 0.8, $fn = 8); translate([0, 0, -1]) cylinder(r = 15.6, h = 3, $fn = 8); }
        wa_rail([-19.7, -14.7, 46.5], [19.7, -14.7, 46.5], step = 2.5);
        wa_rail([-19.7, 14.7, 46.5], [19.7, 14.7, 46.5], step = 2.5);
        wa_rail([-19.7, -14.7, 46.5], [-19.7, 14.7, 46.5], step = 2.5);
        wa_stair([-26, 13, 0.3], [-17.2, 13, 13], w = 1.2);
        wa_stair([-17.2, -6, 31], [-17.2, 10, 41.5], w = 1.2, rail = true);
        we_m_steel(we_STEELD(), s = 1.5) translate([-18, 2, 30.6]) we_slab([2.2, 20, 0.4]);
        // 卸料臂输送带 + 头部溜槽
        wa_belt([19, 0, 31.2], [62, 0, 25.2], w = 3.0, walk = 1);
        we_m_plate([0.30, 0.27, 0.20], s = 2.0, rows = 1, cols = 2, chip = 0.2, frost = 0.1, seed = seed + 5)
            hull() { translate([63, 0, 24]) we_boxc([3, 3.4, 0.3]); translate([65.5, 0, 17]) we_boxc([2.2, 2.4, 0.3]); }
        we_m_hazard(1.2) translate([0, -12.2, 13.2]) we_boxc([34, 0.1, 0.5]);
        we_m_emit(we_LAMP_WARM(), e = 45.0)
            for (sx = [-18, 18]) translate([sx, -15, 24]) we_boxc([3.2, 0.8, 1.8]);
        we_m_emit(we_LAMP_RED(), e = 50.0)
            for (sx = [-18, 18]) translate([sx, 0, 49]) sphere(r = 0.9, $fn = 6);
    }
}

// 超大型露天矿山自卸卡车（对照 28-35 s 矿道上川流不息的巨型宽体矿卡，长 ~23 m、宽 ~9.4 m、高 ~9.3 m）：
//   +X 为车头前进方向，+Z 朝上。前上平台：左置驾驶室、右侧空滤与电气柜、中间散热器格栅；
//   横跨车头的斜梯从保险杠爬上平台；货斗前护檐盖过驾驶室，侧壁竖肋 + 腰筋 + 圆管斗沿，尾部上翘；
//   斗下两根举升油缸、燃油箱 / 液压油箱、排气管穿出护檐；满载时斗里是一堆错落的黑灰矿块。
//   支持 anim_route / anim_speed / anim_phase / anim_ground = "terrain" 沿矿区公路动态运转（整车一个节点）。
module wa_mine_hauler(seed = 1, loaded = true, scale_k = 1.0, anim_route = [], anim_speed = 12.0,
                      anim_phase = 0, anim_base = 14.0, anim_ground = "")
{
    cab_c = we_rnd(seed, 3) == 0 ? we_ARMOR() : (we_rnd(seed, 3) == 1 ? [0.30, 0.31, 0.32] : [0.42, 0.36, 0.20]);
    gk_flatten()
    scale([scale_k, scale_k, scale_k])
    {
        wa_mh_chassis();
        wa_mh_body(seed);
        wa_mh_deck(cab_c);
        wa_mh_lights();
        if (loaded) wa_mh_load(seed);
        for (ax = [6.6, 1.6, -3.4, -7.8], sy = [-1, 1])
            translate([ax, sy * 3.9, 2.1]) we_truck_wheel(r = 2.1, w = 1.5, side = sy, n = 12, fn = 14);
    }
}

// 底盘：箱形大梁与横梁、轴壳与轮边减速器、前保险杠（警示斜纹 + 拖钩）、举升油缸、燃油 / 液压油箱、挡泥皮
module wa_mh_chassis()
{
    we_m_plate(we_ARMORD(), s = 4.5, rows = 2, cols = 4, chip = 0.1, frost = 0.0, seed = 91)
    {
        for (sy = [-1.55, 1.55]) translate([-0.6, sy, 2.85]) we_boxc([20.4, 0.8, 1.2]);
        for (x = [-9.6, -5.6, -0.8, 4.2, 8.6]) translate([x, 0, 2.85]) we_boxc([0.6, 3.1, 0.9]);
        // 前保险杠
        translate([10.55, 0, 2.0]) gk_round_box([1.3, 8.6, 1.9], r = 0.12, segs = 1);
        // 燃油箱（左）与液压油箱（右）夹在车架外侧、两组轮之间
        translate([-0.9, -2.45, 3.0]) gk_round_box([0.75, 1.3, 1.6], r = 0.12, segs = 1);
        translate([-0.9, 2.45, 3.0]) rotate([0, 90, 0]) cylinder(r = 0.68, h = 0.75, center = true, $fn = 14);
    }
    we_m_grime([0.15, 0.15, 0.16], s = 1.8)
    {
        for (ax = [6.6, 1.6, -3.4, -7.8])
        {
            translate([ax, 0, 2.1]) rotate([90, 0, 0]) cylinder(r = 0.42, h = 6.4, center = true, $fn = 10);
            for (sy = [-1, 1]) translate([ax, sy * 2.75, 2.1]) rotate([90, 0, 0]) cylinder(r = 0.78, h = 0.7, center = true, $fn = 12);
        }
        for (ax = [-3.4, -7.8]) translate([ax, 0, 2.1]) scale([1, 0.8, 1]) sphere(r = 0.9, $fn = 10);
        // 挡泥皮
        for (sy = [-1, 1]) translate([-10.2, sy * 3.9, 1.6]) we_boxc([0.08, 1.7, 1.4]);
    }
    we_m_hazard(1.0)
    {
        translate([11.22, 0, 2.0]) we_boxc([0.05, 8.2, 0.55]);
        translate([-11.0, 0, 3.4]) we_boxc([0.08, 5.0, 0.4]);
    }
    we_m_metal([0.30, 0.31, 0.32], r = 0.45)
        for (sy = [-1, 1]) translate([11.25, sy * 1.2, 1.55]) rotate([0, 90, 0]) cylinder(r = 0.22, h = 0.4, center = true, $fn = 8);
    // 举升油缸（缸筒 + 镀铬活塞杆），斗落下时斜躺在车架两侧
    for (sy = [-1, 1])
    {
        we_m_grime([0.16, 0.16, 0.17], s = 1.0) we_link([3.4, sy * 2.15, 2.9], [5.6, sy * 2.15, 3.45], 0.3, 10);
        we_m_chrome() we_link([5.5, sy * 2.15, 3.42], [6.6, sy * 2.15, 3.75], 0.17, 8);
    }
    we_m_chrome() translate([-0.9, -2.45, 3.82]) cylinder(r = 0.14, h = 0.08, $fn = 10);
}

// 货斗：底板 + 两侧壁（外侧竖肋、腰筋、底纵梁、圆管斗沿）+ 前壁 + 盖过驾驶室的护檐（下面三道托梁）+ 上翘尾板
module wa_mh_body(seed = 1)
{
    we_m_plate([0.22, 0.23, 0.245], s = 6.0, rows = 3, cols = 4, chip = 0.1, frost = 0.0, seed = 77 + seed % 5)
    {
        // 底板（前低后高的 4° 斜底）
        translate([-2.1, 0, 4.0]) rotate([0, -4, 0]) we_boxc([18.0, 8.1, 0.4]);
        for (sy = [-1, 1])
        {
            translate([-2.2, sy * 4.05, 6.3]) we_boxc([18.2, 0.3, 4.4]);
            for (rx = [-10.0 : 2.45 : 5.0]) translate([rx, sy * 4.27, 6.2]) we_boxc([0.36, 0.34, 4.3]);
            translate([-2.2, sy * 4.3, 6.9]) we_boxc([18.2, 0.24, 0.3]);
            translate([-2.2, sy * 4.22, 4.25]) we_boxc([18.3, 0.36, 0.5]);
        }
        // 前壁 + 护檐 + 护檐托梁与侧三角板
        translate([6.9, 0, 6.9]) we_boxc([0.35, 8.4, 5.6]);
        translate([9.0, 0, 9.55]) we_boxc([4.6, 8.6, 0.32]);
        for (y = [-2.8, 0, 2.8]) translate([8.8, y, 9.2]) we_boxc([4.2, 0.24, 0.5]);
        for (sy = [-1, 1]) translate([7.6, sy * 4.2, 8.6]) rotate([0, 40, 0]) we_boxc([0.3, 0.2, 2.4]);
        // 上翘尾板
        translate([-11.25, 0, 5.3]) rotate([0, 28, 0]) we_boxc([0.35, 8.1, 3.2]);
        // 斗底铰接座
        for (sy = [-1.4, 1.4]) translate([-9.6, sy, 3.5]) we_boxc([1.0, 0.5, 0.9]);
    }
    // 斗沿圆管护边：磨亮的一圈
    we_m_plate([0.21, 0.22, 0.23], s = 1.0, rows = 1, cols = 4, chip = 0.24, frost = 0.18, seed = 34)
        for (sy = [-1, 1]) translate([-2.2, sy * 4.15, 8.55]) rotate([0, 90, 0]) cylinder(r = 0.2, h = 18.3, center = true, $fn = 8);
    // 排气管穿出护檐（斗体加热的尾气走斗内，出口在护檐左后角）
    we_m_metal([0.40, 0.40, 0.42], r = 0.45)
        for (sy = [-1, 1]) translate([7.3, sy * 3.7, 8.6]) cylinder(r = 0.2, h = 1.6, $fn = 10);
    we_m_snow(we_SNOW(), s = 2.0)
    {
        translate([9.0, 0, 9.71]) we_slab([4.4, 8.3, 0.12]);
        for (sy = [-1, 1]) translate([-2.2, sy * 4.15, 8.72]) scale([8.8, 0.18, 0.08]) sphere(r = 1, $fn = 10);
    }
}

// 前上平台：花纹钢板平台 + 三面护栏、横跨车头的斜梯、左置驾驶室（带框风挡与侧窗、雨刷、顶部空调与信标）、
//   中间散热器罩（大格栅）、右侧双空滤与电气柜、两侧后视镜
module wa_mh_deck(c)
{
    we_m_plate(we_ARMORD(), s = 1.8, rows = 2, cols = 3, chip = 0.08, frost = 0.12, seed = 95)
    {
        translate([9.2, 0, 5.15]) we_boxc([3.9, 9.0, 0.28]);
        // 散热器罩
        translate([9.25, 0, 4.0]) gk_round_box([2.4, 3.6, 2.2], r = 0.1, segs = 1);
        // 右侧电气柜
        translate([9.9, 3.1, 5.9]) gk_round_box([1.0, 1.4, 1.3], r = 0.05, segs = 1);
    }
    // 散热器格栅
    we_m_metal([0.10, 0.105, 0.11], r = 0.5)
    {
        translate([10.47, 0, 4.0]) we_boxc([0.06, 3.3, 1.9]);
        for (z = [3.15 : 0.24 : 4.85]) translate([10.52, 0, z]) we_boxc([0.08, 3.3, 0.08]);
    }
    // 驾驶室
    we_m_plate(c, s = 2.0, rows = 2, cols = 2, chip = 0.07, frost = 0.08, seed = 97)
    {
        translate([9.0, -2.75, 6.55]) gk_round_box([3.0, 2.9, 2.5], r = 0.12, segs = 2);
        translate([9.0, -2.75, 7.86]) we_boxc([3.2, 3.1, 0.16]);
    }
    we_m_glass()
    {
        translate([10.52, -2.75, 6.95]) rotate([0, -10, 0]) we_boxc([0.08, 2.5, 1.2]);
        for (sy = [-1, 1]) translate([9.05, -2.75 + sy * 1.46, 6.95]) we_boxc([2.2, 0.05, 1.0]);
    }
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
    {
        translate([10.55, -2.75, 6.95]) rotate([0, -10, 0]) difference() { we_boxc([0.12, 2.7, 1.4]); we_boxc([0.3, 2.5, 1.2]); }
        for (y = [-3.3, -2.2]) translate([10.62, y, 6.6]) rotate([0, -10, 0]) we_boxc([0.04, 1.0, 0.04]);
        // 后视镜与镜臂
        for (y = [-4.5, 4.5])
        {
            we_link([10.9, y * 0.92, 5.3], [11.3, y, 6.4], 0.05, 5);
            translate([11.3, y, 6.6]) we_boxc([0.12, 0.5, 0.9]);
        }
    }
    // 右侧双空滤
    we_m_plate([0.30, 0.31, 0.33], s = 1.0, rows = 1, cols = 2, chip = 0.06, frost = 0.2, seed = 99)
        for (x = [8.2, 9.1]) translate([x, 2.2, 5.3]) cylinder(r = 0.38, h = 1.5, $fn = 12);
    we_m_plate([0.26, 0.27, 0.29], s = 1.0, rows = 1, cols = 1, chip = 0.05, frost = 0.3, seed = 98)
        translate([8.6, -2.75, 7.94]) we_slab([1.2, 1.4, 0.45]);
    // 平台护栏（前沿 + 两侧）
    wa_rail([11.1, -4.45, 5.29], [11.1, 4.45, 5.29], h = 1.05, step = 1.8);
    for (sy = [-1, 1]) wa_rail([7.4, sy * 4.45, 5.29], [11.1, sy * 4.45, 5.29], h = 1.05, step = 1.8);
    // 横跨车头的斜梯：从右侧保险杠爬到左侧平台
    wa_stair([11.4, 3.8, 2.95], [11.4, -1.4, 5.2], w = 0.8);
}

// 灯具：保险杠与平台前沿大灯（带框）、护檐前沿琥珀示宽灯、驾驶室顶信标、车尾红灯
module wa_mh_lights()
{
    we_m_metal([0.11, 0.115, 0.12], r = 0.5)
        for (sy = [-3.3, -2.3, 2.3, 3.3]) translate([11.2, sy, 2.3]) difference() { we_boxc([0.16, 0.9, 0.7]); we_boxc([0.3, 0.74, 0.54]); }
    we_m_emit([1.0, 0.95, 0.82], e = 200.0)
    {
        for (sy = [-3.3, -2.3, 2.3, 3.3]) translate([11.22, sy, 2.3]) we_boxc([0.08, 0.74, 0.54]);
        for (sy = [-1.0, 1.0]) translate([11.13, sy, 5.65]) we_boxc([0.12, 0.8, 0.36]);
    }
    we_m_emit(we_LAMP_WARM(), e = 60.0)
    {
        for (sy = [-3.6, 0.0, 3.6]) translate([11.3, sy, 9.55]) we_boxc([0.18, 0.6, 0.3]);
        translate([8.6, -2.75, 8.6]) cylinder(r = 0.18, h = 0.3, $fn = 8);
    }
    we_m_emit(we_LAMP_RED(), e = 80.0)
        for (sy = [-3.4, 3.4]) translate([-10.95, sy, 3.85]) we_boxc([0.14, 1.0, 0.55]);
}

// 满载矿块：底层一整块平堆 + 一圈错落的棱角矿块，堆尖偏前
module wa_mh_load(seed = 1)
{
    gk_material([0.11, 0.12, 0.135], roughness = 0.96)
    {
        translate([-2.0, 0, 7.2]) scale([8.6, 3.75, 1.5]) sphere(r = 1.0, $fn = 10);
        for (k = [0 : 10])
            let (x = we_rndr(seed * 17 + k, -9.0, 5.0), y = we_rndr(seed * 17 + k + 40, -3.0, 3.0),
                 r = we_rndr(seed * 17 + k + 80, 0.8, 1.6), z = 7.9 + (1 - abs(x + 2) / 8) * 1.1)
                translate([x, y, z]) rotate([we_rndr(seed + k, 0, 90), we_rndr(seed + k + 9, 0, 90), k * 47])
                    scale([1.0, 0.8, 0.7]) sphere(r = r, $fn = 5);
    }
    we_m_snow([0.60, 0.64, 0.69], s = 2.0)
        for (k = [0 : 3])
            translate([we_rndr(seed * 5 + k, -8, 4), we_rndr(seed * 5 + k + 9, -2.5, 2.5), 8.6]) scale([1.6, 1.1, 0.25]) sphere(r = 1, $fn = 6);
}

// 3D 多车道平行车辙矿区公路带（按弧段分块，贴合地形高度，彻底还原 28-35 s 清晰平行车辙大公路！）
//   局部原点 = 弧段中点 [R, am, z_mid]；路面深灰泥岩压实雪 + 6 条平行浅灰车辙纹 + 两侧碎石雪堤 + 路边标灯
module wa_mine_road_sector(R = 2340, a0 = -120, a1 = -100, width = 42, z_mid = 650, seed = 1, collision = "none")
{
    am = (a0 + a1) / 2;
    o = wa_polar(R, am, z_mid);
    n = max(3, ceil(abs(a1 - a0) / 1.8));
    da = (a1 - a0) / n;
    gk_flatten()
    {
        // 灰暗泥雪压实矿区路基（顶面略高于台地网格，彻底消除局部断口）
        gk_material([0.36,0.38,0.40], roughness=0.94, ior=1.48) gk_texture("haul_yard",scale=12,relief=0.86)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * abs(da) / 360 + 3.6;
                translate(wa_polar(R, a, z_mid - 1.10) - o) rotate([0, 0, a]) we_boxc([width, ch, 3.6]);
            }
        // 深色重卡压实双幅轮胎暗辙带（自然粗犷泥岩质感）
        gk_material([0.235,0.25,0.27], roughness=0.55, ior=1.48) gk_texture("haul_yard",scale=12,relief=0.35)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * abs(da) / 360 + 2.8;
                for (dr = [-width * 0.32, -width * 0.16, width * 0.15, width * 0.31])
                    translate(wa_polar(R + dr, a, z_mid + 0.78) - o) rotate([0, 0, a]) we_boxc([3.8, ch * (R + dr) / R, 0.22]);
            }
        // 车辙间低对比度风吹灰雪脊（避免斑马线感）
        we_m_snow([0.41, 0.44, 0.48], s = 12)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * abs(da) / 360 + 2.6;
                for (dr = [-width * 0.42, 0, width * 0.42])
                    translate(wa_polar(R + dr, a, z_mid + 0.84) - o) rotate([0, 0, a]) we_boxc([2.2, ch * (R + dr) / R, 0.24]);
            }
        // 公路两侧推土机推起的碎石雪堤路肩
        we_m_conc([0.27, 0.29, 0.32], s = 9)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * abs(da) / 360 + 2.8;
                for (side = [-1, 1])
                    translate(wa_polar(R + side * (width * 0.5 + 3.5), a, z_mid + 0.90) - o)
                        rotate([0, 0, a]) we_boxc([7.0, ch, 2.8]);
            }
        // 路边工地标灯与照明矮柱
        we_m_emit(we_LAMP_WARM(), e = 36.0)
            for (a = [a0 + 0.8 : 2.2 : a1])
                translate(wa_polar(R - width * 0.5 - 2.2, a, z_mid + 6.0) - o) we_boxc([1.0, 1.0, 0.9]);
        we_m_steel([0.20, 0.22, 0.24], s = 3)
            for (a = [a0 + 0.8 : 2.2 : a1])
                translate(wa_polar(R - width * 0.5 - 2.2, a, z_mid + 2.6) - o) cylinder(r = 0.24, h = 6.8, center = true, $fn = 4);
    }
}

// 直线段 3D 多车道车辙矿道（供西南进场坡道与南北联络岔道铺设，局部原点 = 中点）
module wa_mine_road_straight(a, b, width = 30, collision = "none")
{
    m = (a + b) / 2;
    d = b - a;
    L = norm([d[0], d[1]]) + 4.0;
    yaw = atan2(d[1], d[0]);
    pitch = -atan2(d[2], max(1.0, norm([d[0], d[1]])));
    gk_flatten()
    rotate([0, 0, yaw]) rotate([0, pitch, 0])
    {
        gk_material([0.36,0.38,0.40], roughness=0.94, ior=1.48) gk_texture("haul_yard",scale=12,relief=0.86)
            translate([0, 0, -1.4]) we_boxc([L, width, 3.5]);
        gk_material([0.235,0.25,0.27], roughness=0.55, ior=1.48) gk_texture("haul_yard",scale=12,relief=0.35)
            for (dy = [-width * 0.26, width * 0.26])
                translate([0, dy, 0.42]) we_boxc([L, 3.4, 0.20]);
        we_m_snow([0.41, 0.44, 0.48], s = 10)
            translate([0, 0, 0.46]) we_boxc([L, 2.0, 0.22]);
        we_m_conc([0.27, 0.29, 0.32], s = 8)
            for (side = [-1, 1])
                translate([0, side * (width * 0.5 + 2.8), 0.6]) we_boxc([L, 5.5, 2.4]);
    }
}

// 露天矿区黑灰碎岩矿渣堆 / 剥离岩堆（粗犷暗岩多棱块堆叠，无圆球或白点伪影）
module wa_ore_mound(rx = 42, ry = 28, h = 14, seed = 1, collision = "none")
{
    hh = h * 0.58;
    gk_flatten()
    {
        we_m_grime([0.15, 0.165, 0.185], s = 10)
        {
            scale([rx, ry, 1.0]) translate([0, 0, -2.5])
                cylinder(r1 = 1.0, r2 = 0.52, h = hh + 2.5, $fn = 7);
            for (k = [0 : 3])
            {
                a = we_rndr(seed * 13 + k, 0, 360);
                d = we_rndr(seed * 13 + k + 5, 0.22, 0.68);
                s = we_rndr(seed * 13 + k + 9, 0.42, 0.76);
                translate([cos(a) * rx * d, sin(a) * ry * d, -2.5])
                    rotate([0, 0, a * 0.7])
                        scale([rx * s, ry * s, 1.0])
                            cylinder(r1 = 1.0, r2 = 0.44, h = hh * s + 2.5, $fn = 6);
            }
        }
    }
}

// 井口北缘 12 点钟方向的大型跨堤工业枢纽门架（对照 28.5-33.5 s 井口正对面中央宏伟建筑群）：
//   两座 90 m 混凝土塔楼（每层楼板线 + 壁柱 + 朝井口与两侧的窗带，部分亮暖灯）+ 跨堤连桥（两排窗带 + 百叶）
//   + 屋顶机组 / 通信桅杆 / 护栏 + 四根格构塔架与顶部横桁
module wa_shaft_north_gate(collision = "none")
{
    gk_flatten()
    {
        we_m_conc([0.28, 0.30, 0.34], s = 12)
        {
            for (sx = [-95, 95]) translate([sx, 0, 35]) we_boxc([56, 95, 90]);
            translate([0, 10, 78]) we_boxc([245, 68, 34]);
        }
        // 楼板线与壁柱（深色混凝土）
        we_m_conc(we_CONCD(), s = 8)
            for (sx = [-95, 95])
            {
                for (z = [9 : 9 : 72]) translate([sx, 0, z]) we_boxc([57.2, 96.2, 0.9]);
                for (x = [-27 : 9 : 27]) translate([sx + x, -47.9, -10]) we_slab([1.4, 0.8, 90]);
                for (y = [-45 : 15 : 45], ox = [-28.4, 28.4]) translate([sx + ox, y, -10]) we_slab([0.8, 1.4, 90]);
            }
        for (sx = [-95, 95], z = [13.5 : 9 : 67.5])
        {
            translate([sx, -48.3, z]) wa_windows(L = 50, n = 8, h = 2.6, w = 3.6, lit = true, seed = 7 + round(z) * 3 + (sx > 0 ? 1 : 0));
            for (ox = [-1, 1])
                translate([sx + ox * 28.3, -12, z]) rotate([0, 0, ox > 0 ? 90 : -90])
                    wa_windows(L = 60, n = 6, h = 2.6, w = 3.6, lit = true, seed = 11 + round(z) * 5 + (sx > 0 ? 2 : 0) + (ox > 0 ? 1 : 0));
        }
        for (z = [69, 84]) translate([0, -24.3, z]) wa_windows(L = 128, n = 18, h = 3.0, w = 4.6, lit = true, seed = 40 + z * 2);
        for (x = [-56 : 28 : 56]) translate([x, -24.4, 76.5]) wa_louvre(w = 8, h = 3);
        // 屋顶：机组、风帽、通信桅杆、护栏、积雪
        we_m_plate([0.36, 0.38, 0.40], s = 4.0, rows = 1, cols = 2, chip = 0.05, frost = 0.0, seed = 5)
        {
            for (sx = [-95, 95]) { translate([sx - 10, 10, 80]) we_slab([16, 22, 6]); translate([sx + 14, -20, 80]) cylinder(r = 3.5, h = 5, $fn = 12); }
            for (x = [-50 : 25 : 50]) translate([x, 14, 95]) we_slab([12, 8, 3.5]);
        }
        we_m_snow(we_SNOW(), s = 8.0)
        {
            for (sx = [-95, 95]) translate([sx, 0, 80]) we_slab([55, 94, 0.6]);
            translate([0, 10, 95]) we_slab([244, 67, 0.6]);
        }
        for (sx = [-95, 95])
        {
            wa_rail([sx - 27.5, -47, 80.6], [sx + 27.5, -47, 80.6], step = 3.5);
            we_m_steel(wa_MASTGREY(), s = 2.0) wa_truss([sx + 18, 30, 80], [sx + 18, 30, 112], w = 2.0, n = 8, rc = 0.15, rw = 0.08);
        }
        wa_rail([-122, -23.5, 95.6], [122, -23.5, 95.6], step = 4);
        we_m_steel([0.18, 0.20, 0.23], s = 8)
        {
            for (sx = [-145, -55, 55, 145])
                wa_truss([sx, -10, 80], [sx, -10, 175], w = 16, n = 8, rc = 0.9, rw = 0.4);
            wa_truss([-150, -10, 168], [150, -10, 168], w = 14, n = 14, rc = 0.85, rw = 0.38);
        }
        we_m_emit(we_LAMP_WARM(), e = 36.0)
            for (sx = [-110 : 22 : 110]) translate([sx, -26, 62]) we_boxc([6, 1.5, 2]);
        we_m_emit(we_LAMP_RED(), e = 60.0)
        {
            for (sx = [-145, -55, 55, 145]) translate([sx, -10, 180]) sphere(r = 1.8, $fn = 6);
            for (sx = [-95, 95]) translate([sx + 18, 30, 113]) sphere(r = 0.9, $fn = 6);
        }
    }
}

// 台地工棚 / 施工箱房（局部原点 = 地面中心，w 沿 X）：瓦楞钢墙工业机房（窗带、门与雨棚、百叶、屋顶机组），
//   墙脚下探 4 m 的混凝土裙边贴合坡地，门侧堆两只集装箱和一台柴油发电机
// 雪崩堆（S-1 天路）：局部 +X 沿路、+Y 横跨路面，原点在路面中心。崩下来的雪是一堆压实的方雪块：
//   中间一道棱、两头和两侧塌下去，雪块棱角朝外，夹几块冰、碎岩和折断的标杆。
//   底下垫一个切面粗的雪核，把雪块之间的缝填上；整体带碰撞，堵死车道（L 沿路长、W 横向宽、h 棱高）。
module wa_avalanche_debris(L = 24, W = 30, h = 7.5, seed = 1)
{
    n = max(18, round(L * W / 9));
    function hgt(u, v) = h * max(0, 1 - u * u) * max(0, 1 - 0.75 * v * v);
    gk_flatten()
    {
        we_m_snow([0.80, 0.83, 0.88], s = 3.0)
            translate([0, 0, -h * 0.30]) scale([L * 0.48, W * 0.46, h * 0.95]) sphere(r = 1, $fn = 9);
        we_m_snow(we_SNOW(), s = 2.2)
            for (k = [0 : n - 1])
                let (u = we_rndr(seed * 101 + k, -1, 1), v = we_rndr(seed * 103 + k, -1, 1),
                     c = we_rndr(seed * 107 + k, 0.45, 1.0) * max(0.9, h * 0.42))
                    translate([u * L * 0.5, v * W * 0.5, hgt(u, v) * 0.82 - c * 0.25])
                        rotate([we_rndr(seed * 109 + k, -30, 30), we_rndr(seed * 113 + k, -30, 30), we_rndr(seed * 127 + k, 0, 90)])
                            we_boxc([c * 1.25, c, c * 0.72]);
        we_m_ice(we_ICE(), s = 2.5)
            for (k = [0 : 5])
                let (u = we_rndr(seed * 131 + k, -0.6, 0.6), v = we_rndr(seed * 137 + k, -0.6, 0.6), c = max(0.8, h * 0.22))
                    translate([u * L * 0.5, v * W * 0.5, hgt(u, v) * 0.85])
                        rotate([we_rndr(seed * 139 + k, -40, 40), we_rndr(seed * 149 + k, -40, 40), k * 63])
                            we_boxc([c * 1.4, c, c * 0.8]);
        we_m_grime([0.13, 0.13, 0.14], s = 1.4)
            for (k = [0 : 6])
                let (u = we_rndr(seed * 151 + k, -0.9, 0.9), v = we_rndr(seed * 157 + k, -0.9, 0.9), c = max(0.5, h * 0.14))
                    translate([u * L * 0.5, v * W * 0.5, hgt(u, v) * 0.8]) rotate([k * 29, k * 41, k * 17])
                        scale([1.5 * c, 1.1 * c, 0.9 * c]) sphere(r = 1, $fn = 5);
        we_m_paint(we_TANKER())
            for (k = [0 : 2])
                let (u = we_rndr(seed * 163 + k, -0.4, 0.4), v = (k - 1) * 0.5)
                    translate([u * L * 0.5, v * W * 0.5, hgt(u, v) * 0.9])
                        rotate([we_rndr(seed * 167 + k, 50, 80), 0, k * 70]) cylinder(r = 0.07, h = 2.6, $fn = 5);
    }
}

module wa_work_hut(seed = 1, w = 22, d = 10, h = 7, collision = "none")
{
    gk_flatten()
    {
        we_m_conc(we_CONCD(), s = 3.0) translate([0, 0, -4]) we_slab([w + 0.5, d + 0.5, 3.0]);
        wa_house(w = w, d = d, h = h, seed = seed, lit = we_rnd(seed, 2) == 0,
                 c = we_rnd(seed + 1, 3) == 0 ? [0.36, 0.33, 0.27] : [0.24, 0.26, 0.29]);
        translate([-w*0.29,-d/2-0.12,h-0.81]) we_service_id(str("S-",10+we_rnd(seed,89)),3.44,1.1,we_service_color(seed));
        translate([-w*0.38,-d/2-0.44,0]) we_heat_pair(h-0.38,we_service_color(seed));
        translate([w*0.18,-d/2-0.52,0]) we_access_ladder(h+0.46);
        translate([w/2-2.5,-d/2-3.14,1.15]) we_air_intake(3.3,1.12);
        // 集装箱 ×2（门侧前方）
        for (k = [0 : 1])
            translate([-w / 2 - 4.5, d / 2 - 1.3 - k * 2.7, 0]) rotate([0, 0, 90])
                we_m_corrugated(k == 0 ? [0.42, 0.30, 0.16] : [0.25, 0.30, 0.34], s = 2.4, ribs = 20, rust = 0.0, seed = k)
                    we_slab([6.0, 2.4, 2.6]);
        we_m_snow(we_SNOW(), s = 2.0) translate([-w / 2 - 4.5, d / 2 - 2.65, 2.6]) we_slab([5.2, 5.6, 0.15]);
        // 柴油发电机组（底橇 + 机壳 + 排气管）
        we_m_plate([0.30, 0.32, 0.24], s = 1.6, rows = 1, cols = 2, chip = 0.08, frost = 0.2, seed = 4)
            translate([w / 2 - 2.5, -d / 2 - 2.2, 0]) we_slab([4.0, 1.8, 2.0]);
        we_m_metal([0.14, 0.14, 0.15], r = 0.5)
        {
            translate([w / 2 - 2.5, -d / 2 - 2.2, 0]) we_slab([4.4, 2.1, 0.25]);
            translate([w / 2 - 1.2, -d / 2 - 2.2, 2.0]) cylinder(r = 0.1, h = 1.2, $fn = 6);
            we_link([w / 2 - 2.5, -d / 2 - 1.3, 1.2], [w / 2 - 2.5, -d / 2 - 0.05, 2.8], 0.06, 5);
        }
    }
}

// ============================================================================
// 5. 竖井：宽阔井口环与高密度井壁城市（按扇区 × 深度带分块）
// ============================================================================

// 井口环的一个扇区（局部原点 = 扇区中点的井口边缘 [R, am, zt]）：
//   宽达 165 m 的雪覆盖环形堤坝大道 + 内侧多级护墙 + 向下 150 m 密集环梁与竖肋
module wa_shaft_rim_sector(R = 2000, a0 = 0, a1 = 10, zt = 660, seed = 1, collision = "none")
{
    am = (a0 + a1) / 2;
    o = wa_polar(R, am, zt);
    n = max(2, ceil((a1 - a0) / 1.0));
    da = (a1 - a0) / n;
    gk_flatten()
    {
        we_m_conc([0.28, 0.31, 0.35], s = 10)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * da / 360 + 0.8;
                // 内环混凝土井口甲板（向内延至 R-18 彻底盖严地形开口锯齿，向外延至 R+72 与 R=2088 环路平齐衔接）
                translate(wa_polar(R + 27, a, -2.5) - o) rotate([0, 0, a]) we_boxc([92, ch * (R + 27) / R, 6.2]);
                // 内侧低矮斜角井口唇沿
                translate(wa_polar(R - 15, a, 0.8) - o) rotate([0, 0, a]) we_boxc([6, ch, 2.2]);
                // 向下四道外挑环梁（井壁最上 160 m 的醒目水平层带）
                for (z = [-22, -55, -92, -132])
                    translate(wa_polar(R - 8, a, z) - o) rotate([0, 0, a]) we_boxc([18, ch, 6]);
                // 内侧竖向井壁背板
                translate(wa_polar(R + 4, a, -80) - o) rotate([0, 0, a]) we_boxc([6, ch, 168]);
            }
        // 竖向加劲钢肋
        we_m_steel([0.18, 0.20, 0.22], s = 6)
            for (a = [a0 : 2.0 : a1 - 0.01])
                translate(wa_polar(R - 7, a, -74) - o) rotate([0, 0, a]) we_boxc([16, 4.5, 148]);
        // 环堤甲板平行积雪带与车辙纹理（与外侧 R=2088 环路无缝衔接）
        we_m_snow([0.48, 0.52, 0.57], s = 10)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * da / 360 + 0.5;
                for (rr = [R + 18, R + 46])
                    translate(wa_polar(rr, a, 0.22) - o) rotate([0, 0, a]) we_boxc([16, ch * rr / R, 0.4]);
            }
        // 井口唇沿工地灯
        we_m_emit(we_LAMP_COLD(), e = 16.0)
            for (a = [a0 + 0.5 : 2.0 : a1]) translate(wa_polar(R + 0.2, a, 2.2) - o) we_boxc([0.7, 0.7, 0.5]);
        we_m_emit(we_LAMP_WARM(), e = 16.0)
            for (a = [a0 + 1.0 : 2.5 : a1]) translate(wa_polar(R - 16.5, a, -19.0) - o) we_boxc([1.0, 1.0, 0.7]);
    }
}

// 井壁城市的密集建筑盒：返回 gk_box_batch 项 [pos, rot, size]（扇区局部坐标）。
function wa_wall_buildings(R, a0, a1, z0, z1, o, count, seed) =
    [for (k = [0 : count - 1])
        let (a = we_rndr(seed * 977 + k * 5 + 1, a0, a1),
             h = we_rndr(seed * 977 + k * 5 + 2, 16, 130),
             z = we_rndr(seed * 977 + k * 5 + 3, z0 + h, z1),
             tier = we_rndf(seed * 977 + k * 5 + 5),
             dep = we_rndr(seed * 977 + k * 5 + 4, 14, 54) * (tier < 0.14 ? 2.1 : (tier < 0.35 ? 1.4 : 1.0)),
             w = we_rndr(seed * 977 + k * 5 + 6, 14, 64))
            [wa_polar(R - dep / 2 + 2, a, z - h / 2) - o, [0, 0, a], [dep, w, h]]];

// 窗光与工业照明点阵
function wa_wall_lights(R, a0, a1, z0, z1, o, count, seed, inset = 24) =
    [for (k = [0 : count - 1])
        let (a = we_rndr(seed * 613 + k * 3 + 1, a0, a1),
             z = we_rndr(seed * 613 + k * 3 + 2, z0, z1),
             dep = we_rndr(seed * 613 + k * 3 + 3, 8, inset * 2.4))
            [wa_polar(R - dep, a, z) - o, [0, 0, a], [1.1, 3.0, 1.8]]];

// 井壁城市一块（局部原点 = 扇区中点井壁 [R, am, zc]）：高密度水平环廊 + 立体楼群 + 橙色塔吊 + 灯光
module wa_shaft_wall_sector(R = 2000, a0 = 0, a1 = 10, z0 = -400, z1 = 0, detail = 1, seed = 1, collision = "none")
{
    am = (a0 + a1) / 2;
    zc = (z0 + z1) / 2;
    o = wa_polar(R, am, zc);
    n = max(2, ceil((a1 - a0) / 1.25));
    da = (a1 - a0) / n;
    ch = 2 * PI * R * da / 360 + 0.9;
    arc = 2 * PI * R * (a1 - a0) / 360;
    gk_flatten()
    {
        // 井壁深色混凝土背板
        gk_material(wa_SHAFT(), roughness = 0.95)
            gk_box_batch([for (k = [0 : n - 1]) [wa_polar(R + 4, a0 + (k + 0.5) * da, zc) - o, [0, 0, a0 + (k + 0.5) * da], [8, ch, z1 - z0]]]);
        // 密集水平环形平台（每 42 m 一道）+ 每 168 m 一道超宽外挑主结构环带（突出 38 m）
        we_m_conc(wa_TERRACE(), s = 10)
        {
            gk_box_batch([for (z = [z1 - 22 : -42 : z0 + 5], k = [0 : n - 1])
                [wa_polar(R - 11, a0 + (k + 0.5) * da, z) - o, [0, 0, a0 + (k + 0.5) * da], [22, ch, 4.0]]]);
            gk_box_batch([for (z = [z1 - 64 : -168 : z0 + 10], k = [0 : n - 1])
                [wa_polar(R - 20, a0 + (k + 0.5) * da, z) - o, [0, 0, a0 + (k + 0.5) * da], [40, ch, 7.5]]]);
        }
        // 竖向粗大支撑肋柱（形成井壁垂直工业纵深感）
        we_m_steel([0.16, 0.175, 0.195], s = 7)
            gk_box_batch([for (a = [a0 + 0.5 : 2.5 : a1]) [wa_polar(R - 9, a, zc) - o, [0, 0, a], [18, 7.5, z1 - z0]]]);
        if (detail > 0.08)
        {
            // 高密度挂壁楼宇与巨型工业平台块（沉稳冷灰钢构质感）
            we_m_facade([0.24, 0.27, 0.31], s = 16, floors = 3, bays = 4, seed = seed)
                gk_box_batch(wa_wall_buildings(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 1950 * detail), seed));
            // 清晰冷白 + 暖橙工业灯阵
            we_m_emit([0.86, 0.93, 1.0], e = 38.0)
                gk_box_batch(wa_wall_lights(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 950 * detail), seed));
            we_m_emit(we_LAMP_WARM(), e = 34.0)
                gk_box_batch(wa_wall_lights(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 2800 * detail), seed + 77));
        }
        if (detail > 0.35)
        {
            // 醒目警示橙黄塔吊与竖向/斜向升降机井道（原片井壁最具辨识度的暖色点缀）
            gk_material(wa_CRANE(), roughness = 0.55, metalness = 0.25)
                for (k = [0 : 3])
                {
                    a = we_rndr(seed * 31 + k, a0 + 0.8, a1 - 0.8);
                    z = we_rndr(seed * 31 + k + 9, z0 + 60, z1 - 20);
                    L = we_rndr(seed * 31 + k + 17, 110, 260);
                    we_link(wa_polar(R - 14, a, z) - o, wa_polar(R - 14, a + L / (2 * PI * R) * 360 * 0.5, z - L * 0.85) - o, r = 2.0, fn = 4);
                    we_link(wa_polar(R - 16, a, z) - o, wa_polar(R - 95, a, z + 10) - o, r = 1.4, fn = 4);
                }
        }
        // 主环廊边沿灯带
        we_m_emit([0.82, 0.91, 1.0], e = 15.0)
            gk_box_batch([for (z = [z1 - 64 : -168 : z0 + 10], a = [a0 + 0.4 : 1.4 : a1])
                [wa_polar(R - 40.5, a, z + 3) - o, [0, 0, a], [0.6, 3.6, 0.8]]]);
    }
}

// 竖井井底（局部原点 = 井底中心）：幽暗深渊底面 + 零星深处工地光点 + 井内悬空巡检飞行器
module wa_shaft_floor(R = 2000, seed = 3, collision = "none")
{
    gk_flatten()
    {
        gk_material([0.02, 0.026, 0.032], roughness = 0.95)
            cylinder(r = R + 20, h = 10, center = true, $fn = 48);
        we_m_emit([0.80, 0.90, 1.0], e = 40.0)
            gk_box_batch([for (k = [0 : 79])
                let (a = we_rndr(seed + k * 2, 0, 360), r = R * sqrt(we_rndf(seed + k * 2 + 1)) * 0.92)
                    [wa_polar(r, a, 8), [0, 0, 0], [8, 8, 4]]]);
    }
}

// ============================================================================
// 9. 货运地图（S-1 竖井南工区）站点建筑
//    站点位置、朝向、地坪高度来自 antarctic_layout.scad 的 WA_HAUL_SITES；本节只出几何。
//    与第一段共用的车库、仓库、装车站、加油岛、货物在 kit_wandering_haul.scad（nw_ 前缀）。
//    *_lit / 暗灯版本都包在场景的 nw_state 里，随合同完成切换。
// ============================================================================

// 井壁衬砌环片（装饰件，局部原点 = 弧段底面中点，弧凸向 +X）：
//   一块 4.2 m 长、1.8 m 宽、0.55 m 厚的预制混凝土弧片，两端带螺栓手孔，垫在木枕上。
module wa_lining_piece(seed = 1)
{
    rr = 14;
    n = 6;
    span = 17;
    we_m_conc([0.36, 0.38, 0.41], s = 2.2)
        for (k = [0 : n - 1])
            let (a = -span / 2 + (k + 0.5) * span / n)
                translate([rr * cos(a) - rr, rr * sin(a), 0.32]) rotate([0, 0, a])
                    we_slab([0.55, 2 * PI * rr * (span / n) / 360 + 0.03, 1.8]);
    we_m_steel(we_STEELD(), s = 1.0)
        for (a = [-span / 2 + 0.9, span / 2 - 0.9], z = [0.75, 1.65])
            translate([rr * cos(a) - rr + 0.3, rr * sin(a), z]) we_boxc([0.08, 0.34, 0.28]);
    we_m_wood([0.30, 0.23, 0.16], s = 0.8)
        for (sy = [-1.3, 1.3]) translate([-0.2, sy, 0]) we_slab([1.2, 0.32, 0.32]);
}

// 井口防坠护栏（局部原点 = 扇区中点 [R, am] 处的地面，一个扇区一个节点，有碰撞）：
//   新泽西式混凝土隔离墩连续成环，外侧（车道一面）贴警示条，顶部每 1° 一盏琥珀警示灯。
//   挡住从环形矿道冲向井口甲板的车；甲板本身没有碰撞，护栏以内就是 2 km 深的竖井。
module wa_rim_guard(R = 2046, a0 = -130, a1 = -122)
{
    am = (a0 + a1) / 2;
    o = wa_polar(R, am, 0);
    n = max(2, ceil((a1 - a0) / 0.5));
    da = (a1 - a0) / n;
    gk_flatten()
    {
        we_m_conc([0.40, 0.42, 0.45], s = 2.4)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * da / 360 + 0.06;
                // 两级直面：1.6 m 高的下级直面比车轮半径高一倍，车轮爬不上去
                translate(wa_polar(R, a, -1.4) - o) rotate([0, 0, a]) we_slab([1.3, ch, 3.0]);
                translate(wa_polar(R, a, 1.6) - o) rotate([0, 0, a]) we_slab([0.7, ch, 1.3]);
            }
        we_m_hazard(0.6)
            for (k = [0 : n - 1])
                translate(wa_polar(R + 0.68, a0 + (k + 0.5) * da, 0.9) - o) rotate([0, 0, a0 + (k + 0.5) * da])
                    we_boxc([0.06, 9.0, 0.72]);
        we_m_snow(we_SNOW(), s = 3.0)
            for (k = [0 : n - 1])
                let (a = a0 + (k + 0.5) * da)
                    translate(wa_polar(R, a, 2.9) - o) rotate([0, 0, a])
                        we_slab([0.8, 2 * PI * R * da / 360, 0.14]);
        we_m_emit(we_LAMP_WARM(), e = 12.0)
            for (a = [a0 + 0.5 : 1.0 : a1 - 0.01])
                translate(wa_polar(R, a, 3.04) - o) we_boxc([0.34, 0.34, 0.22]);
    }
}

// 西井口环片吊装门机（局部原点 = 吊装台地坪中心，+X 指向井心）：
//   后腿 x = 16、前腿 x = 80、两侧 y = ±16，主梁 z = 36 一直挑出到 x = 140 的井口上空。
//   井沿环形矿道（x 34..62）的矿卡从两腿之间穿过，所以门腿之间沿 X 不加任何低位斜撑。
module wa_rim_gantry(span = 32, h = 36, reach = 140)
{
    hy = span / 2;
    gk_flatten()
    {
        // 4 个门腿基础墩
        we_m_conc(we_CONCD(), s = 3.0)
            for (x = [16, 80], sy = [-1, 1])
                translate([x, sy * hy, -3.0]) we_slab([4.4, 4.4, 4.6]);
        we_m_paint(wa_CRANE())
        {
            // 箱形门腿（底部宽、顶部收）
            for (x = [16, 80], sy = [-1, 1])
                translate([x, sy * hy, 1.6]) cylinder(r1 = 1.5, r2 = 1.05, h = h - 1.6, $fn = 4);
            // 两条主梁（箱形，沿 X 挑出到井口上空）
            for (sy = [-1, 1])
                translate([(6 + reach) / 2, sy * hy, h]) we_slab([reach - 6, 2.4, 4.4]);
            // 门腿顶端横梁 + 悬臂端横梁
            for (x = [16, 80, reach - 2])
                translate([x, 0, h]) we_slab([2.6, span + 2.4, 3.2]);
            // 门腿与主梁之间的高位斜撑（只在 z > h - 8，矿卡净空不受影响）
            for (x = [16, 80], sy = [-1, 1], dx = [-1, 1])
                we_link([x, sy * hy, h - 8], [x + dx * 9, sy * hy, h + 0.4], 0.55, 4);
            // 后腿、前腿各自在 YZ 平面内的 X 形剪刀撑（不挡矿道）
            for (x = [16, 80], s = [-1, 1])
                we_link([x, -hy, 4 + (s > 0 ? 0 : 22)], [x, hy, 4 + (s > 0 ? 22 : 0)], 0.42, 4);
        }
        // 悬臂上方的桁架拉杆塔 + 拉索
        we_m_steel(we_STEELD(), s = 2.0)
        {
            for (sy = [-1, 1])
            {
                we_link([16, sy * hy, h + 4.4], [30, sy * hy * 0.6, h + 26], 0.5, 4);
                we_link([80, sy * hy, h + 4.4], [30, sy * hy * 0.6, h + 26], 0.5, 4);
            }
            we_link([30, -hy * 0.6, h + 26], [30, hy * 0.6, h + 26], 0.5, 4);
            for (sy = [-1, 1], x = [110, reach - 3])
                we_link([30, sy * hy * 0.6, h + 26], [x, sy * hy, h + 4.4], 0.12, 4);
            // 后端配重箱
            translate([4, 0, h - 5]) we_slab([6, span - 4, 5]);
        }
        // 机房（后腿上方）+ 司机室（前腿外挂在主梁下）
        we_m_corrugated([0.30, 0.33, 0.37], s = 2.4, ribs = 14, rust = 0.0, seed = 61)
        {
            translate([14, 0, h + 4.4]) we_slab([12, span - 6, 5.2]);
            translate([88, -hy + 3.4, h - 4.2]) we_slab([4.4, 3.6, 4.0]);
        }
        we_m_snow(we_SNOW(), s = 2.0)
        {
            translate([14, 0, h + 9.6]) we_slab([12.4, span - 5.6, 0.3]);
            for (sy = [-1, 1]) translate([(6 + reach) / 2, sy * hy, h + 4.4]) we_slab([reach - 6.4, 2.2, 0.18]);
        }
        // 行走小车 + 双股吊索 + 吊着的一块环片
        we_m_steel(we_STEEL(), s = 1.5)
        {
            translate([reach - 22, 0, h + 4.4]) we_slab([9, span + 1, 2.6]);
            for (sy = [-1.2, 1.2])
                translate([reach - 22, sy, 9.6]) cylinder(r = 0.07, h = h - 9.6, $fn = 4);
            translate([reach - 22, 0, 8.6]) we_boxc([1.8, 3.4, 1.6]);
        }
        translate([reach - 22 + 2.0, 0, 3.6]) wa_lining_piece(seed = 3);
        we_m_hazard(0.6)
            for (x = [16, 80], sy = [-1, 1])
                translate([x, sy * hy, 2.2]) cylinder(r = 1.58, h = 1.2, $fn = 4);
        // 常亮的航空障碍灯（主梁四角）
        we_m_emit(we_LAMP_RED(), e = 18.0)
            for (x = [8, reach - 1], sy = [-1, 1])
                translate([x, sy * hy, h + 4.6]) sphere(r = 0.35, $fn = 6);
    }
}

// 吊装台开工后的状态：主梁下 6 盏投光灯照亮井口、悬臂端黄色频闪，台边码着下一环的环片
module wa_rim_gantry_lit(span = 32, h = 36, reach = 140)
{
    hy = span / 2;
    gk_flatten()
    {
        for (x = [40, 70, 100, 125], sy = [-1, 1])
            translate([x, sy * (hy - 1.8), h - 0.4]) rotate([0, 90, 0])
                we_flood_lamp(w = 1.1, h = 0.6, depth = 0.4, c = we_LAMP_COLD(), e = 30.0);
        we_m_emit(we_LAMP_WARM(), e = 26.0)
            for (sy = [-1, 1]) translate([reach + 0.6, sy * hy, h + 1.8]) we_boxc([0.6, 0.9, 0.9]);
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            translate([88 - 2.25, -hy + 3.4, h - 2.2]) we_boxc([0.05, 2.8, 1.6]);
        for (sy = [-1, 1], k = [0 : 2])
            translate([6, sy * 25, k * 1.85]) rotate([0, 0, 0]) wa_lining_piece(seed = k + 7);
    }
}

// 东台地排土场（局部原点 = 卸渣位中心，+X = 倒车卸渣方向）：
//   x = 22 处一道 1.8 m 高的渣土挡车埂（有碰撞，满载冲不过去），埂外是越堆越高的黑灰渣山。
module wa_spoil_dump(seed = 5)
{
    gk_flatten()
    {
        we_m_grime([0.16, 0.17, 0.19], s = 6.0)
        {
            // 挡车埂：两层错台梯形土埂
            for (k = [0 : 7])
                translate([22, -16 + k * 4.6, -0.6]) rotate([0, 0, we_rndr(seed + k, -4, 4)])
                    hull()
                    {
                        we_slab([3.6, 4.8, 0.4]);
                        translate([0.4, 0, 0]) we_slab([1.3, 4.0, 2.4]);
                    }
            // 渣山：一车车倒出来的扁平渣堆连成一片，靠埂一侧低、往外越堆越高
            for (k = [0 : 13])
                let (x = 34 + we_rndr(seed * 7 + k, 0, 34), y = we_rndr(seed * 7 + k + 30, -30, 30),
                     r = we_rndr(seed * 7 + k + 60, 7, 14), hh = 1.6 + (x - 34) * 0.09 + we_rndr(seed * 7 + k + 90, 0, 1.6))
                    translate([x, y, -2.5]) rotate([0, 0, k * 37])
                        scale([1.0, we_rndr(seed + k + 120, 0.6, 1.0), 1]) cylinder(r1 = r, r2 = r * 0.55, h = hh + 2.5, $fn = 9);
        }
        // 卸渣位导向标线 + 埂前警示桩
        we_m_hazard(0.6)
        {
            for (sy = [-1, 1]) translate([8, sy * 6.5, 0.02]) we_boxc([22, 0.5, 0.04]);
            for (y = [-14 : 7 : 14]) translate([19.4, y, 0]) cylinder(r = 0.18, h = 1.6, $fn = 6);
        }
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            for (y = [-14 : 7 : 14]) translate([19.4, y, 1.6]) sphere(r = 0.2, $fn = 6);
    }
}

// 热融站（局部原点 = 卸管位中心，+X = 站点朝向，+Y 侧是锅炉房，管廊再往 +Y 通向井口）：
//   锅炉房 + 两座保温热水罐 + 烟囱 + 沿 +Y 架空的保温管廊；管廊 y = 62..70 处冻裂断开。
module wa_thaw_station()
{
    gk_flatten()
    {
        // Standby boiler house: the glazing stays dark until the bypass is repaired.
        we_m_conc(we_CONC(),s=4.6) translate([0,32,-0.5]) we_slab([22,13,2.0]);
        we_m_cladding([0.28,0.34,0.37],6.8) translate([0,32,1.5]) we_slab([21.4,12.4,8.5]);
        we_m_snow() translate([0,32,10]) we_slab([22.2,13.2,0.4]);
        for (x=[-7,0,7])
        {
            translate([x,25.72,7.4]) we_shift_windows(5.6,3,x+19,1.8,false);
            translate([x,25.51,2.47]) we_air_intake(4.48,3.45,11);
        }
        for (x=[-10.5,-3.5,3.5,10.5])
        {
            we_m_cladding(we_STEELD()) translate([x,25.55,0]) we_slab([0.79,0.65,10.4]);
            translate([x,24.94,0]) we_heat_pair(9.32,[0.61,0.19,0.06]);
        }
        translate([0,25.54,5.13]) we_service_id("HT-04",5.2,1.31,[0.61,0.19,0.06]);
        for (i=[-1,1])
        {
            translate([10.71*i,30,0]) rotate([0,0,i*90]) we_airlock([0.61,0.19,0.06]);
            translate([6*i,36,10])
            {
                we_m_heat(4.0) cylinder(r1=1.0,r2=0.8,h=12,$fn=12);
                we_m_grime() for (z=[0.45:2.8:12]) translate([0,0,z]) cylinder(r=1.12-0.016*z,h=0.19,$fn=12);
                we_m_cladding([0.61,0.19,0.06]) translate([0,0,9]) cylinder(r=0.886,h=1.34,$fn=12);
                translate([0,-1.31,0.4]) we_access_ladder(11.6);
            }
            translate([20*i,32,0]) we_tank_service(5.2,13,i<0 ? [0.65,0.20,0.07] : [0.11,0.34,0.43],i<0 ? "H1" : "R1");
            we_m_metal(r=0.39) for (z=[3.6,8.1])
            {
                we_link([i*10.6,34,z],[i*15.8,34,z],0.39,12);
                for (x=[11.12,14.55]) translate([i*x,34,z]) rotate([0,90,0]) cylinder(r=0.52,h=0.17,$fn=12);
            }
        }
        // 保温热水罐
        we_m_plate([0.55, 0.57, 0.60], s = 3.0, rows = 3, cols = 2, frost = 0.0, seed = 72)
            for (sx = [-20, 20]) translate([sx, 32, 0]) cylinder(r = 5.2, h = 13, $fn = 16);
        we_m_snow(we_SNOW(), s = 2.0)
            for (sx = [-20, 20]) translate([sx, 32, 13]) cylinder(r1 = 5.3, r2 = 2.0, h = 1.4, $fn = 16);
        // 管廊：T 形支架 + 两根保温管（y 62..70 断开）
        we_m_steel(we_STEELD(), s = 1.5)
            for (y = [42 : 8 : 118])
            {
                translate([0, y, 0]) cylinder(r = 0.22, h = 5.0, $fn = 6);
                translate([0, y, 5.0]) we_boxc([4.0, 0.3, 0.3]);
            }
        we_m_plate([0.62, 0.63, 0.65], s = 2.0, rows = 1, cols = 6, frost = 0.0, seed = 73)
            for (sx = [-1.0, 1.0], seg = [[38.5, 62], [70, 120]])
                translate([sx, (seg[0] + seg[1]) / 2, 5.75]) rotate([90, 0, 0])
                    cylinder(r = 0.55, h = seg[1] - seg[0], center = true, $fn = 10);
        we_m_hazard(0.6)
            for (sx = [-1.0, 1.0], y = [62, 70]) translate([sx, y, 5.75]) rotate([90, 0, 0]) cylinder(r = 0.68, h = 0.4, center = true, $fn = 10);
    }
}

// 热融站断管处的冻胀冰瘤（合同完成前）
module wa_thaw_burst()
{
    gk_flatten()
        we_m_ice([0.70, 0.80, 0.88], s = 2.0)
            for (k = [0 : 6])
                translate([we_rndr(800 + k, -2.2, 2.2), we_rndr(810 + k, 61, 71), 0])
                    scale([1.0, 1.0, we_rndr(820 + k, 1.6, 3.4)]) sphere(r = we_rndr(830 + k, 0.7, 1.5), $fn = 7);
}

// 热融站复供：补上断管、烟囱冒汽、窗与管法兰亮灯
module wa_thaw_lit()
{
    gk_flatten()
    {
        we_m_plate([0.62, 0.63, 0.65], s = 2.0, rows = 1, cols = 2, frost = 0.0, seed = 74)
            for (sx = [-1.0, 1.0]) translate([sx, 66, 5.75]) rotate([90, 0, 0]) cylinder(r = 0.55, h = 8.2, center = true, $fn = 10);
        for (x=[-6,6]) translate([x,36,22]) we_boiler_vent(x+13);
        we_m_emit(we_LAMP_WARM(), e = 3.2)
        {
            for (x=[-7,0,7], k=[-1,0,1], j=[-1,1])
                translate([x+k*1.867+j*0.44,25.41,7.34]) we_boxc([0.73,0.04,0.73]);
            for (y = [46 : 16 : 118]) translate([0, y, 5.75]) rotate([90, 0, 0]) cylinder(r = 1.4, h = 0.16, center = true, $fn = 10);
        }
    }
}

// 东北井壁监测站（局部原点 = 卸货位中心，+Y 指向井口）：
//   22 m 格构监测塔 + 顶部全站仪棱镜平台 + 仪器方舱；完成后塔顶激光束射向井壁测点。
module wa_survey_post(h = 22)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.0) translate([0, 22, -0.6]) we_slab([5.0, 5.0, 1.2]);
        we_m_paint(wa_MASTGREY())
        {
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([sx * 2.0, 22 + sy * 2.0, 0.6], [sx * 0.7, 22 + sy * 0.7, h], 0.16, 4);
            for (z = [3 : 4 : h - 1], s = [-1, 1])
            {
                w = 2.0 - 1.3 * z / h;
                we_link([-w, 22 + s * w, z], [w, 22 + s * w, z], 0.08, 4);
                we_link([s * w, 22 - w, z], [s * w, 22 + w, z], 0.08, 4);
            }
            translate([0, 22, h]) we_slab([3.2, 3.2, 0.3]);
        }
        we_m_steel(we_STEELD(), s = 1.0)
        {
            translate([0, 22, h + 0.3]) cylinder(r = 0.35, h = 1.2, $fn = 8);
            translate([0, 22, h + 1.5]) we_boxc([0.8, 0.6, 0.7]);
        }
        we_m_chrome() for (sx = [-1.1, 1.1]) translate([sx, 23.4, h + 0.9]) sphere(r = 0.28, $fn = 8);
        translate([-12,18.7,1.5]) we_shift_windows(3.6,3,14,1.03,false);
        translate([-12,18.57,0.56]) we_service_id("OBS",2.04,0.62,we_STEELD());
        translate([-9,20,1.3]) rotate([0,0,90]) we_air_intake(1.69,1.52);
        we_m_metal(r=0.43) for (i=[-1,1]) translate([-12+2.8*i,18.65,0]) we_slab([0.23,0.24,2.7]);
        // 仪器方舱
        we_m_plate([0.56, 0.52, 0.30], s = 2.5, rows = 2, cols = 3, frost = 0.0, seed = 81)
            translate([-12, 20, 0]) we_slab([6.0, 2.5, 2.7]);
        we_m_snow(we_SNOW(), s = 2.0) translate([-12, 20, 2.7]) we_slab([6.2, 2.7, 0.25]);
        we_m_emit(we_LAMP_RED(), e = 14.0) translate([0, 22, h + 2.1]) sphere(r = 0.25, $fn = 6);
    }
}

module wa_survey_lit(h = 22)
{
    gk_flatten()
    {
        we_m_emit([0.30, 1.00, 0.45], e = 22.0)
            for (a = [-24, 0, 24])
                translate([0, 22, h + 1.5]) rotate([0, 0, a]) rotate([-90 - 3.5, 0, 0]) cylinder(r = 0.05, h = 160, $fn = 4);
        we_m_emit(we_LAMP_COLD(), e = 2.5)
            for (x=[-1.2,0,1.2],j=[-1,1]) translate([-12+x+j*0.28,18.40,1.47]) we_boxc([0.46,0.05,0.46]);
        we_m_emit(we_FLINT_GLW(), e = 18.0) translate([0, 22, h + 1.86]) we_boxc([0.82, 0.62, 0.12]);
    }
}

// 东井口变电站（局部原点 = 卸货位中心，+Y 指向井口）：
//   围栏变电站场地：两座变压器基础（一座上是烧毁的旧主变）、门形出线构架、电缆沟通向井口。
module wa_substation()
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.6)
        {
            translate([0, 28, -0.6]) we_slab([34, 20, 0.9]);
            for (sx = [-7, 7]) translate([sx, 28, 0.3]) we_slab([6.4, 4.6, 0.7]);
            translate([0, 52, -0.2]) we_slab([1.6, 28, 0.5]);
        }
        // 围栏
        we_m_steel(we_STEELD(), s = 1.0)
        {
            for (x = [-17 : 4.25 : 17]) for (y = [18, 38]) translate([x, y, 0]) cylinder(r = 0.07, h = 2.6, $fn = 4);
            for (y = [20 : 4.5 : 37]) for (x = [-17, 17]) translate([x, y, 0]) cylinder(r = 0.07, h = 2.6, $fn = 4);
            for (y = [18, 38], z = [0.9, 1.8, 2.5]) translate([0, y, z]) we_boxc([34, 0.04, 0.05]);
            for (x = [-17, 17], z = [0.9, 1.8, 2.5]) translate([x, 28, z]) we_boxc([0.04, 20, 0.05]);
        }
        // 门形出线构架
        we_m_paint(wa_MASTGREY())
        {
            for (sx = [-12, 12]) translate([sx, 35, 0]) cylinder(r = 0.35, h = 13, $fn = 6);
            translate([0, 35, 13]) we_boxc([25, 0.5, 0.6]);
        }
        we_m_metal([0.62, 0.48, 0.30], r = 0.5)
            for (sx = [-8, 0, 8]) translate([sx, 35, 11.4]) cylinder(r = 0.22, h = 1.3, $fn = 8);
        for (i=[-1,1])
        {
            translate([i*7,17.92,1.56]) we_service_id(i<0 ? "E-01" : "E-02",3.12,1.29,i<0 ? [0.46,0.15,0.08] : [0.12,0.34,0.36]);
            we_m_grime()
            {
                we_link([i*12,35,8.5],[i*8,35,13],0.19,5);
                we_link([i*12,35,6],[i*12,31,0.3],0.22,5);
            }
            translate([i*13.4,24,0.30])
            {
                we_m_cladding(we_ARMOR()) we_slab([3.05,2.6,3.7]);
                translate([0,-1.32,2.25]) we_air_intake(2.52,1.64);
                we_m_snow() translate([0,0,3.7]) we_slab([3.2,2.78,0.18]);
            }
        }
        for (i=[-1,0,1])
        {
            translate([i*8,35,11.36]) we_porcelain();
            translate([-7+i*1.33,28,4.16]) rotate([0,i*29,0]) we_porcelain(i==0 ? 0.69 : 1.05);
            we_m_hose() we_link([-7+i*1.3,26.2,3.9],[-6+i*1.6,24,0.34],0.095,6);
        }
        // 烧毁的旧主变（-7 号基础）：焦黑箱体 + 熏黑的散热片
        we_m_grime([0.05, 0.05, 0.055], s = 1.5)
        {
            translate([-7, 28, 1.0]) we_slab([4.6, 2.8, 3.2]);
            for (i=[-6:6],sy=[-1,1])
                translate([-7+i*0.30,28+sy*1.72,2.45]) rotate([0,i*1.6,0]) we_boxc([0.12,0.82,2.5]);
        }
    }
}

// 变电站复电：新主变就位（+7 号基础）、指示灯亮
module wa_substation_lit()
{
    gk_flatten()
    {
        we_m_plate([0.38, 0.44, 0.40], s = 2.0, rows = 2, cols = 2, frost = 0.0, seed = 91)
        {
            translate([7, 28, 1.0]) we_slab([4.6, 2.8, 3.4]);
            for (i=[-6:6],sy=[-1,1])
                translate([7+i*0.30,28+sy*1.72,2.45]) we_boxc([0.12,0.82,2.6]);
        }
        for (i=[-1,0,1])
        {
            translate([7+i*1.32,28,4.4]) we_porcelain();
            we_m_hose()
            {
                we_link([7+i*1.32,28,5.8],[6+4*i,31,7.5],0.085,6);
                we_link([6+4*i,31,7.5],[8*i,35,11.4],0.085,6);
            }
        }
        we_m_cladding([0.12,0.34,0.36]) translate([7,26.31,3.96]) we_boxc([4.22,0.56,0.47]);
        we_m_emit([0.30, 1.00, 0.45], e = 16.0)
            translate([7, 25.99, 3.96]) we_boxc([1.4, 0.06, 0.3]);
    }
}

// 井沿照明塔（局部原点 = 塔基地面）：24 m 格构塔 + 顶部 4 盏投光灯朝 +X（井心）；
//   lit = false 是停电时的暗灯版本。
module wa_flood_mast(h = 24, lit = true)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 2.0) translate([0, 0, -0.6]) we_slab([3.0, 3.0, 1.2]);
        we_m_paint(wa_MASTGREY())
        {
            for (sx = [-1, 1], sy = [-1, 1])
                we_link([sx * 1.2, sy * 1.2, 0.6], [sx * 0.5, sy * 0.5, h], 0.12, 4);
            for (z = [3 : 3.5 : h - 1], s = [-1, 1])
            {
                w = 1.2 - 0.7 * z / h;
                we_link([-w, s * w, z], [w, s * w, z], 0.06, 4);
                we_link([s * w, -w, z], [s * w, w, z], 0.06, 4);
            }
            translate([0, 0, h]) we_slab([1.6, 4.6, 0.25]);
        }
        for (sy = [-1.7, -0.6, 0.6, 1.7])
            translate([0.6, sy, h + 0.8]) rotate([0, 0, 0]) rotate([0, 28, 0])
                we_flood_lamp(w = 0.9, h = 0.55, depth = 0.35, c = we_LAMP_COLD(), e = lit ? 32.0 : 0.15);
        we_m_emit(we_LAMP_RED(), e = lit ? 14.0 : 0.0) translate([0, 0, h + 1.6]) sphere(r = 0.2, $fn = 6);
    }
}
