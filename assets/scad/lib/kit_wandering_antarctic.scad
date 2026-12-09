// ============================================================================
// kit_wandering_antarctic.scad — NextWandering 第二段长镜头（南极竖井）零件库
//
// 纯零件库：只含 module/function 定义，无顶层几何。命名空间前缀 "wa_"，常量一律零参 function。
// 与 kit_wandering.scad 共用材质与随机数（we_m_* / we_rnd*），场景需同时 use 两个 kit。
//
// 布局约定（SCAD 米制，x 东、y 北、z 上）见 assets/scad/source/wandering/longtake_antarctic.scad。
// 游戏按模块名绑定的标记件：
//   wa_cloud_anchor  局部云层锚点（kind / outer / half / inner / edge / ext / noise 写进节点 metadata）
//   wa_earth_layer   地球层根节点（R = 地球半径，1:1000），子节点是地球、晨昏光环、太阳与星空
//   wa_memorial_plaque 开场纪念碑（对焦距离按它计算）
// 竖井城与井口按扇区 × 深度带分块：每块一个节点、几何贴近节点原点（GPU 顶点是半精度浮点），
// 每块三角数留在 65535 以下。
// ============================================================================

use <kit_wandering.scad>

// ---- 色板 ----
function wa_GRANITE()  = [0.045, 0.05, 0.058];  // 纪念碑抛光黑花岗岩
function wa_PARKA()    = [0.035, 0.038, 0.045]; // 极地深色派克大衣
function wa_FUR()      = [0.42, 0.34, 0.24];    // 兜帽毛领
function wa_SKIN()     = [0.56, 0.42, 0.34];
function wa_MASTGREY() = [0.50, 0.52, 0.55];    // 天线桅杆浅灰漆
function wa_RADOME()   = [0.74, 0.77, 0.80];    // 雷达罩玻璃钢面板
function wa_SHAFT()    = [0.11, 0.12, 0.135];   // 竖井井壁深色混凝土
function wa_TERRACE()  = [0.30, 0.32, 0.35];    // 井壁环形平台
function wa_CRANE()    = [0.62, 0.44, 0.10];    // 井壁塔吊 / 升降轨道的警示黄

// ---- 小工具 ----
function wa_cross(a, b) = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function wa_dot(a, b) = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
function wa_unit(v) = v / norm(v);
function wa_polar(r, a, z = 0) = [r * cos(a), r * sin(a), z];

// ============================================================================
// 0. 标记件（空几何，参数进 metadata）
// ============================================================================

// 局部云层锚点：kind = face（主峰南坡云带）/ summit（山顶云帽）/ shaft（竖井雾）/ sea（升空后的云海）
//   outer / half：圆柱云层半径与半高；inner：中心空洞半径；edge：边缘羽化宽度；ext：消光系数；noise：噪声频率
module wa_cloud_anchor(kind = "face", outer = 600, half = 200, inner = 0, edge = 200, ext = 0.02, noise = 0.004)
{
}

// 地球层根节点（局部原点 = 球心）。地球按 1:1000 建（R = 6371 m），子节点放地球、光环、太阳与星空。
module wa_earth_layer(R = 6371)
{
    children();
}

// ============================================================================
// 1. 纪念广场
// ============================================================================

