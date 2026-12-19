// ============================================================================
// kit_wandering_haul.scad — NextWandering 货运地图共用件（两段长镜头的漫游玩法共用）
//
// 纯零件库：只含 module 定义，无顶层几何；前缀 "nw_"。游戏按模块名与参数绑定（见
// docs/projects/nextwandering/nextwandering-haul-design.md）：
//   nw_site(id, kind, r)          判定圈 = 贴地虚线；局部 +X 是车库回收时的车头朝向
//   nw_cargo(type, home, idx)     货物道具，局部原点在底面中心、+X 沿车长；游戏把它搬上车 / 摆到交付点
//                                 手提件（parcel / medkit / lamp / thermos）宽不超过 0.5 m，角色抱在胸前送到门口
//   nw_state(contract, when)      when = "pending" | "done"：合同完成前 / 后才存在的结构（含碰撞）
//   nw_winch_post                 绞盘锚桩（winch = true）
//   nw_trail(path, gauge, age)    旧车辙：预铺轮印与雪垄，提示可越野的路线（无几何）
// 另有两张地图都用得上的站点建筑：加油岛、地表站（车库）、装车溜槽、综合仓库、断桥与钢桥。
// ============================================================================

use <kit_wandering.scad>

module nw_state(contract = "", when = "done")
{
    children();
}

module nw_site(id = "site", kind = "load", r = 18, collision = "none")
{
    c = kind == "deliver" || kind == "door" ? we_LAMP_WARM()
      : kind == "garage" ? [0.35, 1.00, 0.55]
      : kind == "fuel" ? [1.00, 0.80, 0.22]
      : we_FLINT_GLW();
    // 在判定半径上铺单面虚线，略高于压实雪面。每段约 2 m，间隔约 1 m。
    n = max(12, round(2 * PI * r / 3));
    halfLength = 2 * PI * r / (3 * n);
    gk_flatten() we_m_emit(c, e = 4.0)
        for (k = [0 : n - 1])
            rotate([0, 0, k * 360 / n]) translate([r, 0, 0.08])
                polyhedron(points = [[-0.15, -halfLength, 0], [-0.15, halfLength, 0],
                                     [ 0.15,  halfLength, 0], [ 0.15,-halfLength, 0]],
                           faces = [[0, 1, 2, 3]]);
}