// 纪念碑（局部原点 = 底座地面中心，碑面朝 -Y）：抛光黑花岗岩碑身 + 钢框 + 徽章 + 刻字 + 右侧白色立条
module wa_memorial_plaque(collision = "none")
{
    gk_flatten()
    {
        gk_material(wa_GRANITE(), roughness = 0.32, metalness = 0.0)
        {
            translate([0, 0, 0.25]) we_boxc([12.4, 2.6, 0.5]);
            translate([0, 0, 0.62]) we_boxc([11.6, 1.9, 0.26]);
            translate([0, 0, 0.75 + 2.25]) we_boxc([10.0, 0.9, 4.5]);
        }
        // 碑面不锈钢细框与顶檐
        we_m_metal([0.62, 0.63, 0.65], r = 0.3)
        {
            translate([0, -0.47, 0.75 + 4.5 - 0.06]) we_boxc([10.04, 0.06, 0.12]);
            translate([0, -0.47, 0.75 + 0.06]) we_boxc([10.04, 0.06, 0.12]);
            for (sx = [-1, 1]) translate([sx * 4.96, -0.47, 3.0]) we_boxc([0.08, 0.06, 4.5]);
            translate([0, 0, 5.28]) we_boxc([10.3, 1.05, 0.08]);
        }
        // 徽章：环 + 内盘（银色金属）
        we_m_metal([0.70, 0.71, 0.73], r = 0.25)
            translate([-1.2, -0.46, 4.45]) rotate([90, 0, 0])
            {
                difference()
                {
                    cylinder(r = 0.42, h = 0.05, $fn = 32);
                    translate([0, 0, -0.1]) cylinder(r = 0.34, h = 0.3, $fn = 32);
                }
                cylinder(r = 0.22, h = 0.05, $fn = 24);
                for (a = [0 : 30 : 150]) rotate([0, 0, a]) we_boxc([0.62, 0.03, 0.06]);
            }
        // 刻字：标题与碑文行（原创铭文）
        we_m_metal([0.78, 0.79, 0.80], r = 0.35)
        {
            translate([0.35, -0.46, 4.45]) rotate([90, 0, 0])
                linear_extrude(height = 0.03)
                    text("SOUTHERN ENGINE ARRAY", size = 0.26, halign = "center", valign = "center");
            translate([0, -0.46, 3.95]) rotate([90, 0, 0])
                linear_extrude(height = 0.03)
                    text("SHAFT 03 - FOUNDATION STONE", size = 0.18, halign = "center", valign = "center");
            for (k = [0 : 6])
                translate([-0.6 + (k % 2) * 0.3, -0.465, 3.45 - k * 0.32])
                    we_boxc([6.6 - (k % 3) * 0.9, 0.02, 0.06]);
            for (k = [0 : 1])
                translate([2.6, -0.465, 1.6 - k * 0.3]) we_boxc([2.4, 0.02, 0.06]);
        }
        // 右侧白色立条（发光灯带）
        we_m_emit([0.92, 0.95, 1.0], e = 4.0)
            translate([4.55, -0.47, 3.0]) we_boxc([0.16, 0.05, 3.9]);
        // 碑顶积雪
        we_m_snow(we_SNOW(), s = 2.0)
            translate([0, 0.05, 5.36]) scale([1, 1, 0.25]) we_boxc([10.1, 0.95, 0.4]);
    }
}

// X 形支腿天线桅（局部原点 = 地面，h = 桅顶高度）：两根交叉斜腿 + 后撑 + 竖桅 + 传感器头 + 鞭状天线
module wa_antenna_mast(h = 8.5, seed = 1, collision = "none")
{
    gk_flatten()
    {
        we_m_paint(wa_MASTGREY())
        {
            we_link([-2.3, -0.35, 0], [1.3, 0.25, h * 0.92], r = 0.13, fn = 4);
            we_link([2.3, 0.35, 0], [-1.3, -0.25, h * 0.92], r = 0.13, fn = 4);
            we_link([0.2, 2.5, 0], [0, -0.1, h * 0.72], r = 0.1, fn = 4);
            translate([0, 0, h * 0.55]) cylinder(r = 0.085, h = h * 0.45, $fn = 6);
            translate([0, 0, h * 0.62]) we_boxc([0.7, 0.24, 0.16]);
        }
        // 设备箱与线缆
        we_m_plate([0.30, 0.32, 0.34], s = 0.6, rows = 1, cols = 1, seed = seed)
            translate([0.25, -0.25, h * 0.48]) we_boxc([0.55, 0.32, 0.7]);
        we_m_hose() we_link([0.25, -0.25, h * 0.48 - 0.35], [0.6, -0.8, 0], r = 0.025, fn = 4);
        // 传感器头：短圆柱罩 + 侧向小天线
        we_m_metal([0.66, 0.68, 0.70], r = 0.4)
        {
            translate([0, 0, h]) cylinder(r = 0.36, h = 0.42, $fn = 14);
            translate([0, 0, h + 0.42]) cylinder(r1 = 0.36, r2 = 0.12, h = 0.16, $fn = 14);
            for (a = [we_rndr(seed, 0, 90), we_rndr(seed, 0, 90) + 180])
                rotate([0, 0, a]) translate([0.55, 0, h - 0.4]) we_boxc([0.08, 0.5, 0.9]);
        }
        we_m_hose([0.12, 0.12, 0.13]) for (k = [0 : 1])
            translate([0.25 - k * 0.5, 0.2, h * 0.62]) cylinder(r = 0.018, h = 1.6 + k * 0.6, $fn = 4);
        we_m_emit(we_LAMP_RED(), e = 12.0) translate([0, 0, h + 0.62]) sphere(r = 0.07, $fn = 6);
        // 支腿根部积雪
        we_m_snow(we_SNOW(), s = 1.5)
            for (p = [[-2.3, -0.35], [2.3, 0.35], [0.2, 2.5]])
                translate([p[0], p[1], 0]) scale([1, 1, 0.3]) sphere(r = 0.55, $fn = 8);
    }
}

// 一个人（局部原点 = 双脚中间的地面，面朝 +Y）：派克大衣、毛领兜帽或皮帽、胸牌，偶尔拎公文包
module wa_figure_body(seed = 1)
{
    hood = we_rndf(seed * 3 + 1) < 0.55;
    tall = we_rndr(seed * 3 + 2, 0.93, 1.06);
    walk = we_rndr(seed * 3 + 3, -14, 14);
    scale([tall, tall, tall])
    {
        // 腿与靴
        gk_material([0.03, 0.032, 0.036], roughness = 1.0, sheen = 0.3)
            for (sx = [-1, 1])
                translate([sx * 0.11, 0, 0.08]) rotate([sx * walk, 0, 0]) cylinder(r1 = 0.085, r2 = 0.095, h = 0.78, $fn = 6);
        gk_material([0.05, 0.045, 0.04], roughness = 0.6)
            for (sx = [-1, 1]) translate([sx * 0.11, 0.04, 0.06]) we_boxc([0.13, 0.28, 0.12]);
        // 大衣
        gk_material(wa_PARKA(), roughness = 1.0, sheen = 0.45)
        {
            translate([0, 0, 0.5]) cylinder(r1 = 0.30, r2 = 0.235, h = 0.96, $fn = 9);
            translate([0, 0, 1.44]) scale([1.0, 0.78, 0.5]) sphere(r = 0.25, $fn = 9);
            for (sx = [-1, 1])
                translate([sx * 0.27, 0, 1.42]) rotate([sx * 6 - walk * 0.6, sx * -10, 0])
                    translate([0, 0, -0.6]) cylinder(r1 = 0.07, r2 = 0.095, h = 0.62, $fn = 6);
        }
        // 胸牌
        we_m_emit([0.85, 0.87, 0.9], e = 0.4) translate([0.09, 0.235, 1.2]) we_boxc([0.08, 0.01, 0.11]);
        // 头
        gk_material(wa_SKIN(), roughness = 0.8, subsurface = 0.4)
            translate([0, 0.02, 1.62]) sphere(r = 0.105, $fn = 8);
        if (hood)
            gk_material(wa_FUR(), roughness = 1.0, sheen = 0.6)
                translate([0, 0.0, 1.63]) scale([1.0, 0.92, 1.1]) difference()
                {
                    sphere(r = 0.17, $fn = 10);
                    translate([0, 0.16, 0]) sphere(r = 0.11, $fn = 8);
                }
        else
            gk_material([0.06, 0.06, 0.07], roughness = 1.0, sheen = 0.4)
                translate([0, 0.01, 1.68]) cylinder(r1 = 0.125, r2 = 0.12, h = 0.12, $fn = 9);
        if (we_rndf(seed * 3 + 7) < 0.25)
            gk_material([0.04, 0.035, 0.03], roughness = 0.55)
                translate([0.33, 0.0, 0.62]) we_boxc([0.08, 0.36, 0.28]);
    }
}

// 人群（局部原点 = 广场中心）：pts = [[x, y, yaw], ...]，整群合并成一个节点
module wa_crowd(pts = [], seed = 1, collision = "none")
{
    gk_flatten()
        for (k = [0 : len(pts) - 1])
            translate([pts[k][0], pts[k][1], 0]) rotate([0, 0, pts[k][2]]) wa_figure_body(seed * 101 + k);
}