// ---- 货物道具（collision = "none"：装上车后直接摆在 CN171 料斗里，按载具级细节标准精雕） ----
module nw_cargo(type = "girder", home = "warehouse", idx = 0, collision = "none")
{
    gk_flatten()
    {
        if (type == "girder")
        {
            // 钢桁梁段（2 货位）：铆接工字弦杆 + 节点钢夹板 + 华伦斜腹杆 + 木垫枕 + 吊耳
            we_m_wood([0.34, 0.25, 0.17], s = 0.8)
                for (x = [-1.05, 1.05]) translate([x, 0, 0.06]) we_boxc([0.24, 2.22, 0.12]);
            we_m_plate([0.46, 0.30, 0.07], s = 1.4, rows = 2, cols = 3, chip = 0.12, frost = 0.04, seed = 301)
            {
                for (sy = [-0.98, 0.98], z = [0.22, 1.46])
                {
                    translate([0, sy, z]) we_boxc([2.62, 0.22, 0.22]);
                    // 工字钢上下翼缘凸边
                    translate([0, sy, z + 0.11]) we_boxc([2.64, 0.28, 0.04]);
                    translate([0, sy, z - 0.11]) we_boxc([2.64, 0.28, 0.04]);
                }
                for (sy = [-0.98, 0.98], k = [0 : 3])
                {
                    x0 = -1.24 + k * 0.62;
                    x1 = x0 + 0.62;
                    we_link([x0, sy, k % 2 == 0 ? 0.22 : 1.46], [x1, sy, k % 2 == 0 ? 1.46 : 0.22], 0.085, 4);
                }
                // 节点铆接连接夹板 + 竖撑 + 横联结工字梁
                for (sy = [-0.98, 0.98], x = [-1.24, -0.62, 0, 0.62, 1.24])
                {
                    translate([x, sy, 0.24]) we_boxc([0.28, 0.26, 0.30]);
                    translate([x, sy, 1.44]) we_boxc([0.28, 0.26, 0.30]);
                }
                for (x = [-1.20, 0, 1.20], z = [0.22, 1.46])
                    translate([x, 0, z]) we_boxc([0.16, 1.98, 0.16]);
                for (x = [-1.20, 1.20], sy = [-0.98, 0.98])
                    translate([x, sy, 0.84]) we_boxc([0.18, 0.18, 1.22]);
            }
            we_m_paint(we_HAZARD())
                for (x = [-0.85, 0.85], sy = [-0.98, 0.98])
                    translate([x, sy, 1.64]) we_boxc([0.16, 0.06, 0.16]);
            we_m_snow(we_SNOW(), s = 1.0)
                for (sy = [-0.98, 0.98]) translate([0, sy, 1.62]) scale([1.22, 0.14, 0.04]) sphere(r = 1, $fn = 8);
        }
        else if (type == "pipe")
        {
            // 保温管段（2 货位）：三根铝皮包覆保温大管 + 橙色卡箍紧固环 + 法兰与深黑内孔 + 钢枕木支架
            we_m_grime([0.15, 0.16, 0.18], s = 1.0)
            {
                for (x = [-0.95, 0.95])
                {
                    translate([x, 0, 0.07]) we_boxc([0.24, 1.92, 0.14]);
                    for (sy = [-0.88, 0.88])
                        translate([x, sy, 0.18]) we_boxc([0.22, 0.16, 0.24]);
                }
                // 法兰内管腔深黑端面
                for (p = [[-0.46, 0.48], [0.46, 0.48], [0, 1.26]], sx = [-1.31, 1.31])
                    translate([sx, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.26, h = 0.04, center = true, $fn = 12);
            }
            we_m_plate([0.55, 0.58, 0.61], s = 1.4, rows = 1, cols = 4, chip = 0.05, frost = 0.08, seed = 303)
                for (p = [[-0.46, 0.48], [0.46, 0.48], [0, 1.26]])
                    translate([0, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.41, h = 2.58, center = true, $fn = 14);
            we_m_metal([0.38, 0.40, 0.42], r = 0.40)
                for (p = [[-0.46, 0.48], [0.46, 0.48], [0, 1.26]], sx = [-1.28, 1.28])
                    translate([sx, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.45, h = 0.07, center = true, $fn = 14);
            we_m_plate(we_TANKER(), s = 0.8, rows = 1, cols = 2, chip = 0.08, frost = 0.03, seed = 305)
                for (x = [-0.95, 0.95], p = [[-0.46, 0.48], [0.46, 0.48], [0, 1.26]])
                    translate([x, p[0], p[1]]) rotate([0, 90, 0]) cylinder(r = 0.435, h = 0.14, center = true, $fn = 14);
            we_m_hose()
                for (x = [-0.62, 0.62])
                    translate([x, 0, 0.86]) we_boxc([0.07, 1.72, 0.05]);
        }
        else if (type == "cable")
        {
            // 高压电缆盘（1 货位）：钢木复合带辐条盘缘 + 逐圈绕制粗黑高压电缆 + 轮楔托架 + 黄色轴芯
            we_m_grime([0.14, 0.15, 0.16], s = 1.0)
            {
                for (x = [-0.46, 0.46]) translate([x, 0, 0.08]) we_boxc([0.22, 1.56, 0.16]);
                for (sy = [-0.66, 0.66]) translate([0, sy, 0.06]) we_boxc([1.08, 0.16, 0.12]);
            }
            translate([0, 0, 0.94])
            {
                we_m_plate([0.24, 0.27, 0.30], s = 1.0, rows = 2, cols = 2, chip = 0.10, frost = 0.08, seed = 307)
                    for (sy = [-0.56, 0.56])
                    {
                        translate([0, sy, 0]) rotate([90, 0, 0]) cylinder(r = 0.86, h = 0.09, center = true, $fn = 18);
                        for (k = [0 : 3])
                            rotate([0, k * 45, 0]) translate([0, sy + (sy > 0 ? 0.045 : -0.045), 0]) we_boxc([1.62, 0.04, 0.10]);
                    }
                // 逐圈盘绕的粗黑高压绝缘电缆（带立体线圈纹理）
                we_m_hose([0.04, 0.042, 0.048])
                {
                    rotate([90, 0, 0]) cylinder(r = 0.68, h = 1.04, center = true, $fn = 18);
                    for (y = [-0.44 : 0.11 : 0.44])
                        translate([0, y, 0]) rotate([90, 0, 0]) cylinder(r = 0.72, h = 0.08, center = true, $fn = 18);
                }
                we_m_paint(we_HAZARD())
                    rotate([90, 0, 0]) cylinder(r = 0.21, h = 1.36, center = true, $fn = 10);
                we_m_chrome()
                    for (sy = [-0.62, 0.62], k = [0 : 5])
                        rotate([0, k * 60, 0]) translate([0.34, sy, 0]) rotate([90, 0, 0]) cylinder(r = 0.03, h = 0.04, center = true, $fn = 6);
            }
        }
        else if (type == "insulator")
        {
            // 绝缘子组（1 货位）：加强型条板木箱 + 钢包角 + 6 串高压釉面陶瓷伞裙绝缘子 + 镀锌金具帽
            we_m_wood([0.38, 0.28, 0.18], s = 0.9)
            {
                translate([0, 0, 0.44]) we_boxc([1.18, 1.88, 0.76]);
                for (sy = [-0.82, 0, 0.82]) translate([0, sy, 0.04]) we_boxc([1.22, 0.14, 0.08]);
            }
            we_m_grime([0.15, 0.16, 0.17], s = 0.8)
            {
                for (sx = [-0.59, 0.59], sy = [-0.94, 0.94])
                    translate([sx, sy, 0.44]) we_boxc([0.08, 0.08, 0.80]);
                for (z = [0.12, 0.78])
                    translate([0, 0, z]) we_frame_rect(w = 1.24, d = 1.94, bar = 0.06, h = 0.07);
            }
            gk_material([0.56, 0.70, 0.74], roughness = 0.16, metalness = 0.06)
                for (sy = [-0.56, 0, 0.56], sx = [-0.30, 0.30], d = [0 : 5])
                    translate([sx, sy, 0.86 + d * 0.13]) cylinder(r1 = 0.21, r2 = 0.13, h = 0.075, $fn = 12);
            we_m_metal([0.52, 0.54, 0.56], r = 0.35)
                for (sy = [-0.56, 0, 0.56], sx = [-0.30, 0.30])
                {
                    translate([sx, sy, 0.82]) cylinder(r = 0.055, h = 0.86, $fn = 6);
                    translate([sx, sy, 1.66]) cylinder(r = 0.11, h = 0.08, $fn = 8);
                }
        }
        else if (type == "cell")
        {
            // 聚变电池组（1 货位）：圆角装甲电池箱 + 防撞防滚角架 + 侧散热片 + 冰蓝能量指示栅 + 顶部高压接线柱
            we_m_plate([0.16, 0.18, 0.21], s = 1.2, rows = 2, cols = 2, chip = 0.08, frost = 0.08, seed = 311)
            {
                translate([0, 0, 0.74]) gk_round_box([1.10, 1.74, 1.36], r = 0.06, segs = 2);
                for (k = [0 : 4])
                    translate([-0.57, -0.55 + k * 0.275, 0.74]) we_boxc([0.08, 0.08, 1.05]);
            }
            we_m_grime([0.12, 0.13, 0.14], s = 0.8)
            {
                translate([0, 0, 0.06]) we_boxc([1.22, 1.88, 0.12]);
                for (sx = [-0.58, 0.58], sy = [-0.90, 0.90])
                    translate([sx, sy, 0.78]) we_boxc([0.08, 0.08, 1.46]);
                translate([0, 0, 1.48]) we_frame_rect(w = 1.22, d = 1.86, bar = 0.07, h = 0.07);
            }
            we_m_hazard(0.4)
                for (sx = [-0.57, 0.57]) translate([sx, 0, 0.22]) we_boxc([0.04, 1.56, 0.18]);
            we_m_emit(we_FLINT_GLW(), e = 16.0)
                for (z = [0.48, 0.80, 1.12], sy = [-0.88, 0.88])
                    translate([0, sy, z]) we_boxc([0.82, 0.04, 0.08]);
            we_m_paint(we_HAZARD())
                for (sy = [-0.48, 0.48])
                {
                    translate([0, sy, 1.42]) cylinder(r = 0.14, h = 0.16, $fn = 10);
                    translate([0, sy, 1.60]) cylinder(r = 0.07, h = 0.10, $fn = 8);
                }
            we_m_chrome()
                for (sy = [-0.48, 0.48]) translate([0, sy, 1.70]) cylinder(r = 0.04, h = 0.05, $fn = 8);
        }
        else if (type == "supply")
        {
            // 防寒给养（1 货位）：木托盘 + 4 只圆角高可视极地保温给养箱 + 防撞角 + 捆扎棘轮带 + 积雪
            we_m_wood([0.36, 0.26, 0.17], s = 0.8)
            {
                for (sy = [-0.84, 0, 0.84]) translate([0, sy, 0.05]) we_boxc([1.16, 0.12, 0.10]);
                for (x = [-0.45, 0, 0.45]) translate([x, 0, 0.115]) we_boxc([0.28, 1.86, 0.03]);
            }
            we_m_plate(we_TANKER(), s = 1.0, rows = 1, cols = 2, chip = 0.06, frost = 0.03, seed = 313)
                for (sy = [-0.46, 0.46], z = [0.14, 0.78])
                    translate([0, sy, z + 0.30]) gk_round_box([1.06, 0.84, 0.58], r = 0.05, segs = 2);
            we_m_hose([0.04, 0.045, 0.05])
            {
                for (sy = [-0.46, 0.46])
                {
                    translate([0, sy, 0.74]) we_boxc([1.10, 0.88, 0.04]);
                    translate([0, sy, 1.38]) we_boxc([1.10, 0.88, 0.04]);
                }
                for (x = [-0.32, 0.32])
                    translate([x, 0, 0.76]) we_frame_rect(w = 0.07, d = 1.80, bar = 0.05, h = 1.28);
            }
            we_m_chrome()
                for (sy = [-0.46, 0.46], z = [0.56, 1.20], sx = [-0.54, 0.54])
                    translate([sx, sy, z]) we_boxc([0.03, 0.16, 0.06]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 1.40]) scale([0.50, 0.84, 0.04]) sphere(r = 1, $fn = 8);
        }
        else if (type == "charge")
        {
            // 爆破器材（1 货位，易碎）：钢托盘 + 两只红色防爆箱（橡胶护角、危化菱形标、铅封锁扣）+ 雷管小箱 + 捆扎带
            we_m_grime([0.15, 0.16, 0.18], s = 1.0)
            {
                translate([0, 0, 0.06]) we_boxc([1.24, 1.86, 0.12]);
                for (sy = [-0.84, 0.84]) translate([0, sy, 0.16]) we_boxc([1.24, 0.10, 0.08]);
            }
            we_m_plate([0.46, 0.08, 0.05], s = 1.0, rows = 1, cols = 2, chip = 0.05, frost = 0.03, seed = 321)
                for (sy = [-0.46, 0.46])
                    translate([0, sy, 0.50]) gk_round_box([1.08, 0.82, 0.68], r = 0.05, segs = 2);
            we_m_paint(we_HAZARD())
                for (sy = [-0.46, 0.46])
                    translate([0.545, sy, 0.56]) rotate([45, 0, 0]) we_boxc([0.02, 0.30, 0.30]);
            we_m_hose([0.04, 0.045, 0.05])
            {
                for (sy = [-0.46, 0.46], sx = [-0.52, 0.52], sz = [0.18, 0.82])
                    translate([sx, sy, sz]) we_boxc([0.10, 0.86, 0.06]);
                translate([0, 0, 0.86]) we_boxc([0.07, 1.80, 0.03]);
            }
            we_m_plate(we_ARMOR(), s = 1.0, rows = 1, cols = 1, chip = 0.04, frost = 0.02, seed = 322)
                translate([0.10, 0, 0.98]) gk_round_box([0.52, 0.40, 0.24], r = 0.03, segs = 1);
            we_m_chrome()
                for (sy = [-0.46, 0.46]) translate([-0.545, sy, 0.62]) we_boxc([0.02, 0.12, 0.08]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([-0.18, 0, 0.86]) scale([0.36, 0.80, 0.03]) sphere(r = 1, $fn = 8);
        }
        else if (type == "poles")
        {
            // 冰川标桩（1 货位）：钢架托上一捆橙色玻璃钢标杆（顶端反光帽）+ 一箱太阳能频闪灯头 + 两根捆扎带
            we_m_grime([0.15, 0.16, 0.18], s = 1.0)
            {
                translate([0, 0, 0.06]) we_boxc([2.30, 1.10, 0.12]);
                for (sx = [-0.85, 0.85]) translate([sx, 0, 0.30]) we_boxc([0.10, 1.10, 0.48]);
            }
            we_m_paint(we_TANKER())
                for (k = [0 : 11])
                    translate([0, -0.40 + (k % 6) * 0.16, 0.24 + floor(k / 6) * 0.15])
                        rotate([0, 90, 0]) cylinder(r = 0.055, h = 2.20, center = true, $fn = 6);
            we_m_paint(we_TANKERW())
                for (k = [0 : 11])
                    translate([1.12, -0.40 + (k % 6) * 0.16, 0.24 + floor(k / 6) * 0.15])
                        rotate([0, 90, 0]) cylinder(r = 0.06, h = 0.10, center = true, $fn = 6);
            we_m_plate(we_ARMOR(), s = 1.0, rows = 1, cols = 1, chip = 0.04, frost = 0.02, seed = 331)
                translate([0, 0, 0.66]) gk_round_box([0.70, 0.86, 0.36], r = 0.04, segs = 1);
            we_m_hose([0.04, 0.045, 0.05])
                for (sx = [-0.55, 0.55]) translate([sx, 0, 0.42]) we_boxc([0.06, 1.12, 0.04]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 0.85]) scale([0.34, 0.42, 0.03]) sphere(r = 1, $fn = 8);
        }
        else if (type == "drill_pipe")
        {
            // 钻杆束（2 货位）：9 根重型合金钻杆 + 两端加粗丝扣公母接头 + 钢鞍座 + 黄色重型锁紧卡箍
            we_m_grime([0.14, 0.15, 0.16], s = 1.0)
                for (x = [-1.05, 1.05]) translate([x, 0, 0.09]) we_boxc([0.26, 1.54, 0.18]);
            we_m_metal([0.38, 0.40, 0.43], r = 0.38)
                for (i = [0 : 2], j = [0 : 2])
                {
                    py = (i - 1) * 0.36 + (j % 2) * 0.18 - 0.09;
                    pz = 0.33 + j * 0.31;
                    translate([0, py, pz]) rotate([0, 90, 0]) cylinder(r = 0.145, h = 2.86, center = true, $fn = 10);
                }
            // 钻杆两端加厚丝扣接头（镀铬/发蓝对比）
            we_m_grime([0.12, 0.13, 0.15], s = 0.6)
                for (i = [0 : 2], j = [0 : 2], sx = [-1.26, 1.26])
                {
                    py = (i - 1) * 0.36 + (j % 2) * 0.18 - 0.09;
                    pz = 0.33 + j * 0.31;
                    translate([sx, py, pz]) rotate([0, 90, 0]) cylinder(r = 0.172, h = 0.24, center = true, $fn = 10);
                }
            we_m_plate(we_HAZARD(), s = 0.8, rows = 1, cols = 2, chip = 0.12, frost = 0.03, seed = 315)
                for (x = [-0.78, 0.78])
                    translate([x, 0, 0.64]) we_frame_rect(w = 0.14, d = 1.26, bar = 0.10, h = 0.96);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 1.15]) scale([1.15, 0.38, 0.04]) sphere(r = 1, $fn = 8);
        }
        else if (type == "survey_kit")
        {
            // 测绘仪器箱（1 货位，易碎）：两只减震极地航空安全箱 + 橙色护角筋 + 镀铬锁扣 + 顶绑测绘三脚架与激光仪筒
            we_m_plate([0.16, 0.18, 0.21], s = 1.0, rows = 1, cols = 2, chip = 0.05, frost = 0.05, seed = 317)
                for (sy = [-0.46, 0.46])
                    translate([0, sy, 0.40]) gk_round_box([1.12, 0.82, 0.74], r = 0.05, segs = 2);
            we_m_paint(we_TANKER())
                for (sy = [-0.46, 0.46], x = [-0.55, 0.55])
                    translate([x, sy, 0.40]) we_boxc([0.06, 0.85, 0.76]);
            we_m_chrome()
                for (sy = [-0.46, 0.46], dy = [-0.22, 0.22])
                    translate([0.57, sy + dy, 0.44]) we_boxc([0.04, 0.08, 0.14]);
            // 顶部铝管三脚架与测绘光学仪筒 + 捆绑带
            we_m_metal([0.62, 0.64, 0.66], r = 0.30)
            {
                translate([0, -0.32, 0.92]) rotate([0, 90, 0]) cylinder(r = 0.15, h = 1.16, center = true, $fn = 12);
                for (dy = [-0.08, 0.08])
                    translate([0, 0.36 + dy, 0.88]) rotate([0, 90, 0]) cylinder(r = 0.035, h = 1.20, center = true, $fn = 6);
                translate([0, 0.36, 0.96]) rotate([0, 90, 0]) cylinder(r = 0.035, h = 1.20, center = true, $fn = 6);
            }
            we_m_paint(we_HAZARD())
                translate([0.48, 0.36, 0.91]) rotate([0, 90, 0]) cylinder(r = 0.12, h = 0.14, center = true, $fn = 8);
            we_m_emit(we_FLINT_GLW(), e = 12.0)
                for (sy = [-0.46, 0.46]) translate([0.57, sy, 0.62]) we_boxc([0.03, 0.28, 0.06]);
        }
        else if (type == "relay_module")
        {
            // 中继模块（1 货位）：防震基座 + 极地通信机柜 + 散热百叶 + 顶部折叠抛物面微波碟与馈源
            we_m_grime([0.14, 0.15, 0.16], s = 1.0)
                translate([0, 0, 0.07]) we_boxc([1.14, 1.52, 0.14]);
            we_m_plate([0.36, 0.39, 0.42], s = 1.2, rows = 2, cols = 2, chip = 0.06, frost = 0.08, seed = 319)
                translate([0, 0, 0.86]) gk_round_box([1.02, 1.40, 1.44], r = 0.05, segs = 2);
            we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            {
                for (z = [0.46, 0.86, 1.26]) translate([0.52, 0, z]) we_boxc([0.04, 1.18, 0.07]);
                for (sy = [-0.71, 0.71], k = [0 : 3])
                    translate([0, sy, 0.52 + k * 0.18]) we_boxc([0.65, 0.04, 0.08]);
                translate([0, -0.35, 1.56]) cylinder(r = 0.045, h = 0.85, $fn = 6);
            }
            we_m_plate([0.74, 0.76, 0.79], s = 1.0, rows = 1, cols = 2, chip = 0.04, frost = 0.06, seed = 321)
                translate([-0.08, 0.24, 1.72]) rotate([0, -68, 0]) cylinder(r1 = 0.48, r2 = 0.14, h = 0.24, $fn = 14);
            we_m_chrome()
                translate([0.22, 0.24, 1.82]) rotate([0, -68, 0]) cylinder(r = 0.03, h = 0.36, $fn = 6);
            we_m_emit(we_FLINT_GLW(), e = 14.0)
                for (sy = [-0.38, 0, 0.38]) translate([0.53, sy, 1.38]) we_boxc([0.03, 0.12, 0.05]);
        }
        else if (type == "lining")
        {
            // 井壁环片（2 货位）：一块弧形钢纤维混凝土衬砌管片（外弧朝下贴木垫枕）+ 环向钢肋与端头螺栓手孔 +
            //   两只橙色吊装耳环 + 喷涂编号带 + 顶面薄雪
            we_m_wood([0.34, 0.25, 0.17], s = 0.8)
                for (x = [-0.95, 0.95]) translate([x, 0, 0.07]) we_boxc([0.26, 2.06, 0.14]);
            we_m_conc([0.50, 0.52, 0.55], s = 1.6)
                for (k = [0 : 7])
                {
                    a0 = -36 + k * 9;
                    a = a0 + 4.5;
                    // 管片沿 y 方向成弧（半径 4.2 m 的一段），局部原点在弧底
                    translate([0, 4.2 * sin(a), 0.14 + 4.2 * (1 - cos(a))]) rotate([a, 0, 0])
                        we_boxc([2.62, 0.68, 0.36]);
                }
            we_m_grime([0.20, 0.21, 0.23], s = 1.0)
            {
                for (sx = [-1.30, 1.30], k = [0 : 7])
                {
                    a = -36 + k * 9 + 4.5;
                    translate([sx, 4.2 * sin(a), 0.32 + 4.2 * (1 - cos(a))]) rotate([a, 0, 0]) we_boxc([0.06, 0.62, 0.30]);
                }
                for (sy = [-0.62, 0, 0.62])
                    translate([1.33, sy, 0.38 + 4.2 * (1 - cos(asin(sy / 4.2)))]) rotate([0, 90, 0]) cylinder(r = 0.09, h = 0.06, center = true, $fn = 8);
            }
            we_m_paint(we_HAZARD())
                for (x = [-0.70, 0.70])
                {
                    translate([x, 0, 0.56]) rotate([90, 0, 0]) rotate_extrude($fn = 10) translate([0.16, 0, 0]) circle(r = 0.05, $fn = 6);
                    translate([x, 0, 0.36]) cylinder(r = 0.11, h = 0.08, $fn = 8);
                }
            we_m_paint(we_TANKER())
                for (sy = [-1.0, 1.0])
                    translate([0, sy, 0.40 + 4.2 * (1 - cos(asin(sy / 4.2)))]) rotate([asin(sy / 4.2), 0, 0]) we_boxc([0.9, 0.04, 0.16]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 0.50]) scale([1.22, 0.70, 0.04]) sphere(r = 1, $fn = 8);
        }
        else if (type == "transformer")
        {
            // 箱式变压器（2 货位）：钢底撬 + 油浸主箱 + 两侧波纹散热片 + 顶部三支高压瓷套管与低压出线盒 + 铭牌与警示带
            we_m_grime([0.13, 0.14, 0.15], s = 1.0)
            {
                for (sy = [-0.80, 0.80]) translate([0, sy, 0.09]) we_boxc([2.60, 0.20, 0.18]);
                for (x = [-1.10, 0, 1.10]) translate([x, 0, 0.06]) we_boxc([0.16, 1.80, 0.12]);
            }
            we_m_plate([0.30, 0.38, 0.34], s = 1.2, rows = 2, cols = 3, chip = 0.08, frost = 0.06, seed = 331)
            {
                translate([0, 0, 0.95]) gk_round_box([1.80, 1.30, 1.50], r = 0.05, segs = 2);
                translate([0, 0, 1.76]) we_boxc([1.92, 1.42, 0.10]);
                translate([1.18, 0, 0.90]) gk_round_box([0.48, 0.98, 1.10], r = 0.04, segs = 1);
            }
            we_m_metal([0.24, 0.30, 0.28], r = 0.45)
                for (sy = [-0.74, 0.74], k = [0 : 9])
                    translate([-0.81 + k * 0.18, sy + (sy > 0 ? 0.10 : -0.10), 0.95]) we_boxc([0.04, 0.22, 1.24]);
            gk_material([0.56, 0.42, 0.30], roughness = 0.2, metalness = 0.05)
                for (sy = [-0.40, 0, 0.40], d = [0 : 4])
                    translate([-0.40, sy, 1.86 + d * 0.11]) cylinder(r1 = 0.15, r2 = 0.10, h = 0.07, $fn = 10);
            we_m_chrome()
                for (sy = [-0.40, 0, 0.40])
                    translate([-0.40, sy, 2.40]) cylinder(r = 0.04, h = 0.14, $fn = 6);
            we_m_hazard(0.4)
                translate([0, -0.66, 1.52]) we_boxc([1.6, 0.03, 0.14]);
            we_m_paint(we_HAZARD())
                translate([0.46, -0.66, 1.02]) we_boxc([0.36, 0.03, 0.26]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([0, 0, 1.82]) scale([0.86, 0.62, 0.04]) sphere(r = 1, $fn = 8);
        }
        else if (type == "parcel")
        {
            // 林岚的包裹（手提）：牛皮纸包 + 十字麻绳捆扎 + 顶部绳结提环 + 白色收件签
            gk_material([0.50, 0.36, 0.22], roughness = 0.92, metalness = 0.0)
                translate([0, 0, 0.15]) gk_round_box([0.48, 0.36, 0.30], r = 0.03, segs = 1);
            gk_material([0.72, 0.63, 0.44], roughness = 0.96, metalness = 0.0)
            {
                translate([0, 0, 0.15]) we_boxc([0.492, 0.03, 0.312]);
                translate([0, 0, 0.15]) we_boxc([0.03, 0.372, 0.312]);
                translate([0, 0, 0.335]) rotate([90, 0, 0]) rotate_extrude($fn = 10)
                    translate([0.045, 0, 0]) square([0.018, 0.018], center = true);
            }
            gk_material([0.86, 0.85, 0.80], roughness = 0.80, metalness = 0.0)
                translate([0.13, -0.09, 0.303]) we_boxc([0.15, 0.10, 0.006]);
            we_m_grime([0.10, 0.10, 0.11], s = 0.4)
                for (k = [0 : 2]) translate([0.13, -0.115 + k * 0.022, 0.307]) we_boxc([0.11, 0.006, 0.002]);
            we_m_snow(we_SNOW(), s = 1.0)
                translate([-0.12, 0.08, 0.30]) scale([0.14, 0.10, 0.018]) sphere(r = 1, $fn = 8);
        }
        else if (type == "medkit")
        {
            // 胰岛素冷藏箱（手提，易碎）：白色恒温箱 + 橙色箱盖 + 两侧红十字 + 镀铬提手 + 温控指示灯
            we_m_plate([0.84, 0.85, 0.83], s = 0.6, rows = 1, cols = 1, chip = 0.03, frost = 0.04, seed = 331)
                translate([0, 0, 0.14]) gk_round_box([0.42, 0.30, 0.28], r = 0.035, segs = 2);
            we_m_paint(we_TANKER())
                translate([0, 0, 0.30]) gk_round_box([0.44, 0.32, 0.05], r = 0.02, segs = 1);
            gk_material([0.74, 0.09, 0.07], roughness = 0.5, metalness = 0.0)
                for (sy = [-1, 1]) translate([0, sy * 0.151, 0.15])
                {
                    we_boxc([0.12, 0.004, 0.035]);
                    we_boxc([0.035, 0.004, 0.12]);
                }
            we_m_chrome()
            {
                for (sx = [-0.11, 0.11]) translate([sx, 0, 0.35]) we_boxc([0.02, 0.022, 0.05]);
                translate([0, 0, 0.38]) we_boxc([0.25, 0.026, 0.022]);
                for (sx = [-0.15, 0.15]) translate([sx, -0.161, 0.29]) we_boxc([0.04, 0.012, 0.05]);
            }
            we_m_emit([0.35, 0.85, 1.0], e = 10.0)
                translate([0.212, -0.07, 0.22]) we_boxc([0.004, 0.04, 0.02]);
        }
        else if (type == "lamp")
        {
            // 钟楼钠灯组（手提，易碎）：板条木箱 + 稻草垫 + 琥珀色钠灯泡与铜灯头 + 镇流器 + 易碎警示条
            we_m_wood([0.42, 0.31, 0.19], s = 0.6)
            {
                translate([0, 0, 0.02]) we_boxc([0.50, 0.40, 0.04]);
                for (sy = [-1, 1], z = [0.10, 0.26]) translate([0, sy * 0.185, z]) we_boxc([0.50, 0.03, 0.10]);
                for (sx = [-1, 1]) translate([sx * 0.235, 0, 0.17]) we_boxc([0.03, 0.40, 0.30]);
            }
            gk_material([0.78, 0.66, 0.36], roughness = 0.98, metalness = 0.0)
                translate([0, 0, 0.24]) scale([0.22, 0.16, 0.06]) sphere(r = 1, $fn = 10);
            gk_material([0.96, 0.70, 0.32], roughness = 0.12, metalness = 0.0)
                translate([-0.05, 0.03, 0.31]) scale([0.15, 0.075, 0.075]) sphere(r = 1, $fn = 14);
            we_m_metal([0.62, 0.48, 0.26], r = 0.30)
                translate([0.13, 0.03, 0.31]) rotate([0, 90, 0]) cylinder(r = 0.042, h = 0.08, center = true, $fn = 10);
            we_m_grime([0.14, 0.15, 0.16], s = 0.6)
                translate([0.10, -0.10, 0.30]) gk_round_box([0.17, 0.11, 0.09], r = 0.01, segs = 1);
            we_m_hazard(0.5)
                for (sy = [-1, 1]) translate([0, sy * 0.202, 0.27]) we_boxc([0.30, 0.006, 0.05]);
        }
        else if (type == "thermos")
        {
            // 老周的保温壶（手提）：帆布挎包 + 军绿色掉漆保温壶 + 杯盖 + 背带
            gk_material([0.36, 0.37, 0.27], roughness = 0.92, metalness = 0.0)
                translate([0, 0, 0.11]) gk_round_box([0.30, 0.17, 0.22], r = 0.04, segs = 2);
            gk_material([0.25, 0.30, 0.19], roughness = 0.55, metalness = 0.3)
                translate([0.06, 0, 0.12]) cylinder(r = 0.062, h = 0.25, $fn = 14);
            gk_material([0.55, 0.55, 0.52], roughness = 0.6, metalness = 0.6)
                for (k = [0 : 2]) rotate([0, 0, k * 120 + 20]) translate([0.122, 0, 0.30]) we_boxc([0.006, 0.02, 0.03]);
            gk_material([0.19, 0.21, 0.15], roughness = 0.5, metalness = 0.2)
                translate([0.06, 0, 0.37]) cylinder(r = 0.066, h = 0.07, $fn = 14);
            gk_material([0.30, 0.25, 0.17], roughness = 0.9, metalness = 0.0)
                for (sx = [-0.11, 0.11]) translate([sx, 0, 0.26]) we_boxc([0.03, 0.18, 0.06]);
        }
        else if (type == "flint_core")
        {
            // 火石点火芯（1 货位，易碎）：重型警示钢减震防滚框架 + 4 根镀铬减震器 + 立式发光高能火石反应芯罐
            we_m_plate(we_HAZARD(), s = 1.0, rows = 1, cols = 2, chip = 0.10, frost = 0.03, seed = 323)
            {
                translate([0, 0, 0.07]) we_boxc([1.16, 1.16, 0.14]);
                for (sx = [-0.50, 0.50], sy = [-0.50, 0.50])
                    translate([sx, sy, 0.14]) we_slab([0.09, 0.09, 1.78]);
                for (z = [0.96, 1.88])
                    translate([0, 0, z]) we_frame_rect(w = 1.12, d = 1.12, bar = 0.08, h = 0.08);
            }
            // 四角斜拉镀铬弹簧减震拉杆（把核心悬浮在框架中央）
            we_m_chrome()
                for (sx = [-1, 1], sy = [-1, 1], z = [0.36, 1.56])
                    we_link([sx * 0.46, sy * 0.46, z], [sx * 0.28, sy * 0.28, z], 0.035, 6);
            // 合金上下端盖 + 4 根竖向约束肋 + 冷却环
            we_m_metal([0.36, 0.39, 0.43], r = 0.32)
            {
                translate([0, 0, 0.18]) cylinder(r = 0.42, h = 0.22, $fn = 14);
                translate([0, 0, 1.54]) cylinder(r = 0.42, h = 0.22, $fn = 14);
                for (z = [0.64, 0.96, 1.28])
                    translate([0, 0, z]) cylinder(r = 0.375, h = 0.07, center = true, $fn = 14);
                for (k = [0 : 3])
                    rotate([0, 0, k * 90 + 45]) translate([0.37, 0, 0.96]) we_boxc([0.06, 0.06, 1.22]);
            }
            we_m_emit(we_FLINT_GLW(), e = 24.0)
                translate([0, 0, 0.40]) cylinder(r = 0.32, h = 1.14, $fn = 14);
        }
    }
}

// ---- 共用小件 ----
// 极地重型绞盘锚桩（保持中心与高度契约供 WinchSystem 与脚本挂载）：倒角混凝土基础 + 锚板 + 警示粗钢桩 + 锻钢绞盘环 + 顶暖橙标灯
module nw_winch_post(winch = true)
{
    gk_flatten()
    {
        we_m_conc(we_CONC(), s = 1.8)
        {
            translate([0, 0, -0.3]) we_slab([1.55, 1.55, 1.45]);
            translate([0, 0, 1.15]) we_slab([1.22, 1.22, 0.24]);
        }
        we_m_grime([0.15, 0.16, 0.18], s = 1.0)
        {
            translate([0, 0, 1.39]) we_slab([0.92, 0.92, 0.12]);
            translate([0, 0, 1.50]) cylinder(r = 0.28, h = 1.15, $fn = 12);
            // 十字防滑锁缆横销
            translate([0, 0, 2.38]) rotate([0, 90, 0]) cylinder(r = 0.09, h = 0.92, center = true, $fn = 8);
            translate([0, 0, 2.38]) rotate([90, 0, 0]) cylinder(r = 0.09, h = 0.92, center = true, $fn = 8);
        }
        we_m_hazard(0.5)
            translate([0, 0, 1.85]) cylinder(r = 0.305, h = 0.42, center = true, $fn = 12);
        we_m_paint(we_HAZARD())
            translate([0, 0, 2.66]) cylinder(r = 0.34, h = 0.10, $fn = 12);
        translate([0, 0, 2.75]) we_beacon_lamp(r = 0.15, c = we_LAMP_WARM(), e = 16.0);
    }
}

// 旧车辙（无几何）：沿 path 铺一对“别人开过”的轮迹——压实的轮印 + 两侧积雪垄，
// 告诉玩家这片雪原能越野过去。path 是本地 [[x, y], ...]（米，中心线），游戏用 Catmull-Rom 平滑。
//   gauge  两道轮迹的中心距（CN171 = 3.1 m）
//   wheel  轮胎宽度（m），决定轮印与雪垄的尺寸
//   age    0 新鲜 .. 1 被新雪盖住：轮印更淡、雪垄更低更圆
//   firm   true = 轮迹里的深雪已被压实，按浅雪路况行驶；false 只是视觉提示
// 轮印与雪垄按脚下地表区分（深雪高垄、浅雪矮垄、泥地泥垄、混凝土湿痕、砾石擦痕），无需另配。
module nw_trail(path, gauge = 3.1, wheel = 0.62, age = 0.35, firm = true, collision = "none")
{
    // 节点元数据只保留扁平向量：把路径摊平给子节点，LevelIndex 读 nw_trail_line。
    nw_trail_line(xy = [for (p = path) each [p[0], p[1]]], gauge = gauge, wheel = wheel, age = age, firm = firm);
}

module nw_trail_line(xy, gauge, wheel, age, firm, collision = "none") {}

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