// ============================================================================
// 2. 雷达站（测地线雷达罩 + 立柱平台）
// ============================================================================

function wa_ico_v() = let (t = (1 + sqrt(5)) / 2)
    [[-1, t, 0], [1, t, 0], [-1, -t, 0], [1, -t, 0], [0, -1, t], [0, 1, t], [0, -1, -t], [0, 1, -t],
     [t, 0, -1], [t, 0, 1], [-t, 0, -1], [-t, 0, 1]];
function wa_ico_f() =
    [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8],
     [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]];
function wa_bary(A, B, C, i, j, f) = wa_unit(A + (B - A) * i / f + (C - A) * j / f);
// 测地线球的全部小三角（单位球），朝外逆时针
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
// 只保留 z > zmin（单位球）的三角，并按 shrink 向各自形心内缩（留出面板缝）
function wa_panel_tris(f, zmin, shrink) =
    [for (T = wa_geo_tris(f))
        if ((T[0][2] + T[1][2] + T[2][2]) / 3 > zmin)
            let (c = (T[0] + T[1] + T[2]) / 3)
                [for (p = T) c + (p - c) * shrink]];

// 面板三角汤：每块面板独立顶点、平直法线（OpenSCAD 约定：从外看顺时针）
module wa_panel_shell(r, tris)
{
    polyhedron(points = [for (T = tris) each [T[0] * r, T[1] * r, T[2] * r]],
               faces = [for (k = [0 : len(tris) - 1]) [3 * k, 3 * k + 2, 3 * k + 1]]);
}

// 雷达罩（局部原点 = 球心）：测地线面板 + 深色面板缝 + 编号
module wa_radome(r = 16, label = "03")
{
    gk_crease(0)
        gk_material(wa_RADOME(), roughness = 0.78, metalness = 0.0)
            wa_panel_shell(r, wa_panel_tris(6, -0.62, 0.978));
    gk_material([0.36, 0.38, 0.41], roughness = 0.9)
        sphere(r = r * 0.994, $fn = 40);
    // 编号与小字（贴在 -Y 侧、略偏右下）
    gk_material([0.03, 0.03, 0.035], roughness = 0.7)
    {
        rotate([0, 0, 28]) translate([0, -r * 1.004, -r * 0.18]) rotate([90, 0, 0])
            linear_extrude(height = 0.06)
                text(label, size = r * 0.21, halign = "center", valign = "center");
        rotate([0, 0, 28]) translate([0, -r * 0.985, -r * 0.40]) rotate([90, 0, 0])
            for (k = [0 : 1])
                translate([0, -k * r * 0.07, 0]) linear_extrude(height = 0.06)
                    text(k == 0 ? "SR-03 / POLAR" : "PS-0071", size = r * 0.042, halign = "center", valign = "center");
    }
}