// 加油岛（全图 5 处据点共用，对标油罐车工艺）：防溢混凝土岛 + 警示护角防撞柱 + 带罩顶棚双加油机（带油枪软管与数显屏）+
//   卧式碟形封头橙白储油罐（鞍座、绑带、顶部人孔护栏与爬梯、菱形危化标牌）
module nw_fuel_station()
{
    gk_flatten()
    {
        // 加油岛混凝土台 + 防撞护栏柱 + 警示边带
        we_m_conc(we_CONCD(), s = 2.2)
        {
            translate([0, 0, -0.25]) we_slab([8.8, 3.4, 0.58]);
            translate([0, 4.6, -0.25]) we_slab([9.2, 3.2, 0.45]);
        }
        we_m_hazard(0.6)
        {
            translate([0, -1.66, 0.18]) we_boxc([8.8, 0.12, 0.28]);
            for (sx = [-4.1, 4.1], sy = [-1.35, 1.35])
                translate([sx, sy, 0.72]) cylinder(r = 0.11, h = 0.85, center = true, $fn = 8);
        }
        // 加油岛遮雪钢顶棚（两立柱 + 挑檐 + 底部暖色工作灯）
        we_m_plate([0.22, 0.24, 0.27], s = 2.2, rows = 1, cols = 3, chip = 0.06, frost = 0.02, seed = 331)
        {
            for (sx = [-3.6, 3.6])
                translate([sx, 0.5, 0.30]) we_slab([0.32, 0.32, 3.55]);
            translate([0, 0.15, 3.92]) gk_round_box([8.8, 3.8, 0.28], r = 0.05, segs = 1);
        }
        we_m_snow(we_SNOW(), s = 1.6)
            translate([0, 0.15, 4.10]) scale([4.1, 1.7, 0.10]) sphere(r = 1, $fn = 10);
        for (sx = [-2.4, 2.4])
            translate([sx, -0.15, 3.74]) rotate([0, 90, 0]) we_flood_lamp(w = 0.34, h = 1.0, depth = 0.14, c = we_LAMP_WARM(), e = 16.0);

        translate([0,-1.79,3.90]) we_service_id("FUEL",3.30,0.71,[0.51,0.16,0.065]);
        for (i=[-1,1])
        {
            we_m_cladding([0.51,0.16,0.065]) translate([i*3.02,-1.74,3.91]) we_boxc([2.71,0.15,0.38]);
            we_m_metal(r=0.47) we_link([i*3.6,0.5,2.56],[i*3.6,-1.38,3.8],0.084,5);
        }
        // 两台极地重型加油机（圆角双色机壳 + 凹框屏幕 + 挂枪座 + 弯曲软管）
        for (sx = [-2.2, 2.2])
        {
            we_m_plate(we_TANKER(), s = 1.2, rows = 2, cols = 1, chip = 0.06, frost = 0.03, seed = 333)
                translate([sx, 0, 1.28]) gk_round_box([0.96, 0.74, 1.92], r = 0.05, segs = 2);
            we_m_metal([0.14, 0.15, 0.17], r = 0.42)
            {
                translate([sx, -0.39, 1.72]) we_win_frame(w = 0.74, h = 0.50, depth = 0.08, bar = 0.06);
                translate([sx + 0.52, -0.12, 1.45]) we_boxc([0.12, 0.16, 0.42]);
            }
            we_m_emit(we_LAMP_WARM(), e = 12.0)
                translate([sx, -0.38, 1.72]) we_boxc([0.60, 0.03, 0.36]);
            we_m_hose()
                gk_sweep([[sx + 0.50, -0.05, 1.95], [sx + 0.78, -0.18, 1.35], [sx + 0.68, -0.22, 0.85], [sx + 0.52, -0.12, 1.32]],
                         0.035, fn = 6, cap = "flat");
        }

        // 卧式大储油罐（碟形封头 + 白色反光腰带 + 3 鞍座与紧固箍带 + 顶部人孔阀组 + 排气管 + 后爬梯 + 危化标牌）
        translate([0, 4.6, 0])
        {
            we_m_plate(we_TANKER(), s = 2.4, rows = 1, cols = 3, chip = 0.06, frost = 0.035, seed = 335)
            {
                translate([0, 0, 1.62]) rotate([0, 90, 0]) cylinder(r = 1.18, h = 7.4, center = true, $fn = 20);
                for (sx = [-3.7, 3.7])
                    translate([sx, 0, 1.62]) scale([0.28, 1, 1]) sphere(r = 1.18, $fn = 20);
                for (x = [-2.0, 0, 2.0])
                    translate([x, 0, 2.65]) cylinder(r = 0.28, h = 0.34, $fn = 12);
            }
            we_m_plate(we_TANKERW(), s = 2.4, rows = 1, cols = 2, chip = 0.05, frost = 0.03, seed = 337)
                translate([0, 0, 1.62]) rotate([0, 90, 0]) cylinder(r = 1.20, h = 1.85, center = true, $fn = 20);
            we_m_grime([0.15, 0.16, 0.18], s = 1.4)
            {
                for (sx = [-2.7, 0, 2.7])
                {
                    translate([sx, 0, 0.2]) we_slab([0.42, 2.15, 0.68]);
                    translate([sx, 0, 1.62]) rotate([0, 90, 0]) cylinder(r = 1.225, h = 0.10, center = true, $fn = 20);
                }
                // 输油主管连向加油岛
                we_link([-1.8, -1.1, 0.65], [-1.8, -4.4, 0.45], 0.10, 6);
                we_link([ 1.8, -1.1, 0.65], [ 1.8, -4.4, 0.45], 0.10, 6);
            }
            we_m_metal([0.50, 0.52, 0.54], r = 0.38)
            {
                for (x = [-2.0, 0, 2.0])
                    translate([x, 0, 2.98]) cylinder(r = 0.32, h = 0.06, $fn = 12);
                // 端部爬梯
                for (sy = [-0.22, 0.22])
                    translate([4.15, sy, 0.2]) cylinder(r = 0.028, h = 2.6, $fn = 6);
                for (z = [0.5 : 0.35 : 2.65])
                    translate([4.15, 0, z]) we_boxc([0.05, 0.46, 0.035]);
            }
            we_m_paint([0.62, 0.07, 0.05])
                translate([-2.4, -1.20, 1.62]) rotate([0, 45, 0]) we_boxc([0.42, 0.05, 0.42]);
            we_m_snow(we_SNOW(), s = 1.4)
                translate([0, 0.25, 2.74]) scale([3.2, 0.55, 0.09]) sphere(r = 1, $fn = 10);
        }
    }
}

// Shared by the live garage and the isolated refit view. +Y faces the apron.
function nw_garage_lane_x(k) = 13.5-9*k;

module nw_service_shed()
{
    // 屋檐上的公司标牌，保留各工位原有的编号和入口净高。
    translate([0,-1.42,11.42]) rotate([90,0,180])
    {
        we_m_metal([0.046,0.071,0.096]) we_boxc([17.6,2.54,0.34]);
        we_m_paint([1,0.235,0.025]) translate([0,-1.14,0.18]) we_boxc([17.6,0.17,0.045]);
        translate([-7.29,0.08,0.16]) _we_snowline_peak(1.96,0.055);
        we_m_paint([0.96,0.97,1]) translate([1.19,0.08,0.16]) linear_extrude(height=0.055)
            text("SNOWLINE FREIGHT",size=1.24,halign="center",valign="center",$fn=8);
        we_m_emit([1,0.68,0.34],e=3) translate([0,1.22,0.18]) we_boxc([17.6,0.065,0.075]);
    }
    // 重卡检修车棚（朝北敞口、净高 > 8.5 m，保持内部停放区完全空旷）：
    //    混凝土护墙脚 + 瓦楞钢三面围护 + H 型钢柱与屋架桁架 + 室内黄色桥式行车梁 + 后墙工具柜与废油桶
    translate([0, -11, 0]) scale([1.48, 1.13, 1])
    {
        we_m_conc(we_CONCD(), s = 3.2)
        {
            translate([0, -7.5, 0]) we_slab([28.4, 1.0, 1.8]);
            for (sx = [-13.6, 13.6]) translate([sx, 0, 0]) we_slab([1.0, 16.0, 1.8]);
        }
        we_m_cladding([0.24,0.27,0.31],6.4)
        {
            translate([0, -7.5, 1.8]) we_slab([28.0, 0.55, 8.2]);
            for (sx = [-13.6, 13.6]) translate([sx, 0, 1.8]) we_slab([0.55, 15.6, 8.2]);
        }
        for (k=[0:3])
            translate([nw_garage_lane_x(k)/1.48,8.32,9.55]) rotate([0,0,180])
                we_service_id(str("0",k+1),2.5,1.6,[0.56,0.19,0.07]);
        for (i=[-1,1])
        {
            translate([i*13.91,0,0]) rotate([0,0,i*90])
            {
                for (k=[-1,0,1]) translate([k*5.13,-0.06,7.23]) we_shift_windows(4.08,3,k+11,1.84);
                translate([0,-0.08,3.8]) we_air_intake(3.6,1.8);
            }
            translate([i*10,-7.84,6.9]) we_shift_windows(5.32,3,i+2);
            translate([i*8,7.95,9.74]) we_m_cladding([0.56,0.19,0.07]) we_boxc([9.44,0.51,0.4]);
        }
        translate([0,-8.28,0]) we_access_ladder(10.58);
        // 外置钢结构柱、檐口包边、双坡工业屋架与屋顶排风球
        we_m_plate(we_STEELD(), s = 2.8, rows = 2, cols = 3, chip = 0.08, frost = 0.02, seed = 347)
        {
            for (sx = [-13.6, -6.8, 0, 6.8, 13.6])
                translate([sx, -7.8, 0]) we_slab([0.65, 0.65, 10.2]);
            for (sx = [-13.6, 13.6], sy = [-7.6, -2.4, 2.8, 7.8])
                translate([sx, sy, 0]) we_slab([0.75, 0.75, 10.2]);
            // 门楣钢桁架与双坡屋面骨架
            translate([0, 7.8, 9.8]) we_boxc([28.2, 0.72, 0.85]);
            translate([0, 0, 10.25]) we_boxc([29.4, 16.8, 0.55]);
            // 屋顶脊坡（防雪压垮）
            hull()
            {
                translate([0, 0, 10.5]) we_boxc([29.2, 16.6, 0.16]);
                translate([0, 0, 12.1]) we_boxc([29.2, 1.4, 0.16]);
            }
            for (sx = [-7, 7]) translate([sx, -2.0, 11.9]) cylinder(r = 0.72, h = 0.85, $fn = 10);
        }
        // 车棚内部顶部黄色桥式维修行车梁（z = 8.9 m，完全高于重卡 4.1 m）+ 入口黄黑防撞柱
        we_m_plate(we_HAZARD(), s = 1.8, rows = 1, cols = 4, chip = 0.08, frost = 0.03, seed = 349)
        {
            translate([0, 1.5, 8.95]) we_boxc([26.4, 0.55, 0.65]);
            translate([4.5, 1.5, 8.35]) we_boxc([1.6, 1.2, 0.72]);
        }
        we_m_hazard(0.6)
            for (sx = [-13.6, 13.6]) translate([sx, 8.05, 1.35]) we_boxc([0.92, 0.92, 2.7]);
        we_m_snow(we_SNOW(), s = 3.0)
            hull()
            {
                translate([0, 0, 10.65]) we_boxc([28.6, 16.0, 0.16]);
                translate([0, 0, 12.30]) we_boxc([28.6, 1.6, 0.16]);
            }
        // 车棚顶三盏带罩工业冷白吊灯 + 门楣中央警示灯
        for (sx = [-8, 0, 8])
            translate([sx, 4.2, 9.55]) rotate([0, 90, 0]) we_flood_lamp(w = 0.45, h = 2.1, depth = 0.22, c = we_LAMP_COLD(), e = 18.0);
    }
}

// ---- G1 3 号升降井地表站（车库：玩家大本营，与地下城 3 号升降井直连；局部 +Y = 北） ----
module nw_garage(label = "LIFT 03")
{
    gk_flatten()
    {
        // 1. 地下城 3 号升降井井架 + 井口装甲房 + 卷扬机房（斜撑拉腿 + 双辐条天轮 + 提升钢缆）
        translate([-29, -14, 0])
        {
            // 井口装甲混凝土主房（护角壁柱 + 防爆卷帘门 + 侧控制观景窗 + 屋顶防雪檐）
            we_m_conc(we_CONC(), s = 3.2)
            {
                we_slab([12.4, 12.4, 7.6]);
                for (sx = [-6.25, 6.25], sy = [-6.25, 6.25])
                    translate([sx, sy, 3.8]) we_boxc([1.15, 1.15, 7.8]);
                translate([0, 0, 7.75]) we_frame_rect(w = 13.0, d = 13.0, bar = 0.55, h = 0.65);
            }
            translate([0,6.51,7.52]) rotate([0,0,180]) we_service_id(label,6,1.01,[0.56,0.19,0.07]);
            translate([-11.5,1.48,2.7]) rotate([0,0,180]) we_air_intake(5.28,2.36,9);
            translate([6.21,1.8,0]) rotate([0,0,90]) we_airlock([0.56,0.19,0.07]);
            translate([6.66,-3.8,0]) rotate([0,0,90]) we_heat_pair(7.5,[0.56,0.19,0.07]);
            we_m_metal(we_STEELD(),r=0.46)
                for (z=[0.48:0.42:5]) translate([0,6.39,z]) we_boxc([5.75,0.08,0.10]);
            // 北侧进出井大门框 + 控制观察窗（带中挺与雨檐）
            we_m_plate([0.19, 0.21, 0.24], s = 2.2, rows = 3, cols = 2, chip = 0.08, frost = 0.02, seed = 341)
            {
                translate([0, 6.24, 2.55]) we_boxc([5.8, 0.24, 5.1]);
                translate([0, 6.65, 5.25]) rotate([14, 0, 0]) we_boxc([6.4, 1.1, 0.16]);
                // 西侧卷扬机动力房（供提升缆线锚入）
                translate([-11.5, -2.0, 2.6]) gk_round_box([7.8, 6.8, 5.2], r = 0.14, segs = 1);
            }
            we_m_hazard(0.7)
                for (sx = [-3.1, 3.1]) translate([sx, 6.32, 2.4]) we_boxc([0.36, 0.32, 4.8]);
            we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            {
                translate([0, 6.26, 6.15]) we_win_frame(w = 6.6, h = 1.25, depth = 0.18, bar = 0.12);
                for (x = [-1.65, 0, 1.65]) translate([x, 6.27, 6.15]) we_boxc([0.10, 0.16, 1.1]);
            }
            we_m_emit(we_LAMP_WARM(), e = 10.0)
                translate([0, 6.20, 6.15]) we_boxc([6.3, 0.06, 0.98]);
            we_m_glass()
                translate([0, 6.26, 6.15]) we_boxc([6.34, 0.03, 1.00]);
            // 四腿 X 撑矿山井架塔（7° 收分 + 4 层圈梁 + 四面 X 斜撑 + 后斜抗推撑腿 + 顶天轮房）
            we_m_plate([0.20, 0.22, 0.25], s = 3.0, rows = 3, cols = 2, chip = 0.08, frost = 0.02, seed = 343)
            {
                for (sx = [-1, 1], sy = [-1, 1])
                    translate([sx * 4.2, sy * 4.2, 15.0]) rotate([sy * 7, sx * -7, 0]) we_boxc([0.56, 0.56, 30.4]);
                for (z = [8, 15, 22, 29])
                {
                    rz = 4.2 - (z - 15.0) * tan(7);
                    translate([0, 0, z]) we_frame_rect(w = rz * 2 + 0.5, d = rz * 2 + 0.5, bar = 0.34, h = 0.34);
                    if (z < 29)
                    {
                        r2 = 4.2 - (z + 7 - 15.0) * tan(7);
                        for (sy = [-1, 1])
                        {
                            we_link([-rz, sy * rz, z], [r2, sy * r2, z + 7], 0.14, 4);
                            we_link([rz, sy * rz, z], [-r2, sy * r2, z + 7], 0.14, 4);
                        }
                        for (sx = [-1, 1])
                        {
                            we_link([sx * rz, -rz, z], [sx * r2, r2, z + 7], 0.14, 4);
                            we_link([sx * rz, rz, z], [sx * r2, -r2, z + 7], 0.14, 4);
                        }
                    }
                }
                // 两根斜向抗拉后撑腿（从天轮平台斜扎向卷扬机房方向）
                for (sy = [-2.2, 2.2])
                    we_link([-2.4, sy, 29.2], [-11.0, sy - 1.5, 4.8], 0.42, 6);
                // 顶天轮检修平台与轴承座
                translate([0, 0, 29.8]) we_boxc([6.2, 6.2, 0.55]);
                for (sy = [-2.0, 2.0]) translate([0, sy, 32.3]) we_boxc([1.2, 0.65, 4.6]);
            }
            // 双辐条巨型黄色天轮 + 提升钢丝绳（从天轮斜下进入卷扬机房）
            for (sy = [-1.25, 1.25])
            {
                we_m_plate(we_HAZARD(), s = 1.4, rows = 1, cols = 2, chip = 0.10, frost = 0.03, seed = 345)
                {
                    translate([0, sy, 32.5]) rotate([90, 0, 0]) rotate_extrude($fn = 20)
                        translate([2.15, 0, 0]) square([0.32, 0.28], center = true);
                    for (k = [0 : 5])
                        translate([0, sy, 32.5]) rotate([0, k * 30, 0]) we_boxc([4.25, 0.14, 0.14]);
                }
                we_m_grime([0.12, 0.13, 0.14], s = 1.0)
                {
                    translate([0, sy, 32.5]) rotate([90, 0, 0]) cylinder(r = 0.48, h = 0.45, center = true, $fn = 12);
                    // 垂直入井钢缆 + 斜向卷扬机钢缆
                    we_link([0, sy, 32.5], [0, sy, 7.6], 0.06, 4);
                    we_link([-1.4, sy, 33.8], [-11.5, sy - 1.5, 4.6], 0.06, 4);
                }
            }
            we_m_paint(we_HAZARD())
                translate([0, 0, 30.9]) we_frame_rect(w = 6.1, d = 6.1, bar = 0.08, h = 0.08);
            we_m_snow(we_SNOW(), s = 2.4)
            {
                translate([0, 0, 7.75]) we_boxc([11.8, 11.8, 0.28]);
                translate([-11.5, -2.0, 5.32]) we_boxc([7.5, 6.4, 0.24]);
            }
            translate([0, 0, 35.1]) we_beacon_lamp(r = 0.40, c = we_LAMP_RED(), e = 22.0);
        }

        nw_service_shed();

        // 3. 地表站供暖锅炉房 + 外部热交换罐 + 保温蒸汽管汇 + 回火钢烟囱（shaft_heat 完成后冒汽亮灯）
        translate([-33, 4, 0])
        {
            we_m_conc(we_CONCD(), s = 2.8)
            {
                we_slab([10.4, 8.4, 6.2]);
                for (sx = [-5.25, 5.25], sy = [-4.25, 4.25])
                    translate([sx, sy, 3.1]) we_boxc([0.85, 0.85, 6.4]);
                translate([0, 0, 6.35]) we_frame_rect(w = 10.8, d = 8.8, bar = 0.45, h = 0.55);
            }
            we_m_plate([0.24, 0.27, 0.30], s = 2.0, rows = 2, cols = 2, chip = 0.08, frost = 0.02, seed = 351)
            {
                // 侧面进气百叶罩 + 屋顶热交换器箱 + 防爆检修门 + 墙面配电仪表箱
                translate([5.25, 0, 2.1]) we_boxc([0.16, 1.6, 2.8]);
                translate([-2.0, 4.25, 2.6]) gk_round_box([2.2, 0.32, 1.8], r = 0.05, segs = 1);
                translate([1.8, 0.5, 6.95]) gk_round_box([4.2, 3.6, 1.4], r = 0.10, segs = 1);
                // 两根保温供暖主管（向东接出，配橙色管箍）
                for (sz = [2.4, 3.8])
                    translate([5.0, 0, sz]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 8.4, $fn = 10);
            }
            we_m_paint(we_TANKER())
                for (x = [6.5, 9.5, 12.5], sz = [2.4, 3.8])
                    translate([x, 0, sz]) rotate([0, 90, 0]) cylinder(r = 0.47, h = 0.18, center = true, $fn = 10);
            we_m_grime([0.14, 0.15, 0.16], s = 1.2)
            {
                for (x = [8.0, 12.0]) translate([x, 0, 1.2]) we_boxc([0.36, 1.2, 2.4]);
                for (sx = [-3, 0, 3])
                    translate([sx, -4.22, 3.6]) we_win_frame(w = 1.75, h = 1.30, depth = 0.16, bar = 0.12);
            }
            translate([0,-4.39,5.46]) we_service_id("HEAT",4.72,0.96,[0.56,0.19,0.07]);
            translate([0,-4.3,1.43]) we_air_intake(7.8,1.6);
            translate([1.8,-1.34,6.97]) we_air_intake(3.76,1.06);
            // 回火耐热钢主烟囱（混凝土墩 + 双钢箍 + 防雨伞 + 爬梯）
            we_m_conc(we_CONC(), s = 2.0)
                translate([-3.0, 2.0, 0]) cylinder(r = 1.55, h = 1.6, $fn = 12);
            we_m_heat(2.4, seed = 353)
                translate([-3.0, 2.0, 1.5]) cylinder(r1 = 1.15, r2 = 0.92, h = 15.6, $fn = 14);
            we_m_paint([0.55, 0.18, 0.10])
                translate([-3.0, 2.0, 14.5]) cylinder(r = 1.00, h = 1.4, $fn = 14);
            we_m_snow(we_SNOW(), s = 2.0)
                translate([0, 0, 6.26]) we_boxc([9.8, 7.8, 0.22]);
        }

        // 4. 仓储区重型工业货架（带交叉斜撑与警示托梁）+ 码放的极地物资箱（装饰）
        translate([29, -11, 0])
        {
            we_m_grime([0.16, 0.18, 0.21], s = 2.0)
            {
                for (sx = [-6.0, 0, 6.0], sy = [-2.2, 2.2])
                    translate([sx, sy, 0]) we_slab([0.28, 0.28, 5.4]);
                for (sx = [-6.0, 0, 6.0])
                {
                    we_link([sx, -2.2, 0.4], [sx, 2.2, 3.3], 0.08, 4);
                    we_link([sx, 2.2, 0.4], [sx, -2.2, 3.3], 0.08, 4);
                }
            }
            we_m_paint(we_HAZARD())
                for (z = [1.6, 3.4, 5.1], sy = [-2.2, 2.2])
                    translate([0, sy, z]) we_boxc([12.4, 0.16, 0.18]);
            we_m_metal([0.30, 0.32, 0.35], r = 0.55)
                for (z = [1.65, 3.45]) translate([0, 0, z]) we_boxc([12.2, 4.4, 0.08]);
            // 货架上码放的极地保温箱（橙/军绿/木箱错落）
            for (k = [0 : 4])
            {
                we_m_plate(k % 2 == 0 ? we_TANKER() : [0.24, 0.30, 0.24], s = 1.0, rows = 1, cols = 2, chip = 0.08, frost = 0.04, seed = 360 + k)
                    translate([-4.5 + k * 2.25, 0, 2.32]) gk_round_box([1.65, 3.5, 1.25], r = 0.06, segs = 1);
            }
            we_m_wood([0.36, 0.27, 0.18], s = 1.0)
                for (k = [0 : 2])
                    translate([-3.6 + k * 3.6, 0, 4.15]) we_boxc([2.2, 3.0, 1.25]);
            we_m_snow(we_SNOW(), s = 1.6)
                translate([0, 0, 4.82]) we_boxc([10.5, 3.2, 0.12]);
        }
    }
    for (p = [[-37, -22], [36, -5], [-39, 15]])
        translate([p[0], p[1], 0]) we_prop_light_mast();
    translate([-33, 18, 0]) nw_fuel_station();
    nw_parking_lines();
}

module nw_garage_heat()
{
    gk_flatten()
    {
        // 烟囱顶翻涌蒸汽团（多层渐变半软云团）+ 锅炉房温暖炉火窗与暖光管道指示灯
        translate([-36,6,17.4]) we_boiler_vent(41);
        we_m_emit(we_LAMP_WARM(), e = 20.0)
        {
            for (sx = [-3, 0, 3]) translate([-33 + sx, -0.24, 3.6]) we_boxc([1.52, 0.06, 1.05]);
            translate([-36, 6, 17.2]) cylinder(r = 1.02, h = 0.36, $fn = 12);
        }
    }
}