// 雷达站（局部原点 = 地面中心）：8 根立柱 + 斜撑 + 环形平台 + 中央楼梯塔 + 雷达罩
module wa_radome_station(r = 16, label = "03", deck = 11, collision = "none")
{
    gk_flatten()
    {
        rd = r * 0.82;
        // 立柱（向下多埋 8 m 适应坡地）与斜撑
        we_m_plate([0.40, 0.42, 0.45], s = 3.0, rows = 4, cols = 1, chip = 0.1, frost = 0.3, seed = 7)
        {
            for (k = [0 : 7])
                translate(wa_polar(rd, k * 45 + 22.5, -8)) cylinder(r = 0.85, h = deck + 8, $fn = 10);
            for (k = [0 : 7])
            {
                a0 = k * 45 + 22.5;
                a1 = a0 + 45;
                we_link(wa_polar(rd, a0, 0.5), wa_polar(rd, a1, deck * 0.55), r = 0.28, fn = 6);
                we_link(wa_polar(rd, a1, 0.5), wa_polar(rd, a0, deck * 0.55), r = 0.28, fn = 6);
                we_link(wa_polar(rd, a0, deck * 0.55), wa_polar(rd, a1, deck * 0.55), r = 0.3, fn = 6);
            }
            // 平台：厚环板 + 外圈栏杆
            translate([0, 0, deck]) cylinder(r = rd + 2.2, h = 1.4, $fn = 48);
            translate([0, 0, deck - 1.6]) cylinder(r1 = rd * 0.6, r2 = rd + 1.0, h = 1.6, $fn = 32);
            // 中央楼梯 / 电梯塔
            translate([0, 0, -8]) cylinder(r = 3.2, h = deck + 8, $fn = 16);
        }
        we_m_metal([0.30, 0.31, 0.33], r = 0.5)
            for (k = [0 : 47])
                translate(wa_polar(rd + 2.0, k * 7.5, deck + 1.4)) cylinder(r = 0.06, h = 1.1, $fn = 4);
        we_m_metal([0.30, 0.31, 0.33], r = 0.5)
            translate([0, 0, deck + 2.45]) difference()
            {
                cylinder(r = rd + 2.06, h = 0.08, $fn = 48);
                translate([0, 0, -1]) cylinder(r = rd + 1.94, h = 2, $fn = 48);
            }
        // 楼梯塔门与灯
        we_m_emit(we_LAMP_WARM(), e = 6.0) translate([0, -3.15, 1.4 - 8 + 8]) we_boxc([1.4, 0.1, 2.2]);
        we_m_emit(we_LAMP_RED(), e = 30.0) translate([0, 0, deck + r * 1.62 + 0.3]) sphere(r = 0.45, $fn = 8);
        // 平台积雪
        we_m_snow(we_SNOW(), s = 4.0) translate([0, 0, deck + 1.4]) cylinder(r = rd + 1.8, h = 0.35, $fn = 40);
        translate([0, 0, deck + 1.4 + r * 0.62]) wa_radome(r, label);
    }
}

// ============================================================================
// 3. 无人机
// ============================================================================
module wa_drone(seed = 1, collision = "none")
{
    gk_flatten()
    {
        we_m_plate([0.30, 0.31, 0.33], s = 0.8, rows = 1, cols = 2, seed = seed)
        {
            we_boxc([1.6, 1.0, 0.55]);
            for (a = [45, 135, 225, 315]) rotate([0, 0, a]) translate([1.1, 0, 0.1]) we_boxc([1.6, 0.16, 0.12]);
        }
        we_m_hazard(0.4) translate([0, 0.52, 0]) we_boxc([1.2, 0.04, 0.3]);
        gk_material([0.08, 0.08, 0.09, 0.55], roughness = 0.4)
            for (a = [45, 135, 225, 315]) rotate([0, 0, a]) translate([1.85, 0, 0.22]) cylinder(r = 0.62, h = 0.03, $fn = 14);
        we_m_emit(we_LAMP_RED(), e = 40.0) translate([-0.85, 0, 0]) sphere(r = 0.09, $fn = 6);
        we_m_emit(we_LAMP_COLD(), e = 30.0) translate([0.85, 0, -0.1]) sphere(r = 0.08, $fn = 6);
    }
}

// ============================================================================
// 4. 巨型掘进机（格构塔 + 斜挖掘臂 + 侧向输送臂，履带底盘）
// ============================================================================

// 方截面格构桁架：a → b，截面宽 w，n 节，弦杆半径 rc，腹杆半径 rw；up 定截面朝向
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
        we_link(p0 + cs[q], p1 + cs[(q + 1) % 4], r = rw * 0.8, fn = 4);
    }
}