// ---- L1 南堆场 1 号装车站：跨车道龙门料仓 + 液压颚式溜槽门 + 侧挂操作室 + 桁架上料皮带机；车道沿 X ----
//   严格维持 sx = ±5.5、sy = ±6.2 支腿间距与 z >= 5.3 m 溜槽净空，保证 CN171（高 4.1 m）无障碍驶入装货！
module nw_flint_loader()
{
    nw_work_apron(kind="loader");
    gk_flatten()
    {
        // 混凝土腿墩 + 车道两侧斜纹防撞导向埂
        we_m_conc(we_CONC(), s = 2.4)
        {
            for (sx = [-5.5, 5.5], sy = [-6.2, 6.2])
                translate([sx, sy, -0.3]) we_slab([1.75, 1.75, 1.25]);
            for (sy = [-6.2, 6.2])
                translate([0, sy, 0.28]) we_boxc([12.8, 1.2, 0.56]);
        }
        we_m_hazard(0.7)
            for (sy = [-5.58, 5.58]) translate([0, sy, 0.38]) we_boxc([11.8, 0.12, 0.36]);
        // 门式承重工字钢柱 + 对角斜腋撑 + 上下纵横大梁（铆接锻钢装甲质感，避免大尺度豹纹锈斑）
        we_m_plate([0.16, 0.17, 0.19], s = 2.2, rows = 3, cols = 1, chip = 0.12, frost = 0.02, seed = 370)
        {
            for (sx = [-5.5, 5.5], sy = [-6.2, 6.2])
            {
                translate([sx, sy, 0.95]) we_slab([0.92, 0.92, 6.65]);
                // 沿 X 方向的腋撑（不侵入车道宽度）
                we_link([sx, sy, 5.0], [sx * 0.65, sy, 7.4], 0.24, 5);
                // 沿 Y 方向的高位斜撑（z >= 5.6 m，高于车顶）
                we_link([sx, sy, 5.6], [sx, sy * 0.70, 7.4], 0.22, 5);
            }
            for (sy = [-6.2, 6.2]) translate([0, sy, 7.4]) we_boxc([12.4, 0.78, 0.85]);
            for (sx = [-5.5, 5.5]) translate([sx, 0, 7.4]) we_boxc([0.78, 13.4, 0.85]);
            // 溜槽下方液压驱动缸筒 + 双颚式下料门
            for (sy = [-1.45, 1.45])
                translate([0, sy, 5.65]) rotate([0, 90, 0]) cylinder(r = 0.16, h = 2.4, center = true, $fn = 10);
            translate([0, 0, 5.32]) we_boxc([2.2, 2.2, 0.22]);
        }
        we_m_chrome()
            for (sy = [-1.45, 1.45])
                translate([0, sy, 5.65]) rotate([0, 90, 0]) cylinder(r = 0.08, h = 3.2, center = true, $fn = 8);
        // 装甲钢矿石主料仓（错缝装甲板 + 外部密集竖肋与腰梁 + 顶部防雪罩 + 锥形下料斗）
        we_m_plate(we_ARMOR(), s = 2.4, rows = 3, cols = 3, chip = 0.09, frost = 0.02, seed = 371)
        {
            translate([0, 0, 10.95]) gk_round_box([10.4, 9.4, 6.6], r = 0.16, segs = 1);
            // 料仓四壁加劲竖肋 + 两道环向腰梁
            for (sy = [-4.78, 4.78], x = [-4.2 : 2.1 : 4.2])
                translate([x, sy, 10.95]) we_boxc([0.28, 0.26, 6.5]);
            for (sx = [-5.28, 5.28], y = [-3.6 : 1.8 : 3.6])
                translate([sx, y, 10.95]) we_boxc([0.26, 0.28, 6.5]);
            for (z = [9.2, 12.6])
                translate([0, 0, z]) we_frame_rect(w = 10.8, d = 9.8, bar = 0.26, h = 0.28);
            // 顶部检修走台板 + 顶部进料除尘棚
            translate([0, 0, 14.35]) we_boxc([11.8, 10.8, 0.24]);
            translate([0, -0.8, 15.65]) gk_round_box([5.4, 5.2, 2.4], r = 0.12, segs = 1);
        }
        // 倒锥形下料漏斗（z = 5.3..7.7 m）
        we_m_plate([0.22, 0.23, 0.25], s = 1.8, rows = 2, cols = 2, chip = 0.16, frost = 0.10, seed = 373)
            translate([0, 0, 5.35]) rotate([0, 0, 45]) cylinder(r1 = 1.35, r2 = 4.2, h = 2.4, $fn = 4);
        // 顶部四周黄色安全栏杆 + 侧爬梯 + 悬挑玻璃司磅操作室（挂在东侧高处，俯瞰装车车道）
        we_m_paint(we_HAZARD())
        {
            translate([0, 0, 15.35]) we_frame_rect(w = 11.7, d = 10.7, bar = 0.08, h = 0.08);
            for (sx = [-5.8, 0, 5.8], sy = [-5.3, 5.3])
                translate([sx, sy, 14.9]) we_boxc([0.08, 0.08, 0.96]);
        }
        we_m_metal([0.42, 0.44, 0.46], r = 0.42)
        {
            for (sx = [4.9, 5.4]) translate([sx, 6.68, 0.8]) cylinder(r = 0.035, h = 13.8, $fn = 5);
            for (z = [1.2 : 0.45 : 14.2]) translate([5.15, 6.68, z]) we_boxc([0.52, 0.06, 0.04]);
        }
        translate([6.45,-4.23,9.1]) we_shift_windows(1.85,2,32,1.04);
        translate([6.45,-4.29,8.25]) we_service_id("WT",1.72,0.54,we_STEELD());
        translate([6.45, -2.6, 8.95])
        {
            we_m_plate(we_HAZARD(), s = 1.6, rows = 2, cols = 2, chip = 0.08, frost = 0.04, seed = 375)
                gk_round_box([2.4, 3.2, 2.55], r = 0.08, segs = 2);
            we_m_metal([0.12, 0.13, 0.14], r = 0.45)
                translate([1.22, 0, 0.15]) rotate([0, 0, 90]) we_win_frame(w = 2.4, h = 1.15, depth = 0.12, bar = 0.10);
            we_m_emit(we_LAMP_WARM(), e = 9.0)
                translate([1.16, 0, 0.15]) we_boxc([0.05, 2.18, 0.95]);
            we_m_glass()
                translate([1.22, 0, 0.15]) we_boxc([0.03, 2.20, 0.97]);
        }
        // 料仓南北面分段带框冰蓝料位指示仪（竖挺分 5 格 + 克制亮度避免过曝成灯管）+ 车道照明带罩灯
        we_m_metal([0.13, 0.14, 0.16], r = 0.45)
        {
            for (sy = [-4.76, 4.76])
            {
                translate([0, sy, 10.95]) we_win_frame(w = 6.8, h = 0.62, depth = 0.18, bar = 0.11);
                for (dx = [-2.0, -0.7, 0.7, 2.0])
                    translate([dx, sy, 10.95]) we_boxc([0.16, 0.18, 0.52]);
            }
        }
        we_m_emit(we_FLINT_GLW(), e = 7.0)
            for (sy = [-4.73, 4.73]) translate([0, sy, 10.95]) we_boxc([6.45, 0.05, 0.34]);
        for (sx = [-4.0, 4.0])
            translate([sx, 0, 7.15]) rotate([0, 90, 0]) we_flood_lamp(w = 0.46, h = 1.45, depth = 0.18, c = we_LAMP_COLD(), e = 22.0);
        translate([0, -0.8, 16.95]) we_beacon_lamp(r = 0.34, c = we_LAMP_RED(), e = 22.0);
        we_m_snow(we_SNOW(), s = 2.0)
        {
            translate([0, 1.5, 14.52]) we_boxc([10.4, 5.2, 0.24]);
            translate([0, -0.8, 16.90]) we_boxc([5.2, 5.0, 0.18]);
        }

        // 桁架式上料斜皮带机：从南侧矿堆受料斗斜升至料仓顶（带防风弧顶罩 + X 撑支腿 + 矿料带）
        translate([0, -19.5, 7.6]) rotate([27, 0, 0])
        {
            we_m_plate([0.28, 0.31, 0.35], s = 2.4, rows = 1, cols = 4, chip = 0.08, frost = 0.02, seed = 377)
            {
                for (sy = [-1.15, 1.15])
                {
                    translate([sy, 0, 0]) we_boxc([0.20, 31.0, 0.22]);
                    translate([sy, 0, 1.35]) we_boxc([0.18, 31.0, 0.18]);
                }
                for (ly = [-14 : 3.5 : 14])
                {
                    translate([0, ly, 0]) we_boxc([2.4, 0.18, 0.18]);
                    for (sy = [-1.15, 1.15])
                        translate([sy, ly, 0.68]) we_boxc([0.16, 0.16, 1.35]);
                    // 拱形防风罩肋
                    translate([0, ly, 1.65]) we_boxc([2.35, 0.55, 0.22]);
                }
                // 封闭弧顶防风雪廊罩
                translate([0, 0, 1.45]) we_boxc([2.45, 30.0, 0.18]);
            }
            we_m_grime([0.10, 0.11, 0.13], s = 1.4)
                translate([0, 0, 0.35]) we_boxc([1.85, 30.2, 0.32]);
        }
        // 上料皮带门式支腿 + 地面受料斗
        we_m_grime([0.16, 0.17, 0.19], s = 2.0)
        {
            for (k = [0 : 3])
            {
                ly = -31.0 + k * 6.5;
                lh = 1.4 + k * 3.3;
                for (sx = [-1.35, 1.35])
                    translate([sx, ly, 0]) we_slab([0.38, 0.38, lh]);
                translate([0, ly, lh]) we_boxc([3.1, 0.38, 0.38]);
            }
            // 南侧受料漏斗箱
            translate([0, -33.2, 0.9]) rotate([0, 0, 45]) cylinder(r1 = 1.6, r2 = 3.2, h = 2.2, $fn = 4);
        }
    }
    translate([-6, -34, 0]) we_prop_ore_heap(r = 11, h = 7, seed = 31);
    translate([12, -30, 0]) we_prop_ore_heap(r = 8, h = 5, seed = 32);
}

// ---- L2 工业区综合仓库：后排重载瓦楞钢库房 + 前排轨道双梁门式起重机 + 露天存货；局部 +Y = 北 ----
//   货物队列停在本地 y = -10，站点判定圈在本地 y = -7：保持门式吊支腿在 sx = -26, 18 且梁下净高 >= 10.5 m！
module nw_warehouse()
{
    nw_work_apron(kind="warehouse");
    gk_flatten()
    {
        // 1. 后排重载极地物流库房（混凝土勒脚 + 瓦楞钢墙体 + H 型钢壁柱 + 双坡雪顶 + 3 座带框卷帘门 + 侧调度室）
        translate([-4, 10, 0])
        {
            we_m_conc(we_CONC(), s = 3.6)
            {
                we_slab([34.4, 14.4, 2.2]);
                // 前装卸混凝土台沿（带防撞倒角）
                translate([0, -7.8, 0]) we_slab([34.4, 1.4, 0.45]);
            }
            we_m_cladding([0.27,0.30,0.34],7.1)
                translate([0, 0, 2.2]) we_slab([34.0, 14.0, 8.8]);
            we_m_plate(we_STEELD(), s = 3.0, rows = 2, cols = 4, chip = 0.08, frost = 0.02, seed = 381)
            {
                // 外部钢壁柱（每隔 6.8 m）
                for (x = [-17.0 : 6.8 : 17.0], sy = [-7.1, 7.1])
                    translate([x, sy, 0]) we_slab([0.65, 0.55, 11.2]);
                // 屋顶檐口包边 + 缓坡屋脊 + 屋顶暖通设备与排风罩
                translate([0, 0, 11.1]) we_boxc([35.2, 15.2, 0.55]);
                hull()
                {
                    translate([0, 0, 11.35]) we_boxc([35.0, 15.0, 0.16]);
                    translate([0, 0, 13.10]) we_boxc([35.0, 1.8, 0.16]);
                }
                for (x = [-10, 0, 10]) translate([x, 2.2, 12.6]) cylinder(r = 0.85, h = 1.1, $fn = 10);
                translate([12.5, -2.0, 12.2]) gk_round_box([3.6, 2.8, 1.5], r = 0.08, segs = 1);
            }
            for (i = [-1,0,1])
            {
                translate([i*10.5-2.29,-7.44,9.06]) we_service_id(str("0",i+2),2.43,2.16,i==0 ? [0.59,0.23,0.06] : [0.11,0.32,0.36]);
                translate([i*10.5+1.68,-7.39,9.04]) we_shift_windows(4.8,3,i+14,1.58);
                translate([i*10.5,-7.41,3.17]) we_shift_windows(6.35,5,i+42,0.73,false);
                for (s=[-1,1]) we_m_hose() translate([i*10.5+s*3.44,-7.32,3.53]) we_boxc([0.34,0.42,6.23]);
            }
            translate([16.12,-7.64,0.45]) we_access_ladder(10.99);
            for (i=[-1,1])
            {
                translate([i*17,3,0]) rotate([0,0,i*90])
                {
                    translate([0,-0.51,0]) we_heat_pair(10.35,[0.59,0.23,0.06]);
                    translate([i*2.18,-0.1,4.3]) we_air_intake(2.81,3.79,12);
                }
                translate([i*8.1,7.22,7.1]) rotate([0,0,180]) we_shift_windows(12.42,7,i+18,1.93);
            }
            // 3 座深凹槽条板钢卷帘装卸大门 + 门顶挑檐雨篷 + 防撞黄黑立柱 + 带罩暖光门灯
            for (dx = [-10.5, 0, 10.5])
            {
                we_m_cladding([0.22,0.25,0.28],4.5)
                {
                    translate([dx, -7.19, 3.3]) we_boxc([7.2, 0.24, 6.6]);
                    for (z = [0.6 : 0.72 : 6.2])
                        translate([dx, -7.35, z]) we_boxc([6.85, 0.08, 0.14]);
                }
                we_m_plate(we_STEEL(), s = 1.8, rows = 1, cols = 2, chip = 0.08, frost = 0.10, seed = 383)
                    translate([dx, -7.75, 6.85]) rotate([14, 0, 0]) we_boxc([7.6, 1.45, 0.18]);
                we_m_hazard(0.5)
                    for (bx = [-3.8, 3.8]) translate([dx + bx, -7.45, 1.15]) cylinder(r = 0.16, h = 2.3, center = true, $fn = 8);
                translate([dx, -7.25, 7.25]) rotate([0, 0, -90])
                    we_flood_lamp(w = 3.8, h = 0.26, depth = 0.22, c = we_LAMP_WARM(), e = 15.0);
            }
            // 西侧二层物流调度室观察窗（带钢框与暖光）
            we_m_metal([0.13, 0.14, 0.16], r = 0.45)
                translate([-17.08, -2.5, 7.6]) rotate([0, 0, 90]) we_win_frame(w = 5.4, h = 1.55, depth = 0.18, bar = 0.12);
            we_m_emit(we_LAMP_WARM(), e = 8.5)
                translate([-17.02, -2.5, 7.6]) we_boxc([0.06, 5.1, 1.28]);
            we_m_snow(we_SNOW(), s = 3.0)
                hull()
                {
                    translate([0, 0, 11.55]) we_boxc([34.4, 14.4, 0.16]);
                    translate([0, 0, 13.30]) we_boxc([34.4, 2.0, 0.16]);
                }
        }

        // 2. 轨道式重型双梁门式起重机（支腿位于 sx = -26, 18，y = -9，横跨货场）：
        //    地面双轨 + 走行台车轮箱 + A 形支腿 + 爬梯 + 双箱形桁架主梁 + 顶走道护栏 + 玻璃司机室 + 行车小车与双股吊钩
        translate([-4, -9, 0])
        {
            // 两端行走轨道 + 枕木
            we_m_grime([0.15, 0.16, 0.18], s = 1.6)
                for (sx = [-22, 22])
                    translate([sx, 0, 0.12]) we_boxc([0.55, 14.0, 0.24]);
            // 两侧 A 形门腿 + 底部走行平衡轮箱 + 顶双箱形主梁（净高 z = 11.4 m）
            we_m_plate(we_HAZARD(), s = 2.4, rows = 2, cols = 3, chip = 0.10, frost = 0.035, seed = 387)
            {
                for (sx = [-22, 22])
                {
                    // 底部台车大梁
                    translate([sx, 0, 0.95]) gk_round_box([1.45, 7.2, 0.92], r = 0.08, segs = 1);
                    // A 形双斜腿（脚下叉开 ±3.1 m、顶部收至 ±0.9 m）
                    for (sy = [-1, 1])
                        we_link([sx, sy * 3.1, 1.3], [sx, sy * 0.85, 11.8], 0.42, 6);
                    // 中间横系梁与顶鞍梁
                    translate([sx, 0, 6.2]) we_boxc([0.55, 4.4, 0.48]);
                    translate([sx, 0, 11.7]) we_boxc([1.25, 2.6, 0.72]);
                }
                // 双箱形主大梁（南北各一根，留出小车轨距）+ 悬挑端
                for (sy = [-0.85, 0.85])
                    translate([0, sy, 12.25]) we_boxc([48.5, 0.56, 1.25]);
                for (x = [-22 : 4.4 : 22])
                    translate([x, 0, 12.88]) we_boxc([0.28, 2.2, 0.22]);
                // 司机操纵室（挂在西侧门腿内侧高处，绝不阻挡中间货场）
                translate([-19.2, -1.5, 9.85]) gk_round_box([2.6, 2.0, 2.4], r = 0.08, segs = 2);
            }
            // 台车钢轮 + 防撞警示端 + 行车卷扬小车 + 吊钩滑车组（升在 z = 7.4 m 高处不碰车）
            we_m_grime([0.13, 0.14, 0.16], s = 1.2)
            {
                for (sx = [-22, 22], wy = [-2.8, -1.6, 1.6, 2.8])
                    translate([sx, wy, 0.42]) rotate([0, 90, 0]) cylinder(r = 0.34, h = 0.45, center = true, $fn = 10);
                // 小车架与卷扬滚筒（停在 x = -8，相对场景 -12）
                translate([-8, 0, 13.15]) we_boxc([2.6, 2.2, 0.65]);
                translate([-8, 0, 13.75]) rotate([0, 90, 0]) cylinder(r = 0.45, h = 1.6, center = true, $fn = 12);
                for (sy = [-0.28, 0.28])
                    we_link([-8, sy, 13.2], [-8, sy, 8.2], 0.055, 4);
                // 锻钢大吊钩
                translate([-8, 0, 7.25]) cylinder(r = 0.14, h = 0.45, center = true, $fn = 8);
                translate([-7.8, 0, 6.95]) rotate([0, 35, 0]) we_boxc([0.55, 0.18, 0.18]);
            }
            we_m_hazard(0.5)
            {
                for (sx = [-22, 22], sy = [-3.65, 3.65])
                    translate([sx, sy, 0.95]) we_boxc([1.48, 0.12, 0.56]);
                translate([-8, 0, 7.95]) gk_round_box([0.92, 0.72, 0.95], r = 0.05, segs = 1);
            }
            // 顶梁走道金属扶手 + 西侧门腿攀爬梯 + 司机室带框窗
            we_m_metal([0.13, 0.14, 0.16], r = 0.45)
            {
                translate([-19.2, -2.52, 10.0]) we_win_frame(w = 2.05, h = 1.15, depth = 0.12, bar = 0.10);
                for (sy = [-0.22, 0.22])
                    we_link([-22.55, sy + 2.8, 1.3], [-22.55, sy + 0.8, 12.2], 0.03, 5);
            }
            we_m_emit(we_LAMP_WARM(), e = 8.0)
                translate([-19.2, -2.46, 10.0]) we_boxc([1.82, 0.04, 0.94]);
            we_m_glass()
                translate([-19.2, -2.52, 10.0]) we_boxc([1.84, 0.02, 0.96]);
            // 主梁下两盏冷白货场投光灯 + 顶部警示红灯
            for (x = [-12, 12])
                translate([x, 0, 11.55]) rotate([0, 90, 0]) we_flood_lamp(w = 0.55, h = 0.85, depth = 0.20, c = we_LAMP_COLD(), e = 20.0);
            for (sx = [-22, 22])
                translate([sx, 0, 13.0]) we_beacon_lamp(r = 0.26, c = we_LAMP_RED(), e = 20.0);
        }

        // 3. 货场码放存货（装饰：2+1 金字塔落地的工字钢梁垛、法兰保温管垛、加筋木箱垛）
        we_m_wood([0.34, 0.25, 0.17], s = 0.9)
        {
            for (x = [17.5, 22.5]) translate([x, -1.1, 0.07]) we_boxc([0.28, 2.6, 0.14]);
            for (x = [17.5, 22.5]) translate([x, -1.1, 0.88]) we_boxc([0.24, 1.8, 0.10]);
        }
        we_m_plate([0.46, 0.30, 0.07], s = 1.8, rows = 1, cols = 3, chip = 0.12, frost = 0.05, seed = 391)
            for (g = [[-1.65, 0.48], [-0.55, 0.48], [-1.10, 1.27]])
            {
                translate([20, g[0], g[1]]) we_boxc([7.2, 0.50, 0.66]);
                translate([20, g[0], g[1] + 0.33]) we_boxc([7.2, 0.66, 0.08]);
                translate([20, g[0], g[1] - 0.33]) we_boxc([7.2, 0.66, 0.08]);
            }
        we_m_plate([0.55, 0.58, 0.61], s = 1.6, rows = 1, cols = 4, chip = 0.06, frost = 0.08, seed = 393)
            for (k = [0 : 3])
                translate([21, 4 + (k % 2) * 0.92, 0.45 + floor(k / 2) * 0.82]) rotate([0, 90, 0]) cylinder(r = 0.42, h = 6.2, center = true, $fn = 12);
        we_m_paint(we_TANKER())
            for (k = [0 : 3], dx = [-2.2, 2.2])
                translate([21 + dx, 4 + (k % 2) * 0.92, 0.45 + floor(k / 2) * 0.82]) rotate([0, 90, 0]) cylinder(r = 0.45, h = 0.16, center = true, $fn = 12);
        we_m_wood([0.38, 0.28, 0.18], s = 1.0)
            for (k = [0 : 3]) translate([-24 + (k % 2) * 1.65, 2 + floor(k / 2) * 1.65, 0.72]) we_boxc([1.42, 1.42, 1.42]);
        we_m_grime([0.15, 0.16, 0.17], s = 0.8)
            for (k = [0 : 3], z = [0.22, 1.22])
                translate([-24 + (k % 2) * 1.65, 2 + floor(k / 2) * 1.65, z]) we_frame_rect(w = 1.48, d = 1.48, bar = 0.08, h = 0.08);
    }
    for (p = [[-28, -15], [24, -15]])
        translate([p[0], p[1], 0]) we_prop_light_mast();
}

// N-017 四格运输半挂。原点是后部刚体中心，主销位于 +6.35 米。
module nw_semi(slots = 4, collision = "none")
{
    ext = slots == 5 ? 2.7 : 0;
    gk_flatten()
    {
        we_m_plate([0.22,0.26,0.27], s = 2.0, rows = 3, cols = 2, chip = 0.18, frost = 0.1, seed = 43)
            translate([2.05+ext/2,0,0.14]) we_boxc([10.8+ext,3.10,0.24]);
        we_m_paint([0.12,0.15,0.17])
        {
            for (s = [-1,1])
            {
                translate([0.42+ext/2,s*0.84,-0.21]) we_boxc([7.31+ext,0.20,0.49]);
                translate([2.05+ext/2,s*1.54,0.10]) we_boxc([10.82+ext,0.13,0.26]);
                translate([1.8,s*1.15,-0.48]) we_boxc([2.0,0.65,0.69]);
            }
            for (x = [-3:0.74:3.1+ext]) translate([x,0,-0.17]) we_boxc([0.12,2.96,0.33]);
            translate([-3.31,0,-0.58]) we_boxc([0.20,3.14,0.29]);
            translate([6.35+ext,0,-0.08]) cylinder(r=0.11,h=0.2,center=true);
        }
        we_m_paint(we_HAZARD())
        {
            for (s = [-1,1], x = [-3:0.90:7.1+ext])
                translate([x,s*1.62,0.09]) we_boxc([0.39,0.05,0.14]);
            for (x = [-2.65:2.7:5.46+ext])
                translate([x,0,0.26]) we_boxc([0.052,3.06,0.012]);
            for (y = [-1:0.4:1])
                translate([-3.42,y,-0.58]) rotate([30,0,0]) we_boxc([0.035,0.16,0.24]);
        }
        we_m_emit([1,0.07,0.02],e=5)
            for (s = [-1,1]) translate([-3.42,s*1.31,-0.56]) we_boxc([0.08,0.38,0.115]);
        we_m_emit(we_LAMP_WARM(),e=4)
            for (s = [-1,1], x = [-3.26,0,3,6,7.32+ext])
                translate([x,s*1.64,0.12]) we_boxc([0.11,0.04,0.07]);
    }
    translate([ext,0,0]) nw_legs();
    for (x = [-2.25,-0.45], s = [-1,1])
        translate([x,s*1.31,-1.07]) nw_semi_wheel(side=s);
}

module nw_legs(collision = "none")
{
    gk_flatten()
        for (s = [-1,1])
        {
            we_m_paint(we_HAZARD()) translate([3.1,s*1.10,-0.65]) we_boxc([0.34,0.34,1.08]);
            we_m_chrome() translate([3.1,s*1.10,-1.42]) we_boxc([0.21,0.21,0.76]);
            we_m_paint([0.15,0.17,0.17]) translate([3.1,s*1.10,-1.79]) we_boxc([0.55,0.49,0.10]);
        }
}

module nw_semi_wheel(side=1, collision="none")
{
    gk_flatten() we_truck_wheel(r=0.78,w=0.54,side=side,n=16,fn=24);
}

// Paint and concrete share a single surface. Distances are in metres, negative inside the stencil.
function _nw_strip(x, centre, half) = tx_sub(tx_abs(tx_sub(x, centre)), half);
function _nw_box(x, y, cx, cy, w, h) = tx_max(_nw_strip(x,cx,w/2), _nw_strip(y,cy,h/2));
function _nw_local(uv, centre, period) =
    tx_mul(period, tx_sub(tx_fract(tx_add(uv, 0.5-centre/period)), 0.5));

// Two 9 m bays per tile. Keep the centre clear for the steel inspection grating.
function _nw_bays(dy) =
    let(x = tx_abs(_nw_local(tx_mul(tx_u(),2),4.5,9)),
        y = _nw_local(tx_v(),dy-4.5,18),
        sides = _nw_box(x,y,3.5,0,0.23,15.2),
        stop = _nw_box(x,y,0,-7.5,7.2,0.22),
        corners = _nw_box(x,y,2.84,7.5,1.52,0.22),
        stripe = _nw_local(tx_add(tx_mul(tx_v(),24),tx_mul(x,0.86)),dy,0.75),
        hatch = tx_max(_nw_box(x,y,2.63,0,0.52,14.5),_nw_strip(stripe,0,0.14)))
    tx_painted_concrete(tx_min(sides,stop,corners,hatch));

// Stencilled numbers read from the yard (+Y). Segment order: top, middle, bottom, TL, TR, BL, BR.
function _nw_digit(x,y,d) =
    let(h = [for (i=[0:2]) _nw_box(x,y,0,0.96-i*0.96,1.14,0.21)],
        v = [for (j=[0:1], i=[0:1]) _nw_box(x,y,i-0.5,0.48-j*0.96,0.21,0.77)],
        mask = [[1,0,1,1,1,1,1],[0,0,0,0,1,0,1],[1,1,1,0,1,1,0],
                [1,1,1,0,1,0,1],[0,1,0,1,1,0,1]][d],
        parts = concat(h,v),
        p = [for (i=[0:6]) mask[i] ? parts[i] : 1])
    tx_min(tx_min(p[0],p[1],p[2]),tx_min(p[3],p[4],p[5],p[6]));

function _nw_bay_id(k,dy) =
    let(x = _nw_local(tx_u(),4.5,9),
        y = tx_mul(-1,_nw_local(tx_v(),dy+6,9)),
        id = tx_min(_nw_digit(tx_sub(0.8,x),y,0),_nw_digit(tx_sub(-0.8,x),y,k+1)))
    tx_painted_concrete(id);

function _nw_trailer_strip(dy) =
    let(x = tx_abs(_nw_local(tx_u(),0,22)),
        y = _nw_local(tx_v(),dy+17,22),
        dash = _nw_local(tx_mul(tx_v(),7),dy+17,22/7),
        sides = tx_max(_nw_box(x,y,3,0,0.21,20),_nw_strip(dash,0,1)),
        ends = _nw_box(x,tx_abs(y),0,10,6.2,0.2),
        arrow = tx_max(_nw_strip(tx_add(y,tx_mul(x,0.65)),0.6,0.15),tx_sub(x,1.55)))
    tx_painted_concrete(tx_min(sides,ends,arrow));

// Single-sided sheets on the flat apron. Leave clearance for the road surface, below the grating.
module _nw_floor_sheet(w=9,h=3)
{
    polyhedron(points=[[-w/2,-h/2,0.024],[-w/2,h/2,0.024],[w/2,h/2,0.024],[w/2,-h/2,0.024]],
               faces=[[0,1,2,3]]);
}

// Keep the turning area open. Short broken guides lead into the four numbered bays.
function _nw_forecourt(dy) =
    let(x = tx_abs(_nw_local(tx_mul(tx_u(),2),4.5,9)),
        y = _nw_local(tx_v(),dy+16.5,18),
        guide = tx_max(_nw_box(x,y,3.5,-4.5,0.22,7.6),_nw_strip(_nw_local(tx_mul(tx_v(),6),dy,3),0,0.85)),
        tip = tx_max(_nw_strip(tx_sub(y,tx_mul(x,0.78)),-6.5,0.18),tx_sub(x,1.36)),
        stem = _nw_box(x,y,0,-4.9,0.34,3.2),
        yield = tx_max(_nw_strip(y,6.9,0.14),_nw_strip(_nw_local(tx_mul(tx_u(),6),1.5,3),0,0.94)))
    tx_painted_concrete(tx_min(guide,tip,stem,yield));