// 局部原点 = 履带底盘中心地面，挖掘臂朝 +X 下探，输送臂朝 +Y
module wa_mega_digger(seed = 1, reach = 150, collision = "none")
{
    gk_flatten()
    {
        // 履带底盘
        we_m_grime([0.13, 0.13, 0.14], s = 3.0)
            for (sy = [-13, 13])
            {
                translate([0, sy, 4.5]) we_boxc([46, 10, 9]);
                for (tx = [-21 : 3 : 21]) translate([tx, sy, 0.3]) we_boxc([1.6, 10.6, 0.6]);
            }
        // 回转平台与机房
        we_m_plate([0.27, 0.28, 0.30], s = 4.0, rows = 3, cols = 4, chip = 0.12, frost = 0.22, seed = seed)
        {
            translate([0, 0, 9]) cylinder(r = 17, h = 4, $fn = 24);
            translate([-4, 0, 13]) we_slab([36, 26, 14]);
            translate([-8, 0, 27]) we_slab([20, 18, 7]);
        }
        we_m_facade([0.24, 0.25, 0.27], s = 6, floors = 2, bays = 3, seed = seed)
            translate([14.05, 0, 20]) we_boxc([0.2, 22, 10]);
        // 主格构塔（略向后倾）
        we_m_steel([0.20, 0.21, 0.23], s = 4.0)
        {
            wa_truss([-6, 0, 30], [-10, 0, 112], w = 14, n = 14, rc = 0.7, rw = 0.32);
            // 塔顶横梁与滑轮
            translate([-10, 0, 113]) we_boxc([18, 16, 3]);
            // 配重臂
            wa_truss([-12, 0, 70], [-74, 0, 58], w = 8, n = 9, rc = 0.55, rw = 0.26);
            // 挖掘臂：从底盘前端斜下探入采掘面
            wa_truss([14, 0, 16], [14 + reach, 0, -reach * 0.33], w = 10, n = 16, rc = 0.6, rw = 0.3, up = [0, 1, 0]);
            // 侧向输送臂
            wa_truss([0, 14, 26], [10, 120, 34], w = 6, n = 12, rc = 0.45, rw = 0.22);
            translate([10, 120, 22]) cylinder(r = 1.6, h = 12, $fn = 8);
            // 斜拉索
            for (f = [0.45, 0.8])
                we_link([-10, 0, 112], [14 + reach * f, 0, 16 - reach * 0.33 * f + 5], r = 0.35, fn = 4);
            we_link([-10, 0, 112], [-74, 0, 61], r = 0.35, fn = 4);
            we_link([-10, 0, 112], [10, 120, 37], r = 0.3, fn = 4);
        }
        // 配重块
        we_m_plate([0.22, 0.22, 0.24], s = 3.0, rows = 2, cols = 2, seed = seed + 3)
            translate([-78, 0, 50]) we_boxc([14, 14, 16]);
        // 斗链：沿挖掘臂下沿的一串斗
        we_m_grime([0.18, 0.17, 0.16], s = 1.4)
            for (k = [0 : 30])
                translate([14 + reach * k / 30, 0, 16 - reach * 0.33 * k / 30 - 6.5]) rotate([0, 18, 0]) we_boxc([3.2, 6, 2.4]);
        // 输送带
        we_m_hose([0.06, 0.06, 0.065]) we_link([0, 14, 29.5], [10, 120, 37.5], r = 1.1, fn = 4);
        // 航空红灯与作业灯
        we_m_emit(we_LAMP_RED(), e = 60.0)
        {
            for (sx = [-1, 1], sy = [-1, 1]) translate([-10 + sx * 8, sy * 7, 115]) sphere(r = 0.6, $fn = 6);
            for (z = [50, 80]) translate([-8 + 7, 7, z]) sphere(r = 0.45, $fn = 6);
            translate([14 + reach, 0, -reach * 0.33 + 6]) sphere(r = 0.6, $fn = 6);
            translate([-74, 0, 64]) sphere(r = 0.5, $fn = 6);
        }
        we_m_emit(we_LAMP_COLD(), e = 30.0)
            for (k = [1 : 3]) translate([14 + reach * k / 4, 6, 16 - reach * 0.33 * k / 4 + 6]) we_boxc([1.6, 0.3, 0.9]);
        // 机身积雪
        we_m_snow(we_SNOW(), s = 4.0)
        {
            translate([-4, 0, 27]) scale([1, 1, 0.12]) we_boxc([35, 25, 4]);
            for (sy = [-13, 13]) translate([0, sy, 9.1]) scale([1, 1, 0.15]) we_boxc([45, 9.5, 2]);
        }
    }
}

// ============================================================================
// 5. 竖井：井口环与井壁城市（按扇区 × 深度带分块）
// ============================================================================