// Three 10.5 m door axes at x = -14.5, -4, 6.5. Leave the cargo row and crane rails clear.
function _nw_dock() =
    let(x = tx_abs(_nw_local(tx_mul(tx_u(),2),-4,10.5)),
        y = _nw_local(tx_v(),-7.5,21),
        sides = _nw_box(x,y,3.55,2.5,0.24,9.5),
        stop = _nw_box(x,y,0,7.1,7.3,0.32),
        foot = _nw_box(x,y,2.96,-2.25,1.42,0.25),
        bars = _nw_local(tx_add(tx_mul(tx_v(),21),tx_mul(x,0.80)),0,1),
        buffer = tx_max(_nw_box(x,y,4.46,2.55,1.18,8.8),_nw_strip(bars,0,0.18)))
    tx_painted_concrete(tx_min(sides,stop,foot,buffer));

// The hopper can be approached from either end. Paired chevrons point at the loading centre.
function _nw_hopper_lane() =
    let(x = tx_abs(_nw_local(tx_u(),0,28)),
        y = tx_abs(_nw_local(tx_v(),0,28)),
        edge = _nw_box(x,y,0,3.6,26,0.26),
        target = _nw_box(x,y,0,3.15,0.42,1.12),
        v = tx_sub(x,tx_mul(y,0.72)),
        guides = tx_max(tx_min(_nw_strip(v,8,0.20),_nw_strip(v,10.1,0.20)),tx_sub(y,1.65)))
    tx_painted_concrete(tx_min(edge,target,guides));

module nw_work_apron(kind="warehouse", collision="none")
{
    // Clear the draped road surface (+4 cm) but stay below the task boundary (+8 cm).
    gk_flatten() translate([0,0,0.032]) gk_material([0.96,0.58,0.11],roughness=0.88)
        if (kind=="warehouse")
        {
            gk_texture(_nw_dock(),scale=21,decal_repeat=21)
                translate([-4,-7.5,0]) _nw_floor_sheet(31.5,17);
            // Keep the two outer cargo positions inside the rails, clear of the door markings.
            gk_texture(tx_painted_concrete(1),scale=21,decal_repeat=21)
                for (side=[-1,1])
                    translate([-4+side*18.375,-7.5,0]) _nw_floor_sheet(5.25,17);
        }
        else if (kind=="loader")
            gk_texture(_nw_hopper_lane(),scale=28,decal_repeat=28)
                _nw_floor_sheet(28,10.6);
}

// The refit copy is flattened into its parent, so its local box projection includes the 4.5 m shift.
module nw_parking_lines(collision="none", dy=0)
{
    gk_flatten()
    {
        nw_shed_equipment();
        gk_material([0.88,0.86,0.70],roughness=0.88)
            gk_texture(_nw_forecourt(dy),scale=18,decal_repeat=18)
                translate([0,16.5,0.032]) _nw_floor_sheet(36,18);
        gk_material([0.93,0.55,0.085],roughness=0.88)
            gk_texture(_nw_bays(dy),scale=18,decal_repeat=18)
                translate([0,-4.5,0]) _nw_floor_sheet(36,18);
        gk_material([0.88,0.89,0.79],roughness=0.88)
            for (k=[0:3])
                gk_texture(_nw_bay_id(k,dy),scale=9,decal_repeat=9)
                    translate([nw_garage_lane_x(k),6,0]) _nw_floor_sheet(9,3);
        gk_material([0.82,0.86,0.86],roughness=0.88)
            gk_texture(_nw_trailer_strip(dy),scale=22,decal_repeat=22)
                for (s=[-1,1]) translate([s*22,17,0]) _nw_floor_sheet(8,22);
    }
}

module nw_repair_bay(lane)
{
    // Only the inspection trench and steel grating have relief.
    we_m_grime([0.052,0.068,0.081],s=1.3)
        translate([0,0,0.009]) we_boxc([15,1.98,0.04]);
    we_m_metal([0.27,0.31,0.35],r=0.32)
        for (x=[-7.4:0.24:7.4]) translate([x,0,0.039]) we_boxc([0.12,1.9,0.04]);

    // Rolling drawer cabinet and a mobile task lamp, kept below the orbit sightline.
    translate([-8.68,2.58,0]) rotate([0,0,90])
    {
        we_m_plate([0.58,0.09,0.035],s=0.72,chip=0.09,frost=0)
            translate([0,0,0.79]) gk_round_box([1.8,0.84,1.13],r=0.045,segs=1);
        we_m_metal([0.09,0.105,0.12],r=0.36)
        {
            translate([0,0,1.4]) we_boxc([1.96,0.95,0.11]);
            for (x=[-0.72,0.72], y=[-0.31,0.31])
                translate([x,y,0.14]) rotate([90,0,0]) cylinder(r=0.14,h=0.13,center=true,$fn=10);
            for (z=[0.45:0.21:1.29]) translate([0,-0.43,z]) we_boxc([1.64,0.05,0.06]);
            translate([-0.72,0.25,2.02]) cylinder(r=0.048,h=1.25,center=true,$fn=8);
            translate([-0.34,0.25,2.67]) we_boxc([0.9,0.23,0.22]);
        }
        we_m_chrome() for (z=[0.47:0.21:1.31]) translate([0,-0.47,z]) we_boxc([1.23,0.046,0.036]);
        we_m_emit([1,0.72,0.39],e=14) translate([-0.34,0.12,2.66]) we_boxc([0.82,0.04,0.14]);
    }
    // Bottle trolley and coiled air hose.
    translate([-8.55,-2.95,0]) rotate([0,0,90])
    {
        we_m_metal([0.12,0.17,0.21],r=0.32)
        {
            translate([0,0,0.14]) we_boxc([1.42,0.85,0.2]);
            translate([0,0.32,1.12]) we_boxc([1.36,0.09,1.92]);
            translate([0,0,1.28]) we_boxc([1.4,0.73,0.12]);
        }
        for (s=[-1,1]) translate([s*0.31,0,0])
        {
            we_m_paint(s<0?[0.08,0.39,0.52]:[0.73,0.26,0.045])
            {
                translate([0,0,0.19]) cylinder(r=0.265,h=1.49,$fn=12);
                translate([0,0,1.68]) cylinder(r1=0.265,r2=0.1,h=0.17,$fn=12);
            }
            we_m_chrome() translate([0,0,1.84]) cylinder(r=0.087,h=0.2,$fn=8);
        }
        we_m_hose() for (y=[-0.43,-0.53,-0.63])
            translate([0,y,1.22]) rotate([90,0,0]) rotate_extrude($fn=20) translate([0.44,0]) circle(r=0.051,$fn=6);
    }
    we_m_paint(we_HAZARD())
        for (n=[0:lane]) translate([-7.48+n*0.34,-2.13,0.03]) we_boxc([0.18,1.05,0.03]);
}

module nw_spares(lane)
{
    // Different stock at each bay: strapped supply crates and horizontal spare tyres.
    for (s=[-1,1]) translate([s*2.04,0,0]) scale([0.94,0.84,0.83])
    {
        we_m_paint([0.57,0.19,0.045])
        {
            for (x=[-1.86,1.86],y=[-0.88,0.88]) translate([x,y,2.68]) we_boxc([0.13,0.13,5.36]);
            for (z=[0.25,1.9,3.55,5.2]) translate([0,0,z]) we_boxc([3.91,1.94,0.15]);
        }
        for (k=[0:2]) translate([0,0,0.33+1.65*k])
        {
            if ((k+lane+s+1)%3==0)
                we_m_grime([0.046,0.052,0.057],s=0.64)
                    for (x=[-0.87,0.87],z=[0.32,0.97])
                        translate([x,0,z]) rotate_extrude($fn=16) translate([0.58,0]) square([0.42,0.61],center=true);
            else
                for (x=[-0.86,0.86])
                {
                    we_m_plate(k==1?[0.43,0.25,0.095]:[0.12,0.24,0.27],s=1.2,chip=0.08,frost=0)
                        translate([x,0,0.6]) gk_round_box([1.61,1.63,1.18],r=0.07,segs=1);
                    we_m_metal([0.09,0.1,0.13],r=0.42)
                        for (dx=[-0.5,0.5]) translate([x+dx,0,0.6]) we_boxc([0.092,1.67,1.22]);
                    we_m_paint([0.8,0.79,0.65]) translate([x,-0.83,0.69]) we_boxc([0.49,0.04,0.28]);
                }
        }
    }
}

// Place tools beyond the parking target. These visual fittings are part of the
// non-colliding markings so the drive-in clearance stays unchanged.
module nw_shed_equipment()
{
    for (lane=[0:3]) translate([nw_garage_lane_x(lane),-4.5,0])
    {
        rotate([0,0,90]) nw_repair_bay(lane);
        translate([0,-12.8,0]) rotate([0,0,180]) nw_spares(lane);
        translate([0,-13.74,5.98]) rotate([90,0,180])
        {
            we_m_metal([0.046,0.071,0.096]) we_boxc([7.82,2.12,0.17]);
            translate([-1.15,0,0.08]) _we_snowline_badge(1.38,0.04);
            we_m_paint([0.83,0.18,0.025]) translate([2.68,0,0.09]) we_boxc([2.46,2.12,0.06]);
            we_m_paint([0.96,0.97,1]) translate([2.68,0,0.115]) linear_extrude(height=0.04)
                text(str("0",lane+1),size=1.42,halign="center",valign="center",$fn=8);
        }
        we_m_paint([0.09,0.13,0.16])
            for (s=[-1,1]) translate([s*4.24,-13.22,4.02]) we_boxc([0.29,0.45,8.04]);
        we_m_emit([0.68,0.87,1],e=9)
        {
            translate([0,-11.86,4.65]) we_boxc([7.85,0.21,0.1]);
            for (s=[-1,1]) translate([s*4.24,-12.97,4.7]) we_boxc([0.12,0.08,4.84]);
        }
        for (s=[-1,1])
        {
            we_m_metal([0.16,0.20,0.22],r=0.37)
            {
                translate([s*3.3,-5.7,8.04]) we_boxc([0.34,12.4,0.21]);
                for (y=[-11,-1]) translate([s*3.3,y,9]) we_boxc([0.07,0.07,1.88]);
            }
            we_m_emit([0.88,0.91,1],e=7)
                for (y=[-10,-6,-2]) translate([s*3.3,y,7.91]) we_boxc([0.22,3.74,0.09]);
        }
    }
    we_m_paint([0.68,0.25,0.06])
        for (z=[7.32,7.75]) translate([0,-18.22,z]) rotate([0,90,0]) cylinder(r=0.15,h=38,center=true,$fn=10);
    // Shared workbenches between lanes: lipped steel top, vice, pegboard, test screen, lamp and parts bins.
    for (x=[-9,0,9]) translate([x,-10,0]) rotate([0,0,90]) scale([0.94,0.82,0.87])
    {
        we_m_plate([0.14,0.22,0.27],s=1.2,chip=0.13,frost=0)
        {
            for (s=[-1,1]) translate([s*1.72,0,0.68]) we_boxc([1.14,1.4,1.36]);
            translate([0,0.66,2.14]) we_boxc([4.76,0.12,1.74]);
            translate([0,0.34,3.05]) we_boxc([4.92,0.82,0.18]);
        }
        we_m_metal([0.4,0.45,0.48],r=0.32)
        {
            translate([0,0,1.41]) we_boxc([4.94,1.65,0.14]);
            for (s=[-1,1],z=[0.28:0.3:1.2]) translate([s*1.72,-0.74,z]) we_boxc([0.96,0.1,0.06]);
            for (i=[0:6]) translate([-1.85+i*0.27,0.52,2.26]) we_boxc([0.09,0.09,0.54+i*0.06]);
        }
        we_m_paint([0.67,0.21,0.045])
        {
            for (i=[0:3]) translate([-0.87+i*0.52,-0.12,0.24]) we_boxc([0.47,1.16,0.48]);
            for (dx=[-0.16,0.16]) translate([-1.82+dx,-0.53,1.69]) we_boxc([0.18,0.51,0.44]);
        }
        we_m_grime([0.045,0.07,0.08],s=0.7) translate([1.12,0.25,2.07]) we_boxc([1.45,0.3,1.17]);
        we_m_emit([0.26,0.71,1],e=4) translate([1.12,0.09,2.13]) we_boxc([1.24,0.04,0.81]);
        we_m_emit([0.92,0.82,0.54],e=13) translate([0,0,2.94]) we_boxc([4.5,0.12,0.1]);
    }
}

// ---- 断桥与钢桥（N-017 西线断桥、S-1 断涧桥）：塌落的旧冰桥（南半跨斜插沟底，北半跨斜靠北岸）、
// 架设中的半跨钢梁、两岸封路架与重载华伦钢桁梁新桥；局部 +X 沿桥向，原点在桥面中点 ----
// N-017：严格保持南北两跨黑冰坡面几何与沟底中线通畅，确保 nextwandering-haul 第 8 段下沟+绞盘爬出一次通过！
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

// Launch girders sit outside the broken approaches. No drivable deck before closure.
module nw_launch_span(length, collision = "none")
{
    gk_flatten()
    {
        bay = length / 5;
        we_m_grime([0.16, 0.17, 0.18], s = 2.0)
            for (i = [0:5])
                translate([i * bay, 0, -0.16]) we_boxc([0.35, 11.4, 0.38]);
        for (y = [-5.5, 5.5])
        {
            we_m_grime([0.61, 0.39, 0.09], s = 2.5)
            {
                translate([length / 2, y, 0.28]) we_boxc([length, 0.56, 0.52]);
                translate([length * 0.4, y, 5.85]) we_boxc([length * 0.8, 0.56, 0.52]);
                for (i = [0:4])
                    we_link([i * bay, y, i % 2 == 0 ? 5.85 : 0.28],
                            [(i + 1) * bay, y, i % 2 == 0 ? 0.28 : 5.85], 0.22, 6);
            }
            we_m_emit(we_LAMP_WARM(), e = 14) translate([0, y, 6.2]) cylinder(r = 0.2, h = 0.32);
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