// 井口环的一个扇区（局部原点 = 扇区中点的井口边缘 [R, am, zt]）：
//   环形路面 + 内外护墙 + 内侧向下的加劲肋与三道外挑环梁
module wa_shaft_rim_sector(R = 2000, a0 = 0, a1 = 10, zt = 660, seed = 1, collision = "none")
{
    am = (a0 + a1) / 2;
    o = wa_polar(R, am, zt);
    n = max(2, ceil((a1 - a0) / 1.0));
    da = (a1 - a0) / n;
    gk_flatten()
    {
        we_m_conc([0.34, 0.36, 0.39], s = 6)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * da / 360 + 0.6;
                // 路面（r = R .. R + 70）
                translate(wa_polar(R + 35, a, -1.5) - o) rotate([0, 0, a]) we_boxc([70, ch * (R + 35) / R, 3]);
                // 内侧护墙（井口唇）
                translate(wa_polar(R + 1.5, a, 3) - o) rotate([0, 0, a]) we_boxc([3, ch, 7]);
                // 外侧护墙
                translate(wa_polar(R + 70, a, 1.5) - o) rotate([0, 0, a]) we_boxc([2, ch * (R + 70) / R, 4]);
                // 向下三道外挑环梁（井壁最上 140 m 的横向条带）
                for (z = [-25, -60, -100])
                    translate(wa_polar(R - 6, a, z) - o) rotate([0, 0, a]) we_boxc([14, ch, 5]);
                // 内侧竖向井壁面（r = R + 2 背板）
                translate(wa_polar(R + 3, a, -70) - o) rotate([0, 0, a]) we_boxc([4, ch, 146]);
            }
        // 加劲肋
        we_m_steel([0.20, 0.21, 0.23], s = 5)
            for (a = [a0 : 2.5 : a1 - 0.01])
                translate(wa_polar(R - 6, a, -62) - o) rotate([0, 0, a]) we_boxc([14, 4, 125]);
        // 路面标线与车辙（浅色压实雪）
        we_m_snow([0.62, 0.66, 0.72], s = 6)
            for (k = [0 : n - 1])
            {
                a = a0 + (k + 0.5) * da;
                ch = 2 * PI * R * da / 360;
                for (rr = [R + 18, R + 48]) translate(wa_polar(rr, a, 0.05) - o) rotate([0, 0, a]) we_boxc([10, ch * rr / R, 0.2]);
            }
        // 护墙灯
        we_m_emit(we_LAMP_COLD(), e = 18.0)
            for (a = [a0 + 0.5 : 2.0 : a1]) translate(wa_polar(R + 0.2, a, 6.6) - o) we_boxc([0.5, 0.5, 0.4]);
        we_m_emit(we_LAMP_WARM(), e = 14.0)
            for (a = [a0 + 1.0 : 3.0 : a1]) translate(wa_polar(R - 12.5, a, -22.4) - o) we_boxc([0.8, 0.8, 0.6]);
    }
}

// 井壁城市的建筑盒：返回 gk_box_batch 项 [pos, rot, size]（扇区局部坐标）。
//   每栋楼挂在井壁上，径向朝井心伸出 dep，顶面在 z。
function wa_wall_buildings(R, a0, a1, z0, z1, o, count, seed) =
    [for (k = [0 : count - 1])
        let (a = we_rndr(seed * 977 + k * 5 + 1, a0, a1),
             h = we_rndr(seed * 977 + k * 5 + 2, 18, 120),
             z = we_rndr(seed * 977 + k * 5 + 3, z0 + h, z1),
             dep = we_rndr(seed * 977 + k * 5 + 4, 10, 46) * (we_rndf(seed * 977 + k * 5 + 5) < 0.15 ? 1.8 : 1.0),
             w = we_rndr(seed * 977 + k * 5 + 6, 12, 54))
            [wa_polar(R - dep / 2 + 1, a, z - h / 2) - o, [0, 0, a], [dep, w, h]]];

// 窗光点：返回 [pos, rot, size]，散在井壁建筑的朝井心立面上
function wa_wall_lights(R, a0, a1, z0, z1, o, count, seed, inset = 20) =
    [for (k = [0 : count - 1])
        let (a = we_rndr(seed * 613 + k * 3 + 1, a0, a1),
             z = we_rndr(seed * 613 + k * 3 + 2, z0, z1),
             dep = we_rndr(seed * 613 + k * 3 + 3, 6, inset * 2.2))
            [wa_polar(R - dep, a, z) - o, [0, 0, a], [0.8, 2.4, 1.4]]];

// 井壁城市一块（局部原点 = 扇区中点井壁 [R, am, zc]）：a0..a1 度、z0..z1 深度带
//   detail：1 = 近景（楼宇 + 窗光 + 塔吊），0.5 = 中景，0.2 = 远景（深处只剩环梁与零星灯）
module wa_shaft_wall_sector(R = 2000, a0 = 0, a1 = 10, z0 = -400, z1 = 0, detail = 1, seed = 1, collision = "none")
{
    am = (a0 + a1) / 2;
    zc = (z0 + z1) / 2;
    o = wa_polar(R, am, zc);
    n = max(2, ceil((a1 - a0) / 1.25));
    da = (a1 - a0) / n;
    ch = 2 * PI * R * da / 360 + 0.8;
    arc = 2 * PI * R * (a1 - a0) / 360;
    gk_flatten()
    {
        // 井壁背板
        gk_material(wa_SHAFT(), roughness = 0.95)
            gk_box_batch([for (k = [0 : n - 1]) [wa_polar(R + 3, a0 + (k + 0.5) * da, zc) - o, [0, 0, a0 + (k + 0.5) * da], [6, ch, z1 - z0]]]);
        // 环形平台（每 55 m 一道，外挑 16 m）与竖向壁柱
        we_m_conc(wa_TERRACE(), s = 8)
            gk_box_batch([for (z = [z1 - 30 : -55 : z0 + 5], k = [0 : n - 1])
                [wa_polar(R - 8, a0 + (k + 0.5) * da, z) - o, [0, 0, a0 + (k + 0.5) * da], [16, ch, 3.5]]]);
        we_m_steel([0.17, 0.18, 0.20], s = 6)
            gk_box_batch([for (a = [a0 + 0.6 : 3.0 : a1]) [wa_polar(R - 5, a, zc) - o, [0, 0, a], [10, 6, z1 - z0]]]);
        if (detail > 0.1)
        {
            // 楼宇
            we_m_facade([0.22, 0.24, 0.27], s = 14, floors = 3, bays = 4, seed = seed)
                gk_box_batch(wa_wall_buildings(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 3200 * detail), seed));
            // 窗光（冷白为主，少量暖橙）
            we_m_emit([0.86, 0.93, 1.0], e = 22.0)
                gk_box_batch(wa_wall_lights(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 1400 * detail), seed));
            we_m_emit(we_LAMP_WARM(), e = 18.0)
                gk_box_batch(wa_wall_lights(R, a0, a1, z0, z1, o, round(arc * (z1 - z0) / 5200 * detail), seed + 77));
        }
        if (detail > 0.6)
        {
            // 塔吊与斜向升降轨道（警示黄细线）
            gk_material(wa_CRANE(), roughness = 0.6, metalness = 0.3)
                for (k = [0 : 2])
                {
                    a = we_rndr(seed * 31 + k, a0 + 1, a1 - 1);
                    z = we_rndr(seed * 31 + k + 9, z0 + 60, z1 - 20);
                    L = we_rndr(seed * 31 + k + 17, 90, 220);
                    we_link(wa_polar(R - 4, a, z) - o, wa_polar(R - 4, a + L / (2 * PI * R) * 360 * 0.7, z - L * 0.7) - o, r = 1.4, fn = 4);
                    we_link(wa_polar(R - 6, a, z) - o, wa_polar(R - 70, a, z + 8) - o, r = 1.0, fn = 4);
                }
        }
        // 环形平台边沿灯带
        we_m_emit([0.80, 0.90, 1.0], e = 10.0)
            gk_box_batch([for (z = [z1 - 30 : -110 : z0 + 5], a = [a0 + 0.4 : 1.6 : a1])
                [wa_polar(R - 16.2, a, z + 2) - o, [0, 0, a], [0.4, 3.0, 0.5]]]);
    }
}

// 竖井井底（局部原点 = 井底中心）：暗色碎石井底 + 零星工作灯
module wa_shaft_floor(R = 2000, seed = 3, collision = "none")
{
    gk_flatten()
        we_m_emit(we_LAMP_WARM(), e = 30.0)
            gk_box_batch([for (k = [0 : 59])
                let (a = we_rndr(seed + k * 2, 0, 360), r = R * sqrt(we_rndf(seed + k * 2 + 1)) * 0.95)
                    [wa_polar(r, a, 2), [0, 0, 0], [6, 6, 3]]]);
}
